#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$ROOT/build-deb}"
OUTPUT_DIR="${OUTPUT_DIR:-$ROOT}"

mkdir -p "$BUILD_DIR" "$OUTPUT_DIR"
BUILD_DIR="$(cd "$BUILD_DIR" && pwd)"
OUTPUT_DIR="$(cd "$OUTPUT_DIR" && pwd)"

for tool in cmake cpack dpkg-deb dpkg-shlibdeps; do
  command -v "$tool" >/dev/null || {
    echo "$tool is required to build the Debian package" >&2
    exit 1
  }
done

cmake -S "$ROOT" -B "$BUILD_DIR" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX=/usr \
  -DGTTY_BUILD_GUI=ON \
  -DGTTY_BUILD_TESTS=OFF
cmake --build "$BUILD_DIR" --target gtty gtty-cli --parallel

PACKAGE_DIR="$(mktemp -d "$BUILD_DIR/deb-package.XXXXXX")"
trap 'rm -rf -- "$PACKAGE_DIR"' EXIT
(cd "$BUILD_DIR" && cpack --config CPackConfig.cmake -G DEB -B "$PACKAGE_DIR")
shopt -s nullglob
packages=("$PACKAGE_DIR"/gtty_*.deb)
if (( ${#packages[@]} != 1 )); then
  echo "expected one Debian package in $PACKAGE_DIR, found ${#packages[@]}" >&2
  exit 1
fi
mv -f -- "${packages[0]}" "$OUTPUT_DIR/"
echo "Debian package created in $OUTPUT_DIR"
