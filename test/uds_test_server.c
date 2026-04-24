#include "uds_test_common.h"

static void usage(const char *argv0)
{
    fprintf(stderr, "Usage: %s <stream|dgram> [socket-path]\n", argv0);
}

static void run_stream_server(const char *path)
{
    int listen_fd;
    int conn_fd;
    char buffer[UDS_TEST_BUFFER];
    ssize_t bytes;
    struct sockaddr_un addr;

    unlink(path);

    listen_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (listen_fd < 0) {
        uds_die("socket");
    }

    uds_fill_addr(&addr, path);
    if (bind(listen_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        uds_die("bind");
    }

    if (listen(listen_fd, UDS_TEST_BACKLOG) < 0) {
        uds_die("listen");
    }

    printf("server listening on %s (stream)\n", path);
    fflush(stdout);

    conn_fd = accept(listen_fd, NULL, NULL);
    if (conn_fd < 0) {
        uds_die("accept");
    }

    while ((bytes = recv(conn_fd, buffer, sizeof(buffer), 0)) > 0) {
        if (send(conn_fd, buffer, (size_t)bytes, 0) != bytes) {
            uds_die("send");
        }
    }

    if (bytes < 0) {
        uds_die("recv");
    }

    close(conn_fd);
    close(listen_fd);
    unlink(path);
}

static void run_dgram_server(const char *path)
{
    int fd;
    char buffer[UDS_TEST_BUFFER];
    ssize_t bytes;
    struct sockaddr_un addr;
    struct sockaddr_un peer;
    socklen_t peer_len = sizeof(peer);

    unlink(path);

    fd = socket(AF_UNIX, SOCK_DGRAM, 0);
    if (fd < 0) {
        uds_die("socket");
    }

    uds_fill_addr(&addr, path);
    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        uds_die("bind");
    }

    printf("server listening on %s (dgram)\n", path);
    fflush(stdout);

    while ((bytes = recvfrom(fd, buffer, sizeof(buffer), 0, (struct sockaddr *)&peer, &peer_len)) > 0) {
        if (sendto(fd, buffer, (size_t)bytes, 0, (struct sockaddr *)&peer, peer_len) != bytes) {
            uds_die("sendto");
        }

        if (memcmp(buffer, "quit", 4) == 0) {
            break;
        }
    }

    if (bytes < 0) {
        uds_die("recvfrom");
    }

    close(fd);
    unlink(path);
}

int main(int argc, char **argv)
{
    const char *path = UDS_TEST_PATH;
    enum uds_mode mode;

    if (argc < 2 || argc > 3) {
        usage(argv[0]);
        return EXIT_FAILURE;
    }

    mode = uds_parse_mode(argv[1]);
    if (argc == 3) {
        path = argv[2];
    }

    if (mode == UDS_MODE_STREAM) {
        run_stream_server(path);
    } else {
        run_dgram_server(path);
    }

    return EXIT_SUCCESS;
}
