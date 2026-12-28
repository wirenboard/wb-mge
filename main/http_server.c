#include "http_server.h"
#include "http_server_register.h"
#include "host_check.h"
#include "auth.h"
#include "wifi_scan.h"
#include "settings_manager.h"
#include "info_handlers.h"
#include "cmd_handler.h"
#include "ota_handler.h"
#include "wb_test.h"
#include "bridge/sniffer.h"
#include "bridge/cache_multimaster.h"
#include "bridge/port_manager.h"
#include "coverage_dump.h"

#include <esp_http_server.h>
#include <sys/param.h>
#include <string.h>
#include <stdio.h>

#include "esp_log.h"
#include "setting_items.h"
#include "sys_info.h"

#define MAX_URI_HANDLERS                    40          // Headroom for all endpoints (incl. per-port mode/send/cache handlers)
#define STACK_SIZE                          (1024 * 6)
// The four browser security headers below plus at most four of a handler's own (Content-Encoding,
// ETag, Cache-Control, Set-Cookie or Content-Disposition), with room to spare.
#define MAX_RESP_HEADERS                    12

#define WEB_PORT_FALLBACK                   HTTP_SERVER_DEFAULT_PORT    // Used if unable to read from settings

// Buffer size is chosen to be larger than the HTTP header size

static const char *TAG = "http_server";

extern const uint8_t favicon_start[] asm("_binary_favicon_webp_start");
extern const uint8_t favicon_end[] asm("_binary_favicon_webp_end");

extern const uint8_t index_css_start[] asm("_binary_index_css_gz_start");
extern const uint8_t index_css_end[] asm("_binary_index_css_gz_end");

extern const uint8_t index_js_start[] asm("_binary_index_js_gz_start");
extern const uint8_t index_js_end[] asm("_binary_index_js_gz_end");

extern const uint8_t index_html_start[] asm("_binary_index_html_gz_start");
extern const uint8_t index_html_end[] asm("_binary_index_html_gz_end");

// Roboto Latin subset — embedded RAW from frontend/dist/ (woff2 is already compressed)
extern const uint8_t roboto_latin_start[] asm("_binary_roboto_latin_wght_normal_woff2_start");
extern const uint8_t roboto_latin_end[]   asm("_binary_roboto_latin_wght_normal_woff2_end");

// Roboto Cyrillic subset — embedded RAW from frontend/dist/ (woff2 is already compressed)
extern const uint8_t roboto_cyrillic_start[] asm("_binary_roboto_cyrillic_wght_normal_woff2_start");
extern const uint8_t roboto_cyrillic_end[]   asm("_binary_roboto_cyrillic_wght_normal_woff2_end");

// Roboto Cyrillic-ext subset — embedded RAW from frontend/dist/ (covers Kazakh, Ukrainian extended)
extern const uint8_t roboto_cyrillic_ext_start[] asm("_binary_roboto_cyrillic_ext_wght_normal_woff2_start");
extern const uint8_t roboto_cyrillic_ext_end[]   asm("_binary_roboto_cyrillic_ext_wght_normal_woff2_end");



static const httpd_config_t httpd_default_config = HTTPD_DEFAULT_CONFIG();

static httpd_handle_t http_server = NULL;
static httpd_config_t httpd_current_config = {0};

// Per-asset ETag strings derived from the firmware build identity, precomputed
// once in http_server_init(). 96 bytes comfortably fits the git-describe string
// (bounded by FIRMWARE_GIT_INFO_LEN, ~50 chars) plus the surrounding quotes and
// the per-asset suffix.
#define ETAG_BUF_SIZE   96
static char s_etag_html[ETAG_BUF_SIZE] = {0};
static char s_etag_js[ETAG_BUF_SIZE]   = {0};
static char s_etag_css[ETAG_BUF_SIZE]  = {0};

#define HTTP_SERVER_MISDIRECTED_STATUS      "421 Misdirected Request"
#define HTTP_SERVER_MISDIRECTED_TYPE        "text/plain; charset=utf-8"
#define HTTP_SERVER_MISDIRECTED_BODY_SIZE   1024

