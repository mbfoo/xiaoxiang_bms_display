/**
 * display.cpp
 * LVGL 8.x – Waveshare ESP32-C6-LCD-1.47 (ST7789 172×320 + AXS5106L touch)
 * Confirmed working: MADCTL=0x20, no BGR swap, LV_COLOR_16_SWAP=1
 * Touch: pure Wire at 0x63, two separate transactions (no repeated-start)
 */

#include "display.h"
#include "jbd_bms.h"
#include "battery_estimator.h"
#include "wifi_manager.h"
#include "mqtt_client.h"
#include "soc_limiter.h"
#include "config_store.h"

#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>
#include <lvgl.h>
#include <esp_timer.h>

#include "esp_lcd_touch_axs5106l.h"


// ─── LCD pins ─────────────────────────────────────────────────────────────────
#define LCD_MOSI     2
#define LCD_SCLK     1
#define LCD_MISO    -1
#define LCD_CS      14
#define LCD_DC      15
#define LCD_RST     22
#define LCD_BL      23
#define LCD_BL_FREQ  1000
#define LCD_BL_RES     10

// ─── Touch pins ───────────────────────────────────────────────────────────────
#define TOUCH_SDA   18
#define TOUCH_SCL   19
#define TOUCH_INT   21
#define TOUCH_RST   20
#define TOUCH_ADDR  0x63

// ─── Panel geometry ───────────────────────────────────────────────────────────
#define LCD_NATIVE_W   172
#define LCD_NATIVE_H   320
#define LCD_WIDTH      320
#define LCD_HEIGHT     172
#define LCD_OFFSET_X    34
#define SPI_FREQ    80000000

// ─── Backlight ────────────────────────────────────────────────────────────────
static uint16_t s_blLevel = 1000;

// ─── LVGL buffers ─────────────────────────────────────────────────────────────
#define LVGL_BUF_LEN  (LCD_WIDTH * LCD_HEIGHT / 20)
static lv_disp_draw_buf_t s_drawBuf;
static lv_color_t         s_buf1[LVGL_BUF_LEN];
static lv_color_t         s_buf2[LVGL_BUF_LEN];

// ─── Timing ───────────────────────────────────────────────────────────────────
#define DISPLAY_REFRESH_MS  1000
#define LVGL_TICK_PERIOD_MS    5
static uint32_t s_lastRefreshMs = 0;
static bool     s_forceRefresh  = false;

// ─── Touch state ──────────────────────────────────────────────────────────────
static int16_t s_touchX        = 0;
static int16_t s_touchY        = 0;
static bool    s_touchAvailable = false;

// ─── Widget handles ───────────────────────────────────────────────────────────
static lv_obj_t* s_lblSoc       = nullptr;
static lv_obj_t* s_lblCurrent   = nullptr;
static lv_obj_t* s_lblTimeLabel = nullptr;
static lv_obj_t* s_lblTimeValue = nullptr;
static lv_obj_t* s_taInfo       = nullptr;
static lv_obj_t* s_swLimiter    = nullptr;
static lv_obj_t* s_ddLimiterSoc = nullptr;
static lv_obj_t* s_swCharge     = nullptr;
static lv_obj_t* s_swDischarge  = nullptr;
static lv_obj_t* s_sliderBl     = nullptr;


// ─────────────────────────────────────────────────────────────────────────────
//  ST7789 low-level SPI driver
// ─────────────────────────────────────────────────────────────────────────────

static void lcd_writeCmd(uint8_t cmd) {
    SPI.beginTransaction(SPISettings(SPI_FREQ, MSBFIRST, SPI_MODE0));
    digitalWrite(LCD_CS, LOW);
    digitalWrite(LCD_DC, LOW);
    SPI.transfer(cmd);
    digitalWrite(LCD_CS, HIGH);
    SPI.endTransaction();
}

static void lcd_writeData(uint8_t data) {
    SPI.beginTransaction(SPISettings(SPI_FREQ, MSBFIRST, SPI_MODE0));
    digitalWrite(LCD_CS, LOW);
    digitalWrite(LCD_DC, HIGH);
    SPI.transfer(data);
    digitalWrite(LCD_CS, HIGH);
    SPI.endTransaction();
}

