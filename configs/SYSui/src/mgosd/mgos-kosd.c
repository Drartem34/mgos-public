// mgos-kosd — «Нове OSD (Beta)» для mgOS у стилі kiosk-kosd: чорна плашка з вигинами зверху ПОВЕРХ topbar
// (layer OVERLAY, y=0), пружне розкриття. Гучність / яскравість екрана / підсвітка клавіатури.
// Не демон і сам нічого не змінює — лише показує значення, яке йому дали SYSui (volume_osd/brightness_osd
// викликають його, коли в Налаштуваннях → «OSD і сповіщення» увімкнено «Нове OSD (Beta)»):
//
//   mgos-kosd vol|bri|kbd <відсотки 0..100> [muted 0|1] [light 0|1]
//
// Перший запуск стає «екземпляром» (абстрактний сокет), наступні лише шлють значення й виходять; через ~1.2 с
// плашка ховається і процес завершується. Малювання програмне у wl_shm, без GTK/cairo/шрифтів; простій = 0 CPU.
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <time.h>
#include <unistd.h>
#include <stddef.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <wayland-client.h>
#include "wlr-layer-shell.h"
#include "xdg-shell.h"

#define BW 260            // ширина тіла плашки (гучність/яскравість/підсвітка)
#define BWT 340           // ширина тіла плашки треку (найширша → розмір поверхні)
#define FIL 12            // «вигин» біля країв екрана (плашка вливається в верхню межу)
#define W (BWT + 2 * FIL)
#define H 44              // трохи вище за topbar (42), щоб повністю його закрити
#define TX0 (FIL + 44)    // початок тексту треку в координатах плашки
#define TW (BWT - 44 - 18)// ширина області тексту
#define TBASE 24.5f       // базова лінія тексту
#define R 16              // радіус нижніх кутів
#define HOLD_MS 1200
#define IN_MS 420
#define OUT_MS 200

enum { K_VOL, K_BRI, K_KBD, K_TRK };

// ───────────── малювання ─────────────
static inline float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static inline float cov(float d) { return clampf(0.5f - d, 0, 1); }
#include "mgos-trk.h"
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

// light=0: чорна плашка, світлі значки; light=1: біла плашка, темні значки
// трикутник (a,b,c) з будь-яким обходом: signed distance (>0 — зовні)
static float sd_tri(float x, float y, float ax, float ay, float bx, float by, float cx, float cy) {
    float o = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax); o = o < 0 ? -1.0f : 1.0f;
    const float v[4][2] = { {ax, ay}, {bx, by}, {cx, cy}, {ax, ay} }; float d = -1e9f;
    for (int i = 0; i < 3; i++) {
        float ex = v[i + 1][0] - v[i][0], ey = v[i + 1][1] - v[i][1];
        float e = -o * (ex * (y - v[i][1]) - ey * (x - v[i][0])) / sqrtf(ex * ex + ey * ey); if (e > d) d = e;
    }
    return d;
}
// ⏭ (0), ⏮ (1), ⏯ (2); x,y відносно центру значка
static float trk_icon(int v, float x, float y) {
    if (v == 1) x = -x;
    if (v == 2) return fmaxf(cov(sd_tri(x, y, -7, -5.2f, -7, 5.2f, 0.5f, 0) - 0.4f),
                       fmaxf(cov(sd_rbox(x, y, 3.8f, 0, 1.0f, 5.0f, 0.5f)), cov(sd_rbox(x, y, 7.4f, 0, 1.0f, 5.0f, 0.5f))));
    return fmaxf(cov(sd_tri(x, y, -7, -5.5f, -7, 5.5f, 2.2f, 0) - 0.4f), cov(sd_rbox(x, y, 5.2f, 0, 1.1f, 5.4f, 0.5f)));
}

