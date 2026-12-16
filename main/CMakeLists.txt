idf_component_register(
    SRCS "main.cpp" "oled_text.cpp" "sh1106.cpp" "text_generator.cpp"
         "speech_synthesizer.cpp" "wav_serial.cpp"
    PRIV_REQUIRES esp_driver_gpio esp_driver_i2c esp_hw_support esp_psram
                  esp_system spi_flash heap freertos log esp_driver_uart mbedtls picotts vfs
)
