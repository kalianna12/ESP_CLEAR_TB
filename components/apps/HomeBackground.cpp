#include "HomeBackground.hpp"

#include <cstdio>
#include "esp_brookesia.hpp"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "jpeg_decoder.h"
#include "lvgl.h"

namespace {
constexpr char TAG[] = "HomeBackground";
constexpr uint16_t EXPECTED_WIDTH = 800;
constexpr uint16_t EXPECTED_HEIGHT = 1280;

uint8_t *s_pixels = nullptr;
lv_img_dsc_t s_image = {};

uint8_t *readFileToPsram(const char *path, size_t &size)
{
    size = 0;
    FILE *file = std::fopen(path, "rb");
    if (!file) {
        ESP_LOGE(TAG, "Cannot open %s", path);
        return nullptr;
    }

    std::fseek(file, 0, SEEK_END);
    const long file_size = std::ftell(file);
    std::rewind(file);
    if (file_size <= 0) {
        std::fclose(file);
        ESP_LOGE(TAG, "Invalid JPEG size: %ld", file_size);
        return nullptr;
    }

    uint8_t *data = static_cast<uint8_t *>(
        heap_caps_malloc(static_cast<size_t>(file_size), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!data) {
        std::fclose(file);
        ESP_LOGE(TAG, "Cannot allocate %ld-byte JPEG buffer in PSRAM", file_size);
        return nullptr;
    }

    const size_t bytes_read = std::fread(data, 1, static_cast<size_t>(file_size), file);
    std::fclose(file);
    if (bytes_read != static_cast<size_t>(file_size)) {
        heap_caps_free(data);
        ESP_LOGE(TAG, "JPEG read incomplete: %u/%ld",
                 static_cast<unsigned>(bytes_read), file_size);
        return nullptr;
    }

    size = bytes_read;
    return data;
}
}

bool applyHomeBackground(ESP_Brookesia_Phone &phone, const char *jpeg_path)
{
    if (!jpeg_path || s_pixels) {
        return s_pixels != nullptr;
    }

    size_t jpeg_size = 0;
    uint8_t *jpeg_data = readFileToPsram(jpeg_path, jpeg_size);
    if (!jpeg_data) {
        return false;
    }

    esp_jpeg_image_cfg_t config = {};
    config.indata = jpeg_data;
    config.indata_size = jpeg_size;
    config.out_format = JPEG_IMAGE_FORMAT_RGB565;
    config.out_scale = JPEG_IMAGE_SCALE_0;
    config.flags.swap_color_bytes = 0;

    esp_jpeg_image_output_t output = {};
    esp_err_t err = esp_jpeg_get_image_info(&config, &output);
    if (err != ESP_OK || output.width != EXPECTED_WIDTH || output.height != EXPECTED_HEIGHT) {
        ESP_LOGE(TAG, "Unsupported background: err=%s size=%ux%u",
                 esp_err_to_name(err), output.width, output.height);
        heap_caps_free(jpeg_data);
        return false;
    }

    s_pixels = static_cast<uint8_t *>(
        heap_caps_malloc(output.output_len, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!s_pixels) {
        ESP_LOGE(TAG, "Cannot allocate %u-byte RGB565 background in PSRAM",
                 static_cast<unsigned>(output.output_len));
        heap_caps_free(jpeg_data);
        return false;
    }

    config.outbuf = s_pixels;
    config.outbuf_size = output.output_len;
    err = esp_jpeg_decode(&config, &output);
    heap_caps_free(jpeg_data);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "JPEG decode failed: %s", esp_err_to_name(err));
        heap_caps_free(s_pixels);
        s_pixels = nullptr;
        return false;
    }

    s_image.header.always_zero = 0;
    s_image.header.w = output.width;
    s_image.header.h = output.height;
    s_image.header.cf = LV_IMG_CF_TRUE_COLOR;
    s_image.data_size = output.output_len;
    s_image.data = s_pixels;

    lv_obj_t *home = phone.getHome().getMainScreenObject();
    if (!home) {
        ESP_LOGE(TAG, "Home screen is not ready");
        heap_caps_free(s_pixels);
        s_pixels = nullptr;
        s_image = {};
        return false;
    }

    lv_obj_set_style_bg_img_src(home, &s_image, 0);
    lv_obj_set_style_bg_img_opa(home, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_img_tiled(home, false, 0);
    lv_obj_invalidate(home);
    ESP_LOGI(TAG, "Applied %ux%u background; JPEG=%u bytes, PSRAM=%u bytes",
             output.width, output.height, static_cast<unsigned>(jpeg_size),
             static_cast<unsigned>(output.output_len));
    return true;
}
