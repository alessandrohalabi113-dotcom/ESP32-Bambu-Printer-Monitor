/**
 * Printer Monitor - LVGL 8.3.10 configuration
 *
 * INSTALL: copy this file to   Documents/Arduino/libraries/lv_conf.h
 *          (the folder that CONTAINS the "lvgl" folder - NOT inside it).
 *
 * Only the settings that differ from LVGL's defaults, or that this project depends on, are listed. LVGL's
 * src/lv_conf_internal.h supplies the default for everything else; lvgl/lv_conf_template.h describes every option.
 */
#ifndef LV_CONF_H
#define LV_CONF_H

#include <stdint.h>

/* The panel takes RGB565, most significant byte first. */
#define LV_COLOR_DEPTH 16
#define LV_COLOR_16_SWAP 1

/* Use the normal heap instead of a fixed pool inside LVGL. */
#define LV_MEM_CUSTOM 1
#define LV_MEM_CUSTOM_INCLUDE <stdlib.h>
#define LV_MEM_CUSTOM_ALLOC   malloc
#define LV_MEM_CUSTOM_FREE    free
#define LV_MEM_CUSTOM_REALLOC realloc

/* Take the time from millis(), so nothing has to call lv_tick_inc(). */
#define LV_TICK_CUSTOM 1
#define LV_TICK_CUSTOM_INCLUDE "Arduino.h"
#define LV_TICK_CUSTOM_SYS_TIME_EXPR (millis())

/* Redraw and read the touch panel often enough for a smooth swipe. */
#define LV_DISP_DEF_REFR_PERIOD 20   /* ms */
#define LV_INDEV_DEF_READ_PERIOD 15  /* ms */

/* The font sizes ui_pages.cpp uses. */
#define LV_FONT_MONTSERRAT_12 1
#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_16 1
#define LV_FONT_MONTSERRAT_20 1
#define LV_FONT_MONTSERRAT_28 1
#define LV_FONT_MONTSERRAT_40 1
#define LV_FONT_DEFAULT &lv_font_montserrat_14

#endif /* LV_CONF_H */
