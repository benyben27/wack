// SPDX-License-Identifier: GPL-2.0-only
/*
 * kr_iphone_generic - Apple USB compatibility for Suzuki KR-7127M
 *
 * Restores generic Linux USB handling for supported Apple devices
 * and provides an optional CDC-NCM compatibility workaround.
 *
 * Related upstream Linux kernel fixes:
 *   4d06dd537f95683aba3651098ae288b7cbff8274
 *   82365cf607366c401a29bd19a4b0fb30783b1691
 *
 * Targets: Linux 3.10.65 #97 and #156 (ARMv7), exact builds only.
 * Temporary, manual use; disconnect the phone before loading or unloading.
 */
#include <linux/module.h>
#include <linux/usb.h>
#include <linux/hid.h>
#include <linux/input.h>
#include <linux/kprobes.h>
#include <linux/kallsyms.h>
#include <linux/utsname.h>
#include <linux/uaccess.h>

#define APPLE 0x05acU
#define PHONE 0x12a8U
#define PACKED ((APPLE << 16) | PHONE)
static bool apply;
module_param(apply, bool, 0444);
MODULE_PARM_DESC(apply, "Required opt-in at load time (apply=1)");
/* Load time only. This controls our exclusion, not the kernel's NCM driver. */
static unsigned int ncm = 1;
module_param(ncm, uint, 0444);
MODULE_PARM_DESC(ncm, "1: exclude matching kernel CDC-NCM binds (default); 0: leave NCM untouched");
static atomic_t live = ATOMIC_INIT(0);
static atomic_t four = ATOMIC_INIT(0), six = ATOMIC_INIT(0);
static atomic_t audio = ATOMIC_INIT(0), card = ATOMIC_INIT(0), raw = ATOMIC_INIT(0);

static atomic_t ncm3 = ATOMIC_INIT(0), ncm5 = ATOMIC_INIT(0);
static const struct usb_device_id *ncm_ids;
static int reject_set(const char *unused, const struct kernel_param *kp)
{
    return -EPERM;
}
static int stats_get(char *buf, const struct kernel_param *kp)
{
    return scnprintf(buf, 192, "active=%d four=%d six=%d audio=%d card=%d hid=%d ncm3=%d ncm5=%d ncm=%u\n",
        atomic_read(&live), atomic_read(&four), atomic_read(&six), atomic_read(&audio),
        atomic_read(&card), atomic_read(&raw), atomic_read(&ncm3), atomic_read(&ncm5), ncm);
}
static const struct kernel_param_ops stats_ops = { .set=reject_set, .get=stats_get };
module_param_cb(stats, &stats_ops, NULL, 0444);

static inline bool phone(const struct usb_device_descriptor *d)
{
    return d->bLength == USB_DT_DEVICE_SIZE && d->bDescriptorType == USB_DT_DEVICE &&
           le16_to_cpu(d->idVendor) == APPLE && le16_to_cpu(d->idProduct) == PHONE &&
           (d->bNumConfigurations == 4 || d->bNumConfigurations == 6);
}
/* The original CMP executes after each handler. Only a dead comparison
 * operand changes. No PC, LR, flags or peripheral state are written. */
static int choose(struct kprobe *kp, struct pt_regs *r)
{
    const struct usb_device *u;
    if (!atomic_read(&live) || r->ARM_r0 != APPLE || r->ARM_r7 != APPLE ||
        (r->ARM_r6 != 4 && r->ARM_r6 != 6)) return 0;
    u = (const struct usb_device *)r->ARM_r5;
    if (!u || !phone(&u->descriptor) || u->descriptor.bNumConfigurations != r->ARM_r6) return 0;
    r->ARM_r7 = 0;
    atomic_inc(r->ARM_r6 == 4 ? &four : &six);
    return 0;
}
static int endpoint(struct kprobe *kp, struct pt_regs *r)
{
    const struct usb_device *u;
    const struct usb_interface_descriptor *intf;
    if (!atomic_read(&live) || r->ARM_r3 != APPLE || r->ARM_lr != APPLE ||
        !r->ARM_r4 || !r->ARM_r9) return 0;
    /* Both builds: r4 = &udev->dev; r9 = parsed interface, desc first.
     * Only audio would hit the rewrite; the ordinary path replaces r3. */
    intf = (const struct usb_interface_descriptor *)r->ARM_r9;
    if (intf->bInterfaceClass != USB_CLASS_AUDIO) return 0;
    u = to_usb_device((struct device *)r->ARM_r4);
    if (!phone(&u->descriptor)) return 0;
    r->ARM_r3 = 0;
    atomic_inc(&audio);
    return 0;
}
static int sound(struct kprobe *kp, struct pt_regs *r)
{
    /* r7 already holds the packed actual VID/PID. r3 is reloaded at the
     * ordinary path's first instruction. Do not write the ALSA arrays. */
    if (atomic_read(&live) && r->ARM_r2 == APPLE && r->ARM_r3 == APPLE &&
        r->ARM_r7 == PACKED) {
        r->ARM_r3 = 0;
        atomic_inc(&card);
    }
    return 0;
}
static int raw_name(struct kprobe *kp, struct pt_regs *r)
{
    const struct hid_device *h;
    if (!atomic_read(&live) || r->ARM_r2 != APPLE || r->ARM_r3 != APPLE) return 0;
    h = (const struct hid_device *)r->ARM_r6;
    if (!h || h->bus != BUS_USB || h->vendor != APPLE || h->product != PHONE) return 0;
    r->ARM_r3 = 0; /* overwritten by the ordinary numbered-name path */
    atomic_inc(&raw);
    return 0;
}
/* ncm=1 only. Restrict the additional rule to cdc_ncm's static ID lookup
 * for known configuration-6 layouts. USBFS, Ethernet on other products,
 * and configuration 5 are unchanged. No requests or driver handoff here.
 * Counters are suppressed matching opportunities, not successful claims. */