// What a person sees in the browser after opening the device by a name it does not answer to. It
// names neither the device nor its address: a rebound page reads this reply too.
#define HTTP_SERVER_MISDIRECTED_FORMAT \
    "421 Misdirected Request\n" \
    "\n" \
    "This device does not accept requests for the name \"%s\".\n" \
    "Open the web interface by the device's IP address and add this name\n" \
    "to \"Allowed names\" on the System page.\n"

#define HTTP_SERVER_FORBIDDEN_STATUS        "403 Forbidden"

// Set on every reply of a registered handler. The policy lets the page load only its own files,
// images inlined in its stylesheet and the firmware image from the release server, and nothing may
// put it into a frame: a page of another site cannot overlay it to steal clicks. The browser must
// not guess another type than the one a reply names.
#define HTTP_SERVER_CONTENT_SECURITY_POLICY \
    "default-src 'self'; img-src 'self' data:; connect-src 'self' https://fw-releases.wirenboard.com; " \
    "object-src 'none'; base-uri 'self'; form-action 'self'; frame-ancestors 'none'"

// What a person sees after a page of another site sent the device a request that changes something.
#define HTTP_SERVER_FOREIGN_ORIGIN_BODY \
    "403 Forbidden\n" \
    "\n" \
    "This device does not accept changes from pages of another site.\n" \
    "Open the web interface of the device by its address or name.\n"

// The names the Host check lets through, kept here because the check runs on every request and a
// read of the settings storage is slow: on a busy device it delayed every handler, the WebSocket
// ones included, by a noticeable time. Read again once either of the two settings has been written,
// or after a read that failed, and only then: a write of any other setting, such as the port mode a
// client often sets right before it opens the sniffer WebSocket, leaves them be. Only the server task
// uses it, so it needs no lock.
typedef struct {
    bool valid;
    uint32_t hostname_generation;
    uint32_t allowed_names_generation;
    char hostname[SETTING_ITEM_MAX_STR_LEN];
    char allowed_names[SETTING_ITEM_MAX_STR_LEN];
} http_server_device_names_t;

static http_server_device_names_t device_names;

static const http_server_device_names_t *http_server_device_names(void)
{
    // The generations are taken before the reads: a write landing in between moves one of them once
    // more, and the next request reads the names again.
    uint32_t hostname_generation = setting_items_generation(KEY_HOSTNAME);
    uint32_t allowed_names_generation = setting_items_generation(KEY_ALLOWED_HOSTS);
    if ((!device_names.valid) || (device_names.hostname_generation != hostname_generation) ||
        (device_names.allowed_names_generation != allowed_names_generation))
    {
        // A failed read is not kept: it leaves the name empty for this request, and the next one
        // reads the names again instead of answering by the defaults until the next write.
        bool hostname_read = (setting_items_read_stored(KEY_HOSTNAME, device_names.hostname) == ESP_OK);
        bool allowed_names_read =
            (setting_items_read_stored(KEY_ALLOWED_HOSTS, device_names.allowed_names) == ESP_OK);
        device_names.hostname_generation = hostname_generation;
        device_names.allowed_names_generation = allowed_names_generation;
        device_names.valid = (hostname_read && allowed_names_read);
    }
    return &device_names;
}

// Answers a request whose Host is not a name of the device and returns true; returns false when
// the request may go on to its handler. Kept out of line so that its buffers are off the stack by
// the time the handler runs: the httpd stack is sized for the handlers, not for this check.
static bool __attribute__((noinline)) http_server_refuse_foreign_host(httpd_req_t *req, bool is_websocket)
{
    size_t host_len = httpd_req_get_hdr_value_len(req, "Host");
    if (host_len == 0) {
        return false;
    }

    // A longer value comes back cut (ESP_ERR_HTTPD_RESULT_TRUNC), which is enough to name it.
    char host[HOST_CHECK_MAX_HOST_LEN + 1] = {0};
    httpd_req_get_hdr_value_str(req, "Host", host, sizeof(host));

    if (host_len <= HOST_CHECK_MAX_HOST_LEN) {
        const http_server_device_names_t *names = http_server_device_names();
        if (host_check_is_allowed(host, names->hostname, names->allowed_names)) {
            return false;
        }
    }

    char name[HOST_CHECK_MAX_ECHO_LEN + 1] = {0};
    host_check_name_for_reply(host, name, sizeof(name));
    ESP_LOGW(TAG, "Refused %s for Host \"%s\"", req->uri, name);

    // The handshake answer (101) has left before a WebSocket handler runs, so the connection can
    // only be closed, as it is for an upgrade without a session.
    if (is_websocket && (httpd_req_get_hdr_value_len(req, "Upgrade") > 0)) {
        httpd_sess_trigger_close(req->handle, httpd_req_to_sockfd(req));
        return true;
    }

    char body[HTTP_SERVER_MISDIRECTED_BODY_SIZE];
    int body_len = snprintf(body, sizeof(body), HTTP_SERVER_MISDIRECTED_FORMAT, name);
    if ((body_len < 0) || ((size_t)body_len >= sizeof(body))) {
        body_len = (int)strlen(body);
    }
    httpd_resp_set_status(req, HTTP_SERVER_MISDIRECTED_STATUS);
    httpd_resp_set_type(req, HTTP_SERVER_MISDIRECTED_TYPE);
    httpd_resp_send(req, body, body_len);
    return true;
}

