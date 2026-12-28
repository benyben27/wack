// SPDX-License-Identifier: GPL-2.0-only
/*
 * Optional KR-7127M iPhone renegotiation helper.
 * Runs as root after Generic and the ODEX patch have succeeded.
 * The request and matching rules intentionally cover only the known stock
 * pre-CarPlay state (offered=4, active=2), never arbitrary USB devices.
 */
#include <dirent.h>
#include <fcntl.h>
#include <linux/usbdevice_fs.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

struct Phone {
    std::string port;
    std::shared_ptr<DIR> sys;
    int bus = -1;
    int dev = -1;
    int offered = -1;
    int active = -1;

    int attr(const char* key, int base = 10) const {
        int fd = openat(dirfd(sys.get()), key, O_RDONLY | O_CLOEXEC);
        if (fd < 0) return -1;

        char buf[32] = {};
        int n = read(fd, buf, sizeof(buf) - 1);
        close(fd);

        if (n <= 0) return -1;

        char* end;
        long value = strtol(buf, &end, base);

        return end != buf && (*end == '\n' || *end == 0)
            ? int(value) : -1;
    }
};

static std::vector<Phone> getIphones() {
    const std::string root = "/sys/bus/usb/devices/";
    std::vector<Phone> phones;

    DIR* devices = opendir(root.c_str());
    if (!devices) return phones;

    while (auto* entry = readdir(devices)) {
        std::string port = entry->d_name;

        // Skip root hubs and individual interfaces.
        if (port.find('-') == std::string::npos ||
            port.find(':') != std::string::npos)
            continue;

        DIR* dir = opendir((root + port).c_str());
        if (!dir) continue;

        Phone p{port, std::shared_ptr<DIR>(dir, closedir)};

        if (p.attr("idVendor", 16) != 0x05ac ||
            p.attr("idProduct", 16) != 0x12a8)
            continue;

        p.bus = p.attr("busnum");
        p.dev = p.attr("devnum");
        p.offered = p.attr("bNumConfigurations");
        p.active = p.attr("bConfigurationValue");

        phones.push_back(p);
    }

    closedir(devices);
    return phones;
}

enum class Result {
    Skip,
    Failed,
    SentNoReturn,
    Reattached
};

static Result renegotiate(const std::vector<Phone>& before) {
    // Don't automatically choose between multiple phones.
    if (before.size() != 1 || getIphones().size() != 1)
        return Result::Skip;

    const Phone& p = before.front();

    // Only handle the known stock, pre-CarPlay state.
    if (p.bus < 1 || p.dev < 2 ||
        p.offered != 4 || p.active != 2)
        return Result::Skip;

    char path[64];

    snprintf(path, sizeof(path),
             "/dev/bus/usb/%03d/%03d", p.bus, p.dev);

    int fd = open(path, O_RDWR | O_CLOEXEC);
    if (fd < 0) return Result::Failed;

    // Verify the actual opened USB device and original attachment.
    unsigned char d[18];

    if (read(fd, d, sizeof(d)) != 18 ||
        d[0] != 18 || d[1] != 1 ||
        d[8] != 0xac || d[9] != 0x05 ||
        d[10] != 0xa8 || d[11] != 0x12 ||
        d[17] != 4 ||
        p.attr("busnum") != p.bus ||
        p.attr("devnum") != p.dev ||
        p.attr("bNumConfigurations") != 4 ||
        p.attr("bConfigurationValue") != 2) {
        close(fd);
        return Result::Skip;
    }

    // Same CarPlay mode request used by Open Headunit.
    unsigned char reply = 0;

    usbdevfs_ctrltransfer request = {
        0xc0,       // Vendor request, device to host
        0x52,       // Request CarPlay mode
        0,          // Value
        4,          // Index
        1,          // Response length
        1000,       // Timeout (ms)
        &reply
    };

    int rc = ioctl(fd, USBDEVFS_CONTROL, &request);
    close(fd);

    if (rc != 1)
        return Result::Failed;

    // Wait up to 10 seconds for a fresh USB enumeration.
    for (int i = 0; i < 50; ++i) {
        usleep(200000);

        auto now = getIphones();
        if (now.size() != 1) continue;

        const Phone& n = now.front();

        if (n.port == p.port &&
            n.bus == p.bus &&
            n.dev > 1 &&
            n.dev != p.dev &&
            n.offered == 6 &&
            (n.active == 1 || n.active == 6))
            return Result::Reattached;
    }

    return Result::SentNoReturn;
}

int main() {
    const auto phones = getIphones();
    if (phones.empty()) {
        std::puts("iPhone renegotiation: no phone connected; skipped");
        return 0;
    }

    switch (renegotiate(phones)) {
        case Result::Reattached:
            std::puts("iPhone reconnected after renegotiation");
            break;
        case Result::Skip:
            std::puts("iPhone renegotiation skipped (unsupported state or multiple devices)");
            break;
        case Result::Failed:
            std::puts("iPhone renegotiation failed; reconnect it manually");
            break;
        case Result::SentNoReturn:
            std::puts("Renegotiation sent without a fresh enumeration; reconnect manually");
            break;
    }
    // This optional helper never fails the rest of the activation chain.
    return 0;
}
