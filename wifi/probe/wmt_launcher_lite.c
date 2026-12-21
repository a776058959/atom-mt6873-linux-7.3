// SPDX-License-Identifier: GPL-2.0
// Minimal wmt_launcher-compatible request responder for the isolated Stage15
// initramfs probe. Logic follows the public LineageOS wmt_loader launcher.cpp
// (Apache-2.0) and the patch header format used by MT6873/MT6635 vendor files.
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define FW_DIR "/lib/firmware"
#define WMT_IOC_MAGIC 0xa0
#define WMT_IOCTL_GET_CHIP_INFO _IOR(WMT_IOC_MAGIC, 12, int)
#define WMT_IOCTL_SET_PATCH_NUM _IOW(WMT_IOC_MAGIC, 14, int)
#define WMT_IOCTL_SET_PATCH_INFO _IOW(WMT_IOC_MAGIC, 15, char *)
#define WMT_IOCTL_SET_ROM_PATCH_INFO _IOW(WMT_IOC_MAGIC, 31, char *)
#define WMT_IOCTL_WMT_COREDUMP_CTRL _IOW(WMT_IOC_MAGIC, 24, int)

struct wmt_patch_info {
    uint32_t dowloadSeq;
    uint8_t addRess[4];
    uint8_t patchName[256];
};

struct wmt_rom_patch_info {
    uint32_t type;
    uint8_t addRess[4];
    uint8_t patchName[256];
};

static int kmsg_fd = -1;

static void klog(const char *fmt, ...)
{
    char buf[512];
    int n;
    va_list ap;

    va_start(ap, fmt);
    n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n < 0)
        return;
    if (n >= (int)sizeof(buf))
        n = sizeof(buf) - 1;
    if (kmsg_fd >= 0)
        (void)!write(kmsg_fd, buf, n);
}

static int pread_exact(int fd, off_t off, void *buf, size_t len)
{
    unsigned char *p = buf;
    size_t done = 0;

    while (done < len) {
        ssize_t n = pread(fd, p + done, len - done, off + done);
        if (n <= 0)
            return -1;
        done += n;
    }
    return 0;
}

static int read_patch_version(int fd, unsigned int *ver)
{
    uint8_t b[2];

    if (pread_exact(fd, 22, b, 2))
        return -1;
    *ver = ((unsigned)b[0] << 8) | b[1];
    return 0;
}

static void fill_patch(struct wmt_patch_info *p, const uint8_t raw[4], const char *name)
{
    memcpy(p->addRess, raw, 4);
    p->addRess[0] = 0;
    snprintf((char *)p->patchName, sizeof(p->patchName), "%s", name);
}

static void fill_rom_patch(struct wmt_rom_patch_info *p, uint32_t type,
                           const uint8_t raw[4], const char *name)
{
    p->type = type;
    memcpy(p->addRess, raw, 4);
    p->addRess[0] = 0;
    snprintf((char *)p->patchName, sizeof(p->patchName), "%s", name);
}

static int name_matches(const char *name, const char *prefix, const char *needle)
{
    return !strncmp(name, prefix, strlen(prefix)) && strstr(name, needle) != NULL;
}