// Answers a request that changes something and comes from a page of another site, and returns
// true; returns false when the request may go on to its handler. The browser does not let another
// site read the answers to the rest, so only those requests and WebSocket upgrades are checked.
// Kept out of line for the same reason as the Host check.
static bool __attribute__((noinline)) http_server_refuse_foreign_origin(httpd_req_t *req, bool is_websocket)
{
    bool is_upgrade = (is_websocket && (httpd_req_get_hdr_value_len(req, "Upgrade") > 0));
    bool is_read = ((req->method == HTTP_GET) || (req->method == HTTP_HEAD) || (req->method == HTTP_OPTIONS));
    if (is_read && (!is_upgrade)) {
        return false;
    }

    size_t origin_len = httpd_req_get_hdr_value_len(req, "Origin");
    if (origin_len == 0) {
        return false;
    }

    // A longer value is refused as it is: it is not read at all.
    if (origin_len <= HOST_CHECK_MAX_ORIGIN_LEN) {
        char origin[HOST_CHECK_MAX_ORIGIN_LEN + 1] = {0};
        char host[HOST_CHECK_MAX_HOST_LEN + 1] = {0};
        httpd_req_get_hdr_value_str(req, "Origin", origin, sizeof(origin));
        if (httpd_req_get_hdr_value_len(req, "Host") <= HOST_CHECK_MAX_HOST_LEN) {
            httpd_req_get_hdr_value_str(req, "Host", host, sizeof(host));
        }
        if (host_check_origin_is_allowed(origin, host)) {
            return false;
        }
    }

    ESP_LOGW(TAG, "Refused %s from a page of another site", req->uri);

    if (is_upgrade) {
        httpd_sess_trigger_close(req->handle, httpd_req_to_sockfd(req));
        return true;
    }

    httpd_resp_set_status(req, HTTP_SERVER_FORBIDDEN_STATUS);
    httpd_resp_set_type(req, HTTP_SERVER_MISDIRECTED_TYPE);
    httpd_resp_send(req, HTTP_SERVER_FOREIGN_ORIGIN_BODY, strlen(HTTP_SERVER_FOREIGN_ORIGIN_BODY));
    return true;
}

// Answers a request that needs a session and comes without one (401) and returns true; returns
// false when it may go on, as every request may while no password is set. A WebSocket upgrade is
// closed instead, without a reply: its 101 has left already.
static bool http_server_refuse_without_session(httpd_req_t *req, bool is_websocket)
{
    if (is_websocket && (httpd_req_get_hdr_value_len(req, "Upgrade") > 0)) {
        auth_session_id_t session = {0};
        auth_request_session(req, &session);
        if (auth_session_is_alive(&session)) {
            return false;
        }
        ESP_LOGW(TAG, "Refused %s without a session", req->uri);
        httpd_sess_trigger_close(req->handle, httpd_req_to_sockfd(req));
        return true;
    }
    return (!auth_middleware_check(req));
}

static void http_server_set_security_headers(httpd_req_t *req)
{
    httpd_resp_set_hdr(req, "Content-Security-Policy", HTTP_SERVER_CONTENT_SECURITY_POLICY);
    httpd_resp_set_hdr(req, "X-Frame-Options", "DENY");
    httpd_resp_set_hdr(req, "X-Content-Type-Options", "nosniff");
    httpd_resp_set_hdr(req, "Referrer-Policy", "no-referrer");
}

