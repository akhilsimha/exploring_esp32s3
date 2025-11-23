idf_component_register(SRCS "tb_ota.c" "tb_provisioning.c" "main.c"
                    INCLUDE_DIRS "."
                    REQUIRES  esp_wifi nvs_flash esp_http_server esp_http_client json mbedtls app_update esp_https_ota)

target_compile_definitions(${COMPONENT_LIB} PUBLIC LOG_LOCAL_LEVEL=ESP_LOG_VERBOSE)
