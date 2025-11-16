#include <stdio.h>

#include "esp_log.h"
#include "led_strip.h"
#include "driver/rmt_tx.h"

#include "esp_wifi.h"
#include "nvs_flash.h"
#include "esp_http_server.h"
#include "esp_http_client.h"
#include "cJSON.h"
#include "esp_crt_bundle.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define LED_STRIP_GPIO          (48)
#define LED_STRIP_LED_NUMBERS   (1)
/* 10MHz resolution */ 
#define LED_STRIP_RES_HZ        (10 * 1000 * 1000)

#define TB_ACCESS_BOARD         "AAAA"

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

    /* Connect to WiFi */
    wifi_config_t wifi_config_wifi = {
        .sta = {
            .ssid = "WiFi_Name",
            .password = "Password",
            .threshold.authmode = WIFI_AUTH_WPA2_PSK,
        },
    };

    esp_wifi_set_mode(WIFI_MODE_STA);
    esp_wifi_set_config(WIFI_IF_STA, &wifi_config_wifi);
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

    /* OTA Update Provisioning */
    /* ESP32 should send JSON to Thingsboard */
    const char *provision_payload =
    "{\"deviceName\":\"DEVICE_NAME\","
     "\"provisionDeviceKey\":\"ABCD\","
     "\"provisionDeviceSecret\":\"ABCS\"}";

    esp_http_client_config_t config = {
        .url = "https://demo.thingsboard.io/api/v1/provision",
        .crt_bundle_attach = esp_crt_bundle_attach,
    };

    esp_http_client_handle_t client = esp_http_client_init(&config);
    esp_http_client_set_method(client, HTTP_METHOD_POST);
    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_post_field(client, provision_payload, strlen(provision_payload));

    char *access_token = TB_ACCESS_BOARD; 
    esp_err_t err = esp_http_client_perform(client);
    if (err == ESP_OK) {
        int status = esp_http_client_get_status_code(client);
        int content_length = esp_http_client_get_content_length(client);

        ESP_LOGI("PROVISION", "HTTP status: %d, content length: %d", status, content_length);

        // Read the body
        char buffer[512] = {0}; // Increased size in case JSON is larger
        int len = esp_http_client_read_response(client, buffer, sizeof(buffer) - 1);

        if (len > 0)
        {
            buffer[len] = 0;
            ESP_LOGI("PROVISION", "Reply body: %s", buffer);

            // // Parse JSON to extract access token
            // cJSON *root = cJSON_Parse(buffer);
            // if (root)
            // {
            //     cJSON *cred = cJSON_GetObjectItem(root, "accessToken"); // ThingsBoard uses "accessToken"
            //     if (cJSON_IsString(cred) && cred->valuestring != NULL)
            //     {
            //         ESP_LOGI("PROVISION", "Access Token: %s", cred->valuestring);
            //         access_token = cred->valuestring;

            //         // TODO: Save access_token to NVS if you want persistence
            //     }
            //     else
            //     {
            //         ESP_LOGE("PROVISION", "Failed to get accessToken from JSON");
            //     }
            //     cJSON_Delete(root);
            // }
            // else
            // {
            //     ESP_LOGE("PROVISION", "Failed to parse JSON response");
            // }
        }
        else
        {
            ESP_LOGE("PROVISION", "Body read error, len=%d", len);
        }
    }
    else
    {
        ESP_LOGE("PROVISION", "Provisioning failed: %s", esp_err_to_name(err));
    }

    esp_http_client_cleanup(client);

    /* Data Telemetry */
    char telemetry_url[128];
    snprintf(telemetry_url, sizeof(telemetry_url),
            "https://demo.thingsboard.io/api/v1/%s/telemetry", access_token);

    const char *telemetry_payload = "{\"temperature\":25.4}";

    esp_http_client_config_t telemetry_config = {
        .url = telemetry_url,
        .crt_bundle_attach = esp_crt_bundle_attach,
    };

    esp_http_client_handle_t telemetry_client = esp_http_client_init(&telemetry_config);
    esp_http_client_set_method(telemetry_client, HTTP_METHOD_POST);
    esp_http_client_set_header(telemetry_client, "Content-Type", "application/json");
    esp_http_client_set_post_field(telemetry_client, telemetry_payload, strlen(telemetry_payload));

    esp_err_t tel_err = esp_http_client_perform(telemetry_client);
    if (tel_err == ESP_OK) {
        int status = esp_http_client_get_status_code(telemetry_client);
        int content_length = esp_http_client_get_content_length(telemetry_client);
        ESP_LOGI("TELEMETRY", "Status = %d, content_length = %d", status, content_length);

        // Read the body (if any)
        char buffer[128] = {0};
        int len = esp_http_client_read_response(telemetry_client, buffer, sizeof(buffer) - 1);
        if (len > 0) {
            buffer[len] = 0;
            ESP_LOGI("TELEMETRY", "Reply body: %s", buffer);
        }
    } else {
        ESP_LOGE("TELEMETRY", "Failed to send telemetry: %s", esp_err_to_name(tel_err));
    }

    esp_http_client_cleanup(telemetry_client);
    /* End of Data Telemetry*/
    
    /* Blink LED with freeRTOS */
    // xTaskCreate(
    // led_task,          /* Task function */
    // "LED Task",        /* Name */
    // 2048,              /* Stack size (bytes) */
    // led_strip,         /* Parameter (handle to LED) */
    // 5,                 /* Priority */
    // NULL               /* Task handle */
    // );

    /* LED - END */

    
}

