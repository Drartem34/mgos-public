// kosd — OSD для kiosk: гучність / яскравість екрана / підсвітка клавіатури.
// Не демон: кожне натискання клавіші запускає `kosd <тип> <дія>`, він змінює значення і показує плашку.
// Перший запуск стає «екземпляром» (ловить повідомлення на абстрактному сокеті), наступні лише шлють йому
// нове значення і одразу виходять. Через ~1.2 с після останньої зміни плашка ховається і процес завершується.
// Малювання — програмно у wl_shm (2 буфери по ~40 КБ), без GTK/cairo/шрифтів. Простій = 0 CPU (poll без таймерів).
//
//   kosd vol up|down|mute     kosd bri up|down|upf|downf     kosd kbd up|down
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <dirent.h>
#include <time.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <wayland-client.h>
#include "wlr-layer-shell.h"
#include "xdg-shell.h"

extern char **environ;

#define BW 236            // ширина тіла плашки
#define FIL 12            // «вигин» біля країв екрана (плашка вливається в верхню межу)
#define W (BW + 2 * FIL)
#define H 38
#define R 15              // радіус нижніх кутів
#define HOLD_MS 1200
#define IN_MS 420
#define OUT_MS 200

enum { K_VOL, K_BRI, K_KBD };

// ───────────── значення ─────────────
static int run_wait(char *const argv[]) {
    pid_t p;
    if (posix_spawnp(&p, argv[0], NULL, NULL, argv, environ)) return -1;
    int st; waitpid(p, &st, 0); return st;
}

// запускає програму без shell і читає її stdout (до sz-1 байт); stderr → /dev/null
static int run_read(char *const argv[], char *out, size_t sz) {
    int pp[2]; out[0] = 0;
    if (pipe2(pp, O_CLOEXEC)) return -1;
    posix_spawn_file_actions_t fa; posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_adddup2(&fa, pp[1], 1);
    posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", O_WRONLY, 0);
    pid_t p; int rc = posix_spawnp(&p, argv[0], &fa, NULL, argv, environ);
    posix_spawn_file_actions_destroy(&fa); close(pp[1]);
    if (rc) { close(pp[0]); return -1; }
    size_t n = 0; ssize_t r;
    while (n < sz - 1 && (r = read(pp[0], out + n, sz - 1 - n)) != 0) { if (r < 0) { if (errno == EINTR) continue; break; } n += r; }
    out[n] = 0; close(pp[0]);
    int st; waitpid(p, &st, 0); return 0;
}

// запит до сокета Hyprland напряму (як hyprctl, але без зайвого процесу); "" — якщо не вийшло
static void hypr_request(const char *req, char *out, size_t sz) {
    out[0] = 0;
    const char *xdg = getenv("XDG_RUNTIME_DIR"), *sig = getenv("HYPRLAND_INSTANCE_SIGNATURE");
    if (!xdg || !sig) return;
    struct sockaddr_un a; memset(&a, 0, sizeof a); a.sun_family = AF_UNIX;
    if (snprintf(a.sun_path, sizeof a.sun_path, "%s/hypr/%s/.socket.sock", xdg, sig) >= (int)sizeof a.sun_path) return;
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0); if (fd < 0) return;
    struct timeval tv = { 0, 300000 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv); setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    if (connect(fd, (struct sockaddr *)&a, sizeof a) || write(fd, req, strlen(req)) != (ssize_t)strlen(req)) { close(fd); return; }
    size_t n = 0; ssize_t r;
    while (n < sz - 1 && (r = read(fd, out + n, sz - 1 - n)) > 0) n += r;
    out[n] = 0; close(fd);
}

static int read_int(const char *path) {
    int fd = open(path, O_RDONLY); if (fd < 0) return -1;
    char b[32]; int n = read(fd, b, sizeof b - 1); close(fd);
    if (n <= 0) return -1; b[n] = 0; return atoi(b);
}
static int write_int(const char *path, int v) {
    int fd = open(path, O_WRONLY); if (fd < 0) return -1;
    char b[32]; int n = snprintf(b, sizeof b, "%d", v);
    int r = write(fd, b, n); close(fd); return r == n ? 0 : -1;
}