// Errors the server answers by itself before any handler runs: an unknown URI, a method the URI does
// not take, a request it cannot parse, a timeout. The reply is the default one with the security
// headers every other reply has, and the connection is closed after it, as it is by default.
static esp_err_t http_server_send_own_error(httpd_req_t *req, httpd_err_code_t error)
{
    http_server_set_security_headers(req);
    httpd_resp_send_err(req, error, NULL);
    return ESP_FAIL;
}

// The server hands the handler the user_ctx it was registered with: here the descriptor the caller
// registered, which is static, so it carries the real handler and its own user_ctx. The checks run
// in this order: Host, Origin, session.
static esp_err_t http_server_run_checked(httpd_req_t *req, bool needs_session)
{
    const httpd_uri_t *registered = (const httpd_uri_t *)req->user_ctx;
    req->user_ctx = registered->user_ctx;

    // Not on a WebSocket: the handshake reply is the server's own, and frames have no headers.
    if (!registered->is_websocket) {
        http_server_set_security_headers(req);
    }

    // Frames of an open WebSocket carry no headers: their connection passed the checks at the handshake.
    bool is_frame = (registered->is_websocket && (req->method != HTTP_GET));
    if ((!is_frame) &&
        (http_server_refuse_foreign_host(req, registered->is_websocket) ||
         http_server_refuse_foreign_origin(req, registered->is_websocket) ||
         (needs_session && http_server_refuse_without_session(req, registered->is_websocket))))
    {
        return ESP_OK;
    }
    return registered->handler(req);
}

static esp_err_t http_server_checked_handler(httpd_req_t *req)
{
    return http_server_run_checked(req, true);
}

static esp_err_t http_server_public_checked_handler(httpd_req_t *req)
{
    return http_server_run_checked(req, false);
}

static esp_err_t http_server_register_checked(httpd_handle_t server, const httpd_uri_t *uri,
                                              esp_err_t (*checked_handler)(httpd_req_t *req))
{
    if ((uri == NULL) || (uri->handler == NULL)) {
        return ESP_ERR_INVALID_ARG;
    }

    httpd_uri_t checked_uri = *uri;
    checked_uri.handler = checked_handler;
    checked_uri.user_ctx = (void *)uri;
    return httpd_register_uri_handler(server, &checked_uri);
}

esp_err_t http_server_register_uri_handler(httpd_handle_t server, const httpd_uri_t *uri)
{
    return http_server_register_checked(server, uri, http_server_checked_handler);
}

esp_err_t http_server_register_public_uri_handler(httpd_handle_t server, const httpd_uri_t *uri)
{
    return http_server_register_checked(server, uri, http_server_public_checked_handler);
}

// Serve a gzip-compressed shell asset with ETag-based revalidation.
// If the client's If-None-Match matches this asset's ETag, reply 304 Not Modified
// with an empty body; otherwise reply 200 with the gzip body. Cache-Control:
// no-cache tells the browser to store the asset but always revalidate it, so a
// new firmware build (new ETag) is always picked up.
static esp_err_t serve_cached_asset(httpd_req_t *req, const char *ctype,
                                    const uint8_t *start, const uint8_t *end,
                                    const char *etag)
{
    char inm[ETAG_BUF_SIZE] = {0};
    if (httpd_req_get_hdr_value_str(req, "If-None-Match", inm, sizeof(inm)) == ESP_OK &&
        strcmp(inm, etag) == 0) {
        httpd_resp_set_status(req, "304 Not Modified");
        httpd_resp_set_hdr(req, "ETag", etag);
        httpd_resp_send(req, NULL, 0);
        return ESP_OK;
    }

    httpd_resp_set_type(req, ctype);
    httpd_resp_set_hdr(req, "Content-Encoding", "gzip");
    httpd_resp_set_hdr(req, "ETag", etag);
    httpd_resp_set_hdr(req, "Cache-Control", "no-cache");
    httpd_resp_send(req, (const char *)start, end - start);
    return ESP_OK;
}


