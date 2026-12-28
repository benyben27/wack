# WACK

WACK lets Android apps on the Suzuki SHERMANN KR-7127M detect and communicate with Apple devices over USB.

This is the Android head unit supplied by Shayke's Accessories with WAC in Israeli-market Suzuki vehicles.

I wrote it to get wired Apple CarPlay working on my 2023 Suzuki Ignis with the stock Open Headunit APK and no dongle. Other apps may work too. I've only tested Open Headunit.

WACK is an independent, unofficial project. It is not affiliated with, endorsed by, or supported by Suzuki, Shayke's Accessories, SHERMANN, WAC, Apple, or Open Headunit.

![Wired CarPlay working on the KR-7127M](docs/images/carplay-working.jpg)

> [!WARNING]
> **Install and test WACK only while parked.** The head unit can freeze completely and stay frozen until you power-cycle it. If this happens while driving, park safely before cycling power. Standby won't clear the freeze.

## Firmware compatibility

So far, I’ve found three firmware versions that may work with WACK:

| Firmware version (`ro.tw.version`) | Firmware date | Kernel version | Tested |
| --- | --- | --- | --- |
| `V8.2.3_20180612.133313_KED3-0395-i145` | June 12, 2018 — 13:33:13 | `3.10.65 #97 SMP PREEMPT Fri Apr 20 20:17:59 CST 2018` | Emulator only |
| **`V8.2.3_20200527.092726_KED18-0395-GT`** | **May 27, 2020 — 09:27:26** | **`3.10.65 #156 SMP PREEMPT Wed Apr 10 16:41:29 CST 2019`** | **On my car** |
| `V8.2.3_20201221.174412_KED18-0395-GT` | December 21, 2020 — 17:44:12 | `3.10.65 #156 SMP PREEMPT Wed Apr 10 16:41:29 CST 2019` | Emulator only |

**May 2020 is the only version I’ve tested in my car**, using a 2023 Suzuki
Ignis (Israeli market), a KR-7127M (Allwinner T3, ARMv7), Android 6.0.1, and
Open Headunit `4.2.0-beta1` (build 129) with Android Auto and CarPlay enabled.
WACK was developed against that version.

All three versions have been tested in an emulator. From experience, **an
emulator test doesn’t guarantee that something will work on the actual head
unit**. Use WACK at your own risk, and only while parked.

December 2020 uses the **exact same kernel and ramdisk** as May 2020, so I
strongly expect WACK to work with it. I just haven’t tested it in the car
myself.

KED3 from 2018 is a different case. Its `#97` kernel required separate
compatibility changes, and the firmware string suggests it may belong to a
different head unit altogether. Generic 2.2 includes support for it, but I
don’t know whether it will work in practice.

I also found a reference to `V8.2.3_20180726.140450_KED18-0395-i145` in
the 2019 Jimny installation documents. That suggests i145 may identify the
head unit used there, but I only have the version string—not its firmware or
kernel—so I can’t claim that WACK supports it.

The `R16BT 4 NEW GUI` files are a QuadCore-R16 / astar-y3 device
(`TW/astar_y3/astar-y3:4.4.2/KVT49L/20160129:eng/test-keys`) with the same
Apple-specific HID/audio behavior. Its kernel is
`3.4.39 #143 SMP PREEMPT Wed Mar 1 15:47:06 CST 2017`, showing this behavior
existed at least as far back as 2017. Android 4.4.2 is below Open Headunit’s
minimum, so I didn’t pursue it—it is **not supported**.


## Why I made WACK systemless

I didn't want to find out the hard way whether the head unit checks firmware integrity, so WACK applies its patches in RAM without flashing the firmware or rewriting `/system`.

The patches survive standby. A full reboot clears them. Enable **Apply after boot** to have WACK reapply them automatically.

## Why it does what it does

The head unit's firmware treats Apple devices differently in both Android and Linux, presumably for the built-in iPod integration.

### Android USB service

When an Apple device is plugged in, Linux detects it, but Android's USB service (`services.odex`) filters out Apple's vendor ID (`0x05AC`) before apps can see the device.

WACK replaces `0x05AC` in that check with `0x73D8`, the vendor ID of Progeny Dental Equipment Specialists.

If you do want to pair your Suzuki with their dental equipment, change the replacement vendor ID and build WACK yourself.

### Generic iPhone USB handler

When an iPhone reconnects in CarPlay mode, the stock kernel preferentially selects USB configuration 2. The audio driver claims an interface, blocking Open Headunit from switching to configuration 6.

With the generic handler enabled, Linux uses its standard USB configuration selection logic. On the tested iPhone, Linux selects configuration 1, leaving Open Headunit free to switch to configuration 6.

The Generic toggle controls both this module and the Android ODEX patch. When
Generic is disabled, both are skipped; rootd and ADB remain independent.

The kernel module (`kr_iphone_generic.ko`) bypasses Apple-specific checks in four kernel functions, restoring their standard Linux behavior.

| Function | What changes with WACK |
| --- | --- |
| `usb_choose_configuration()` | Drops the preference for the legacy iPod audio configuration. |
| `usb_get_configuration()` | Preserves the audio endpoint attributes reported by the iPhone. |
| `usb_audio_probe()` | Restores standard ALSA sound card allocation instead of preferentially assigning card 4. |
| `hidraw_connect()` | Uses numbered HID device names to avoid conflicts over `/dev/hidraw_ipod` on reconnect. |

The Android framework patch applies to all Apple USB devices. The kernel module targets only devices with vendor ID `0x05AC` and product ID `0x12A8`. Other Apple devices retain their original kernel behavior.

### CDC-NCM workaround

