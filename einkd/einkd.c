// einkd — small root daemon for the Bigme B1051C Pro e-ink layer (started by the b1051c-eink-compat module).
//
// Job 1 (stock parity): the vendor HWC counts "big" updates (>= 40 % of the screen, >= 800 ms apart) for the
// automatic full refresh (vendor.xrz.clean_frequency = every N) only while vendor.xrz.check_commit != 0. On the
// stock ROM, PowerManager raised check_commit for 800 ms after each touch/key so that only user-driven page turns
// count, not animations or video. We do the same from the kernel input devices (touch, pen, keys).
//
// Reads /dev/input/event* (no grabbing, except jobs 2 and 5: events still reach Android), sets the property with
// __system_property_set. Only pulses while clean_frequency > 0. Devices that appear later (a Bluetooth page turner
// or keyboard, re-created on every reconnect) are picked up through inotify, like Android's EventHub.
//
// Job 2 (owner 2026-10-19): the magnetic cover switch. hall_key.kl maps cover close/open to SLEEP/WAKEUP. While
// persist.b1051c.cover_wake is 0 (QS tile "Cover" in E-Ink Control), einkd grabs the hall device (EVIOCGRAB): its
// events reach only einkd and Android ignores the cover. Re-checked every 2 s; if einkd stops, the grab ends with it.
//
// Job 3 (owner 2026-10-20): the "Pen" refresh mode's ink layer. While vendor.debug.hwc.shim.ink is 1, every Wacom
// report (SYN_REPORT) goes to the HWC shim over the abstract seqpacket socket "b1051c_ink"; the shim draws the
// stroke itself and commits only its box in the stock handwriting mode. The composer cannot open /dev/input itself.
// Abstract names are first come, first served: the peer must be the composer (uid system, its SELinux domain).
//
// Job 4 (wave 4, stock "Page sliding optimization"): a finger drag of more than 10 px sets vendor.xrz.is_scrolling,
// which the vendor HWC honours in HD 256 / Regal (Fast, 0xb2, while it is 1). After the lift it goes back to 0 after
// 400..2000 ms, longer for a faster fling (stock). The HWC shim cleans the Fast residue once (scroll_clean).
// vendor.debug.hwc.shim.scroll (E-Ink Control, per app): 0 = off, 178 = Fast (default), 179 = Extreme (the shim
// turns the scroll's Fast updates into Extreme).
//
// Job 5 (wave 4, stock Control Center "Touch"): touch off. The touch screen is grabbed while
// vendor.debug.b1051c.touch_off is 1 (QS tile; E-Ink Control clears it when the screen goes off), and while the pen
// is near in a Pen-mode app (vendor.debug.hwc.shim.ink 1; persist.b1051c.pen_palm, default 1), until 500 ms after it
// leaves. Fingers still on the glass are lifted for Android first (events written to the device reach every
// reader), and the grab ends only with no finger down, so Android never keeps a finger it cannot see go up.
//
// Job 4b (lab, owner scrolls with the pen): a pen drag (BTN_TOUCH, not the rubber end) of more than 10 px (physical
// distance, from the digitizer's ABS ranges) counts as a scroll exactly like a finger drag, and the pen lift arms the
// same reset timer. Never while ink is on (a Pen-mode app: the pen writes). Touch off does not block it. Knob
// vendor.debug.b1051c.scroll_pen (see Job 4c).
//
// Job 4c (lab, scroll modes): the scroll behaviour is chosen separately for the finger (vendor.debug.b1051c.scroll_finger)
// and the pen (vendor.debug.b1051c.scroll_pen): 0 = off, 1 = clean, 178 = fast, 179 = extreme. Absent: the finger
// follows vendor.debug.hwc.shim.scroll as before, the pen is off. Fast/extreme: is_scrolling as in Job 4, after
// vendor.debug.hwc.shim.scroll has been made equal to the mode. Clean: is_scrolling stays 0 (frames keep the app's
// quality mode) and vendor.debug.hwc.shim.wait_ms is 0 (the vendor's 120 ms wait between frames removed) during the
// drag and the fling, back to -1 at the moment is_scrolling would be reset. One session at a time (the first one's
// mode stands until its reset); it ends when no finger and no pen is down and the timer after the last lift is due.
//
// Job 6 (lab, GPU live path): while vendor.debug.hwc.shim.gpu is 2 and persist.b1051c.gpu_boost is 0..37 (an OPP index;
// absent or < 0 = off, einkd never writes the node), the GPU clock is raised around user input only: the index is
// written to the GED node on any input that Job 1 sees, kept while input goes on or is_scrolling is set, and the value
// read at start (the node's original) is written back GPU_HOLD_MS after the last activity, when the knob goes off,
// shim.gpu leaves 2, and on SIGTERM/SIGINT.
//
// Job 7 (lab, crash guard for GPU mode): while shim.gpu is 2, the composer's pid is remembered (only once
// sys.boot_completed is 1) and checked once a second. A vanished pid alone never trips: it also vanishes at every
// shutdown/reboot, whenever the shutdown props happen to be set. The pid is then "pending"; only a NEW composer pid seen
// alive while pending (init restarted it = crash) trips, provided boot is completed and sys.powerctl and
// sys.shutdown.requested are empty (read again right before writing): shim.gpu 0, persist.b1051c.gpu_block 1 (the app
// refuses to turn GPU mode on at boot while it is 1), clock restored. Pending for more than 30 s without a new composer,
// gpu leaving 2 or a shutdown prop drops the state silently. Every guard event is appended to
// /data/adb/b1051c/einkd-guard.log (capped at 32 KB, write failures ignored) to explain a field failure.
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/inotify.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/system_properties.h>
#include <sys/un.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>
#include <unistd.h>
#include <android/log.h>
#include <signal.h>

