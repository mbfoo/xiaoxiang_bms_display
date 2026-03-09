/**
 * display.cpp – LVGL 8.x UI for Waveshare ESP32-C6-LCD-1.47 (320×172)
 * Dark slate theme · arc SOC gauge · 2-column info grid
 */

#include "display.h"
#include "lcd_driver.h"
#include "touch_driver.h"
#include "jbd_bms.h"
#include "battery_estimator.h"
#include "wifi_manager.h"
#include "mqtt_client.h"
#include "soc_limiter.h"
#include "config_store.h"

#include <Arduino.h>
#include <lvgl.h>
#include <esp_timer.h>

// ─── LVGL setup ───────────────────────────────────────────────────────────────
#define LVGL_BUF_LEN        (LCD_WIDTH * LCD_HEIGHT / 20)
#define LVGL_TICK_PERIOD_MS  5
#define DISPLAY_REFRESH_MS   1000

static lv_disp_draw_buf_t s_drawBuf;
static lv_color_t         s_buf1[LVGL_BUF_LEN];
static lv_color_t         s_buf2[LVGL_BUF_LEN];
static uint32_t s_lastRefreshMs = 0;
static bool     s_forceRefresh  = false;

// ─── Colour palette ───────────────────────────────────────────────────────────
#define C(h)          lv_color_hex(h)
#define COL_BG        0x0F172A   // very dark navy
#define COL_CARD      0x1E293B   // dark slate
#define COL_BORDER    0x334155   // slate border
#define COL_TEXT      0xF1F5F9   // near white
#define COL_MUTED     0x64748B   // slate-500
#define COL_ACCENT    0x38BDF8   // sky blue
#define COL_GREEN     0x22C55E
#define COL_ORANGE    0xF59E0B
#define COL_RED       0xEF4444

// ─── Widget handles ───────────────────────────────────────────────────────────
// Battery tab
static lv_obj_t* s_arcSoc        = nullptr;
static lv_obj_t* s_lblSocVal     = nullptr;
static lv_obj_t* s_lblCurrentVal = nullptr;
static lv_obj_t* s_lblCurrentDir = nullptr;
static lv_obj_t* s_lblTimeLabel  = nullptr;
static lv_obj_t* s_lblTimeValue  = nullptr;

// Info tab – individual value labels
static lv_obj_t* s_infoIp       = nullptr;
static lv_obj_t* s_infoBms      = nullptr;
static lv_obj_t* s_infoMqtt     = nullptr;
static lv_obj_t* s_infoUptime   = nullptr;
static lv_obj_t* s_infoTemp     = nullptr;
static lv_obj_t* s_infoVoltage  = nullptr;
static lv_obj_t* s_infoCycles   = nullptr;
static lv_obj_t* s_infoSocLim   = nullptr;

// Settings tab
static lv_obj_t* s_swLimiter    = nullptr;
static lv_obj_t* s_ddLimiterSoc = nullptr;
static lv_obj_t* s_swCharge     = nullptr;
static lv_obj_t* s_swDischarge  = nullptr;
static lv_obj_t* s_sliderBl     = nullptr;

// ─────────────────────────────────────────────────────────────────────────────
//  LVGL callbacks
// ─────────────────────────────────────────────────────────────────────────────

static void lvglFlush(lv_disp_drv_t* drv, const lv_area_t* area, lv_color_t* map) {
    lcdAddWindow(area->x1, area->y1, area->x2, area->y2, (uint16_t*)&map->full);
    lv_disp_flush_ready(drv);
}
static void lvglTickCb(void*) { lv_tick_inc(LVGL_TICK_PERIOD_MS); }

// ─────────────────────────────────────────────────────────────────────────────
//  Settings callbacks
// ─────────────────────────────────────────────────────────────────────────────

