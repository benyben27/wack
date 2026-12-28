# Building suZUCKIT

The APK contains native ARMv7 artifacts built from the sources in `native/`:

- `libexploit.so` from `native/dcdbgd.c`
- `libpayload.so` from `native/usb-apple-ram-patch.c`
- `librootd.so` from `native/rootd.c`
- `libiphone_renegotiate.so` from `native/iphone-renegotiate.cpp`
- `libkr_iphone_generic.so` from `native/kr_iphone_generic.c`

`build-native.sh` refreshes these files in `app/src/main/jniLibs/armeabi-v7a/`
before the Android build packages them.

## 1. Select an Android NDK compiler

Choose **one** of these environment options:

```sh
# Option A: point directly at Clang
export ANDROID_NDK_CLANG=/path/to/android-ndk/toolchains/llvm/prebuilt/linux-x86_64/bin/armv7a-linux-androideabi23-clang

# Option B: point at the SDK/NDK installation instead
export ANDROID_HOME=/path/to/android-sdk
# ANDROID_SDK_ROOT works too, or set ANDROID_NDK_HOME directly.
```

If `armv7a-linux-androideabi23-clang` is already on `PATH`, no variable is
needed. Otherwise the script finds the newest NDK under `$ANDROID_HOME/ndk`.

The app checks each packaged module's ELF header and exact `SMP preempt`
`vermagic` before loading it. It does not use a hash from an earlier build,
since rebuilding a module can change its bytes.

## 2. Select the kernel source tree for the modules

The original Suzuki kernel image and proprietary Suzuki kernel source are
**not** compilation requirements. Generic 2.2 was build-tested with the
public Linux 3.10.65 source, prepared for the relevant ARMv7, SMP, PREEMPT,
and module configuration:

<https://cdn.kernel.org/pub/linux/kernel/v3.x/linux-3.10.65.tar.xz>

The public source is only a compilation environment. It is not a replacement
kernel for the head unit. At runtime, the module selects an exact profile for
Suzuki #156 or BT4 #97 using the kernel version and GNU build ID, then verifies
function addresses, ARM instructions, and structure layouts.

Set the prepared kernel tree with one of these variables:

```sh
export KR_KERNEL_SRC=/path/to/kernel-source
# KERNEL_SRC is accepted as an alias.
```

The tree must contain the matching configuration and module support for the
supported ARMv7 3.10.65 ABI. It must not be configured for an unrelated
Android image. `native/armv7.config` is the tested reference configuration,
not a replacement kernel configuration for the car. On a fresh tree without
`.config`, `build-native.sh` runs `make prepare` once and then
`modules_prepare`. Existing configuration files are preserved.

## 3. Build native components and the APK

```sh
./build-native.sh
gradle assembleDebug
```

To use a supplied prebuilt generic module instead of compiling it, set
`KR_GENERIC_KO` to its path before running the script:

```sh
export KR_GENERIC_KO=/path/to/kr_iphone_generic.ko
./build-native.sh
```

The module must have the exact `SMP preempt` vermagic. The app checks that
ABI rather than a stale binary checksum.

The resulting APK is at `app/build/outputs/apk/debug/app-debug.apk`.
`app/build.gradle` and `build-native.sh` contain no machine-specific SDK paths.

## Runtime note: experimental generic module 2.2 only

The original chooser module and its toggle are removed. The **Load generic
iPhone USB handler** preference is **on by default**. When enabled, the app
checks `/proc/modules` and prints
`/sys/module/kr_iphone_generic/parameters/stats`. This toggle also controls
the Android ODEX patch. When Generic is disabled, both the module and ODEX
patch are skipped; rootd and ADB remain independent.

The Advanced **NCM backport** preference is **on by default** and loads with
`apply=1`. Turning it off loads with `apply=1 ncm=0`, leaving stock CDC-NCM
binding untouched. If an existing module has a different mode, the app unloads
and reloads it; do this only with the phone unplugged. `ncm3` and `ncm5` count
suppressed driver matches, not successful projection.