#define TAG "einkd"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, TAG, __VA_ARGS__)
#define MAXDEV 32
#define HOLD_MS 800
#define COVER_CHECK_MS 2000
#define PROP_CHECK_MS 1000
#define COVER_PROP "persist.b1051c.cover_wake"
#define SCROLL_PX 10
#define PALM_AFTER_MS 500
#define GPU_HOLD_MS 2000
#ifndef GPU_NODE
#define GPU_NODE "/sys/kernel/ged/hal/custom_boost_gpu_freq"
#endif
#define GPU_OPP_MAX 37
#ifndef PROC_ROOT
#define PROC_ROOT "/proc"
#endif
#define COMPOSER_CMD "android.hardware.graphics.composer@2.3-service"

static long long now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000LL + ts.tv_nsec / 1000000;
}

static int prop_int(const char* name, int def) {
    char v[PROP_VALUE_MAX] = {0};
    if (__system_property_get(name, v) <= 0) return def;
    char* end;
    long r = strtol(v, &end, 10);
    return end == v ? def : (int) r;
}

// ---- input devices
enum { K_OTHER, K_TOUCH, K_PEN };
struct Dev { int fd; int kind; char node[16]; };   // node = "event5"
static struct Dev dev[MAXDEV];
static int ndev;
static char hall_path[64];

// Touchscreen, pen digitizer and keys; not sensors or the virtual devices.
static int wanted(int fd, char* name, size_t len) {
    if (ioctl(fd, EVIOCGNAME(len), name) < 0) return 0;
    unsigned long evbits = 0;
    if (ioctl(fd, EVIOCGBIT(0, sizeof(evbits)), &evbits) < 0) return 0;
    int has_abs = (evbits >> EV_ABS) & 1, has_key = (evbits >> EV_KEY) & 1;
    if (strstr(name, "accel") || strstr(name, "gyro") || strstr(name, "hall") || strstr(name, "virtual")) return 0;
    return has_abs || has_key;
}

static int is_touch(int fd) {
    unsigned char abs[ABS_MAX / 8 + 1];
    memset(abs, 0, sizeof(abs));
    if (ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(abs)), abs) < 0) return 0;
    return (abs[ABS_MT_POSITION_X / 8] >> (ABS_MT_POSITION_X % 8)) & 1;
}

// The Wacom digitizer reports in its own units. Scale each axis so that its full range = the panel's side (2480 x 1860,
// the touch screen's raw units, which the 10 px of the finger path are in); the long axis goes to the long side.
static float pen_sx = 1, pen_sy = 1;
static void pen_scale(int fd) {
    struct input_absinfo ax, ay;
    if (ioctl(fd, EVIOCGABS(ABS_X), &ax) < 0 || ioctl(fd, EVIOCGABS(ABS_Y), &ay) < 0) return;
    float rx = (float) (ax.maximum - ax.minimum + 1), ry = (float) (ay.maximum - ay.minimum + 1);
    if (rx < 2 || ry < 2) return;
    int xlong = rx >= ry;
    pen_sx = (xlong ? 2480.0f : 1860.0f) / rx;
    pen_sy = (xlong ? 1860.0f : 2480.0f) / ry;
    LOGI("pen: ABS_X %d..%d ABS_Y %d..%d -> %.4f, %.4f panel px per unit", ax.minimum, ax.maximum, ay.minimum, ay.maximum,
         pen_sx, pen_sy);
}

// Open /dev/input/<node> if it is one of ours. Read-write: job 5 writes the lift to the touch screen.
static void dev_add(const char* node) {
    if (strncmp(node, "event", 5) != 0 || ndev >= MAXDEV) return;
    for (int i = 0; i < ndev; i++) if (strcmp(dev[i].node, node) == 0) return;
    char path[64], name[128] = {0};
    snprintf(path, sizeof(path), "/dev/input/%s", node);
    int fd = open(path, O_RDWR | O_CLOEXEC | O_NONBLOCK);
    if (fd < 0) fd = open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
    if (fd < 0) { LOGI("open %s: %s", path, strerror(errno)); return; }
    if (ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name) >= 0 && strcmp(name, "hall_key") == 0) {
        snprintf(hall_path, sizeof(hall_path), "%s", path);
        LOGI("cover sensor %s", path);
    }
    if (!wanted(fd, name, sizeof(name) - 1)) { close(fd); return; }
    int kind = strstr(name, "Wacom") ? K_PEN : is_touch(fd) ? K_TOUCH : K_OTHER;
    dev[ndev].fd = fd;
    dev[ndev].kind = kind;
    snprintf(dev[ndev].node, sizeof(dev[ndev].node), "%s", node);
    if (kind == K_PEN) pen_scale(fd);
    ndev++;
    LOGI("watching %s (%s)%s", path, name, kind == K_PEN ? " [pen]" : kind == K_TOUCH ? " [touch]" : "");
}

static void dev_drop(int i);
static void pen_frame(void);

