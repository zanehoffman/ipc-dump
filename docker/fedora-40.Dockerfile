FROM fedora:40

RUN dnf install -y \
        bison \
        ca-certificates \
        clang \
        cmake \
        elfutils-libelf-devel \
        flex \
        gcc \
        git \
        llvm-devel \
        clang-devel \
        make \
        pkgconf-pkg-config \
        zlib-devel && \
    dnf clean all

WORKDIR /src
COPY . .

RUN make clean && make
