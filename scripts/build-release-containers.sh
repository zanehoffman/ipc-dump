#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

docker build -f "$ROOT_DIR/docker/ubuntu-24.04.Dockerfile" -t ipc-dump:ubuntu-24.04 "$ROOT_DIR"
docker build -f "$ROOT_DIR/docker/fedora-40.Dockerfile" -t ipc-dump:fedora-40 "$ROOT_DIR"