static void lcd_writeDataBuf(uint8_t* buf, uint32_t len) {
    SPI.beginTransaction(SPISettings(SPI_FREQ, MSBFIRST, SPI_MODE0));
    digitalWrite(LCD_CS, LOW);
    digitalWrite(LCD_DC, HIGH);
    uint8_t dummy[len];
    SPI.transferBytes(buf, dummy, len);
    digitalWrite(LCD_CS, HIGH);
    SPI.endTransaction();
}

static void lcd_reset() {
    digitalWrite(LCD_CS,  LOW);  delay(50);
    digitalWrite(LCD_RST, LOW);  delay(50);
    digitalWrite(LCD_RST, HIGH); delay(50);
}

static void lcd_setCursor(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2) {
    lcd_writeCmd(0x2A);
    lcd_writeData(x1 >> 8);
    lcd_writeData(x1 & 0xFF);
    lcd_writeData(x2 >> 8);
    lcd_writeData(x2 & 0xFF);

    lcd_writeCmd(0x2B);
    lcd_writeData((y1 + LCD_OFFSET_X) >> 8);
    lcd_writeData((y1 + LCD_OFFSET_X) & 0xFF);
    lcd_writeData((y2 + LCD_OFFSET_X) >> 8);
    lcd_writeData((y2 + LCD_OFFSET_X) & 0xFF);

    lcd_writeCmd(0x2C);
}

static void lcd_addWindow(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2,
                           uint16_t* color) {
    uint32_t bytes = (uint32_t)(x2 - x1 + 1) * (y2 - y1 + 1) * 2;
    lcd_setCursor(x1, y1, x2, y2);
    lcd_writeDataBuf((uint8_t*)color, bytes);
}

static void lcd_init() {
    pinMode(LCD_CS,  OUTPUT);
    pinMode(LCD_DC,  OUTPUT);
    pinMode(LCD_RST, OUTPUT);
    digitalWrite(LCD_CS,  HIGH);
    digitalWrite(LCD_DC,  HIGH);
    digitalWrite(LCD_RST, HIGH);

    ledcAttach(LCD_BL, LCD_BL_FREQ, LCD_BL_RES);
    ledcWrite(LCD_BL, s_blLevel);

    SPI.begin(LCD_SCLK, LCD_MISO, LCD_MOSI);
    lcd_reset();

    lcd_writeCmd(0x11); delay(120);

    lcd_writeCmd(0x36); lcd_writeData(0x20);   // MADCTL: landscape, no mirror
    lcd_writeCmd(0x3A); lcd_writeData(0x05);   // RGB565

    lcd_writeCmd(0xB0); lcd_writeData(0x00); lcd_writeData(0xE8);
    lcd_writeCmd(0xB2);
    lcd_writeData(0x0C); lcd_writeData(0x0C); lcd_writeData(0x00);
    lcd_writeData(0x33); lcd_writeData(0x33);
    lcd_writeCmd(0xB7); lcd_writeData(0x35);
    lcd_writeCmd(0xBB); lcd_writeData(0x35);
    lcd_writeCmd(0xC0); lcd_writeData(0x2C);
    lcd_writeCmd(0xC2); lcd_writeData(0x01);
    lcd_writeCmd(0xC3); lcd_writeData(0x13);
    lcd_writeCmd(0xC4); lcd_writeData(0x20);
    lcd_writeCmd(0xC6); lcd_writeData(0x0F);
    lcd_writeCmd(0xD0); lcd_writeData(0xA4); lcd_writeData(0xA1);
    lcd_writeCmd(0xD6); lcd_writeData(0xA1);

    lcd_writeCmd(0xE0);
    lcd_writeData(0xF0); lcd_writeData(0x00); lcd_writeData(0x04);
    lcd_writeData(0x04); lcd_writeData(0x04); lcd_writeData(0x05);
    lcd_writeData(0x29); lcd_writeData(0x33); lcd_writeData(0x3E);
    lcd_writeData(0x38); lcd_writeData(0x12); lcd_writeData(0x12);
    lcd_writeData(0x28); lcd_writeData(0x30);

    lcd_writeCmd(0xE1);
    lcd_writeData(0xF0); lcd_writeData(0x07); lcd_writeData(0x0A);
    lcd_writeData(0x0D); lcd_writeData(0x0B); lcd_writeData(0x07);
    lcd_writeData(0x28); lcd_writeData(0x33); lcd_writeData(0x3E);
    lcd_writeData(0x36); lcd_writeData(0x14); lcd_writeData(0x14);
    lcd_writeData(0x29); lcd_writeData(0x32);

    lcd_writeCmd(0x21);          // inversion ON (IPS)
    lcd_writeCmd(0x11); delay(120);
    lcd_writeCmd(0x29);          // display ON

    Serial.println("[DISP] ST7789 init OK");
}


