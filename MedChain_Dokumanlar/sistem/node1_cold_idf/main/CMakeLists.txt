idf_component_register(
    SRCS "main.cpp"
         "i2c_bus.cpp"
         "env.cpp"
         "sdlog.cpp"
         "can_bus.cpp"
         "led.cpp"
    INCLUDE_DIRS "."
    PRIV_REQUIRES driver esp_driver_i2c esp_driver_gpio esp_driver_uart esp_driver_spi
                  esp_driver_sdspi sdmmc fatfs esp_timer
)
