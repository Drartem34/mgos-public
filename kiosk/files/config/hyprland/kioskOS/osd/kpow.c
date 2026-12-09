// kpow — OSD-попередження про відключення світла для kiosk (окремо від kosd).
// Не демон: запускається з waybar-скрипта outage.sh лише коли треба показати плашку (~5 с, потім виходить).
// Той самий вигляд, що в kosd: чорна плашка зверху з «вигинами», пружне розкриття, без GTK/шрифтів
// (цифри й кілька літер — вбудований піксельний шрифт 5x7). Наступний виклик шле значення живому екземпляру.
//
//   kpow warn <хвилин до відключення>      kpow emerg      kpow test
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
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <wayland-client.h>
#include "wlr-layer-shell.h"
#include "xdg-shell.h"

#define BW 236
#define FIL 12
#define W (BW + 2 * FIL)
#define H 38
#define R 15
#define HOLD_WARN 5000
#define HOLD_EMERG 8000
#define HOLD_GOT 2800
#define IN_MS 420
#define OUT_MS 200

enum { K_WARN, K_EMERG, K_GOT };
static float chk = 1;            // прогрес малювання галочки 0..1 (K_GOT)

// ───────────── малювання ─────────────
static inline float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static inline float cov(float d) { return clampf(0.5f - d, 0, 1); }
static float sd_rbox(float px, float py, float cx, float cy, float hx, float hy, float r) {
    float qx = fabsf(px - cx) - hx + r, qy = fabsf(py - cy) - hy + r;
    float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
    return sqrtf(ox * ox + oy * oy) + fminf(fmaxf(qx, qy), 0) - r;
}

// піксельний шрифт 5x7: цифри, ! та літери для «год», «хв», «АВАРІЯ»
static const struct { const char *ch; unsigned char r[7]; } FONT[] = {
    {"0",{14,17,19,21,25,17,14}}, {"1",{4,12,4,4,4,4,14}},  {"2",{14,17,1,2,4,8,31}},
    {"3",{30,1,1,14,1,1,30}},     {"4",{2,6,10,18,31,2,2}}, {"5",{31,16,30,1,1,17,14}},
    {"6",{6,8,16,30,17,17,14}},   {"7",{31,1,2,4,8,8,8}},   {"8",{14,17,17,14,17,17,14}},
    {"9",{14,17,17,15,1,2,12}},   {"!",{4,4,4,4,4,0,4}},
    {"г",{31,16,16,16,16,16,16}}, {"о",{14,17,17,17,17,17,14}}, {"д",{6,10,10,10,10,31,17}},
    {"х",{17,17,10,4,10,17,17}},  {"в",{30,17,17,30,17,17,30}},
    {"Ф",{4,14,21,21,21,14,4}}, {"а",{0,0,14,1,15,17,15}}, {"й",{10,4,17,19,21,25,17}}, {"л",{0,0,15,9,9,9,17}},
    {"А",{14,17,17,31,17,17,17}}, {"В",{30,17,17,30,17,17,30}}, {"Р",{30,17,17,30,16,16,16}}, {"І",{14,4,4,4,4,4,14}},
    {"Я",{15,17,17,15,5,9,17}},   {" ",{0,0,0,0,0,0,0}},
};
#define NFONT (int)(sizeof FONT / sizeof FONT[0])
#define GS 2                       // масштаб пікселя шрифту
#define GADV (6 * GS)

static char text[64]; static int nglyph; static const unsigned char *gl[32];

static void set_text(const char *s) {                  // UTF-8 → масив гліфів
    nglyph = 0; snprintf(text, sizeof text, "%s", s);
    for (const char *p = s; *p && nglyph < 32;) {
        int l = (*p & 0x80) ? ((*p & 0xE0) == 0xC0 ? 2 : 3) : 1;
        const unsigned char *g = NULL;
        for (int i = 0; i < NFONT; i++) if (!strncmp(p, FONT[i].ch, l) && !FONT[i].ch[l]) { g = FONT[i].r; break; }
        gl[nglyph++] = g ? g : FONT[NFONT - 1].r;
        p += l;
    }
}

