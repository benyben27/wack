#!/bin/sh
# Build the native executables and Generic module, or package KR_GENERIC_KO.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")" && pwd)

if [ -n "${ANDROID_NDK_CLANG:-}" ]; then
    CLANG=$ANDROID_NDK_CLANG
elif command -v armv7a-linux-androideabi23-clang >/dev/null 2>&1; then
    CLANG=$(command -v armv7a-linux-androideabi23-clang)
else
    SDK=${ANDROID_NDK_HOME:-${ANDROID_HOME:-${ANDROID_SDK_ROOT:-}}}
    if [ -z "$SDK" ]; then
        echo 'Set ANDROID_NDK_CLANG, ANDROID_NDK_HOME, ANDROID_HOME, or ANDROID_SDK_ROOT.' >&2
        exit 1
    fi
    NDK=$(find "$SDK/ndk" -mindepth 1 -maxdepth 1 -type d | sort -V | tail -1)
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

# Mainline SUNXI Kconfig may omit the vendor SMP selection. Apply the
# build-only compatibility selection needed for the KR-7127M module ABI.
if [ -f "$KERNEL_TREE/arch/arm/mach-sunxi/Kconfig" ]; then
    grep -q 'select HAVE_SMP' "$KERNEL_TREE/arch/arm/mach-sunxi/Kconfig" || \
        sed -i '/select ARCH_REQUIRE_GPIOLIB/a\select HAVE_SMP' "$KERNEL_TREE/arch/arm/mach-sunxi/Kconfig"
fi
make -C "$KERNEL_TREE" ARCH=arm CC="$ROOT/native/cc-arm" HOSTCC="gcc -std=gnu11 -fcommon" LD=ld.lld AR=llvm-ar NM=llvm-nm OBJCOPY=llvm-objcopy OBJDUMP=llvm-objdump olddefconfig
# The KR kernel uses SMP. olddefconfig may default it off, changing the
# module ABI and vermagic. Restore the vendor-required setting.
sed -i 's/^# CONFIG_HAVE_SMP is not set$/CONFIG_HAVE_SMP=y/; s/^# CONFIG_SMP is not set$/CONFIG_SMP=y/' "$KERNEL_TREE/.config"
grep -q '^CONFIG_HAVE_SMP=' "$KERNEL_TREE/.config" || echo 'CONFIG_HAVE_SMP=y' >> "$KERNEL_TREE/.config"
grep -q '^CONFIG_SMP=' "$KERNEL_TREE/.config" || echo 'CONFIG_SMP=y' >> "$KERNEL_TREE/.config"
yes '' | make -C "$KERNEL_TREE" ARCH=arm CC="$ROOT/native/cc-arm" HOSTCC="gcc -std=gnu11 -fcommon" LD=ld.lld AR=llvm-ar NM=llvm-nm OBJCOPY=llvm-objcopy OBJDUMP=llvm-objdump oldconfig
make -C "$KERNEL_TREE" ARCH=arm CC="$ROOT/native/cc-arm" HOSTCC="gcc -std=gnu11 -fcommon" LD=ld.lld AR=llvm-ar NM=llvm-nm OBJCOPY=llvm-objcopy OBJDUMP=llvm-objdump modules_prepare
make -C "$KERNEL_TREE" ARCH=arm CC="$ROOT/native/cc-arm" HOSTCC="gcc -std=gnu11 -fcommon" LD=ld.lld AR=llvm-ar NM=llvm-nm OBJCOPY=llvm-objcopy OBJDUMP=llvm-objdump M="$ROOT/native" modules
cp "$ROOT/native/kr_iphone_generic.ko" "$OUT/libkr_iphone_generic.so"
else
cp "$KR_GENERIC_KO" "$OUT/libkr_iphone_generic.so"
fi

printf 'Built %s, %s and %s in %s\n' libexploit.so libpayload.so librootd.so "$OUT"
printf 'Built %s in %s\n' libkr_iphone_generic.so "$OUT"
