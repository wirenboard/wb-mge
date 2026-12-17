#include "auth.h"
#include "http_peer.h"
#include "json_utils.h"
#include "login_limiter.h"
#include "setting_items.h"
#include "cJSON.h"

#include <assert.h>
#include <esp_log.h>
#include <esp_random.h>
#include <esp_timer.h>
#include <string.h>
#include "array_size.h"
#include "freertos/semphr.h"


#define MAX_SESSIONS            10
#define AUTH_US_PER_MS          1000
#define AUTH_SESSION_ID_HEX_LEN (AUTH_SESSION_ID_LEN * 2)
#define AUTH_SESSION_LIFETIME_MS (24LL * 60 * 60 * 1000)
#define AUTH_COOKIE_NAME        "session_id"
#define AUTH_COOKIE_ATTRIBUTES  "; HttpOnly; SameSite=Strict; Path=/"
#define COOKIE_MAX_LEN          (sizeof(AUTH_COOKIE_NAME "=") - 1 + AUTH_SESSION_ID_HEX_LEN + sizeof(AUTH_COOKIE_ATTRIBUTES))
_Static_assert(COOKIE_MAX_LEN <= AUTH_COOKIE_HEADER_MAX_LEN, "the caller's buffer must hold the cookie");
// Marks the RTC copy of the sessions as written by this firmware since the last power-up. Give it a
// new value whenever the layout of the copy changes, so that a copy another layout left is ignored.
#define AUTH_BACKUP_MAGIC       0x5E5510A6u
#define AUTH_HEX_DIGITS         "0123456789abcdef"
#define AUTH_HEX_DIGIT_BITS     4
#define AUTH_HEX_DIGIT_MASK     0x0F


typedef struct {
    auth_session_id_t ids[MAX_SESSIONS];
    int64_t created_ms[MAX_SESSIONS];
} session_buffer_t;

static const char *TAG = "auth";

_Static_assert(HTTP_PEER_ADDR_LEN == LOGIN_LIMITER_CLIENT_LEN, "login_limiter takes the address http_peer writes");

static session_buffer_t session_buffer = {0};

static SemaphoreHandle_t session_mutex = NULL;

// Whether a password is set, kept here because every request asks: a read of the settings storage
// is slow, and on a busy device it delayed every handler, the sniffer WebSocket commands included.
// Read again once the password has been written, and only then. A failed read is not kept. Guarded
// by session_mutex; before auth_init() the storage is read every time.
typedef struct {
    bool valid;
    bool is_set;
    uint32_t generation;
} password_state_t;

static password_state_t password_state = {0};

static auth_sessions_dropped_hook_t sessions_dropped_hook = NULL;

static int64_t auth_now_ms(void);

static inline void session_lock(void)
{
    // portMAX_DELAY blocks until the mutex is taken, so this cannot fail.
    xSemaphoreTake(session_mutex, portMAX_DELAY);
}

static inline void session_unlock(void)
{
    xSemaphoreGive(session_mutex);
}

// A copy of the session ids in RTC memory lets the sessions survive a software restart (reboot
// command, firmware update), so the web interface that started it stays logged in. It is restored
// only when the reset reason is ESP_RST_SW, and rewritten on every change of the sessions.
// The creation times are not kept: after a restart the day of a session counts from the restart.
static RTC_NOINIT_ATTR auth_session_id_t backup_session_ids[MAX_SESSIONS];
static RTC_NOINIT_ATTR uint32_t backup_magic;


static bool session_id_is_free(const auth_session_id_t *id)
{
    uint8_t any = 0;
    for (int i = 0; i < AUTH_SESSION_ID_LEN; i++) {
        any |= id->bytes[i];
    }
    return (any == 0);
}

// Compares every byte whatever the first difference, so the time an answer takes does not tell a
// guesser how much of an id it got right.
static bool session_ids_equal(const auth_session_id_t *a, const auth_session_id_t *b)
{
    uint8_t diff = 0;
    for (int i = 0; i < AUTH_SESSION_ID_LEN; i++) {
        diff |= (uint8_t)(a->bytes[i] ^ b->bytes[i]);
    }
    return (diff == 0);
}

