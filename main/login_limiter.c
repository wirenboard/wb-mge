#include "login_limiter.h"

#include <stdbool.h>
#include <string.h>

#define LOGIN_LIMITER_MS_PER_SECOND     1000

typedef struct {
    bool used;
    uint8_t client[LOGIN_LIMITER_CLIENT_LEN];
    uint32_t failures;
    int64_t last_failure_ms;
    int64_t locked_until_ms;
} login_limiter_entry_t;

static login_limiter_entry_t login_limiter_entries[LOGIN_LIMITER_MAX_CLIENTS];

static login_limiter_entry_t *login_limiter_find(const uint8_t client[LOGIN_LIMITER_CLIENT_LEN]);
static login_limiter_entry_t *login_limiter_take_slot(const uint8_t client[LOGIN_LIMITER_CLIENT_LEN]);
static int64_t login_limiter_lock_ms(uint32_t failures);


static login_limiter_entry_t *login_limiter_find(const uint8_t client[LOGIN_LIMITER_CLIENT_LEN])
{
    for (int i = 0; i < LOGIN_LIMITER_MAX_CLIENTS; i++) {
        login_limiter_entry_t *entry = &login_limiter_entries[i];
        if (entry->used && (memcmp(entry->client, client, LOGIN_LIMITER_CLIENT_LEN) == 0)) {
            return entry;
        }
    }
    return NULL;
}

static login_limiter_entry_t *login_limiter_take_slot(const uint8_t client[LOGIN_LIMITER_CLIENT_LEN])
{
    login_limiter_entry_t *slot = NULL;

    for (int i = 0; i < LOGIN_LIMITER_MAX_CLIENTS; i++) {
        login_limiter_entry_t *entry = &login_limiter_entries[i];
        if (!entry->used) {
            slot = entry;
            break;
        }
        if ((slot == NULL) || (entry->last_failure_ms < slot->last_failure_ms)) {
            slot = entry;
        }
    }

    memset(slot, 0, sizeof(*slot));
    slot->used = true;
    memcpy(slot->client, client, LOGIN_LIMITER_CLIENT_LEN);
    return slot;
}

static int64_t login_limiter_lock_ms(uint32_t failures)
{
    if (failures < LOGIN_LIMITER_FREE_ATTEMPTS) {
        return 0;
    }

    int64_t lock_ms = LOGIN_LIMITER_FIRST_LOCK_MS;
    for (uint32_t i = LOGIN_LIMITER_FREE_ATTEMPTS; (i < failures) && (lock_ms < LOGIN_LIMITER_MAX_LOCK_MS); i++) {
        lock_ms *= 2;
    }
    if (lock_ms > LOGIN_LIMITER_MAX_LOCK_MS) {
        lock_ms = LOGIN_LIMITER_MAX_LOCK_MS;
    }
    return lock_ms;
}

uint32_t login_limiter_wait_seconds(const uint8_t client[LOGIN_LIMITER_CLIENT_LEN], int64_t now_ms)
{
    const login_limiter_entry_t *entry = login_limiter_find(client);
    if ((entry == NULL) || (now_ms >= entry->locked_until_ms)) {
        return 0;
    }

    int64_t left_ms = entry->locked_until_ms - now_ms;
    return (uint32_t)((left_ms + (LOGIN_LIMITER_MS_PER_SECOND - 1)) / LOGIN_LIMITER_MS_PER_SECOND);
}

void login_limiter_record_failure(const uint8_t client[LOGIN_LIMITER_CLIENT_LEN], int64_t now_ms)
{
    login_limiter_entry_t *entry = login_limiter_find(client);
    if (entry == NULL) {
        entry = login_limiter_take_slot(client);
    }

    if (entry->failures < UINT32_MAX) {
        entry->failures++;
    }
    entry->last_failure_ms = now_ms;
    entry->locked_until_ms = now_ms + login_limiter_lock_ms(entry->failures);
}

void login_limiter_record_success(const uint8_t client[LOGIN_LIMITER_CLIENT_LEN])
{
    login_limiter_entry_t *entry = login_limiter_find(client);
    if (entry != NULL) {
        memset(entry, 0, sizeof(*entry));
    }
}

void login_limiter_reset(void)
{
    memset(login_limiter_entries, 0, sizeof(login_limiter_entries));
}
