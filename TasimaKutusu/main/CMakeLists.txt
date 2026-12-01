idf_component_register(
    SRCS "main.cpp"
         "i2c_bus.cpp"
         "imu.cpp"
         "impact.cpp"
         "env.cpp"
         "led.cpp"
         "report.cpp"
         "transport_stub.cpp"
         "espnow_tx.cpp"
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_driver_i2c esp_driver_gpio esp_driver_uart esp_timer
                  esp_wifi esp_netif esp_event nvs_flash
)