static float text_cov(float x, float y) {              // x,y відносно лівого верху тексту
    if (y < 0 || x < 0) return 0;
    int gi = (int)x / GADV; if (gi >= nglyph) return 0;
    int cx = ((int)x % GADV) / GS, cy = (int)y / GS;
    if (cx > 4 || cy > 6) return 0;
    return (gl[gi][cy] >> (4 - cx)) & 1;
}

// блискавка (багатокутник), x,y відносно центру значка; суперсемплінг 3x3
static int in_bolt(float x, float y) {
    static const float P[6][2] = {{1.5f,-8},{-4.5f,1},{-0.3f,1},{-1.5f,8},{4.5f,-1.5f},{0.3f,-1.5f}};
    int in = 0;
    for (int i = 0, j = 5; i < 6; j = i++)
        if (((P[i][1] > y) != (P[j][1] > y)) && (x < (P[j][0] - P[i][0]) * (y - P[i][1]) / (P[j][1] - P[i][1]) + P[i][0])) in = !in;
    return in;
}
static float bolt_cov(float x, float y) {
    int n = 0; for (int a = -1; a <= 1; a++) for (int b = -1; b <= 1; b++) n += in_bolt(x + a / 3.0f, y + b / 3.0f);
    return n / 9.0f;
}

static float seg_d(float x, float y, float ax, float ay, float bx, float by, float k) {   // відстань до частини відрізка (k — частка)
    float dx = (bx - ax) * k, dy = (by - ay) * k, l2 = dx * dx + dy * dy, t = l2 > 0 ? clampf(((x - ax) * dx + (y - ay) * dy) / l2, 0, 1) : 0;
    float qx = ax + dx * t - x, qy = ay + dy * t - y; return sqrtf(qx * qx + qy * qy);
}
static float check_cov(float x, float y, float p) {   // коло розгортається за годинниковою, далі виводиться галочка
    float c = 0, ring = clampf(p / 0.55f, 0, 1), tick = clampf((p - 0.5f) / 0.5f, 0, 1);
    float r = sqrtf(x * x + y * y);
    if (ring > 0) {
        float ang = atan2f(x, -y); if (ang < 0) ang += 6.2831853f;     // від «12 годин» за годинниковою
        if (ang <= ring * 6.2831853f) c = cov(fabsf(r - 8.5f) - 0.9f);
        else { float ea = ring * 6.2831853f; float ex = 8.5f * sinf(ea), ey = -8.5f * cosf(ea); c = cov(sqrtf((x - ex) * (x - ex) + (y - ey) * (y - ey)) - 0.9f); }
    }
    if (tick > 0) {
        float k1 = clampf(tick / 0.4f, 0, 1), k2 = clampf((tick - 0.4f) / 0.6f, 0, 1), d = 99;
        d = fminf(d, seg_d(x, y, -3.8f, 0.6f, -1.2f, 3.4f, k1));
        if (k2 > 0) d = fminf(d, seg_d(x, y, -1.2f, 3.4f, 4.2f, -3.0f, k2));
        c = fmaxf(c, cov(d - 0.95f));
    }
    return c;
}