static void cbLimiterSwitch(lv_event_t* e) {
    bool on = lv_obj_has_state((lv_obj_t*)lv_event_get_target(e), LV_STATE_CHECKED);
    configSetSocLimitEnabled(on); configSave(); socLimiterApplyConfig();
}
static void cbLimiterSocDropdown(lv_event_t* e) {
    uint16_t idx = lv_dropdown_get_selected((lv_obj_t*)lv_event_get_target(e));
    configSetMaxChargeSoc(100 - (uint8_t)(idx * 10)); configSave(); socLimiterApplyConfig();
}
static void cbChargeSwitch(lv_event_t* e) {
    bmsSetChargeFet(lv_obj_has_state((lv_obj_t*)lv_event_get_target(e), LV_STATE_CHECKED));
}
static void cbDischargeSwitch(lv_event_t* e) {
    bmsSetDischargeFet(lv_obj_has_state((lv_obj_t*)lv_event_get_target(e), LV_STATE_CHECKED));
}
static void cbBacklightSlider(lv_event_t* e) {
    lcdSetBacklight((uint8_t)lv_slider_get_value((lv_obj_t*)lv_event_get_target(e)));
}

// ─────────────────────────────────────────────────────────────────────────────
//  UI helper – styled card panel
// ─────────────────────────────────────────────────────────────────────────────

