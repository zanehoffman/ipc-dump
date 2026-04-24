#define _GNU_SOURCE

#include <bcc_common.h>
#include <libbpf.h>
#include <perf_reader.h>
#include <ctype.h>
#include <errno.h>
#include <getopt.h>
#include <limits.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>

#include "ipc_dump.h"

#define DLT_USER0 147
#define PERF_PAGES 64
#define ARRAY_SIZE(x) (sizeof(x) / sizeof((x)[0]))

#ifndef IPC_DUMP_BPF_SOURCE
#define IPC_DUMP_BPF_SOURCE "/usr/local/share/ipc-dump/bpf/ipc_dump.bpf.c"
#endif

static volatile sig_atomic_t exiting;
static FILE *pcap_fp;
static struct perf_reader **perf_readers;
static int perf_reader_count;

static void on_signal(int signo)
{
    (void)signo;
    exiting = 1;
}

static void usage(FILE *stream, const char *argv0)
{
    fprintf(stream,
            "Usage: %s [-p pid[,pid...]] [-s path[,path...]] [-w file]\n"
            "\n"
            "  -p, --pid       Filter on one or more sender TGIDs\n"
            "  -s, --socket    Filter on one or more exact Unix socket paths\n"
            "  -w, --write     Write captured events to a PCAP file using DLT_USER0\n"
            "  -h, --help      Show this help text\n",
            argv0);
}

static void die(const char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    exit(EXIT_FAILURE);
}

static void die_errno(int err, const char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);

    if (err != 0) {
        fprintf(stderr, ": %s", strerror(err));
    }

    fputc('\n', stderr);
    exit(EXIT_FAILURE);
}

static char *read_text_file(const char *path)
{
    FILE *fp;
    long size;
    char *buffer;

    fp = fopen(path, "rb");
    if (!fp) {
        die("failed to open %s: %s", path, strerror(errno));
    }

    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        die("failed to seek %s", path);
    }

    size = ftell(fp);
    if (size < 0) {
        fclose(fp);
        die("failed to determine size for %s", path);
    }

    rewind(fp);
    buffer = calloc((size_t)size + 1, 1);
    if (!buffer) {
        fclose(fp);
        die("out of memory");
    }

    if (fread(buffer, 1, (size_t)size, fp) != (size_t)size) {
        fclose(fp);
        free(buffer);
        die("failed to read %s", path);
    }

    fclose(fp);
    return buffer;
}

static char *load_bpf_template(void)
{
    FILE *fp = fopen("bpf/ipc_dump.bpf.c", "rb");

    if (fp) {
        fclose(fp);
        return read_text_file("bpf/ipc_dump.bpf.c");
    }

    return read_text_file(IPC_DUMP_BPF_SOURCE);
}

static bool file_exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

static void configure_kernel_headers(void)
{
    struct utsname uts;
    char kheaders_root[PATH_MAX];
    char kconfig_path[PATH_MAX];

    if (getenv("BCC_KERNEL_SOURCE")) {
        return;
    }

    if (uname(&uts) != 0) {
        return;
    }

    if (snprintf(kheaders_root, sizeof(kheaders_root), "/tmp/kheaders-%s", uts.release) >= (int)sizeof(kheaders_root)) {
        return;
    }
    if (snprintf(kconfig_path, sizeof(kconfig_path), "%s/include/linux/kconfig.h", kheaders_root) >= (int)sizeof(kconfig_path)) {
        return;
    }

    if (file_exists(kconfig_path)) {
        setenv("BCC_KERNEL_SOURCE", kheaders_root, 0);
    }
}

static void require_capture_privileges(void)
{
    if (geteuid() != 0) {
        die("ipc-dump requires root or CAP_BPF/CAP_PERFMON/CAP_SYS_ADMIN to attach kprobes");
    }
}

