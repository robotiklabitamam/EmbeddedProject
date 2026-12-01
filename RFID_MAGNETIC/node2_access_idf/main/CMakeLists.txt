idf_component_register(
    SRCS "main.cpp"
         "access_fsm.cpp"
         "rfid.cpp"
         "mfrc522.cpp"
         "door.cpp"
         "leds.cpp"
         "buzzer.cpp"
         "can_bus.cpp"
    INCLUDE_DIRS "."
    PRIV_REQUIRES driver esp_driver_gpio esp_driver_ledc esp_driver_spi esp_driver_uart
                  esp_timer nvs_flash
)
