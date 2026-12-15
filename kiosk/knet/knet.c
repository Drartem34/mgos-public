// knet — kiosk: чорна панель Wi-Fi / Bluetooth, що виїжджає згори (Super+E). Стиль і механіка — як у kosd.
// НЕ демон: процес живе лише поки панель відкрита. Повторний запуск (Super+E) закриває відкриту панель.
// Закриття: Esc, клік повз панель, повторний Super+E, 25 с без дій.
// Шрифт/растеризація скопійовано з kioskOS/osd/kosd.c (font_part.inc), логіка nmcli/bluetoothctl — як у Налаштуваннях mgOS.
#define _GNU_SOURCE
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <linux/input-event-codes.h>
#include <wayland-client.h>
#include <wayland-cursor.h>
#include <xkbcommon/xkbcommon.h>
#include "wlr-layer-shell.h"
extern char **environ;

#include "font_part.inc"        // Font, font_open, glyph_of, advance, load_glyph, utf8_next — з kosd.c

#define PW 440                  // ширина тіла панелі
#define FIL 12                  // «вигини» біля верхнього краю (як у kosd)
#define PWT (PW + 2 * FIL)
#define PHMAX 620
#define RAD 18
#define IN_MS 520
#define OUT_MS 300
#define IDLE_MS 25000
#define MAXNET 6
#define MAXDEV 5
#define NBUF 24

static inline float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static inline float cov(float d) { return clampf(0.5f - d, 0, 1); }
static float sd_rbox(float px, float py, float cx, float cy, float hx, float hy, float r) {
    float qx = fabsf(px - cx) - hx + r, qy = fabsf(py - cy) - hy + r;
    float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
    return sqrtf(ox * ox + oy * oy) + fminf(fmaxf(qx, qy), 0) - r;
}
static double now_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static float spring(float t) { t = clampf(t, 0, 1); if (t >= 1) return 1; float z = 0.82f, w = 9.0f, wd = w * sqrtf(1 - z * z);
    float v = 1 - expf(-z * w * t) * (cosf(wd * t) + z * w / wd * sinf(wd * t)); return v + (1 - v) * t * t * t; }
static float ease_io(float t) { t = clampf(t, 0, 1); return t < .5f ? 4 * t * t * t : 1 - powf(-2 * t + 2, 3) / 2; }

// ───────────── фонові команди (без shell, неблокуюче) ─────────────
typedef struct { pid_t pid; int fd, kind, st; char out[16384]; size_t n; } Job;
static Job jref = { .fd = -1 }, jact = { .fd = -1 };
static int job_start(Job *j, char *const argv[], int kind) {
    int pp[2]; if (pipe2(pp, O_CLOEXEC | O_NONBLOCK)) return -1;
    posix_spawn_file_actions_t fa; posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_adddup2(&fa, pp[1], 1); posix_spawn_file_actions_adddup2(&fa, pp[1], 2);
    posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
    int rc = posix_spawnp(&j->pid, argv[0], &fa, NULL, argv, environ);
    posix_spawn_file_actions_destroy(&fa); close(pp[1]);
    if (rc) { close(pp[0]); j->pid = 0; j->fd = -1; return -1; }
    j->fd = pp[0]; j->n = 0; j->out[0] = 0; j->kind = kind; return 0;
}
static int job_read(Job *j) {                     // 1 — команда завершилась
    for (;;) {
        char tmp[4096]; size_t room = sizeof j->out - 1 - j->n;
        ssize_t r = room ? read(j->fd, j->out + j->n, room) : read(j->fd, tmp, sizeof tmp);
        if (r > 0) { if (room) j->n += r; continue; }
        if (r == 0) { close(j->fd); j->fd = -1; j->out[j->n] = 0; waitpid(j->pid, &j->st, 0); j->pid = 0; return 1; }
        if (errno == EINTR) continue;
        return 0;
    }
}
static void job_kill(Job *j) {
    if (!j->pid) return;
    kill(j->pid, SIGTERM); close(j->fd); j->fd = -1; waitpid(j->pid, NULL, 0); j->pid = 0;
}

// ───────────── стан ─────────────
typedef struct { char ssid[96]; int sig, sec, inuse, known; } Net;
typedef struct { char mac[18], name[80]; int conn, paired; } Dev;
static Net nets[NBUF]; static int nnet, wifi_on = -1, wifi_loaded;
static Dev devs[NBUF]; static int ndev, bt_state = -1;   // -1 невідомо, 0 вимк, 1 увімк, 2 немає bluetoothd
static char status[200], pw_ssid[96], pw[128], act_ssid[96];
static int pw_open, ref_again, act_pw, wexp, bexp;   // «Розгорнути»: усі мережі / пошук нових пристроїв

static const char *REF_SH =
    "echo \"W $(nmcli -t -f WIFI g 2>/dev/null)\";"
    "nmcli -t -f IN-USE,SIGNAL,SECURITY,SSID dev wifi list --rescan no 2>/dev/null | sed 's/^/N /';"
    "nmcli -t -f NAME,TYPE con show 2>/dev/null | sed -n 's/:802-11-wireless$//p' | sed 's/^/K /';"
    "s=$(timeout 2 bluetoothctl show 2>/dev/null);"
    "case \"$s\" in '') echo 'B none';; *'Powered: yes'*) echo 'B on';; *) echo 'B off';; esac;"
    "case \"$s\" in *'Powered: yes'*) timeout 2 bluetoothctl devices Connected | sed 's/^/C /';"
    " timeout 2 bluetoothctl devices Paired | sed 's/^/P /'; timeout 2 bluetoothctl devices | sed 's/^/D /';; esac";

enum { A_NONE, A_RESCAN, A_WTOG, A_WCONN, A_WDOWN, A_BTOG, A_BCONN, A_BDIS, A_BSCAN };

