/* cosmos-engine
 *   --daemon    supervisor: keeps the renderer alive only while the active background is a *-live scene
 *   --run       draw now, without the supervisor (diagnostics)
 *   --frames    raw RGBA frames on stdout     --bench    cost per frame
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <libgen.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/inotify.h>
#include <sys/signalfd.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "config.h"
#include "offscreen.h"
#include "render.h"
#include "scene.h"


static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

/* Scene requested by the current background, or -1. */
static int selected(const char *link) {
    char to[PATH_MAX];
    ssize_t n = readlink(link, to, sizeof to - 1);
    if (n < 0) return -1;
    to[n] = 0;
    return scene_from_background(to);
}

static pid_t spawn(char *self, int scene) {
    pid_t p = fork();
    if (p == 0) {
        /* Inherits the blocked signals: nothing is lost until the child opens its signalfd. */
        execl(self, "cosmos-render", "--run", "--scene", scene_name((enum scene_kind)scene), (char *)NULL);
        _exit(127);
    }
    return p;
}

static int supervise(void) {
    const char *rt = getenv("XDG_RUNTIME_DIR"), *home = getenv("HOME"), *env = getenv("COSMOS_STATE");
    if (!rt || !home) { fprintf(stderr, "cosmos: XDG_RUNTIME_DIR and HOME are required\n"); return 1; }
    char dir[PATH_MAX], lock[PATH_MAX], link[PATH_MAX + 16], self[PATH_MAX], cfgdir[PATH_MAX];
    snprintf(dir, sizeof dir, "%s/cosmos", rt);
    mkdir(dir, 0700);
    snprintf(lock, sizeof lock, "%s/cosmos/lock", rt);
    int lfd = open(lock, O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    if (lfd < 0 || flock(lfd, LOCK_EX | LOCK_NB) < 0) { fprintf(stderr, "cosmos: an instance is already running\n"); return 0; }

    if (env && *env) snprintf(dir, sizeof dir, "%s", env);
    else snprintf(dir, sizeof dir, "%s/.local/state/omarchy/current", home);
    snprintf(link, sizeof link, "%s/background", dir);
    ssize_t sn = readlink("/proc/self/exe", self, sizeof self - 1);
    if (sn < 0) return 1;
    self[sn] = 0;

    sigset_t set;
    sigemptyset(&set);
    int sigs[] = { SIGTERM, SIGINT, SIGHUP, SIGCHLD, SIGUSR1 };
    for (size_t i = 0; i < 5; i++) sigaddset(&set, sigs[i]);
    sigprocmask(SIG_BLOCK, &set, NULL);
    int sfd = signalfd(-1, &set, SFD_CLOEXEC | SFD_NONBLOCK), ifd = inotify_init1(IN_CLOEXEC | IN_NONBLOCK);
    const uint32_t mask = IN_CREATE | IN_MOVED_TO | IN_DELETE | IN_CLOSE_WRITE;
    int w_state = inotify_add_watch(ifd, dir, mask);
    snprintf(cfgdir, sizeof cfgdir, "%s", config_path());
    int w_cfg = inotify_add_watch(ifd, dirname(cfgdir), mask);

    struct config cfg;
    config_defaults(&cfg);
    config_load(&cfg, config_path());
    pid_t child = 0;
    double born = 0, retry = 0, check = 0, backoff = 1;
    bool quit = false, stopping = false;
    int running = -1;
    for (;;) {
        double t = now();
        bool battery = cfg.on_battery == BAT_STATIC && on_battery_power();
        int scene = selected(link);
        bool want = !quit && cfg.quality != Q_STATIC && !battery && scene >= 0;
        if (want && !child && t >= retry) {
            child = spawn(self, scene);
            running = scene;
            born = t;
            stopping = false;
        } else if ((!want || scene != running) && child > 0 && !stopping) {
            kill(child, SIGTERM);        /* the renderer fades out before exiting */
            stopping = true;
            check = t + 5;
        } else if (stopping && child > 0 && t > check) kill(child, SIGKILL);
        if (quit && !child) return 0;

        /* Idle with nothing to watch: sleep until the next event. */
        int ms = stopping ? 500 : want && !child ? (int)((retry - t) * 1000) + 10 : cfg.on_battery == BAT_STATIC ? 5000 : -1;
        if (w_state < 0) ms = 5000;
        struct pollfd p[2] = { { sfd, POLLIN, 0 }, { ifd, POLLIN, 0 } };
        poll(p, 2, ms);
        if (w_state < 0) w_state = inotify_add_watch(ifd, dir, mask);

        char buf[4096] __attribute__((aligned(__alignof__(struct inotify_event))));
        ssize_t n;
        bool reload = false;
        while ((n = read(ifd, buf, sizeof buf)) > 0) {
            for (char *q = buf; q < buf + n;) {
                struct inotify_event *e = (struct inotify_event *)(void *)q;
                if (e->mask & IN_IGNORED && e->wd == w_state) w_state = -1;
                if (e->wd == w_cfg && e->len && !strcmp(e->name, "cosmos.conf")) reload = true;
                q += sizeof *e + e->len;
            }
        }
        struct signalfd_siginfo si;
        while (read(sfd, &si, sizeof si) == sizeof si) {
            if (si.ssi_signo == SIGTERM || si.ssi_signo == SIGINT) quit = true;
            else if (si.ssi_signo == SIGHUP) reload = true;
            else if (si.ssi_signo == SIGUSR1 && child > 0) kill(child, SIGUSR1);
            else if (si.ssi_signo == SIGCHLD) {
                int st;
                pid_t dead;
                while ((dead = waitpid(-1, &st, WNOHANG)) > 0) {
                    if (dead != child) continue;
                    child = 0;
                    t = now();
                    int code = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
                    if (stopping || code == RENDER_RESTART) { retry = 0; backoff = 1; }
                    else {
                        /* Failed: wait longer each time. The still stays visible underneath. */
                        if (t - born > 60) backoff = 1;
                        retry = t + backoff;
                        fprintf(stderr, "cosmos: renderer exited (%d), retrying in %.0f s\n", code, backoff);
                        backoff = backoff * 2 > 300 ? 300 : backoff * 2;
                    }
                    stopping = false;
                }
            }
        }
        if (reload) {
            config_defaults(&cfg);
            config_load(&cfg, config_path());
            retry = 0;
            if (child > 0 && !stopping) kill(child, SIGHUP);
        } else if (p[1].revents) {
            struct timespec d = { 0, 60000000 };   /* ln -nsf deletes and recreates: let it settle */
            nanosleep(&d, NULL);
        }
    }
}

static int usage(int rc) {
    fprintf(rc ? stderr : stdout,
            "usage: cosmos-engine --daemon | --run [--scene SCENE]\n"
            "       cosmos-engine --frames N [--size WxH] [--fps N] [--time S] [--cycle S] [--event 0-3 --event-time S] [--scene SCENE]\n"
            "       cosmos-engine --bench N  [--size WxH] [--scene SCENE]\n"
            "scenes: magnetar blackhole helix sombrero\n");
    return rc;
}

int main(int argc, char **argv) {
    enum { DAEMON = 1, RUN, FRAMES, BENCH, SIZE, FPS, TIME, CYC, EVENT, EVTIME, SCENE, HELP, VER };
    static const struct option opts[] = {
        { "daemon", 0, 0, DAEMON }, { "run", 0, 0, RUN }, { "frames", 1, 0, FRAMES }, { "bench", 1, 0, BENCH },
        { "size", 1, 0, SIZE }, { "fps", 1, 0, FPS }, { "time", 1, 0, TIME }, { "cycle", 1, 0, CYC },
        { "event", 1, 0, EVENT }, { "event-time", 1, 0, EVTIME }, { "scene", 1, 0, SCENE }, { "help", 0, 0, HELP }, { "version", 0, 0, VER }, { 0 } };
    struct offscreen o = { .w = 1920, .h = 1080, .fps = 30, .event = -1, .cycle = 7200 };
    int c, mode = 0;
    while ((c = getopt_long(argc, argv, "h", opts, NULL)) != -1) switch (c) {
        case DAEMON: case RUN: mode = c; break;
        case FRAMES: case BENCH: mode = c; o.frames = atoi(optarg); o.bench = c == BENCH; break;
        case SIZE: if (sscanf(optarg, "%dx%d", &o.w, &o.h) != 2 || o.w < 16 || o.h < 16 || o.w > 16384 || o.h > 16384) return usage(2); break;
        case FPS: o.fps = atoi(optarg); if (o.fps < 1) return usage(2); break;
        case TIME: o.time = atof(optarg); break;
        case CYC: o.cycle = atof(optarg); if (o.cycle < 5) return usage(2); break;
        case EVENT: o.event = atoi(optarg); break;
        case EVTIME: o.event_time = atof(optarg); break;
        case SCENE:
            o.scene = -1;
            for (int k = 0; k < SC_COUNT; k++) if (!strcmp(optarg, scene_name((enum scene_kind)k))) o.scene = k;
            if (o.scene < 0) return usage(2);
            break;
        case VER: puts("cosmos-engine 3.0.0"); return 0;
        case HELP: case 'h': return usage(0);
        default: return usage(2);
    }
    if (mode == DAEMON) return supervise();
    if (mode == RUN) return render_run(o.scene);
    if (!mode || o.frames < 1) return usage(2);
    struct config cfg;
    config_defaults(&cfg);
    if (getenv("COSMOS_CONFIG")) config_load(&cfg, config_path());
    return offscreen_run(&cfg, &o);
}
