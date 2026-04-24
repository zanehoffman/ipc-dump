#ifndef IPC_DUMP_H
#define IPC_DUMP_H

#include <stdint.h>

#define IPC_MAX_PATH 108
#define IPC_MAX_PAYLOAD 256
#define IPC_MAX_FILTERS 16

struct ipc_event {
    uint64_t timestamp_ns;
    uint32_t pid;
    uint32_t tgid;
    uint32_t msg_len;
    uint32_t payload_len;
    char socket_path[IPC_MAX_PATH];
    unsigned char payload[IPC_MAX_PAYLOAD];
};

struct pcap_file_header {
    uint32_t magic_number;
    uint16_t version_major;
    uint16_t version_minor;
    int32_t thiszone;
    uint32_t sigfigs;
    uint32_t snaplen;
    uint32_t network;
};

struct pcap_record_header {
    uint32_t ts_sec;
    uint32_t ts_usec;
    uint32_t incl_len;
    uint32_t orig_len;
};

struct ipc_pcap_frame_header {
    uint64_t timestamp_ns;
    uint32_t pid;
    uint32_t tgid;
    uint32_t msg_len;
    uint16_t socket_path_len;
    uint16_t payload_len;
};

struct capture_config {
    int pid_count;
    uint32_t pids[IPC_MAX_FILTERS];
    int path_count;
    char *paths[IPC_MAX_FILTERS];
    const char *output_file;
};

#endif