static void refresh(void) {
    if (jref.pid) { ref_again = 1; return; }
    char *a[] = { "sh", "-c", (char *)REF_SH, NULL }; job_start(&jref, a, 0);
}
// розбір поля nmcli -t з екрануванням «\:»
static const char *tfield(const char *s, char *out, size_t sz) {
    size_t n = 0;
    while (*s && *s != ':' && *s != '\n') { if (*s == '\\' && s[1]) s++; if (n + 1 < sz) out[n++] = *s; s++; }
    out[n] = 0; return *s == ':' ? s + 1 : s;
}
static void unesc(const char *s, char *out, size_t sz) {
    size_t n = 0; while (*s && *s != '\n') { if (*s == '\\' && s[1]) s++; if (n + 1 < sz) out[n++] = *s; s++; } out[n] = 0;
}
static Dev *dev_find(const char *mac) { for (int i = 0; i < ndev; i++) if (!strcmp(devs[i].mac, mac)) return &devs[i]; return NULL; }
static void parse_ref(char *o) {
    static char known[24][96]; int nk = 0;
    nnet = 0; ndev = 0; int wo = -1, bs = -1;
    Dev tmp[3][24]; int nt[3] = { 0, 0, 0 };
    for (char *l = o; l && *l; ) {
        char *e = strchr(l, '\n'); if (e) *e = 0;
        if (l[0] && l[1] == ' ') {
            char *v = l + 2;
            if (l[0] == 'W') wo = !strncmp(v, "enabled", 7) ? 1 : !strncmp(v, "disabled", 8) ? 0 : -1;
            else if (l[0] == 'K' && nk < 24) unesc(v, known[nk++], 96);
            else if (l[0] == 'N' && nnet < NBUF) {
                char iu[8], sg[8], sec[64], ss[96]; const char *p = tfield(v, iu, sizeof iu);
                p = tfield(p, sg, sizeof sg); p = tfield(p, sec, sizeof sec); unesc(p, ss, sizeof ss);
                if (ss[0]) {
                    int dup = 0; for (int i = 0; i < nnet; i++) if (!strcmp(nets[i].ssid, ss)) { dup = 1; if (iu[0] == '*') nets[i].inuse = 1; }
                    if (!dup) { Net *n = &nets[nnet++]; snprintf(n->ssid, sizeof n->ssid, "%s", ss); n->sig = atoi(sg);
                        n->sec = sec[0] && strcmp(sec, "--"); n->inuse = iu[0] == '*'; n->known = 0; }
                }
            } else if (l[0] == 'B') bs = !strcmp(v, "on") ? 1 : !strcmp(v, "off") ? 0 : 2;
            else if ((l[0] == 'C' || l[0] == 'P' || l[0] == 'D') && !strncmp(v, "Device ", 7) && strlen(v) >= 24) {
                int k = l[0] == 'C' ? 0 : l[0] == 'P' ? 1 : 2;
                if (nt[k] < 24) { Dev *d = &tmp[k][nt[k]++]; memcpy(d->mac, v + 7, 17); d->mac[17] = 0; snprintf(d->name, sizeof d->name, "%s", v + 25); }
            }
        }
        l = e ? e + 1 : NULL;
    }
    for (int i = 0; i < nnet; i++) for (int k = 0; k < nk; k++) if (!strcmp(nets[i].ssid, known[k])) nets[i].known = 1;
    // активна мережа — першою
    for (int i = 1; i < nnet; i++) if (nets[i].inuse) { Net t = nets[i]; memmove(nets + 1, nets, i * sizeof *nets); nets[0] = t; }
    // пристрої: підключені → сполучені → знайдені (лише з людською назвою)
    for (int k = 0; k < 3; k++) for (int i = 0; i < nt[k] && ndev < NBUF; i++) {
        Dev *s = &tmp[k][i], *d = dev_find(s->mac);
        if (d) continue;
        if (k == 2 && (strlen(s->name) == 17 && s->name[2] == '-')) continue;   // без назви
        d = &devs[ndev++]; *d = *s; d->conn = k == 0; d->paired = k <= 1;
        if (k == 0) for (int j = 0; j < nt[1]; j++) if (!strcmp(tmp[1][j].mac, s->mac)) d->paired = 1;
    }
    for (int i = 0; i < ndev; i++) if (!devs[i].conn) for (int j = 0; j < nt[0]; j++) if (!strcmp(tmp[0][j].mac, devs[i].mac)) devs[i].conn = 1;
    wifi_on = wo; bt_state = bs; wifi_loaded = 1;
}

static int act_busy(void) { return jact.pid && jact.kind != A_RESCAN && jact.kind != A_BSCAN; }
static void act(int kind, char *const argv[], const char *msg) {
    if (act_busy()) { snprintf(status, sizeof status, "Зачекайте, виконується попередня дія…"); return; }
    job_kill(&jact);
    if (job_start(&jact, argv, kind)) { snprintf(status, sizeof status, "Не вдалося запустити %s", argv[0]); return; }
    if (msg) snprintf(status, sizeof status, "%s", msg);
}
static void last_line(const char *o, char *out, size_t sz) {
    const char *b = o, *e = o + strlen(o);
    while (e > o && (e[-1] == '\n' || e[-1] == ' ')) e--;
    for (const char *p = o; p < e; p++) if (*p == '\n') b = p + 1;
    size_t n = e - b; if (n >= sz) n = sz - 1; memcpy(out, b, n); out[n] = 0;
}
static void act_done(void) {
    int ok = WIFEXITED(jact.st) && WEXITSTATUS(jact.st) == 0; char ll[150]; last_line(jact.out, ll, sizeof ll);
    switch (jact.kind) {
    case A_RESCAN: if (!strcmp(status, "Пошук мереж…")) status[0] = 0; break;
    case A_BSCAN: if (!strcmp(status, "Пошук пристроїв…")) status[0] = 0; break;
    case A_WCONN:
        if (ok) snprintf(status, sizeof status, "Підключено: %s", act_ssid);
        else if (!act_pw && (strstr(jact.out, "Secrets were required") || strstr(jact.out, "password") || strstr(jact.out, "802-11-wireless-security"))) {
            pw_open = 1; snprintf(pw_ssid, sizeof pw_ssid, "%s", act_ssid); pw[0] = 0; snprintf(status, sizeof status, "Введіть пароль і натисніть Enter");
        } else snprintf(status, sizeof status, act_pw ? "Не вдалося (невірний пароль?): %s" : "Не вдалося: %s", ll);
        break;
    default:
        if (ok) status[0] = 0; else snprintf(status, sizeof status, "Помилка: %s", ll[0] ? ll : "команда не виконалась");
    }
    refresh();
}

// ───────────── малювання панелі (pane — непрозорий RGB, фон чорний) ─────────────
static uint32_t pane[PWT * PHMAX]; static int PH = 200;
static Font F; static int font_ok;
static inline void blend(int x, int y, uint32_t c, float a) {
    if (x < 0 || y < 0 || x >= PWT || y >= PHMAX || a <= 0) return;
    if (a > 1) a = 1;
    uint32_t d = pane[y * PWT + x]; int ia = (int)(a * 256);
    uint32_t r = (((c >> 16) & 255) * ia + ((d >> 16) & 255) * (256 - ia)) >> 8;
    uint32_t g = (((c >> 8) & 255) * ia + ((d >> 8) & 255) * (256 - ia)) >> 8;
    uint32_t b = ((c & 255) * ia + (d & 255) * (256 - ia)) >> 8;
    pane[y * PWT + x] = r << 16 | g << 8 | b;
}
static void fill_rbox(float cx, float cy, float hx, float hy, float r, uint32_t c) {
    for (int y = (int)(cy - hy - 1); y <= (int)(cy + hy + 1); y++) for (int x = (int)(cx - hx - 1); x <= (int)(cx + hx + 1); x++)
        blend(x, y, c, cov(sd_rbox(x + .5f, y + .5f, cx, cy, hx, hy, r)));
}