// sysfs-пристрій: бере перший каталог у dir
static int first_dev(const char *dir, const char *prefer, char *out, size_t sz) {
    DIR *d = opendir(dir); if (!d) return -1;
    struct dirent *e; int ok = -1;
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        if (prefer && !strstr(e->d_name, prefer)) continue;
        snprintf(out, sz, "%s/%s", dir, e->d_name); ok = 0; break;
    }
    closedir(d); return ok;
}

static int step_dev(const char *devdir, int dir, int pct, int minv, int *percent) {
    char pb[300], pm[300];
    snprintf(pb, sizeof pb, "%s/brightness", devdir);
    snprintf(pm, sizeof pm, "%s/max_brightness", devdir);
    int max = read_int(pm), cur = read_int(pb);
    if (max <= 0 || cur < 0) return -1;
    int st = max * pct / 100; if (st < 1) st = 1;
    int nv = cur + dir * st;
    if (nv > max) nv = max;
    if (nv < minv) nv = minv;
    if (write_int(pb, nv)) return -1;
    *percent = (int)((nv * 100.0) / max + 0.5);
    return 0;
}

static int do_action(int kind, const char *act, int *pct, int *muted) {
    *muted = 0;
    if (kind == K_VOL) {
        if (!strcmp(act, "up")) { char *a[] = {"wpctl","set-volume","-l","1.0","@DEFAULT_AUDIO_SINK@","5%+",NULL}; run_wait(a); }
        else if (!strcmp(act, "down")) { char *a[] = {"wpctl","set-volume","@DEFAULT_AUDIO_SINK@","5%-",NULL}; run_wait(a); }
        else if (!strcmp(act, "mute")) { char *a[] = {"wpctl","set-mute","@DEFAULT_AUDIO_SINK@","toggle",NULL}; run_wait(a); }
        char *g[] = {"wpctl","get-volume","@DEFAULT_AUDIO_SINK@",NULL};
        char b[96]; if (run_read(g, b, sizeof b)) return -1;
        double v; if (sscanf(b, "Volume: %lf", &v) != 1) return -1;
        *pct = (int)(v * 100 + 0.5); *muted = strstr(b, "MUTED") != NULL; return 0;
    }
    char dev[256];
    if (kind == K_BRI) {
        if (first_dev("/sys/class/backlight", NULL, dev, sizeof dev)) return -1;
        int fine = act[strlen(act) - 1] == 'f';
        int dir = act[0] == 'u' ? 1 : -1;
        int minv = 1;
        char pm[300]; snprintf(pm, sizeof pm, "%s/max_brightness", dev);
        int m = read_int(pm); if (m > 0 && !fine) minv = m / 100 > 0 ? m / 100 : 1;
        return step_dev(dev, dir, fine ? 1 : 5, minv, pct);
    }
    // клавіатура: рівні 0..max (Samsung: 0–3), крок = один рівень
    if (first_dev("/sys/class/leds", "kbd_backlight", dev, sizeof dev)) return -1;
    char pb[300], pm[300]; snprintf(pb, sizeof pb, "%s/brightness", dev); snprintf(pm, sizeof pm, "%s/max_brightness", dev);
    int mx = read_int(pm), cur = read_int(pb); if (mx <= 0 || cur < 0) return -1;
    int nv = cur + (act[0] == 'u' ? 1 : -1); if (nv > mx) nv = mx; if (nv < 0) nv = 0;
    if (write_int(pb, nv)) return -1;
    *pct = nv * 100 / mx; return 0;
}

// ───────────── малювання ─────────────
static inline float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static inline float cov(float d) { return clampf(0.5f - d, 0, 1); }       // signed distance → покриття
static float sd_rbox(float px, float py, float cx, float cy, float hx, float hy, float r) {
    float qx = fabsf(px - cx) - hx + r, qy = fabsf(py - cy) - hy + r;
    float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
    return sqrtf(ox * ox + oy * oy) + fminf(fmaxf(qx, qy), 0) - r;
}
static float sd_seg(float px, float py, float ax, float ay, float bx, float by) {
    float pax = px - ax, pay = py - ay, bax = bx - ax, bay = by - ay;
    float h = clampf((pax * bax + pay * bay) / (bax * bax + bay * bay), 0, 1);
    float dx = pax - bax * h, dy = pay - bay * h; return sqrtf(dx * dx + dy * dy);
}

