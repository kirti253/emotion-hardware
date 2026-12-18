#include <stdbool.h>
#include <string.h>
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define PIN_SDA 8
#define PIN_SCL 9
#define PIN_BTN 4

static const char *TAG = "face";
static i2c_master_dev_handle_t oled;
static uint8_t fb[1025];   /* byte 0 = I2C data prefix, then 128x64 pixels */

enum { NEUTRAL, HAPPY, SAD, ANGRY, SURPRISED, SLEEPY, WINK, COUNT };

static void px(int x, int y, bool on)
{
    if (x < 0 || x > 127 || y < 0 || y > 63) return;
    uint8_t *b = &fb[1 + x + (y / 8) * 128];
    if (on) *b |= 1 << (y % 8);
    else    *b &= ~(1 << (y % 8));
}

static void ellipse(int cx, int cy, int rx, int ry, bool on)
{
    for (int y = -ry; y <= ry; y++)
        for (int x = -rx; x <= rx; x++)
            if (x * x * ry * ry + y * y * rx * rx <= rx * rx * ry * ry)
                px(cx + x, cy + y, on);
}

/* curve > 0 smiles, curve < 0 frowns */
static void mouth(int cy, int half, int curve)
{
    for (int x = -half; x <= half; x++) {
        int y = cy + curve * (half * half - x * x) / (half * half) - curve / 2;
        for (int t = 0; t < 3; t++) px(64 + x, y + t, true);
    }
}

static void letter_z(int x, int y, int s)
{
    for (int i = 0; i <= s; i++) {
        px(x + i, y, true);
        px(x + i, y + s, true);
        px(x + s - i, y + i, true);
    }
}

/* open: 0 (closed) to 8 (fully open). side: -1 left eye, 1 right eye */
static void eye(int e, int side, int cy, int open)
{
    int cx = 64 + side * 26;
    int rx = 12, ry = 14;

    if (e == SURPRISED) { rx = 15; ry = 17; }
    if (e == SLEEPY) ry = 4;
    if (e == WINK && side == 1) open = 0;

    ry = ry * open / 8;
    if (ry < 2) ry = 2;
    ellipse(cx, cy, rx, ry, true);

    if (e == HAPPY) ellipse(cx, cy + 8, rx + 3, ry, false);

    if (e == ANGRY || e == SAD) {
        for (int x = -rx; x <= rx; x++) {
            int inner = (rx - x * side);        /* larger toward the nose */
            int outer = (rx + x * side);
            int cut = (e == ANGRY ? inner : outer) * 2 / 3;
            for (int y = -ry; y < -ry + cut; y++) px(cx + x, cy + y, false);
        }
    }

    if (e == SURPRISED && open > 4) ellipse(cx, cy, 4, 4, false);
}

static void draw_face(int e, int open, int frame)
{
    memset(fb + 1, 0, 1024);
    int bob = (frame / 15) % 2;          /* gentle breathing motion */
    int cy = 22 + bob;

    eye(e, -1, cy, open);
    eye(e, 1, cy, open);

    switch (e) {
    case NEUTRAL:   mouth(50 + bob, 12, 0); break;
    case HAPPY:     mouth(50 + bob, 20, 10); break;
    case SAD:       mouth(52 + bob, 16, -8); break;
    case ANGRY:     mouth(52 + bob, 14, -5); break;
    case WINK:      mouth(50 + bob, 16, 8); break;
    case SURPRISED:
        ellipse(64, 52 + bob, 7, 9, true);
        ellipse(64, 52 + bob, 4, 6, false);
        break;
    case SLEEPY: {
        int r = 3 + (frame / 8) % 3;     /* breathing mouth */
        ellipse(64, 50, r, r, true);
        int rise = frame % 40;
        letter_z(100, 30 - rise / 2, 5);
        letter_z(112, 18 - rise / 3, 7);
        break;
    }
    }
}

static esp_err_t oled_cmd(uint8_t c)
{
    uint8_t b[2] = {0x00, c};
    return i2c_master_transmit(oled, b, 2, 100);
}

static void oled_flush(void)
{
    const uint8_t window[] = {0x21, 0, 127, 0x22, 0, 7};
    for (int i = 0; i < sizeof(window); i++) oled_cmd(window[i]);
    fb[0] = 0x40;
    i2c_master_transmit(oled, fb, sizeof(fb), 100);
}

static void oled_init(void)
{
    i2c_master_bus_config_t bus_cfg = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = PIN_SDA,
        .scl_io_num = PIN_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    i2c_master_bus_handle_t bus;
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_cfg, &bus));

    uint8_t addr = 0;
    while (!addr) {
        if (i2c_master_probe(bus, 0x3C, 100) == ESP_OK) addr = 0x3C;
        else if (i2c_master_probe(bus, 0x3D, 100) == ESP_OK) addr = 0x3D;
        else {
            ESP_LOGE(TAG, "OLED not found. Check VCC, GND, SDA=%d, SCL=%d", PIN_SDA, PIN_SCL);
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
    }

    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = addr,
        .scl_speed_hz = 400000,
    };
    ESP_ERROR_CHECK(i2c_master_bus_add_device(bus, &dev_cfg, &oled));

    const uint8_t init[] = {
        0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40, 0x8D, 0x14,
        0x20, 0x00, 0xA1, 0xC8, 0xDA, 0x12, 0x81, 0xCF, 0xD9, 0xF1,
        0xDB, 0x40, 0xA4, 0xA6, 0xAF
    };
    for (int i = 0; i < sizeof(init); i++) ESP_ERROR_CHECK(oled_cmd(init[i]));
}

void app_main(void)
{
    gpio_config_t btn = {
        .pin_bit_mask = 1ULL << PIN_BTN,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&btn));
    oled_init();

    int current = NEUTRAL, transition = 0, frame = 0, last = 1;

    while (1) {
        int now = gpio_get_level(PIN_BTN);       /* 30 ms sampling debounces */
        if (last == 1 && now == 0 && transition == 0) transition = 8;
        last = now;

        int open = 8;
        if (transition > 0) {                    /* blink into next face */
            transition--;
            if (transition == 3) {
                current = (current + 1) % COUNT;
                frame = 0;
                ESP_LOGI(TAG, "expression %d", current);
            }
            open = transition >= 4 ? (transition - 4) * 2 : (3 - transition) * 8 / 3;
        } else if (frame % 100 >= 96) {          /* idle blink */
            int k = frame % 100 - 96;
            const int lid[] = {4, 0, 0, 4};
            open = lid[k];
        }

        draw_face(current, open, frame++);
        oled_flush();
        vTaskDelay(pdMS_TO_TICKS(30));
    }
}
