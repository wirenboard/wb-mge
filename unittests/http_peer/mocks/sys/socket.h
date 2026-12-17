#pragma once

/* Stub of <sys/socket.h> for the http_peer unit tests, laid out as lwIP declares it on the device:
 * the host's own header would bring the host's socket ABI and its getpeername(). */

#include <stdint.h>

#define AF_INET     2
#define AF_INET6    10

typedef uint32_t socklen_t;
typedef uint8_t sa_family_t;

struct sockaddr {
    uint8_t sa_len;
    sa_family_t sa_family;
    char sa_data[14];
};

struct sockaddr_storage {
    uint8_t s2_len;
    sa_family_t ss_family;
    char s2_data1[2];
    uint32_t s2_data2[3];
    uint32_t s2_data3[3];
};

int getpeername(int s, struct sockaddr *name, socklen_t *namelen);