static esp_err_t index_html_get_handler(httpd_req_t *req)
{
    return serve_cached_asset(req, "text/html", index_html_start, index_html_end, s_etag_html);
}

static esp_err_t index_css_get_handler(httpd_req_t *req)
{
    ESP_LOGI(TAG, "%s", __func__);
    return serve_cached_asset(req, "text/css", index_css_start, index_css_end, s_etag_css);
}

static esp_err_t index_js_get_handler(httpd_req_t *req)
{
    ESP_LOGI(TAG, "%s", __func__);
    return serve_cached_asset(req, "application/javascript", index_js_start, index_js_end, s_etag_js);
}

static esp_err_t roboto_latin_get_handler(httpd_req_t *req)
{
    // woff2 is already compressed and embedded raw, so no Content-Encoding here.
    httpd_resp_set_type(req, "font/woff2");
    httpd_resp_set_hdr(req, "Cache-Control", "public, max-age=31536000, immutable");
    httpd_resp_send(req, (const char *)roboto_latin_start, roboto_latin_end - roboto_latin_start);
    return ESP_OK;
}

static esp_err_t roboto_cyrillic_get_handler(httpd_req_t *req)
{
    // woff2 is already compressed and embedded raw, so no Content-Encoding here.
    httpd_resp_set_type(req, "font/woff2");
    httpd_resp_set_hdr(req, "Cache-Control", "public, max-age=31536000, immutable");
    httpd_resp_send(req, (const char *)roboto_cyrillic_start, roboto_cyrillic_end - roboto_cyrillic_start);
    return ESP_OK;
}

static esp_err_t roboto_cyrillic_ext_get_handler(httpd_req_t *req)
{
    // woff2 is already compressed and embedded raw, so no Content-Encoding here.
    httpd_resp_set_type(req, "font/woff2");
    httpd_resp_set_hdr(req, "Cache-Control", "public, max-age=31536000, immutable");
    httpd_resp_send(req, (const char *)roboto_cyrillic_ext_start, roboto_cyrillic_ext_end - roboto_cyrillic_ext_start);
    return ESP_OK;
}


static esp_err_t favicon_get_handler(httpd_req_t *req)
{
    // webp is already compressed and embedded raw, so no Content-Encoding here.
    httpd_resp_set_type(req, "image/webp");
    httpd_resp_send(req, (const char *)favicon_start, favicon_end - favicon_start);
    return ESP_OK;
}