static void defrag_session_buf(void)
{
    int write = 0;

    for (int read = 0; read < MAX_SESSIONS; read++) {
        if (!session_id_is_free(&session_buffer.ids[read])) {
            if (write != read) {
                session_buffer.ids[write] = session_buffer.ids[read];
                session_buffer.created_ms[write] = session_buffer.created_ms[read];
                memset(&session_buffer.ids[read], 0, sizeof(session_buffer.ids[read]));
                session_buffer.created_ms[read] = 0;
            }
            write++;
        }
    }

    ESP_LOGD(TAG, "Session buffer was defragmented, %d sessions", write);
}

static void load_session_buf(void)
{
    if (backup_magic != AUTH_BACKUP_MAGIC) {
        ESP_LOGI(TAG, "No saved auth sessions to restore");
        return;
    }

    int64_t now_ms = auth_now_ms();
    memcpy(&session_buffer.ids[0], &backup_session_ids[0], sizeof(session_buffer.ids));
    for (int i = 0; i < MAX_SESSIONS; i++) {
        session_buffer.created_ms[i] = now_ms;
    }
    ESP_LOGD(TAG, "Sessions were read from the backup buffer");
}

static void save_session_buf(void)
{
    memcpy(&backup_session_ids[0], &session_buffer.ids[0], sizeof(backup_session_ids));
    backup_magic = AUTH_BACKUP_MAGIC;
    ESP_LOGD(TAG, "Sessions were saved to the backup buffer");
}

// The table is kept in the order of the logins: a removal closes the gap, a new session goes after
// the others. So slot 0 holds the oldest session, also after a software restart, which keeps the ids
// but not their creation times; with every slot taken it gives way, and ten newer logins push a
// session out.
static int slot_for_new_session(void)
{
    if (!session_id_is_free(&session_buffer.ids[MAX_SESSIONS - 1])) {
        memset(&session_buffer.ids[0], 0, sizeof(session_buffer.ids[0]));
        session_buffer.created_ms[0] = 0;
        defrag_session_buf();
    }
    for (int i = 0; i < MAX_SESSIONS; i++) {
        if (session_id_is_free(&session_buffer.ids[i])) {
            return i;
        }
    }
    return (MAX_SESSIONS - 1);              // not reached: the last slot was freed above
}

static void add_session(const auth_session_id_t *id)
{
    int slot = slot_for_new_session();
    session_buffer.ids[slot] = *id;
    session_buffer.created_ms[slot] = auth_now_ms();
    save_session_buf();
    ESP_LOGD(TAG, "Session added to slot %d", slot);
}

static int find_session(const auth_session_id_t *id)
{
    if (session_id_is_free(id)) {
        return -1;
    }
    for (int i = 0; i < MAX_SESSIONS; i++) {
        if (session_ids_equal(&session_buffer.ids[i], id)) {
            return i;
        }
    }
    return -1;
}

static void remove_session_at(int slot)
{
    memset(&session_buffer.ids[slot], 0, sizeof(session_buffer.ids[slot]));
    session_buffer.created_ms[slot] = 0;
    defrag_session_buf();
    save_session_buf();
}

// True for a live session; a session older than its lifetime is removed on the way.
static bool session_is_valid(const auth_session_id_t *id)
{
    int slot = find_session(id);
    if (slot < 0) {
        return false;
    }
    if ((auth_now_ms() - session_buffer.created_ms[slot]) >= AUTH_SESSION_LIFETIME_MS) {
        ESP_LOGI(TAG, "Session in slot %d expired", slot);
        remove_session_at(slot);
        return false;
    }
    return true;
}

static int hex_digit_value(char c)
{
    const char *digit = strchr(AUTH_HEX_DIGITS, c);
    if ((c == '\0') || (digit == NULL)) {
        return -1;
    }
    return (int)(digit - AUTH_HEX_DIGITS);
}

