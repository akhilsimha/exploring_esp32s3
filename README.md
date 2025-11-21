# Exploring ESP32S3

# Peripherals
Integrated
[+] Logging
[+] LED
[+] freeRTOS
[+] Access Point
[+] HTTP Server
[] WiFi

Pending
[] BLE
[] RTC
[] OTA
[] Watchdog Timer

Target for the Day
[] Thingsboard Telemetry
[] Use assert function


# References
LED Toggling - Blink LED with RMT

Resources:
https://components.espressif.com/component/espressif/led_strip
https://github.com/espressif/esp-idf/tree/v5.5.1/examples/peripherals/rmt/led_strip
https://github.com/espressif/esp-idf/blob/master/examples/protocols/esp_http_client/main/esp_http_client_example.c#L65

Run: `idf.py add-dependency "espressif/led_strip^3.0.2"`