#include "unity.h"
#include "console_log.h"

#include "login_limiter.h"

#include <string.h>

#define MS_PER_SECOND           1000

static uint8_t client_a[LOGIN_LIMITER_CLIENT_LEN];
static uint8_t client_b[LOGIN_LIMITER_CLIENT_LEN];

static void make_client(uint8_t client[LOGIN_LIMITER_CLIENT_LEN], uint8_t last_byte)
{
    static const uint8_t ipv4_mapped_prefix[] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff, 192, 168, 0};

    memcpy(client, ipv4_mapped_prefix, sizeof(ipv4_mapped_prefix));
    client[LOGIN_LIMITER_CLIENT_LEN - 1] = last_byte;
}

// Fails `count` logins of the client, one millisecond apart from `start_ms`; returns the time of the last one.
static int64_t fail(const uint8_t client[LOGIN_LIMITER_CLIENT_LEN], int count, int64_t start_ms)
{
    int64_t now_ms = start_ms;
    for (int i = 0; i < count; i++) {
        now_ms = start_ms + i;
        login_limiter_record_failure(client, now_ms);
    }
    return now_ms;
}

void setUp(void)
{
    login_limiter_reset();
    make_client(client_a, 10);
    make_client(client_b, 20);
}

void tearDown(void)
{
}

void test_the_free_attempts_do_not_make_the_client_wait(void)
{
    for (int i = 1; i < LOGIN_LIMITER_FREE_ATTEMPTS; i++) {
        login_limiter_record_failure(client_a, i);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, login_limiter_wait_seconds(client_a, i), "a free attempt must not lock");
    }
}

void test_the_last_free_attempt_locks_the_client_for_the_first_lock(void)
{
    int64_t last_ms = fail(client_a, LOGIN_LIMITER_FREE_ATTEMPTS, 0);

    TEST_ASSERT_EQUAL_UINT32(LOGIN_LIMITER_FIRST_LOCK_MS / MS_PER_SECOND,
                             login_limiter_wait_seconds(client_a, last_ms));
}

void test_the_lock_ends_after_its_time(void)
{
    int64_t last_ms = fail(client_a, LOGIN_LIMITER_FREE_ATTEMPTS, 0);

    TEST_ASSERT_EQUAL_UINT32(1, login_limiter_wait_seconds(client_a, last_ms + LOGIN_LIMITER_FIRST_LOCK_MS - 1));
    TEST_ASSERT_EQUAL_UINT32(0, login_limiter_wait_seconds(client_a, last_ms + LOGIN_LIMITER_FIRST_LOCK_MS));
}

void test_every_further_failure_doubles_the_lock_up_to_the_limit(void)
{
    static const uint32_t expected_seconds[] = {1, 2, 4, 8, 16, 32, 60, 60, 60};
    int64_t now_ms = fail(client_a, LOGIN_LIMITER_FREE_ATTEMPTS - 1, 0);

    for (size_t i = 0; i < (sizeof(expected_seconds) / sizeof(expected_seconds[0])); i++) {
        // Each failure comes right after the previous lock has ended, as it would from a patient guesser.
        now_ms += (int64_t)login_limiter_wait_seconds(client_a, now_ms) * MS_PER_SECOND;
        login_limiter_record_failure(client_a, now_ms);
        TEST_ASSERT_EQUAL_UINT32(expected_seconds[i], login_limiter_wait_seconds(client_a, now_ms));
    }
}

void test_the_wait_is_rounded_up_to_whole_seconds(void)
{
    int64_t last_ms = fail(client_a, LOGIN_LIMITER_FREE_ATTEMPTS + 1, 0);

    // The sixth failure came 1 ms after the fifth, inside its lock: the caller would have refused it,
    // but the limiter itself counts whatever it is given, so this is a 2 s lock from last_ms.
    TEST_ASSERT_EQUAL_UINT32(2, login_limiter_wait_seconds(client_a, last_ms + 1));
    TEST_ASSERT_EQUAL_UINT32(1, login_limiter_wait_seconds(client_a, last_ms + 1001));
}

void test_a_successful_login_clears_the_record(void)
{
    int64_t last_ms = fail(client_a, LOGIN_LIMITER_FREE_ATTEMPTS, 0);
    login_limiter_record_success(client_a);

    TEST_ASSERT_EQUAL_UINT32(0, login_limiter_wait_seconds(client_a, last_ms));
    last_ms = fail(client_a, LOGIN_LIMITER_FREE_ATTEMPTS - 1, last_ms + 1);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, login_limiter_wait_seconds(client_a, last_ms),
                                     "after a success the client gets all its free attempts again");
}

void test_one_client_waiting_does_not_lock_another(void)
{
    int64_t last_ms = fail(client_a, LOGIN_LIMITER_FREE_ATTEMPTS, 0);

    TEST_ASSERT_NOT_EQUAL_UINT32(0, login_limiter_wait_seconds(client_a, last_ms));
    TEST_ASSERT_EQUAL_UINT32(0, login_limiter_wait_seconds(client_b, last_ms));
}

void test_a_full_table_forgets_the_client_that_failed_longest_ago(void)
{
    // client_a is the oldest record and is locked, client_b is locked too but failed later.
    int64_t now_ms = fail(client_a, LOGIN_LIMITER_FREE_ATTEMPTS, 0);
    now_ms = fail(client_b, LOGIN_LIMITER_FREE_ATTEMPTS, now_ms + 1);

    uint8_t other[LOGIN_LIMITER_CLIENT_LEN];
    for (int i = 2; i < LOGIN_LIMITER_MAX_CLIENTS; i++) {
        make_client(other, (uint8_t)(100 + i));
        login_limiter_record_failure(other, ++now_ms);
    }
    TEST_ASSERT_NOT_EQUAL_UINT32_MESSAGE(0, login_limiter_wait_seconds(client_a, now_ms),
                                         "the table is just full, nobody is forgotten yet");

    make_client(other, 250);
    login_limiter_record_failure(other, ++now_ms);

    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, login_limiter_wait_seconds(client_a, now_ms),
                                     "the client that failed longest ago makes room");
    TEST_ASSERT_NOT_EQUAL_UINT32_MESSAGE(0, login_limiter_wait_seconds(client_b, now_ms),
                                         "the other records stay");
}

void test_reset_forgets_every_client(void)
{
    int64_t last_ms = fail(client_a, LOGIN_LIMITER_FREE_ATTEMPTS, 0);
    login_limiter_reset();

    TEST_ASSERT_EQUAL_UINT32(0, login_limiter_wait_seconds(client_a, last_ms));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_the_free_attempts_do_not_make_the_client_wait);
    RUN_TEST(test_the_last_free_attempt_locks_the_client_for_the_first_lock);
    RUN_TEST(test_the_lock_ends_after_its_time);
    RUN_TEST(test_every_further_failure_doubles_the_lock_up_to_the_limit);
    RUN_TEST(test_the_wait_is_rounded_up_to_whole_seconds);
    RUN_TEST(test_a_successful_login_clears_the_record);
    RUN_TEST(test_one_client_waiting_does_not_lock_another);
    RUN_TEST(test_a_full_table_forgets_the_client_that_failed_longest_ago);
    RUN_TEST(test_reset_forgets_every_client);
    return UNITY_END();
}
