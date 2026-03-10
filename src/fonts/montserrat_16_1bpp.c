/*******************************************************************************
 * Size: 16 px
 * Bpp: 1
 * Opts: --bpp 1 --size 16 --no-compress --stride 1 --align 1 --font montserrat.regular.ttf --range 32-127,8226 --format lvgl -o montserrat_16_1bpp.c
 ******************************************************************************/

#ifdef __has_include
    #if __has_include("lvgl.h")
        #ifndef LV_LVGL_H_INCLUDE_SIMPLE
            #define LV_LVGL_H_INCLUDE_SIMPLE
        #endif
    #endif
#endif

#ifdef LV_LVGL_H_INCLUDE_SIMPLE
    #include "lvgl.h"
#else
    #include "lvgl/lvgl.h"
#endif



#ifndef MONTSERRAT_16_1BPP
#define MONTSERRAT_16_1BPP 1
#endif

#if MONTSERRAT_16_1BPP

/*-----------------
 *    BITMAPS
 *----------------*/

/*Store the image of the glyphs*/
static LV_ATTRIBUTE_LARGE_CONST const uint8_t glyph_bitmap[] = {
    /* U+0020 " " */
    0x0,

    /* U+0021 "!" */
    0xff, 0x10,

    /* U+0022 "\"" */
    0x99, 0x99,

    /* U+0023 "#" */
    0x8, 0x82, 0x10, 0x44, 0x3f, 0xf1, 0x10, 0x22,
    0x4, 0x40, 0x88, 0xff, 0xc2, 0x20, 0x84, 0x11,
    0x0,

    /* U+0024 "$" */
    0x10, 0x10, 0x7e, 0xd2, 0x90, 0x90, 0xd0, 0x70,
    0x1e, 0x13, 0x11, 0x11, 0x92, 0x7c, 0x10, 0x10,

    /* U+0025 "%" */
    0x70, 0x48, 0x88, 0x88, 0x88, 0x90, 0x8a, 0x7,
    0x2e, 0x5, 0xb0, 0x91, 0x9, 0x11, 0x11, 0x11,
    0xb2, 0xe,

    /* U+0026 "&" */
    0x3c, 0x10, 0x84, 0x21, 0x8, 0x2c, 0xc, 0x6,
    0x82, 0x32, 0x86, 0xa0, 0xcc, 0x38, 0xf1,

    /* U+0027 "'" */
    0xf0,

    /* U+0028 "(" */
    0x69, 0x69, 0x24, 0x92, 0x4c, 0x93,

    /* U+0029 ")" */
    0x89, 0x32, 0x49, 0x24, 0x96, 0x96,

    /* U+002A "*" */
    0x25, 0x5c, 0xea, 0x90,

    /* U+002B "+" */
    0x10, 0x20, 0x47, 0xf1, 0x2, 0x4, 0x0,

    /* U+002C "," */
    0xf0,

    /* U+002D "-" */
    0xf0,

    /* U+002E "." */
    0xc0,

    /* U+002F "/" */
    0x4, 0x20, 0x82, 0x10, 0x41, 0x8, 0x20, 0x84,
    0x10, 0x42, 0x8, 0x20,

    /* U+0030 "0" */
    0x1c, 0x31, 0x90, 0x50, 0x18, 0xc, 0x6, 0x3,
    0x1, 0x80, 0xa0, 0x98, 0xc3, 0xc0,

    /* U+0031 "1" */
    0xf1, 0x11, 0x11, 0x11, 0x11, 0x11,

    /* U+0032 "2" */
    0x7c, 0x86, 0x2, 0x2, 0x2, 0x4, 0xc, 0x18,
    0x30, 0x20, 0x40, 0xff,

    /* U+0033 "3" */
    0xfe, 0x2, 0x4, 0x8, 0x18, 0x1e, 0x3, 0x1,
    0x1, 0x1, 0xc2, 0x7c,

    /* U+0034 "4" */
    0x4, 0x1, 0x0, 0x80, 0x40, 0x10, 0x8, 0x84,
    0x23, 0x8, 0xff, 0xc0, 0x80, 0x20, 0x8,

    /* U+0035 "5" */
    0x7f, 0x40, 0x40, 0x40, 0x40, 0x7c, 0x2, 0x1,
    0x1, 0x1, 0xc2, 0x3c,

    /* U+0036 "6" */
    0x1e, 0x60, 0x40, 0x80, 0x80, 0xbc, 0xe2, 0xc1,
    0x81, 0x41, 0x62, 0x3c,

    /* U+0037 "7" */
    0xff, 0x83, 0x82, 0x2, 0x4, 0x4, 0xc, 0x8,
    0x8, 0x10, 0x10, 0x30,

    /* U+0038 "8" */
    0x3c, 0x61, 0xa0, 0x50, 0x2c, 0x31, 0xe3, 0xd,
    0x1, 0x80, 0xc0, 0x50, 0x47, 0xc0,

    /* U+0039 "9" */
    0x3c, 0x46, 0x82, 0x81, 0x83, 0x47, 0x3d, 0x1,
    0x1, 0x2, 0x6, 0x78,

    /* U+003A ":" */
    0xc1, 0x80,

    /* U+003B ";" */
    0xc1, 0xe0,

    /* U+003C "<" */
    0x6, 0x73, 0x6, 0x3, 0x81, 0xc0, 0x0,

    /* U+003D "=" */
    0xfe, 0x0, 0x0, 0xf, 0xe0,

    /* U+003E ">" */
    0xc0, 0x70, 0x18, 0x33, 0x9c, 0x0, 0x0,

    /* U+003F "?" */
    0x7d, 0x8c, 0x8, 0x10, 0x20, 0x82, 0x8, 0x10,
    0x0, 0x0, 0x80,

    /* U+0040 "@" */
    0x7, 0xc0, 0x30, 0x60, 0x80, 0x22, 0x3d, 0x24,
    0x86, 0x52, 0x4, 0x64, 0x8, 0xc8, 0x11, 0x90,
    0x23, 0x20, 0x45, 0x21, 0x92, 0x3c, 0xe2, 0x0,
    0x3, 0x0, 0x3, 0xf0, 0x0,

    /* U+0041 "A" */
    0x6, 0x0, 0xc0, 0x28, 0x4, 0x81, 0x10, 0x23,
    0xc, 0x21, 0x6, 0x3f, 0xc8, 0x9, 0x0, 0xe0,
    0x10,

    /* U+0042 "B" */
    0xff, 0x40, 0xe0, 0x30, 0x18, 0x1f, 0xfa, 0x7,
    0x1, 0x80, 0xc0, 0x60, 0x7f, 0xc0,

    /* U+0043 "C" */
    0x1f, 0xc, 0x34, 0x3, 0x0, 0x80, 0x20, 0x8,
    0x2, 0x0, 0xc0, 0x10, 0x3, 0xc, 0x7c,

    /* U+0044 "D" */
    0xfe, 0x20, 0xc8, 0xa, 0x3, 0x80, 0x60, 0x18,
    0x6, 0x1, 0x80, 0xe0, 0x28, 0x33, 0xf8,

    /* U+0045 "E" */
    0xfe, 0x80, 0x80, 0x80, 0x80, 0xfe, 0x80, 0x80,
    0x80, 0x80, 0x80, 0xff,

    /* U+0046 "F" */
    0xff, 0x2, 0x4, 0x8, 0x10, 0x3f, 0xc0, 0x81,
    0x2, 0x4, 0x0,

    /* U+0047 "G" */
    0x1f, 0xc, 0x34, 0x3, 0x0, 0x80, 0x20, 0x8,
    0x6, 0x1, 0xc0, 0x50, 0x13, 0xc, 0x7c,

    /* U+0048 "H" */
    0x80, 0xc0, 0x60, 0x30, 0x18, 0xf, 0xfe, 0x3,
    0x1, 0x80, 0xc0, 0x60, 0x30, 0x10,

    /* U+0049 "I" */
    0xff, 0xf0,

    /* U+004A "J" */
    0x7c, 0x10, 0x41, 0x4, 0x10, 0x41, 0x4, 0x18,
    0xde,

    /* U+004B "K" */
    0x81, 0x41, 0xa1, 0x91, 0x89, 0x84, 0x82, 0xe1,
    0x98, 0x84, 0x41, 0x20, 0x50, 0x30,

    /* U+004C "L" */
    0x81, 0x2, 0x4, 0x8, 0x10, 0x20, 0x40, 0x81,
    0x2, 0x7, 0xf0,

    /* U+004D "M" */
    0x80, 0x1c, 0x3, 0xc0, 0x3a, 0x5, 0xa0, 0x59,
    0x9, 0x99, 0x98, 0x91, 0x86, 0x18, 0x61, 0x80,
    0x18, 0x1,

    /* U+004E "N" */
    0x80, 0xe0, 0x78, 0x34, 0x19, 0xc, 0xc6, 0x33,
    0x9, 0x82, 0xc1, 0xe0, 0x70, 0x10,

    /* U+004F "O" */
    0xf, 0x83, 0xc, 0x40, 0x2c, 0x3, 0x80, 0x18,
    0x1, 0x80, 0x18, 0x1, 0xc0, 0x34, 0x2, 0x30,
    0xc1, 0xf8,

    /* U+0050 "P" */
    0xfe, 0x40, 0xa0, 0x30, 0x18, 0xc, 0x6, 0x5,
    0xfc, 0x80, 0x40, 0x20, 0x10, 0x0,

    /* U+0051 "Q" */
    0xf, 0x81, 0x86, 0x10, 0x9, 0x80, 0x68, 0x1,
    0x40, 0xa, 0x0, 0x50, 0x2, 0xc0, 0x32, 0x1,
    0xc, 0x30, 0x3f, 0x0, 0x31, 0x0, 0x78,

    /* U+0052 "R" */
    0xfe, 0x40, 0xa0, 0x30, 0x18, 0xc, 0x6, 0x5,
    0xfc, 0x82, 0x41, 0xa0, 0x50, 0x10,

    /* U+0053 "S" */
    0x3e, 0x42, 0x80, 0x80, 0xc0, 0x70, 0x1e, 0x3,
    0x1, 0x1, 0xc2, 0x7c,

    /* U+0054 "T" */
    0xff, 0x84, 0x2, 0x1, 0x0, 0x80, 0x40, 0x20,
    0x10, 0x8, 0x4, 0x2, 0x1, 0x0,

    /* U+0055 "U" */
    0x80, 0xc0, 0x60, 0x30, 0x18, 0xc, 0x6, 0x3,
    0x1, 0x80, 0xe0, 0xd8, 0xc7, 0xc0,

    /* U+0056 "V" */
    0xc0, 0x28, 0xd, 0x1, 0x30, 0x62, 0x8, 0x61,
    0x4, 0x40, 0x88, 0xb, 0x1, 0x40, 0x38, 0x2,
    0x0,

    /* U+0057 "W" */
    0x81, 0x81, 0x81, 0x81, 0xc1, 0x82, 0x42, 0xc2,
    0x42, 0x42, 0x62, 0x44, 0x24, 0x64, 0x24, 0x24,
    0x24, 0x2c, 0x18, 0x38, 0x18, 0x18, 0x18, 0x18,

    /* U+0058 "X" */
    0x40, 0xc8, 0x23, 0x10, 0x4c, 0xa, 0x3, 0x0,
    0xc0, 0x68, 0x13, 0x8, 0x66, 0x9, 0x3,

    /* U+0059 "Y" */
    0x80, 0xe0, 0xd0, 0x44, 0x62, 0x20, 0xa0, 0x50,
    0x10, 0x8, 0x4, 0x2, 0x1, 0x0,

    /* U+005A "Z" */
    0xff, 0x80, 0x80, 0xc0, 0x40, 0x40, 0x60, 0x60,
    0x20, 0x20, 0x30, 0x10, 0x1f, 0xf0,

    /* U+005B "[" */
    0xf2, 0x49, 0x24, 0x92, 0x49, 0x27,

    /* U+005C "\\" */
    0x40, 0x81, 0x1, 0x2, 0x4, 0x4, 0x8, 0x10,
    0x10, 0x20, 0x40, 0x40, 0x81, 0x1,

    /* U+005D "]" */
    0xe4, 0x92, 0x49, 0x24, 0x92, 0x4f,

    /* U+005E "^" */
    0x10, 0x50, 0xa1, 0x24, 0x48, 0xa0, 0x80,

    /* U+005F "_" */
    0xff,

    /* U+0060 "`" */
    0x42,

    /* U+0061 "a" */
    0x7d, 0x8c, 0x8, 0x17, 0xf0, 0x60, 0xc3, 0x7a,

    /* U+0062 "b" */
    0x80, 0x80, 0x80, 0x80, 0xbc, 0xc2, 0xc3, 0x81,
    0x81, 0x81, 0x83, 0xc2, 0xbc,

    /* U+0063 "c" */
    0x3c, 0x87, 0x4, 0x8, 0x10, 0x20, 0x21, 0x3c,

    /* U+0064 "d" */
    0x1, 0x1, 0x1, 0x1, 0x3d, 0x43, 0xc1, 0x81,
    0x81, 0x81, 0x81, 0x43, 0x3d,

    /* U+0065 "e" */
    0x3c, 0x42, 0xc3, 0x81, 0xff, 0x80, 0xc0, 0x62,
    0x3c,

    /* U+0066 "f" */
    0x18, 0x82, 0x8, 0xf8, 0x82, 0x8, 0x20, 0x82,
    0x8, 0x20,

    /* U+0067 "g" */
    0x3e, 0xb1, 0xf0, 0x70, 0x18, 0xc, 0x7, 0x6,
    0xc7, 0x3e, 0x80, 0x50, 0x47, 0xc0,

    /* U+0068 "h" */
    0x80, 0x80, 0x80, 0x80, 0xbc, 0xc2, 0x81, 0x81,
    0x81, 0x81, 0x81, 0x81, 0x81,

    /* U+0069 "i" */
    0x8f, 0xf8,

    /* U+006A "j" */
    0x10, 0x0, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1e,

    /* U+006B "k" */
    0x80, 0x80, 0x80, 0x80, 0x82, 0x8c, 0x98, 0xb0,
    0xf0, 0xc8, 0x8c, 0x86, 0x82,

    /* U+006C "l" */
    0xff, 0xf8,

    /* U+006D "m" */
    0xbc, 0xf6, 0x38, 0xe0, 0x83, 0x4, 0x18, 0x20,
    0xc1, 0x6, 0x8, 0x30, 0x41, 0x82, 0x8,

    /* U+006E "n" */
    0xbc, 0xc2, 0x81, 0x81, 0x81, 0x81, 0x81, 0x81,
    0x81,

    /* U+006F "o" */
    0x3c, 0x42, 0xc1, 0x81, 0x81, 0x81, 0x81, 0x42,
    0x3c,

    /* U+0070 "p" */
    0xbc, 0xc2, 0xc3, 0x81, 0x81, 0x81, 0x83, 0xc2,
    0xbc, 0x80, 0x80, 0x80,

    /* U+0071 "q" */
    0x3d, 0x43, 0xc1, 0x81, 0x81, 0x81, 0x81, 0x43,
    0x3d, 0x1, 0x1, 0x1,

    /* U+0072 "r" */
    0xbc, 0x88, 0x88, 0x88, 0x80,

    /* U+0073 "s" */
    0x7d, 0x82, 0x6, 0x7, 0x80, 0xc0, 0xc1, 0x7c,

    /* U+0074 "t" */
    0x20, 0x8f, 0x88, 0x20, 0x82, 0x8, 0x20, 0x81,
    0x80,

    /* U+0075 "u" */
    0x81, 0x81, 0x81, 0x81, 0x81, 0x81, 0x81, 0x43,
    0x3d,

    /* U+0076 "v" */
    0x81, 0x20, 0x90, 0xcc, 0x42, 0x21, 0x20, 0x50,
    0x38, 0x8, 0x0,

    /* U+0077 "w" */
    0x83, 0x5, 0xc, 0x24, 0x30, 0x91, 0x22, 0x24,
    0x90, 0x92, 0x42, 0x85, 0x6, 0x18, 0x18, 0x20,

    /* U+0078 "x" */
    0x43, 0x22, 0x34, 0x1c, 0x8, 0x1c, 0x24, 0x62,
    0x41,

    /* U+0079 "y" */
    0x81, 0x20, 0x90, 0xc4, 0x42, 0x21, 0xa0, 0x50,
    0x30, 0x8, 0xc, 0x4, 0x1c, 0x0,

    /* U+007A "z" */
    0xfe, 0x8, 0x30, 0x41, 0x4, 0x18, 0x20, 0xfe,

    /* U+007B "{" */
    0x19, 0x8, 0x42, 0x10, 0x84, 0xc1, 0x8, 0x42,
    0x10, 0x83,

    /* U+007C "|" */
    0xff, 0xff,

    /* U+007D "}" */
    0xc1, 0x8, 0x42, 0x10, 0x84, 0x19, 0x8, 0x42,
    0x10, 0x98,

    /* U+007E "~" */
    0x63, 0x26, 0x30,

    /* U+2022 "•" */
    0xf0
};


