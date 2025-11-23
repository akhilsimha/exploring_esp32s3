/*******************************************************************************
* Title                 :   Thingsboard OTA
* Filename              :   tb_ota.c
* Author                :   ASN
* Origin Date           :   23/11/2015
* Version               :   1.0.0
* Compiler              :   GCC
* Target                :   ESP32S3
* Notes                 :   None
*******************************************************************************/
#include "tb_ota.h"

static const char *TAG = "https_ota_example";
extern const uint8_t server_cert_pem_start[] asm("_binary_ca_cert_pem_start");
extern const uint8_t server_cert_pem_end[] asm("_binary_ca_cert_pem_end");

#define OTA_URL_SIZE 256

static esp_err_t _http_client_init_cb(esp_http_client_handle_t http_client)
{
    esp_err_t err = ESP_OK;
    /* Uncomment to add custom headers to HTTP request */
    // err = esp_http_client_set_header(http_client, "Custom-Header", "Value");
    return err;
}

void do_ota(void)
{
        /* update handle : set by esp_ota_begin(), must be freed via esp_ota_end() */
    esp_ota_handle_t update_handle = 0 ;
    const esp_partition_t *update_partition = NULL;

    ESP_LOGI("OTA", "Starting OTA example task");

    const esp_partition_t *configured = esp_ota_get_boot_partition();
    const esp_partition_t *running = esp_ota_get_running_partition();

    if (configured != running) {
        ESP_LOGW("OTA", "Configured OTA boot partition at offset 0x%08"PRIx32", but running from offset 0x%08"PRIx32,
                 configured->address, running->address);
        ESP_LOGW("OTA", "(This can happen if either the OTA boot data or preferred boot image become corrupted somehow.)");
    }
    ESP_LOGI("OTA", "Running partition type %d subtype %d (offset 0x%08"PRIx32")",
             running->type, running->subtype, running->address);

    esp_app_desc_t running_app_info;
    esp_ota_get_partition_description(running, &running_app_info);
    ESP_LOGI("OTA", "Current version: %s", running_app_info.version);

    char fw_url[256];
    /* Spaces must be URL-encoded as %20 */
    snprintf(fw_url, sizeof(fw_url),
            "https://demo.thingsboard.io/api/v1/%s/firmware?title=OTA%%20Update%%20Green&version=1.2",
            access_token_cache);

    esp_err_t err;
    esp_http_client_config_t config = {
            .url = fw_url,
            .crt_bundle_attach = esp_crt_bundle_attach,
            .timeout_ms = 15000,
        };

/* Source : https://github.com/espressif/esp-idf/blob/v5.5.1/examples/system/ota/advanced_https_ota/main/advanced_https_ota_example.c#L269 */
    esp_https_ota_config_t ota_config = {
        .http_config = &config,
        .bulk_flash_erase = true,
        .http_client_init_cb = _http_client_init_cb, // Register a callback to be invoked after esp_http_client is initialized
        .partial_http_download = true,
        .max_http_request_size = 32 * 1024, /* TODO: How to calculate this ? */
    };

    esp_https_ota_handle_t https_ota_handle = NULL;
    err = esp_https_ota_begin(&ota_config, &https_ota_handle);
     if (err != ESP_OK) {
         ESP_LOGI("OTA", "Failed `%s`", esp_err_to_name(err));
    }

    bool ota_status = false;

    while (1) {
    err = esp_https_ota_perform(https_ota_handle);

    if (err == ESP_ERR_HTTPS_OTA_IN_PROGRESS) {
            continue;
        } else if (err == ESP_OK) {
            break;
        } else {
            ESP_LOGE("OTA", "OTA perform error: %s", esp_err_to_name(err));
            esp_https_ota_abort(https_ota_handle);
            return;
        }
    }

    /* Finish OTA */
    esp_err_t ota_finish_err = esp_https_ota_finish(https_ota_handle);
    if (ota_finish_err == ESP_OK) {
        ESP_LOGI("OTA", "OTA update successful, rebooting...");
        esp_restart();
    }
}

