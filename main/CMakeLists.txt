idf_component_register(SRCS "tb_provisioning.c" "main.c"
                    INCLUDE_DIRS "."
                    REQUIRES  esp_wifi nvs_flash esp_http_server esp_http_client json mbedtls)

target_compile_definitions(${COMPONENT_LIB} PUBLIC LOG_LOCAL_LEVEL=ESP_LOG_VERBOSE)