/*---------------------
 *  GLYPH DESCRIPTION
 *--------------------*/

static const lv_font_fmt_txt_glyph_dsc_t glyph_dsc[] = {
    {.bitmap_index = 0, .adv_w = 0, .box_w = 0, .box_h = 0, .ofs_x = 0, .ofs_y = 0} /* id = 0 reserved */,
    {.bitmap_index = 0, .adv_w = 67, .box_w = 1, .box_h = 1, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 1, .adv_w = 67, .box_w = 1, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 3, .adv_w = 95, .box_w = 4, .box_h = 4, .ofs_x = 1, .ofs_y = 8},
    {.bitmap_index = 5, .adv_w = 178, .box_w = 11, .box_h = 12, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 22, .adv_w = 157, .box_w = 8, .box_h = 16, .ofs_x = 1, .ofs_y = -2},
    {.bitmap_index = 38, .adv_w = 212, .box_w = 12, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 56, .adv_w = 171, .box_w = 10, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 71, .adv_w = 52, .box_w = 1, .box_h = 4, .ofs_x = 1, .ofs_y = 8},
    {.bitmap_index = 72, .adv_w = 84, .box_w = 3, .box_h = 16, .ofs_x = 2, .ofs_y = -3},
    {.bitmap_index = 78, .adv_w = 84, .box_w = 3, .box_h = 16, .ofs_x = 0, .ofs_y = -3},
    {.bitmap_index = 84, .adv_w = 99, .box_w = 5, .box_h = 6, .ofs_x = 1, .ofs_y = 7},
    {.bitmap_index = 88, .adv_w = 147, .box_w = 7, .box_h = 7, .ofs_x = 1, .ofs_y = 2},
    {.bitmap_index = 95, .adv_w = 54, .box_w = 1, .box_h = 4, .ofs_x = 1, .ofs_y = -2},
    {.bitmap_index = 96, .adv_w = 98, .box_w = 4, .box_h = 1, .ofs_x = 1, .ofs_y = 4},
    {.bitmap_index = 97, .adv_w = 54, .box_w = 1, .box_h = 2, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 98, .adv_w = 86, .box_w = 6, .box_h = 16, .ofs_x = 0, .ofs_y = -2},
    {.bitmap_index = 110, .adv_w = 169, .box_w = 9, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 124, .adv_w = 92, .box_w = 4, .box_h = 12, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 130, .adv_w = 145, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 142, .adv_w = 144, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 154, .adv_w = 169, .box_w = 10, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 169, .adv_w = 145, .box_w = 8, .box_h = 12, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 181, .adv_w = 156, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 193, .adv_w = 151, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 205, .adv_w = 163, .box_w = 9, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 219, .adv_w = 156, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 231, .adv_w = 54, .box_w = 1, .box_h = 9, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 233, .adv_w = 54, .box_w = 1, .box_h = 11, .ofs_x = 1, .ofs_y = -2},
    {.bitmap_index = 235, .adv_w = 147, .box_w = 7, .box_h = 7, .ofs_x = 1, .ofs_y = 2},
    {.bitmap_index = 242, .adv_w = 147, .box_w = 7, .box_h = 5, .ofs_x = 1, .ofs_y = 3},
    {.bitmap_index = 247, .adv_w = 147, .box_w = 7, .box_h = 7, .ofs_x = 1, .ofs_y = 2},
    {.bitmap_index = 254, .adv_w = 145, .box_w = 7, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 265, .adv_w = 264, .box_w = 15, .box_h = 15, .ofs_x = 1, .ofs_y = -3},
    {.bitmap_index = 294, .adv_w = 184, .box_w = 11, .box_h = 12, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 311, .adv_w = 193, .box_w = 9, .box_h = 12, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 325, .adv_w = 182, .box_w = 10, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 340, .adv_w = 211, .box_w = 10, .box_h = 12, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 355, .adv_w = 171, .box_w = 8, .box_h = 12, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 367, .adv_w = 162, .box_w = 7, .box_h = 12, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 378, .adv_w = 198, .box_w = 10, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 393, .adv_w = 208, .box_w = 9, .box_h = 12, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 407, .adv_w = 77, .box_w = 1, .box_h = 12, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 409, .adv_w = 128, .box_w = 6, .box_h = 12, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 418, .adv_w = 182, .box_w = 9, .box_h = 12, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 432, .adv_w = 151, .box_w = 7, .box_h = 12, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 443, .adv_w = 244, .box_w = 12, .box_h = 12, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 461, .adv_w = 208, .box_w = 9, .box_h = 12, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 475, .adv_w = 215, .box_w = 12, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 493, .adv_w = 184, .box_w = 9, .box_h = 12, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 507, .adv_w = 215, .box_w = 13, .box_h = 14, .ofs_x = 1, .ofs_y = -2},
    {.bitmap_index = 530, .adv_w = 185, .box_w = 9, .box_h = 12, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 544, .adv_w = 157, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 556, .adv_w = 147, .box_w = 9, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 570, .adv_w = 203, .box_w = 9, .box_h = 12, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 584, .adv_w = 179, .box_w = 11, .box_h = 12, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 601, .adv_w = 284, .box_w = 16, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 625, .adv_w = 168, .box_w = 10, .box_h = 12, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 640, .adv_w = 163, .box_w = 9, .box_h = 12, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 654, .adv_w = 167, .box_w = 9, .box_h = 12, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 668, .adv_w = 81, .box_w = 3, .box_h = 16, .ofs_x = 2, .ofs_y = -3},
    {.bitmap_index = 674, .adv_w = 86, .box_w = 7, .box_h = 16, .ofs_x = -1, .ofs_y = -2},
    {.bitmap_index = 688, .adv_w = 81, .box_w = 3, .box_h = 16, .ofs_x = 0, .ofs_y = -3},
    {.bitmap_index = 694, .adv_w = 147, .box_w = 7, .box_h = 7, .ofs_x = 1, .ofs_y = 2},
    {.bitmap_index = 701, .adv_w = 128, .box_w = 8, .box_h = 1, .ofs_x = 0, .ofs_y = -1},
    {.bitmap_index = 702, .adv_w = 154, .box_w = 4, .box_h = 2, .ofs_x = 2, .ofs_y = 10},
    {.bitmap_index = 703, .adv_w = 151, .box_w = 7, .box_h = 9, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 711, .adv_w = 174, .box_w = 8, .box_h = 13, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 724, .adv_w = 144, .box_w = 7, .box_h = 9, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 732, .adv_w = 174, .box_w = 8, .box_h = 13, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 745, .adv_w = 155, .box_w = 8, .box_h = 9, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 754, .adv_w = 87, .box_w = 6, .box_h = 13, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 764, .adv_w = 176, .box_w = 9, .box_h = 12, .ofs_x = 1, .ofs_y = -3},
    {.bitmap_index = 778, .adv_w = 173, .box_w = 8, .box_h = 13, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 791, .adv_w = 69, .box_w = 1, .box_h = 13, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 793, .adv_w = 70, .box_w = 4, .box_h = 16, .ofs_x = -2, .ofs_y = -3},
    {.bitmap_index = 801, .adv_w = 153, .box_w = 8, .box_h = 13, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 814, .adv_w = 69, .box_w = 1, .box_h = 13, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 816, .adv_w = 272, .box_w = 13, .box_h = 9, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 831, .adv_w = 173, .box_w = 8, .box_h = 9, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 840, .adv_w = 161, .box_w = 8, .box_h = 9, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 849, .adv_w = 174, .box_w = 8, .box_h = 12, .ofs_x = 2, .ofs_y = -3},
    {.bitmap_index = 861, .adv_w = 174, .box_w = 8, .box_h = 12, .ofs_x = 1, .ofs_y = -3},
    {.bitmap_index = 873, .adv_w = 103, .box_w = 4, .box_h = 9, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 878, .adv_w = 125, .box_w = 7, .box_h = 9, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 886, .adv_w = 104, .box_w = 6, .box_h = 11, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 895, .adv_w = 172, .box_w = 8, .box_h = 9, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 904, .adv_w = 139, .box_w = 9, .box_h = 9, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 915, .adv_w = 225, .box_w = 14, .box_h = 9, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 931, .adv_w = 137, .box_w = 8, .box_h = 9, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 940, .adv_w = 139, .box_w = 9, .box_h = 12, .ofs_x = 0, .ofs_y = -3},
    {.bitmap_index = 954, .adv_w = 131, .box_w = 7, .box_h = 9, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 962, .adv_w = 86, .box_w = 5, .box_h = 16, .ofs_x = 0, .ofs_y = -3},
    {.bitmap_index = 972, .adv_w = 76, .box_w = 1, .box_h = 16, .ofs_x = 2, .ofs_y = -3},
    {.bitmap_index = 974, .adv_w = 86, .box_w = 5, .box_h = 16, .ofs_x = 0, .ofs_y = -3},
    {.bitmap_index = 984, .adv_w = 147, .box_w = 7, .box_h = 3, .ofs_x = 1, .ofs_y = 5},
    {.bitmap_index = 987, .adv_w = 76, .box_w = 2, .box_h = 2, .ofs_x = 1, .ofs_y = 3}
};