// текст: копія алгоритму aline/raster_glyph з kosd, але з довільним розміром буфера
#define TAW 470
#define TAH 40
static float tacc[TAW * TAH]; static int taw, tah;
static void tline(float x0, float y0, float x1, float y1) {
    if (y0 == y1) return;
    float dir = 1; if (y0 > y1) { float t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; dir = -1; }
    float dxdy = (x1 - x0) / (y1 - y0), x = x0; int ys = (int)y0;
    if (y0 < 0) { x -= y0 * dxdy; ys = 0; }
    int ye = (int)ceilf(y1); if (ye > tah) ye = tah;
    for (int y = ys; y < ye; y++) {
        float dy = fminf(y + 1.0f, y1) - fmaxf((float)y, y0), xn = x + dxdy * dy, d = dy * dir;
        float xa = clampf(fminf(x, xn), 0, taw - 3), xb = clampf(fmaxf(x, xn), 0, taw - 3);
        float xaf = floorf(xa), xbc = ceilf(xb); int i0 = (int)xaf, i1 = (int)xbc; float *r = tacc + y * taw;
        if (i1 <= i0 + 1) { float xmf = 0.5f * (xa + xb) - xaf; r[i0] += d - d * xmf; r[i0 + 1] += d * xmf; }
        else {
            float s = 1.0f / (xb - xa), x0f = xa - xaf, a0 = 0.5f * s * (1 - x0f) * (1 - x0f), x1f = xb - xbc + 1, am = 0.5f * s * x1f * x1f;
            r[i0] += d * a0;
            if (i1 == i0 + 2) r[i0 + 1] += d * (1 - a0 - am);
            else {
                float a1 = s * (1.5f - x0f); r[i0 + 1] += d * (a1 - a0);
                for (int xi = i0 + 2; xi < i1 - 1; xi++) r[xi] += d * s;
                float a2 = a1 + (i1 - i0 - 3) * s; r[i1 - 1] += d * (1 - a2 - am);
            }
            r[i1] += d * am;
        }
        x = xn;
    }
}
static void tquad(float x0, float y0, float x1, float y1, float x2, float y2) {
    float px = x0, py = y0;
    for (int i = 1; i <= 6; i++) { float t = i / 6.0f, u = 1 - t, x = u * u * x0 + 2 * u * t * x1 + t * t * x2, y = u * u * y0 + 2 * u * t * y1 + t * t * y2; tline(px, py, x, y); px = x; py = y; }
}
static void traster(float sc, float ox, float oy) {
    int s = 0;
    for (int c = 0; c < gnc; c++) {
        int e = gend[c], n = e - s + 1; Pt *P = gp + s;
        if (n >= 2) {
            int k = -1; for (int i = 0; i < n; i++) if (P[i].on) { k = i; break; }
            float sx, sy; int st, cnt;
            if (k >= 0) { sx = P[k].x; sy = P[k].y; st = k + 1; cnt = n - 1; }
            else { sx = (P[0].x + P[1].x) / 2; sy = (P[0].y + P[1].y) / 2; st = 1; cnt = n; }
            float cx = ox + sx * sc, cy = oy - sy * sc, stx = cx, sty = cy, qx = 0, qy = 0; int hq = 0;
            for (int j = 0; j < cnt; j++) {
                Pt *q = &P[(st + j) % n]; float x = ox + q->x * sc, y = oy - q->y * sc;
                if (q->on) { if (hq) tquad(cx, cy, qx, qy, x, y); else tline(cx, cy, x, y); hq = 0; cx = x; cy = y; }
                else { if (hq) { float mx = (qx + x) / 2, my = (qy + y) / 2; tquad(cx, cy, qx, qy, mx, my); cx = mx; cy = my; } qx = x; qy = y; hq = 1; }
            }
            if (hq) tquad(cx, cy, qx, qy, stx, sty); else tline(cx, cy, stx, sty);
        }
        s = e + 1;
    }
}
static float text_w(const char *s, float px) {
    if (!font_ok) return 0; float sc = px / F.upm, w = 0;
    while (*s) { uint32_t c = utf8_next(&s); w += advance(&F, glyph_of(&F, c)) * sc; }
    return w;
}
static void text(int x, int base, const char *s, float px, uint32_t col, int maxw) {
    if (!font_ok || !*s || maxw < 8) return;
    taw = maxw + 4; if (taw > TAW) taw = TAW; maxw = taw - 4;
    tah = (int)(px * 1.6f) + 2; if (tah > TAH) tah = TAH;
    float lb = px * 1.15f, sc = px / F.upm; int top = base - (int)lb;
    uint32_t cp[160]; int gi[160]; float adv[160]; int n = 0;
    while (*s && n < 158) { cp[n] = utf8_next(&s); gi[n] = glyph_of(&F, cp[n]); adv[n] = advance(&F, gi[n]) * sc; n++; }
    float tot = 0; for (int i = 0; i < n; i++) tot += adv[i];
    if (tot > maxw - 2) {                                   // обрізання з «…»
        int eg = glyph_of(&F, 0x2026); float ew = eg ? advance(&F, eg) * sc : 0, w = 0; int k = 0;
        while (k < n && w + adv[k] + ew <= maxw - 2) w += adv[k++];
        while (k > 0 && cp[k - 1] == ' ') k--;
        n = k; if (eg) { cp[n] = 0x2026; gi[n] = eg; adv[n] = ew; n++; }
    }
    memset(tacc, 0, sizeof(float) * taw * tah);
    float xx = 1; const float id[6] = { 1, 0, 0, 1, 0, 0 };
    for (int i = 0; i < n; i++) { gnp = gnc = 0; if (cp[i] != ' ' && load_glyph(&F, gi[i], id, 0) == 0) traster(sc, xx, lb); xx += adv[i]; }
    for (int y = 0; y < tah; y++) { float a = 0; for (int q = 0; q < taw - 2; q++) { a += tacc[y * taw + q]; blend(x + q - 1, top + y, col, clampf(fabsf(a) * 1.15f, 0, 1)); } }
}
static void text_r(int xr, int base, const char *s, float px, uint32_t col) { int w = (int)text_w(s, px) + 3; text(xr - w, base, s, px, col, w + 4); }

