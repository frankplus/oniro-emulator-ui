# Cross-compiles for Windows. SDL needs newer headers than those of Ubuntu 20.04.
FROM ubuntu:24.04
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
    cmake ninja-build g++-mingw-w64-x86-64-posix && rm -rf /var/lib/apt/lists/*
