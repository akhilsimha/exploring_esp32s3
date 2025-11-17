#ifndef TB_PROVISIONING_H
#define TB_PROVISIONING_H

#include <stdbool.h>

/* Translator for C++*/
#ifdef __cplusplus
extern "C" {
#endif


static char access_token_cache[64] = {0};

// Start the provisioning task
void tb_start_provisioning(void);

// Check if provisioning completed successfully
bool tb_is_provisioned(void);

// Retrieve saved access token (from RAM cache or NVS)
const char* tb_get_access_token(void);

#ifdef __cplusplus
}
#endif

#endif // TB_PROVISIONING_H