enum { H_WTOG = 1, H_RESCAN, H_NET, H_PW, H_BTOG, H_BSCAN, H_DEV };
typedef struct { int x, y, w, h, type, idx; } Hit;
static Hit hits[48]; static int nhits, hov_t, hov_i;
static void hit(int x, int y, int w, int h, int t, int i) { if (nhits < 48) hits[nhits++] = (Hit){ x, y, w, h, t, i }; }
static int is_hov(int t, int i) { return hov_t == t && hov_i == i; }

#define WHITE 0xffffff
#define GRAY 0x8e8e93
#define DIM 0x48484a
#define BLUE 0x0a84ff
#define ROWBG 0x1c1c1e

static void toggle(int x, int y, int on, int t) {
    fill_rbox(x + 22, y + 12, 22, 12, 12, on ? BLUE : 0x39393d);
    fill_rbox(on ? x + 32 : x + 12, y + 12, 10, 10, 10, WHITE);
    hit(x - 4, y - 4, 52, 32, t, 0);
}
static void button(int xr, int y, const char *s, int t, int dim) {   // текстова «пілюля», праворуч закінчується на xr
    int w = (int)text_w(s, 12.5f) + 20;
    fill_rbox(xr - w / 2.0f, y + 12, w / 2.0f, 12, 12, is_hov(t, 0) ? 0x3a3a3c : 0x2c2c2e);
    text(xr - w + 10, y + 16, s, 12.5f, dim ? GRAY : WHITE, w);
    hit(xr - w, y, w, 24, t, 0);
}
static void bars(int x, int cy, int sig) {
    int lit = 1 + (sig >= 30) + (sig >= 55) + (sig >= 80);
    for (int i = 0; i < 4; i++) { float h = 4 + 3 * i; fill_rbox(x + 2 + 5 * i, cy + 6 - h / 2, 1.5f, h / 2, 1, i < lit ? WHITE : DIM); }
}
static void lock(int cx, int cy) {
    fill_rbox(cx, cy + 2.5f, 4.5f, 3.5f, 1.2f, GRAY);
    for (int y = cy - 6; y <= cy + 1; y++) for (int x = cx - 5; x <= cx + 5; x++) {
        float fx = x + .5f - cx, fy = y + .5f - (cy - 1.0f);
        if (fy > 0.6f) continue;
        blend(x, y, GRAY, cov(fabsf(sqrtf(fx * fx + fy * fy) - 3.0f) - 0.7f));
    }
}

static void render_pane(void) {
    for (int i = 0; i < PWT * PHMAX; i++) pane[i] = 0;
    nhits = 0;
    const int L = FIL + 20, Rr = FIL + PW - 20;
    int y = 18;
    text(L, y + 18, "Wi-Fi", 17, WHITE, 120);
    if (wifi_on >= 0) toggle(Rr - 44, y, wifi_on, H_WTOG);
    if (wifi_on == 1) button(Rr - 56, y, wexp ? "Згорнути" : "Розгорнути", H_RESCAN, 0);
    y += 42;
    if (wifi_on == 1) {
        int shown = 0;
        for (int i = 0; i < nnet; i++) shown += wexp || nets[i].known || nets[i].inuse;
        if (!shown) { text(L, y + 18, jact.kind == A_RESCAN && jact.pid ? "Пошук мереж…" : wexp ? "Мереж не знайдено" : "Збережених мереж поруч немає", 13.5f, GRAY, PW - 40); y += 30; }
        shown = 0;
        for (int i = 0; i < nnet; i++) {
            Net *n = &nets[i];
            if (!(wexp || n->known || n->inuse) || shown >= (wexp ? MAXNET + 2 : MAXNET)) continue;
            shown++;
            if (is_hov(H_NET, i)) fill_rbox(FIL + PW / 2.0f, y + 17, PW / 2.0f - 10, 16, 9, ROWBG);
            bars(L, y + 11, n->sig);
            text(L + 30, y + 22, n->ssid, 14, WHITE, PW - 190);
            if (n->inuse) text_r(Rr, y + 22, "Підключено", 12.5f, BLUE);
            else if (jact.pid && jact.kind == A_WCONN && !strcmp(act_ssid, n->ssid)) text_r(Rr, y + 22, "Підключення…", 12.5f, GRAY);
            else { if (n->known) text_r(Rr - (n->sec ? 16 : 0), y + 22, "Збережена", 12, GRAY); if (n->sec) lock(Rr - 5, y + 16); }
            hit(FIL + 10, y, PW - 20, 34, H_NET, i);
            y += 34;
            if (pw_open && !strcmp(pw_ssid, n->ssid)) {
                fill_rbox(FIL + PW / 2.0f - 30, y + 17, PW / 2.0f - 60, 14, 8, 0x2c2c2e);
                char dots[3 * 64 + 4] = ""; size_t k = 0;
                for (const char *p = pw; *p && k < 3 * 60; ) { utf8_next(&p); memcpy(dots + k, "•", 3); k += 3; } dots[k] = 0;
                if (pw[0]) text(L + 10, y + 22, dots, 13, WHITE, PW - 160);
                else text(L + 10, y + 22, "Пароль", 13, GRAY, PW - 160);
                float cw = pw[0] ? text_w(dots, 13) : 0; if (cw > PW - 170) cw = PW - 170;
                fill_rbox(L + 11 + cw, y + 17, 0.8f, 8, 0.5f, BLUE);
                button(Rr, y + 5, "OK", H_PW, 0);
                y += 38;
            }
        }
    } else if (wifi_on == 0) { text(L, y + 16, "Wi-Fi вимкнено", 13.5f, GRAY, PW - 40); y += 28; }
    else { text(L, y + 16, wifi_loaded ? "NetworkManager недоступний" : "Завантаження…", 13.5f, GRAY, PW - 40); y += 28; }

    y += 8; fill_rbox(FIL + PW / 2.0f, y, PW / 2.0f - 20, 0.5f, 0, 0x2c2c2e); y += 12;
    text(L, y + 18, "Bluetooth", 17, WHITE, 160);
    if (bt_state == 0 || bt_state == 1) toggle(Rr - 44, y, bt_state, H_BTOG);
    if (bt_state == 1) button(Rr - 56, y, bexp ? (jact.pid && jact.kind == A_BSCAN ? "Пошук…" : "Згорнути") : "Розгорнути", H_BSCAN, 0);
    y += 42;
    if (bt_state == 1) {
        int shown = 0;
        for (int i = 0; i < ndev; i++) shown += bexp || devs[i].paired || devs[i].conn;
        if (!shown) { text(L, y + 16, bexp ? "Шукаю пристрої…" : "Немає сполучених — «Розгорнути» для пошуку", 13.5f, GRAY, PW - 40); y += 28; }
        shown = 0;
        for (int i = 0; i < ndev; i++) {
            Dev *d = &devs[i];
            if (!(bexp || d->paired || d->conn) || shown >= (bexp ? MAXDEV + 2 : MAXDEV)) continue;
            shown++;
            if (is_hov(H_DEV, i)) fill_rbox(FIL + PW / 2.0f, y + 17, PW / 2.0f - 10, 16, 9, ROWBG);
            fill_rbox(L + 7, y + 17, 5, 5, 5, d->conn ? BLUE : DIM);
            text(L + 30, y + 22, d->name, 14, WHITE, PW - 190);
            const char *st = d->conn ? "Підключено" : d->paired ? "Сполучено" : "Новий";
            if (jact.pid && (jact.kind == A_BCONN || jact.kind == A_BDIS) && !strcmp(act_ssid, d->mac)) st = "Зачекайте…";
            text_r(Rr, y + 22, st, 12.5f, d->conn ? BLUE : GRAY);
            hit(FIL + 10, y, PW - 20, 34, H_DEV, i);
            y += 34;
        }
    } else { text(L, y + 16, bt_state == 0 ? "Bluetooth вимкнено" : bt_state == 2 ? "Bluetooth недоступний" : "Завантаження…", 13.5f, GRAY, PW - 40); y += 28; }
    if (status[0]) { y += 4; text(L, y + 16, status, 12.5f, GRAY, PW - 40); y += 24; }
    y += 12; PH = y > PHMAX ? PHMAX : y;
}

