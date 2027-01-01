#include <stdio.h>
#include <stdbool.h>

#include "esp_log.h"
#include "led_strip.h"
#include "driver/rmt_tx.h"

#include "esp_app_desc.h"

#include "esp_wifi.h"
#include "nvs_flash.h"
#include "esp_http_server.h"
#include "esp_http_client.h"
#include "cJSON.h"
#include "esp_crt_bundle.h"

#include "esp_ota_ops.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_http_client.h"
#include "esp_https_ota.h"
#include "esp_crt_bundle.h"

/* Enable the below for Thingsboard */
// #include "tb_provisioning.h"
// #include "tb_ota.h"

/* Store the credential in the below file - DO NOT UPLOAD TO GITHUB */
// #include "credentials.h"

#define LED_STRIP_GPIO          (48)
#define LED_STRIP_LED_NUMBERS   (1)
/* 10MHz resolution */ 
#define LED_STRIP_RES_HZ        (10 * 1000 * 1000)

static const char* TAG = "main";

// true only if 'remote' is newer than 'local' (format: major.minor.patch)
static bool is_newer(const char *remote, const char *local)
{
    int r[3], l[3];
    if (sscanf(remote, "%d.%d.%d", &r[0], &r[1], &r[2]) != 3) return false;
    if (sscanf(local,  "%d.%d.%d", &l[0], &l[1], &l[2]) != 3) return false;

    for (int i = 0; i < 3; i++) {
        if (r[i] != l[i]) return r[i] > l[i];
    }
    return false;   // same version
}

#define OTA_URL "https://github.com/akhilsimha/exploring_esp32s3/releases/latest/download/firmware.bin"

static void ota_task(void *arg)
{
    esp_http_client_config_t http_cfg = {
        .url = OTA_URL,
        .crt_bundle_attach = esp_crt_bundle_attach,  // validates the server certificate
        .timeout_ms = 15000,
        .buffer_size = 4096,      // GitHub redirects to a very long URL
        .buffer_size_tx = 4096,
    };
    esp_https_ota_config_t ota_cfg = { .http_config = &http_cfg };
    esp_https_ota_handle_t handle = NULL;

    esp_err_t err = esp_https_ota_begin(&ota_cfg, &handle);
    if (err != ESP_OK) {
        ESP_LOGE("OTA", "Connection failed: %s", esp_err_to_name(err));
        vTaskDelete(NULL);
    }

    esp_app_desc_t remote;
    const esp_app_desc_t *local = esp_app_get_description();

    err = esp_https_ota_get_img_desc(handle, &remote);
    if (err != ESP_OK) {
        ESP_LOGE("OTA", "Could not read version: %s", esp_err_to_name(err));
        esp_https_ota_abort(handle);
        vTaskDelete(NULL);
    }

    ESP_LOGI("OTA", "Local: %s, GitHub: %s", local->version, remote.version);
    if (!is_newer(remote.version, local->version)) {
        ESP_LOGI("OTA", "Already up to date");
        esp_https_ota_abort(handle);
        vTaskDelete(NULL);
    }

    ESP_LOGI("OTA", "Updating...");
    int total = esp_https_ota_get_image_size(handle);
    int last = -10;

    // each call downloads one chunk and writes it to the other slot
    while ((err = esp_https_ota_perform(handle)) == ESP_ERR_HTTPS_OTA_IN_PROGRESS) {
        int pct = total > 0 ? (int)((int64_t)esp_https_ota_get_image_len_read(handle) * 100 / total) : 0;
        if (pct >= last + 10) {
            ESP_LOGI("OTA", "%d%%", pct);
            last = pct;
        }
    }

    if (err != ESP_OK || !esp_https_ota_is_complete_data_received(handle)) {
        ESP_LOGE("OTA", "Download failed: %s", esp_err_to_name(err));
        esp_https_ota_abort(handle);
        vTaskDelete(NULL);
    }

    // verifies the image, then tells otadata to boot the new slot
    err = esp_https_ota_finish(handle);
    if (err == ESP_OK) {
        ESP_LOGI("OTA", "Success, rebooting");
        vTaskDelay(pdMS_TO_TICKS(1000));
        esp_restart();
    }
    ESP_LOGE("OTA", "Finish failed: %s", esp_err_to_name(err));
    vTaskDelete(NULL);
}

