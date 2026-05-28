idf_component_register(
    SRCS
        "Core/main.c"
        "Core/state.c"
        "Input/button.c"
        "Input/touch.c"
        "Ui/main_logic.c"
        "Ui/ui.c"
        "Game/game.c"
        "Network/web_server.c"
        "Network/ai_llm.c"
        "Network/udp_discovery.c"
        "Network/wifi.c"
        "Message/msg_store.c"
        "Message/ai_answer_store.c"
        "Font/font_driver.c"
        "Font/utf8_gbk_3500.c"
        "Driver/lcd.c"
        "Driver/sensor.c"
        "Audio/audio.c"
    INCLUDE_DIRS
        "."
        "Core"
        "Input"
        "Ui"
        "Game"
        "Network"
        "Message"
        "Font"
        "Driver"
        "Audio"
    REQUIRES
        esp_idf_lib_helpers i2cdev aht bmp280 bh1750 mpu6050
        nvs_flash esp_wifi esp_timer esp_event esp_netif lwip driver log
        esp_http_server esp_http_client mbedtls
        json esp_partition
)
esptool_py_flash_to_partition(flash "my_font" "${CMAKE_SOURCE_DIR}/HZK16.bin")