// ───────────── Wayland ─────────────
static struct wl_compositor *comp; static struct wl_shm *shm; static struct zwlr_layer_shell_v1 *lsh; static struct wl_seat *seat;
static struct wl_surface *surf; static struct zwlr_layer_surface_v1 *lsurf;
static struct wl_buffer *buf[2]; static int busy[2]; static uint32_t *pix[2];
static int configured, closed_, sw, sh_, quit, dirty_pane = 1, dirty = 1;
static float vis; static int top, X0;
static double idle_until;
static const char *why = "?";
#define QUIT(r) do { quit = 1; why = (r); } while (0)
static struct xkb_context *xctx; static struct xkb_keymap *kmap; static struct xkb_state *kst;
static struct wl_cursor_theme *cth; static struct wl_surface *csurf;
static double ptr_x, ptr_y;

static void reg_global(void *d, struct wl_registry *r, uint32_t name, const char *iface, uint32_t ver) {
    (void)d;
    if (!strcmp(iface, "wl_compositor")) comp = wl_registry_bind(r, name, &wl_compositor_interface, 4);
    else if (!strcmp(iface, "wl_shm")) shm = wl_registry_bind(r, name, &wl_shm_interface, 1);
    else if (!strcmp(iface, "zwlr_layer_shell_v1")) lsh = wl_registry_bind(r, name, &zwlr_layer_shell_v1_interface, ver < 4 ? ver : 4);
    else if (!strcmp(iface, "wl_seat") && !seat) seat = wl_registry_bind(r, name, &wl_seat_interface, 1);
}
static void reg_rm(void *d, struct wl_registry *r, uint32_t n) { (void)d; (void)r; (void)n; }
static const struct wl_registry_listener reg_l = { reg_global, reg_rm };
static void ls_conf(void *d, struct zwlr_layer_surface_v1 *s, uint32_t serial, uint32_t w, uint32_t h) {
    (void)d; zwlr_layer_surface_v1_ack_configure(s, serial); if (!configured) { sw = w; sh_ = h; } configured = 1;
}
static void ls_closed(void *d, struct zwlr_layer_surface_v1 *s) { (void)d; (void)s; closed_ = 1; }
static const struct zwlr_layer_surface_v1_listener ls_l = { ls_conf, ls_closed };
static void b_rel(void *d, struct wl_buffer *b) { (void)b; *(int *)d = 0; }
static const struct wl_buffer_listener b_l = { b_rel };
static int frame_ready = 1; static struct wl_callback *fcb;
static void fr_done(void *d, struct wl_callback *cb, uint32_t t) { (void)d; (void)t; wl_callback_destroy(cb); if (fcb == cb) fcb = NULL; frame_ready = 1; }
static const struct wl_callback_listener fr_l = { fr_done };

static void poke(void) { idle_until = now_ms() + IDLE_MS; }
static int pane_y0(void) { return top + (int)(PH * fminf(vis, 1)) - PH; }
static Hit *hit_at(double x, double y) {
    int px = (int)x - X0, py = (int)y - pane_y0();
    for (int i = 0; i < nhits; i++) { Hit *h = &hits[i]; if (px >= h->x && px < h->x + h->w && py >= h->y && py < h->y + h->h) return h; }
    return NULL;
}
static int inside_panel(double x, double y) { return x >= X0 + FIL && x < X0 + FIL + PW && y >= top && y < top + PH; }