static bool ncm_control(const struct usb_host_interface *ctl, unsigned int n)
{
    const struct usb_interface_descriptor *d;
    const struct usb_endpoint_descriptor *ep;
    if (!ctl) return false;
    d = &ctl->desc;
    if (d->bInterfaceNumber != n || d->bAlternateSetting ||
        d->bInterfaceClass != USB_CLASS_COMM || d->bInterfaceSubClass != 0x0d ||
        d->bInterfaceProtocol) return false;
    if (n == 5) return d->bNumEndpoints == 0;
    if (n != 3 || d->bNumEndpoints != 1 || !ctl->endpoint) return false;
    ep = &ctl->endpoint[0].desc;
    return ep->bEndpointAddress == 0x87 && usb_endpoint_is_int_in(ep);
}
static bool data_pair(struct usb_host_config *cfg, unsigned int n)
{
    const struct usb_host_interface *data = usb_find_alt_setting(cfg, n, 1);
    return data && data->desc.bInterfaceClass == USB_CLASS_CDC_DATA &&
           !data->desc.bInterfaceSubClass && data->desc.bInterfaceProtocol == 1 &&
           data->desc.bNumEndpoints == 2 && data->endpoint;
}
static unsigned int ncm_target(struct usb_interface *intf)
{
    const struct usb_host_interface *ctl, *mux;
    const struct usb_device *u;
    struct usb_host_config *cfg;
    unsigned int n;
    if (!intf || !intf->dev.parent || !intf->cur_altsetting) return 0;
    ctl = intf->cur_altsetting;
    n = ctl->desc.bInterfaceNumber;
    if (!ncm_control(ctl, n)) return 0;
    u = interface_to_usbdev(intf);
    if (!phone(&u->descriptor) || u->descriptor.bNumConfigurations != 6) return 0;
    cfg = u->actconfig;
    if (!cfg || cfg->desc.bConfigurationValue != 6 ||
        (cfg->desc.bNumInterfaces != 5 && cfg->desc.bNumInterfaces != 7)) return 0;
    mux = usb_find_alt_setting(cfg, 1, 0);
    if (!mux || mux->desc.bInterfaceClass != USB_CLASS_VENDOR_SPEC ||
        mux->desc.bInterfaceSubClass != 0xfe || mux->desc.bInterfaceProtocol != 2 ||
        !data_pair(cfg, 4)) return 0;
    if (n == 5 && (cfg->desc.bNumInterfaces != 7 ||
        !ncm_control(usb_find_alt_setting(cfg, 3, 0), 3) || !data_pair(cfg, 6))) return 0;
    return n;
}
static int match_ncm(struct kprobe *kp, struct pt_regs *r)
{
    unsigned int n;
    if (!atomic_read(&live) || (const struct usb_device_id *)r->ARM_r1 != ncm_ids) return 0;
    n = ncm_target((struct usb_interface *)r->ARM_r0);
    if (n) {
        /* The kernel's usb_match_id(intf, NULL) means an empty ID list. */
        r->ARM_r1 = 0;
        atomic_inc(n == 3 ? &ncm3 : &ncm5);
    }
    return 0;
}
static struct kprobe ncm_probe = { .symbol_name="usb_match_id", .pre_handler=match_ncm };
/* Both builds use the same registers and relative probe positions. Absolute
 * positions and complete instruction windows are checked per linked image.
 * Never search for a similar instruction sequence or mix profiles. */