// ---- ink layer (Job 3)
struct InkSample {                  // = work/shim/hwcshim.cpp
    uint32_t ver;                   // 1
    uint32_t flags;                 // INK_*
    int32_t x, y, p;                // raw ABS_X, ABS_Y, ABS_PRESSURE
    uint32_t rsvd;
};
enum { INK_TOUCH = 1, INK_RANGE = 2, INK_RUBBER = 4, INK_BUTTON = 8 };
static struct InkSample pen = {1, 0, 0, 0, 0, 0};
static int ink_on, ink_fd = -1;
static long long ink_checked, ink_retry, pen_left;
static int pen_dropped;             // SYN_DROPPED seen: discard until SYN_REPORT, then re-read the device state

// The listener must be the composer: uid system and, when the kernel tells, its SELinux domain.
static int ink_peer_ok(int fd) {
    struct ucred cr;
    socklen_t len = sizeof(cr);
    if (getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &cr, &len) < 0) { LOGI("ink: peer: %s", strerror(errno)); return 0; }
    char ctx[128] = {0};
    socklen_t cl = sizeof(ctx) - 1;
    int have_ctx = getsockopt(fd, SOL_SOCKET, SO_PEERSEC, ctx, &cl) == 0;
    if (cr.uid == 1000 && (!have_ctx || strcmp(ctx, "u:r:hal_graphics_composer_default:s0") == 0)) return 1;
    LOGI("ink: @b1051c_ink is held by pid %d uid %d (%s), not the composer: not sending", (int) cr.pid, (int) cr.uid,
         have_ctx ? ctx : "?");
    return 0;
}

static void ink_send(void) {
    long long now = now_ms();
    if (ink_fd < 0) {
        if (now - ink_retry < 1000) return;
        ink_retry = now;
        int fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
        struct sockaddr_un a;
        memset(&a, 0, sizeof(a));
        a.sun_family = AF_UNIX;
        static const char name[] = "b1051c_ink";
        memcpy(a.sun_path + 1, name, sizeof(name) - 1);
        socklen_t len = (socklen_t) (offsetof(struct sockaddr_un, sun_path) + 1 + sizeof(name) - 1);
        if (fd < 0 || connect(fd, (struct sockaddr*) &a, len) < 0) {
            LOGI("ink: connect @%s: %s", name, strerror(errno));
            if (fd >= 0) close(fd);
            return;
        }
        if (!ink_peer_ok(fd)) { close(fd); return; }
        ink_fd = fd;
        LOGI("ink: connected to the HWC shim");
    }
    if (send(ink_fd, &pen, sizeof(pen), MSG_DONTWAIT | MSG_NOSIGNAL) < 0 && errno != EAGAIN && errno != EWOULDBLOCK) {
        LOGI("ink: send: %s", strerror(errno));   // composer restarted: reconnect on the next report
        close(ink_fd);
        ink_fd = -1;
    }
}

// After SYN_DROPPED the kernel's buffer overflowed and the queued events are incomplete: take the pen's state from the
// device itself (evdev docs), so a lost pen-up cannot leave the shim's session "down" (vendor commits held).
static void pen_resync(int fd) {
    unsigned char keys[KEY_MAX / 8 + 1];
    memset(keys, 0, sizeof(keys));
    if (ioctl(fd, EVIOCGKEY(sizeof(keys)), keys) >= 0) {
#define KEYBIT(c) ((keys[(c) / 8] >> ((c) % 8)) & 1)
        uint32_t f = 0;
        if (KEYBIT(BTN_TOUCH)) f |= INK_TOUCH;
        if (KEYBIT(BTN_TOOL_PEN)) f |= INK_RANGE;
        if (KEYBIT(BTN_TOOL_RUBBER)) f |= INK_RANGE | INK_RUBBER;
        if (KEYBIT(BTN_STYLUS)) f |= INK_BUTTON;
#undef KEYBIT
        pen.flags = f;
    }
    struct input_absinfo ai;
    if (ioctl(fd, EVIOCGABS(ABS_X), &ai) >= 0) pen.x = ai.value;
    if (ioctl(fd, EVIOCGABS(ABS_Y), &ai) >= 0) pen.y = ai.value;
    if (ioctl(fd, EVIOCGABS(ABS_PRESSURE), &ai) >= 0) pen.p = ai.value;
    LOGI("pen: events dropped by the kernel, state re-read (flags 0x%x)", pen.flags);
}

static void pen_event(int fd, const struct input_event* e) {
    if (e->type == EV_SYN && e->code == SYN_DROPPED) { pen_dropped = 1; return; }
    if (pen_dropped) {
        if (!(e->type == EV_SYN && e->code == SYN_REPORT)) return;
        pen_dropped = 0;
        pen_resync(fd);
    }
    uint32_t before = pen.flags;
    if (e->type == EV_ABS) {
        if (e->code == ABS_X) pen.x = e->value;
        else if (e->code == ABS_Y) pen.y = e->value;
        else if (e->code == ABS_PRESSURE) pen.p = e->value;
    } else if (e->type == EV_KEY) {
        uint32_t bit = e->code == BTN_TOUCH ? INK_TOUCH : e->code == BTN_TOOL_PEN ? INK_RANGE :
                       e->code == BTN_TOOL_RUBBER ? (INK_RANGE | INK_RUBBER) : e->code == BTN_STYLUS ? INK_BUTTON : 0;
        if (bit) pen.flags = e->value ? (pen.flags | bit) : (pen.flags & ~bit);
        // pen coming in range: look at the switch now, not up to a second late
        if (e->code == BTN_TOOL_PEN && e->value) { ink_on = prop_int("vendor.debug.hwc.shim.ink", 0) == 1; ink_checked = now_ms(); }
    } else if (e->type == EV_SYN && e->code == SYN_REPORT && ink_on) {
        ink_send();
    }
    if ((before & INK_RANGE) && !(pen.flags & INK_RANGE)) pen_left = now_ms();
    if (e->type == EV_SYN && e->code == SYN_REPORT) pen_frame();
}