// srh_patch: downloadable patches listed by the SOC2_0 patch headers.
static int handle_srh_patch(int fd, int fw_version)
{
    DIR *dir;
    struct dirent *de;
    int found = 0, sent = 0, ret = -3;
    int first = 1, seqs_announced = 0;

    dir = opendir(FW_DIR);
    if (!dir) {
        klog("stage15-launcher: opendir %s failed errno=%d\n", FW_DIR, errno);
        return -3;
    }
    while ((de = readdir(dir)) != NULL) {
        const char *name = de->d_name;
        unsigned int ver = 0;
        uint8_t info[4];
        struct wmt_patch_info p;
        char path[384];
        int pfd, seq, num, rc;

        if (!name_matches(name, "soc2_0_patch", ".bin"))
            continue;
        found++;
        snprintf(path, sizeof(path), "%s/%s", FW_DIR, name);
        pfd = open(path, O_RDONLY | O_CLOEXEC);
        if (pfd < 0) {
            klog("stage15-launcher: open %s failed errno=%d\n", name, errno);
            ret = -4;
            continue;
        }
        if (read_patch_version(pfd, &ver) || pread_exact(pfd, 24, info, sizeof(info))) {
            klog("stage15-launcher: %s short header\n", name);
            close(pfd);
            ret = -5;
            continue;
        }
        close(pfd);
        klog("stage15-launcher: srh_patch candidate=%s patch_ver=0x%x fw_ver=0x%x info=%02x %02x %02x %02x\n",
             name, ver, fw_version, info[0], info[1], info[2], info[3]);
        if (((ver ^ (unsigned)fw_version) & 0xff) != 0)
            continue;

        memset(&p, 0, sizeof(p));
        if (first) {
            num = info[0] >> 4;
            rc = ioctl(fd, WMT_IOCTL_SET_PATCH_NUM, num);
            klog("stage15-launcher: SET_PATCH_NUM %d rc=%d errno=%d\n", num, rc, errno);
            if (num <= 0 || rc != 0) {
                ret = -6;
                continue;
            }
            first = 0;
            seqs_announced = num;
        } else if (!seqs_announced) {
            continue;
        }
        seq = info[0] & 0x0f;
        p.dowloadSeq = (uint32_t)seq;
        fill_patch(&p, info, name);
        rc = ioctl(fd, WMT_IOCTL_SET_PATCH_INFO, &p);
        klog("stage15-launcher: SET_PATCH_INFO seq=%d name=%s addr=%02x%02x%02x%02x rc=%d errno=%d\n",
             seq, name, p.addRess[0], p.addRess[1], p.addRess[2], p.addRess[3], rc, errno);
        if (rc == 0)
            sent++;
        else
            ret = -7;
    }
    closedir(dir);
    if (found == 0 || sent == 0)
        return -3;
    if (sent != seqs_announced) {
        klog("stage15-launcher: patch count mismatch sent=%d announced=%d\n", sent, seqs_announced);
        return -7;
    }
    return sent == seqs_announced ? 0 : ret;
}

// srh_rom_patch: BT/WiFi/WMT RAM patch headers for newer SoCs.
static int handle_srh_rom_patch(int fd, int fw_version)
{
    DIR *dir;
    struct dirent *de;
    int found = 0, sent = 0;

    dir = opendir(FW_DIR);
    if (!dir) {
        klog("stage15-launcher: opendir %s failed errno=%d\n", FW_DIR, errno);
        return -3;
    }
    while ((de = readdir(dir)) != NULL) {
        const char *name = de->d_name;
        unsigned int ver = 0;
        uint8_t info[8];
        struct wmt_rom_patch_info p;
        char path[384];
        int pfd, rc;

        if (!name_matches(name, "soc2_0_ram", ".bin"))
            continue;
        found++;
        snprintf(path, sizeof(path), "%s/%s", FW_DIR, name);
        pfd = open(path, O_RDONLY | O_CLOEXEC);
        if (pfd < 0) {
            klog("stage15-launcher: open %s failed errno=%d\n", name, errno);
            continue;
        }
        if (read_patch_version(pfd, &ver) || pread_exact(pfd, 24, info, sizeof(info))) {
            klog("stage15-launcher: %s short header\n", name);
            close(pfd);
            continue;
        }
        close(pfd);
        klog("stage15-launcher: srh_rom_patch candidate=%s patch_ver=0x%x fw_ver=0x%x info=%02x %02x %02x %02x %02x %02x %02x %02x\n",
             name, ver, fw_version, info[0], info[1], info[2], info[3], info[4], info[5], info[6], info[7]);
        if (((ver ^ (unsigned)fw_version) & 0xff) != 0)
            continue;
        if ((info[3] & 0xf0) == 0 || info[7] > 5)
            continue;

        memset(&p, 0, sizeof(p));
        fill_rom_patch(&p, info[7], info, name);
        rc = ioctl(fd, WMT_IOCTL_SET_ROM_PATCH_INFO, &p);
        klog("stage15-launcher: SET_ROM_PATCH_INFO type=%u name=%s addr=%02x%02x%02x%02x rc=%d errno=%d\n",
             p.type, name, p.addRess[0], p.addRess[1], p.addRess[2], p.addRess[3], rc, errno);
        if (rc == 0)
            sent++;
    }
    closedir(dir);
    klog("stage15-launcher: srh_rom_patch done found=%d sent=%d\n", found, sent);
    return (found > 0 && sent > 0) ? 0 : -3;
}