static const httpd_uri_t auth_post = {
    .uri = "/auth",
    .method = HTTP_POST,
    .handler = auth_login_handler,
    .user_ctx = NULL,
};
static const httpd_uri_t session_get = {
    .uri = "/session",
    .method = HTTP_GET,
    .handler = auth_session_check_handler,
    .user_ctx = NULL,
};
static const httpd_uri_t logout_post = {
    .uri = "/logout",
    .method = HTTP_POST,
    .handler = auth_logout_handler,
    .user_ctx = NULL,
};
static const httpd_uri_t index_get = {
    .uri = "/",
    .method = HTTP_GET,
    .handler = index_html_get_handler,
    .user_ctx = NULL,
};
static const httpd_uri_t favicon_get = {
    .uri = "/favicon.webp",
    .method = HTTP_GET,
    .handler = favicon_get_handler,
    .user_ctx = NULL,
};
static const httpd_uri_t roboto_latin_get = {
    .uri       = "/roboto-latin-wght-normal.woff2",
    .method    = HTTP_GET,
    .handler   = roboto_latin_get_handler,
    .user_ctx  = NULL,
};
static const httpd_uri_t roboto_cyrillic_get = {
    .uri       = "/roboto-cyrillic-wght-normal.woff2",
    .method    = HTTP_GET,
    .handler   = roboto_cyrillic_get_handler,
    .user_ctx  = NULL,
};
static const httpd_uri_t roboto_cyrillic_ext_get = {
    .uri       = "/roboto-cyrillic-ext-wght-normal.woff2",
    .method    = HTTP_GET,
    .handler   = roboto_cyrillic_ext_get_handler,
    .user_ctx  = NULL,
};
static const httpd_uri_t index_css_get = {
    .uri = "/index.css",
    .method = HTTP_GET,
    .handler = index_css_get_handler,
    .user_ctx = NULL,
};
static const httpd_uri_t index_js_get = {
    .uri = "/index.js",
    .method = HTTP_GET,
    .handler = index_js_get_handler,
    .user_ctx = NULL,
};
static const httpd_uri_t update_post = {
    .uri = "/update",
    .method = HTTP_POST,
    .handler = ota_update_post_handler,
    .user_ctx = NULL,
};
static const httpd_uri_t info_get = {
    .uri = "/info",
    .method = HTTP_GET,
    .handler = info_get_handler,
    .user_ctx = NULL,
};
static const httpd_uri_t settings_get = {
    .uri = "/settings",
    .method = HTTP_GET,
    .handler = settings_get_handler,
    .user_ctx = NULL,
};
static const httpd_uri_t settings_post = {
    .uri = "/settings",
    .method = HTTP_POST,
    .handler = settings_post_handler,
    .user_ctx = NULL,
};
static const httpd_uri_t cmd_post = {
    .uri = "/cmd",
    .method = HTTP_POST,
    .handler = cmd_post_handler,
    .user_ctx = NULL,
};
static const httpd_uri_t wifi_scan_start_post = {
    .uri = "/wifi_scan/start",
    .method = HTTP_POST,
    .handler = wifi_scan_start_handler,
    .user_ctx = NULL,
};
static const httpd_uri_t wifi_scan_results_get = {
    .uri = "/wifi_scan/results",
    .method = HTTP_GET,
    .handler = wifi_scan_results_handler,
    .user_ctx = NULL,
};
static const httpd_uri_t ap_clients_get = {
    .uri = "/ap_clients",
    .method = HTTP_GET,
    .handler = ap_clients_get_handler,
    .user_ctx = NULL,
};
static const httpd_uri_t uptime_get = {
    .uri = "/uptime",
    .method = HTTP_GET,
    .handler = uptime_get_handler,
    .user_ctx = NULL,
};
static const httpd_uri_t wb_test_get = {
    .uri = "/wb_test",
    .method = HTTP_GET,
    .handler = wb_test_get_handler,
    .user_ctx = NULL,
};
static const httpd_uri_t wb_test_post = {
    .uri = "/wb_test",
    .method = HTTP_POST,
    .handler = wb_test_post_handler,
    .user_ctx = NULL,
};
static const httpd_uri_t hostname_get = {
    .uri = "/hostname",
    .method = HTTP_GET,
    .handler = hostname_get_handler,
    .user_ctx = NULL,
};


static uint16_t get_web_port_setting(void)
{
    uint16_t web_port = (uint16_t)setting_items_read_int(KEY_WEB_PORT);
    if (web_port == 0) {
        web_port = WEB_PORT_FALLBACK;   // Fallback to default port
        ESP_LOGW(TAG, "Using default web port: %u", web_port);
    }
    return web_port;
}


esp_err_t http_server_init(void)
{
    return http_server_init_port(get_web_port_setting());
}