static void draw(uint32_t *px, int kind, int pct, int muted, int light, float s) {
    float lvl = muted ? 0 : pct / 100.0f; if (lvl > 1) lvl = 1;
    const float bg = light ? 246.f : 0.f, fg = light ? 26.f : 255.f;
    const int bwk = kind == K_TRK ? BWT : BW, LW = bwk + 2 * FIL, ox = (W - LW) / 2;   // тіло плашки по центру буфера
    const float tx0 = FIL + 44, tx1 = FIL + bwk - 22, ty = 20.0f, th = 3.4f;  // доріжка
    const float ix = FIL + 24, iy = 20.0f;                                    // значок
    memset(px, 0, (size_t)W * H * 4);
    float bw = 64 + (bwk - 64) * s, bh = 14 + (H - 14) * s;
    if (bw > bwk) bw = bwk; if (bh > H) bh = H;
    float xl = LW / 2.0f - bw / 2, xr = LW / 2.0f + bw / 2;
    float rr = fminf(R, bh * 0.5f), fr = FIL * clampf(s * 1.4f, 0, 1);
    float ca = clampf((s - 0.55f) / 0.4f, 0, 1);                              // вміст проявляється наприкінці
    for (int y = 0; y < H; y++) for (int x = 0; x < LW; x++) {
        float fx = x + 0.5f, fy = y + 0.5f;
        float a = cov(sd_rbox(fx, fy, LW / 2.0f, bh / 2.0f - rr, bw / 2.0f, bh / 2.0f + rr, rr));
        if (fr > 0.5f) {                                                      // вигини, що вливають плашку в верхній край
            if (fx < xl && fx > xl - fr && fy < fr) a = fmaxf(a, clampf(sqrtf((fx - xl + fr) * (fx - xl + fr) + (fy - fr) * (fy - fr)) - fr + 0.5f, 0, 1));
            if (fx > xr && fx < xr + fr && fy < fr) a = fmaxf(a, clampf(sqrtf((fx - xr - fr) * (fx - xr - fr) + (fy - fr) * (fy - fr)) - fr + 0.5f, 0, 1));
        }
        float g = 0;
        if (ca > 0 && kind == K_TRK) {
            float v = trk_icon(pct, fx - ix, fy - iy), t = 0; int tx = x - (int)TX0;
            if (tx >= 0 && tx < TW) t = tmask[y * TW + tx] / 255.0f;
            g = fmaxf(v, t) * ca;
        } else if (ca > 0) {
            float v = icon_cov(kind, lvl, muted, fx - ix, fy - iy);
            float tr = cov(sd_rbox(fx, fy, (tx0 + tx1) / 2, ty, (tx1 - tx0) / 2, th / 2, th / 2));
            float fe = tx0 + (tx1 - tx0) * lvl;
            float fl = lvl > 0 ? cov(sd_rbox(fx, fy, (tx0 + fe) / 2, ty, (fe - tx0) / 2, th / 2, th / 2)) : 0;
            g = fmaxf(v, fmaxf(tr * 0.22f, fl)) * ca;
        }
        float col = bg + (fg - bg) * g;
        uint32_t al = (uint32_t)(a * 255 + 0.5f), cc = (uint32_t)(col * a + 0.5f);   // premultiplied ARGB
        px[y * W + x + ox] = (al << 24) | (cc << 16) | (cc << 8) | cc;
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
static int frame_ready = 1; static struct wl_callback *fcb;
static void fr_done(void *d, struct wl_callback *cb, uint32_t t) { (void)d; (void)t; wl_callback_destroy(cb); if (fcb == cb) fcb = NULL; frame_ready = 1; }
static const struct wl_callback_listener fr_l = { fr_done };

static double now_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static float ease(float t) { t = clampf(t, 0, 1); return t * t * t * (t * (6 * t - 15) + 10); }
static float spring(float t) { t = clampf(t, 0, 1); return t >= 1 ? 1 : 1 - expf(-8.0f * t) * cosf(8.5f * t); }

static int abstract_addr(struct sockaddr_un *a) {
    memset(a, 0, sizeof *a); a->sun_family = AF_UNIX;
    int n = snprintf(a->sun_path + 1, sizeof a->sun_path - 1, "mgos-kosd.%u", (unsigned)getuid());
    return offsetof(struct sockaddr_un, sun_path) + 1 + n;
}

// забирає всі повідомлення з сокета; приймає лише від свого користувача (абстрактний сокет не має прав доступу).
// Повертає кількість прийнятих.
static int recv_msgs(int us, int *kk, int *pp, int *mm, int *ll) {
    int got = 0;
    for (;;) {
        char b[300]; union { struct cmsghdr h; char buf[CMSG_SPACE(sizeof(struct ucred))]; } cm;
        struct iovec io = { b, sizeof b - 1 };
        struct msghdr mh = { .msg_iov = &io, .msg_iovlen = 1, .msg_control = cm.buf, .msg_controllen = sizeof cm.buf };
        ssize_t r = recvmsg(us, &mh, MSG_DONTWAIT);
        if (r < 0) { if (errno == EINTR) continue; break; }
        struct cmsghdr *c = CMSG_FIRSTHDR(&mh); struct ucred cr;
        if (!c || c->cmsg_level != SOL_SOCKET || c->cmsg_type != SCM_CREDENTIALS) continue;
        memcpy(&cr, CMSG_DATA(c), sizeof cr);
        if (cr.uid != getuid()) continue;
        b[r] = 0; int k, p, m, l, nn = 0;
        if (sscanf(b, "%d %d %d %d%n", &k, &p, &m, &l, &nn) < 4 || k < K_VOL || k > K_TRK) continue;
        if (k == K_TRK) { const char *t = b + nn; if (*t == ' ') t++; snprintf(gtxt, sizeof gtxt, "%s", t); txt_new = 1; }
        *kk = k; *pp = p < 0 ? 0 : p > 100 ? 100 : p; *mm = !!m; *ll = !!l; got++;
    }
    return got;
}

// «Нове OSD (Beta)» увімкнено в settings.json ("osd_beta": true)?
static int beta_on(void) {
    const char *h = getenv("HOME"); char path[512], b[16384];
    if (!h || snprintf(path, sizeof path, "%s/.config/megumin-os/settings.json", h) >= (int)sizeof path) return 0;
    int fd = open(path, O_RDONLY | O_CLOEXEC); if (fd < 0) return 0;
    ssize_t n = read(fd, b, sizeof b - 1); close(fd); if (n <= 0) return 0;
    b[n] = 0; char *k = strstr(b, "\"osd_beta\""); if (!k) return 0;
    k = strchr(k, ':'); if (!k) return 0;
    for (k++; *k == ' '; k++) {}
    return !strncmp(k, "true", 4);
}
static int theme_light(void) {
    char o[64]; char *a[] = {"gsettings", "get", "org.gnome.desktop.interface", "color-scheme", NULL};
    run_read(a, o, sizeof o); return o[0] && !strstr(o, "prefer-dark");
}

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "mgos-kosd vol|bri|kbd <pct> [muted] [light] | trk next|prev|toggle\n"); return 2; }
    int kind = !strcmp(argv[1], "vol") ? K_VOL : !strcmp(argv[1], "bri") ? K_BRI : !strcmp(argv[1], "kbd") ? K_KBD : !strcmp(argv[1], "trk") ? K_TRK : -1;
    if (kind < 0) return 2;
    int pct = 0, muted = 0, light = 0;
    if (kind == K_TRK) {
        if (!beta_on()) {                                           // Beta вимкнено → стара плашка osd_hub (без dunst)
            const char *h = getenv("HOME"); char sc[512];
            if (!h || snprintf(sc, sizeof sc, "%s/.config/hypr/scripts/media.sh", h) >= (int)sizeof sc) return 1;
            char *a[] = {sc, !strcmp(argv[2], "next") ? "next" : !strcmp(argv[2], "prev") ? "previous" : "play-pause", NULL};
            run_wait(a); return 0;
        }
        if (do_trk(argv[2], &pct, gtxt, sizeof gtxt)) return 1;
        txt_new = 1; light = theme_light();
    } else {
        pct = atoi(argv[2]), muted = argc > 3 ? atoi(argv[3]) : 0, light = argc > 4 ? atoi(argv[4]) : 0;
        pct = pct < 0 ? 0 : pct > 100 ? 100 : pct;
    }
    muted = !!muted; light = !!light;

    struct sockaddr_un sa; int sl = abstract_addr(&sa);
    char msg[300]; int ml = snprintf(msg, sizeof msg, "%d %d %d %d%s%s", kind, pct, muted, light, kind == K_TRK ? " " : "", kind == K_TRK ? gtxt : "");
    if (ml >= (int)sizeof msg) ml = sizeof msg - 1;
    // або стаємо екземпляром, або передаємо значення живому. Якщо хтось інший саме зайняв адресу
    // (або старий екземпляр саме закривається) — пробуємо ще раз, а не губимо натискання.
    int us = -1;
    for (int i = 0;; i++) {
        us = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0); if (us < 0) return 1;
        int one = 1; setsockopt(us, SOL_SOCKET, SO_PASSCRED, &one, sizeof one);   // до bind — щоб жодне повідомлення не прийшло без підпису
        // УВАГА: спершу bind. sendto на незв'язаному сокеті з SO_PASSCRED робить autobind, і наступний bind падає з EINVAL.
        if (!bind(us, (struct sockaddr *)&sa, sl)) break;
        int busy_addr = errno == EADDRINUSE;
        if (busy_addr && sendto(us, msg, ml, 0, (struct sockaddr *)&sa, sl) == ml) return 0;
        close(us);                                                  // сокет після невдалого sendto вже autobound — беремо новий
        if (i == 20) return 1;
        usleep(10000);
    }

    struct wl_display *dpy = wl_display_connect(NULL); if (!dpy) return 1;
    struct wl_registry *reg = wl_display_get_registry(dpy);
    wl_registry_add_listener(reg, &reg_l, NULL); wl_display_roundtrip(dpy);
    if (!comp || !shm || !lsh) return 1;

    int bsz = W * H * 4;
    int fd = memfd_create("mgos-kosd", MFD_CLOEXEC); if (fd < 0 || ftruncate(fd, bsz * 2)) return 1;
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
    lsurf = zwlr_layer_shell_v1_get_layer_surface(lsh, surf, NULL, ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY, "mgos_kosd");
    zwlr_layer_surface_v1_add_listener(lsurf, &ls_l, NULL);
    zwlr_layer_surface_v1_set_size(lsurf, W, H);
    zwlr_layer_surface_v1_set_anchor(lsurf, ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP);
    zwlr_layer_surface_v1_set_exclusive_zone(lsurf, -1);           // ігнорує зону topbar → y=0, поверх нього
    zwlr_layer_surface_v1_set_keyboard_interactivity(lsurf, 0);
    wl_surface_commit(surf);
    while (!configured && !closed_ && wl_display_dispatch(dpy) >= 0) {}
    if (closed_) return 1;

    int cur = 0, kk = kind, pp = pct, mm = muted, ll = light;
    double t0 = now_ms(), hold_until = t0 + HOLD_MS;
    float vis = 0; int phase = 0;                                  // 0 — розкриття, 1 — утримання, 2 — згортання
    double ph_start = t0, ph_from = 0;
    int dirty = 1;

    for (;;) {
        double t = now_ms();
        if (phase == 0) { vis = ph_from + (1 - ph_from) * spring((t - ph_start) / IN_MS); if (t - ph_start >= IN_MS) { vis = 1; phase = 1; } }
        else if (phase == 2) {
            vis = ph_from * (1 - ease((t - ph_start) / OUT_MS));
            if (t - ph_start >= OUT_MS) {
                // останній шанс: значення, що прилетіло в цей момент, не губимо — показуємо плашку знову
                if (!recv_msgs(us, &kk, &pp, &mm, &ll)) { close(us); break; }   // закрили сокет одразу → наступний запуск стане новим екземпляром
                dirty = 1; hold_until = t + HOLD_MS; phase = 0; ph_start = t; ph_from = 0; vis = 0;
            }
        }
        else if (t >= hold_until) { phase = 2; ph_start = t; ph_from = 1; }

        if (phase != 1) dirty = 1;
        if (dirty && frame_ready) {
            if (busy[cur]) cur ^= 1;
            if (!busy[cur]) {
                if (txt_new) { render_text(gtxt); txt_new = 0; }
                draw(pix[cur], kk, pp, mm, ll, vis); wl_surface_attach(surf, buf[cur], 0, 0); wl_surface_damage_buffer(surf, 0, 0, W, H); busy[cur] = 1; dirty = 0;
                fcb = wl_surface_frame(surf); wl_callback_add_listener(fcb, &fr_l, NULL); frame_ready = 0;
                wl_surface_commit(surf);
            }
        }
        wl_display_flush(dpy);

        int animating = phase != 1;
        int to = animating ? (frame_ready ? 4 : 100) : (int)(hold_until - now_ms()); if (to < 0) to = 0;
        while (wl_display_prepare_read(dpy) != 0) wl_display_dispatch_pending(dpy);
        struct pollfd pf[2] = {{wl_display_get_fd(dpy), POLLIN, 0}, {us, POLLIN, 0}};
        int n = poll(pf, 2, animating ? to : (to > 0 ? to : 1));
        if (n == 0 && !frame_ready) { if (fcb) { wl_callback_destroy(fcb); fcb = NULL; } frame_ready = 1; }
        if (n > 0 && (pf[0].revents & POLLIN)) { wl_display_read_events(dpy); wl_display_dispatch_pending(dpy); } else wl_display_cancel_read(dpy);
        if (closed_) break;
        if (n > 0 && (pf[1].revents & POLLIN)) {
            if (recv_msgs(us, &kk, &pp, &mm, &ll)) {
                dirty = 1;
                double tn = now_ms(); hold_until = tn + HOLD_MS;
                if (phase == 2) { phase = 0; ph_start = tn; ph_from = vis; }
            }
        }
    }
    wl_display_flush(dpy);
    return 0;
}