enum site_index { CHOICE, ENDPOINT, SOUND, HID_NAME, SITE_COUNT };
struct site_image {
    unsigned long start;
    u32 expected[8]; /* Four instructions before CMP, CMP and three after. */
};
struct kernel_profile {
    const char *version;
    u8 build_id[20];
    struct site_image site[SITE_COUNT];
    unsigned long match, driver, table;
};
static const struct kernel_profile profiles[] __initconst = {
    {
        .version = "#97 SMP PREEMPT Fri Apr 20 20:17:59 CST 2018",
        .build_id = {0xe0,0x4e,0x97,0xf7,0x44,0x76,0xb8,0x8e,0x3d,0x90,
                     0x09,0xe9,0x0b,0x27,0x33,0xab,0xbf,0xaf,0xbf,0xd0},
        .site = {
            [CHOICE] = {0xc03a9f9c, {0xe3500001,0x0a000030,0xe19500b9,0xe30075ac,
                                     0xe1500007,0x0a000050,0xe5d521e4,0xe35200ff}},
            [ENDPOINT] = {0xc03a3618, {0xe3a03d06,0xe19430b3,0xe300e5ac,0xe5d75002,
                                       0xe153000e,0xe3c55080,0x1a00000e,0xea000005}},
            [SOUND] = {0xc050b124, {0xe1837807,0xe3a03d06,0xe19820b3,0xe30035ac,
                                    0xe1520003,0x1a00001e,0xe59f33b4,0xe3a01004}},
            [HID_NAME] = {0xc04a71a0, {0xeb07ddcc,0xe5962024,0xe30035ac,0xe2861d32,
                                       0xe1520003,0xe5972104,0x1a000006,0xe59f30dc}},
        },
        .match = 0xc03a29e0, .driver = 0xc0b0eea8, .table = 0xc0722850,
    },
    {
        .version = "#156 SMP PREEMPT Wed Apr 10 16:41:29 CST 2019",
        .build_id = {0x3f,0x65,0xce,0x8c,0xd1,0x99,0x1d,0x2b,0xd0,0x72,
                     0xc6,0x56,0x4a,0xe3,0xbf,0x31,0xf6,0x96,0x73,0xd7},
        .site = {
            [CHOICE] = {0xc03aaa38, {0xe3500001,0x0a000031,0xe19500b9,0xe30075ac,
                                     0xe1500007,0x0a000052,0xe5d521e4,0xe35200ff}},
            [ENDPOINT] = {0xc03a40b4, {0xe3a03d06,0xe19430b3,0xe300e5ac,0xe5d75002,
                                       0xe153000e,0xe3c55080,0x1a00000e,0xea000005}},
            [SOUND] = {0xc050c930, {0xe1837807,0xe3a03d06,0xe19820b3,0xe30035ac,
                                    0xe1520003,0x1a00001e,0xe59f33b4,0xe3a01004}},
            [HID_NAME] = {0xc04a89ac, {0xeb07ddc9,0xe5962024,0xe30035ac,0xe2861d32,
                                       0xe1520003,0xe5972104,0x1a000006,0xe59f30dc}},
        },
        .match = 0xc03a347c, .driver = 0xc0b12f08, .table = 0xc0723a54,
    },
};

static const struct kernel_profile * __init select_profile(void)
{
    unsigned long start, end;
    unsigned int i;
    struct {
        u32 namesz, descsz, type;
        char name[4];
        u8 id[20];
    } note;

    if (strcmp(init_utsname()->release, "3.10.65")) return NULL;
    /* These images each have a single GNU NT_GNU_BUILD_ID note. */
    start = kallsyms_lookup_name("__start_notes");
    end = kallsyms_lookup_name("__stop_notes");
    if (!start || end <= start || end - start != sizeof(note) ||
        probe_kernel_read(&note, (const void *)start, sizeof(note)) ||
        note.namesz != 4 || note.descsz != sizeof(note.id) || note.type != 3 ||
        memcmp(note.name, "GNU", 4)) return NULL;
    for (i = 0; i < ARRAY_SIZE(profiles); ++i)
        if (!strcmp(init_utsname()->version, profiles[i].version) &&
            !memcmp(note.id, profiles[i].build_id, sizeof(note.id))) return &profiles[i];
    return NULL;
}