// ─────────────────────────────────────────────────────────────────────────────
//  AXS5106L touch driver – pure Wire, two separate transactions
// ─────────────────────────────────────────────────────────────────────────────

static void touch_init() {
    Wire.begin(TOUCH_SDA, TOUCH_SCL);  // default 100kHz, no speed needed
    bsp_touch_init(&Wire, TOUCH_RST, TOUCH_INT,
                   1,           // rotation 1 = landscape (matches our MADCTL=0x20)
                   LCD_WIDTH,   // 320
                   LCD_HEIGHT); // 172
    s_touchAvailable = true;
    Serial.println("[TOUCH] bsp_touch_init done");
}





// ─────────────────────────────────────────────────────────────────────────────
//  LVGL callbacks
// ─────────────────────────────────────────────────────────────────────────────

static void lvglFlush(lv_disp_drv_t* drv, const lv_area_t* area, lv_color_t* colorMap) {
    lcd_addWindow(area->x1, area->y1, area->x2, area->y2,
                  (uint16_t*)&colorMap->full);
    lv_disp_flush_ready(drv);
}

static void lvglTickCb(void*) {
    lv_tick_inc(LVGL_TICK_PERIOD_MS);
}

static void lvglTouchRead(lv_indev_drv_t* drv, lv_indev_data_t* data) {
    if (!s_touchAvailable) {
        data->state = LV_INDEV_STATE_REL;
        return;
    }

    touch_data_t td;
    bsp_touch_read();                                    // update internal state
    bool pressed = bsp_touch_get_coordinates(&td);       // get coords

    if (pressed) {
        s_touchX      = td.coords[0].x;
        s_touchY      = td.coords[0].y;
        data->point.x = s_touchX;
        data->point.y = s_touchY;
        data->state   = LV_INDEV_STATE_PR;
        Serial.printf("[TOUCH] x=%d y=%d\n", s_touchX, s_touchY);
    } else {
        data->point.x = s_touchX;
        data->point.y = s_touchY;
        data->state   = LV_INDEV_STATE_REL;
    }
}


// ─────────────────────────────────────────────────────────────────────────────
//  Colour helper
// ─────────────────────────────────────────────────────────────────────────────
#define C(hex) lv_color_hex(hex)


// ─────────────────────────────────────────────────────────────────────────────
//  Settings callbacks
// ─────────────────────────────────────────────────────────────────────────────

static void cbLimiterSwitch(lv_event_t* e) {
    bool on = lv_obj_has_state((lv_obj_t*)lv_event_get_target(e), LV_STATE_CHECKED);
    configSetSocLimitEnabled(on);
    configSave();
    socLimiterApplyConfig();
}

static void cbLimiterSocDropdown(lv_event_t* e) {
    uint16_t idx = lv_dropdown_get_selected((lv_obj_t*)lv_event_get_target(e));
    configSetMaxChargeSoc(100 - (uint8_t)(idx * 10));
    configSave();
    socLimiterApplyConfig();
}

static void cbChargeSwitch(lv_event_t* e) {
    bmsSetChargeFet(lv_obj_has_state((lv_obj_t*)lv_event_get_target(e), LV_STATE_CHECKED));
}

static void cbDischargeSwitch(lv_event_t* e) {
    bmsSetDischargeFet(lv_obj_has_state((lv_obj_t*)lv_event_get_target(e), LV_STATE_CHECKED));
}

static void cbBacklightSlider(lv_event_t* e) {
    int32_t pct = lv_slider_get_value((lv_obj_t*)lv_event_get_target(e));
    s_blLevel   = (uint16_t)(pct * 10);
    ledcWrite(LCD_BL, s_blLevel);
}


// ─────────────────────────────────────────────────────────────────────────────
//  Widget helpers
// ─────────────────────────────────────────────────────────────────────────────