// ---- cover (Job 2)
static int hall_fd = -1;

// Grab the cover sensor while the switch is off, release it while on (default on, also when the prop is unset).
static void cover_update(void) {
    if (!hall_path[0]) return;
    int ignore = prop_int(COVER_PROP, 1) == 0;
    if (ignore && hall_fd < 0) {
        int fd = open(hall_path, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
        if (fd < 0) { LOGI("cover: open %s: %s", hall_path, strerror(errno)); return; }
        if (ioctl(fd, EVIOCGRAB, 1) < 0) { LOGI("cover: grab: %s", strerror(errno)); close(fd); return; }
        hall_fd = fd;
        LOGI("cover: ignored (grabbed %s)", hall_path);
    } else if (!ignore && hall_fd >= 0) {
        ioctl(hall_fd, EVIOCGRAB, 0);
        close(hall_fd);
        hall_fd = -1;
        LOGI("cover: wakes and sleeps again");
    }
}

// ---- touch: scrolling (Job 4) and touch off (Job 5)
static int touch_down;              // BTN_TOUCH of the touch screen (protocol A: no slots)
static int t_x, t_y, t_have;        // first contact of the current frame
static int s_x0, s_y0, s_started;   // where the finger came down
static int scrolling;               // we set vendor.xrz.is_scrolling 1
static long long scroll_reset_at;   // 0 = none pending
static int shim_scroll = 178;       // vendor.debug.hwc.shim.scroll as last read or written
static int finger_mode, pen_mode;   // resolved scroll modes: 0 off, 1 clean, 178 fast, 179 extreme
static int sess_mode;               // mode of the running session (0 = none)
static int wait_set;                // we set vendor.debug.hwc.shim.wait_ms 0 and owe the -1
#define VN 8
static struct { int x, y; long long t; } vel[VN];
static int vel_n;
static int touch_grab_fd = -1;      // the touch device fd while grabbed
static int touch_off, pen_palm = 1;
static int pen_s_started;              // pen stroke being followed (mode on, not in a Pen-mode app, no finger down)
static int pen_s_x0, pen_s_y0;

// 0, 1 (clean), 178, 179 from a prop; -1 = absent, empty or not a mode
static int mode_prop(const char* name) {
    int v = prop_int(name, -1);
    return v == 0 || v == 1 || v == 178 || v == 179 ? v : -1;
}

// 1 s prop block. Old app (props absent): the finger follows shim.scroll exactly as before, the pen is off.
static void scroll_modes_refresh(void) {
    shim_scroll = prop_int("vendor.debug.hwc.shim.scroll", 178);
    int f = mode_prop("vendor.debug.b1051c.scroll_finger"), p = mode_prop("vendor.debug.b1051c.scroll_pen");
    finger_mode = f >= 0 ? f : shim_scroll == 1 ? 178 : shim_scroll;
    pen_mode = p >= 0 ? p : 0;
}

// Start a scroll session (scrolling = 1 while one runs, whatever its mode).
static void scroll_begin(int mode) {
    if (mode == 1) {
        __system_property_set("vendor.debug.hwc.shim.wait_ms", "0");
        wait_set = 1;
    } else {
        shim_scroll = prop_int("vendor.debug.hwc.shim.scroll", 178);   // the shim must hold this device's mode first
        if (mode != shim_scroll) {
            __system_property_set("vendor.debug.hwc.shim.scroll", mode == 179 ? "179" : "178");
            shim_scroll = mode;
        }
        __system_property_set("vendor.xrz.is_scrolling", "1");
    }
    sess_mode = mode;
    scrolling = 1;
}

// End it the way it began; also safe with no session.
static void scroll_end(void) {
    if (sess_mode == 1) {
        if (wait_set) __system_property_set("vendor.debug.hwc.shim.wait_ms", "-1");
        wait_set = 0;
    } else if (sess_mode) {
        __system_property_set("vendor.xrz.is_scrolling", "0");
    }
    sess_mode = 0;
    scrolling = 0;
}

// Finger speed over the last 100 ms of the drag, px/s.
static int fling_speed(long long now) {
    int i0 = -1, i1 = -1;
    for (int i = 0; i < vel_n; i++) {
        if (now - vel[i].t > 100) continue;
        if (i0 < 0) i0 = i;
        i1 = i;
    }
    if (i0 < 0 || i1 == i0 || vel[i1].t == vel[i0].t) return 0;
    long long dx = vel[i1].x - vel[i0].x, dy = vel[i1].y - vel[i0].y;
    double d = __builtin_sqrt((double) (dx * dx + dy * dy));
    return (int) (d * 1000.0 / (double) (vel[i1].t - vel[i0].t));
}

// After the lift: reset is_scrolling in 400..2000 ms (stock), longer for a faster fling.
static void arm_reset(void) {
    long long now = now_ms();
    int v = fling_speed(now);
    int delay = 400 + v / 2;
    if (delay > 2000) delay = 2000;
    scroll_reset_at = now + delay;
}

static void touch_frame(void) {
    if (!touch_down || !t_have) return;
    long long now = now_ms();
    if (vel_n == VN) { memmove(vel, vel + 1, sizeof(vel[0]) * (VN - 1)); vel_n--; }
    vel[vel_n].x = t_x; vel[vel_n].y = t_y; vel[vel_n].t = now; vel_n++;
    if (!s_started) { s_x0 = t_x; s_y0 = t_y; s_started = 1; return; }
    if (scrolling || finger_mode == 0 || touch_grab_fd >= 0) return;   // a palm on the grabbed screen is no scroll
    int dx = t_x - s_x0, dy = t_y - s_y0;
    if (dx * dx + dy * dy > SCROLL_PX * SCROLL_PX) scroll_begin(finger_mode);
}

static void touch_event(const struct input_event* e) {
    if (e->type == EV_KEY && e->code == BTN_TOUCH) {
        if (e->value && !touch_down) { s_started = 0; vel_n = 0; scroll_reset_at = 0; }
        if (!e->value && touch_down && scrolling) arm_reset();
        touch_down = e->value != 0;
    } else if (e->type == EV_ABS && !t_have) {
        if (e->code == ABS_MT_POSITION_X) t_x = e->value;
        else if (e->code == ABS_MT_POSITION_Y) t_y = e->value;
    } else if (e->type == EV_SYN && e->code == SYN_MT_REPORT) {
        t_have = 1;                                         // the first contact of the frame is complete
    } else if (e->type == EV_SYN && e->code == SYN_REPORT) {
        touch_frame();
        t_have = 0;
    }
}

// Pen drag (Job 4b), once per SYN_REPORT of the Wacom device. Same rules as touch_frame, except that touch off and the
// touch grab do not apply (touch off exists so that the pen works alone) and ink mode blocks it.
static int pen_dragging(void) { return (pen.flags & INK_TOUCH) && !(pen.flags & INK_RUBBER); }

static void pen_frame(void) {
    if (!pen_dragging()) {
        if (pen_s_started) {                                // lift (or the pen went out of range / became the rubber)
            if (scrolling) arm_reset();                     // any followed device's lift re-arms: a session never loses its timer
            pen_s_started = 0;
        }
        return;
    }
    if (!pen_s_started && (pen_mode == 0 || ink_on || touch_down)) return;   // not followed: touches nothing
    int x = (int) (pen.x * pen_sx), y = (int) (pen.y * pen_sy);   // panel px
    long long now = now_ms();
    if (!pen_s_started) {
        pen_s_x0 = x; pen_s_y0 = y; pen_s_started = 1; vel_n = 0; scroll_reset_at = 0;
    }
    if (vel_n == VN) { memmove(vel, vel + 1, sizeof(vel[0]) * (VN - 1)); vel_n--; }
    vel[vel_n].x = x; vel[vel_n].y = y; vel[vel_n].t = now; vel_n++;
    if (scrolling || pen_mode == 0 || ink_on) return;
    int dx = x - pen_s_x0, dy = y - pen_s_y0;
    if (dx * dx + dy * dy > SCROLL_PX * SCROLL_PX) scroll_begin(pen_mode);
}

static void scroll_check(long long now) {
    if (!scrolling || touch_down || pen_s_started || !scroll_reset_at || now < scroll_reset_at) return;
    scroll_reset_at = 0;
    scroll_end();
}

static int touch_index(void) {
    for (int i = 0; i < ndev; i++) if (dev[i].kind == K_TOUCH && dev[i].fd >= 0) return i;
    return -1;
}

// Android sees every finger go up (an empty protocol-A frame), then only einkd reads the touch screen.
static void touch_grab(int on) {
    int ti = touch_index();
    if (on && touch_grab_fd < 0 && ti >= 0) {
        int fd = dev[ti].fd;
        if (touch_down) {
            struct input_event lift[4];
            memset(lift, 0, sizeof(lift));
            lift[0].type = EV_KEY; lift[0].code = BTN_TOUCH; lift[0].value = 0;
            lift[1].type = EV_KEY; lift[1].code = BTN_TOOL_FINGER; lift[1].value = 0;
            lift[2].type = EV_SYN; lift[2].code = SYN_MT_REPORT;
            lift[3].type = EV_SYN; lift[3].code = SYN_REPORT;
            if (write(fd, lift, sizeof(lift)) != (ssize_t) sizeof(lift)) LOGI("touch: lift: %s", strerror(errno));
        }
        if (ioctl(fd, EVIOCGRAB, 1) < 0) { LOGI("touch: grab: %s", strerror(errno)); return; }
        touch_grab_fd = fd;
        if (scrolling) { scroll_reset_at = 0; scroll_end(); }
        LOGI("touch: off (%s)", touch_off ? "tile" : "pen near");
    } else if (!on && touch_grab_fd >= 0 && !touch_down) {
        ioctl(touch_grab_fd, EVIOCGRAB, 0);
        touch_grab_fd = -1;
        LOGI("touch: on");
    }
}

static void touch_update(long long now) {
    int pen_near = (pen.flags & INK_RANGE) || (pen_left && now - pen_left < PALM_AFTER_MS);
    touch_grab(touch_off || (pen_palm && ink_on && pen_near));
}

// ---- GPU boost (Job 6)
static int gpu_orig = -1;               // node value at start; -1 = unreadable: the job stays off
static volatile int gpu_val = -1;       // what the node holds now, as far as we wrote it
static int gpu_knob = -1, gpu_shim;     // persist.b1051c.gpu_boost, vendor.debug.hwc.shim.gpu
static int gpu_failed;                  // a write failed: no more tries until the knob changes
static long long gpu_last_act;

static int gpu_read(void) {
    char b[32] = {0};
    int fd = open(GPU_NODE, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return -1;
    ssize_t n = read(fd, b, sizeof(b) - 1);
    close(fd);
    return n > 0 && b[0] >= '0' && b[0] <= '9' ? atoi(b) : -1;
}

static void gpu_init(void) {
    gpu_orig = gpu_read();
    if (gpu_orig < 0) { LOGI("gpu: cannot read %s (%s): boost stays off", GPU_NODE, strerror(errno)); return; }
    gpu_val = gpu_orig;
    LOGI("gpu: node holds %d", gpu_orig);
}

static int gpu_active(void) { return gpu_orig >= 0 && gpu_knob >= 0 && gpu_shim == 2 && !gpu_failed; }

static void gpu_set(int v) {
    if (v == gpu_val) return;                           // nothing to change, nothing to write
    char t[16];
    int n = snprintf(t, sizeof(t), "%d\n", v);
    int fd = open(GPU_NODE, O_WRONLY | O_TRUNC | O_CLOEXEC);
    if (fd < 0 || write(fd, t, (size_t) n) != n) {
        if (!gpu_failed) LOGI("gpu: write %d to %s: %s (no more tries until the knob changes)", v, GPU_NODE, strerror(errno));
        gpu_failed = 1;
        gpu_val = gpu_orig;                             // give up; never retry in a loop
    } else {
        LOGI("gpu: %s %d", v == gpu_orig ? "restored" : "boost", v);
        gpu_val = v;
    }
    if (fd >= 0) close(fd);
}

// 1 s prop block
static void gpu_refresh(void) {
    int k = prop_int("persist.b1051c.gpu_boost", -1);
    if (k > GPU_OPP_MAX) k = -1;
    if (k != gpu_knob) gpu_failed = 0;
    gpu_knob = k;
    gpu_shim = prop_int("vendor.debug.hwc.shim.gpu", 0);
}

// Input that Job 1 recognises (touch, pen incl. hover, keys)
static void gpu_input(long long now) {
    gpu_last_act = now;
    if (gpu_active()) gpu_set(gpu_knob);
}

// Every loop turn: restore when the job went off or the hold ran out; follow a changed knob while boosted.
static void gpu_tick(long long now) {
    if (gpu_val == gpu_orig) return;                    // not boosted (a write that failed also lands here)
    if (gpu_active() && (scrolling || now - gpu_last_act < GPU_HOLD_MS)) gpu_set(gpu_knob);
    else gpu_set(gpu_orig);
}

// Poll timeout: wake for the restore deadline; also look at the props every second while boosted.
static int gpu_timeout(long long now, int timeout) {
    if (gpu_val == gpu_orig) return timeout;
    if (timeout > PROP_CHECK_MS) timeout = PROP_CHECK_MS;
    if (!scrolling) {                                   // while scrolling, scroll_reset_at wakes us
        long long left = gpu_last_act + GPU_HOLD_MS - now;
        if (left < timeout) timeout = left > 0 ? (int) left : 0;
    }
    return timeout;
}

// ---- GPU crash guard (Job 7)
#ifndef GUARD_LOG
#define GUARD_LOG "/data/adb/b1051c/einkd-guard.log"
#endif
#define GUARD_LOG_MAX 32768
#define GUARD_PENDING_MS 30000
#ifndef CLOCK_BOOTTIME
#define CLOCK_BOOTTIME 7
#endif
static int comp_pid;                    // composer pid while gpu is 2, else 0
static int comp_old;                    // pending: the recorded pid that vanished (0 = nothing pending)
static long long comp_pend_at;          // pending since (now_ms)

static int prop_nonempty(const char* name) {
    char v[PROP_VALUE_MAX] = {0};
    return __system_property_get(name, v) > 0 && v[0];
}

static int shutting_down(void) {
    return prop_nonempty("sys.powerctl") || prop_nonempty("sys.shutdown.requested");
}

static void prop_text(const char* name, char* out, size_t n) {    // printable, one line, never longer than n
    char v[PROP_VALUE_MAX] = {0};
    int len = __system_property_get(name, v);
    size_t j = 0;
    for (int i = 0; i < len && j + 1 < n; i++) out[j++] = (v[i] >= 32 && v[i] < 127 && v[i] != '\'') ? v[i] : '?';
    out[j] = 0;
}

// One line per guard event in GUARD_LOG, capped at GUARD_LOG_MAX (truncated when above). Every failure is ignored.
static void guard_log(const char* event, int old_pid, int new_pid, int sync) {
    char pc[PROP_VALUE_MAX + 1], sr[PROP_VALUE_MAX + 1], bc[PROP_VALUE_MAX + 1], ln[512];
    prop_text("sys.powerctl", pc, sizeof(pc));
    prop_text("sys.shutdown.requested", sr, sizeof(sr));
    prop_text("sys.boot_completed", bc, sizeof(bc));
    time_t t = time(NULL);
    struct tm tm;
    memset(&tm, 0, sizeof(tm));
    localtime_r(&t, &tm);
    struct timespec up = {0, 0};
    clock_gettime(CLOCK_BOOTTIME, &up);
    int n = snprintf(ln, sizeof(ln),
                     "%04d-%02d-%02d %02d:%02d:%02d epoch=%lld up=%lld.%03ds einkd=%d event=%s old=%d new=%d "
                     "powerctl='%s' shutdown_requested='%s' boot_completed='%s'\n",
                     tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec, (long long) t,
                     (long long) up.tv_sec, (int) (up.tv_nsec / 1000000), (int) getpid(), event, old_pid, new_pid,
                     pc, sr, bc);
    if (n <= 0) return;
    if (n >= (int) sizeof(ln)) n = sizeof(ln) - 1;
    int fd = open(GUARD_LOG, O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC, 0600);
    if (fd < 0) return;
    struct stat st;
    if (fstat(fd, &st) == 0 && st.st_size > GUARD_LOG_MAX) {
        if (ftruncate(fd, 0) == 0) {
            static const char m[] = "(log truncated: over 32 KB)\n";
            if (write(fd, m, sizeof(m) - 1) < 0) { /* ignored */ }
        }
    }
    if (write(fd, ln, n) < 0) { /* ignored */ }
    if (sync) fsync(fd);
    close(fd);
}

static int proc_is_composer(int pid) {  // /proc/<pid>/cmdline is "/vendor/bin/hw/android.hardware.graphics.composer@2.3-service"
    char path[256], b[128] = {0};
    snprintf(path, sizeof(path), "%s/%d/cmdline", PROC_ROOT, pid);
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return 0;
    ssize_t n = read(fd, b, sizeof(b) - 1);
    close(fd);
    return n > 0 && strstr(b, COMPOSER_CMD) != NULL;
}

static int comp_find(void) {
    DIR* d = opendir(PROC_ROOT);
    if (!d) return 0;
    struct dirent* e;
    int found = 0;
    while (!found && (e = readdir(d))) {
        int pid = atoi(e->d_name);
        if (pid > 0 && proc_is_composer(pid)) found = pid;
    }
    closedir(d);
    return found;
}

static void comp_forget(const char* why) {   // drop recorded/pending state; log only when there was something
    if (comp_pid || comp_old) guard_log(why, comp_pid ? comp_pid : comp_old, 0, 0);
    comp_pid = comp_old = 0;
    comp_pend_at = 0;
}

// 1 s prop block, after gpu_refresh. A vanished composer alone never trips (it also vanishes on every shutdown, whenever
// the shutdown props happen to be set). Trip = a NEW composer pid seen alive after the recorded one vanished, in this
// einkd process, boot completed, no shutdown prop: init restarted the composer, i.e. it crashed. Nothing is read from
// /proc while gpu is not 2 or the device is shutting down.
static void gpu_watch(void) {
    if (gpu_shim != 2) { comp_forget("dropped-gpu-not-2"); return; }
    if (shutting_down()) { comp_forget("dropped-shutdown-prop"); return; }
    if (!comp_pid && !comp_old) {                       // first second with gpu 2: only record, and only after boot
        if (prop_int("sys.boot_completed", 0) == 1) {
            comp_pid = comp_find();
            if (comp_pid) guard_log("recorded", comp_pid, 0, 0);
        }
        return;
    }
    if (comp_pid) {
        if (proc_is_composer(comp_pid)) return;
        comp_old = comp_pid;                            // vanished: wait for init to start a new one
        comp_pid = 0;
        comp_pend_at = now_ms();
        guard_log("pid-vanished", comp_old, 0, 0);
    }
    int np = comp_find();
    if (!np || np == comp_old) {
        if (now_ms() - comp_pend_at > GUARD_PENDING_MS) {
            guard_log("pending-timeout-dropped", comp_old, 0, 0);
            comp_old = 0;
            comp_pend_at = 0;
        }
        return;
    }
    int old = comp_old;
    guard_log("new-pid-seen", old, np, 0);
    comp_old = 0;
    comp_pend_at = 0;
    if (shutting_down()) { guard_log("skip-shutdown-prop", old, np, 0); return; }     // read afresh, right before writing
    if (prop_int("sys.boot_completed", 0) != 1) { guard_log("skip-boot-not-completed", old, np, 0); return; }
    __system_property_set("vendor.debug.hwc.shim.gpu", "0");
    __system_property_set("persist.b1051c.gpu_block", "1");
    gpu_shim = 0;
    comp_pid = 0;
    gpu_set(gpu_orig);                                  // no-op unless boosted
    guard_log("TRIP", old, np, 1);
    LOGI("gpu: composer restarted (pid %d -> %d) while GPU mode was on: GPU mode switched off, persist.b1051c.gpu_block=1",
         old, np);
}

// SIGTERM/SIGINT: setting a property is not async-signal-safe, so the handler only raises a flag; the main loop cleans up
// (term_cleanup) and then dies of the signal as before. A second signal kills at once (default action restored).
static volatile sig_atomic_t term_sig;

static void term_handler(int sig) {
    term_sig = sig;
    signal(sig, SIG_DFL);
}

// Restore everything we changed: the GPU clock, wait_ms, a pending is_scrolling.
static void term_cleanup(void) {
    gpu_set(gpu_orig);
    scroll_end();
}

static void dev_drop(int i) {
    LOGI("input device gone: %s", dev[i].node);
    if (dev[i].fd == touch_grab_fd) touch_grab_fd = -1;
    if (dev[i].kind == K_PEN) { pen.flags = 0; pen_frame(); if (ink_on) ink_send(); }   // a lost pen ends its stroke
    if (dev[i].kind == K_TOUCH) { touch_down = 0; t_have = 0; }
    close(dev[i].fd);
    dev[i] = dev[--ndev];
}

int main(void) {
    int ino = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (ino < 0 || inotify_add_watch(ino, "/dev/input", IN_CREATE | IN_DELETE | IN_ATTRIB) < 0)
        LOGI("inotify /dev/input: %s (devices added later are not watched)", strerror(errno));
    DIR* d = opendir("/dev/input");
    if (!d) { LOGI("no /dev/input: %s", strerror(errno)); return 1; }
    struct dirent* e;
    while ((e = readdir(d))) dev_add(e->d_name);
    closedir(d);
    if (ndev == 0) LOGI("no input devices yet");
    __system_property_set("vendor.xrz.is_scrolling", "0");   // a flag left by an earlier einkd (wait_ms is left alone)
    gpu_init();
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = term_handler;
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);

    int raised = 0;
    long long until = 0, cover_checked = 0, props_checked = 0;
    struct input_event ev[64];
    struct pollfd pfd[MAXDEV + 2];
    for (;;) {
        if (term_sig) { term_cleanup(); raise(term_sig); }   // default action now: ends the process
        long long now = now_ms();
        if (now - cover_checked >= COVER_CHECK_MS) { cover_update(); cover_checked = now; }
        if (now - props_checked >= PROP_CHECK_MS) {
            props_checked = now;
            ink_on = prop_int("vendor.debug.hwc.shim.ink", 0) == 1;
            ink_checked = now;
            if (!ink_on && ink_fd >= 0) { close(ink_fd); ink_fd = -1; }
            scroll_modes_refresh();
            touch_off = prop_int("vendor.debug.b1051c.touch_off", 0) == 1;
            pen_palm = prop_int("persist.b1051c.pen_palm", 1) != 0;
            gpu_refresh();
            gpu_watch();
        }
        scroll_check(now);
        touch_update(now);
        gpu_tick(now);
        int timeout = ink_on ? PROP_CHECK_MS : COVER_CHECK_MS;
        if (raised) {
            long long left = until - now;
            if (left <= 0) {
                __system_property_set("vendor.xrz.check_commit", "0");
                raised = 0;
                continue;
            }
            if (left < timeout) timeout = (int) left;
        }
        if (scroll_reset_at && scroll_reset_at - now < timeout) timeout = (int) (scroll_reset_at > now ? scroll_reset_at - now : 0);
        timeout = gpu_timeout(now, timeout);
        if (touch_grab_fd >= 0 && !touch_off && timeout > 100) timeout = 100;   // the pen's 500 ms after leaving
        // devices 0..ndev-1, then inotify, then the grabbed cover sensor (its events are only drained)
        int np = 0;
        for (int i = 0; i < ndev; i++) { pfd[np].fd = dev[i].fd; pfd[np].events = POLLIN; pfd[np].revents = 0; np++; }
        int ino_i = -1, hall_i = -1;
        if (ino >= 0) { ino_i = np; pfd[np].fd = ino; pfd[np].events = POLLIN; pfd[np].revents = 0; np++; }
        if (hall_fd >= 0) { hall_i = np; pfd[np].fd = hall_fd; pfd[np].events = POLLIN; pfd[np].revents = 0; np++; }
        int r = poll(pfd, np, timeout);
        if (r < 0 && errno != EINTR) { LOGI("poll: %s", strerror(errno)); return 1; }
        if (r <= 0) continue;
        int activity = 0;
        if (hall_i >= 0 && pfd[hall_i].revents) {
            if (pfd[hall_i].revents & (POLLERR | POLLHUP | POLLNVAL)) { close(hall_fd); hall_fd = -1; }
            else while (read(hall_fd, ev, sizeof(ev)) > 0) {}
        }
        // devices first (a gone device reports POLLHUP/POLLERR forever: drop it, or poll() returns at once in a loop)
        for (int i = ndev - 1; i >= 0; i--) {
            if (pfd[i].revents & (POLLERR | POLLHUP | POLLNVAL)) { dev_drop(i); continue; }
            if (!(pfd[i].revents & POLLIN)) continue;
            ssize_t got;
            int grabbed = dev[i].fd == touch_grab_fd;
            while ((got = read(dev[i].fd, ev, sizeof(ev))) > 0) {
                for (size_t k = 0; k < (size_t) got / sizeof(ev[0]); k++) {
                    if (!grabbed && (ev[k].type == EV_KEY || ev[k].type == EV_ABS)) activity = 1;
                    if (dev[i].kind == K_PEN) pen_event(dev[i].fd, &ev[k]);
                    else if (dev[i].kind == K_TOUCH) touch_event(&ev[k]);
                }
            }
        }
        if (ino_i >= 0 && (pfd[ino_i].revents & POLLIN)) {
            char buf[4096] __attribute__((aligned(__alignof__(struct inotify_event))));
            ssize_t len;
            while ((len = read(ino, buf, sizeof(buf))) > 0) {
                for (char* p = buf; p < buf + len; ) {
                    struct inotify_event* ie = (struct inotify_event*) p;
                    if (ie->len && (ie->mask & (IN_CREATE | IN_ATTRIB))) dev_add(ie->name);   // ATTRIB: ueventd's chmod
                    if (ie->len && (ie->mask & IN_DELETE))
                        for (int i = 0; i < ndev; i++) if (strcmp(dev[i].node, ie->name) == 0) { dev_drop(i); break; }
                    p += sizeof(struct inotify_event) + ie->len;
                }
            }
        }
        if (!activity) continue;
        gpu_input(now_ms());
        until = now_ms() + HOLD_MS;
        if (!raised && prop_int("vendor.xrz.clean_frequency", 0) > 0) {
            __system_property_set("vendor.xrz.check_commit", "1");
            raised = 1;
        }
    }
}
