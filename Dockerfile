FROM ubuntu:24.04

# 说明：本机网络对镜像站的 HTTPS 有证书拦截，容器内用官方 HTTP 源最稳（实测约 1 MB/s）
ENV DEBIAN_FRONTEND=noninteractive

# xv6 所需工具链：gcc-riscv64-linux-gnu + qemu-system-riscv64 + gdb-multiarch + python3(make grade 需要)
RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential \
        git \
        gdb-multiarch \
        qemu-system-misc \
        gcc-riscv64-linux-gnu \
        python3 \
        vim \
        less \
        file \
        ca-certificates \
        sudo \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /home/xv6

CMD ["/bin/bash"]