// Reads the session id from the cookie: exactly AUTH_SESSION_ID_HEX_LEN lowercase hex digits, as
// set_cookie_session_id() writes them. Anything else, and no cookie at all, leaves *id all zero.
static bool get_session_id_from_cookie(httpd_req_t *req, auth_session_id_t *id)
{
    char value[AUTH_SESSION_ID_HEX_LEN + 1] = {0};
    size_t value_len = sizeof(value);

    memset(id, 0, sizeof(*id));
    if (httpd_req_get_cookie_val(req, AUTH_COOKIE_NAME, value, &value_len) != ESP_OK) {
        return false;                       // no cookie, or one longer than any id
    }
    if (strlen(value) != AUTH_SESSION_ID_HEX_LEN) {
        return false;
    }

    auth_session_id_t parsed = {0};
    for (int i = 0; i < AUTH_SESSION_ID_LEN; i++) {
        int high = hex_digit_value(value[i * 2]);
        int low = hex_digit_value(value[(i * 2) + 1]);
        if ((high < 0) || (low < 0)) {
            return false;
        }
        parsed.bytes[i] = (uint8_t)((high << AUTH_HEX_DIGIT_BITS) | low);
    }
    *id = parsed;
    return !session_id_is_free(id);
}

static void generate_unique_session_id(auth_session_id_t *id)
{
    do {
        esp_fill_random(id->bytes, sizeof(id->bytes));
    } while (session_id_is_free(id) || (find_session(id) >= 0));
}

static void drop_sessions_locked(int keep_slot)
{
    for (int i = 0; i < MAX_SESSIONS; i++) {
        if (i != keep_slot) {
            memset(&session_buffer.ids[i], 0, sizeof(session_buffer.ids[i]));
            session_buffer.created_ms[i] = 0;
        }
    }
    defrag_session_buf();
    save_session_buf();
}

static int64_t auth_now_ms(void)
{
    return (esp_timer_get_time() / AUTH_US_PER_MS);
}

// Opens a session for the right credentials and writes its id; false for wrong ones.
static bool authorization(char *login_req, char *pass_req, auth_session_id_t *id)
{
    ESP_LOGD(TAG, "Authorization attempt");

    char login[SETTING_ITEM_MAX_STR_LEN] = {0};
    char pass[SETTING_ITEM_MAX_STR_LEN] = {0};

    // A password that cannot be read is not taken for the default, none: nobody gets in then.
    if ((setting_items_read(KEY_LOGIN, login) != ESP_OK) ||
        (setting_items_read_stored(KEY_PASS, pass) != ESP_OK))
    {
        ESP_LOGE(TAG, "Failed to read login or pass from storage");
        return false;
    }

    if ((strncmp(login_req, login, SETTING_ITEM_MAX_STR_LEN) != 0) ||
        (strncmp(pass_req, pass, SETTING_ITEM_MAX_STR_LEN) != 0))
    {
        ESP_LOGW(TAG, "Invalid login or password");
        return false;
    }

    generate_unique_session_id(id);
    add_session(id);
    return true;
}

static bool set_cookie_session_id(httpd_req_t *req, const auth_session_id_t *id, char *cookie_header)
{
    char hex[AUTH_SESSION_ID_HEX_LEN + 1] = {0};
    for (int i = 0; i < AUTH_SESSION_ID_LEN; i++) {
        hex[i * 2] = AUTH_HEX_DIGITS[id->bytes[i] >> AUTH_HEX_DIGIT_BITS];
        hex[(i * 2) + 1] = AUTH_HEX_DIGITS[id->bytes[i] & AUTH_HEX_DIGIT_MASK];
    }
    snprintf(cookie_header, COOKIE_MAX_LEN, AUTH_COOKIE_NAME "=%s" AUTH_COOKIE_ATTRIBUTES, hex);
    if (httpd_resp_set_hdr(req, "Set-Cookie", cookie_header) != ESP_OK) {
        ESP_LOGE(TAG, "Failed to set cookie header");
        return false;
    }
    return true;
}

// === PUBLIC API ===

bool auth_password_is_set(void)
{
    // Taken before the read: a write landing in between moves it once more, and the next call reads
    // the password again.
    uint32_t generation = setting_items_generation(KEY_PASS);

    if (session_mutex != NULL) {
        session_lock();
        bool known = (password_state.valid && (password_state.generation == generation));
        bool known_is_set = password_state.is_set;
        session_unlock();
        if (known) {
            return known_is_set;
        }
    }

    // A failed read must not give the default, which is no password: it would open the device.
    char pass[SETTING_ITEM_MAX_STR_LEN] = {0};
    if (setting_items_read_stored(KEY_PASS, pass) != ESP_OK) {
        return true;                        // cannot tell: keep it closed, and read again next time
    }
    bool is_set = (pass[0] != '\0');

    if (session_mutex != NULL) {
        session_lock();
        password_state.valid = true;
        password_state.is_set = is_set;
        password_state.generation = generation;
        session_unlock();
    }
    return is_set;
}

