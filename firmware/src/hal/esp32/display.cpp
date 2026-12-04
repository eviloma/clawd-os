#include "display.h"
#define LGFX_USE_V1
#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <lvgl.h>
#include "board.h"

LV_FONT_DECLARE(clawd_f14)

namespace {

class LGFX : public lgfx::LGFX_Device {
#ifdef CLAWD_PANEL_ST7789
    lgfx::Panel_ST7789 panel_;  // CYD "2USB" revision (ESP32-2432S028R with ST7789)
#else
    lgfx::Panel_ILI9341 panel_;
#endif
    lgfx::Bus_SPI bus_;
    lgfx::Light_PWM light_;
    lgfx::Touch_XPT2046 touch_;

public:
    LGFX() {
        {
            auto cfg = bus_.config();
            cfg.spi_host = HSPI_HOST;
            cfg.spi_mode = 0;
            cfg.freq_write = 40000000;
            cfg.freq_read = 16000000;
            cfg.spi_3wire = false;
            cfg.use_lock = true;
            cfg.dma_channel = SPI_DMA_CH_AUTO;
            cfg.pin_sclk = board::TFT_SCLK;
            cfg.pin_mosi = board::TFT_MOSI;
            cfg.pin_miso = board::TFT_MISO;
            cfg.pin_dc = board::TFT_DC;
            bus_.config(cfg);
            panel_.setBus(&bus_);
        }
        {
            auto cfg = panel_.config();
            cfg.pin_cs = board::TFT_CS;
            cfg.pin_rst = -1;
            cfg.pin_busy = -1;
            cfg.panel_width = 240;
            cfg.panel_height = 320;
            cfg.offset_x = 0;
            cfg.offset_y = 0;
            cfg.offset_rotation = 0;
            cfg.dummy_read_pixel = 8;
            cfg.dummy_read_bits = 1;
            cfg.readable = true;
#if defined(CLAWD_PANEL_INVERT) || defined(CLAWD_PANEL_ST7789)
            cfg.invert = true;  // some CYD revisions (ST7789 / "2USB") need this
#else
            cfg.invert = false;
#endif
            cfg.rgb_order = false;
            cfg.dlen_16bit = false;
            cfg.bus_shared = false;
            panel_.config(cfg);
        }
        {
            auto cfg = light_.config();
            cfg.pin_bl = board::TFT_BL;
            cfg.invert = false;
            cfg.freq = 12000;
            cfg.pwm_channel = 7;
            light_.config(cfg);
            panel_.setLight(&light_);
        }
        {
            auto cfg = touch_.config();
            cfg.x_min = 300;
            cfg.x_max = 3900;
            cfg.y_min = 240;
            cfg.y_max = 3800;
            cfg.pin_int = board::TOUCH_IRQ;
            cfg.bus_shared = false;
            cfg.offset_rotation = 0;
            cfg.spi_host = -1;  // software SPI: the touch has its own pins
            cfg.freq = 1000000;
            cfg.pin_sclk = board::TOUCH_SCLK;
            cfg.pin_mosi = board::TOUCH_MOSI;
            cfg.pin_miso = board::TOUCH_MISO;
            cfg.pin_cs = board::TOUCH_CS;
            touch_.config(cfg);
            panel_.setTouch(&touch_);
        }
        setPanel(&panel_);
    }
};

LGFX tft;
constexpr int kBufLines = 20;  // 2 x 12.5 KB: fewer, larger chunks render faster (12 lines: +40 % frame time)
// two partial buffers (DMA) — 2 × 320 × 20 × 2 B = 25 KB
uint16_t *buf1 = nullptr, *buf2 = nullptr;
uint32_t last_touch_ms = 0;
void (*touch_hook)() = nullptr;

void flush_cb(lv_display_t *d, const lv_area_t *a, uint8_t *px) {
    uint32_t w = lv_area_get_width(a), h = lv_area_get_height(a);
    tft.startWrite();
    tft.setAddrWindow(a->x1, a->y1, w, h);
#ifdef CLAWD_QEMU
    tft.writePixels(reinterpret_cast<uint16_t *>(px), w * h, true);  // QEMU: no SPI DMA
#else
    tft.writePixelsDMA(reinterpret_cast<uint16_t *>(px), w * h, true);
    tft.waitDMA();
#endif
    tft.endWrite();
    lv_display_flush_ready(d);
}

void touch_cb(lv_indev_t *, lv_indev_data_t *data) {
    int32_t x, y;
    if (tft.getTouch(&x, &y)) {
        data->state = LV_INDEV_STATE_PRESSED;
        data->point.x = x;
        data->point.y = y;
        last_touch_ms = millis();
        if (touch_hook) touch_hook();
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
    }
}

uint32_t tick_cb() { return millis(); }

}  // namespace