During development, the head unit would sometimes freeze completely when I connected an iPhone. I traced the problem to a bug in the kernel's CDC-NCM driver and reproduced it in an emulator running the head unit's original kernel.

If the driver fails to bind, it can leave work queued for a network device that no longer exists, potentially causing a kernel panic.

The bug was [fixed upstream in 2016](https://github.com/torvalds/linux/commit/4d06dd537f95683aba3651098ae288b7cbff8274), and the fix was [backported to Linux 3.10.103](https://github.com/gregkh/linux/commit/82365cf607366c401a29bd19a4b0fb30783b1691). Unfortunately, this head unit runs Linux 3.10.65.

I used the upstream fix and its backport as references only. WACK doesn't apply either patch.

Since Open Headunit handles NCM networking in userspace, WACK prevents the kernel's CDC-NCM driver from binding to the iPhone's CarPlay network interfaces, avoiding the affected code path entirely.

You can disable this workaround in **Advanced settings**.

## Root access and debugging

WACK uses Dirty COW (CVE-2016-5195) to obtain a temporary root shell, patch the Android USB service in memory and load the kernel module. It aborts if either of the two signatures it checks in `debuggerd` differs from the expected value.

### ADB over Wi-Fi

The ADB shell runs as the unprivileged `shell` user.

**Select pubkey** remembers a public-key document and authorizes it on the next
apply. WACK appends it to `/data/misc/adb/adb_keys` only if the same key is not
already present. Existing keys are preserved, and no key is written until ADB
is enabled and the exploit runs.

### rootd

I made `rootd` for testing and left it in for anyone who wants to dick around, debug, or even turn this into a proper root solution with a proper `su`.

> [!WARNING]
> `rootd` has no authentication. **Any local process that can connect to its Unix socket can run commands as root.** Leave it off unless you need it.

Or don't. I'm not your mom.

## Building from source

You need a JDK, Gradle, an Android SDK, and an Android NDK with the
`armv7a-linux-androideabi23-clang` compiler. Set `ANDROID_HOME` (or
`ANDROID_SDK_ROOT`) to your SDK directory. Alternatively, set
`ANDROID_NDK_CLANG` directly to that compiler's full path.

You do **not** need the original Suzuki kernel image or Suzuki's proprietary
kernel source to compile the module. Generic 2.2 was build-tested using the
public Linux 3.10.65 source, configured for the relevant ARMv7, SMP, PREEMPT,
and module ABI. Runtime profiles cover both the original Suzuki #156 kernel
and the BT4 #97 kernel, each identified by its exact version, GNU build ID,
and probe-site instructions.

Public reference source:
<https://cdn.kernel.org/pub/linux/kernel/v3.x/linux-3.10.65.tar.xz>

The native build compiles the exploit, USB-service payload, and `rootd` from
`native/`. It also builds the Generic iPhone kernel module when given a
prepared kernel tree matching the supported ARMv7 Linux 3.10.65 builds:

```sh
export ANDROID_HOME=/path/to/android-sdk
export KR_KERNEL_SRC=/path/to/matching-kernel-source
./build-native.sh
gradle clean assembleDebug
```

`KERNEL_SRC` is accepted as an alias for `KR_KERNEL_SRC`. Do not use a kernel
tree from another device or kernel version: the module must have the exact
`3.10.65 SMP preempt mod_unload ARMv7 p2v8` vermagic.

To package an already-built Generic 2.2 module instead, set `KR_GENERIC_KO`.
In that mode no kernel source tree is required:

```sh
export ANDROID_HOME=/path/to/android-sdk
export KR_GENERIC_KO=/path/to/kr_iphone_generic.ko
./build-native.sh
gradle clean assembleDebug
```

For a release build:

```sh
gradle clean assembleRelease
```

The unsigned APK is written to
`app/build/outputs/apk/release/app-release-unsigned.apk`. Sign it with your own
key before installation, for example:

```sh
$ANDROID_HOME/build-tools/VERSION/apksigner sign \
  --ks /path/to/your-release-key.keystore \
  --out app/build/outputs/apk/release/wack-release.apk \
  app/build/outputs/apk/release/app-release-unsigned.apk
```

Replace `VERSION` with your installed Android build-tools version. Compiled
native artifacts, APKs, kernel build products, and local SDK settings are
ignored by Git. See [BUILDING.md](BUILDING.md) for additional build details.

### GitHub Actions

The workflow in `.github/workflows/build.yml` performs the same public-kernel
and release build on GitHub and uploads the APKs as artifacts. It runs only
when started manually from the **Actions** tab. Signed builds use this
repository secret:

- `WACK_RELEASE_KEYSTORE_BASE64`: base64-encoded PKCS12 keystore with an
  empty keystore and private-key password

No separate password secrets are required. The keystore is decoded only into
the runner’s temporary directory and is not committed. You can also run the
workflow manually from the **Actions** tab.

## License

WACK is licensed under the GNU General Public License version 2 only ([GPL-2.0-only](LICENSE)).

## Notes

1. **Latched** means WACK recorded a patch attempt. It doesn't indicate a crash. A clean rooted run clears the latch automatically after two minutes without a crash, reboot, or interruption. The runner now exits explicitly after the command chain, which should hopefully fix boot activation unlatching. If the head unit freezes repeatedly, power it off within those two minutes so the latch remains set.
2. **Force iPhone renegotiation** is optional and runs as root after both USB patches. If more than one device is plugged in, renegotiation is skipped. The first phone you reconnect manually should, in theory, still get CarPlay. It's both lazy and elegant.
3. Open Headunit requires MFi keys for native CarPlay. You'll need to configure them separately. WACK doesn't include or provide them.