static lv_obj_t* makeCard(lv_obj_t* parent, lv_coord_t x, lv_coord_t y,
                           lv_coord_t w, lv_coord_t h) {
    lv_obj_t* card = lv_obj_create(parent);
    lv_obj_set_pos(card, x, y);
    lv_obj_set_size(card, w, h);
    lv_obj_set_style_bg_color(card, C(COL_CARD), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(card, C(COL_BORDER), LV_PART_MAIN);
    lv_obj_set_style_border_width(card, 1, LV_PART_MAIN);
    lv_obj_set_style_radius(card, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_all(card, 0, LV_PART_MAIN);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    return card;
}

// UI helper – info cell (key + value stacked)
static lv_obj_t* makeInfoCell(lv_obj_t* parent,
                               lv_coord_t x, lv_coord_t y, lv_coord_t w,
                               const char* key, lv_obj_t** outVal) {
    lv_obj_t* keyLbl = lv_label_create(parent);
    lv_obj_set_pos(keyLbl, x, y);
    lv_obj_set_size(keyLbl, w, 18);
    lv_label_set_text(keyLbl, key);
    lv_obj_set_style_text_color(keyLbl, C(COL_MUTED), LV_PART_MAIN);
    lv_obj_set_style_text_font(keyLbl, &lv_font_montserrat_12, LV_PART_MAIN);

    lv_obj_t* valLbl = lv_label_create(parent);
    lv_obj_set_pos(valLbl, x, y + 17);
    lv_obj_set_size(valLbl, w, 20);
    lv_label_set_text(valLbl, "--");
    lv_obj_set_style_text_color(valLbl, C(COL_TEXT), LV_PART_MAIN);
    lv_obj_set_style_text_font(valLbl, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_label_set_long_mode(valLbl, LV_LABEL_LONG_CLIP);

    *outVal = valLbl;
    return keyLbl;
}

// UI helper – settings row (label left, control right, divider bottom)
static lv_obj_t* makeSettingsRow(lv_obj_t* parent, lv_coord_t y,
                                  lv_coord_t h, const char* label) {
    lv_obj_t* row = lv_obj_create(parent);
    lv_obj_set_pos(row, 0, y);
    lv_obj_set_size(row, 320, h);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(row, 0, LV_PART_MAIN);
    lv_obj_set_style_border_side(row, LV_BORDER_SIDE_BOTTOM, LV_PART_MAIN);
    lv_obj_set_style_border_color(row, C(COL_BORDER), LV_PART_MAIN);
    lv_obj_set_style_border_width(row, 1, LV_PART_MAIN);
    lv_obj_set_style_pad_all(row, 0, LV_PART_MAIN);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* lbl = lv_label_create(row);
    lv_obj_set_pos(lbl, 8, (h - 20) / 2);
    lv_label_set_text(lbl, label);
    lv_obj_set_style_text_color(lbl, C(COL_TEXT), LV_PART_MAIN);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_16, LV_PART_MAIN);
    return row;
}

static lv_obj_t* makeSwitch(lv_obj_t* parent, lv_coord_t x, lv_coord_t y,
                              lv_event_cb_t cb) {
    lv_obj_t* sw = lv_switch_create(parent);
    lv_obj_set_pos(sw, x, y);
    lv_obj_set_size(sw, 52, 26);
    lv_obj_set_style_bg_color(sw, C(COL_BORDER),  LV_PART_MAIN);
    lv_obj_set_style_bg_color(sw, C(COL_ACCENT),
        (lv_style_selector_t)(LV_PART_INDICATOR | LV_STATE_CHECKED));
    lv_obj_set_style_bg_color(sw, C(COL_TEXT), LV_PART_KNOB);
    if (cb) lv_obj_add_event_cb(sw, cb, LV_EVENT_VALUE_CHANGED, nullptr);
    return sw;
}

// ─────────────────────────────────────────────────────────────────────────────
//  Build UI
// ─────────────────────────────────────────────────────────────────────────────

static void buildUi() {
    // ── Screen & tabview ──────────────────────────────────────────────────
    lv_obj_t* scr = lv_scr_act();
    lv_obj_set_style_bg_color(scr, C(COL_BG), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, LV_PART_MAIN);

    lv_obj_t* tv = lv_tabview_create(scr, LV_DIR_TOP, 28);
    lv_obj_set_size(tv, LCD_WIDTH, LCD_HEIGHT);
    lv_obj_set_pos(tv, 0, 0);
    lv_obj_set_style_bg_color(tv, C(COL_BG), LV_PART_MAIN);

    // Tab bar styling
    lv_obj_t* bar = lv_tabview_get_tab_btns(tv);
    lv_obj_set_style_bg_color(bar, C(COL_CARD), LV_PART_MAIN);
    lv_obj_set_style_border_side(bar, LV_BORDER_SIDE_BOTTOM, LV_PART_MAIN);
    lv_obj_set_style_border_color(bar, C(COL_BORDER), LV_PART_MAIN);
    lv_obj_set_style_border_width(bar, 1, LV_PART_MAIN);
    lv_obj_set_style_text_color(bar, C(COL_MUTED), LV_PART_ITEMS);
    lv_obj_set_style_text_font(bar, &lv_font_montserrat_16, LV_PART_ITEMS);
    lv_obj_set_style_text_color(bar, C(COL_ACCENT),
        (lv_style_selector_t)(LV_PART_ITEMS | LV_STATE_CHECKED));
    lv_obj_set_style_border_side(bar, LV_BORDER_SIDE_BOTTOM,
        (lv_style_selector_t)(LV_PART_ITEMS | LV_STATE_CHECKED));
    lv_obj_set_style_border_color(bar, C(COL_ACCENT),
        (lv_style_selector_t)(LV_PART_ITEMS | LV_STATE_CHECKED));
    lv_obj_set_style_border_width(bar, 2,
        (lv_style_selector_t)(LV_PART_ITEMS | LV_STATE_CHECKED));

    // Content area height = LCD_HEIGHT - 28 = 144px

    // ══════════════════════════════════════════════════════════════════════
    //  Tab 0 – Battery
    // ══════════════════════════════════════════════════════════════════════
    lv_obj_t* tabBat = lv_tabview_add_tab(tv, LV_SYMBOL_BATTERY_FULL " Battery");
    lv_obj_set_style_bg_color(tabBat, C(COL_BG), LV_PART_MAIN);
    lv_obj_clear_flag(tabBat, LV_OBJ_FLAG_SCROLLABLE);

    // ── Arc SOC gauge ─────────────────────────────────────────────────────
    // Placed left side; arc size 130×130, centred vertically in 144px → y=7
    s_arcSoc = lv_arc_create(tabBat);
    lv_obj_set_size(s_arcSoc, 130, 130);
    lv_obj_set_pos(s_arcSoc, 4, 7);
    lv_arc_set_rotation(s_arcSoc, 135);          // start at bottom-left
    lv_arc_set_bg_angles(s_arcSoc, 0, 270);      // 270° sweep
    lv_arc_set_range(s_arcSoc, 0, 100);
    lv_arc_set_value(s_arcSoc, 0);
    lv_obj_remove_style(s_arcSoc, nullptr, LV_PART_KNOB);
    lv_obj_clear_flag(s_arcSoc, LV_OBJ_FLAG_CLICKABLE);
    // Background track
    lv_obj_set_style_arc_color(s_arcSoc, C(COL_BORDER), LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_arcSoc, 10, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s_arcSoc, LV_OPA_TRANSP, LV_PART_MAIN);
    // Filled indicator (green by default; updated dynamically)
    lv_obj_set_style_arc_color(s_arcSoc, C(COL_GREEN), LV_PART_INDICATOR);
    lv_obj_set_style_arc_width(s_arcSoc, 10, LV_PART_INDICATOR);

    // SOC percentage label – centred inside arc
    s_lblSocVal = lv_label_create(tabBat);
    lv_label_set_text(s_lblSocVal, "--%");
    lv_obj_set_style_text_font(s_lblSocVal, &lv_font_montserrat_36, LV_PART_MAIN);
    lv_obj_set_style_text_color(s_lblSocVal, C(COL_TEXT), LV_PART_MAIN);
    lv_obj_align_to(s_lblSocVal, s_arcSoc, LV_ALIGN_CENTER, 0, -6);

    // "SoC" sub-label
    lv_obj_t* lblSocSub = lv_label_create(tabBat);
    lv_label_set_text(lblSocSub, "State of Charge");
    lv_obj_set_style_text_font(lblSocSub, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_obj_set_style_text_color(lblSocSub, C(COL_MUTED), LV_PART_MAIN);
    lv_obj_align_to(lblSocSub, s_arcSoc, LV_ALIGN_CENTER, 0, 24);

    // ── Right panel ───────────────────────────────────────────────────────
    // Vertical divider
    static lv_point_t divPts[] = {{0, 4}, {0, 136}};
    lv_obj_t* div = lv_line_create(tabBat);
    lv_line_set_points(div, divPts, 2);
    lv_obj_set_pos(div, 142, 0);
    lv_obj_set_style_line_color(div, C(COL_BORDER), LV_PART_MAIN);
    lv_obj_set_style_line_width(div, 1, LV_PART_MAIN);

    // Current value – large, coloured
    s_lblCurrentVal = lv_label_create(tabBat);
    lv_obj_set_pos(s_lblCurrentVal, 150, 12);
    lv_obj_set_size(s_lblCurrentVal, 166, 44);
    lv_label_set_text(s_lblCurrentVal, "-- A");
    lv_label_set_long_mode(s_lblCurrentVal, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_font(s_lblCurrentVal, &lv_font_montserrat_36, LV_PART_MAIN);
    lv_obj_set_style_text_color(s_lblCurrentVal, C(COL_MUTED), LV_PART_MAIN);

    // Direction badge
    s_lblCurrentDir = lv_label_create(tabBat);
    lv_obj_set_pos(s_lblCurrentDir, 150, 58);
    lv_obj_set_size(s_lblCurrentDir, 166, 20);
    lv_label_set_text(s_lblCurrentDir, "No data");
    lv_obj_set_style_text_font(s_lblCurrentDir, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_set_style_text_color(s_lblCurrentDir, C(COL_MUTED), LV_PART_MAIN);

    // Separator
    static lv_point_t sepPts[] = {{0, 0}, {160, 0}};
    lv_obj_t* sep = lv_line_create(tabBat);
    lv_line_set_points(sep, sepPts, 2);
    lv_obj_set_pos(sep, 150, 84);
    lv_obj_set_style_line_color(sep, C(COL_BORDER), LV_PART_MAIN);
    lv_obj_set_style_line_width(sep, 1, LV_PART_MAIN);

    // Time remaining
    s_lblTimeLabel = lv_label_create(tabBat);
    lv_obj_set_pos(s_lblTimeLabel, 150, 90);
    lv_obj_set_size(s_lblTimeLabel, 166, 18);
    lv_label_set_text(s_lblTimeLabel, "Time remaining");
    lv_obj_set_style_text_font(s_lblTimeLabel, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_set_style_text_color(s_lblTimeLabel, C(COL_MUTED), LV_PART_MAIN);

    s_lblTimeValue = lv_label_create(tabBat);
    lv_obj_set_pos(s_lblTimeValue, 150, 110);
    lv_obj_set_size(s_lblTimeValue, 166, 26);
    lv_label_set_text(s_lblTimeValue, "--");
    lv_obj_set_style_text_font(s_lblTimeValue, &lv_font_montserrat_20, LV_PART_MAIN);
    lv_obj_set_style_text_color(s_lblTimeValue, C(COL_TEXT), LV_PART_MAIN);

    // ══════════════════════════════════════════════════════════════════════
    //  Tab 1 – Info  (2-column grid, 4 rows × 36px)
    // ══════════════════════════════════════════════════════════════════════
    lv_obj_t* tabInfo = lv_tabview_add_tab(tv, LV_SYMBOL_LIST " Info");
    lv_obj_set_style_bg_color(tabInfo, C(COL_BG), LV_PART_MAIN);
    lv_obj_clear_flag(tabInfo, LV_OBJ_FLAG_SCROLLABLE);

    // Vertical divider
    static lv_point_t infoDivPts[] = {{0, 0}, {0, 144}};
    lv_obj_t* infoDiv = lv_line_create(tabInfo);
    lv_line_set_points(infoDiv, infoDivPts, 2);
    lv_obj_set_pos(infoDiv, 158, 0);
    lv_obj_set_style_line_color(infoDiv, C(COL_BORDER), LV_PART_MAIN);
    lv_obj_set_style_line_width(infoDiv, 1, LV_PART_MAIN);

    // Col 1 x=6, col 2 x=166, width 150 each, rows at y=4, 40, 76, 112
    makeInfoCell(tabInfo,   6,  4, 148, "IP Address",    &s_infoIp);
    makeInfoCell(tabInfo,   6, 40, 148, "BMS",           &s_infoBms);
    makeInfoCell(tabInfo,   6, 76, 148, "MQTT",          &s_infoMqtt);
    makeInfoCell(tabInfo,   6,112, 148, "Uptime",        &s_infoUptime);

    makeInfoCell(tabInfo, 166,  4, 148, "Temperature",   &s_infoTemp);
    makeInfoCell(tabInfo, 166, 40, 148, "Voltage",       &s_infoVoltage);
    makeInfoCell(tabInfo, 166, 76, 148, "Cycles",        &s_infoCycles);
    makeInfoCell(tabInfo, 166,112, 148, "SOC Limit",     &s_infoSocLim);

    // Horizontal dividers between rows
    for (int ry : {36, 72, 108}) {
        static lv_point_t hPts[3][2] = {{{0,0},{318,0}}, {{0,0},{318,0}}, {{0,0},{318,0}}};
        lv_obj_t* hl = lv_line_create(tabInfo);
        lv_line_set_points(hl, hPts[ry/36 - 1], 2);
        lv_obj_set_pos(hl, 0, ry);
        lv_obj_set_style_line_color(hl, C(COL_BORDER), LV_PART_MAIN);
        lv_obj_set_style_line_width(hl, 1, LV_PART_MAIN);
    }

    // ══════════════════════════════════════════════════════════════════════
    //  Tab 2 – Settings  (rows 36px each, 4 rows in 144px)
    // ══════════════════════════════════════════════════════════════════════
    lv_obj_t* tabSet = lv_tabview_add_tab(tv, LV_SYMBOL_SETTINGS " Settings");
    lv_obj_set_style_bg_color(tabSet, C(COL_BG), LV_PART_MAIN);
    lv_obj_clear_flag(tabSet, LV_OBJ_FLAG_SCROLLABLE);

    // Row 0 – Charge limiter + SOC dropdown
    lv_obj_t* row0 = makeSettingsRow(tabSet,  0, 36, "Charge Limiter");
    s_swLimiter = makeSwitch(row0, 192, 5, cbLimiterSwitch);
    s_ddLimiterSoc = lv_dropdown_create(row0);
    lv_obj_set_pos(s_ddLimiterSoc, 252, 5);
    lv_obj_set_size(s_ddLimiterSoc, 62, 26);
    lv_dropdown_set_options(s_ddLimiterSoc, "100%\n90%\n80%");
    lv_dropdown_set_selected(s_ddLimiterSoc, 1);
    lv_obj_set_style_bg_color(s_ddLimiterSoc, C(COL_CARD),   LV_PART_MAIN);
    lv_obj_set_style_text_color(s_ddLimiterSoc, C(COL_TEXT), LV_PART_MAIN);
    lv_obj_set_style_border_color(s_ddLimiterSoc, C(COL_BORDER), LV_PART_MAIN);
    lv_obj_add_event_cb(s_ddLimiterSoc, cbLimiterSocDropdown, LV_EVENT_VALUE_CHANGED, nullptr);

    // Row 1 – Charge FET
    lv_obj_t* row1 = makeSettingsRow(tabSet, 36, 36, "Charge FET");
    s_swCharge = makeSwitch(row1, 254, 5, cbChargeSwitch);

    // Row 2 – Discharge FET
    lv_obj_t* row2 = makeSettingsRow(tabSet, 72, 36, "Discharge FET");
    s_swDischarge = makeSwitch(row2, 254, 5, cbDischargeSwitch);

    // Row 3 – Backlight slider
    lv_obj_t* row3 = makeSettingsRow(tabSet, 108, 36, "Backlight");
    s_sliderBl = lv_slider_create(row3);
    lv_obj_set_pos(s_sliderBl, 110, 8);
    lv_obj_set_size(s_sliderBl, 200, 20);
    lv_slider_set_range(s_sliderBl, 10, 100);
    lv_slider_set_value(s_sliderBl, 100, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(s_sliderBl, C(COL_BORDER),  LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_sliderBl, C(COL_ACCENT),  LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(s_sliderBl, C(COL_TEXT),    LV_PART_KNOB);
    lv_obj_set_style_border_color(s_sliderBl, C(COL_ACCENT), LV_PART_KNOB);
    lv_obj_set_style_border_width(s_sliderBl, 2, LV_PART_KNOB);
    lv_obj_add_event_cb(s_sliderBl, cbBacklightSlider, LV_EVENT_VALUE_CHANGED, nullptr);
}

// ─────────────────────────────────────────────────────────────────────────────
//  Update functions
// ─────────────────────────────────────────────────────────────────────────────

static void updateBatteryTab() {
    bool valid = bmsIsDataValid();
    float cur  = bmsGetCurrent();
    uint8_t soc = valid ? bmsGetSOC() : 0;

    // Arc value + colour
    lv_arc_set_value(s_arcSoc, valid ? soc : 0);
    lv_color_t arcCol = valid
        ? (soc >= 50 ? C(COL_GREEN) : soc >= 20 ? C(COL_ORANGE) : C(COL_RED))
        : C(COL_BORDER);
    lv_obj_set_style_arc_color(s_arcSoc, arcCol, LV_PART_INDICATOR);

    // SOC label
    char buf[16];
    if (valid) snprintf(buf, sizeof(buf), "%u%%", soc);
    else       snprintf(buf, sizeof(buf), "--%");
    lv_label_set_text(s_lblSocVal, buf);
    lv_obj_set_style_text_color(s_lblSocVal, valid ? arcCol : C(COL_MUTED), LV_PART_MAIN);
    lv_obj_align_to(s_lblSocVal, s_arcSoc, LV_ALIGN_CENTER, 0, -6);   // re-centre after text change

    // Current
    if (valid) {
        snprintf(buf, sizeof(buf), "%+.1fA", cur);
        lv_label_set_text(s_lblCurrentVal, buf);
        lv_obj_set_style_text_color(s_lblCurrentVal,
            cur >  0.5f ? C(COL_GREEN) :
            cur < -0.5f ? C(COL_RED)   : C(COL_TEXT), LV_PART_MAIN);
        lv_label_set_text(s_lblCurrentDir,
            cur >  0.5f ? LV_SYMBOL_UP   " Charging"    :
            cur < -0.5f ? LV_SYMBOL_DOWN " Discharging" : "  Idle");
        lv_obj_set_style_text_color(s_lblCurrentDir,
            cur >  0.5f ? C(COL_GREEN) :
            cur < -0.5f ? C(COL_ORANGE) : C(COL_MUTED), LV_PART_MAIN);
    } else {
        lv_label_set_text(s_lblCurrentVal, "-- A");
        lv_obj_set_style_text_color(s_lblCurrentVal, C(COL_MUTED), LV_PART_MAIN);
        lv_label_set_text(s_lblCurrentDir, "No data");
        lv_obj_set_style_text_color(s_lblCurrentDir, C(COL_MUTED), LV_PART_MAIN);
    }

    // Time remaining
    if (batEstIsValid()) {
        const BatEstimate& e = batEstGet();
        char tbuf[24];
        if (cur > 0.5f && e.chargeTimeValid) {
            lv_label_set_text(s_lblTimeLabel, "Time to full");
            batEstFormatTime(e.remainingChargeTime_s, tbuf, sizeof(tbuf));
            lv_label_set_text(s_lblTimeValue, tbuf);
        } else if (cur < -0.5f && e.dischargeTimeValid) {
            lv_label_set_text(s_lblTimeLabel, "Time to empty");
            batEstFormatTime(e.remainingDischargeTime_s, tbuf, sizeof(tbuf));
            lv_label_set_text(s_lblTimeValue, tbuf);
        } else {
            lv_label_set_text(s_lblTimeLabel, "Time remaining");
            lv_label_set_text(s_lblTimeValue, "Idle");
        }
    } else {
        lv_label_set_text(s_lblTimeLabel, "Time remaining");
        lv_label_set_text(s_lblTimeValue, "--");
    }
}

static void updateInfoTab() {
    // IP
    lv_label_set_text(s_infoIp,
        wifiIsConnected() ? wifiGetIp().c_str() : "disconnected");
    lv_obj_set_style_text_color(s_infoIp,
        wifiIsConnected() ? C(COL_GREEN) : C(COL_RED), LV_PART_MAIN);

    // BMS
    bool bmsConn = (bmsGetState() == BmsState::CONNECTED);
    lv_label_set_text(s_infoBms, bmsConn ? "connected" : "searching...");
    lv_obj_set_style_text_color(s_infoBms,
        bmsConn ? C(COL_GREEN) : C(COL_ORANGE), LV_PART_MAIN);

    // MQTT
    bool mqttConn = mqttIsConnected();
    lv_label_set_text(s_infoMqtt, mqttConn ? "connected" : "disconnected");
    lv_obj_set_style_text_color(s_infoMqtt,
        mqttConn ? C(COL_GREEN) : C(COL_RED), LV_PART_MAIN);

    // Uptime
    uint32_t sec  = millis() / 1000;
    uint32_t days = sec / 86400; sec %= 86400;
    uint32_t h    = sec / 3600;  sec %= 3600;
    uint32_t m    = sec / 60;
    char buf[32];
    snprintf(buf, sizeof(buf), "%lud %02lu:%02lu", days, h, m);
    lv_label_set_text(s_infoUptime, buf);
    lv_obj_set_style_text_color(s_infoUptime, C(COL_TEXT), LV_PART_MAIN);

    // Temp
    snprintf(buf, sizeof(buf), "%.1f °C", bmsGetTemperature(0));
    lv_label_set_text(s_infoTemp, buf);
    lv_obj_set_style_text_color(s_infoTemp, C(COL_TEXT), LV_PART_MAIN);

    // Voltage
    snprintf(buf, sizeof(buf), "%.2f V", bmsGetVoltage());
    lv_label_set_text(s_infoVoltage, buf);
    lv_obj_set_style_text_color(s_infoVoltage, C(COL_ACCENT), LV_PART_MAIN);

    // Cycles
    snprintf(buf, sizeof(buf), "%u",
        bmsIsDataValid() ? (unsigned)bmsGetData().basic.cycleCount : 0u);
    lv_label_set_text(s_infoCycles, buf);
    lv_obj_set_style_text_color(s_infoCycles, C(COL_TEXT), LV_PART_MAIN);

    // SOC Limit
    snprintf(buf, sizeof(buf), "%s / %u%%",
        configGetSocLimitEnabled() ? "on" : "off",
        (unsigned)configGetMaxChargeSoc());
    lv_label_set_text(s_infoSocLim, buf);
    lv_obj_set_style_text_color(s_infoSocLim,
        configGetSocLimitEnabled() ? C(COL_ACCENT) : C(COL_MUTED), LV_PART_MAIN);
}

static void updateSettingsTab() {
    configGetSocLimitEnabled()
        ? lv_obj_add_state(s_swLimiter,   LV_STATE_CHECKED)
        : lv_obj_clear_state(s_swLimiter, LV_STATE_CHECKED);

    bmsChargeFetOn()
        ? lv_obj_add_state(s_swCharge,   LV_STATE_CHECKED)
        : lv_obj_clear_state(s_swCharge, LV_STATE_CHECKED);

    bmsdischargeFetOn()
        ? lv_obj_add_state(s_swDischarge,   LV_STATE_CHECKED)
        : lv_obj_clear_state(s_swDischarge, LV_STATE_CHECKED);

    uint8_t maxSoc = configGetMaxChargeSoc();
    lv_dropdown_set_selected(s_ddLimiterSoc,
        maxSoc >= 100 ? 0 : maxSoc >= 90 ? 1 : 2);
}

// ─────────────────────────────────────────────────────────────────────────────
//  Public API
// ─────────────────────────────────────────────────────────────────────────────

void displayInit() {
    lcdInit();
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

    touchInit();
    static lv_indev_drv_t indevDrv;
    lv_indev_drv_init(&indevDrv);
    indevDrv.type    = LV_INDEV_TYPE_POINTER;
    indevDrv.read_cb = lvglTouchRead;
    lv_indev_drv_register(&indevDrv);

    const esp_timer_create_args_t ta = { .callback = lvglTickCb, .name = "lvgl_tick" };
    esp_timer_handle_t t = nullptr;
    esp_timer_create(&ta, &t);
    esp_timer_start_periodic(t, LVGL_TICK_PERIOD_MS * 1000);

    buildUi();
    s_lastRefreshMs = millis();
    Serial.println("[DISP] UI init OK – dark theme");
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

void displayRefresh() { s_forceRefresh = true; }