void led_task(void *pvParameters) {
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

esp_err_t another_get_handler(httpd_req_t *req) {
    const char *html = "<h1>Hello ESP32 from another page !</h1>";
    httpd_resp_send(req, html, HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
}

static EventGroupHandle_t wifi_event_group;
#define WIFI_CONNECTED_BIT BIT0

static void wifi_event_handler(void* arg, esp_event_base_t event_base,
                               int32_t event_id, void* event_data)
{
    if (event_base == WIFI_EVENT) {
        switch (event_id) {

            case WIFI_EVENT_STA_START:
                ESP_LOGI("WIFI", "WiFi started, connecting...");
                esp_wifi_connect();
                break;

            case WIFI_EVENT_STA_CONNECTED:
                ESP_LOGI("WIFI", "Connected to AP");
                break;

            case WIFI_EVENT_STA_DISCONNECTED:
                ESP_LOGW("WIFI", "Disconnected, retrying...");
                esp_wifi_connect();
                break;
        }
    }

    if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ESP_LOGI("WIFI", "Got IP");
        xEventGroupSetBits(wifi_event_group, WIFI_CONNECTED_BIT);
    }
}

/* app_main runs inside a FreeRTOS task called "main" task */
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

    wifi_event_group = xEventGroupCreate();

    esp_netif_init();
    esp_event_loop_create_default();
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    esp_wifi_init(&cfg);

    esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL);
    esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL);


    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));

    // wifi_config_t wifi_config = {
    //     .ap = {
    //         .ssid = "MyESP32_AP",
    //         .ssid_len = 0,
    //         .channel = 1,
    //         .password = "12345678",
    //         .max_connection = 4,
    //         .authmode = WIFI_AUTH_WPA_WPA2_PSK
    //     },
    // };

    // ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &wifi_config));

    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI("Access Point", "AP Started. SSID: %s", "MyESP32_AP");

    /* End of Access Point */

    // /* HTTP Server*/
    // /* Print Hello World */

    // httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    // httpd_handle_t server = NULL;
    // ESP_ERROR_CHECK(httpd_start(&server, &config));
    
    // static httpd_uri_t root_uri = {
    // .uri       = "/",
    // .method    = HTTP_GET,
    // .handler   = root_get_handler,
    // .user_ctx  = NULL
    // };

    // static httpd_uri_t another_uri = {
    // .uri       = "/another",
    // .method    = HTTP_GET,
    // .handler   = another_get_handler,
    // .user_ctx  = NULL
    // };

    // httpd_register_uri_handler(server, &root_uri);
    // httpd_register_uri_handler(server, &another_uri);
    /* End of Access Point */



    esp_wifi_set_mode(WIFI_MODE_STA);
    /* The below line also saves the credentials to NVS */

    // /* Connect to WiFi */
    // wifi_config_t wifi_config_wifi = {
    //     .sta = {
    //         .ssid = WIFI_NAME,
    //         .password = WIFI_PASSWORD,
    //         .threshold.authmode = WIFI_AUTH_WPA2_PSK,
    //     },
    // };
    // esp_wifi_set_config(WIFI_IF_STA, &wifi_config_wifi);

    esp_wifi_start();
    
    xEventGroupWaitBits(wifi_event_group,
                    WIFI_CONNECTED_BIT,
                    false,
                    true,
                    portMAX_DELAY);

    /* Get the IP address of the ESP32S3 */
    esp_netif_ip_info_t ip_info;
    esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    esp_netif_get_ip_info(netif, &ip_info);
    char ip_str[32];
    snprintf(ip_str, sizeof(ip_str), IPSTR, IP2STR(&ip_info.ip));

    ESP_LOGI("wifi", "IP Address after connecting: %s", ip_str);

    const esp_partition_t *running = esp_ota_get_running_partition();
    const esp_partition_t *next = esp_ota_get_next_update_partition(NULL);
    ESP_LOGI("OTA", "Running from: %s at 0x%" PRIx32, running->label, running->address);
    ESP_LOGI("OTA", "Next update goes to: %s at 0x%" PRIx32, next->label, next->address);
    const esp_app_desc_t *app = esp_app_get_description();
    ESP_LOGI("OTA", "Firmware version: %s", app->version);
    // ESP_LOGI("OTA", "1.0.1 newer?  %d", is_newer("1.0.1", app->version));
    // ESP_LOGI("OTA", "1.0.0 newer?  %d", is_newer("1.0.0", app->version));
    // ESP_LOGI("OTA", "0.9.9 newer?  %d", is_newer("0.9.9", app->version));

    ESP_LOGI("OTA", "URL: [%s]", OTA_URL);

    /* Blink LED with freeRTOS */
    xTaskCreate(
    led_task,          /* Task function */
    "LED Task",        /* Name */
    2048,              /* Stack size (bytes) */
    led_strip,         /* Parameter (handle to LED) */
    5,                 /* Priority */
    NULL               /* Task handle */
    );

    xTaskCreate(ota_task, "ota", 8192, NULL, 5, NULL);

    /* LED - END */
}