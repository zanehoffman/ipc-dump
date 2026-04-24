#include "uds_test_common.h"

static void usage(const char *argv0)
{
    fprintf(stderr, "Usage: %s <stream|dgram> [socket-path]\n", argv0);
}

static void run_stream_client(const char *path)
{
    static const char *messages[] = {
        "hello from uds-test-client",
        "payload 0001: stream socket traffic",
        "payload 0002: hex dump me",
    };
    int fd;
    size_t i;
    char buffer[UDS_TEST_BUFFER];
    struct sockaddr_un addr;

    fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) {
        uds_die("socket");
    }

    uds_fill_addr(&addr, path);
    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        uds_die("connect");
    }

    for (i = 0; i < sizeof(messages) / sizeof(messages[0]); i++) {
        size_t len = strlen(messages[i]);
        ssize_t bytes = send(fd, messages[i], len, 0);

        if (bytes < 0 || (size_t)bytes != len) {
            uds_die("send");
        }

        bytes = recv(fd, buffer, sizeof(buffer) - 1, 0);
        if (bytes < 0) {
            uds_die("recv");
        }
        buffer[bytes] = '\0';
        printf("stream reply: %s\n", buffer);
    }

    close(fd);
}

static void run_dgram_client(const char *path)
{
    static const char *messages[] = {
        "hello from uds-test-client",
        "payload 0001: datagram socket traffic",
        "payload 0002: hex dump me",
        "quit",
    };
    int fd;
    size_t i;
    char buffer[UDS_TEST_BUFFER];
    char client_path[sizeof(((struct sockaddr_un *)0)->sun_path)];
    struct sockaddr_un server_addr;
    struct sockaddr_un client_addr;

    uds_build_client_path(client_path, sizeof(client_path), path);
    unlink(client_path);

    fd = socket(AF_UNIX, SOCK_DGRAM, 0);
    if (fd < 0) {
        uds_die("socket");
    }

    uds_fill_addr(&client_addr, client_path);
    if (bind(fd, (struct sockaddr *)&client_addr, sizeof(client_addr)) < 0) {
        uds_die("bind");
    }

    uds_fill_addr(&server_addr, path);
    for (i = 0; i < sizeof(messages) / sizeof(messages[0]); i++) {
        size_t len = strlen(messages[i]);
        ssize_t bytes = sendto(fd, messages[i], len, 0, (struct sockaddr *)&server_addr, sizeof(server_addr));

        if (bytes < 0 || (size_t)bytes != len) {
            uds_die("sendto");
        }

        bytes = recv(fd, buffer, sizeof(buffer) - 1, 0);
        if (bytes < 0) {
            uds_die("recv");
        }
        buffer[bytes] = '\0';
        printf("dgram reply: %s\n", buffer);
    }

    close(fd);
    unlink(client_path);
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
        run_stream_client(path);
    } else {
        run_dgram_client(path);
    }

    return EXIT_SUCCESS;
}
