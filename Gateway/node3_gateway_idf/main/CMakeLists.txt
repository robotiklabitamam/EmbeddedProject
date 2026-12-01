idf_component_register(
    SRCS "main.cpp"
         "gw_core.cpp"
         "can_bus.cpp"
         "espnow_rx.cpp"
         "mqtt_bridge.cpp"
         "oled.cpp"
    INCLUDE_DIRS "."
    PRIV_REQUIRES driver esp_driver_gpio esp_driver_i2c esp_driver_uart esp_timer
                  esp_wifi esp_netif esp_event nvs_flash
)