static lv_obj_t* makeSwitch(lv_obj_t* parent, lv_coord_t x, lv_coord_t y,
                              lv_event_cb_t cb) {
    lv_obj_t* sw = lv_switch_create(parent);
    lv_obj_set_pos(sw, x, y);
    lv_obj_set_size(sw, 60, 30);
    lv_obj_set_style_bg_color(sw, C(0xD1D5DB), LV_PART_MAIN);
    lv_obj_set_style_bg_color(sw, C(0x4F46E5),
        (lv_style_selector_t)(LV_PART_INDICATOR | LV_STATE_CHECKED));
    lv_obj_set_style_bg_color(sw, C(0xFFFFFF), LV_PART_KNOB);
    lv_obj_set_style_border_color(sw, C(0x9CA3AF), LV_PART_KNOB);
    lv_obj_set_style_border_width(sw, 1, LV_PART_KNOB);
    if (cb) lv_obj_add_event_cb(sw, cb, LV_EVENT_VALUE_CHANGED, nullptr);
    return sw;
}

static lv_obj_t* makeLabel(lv_obj_t* parent, lv_coord_t x, lv_coord_t y,
                             lv_coord_t w, const char* text,
                             const lv_font_t* font = &lv_font_montserrat_16) {
    lv_obj_t* lbl = lv_label_create(parent);
    lv_obj_set_pos(lbl, x, y);
    lv_obj_set_size(lbl, w, 30);
    lv_label_set_text(lbl, text);
    lv_obj_set_style_text_color(lbl, C(0x111827), LV_PART_MAIN);
    lv_obj_set_style_text_font(lbl, font, LV_PART_MAIN);
    return lbl;
}


// ─────────────────────────────────────────────────────────────────────────────
//  Build UI
// ─────────────────────────────────────────────────────────────────────────────

