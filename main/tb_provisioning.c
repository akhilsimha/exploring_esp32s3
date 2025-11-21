#include "tb_provisioning.h"
#include <string.h>
#include <sys/param.h>
#include "credentials.h"
#include "esp_log.h"
#include "esp_http_client.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "cJSON.h"
#include "string.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_crt_bundle.h"

#define TAG "TB_PROVISION"

static bool provisioned = false;


static void save_token_to_nvs(const char *token)
{
    nvs_handle_t nvs;
    if (nvs_open(NVS_NAMESPACE, NVS_READWRITE, &nvs) == ESP_OK) {
        nvs_set_str(nvs, NVS_KEY_TOKEN, token);
        nvs_commit(nvs);
        nvs_close(nvs);
        ESP_LOGI(TAG, "Saved access token to NVS");
    } else {
        ESP_LOGE(TAG, "Failed to open NVS for saving token");
    }
}

static bool load_token_from_nvs()
{
    nvs_handle_t nvs;
    size_t len = sizeof(access_token_cache);

    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &nvs) != ESP_OK)
        return false;

    esp_err_t err = nvs_get_str(nvs, NVS_KEY_TOKEN, access_token_cache, &len);
    nvs_close(nvs);

    if (err == ESP_OK) {
        ESP_LOGI(TAG, "Loaded token from NVS: %s", access_token_cache);
        provisioned = true;
        return true;
    }
    return false;
}

const char* tb_get_access_token(void)
{
    return access_token_cache[0] ? access_token_cache : NULL;
}

bool tb_is_provisioned(void)
{
    return provisioned;
}

#define TB_PROV_RESPONSE_BUFFER_SIZE 512
static char prov_response_buffer[TB_PROV_RESPONSE_BUFFER_SIZE] = {0};

static esp_err_t tb_send_telemetry(void)
{
    if (!provisioned || access_token_cache[0] == '\0') {
        ESP_LOGE(TAG, "Device not provisioned. Cannot send telemetry.");
        return ESP_FAIL;
    }

    /* Build the URL using the cached token */
    char telemetry_url[128];
    snprintf(telemetry_url, sizeof(telemetry_url),
             "https://demo.thingsboard.io/api/v1/%s/telemetry", access_token_cache);

    const char *telemetry_payload = "{\"temperature\":25.4, \"humidity\":45.0}";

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
        ESP_LOGI("TELEMETRY", "Sent data. Status = %d", status);

        char buffer[128] = {0};
        esp_http_client_read_response(telemetry_client, buffer, sizeof(buffer) - 1);
        
    } else {
        ESP_LOGE("TELEMETRY", "Failed to send telemetry: %s", esp_err_to_name(tel_err));
    }
    esp_http_client_cleanup(telemetry_client);
    return tel_err;
}


/* 
esp_http_client_perform() does NOT automatically store response data, either: 
- provide an event handler, or
- manually call esp_http_client_read()
*/

static char prov_response_buffer[512];
static int  prov_response_buffer_index = 0;
static esp_err_t _http_event_handler(esp_http_client_event_t *evt)
{
    switch (evt->event_id) {
        case HTTP_EVENT_ON_DATA:
            if (!esp_http_client_is_chunked_response(evt->client)) {
                int copy_len = evt->data_len;
                if (prov_response_buffer_index + copy_len < TB_PROV_RESPONSE_BUFFER_SIZE) {
                    memcpy(prov_response_buffer + prov_response_buffer_index,
                           evt->data, copy_len);
                    prov_response_buffer_index += copy_len;
                }
            }
            break;

        case HTTP_EVENT_ON_FINISH:
            prov_response_buffer[prov_response_buffer_index] = '\0';
            break;

        default:
            break;
    }
    return ESP_OK;
}

static void tb_provision_task(void *arg)
{
    vTaskDelay(pdMS_TO_TICKS(300)); /* Let WiFi fully settle */ 

    /* Try to load token from NVS */
    if (load_token_from_nvs()) {
        provisioned = true;
        ESP_LOGI(TAG, "Already provisioned — skipping provision request");
        tb_send_telemetry(); 
        vTaskDelete(NULL);
        return;
    } else {
        /* Prepare Provisioning Request Payload  */
        memset(prov_response_buffer, 0, TB_PROV_RESPONSE_BUFFER_SIZE);
        char payload[256];
        snprintf(payload, sizeof(payload),
            "{"
                "\"deviceName\":\"%s\","
                "\"provisionDeviceKey\":\"%s\","
                "\"provisionDeviceSecret\":\"%s\""
            "}",
            TB_DEVICE_NAME,
            TB_PRIVATE_KEY,
            TB_DEVICE_SECRET
        );

        /* Configure and Perform HTTP Request */
        esp_http_client_config_t cfg = {
            .url = "https://demo.thingsboard.io/api/v1/provision",
            .method = HTTP_METHOD_POST,
            .timeout_ms = 5000,
            .crt_bundle_attach = esp_crt_bundle_attach,
            .buffer_size = 4096,
            .event_handler =_http_event_handler,
        };

        esp_http_client_handle_t client = esp_http_client_init(&cfg);
        esp_http_client_set_method(client, HTTP_METHOD_POST);
        esp_http_client_set_header(client, "Content-Type", "application/json");
        esp_http_client_set_post_field(client, payload, strlen(payload));

        ESP_LOGI(TAG, "Sending provisioning request...");
        esp_err_t err = esp_http_client_perform(client);

        /* Handle Response and Parse Token */
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "HTTP perform failed: %s", esp_err_to_name(err));
        } else {
            int status_code = esp_http_client_get_status_code(client);
            int cl = esp_http_client_get_content_length(client);

            ESP_LOGI(TAG, "HTTP Status: %d, Content-Length: %d", status_code, cl);

            int len;
            int total = 0;
            char body[512] = {0};

            if (status_code != 200) {
                ESP_LOGE(TAG, "Provisioning failed! HTTP Status Code: %d", status_code);
                /* Error body is in prov_response_buffer */ 
                ESP_LOGE(TAG, "Error body: %s", prov_response_buffer); 
            } else {
                ESP_LOGI(TAG, "Provisioning successful. Reply: %s", prov_response_buffer);

                /* Parse JSON from prov_response_buffer */ 
                cJSON *root = cJSON_Parse(prov_response_buffer);
                if (root) {
                    cJSON *tok = cJSON_GetObjectItem(root, "credentialsValue");
                    if (cJSON_IsString(tok)) {
                        /* Token Found, Store and save */ 
                        strncpy(access_token_cache, tok->valuestring, sizeof(access_token_cache) - 1);
                        provisioned = true;
                        ESP_LOGI(TAG, "Provisioned token: %s", access_token_cache);
                        save_token_to_nvs(access_token_cache);
                        
                        // tb_send_telemetry(); /* Send first telemetry with new token */ 

                    } else {
                        ESP_LOGE(TAG, "Token not found in response! JSON lacks 'credentialsValue'.");
                    }
                    cJSON_Delete(root);
                } else {
                    ESP_LOGE(TAG, "JSON parse failed for empty or invalid response.");
                }
            }
        }

        esp_http_client_cleanup(client);
        vTaskDelete(NULL);
    }
}

void tb_start_provisioning(void)
{
    // Ensure the task has enough stack size (8192 is good for HTTP/JSON ops)
    xTaskCreate(tb_provision_task, "tb_prov", 8192, NULL, 5, NULL);
}