static void draw(uint32_t *px, int kind, float s) {
    const float ix = kind == K_GOT ? W / 2.0f : FIL + 22, iy = 18.0f;
    int tw = nglyph * GADV - GS;
    float tx = FIL + 42 + (BW - 42 - 14 - tw) / 2.0f, ty = 17 - 7.0f;
    int cr = kind == K_EMERG ? 255 : kind == K_GOT ? 61 : 255, cg = kind == K_EMERG ? 69 : kind == K_GOT ? 220 : 176, cb = kind == K_EMERG ? 58 : kind == K_GOT ? 132 : 32;   // червоний / зелений / бурштиновий
    float bw = 64 + (BW - 64) * s, bh = 14 + (H - 14) * s;
    if (bw > BW) bw = BW; if (bh > H) bh = H;
    float xl = W / 2.0f - bw / 2, xr = W / 2.0f + bw / 2;
    float rr = fminf(R, bh * 0.5f), fr = FIL * clampf(s * 1.4f, 0, 1);
    float ca = clampf((s - 0.55f) / 0.4f, 0, 1);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        float fx = x + 0.5f, fy = y + 0.5f;
        float a = cov(sd_rbox(fx, fy, W / 2.0f, bh / 2.0f - rr, bw / 2.0f, bh / 2.0f + rr, rr));
        if (fr > 0.5f) {
            if (fx < xl && fx > xl - fr && fy < fr) a = fmaxf(a, clampf(sqrtf((fx - xl + fr) * (fx - xl + fr) + (fy - fr) * (fy - fr)) - fr + 0.5f, 0, 1));
            if (fx > xr && fx < xr + fr && fy < fr) a = fmaxf(a, clampf(sqrtf((fx - xr - fr) * (fx - xr - fr) + (fy - fr) * (fy - fr)) - fr + 0.5f, 0, 1));
        }
        float v = 0, t = 0;
        if (ca > 0) { v = (kind == K_GOT ? check_cov(fx - ix, fy - iy, chk) : bolt_cov(fx - ix, fy - iy) * ca); t = text_cov(fx - tx, fy - ty) * ca; }
        float al = a * 255;
        float r = (v * cr + (1 - v) * t * 255) * a, g = (v * cg + (1 - v) * t * 255) * a, b = (v * cb + (1 - v) * t * 255) * a;
        px[y * W + x] = ((uint32_t)(al + 0.5f) << 24) | ((uint32_t)(r + 0.5f) << 16) | ((uint32_t)(g + 0.5f) << 8) | (uint32_t)(b + 0.5f);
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
    int n = snprintf(a->sun_path + 1, sizeof a->sun_path - 1, "kpow.%u", (unsigned)getuid());
    return offsetof(struct sockaddr_un, sun_path) + 1 + n;
}