/*---------------------
 *  CHARACTER MAPPING
 *--------------------*/



/*Collect the unicode lists and glyph_id offsets*/
static const lv_font_fmt_txt_cmap_t cmaps[] =
{
    {
        .range_start = 32, .range_length = 95, .glyph_id_start = 1,
        .unicode_list = NULL, .glyph_id_ofs_list = NULL, .list_length = 0, .type = LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY
    },
    {
        .range_start = 8226, .range_length = 1, .glyph_id_start = 96,
        .unicode_list = NULL, .glyph_id_ofs_list = NULL, .list_length = 0, .type = LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY
    }
};

/*-----------------
 *    KERNING
 *----------------*/


/*Map glyph_ids to kern left classes*/
static const uint8_t kern_left_class_mapping[] =
{
    0, 0, 1, 2, 0, 3, 4, 5,
    2, 6, 0, 7, 8, 9, 8, 9,
    10, 11, 0, 12, 13, 14, 15, 16,
    17, 18, 11, 19, 19, 0, 0, 0,
    20, 21, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 22, 23, 0, 0,
    24, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 22, 0, 0, 8,
    8
};

/*Map glyph_ids to kern right classes*/
static const uint8_t kern_right_class_mapping[] =
{
    0, 0, 1, 2, 0, 3, 4, 5,
    2, 0, 6, 7, 8, 9, 8, 9,
    10, 11, 12, 13, 14, 15, 16, 11,
    17, 18, 19, 20, 20, 0, 0, 0,
    21, 22, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 23, 24, 25, 0,
    26, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 25, 8,
    8
};

