/*
 * The fingerprint sensor sits in the power key, so the finger that woke the
 * phone is usually still on it when the lock screen starts listening.
 *
 * Egis' library arms the sensor and waits for its interrupt, which only comes
 * when a finger is put down or lifted. A finger that is already there is not
 * read until it is lifted and put down again.
 *
 * After authentication starts, end that wait early a few times, so the library
 * takes a picture by itself. Without a finger, or with a bad picture, it just
 * goes back to waiting.
 *
 * Arming the idle sensor takes 0.28 s, and a picture doesn't need it. Leave it
 * out before the first picture when the screen was off. If that picture is no
 * good, the library arms the sensor as usual.
 *
 * Only do so when the screen got brighter since the start, which means the
 * phone is waking up. If the fingerprint also works with the screen off,
 * authentication starts when the power key turns the screen off, and reading
 * the finger on it then would unlock the phone again.
 */

#define LOG_TAG "egis_held_finger_shim"

#include <dlfcn.h>
#include <fcntl.h>
#include <log/log.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

#define BRIGHTNESS "/sys/class/backlight/panel0-backlight/brightness"
#define SCREEN_OFF_BRIGHTNESS 1 /* stays at 1 while the screen is off */
#define MAX_PICTURES 3
#define WINDOW_MS 1500
#define SCREEN_ON_WAIT_MS 250
#define WORK_MODE_DETECT 1
#define WORK_MODE_SLEEP 2

static int first_arming;
static int not_armed;
static int pictures_left;
static int start_brightness;
static long long start_ms;

static long long now_ms(void) {
    struct timespec ts;

    clock_gettime(CLOCK_BOOTTIME, &ts);
    return ts.tv_sec * 1000LL + ts.tv_nsec / 1000000;
}

static int brightness(void) {
    char buf[16];
    int fd = open(BRIGHTNESS, O_RDONLY | O_CLOEXEC);
    ssize_t len;

    if (fd < 0) return -1;
    len = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (len <= 0) return -1;
    buf[len] = '\0';
    return atoi(buf);
}

static void* real(const char* name) {
    void* sym = dlsym(RTLD_NEXT, name);

    if (!sym) ALOGE("%s not found: %s", name, dlerror());
    return sym;
}

/* Authentication starts */
int opm_identify_start(unsigned int uid) {
    static int (*real_start)(unsigned int);

    if (!real_start) real_start = (int (*)(unsigned int))real("opm_identify_start");
    if (!real_start) return -1;

    start_brightness = brightness();
    start_ms = now_ms();
    pictures_left = start_brightness < 0 ? 0 : MAX_PICTURES;
    first_arming = 1;
    not_armed = 0;
    return real_start(uid);
}

int opm_set_work_mode(unsigned int mode) {
    static int (*real_mode)(unsigned int);

    if (!real_mode) real_mode = (int (*)(unsigned int))real("opm_set_work_mode");
    if (!real_mode) return -1;

    if (mode == WORK_MODE_SLEEP) mode = WORK_MODE_DETECT;

    not_armed = 0;
    if (mode == WORK_MODE_DETECT && first_arming) {
        first_arming = 0;
        /* The panel needs a moment after the lock screen starts listening */
        while (start_brightness >= 0 && start_brightness <= SCREEN_OFF_BRIGHTNESS &&
               now_ms() - start_ms < SCREEN_ON_WAIT_MS) {
            if (brightness() > SCREEN_OFF_BRIGHTNESS) {
                not_armed = 1;
                return 0;
            }
            usleep(4000);
        }
    }
    return real_mode(mode);
}

/* First step after a good picture, before comparing it: the finger was read */
int opm_get_enrolled_count(int* count) {
    static int (*real_count)(int*);

    if (!real_count) real_count = (int (*)(int*))real("opm_get_enrolled_count");
    if (!real_count) return -1;

    pictures_left = 0;
    return real_count(count);
}

/* 0: the sensor's interrupt came. Called over and over with a short timeout. */
int fp_device_interrupt_wait(int fd, int timeout_ms) {
    static int (*real_wait)(int, int);
    int ret;

    if (!real_wait) real_wait = (int (*)(int, int))real("fp_device_interrupt_wait");
    if (!real_wait) return 3; /* what it returns when poll() fails */

    if (not_armed) {
        not_armed = 0;
        pictures_left--;
        ALOGD("Taking a picture without arming, %lld ms after the start", now_ms() - start_ms);
        return 0;
    }

    ret = real_wait(fd, timeout_ms);
    if (ret == 0 || pictures_left == 0) return ret;

    if (now_ms() - start_ms > WINDOW_MS) {
        pictures_left = 0;
        return ret;
    }
    if (brightness() <= start_brightness) return ret;

    pictures_left--;
    ALOGD("Taking a picture without waiting, %lld ms after the start", now_ms() - start_ms);
    return 0;
}