static void appendf(char **buffer, size_t *used, size_t *capacity, const char *fmt, ...)
{
    int written;
    va_list ap;

    while (1) {
        va_start(ap, fmt);
        written = vsnprintf(*buffer + *used, *capacity - *used, fmt, ap);
        va_end(ap);

        if (written < 0) {
            die("failed to render BPF source");
        }

        if (*used + (size_t)written < *capacity) {
            *used += (size_t)written;
            return;
        }

        *capacity *= 2;
        *buffer = realloc(*buffer, *capacity);
        if (!*buffer) {
            die("out of memory");
        }
    }
}

static char *escape_c_string(const char *input)
{
    size_t i;
    size_t len = strlen(input);
    char *out = calloc(len * 4 + 1, 1);
    size_t used = 0;

    if (!out) {
        die("out of memory");
    }

    for (i = 0; i < len; i++) {
        unsigned char ch = (unsigned char)input[i];

        switch (ch) {
        case '\\':
            out[used++] = '\\';
            out[used++] = '\\';
            break;
        case '"':
            out[used++] = '\\';
            out[used++] = '"';
            break;
        case '\n':
            out[used++] = '\\';
            out[used++] = 'n';
            break;
        case '\r':
            out[used++] = '\\';
            out[used++] = 'r';
            break;
        case '\t':
            out[used++] = '\\';
            out[used++] = 't';
            break;
        default:
            if (isprint(ch)) {
                out[used++] = (char)ch;
            } else {
                used += (size_t)snprintf(out + used, 5, "\\x%02x", ch);
            }
            break;
        }
    }

    return out;
}

static char *build_pid_filter(const struct capture_config *cfg)
{
    char *buffer = calloc(4096, 1);
    size_t used = 0;
    size_t cap = 4096;
    int i;

    if (!buffer) {
        die("out of memory");
    }

    appendf(&buffer, &used, &cap, "static inline int pid_allowed(u32 pid)\n{\n");
    if (cfg->pid_count == 0) {
        appendf(&buffer, &used, &cap, "    return 1;\n}\n");
        return buffer;
    }

    appendf(&buffer, &used, &cap, "    if (0) {}\n");
    for (i = 0; i < cfg->pid_count; i++) {
        appendf(&buffer, &used, &cap, "    else if (pid == %u) { return 1; }\n", cfg->pids[i]);
    }
    appendf(&buffer, &used, &cap, "    return 0;\n}\n");
    return buffer;
}

static char *build_path_filter(const struct capture_config *cfg)
{
    char *buffer = calloc(8192, 1);
    size_t used = 0;
    size_t cap = 8192;
    int i;

    if (!buffer) {
        die("out of memory");
    }

    appendf(&buffer, &used, &cap, "static inline int path_allowed(const char *path)\n{\n");
    if (cfg->path_count == 0) {
        appendf(&buffer, &used, &cap, "    return 1;\n}\n");
        return buffer;
    }

    appendf(&buffer, &used, &cap, "    if (!path[0]) { return 0; }\n");
    appendf(&buffer, &used, &cap, "    if (0) {}\n");
    for (i = 0; i < cfg->path_count; i++) {
        char *escaped = escape_c_string(cfg->paths[i]);

        appendf(&buffer, &used, &cap, "    else if (__builtin_memcmp(path, \"%s\", %zu) == 0 && path[%zu] == '\\0') { return 1; }\n",
                escaped, strlen(cfg->paths[i]), strlen(cfg->paths[i]));
        free(escaped);
    }
    appendf(&buffer, &used, &cap, "    return 0;\n}\n");
    return buffer;
}

static char *replace_token(const char *source, const char *token, const char *replacement)
{
    const char *match;
    size_t prefix_len;
    size_t token_len = strlen(token);
    size_t replacement_len = strlen(replacement);
    size_t source_len = strlen(source);
    char *output;

    match = strstr(source, token);
    if (!match) {
        die("missing token %s in BPF source", token);
    }

    prefix_len = (size_t)(match - source);
    output = calloc(source_len - token_len + replacement_len + 1, 1);
    if (!output) {
        die("out of memory");
    }

    memcpy(output, source, prefix_len);
    memcpy(output + prefix_len, replacement, replacement_len);
    strcpy(output + prefix_len + replacement_len, match + token_len);
    return output;
}