static float icon_cov(int kind, float level, int muted, float x, float y) {   // x,y відносно центру значка
    float c = 0;
    if (kind == K_BRI) {                                   // сонце
        c = cov(sqrtf(x * x + y * y) - 3.2f);
        for (int i = 0; i < 8; i++) {
            float a = i * 0.785398f, ca = cosf(a), sa = sinf(a);
            c = fmaxf(c, cov(sd_seg(x, y, ca * 5.6f, sa * 5.6f, ca * 7.4f, sa * 7.4f) - 0.55f));
        }
    } else if (kind == K_VOL) {                            // динамік
        c = cov(sd_rbox(x, y, -5.5f, 0, 1.8f, 2.4f, 0.4f));
        c = fmaxf(c, cov(sd_seg(x, y, -4.2f, -2.2f, -0.3f, -5.2f) - 0.6f));
        c = fmaxf(c, cov(sd_seg(x, y, -4.2f, 2.2f, -0.3f, 5.2f) - 0.6f));
        c = fmaxf(c, cov(sd_seg(x, y, -0.3f, -5.2f, -0.3f, 5.2f) - 0.6f));
        if (muted) {
            c = fmaxf(c, cov(sd_seg(x, y, 3.0f, -3.0f, 8.0f, 3.0f) - 0.6f));
            c = fmaxf(c, cov(sd_seg(x, y, 3.0f, 3.0f, 8.0f, -3.0f) - 0.6f));
        } else {
            float r = sqrtf((x - 0.5f) * (x - 0.5f) + y * y);
            float ang = fabsf(atan2f(y, x - 0.5f));
            if (ang < 0.8f && level > 0.0f) c = fmaxf(c, cov(fabsf(r - 4.4f) - 0.55f));
            if (ang < 0.8f && level > 0.4f) c = fmaxf(c, cov(fabsf(r - 7.4f) - 0.55f));
        }
    } else {                                               // клавіатура
        float ring = fabsf(sd_rbox(x, y, 0, 0, 8, 4.8f, 1.8f)) - 0.55f;
        c = cov(ring);
        for (int i = -2; i <= 2; i++) c = fmaxf(c, cov(sqrtf((x - i * 2.6f) * (x - i * 2.6f) + (y + 1.5f) * (y + 1.5f)) - 0.6f));
        c = fmaxf(c, cov(sd_seg(x, y, -3.8f, 1.6f, 3.8f, 1.6f) - 0.55f));
    }
    return c;
}

static void draw(uint32_t *px, int kind, int pct, int muted, float s) {
    float lvl = muted ? 0 : pct / 100.0f; if (lvl > 1) lvl = 1;
    const float tx0 = FIL + 40, tx1 = FIL + BW - 20, ty = 17.0f, th = 3.2f;   // доріжка
    const float ix = FIL + 22, iy = 17.0f;                                    // значок
    // «розкриття» як у macOS: з малої пілюлі зверху — до повної плашки (s>1 — пружний переліт)
    float bw = 64 + (BW - 64) * s, bh = 14 + (H - 14) * s;
    if (bw > BW) bw = BW; if (bh > H) bh = H;
    float xl = W / 2.0f - bw / 2, xr = W / 2.0f + bw / 2;
    float rr = fminf(R, bh * 0.5f), fr = FIL * clampf(s * 1.4f, 0, 1);
    float ca = clampf((s - 0.55f) / 0.4f, 0, 1);                              // вміст проявляється наприкінці
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        float fx = x + 0.5f, fy = y + 0.5f;
        float a = cov(sd_rbox(fx, fy, W / 2.0f, bh / 2.0f - rr, bw / 2.0f, bh / 2.0f + rr, rr));
        if (fr > 0.5f) {                                                      // вигини, що вливають плашку в верхній край
            if (fx < xl && fx > xl - fr && fy < fr) a = fmaxf(a, clampf(sqrtf((fx - xl + fr) * (fx - xl + fr) + (fy - fr) * (fy - fr)) - fr + 0.5f, 0, 1));
            if (fx > xr && fx < xr + fr && fy < fr) a = fmaxf(a, clampf(sqrtf((fx - xr - fr) * (fx - xr - fr) + (fy - fr) * (fy - fr)) - fr + 0.5f, 0, 1));
        }
        float g = 0;
        if (ca > 0) {
            float v = icon_cov(kind, lvl, muted, fx - ix, fy - iy);
            float tr = cov(sd_rbox(fx, fy, (tx0 + tx1) / 2, ty, (tx1 - tx0) / 2, th / 2, th / 2));
            float fe = tx0 + (tx1 - tx0) * lvl;
            float fl = lvl > 0 ? cov(sd_rbox(fx, fy, (tx0 + fe) / 2, ty, (fe - tx0) / 2, th / 2, th / 2)) : 0;
            g = fmaxf(v, fmaxf(tr * 0.22f, fl)) * ca;
        }
        uint32_t c = (uint32_t)(g * 255 + 0.5f), al = (uint32_t)(a * 255 + 0.5f);
        uint32_t cc = c * al / 255;                                           // premultiplied ARGB
        px[y * W + x] = (al << 24) | (cc << 16) | (cc << 8) | cc;
    }
}

