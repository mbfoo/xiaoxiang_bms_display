#include "display.h"
#include "jbd_bms.h"
#include "battery_estimator.h"
#include "wifi_manager.h"
#include "soc_limiter.h"
#include <Arduino_GFX_Library.h>

// ─── Pins — Waveshare ESP32-C6-Touch-LCD-1.47 (confirmed from official wiki) ──
// ─── Pins — Waveshare ESP32-C6-Touch-LCD-1.47 (confirmed from schematic) ──────
#define LCD_DC      15
#define LCD_CS      14
#define LCD_SCK     1
#define LCD_MOSI    2
#define LCD_RST     22
#define LCD_BL      23

#define LCD_WIDTH   172
#define LCD_HEIGHT  320

#define LCD_BL_CHANNEL  0       // LEDC channel for backlight PWM
#define LCD_BL_FREQ     1000    // Hz
#define LCD_BL_RES      8       // bits → 0-255

// ─── GFX objects — heap-allocated so constructor runs after setup() ───────────
static Arduino_DataBus* s_bus = nullptr;
static Arduino_GFX*     s_gfx = nullptr;

// ─── Timing ───────────────────────────────────────────────────────────────────
#define DISPLAY_REFRESH_MS 1000
static uint32_t s_lastRefreshMs = 0;
static bool     s_forceRefresh  = false;

// ─── Colours (RGB565) ─────────────────────────────────────────────────────────
#define C_BG        0x1082
#define C_CARD      0x10C2
#define C_RED       0xE228
#define C_GREEN     0x2DC6
#define C_ORANGE    0xFC60
#define C_WHITE     0xFFFF
#define C_GRAY      0x8C51
#define C_DARKGRAY  0x2124

// ─── Helpers ──────────────────────────────────────────────────────────────────
static void drawCard(int16_t x, int16_t y, int16_t w, int16_t h) {
    s_gfx->fillRoundRect(x, y, w, h, 5, C_CARD);
}

static void drawRow(int16_t x, int16_t y, const char* label,
                    const char* value, uint16_t valueColor = C_WHITE) {
    s_gfx->setTextSize(1);
    s_gfx->setTextColor(C_GRAY, C_CARD);
    s_gfx->setCursor(x, y);
    s_gfx->print(label);
    s_gfx->setTextColor(valueColor, C_CARD);
    s_gfx->setCursor(x + 88, y);
    char padded[18];
    snprintf(padded, sizeof(padded), "%-12s", value);
    s_gfx->print(padded);
}