/*Kern values between classes*/
static const int8_t kern_class_values[] =
{
    0, 0, 0, 0, 0, 0, 2, 0,
    0, 0, 0, 3, 0, 0, 0, 0,
    2, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 12, 0, 7, -6, 0,
    5, 0, -14, -15, 2, 12, 6, 5,
    -10, 2, 14, 1, 12, 3, 9, -4,
    0, 15, 1, -2, 0, -8, 0, 0,
    0, 0, -5, 5, 5, 0, 0, -3,
    0, -2, 3, 0, -3, 0, -3, -1,
    -5, 0, 0, -3, 0, -5, 0, -7,
    0, -30, 0, -5, -13, 5, 8, 0,
    0, -5, 3, 3, 9, 5, -5, 5,
    0, 0, -15, 0, 0, -10, 0, 0,
    -3, -14, 0, -10, -2, 0, -8, 0,
    1, 11, 0, -8, -1, 0, 0, 0,
    -5, 0, 0, -2, -20, 0, 0, -20,
    -1, 12, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 8, 0, 3, 0, 0,
    -5, 0, 0, 0, 0, 0, 0, 0,
    0, 9, 1, 0, 2, 5, 3, 8,
    -3, 0, 5, -3, -8, -36, 2, 7,
    5, 1, -4, 0, 10, 0, 9, 0,
    9, 0, 0, 0, 0, -3, 0, 0,
    -5, -10, 0, 0, -3, 0, -2, 0,
    2, -4, -3, -5, 2, 0, -3, 0,
    0, 0, -10, 2, 0, -17, 0, 0,
    0, -14, 3, -16, 0, 0, -8, -2,
    0, 26, -3, -3, 3, 3, -3, 0,
    -3, 3, 0, 0, -13, -5, 0, -25,
    0, 3, 0, 15, -5, 0, -10, 8,
    0, -17, -25, -17, -5, 8, 0, 0,
    -17, 0, 4, -6, 0, -4, 0, -5,
    0, 8, 8, -32, 0, 2, 0, 0,
    0, 0, 2, 2, -3, -5, 0, 0,
    0, -3, 0, 0, -2, 0, 0, 0,
    -5, 0, 0, -5, 0, -5, 0, 0,
    0, 3, -2, 0, 0, -2, 3, 3,
    -1, 0, 0, 0, -6, 0, -1, 0,
    0, 0, 0, 0, 0, -2, 0, 8,
    0, -3, 0, -3, 0, 0, 0, 0,
    0, 0, 0, 0, -1, -1, 0, -3,
    -3, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, -8, -2, -8, 5, 0,
    -5, 3, 5, 7, 0, -6, -1, -4,
    0, -1, -13, 3, -2, 2, -13, 3,
    0, -13, 0, 5, 0, 0, 0, -3,
    0, 0, -3, 0, 0, 0, 0, 0,
    -1, -1, 0, -1, -4, 0, 0, 0,
    0, 0, 0, -3, 0, 0, 0, -2,
    0, -5, 3, 0, -4, 1, 3, 3,
    0, 0, 0, 0, 0, 0, -2, 0,
    0, 0, 0, 0, 0, 0, 0, 0,
    0, 8, -2, 0, -9, 0, 7, -13,
    -14, -11, -5, 3, 0, -2, -17, -5,
    0, -5, 0, -5, 4, -5, 0, 3,
    -1, -8, 0, 1, 0, -3, 0, 0,
    2, 0, 3, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, -3, 0,
    0, -8, 0, 0, 0, 3, 0, 0,
    0, 0, 0, 0, 0, 12, 0, 0,
    0, 0, 0, 0, 2, 0, 0, 0,
    -3, 0, 0, -4, 0, 3, -2, 0,
    0, 0, -6, 0, 4, 0, -13, -8,
    0, 0, 0, -4, -13, 0, 0, -3,
    3, 0, -12, 0, -5, 0, 0, -5,
    0, -4, 0, 0, 0, 4, 0, 2,
    -5, -5, 0, -3, -3, -3, 0, 0,
    0, 0, 0, 0, -8, 0, 0, -5,
    1, -8, 0, 1, 0, 0, 0, 1,
    0, -3, 0, 9, 0, 4, 0, 0,
    -3, 0, 5, 0, 0, 0, 1, 0,
    0, 8, 0, 6, 0, -15, 0, -3,
    5, 8, -36, 0, 26, 4, -5, -5,
    3, 3, -2, 0, -13, 0, 0, 12,
    -15, -5, 0, -17, 9, 36, 0, -2,
    5, -7, 0, 0, -3, 0, 3, 34,
    -5, -2, 9, 7, -7, 3, 0, 0,
    3, 3, -3, -8, 0, -33, 6, 0
};


