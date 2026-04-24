#include <uapi/linux/ptrace.h>
#include <linux/net.h>
#include <linux/socket.h>
#include <linux/un.h>
#include <linux/uio.h>
#include <net/af_unix.h>

#define IPC_MAX_PATH 108
#define IPC_MAX_PAYLOAD 256
#define IPC_IOV_LIMIT 4

struct ipc_event {
    u64 timestamp_ns;
    u32 pid;
    u32 tgid;
    u32 msg_len;
    u32 payload_len;
    char socket_path[IPC_MAX_PATH];
    unsigned char payload[IPC_MAX_PAYLOAD];
};

struct unix_address_compat {
    atomic_t refcnt;
    int len;
    struct sockaddr_un name[0];
};

BPF_PERCPU_ARRAY(scratch_events, struct ipc_event, 1);
BPF_PERF_OUTPUT(events);

__PID_FILTER_FN__
__PATH_FILTER_FN__

static inline void capture_socket_path(struct ipc_event *event, struct socket *sock)
{
    struct sock *sk = NULL;
    struct unix_sock *unix_sk = NULL;
    struct unix_address_compat *addr = NULL;
    struct sockaddr_un *sun = NULL;

    bpf_probe_read_kernel(&sk, sizeof(sk), &sock->sk);
    if (!sk) {
        return;
    }

    unix_sk = (struct unix_sock *)sk;
    bpf_probe_read_kernel(&addr, sizeof(addr), &unix_sk->addr);
    if (!addr) {
        return;
    }

    sun = (struct sockaddr_un *)&addr->name[0];
    bpf_probe_read_kernel_str(event->socket_path, sizeof(event->socket_path), sun->sun_path);
}

static inline void capture_payload(struct ipc_event *event, struct msghdr *msg, size_t len)
{
    struct iov_iter iter = {};
    const struct iovec *iov = NULL;
    u32 offset = 0;
    struct iovec vec = {};
    void *base;
    u32 chunk;

    bpf_probe_read_kernel(&iter, sizeof(iter), &msg->msg_iter);

    if (iter_is_ubuf(&iter)) {
        iov = (const struct iovec *)&iter.__ubuf_iovec;
    } else if (iter_is_iovec(&iter)) {
        iov = iter_iov(&iter);
    } else {
        return;
    }

    if (!iov) {
        return;
    }

    offset = (u32)iter.iov_offset;
    bpf_probe_read_kernel(&vec, sizeof(vec), iov);
    base = vec.iov_base;
    chunk = (u32)vec.iov_len;

    if (!base || chunk == 0) {
        return;
    }

    if (offset >= chunk) {
        return;
    }

    if (offset) {
        base = (char *)base + offset;
        chunk -= offset;
    }

    if (chunk > (u32)len) {
        chunk = (u32)len;
    }

    if (chunk >= IPC_MAX_PAYLOAD) {
        chunk = IPC_MAX_PAYLOAD - 1;
    }

    bpf_probe_read_user(event->payload, chunk, base);
    event->payload_len = chunk;
}

static inline int trace_sendmsg(struct pt_regs *ctx, struct socket *sock, struct msghdr *msg, size_t len)
{
    u32 key = 0;
    u64 pid_tgid = bpf_get_current_pid_tgid();
    u32 pid = pid_tgid;
    u32 tgid = pid_tgid >> 32;
    struct ipc_event *event;

    if (!pid_allowed(tgid)) {
        return 0;
    }

    event = scratch_events.lookup(&key);
    if (!event) {
        return 0;
    }

    __builtin_memset(event, 0, sizeof(*event));
    event->timestamp_ns = bpf_ktime_get_ns();
    event->pid = pid;
    event->tgid = tgid;
    event->msg_len = len;

    capture_socket_path(event, sock);
    if (!path_allowed(event->socket_path)) {
        return 0;
    }

    capture_payload(event, msg, len);
    events.perf_submit(ctx, event, sizeof(*event));
    return 0;
}

int trace_unix_stream_sendmsg(struct pt_regs *ctx, struct socket *sock, struct msghdr *msg, size_t len)
{
    return trace_sendmsg(ctx, sock, msg, len);
}

int trace_unix_dgram_sendmsg(struct pt_regs *ctx, struct socket *sock, struct msghdr *msg, size_t len)
{
    return trace_sendmsg(ctx, sock, msg, len);
}