esp_err_t auth_init(void)
{
    // Idempotent. http_server_init() calls auth_init() on EVERY web server start, and the web
    // server is restarted at runtime whenever web_port changes (and once more per fallback
    // attempt when the new port will not bind). Everything below must therefore run exactly
    // once, on the first (boot) call:
    //   - the mutex: xSemaphoreCreateMutex() would hand back a NEW handle and drop the old one on
    //     the floor. There is no auth_deinit(), and http_server_deinit() does not call one, so
    //     every web server restart leaked one mutex, forever — and a settings write that keeps
    //     failing to move the web UI repeats that on every single write.
    //   - the session buffer: sessions must SURVIVE an HTTP server restart. Changing web_port (or
    //     the Wi-Fi password) must not log the operator out. Re-running the restore would be at
    //     best a no-op and at worst — on a non-SW reset — a lie about what was restored: it would
    //     wipe the live sessions and report "auth sessions were reset". The in-RAM buffer is the
    //     truth from the first call on.
    // Deinitialising instead of skipping was the other option and is worse: it would have to
    // destroy a mutex that requests still in flight can be holding.
    if (session_mutex != NULL) {
        ESP_LOGD(TAG, "Auth already initialized, keeping the sessions and the mutex");
        return ESP_OK;
    }

    esp_reset_reason_t reset_reason = esp_reset_reason();
    ESP_LOGD(TAG, "Reset reason: %d", reset_reason);

    // Load auth sessions only when restart initiated by esp_restart()
    if (reset_reason == ESP_RST_SW) {
        load_session_buf();
        ESP_LOGI(TAG, "Saved auth sessions were loaded");
    } else {
        ESP_LOGI(TAG, "Auth sessions were reset");
    }
    // Rewritten at once, so the RTC copy always matches the live sessions: after a power-up it
    // still holds the sessions from before the power loss, which a later software restart would
    // otherwise bring back.
    save_session_buf();

    session_mutex = xSemaphoreCreateMutex();
    assert(session_mutex != NULL);

    ESP_LOGI(TAG, "Auth initialized");
    return ESP_OK;
}

bool auth_middleware_check(httpd_req_t *req)
{
    auth_session_id_t session_id = {0};
    bool valid = false;

    if (!auth_password_is_set()) {
        return true;
    }

    if (get_session_id_from_cookie(req, &session_id)) {
        session_lock();
        valid = session_is_valid(&session_id);
        session_unlock();
        if (!valid) {
            ESP_LOGW(TAG, "Session is not valid");
        }
    } else {
        ESP_LOGW(TAG, "No valid session cookie");
    }

    if (valid) {
        return true;
    }

    httpd_resp_set_status(req, "401 Unauthorized");
    httpd_resp_send(req, NULL, 0);
    return false;
}

