#!/bin/sh
# Build the native executables and Generic module, or package KR_GENERIC_KO.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")" && pwd)

if [ -n "${ANDROID_NDK_CLANG:-}" ]; then
    CLANG=$ANDROID_NDK_CLANG
elif command -v armv7a-linux-androideabi23-clang >/dev/null 2>&1; then
    CLANG=$(command -v armv7a-linux-androideabi23-clang)
else
    if [ -n "${ANDROID_NDK_HOME:-}" ]; then
        NDK=$ANDROID_NDK_HOME
    else
        SDK=${ANDROID_HOME:-${ANDROID_SDK_ROOT:-}}
        if [ -z "$SDK" ]; then
            echo 'Set ANDROID_NDK_CLANG, ANDROID_NDK_HOME, ANDROID_HOME, or ANDROID_SDK_ROOT.' >&2
            exit 1
        fi
        NDK=$(find "$SDK/ndk" -mindepth 1 -maxdepth 1 -type d | sort -V | tail -1)
    fi
    CLANG="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/armv7a-linux-androideabi23-clang"
fi
if [ ! -x "$CLANG" ]; then
    echo "Android NDK clang is not executable: $CLANG" >&2
    exit 1
fi

OUT="$ROOT/app/src/main/jniLibs/armeabi-v7a"
mkdir -p "$OUT"
rm -f "$OUT/libkr_iphone_chooser.so"

build() {
    src=$1
    out=$2
    opt=$3
    "$CLANG" \
        -target armv7a-linux-gnueabi \
        -mcpu=cortex-a7 -mthumb -mfloat-abi=soft \
        "$opt" \
        -ffreestanding -fno-builtin -fno-stack-protector -fomit-frame-pointer \
        -fno-pic -fno-pie -fno-unwind-tables -fno-asynchronous-unwind-tables \
        -Wall -Wextra -nostdlib -static -fuse-ld=lld \
        -Wl,-e,_start -Wl,--build-id=none \
        -o "$OUT/$out" "$ROOT/$src"
}

build native/dcdbgd.c libexploit.so -O2
build native/usb-apple-ram-patch.c libpayload.so -Os
build native/rootd.c librootd.so -O2

"${CLANG}++" -std=c++17 -O2 -static \
    -o "$OUT/libiphone_renegotiate.so" "$ROOT/native/iphone-renegotiate.cpp"
llvm-strip "$OUT/libiphone_renegotiate.so"

# Build Generic with Kbuild only when no prebuilt KR_GENERIC_KO was supplied.
if [ -z "${KR_GENERIC_KO:-}" ]; then
KERNEL_TREE=${KR_KERNEL_SRC:-${KERNEL_SRC:-}}
if [ -z "$KERNEL_TREE" ]; then
    echo 'Set KR_KERNEL_SRC (or KERNEL_SRC) to the prepared kernel source tree.' >&2
    exit 1
fi
if [ ! -d "$KERNEL_TREE" ]; then
    echo "Kernel source tree does not exist: $KERNEL_TREE" >&2
    exit 1
fi

# Prepare a fresh public kernel tree with the supplied reference config.
# An existing .config is preserved; verify it matches the target ABI.
if [ ! -f "$KERNEL_TREE/.config" ]; then
    make -C "$ROOT/native" KDIR="$KERNEL_TREE" prepare
fi
make -C "$ROOT/native" KDIR="$KERNEL_TREE"
cp "$ROOT/native/kr_iphone_generic.ko" "$OUT/libkr_iphone_generic.so"
else
cp "$KR_GENERIC_KO" "$OUT/libkr_iphone_generic.so"
fi

printf 'Built %s, %s, %s and %s in %s\n' libexploit.so libpayload.so librootd.so libiphone_renegotiate.so "$OUT"
printf 'Built %s in %s\n' libkr_iphone_generic.so "$OUT"
