#pragma once
#include "esp_err.h"
#define ESP_ERR_HTTP_CONNECT (0x7000 + 2)
#define ESP_ERR_HTTP_FETCH_HEADER (0x7000 + 4)
typedef enum { HTTP_ADDR_TYPE_UNSPEC = 0, HTTP_ADDR_TYPE_INET = 2, HTTP_ADDR_TYPE_INET6 = 10 } esp_http_client_addr_type_t;
typedef struct {
    const char *url;
    const char *host;
    esp_http_client_addr_type_t addr_type;
} esp_http_client_config_t;
typedef struct esp_http_client *esp_http_client_handle_t;
esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t *config);
esp_err_t esp_http_client_perform(esp_http_client_handle_t client);
int esp_http_client_get_status_code(esp_http_client_handle_t client);
esp_err_t esp_http_client_get_and_clear_last_tls_error(esp_http_client_handle_t client, int *tls_code, int *tls_flags);
esp_err_t esp_http_client_cleanup(esp_http_client_handle_t client);