static void buildUi() {
    lv_obj_t* scr = lv_scr_act();
    lv_obj_set_style_bg_color(scr, C(0xFFFFFF), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, LV_PART_MAIN);

    lv_obj_t* tv = lv_tabview_create(scr, LV_DIR_TOP, 29);
    lv_obj_set_pos(tv, 0, 0);
    lv_obj_set_size(tv, LCD_WIDTH, LCD_HEIGHT);
    lv_obj_set_style_bg_color(tv, C(0xFFFFFF), LV_PART_MAIN);

    lv_obj_t* tbBtns = lv_tabview_get_tab_btns(tv);
    lv_obj_set_style_bg_color(tbBtns, C(0xFFFFFF), LV_PART_MAIN);
    lv_obj_set_style_text_color(tbBtns, C(0x111827), LV_PART_ITEMS);
    lv_obj_set_style_text_color(tbBtns, C(0x4F46E5),
        (lv_style_selector_t)(LV_PART_ITEMS | LV_STATE_CHECKED));
    lv_obj_set_style_border_side(tbBtns, LV_BORDER_SIDE_BOTTOM,
        (lv_style_selector_t)(LV_PART_ITEMS | LV_STATE_CHECKED));
    lv_obj_set_style_border_color(tbBtns, C(0x4F46E5),
        (lv_style_selector_t)(LV_PART_ITEMS | LV_STATE_CHECKED));
    lv_obj_set_style_border_width(tbBtns, 2,
        (lv_style_selector_t)(LV_PART_ITEMS | LV_STATE_CHECKED));

    // ── Tab 0: Battery ────────────────────────────────────────────────────
    lv_obj_t* tabBat = lv_tabview_add_tab(tv, "Battery");
    lv_obj_set_style_bg_color(tabBat, C(0xFFFFFF), LV_PART_MAIN);
    lv_obj_clear_flag(tabBat, LV_OBJ_FLAG_SCROLLABLE);

    s_lblSoc = lv_label_create(tabBat);
    lv_obj_set_pos(s_lblSoc, 0, 0);
    lv_obj_set_size(s_lblSoc, 155, 70);
    lv_label_set_text(s_lblSoc, "--");
    lv_obj_set_style_text_color(s_lblSoc, C(0x16A34A), LV_PART_MAIN);
    lv_obj_set_style_text_align(s_lblSoc, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_font(s_lblSoc, &lv_font_montserrat_48, LV_PART_MAIN);

    s_lblCurrent = lv_label_create(tabBat);
    lv_obj_set_pos(s_lblCurrent, 0, 75);
    lv_obj_set_size(s_lblCurrent, 155, 60);
    lv_label_set_text(s_lblCurrent, "-- A");
    lv_obj_set_style_text_color(s_lblCurrent, C(0xDC2626), LV_PART_MAIN);
    lv_obj_set_style_text_align(s_lblCurrent, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_font(s_lblCurrent, &lv_font_montserrat_36, LV_PART_MAIN);

    static lv_point_t divPts[] = { {5, 5}, {5, 135} };
    lv_obj_t* divLine = lv_line_create(tabBat);
    lv_line_set_points(divLine, divPts, 2);
    lv_obj_set_pos(divLine, 150, 0);
    lv_obj_set_style_line_width(divLine, 3, LV_PART_MAIN);
    lv_obj_set_style_line_color(divLine, C(0x1A5276), LV_PART_MAIN);

    s_lblTimeLabel = lv_label_create(tabBat);
    lv_obj_set_pos(s_lblTimeLabel, 165, 5);
    lv_obj_set_size(s_lblTimeLabel, 150, 30);
    lv_label_set_text(s_lblTimeLabel, "Time:");
    lv_obj_set_style_text_color(s_lblTimeLabel, C(0x444444), LV_PART_MAIN);
    lv_obj_set_style_text_align(s_lblTimeLabel, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_font(s_lblTimeLabel, &lv_font_montserrat_18, LV_PART_MAIN);

    s_lblTimeValue = lv_label_create(tabBat);
    lv_obj_set_pos(s_lblTimeValue, 165, 35);
    lv_obj_set_size(s_lblTimeValue, 150, 30);
    lv_label_set_text(s_lblTimeValue, "--");
    lv_obj_set_style_text_color(s_lblTimeValue, C(0x111827), LV_PART_MAIN);
    lv_obj_set_style_text_align(s_lblTimeValue, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_font(s_lblTimeValue, &lv_font_montserrat_20, LV_PART_MAIN);

    // ── Tab 1: Info ───────────────────────────────────────────────────────
    lv_obj_t* tabInfo = lv_tabview_add_tab(tv, "Info");
    lv_obj_set_style_bg_color(tabInfo, C(0xFFFFFF), LV_PART_MAIN);

    s_taInfo = lv_textarea_create(tabInfo);
    lv_obj_set_pos(s_taInfo, 0, 0);
    lv_obj_set_size(s_taInfo, 314, 137);
    lv_textarea_set_text(s_taInfo, "Waiting for data...");
    lv_textarea_set_cursor_click_pos(s_taInfo, false);
    lv_obj_set_style_bg_color(s_taInfo, C(0xFFFFFF), LV_PART_MAIN);
    lv_obj_set_style_text_color(s_taInfo, C(0x111827), LV_PART_MAIN);
    lv_obj_set_style_border_width(s_taInfo, 0, LV_PART_MAIN);
    lv_obj_set_style_text_font(s_taInfo, &lv_font_montserrat_16, LV_PART_MAIN);

    // ── Tab 2: Settings ───────────────────────────────────────────────────
    lv_obj_t* tabSet = lv_tabview_add_tab(tv, "Settings");
    lv_obj_set_style_bg_color(tabSet, C(0xFFFFFF), LV_PART_MAIN);
    lv_obj_clear_flag(tabSet, LV_OBJ_FLAG_SCROLLABLE);

    makeLabel(tabSet,   0,   0, 180, "Charge limiter");
    s_swLimiter = makeSwitch(tabSet, 180, 0, cbLimiterSwitch);

    s_ddLimiterSoc = lv_dropdown_create(tabSet);
    lv_obj_set_pos(s_ddLimiterSoc, 245, 0);
    lv_obj_set_size(s_ddLimiterSoc, 70, 30);
    lv_dropdown_set_options(s_ddLimiterSoc, "100%\n90%\n80%");
    lv_dropdown_set_selected(s_ddLimiterSoc, 1);
    lv_obj_set_style_bg_color(s_ddLimiterSoc, C(0xF3F4F6), LV_PART_MAIN);
    lv_obj_set_style_text_color(s_ddLimiterSoc, C(0x111827), LV_PART_MAIN);
    lv_obj_add_event_cb(s_ddLimiterSoc, cbLimiterSocDropdown, LV_EVENT_VALUE_CHANGED, nullptr);

    makeLabel(tabSet,   0,  35, 180, "Charge enabled");
    s_swCharge = makeSwitch(tabSet, 180, 35, cbChargeSwitch);

    makeLabel(tabSet,   0,  70, 180, "Discharge enabled");
    s_swDischarge = makeSwitch(tabSet, 180, 70, cbDischargeSwitch);

    makeLabel(tabSet,   0, 105, 100, "Backlight");
    s_sliderBl = lv_slider_create(tabSet);
    lv_obj_set_pos(s_sliderBl, 105, 110);
    lv_obj_set_size(s_sliderBl, 205, 20);
    lv_slider_set_range(s_sliderBl, 0, 100);
    lv_slider_set_value(s_sliderBl, 100, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(s_sliderBl, C(0xD1D5DB), LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_sliderBl, C(0x4F46E5), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(s_sliderBl, C(0xFFFFFF), LV_PART_KNOB);
    lv_obj_set_style_border_color(s_sliderBl, C(0x4F46E5), LV_PART_KNOB);
    lv_obj_set_style_border_width(s_sliderBl, 2, LV_PART_KNOB);
    lv_obj_add_event_cb(s_sliderBl, cbBacklightSlider, LV_EVENT_VALUE_CHANGED, nullptr);
}


// ─────────────────────────────────────────────────────────────────────────────
//  Update functions
// ─────────────────────────────────────────────────────────────────────────────

static void updateBatteryTab() {
    char buf[32];

    if (bmsIsDataValid()) {
        uint8_t soc = bmsGetSOC();
        snprintf(buf, sizeof(buf), "%u%%", soc);
        lv_label_set_text(s_lblSoc, buf);
        lv_obj_set_style_text_color(s_lblSoc,
            soc >= 50 ? C(0x16A34A) : soc >= 20 ? C(0xD97706) : C(0xDC2626),
            LV_PART_MAIN);
    } else {
        lv_label_set_text(s_lblSoc, "--");
        lv_obj_set_style_text_color(s_lblSoc, C(0x9CA3AF), LV_PART_MAIN);
    }

    float cur = bmsGetCurrent();
    if (bmsIsDataValid()) {
        snprintf(buf, sizeof(buf), "%+.1f A", cur);
        lv_label_set_text(s_lblCurrent, buf);
        lv_obj_set_style_text_color(s_lblCurrent,
            cur < -0.5f ? C(0xDC2626) : cur > 0.5f ? C(0x16A34A) : C(0x111827),
            LV_PART_MAIN);
    } else {
        lv_label_set_text(s_lblCurrent, "-- A");
        lv_obj_set_style_text_color(s_lblCurrent, C(0x9CA3AF), LV_PART_MAIN);
    }

    if (batEstIsValid()) {
        const BatEstimate& e = batEstGet();
        char tbuf[24];
        if (cur > 0.5f && e.chargeTimeValid) {
            lv_label_set_text(s_lblTimeLabel, "Time to full:");
            batEstFormatTime(e.remainingChargeTime_s, tbuf, sizeof(tbuf));
            lv_label_set_text(s_lblTimeValue, tbuf);
        } else if (cur < -0.5f && e.dischargeTimeValid) {
            lv_label_set_text(s_lblTimeLabel, "Time to empty:");
            batEstFormatTime(e.remainingDischargeTime_s, tbuf, sizeof(tbuf));
            lv_label_set_text(s_lblTimeValue, tbuf);
        } else {
            lv_label_set_text(s_lblTimeLabel, "Time:");
            lv_label_set_text(s_lblTimeValue, "Idle");
        }
    } else {
        lv_label_set_text(s_lblTimeLabel, "Time:");
        lv_label_set_text(s_lblTimeValue, "--");
    }
}

static void updateInfoTab() {
    uint32_t sec  = millis() / 1000;
    uint32_t days = sec / 86400; sec %= 86400;
    uint32_t h    = sec / 3600;  sec %= 3600;
    uint32_t m    = sec / 60;    sec %= 60;

    char cellBuf[128] = "--";
    if (bmsIsDataValid()) {
        const BmsCellData& c = bmsGetData().cells;
        int pos = 0;
        for (uint8_t i = 0; i < c.cellCount && pos < (int)sizeof(cellBuf) - 6; i++)
            pos += snprintf(cellBuf + pos, sizeof(cellBuf) - pos,
                            "%u ", c.cellVoltage_mV[i]);
    }

    char buf[400];
    snprintf(buf, sizeof(buf),
        "Uptime: %lud %02lu:%02lu:%02lu\n"
        "IP: %s\n"
        "BMS: %s\n"
        "Cells(mV): %s\n"
        "Voltage: %.2fV\n"
        "Cycles: %u\n"
        "MQTT: %s\n"
        "Temp: %.1fC\n"
        "SOC limit: %s (%u%%)",
        days, h, m, sec,
        wifiIsConnected() ? wifiGetIp().c_str() : "disconnected",
        bmsGetState() == BmsState::CONNECTED ? "connected" : "searching",
        cellBuf,
        bmsGetVoltage(),
        bmsIsDataValid() ? (unsigned)bmsGetData().basic.cycleCount : 0u,
        mqttIsConnected() ? "connected" : "disconnected",
        bmsGetTemperature(0),
        configGetSocLimitEnabled() ? "on" : "off",
        (unsigned)configGetMaxChargeSoc());

    lv_textarea_set_text(s_taInfo, buf);
}

static void updateSettingsTab() {
    if (configGetSocLimitEnabled())
        lv_obj_add_state(s_swLimiter, LV_STATE_CHECKED);
    else
        lv_obj_clear_state(s_swLimiter, LV_STATE_CHECKED);

    if (bmsChargeFetOn())
        lv_obj_add_state(s_swCharge, LV_STATE_CHECKED);
    else
        lv_obj_clear_state(s_swCharge, LV_STATE_CHECKED);

    if (bmsdischargeFetOn())
        lv_obj_add_state(s_swDischarge, LV_STATE_CHECKED);
    else
        lv_obj_clear_state(s_swDischarge, LV_STATE_CHECKED);

    uint8_t maxSoc = configGetMaxChargeSoc();
    lv_dropdown_set_selected(s_ddLimiterSoc,
        maxSoc >= 100 ? 0 : maxSoc >= 90 ? 1 : 2);
}


// ─────────────────────────────────────────────────────────────────────────────
//  Public API
// ─────────────────────────────────────────────────────────────────────────────

void displayInit() {
    lcd_init();

    lv_init();
    lv_disp_draw_buf_init(&s_drawBuf, s_buf1, s_buf2, LVGL_BUF_LEN);

    static lv_disp_drv_t dispDrv;
    lv_disp_drv_init(&dispDrv);
    dispDrv.hor_res      = LCD_WIDTH;
    dispDrv.ver_res      = LCD_HEIGHT;
    dispDrv.flush_cb     = lvglFlush;
    dispDrv.full_refresh = 1;
    dispDrv.draw_buf     = &s_drawBuf;
    lv_disp_drv_register(&dispDrv);

    // Touch input device
    touch_init();
    static lv_indev_drv_t indevDrv;
    lv_indev_drv_init(&indevDrv);
    indevDrv.type    = LV_INDEV_TYPE_POINTER;
    indevDrv.read_cb = lvglTouchRead;
    lv_indev_drv_register(&indevDrv);

    // LVGL tick via esp_timer
    const esp_timer_create_args_t timerArgs = {
        .callback = lvglTickCb,
        .name     = "lvgl_tick"
    };
    esp_timer_handle_t tickTimer = nullptr;
    esp_timer_create(&timerArgs, &tickTimer);
    esp_timer_start_periodic(tickTimer, LVGL_TICK_PERIOD_MS * 1000);

    buildUi();

    s_lastRefreshMs = millis();
    Serial.println("[DISP] LVGL init OK  320x172 landscape");
}

void displayTask() {
    lv_timer_handler();

    uint32_t now = millis();
    if (s_forceRefresh || (now - s_lastRefreshMs >= DISPLAY_REFRESH_MS)) {
        s_lastRefreshMs = now;
        s_forceRefresh  = false;
        updateBatteryTab();
        updateInfoTab();
        updateSettingsTab();
    }
}

void displayRefresh() {
    s_forceRefresh = true;
}