/* open -> write -> fetch -> read */
static esp_err_t tb_fetch_fw_info(void)
{
    char url[256];
    ESP_LOGI(TAG, "Using access token: %s", access_token_cache);

    snprintf(url, sizeof(url),
             "https://demo.thingsboard.io/api/v1/%s/attributes?sharedKeys=fw_title,fw_version,fw_checksum,fw_checksum_algorithm",
             access_token_cache);

    esp_http_client_config_t cfg = {
        .url = url,
        .method = HTTP_METHOD_GET,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 15000,
    };

    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (!client) {
        ESP_LOGE(TAG, "Failed to init HTTP client");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Opening HTTPS connection (streaming)...");
    if (esp_http_client_open(client, 0) != ESP_OK) {
        ESP_LOGE(TAG, "esp_http_client_open failed");
        esp_http_client_cleanup(client);
        return ESP_FAIL;
    }

    /* For GET we didn't write a body; now fetch headers */
    int content_length = esp_http_client_fetch_headers(client);
    int status = esp_http_client_get_status_code(client);
    ESP_LOGI(TAG, "HTTP %d, Content-Length: %d", status, content_length);

    if (status != 200) {
        ESP_LOGE(TAG, "Server returned HTTP %d", status);
        esp_http_client_close(client);
        esp_http_client_cleanup(client);
        return ESP_FAIL;
    }

    /* Read body in a loop (handles chunked responses reliably) */
    char buffer[512];
    int total = 0;
    int read_len = 0;

    memset(buffer, 0, sizeof(buffer));
    do {
        read_len = esp_http_client_read(client, buffer + total,
                                       sizeof(buffer) - total - 1);
        if (read_len < 0) {
            ESP_LOGE(TAG, "esp_http_client_read failed: %d", read_len);
            esp_http_client_close(client);
            esp_http_client_cleanup(client);
            return ESP_FAIL;
        }
        if (read_len > 0) total += read_len;

        /* if buffer is full, stop (avoid overflow) */
        if (total >= (int)sizeof(buffer) - 1) break;

    } while (read_len > 0);

    buffer[total] = '\0';
    ESP_LOGI(TAG, "FW attribute payload: %s", buffer);

    esp_http_client_close(client);
    esp_http_client_cleanup(client);

    /* --- Parse JSON --- */
    cJSON *root = cJSON_Parse(buffer);
    if (!root) {
        ESP_LOGE(TAG, "JSON parse error");
        return ESP_FAIL;
    }

    cJSON *shared = cJSON_GetObjectItem(root, "shared");
    if (!shared) {
        ESP_LOGE(TAG, "Missing 'shared' object");
        cJSON_Delete(root);
        return ESP_FAIL;
    }

    cJSON *title = cJSON_GetObjectItem(shared, "fw_title");
    cJSON *ver   = cJSON_GetObjectItem(shared, "fw_version");
    cJSON *chks  = cJSON_GetObjectItem(shared, "fw_checksum");
    cJSON *algo  = cJSON_GetObjectItem(shared, "fw_checksum_algorithm");

    if (!cJSON_IsString(title) || !cJSON_IsString(ver) ||
        !cJSON_IsString(chks)  || !cJSON_IsString(algo)) {
        ESP_LOGE(TAG, "One or more firmware attributes missing or wrong type");
        cJSON_Delete(root);
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "FW Title: %s", title->valuestring);
    ESP_LOGI(TAG, "FW Version: %s", ver->valuestring);
    ESP_LOGI(TAG, "FW Checksum: %s", chks->valuestring);
    ESP_LOGI(TAG, "FW Algo: %s", algo->valuestring);

    do_ota();

    /* TODO: store into a struct / build URL from these values */
    cJSON_Delete(root);
    return ESP_OK;
}

static void tb_fetch_fw_info_task(void *arg)
{
    esp_err_t err = tb_fetch_fw_info();
    if (err == ESP_OK) {
        ESP_LOGI("TB_OTA", "Firmware attributes fetched successfully");
    } else {
        ESP_LOGE("TB_OTA", "Failed to fetch FW attributes (%s)", esp_err_to_name(err));
    }

    vTaskDelete(NULL);
}

void tb_generate_url(void)
{
    xTaskCreate(tb_fetch_fw_info_task, "tb_fw_info", 8192, NULL, 5, NULL);
}
