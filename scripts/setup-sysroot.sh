#!/usr/bin/env bash
# 为无 root、无系统 OpenGL 开发包的 Linux 环境准备一个项目内 sysroot。
# 只下载 deb 并解压到 build/sysroot，不安装任何系统包、不需要 sudo。
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DEBS="$ROOT/build/debs"
SYSROOT="$ROOT/build/sysroot"
mkdir -p "$DEBS" "$SYSROOT"
cd "$DEBS"
PKGS=(
  libglfw3-dev libglfw3 libgl1-mesa-dev
  libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev
  libxi-dev libxkbcommon-dev libwayland-dev
)
apt-get download "${PKGS[@]}"
for d in *.deb; do
  dpkg-deb -x "$d" "$SYSROOT"
done
echo "sysroot ready: $SYSROOT"