// ───────────── Wayland ─────────────
static struct wl_compositor *comp; static struct wl_shm *shm; static struct zwlr_layer_shell_v1 *lsh;
static struct wl_surface *surf; static struct zwlr_layer_surface_v1 *lsurf;
static struct wl_buffer *buf[2]; static int busy[2]; static uint32_t *pix[2];
static int configured, closed_;

static void reg_global(void *d, struct wl_registry *r, uint32_t name, const char *iface, uint32_t ver) {
    (void)d;
    if (!strcmp(iface, "wl_compositor")) comp = wl_registry_bind(r, name, &wl_compositor_interface, 4);
    else if (!strcmp(iface, "wl_shm")) shm = wl_registry_bind(r, name, &wl_shm_interface, 1);
    else if (!strcmp(iface, "zwlr_layer_shell_v1")) lsh = wl_registry_bind(r, name, &zwlr_layer_shell_v1_interface, ver < 4 ? ver : 4);
}
static void reg_rm(void *d, struct wl_registry *r, uint32_t n) { (void)d; (void)r; (void)n; }
static const struct wl_registry_listener reg_l = { reg_global, reg_rm };
static void ls_conf(void *d, struct zwlr_layer_surface_v1 *s, uint32_t serial, uint32_t w, uint32_t h) {
    (void)d; (void)w; (void)h; zwlr_layer_surface_v1_ack_configure(s, serial); configured = 1;
}
static void ls_closed(void *d, struct zwlr_layer_surface_v1 *s) { (void)d; (void)s; closed_ = 1; }
static const struct zwlr_layer_surface_v1_listener ls_l = { ls_conf, ls_closed };
static void b_rel(void *d, struct wl_buffer *b) { (void)b; *(int *)d = 0; }
static const struct wl_buffer_listener b_l = { b_rel };
// кадри за vsync: наступний кадр малюємо лише після wl_surface_frame (без poll 14 мс)
static int frame_ready = 1; static struct wl_callback *fcb;
static void fr_done(void *d, struct wl_callback *cb, uint32_t t) { (void)d; (void)t; wl_callback_destroy(cb); if (fcb == cb) fcb = NULL; frame_ready = 1; }
static const struct wl_callback_listener fr_l = { fr_done };

static double now_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static float ease(float t) { t = clampf(t, 0, 1); return t * t * t * (t * (6 * t - 15) + 10); }   // smootherstep
static float spring(float t) { t = clampf(t, 0, 1); return t >= 1 ? 1 : 1 - expf(-8.0f * t) * cosf(8.5f * t); }   // пружина з легким переліотом

static int abstract_addr(struct sockaddr_un *a) {
    memset(a, 0, sizeof *a); a->sun_family = AF_UNIX;
    int n = snprintf(a->sun_path + 1, sizeof a->sun_path - 1, "kosd.%u", (unsigned)getuid());
    return offsetof(struct sockaddr_un, sun_path) + 1 + n;
}