// ─── Screen draw ──────────────────────────────────────────────────────────────
static void drawScreen() {
    s_gfx->fillScreen(C_BG);

    bool bmsOk  = bmsIsDataValid();
    bool wifiOk = wifiIsConnected();

    // Header
    s_gfx->setTextColor(C_RED);
    s_gfx->setTextSize(2);
    s_gfx->setCursor(6, 6);
    s_gfx->print("BMS Monitor");
    s_gfx->fillCircle(162, 12, 6, bmsOk ? C_GREEN : C_RED);
    s_gfx->drawFastHLine(0, 26, LCD_WIDTH, C_RED);

    // SOC card
    drawCard(4, 30, LCD_WIDTH - 8, 50);
    s_gfx->setTextColor(C_GRAY, C_CARD);
    s_gfx->setTextSize(1);
    s_gfx->setCursor(10, 35);
    s_gfx->print("State of Charge");

    char buf[24];
    if (bmsOk) {
        uint8_t soc = bmsGetSOC();
        snprintf(buf, sizeof(buf), "%d%%", soc);
        s_gfx->setTextColor(C_WHITE, C_CARD);
        s_gfx->setTextSize(3);
        s_gfx->setCursor(10, 48);
        s_gfx->print(buf);
        int16_t barW  = LCD_WIDTH - 24;
        int16_t filled = (int16_t)((barW * soc) / 100);
        uint16_t barColor = soc > 50 ? C_GREEN : soc > 20 ? C_ORANGE : C_RED;
        s_gfx->fillRoundRect(10, 72, barW, 6, 3, C_DARKGRAY);
        if (filled > 0) s_gfx->fillRoundRect(10, 72, filled, 6, 3, barColor);
    } else {
        s_gfx->setTextColor(C_GRAY, C_CARD);
        s_gfx->setTextSize(3);
        s_gfx->setCursor(10, 48);
        s_gfx->print("--");
    }

    // BMS data card
    drawCard(4, 86, LCD_WIDTH - 8, 102);
    int16_t ry = 92;
    if (bmsOk) {
        snprintf(buf, sizeof(buf), "%.2fV", bmsGetVoltage());
        drawRow(10, ry,      "Voltage",  buf);
        float cur = bmsGetCurrent();
        snprintf(buf, sizeof(buf), "%.2fA", cur);
        drawRow(10, ry + 14, "Current",  buf,
                cur < -0.5f ? C_RED : cur > 0.5f ? C_GREEN : C_WHITE);
        snprintf(buf, sizeof(buf), "%.2fAh",
                 bmsGetData().basic.remainCapacity_Ah);
        drawRow(10, ry + 28, "Remain",   buf);
        snprintf(buf, sizeof(buf), "%d",
                 bmsGetData().basic.cycleCount);
        drawRow(10, ry + 42, "Cycles",   buf);
        snprintf(buf, sizeof(buf), "%.1fC", bmsGetTemperature(0));
        drawRow(10, ry + 56, "Temp",     buf);
        snprintf(buf, sizeof(buf), "%s / %s",
                 bmsChargeFetOn()    ? "ON" : "OFF",
                 bmsdischargeFetOn() ? "ON" : "OFF");
        drawRow(10, ry + 70, "C/D FET",  buf);
        uint16_t prot = bmsGetData().basic.protectionStatus;
        if (prot != 0) {
            snprintf(buf, sizeof(buf), "0x%04X", prot);
            drawRow(10, ry + 84, "PROT!", buf, C_RED);
        }
    } else {
        s_gfx->setTextColor(C_GRAY, C_CARD);
        s_gfx->setTextSize(1);
        s_gfx->setCursor(10, ry + 35);
        s_gfx->print("BMS not connected");
    }

    // Estimator card
    drawCard(4, 194, LCD_WIDTH - 8, 48);
    ry = 200;
    if (batEstIsValid()) {
        const BatEstimate& e = batEstGet();
        char tbuf[16];
        if (e.dischargeTimeValid) {
            batEstFormatTime(e.remainingDischargeTime_s, tbuf, sizeof(tbuf));
            drawRow(10, ry, "Dischg in", tbuf);
        } else { drawRow(10, ry, "Dischg in", "N/A"); }
        if (e.chargeTimeValid) {
            batEstFormatTime(e.remainingChargeTime_s, tbuf, sizeof(tbuf));
            drawRow(10, ry + 14, "Chg in", tbuf);
        } else { drawRow(10, ry + 14, "Chg in", "N/A"); }
        snprintf(buf, sizeof(buf), "%.1fW", e.power_W);
        drawRow(10, ry + 28, "Power", buf);
    } else {
        s_gfx->setTextColor(C_GRAY, C_CARD);
        s_gfx->setTextSize(1);
        s_gfx->setCursor(10, ry + 14);
        s_gfx->print("No estimate yet");
    }

    // Status bar
    drawCard(4, 248, LCD_WIDTH - 8, 28);
    s_gfx->setTextSize(1);
    if (wifiOk) {
        s_gfx->setTextColor(C_GREEN, C_CARD);
        s_gfx->setCursor(10, 257);
        s_gfx->print(wifiGetIp());
    } else {
        s_gfx->setTextColor(C_ORANGE, C_CARD);
        s_gfx->setCursor(10, 257);
        s_gfx->print("WiFi connecting...");
    }

    if (socLimiterIsLimiting()) {
        drawCard(4, 282, LCD_WIDTH - 8, 18);
        s_gfx->setTextColor(C_ORANGE, C_CARD);
        s_gfx->setTextSize(1);
        s_gfx->setCursor(24, 287);
        s_gfx->print("SOC LIMIT ACTIVE");
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
// Public
// ═══════════════════════════════════════════════════════════════════════════════

void displayInit() {
    // Backlight — use LEDC PWM, full brightness
    ledcAttach(LCD_BL, LCD_BL_FREQ, LCD_BL_RES);
    ledcWrite(LCD_BL, 255);   // 255 = full brightness

    // Allocate GFX objects on the heap — constructor runs now, after GPIO init
    s_bus = new Arduino_ESP32SPI(LCD_DC, LCD_CS, LCD_SCK, LCD_MOSI,
                                  GFX_NOT_DEFINED /*MISO*/);
    s_gfx = new Arduino_ST7789(
        s_bus,
        LCD_RST,   /* RST */
        0,         /* rotation = 0 */
        false,     /* IPS = false */
        172,       /* width */
        320,       /* height */
        34,        /* col_offset1 */
        0,         /* row_offset1 */
        34,        /* col_offset2 */
        0          /* row_offset2 */
    );



    s_gfx->begin();

    s_gfx->fillScreen(C_BG);

    // Splash
    s_gfx->setTextColor(C_RED);
    s_gfx->setTextSize(2);
    s_gfx->setCursor(10, 100);
    s_gfx->print("BMS Monitor");
    s_gfx->setTextColor(C_GRAY);
    s_gfx->setTextSize(1);
    s_gfx->setCursor(10, 126);
    s_gfx->print("Initialising...");

    Serial.println("[DISP] Init OK  ST7789 172x320");
}

void displayTask() {
    uint32_t now = millis();
    if (!s_forceRefresh && now - s_lastRefreshMs < DISPLAY_REFRESH_MS) return;
    s_lastRefreshMs = now;
    s_forceRefresh  = false;
    drawScreen();
}

void displayRefresh() {
    s_forceRefresh = true;
}
