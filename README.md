# Exploring ESP32S3

# Peripherals
Integrated <br> 
[+] Logging <br> 
[+] LED <br> 
[+] freeRTOS <br> 
[+] Access Point <br> 
[+] HTTP Server <br> 
[ ] WiFi <br> 

Pending<br>
[ ] BLE <br> 
[ ] RTC <br> 
[ ] OTA using GitHub <br> 
[ ] Watchdog Timer <br> 
[ ] ESP NOW <br> 


# References
LED Toggling - Blink LED with RMT

Resources:<br> 
https://components.espressif.com/component/espressif/led_strip
https://github.com/espressif/esp-idf/tree/v5.5.1/examples/peripherals/rmt/led_strip<br> 
https://github.com/espressif/esp-idf/blob/master/examples/protocols/esp_http_client/main/esp_http_client_example.c#L65

Run: `idf.py add-dependency "espressif/led_strip^3.0.2"`


# OTA Update
Secure Boot ?

Partitioning: Go to menuconfig and change the partition to OTA (they are default by ESP32)
Make sure Memory size is selected correctly in Serial Menu Flash Config

## What is partial image download ? 
When this configuration is enabled, firmware image will be downloaded in multiple HTTP requests of specified sizes. 

## Where is the data stored in NVS ? 


## What is Package type in Thingsboard ?
Firmware or Software