static void wifi_connect(Net *n, const char *pass) {
    snprintf(act_ssid, sizeof act_ssid, "%s", n->ssid); act_pw = pass != NULL;
    char msg[160]; snprintf(msg, sizeof msg, "Підключення до %s…", n->ssid);
    if (pass) { char *a[] = { "nmcli", "dev", "wifi", "connect", n->ssid, "password", (char *)pass, NULL }; act(A_WCONN, a, msg); }
    else if (n->known) { char *a[] = { "nmcli", "con", "up", "id", n->ssid, NULL }; act(A_WCONN, a, msg); }
    else if (!n->sec) { char *a[] = { "nmcli", "dev", "wifi", "connect", n->ssid, NULL }; act(A_WCONN, a, msg); }
    else { pw_open = 1; snprintf(pw_ssid, sizeof pw_ssid, "%s", n->ssid); pw[0] = 0; snprintf(status, sizeof status, "Введіть пароль і натисніть Enter"); }
}
static void pw_submit(void) {
    if (!pw_open || !pw[0]) return;
    for (int i = 0; i < nnet; i++) if (!strcmp(nets[i].ssid, pw_ssid)) { char p[128]; snprintf(p, sizeof p, "%s", pw); pw_open = 0; wifi_connect(&nets[i], p); memset(pw, 0, sizeof pw); return; }
    pw_open = 0;
}
static void click(double x, double y) {
    poke();
    if (!inside_panel(x, y)) { QUIT("click-outside"); return; }
    Hit *h = hit_at(x, y); if (!h) return;
    switch (h->type) {
    case H_WTOG: { char *a[] = { "nmcli", "radio", "wifi", wifi_on ? "off" : "on", NULL }; act(A_WTOG, a, wifi_on ? "Вимикаю Wi-Fi…" : "Вмикаю Wi-Fi…"); pw_open = 0; break; }
    case H_RESCAN: wexp = !wexp; pw_open = 0;
        if (wexp && !act_busy()) { char *a[] = { "nmcli", "dev", "wifi", "rescan", NULL }; act(A_RESCAN, a, "Пошук мереж…"); }
        break;
    case H_NET: {
        Net *n = &nets[h->idx];
        if (n->inuse) { snprintf(act_ssid, sizeof act_ssid, "%s", n->ssid); char *a[] = { "nmcli", "con", "down", "id", n->ssid, NULL }; act(A_WDOWN, a, "Відключаю…"); }
        else if (pw_open && !strcmp(pw_ssid, n->ssid)) pw_open = 0;
        else wifi_connect(n, NULL);
        break; }
    case H_PW: pw_submit(); break;
    case H_BTOG:
        if (bt_state) { char *a[] = { "timeout", "5", "bluetoothctl", "power", "off", NULL }; act(A_BTOG, a, "Вимикаю Bluetooth…"); }
        else { char *a[] = { "sh", "-c", "rfkill unblock bluetooth 2>/dev/null; timeout 5 bluetoothctl power on", NULL }; act(A_BTOG, a, "Вмикаю Bluetooth…"); }
        break;
    case H_BSCAN: bexp = !bexp;
        if (bexp && !act_busy()) { char *a[] = { "timeout", "12", "bluetoothctl", "--timeout", "10", "scan", "on", NULL }; act(A_BSCAN, a, "Пошук пристроїв…"); }
        else if (!bexp && jact.pid && jact.kind == A_BSCAN) { job_kill(&jact); status[0] = 0; refresh(); }
        break;
    case H_DEV: {
        Dev *d = &devs[h->idx]; snprintf(act_ssid, sizeof act_ssid, "%s", d->mac);
        if (d->conn) { char *a[] = { "timeout", "8", "bluetoothctl", "disconnect", d->mac, NULL }; act(A_BDIS, a, "Відключаю…"); }
        else if (d->paired) { char *a[] = { "timeout", "15", "bluetoothctl", "connect", d->mac, NULL }; act(A_BCONN, a, "Підключаю…"); }
        else { char *a[] = { "sh", "-c", "timeout 20 bluetoothctl pair \"$1\" && bluetoothctl trust \"$1\" && timeout 15 bluetoothctl connect \"$1\"", "sh", d->mac, NULL }; act(A_BCONN, a, "Сполучаю…"); }
        break; }
    }
    dirty_pane = 1;
}

static void p_enter(void *d, struct wl_pointer *p, uint32_t serial, struct wl_surface *s, wl_fixed_t x, wl_fixed_t y) {
    (void)d; (void)s; ptr_x = wl_fixed_to_double(x); ptr_y = wl_fixed_to_double(y);
    if (cth) { struct wl_cursor *c = wl_cursor_theme_get_cursor(cth, "left_ptr"); if (!c) c = wl_cursor_theme_get_cursor(cth, "default");
        if (c && c->image_count) { struct wl_cursor_image *im = c->images[0];
            if (!csurf) csurf = wl_compositor_create_surface(comp);
            wl_pointer_set_cursor(p, serial, csurf, im->hotspot_x, im->hotspot_y);
            wl_surface_attach(csurf, wl_cursor_image_get_buffer(im), 0, 0); wl_surface_damage(csurf, 0, 0, im->width, im->height); wl_surface_commit(csurf); } }
}
static void p_leave(void *d, struct wl_pointer *p, uint32_t s, struct wl_surface *f) { (void)d; (void)p; (void)s; (void)f; }
static void p_motion(void *d, struct wl_pointer *p, uint32_t t, wl_fixed_t x, wl_fixed_t y) {
    (void)d; (void)p; (void)t; ptr_x = wl_fixed_to_double(x); ptr_y = wl_fixed_to_double(y);
    if (inside_panel(ptr_x, ptr_y)) poke();   // рух миші повз панель не продовжує авто-таймаут
    Hit *h = hit_at(ptr_x, ptr_y); int nt = h ? h->type : 0, ni = h ? h->idx : 0;
    if (nt != hov_t || ni != hov_i) { hov_t = nt; hov_i = ni; dirty_pane = 1; }
}
static void p_button(void *d, struct wl_pointer *p, uint32_t s, uint32_t t, uint32_t b, uint32_t st) {
    (void)d; (void)p; (void)s; (void)t;
    if (st == WL_POINTER_BUTTON_STATE_PRESSED && (b == BTN_LEFT || b == BTN_RIGHT)) click(ptr_x, ptr_y);
}
static void p_axis(void *d, struct wl_pointer *p, uint32_t t, uint32_t a, wl_fixed_t v) { (void)d; (void)p; (void)t; (void)a; (void)v; }
static const struct wl_pointer_listener ptr_l = { p_enter, p_leave, p_motion, p_button, p_axis };

