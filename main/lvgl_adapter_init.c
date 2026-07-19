/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "lvgl_adapter_init.h"

#include "esp_check.h"
#include "esp_log.h"
#include "esp_lv_adapter.h"
#include "esp_lcd_mipi_dsi.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_jd9366.h"
#include "esp_lcd_touch_jd9366.h"
#include "esp_ldo_regulator.h"
#include "bsp/esp32_p4_function_ev_board.h"

static const char *TAG = "lvgl_adapter_init";

/* JD9366 panel configuration */
#define JD9366_LCD_H_RES  800
#define JD9366_LCD_V_RES  1280
#define JD9366_LCD_RST_GPIO        20  /* Hardware RST — required, panel won't respond to DSI without it */

#define JD9366_MIPI_DSI_PHY_PWR_LDO_CHAN    3
#define JD9366_MIPI_DSI_PHY_PWR_LDO_VOLTAGE_MV  2500

#define LVGL_ADAPTER_BUFFER_HEIGHT 20

static esp_lcd_dsi_bus_handle_t s_mipi_dsi_bus = NULL;

/* No backlight GPIO — screen backlight always on with power.
   Keep empty stubs to avoid link errors from main.cpp call. */
void lvgl_adapter_backlight_on(void) {}
void lvgl_adapter_backlight_off(void) {}

static void enable_dsi_phy_power(void)
{
    esp_ldo_channel_handle_t ldo_mipi_phy = NULL;
    esp_ldo_channel_config_t ldo_mipi_phy_config = {
        .chan_id = JD9366_MIPI_DSI_PHY_PWR_LDO_CHAN,
        .voltage_mv = JD9366_MIPI_DSI_PHY_PWR_LDO_VOLTAGE_MV,
    };
    ESP_ERROR_CHECK(esp_ldo_acquire_channel(&ldo_mipi_phy_config, &ldo_mipi_phy));
    ESP_LOGI(TAG, "MIPI DSI PHY powered on (LDO ch%d, %dmV)",
             JD9366_MIPI_DSI_PHY_PWR_LDO_CHAN, JD9366_MIPI_DSI_PHY_PWR_LDO_VOLTAGE_MV);
}

static void lvgl_adapter_get_resolution(uint32_t *out_hres, uint32_t *out_vres)
{
    if (out_hres) {
        *out_hres = JD9366_LCD_H_RES;
    }
    if (out_vres) {
        *out_vres = JD9366_LCD_V_RES;
    }
}

