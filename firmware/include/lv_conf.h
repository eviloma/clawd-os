/* LVGL 9.2 configuration for Clawd OS.
 * Shared by the device (env:cyd) and the headless simulator (env:sim).
 * Anything not set here falls back to lv_conf_internal.h defaults. */
#ifndef LV_CONF_H
#define LV_CONF_H

/* No includes here: LVGL also feeds this file to the assembler. */

/* ---- Colour & memory ---- */
#define LV_COLOR_DEPTH 16
#ifdef CLAWD_SIM
/* Fixed pool in the simulator so it catches out-of-memory early. */
#define LV_USE_STDLIB_MALLOC LV_STDLIB_BUILTIN
#define LV_MEM_SIZE (72U * 1024U)
#else
/* On the device LVGL allocates from the ESP32 heap: a 72 KB static pool does
 * not fit into DRAM .bss next to Wi-Fi. */
#define LV_USE_STDLIB_MALLOC LV_STDLIB_CLIB
#endif
#define LV_USE_STDLIB_STRING LV_STDLIB_BUILTIN
#define LV_USE_STDLIB_SPRINTF LV_STDLIB_BUILTIN
#define LV_MEM_POOL_EXPAND_SIZE 0

/* ---- HAL ---- */
#define LV_DEF_REFR_PERIOD 30
#define LV_DPI_DEF 130
#define LV_USE_OS LV_OS_NONE

/* ---- Drawing ---- */
#define LV_DRAW_BUF_STRIDE_ALIGN 1
#define LV_DRAW_BUF_ALIGN 4
#define LV_DRAW_LAYER_SIMPLE_BUF_SIZE (12 * 1024)
#define LV_USE_DRAW_SW 1
#define LV_DRAW_SW_SUPPORT_RGB565 1
#define LV_DRAW_SW_SUPPORT_RGB565A8 1
#define LV_DRAW_SW_SUPPORT_RGB888 1
#define LV_DRAW_SW_SUPPORT_XRGB8888 0
#define LV_DRAW_SW_SUPPORT_ARGB8888 1
#define LV_DRAW_SW_SUPPORT_L8 1
#define LV_DRAW_SW_SUPPORT_AL88 1
#define LV_DRAW_SW_SUPPORT_A8 1
#define LV_DRAW_SW_SUPPORT_I1 1
#define LV_DRAW_SW_COMPLEX 1
#define LV_DRAW_SW_SHADOW_CACHE_SIZE 0
#define LV_DRAW_SW_CIRCLE_CACHE_SIZE 4

/* ---- Logging / asserts ---- */
#ifdef CLAWD_SIM
#define LV_USE_LOG 1
#ifdef CLAWD_SIM_WINDOW
#define LV_LOG_LEVEL LV_LOG_LEVEL_ERROR /* the mouse leaving the window is not worth a warning */
#else
#define LV_LOG_LEVEL LV_LOG_LEVEL_WARN
#endif
#define LV_LOG_PRINTF 1
#define LV_USE_ASSERT_MALLOC 1
#define LV_USE_ASSERT_OBJ 1
/* fail loudly instead of the default endless loop (out of memory etc.) */
#define LV_ASSERT_HANDLER_INCLUDE <stdlib.h>
#define LV_ASSERT_HANDLER abort();
#else
#define LV_USE_LOG 0
#define LV_USE_ASSERT_MALLOC 1
#endif
#define LV_USE_ASSERT_NULL 1

#define LV_USE_PERF_MONITOR 0
#define LV_USE_MEM_MONITOR 0
#define LV_USE_SYSMON 0

/* ---- Fonts ---- */
#define LV_FONT_MONTSERRAT_12 0
#define LV_FONT_MONTSERRAT_14 1 /* fallback for LV_SYMBOL_* icons */
#define LV_FONT_MONTSERRAT_16 0
#define LV_FONT_MONTSERRAT_20 1 /* bigger symbols (media buttons) */
#define LV_FONT_DEFAULT &lv_font_montserrat_14
#define LV_FONT_CUSTOM_DECLARE                                                                     \
    LV_FONT_DECLARE(clawd_f12) LV_FONT_DECLARE(clawd_f14) LV_FONT_DECLARE(clawd_f16)               \
        LV_FONT_DECLARE(clawd_f20) LV_FONT_DECLARE(clawd_f30) LV_FONT_DECLARE(clawd_f54)           \
            LV_FONT_DECLARE(clawd_hand20)