/*Collect the kern class' data in one place*/
static const lv_font_fmt_txt_kern_classes_t kern_classes =
{
    .class_pair_values   = kern_class_values,
    .left_class_mapping  = kern_left_class_mapping,
    .right_class_mapping = kern_right_class_mapping,
    .left_class_cnt      = 24,
    .right_class_cnt     = 26,
};

/*--------------------
 *  ALL CUSTOM DATA
 *--------------------*/

#if LVGL_VERSION_MAJOR == 8
/*Store all the custom data of the font*/
static  lv_font_fmt_txt_glyph_cache_t cache;
#endif

#if LVGL_VERSION_MAJOR >= 8
static const lv_font_fmt_txt_dsc_t font_dsc = {
#else
static lv_font_fmt_txt_dsc_t font_dsc = {
#endif
    .glyph_bitmap = glyph_bitmap,
    .glyph_dsc = glyph_dsc,
    .cmaps = cmaps,
    .kern_dsc = &kern_classes,
    .kern_scale = 16,
    .cmap_num = 2,
    .bpp = 1,
    .kern_classes = 1,
    .bitmap_format = 0,
#if LVGL_VERSION_MAJOR == 8
    .cache = &cache
#endif

};



/*-----------------
 *  PUBLIC FONT
 *----------------*/

/*Initialize a public general font descriptor*/
#if LVGL_VERSION_MAJOR >= 8
const lv_font_t montserrat_16_1bpp = {
#else
lv_font_t montserrat_16_1bpp = {
#endif
    .get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt,    /*Function pointer to get glyph's data*/
    .get_glyph_bitmap = lv_font_get_bitmap_fmt_txt,    /*Function pointer to get glyph's bitmap*/
    .line_height = 17,          /*The maximum line height required by the font*/
    .base_line = 3,             /*Baseline measured from the bottom of the line*/
#if !(LVGL_VERSION_MAJOR == 6 && LVGL_VERSION_MINOR == 0)
    .subpx = LV_FONT_SUBPX_NONE,
#endif
#if LV_VERSION_CHECK(7, 4, 0) || LVGL_VERSION_MAJOR >= 8
    .underline_position = -2,
    .underline_thickness = 1,
#endif
    // .static_bitmap = 0,
    .dsc = &font_dsc,          /*The custom font data. Will be accessed by `get_glyph_bitmap/dsc` */
#if LV_VERSION_CHECK(8, 2, 0) || LVGL_VERSION_MAJOR >= 9
    .fallback = NULL,
#endif
    .user_data = NULL,
};



#endif /*#if MONTSERRAT_16_1BPP*/