int main(void)
{
    int fd, chip_id, fw_version, cor_rc;
    char cmd[NAME_MAX + 1];

    kmsg_fd = open("/dev/kmsg", O_WRONLY | O_CLOEXEC);
    fd = open("/dev/stpwmt", O_RDWR | O_CLOEXEC);
    if (fd < 0) {
        klog("stage15-launcher: open /dev/stpwmt failed errno=%d\n", errno);
        return 1;
    }
    chip_id = ioctl(fd, WMT_IOCTL_GET_CHIP_INFO, 0);
    fw_version = ioctl(fd, WMT_IOCTL_GET_CHIP_INFO, 2);
    errno = 0;
    cor_rc = ioctl(fd, WMT_IOCTL_WMT_COREDUMP_CTRL, 1);
    klog("stage15-launcher: COREDUMP_CTRL enable arg=1 rc=%d errno=%d\n", cor_rc, errno);
    klog("stage15-launcher: READY fd=%d pre-trigger chip_id=0x%x fw_version=0x%x\n", fd, chip_id, fw_version);

    for (;;) {
        struct pollfd pfd = { .fd = fd, .events = POLLIN | POLLRDNORM, .revents = 0 };
        int ready = poll(&pfd, 1, 5000);
        ssize_t len;
        int rc;
        const char *resp;

        if (ready < 0) {
            if (errno == EINTR)
                continue;
            klog("stage15-launcher: poll failed errno=%d\n", errno);
            break;
        }
        if (ready == 0)
            continue;
        if (pfd.revents & (POLLERR | POLLHUP | POLLNVAL)) {
            klog("stage15-launcher: poll error revents=0x%x\n", pfd.revents);
            break;
        }
        if (!(pfd.revents & POLLIN))
            continue;
        len = read(fd, cmd, sizeof(cmd) - 1);
        if (len <= 0) {
            klog("stage15-launcher: read len=%ld errno=%d\n", (long)len, errno);
            continue;
        }
        cmd[len] = 0;
        len = strnlen(cmd, (size_t)len);
        cmd[len] = 0;
        klog("stage15-launcher: cmd(%s) len=%ld\n", cmd, (long)len);
        chip_id = ioctl(fd, WMT_IOCTL_GET_CHIP_INFO, 0);
        fw_version = ioctl(fd, WMT_IOCTL_GET_CHIP_INFO, 2);
        klog("stage15-launcher: at-request chip_id=0x%x fw_version=0x%x\n", chip_id, fw_version);
        if (chip_id < 0 || fw_version < 0) {
            klog("stage15-launcher: chip info query failed\n");
            rc = -9;
        } else if (!strncasecmp(cmd, "srh_rom_patch", 13))
            rc = handle_srh_rom_patch(fd, fw_version);
        else if (!strncasecmp(cmd, "srh_patch", 9))
            rc = handle_srh_patch(fd, fw_version);
        else if (!strncasecmp(cmd, "update_patch_version", 20))
            rc = 0; /* benign ack: no vendor patch table is used in this probe */
        else
            rc = 1;
        resp = rc == 0 ? "ok" : (rc == 1 ? "cmd not found" : "resp_err");
        if (write(fd, resp, strlen(resp)) < 0)
            klog("stage15-launcher: write response failed errno=%d\n", errno);
        klog("stage15-launcher: cmd(%s) rc=%d resp=%s\n", cmd, rc, resp);
    }
    close(fd);
    return 0;
}