static void k_keymap(void *d, struct wl_keyboard *k, uint32_t fmt, int32_t fd, uint32_t size) {
    (void)d; (void)k;
    if (fmt != WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1) { close(fd); return; }
    char *m = mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0); close(fd); if (m == MAP_FAILED) return;
    if (!xctx) xctx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    struct xkb_keymap *km = xkb_keymap_new_from_string(xctx, m, XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS);
    munmap(m, size); if (!km) return;
    if (kst) xkb_state_unref(kst); if (kmap) xkb_keymap_unref(kmap);
    kmap = km; kst = xkb_state_new(km);
}
static void k_enter(void *d, struct wl_keyboard *k, uint32_t s, struct wl_surface *f, struct wl_array *a) { (void)d; (void)k; (void)s; (void)f; (void)a; }
static void k_leave(void *d, struct wl_keyboard *k, uint32_t s, struct wl_surface *f) { (void)d; (void)k; (void)s; (void)f; }
static void k_key(void *d, struct wl_keyboard *k, uint32_t s, uint32_t t, uint32_t key, uint32_t st) {
    (void)d; (void)k; (void)s; (void)t;
    if (st != WL_KEYBOARD_KEY_STATE_PRESSED || !kst) return;
    poke();
    xkb_keysym_t sym = xkb_state_key_get_one_sym(kst, key + 8);
    if (sym == XKB_KEY_Escape) { if (pw_open) { pw_open = 0; memset(pw, 0, sizeof pw); status[0] = 0; dirty_pane = 1; } else QUIT("esc"); return; }
    if (!pw_open) return;
    size_t n = strlen(pw);
    if (sym == XKB_KEY_Return || sym == XKB_KEY_KP_Enter) pw_submit();
    else if (sym == XKB_KEY_BackSpace) { while (n > 0 && (pw[n - 1] & 0xC0) == 0x80) n--; if (n > 0) n--; pw[n] = 0; }
    else { char u[8]; int l = xkb_state_key_get_utf8(kst, key + 8, u, sizeof u); if (l > 0 && (unsigned char)u[0] >= 0x20 && u[0] != 0x7f && n + l < sizeof pw - 1) { memcpy(pw + n, u, l); pw[n + l] = 0; } }
    dirty_pane = 1;
}
static void k_mods(void *d, struct wl_keyboard *k, uint32_t s, uint32_t dep, uint32_t lat, uint32_t lck, uint32_t grp) {
    (void)d; (void)k; (void)s; if (kst) xkb_state_update_mask(kst, dep, lat, lck, 0, 0, grp);
}
static const struct wl_keyboard_listener kbd_l = { k_keymap, k_enter, k_leave, k_key, k_mods };
static void seat_caps(void *d, struct wl_seat *s, uint32_t caps) {
    (void)d;
    static struct wl_pointer *ptr; static struct wl_keyboard *kbd;
    if ((caps & WL_SEAT_CAPABILITY_POINTER) && !ptr) { ptr = wl_seat_get_pointer(s); wl_pointer_add_listener(ptr, &ptr_l, NULL); }
    if ((caps & WL_SEAT_CAPABILITY_KEYBOARD) && !kbd) { kbd = wl_seat_get_keyboard(s); wl_keyboard_add_listener(kbd, &kbd_l, NULL); }
}
static const struct wl_seat_listener seat_l = { seat_caps };

// кадр: панель = pane, обрізана анімованою формою kosd (розкриття з пілюлі, вигини біля верхнього краю)
static void compose(uint32_t *px) {
    const int RH = PHMAX + 2;
    for (int y = top; y < top + RH && y < sh_; y++) memset(px + (size_t)y * sw + X0, 0, PWT * 4);
    float s = vis, v1 = fminf(s, 1);
    float bw = PW * (0.82f + 0.18f * clampf(s, 0, 1.03f)), bh = 14 + (PH - 14) * s;
    if (bw > PW) bw = PW;
    if (bh > PH + 6) bh = PH + 6;
    float xl = PWT / 2.0f - bw / 2, xr = PWT / 2.0f + bw / 2, rr = fminf(RAD, bh * 0.5f), fr = FIL * clampf(s * 1.4f, 0, 1);
    float ca = clampf((s - 0.5f) / 0.4f, 0, 1);
    int off = (int)(PH * v1) - PH;                           // вміст «виїжджає» згори разом із панеллю
    for (int y = 0; y < (int)ceilf(bh) + 1 && y < RH && top + y < sh_; y++) for (int x = 0; x < PWT; x++) {
        float fx = x + .5f, fy = y + .5f;
        float a = cov(sd_rbox(fx, fy, PWT / 2.0f, bh / 2.0f - rr, bw / 2.0f, bh / 2.0f + rr, rr));
        if (fr > 0.5f) {
            if (fx < xl && fx > xl - fr && fy < fr) a = fmaxf(a, clampf(sqrtf((fx - xl + fr) * (fx - xl + fr) + (fy - fr) * (fy - fr)) - fr + 0.5f, 0, 1));
            if (fx > xr && fx < xr + fr && fy < fr) a = fmaxf(a, clampf(sqrtf((fx - xr - fr) * (fx - xr - fr) + (fy - fr) * (fy - fr)) - fr + 0.5f, 0, 1));
        }
        if (a <= 0) continue;
        uint32_t c = 0; int py = y - off;
        if (ca > 0 && py >= 0 && py < PH) c = pane[py * PWT + x];
        a *= clampf(s * 2.2f, 0, 1);
        uint32_t al = (uint32_t)(a * 255 + .5f), k = (uint32_t)(ca * a * 256);
        uint32_t r = ((c >> 16) & 255) * k >> 8, g = ((c >> 8) & 255) * k >> 8, b = (c & 255) * k >> 8;
        px[(size_t)(top + y) * sw + X0 + x] = al << 24 | r << 16 | g << 8 | b;
    }
}

