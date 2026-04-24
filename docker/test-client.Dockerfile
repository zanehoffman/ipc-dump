ARG IPC_DUMP_BASE=ipc-dump:ubuntu-24.04
FROM ${IPC_DUMP_BASE}

RUN apt-get update && \
    DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
        libclang-cpp18 \
        libedit2 \
        libelf1t64 \
        libffi8 \
        libicu74 \
        libxml2 \
        libz3-4 \
        libzstd1 && \
    rm -rf /var/lib/apt/lists/*

RUN cp /src/build/ipc-dump /usr/local/bin/ipc-dump && \
    cp /src/build/uds-test-server /usr/local/bin/uds-test-server && \
    cp /src/build/uds-test-client /usr/local/bin/uds-test-client

ENTRYPOINT ["/usr/local/bin/uds-test-client"]
CMD ["stream"]
