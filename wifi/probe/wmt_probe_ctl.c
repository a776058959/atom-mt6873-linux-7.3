// SPDX-License-Identifier: GPL-2.0
// Minimal userspace button for the Stage15 WMT recovery probe.
// It replaces the Android wmt_loader sequence needed to start the module-mode
// WMT core; it performs no file or partition writes.
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define WMT_IOC_MAGIC 0xa0
#define WMT_IOCTL_SET_STP_MODE _IOW(WMT_IOC_MAGIC, 5, int)
#define WMT_DETECT_IOC_MAGIC 'w'
#define COMBO_IOCTL_SET_CHIP_ID _IOW(WMT_DETECT_IOC_MAGIC, 1, int)
#define COMBO_IOCTL_GET_CHIP_ID _IOR(WMT_DETECT_IOC_MAGIC, 0, int)
#define COMBO_IOCTL_GET_SOC_CHIP_ID _IOR(WMT_DETECT_IOC_MAGIC, 3, int)
#define COMBO_IOCTL_DO_MODULE_INIT _IOR(WMT_DETECT_IOC_MAGIC, 4, int)
#define COMBO_IOCTL_GET_ADIE_CHIP_ID _IOR(WMT_DETECT_IOC_MAGIC, 9, int)

static int do_stp(void)
{
    /* STP_BTIF_FULL=3 in low nibble; high nibble is WMT_FM_COMM=2 or
     * WMT_FM_I2C=1.  Try COMM first; retry I2C only if the WMT core
     * rejects the configuration. */
    const int modes[] = { 0x23, 0x13 };
    int i, fd, ret, err;

    for (i = 0; i < 2; i++) {
        fd = open("/dev/stpwmt", O_RDWR);
        if (fd < 0) {
            printf("wmt_probe_ctl: open /dev/stpwmt failed errno=%d (%s)\n", errno, strerror(errno));
            return 1;
        }
        errno = 0;
        ret = ioctl(fd, WMT_IOCTL_SET_STP_MODE, modes[i]);
        err = errno;
        printf("wmt_probe_ctl: SET_STP_MODE 0x%x ret=%d errno=%d (%s)\n", modes[i], ret, err, strerror(err));
        close(fd);
        if (ret == 0)
            return 0;
    }
    return 1;
}

static int do_init(void)
{
    int fd, ret, val = 0, err;

    fd = open("/dev/wmtdetect", O_RDWR);
    if (fd < 0) {
        printf("wmt_probe_ctl: open /dev/wmtdetect failed errno=%d (%s)\n", errno, strerror(errno));
        return 1;
    }
    val = 0x6873;
    errno = 0;
    ret = ioctl(fd, COMBO_IOCTL_SET_CHIP_ID, val);
    printf("wmt_probe_ctl: SET_CHIP_ID 0x%x ret=%d errno=%d\n", val, ret, errno);

    errno = 0;
    ret = ioctl(fd, COMBO_IOCTL_DO_MODULE_INIT, 0);
    err = errno;
    printf("wmt_probe_ctl: DO_MODULE_INIT ret=%d errno=%d (%s)\n", ret, err, strerror(err));
    close(fd);
    if (ret < 0)
        return 1;
    return do_stp();
}

static int do_query(void)
{
    int fd, ret, val;

    fd = open("/dev/wmtdetect", O_RDWR);
    if (fd < 0) {
        printf("wmt_probe_ctl: open /dev/wmtdetect failed errno=%d\n", errno);
        return 1;
    }
    errno = 0;
    ret = ioctl(fd, COMBO_IOCTL_GET_CHIP_ID, &val);
    printf("wmt_probe_ctl: GET_CHIP_ID ret=%d val=0x%x errno=%d\n", ret, val, errno);
    val = -1;
    errno = 0;
    ret = ioctl(fd, COMBO_IOCTL_GET_SOC_CHIP_ID, &val);
    printf("wmt_probe_ctl: GET_SOC_CHIP_ID ret=%d val=0x%x errno=%d\n", ret, val, errno);
    val = -1;
    errno = 0;
    ret = ioctl(fd, COMBO_IOCTL_GET_ADIE_CHIP_ID, &val);
    printf("wmt_probe_ctl: GET_ADIE_CHIP_ID ret=%d val=0x%x errno=%d\n", ret, val, errno);
    close(fd);
    return 0;
}

static int do_trigger(void)
{
    int fd, ret, err;

    fd = open("/dev/wmtWifi", O_WRONLY);
    if (fd < 0) {
        printf("wmt_probe_ctl: open /dev/wmtWifi failed errno=%d (%s)\n", errno, strerror(errno));
        return 1;
    }
    errno = 0;
    ret = write(fd, "1", 1);
    err = errno;
    printf("wmt_probe_ctl: write '1' to /dev/wmtWifi ret=%d errno=%d (%s)\n", ret, err, strerror(err));
    close(fd);
    return ret == 1 ? 0 : 1;
}

int main(int argc, char **argv)
{
    const char *cmd = argc > 1 ? argv[1] : "init";

    setvbuf(stdout, NULL, _IONBF, 0);
    if (!strcmp(cmd, "init"))
        return do_init();
    if (!strcmp(cmd, "trigger"))
        return do_trigger();
    if (!strcmp(cmd, "query"))
        return do_query();
    printf("usage: %s init|trigger|query\n", argv[0]);
    return 2;
}