// забирає всі повідомлення з сокета; приймає лише від свого користувача (абстрактний сокет не має прав доступу).
// Повертає кількість прийнятих.
static int recv_msgs(int us, int *kk, int *pp, int *mm) {
    int got = 0;
    for (;;) {
        char b[64]; union { struct cmsghdr h; char buf[CMSG_SPACE(sizeof(struct ucred))]; } cm;
        struct iovec io = { b, sizeof b - 1 };
        struct msghdr mh = { .msg_iov = &io, .msg_iovlen = 1, .msg_control = cm.buf, .msg_controllen = sizeof cm.buf };
        ssize_t r = recvmsg(us, &mh, MSG_DONTWAIT);
        if (r < 0) { if (errno == EINTR) continue; break; }
        struct cmsghdr *c = CMSG_FIRSTHDR(&mh); struct ucred cr;
        if (!c || c->cmsg_level != SOL_SOCKET || c->cmsg_type != SCM_CREDENTIALS) continue;
        memcpy(&cr, CMSG_DATA(c), sizeof cr);
        if (cr.uid != getuid()) continue;
        b[r] = 0; int k, p, m;
        if (sscanf(b, "%d %d %d", &k, &p, &m) != 3 || k < K_VOL || k > K_KBD) continue;
        *kk = k; *pp = p < 0 ? 0 : p > 100 ? 100 : p; *mm = !!m; got++;
    }
    return got;
}

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "kosd vol|bri|kbd дія\n"); return 2; }
    int kind = !strcmp(argv[1], "vol") ? K_VOL : !strcmp(argv[1], "bri") ? K_BRI : !strcmp(argv[1], "kbd") ? K_KBD : -1;
    if (kind < 0) return 2;
    int pct, muted;
    if (do_action(kind, argv[2], &pct, &muted)) return 1;

    // вже є екземпляр → передаємо йому значення
    struct sockaddr_un sa; int sl = abstract_addr(&sa);
    int us = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0); if (us < 0) return 1;
    char msg[32]; int ml = snprintf(msg, sizeof msg, "%d %d %d", kind, pct, muted);
    // або передаємо значення живому екземпляру, або стаємо ним самі. Якщо хтось інший саме зайняв адресу
    // (або старий екземпляр саме закривається) — пробуємо ще раз, а не губимо натискання.
    { int one = 1; setsockopt(us, SOL_SOCKET, SO_PASSCRED, &one, sizeof one); }   // до bind — щоб жодне повідомлення не прийшло без підпису
    for (int i = 0;; i++) {
        if (sendto(us, msg, ml, 0, (struct sockaddr *)&sa, sl) == ml) return 0;
        if (!bind(us, (struct sockaddr *)&sa, sl)) break;
        if (i == 20) return 1;
        usleep(10000);
    }

    struct wl_display *dpy = wl_display_connect(NULL); if (!dpy) return 1;
    struct wl_registry *reg = wl_display_get_registry(dpy);
    wl_registry_add_listener(reg, &reg_l, NULL); wl_display_roundtrip(dpy);
    if (!comp || !shm || !lsh) return 1;

    // пам'ять: 2 буфери в одному пулі
    int bsz = W * H * 4;
    int fd = memfd_create("kosd", MFD_CLOEXEC); if (fd < 0 || ftruncate(fd, bsz * 2)) return 1;
    uint8_t *mem = mmap(NULL, bsz * 2, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, bsz * 2);
    for (int i = 0; i < 2; i++) {
        pix[i] = (uint32_t *)(mem + i * bsz);
        buf[i] = wl_shm_pool_create_buffer(pool, i * bsz, W, H, W * 4, WL_SHM_FORMAT_ARGB8888);
        wl_buffer_add_listener(buf[i], &b_l, &busy[i]);
    }
    wl_shm_pool_destroy(pool); close(fd);

    surf = wl_compositor_create_surface(comp);
    struct wl_region *empty = wl_compositor_create_region(comp);   // клік наскрізь
    wl_surface_set_input_region(surf, empty); wl_region_destroy(empty);
    lsurf = zwlr_layer_shell_v1_get_layer_surface(lsh, surf, NULL, ZWLR_LAYER_SHELL_V1_LAYER_TOP, "kosd");
    zwlr_layer_surface_v1_add_listener(lsurf, &ls_l, NULL);
    zwlr_layer_surface_v1_set_size(lsurf, W, H);
    zwlr_layer_surface_v1_set_anchor(lsurf, ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP);
    zwlr_layer_surface_v1_set_exclusive_zone(lsurf, -1);
    zwlr_layer_surface_v1_set_keyboard_interactivity(lsurf, 0);
    zwlr_layer_surface_v1_set_margin(lsurf, -H, 0, 0, 0);
    wl_surface_commit(surf);
    while (!configured && !closed_ && wl_display_dispatch(dpy) >= 0) {}
    if (closed_) return 1;

    // якщо waybar видно (немає fullscreen) — плашка виїжджає з-під нього; інакше — від верху екрана
    int top = 0;
    { const char *e = getenv("KOSD_BAR"); int bar = e ? atoi(e) : 30;
      char b[1024]; hypr_request("j/activeworkspace", b, sizeof b);
      if (!b[0]) { char *a[] = {"hyprctl","-j","activeworkspace",NULL}; run_read(a, b, sizeof b); }   // запасний шлях
      const char *h = strstr(b, "\"hasfullscreen\":"); int fs = 0;
      if (h) { h += 16; while (*h == ' ') h++; fs = *h == 't'; }
      top = fs ? 0 : bar; }
    zwlr_layer_surface_v1_set_margin(lsurf, top, 0, 0, 0);
    int cur = 0, kk = kind, pp = pct, mm = muted;
    double t0 = now_ms(), hold_until = t0 + HOLD_MS;
    float vis = 0; int phase = 0;                                  // 0 — виїзд, 1 — утримання, 2 — заїзд
    double ph_start = t0, ph_from = 0;
    int dirty = 1;

    for (;;) {
        double t = now_ms();
        if (phase == 0) { vis = ph_from + (1 - ph_from) * spring((t - ph_start) / IN_MS); if (t - ph_start >= IN_MS) { vis = 1; phase = 1; } }
        else if (phase == 2) {
            vis = ph_from * (1 - ease((t - ph_start) / OUT_MS));
            if (t - ph_start >= OUT_MS) {
                // останній шанс: натискання, що прилетіло в цей момент, не губимо — показуємо плашку знову
                if (!recv_msgs(us, &kk, &pp, &mm)) { close(us); break; }   // закрили сокет одразу → наступний kosd стане новим екземпляром
                dirty = 1; hold_until = t + HOLD_MS; phase = 0; ph_start = t; ph_from = 0; vis = 0;
            }
        }
        else if (t >= hold_until) { phase = 2; ph_start = t; ph_from = 1; }

        if (phase != 1) dirty = 1;                                  // анімація → перемалювати кадр
        if (dirty && frame_ready) {                                // малюємо лише коли композитор готовий до кадру
            if (busy[cur]) cur ^= 1;
            if (!busy[cur]) {
                draw(pix[cur], kk, pp, mm, vis); wl_surface_attach(surf, buf[cur], 0, 0); wl_surface_damage_buffer(surf, 0, 0, W, H); busy[cur] = 1; dirty = 0;
                fcb = wl_surface_frame(surf); wl_callback_add_listener(fcb, &fr_l, NULL); frame_ready = 0;
                wl_surface_commit(surf);
            }
        }
        wl_display_flush(dpy);

        int animating = phase != 1;
        int to = animating ? (frame_ready ? 4 : 100) : (int)(hold_until - now_ms()); if (to < 0) to = 0;   // 100 мс — запас, якщо кадр не прийде
        while (wl_display_prepare_read(dpy) != 0) wl_display_dispatch_pending(dpy);
        struct pollfd pf[2] = {{wl_display_get_fd(dpy), POLLIN, 0}, {us, POLLIN, 0}};
        int n = poll(pf, 2, animating ? to : (to > 0 ? to : 1));
        if (n == 0 && !frame_ready) { if (fcb) { wl_callback_destroy(fcb); fcb = NULL; } frame_ready = 1; }
        if (n > 0 && (pf[0].revents & POLLIN)) { wl_display_read_events(dpy); wl_display_dispatch_pending(dpy); } else wl_display_cancel_read(dpy);
        if (closed_) break;
        if (n > 0 && (pf[1].revents & POLLIN)) {
            if (recv_msgs(us, &kk, &pp, &mm)) {
                dirty = 1;
                double tn = now_ms(); hold_until = tn + HOLD_MS;
                if (phase == 2) { phase = 0; ph_start = tn; ph_from = vis; }
            }
        }
        if (!animating && !dirty && n <= 0 && now_ms() < hold_until) continue;   // нічого не змінилось
    }
    wl_display_flush(dpy);
    return 0;
}