lv_display_t *lvgl_adapter_init(const bsp_display_cfg_t *cfg)
{
    if (cfg == NULL) {
        ESP_LOGE(TAG, "Display config is NULL");
        return NULL;
    }

    /* 1. Power on MIPI DSI PHY */
    enable_dsi_phy_power();

    /* 2. Create MIPI DSI bus */
    esp_lcd_dsi_bus_config_t bus_config = JD9366_PANEL_BUS_DSI_2CH_CONFIG();
    ESP_ERROR_CHECK(esp_lcd_new_dsi_bus(&bus_config, &s_mipi_dsi_bus));
    ESP_LOGI(TAG, "MIPI DSI bus created (2 lanes, 1000 Mbps)");

    /* 3. Create MIPI DBI IO (command channel) */
    esp_lcd_panel_io_handle_t mipi_dbi_io = NULL;
    esp_lcd_dbi_io_config_t dbi_config = JD9366_PANEL_IO_DBI_CONFIG();
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_dbi(s_mipi_dsi_bus, &dbi_config, &mipi_dbi_io));

    /* 4. Create JD9366 panel */
    esp_lcd_panel_handle_t panel_handle = NULL;
    esp_lcd_dpi_panel_config_t dpi_config = JD9366_800_1280_PANEL_60HZ_DPI_CONFIG(LCD_COLOR_PIXEL_FORMAT_RGB565);
    jd9366_vendor_config_t vendor_config = {
        .mipi_config = {
            .dsi_bus = s_mipi_dsi_bus,
            .dpi_config = &dpi_config,
        },
    };
    const esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = JD9366_LCD_RST_GPIO,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 16, /* RGB565 */
        .vendor_config = &vendor_config,
    };

    /* DSI PHY needs time to stabilize before panel communication.
       Reference uses 1000ms. */
    ESP_LOGI(TAG, "Waiting for DSI PHY stabilization...");
    vTaskDelay(pdMS_TO_TICKS(1000));
    esp_err_t err = esp_lcd_new_panel_jd9366(mipi_dbi_io, &panel_config, &panel_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Create JD9366 panel failed (%d)", err);
        return NULL;
    }

    /* 5. Reset → init → display on */
    ESP_ERROR_CHECK(esp_lcd_panel_reset(panel_handle));
    ESP_ERROR_CHECK(esp_lcd_panel_init(panel_handle));
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(panel_handle, true));
    ESP_LOGI(TAG, "JD9366 panel initialized");

    /* 6. Init LVGL adapter */
    const esp_lv_adapter_config_t adapter_cfg = ESP_LV_ADAPTER_DEFAULT_CONFIG();
    err = esp_lv_adapter_init(&adapter_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "LVGL adapter init failed (%d)", err);
        return NULL;
    }

    /* 7. Register display */
    uint32_t hres = 0;
    uint32_t vres = 0;
    lvgl_adapter_get_resolution(&hres, &vres);

    esp_lv_adapter_display_config_t disp_cfg = ESP_LV_ADAPTER_DISPLAY_MIPI_DEFAULT_CONFIG(
        panel_handle, mipi_dbi_io, hres, vres, ESP_LV_ADAPTER_ROTATE_0);

    /* No TE GPIO is wired. Triple partial mode switches the three MIPI-DPI
       frame buffers on the controller refresh callback and needs no TE pin. */
    disp_cfg.tear_avoid_mode = ESP_LV_ADAPTER_TEAR_AVOID_MODE_TRIPLE_PARTIAL;
    disp_cfg.profile.buffer_height = LVGL_ADAPTER_BUFFER_HEIGHT;
    lv_display_t *disp = esp_lv_adapter_register_display(&disp_cfg);
    if (disp == NULL) {
        ESP_LOGE(TAG, "Register display failed");
        return NULL;
    }

    /* 8. Init JD9366 touch via BSP I2C bus */
    i2c_master_bus_handle_t i2c_bus = bsp_i2c_get_handle();

    esp_lcd_panel_io_handle_t tp_io_handle = NULL;
    esp_lcd_panel_io_i2c_config_t tp_io_config = ESP_LCD_TOUCH_IO_I2C_JD9366_CONFIG();
    tp_io_config.scl_speed_hz = 400000;
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_i2c_v2(i2c_bus, &tp_io_config, &tp_io_handle));

    esp_lcd_touch_handle_t touch = NULL;
    esp_lcd_touch_config_t tp_cfg = {
        .x_max = JD9366_LCD_H_RES,
        .y_max = JD9366_LCD_V_RES,
        .rst_gpio_num = -1,
        .int_gpio_num = -1,
        .flags = {
            .swap_xy = 0,
            .mirror_x = 0,
            .mirror_y = 0,
        },
    };
    ESP_ERROR_CHECK(esp_lcd_touch_new_i2c_jd9366(tp_io_handle, &tp_cfg, &touch));

    /* 9. Register touch */
    const esp_lv_adapter_touch_config_t touch_cfg = ESP_LV_ADAPTER_TOUCH_DEFAULT_CONFIG(disp, touch);
    lv_indev_t *indev = esp_lv_adapter_register_touch(&touch_cfg);
    if (indev == NULL) {
        ESP_LOGE(TAG, "Register touch failed");
        return NULL;
    }

    /* 10. Start LVGL adapter */
    err = esp_lv_adapter_start();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "LVGL adapter start failed (%d)", err);
        return NULL;
    }

    ESP_LOGI(TAG, "JD9366 LVGL adapter initialized: %" PRIu32 "x%" PRIu32, hres, vres);
    return disp;
}
