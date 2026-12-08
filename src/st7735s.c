#include "st7735s.h"

#include "rick_frames.h"

#include <stdint.h>

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_lcd_panel_commands.h"
#include "esp_lcd_panel_io.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define ST7735S_PIN_SCLK GPIO_NUM_12
#define ST7735S_PIN_MOSI GPIO_NUM_11
#define ST7735S_PIN_CS   GPIO_NUM_10
#define ST7735S_PIN_DC   GPIO_NUM_14
#define ST7735S_PIN_RST  GPIO_NUM_9
#define ST7735S_PIN_BL   GPIO_NUM_8
#define ST7735S_BL_ON    1

#define ST7735S_WIDTH    80
#define ST7735S_HEIGHT   160
#define ST7735S_X_GAP    26
#define ST7735S_Y_GAP    1

#define ST7735S_SPI_HOST SPI2_HOST
#define ST7735S_PCLK_HZ  (10 * 1000 * 1000)

#define ST7735S_FRMCTR1  0xB1
#define ST7735S_FRMCTR2  0xB2
#define ST7735S_FRMCTR3  0xB3
#define ST7735S_INVCTR   0xB4
#define ST7735S_PWCTR1   0xC0
#define ST7735S_PWCTR2   0xC1
#define ST7735S_PWCTR3   0xC2
#define ST7735S_PWCTR4   0xC3
#define ST7735S_PWCTR5   0xC4
#define ST7735S_VMCTR1   0xC5
#define ST7735S_GMCTRP1  0xE0
#define ST7735S_GMCTRN1  0xE1

static const char *TAG = "st7735s";

static esp_err_t tx(esp_lcd_panel_io_handle_t io, int cmd, const void *data, size_t len, int delay_ms) {
  esp_err_t err = esp_lcd_panel_io_tx_param(io, cmd, data, len);
  if (err == ESP_OK && delay_ms > 0) {
    vTaskDelay(pdMS_TO_TICKS(delay_ms));
  }
  return err;
}

static esp_err_t st7735s_hw_reset(void) {
  gpio_config_t cfg = {
      .pin_bit_mask = 1ULL << ST7735S_PIN_RST,
      .mode = GPIO_MODE_OUTPUT,
  };
  esp_err_t err = gpio_config(&cfg);
  if (err != ESP_OK) {
    return err;
  }
  gpio_set_level(ST7735S_PIN_RST, 0);
  vTaskDelay(pdMS_TO_TICKS(10));
  gpio_set_level(ST7735S_PIN_RST, 1);
  vTaskDelay(pdMS_TO_TICKS(120));
  return ESP_OK;
}

static esp_err_t st7735s_backlight_init(void) {
  const gpio_config_t cfg = {
      .pin_bit_mask = 1ULL << ST7735S_PIN_BL,
      .mode = GPIO_MODE_OUTPUT,
  };
  return gpio_config(&cfg);
}