namespace display {

void begin() {
    tft.init();
    // landscape 320×240; 1 drew upside down on the real ESP32-2432S028R (ILI9341)
    tft.setRotation(3);
    tft.setBrightness(180);
    tft.fillScreen(0x18e5);  // bg #1e1e2e in RGB565 (approx.)
    tft.initDMA();

    lv_init();
    lv_tick_set_cb(tick_cb);
    const size_t bytes = 320 * kBufLines * 2;
    buf1 = (uint16_t *)heap_caps_malloc(bytes, MALLOC_CAP_DMA);
    buf2 = (uint16_t *)heap_caps_malloc(bytes, MALLOC_CAP_DMA);
    lv_display_t *disp = lv_display_create(320, 240);
    lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(disp, buf1, buf2, bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(disp, flush_cb);
    // LovyanGFX expects big-endian RGB565 on the wire
    tft.setSwapBytes(true);

    lv_indev_t *ind = lv_indev_create();
    lv_indev_set_type(ind, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(ind, touch_cb);
    // resistive panel: be a bit more forgiving with gestures and long presses
    lv_indev_set_long_press_time(ind, 500);
    lv_indev_set_scroll_limit(ind, 8);
}

void set_brightness(uint8_t pct) {
    if (pct > 100) pct = 100;
    // never fully dark: keep 4 so the screen is findable at night
    tft.setBrightness(4 + pct * 251 / 100);
}

void apply_calibration(const uint16_t cal[8]) {
    bool any = false;
    for (int i = 0; i < 8; i++) any |= cal[i] != 0;
    if (any) tft.setTouchCalibrate(const_cast<uint16_t *>(cal));
}

bool run_calibration(uint16_t out[8]) {
    // Instructions are drawn by LVGL (Cyrillic fonts); LovyanGFX then draws
    // the corner markers on top and waits for the four taps.
    lv_obj_t *msg = lv_obj_create(lv_layer_top());
    lv_obj_set_size(msg, 320, 240);
    lv_obj_set_style_bg_color(msg, lv_color_hex(0x1e1e2e), 0);
    lv_obj_set_style_bg_opa(msg, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(msg, 0, 0);
    lv_obj_t *l = lv_label_create(msg);
    lv_label_set_text(l,
                      "Налаштуємо дотик!\n"
                      "Торкнись по черзі кожного кута,\n"
                      "де з'явиться помаранчева стрілка.");
    lv_obj_set_style_text_color(l, lv_color_hex(0xcdd6f4), 0);
    lv_obj_set_style_text_font(l, &clawd_f14, 0);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(l);
    lv_refr_now(nullptr);
    tft.calibrateTouch(out, 0xd97757u, 0x1e1e2eu, 16);
    lv_obj_delete(msg);
    lv_obj_invalidate(lv_screen_active());
    return true;
}

bool touched_recently(uint32_t ms) { return millis() - last_touch_ms < ms; }
void set_touch_hook(void (*hook)()) { touch_hook = hook; }

}  // namespace display