esp_err_t auth_login_handler(httpd_req_t *req)
{
    ESP_LOGD(TAG, "Login request received");

    if (req->content_len > AUTH_LOGIN_MAX_BODY_LEN) {
        return json_utils_send_error(req, "Login request is too large");
    }

    // Without a password there is nothing to check, and every request is let in without a session:
    // any login and password succeed, so scripts written for the admin/admin of earlier versions
    // (the production test, OTA from make) keep working. No session is opened.
    if (!auth_password_is_set()) {
        cJSON *open_json = cJSON_CreateObject();
        if (open_json == NULL) {
            return json_utils_send_error(req, "Failed to create response");
        }
        cJSON_AddBoolToObject(open_json, "auth", true);
        cJSON_AddBoolToObject(open_json, "password_set", false);
        json_utils_send_response(req, NULL, open_json);
        return ESP_OK;
    }

    // A client that has to wait is refused before its credentials are even read, so a correct
    // password sent during the wait does not get in either. The answer is still 200 with
    // "auth": false, as for any refused login, plus the seconds left in "retry_after".
    uint8_t client[HTTP_PEER_ADDR_LEN] = {0};
    (void)http_peer_get_addr(req, client);  // on failure every such client shares the zero address

    session_lock();
    uint32_t wait_seconds = login_limiter_wait_seconds(client, auth_now_ms());
    session_unlock();

    if (wait_seconds > 0) {
        ESP_LOGW(TAG, "Login refused, the client has to wait %" PRIu32 " s more", wait_seconds);
        cJSON *locked_json = cJSON_CreateObject();
        if (locked_json == NULL) {
            return json_utils_send_error(req, "Failed to create response");
        }
        cJSON_AddBoolToObject(locked_json, "auth", false);
        cJSON_AddStringToObject(locked_json, "error", AUTH_ERROR_TOO_MANY_ATTEMPTS);
        cJSON_AddNumberToObject(locked_json, "retry_after", wait_seconds);
        json_utils_send_response(req, NULL, locked_json);
        return ESP_OK;
    }

    cJSON *request_json = json_utils_receive_json(req);
    if (request_json == NULL) {
        return json_utils_send_error(req, "Invalid login request JSON");
    }

    char cookie_header[COOKIE_MAX_LEN] = {0};
    cJSON *response_json = cJSON_CreateObject();
    bool result = false;

    if (cJSON_HasObjectItem(request_json, "login") && cJSON_HasObjectItem(request_json, "pass")) {
        cJSON *login_req = cJSON_GetObjectItem(request_json, "login");
        cJSON *pass_req = cJSON_GetObjectItem(request_json, "pass");

        if ((login_req->type == cJSON_String) && (pass_req->type == cJSON_String)) {
            auth_session_id_t session_id = {0};
            session_lock();
            bool authorized = authorization(login_req->valuestring, pass_req->valuestring, &session_id);
            if (authorized) {
                login_limiter_record_success(client);
            } else {
                login_limiter_record_failure(client, auth_now_ms());
            }
            session_unlock();
            if (authorized) {
                result = set_cookie_session_id(req, &session_id, cookie_header);
            } else {
                cJSON_AddStringToObject(response_json, "error", "Invalid login or password");
            }
        } else {
            cJSON_AddStringToObject(response_json, "error", "Invalid login or password type");
        }
    } else {
        cJSON_AddStringToObject(response_json, "error", "No login or password in request");
    }

    cJSON_AddBoolToObject(response_json, "auth", result);
    if (result) {
        cJSON_AddBoolToObject(response_json, "password_set", true);
    }
    json_utils_send_response(req, request_json, response_json);
    return ESP_OK;
}

esp_err_t auth_logout_handler(httpd_req_t *req)
{
    ESP_LOGI(TAG, "Logout request received");

    auth_session_id_t session_id = {0};
    bool removed = false;
    if (get_session_id_from_cookie(req, &session_id)) {
        session_lock();
        int slot = find_session(&session_id);
        if (slot >= 0) {
            remove_session_at(slot);
            removed = true;
        }
        session_unlock();
    } else {
        ESP_LOGW(TAG, "Session ID cookie not found, skipping logout");
    }
    if (removed && (sessions_dropped_hook != NULL)) {
        sessions_dropped_hook();
    }

    cJSON *response_json = cJSON_CreateObject();
    if (response_json == NULL) {
        return json_utils_send_error(req, "Failed to create response");
    }
    cJSON_AddBoolToObject(response_json, "logout", true);
    json_utils_send_response(req, NULL, response_json);
    return ESP_OK;
}

esp_err_t auth_session_check_handler(httpd_req_t *req)
{
    ESP_LOGD(TAG, "Session check request received");

    // Registered with http_server_register_uri_handler(), so the session has been checked already.
    // The web interface asks here after a page load whether a password is set: without one it lets
    // the user in without a login and offers to set one.
    cJSON *response_json = cJSON_CreateObject();
    if (response_json == NULL) {
        return json_utils_send_error(req, "Failed to create response");
    }
    cJSON_AddBoolToObject(response_json, "password_set", auth_password_is_set());
    json_utils_send_response(req, NULL, response_json);
    return ESP_OK;
}

