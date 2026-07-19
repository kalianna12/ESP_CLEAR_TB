// JD9366 touch driver - backdoor protocol over I2C

#include <string.h>
#include <sys/cdefs.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_touch.h"
#include "esp_log.h"
#include "driver/gpio.h"
#include "esp_check.h"
#include "esp_lcd_touch_jd9366.h"

static const char *TAG = "JD9366";

#define JD9366T_SOC_BASE_ADDR 0x400080
#define JD9366T_SOC_REG_ADDR_CHIP_ID2 ((JD9366T_SOC_BASE_ADDR << 8) + 0x76)
#define JD9366T_ID 0x9032
#define JD9366T_TOUCH_DATA_REG 0x20011120
#define JD9366T_TOUCH_DATA_LEN 60
#define JD9366T_MAX_TOUCH_POINTS 5
#define JD9366T_COORD_DATA_SIZE 5

#define RESET_LOW_TIME_MS 50
#define RESET_HIGH_TIME_MS 100

static esp_err_t jd9366_enter_backdoor(esp_lcd_touch_handle_t tp);
static esp_err_t jd9366_read_chip_id(esp_lcd_touch_handle_t tp, uint16_t *chip_id);
static esp_err_t touch_jd9366_read_data(esp_lcd_touch_handle_t tp);
static bool touch_jd9366_get_xy(esp_lcd_touch_handle_t tp, uint16_t *x, uint16_t *y, uint16_t *strength, uint8_t *point_num, uint8_t max_point_num);
static esp_err_t touch_jd9366_del(esp_lcd_touch_handle_t tp);
static esp_err_t touch_jd9366_reset(esp_lcd_touch_handle_t tp);

esp_err_t esp_lcd_touch_new_i2c_jd9366(const esp_lcd_panel_io_handle_t io, const esp_lcd_touch_config_t *config, esp_lcd_touch_handle_t *out_touch)
{
    esp_err_t ret = ESP_OK;

    ESP_GOTO_ON_FALSE(io, ESP_ERR_INVALID_ARG, err, TAG, "Invalid io handle");
    ESP_GOTO_ON_FALSE(config, ESP_ERR_INVALID_ARG, err, TAG, "Invalid config");
    ESP_GOTO_ON_FALSE(out_touch, ESP_ERR_INVALID_ARG, err, TAG, "Invalid output handle");

    esp_lcd_touch_handle_t esp_lcd_touch_jd9366 = heap_caps_calloc(1, sizeof(esp_lcd_touch_t), MALLOC_CAP_DEFAULT);
    ESP_GOTO_ON_FALSE(esp_lcd_touch_jd9366, ESP_ERR_NO_MEM, err, TAG, "no mem for JD9366 controller");

    esp_lcd_touch_jd9366->io = io;

    esp_lcd_touch_jd9366->read_data = touch_jd9366_read_data;
    esp_lcd_touch_jd9366->get_xy = touch_jd9366_get_xy;
    esp_lcd_touch_jd9366->del = touch_jd9366_del;
    /* Mutex */
    esp_lcd_touch_jd9366->data.lock.owner = portMUX_FREE_VAL;
    /* Save config */
    memcpy(&esp_lcd_touch_jd9366->config, config, sizeof(esp_lcd_touch_config_t));

    if (esp_lcd_touch_jd9366->config.rst_gpio_num != GPIO_NUM_NC)
    {
        ESP_RETURN_ON_ERROR(gpio_set_level(esp_lcd_touch_jd9366->config.rst_gpio_num, 0), TAG, "GPIO set level error!");
        vTaskDelay(pdMS_TO_TICKS(200));
        ESP_RETURN_ON_ERROR(gpio_set_level(esp_lcd_touch_jd9366->config.rst_gpio_num, 1), TAG, "GPIO set level error!");
        vTaskDelay(pdMS_TO_TICKS(200));
    }
    else
    {
        ret = touch_jd9366_reset(esp_lcd_touch_jd9366);
        ESP_GOTO_ON_ERROR(ret, err, TAG, "JD9366 reset failed");
    }

    ESP_LOGI(TAG, "Initializing JD9366 touch");

    // Read and verify chip ID
    uint16_t chip_id = 0;
    ret = jd9366_read_chip_id(esp_lcd_touch_jd9366, &chip_id);
    if (ret == ESP_OK)
    {
        ESP_LOGI(TAG, "Chip ID: 0x%04X (expected: 0x%04X)", chip_id, JD9366T_ID);
        if (chip_id != JD9366T_ID)
        {
            ESP_LOGW(TAG, "Chip ID mismatch, continuing anyway");
        }
    }
    else
    {
        ESP_LOGE(TAG, "Read chip ID failed");
        goto err_free;
    }

    // Enter backdoor mode
    ret = jd9366_enter_backdoor(esp_lcd_touch_jd9366);
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "Enter backdoor mode failed");
        goto err_free;
    }

    ESP_LOGI(TAG, "JD9366 touch init done");

    *out_touch = esp_lcd_touch_jd9366;
    return ESP_OK;