esp_err_t http_server_init_port(uint16_t port)
{
    memcpy(&httpd_current_config, &httpd_default_config, sizeof(httpd_current_config));
    httpd_current_config.max_uri_handlers = MAX_URI_HANDLERS;
    httpd_current_config.stack_size = STACK_SIZE;
    httpd_current_config.max_open_sockets = HTTP_SERVER_MAX_OPEN_SOCKETS;
    httpd_current_config.max_resp_headers = MAX_RESP_HEADERS;
    httpd_current_config.server_port = port;
    httpd_current_config.recv_wait_timeout = HTTP_RECV_WAIT_TIMEOUT_S;
    httpd_current_config.send_wait_timeout = HTTP_SEND_WAIT_TIMEOUT_S;
    // With every slot taken the server would stop accepting at all, and a client that went away
    // without closing, or one that only holds its connection, would lock everybody out of the web
    // interface. Close the least recently used session instead to take the new client; the sniffer
    // page reconnects its WebSocket by itself if that was the one.
    httpd_current_config.lru_purge_enable = true;

    // Precompute per-asset ETags from the firmware build identity. sys_info is
    // populated by sys_info_init(), which runs before http_server_init(). The
    // per-asset suffix keeps each URL's ETag unique; fall back gracefully if the
    // git-describe string is empty.
    const char *build_id = sys_info.firmware_git_info;
    if (build_id[0] == '\0') {
        build_id = sys_info.firmware_ver;
    }
    if (build_id[0] == '\0') {
        build_id = "dev";
    }
    snprintf(s_etag_html, sizeof(s_etag_html), "\"%s-html\"", build_id);
    snprintf(s_etag_js,   sizeof(s_etag_js),   "\"%s-js\"",   build_id);
    snprintf(s_etag_css,  sizeof(s_etag_css),  "\"%s-css\"",  build_id);

    if (wifi_scan_init() != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize WiFi scan module");
        return ESP_FAIL;
    }

    if (auth_init() != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize authentication module");
        return ESP_FAIL;
    }

    if (httpd_start(&http_server, &httpd_current_config) == ESP_OK) {
        for (int error = 0; error < HTTPD_ERR_CODE_MAX; error++) {
            httpd_register_err_handler(http_server, (httpd_err_code_t)error, http_server_send_own_error);
        }

        // Without a session: the login, the logout (a no-op then) and what the login page needs.
        http_server_register_public_uri_handler(http_server, &auth_post);
        http_server_register_public_uri_handler(http_server, &logout_post);
        http_server_register_public_uri_handler(http_server, &hostname_get);
        http_server_register_public_uri_handler(http_server, &index_get);
        http_server_register_public_uri_handler(http_server, &index_css_get);
        http_server_register_public_uri_handler(http_server, &index_js_get);
        http_server_register_public_uri_handler(http_server, &favicon_get);
        http_server_register_public_uri_handler(http_server, &roboto_latin_get);
        http_server_register_public_uri_handler(http_server, &roboto_cyrillic_get);
        http_server_register_public_uri_handler(http_server, &roboto_cyrillic_ext_get);

        // Everything else needs a session while a password is set.
        http_server_register_uri_handler(http_server, &session_get);

        http_server_register_uri_handler(http_server, &update_post);
        http_server_register_uri_handler(http_server, &info_get);
        http_server_register_uri_handler(http_server, &settings_get);
        http_server_register_uri_handler(http_server, &settings_post);
        http_server_register_uri_handler(http_server, &cmd_post);
        http_server_register_uri_handler(http_server, &wifi_scan_start_post);
        http_server_register_uri_handler(http_server, &wifi_scan_results_get);
        http_server_register_uri_handler(http_server, &ap_clients_get);
        http_server_register_uri_handler(http_server, &uptime_get);
        http_server_register_uri_handler(http_server, &wb_test_get);
        http_server_register_uri_handler(http_server, &wb_test_post);
        sniffer_register_handlers(http_server);
        cache_multimaster_register_handlers(http_server);
        port_manager_register_handlers(http_server);
#ifdef COVERAGE_BUILD
        coverage_dump_register_handlers(http_server);
#endif
    }

    if (http_server == NULL) {
        ESP_LOGE(TAG, "Failed to start HTTP server");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "HTTP server started on port: %u", httpd_current_config.server_port);
    return ESP_OK;
}


esp_err_t http_server_deinit(void)
{
    if (http_server != NULL) {
        // The sniffer keeps the handle for its WebSocket client and checks that client's session
        // from a timer: it has to let go of the handle before httpd_stop() frees it.
        sniffer_forget_server();
        esp_err_t ret = httpd_stop(http_server);
        if (ret == ESP_OK) {
            ESP_LOGW(TAG, "HTTP server stopped");
        } else {
            ESP_LOGW(TAG, "Failed to stop HTTP server");
        }
        http_server = NULL;
        return ret;
    }
    return ESP_OK;  // HTTP server not started -> deinitialized
}


uint16_t http_server_get_port(void)
{
    if (http_server == NULL) {
        return 0;   // not listening: nothing to hand over, nothing to roll back to
    }
    return httpd_current_config.server_port;
}


esp_err_t http_server_queue_work(void (*work)(void *arg), void *arg)
{
    if (http_server == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    return httpd_queue_work(http_server, work, arg);
}


bool http_server_check_settings_changed(void)
{
    if (http_server == NULL) {
        return false;
    }
    uint16_t new_port = get_web_port_setting();
    if (new_port != httpd_current_config.server_port) {
        return true;
    }
    return false;
}
