#ifndef TB_OTA_H
#define TB_OTA_H

#include "esp_ota_ops.h"
#include "esp_https_ota.h"
#include "esp_app_format.h"
#include "esp_http_client.h"
#include "esp_flash_partitions.h"
#include "esp_partition.h"
#include "esp_log.h"
#include "esp_event_base.h"
#include "cJSON.h"
#include "tb_provisioning.h"

typedef struct {
    char fw_title[64];
    char fw_version[32];
    char fw_checksum[128];
    char fw_checksum_algo[16];
} tb_fw_info_t;

void do_ota(void);

void tb_generate_url(void);

#endif // TB_OTA_H