err_free:
    free(esp_lcd_touch_jd9366);
err:
    return ret;
}

static esp_err_t jd9366_enter_backdoor(esp_lcd_touch_handle_t tp)
{
    ESP_LOGI(TAG, "Entering backdoor mode");

    esp_err_t ret = esp_lcd_panel_io_tx_param(tp->io, 0x40008004, (uint8_t[]){0xa5}, 1);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Backdoor step1: %s", esp_err_to_name(ret));
    }
    ret = esp_lcd_panel_io_tx_param(tp->io, 0x40008081, (uint8_t[]){0x00}, 1);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Backdoor step2: %s", esp_err_to_name(ret));
    }

    vTaskDelay(pdMS_TO_TICKS(10));
    ESP_LOGI(TAG, "Backdoor mode entered");
    return ESP_OK;
}

static esp_err_t jd9366_read_chip_id(esp_lcd_touch_handle_t tp, uint16_t *chip_id)
{
    esp_err_t ret;
    uint8_t data[2];

    ret = esp_lcd_panel_io_rx_param(tp->io, 0x40008076, data, 2);
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "Read chip ID failed: %s", esp_err_to_name(ret));
        return ret;
    }

    *chip_id = (uint16_t)((data[1] << 8) + data[0]);
    ESP_LOGI(TAG, "Raw data: [0]=0x%02X, [1]=0x%02X", data[0], data[1]);

    return ESP_OK;
}

static esp_err_t touch_jd9366_read_data(esp_lcd_touch_handle_t tp)
{
    uint8_t buf[80] = {0};

    esp_err_t ret = esp_lcd_panel_io_rx_param(tp->io, 0x20021120, &buf, JD9366T_TOUCH_DATA_LEN);
    if (ret != ESP_OK) {
        ESP_LOGD(TAG, "Read touch data failed: %s", esp_err_to_name(ret));
        return ret;
    }

    ESP_LOGD(TAG, "Touch raw: %02x %02x %02x %02x %02x %02x %02x %02x",
             buf[0], buf[1], buf[2], buf[3], buf[4], buf[5], buf[6], buf[7]);

    if (buf[0] != 0x00) {
        uint8_t x_region = buf[3];
        uint8_t x_coord = buf[4];
        uint8_t y_region = buf[5];
        uint8_t y_coord = buf[6];

        uint16_t screen_width = tp->config.x_max;
        uint16_t x_region_width = screen_width / 3;
        uint16_t actual_x = x_region * x_region_width + ((uint32_t)x_coord * x_region_width) / 255;

        uint16_t screen_height = tp->config.y_max;
        uint16_t y_region_height = screen_height / 5;
        uint16_t actual_y = y_region * y_region_height + ((uint32_t)y_coord * y_region_height) / 255;

        if (actual_x > screen_width) actual_x = screen_width;
        if (actual_y > screen_height) actual_y = screen_height;

        tp->data.coords[0].x = actual_x;
        tp->data.coords[0].y = actual_y;
        tp->data.coords[0].strength = 50;
        tp->data.points = 1;
    } else {
        tp->data.points = 0;
        ESP_LOGD(TAG, "No touch");
    }

    return ESP_OK;
}

static esp_err_t touch_jd9366_reset(esp_lcd_touch_handle_t tp)
{
    assert(tp != NULL);

    if (tp->config.rst_gpio_num != GPIO_NUM_NC)
    {
        ESP_RETURN_ON_ERROR(gpio_set_level(tp->config.rst_gpio_num, tp->config.levels.reset), TAG, "GPIO set level error!");
        vTaskDelay(pdMS_TO_TICKS(100));
        ESP_RETURN_ON_ERROR(gpio_set_level(tp->config.rst_gpio_num, !tp->config.levels.reset), TAG, "GPIO set level error!");
        vTaskDelay(pdMS_TO_TICKS(200));
    }

    return ESP_OK;
}

static bool touch_jd9366_get_xy(esp_lcd_touch_handle_t tp, uint16_t *x, uint16_t *y, uint16_t *strength, uint8_t *point_num, uint8_t max_point_num)
{
    assert(tp != NULL);
    assert(x != NULL);
    assert(y != NULL);
    assert(point_num != NULL);
    assert(max_point_num > 0);

    portENTER_CRITICAL(&tp->data.lock);

    *point_num = (tp->data.points > max_point_num ? max_point_num : tp->data.points);

    for (size_t i = 0; i < *point_num; i++)
    {
        x[i] = tp->data.coords[i].x;
        y[i] = tp->data.coords[i].y;

        if (strength)
        {
            strength[i] = tp->data.coords[i].strength;
        }
    }

    /* Invalidate */
    tp->data.points = 0;

    portEXIT_CRITICAL(&tp->data.lock);

    return (*point_num > 0);
}

static esp_err_t touch_jd9366_del(esp_lcd_touch_handle_t tp)
{
    free(tp);
    return ESP_OK;
}