static void set_text_for(int kind, int mins) {
    char b[48];
    if (kind == K_EMERG) set_text("АВАРІЯ !");
    else if (kind == K_GOT) set_text("");
    else if (mins >= 60 && mins % 60) snprintf(b, sizeof b, "%d год %d хв", mins / 60, mins % 60), set_text(b);
    else if (mins >= 60) snprintf(b, sizeof b, "%d год", mins / 60), set_text(b);
    else snprintf(b, sizeof b, "%d хв", mins < 1 ? 1 : mins), set_text(b);
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "kpow warn <хв> | emerg | got | test\n"); return 2; }
    int kind = !strcmp(argv[1], "emerg") ? K_EMERG : !strcmp(argv[1], "got") ? K_GOT : K_WARN;
    int pct = argc > 2 ? atoi(argv[2]) : 120, muted = 0;        // pct = хвилин до відключення
    if (!strcmp(argv[1], "test")) pct = 135;

    // вже є екземпляр → передаємо йому значення
    struct sockaddr_un sa; int sl = abstract_addr(&sa);
    int us = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    char msg[32]; int ml = snprintf(msg, sizeof msg, "%d %d %d", kind, pct, muted);
    if (sendto(us, msg, ml, 0, (struct sockaddr *)&sa, sl) == ml) return 0;
    if (bind(us, (struct sockaddr *)&sa, sl)) {                   // гонка: хтось встиг першим
        usleep(30000); sendto(us, msg, ml, 0, (struct sockaddr *)&sa, sl); return 0;
    }

    struct wl_display *dpy = wl_display_connect(NULL); if (!dpy) return 1;
    struct wl_registry *reg = wl_display_get_registry(dpy);
    wl_registry_add_listener(reg, &reg_l, NULL); wl_display_roundtrip(dpy);
    if (!comp || !shm || !lsh) return 1;

    // пам'ять: 2 буфери в одному пулі
    int bsz = W * H * 4;
    int fd = memfd_create("kpow", MFD_CLOEXEC); if (fd < 0 || ftruncate(fd, bsz * 2)) return 1;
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
    lsurf = zwlr_layer_shell_v1_get_layer_surface(lsh, surf, NULL, ZWLR_LAYER_SHELL_V1_LAYER_TOP, "kpow");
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
      FILE *f = popen("hyprctl -j activeworkspace 2>/dev/null", "r");
      char b[1024] = ""; size_t n = f ? fread(b, 1, sizeof b - 1, f) : 0; b[n] = 0; if (f) pclose(f);
      const char *h = strstr(b, "\"hasfullscreen\":"); int fs = 0;
      if (h) { h += 16; while (*h == ' ') h++; fs = *h == 't'; }
      top = fs ? 0 : bar; }
    zwlr_layer_surface_v1_set_margin(lsurf, top, 0, 0, 0);
    int cur = 0, kk = kind, pp = pct, mm = muted; (void)mm; set_text_for(kk, pp);
    double t0 = now_ms(), hold_until = t0 + (kind == K_EMERG ? HOLD_EMERG : kind == K_GOT ? HOLD_GOT : HOLD_WARN), from_t = 0;   // from_t — стартова «видимість» (0..1)
    float vis = 0; int phase = 0;                                  // 0 — виїзд, 1 — утримання, 2 — заїзд
    double ph_start = t0, ph_from = 0;
    int dirty = 1;

    for (;;) {
        double t = now_ms();
        if (phase == 0) { vis = ph_from + (1 - ph_from) * spring((t - ph_start) / IN_MS); if (t - ph_start >= IN_MS) { vis = 1; phase = 1; } }
        else if (phase == 2) { vis = ph_from * (1 - ease((t - ph_start) / OUT_MS)); if (t - ph_start >= OUT_MS) break; }
        else if (t >= hold_until) { phase = 2; ph_start = t; ph_from = 1; }
        (void)from_t;
        chk = clampf((float)(t - t0 - 250) / 650.0f, 0, 1);
        if (kk == K_GOT && chk < 1) dirty = 1;

        if (phase != 1) dirty = 1;                                  // анімація → перемалювати кадр
        if (dirty && frame_ready) {                                // малюємо лише коли композитор готовий до кадру
            if (busy[cur]) cur ^= 1;
            if (!busy[cur]) {
                draw(pix[cur], kk, vis); wl_surface_attach(surf, buf[cur], 0, 0); wl_surface_damage_buffer(surf, 0, 0, W, H); busy[cur] = 1; dirty = 0;
                fcb = wl_surface_frame(surf); wl_callback_add_listener(fcb, &fr_l, NULL); frame_ready = 0;
                wl_surface_commit(surf);
            }
        }
        wl_display_flush(dpy);

        int animating = phase != 1 || (kk == K_GOT && chk < 1);
        int to = animating ? (frame_ready ? 4 : 100) : (int)(hold_until - now_ms()); if (to < 0) to = 0;   // 100 мс — запас, якщо кадр не прийде
        while (wl_display_prepare_read(dpy) != 0) wl_display_dispatch_pending(dpy);
        struct pollfd pf[2] = {{wl_display_get_fd(dpy), POLLIN, 0}, {us, POLLIN, 0}};
        int n = poll(pf, 2, animating ? to : (to > 0 ? to : 1));
        if (n == 0 && !frame_ready) { if (fcb) { wl_callback_destroy(fcb); fcb = NULL; } frame_ready = 1; }
        if (n > 0 && (pf[0].revents & POLLIN)) { wl_display_read_events(dpy); wl_display_dispatch_pending(dpy); } else wl_display_cancel_read(dpy);
        if (closed_) break;
        if (n > 0 && (pf[1].revents & POLLIN)) {
            char b[64]; ssize_t r;
            while ((r = recv(us, b, sizeof b - 1, 0)) > 0) { b[r] = 0; sscanf(b, "%d %d %d", &kk, &pp, &mm); set_text_for(kk, pp); dirty = 1; }
            double tn = now_ms(); hold_until = tn + (kk == K_EMERG ? HOLD_EMERG : kk == K_GOT ? HOLD_GOT : HOLD_WARN);
            if (phase == 2) { phase = 0; ph_start = tn; ph_from = vis; }
        }
        if (!animating && !dirty && n <= 0 && now_ms() < hold_until) continue;   // нічого не змінилось
    }
    wl_display_flush(dpy);
    return 0;
}
