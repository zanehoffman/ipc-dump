#!/usr/bin/env bash
set -euo pipefail

if [[ $# -ne 3 ]]; then
  echo "Usage: $0 <docker-image> <platform-label> <output-dir>" >&2
  exit 1
fi

IMAGE="$1"
PLATFORM="$2"
OUTPUT_DIR="$3"
PACKAGE_ROOT="$OUTPUT_DIR/ipc-dump-$PLATFORM"
CONTAINER_NAME="ipc-dump-release-${PLATFORM//[^a-zA-Z0-9_.-]/-}"

mkdir -p "$PACKAGE_ROOT"
docker create --name "$CONTAINER_NAME" "$IMAGE" >/dev/null
trap 'docker rm -f "$CONTAINER_NAME" >/dev/null 2>&1 || true' EXIT

docker cp "$CONTAINER_NAME:/src/build/ipc-dump" "$PACKAGE_ROOT/ipc-dump"
docker cp "$CONTAINER_NAME:/src/build/uds-test-server" "$PACKAGE_ROOT/uds-test-server"
docker cp "$CONTAINER_NAME:/src/build/uds-test-client" "$PACKAGE_ROOT/uds-test-client"

cp LICENSE README.md BUILDING.md "$PACKAGE_ROOT/"

tar -C "$OUTPUT_DIR" -czf "$OUTPUT_DIR/ipc-dump-$PLATFORM.tar.gz" "ipc-dump-$PLATFORM"
sha256sum "$OUTPUT_DIR/ipc-dump-$PLATFORM.tar.gz" > "$OUTPUT_DIR/ipc-dump-$PLATFORM.tar.gz.sha256"

docker rm -f "$CONTAINER_NAME" >/dev/null
trap - EXIT
