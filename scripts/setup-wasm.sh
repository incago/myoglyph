#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
case "$(uname -s)-$(uname -m)" in
    Darwin-arm64) platform=arm64-macos; hash=055c3dc2766772c38e71a05d353e35c322c7b2c6458a36a26a836f9808a550f8 ;;
    Darwin-x86_64) platform=x86_64-macos; hash=163dfd47f989b1a682744c1ae1f0e09a83ff5c4bbac9dcd8546909ab54cda5a1 ;;
    Linux-aarch64) platform=arm64-linux; hash=4cf4c553c4640e63e780442146f87d83fdff5737f988c06a6e3b2f0228e37665 ;;
    Linux-x86_64) platform=x86_64-linux; hash=b7d4d944c88503e4f21d84af07ac293e3440b1b6210bfd7fe78e0afd92c23bc2 ;;
    *) echo "Set WASI_SDK_PATH for this platform" >&2; exit 1 ;;
esac
mkdir -p .tools
cd .tools
if [[ ! -x wasi-sdk-27/bin/clang++ ]]; then
    archive="wasi-sdk-27.0-$platform.tar.gz"
    curl -fLsS --retry 2 "https://github.com/WebAssembly/wasi-sdk/releases/download/wasi-sdk-27/$archive" -o "$archive"
    echo "$hash  $archive" | shasum -a 256 -c -
    mkdir -p wasi-sdk-27
    tar -xzf "$archive" -C wasi-sdk-27 --strip-components=1
fi
./wasi-sdk-27/bin/clang++ --version
