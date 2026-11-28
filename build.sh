#!/usr/bin/env bash
# 本机 Linux 快速构建：不依赖系统安装 OpenGL 开发包、不需要 cmake。
# 依赖由 scripts/setup-sysroot.sh 下载 deb 解压到 build/sysroot（不写入系统目录）。
set -euo pipefail
ROOT="$(cd "$(dirname "$0")" && pwd)"
cd "$ROOT"
SYSROOT="$ROOT/build/sysroot/usr"
if [ ! -f "$SYSROOT/lib/x86_64-linux-gnu/libglfw.so" ]; then
  bash scripts/setup-sysroot.sh
fi
mkdir -p build
g++ -std=c++17 -O2 -Wall -Wextra -o build/backrooms \
  src/main.cpp src/World.cpp src/Png.cpp vendor/glad/src/glad.c \
  -Iinclude -Ivendor/glad/include -Ivendor/glm -I"$SYSROOT/include" \
  -L"$SYSROOT/lib/x86_64-linux-gnu" \
  -Wl,--no-as-needed -lglfw -l:libGL.so.1 -lz -lpthread -ldl -Wl,--as-needed \
  -Wl,-rpath,"$SYSROOT/lib/x86_64-linux-gnu" -Wl,--allow-shlib-undefined
echo "built: build/backrooms"
