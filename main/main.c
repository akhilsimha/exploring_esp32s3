#include <stdio.h>

#include "esp_log.h"
#include "led_strip.h"
#include "driver/rmt_tx.h"

#include "esp_wifi.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define LED_STRIP_GPIO          (48)
#define LED_STRIP_LED_NUMBERS   (1)
/* 10MHz resolution */ 
#define LED_STRIP_RES_HZ        (10 * 1000 * 1000)

static const char* TAG = "main";

void led_task(void *pvParameters)
{
    led_strip_handle_t led_strip = (led_strip_handle_t)pvParameters;
    bool led_on = false;

    while (1) {
        if (led_on) {
            /* Off */
            led_strip_set_pixel(led_strip, 0, 0, 0, 0); 
        } else {
            /* Red */
            led_strip_set_pixel(led_strip, 0, 255, 0, 0); 
        }
        led_strip_refresh(led_strip);

        led_on = !led_on;
        /* wait 500 ms */
        vTaskDelay(pdMS_TO_TICKS(500));  
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "Exploring ESP32S3 Project");

    /* LED */
    ESP_LOGI(TAG, "Create RMT TX channel");
    rmt_channel_handle_t led_chan = NULL;
    rmt_tx_channel_config_t tx_chan_config = {
        /* select source clock */
        .clk_src = RMT_CLK_SRC_DEFAULT, 
        .gpio_num = LED_STRIP_GPIO,
        /* increase the block size can make the LED less flickering */
        .mem_block_symbols = 64, 
        .resolution_hz = LED_STRIP_RES_HZ,
        /* set the number of transactions that can be pending in the background */
        .trans_queue_depth = 4, 
    };
    ESP_ERROR_CHECK(rmt_new_tx_channel(&tx_chan_config, &led_chan));

    led_strip_handle_t led_strip = NULL;
    led_strip_config_t strip_config = {
        .strip_gpio_num = LED_STRIP_GPIO,
        .max_leds = LED_STRIP_LED_NUMBERS,
    };
    led_strip_rmt_config_t rmt_config = {
        .resolution_hz = LED_STRIP_RES_HZ,
    };
    ESP_ERROR_CHECK(led_strip_new_rmt_device(&strip_config, &rmt_config, &led_strip));
    ESP_ERROR_CHECK(rmt_enable(led_chan));

    /* Blink LED with freeRTOS */
    xTaskCreate(
    led_task,          /* Task function */
    "LED Task",        /* Name */
    2048,              /* Stack size (bytes) */
    led_strip,         /* Parameter (handle to LED) */
    5,                 /* Priority */
    NULL               /* Task handle */
    );

    /* LED - END */
}