static esp_err_t st7735s_controller_init(esp_lcd_panel_io_handle_t io) {
  const uint8_t madctl = LCD_CMD_MX_BIT | LCD_CMD_MY_BIT | LCD_CMD_BGR_BIT;

  ESP_RETURN_ON_ERROR(tx(io, LCD_CMD_SWRESET, NULL, 0, 150), TAG, "SWRESET");
  ESP_RETURN_ON_ERROR(tx(io, LCD_CMD_SLPOUT, NULL, 0, 150), TAG, "SLPOUT");
  ESP_RETURN_ON_ERROR(tx(io, ST7735S_FRMCTR1, (uint8_t[]){0x01, 0x2C, 0x2D}, 3, 0), TAG, "FRMCTR1");
  ESP_RETURN_ON_ERROR(tx(io, ST7735S_FRMCTR2, (uint8_t[]){0x01, 0x2C, 0x2D}, 3, 0), TAG, "FRMCTR2");
  ESP_RETURN_ON_ERROR(tx(io, ST7735S_FRMCTR3, (uint8_t[]){0x01, 0x2C, 0x2D, 0x01, 0x2C, 0x2D}, 6, 0), TAG, "FRMCTR3");
  ESP_RETURN_ON_ERROR(tx(io, ST7735S_INVCTR, (uint8_t[]){0x07}, 1, 0), TAG, "INVCTR");
  ESP_RETURN_ON_ERROR(tx(io, ST7735S_PWCTR1, (uint8_t[]){0xA2, 0x02, 0x84}, 3, 0), TAG, "PWCTR1");
  ESP_RETURN_ON_ERROR(tx(io, ST7735S_PWCTR2, (uint8_t[]){0xC5}, 1, 0), TAG, "PWCTR2");
  ESP_RETURN_ON_ERROR(tx(io, ST7735S_PWCTR3, (uint8_t[]){0x0A, 0x00}, 2, 0), TAG, "PWCTR3");
  ESP_RETURN_ON_ERROR(tx(io, ST7735S_PWCTR4, (uint8_t[]){0x8A, 0x2A}, 2, 0), TAG, "PWCTR4");
  ESP_RETURN_ON_ERROR(tx(io, ST7735S_PWCTR5, (uint8_t[]){0x8A, 0xEE}, 2, 0), TAG, "PWCTR5");
  ESP_RETURN_ON_ERROR(tx(io, ST7735S_VMCTR1, (uint8_t[]){0x0E}, 1, 0), TAG, "VMCTR1");
  ESP_RETURN_ON_ERROR(tx(io, LCD_CMD_INVON, NULL, 0, 0), TAG, "INVON");
  ESP_RETURN_ON_ERROR(tx(io, LCD_CMD_MADCTL, &madctl, 1, 0), TAG, "MADCTL");
  ESP_RETURN_ON_ERROR(tx(io, LCD_CMD_COLMOD, (uint8_t[]){0x05}, 1, 0), TAG, "COLMOD");
  ESP_RETURN_ON_ERROR(tx(io, ST7735S_GMCTRP1,
                         (uint8_t[]){0x02, 0x1C, 0x07, 0x12, 0x37, 0x32, 0x29, 0x2D, 0x29, 0x25, 0x2B, 0x39, 0x00, 0x01,
                                     0x03, 0x10},
                         16, 0),
                      TAG, "GMCTRP1");
  ESP_RETURN_ON_ERROR(tx(io, ST7735S_GMCTRN1,
                         (uint8_t[]){0x03, 0x1D, 0x07, 0x06, 0x2E, 0x2C, 0x29, 0x2D, 0x2E, 0x2E, 0x37, 0x3F, 0x00, 0x00,
                                     0x02, 0x10},
                         16, 0),
                      TAG, "GMCTRN1");
  ESP_RETURN_ON_ERROR(tx(io, LCD_CMD_NORON, NULL, 0, 10), TAG, "NORON");
  ESP_RETURN_ON_ERROR(tx(io, LCD_CMD_DISPON, NULL, 0, 100), TAG, "DISPON");
  return ESP_OK;
}

static esp_err_t st7735s_window(esp_lcd_panel_io_handle_t io, int x, int y, int w, int h) {
  const int x0 = x + ST7735S_X_GAP;
  const int y0 = y + ST7735S_Y_GAP;
  const int x1 = x0 + w - 1;
  const int y1 = y0 + h - 1;
  const uint8_t caset[] = {(uint8_t)(x0 >> 8), (uint8_t)x0, (uint8_t)(x1 >> 8), (uint8_t)x1};
  const uint8_t raset[] = {(uint8_t)(y0 >> 8), (uint8_t)y0, (uint8_t)(y1 >> 8), (uint8_t)y1};

  ESP_RETURN_ON_ERROR(esp_lcd_panel_io_tx_param(io, LCD_CMD_CASET, caset, sizeof(caset)), TAG, "CASET");
  ESP_RETURN_ON_ERROR(esp_lcd_panel_io_tx_param(io, LCD_CMD_RASET, raset, sizeof(raset)), TAG, "RASET");
  return ESP_OK;
}

#define RGB565(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))

static uint16_t s_fb[ST7735S_WIDTH * ST7735S_HEIGHT];
static uint8_t *s_line;
static esp_lcd_panel_io_handle_t s_io;

static void fb_px(int x, int y, uint16_t color) {
  if ((unsigned)x < ST7735S_WIDTH && (unsigned)y < ST7735S_HEIGHT) {
    s_fb[y * ST7735S_WIDTH + x] = color;
  }
}

static void fb_fill(uint16_t color) {
  for (int i = 0; i < ST7735S_WIDTH * ST7735S_HEIGHT; ++i) {
    s_fb[i] = color;
  }
}

static const uint16_t k_shade[9] = {
    RGB565(248, 240, 224), RGB565(220, 210, 190), RGB565(190, 178, 156), RGB565(156, 142, 120), RGB565(120, 108, 90),
    RGB565(86, 74, 60),    RGB565(56, 46, 38),    RGB565(32, 26, 22),    RGB565(12, 10, 14),
};

/* 90° clockwise, then the largest integer scale that fits 80x160. */
#define RICK_SCALE 2
#define RICK_VIEW_W (RICK_FRAME_H * RICK_SCALE)
#define RICK_VIEW_H (RICK_FRAME_W * RICK_SCALE)

static void draw_rick(int frame) {
  const int ox = (ST7735S_WIDTH - RICK_VIEW_W) / 2;
  const int oy = (ST7735S_HEIGHT - RICK_VIEW_H) / 2;
  const uint8_t *src = rick_frames + (frame * RICK_FRAME_W * RICK_FRAME_H) / 2;
  int pixel = 0;

  for (int y = 0; y < RICK_FRAME_H; ++y) {
    for (int x = 0; x < RICK_FRAME_W; ++x) {
      const uint8_t byte = src[pixel >> 1];
      const int shade = (pixel & 1) ? (byte & 0x0f) : (byte >> 4);
      const int rx = ox + (RICK_FRAME_H - 1 - y) * RICK_SCALE;
      const int ry = oy + x * RICK_SCALE;
      const uint16_t color = k_shade[shade];
      for (int dy = 0; dy < RICK_SCALE; ++dy) {
        for (int dx = 0; dx < RICK_SCALE; ++dx) {
          fb_px(rx + dx, ry + dy, color);
        }
      }
      ++pixel;
    }
  }
}

