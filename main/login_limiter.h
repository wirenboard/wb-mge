#pragma once

#include <stdint.h>

// Slows down password guessing on POST /auth, separately for every client address: a client may
// fail LOGIN_LIMITER_FREE_ATTEMPTS times in a row, after that it has to wait before each next
// attempt, LOGIN_LIMITER_FIRST_LOCK_MS at first and twice as long after every further failure, up
// to LOGIN_LIMITER_MAX_LOCK_MS. A successful login clears the client's record.
//
// Not thread-safe: the caller serialises the calls.

#define LOGIN_LIMITER_FREE_ATTEMPTS     5
#define LOGIN_LIMITER_FIRST_LOCK_MS     1000
#define LOGIN_LIMITER_MAX_LOCK_MS       60000

// Clients remembered at once. When the table is full, the client whose last failure is the oldest
// is forgotten, so an attacker with more addresses than this can reset his own records.
#define LOGIN_LIMITER_MAX_CLIENTS       16

// A client is its IPv6 address; an IPv4 client is the IPv4-mapped one (::ffff:a.b.c.d).
#define LOGIN_LIMITER_CLIENT_LEN        16

// Seconds the client still has to wait before it may try again, rounded up; 0 when it may try now.
uint32_t login_limiter_wait_seconds(const uint8_t client[LOGIN_LIMITER_CLIENT_LEN], int64_t now_ms);

// Counts a login with wrong credentials.
void login_limiter_record_failure(const uint8_t client[LOGIN_LIMITER_CLIENT_LEN], int64_t now_ms);

// Forgets the client's failures after it has logged in.
void login_limiter_record_success(const uint8_t client[LOGIN_LIMITER_CLIENT_LEN]);

// Forgets every client.
void login_limiter_reset(void);
