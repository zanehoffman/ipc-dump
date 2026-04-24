# Building `ipc-dump`

This document covers the Docker-based build flow for this repository and shows where the built binaries live after a successful container build.

## Main build image

Build the Ubuntu image:

```sh
docker build -f docker/ubuntu-24.04.Dockerfile -t ipc-dump:ubuntu-24.04 .
```

This image compiles:

- `ipc-dump`
- `uds-test-server`
- `uds-test-client`

## Where the binaries are inside the build image

After the build completes, the binaries exist inside the image at:

```text
/src/build/ipc-dump
/src/build/uds-test-server
/src/build/uds-test-client
```

The source tree inside the image is rooted at:

```text
/src
```

## Copy binaries out of the built image

Create a container from the image:

```sh
docker create --name ipc-dump-build ipc-dump:ubuntu-24.04
```

Copy the binaries to the host:

```sh
docker cp ipc-dump-build:/src/build/ipc-dump .
docker cp ipc-dump-build:/src/build/uds-test-server .
docker cp ipc-dump-build:/src/build/uds-test-client .
```

Remove the temporary container:

```sh
docker rm ipc-dump-build
```

## Inspect the build output in the image

Open a shell in the built image:

```sh
docker run --rm -it --entrypoint /bin/bash ipc-dump:ubuntu-24.04
```

Then inspect:

```sh
ls -l /src/build
```

## Build the test images

After the main image exists, build the test images:

```sh
./scripts/build-test-containers.sh
```

This produces:

- `ipc-dump-test-server:ubuntu-24.04`
- `ipc-dump-test-client:ubuntu-24.04`

Those images copy the built binaries into:

```text
/usr/local/bin/ipc-dump
/usr/local/bin/uds-test-server
/usr/local/bin/uds-test-client
```

## Notes

- The Docker build fetches BCC from upstream during CMake configure and pins it to a specific git revision.
- The final `ipc-dump` binary is not fully static on Ubuntu; it still dynamically links LLVM and other system libraries.
- If you publish GitHub release artifacts, the simplest path is to copy the binaries out of the built image and upload them directly.

## Packaging release artifacts locally

To package a built image into a release tarball:

```sh
chmod +x scripts/package-release-artifacts.sh
mkdir -p dist
./scripts/package-release-artifacts.sh ipc-dump:ubuntu-24.04 ubuntu-24.04 dist
```

This creates:

```text
dist/ipc-dump-ubuntu-24.04.tar.gz
dist/ipc-dump-ubuntu-24.04.tar.gz.sha256
```

The tarball contains:

- `ipc-dump`
- `uds-test-server`
- `uds-test-client`
- `LICENSE`
- `README.md`
- `BUILDING.md`
