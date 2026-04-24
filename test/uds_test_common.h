#ifndef UDS_TEST_COMMON_H
#define UDS_TEST_COMMON_H

#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#define UDS_TEST_PATH "/tmp/ipc-dump-test.sock"
#define UDS_TEST_BACKLOG 8
#define UDS_TEST_BUFFER 512

enum uds_mode {
    UDS_MODE_STREAM = 0,
    UDS_MODE_DGRAM = 1,
};

static inline void uds_die(const char *message)
{
    perror(message);
    exit(EXIT_FAILURE);
}

static inline enum uds_mode uds_parse_mode(const char *mode)
{
    if (strcmp(mode, "stream") == 0) {
        return UDS_MODE_STREAM;
    }
    if (strcmp(mode, "dgram") == 0) {
        return UDS_MODE_DGRAM;
    }

    fprintf(stderr, "invalid mode '%s' (expected 'stream' or 'dgram')\n", mode);
    exit(EXIT_FAILURE);
}

static inline int uds_socket_type(enum uds_mode mode)
{
    return mode == UDS_MODE_STREAM ? SOCK_STREAM : SOCK_DGRAM;
}

static inline void uds_fill_addr(struct sockaddr_un *addr, const char *path)
{
    memset(addr, 0, sizeof(*addr));
    addr->sun_family = AF_UNIX;
    snprintf(addr->sun_path, sizeof(addr->sun_path), "%s", path);
}

static inline void uds_build_client_path(char *buffer, size_t size, const char *server_path)
{
    snprintf(buffer, size, "%s.client-%ld.sock", server_path, (long)getpid());
}

#endif