static char *render_bpf_source(const char *template_src, const struct capture_config *cfg)
{
    char *pid_filter = build_pid_filter(cfg);
    char *path_filter = build_path_filter(cfg);
    char *step1 = replace_token(template_src, "__PID_FILTER_FN__", pid_filter);
    char *step2 = replace_token(step1, "__PATH_FILTER_FN__", path_filter);

    free(pid_filter);
    free(path_filter);
    free(step1);
    return step2;
}

static void add_pid_filter(struct capture_config *cfg, const char *text)
{
    char *copy = strdup(text);
    char *token;
    char *save = NULL;

    if (!copy) {
        die("out of memory");
    }

    for (token = strtok_r(copy, ",", &save); token; token = strtok_r(NULL, ",", &save)) {
        char *end = NULL;
        unsigned long value;

        if (cfg->pid_count >= IPC_MAX_FILTERS) {
            die("too many PID filters (max %d)", IPC_MAX_FILTERS);
        }

        value = strtoul(token, &end, 10);
        if (!token[0] || !end || *end != '\0' || value > UINT32_MAX) {
            die("invalid PID filter: %s", token);
        }

        cfg->pids[cfg->pid_count++] = (uint32_t)value;
    }

    free(copy);
}

static void add_path_filter(struct capture_config *cfg, const char *text)
{
    char *copy = strdup(text);
    char *token;
    char *save = NULL;

    if (!copy) {
        die("out of memory");
    }

    for (token = strtok_r(copy, ",", &save); token; token = strtok_r(NULL, ",", &save)) {
        size_t len = strlen(token);

        if (cfg->path_count >= IPC_MAX_FILTERS) {
            die("too many socket path filters (max %d)", IPC_MAX_FILTERS);
        }

        if (len == 0 || len >= IPC_MAX_PATH) {
            die("invalid socket path filter: %s", token);
        }

        cfg->paths[cfg->path_count] = strdup(token);
        if (!cfg->paths[cfg->path_count]) {
            die("out of memory");
        }
        cfg->path_count++;
    }

    free(copy);
}

static void print_hexdump(const unsigned char *data, size_t len)
{
    size_t offset;

    for (offset = 0; offset < len; offset += 16) {
        size_t i;
        size_t line_len = len - offset;

        if (line_len > 16) {
            line_len = 16;
        }

        printf("  %04zx  ", offset);
        for (i = 0; i < 16; i++) {
            if (i < line_len) {
                printf("%02x ", data[offset + i]);
            } else {
                printf("   ");
            }

            if (i == 7) {
                putchar(' ');
            }
        }

        printf(" |");
        for (i = 0; i < line_len; i++) {
            unsigned char ch = data[offset + i];
            putchar(isprint(ch) ? ch : '.');
        }
        for (; i < 16; i++) {
            putchar(' ');
        }
        printf("|\n");
    }
}

static void write_pcap_header(FILE *fp)
{
    struct pcap_file_header hdr = {
        .magic_number = 0xa1b2c3d4u,
        .version_major = 2,
        .version_minor = 4,
        .thiszone = 0,
        .sigfigs = 0,
        .snaplen = sizeof(struct ipc_pcap_frame_header) + IPC_MAX_PATH + IPC_MAX_PAYLOAD,
        .network = DLT_USER0,
    };

    if (fwrite(&hdr, sizeof(hdr), 1, fp) != 1) {
        die("failed to write PCAP header");
    }
}

