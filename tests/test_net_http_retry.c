#include <assert.h>
#include <stdbool.h>
#include <stdint.h>

#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_tls_errors.h"
#include "net_http.h"

#define FIVE_MINUTES_US (5 * 60 * 1000000LL)

typedef struct {
    esp_err_t err;
    int status;
    esp_err_t tls_err;
    int tls_code;
    int tls_flags;
} attempt_t;

struct esp_http_client {
    int unused;
};
struct esp_netif {
    int unused;
};

static struct esp_http_client client;
static struct esp_netif station;
static int64_t now;
static bool global_ipv6;
static const attempt_t *script;
static int attempts;
static esp_http_client_addr_type_t families[2];
static bool open_client;

int64_t esp_timer_get_time(void) { return now; }
esp_netif_t *esp_netif_get_handle_from_ifkey(const char *if_key) { (void)if_key; return &station; }
int esp_netif_ip6_get_addr_type(esp_ip6_addr_t *addr) { return addr->type; }

int esp_netif_get_all_preferred_ip6(esp_netif_t *netif, esp_ip6_addr_t addrs[])
{
    assert(netif == &station);
    addrs[0].type = global_ipv6 ? ESP_IP6_ADDR_IS_GLOBAL : 0;
    return 1;
}

esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t *config)
{
    assert(attempts < 2 && !open_client);
    families[attempts] = config->addr_type;
    open_client = true;
    return &client;
}

esp_err_t esp_http_client_perform(esp_http_client_handle_t c) { assert(c == &client && open_client); return script[attempts].err; }
int esp_http_client_get_status_code(esp_http_client_handle_t c) { (void)c; return script[attempts].status; }

esp_err_t esp_http_client_get_and_clear_last_tls_error(esp_http_client_handle_t c, int *tls_code, int *tls_flags)
{
    assert(c == &client && open_client); // read before cleanup frees the transport
    *tls_code = script[attempts].tls_code;
    *tls_flags = script[attempts].tls_flags;
    return script[attempts].tls_err;
}

esp_err_t esp_http_client_cleanup(esp_http_client_handle_t c)
{
    assert(c == &client && open_client);
    open_client = false;
    attempts++;
    return ESP_OK;
}

static esp_err_t run(const attempt_t *steps, int *status)
{
    esp_http_client_config_t config = {.url = "https://mempool.space/api/v1/blocks"};
    script = steps;
    attempts = 0;
    return net_http_perform(&config, status);
}

static const attempt_t ok_ipv4 = {ESP_OK, 200, ESP_OK, 0, 0};

static void test_pre_tls_failures_retry_over_ipv4_and_skip_ipv6(void)
{
    const esp_err_t pre_tls[] = {
        ESP_ERR_ESP_TLS_CANNOT_RESOLVE_HOSTNAME,
        ESP_ERR_ESP_TLS_CANNOT_CREATE_SOCKET,
        ESP_ERR_ESP_TLS_FAILED_CONNECT_TO_HOST,
        ESP_ERR_ESP_TLS_CONNECTION_TIMEOUT,
    };
    for (unsigned i = 0; i < sizeof(pre_tls) / sizeof(pre_tls[0]); i++) {
        now += FIVE_MINUTES_US;
        const attempt_t steps[] = {{ESP_ERR_HTTP_CONNECT, 0, pre_tls[i], 0, 0}, ok_ipv4};
        int status = 0;
        assert(run(steps, &status) == ESP_OK && status == 200);
        assert(attempts == 2 && families[0] == HTTP_ADDR_TYPE_INET6 && families[1] == HTTP_ADDR_TYPE_INET);

        // IPv6 is skipped for five minutes, then preferred again.
        now += FIVE_MINUTES_US - 1;
        assert(run(&ok_ipv4, &status) == ESP_OK && attempts == 1 && families[0] == HTTP_ADDR_TYPE_UNSPEC);
        now += 1;
        assert(run(&ok_ipv4, &status) == ESP_OK && attempts == 1 && families[0] == HTTP_ADDR_TYPE_INET6);
    }
}

static void test_tls_and_other_failures_do_not_retry(void)
{
    const attempt_t failures[] = {
        {ESP_ERR_HTTP_CONNECT, 0, ESP_ERR_MBEDTLS_SSL_HANDSHAKE_FAILED, 0x2700, 0x08}, // certificate rejected
        {ESP_ERR_HTTP_CONNECT, 0, ESP_ERR_MBEDTLS_SSL_HANDSHAKE_FAILED, 0x7780, 0},    // handshake alert
        {ESP_ERR_HTTP_CONNECT, 0, ESP_ERR_ESP_TLS_CONNECTION_TIMEOUT, 0, 0x08},        // TLS flags set
        {ESP_ERR_HTTP_CONNECT, 0, ESP_OK, 0, 0},                                       // unknown cause
        {ESP_ERR_HTTP_FETCH_HEADER, 0, ESP_OK, 0, 0},                                  // request sent
        {ESP_FAIL, 0, ESP_OK, 0, 0},
        {ESP_OK, 503, ESP_OK, 0, 0},
    };
    for (unsigned i = 0; i < sizeof(failures) / sizeof(failures[0]); i++) {
        now += FIVE_MINUTES_US;
        int status = -1;
        assert(run(&failures[i], &status) == failures[i].err && status == failures[i].status);
        assert(attempts == 1 && families[0] == HTTP_ADDR_TYPE_INET6);
        // No IPv6 skip was recorded.
        assert(run(&ok_ipv4, &status) == ESP_OK && families[0] == HTTP_ADDR_TYPE_INET6);
    }
}

static void test_without_global_ipv6_a_single_default_request_is_made(void)
{
    global_ipv6 = false;
    now += FIVE_MINUTES_US;
    const attempt_t dns_failure = {ESP_ERR_HTTP_CONNECT, 0, ESP_ERR_ESP_TLS_CANNOT_RESOLVE_HOSTNAME, 0, 0};
    int status = -1;
    assert(run(&dns_failure, &status) == ESP_ERR_HTTP_CONNECT && status == 0);
    assert(attempts == 1 && families[0] == HTTP_ADDR_TYPE_UNSPEC);
    global_ipv6 = true;
}

int main(void)
{
    global_ipv6 = true;
    test_pre_tls_failures_retry_over_ipv4_and_skip_ipv6();
    test_tls_and_other_failures_do_not_retry();
    test_without_global_ipv6_a_single_default_request_is_made();
    return 0;
}
