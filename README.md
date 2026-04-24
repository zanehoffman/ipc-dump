# ipc-dump

`ipc-dump` is a `tcpdump`-style tracer for Unix domain socket traffic on Linux.

It uses eBPF with BCC to hook:

- `unix_stream_sendmsg`
- `unix_dgram_sendmsg`

and captures:

- timestamp
- sender PID/TGID
- socket path when available
- payload bytes

It supports live terminal output and PCAP export using `DLT_USER0` so captures can be opened in Wireshark.

## Status

This project is currently Linux-only and targets kernels with eBPF kprobe support.

The build fetches BCC from upstream and links against its static archive target, but the final Ubuntu binary still dynamically links LLVM and other system libraries. Treat releases as distro-specific artifacts, not as one universal static binary.

## Features

- Trace Unix domain socket stream and datagram sends
- Show live hex/ASCII payload output
- Filter by PID
- Filter by exact socket path
- Write captures to PCAP with `-w`
- Include UDS test client/server programs for smoke testing
- Build inside Docker for repeatable release packaging

## Example Output

```text
2026-04-24 07:12:15.123456789 [4242 -> /tmp/ipc-dump-test.sock] len=29 captured=29
  0000  68 65 6c 6c 6f 20 66 72  6f 6d 20 75 64 73 2d 74  |hello from uds-t|
  0010  65 73 74 2d 63 6c 69 65  6e 74                    |est-client      |
```

## Requirements

- Linux
- eBPF kprobe support in the running kernel
- root privileges to run the tracer
- Docker if you want the containerized build flow

For host builds, see [BUILDING.md](./BUILDING.md).

## Quick Start

Build the Ubuntu image:

```sh
docker build -f docker/ubuntu-24.04.Dockerfile -t ipc-dump:ubuntu-24.04 .
```

Copy binaries out of the image:

```sh
docker create --name ipc-dump-build ipc-dump:ubuntu-24.04
docker cp ipc-dump-build:/src/build/ipc-dump .
docker cp ipc-dump-build:/src/build/uds-test-server .
docker cp ipc-dump-build:/src/build/uds-test-client .
docker rm ipc-dump-build
```

Build details and binary locations are documented in [BUILDING.md](./BUILDING.md).

## Releases

This repository is set up for tag-driven GitHub releases.

When you push a tag such as:

```sh
git tag v0.1.0
git push origin v0.1.0
```

GitHub Actions will:

- build the release binaries in Docker
- package them by target platform
- create or update the GitHub release for that tag
- upload the packaged binaries as release assets

Current release targets:

- `ubuntu-24.04`
- `fedora-40`

Each release asset is uploaded as a tarball plus a SHA-256 checksum file.

## Usage

Run live capture:

```sh
sudo ./ipc-dump
```

Filter by PID:

```sh
sudo ./ipc-dump -p 1234,5678
```

Filter by exact socket path:

```sh
sudo ./ipc-dump -s /tmp/demo.sock,/run/app/bus.sock
```

Write a PCAP:

```sh
sudo ./ipc-dump -w uds.pcap
```

Combine filters and PCAP output:

```sh
sudo ./ipc-dump -p 4242 -s /run/my.sock -w capture.pcap
```

## Command Line

```text
Usage: ipc-dump [-p pid[,pid...]] [-s path[,path...]] [-w file]

  -p, --pid       Filter on one or more sender TGIDs
  -s, --socket    Filter on one or more exact Unix socket paths
  -w, --write     Write captured events to a PCAP file using DLT_USER0
  -h, --help      Show help
```

## PCAP Format

Unix domain socket traffic does not map cleanly to Ethernet-based link-layer formats, so `ipc-dump` writes PCAP records with `DLT_USER0`.

Each packet body contains:

1. `struct ipc_pcap_frame_header`
2. raw socket path bytes without a trailing NUL
3. raw payload bytes

The struct definitions are in [include/ipc_dump.h](./include/ipc_dump.h).

Wireshark can open the file, but without a custom dissector it will treat the payload as user-defined bytes.

## Test Harness

This repo includes:

- `uds-test-server`
- `uds-test-client`

Both support:

- `stream`
- `dgram`

Local examples:

```sh
./build/uds-test-server stream /tmp/ipc-dump-test.sock
./build/uds-test-client stream /tmp/ipc-dump-test.sock
```

```sh
./build/uds-test-server dgram /tmp/ipc-dump-test.sock
./build/uds-test-client dgram /tmp/ipc-dump-test.sock
```

Containerized test images:

```sh
./scripts/build-test-containers.sh
```

This creates:

- `ipc-dump-test-server:ubuntu-24.04`
- `ipc-dump-test-client:ubuntu-24.04`

The test images contain:

- `/usr/local/bin/ipc-dump`
- `/usr/local/bin/uds-test-server`
- `/usr/local/bin/uds-test-client`

## Validated Test Flow

The included container test harness has been validated for both:

- `SOCK_STREAM`
- `SOCK_DGRAM`

using a shared bind mount for the socket path between client and server containers.

## Repository Layout

```text
.
├── bpf/                  eBPF probe source
├── cmake/                CMake helper modules
├── docker/               build and test container definitions
├── include/              shared structs
├── scripts/              helper scripts
├── src/                  ipc-dump userspace frontend
└── test/                 UDS test client/server
```

## Limitations

- Payload capture is truncated to `IPC_MAX_PAYLOAD` bytes per event.
- Payload extraction currently reads up to the first four `iovec` segments.
- Abstract namespace UDS endpoints may not produce a printable filesystem path.
- Kernel structure layouts can vary across distro/kernel combinations and should be validated on supported targets.
- Current output captures sends, not a full bidirectional socket session model.

## Roadmap Ideas

- Wireshark dissector for the `DLT_USER0` payload format
- packaged release binaries for multiple distros
- richer filtering
- optional JSON output
- better handling for abstract namespace sockets

## License

This project is licensed under the GNU General Public License v3.0 or later.

See [LICENSE](./LICENSE).

The BCC dependency retains its own upstream licensing in its upstream repository.
