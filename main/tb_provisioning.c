#include "tb_provisioning.h"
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
static char access_token_cache[128] = {0};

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

static void tb_provision_task(void *arg)
{
    vTaskDelay(pdMS_TO_TICKS(300)); /* Let WiFi fully settle */ 

    if (load_token_from_nvs()) {
        ESP_LOGI(TAG, "Already provisioned — skipping provision request");
        vTaskDelete(NULL);
        return;
    }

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

    esp_http_client_config_t cfg = {
        .url = "https://demo.thingsboard.io/api/v1/provision",
        .crt_bundle_attach = esp_crt_bundle_attach,
    };

    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    esp_http_client_set_method(client, HTTP_METHOD_POST);
    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_post_field(client, payload, strlen(payload));

    ESP_LOGI(TAG, "Sending provisioning request...");
    esp_err_t err = esp_http_client_perform(client);

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "HTTP perform failed: %s", esp_err_to_name(err));
        esp_http_client_cleanup(client);
        vTaskDelete(NULL);
        return;
    }

    /* Read response body safely */
    char body[512] = {0};
    int total = 0;
  

    int content_length = esp_http_client_fetch_headers(client);
    if (content_length < 0) {
        ESP_LOGE(TAG, "HTTP fetch headers failed");
    }

    int len = esp_http_client_read_response(client, body, sizeof(body)-1);
    if (len >= 0) {
        body[len] = 0; // Null terminate
        ESP_LOGI(TAG, "Provisioning reply: %s", body);
    } else {
        ESP_LOGE(TAG, "Failed to read response");
    }

    ESP_LOGI(TAG, "Provisioning reply: %s", body);

    /* Parse JSON */ 
    cJSON *root = cJSON_Parse(body);
    if (!root) {
        ESP_LOGE(TAG, "JSON parse failed");
        esp_http_client_cleanup(client);
        vTaskDelete(NULL);
        return;
    }

    cJSON *tok = cJSON_GetObjectItem(root, "credentialsValue");
    if (cJSON_IsString(tok)) {
        strncpy(access_token_cache, tok->valuestring, sizeof(access_token_cache) - 1);
        ESP_LOGI(TAG, "Provisioned token: %s", access_token_cache);

        save_token_to_nvs(access_token_cache);
        provisioned = true;
    } else {
        ESP_LOGE(TAG, "Token not found in response!");
    }

    cJSON_Delete(root);
    esp_http_client_cleanup(client);

    vTaskDelete(NULL);
}

void tb_start_provisioning(void)
{
    xTaskCreate(tb_provision_task, "tb_prov", 8192, NULL, 5, NULL);
}