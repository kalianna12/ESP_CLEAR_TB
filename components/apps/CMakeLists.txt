idf_component_register(
    SRCS
        "HomeBackground.cpp"
        "setting/Setting.cpp"
        "setting/app_sntp.c"
        "setting/ui/ui.c"
        "setting/ui/screens/ui_ScreenSettingWiFi.c"
        "setting/ui/screens/ui_ScreenSettingVolume.c"
        "setting/ui/screens/ui_ScreenSettingVerification.c"
        "setting/ui/screens/ui_ScreenSettingMain.c"
        "setting/ui/screens/ui_ScreenSettingLight.c"
        "setting/ui/screens/ui_ScreenSettingBLE.c"
        "setting/ui/screens/ui_ScreenSettingAbout.c"
        "setting/ui/images/ui_img_wifi_png.c"
        "setting/ui/images/ui_img_sound_png.c"
        "setting/ui/images/ui_img_return_png.c"
        "setting/ui/images/ui_img_light_png.c"
        "setting/ui/images/ui_img_bluetooth_png.c"
        "setting/ui/images/ui_img_arrow_png.c"
        "setting/ui/images/ui_img_about_png.c"
        "setting/ui/images/ui_img_482951309.c"
        "setting/ui/images/img_wifi_lock.c"
        "setting/ui/images/img_wifisignal_wake.c"
        "setting/ui/images/img_wifisignal_moderate.c"
        "setting/ui/images/img_wifisignal_good.c"
        "setting/ui/images/img_wifisignal_absent.c"
        "setting/assets/img_wifi_connect_success.c"
        "setting/assets/img_wifi_connect_fail.c"
        "setting/assets/img_app_setting.c"
    INCLUDE_DIRS . setting setting/ui
    REQUIRES lvgl__lvgl esp_lvgl_adapter esp_event esp_wifi esp_netif lwip esp_timer esp_hw_support nvs_flash json espressif__esp_jpeg esp-brookesia bsp_extra espressif__esp32_p4_function_ev_board_noglib
)

target_compile_options(${COMPONENT_LIB} PRIVATE
    -DLV_LVGL_H_INCLUDE_SIMPLE
    $<$<COMPILE_LANGUAGE:C>:-Wno-format -Wno-incompatible-pointer-types -Wno-int-conversion>
    $<$<COMPILE_LANGUAGE:CXX>:-Wno-format -Wno-conversion-null -Wno-attributes -Wno-write-strings>
)
