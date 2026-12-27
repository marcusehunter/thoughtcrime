/* SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 */
/* Minimal LVGL 9.6.x configuration for Thoughtcrime (tpd). */
#ifndef LV_CONF_H
#define LV_CONF_H

#define LV_COLOR_FORMAT_DEFAULT LV_COLOR_FORMAT_XRGB8888

#define LV_USE_STDLIB_MALLOC  LV_STDLIB_CLIB
#define LV_USE_STDLIB_STRING  LV_STDLIB_CLIB
#define LV_USE_STDLIB_SPRINTF LV_STDLIB_CLIB

#define LV_DEF_REFR_PERIOD 33

#define LV_USE_LOG 0
#define LV_USE_ASSERT_NULL 1
#define LV_USE_ASSERT_MALLOC 1

/* Built-in fonts including wide Unicode fallback. */
#define LV_FONT_MONTSERRAT_12 1
#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_DEJAVU_16_PERSIAN_HEBREW 1
#define LV_FONT_DEFAULT &lv_font_montserrat_14

/* Core widgets only. */
#define LV_USE_LABEL    1
#define LV_USE_BUTTON   1
#define LV_USE_TEXTAREA 1
#define LV_USE_SLIDER   1
#define LV_USE_LINE     0
#define LV_USE_SCALE    0
#define LV_USE_BAR      1

/* Zero C++ / ThorVG / demos / examples. */
#define LV_USE_THORVG_INTERNAL 0
#define LV_USE_THORVG_EXTERNAL 0
#define LV_USE_DEMO_WIDGETS    0
#define LV_USE_DEMO_BENCHMARK  0
#define LV_USE_DEMO_MUSIC      0
#define LV_BUILD_EXAMPLES      0

#define LV_USE_DRAW_SW 1
#define LV_DRAW_SW_SUPPORT_RGB565  0
#define LV_DRAW_SW_SUPPORT_RGB888  1
#define LV_DRAW_SW_SUPPORT_XRGB8888 1
#define LV_DRAW_SW_SUPPORT_ARGB8888 1

#endif /* LV_CONF_H */
