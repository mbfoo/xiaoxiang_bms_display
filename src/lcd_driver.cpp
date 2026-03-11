/**
 * lcd_driver.cpp
 * ST7789 low-level SPI driver for Waveshare ESP32-C6-LCD-1.47 (172×320)
 * Landscape via MADCTL=0x20, col offset 34.
 */

#include "lcd_driver.h"
#include <Arduino.h>
#include <SPI.h>

// ─── Pins ─────────────────────────────────────────────────────────────────────
#define LCD_MOSI      2
#define LCD_SCLK      1
// #define LCD_MISO     -1
#define LCD_CS       14
#define LCD_DC       15
#define LCD_RST      22
#define LCD_BL_FREQ  1000
#define LCD_BL_RES     10   // 10-bit → 0–1023

// ─── Panel internals ──────────────────────────────────────────────────────────
#define LCD_NATIVE_W   172
#define LCD_OFFSET_X    34
#define SPI_FREQ    80000000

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

// ─── Public ───────────────────────────────────────────────────────────────────

void lcdAddWindow(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2,
                  uint16_t* color) {
    uint32_t bytes = (uint32_t)(x2 - x1 + 1) * (y2 - y1 + 1) * 2;
    lcd_setCursor(x1, y1, x2, y2);
    lcd_writeDataBuf((uint8_t*)color, bytes);
}

void lcdSetBacklight(uint8_t pct) {
    if (pct > 100) pct = 100;
    ledcWrite(LCD_BL, (uint32_t)pct * 10);
}

void lcdInit() {
    pinMode(LCD_CS,  OUTPUT);
    pinMode(LCD_DC,  OUTPUT);
    pinMode(LCD_RST, OUTPUT);
    digitalWrite(LCD_CS,  HIGH);
    digitalWrite(LCD_DC,  HIGH);
    digitalWrite(LCD_RST, HIGH);

    ledcAttach(LCD_BL, LCD_BL_FREQ, LCD_BL_RES);
    lcdSetBacklight(100);

    SPI.begin(LCD_SCLK, 3, LCD_MOSI);   // MISO=3 for SD card; LCD ignores MISO
    lcd_reset();

    lcd_writeCmd(0x11); delay(120);

    lcd_writeCmd(0x36); lcd_writeData(0x28);   // MADCTL: landscape + BGR panel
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

    lcd_writeCmd(0x20);           // inversion OFF
    lcd_writeCmd(0x11); delay(120);
    lcd_writeCmd(0x29);           // display ON

    Serial.println("[LCD] ST7789 init OK");
}
