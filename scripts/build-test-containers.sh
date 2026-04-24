#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BASE_IMAGE="${BASE_IMAGE:-ipc-dump:ubuntu-24.04}"

docker build \
  --build-arg "IPC_DUMP_BASE=${BASE_IMAGE}" \
  -f "$ROOT_DIR/docker/test-server.Dockerfile" \
  -t ipc-dump-test-server:ubuntu-24.04 \
  "$ROOT_DIR"

docker build \
  --build-arg "IPC_DUMP_BASE=${BASE_IMAGE}" \
  -f "$ROOT_DIR/docker/test-client.Dockerfile" \
  -t ipc-dump-test-client:ubuntu-24.04 \
  "$ROOT_DIR"