static int __init verify_ncm(const struct kernel_profile *profile)
{
    unsigned long pc = kallsyms_lookup_name("usb_match_id");
    unsigned long driver = kallsyms_lookup_name("cdc_ncm_driver");
    unsigned long table = kallsyms_lookup_name("cdc_devs");
    u32 words[9];
    BUILD_BUG_ON(offsetof(struct usb_interface, cur_altsetting) != 4);
    BUILD_BUG_ON(offsetof(struct usb_interface, dev.parent) != 32);
    BUILD_BUG_ON(offsetof(struct usb_device, actconfig) != 0x1fc);
    BUILD_BUG_ON(offsetof(struct usb_host_interface, endpoint) != 20);
    BUILD_BUG_ON(offsetof(struct usb_driver, id_table) != 36);
    /* The two dynamic ftrace slots (3,4) need not equal the disk image. */
    if (pc != profile->match || driver != profile->driver || table != profile->table ||
        probe_kernel_read(&ncm_ids, &((struct usb_driver *)driver)->id_table, sizeof(ncm_ids)) ||
        (unsigned long)ncm_ids != table || probe_kernel_read(words, (const void *)pc, sizeof(words)) ||
        words[0] != 0xe1a0c00d || words[1] != 0xe92dd830 || words[2] != 0xe24cb004 ||
        words[5] != 0xe2514000 || words[6] != 0xe1a05000 ||
        words[7] != 0x1a000006 || words[8] != 0xea000015) return -ENODEV;
    return 0;
}
static struct kprobe sites[SITE_COUNT] = {
    [CHOICE]   = { .symbol_name="usb_choose_configuration", .offset=0xe0, .pre_handler=choose },
    [ENDPOINT] = { .symbol_name="usb_get_configuration", .offset=0x890, .pre_handler=endpoint },
    [SOUND]    = { .symbol_name="usb_audio_probe", .offset=0x108, .pre_handler=sound },
    [HID_NAME] = { .symbol_name="hidraw_connect", .offset=0x8c, .pre_handler=raw_name },
};
static struct kprobe *probes[ARRAY_SIZE(sites)+1];
static int probe_count;
static int __init generic_init(void)
{
    const struct kernel_profile *profile;
    int rc, i;
    BUILD_BUG_ON(sizeof(struct module)!=368 || sizeof(struct kprobe)!=76);
    BUILD_BUG_ON(offsetof(struct module, init)!=188 || offsetof(struct module, exit)!=360);
    BUILD_BUG_ON(offsetof(struct usb_device, dev)!=0x68);
    BUILD_BUG_ON(offsetof(struct usb_device, descriptor.idVendor)!=0x1e8);
    BUILD_BUG_ON(offsetof(struct usb_device, descriptor.idProduct)!=0x1ea);
    BUILD_BUG_ON(offsetof(struct usb_host_interface, desc)!=0);
    BUILD_BUG_ON(offsetof(struct hid_device, bus)!=0x20 || offsetof(struct hid_device, vendor)!=0x24 || offsetof(struct hid_device, product)!=0x28);
    if (!apply || ncm > 1) return -EINVAL;
    profile = select_profile();
    if (!profile) { pr_err("kr_iphone_generic: unsupported kernel build\n"); return -ENODEV; }
    mutex_lock(&module_mutex);
    rc = (find_module("kr_iphone_chooser") || find_module("kr_early_choice") ||
          find_module("kr_ncm_guard")) ? -EBUSY : 0;
    mutex_unlock(&module_mutex);
    if (rc) { pr_err("kr_iphone_generic: conflicting module\n"); return rc; }
    for (i=0; i<ARRAY_SIZE(sites); ++i) {
        const struct site_image *s = &profile->site[i];
        u32 actual[8];
        if (!s->start || kallsyms_lookup_name(sites[i].symbol_name)!=s->start ||
            probe_kernel_read(actual,(const void *)(s->start+sites[i].offset-16),sizeof(actual)) ||
            memcmp(actual,s->expected,sizeof(actual))) {
            pr_err("kr_iphone_generic: incompatible site %d\n",i);
            return -ENODEV;
        }
        probes[i]=&sites[i];
    }
    probe_count = ARRAY_SIZE(sites);
    if (ncm) {
        rc = verify_ncm(profile);
        if (rc) { pr_err("kr_iphone_generic: incompatible NCM lookup\n"); return rc; }
        probes[probe_count++] = &ncm_probe;
    }
    rc=register_kprobes(probes, probe_count);
    if (rc) return rc;
    atomic_set(&live,1);
    pr_info("kr_iphone_generic: active v2.2 05ac:12a8 generic ncm=%u kernel=%s\n", ncm, profile->version);
    return 0;
}
static void __exit generic_exit(void)
{
    atomic_set(&live,0);
    unregister_kprobes(probes, probe_count);
    pr_info("kr_iphone_generic: removed four=%d six=%d audio=%d card=%d hid=%d ncm3=%d ncm5=%d\n",
        atomic_read(&four),atomic_read(&six),atomic_read(&audio),atomic_read(&card),atomic_read(&raw),
        atomic_read(&ncm3),atomic_read(&ncm5));
}
module_init(generic_init);
module_exit(generic_exit);
MODULE_LICENSE("GPL");
MODULE_VERSION("2.2");
MODULE_DESCRIPTION("Experimental T3 #97/#156 USB 05ac:12a8 generic handling and optional NCM exclusion");
