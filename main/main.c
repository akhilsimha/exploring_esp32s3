#include <stdio.h>

#include "esp_log.h"
#include "led_strip.h"
#include "driver/rmt_tx.h"

#include "esp_wifi.h"
#include "nvs_flash.h"
#include "esp_http_server.h"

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

esp_err_t root_get_handler(httpd_req_t *req) {
    const char *html = "<h1>Hello ESP32!</h1>";
    httpd_resp_send(req, html, HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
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

    /* Access Point */
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
      ESP_ERROR_CHECK(nvs_flash_erase());
      ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_ap();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    wifi_config_t wifi_config = {
        .ap = {
            .ssid = "MyESP32_AP",
            .ssid_len = 0,
            .channel = 1,
            .password = "12345678",
            .max_connection = 4,
            .authmode = WIFI_AUTH_WPA_WPA2_PSK
        },
    };

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI("wifi", "AP Started. SSID: %s", "MyESP32_AP");

    /* End of Access Point */

    /* HTTP Server*/
    /* Print Hello World */

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    httpd_handle_t server = NULL;
    ESP_ERROR_CHECK(httpd_start(&server, &config));
    
    static httpd_uri_t root_uri = {
    .uri       = "/",
    .method    = HTTP_GET,
    .handler   = root_get_handler,
    .user_ctx  = NULL
    };

    httpd_register_uri_handler(server, &root_uri);
    /* End of Access Point */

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