#define LV_USE_FONT_PLACEHOLDER 1
#define LV_USE_FONT_COMPRESSED 0
#define LV_TXT_ENC LV_TXT_ENC_UTF8
#define LV_TXT_BREAK_CHARS " ,;:)]}"

/* ---- Widgets ---- */
#define LV_WIDGETS_HAS_DEFAULT_VALUE 0
#define LV_USE_ANIMIMG 0
#define LV_USE_ARC 1
#define LV_USE_BAR 1
#define LV_USE_BUTTON 1
#define LV_USE_BUTTONMATRIX 0
#define LV_USE_CALENDAR 0
#define LV_USE_CANVAS 1 /* needed by LV_USE_QRCODE */
#define LV_USE_CHART 0
#define LV_USE_CHECKBOX 0
#define LV_USE_DROPDOWN 0
#define LV_USE_IMAGE 1
#define LV_USE_IMAGEBUTTON 0
#define LV_USE_KEYBOARD 0
#define LV_USE_LABEL 1
#define LV_LABEL_TEXT_SELECTION 0
#define LV_LABEL_LONG_TXT_HINT 0
#define LV_USE_LED 0
#define LV_USE_LINE 1
#define LV_USE_LIST 0
#define LV_USE_MENU 0
#define LV_USE_MSGBOX 0
#define LV_USE_ROLLER 1
#define LV_USE_SCALE 0
#define LV_USE_SLIDER 1
#define LV_USE_SPAN 0
#define LV_USE_SPINBOX 0
#define LV_USE_SPINNER 0
#define LV_USE_SWITCH 1
#define LV_USE_TEXTAREA 0
#define LV_USE_TABLE 0
#define LV_USE_TABVIEW 0
#define LV_USE_TILEVIEW 0
#define LV_USE_WIN 0
#define LV_USE_LOTTIE 0

/* ---- Themes / layouts ---- */
#define LV_USE_THEME_DEFAULT 0
#define LV_USE_THEME_SIMPLE 0
#define LV_USE_THEME_MONO 0
#define LV_USE_FLEX 1
#define LV_USE_GRID 0

/* ---- Libraries ---- */
#define LV_USE_QRCODE 1
#define LV_USE_TJPGD 1
#define LV_USE_LODEPNG 0
#define LV_USE_BMP 0
#define LV_BIN_DECODER_RAM_LOAD 0

/* File systems: drive 'S' = SD card (device) or a local folder (simulator). */
#ifdef CLAWD_SIM
#define LV_USE_FS_STDIO 1
#define LV_FS_STDIO_LETTER 'S'
#define LV_FS_STDIO_PATH "sim/sdcard" /* simulator: local copy of the SD card */
#define LV_FS_STDIO_CACHE_SIZE 0
#else
#define LV_USE_FS_ARDUINO_SD 1
#define LV_FS_ARDUINO_SD_LETTER 'S'
#define LV_FS_ARDUINO_SD_PATH ""
#endif

/* Interactive simulator window (env:sim_window) */
#ifdef CLAWD_SIM_WINDOW
#define LV_USE_SDL 1
#define LV_SDL_INCLUDE_PATH <SDL2/SDL.h>
#define LV_SDL_RENDER_MODE LV_DISPLAY_RENDER_MODE_DIRECT
#define LV_SDL_BUF_COUNT 1
#define LV_SDL_FULLSCREEN 0
#define LV_SDL_DIRECT_EXIT 1
#define LV_SDL_MOUSEWHEEL_MODE LV_SDL_MOUSEWHEEL_MODE_ENCODER
#endif

#define LV_USE_SNAPSHOT 0
#define LV_USE_OBSERVER 0
#define LV_USE_SYSMON 0
#define LV_USE_PROFILER 0
#define LV_USE_IME_PINYIN 0
#define LV_USE_FILE_EXPLORER 0
#define LV_BUILD_EXAMPLES 0
#define LV_BUILD_DEMOS 0

#endif /* LV_CONF_H */