static esp_err_t st7735s_flush(esp_lcd_panel_io_handle_t io, int y_start, int height) {
  for (int y = y_start; y < y_start + height; ++y) {
    const uint16_t *row = &s_fb[y * ST7735S_WIDTH];
    for (int x = 0; x < ST7735S_WIDTH; ++x) {
      s_line[x * 2] = (uint8_t)(row[x] >> 8);
      s_line[x * 2 + 1] = (uint8_t)row[x];
    }
    esp_err_t err = st7735s_window(io, 0, y, ST7735S_WIDTH, 1);
    if (err == ESP_OK) {
      err = esp_lcd_panel_io_tx_color(io, LCD_CMD_RAMWR, s_line, ST7735S_WIDTH * sizeof(uint16_t));
    }
    if (err != ESP_OK) {
      esp_lcd_panel_io_tx_param(io, LCD_CMD_NOP, NULL, 0);
      return err;
    }
  }
  return esp_lcd_panel_io_tx_param(io, LCD_CMD_NOP, NULL, 0);
}

static void rick_task(void *arg) {
  int frame = 0;
  const int oy = (ST7735S_HEIGHT - RICK_VIEW_H) / 2;
  (void)arg;
  while (true) {
    draw_rick(frame);
    if (st7735s_flush(s_io, oy, RICK_VIEW_H) != ESP_OK) {
      ESP_LOGE(TAG, "flush failed");
    }
    frame++;
    if (frame >= RICK_FRAME_COUNT) {
      frame = 0;
    }
    vTaskDelay(pdMS_TO_TICKS(70));
  }
}

esp_err_t st7735s_start(void) {
  ESP_RETURN_ON_ERROR(st7735s_backlight_init(), TAG, "backlight");
  gpio_set_level(ST7735S_PIN_BL, 0);

  const spi_bus_config_t buscfg = {
      .mosi_io_num = ST7735S_PIN_MOSI,
      .miso_io_num = GPIO_NUM_NC,
      .sclk_io_num = ST7735S_PIN_SCLK,
      .quadwp_io_num = GPIO_NUM_NC,
      .quadhd_io_num = GPIO_NUM_NC,
      .max_transfer_sz = ST7735S_WIDTH * sizeof(uint16_t),
  };
  ESP_RETURN_ON_ERROR(spi_bus_initialize(ST7735S_SPI_HOST, &buscfg, SPI_DMA_CH_AUTO), TAG, "spi bus");

  const esp_lcd_panel_io_spi_config_t io_config = {
      .cs_gpio_num = ST7735S_PIN_CS,
      .dc_gpio_num = ST7735S_PIN_DC,
      .spi_mode = 0,
      .pclk_hz = ST7735S_PCLK_HZ,
      .trans_queue_depth = 10,
      .lcd_cmd_bits = 8,
      .lcd_param_bits = 8,
  };
  esp_lcd_panel_io_handle_t io = NULL;
  ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_spi(ST7735S_SPI_HOST, &io_config, &io), TAG, "panel io");
  ESP_RETURN_ON_ERROR(st7735s_hw_reset(), TAG, "reset");
  ESP_RETURN_ON_ERROR(st7735s_controller_init(io), TAG, "controller init");

  s_line = spi_bus_dma_memory_alloc(ST7735S_SPI_HOST, ST7735S_WIDTH * sizeof(uint16_t), 0);
  if (s_line == NULL) {
    return ESP_ERR_NO_MEM;
  }
  s_io = io;
  fb_fill(k_shade[0]);
  draw_rick(0);
  ESP_RETURN_ON_ERROR(st7735s_flush(io, 0, ST7735S_HEIGHT), TAG, "flush");
  gpio_set_level(ST7735S_PIN_BL, ST7735S_BL_ON);
  if (xTaskCreate(rick_task, "rick", 4096, NULL, 5, NULL) != pdPASS) {
    return ESP_ERR_NO_MEM;
  }

  ESP_LOGI(TAG, "IPS ST7735S %dx%d, SCK=%d MOSI=%d CS=%d DC=%d RST=%d BL=%d", ST7735S_WIDTH, ST7735S_HEIGHT,
           ST7735S_PIN_SCLK, ST7735S_PIN_MOSI, ST7735S_PIN_CS, ST7735S_PIN_DC, ST7735S_PIN_RST, ST7735S_PIN_BL);
  return ESP_OK;
}
