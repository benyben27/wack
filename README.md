# WACK

English · [עברית](README.he.md)

WACK is licensed under the GNU General Public License version 2 only ([GPL-2.0-only](LICENSE)).

WACK lets you use **wired Apple CarPlay through Open Headunit** on the Suzuki KR-7127M, without a dongle or a modified Open Headunit APK. Other apps that support wired CarPlay over USB may work too, but I haven't tested them.

## Tested on

- **2023 Suzuki Ignis** (Israeli market) · KR-7127M · Allwinner T3
- Firmware `V8.2.3_20200527.092726_KED18-0395-GT`
- Android 6.0.1 (API 23) · Linux `3.10.65 #156` · ARMv7
- Open Headunit `4.2.0-beta1` (build 129), with Android Auto and CarPlay both enabled

## Why it needs a patch

1. **Android hides the iPhone.** Linux sees it, but the stock Android USB service filters out Apple devices. WACK changes that check in memory so apps can see the phone.
2. **The kernel picks USB audio.** When the iPhone reconnects in CarPlay mode, the head unit selects configuration 2. The audio driver then blocks Open Headunit from selecting configuration 6. The chooser patch lets this iPhone start on configuration 1 instead, leaving Open Headunit free to select 6.

I didn't want to find out the hard way whether the unit checks firmware integrity. Both USB patches run in RAM, without flashing or rewriting `/system`. A full reboot should clear them; waking from standby won't. That makes recovery easier, not risk-free. The unit froze during development. Test only while parked, and don't assume other firmware versions are compatible.

## A couple of things to know

- **Generic USB handler:** enabled by default. It loads `kr_iphone_generic.ko apply=1`, verifies `/proc/modules`, and prints `/sys/module/kr_iphone_generic/parameters/stats`. The Advanced **NCM backport** option is also enabled by default; disabling it loads with `apply=1 ncm=0`.
- **Latched** means an attempt was recorded, not that a crash was detected. The guard stays latched after success and requires manual re-arming.
- **Debugging:** Wi-Fi ADB and `rootd` are not needed for CarPlay. Wi-Fi ADB defaults off but requests root access, and its network setting can survive a reboot. `rootd` allows commands to run as root and defaults **off**. Existing saved preferences are preserved. Leave both off for normal use.
