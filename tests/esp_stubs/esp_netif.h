#pragma once
#include <stdbool.h>
typedef struct esp_netif esp_netif_t;
typedef struct { int type; } esp_ip6_addr_t;
#define ESP_IP6_ADDR_IS_GLOBAL 1
esp_netif_t *esp_netif_get_handle_from_ifkey(const char *if_key);
int esp_netif_get_all_preferred_ip6(esp_netif_t *netif, esp_ip6_addr_t addrs[]);
int esp_netif_ip6_get_addr_type(esp_ip6_addr_t *addr);