static int abstract_addr(struct sockaddr_un *a) {
    memset(a, 0, sizeof *a); a->sun_family = AF_UNIX;
    int n = snprintf(a->sun_path + 1, sizeof a->sun_path - 1, "knet.%u", (unsigned)getuid());
    return offsetof(struct sockaddr_un, sun_path) + 1 + n;
}
static int got_close(int us) {                          // «закрити» від іншого екземпляра свого користувача
    int got = 0;
    for (;;) {
        char b[16]; union { struct cmsghdr h; char buf[CMSG_SPACE(sizeof(struct ucred))]; } cm;
        struct iovec io = { b, sizeof b };
        struct msghdr mh = { .msg_iov = &io, .msg_iovlen = 1, .msg_control = cm.buf, .msg_controllen = sizeof cm.buf };
        ssize_t r = recvmsg(us, &mh, MSG_DONTWAIT);
        if (r < 0) { if (errno == EINTR) continue; break; }
        struct cmsghdr *c = CMSG_FIRSTHDR(&mh); struct ucred cr;
        if (!c || c->cmsg_level != SOL_SOCKET || c->cmsg_type != SCM_CREDENTIALS) continue;
        memcpy(&cr, CMSG_DATA(c), sizeof cr); if (cr.uid == getuid()) got = 1;
    }
    return got;
}
static void hypr_request(const char *req, char *out, size_t sz) {   // з kosd.c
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

int main(void) {
    signal(SIGPIPE, SIG_IGN);
    struct sockaddr_un sa; int sl = abstract_addr(&sa);
    int us = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0); if (us < 0) return 1;
    { int one = 1; setsockopt(us, SOL_SOCKET, SO_PASSCRED, &one, sizeof one); }
    if (bind(us, (struct sockaddr *)&sa, sl)) {             // панель уже відкрита → закриваємо її
        if (errno == EADDRINUSE) sendto(us, "close", 5, 0, (struct sockaddr *)&sa, sl);
        return 0;
    }
    refresh();

    struct wl_display *dpy = wl_display_connect(NULL); if (!dpy) return 1;
    struct wl_registry *reg = wl_display_get_registry(dpy);
    wl_registry_add_listener(reg, &reg_l, NULL); wl_display_roundtrip(dpy);
    if (!comp || !shm || !lsh) return 1;
    if (seat) wl_seat_add_listener(seat, &seat_l, NULL);
    { const char *cs = getenv("XCURSOR_SIZE"); cth = wl_cursor_theme_load(getenv("XCURSOR_THEME"), cs ? atoi(cs) : 24, shm); }
    font_ok = !font_open(&F, "/usr/share/fonts/apple-fonts/SF-Compact.ttf") || !font_open(&F, "/usr/share/fonts/TTF/DejaVuSans.ttf") || !font_open(&F, "/usr/share/fonts/noto/NotoSans-Regular.ttf");

    surf = wl_compositor_create_surface(comp);
    lsurf = zwlr_layer_shell_v1_get_layer_surface(lsh, surf, NULL, ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY, "knet");
    zwlr_layer_surface_v1_add_listener(lsurf, &ls_l, NULL);
    zwlr_layer_surface_v1_set_size(lsurf, 0, 0);
    zwlr_layer_surface_v1_set_anchor(lsurf, 15);            // на весь екран (прозоро) — щоб ловити клік повз панель
    zwlr_layer_surface_v1_set_exclusive_zone(lsurf, -1);
    zwlr_layer_surface_v1_set_keyboard_interactivity(lsurf, 1);
    wl_surface_commit(surf);
    while (!configured && !closed_ && wl_display_dispatch(dpy) >= 0) {}
    if (closed_ || sw < PWT || sh_ < 100) return 1;

    size_t bsz = (size_t)sw * sh_ * 4;
    int fd = memfd_create("knet", MFD_CLOEXEC); if (fd < 0 || ftruncate(fd, bsz * 2)) return 1;
    uint8_t *mem = mmap(NULL, bsz * 2, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0); if (mem == MAP_FAILED) return 1;
    struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, bsz * 2);
    for (int i = 0; i < 2; i++) {
        pix[i] = (uint32_t *)(mem + i * bsz);
        buf[i] = wl_shm_pool_create_buffer(pool, i * bsz, sw, sh_, sw * 4, WL_SHM_FORMAT_ARGB8888);
        wl_buffer_add_listener(buf[i], &b_l, &busy[i]);
    }
    wl_shm_pool_destroy(pool); close(fd);

    // як у kosd: якщо панель (waybar) видно — виїжджаємо з-під неї, у fullscreen — від верху
    { const char *e = getenv("KOSD_BAR"); int bar = e ? atoi(e) : 30; char b[1024]; hypr_request("j/activeworkspace", b, sizeof b);
      const char *h = strstr(b, "\"hasfullscreen\":"); int fs = 0; if (h) { h += 16; while (*h == ' ') h++; fs = *h == 't'; }
      top = fs ? 0 : bar; }
    X0 = (sw - PWT) / 2;
    if (top + PHMAX + 2 > sh_) top = 0;

    int cur = 0, phase = 0; double ph_start = now_ms(); float v0 = 0; poke();
    for (;;) {
        double t = now_ms();
        if (quit && phase != 2) { phase = 2; ph_start = t; v0 = vis; }
        if (phase == 0) { vis = spring((t - ph_start) / IN_MS); if (t - ph_start >= IN_MS) { vis = 1; phase = 1; } dirty = 1; }
        else if (phase == 2) { vis = v0 * (1 - ease_io((t - ph_start) / OUT_MS)); dirty = 1; if (t - ph_start >= OUT_MS) break; }
        if (dirty_pane) { render_pane(); dirty_pane = 0; dirty = 1; }
        if (dirty && frame_ready) {
            if (busy[cur]) cur ^= 1;
            if (!busy[cur]) {
                compose(pix[cur]);
                wl_surface_attach(surf, buf[cur], 0, 0); wl_surface_damage_buffer(surf, X0, top, PWT, PHMAX + 2); busy[cur] = 1; dirty = 0;
                fcb = wl_surface_frame(surf); wl_callback_add_listener(fcb, &fr_l, NULL); frame_ready = 0;
                wl_surface_commit(surf);
            }
        }
        wl_display_flush(dpy);
        int animating = phase != 1;
        if (jact.pid || jref.pid || pw_open) { if (idle_until < t + 3000) idle_until = t + 3000; }
        int to = animating ? (frame_ready ? 4 : 100) : (int)(idle_until - t); if (to < 0) to = 0;
        while (wl_display_prepare_read(dpy) != 0) wl_display_dispatch_pending(dpy);
        struct pollfd pf[4] = { { wl_display_get_fd(dpy), POLLIN, 0 }, { us, POLLIN, 0 }, { jref.fd, POLLIN, 0 }, { jact.fd, POLLIN, 0 } };
        int n = poll(pf, 4, to);
        if (n == 0 && !frame_ready) { if (fcb) { wl_callback_destroy(fcb); fcb = NULL; } frame_ready = 1; }
        if (n > 0 && (pf[0].revents & (POLLIN | POLLHUP | POLLERR))) { if (wl_display_read_events(dpy) < 0) break; wl_display_dispatch_pending(dpy); } else wl_display_cancel_read(dpy);
        if (closed_) { why = "layer-closed"; break; }
        if (n > 0 && (pf[1].revents & POLLIN) && got_close(us)) QUIT("toggle");
        if (n > 0 && jref.fd >= 0 && (pf[2].revents & (POLLIN | POLLHUP)) && job_read(&jref)) {
            parse_ref(jref.out); dirty_pane = 1; if (ref_again) { ref_again = 0; refresh(); }
        }
        if (n > 0 && jact.fd >= 0 && (pf[3].revents & (POLLIN | POLLHUP)) && job_read(&jact)) { act_done(); dirty_pane = 1; }
        if (phase == 1 && !quit && now_ms() >= idle_until) QUIT("idle");
    }
    if (getenv("KNET_DEBUG")) fprintf(stderr, "knet: exit (%s)\n", why);
    if (jact.pid && (jact.kind == A_RESCAN || jact.kind == A_BSCAN)) job_kill(&jact);   // підключення nmcli/bluetoothctl доробляють самі
    job_kill(&jref);
    memset(pw, 0, sizeof pw);
    wl_display_flush(dpy);
    return 0;
}