static void write_pcap_event(const struct ipc_event *event)
{
    struct ipc_pcap_frame_header frame_hdr;
    struct pcap_record_header record_hdr;
    size_t path_len = strnlen(event->socket_path, IPC_MAX_PATH);
    uint32_t frame_len;

    if (!pcap_fp) {
        return;
    }

    frame_hdr.timestamp_ns = event->timestamp_ns;
    frame_hdr.pid = event->pid;
    frame_hdr.tgid = event->tgid;
    frame_hdr.msg_len = event->msg_len;
    frame_hdr.socket_path_len = (uint16_t)path_len;
    frame_hdr.payload_len = (uint16_t)event->payload_len;

    frame_len = (uint32_t)(sizeof(frame_hdr) + path_len + event->payload_len);
    record_hdr.ts_sec = (uint32_t)(event->timestamp_ns / 1000000000ull);
    record_hdr.ts_usec = (uint32_t)((event->timestamp_ns % 1000000000ull) / 1000ull);
    record_hdr.incl_len = frame_len;
    record_hdr.orig_len = frame_len;

    if (fwrite(&record_hdr, sizeof(record_hdr), 1, pcap_fp) != 1 ||
        fwrite(&frame_hdr, sizeof(frame_hdr), 1, pcap_fp) != 1 ||
        (path_len && fwrite(event->socket_path, path_len, 1, pcap_fp) != 1) ||
        (event->payload_len && fwrite(event->payload, event->payload_len, 1, pcap_fp) != 1)) {
        die("failed to write PCAP record");
    }

    fflush(pcap_fp);
}

static void handle_event(void *cookie, void *data, int data_len)
{
    const struct ipc_event *event = data;
    char ts[64];
    struct timespec spec;
    struct tm tm;
    const char *path;

    (void)cookie;
    if ((size_t)data_len < sizeof(*event)) {
        return;
    }

    spec.tv_sec = (time_t)(event->timestamp_ns / 1000000000ull);
    spec.tv_nsec = (long)(event->timestamp_ns % 1000000000ull);
    localtime_r(&spec.tv_sec, &tm);
    strftime(ts, sizeof(ts), "%F %T", &tm);

    path = event->socket_path[0] ? event->socket_path : "<unnamed>";
    printf("%s.%09ld [%u -> %s] len=%u captured=%u\n",
           ts, spec.tv_nsec, event->tgid, path, event->msg_len, event->payload_len);
    print_hexdump(event->payload, event->payload_len);
    putchar('\n');
    fflush(stdout);

    write_pcap_event(event);
}

static void handle_lost(void *cookie, uint64_t lost)
{
    (void)cookie;
    fprintf(stderr, "lost %llu events\n", (unsigned long long)lost);
}

static void cleanup_filters(struct capture_config *cfg)
{
    int i;

    for (i = 0; i < cfg->path_count; i++) {
        free(cfg->paths[i]);
    }
}

static int load_bpf_program(void *module, const char *name, enum bpf_prog_type prog_type)
{
    void *start = bpf_function_start(module, name);
    size_t size = bpf_function_size(module, name);
    char *license = bpf_module_license(module);
    unsigned kern_version = bpf_module_kern_version(module);

    if (!start || size == 0) {
        die("failed to find BPF function %s", name);
    }

    return bcc_func_load(module, prog_type, name, start, (int)size, license,
                         kern_version, 0, NULL, 0, NULL, -1);
}

static void open_perf_buffers(int events_fd)
{
    long cpu_total = sysconf(_SC_NPROCESSORS_ONLN);
    int cpu;

    if (cpu_total <= 0) {
        die("failed to determine online CPU count");
    }

    perf_readers = calloc((size_t)cpu_total, sizeof(*perf_readers));
    if (!perf_readers) {
        die("out of memory");
    }

    for (cpu = 0; cpu < cpu_total; cpu++) {
        struct perf_reader *reader;
        int reader_fd;
        int key = cpu;

        reader = bpf_open_perf_buffer(handle_event, handle_lost, NULL, -1, cpu, PERF_PAGES);
        if (!reader) {
            die("failed to open perf buffer for CPU %d", cpu);
        }

        reader_fd = perf_reader_fd(reader);
        if (bpf_update_elem(events_fd, &key, &reader_fd, 0) < 0) {
            die("failed to attach perf buffer to CPU %d", cpu);
        }

        perf_readers[perf_reader_count++] = reader;
    }
}

