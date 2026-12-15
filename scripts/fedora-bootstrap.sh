#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$ROOT_DIR/build}"
BUILD_TYPE="${BUILD_TYPE:-Release}"
GENERATOR="${GENERATOR:-Ninja}"
ENABLE_TESTS="${ENABLE_TESTS:-1}"
INSTALL_AFTER_BUILD="${INSTALL_AFTER_BUILD:-0}"
INSTALL_PREFIX="${INSTALL_PREFIX:-/usr/local}"
TARGET_ARCH="${TARGET_ARCH:-$(uname -m)}"

build_reqs=(
  cmake
  extra-cmake-modules
  gcc-c++
  ninja-build
  qt6-qtbase-devel
  qt6-qtdeclarative-devel
  qt6-qttools-devel
  qt6-qtwayland-devel
  kf6-qqc2-desktop-style
  kf6-knotifications-devel
  pkgconf-pkg-config
  polkit-devel
  systemd-devel
)

runtime_tools=(
  dnf
  polkit
  pciutils
  mokutil
  kmod
)

case "$TARGET_ARCH" in
  x86_64|amd64)
    TARGET_ARCH="x86_64"
    ;;
  aarch64|arm64)
    TARGET_ARCH="aarch64"
    ;;
  *)
    echo "Unsupported Fedora target architecture: $TARGET_ARCH" >&2
    echo "Supported targets: x86_64, aarch64" >&2
    exit 1
    ;;
esac

echo "Detected Ro-ASD target architecture: $TARGET_ARCH"

if [[ "$ENABLE_TESTS" == "1" ]]; then
  build_reqs+=(dbus-daemon)
fi

echo "[1/4] Installing Ro-ASD build dependencies..."
sudo dnf install -y "${build_reqs[@]}"

echo "[2/4] Installing runtime utilities used by diagnostics/driver workflows..."
sudo dnf install -y "${runtime_tools[@]}"

cmake_args=(
  -S "$ROOT_DIR"
  -B "$BUILD_DIR"
  -G "$GENERATOR"
  -DCMAKE_BUILD_TYPE="$BUILD_TYPE"
  -DCMAKE_INSTALL_PREFIX="$INSTALL_PREFIX"
)

if [[ "$ENABLE_TESTS" == "1" ]]; then
  cmake_args+=( -DBUILD_TESTS=ON )
else
  cmake_args+=( -DBUILD_TESTS=OFF )
fi

echo "[3/4] Configuring and building ($BUILD_TYPE)..."
cmake "${cmake_args[@]}"
cmake --build "$BUILD_DIR" -j"$(nproc)"

if [[ "$ENABLE_TESTS" == "1" ]]; then
  echo "[3.1/4] Running test suite..."
  ctest --test-dir "$BUILD_DIR" --output-on-failure
fi

echo "[4/4] Done."
echo "Run from build dir: $BUILD_DIR/ro-control"

if [[ "$INSTALL_AFTER_BUILD" == "1" ]]; then
  echo "Installing to $INSTALL_PREFIX..."
  sudo cmake --install "$BUILD_DIR"
fi