auth_current_pass_result_t auth_check_current_password(httpd_req_t *req, const char *current_pass,
                                                       uint32_t *wait_seconds)
{
    *wait_seconds = 0;
    if (!auth_password_is_set()) {
        return AUTH_CURRENT_PASS_OK;
    }

    uint8_t client[HTTP_PEER_ADDR_LEN] = {0};
    (void)http_peer_get_addr(req, client);

    char pass[SETTING_ITEM_MAX_STR_LEN] = {0};
    bool have_pass = (setting_items_read_stored(KEY_PASS, pass) == ESP_OK);

    auth_current_pass_result_t result = AUTH_CURRENT_PASS_WRONG;
    session_lock();
    *wait_seconds = login_limiter_wait_seconds(client, auth_now_ms());
    if (*wait_seconds > 0) {
        result = AUTH_CURRENT_PASS_WAIT;
    } else if (current_pass == NULL) {
        // Not sent, but the request changes the credentials, and being refused tells its client that
        // the login or password it carries is not the stored one: a guess, counted as one.
        login_limiter_record_failure(client, auth_now_ms());
        result = AUTH_CURRENT_PASS_WRONG;
    } else if (have_pass && (strncmp(current_pass, pass, SETTING_ITEM_MAX_STR_LEN) == 0)) {
        login_limiter_record_success(client);
        result = AUTH_CURRENT_PASS_OK;
    } else {
        login_limiter_record_failure(client, auth_now_ms());
        result = AUTH_CURRENT_PASS_WRONG;
    }
    session_unlock();
    return result;
}

uint32_t auth_client_wait_seconds(httpd_req_t *req)
{
    if (!auth_password_is_set()) {
        return 0;
    }

    uint8_t client[HTTP_PEER_ADDR_LEN] = {0};
    (void)http_peer_get_addr(req, client);

    session_lock();
    uint32_t wait_seconds = login_limiter_wait_seconds(client, auth_now_ms());
    session_unlock();
    return wait_seconds;
}

bool auth_open_session(httpd_req_t *req, char *cookie_header)
{
    auth_session_id_t id = {0};

    session_lock();
    generate_unique_session_id(&id);
    add_session(&id);
    session_unlock();
    return set_cookie_session_id(req, &id, cookie_header);
}

void auth_request_session(httpd_req_t *req, auth_session_id_t *id)
{
    (void)get_session_id_from_cookie(req, id);
}

bool auth_session_is_alive(const auth_session_id_t *id)
{
    if (session_mutex == NULL) {
        return false;
    }
    if (!auth_password_is_set()) {
        return true;
    }
    session_lock();
    bool alive = session_is_valid(id);
    session_unlock();
    return alive;
}

void auth_set_sessions_dropped_hook(auth_sessions_dropped_hook_t hook)
{
    sessions_dropped_hook = hook;
}

void auth_drop_all_sessions(void)
{
    // A factory reset by the Config button can come before the web server, and with it this
    // module, is initialised; nothing else touches the sessions yet, so no lock is needed then.
    if (session_mutex != NULL) {
        session_lock();
        drop_sessions_locked(-1);
        session_unlock();
    } else {
        drop_sessions_locked(-1);
    }
    ESP_LOGI(TAG, "All sessions were dropped");

    if (sessions_dropped_hook != NULL) {
        sessions_dropped_hook();
    }
}

void auth_drop_other_sessions(httpd_req_t *req)
{
    auth_session_id_t session_id = {0};
    (void)get_session_id_from_cookie(req, &session_id);

    session_lock();
    drop_sessions_locked(find_session(&session_id));
    session_unlock();
    ESP_LOGI(TAG, "All other sessions were dropped");

    if (sessions_dropped_hook != NULL) {
        sessions_dropped_hook();
    }
}

#ifdef __unittest_env__
void auth_reset_for_test(void)
{
    memset(&session_buffer, 0, sizeof(session_buffer));
    memset(&backup_session_ids[0], 0, sizeof(backup_session_ids));
    backup_magic = 0;
    login_limiter_reset();
    sessions_dropped_hook = NULL;
    memset(&password_state, 0, sizeof(password_state));
    session_mutex = NULL;   // "not initialized yet": the next auth_init() runs the full boot path
}

void auth_simulate_restart_for_test(void)
{
    memset(&session_buffer, 0, sizeof(session_buffer));
    memset(&password_state, 0, sizeof(password_state));
    session_mutex = NULL;
}
#endif /* __unittest_env__ */
