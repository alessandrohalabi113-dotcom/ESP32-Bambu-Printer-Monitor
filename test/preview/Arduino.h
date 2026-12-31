/* Stand-in for the Arduino core on a PC: LVGL only needs millis() from it (libraries_extra/lv_conf.h). */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif
unsigned long millis(void);
#ifdef __cplusplus
}
#endif
