#ifndef TB_PROVISIONING_H
#define TB_PROVISIONING_H

#include <stdbool.h>
#include "esp_check.h"
#include "esp_crt_bundle.h"

/* Translator for C++ */
#ifdef __cplusplus
extern "C" {
#endif

extern char access_token_cache[64];

// Start the provisioning task
void tb_start_provisioning(void);

// Check if provisioning completed successfully
bool tb_is_provisioned(void);

// Retrieve saved access token (from RAM cache or NVS)
const char* tb_get_access_token(void);

esp_err_t tb_send_telemetry(void);

#ifdef __cplusplus
}
#endif

#endif // TB_PROVISIONING_H