static void close_perf_buffers(void)
{
    int i;

    for (i = 0; i < perf_reader_count; i++) {
        perf_reader_free(perf_readers[i]);
    }
    free(perf_readers);
    perf_readers = NULL;
    perf_reader_count = 0;
}

int main(int argc, char **argv)
{
    static const struct option long_options[] = {
        { "pid", required_argument, NULL, 'p' },
        { "socket", required_argument, NULL, 's' },
        { "write", required_argument, NULL, 'w' },
        { "help", no_argument, NULL, 'h' },
        { NULL, 0, NULL, 0 },
    };

    struct capture_config cfg = { 0 };
    char *bpf_template = NULL;
    char *bpf_source = NULL;
    void *module = NULL;
    int option;
    int events_fd;
    int stream_fd;
    int dgram_fd;

    while ((option = getopt_long(argc, argv, "p:s:w:h", long_options, NULL)) != -1) {
        switch (option) {
        case 'p':
            add_pid_filter(&cfg, optarg);
            break;
        case 's':
            add_path_filter(&cfg, optarg);
            break;
        case 'w':
            cfg.output_file = optarg;
            break;
        case 'h':
            usage(stdout, argv[0]);
            return 0;
        default:
            usage(stderr, argv[0]);
            return 1;
        }
    }

    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);

    require_capture_privileges();

    if (cfg.output_file) {
        pcap_fp = fopen(cfg.output_file, "wb");
        if (!pcap_fp) {
            die("failed to open %s: %s", cfg.output_file, strerror(errno));
        }
        write_pcap_header(pcap_fp);
    }

    configure_kernel_headers();

    bpf_template = load_bpf_template();
    bpf_source = render_bpf_source(bpf_template, &cfg);

    errno = 0;
    module = bpf_module_create_c_from_string(bpf_source, 0, NULL, 0, true, NULL);
    if (!module) {
        if (errno == EPERM) {
            die_errno(errno, "failed to initialize BPF runtime");
        }
        die("failed to compile BPF program; verify libbcc, kernel headers, and clang are installed");
    }

    stream_fd = load_bpf_program(module, "trace_unix_stream_sendmsg", BPF_PROG_TYPE_KPROBE);
    if (stream_fd < 0) {
        die("failed to load unix_stream_sendmsg probe");
    }

    dgram_fd = load_bpf_program(module, "trace_unix_dgram_sendmsg", BPF_PROG_TYPE_KPROBE);
    if (dgram_fd < 0) {
        die("failed to load unix_dgram_sendmsg probe");
    }

    if (bpf_attach_kprobe(stream_fd, BPF_PROBE_ENTRY, "ipc_dump_unix_stream_sendmsg", "unix_stream_sendmsg", 0, 0) < 0) {
        die("failed to attach unix_stream_sendmsg kprobe");
    }

    if (bpf_attach_kprobe(dgram_fd, BPF_PROBE_ENTRY, "ipc_dump_unix_dgram_sendmsg", "unix_dgram_sendmsg", 0, 0) < 0) {
        die("failed to attach unix_dgram_sendmsg kprobe");
    }

    events_fd = bpf_table_fd(module, "events");
    if (events_fd < 0) {
        die("failed to find perf buffer map");
    }

    open_perf_buffers(events_fd);

    while (!exiting) {
        perf_reader_poll(perf_reader_count, perf_readers, 1000);
    }

    close_perf_buffers();
    if (module) {
        bpf_module_destroy(module);
    }
    if (pcap_fp) {
        fclose(pcap_fp);
    }
    free(bpf_template);
    free(bpf_source);
    cleanup_filters(&cfg);
    return 0;
}
