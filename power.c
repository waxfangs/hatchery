/* HATCHERY - staying awake (see power.h). Three things, each harmless if this Brick doesn't have it:
 *   /tmp/stay_awake        how TrimUI's own system is asked not to nod off
 *   /sys/power/wake_lock   the same question to the kernel
 *   the power button       listened to by this app alone for these few seconds, so a bump can't put the Brick to
 *                          sleep. Holding it long still cuts the power: that is wired into the battery chip. */
#include <stdio.h>
#include <string.h>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linux/input.h>
#include "power.h"
#include "log.h"
#include "root.h"

#define AWAKE ROOT "/tmp/stay_awake"
#define MARK  ROOT "/tmp/hatchery-made-stay-awake"     /* launch.sh tidies up by this, if the app dies */
static int grabbed[8], grabs, made;

static int put(const char *path, const char *s, int flags)
{
    int fd = open(path, O_WRONLY | O_CLOEXEC | flags, 0644);
    if (fd < 0) return 0;
    ssize_t r = write(fd, s, strlen(s));
    close(fd);
    return r > 0;
}
#define BIT(a, n) ((a)[(n) / 8] >> ((n) % 8) & 1)

void power_hold(void)
{
    if (access(AWAKE, F_OK)) { put(MARK, "1\n", O_CREAT); made = put(AWAKE, "1\n", O_CREAT); }
    int lock = put(ROOT "/sys/power/wake_lock", "hatchery", 0);
    DIR *d = opendir(ROOT "/dev/input");
    struct dirent *e;
    while (d && grabs < 8 && (e = readdir(d))) {
        if (strncmp(e->d_name, "event", 5)) continue;
        char p[400];
        snprintf(p, sizeof(p), ROOT "/dev/input/%.250s", e->d_name);
        int fd = open(p, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;
        unsigned char k[KEY_MAX / 8 + 1];
        memset(k, 0, sizeof(k));
        /* never the game pad, even if it claims to have a power key */
        if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(k)), k) >= 0 && BIT(k, KEY_POWER) && !BIT(k, BTN_GAMEPAD) && ioctl(fd, EVIOCGRAB, 1) == 0) grabbed[grabs++] = fd;
        else close(fd);
    }
    if (d) closedir(d);
    nlog("staying awake: stay_awake %s, wake lock %s, power button held by us: %s", made ? "made" : "was there", lock ? "yes" : "no", grabs ? "yes" : "no");
}

void power_release(void)
{
    while (grabs) { ioctl(grabbed[--grabs], EVIOCGRAB, 0); close(grabbed[grabs]); }
    put(ROOT "/sys/power/wake_unlock", "hatchery", 0);
    if (made) unlink(AWAKE);
    unlink(MARK);
    made = 0;
}
