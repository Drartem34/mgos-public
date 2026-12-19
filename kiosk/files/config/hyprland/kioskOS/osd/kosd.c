// kosd — OSD для kiosk: гучність / яскравість екрана / підсвітка клавіатури.
// Не демон: кожне натискання клавіші запускає `kosd <тип> <дія>`, він змінює значення і показує плашку.
// Перший запуск стає «екземпляром» (ловить повідомлення на абстрактному сокеті), наступні лише шлють йому
// нове значення і одразу виходять. Через ~1.2 с після останньої зміни плашка ховається і процес завершується.
// Малювання — програмно у wl_shm (2 буфери по ~40 КБ), без GTK/cairo/шрифтів. Простій = 0 CPU (poll без таймерів).
//
//   kosd vol up|down|mute|show     kosd bri up|down|upf|downf|show     kosd kbd up|down|show
//   kosd trk next|prev|toggle|show — playerctl + плашка «значок + назва — виконавець». Текст малюється мінімальним
//   TrueType-растеризатором (SF Compact з /usr/share/fonts): шрифт мапиться в пам'ять лише на час рендера рядка, кеша немає.
//   kosd mic toggle|up|down|show — мікрофон (@DEFAULT_AUDIO_SOURCE@);  kosd caps — стан Caps Lock (LED у sysfs, bindl на Caps_Lock)
//   kosd bat — батарея/зарядка (sysfs, зелена/червона доріжка);  kosd shot <файл.png> — «Знімок збережено» з мініатюрою
//   kosd mode cycle — режим живлення (powerprofilesctl)
// «Острів»: поки плашка повністю розкрита, її тіло приймає вказівник — наведення тримає її відкритою,
// клік по треку = play/pause, по іншій плашці = згорнути. Поза тілом — клік наскрізь.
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
#include <dirent.h>
#include <time.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <setjmp.h>
#include <sys/stat.h>
#include <png.h>
#include <jpeglib.h>
#include <wayland-client.h>
#include "wlr-layer-shell.h"
#include "xdg-shell.h"

extern char **environ;

#define BWV 236           // ширина тіла плашки (гучність/яскравість)
#define BWT 320           // ширина тіла плашки треку (найширша → розмір поверхні)
#define FIL 12            // «вигин» біля країв екрана (плашка вливається в верхню межу)
#define W (BWT + 2 * FIL) // ширина буфера/поверхні
#define H 38
#define TX0 (FIL + 40)    // початок тексту в координатах плашки
#define TW (BWT - 40 - 16)// ширина області тексту
#define R 15              // радіус нижніх кутів
#define HOLD_MS 1200
#define IN_MS 420
#define OUT_MS 200

enum { K_VOL, K_BRI, K_KBD, K_TRK, K_MODE, K_MIC, K_CAPS, K_BAT, K_SHOT, K_N };   // нові — лише в кінець (протокол сокета)
#define IS_TXT(k) ((k) == K_TRK || (k) == K_MODE || (k) == K_CAPS || (k) == K_SHOT)   // плашка з текстом
#define AS 28             // сторона квадрата обкладинки (пікселі)
static char gtxt[232], gart[200]; static int txt_new;     // текст треку («назва — виконавець») і шлях до файла обкладинки
static uint8_t art_px[AS * AS * 3]; static int art_ok;     // обкладинка, зменшена до AS×AS (RGB)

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
    if (n <= 0) return -1;
    b[n] = 0; return atoi(b);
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
        if (snprintf(out, sz, "%s/%s", dir, e->d_name) >= (int)sz) continue;
        ok = 0; break;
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

// батарея: pct = заряд, *chg = 1 якщо заряджається/повна (sysfs power_supply, перший BAT*)
static int do_bat(int *pct, int *chg) {
    char dev[256], p[300], st[32] = "";
    if (first_dev("/sys/class/power_supply", "BAT", dev, sizeof dev)) return -1;
    snprintf(p, sizeof p, "%s/capacity", dev); int c = read_int(p); if (c < 0) return -1;
    snprintf(p, sizeof p, "%s/status", dev);
    int fd = open(p, O_RDONLY); if (fd >= 0) { int n = read(fd, st, sizeof st - 1); close(fd); st[n > 0 ? n : 0] = 0; }
    *pct = c > 100 ? 100 : c; *chg = st[0] == 'C' || st[0] == 'F';   // Charging / Full
    return 0;
}

static int do_action(int kind, const char *act, int *pct, int *muted) {
    *muted = 0;
    if (kind == K_VOL || kind == K_MIC) {
        char *node = kind == K_VOL ? "@DEFAULT_AUDIO_SINK@" : "@DEFAULT_AUDIO_SOURCE@";
        if (!strcmp(act, "up")) { char *a[] = {"wpctl","set-volume","-l","1.0",node,"5%+",NULL}; run_wait(a); }
        else if (!strcmp(act, "down")) { char *a[] = {"wpctl","set-volume",node,"5%-",NULL}; run_wait(a); }
        else if (!strcmp(act, "mute") || !strcmp(act, "toggle")) { char *a[] = {"wpctl","set-mute",node,"toggle",NULL}; run_wait(a); }
        char *g[] = {"wpctl","get-volume",node,NULL};
        char b[96]; if (run_read(g, b, sizeof b)) return -1;
        double v; if (sscanf(b, "Volume: %lf", &v) != 1) return -1;
        *pct = (int)(v * 100 + 0.5); *muted = strstr(b, "MUTED") != NULL; return 0;
    }
    if (kind == K_BAT) return do_bat(pct, muted);
    char dev[256];
    int show = !strcmp(act, "show");                       // лише показати поточне значення
    if (kind == K_BRI) {
        if (first_dev("/sys/class/backlight", NULL, dev, sizeof dev)) return -1;
        int fine = act[strlen(act) - 1] == 'f';
        int dir = act[0] == 'u' ? 1 : -1;
        int minv = 1;
        char pm[300]; snprintf(pm, sizeof pm, "%s/max_brightness", dev);
        int m = read_int(pm); if (m > 0 && !fine) minv = m / 100 > 0 ? m / 100 : 1;
        if (show) { char pb[300]; snprintf(pb, sizeof pb, "%s/brightness", dev); int c = read_int(pb); if (m <= 0 || c < 0) return -1; *pct = (int)(c * 100.0 / m + 0.5); return 0; }
        return step_dev(dev, dir, fine ? 1 : 5, minv, pct);
    }
    // клавіатура: рівні 0..max (Samsung: 0–3), крок = один рівень
    if (first_dev("/sys/class/leds", "kbd_backlight", dev, sizeof dev)) return -1;
    char pb[300], pm[300]; snprintf(pb, sizeof pb, "%s/brightness", dev); snprintf(pm, sizeof pm, "%s/max_brightness", dev);
    int mx = read_int(pm), cur = read_int(pb); if (mx <= 0 || cur < 0) return -1;
    int nv = show ? cur : cur + (act[0] == 'u' ? 1 : -1); if (nv > mx) nv = mx; if (nv < 0) nv = 0;
    if (!show && write_int(pb, nv)) return -1;
    *pct = nv * 100 / mx; return 0;
}

// ───────────── трек: playerctl ─────────────
static char gpl[96];                               // обраний музичний плеєр (порожньо — default playerctl)
static void read_meta(char *out, size_t sz) {      // "плеєр\tназва\tвиконавець\tartUrl"; порожньо — немає програвача
    char *a[] = {"playerctl", "-p", gpl, "metadata", "--format", "{{playerName}}\t{{title}}\t{{artist}}\t{{mpris:artUrl}}", NULL};
    if (!gpl[0]) { a[1] = "metadata"; a[2] = "--format"; a[3] = a[5]; a[4] = NULL; }
    run_read(a, out, sz);
    char *nl = strchr(out, '\n'); if (nl) *nl = 0;
}

// лише музичні плеєри (не браузери/відео)
static int is_music_player(const char *n) {
    static const char *ok[] = { "spotify", "spotifyd", "spotify_player", "strawberry", "rhythmbox", "mpd", "mpdris2", "cmus", "deadbeef",
        "amberol", "lollypop", "elisa", "youtube-music", "youtube_music", "ytmusic", "tauon", "audacious", "clementine", "quodlibet",
        "musikcube", "ncspot", "gmusicbrowser", "sayonara", "feishin", "supersonic", "g4music", "psst", NULL };
    for (int i = 0; ok[i]; i++) if (!strcasecmp(n, ok[i]) || (!strncasecmp(n, ok[i], strlen(ok[i])) && n[strlen(ok[i])] == '.')) return 1;   // «name.instanceN»
    return 0;
}
// перший музичний плеєр зі списку `playerctl -l` (браузер може стояти першим) → gpl
static void pick_player(void) {
    char l[1024]; char *a[] = {"playerctl", "-l", NULL}; gpl[0] = 0;
    run_read(a, l, sizeof l);
    for (char *s = l, *e; s && *s; s = e ? e + 1 : NULL) {
        e = strchr(s, '\n'); if (e) *e = 0;
        if (*s && strlen(s) < sizeof gpl && is_music_player(s)) { strcpy(gpl, s); return; }
        if (!e) break;
    }
}

// ───────────── обкладинка ─────────────
#define ART_MAX (2 * 1024 * 1024)
static void art_dir(char *out, size_t sz) {
    const char *h = getenv("HOME"); snprintf(out, sz, "%s/.cache/kosd-art", h && *h ? h : "/tmp");
}
static void art_trim(const char *dir) {            // залишає ~20 найновіших файлів
    DIR *d = opendir(dir); if (!d) return;
    struct { char n[64]; time_t t; } f[256]; int n = 0; struct dirent *e;
    while ((e = readdir(d)) && n < 256) { if (e->d_name[0] == '.' || strlen(e->d_name) >= 64) continue; struct stat st;
        if (fstatat(dirfd(d), e->d_name, &st, 0) || !S_ISREG(st.st_mode)) continue;
        strcpy(f[n].n, e->d_name); f[n].t = st.st_mtime; n++; }
    for (int pass = n; pass > 20; pass--) {          // видаляє найстаріший
        int o = 0; for (int i = 1; i < n; i++) if (f[i].t < f[o].t) o = i;
        unlinkat(dirfd(d), f[o].n, 0); f[o] = f[--n];
    }
    closedir(d);
}
// artUrl → шлях до локального файла (file:// або https через curl без shell); "" — немає
static void art_fetch(const char *url, char *out, size_t sz) {
    out[0] = 0;
    if (!strncmp(url, "file://", 7)) {
        char *o = out; const char *s = url + 7; size_t i = 0;
        while (*s && i + 1 < sz) { if (s[0] == '%' && s[1] && s[2]) { char h[3] = { s[1], s[2], 0 }; *o++ = (char)strtol(h, NULL, 16); s += 3; } else *o++ = *s++; i++; }
        *o = 0;
        struct stat st; if (stat(out, &st) || !S_ISREG(st.st_mode) || st.st_size > ART_MAX) out[0] = 0;
        return;
    }
    if (strncmp(url, "https://", 8) || strlen(url) > 400) return;
    char dir[160], tmp[240], fin[200]; art_dir(dir, sizeof dir);
    mkdir(dir, 0700); chmod(dir, 0700);
    uint64_t h = 1469598103934665603ull; for (const char *c = url; *c; c++) { h ^= (unsigned char)*c; h *= 1099511628211ull; }
    snprintf(fin, sizeof fin, "%s/%016llx", dir, (unsigned long long)h);
    struct stat st;
    if (!stat(fin, &st) && st.st_size > 0) { snprintf(out, sz, "%s", fin); utimensat(AT_FDCWD, fin, NULL, 0); return; }
    snprintf(tmp, sizeof tmp, "%s.tmp%d", fin, (int)getpid());
    char *a[] = {"curl", "-sS", "-L", "--max-time", "3", "--max-filesize", "2097152", "--proto", "=https", "--proto-redir", "=https", "-o", tmp, "--", (char *)url, NULL};
    int rc = run_wait(a);
    if (rc == 0 && !stat(tmp, &st) && st.st_size > 0 && st.st_size <= ART_MAX && !rename(tmp, fin)) { snprintf(out, sz, "%s", fin); art_trim(dir); }
    else unlink(tmp);
}

// декодування JPEG/PNG → RGB; повертає malloc-буфер або NULL
static jmp_buf jb;
static void jerr(j_common_ptr c) { (void)c; longjmp(jb, 1); }
static uint8_t *decode_img(const char *path, int *w, int *h) {
    FILE *f = fopen(path, "rb"); if (!f) return NULL;
    uint8_t mg[4] = {0}; if (fread(mg, 1, 4, f) < 4) { fclose(f); return NULL; }
    rewind(f);
    uint8_t *volatile rgb = NULL;
    if (mg[0] == 0xFF && mg[1] == 0xD8) {
        struct jpeg_decompress_struct ci; struct jpeg_error_mgr je;
        ci.err = jpeg_std_error(&je); je.error_exit = jerr;
        if (setjmp(jb)) { jpeg_destroy_decompress(&ci); fclose(f); free(rgb); return NULL; }
        jpeg_create_decompress(&ci); jpeg_stdio_src(&ci, f); jpeg_read_header(&ci, TRUE);
        ci.out_color_space = JCS_RGB;
        int sc = 1; while (sc < 8 && (int)ci.image_width / (sc * 2) >= 2 * AS && (int)ci.image_height / (sc * 2) >= 2 * AS) sc *= 2;
        ci.scale_num = 1; ci.scale_denom = sc;
        jpeg_start_decompress(&ci);
        if (ci.output_width > 4096 || ci.output_height > 4096 || ci.output_components != 3) { jpeg_destroy_decompress(&ci); fclose(f); return NULL; }
        *w = ci.output_width; *h = ci.output_height; rgb = malloc((size_t)*w * *h * 3);
        while (ci.output_scanline < ci.output_height) { JSAMPROW rw = rgb + (size_t)ci.output_scanline * *w * 3; jpeg_read_scanlines(&ci, &rw, 1); }
        jpeg_finish_decompress(&ci); jpeg_destroy_decompress(&ci); fclose(f); return rgb;
    }
    fclose(f);
    if (mg[0] == 0x89 && mg[1] == 'P') {
        png_image im; memset(&im, 0, sizeof im); im.version = PNG_IMAGE_VERSION;
        if (!png_image_begin_read_from_file(&im, path)) return NULL;
        if (im.width > 4096 || im.height > 4096) { png_image_free(&im); return NULL; }
        im.format = PNG_FORMAT_RGB;                                   // альфа змішується з чорним
        rgb = malloc(PNG_IMAGE_SIZE(im));
        if (!rgb || !png_image_finish_read(&im, NULL, rgb, 0, NULL)) { free(rgb); png_image_free(&im); return NULL; }
        *w = im.width; *h = im.height; png_image_free(&im); return rgb;
    }
    return NULL;
}
// завантажує обкладинку в art_px (центральний квадрат, усереднення за площею)
static void art_load(const char *path) {
    art_ok = 0; if (!path[0]) return;
    int w, h; uint8_t *src = decode_img(path, &w, &h); if (!src) return;
    int s = w < h ? w : h, x0 = (w - s) / 2, y0 = (h - s) / 2;
    if (s >= 2) {
        for (int y = 0; y < AS; y++) for (int x = 0; x < AS; x++) {
            int xa = x * s / AS, xb = (x + 1) * s / AS, ya = y * s / AS, yb = (y + 1) * s / AS; if (xb <= xa) xb = xa + 1; if (yb <= ya) yb = ya + 1;
            unsigned acc[3] = {0, 0, 0}, n = 0;
            for (int j = ya; j < yb; j++) for (int i = xa; i < xb; i++) { const uint8_t *p = src + ((size_t)(y0 + j) * w + x0 + i) * 3; acc[0] += p[0]; acc[1] += p[1]; acc[2] += p[2]; n++; }
            for (int c = 0; c < 3; c++) art_px[(y * AS + x) * 3 + c] = acc[c] / n;
        }
        art_ok = 1;
    }
    free(src);
}

// виконує дію, чекає оновлення метаданих і формує txt = "назва — виконавець"; icon: 0 next, 1 prev, 2 toggle
static int do_trk(const char *act, int *icon, char *txt, size_t sz) {
    int show = !strcmp(act, "show");                                     // лише показати поточний трек (без дії)
    *icon = !strcmp(act, "next") ? 0 : !strcmp(act, "prev") ? 1 : !strcmp(act, "toggle") || show ? 2 : -1;
    if (*icon < 0) return -1;
    char before[700], cur[700];
    pick_player(); read_meta(before, sizeof before);
    char *nx[] = {"playerctl", "-p", gpl, "next", NULL}, *pv[] = {"playerctl", "-p", gpl, "previous", NULL}, *tg[] = {"playerctl", "-p", gpl, "play-pause", NULL};
    char **cmd = *icon == 0 ? nx : *icon == 1 ? pv : tg;
    if (!gpl[0]) { cmd[1] = cmd[3]; cmd[2] = NULL; }                    // музичного плеєра немає — default playerctl
    char pl[64] = ""; { const char *t = strchr(before, '\t'); size_t n = t ? (size_t)(t - before) : strlen(before); if (n < sizeof pl) { memcpy(pl, before, n); pl[n] = 0; } }
    if (!before[0] || !is_music_player(pl)) { if (!show) run_wait(cmd); return -1; }   // не музичний плеєр (або немає) — дію виконуємо, плашки немає
    if (!show) run_wait(cmd);
    memcpy(cur, before, sizeof cur);
    if (*icon < 2) for (int i = 0; i < 5; i++) {                         // плеєр міняє трек не миттєво
        usleep(80000); read_meta(cur, sizeof cur);
        if (cur[0] && strcmp(cur, before)) break;
    }
    char *tab = strchr(cur, '\t'); if (!tab) return -1;
    char *title = tab + 1, *art = "", *url = "";
    if ((tab = strchr(title, '\t'))) { *tab = 0; art = tab + 1; if ((tab = strchr(art, '\t'))) { *tab = 0; url = tab + 1; } }
    gart[0] = 0; if (url[0]) art_fetch(url, gart, sizeof gart);
    for (char *c = gart; *c; c++) if ((unsigned char)*c < 32) { gart[0] = 0; break; }
    if (!title[0] && !art[0]) return -1;
    if (art[0] && title[0]) snprintf(txt, sz, "%.110s \xE2\x80\x94 %.110s", title, art);   // решту все одно обріже рендер
    else snprintf(txt, sz, "%.220s", title[0] ? title : art);
    for (char *c = txt; *c; c++) if ((unsigned char)*c < 32) *c = ' ';
    return 0;
}

// ───────────── мінімальний TrueType-растеризатор (glyf, cmap 4/12, складені гліфи) ─────────────
typedef struct { const uint8_t *d; size_t n; const uint8_t *glyf, *loca, *cmap, *hmtx; size_t glyfn; int locfmt, nglyph, nhm, upm, cmfmt; uint32_t cmoff; } Font;
static unsigned u16(const uint8_t *p) { return p[0] << 8 | p[1]; }
static int s16(const uint8_t *p) { return (int16_t)u16(p); }
static uint32_t u32(const uint8_t *p) { return (uint32_t)u16(p) << 16 | u16(p + 2); }

static int font_open(Font *F, const char *path) {
    memset(F, 0, sizeof *F);
    int fd = open(path, O_RDONLY | O_CLOEXEC); if (fd < 0) return -1;
    off_t sz = lseek(fd, 0, SEEK_END);
    if (sz < 256) { close(fd); return -1; }
    void *m = mmap(NULL, sz, PROT_READ, MAP_PRIVATE, fd, 0); close(fd);
    if (m == MAP_FAILED) return -1;
    F->d = m; F->n = sz;
    uint32_t ver = u32(F->d); int nt = u16(F->d + 4);
    if ((ver != 0x00010000 && ver != 0x74727565) || 12 + 16 * nt > sz) goto bad;
    const uint8_t *head = NULL, *maxp = NULL, *hhea = NULL; size_t cmapn = 0, locan = 0, hmtxn = 0;
    for (int i = 0; i < nt; i++) {
        const uint8_t *r = F->d + 12 + 16 * i; uint32_t off = u32(r + 8), len = u32(r + 12);
        if ((uint64_t)off + len > (uint64_t)sz) continue;
        const uint8_t *t = F->d + off;
        if (!memcmp(r, "head", 4) && len >= 54) head = t;
        else if (!memcmp(r, "maxp", 4) && len >= 6) maxp = t;
        else if (!memcmp(r, "hhea", 4) && len >= 36) hhea = t;
        else if (!memcmp(r, "glyf", 4)) { F->glyf = t; F->glyfn = len; }
        else if (!memcmp(r, "loca", 4)) { F->loca = t; locan = len; }
        else if (!memcmp(r, "cmap", 4)) { F->cmap = t; cmapn = len; }
        else if (!memcmp(r, "hmtx", 4)) { F->hmtx = t; hmtxn = len; }
    }
    if (!head || !maxp || !hhea || !F->glyf || !F->loca || !F->cmap || !F->hmtx) goto bad;
    F->upm = u16(head + 18); F->locfmt = s16(head + 50); F->nglyph = u16(maxp + 4); F->nhm = u16(hhea + 34);
    if (F->upm < 16 || F->nhm < 1 || F->nglyph < 1 || locan < (size_t)(F->nglyph + 1) * (F->locfmt ? 4 : 2) || hmtxn < (size_t)F->nhm * 4) goto bad;
    int ntab = u16(F->cmap + 2); uint32_t best = 0; int bf = 0;
    for (int i = 0; i < ntab && 4 + 8 * (i + 1) <= (int)cmapn; i++) {
        const uint8_t *r = F->cmap + 4 + 8 * i; int pl = u16(r), en = u16(r + 2); uint32_t off = u32(r + 4);
        if (off + 16 > cmapn) continue;
        int fmt = u16(F->cmap + off);
        if ((pl == 3 && en == 10 && fmt == 12) || (!bf && ((pl == 3 && en == 1) || pl == 0) && (fmt == 4 || fmt == 12))) { best = off; bf = fmt; if (fmt == 12 && pl == 3) break; }
    }
    if (!bf) goto bad;
    F->cmoff = best; F->cmfmt = bf; return 0;
bad:
    munmap(m, sz); F->d = NULL; return -1;
}
static void font_close(Font *F) { if (F->d) munmap((void *)F->d, F->n); F->d = NULL; }

static int glyph_of(const Font *F, uint32_t cp) {
    const uint8_t *p = F->cmap + F->cmoff;
    if (F->cmfmt == 12) {
        uint32_t ng = u32(p + 12);
        if (16 + (uint64_t)ng * 12 > F->n - (size_t)(p - F->d)) return 0;
        for (uint32_t i = 0; i < ng; i++) { const uint8_t *g = p + 16 + 12 * i; if (cp >= u32(g) && cp <= u32(g + 4)) return u32(g + 8) + (cp - u32(g)); }
        return 0;
    }
    if (cp > 0xFFFF) return 0;
    int sc = u16(p + 6) / 2;
    if ((size_t)(p - F->d) + 16 + 8 * (size_t)sc + 2 > F->n) return 0;
    const uint8_t *en = p + 14, *st = p + 16 + 2 * sc, *dl = p + 16 + 4 * sc, *ro = p + 16 + 6 * sc;
    for (int i = 0; i < sc; i++) {
        if (cp > u16(en + 2 * i)) continue;
        if (cp < u16(st + 2 * i)) return 0;
        int r = u16(ro + 2 * i), g;
        if (!r) g = (cp + u16(dl + 2 * i)) & 0xFFFF;
        else {
            const uint8_t *q = ro + 2 * i + r + 2 * (cp - u16(st + 2 * i));
            if (q + 2 > F->d + F->n) return 0;
            g = u16(q); if (g) g = (g + u16(dl + 2 * i)) & 0xFFFF;
        }
        return g;
    }
    return 0;
}
static int advance(const Font *F, int g) { return u16(F->hmtx + 4 * (g < F->nhm ? g : F->nhm - 1)); }

#define MAXP 1500
#define MAXC 120
typedef struct { float x, y; int on; } Pt;
static Pt gp[MAXP]; static int gend[MAXC], gnp, gnc; static uint8_t gfl[MAXP];

// додає контури гліфа g (з афінним перетворенням m = a b c d e f) у gp/gend
static int load_glyph(const Font *F, int g, const float m[6], int depth) {
    if (g < 0 || g >= F->nglyph || depth > 3) return -1;
    uint32_t o0, o1;
    if (F->locfmt) { o0 = u32(F->loca + 4 * g); o1 = u32(F->loca + 4 * g + 4); } else { o0 = 2 * u16(F->loca + 2 * g); o1 = 2 * u16(F->loca + 2 * g + 2); }
    if (o1 <= o0) return 0;
    if (o1 > F->glyfn || o1 - o0 < 10) return -1;
    const uint8_t *p = F->glyf + o0, *end = F->glyf + o1;
    int nc = s16(p); p += 10;
    if (nc >= 0) {
        if (gnc + nc > MAXC || end - p < 2 * nc + 2) return -1;
        int base = gnp, np = 0;
        for (int i = 0; i < nc; i++) { int e = u16(p + 2 * i) + 1; if (e <= np) return -1; gend[gnc + i] = base + e - 1; np = e; }
        p += 2 * nc; p += 2 + u16(p);
        if (p > end || base + np > MAXP) return -1;
        for (int i = 0; i < np;) {
            if (p >= end) return -1;
            uint8_t f = *p++; gfl[i++] = f;
            if (f & 8) { if (p >= end) return -1; int r = *p++; while (r-- && i < np) gfl[i++] = f; }
        }
        for (int pass = 0; pass < 2; pass++) {
            int v = 0, sh = pass ? 4 : 2, same = pass ? 32 : 16;
            for (int i = 0; i < np; i++) {
                uint8_t f = gfl[i];
                if (f & sh) { if (p >= end) return -1; int dv = *p++; v += (f & same) ? dv : -dv; }
                else if (!(f & same)) { if (end - p < 2) return -1; v += s16(p); p += 2; }
                if (pass) gp[base + i].y = (float)v; else gp[base + i].x = (float)v;
            }
        }
        for (int i = 0; i < np; i++) {
            float x = gp[base + i].x, y = gp[base + i].y;
            gp[base + i].x = m[0] * x + m[2] * y + m[4]; gp[base + i].y = m[1] * x + m[3] * y + m[5]; gp[base + i].on = gfl[i] & 1;
        }
        gnp += np; gnc += nc; return 0;
    }
    for (;;) {                                                           // складений гліф (напр. «й», «ї»)
        if (end - p < 4) return -1;
        int fl = u16(p), gi = u16(p + 2); p += 4;
        float dx = 0, dy = 0, a = 1, b = 0, c = 0, d = 1;
        if (fl & 1) { if (end - p < 4) return -1; if (fl & 2) { dx = s16(p); dy = s16(p + 2); } p += 4; }
        else { if (end - p < 2) return -1; if (fl & 2) { dx = (int8_t)p[0]; dy = (int8_t)p[1]; } p += 2; }
        if (fl & 8) { if (end - p < 2) return -1; a = d = s16(p) / 16384.0f; p += 2; }
        else if (fl & 0x40) { if (end - p < 4) return -1; a = s16(p) / 16384.0f; d = s16(p + 2) / 16384.0f; p += 4; }
        else if (fl & 0x80) { if (end - p < 8) return -1; a = s16(p) / 16384.0f; b = s16(p + 2) / 16384.0f; c = s16(p + 4) / 16384.0f; d = s16(p + 6) / 16384.0f; p += 8; }
        float n[6] = { m[0] * a + m[2] * b, m[1] * a + m[3] * b, m[0] * c + m[2] * d, m[1] * c + m[3] * d,
                       m[0] * dx + m[2] * dy + m[4], m[1] * dx + m[3] * dy + m[5] };
        if (load_glyph(F, gi, n, depth + 1)) return -1;
        if (!(fl & 0x20)) break;
    }
    return 0;
}

// накопичувальний буфер покриття (алгоритм «signed area», як у font-rs): рядок = AW float
#define AW (TW + 4)
static float acc[AW * H]; static uint8_t tmask[TW * H];
static inline float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }

static void aline(float x0, float y0, float x1, float y1) {
    if (y0 == y1) return;
    float dir = 1; if (y0 > y1) { float t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; dir = -1; }
    float dxdy = (x1 - x0) / (y1 - y0), x = x0; int ys = (int)y0;
    if (y0 < 0) { x -= y0 * dxdy; ys = 0; }
    int ye = (int)ceilf(y1); if (ye > H) ye = H;
    for (int y = ys; y < ye; y++) {
        float dy = fminf(y + 1.0f, y1) - fmaxf((float)y, y0), xn = x + dxdy * dy, d = dy * dir;
        float xa = clampf(fminf(x, xn), 0, AW - 3), xb = clampf(fmaxf(x, xn), 0, AW - 3);
        float xaf = floorf(xa), xbc = ceilf(xb); int i0 = (int)xaf, i1 = (int)xbc; float *r = acc + y * AW;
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
static void aquad(float x0, float y0, float x1, float y1, float x2, float y2) {
    float px = x0, py = y0;
    for (int i = 1; i <= 6; i++) {
        float t = i / 6.0f, u = 1 - t, x = u * u * x0 + 2 * u * t * x1 + t * t * x2, y = u * u * y0 + 2 * u * t * y1 + t * t * y2;
        aline(px, py, x, y); px = x; py = y;
    }
}
// контури поточного гліфа → acc; sc — масштаб, (ox, oy) — початок координат гліфа (базова лінія)
static void raster_glyph(float sc, float ox, float oy) {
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
                if (q->on) { if (hq) aquad(cx, cy, qx, qy, x, y); else aline(cx, cy, x, y); hq = 0; cx = x; cy = y; }
                else { if (hq) { float mx = (qx + x) / 2, my = (qy + y) / 2; aquad(cx, cy, qx, qy, mx, my); cx = mx; cy = my; } qx = x; qy = y; hq = 1; }
            }
            if (hq) aquad(cx, cy, qx, qy, stx, sty); else aline(cx, cy, stx, sty);
        }
        s = e + 1;
    }
}

static uint32_t utf8_next(const char **ps) {
    const unsigned char *s = (const unsigned char *)*ps; uint32_t c = *s; int n = 0;
    if (c < 0x80) n = 0; else if (c >= 0xF0) { c &= 7; n = 3; } else if (c >= 0xE0) { c &= 15; n = 2; } else if (c >= 0xC0) { c &= 31; n = 1; } else { *ps += 1; return '?'; }
    s++;
    for (int i = 0; i < n; i++) { if ((*s & 0xC0) != 0x80) { *ps = (const char *)s; return '?'; } c = c << 6 | (*s & 63); s++; }
    *ps = (const char *)s; return c;
}

// рендерить рядок у tmask (TW×H, 8-біт покриття). Шрифт відкривається і закривається тут — нічого не кешується.
static int txt_center;                                          // 1 — текст по центру області (плашка режиму)
static void render_text(const char *txt) {
    memset(tmask, 0, sizeof tmask); memset(acc, 0, sizeof acc);
    static const char *fonts[] = { "/usr/share/fonts/apple-fonts/SF-Compact.ttf", "/usr/share/fonts/TTF/DejaVuSans.ttf", "/usr/share/fonts/noto/NotoSans-Regular.ttf", NULL };
    Font F; int ok = 0;
    for (int i = 0; fonts[i] && !ok; i++) ok = !font_open(&F, fonts[i]);
    if (!ok) return;
    const float px = 13.0f, sc = px / F.upm, base = 21.5f;
    uint32_t cp[200]; int gi[200]; float adv[200]; int n = 0; const char *s = txt;
    while (*s && n < 200) { cp[n] = utf8_next(&s); gi[n] = glyph_of(&F, cp[n]); adv[n] = advance(&F, gi[n]) * sc; n++; }
    float tot = 0; for (int i = 0; i < n; i++) tot += adv[i];
    int dots = 0;
    if (tot > TW - 2) {                                       // обрізання з «…»
        int eg = glyph_of(&F, 0x2026); float ew;
        if (eg) ew = advance(&F, eg) * sc; else { eg = glyph_of(&F, '.'); ew = 3 * advance(&F, eg) * sc; dots = 1; }
        float w = 0; int k = 0; while (k < n && w + adv[k] + ew <= TW - 2) w += adv[k++];
        while (k > 0 && cp[k - 1] == ' ') k--;
        n = k; if (n < 200) { cp[n] = dots ? '.' : 0x2026; gi[n] = eg; adv[n] = ew / (dots ? 3 : 1); n++; if (dots) { for (int j = 0; j < 2 && n < 200; j++) { cp[n] = '.'; gi[n] = eg; adv[n] = adv[n - 1]; n++; } } }
    }
    float x = txt_center && tot < TW - 2 ? (TW - tot) / 2 : 1.0f; const float id[6] = { 1, 0, 0, 1, 0, 0 };
    for (int i = 0; i < n; i++) {
        gnp = gnc = 0;
        if (cp[i] != ' ' && load_glyph(&F, gi[i], id, 0) == 0) raster_glyph(sc, x, base);
        x += adv[i];
    }
    font_close(&F);
    for (int y = 0; y < H; y++) {
        float a = 0; for (int xx = 0; xx < TW; xx++) { a += acc[y * AW + xx]; tmask[y * TW + xx] = (uint8_t)(clampf(fabsf(a) * 1.15f, 0, 1) * 255 + 0.5f); }
    }
}

// ───────────── малювання ─────────────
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
// нейтральна нота ♪ (коли обкладинки немає); x,y відносно центру значка
static float trk_note(float x, float y) {
    float head = cov(sqrtf((x + 2.5f) * (x + 2.5f) + (y - 5.0f) * (y - 5.0f)) - 3.6f);
    float stem = cov(sd_rbox(x, y, 0.7f, -1.5f, 0.9f, 6.5f, 0.4f));
    float flag = cov(sd_seg(x, y, 1.2f, -7.5f, 6.0f, -1.5f) - 1.0f);
    return fmaxf(head, fmaxf(stem, flag));
}

static int do_mode(char *txt, size_t sz, int *lvl) {
    char cur[32] = ""; char *get[] = {"powerprofilesctl", "get", NULL};
    if (run_read(get, cur, sizeof cur)) return -1;
    cur[strcspn(cur, "\n")] = 0;
    const char *nxt = !strcmp(cur, "power-saver") ? "balanced" : !strcmp(cur, "balanced") ? "performance" : "power-saver";
    char *set[] = {"powerprofilesctl", "set", (char *)nxt, NULL}; run_wait(set);
    *lvl = !strcmp(nxt, "power-saver") ? 0 : !strcmp(nxt, "balanced") ? 1 : 2;
    snprintf(txt, sz, "Режим: %s", *lvl == 0 ? "Економ" : *lvl == 1 ? "Збалансований" : "Продуктивний");
    gart[0] = 0;
    return 0;
}
// Caps Lock: стан LED у sysfs (*::capslock). Викликається з bindl на Caps_Lock — LED оновлюється трохи пізніше за клавішу
static int do_caps(char *txt, size_t sz, int *on) {
    char dev[256], pb[300];
    if (first_dev("/sys/class/leds", "capslock", dev, sizeof dev)) return -1;
    snprintf(pb, sizeof pb, "%s/brightness", dev);
    int prev = read_int(pb), v = prev;
    for (int i = 0; i < 6 && v == prev; i++) { usleep(25000); v = read_int(pb); }   // чекаємо до 150 мс на зміну стану
    if (v < 0) return -1;
    *on = v > 0; snprintf(txt, sz, "Caps Lock %s", *on ? "увімкнено" : "вимкнено"); gart[0] = 0;
    return 0;
}
// Знімок екрана: мініатюра файла (png/jpg) + підпис
static int do_shot(const char *path, char *txt, size_t sz) {
    struct stat st; if (!path || stat(path, &st) || !S_ISREG(st.st_mode)) return -1;
    snprintf(gart, sizeof gart, "%.199s", path);
    snprintf(txt, sz, "Знімок збережено");
    return 0;
}
// значки нових плашок; x,y відносно центру значка
static float mic_icon(int muted, float x, float y) {
    float c = cov(sd_rbox(x, y, 0, -2.2f, 2.3f, 4.6f, 2.3f));                             // капсула
    float r = sqrtf(x * x + (y + 1.0f) * (y + 1.0f));
    if (y > -1.0f) c = fmaxf(c, cov(fabsf(r - 4.8f) - 0.55f));                            // дужка
    c = fmaxf(c, cov(sd_seg(x, y, 0, 3.8f, 0, 6.6f) - 0.55f));                             // ніжка
    c = fmaxf(c, cov(sd_seg(x, y, -3.2f, 6.8f, 3.2f, 6.8f) - 0.55f));                      // підставка
    if (muted) c = fmaxf(c, cov(sd_seg(x, y, -6.5f, -6.5f, 6.5f, 6.5f) - 0.7f));         // перекреслено
    return c;
}
static float sd_tri(float x, float y, float ax, float ay, float bx, float by, float cx, float cy);
static float bat_icon(float lvl, int chg, float x, float y) {
    float c = cov(fabsf(sd_rbox(x, y, -0.8f, 0, 7.2f, 3.9f, 1.3f)) - 0.5f);              // корпус
    c = fmaxf(c, cov(sd_rbox(x, y, 7.3f, 0, 0.7f, 1.7f, 0.4f)));                            // клема
    float iw = 11.6f * clampf(lvl, 0.04f, 1);                                               // заповнення зліва направо
    c = fmaxf(c, cov(sd_rbox(x, y, -6.6f + iw / 2, 0, iw / 2, 2.3f, 0.6f)));
    if (chg) c = fmaxf(c, cov(sd_tri(x, y, -0.8f, -5.8f, -3.4f, 0.6f, 0.6f, 0.6f) - 0.2f)), c = fmaxf(c, cov(sd_tri(x, y, 0.8f, 5.8f, 3.4f, -0.6f, -0.6f, -0.6f) - 0.2f));   // блискавка
    return c;
}
static float cam_icon(float x, float y) {
    float c = cov(fabsf(sd_rbox(x, y, 0, 0.8f, 7.5f, 4.8f, 1.6f)) - 0.55f);              // корпус
    c = fmaxf(c, cov(sd_rbox(x, y, -3.0f, -4.6f, 2.0f, 0.9f, 0.5f)));                      // виступ
    c = fmaxf(c, cov(fabsf(sqrtf(x * x + (y - 1.0f) * (y - 1.0f)) - 2.6f) - 0.55f));       // об'єктив
    return c;
}

static void draw(uint32_t *px, int kind, int pct, int muted, float s) {
    float lvl = muted && kind != K_BAT ? 0 : pct / 100.0f; if (lvl > 1) lvl = 1;   // для батареї muted = «заряджається»
    const int bwk = IS_TXT(kind) ? BWT : BWV, LW = bwk + 2 * FIL, ox = (W - LW) / 2;   // тіло плашки по центру буфера
    const float tx0 = FIL + 40, tx1 = FIL + bwk - 20, ty = 17.0f, th = 3.2f;  // доріжка
    const float ix = FIL + 22, iy = 17.0f;                                    // значок
    memset(px, 0, (size_t)W * H * 4);
    // «розкриття» як у macOS: з малої пілюлі зверху — до повної плашки (s>1 — пружний переліт)
    float bw = 64 + (bwk - 64) * s, bh = 14 + (H - 14) * s;
    if (bw > bwk) bw = bwk;
    if (bh > H) bh = H;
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
        float g = 0, fl = 0;
        if (ca > 0 && IS_TXT(kind)) {
            float v = 0, t = 0; int tx = x - (int)TX0;
            if (kind == K_TRK && !art_ok) v = trk_note(fx - ix, fy - iy);
            else if (kind == K_SHOT && !art_ok) v = cam_icon(fx - ix, fy - iy);
            else if (kind == K_CAPS) v = cov(fabsf(sd_rbox(fx - ix, fy - iy, 0, 0, 7.5f, 6.0f, 2.0f)) - 0.55f);   // контур клавіші (крапка — нижче, кольором)
            if (tx >= 0 && tx < TW) t = tmask[y * TW + tx] / 255.0f;
            g = fmaxf(v, t) * ca;
        } else if (ca > 0) {
            float v = kind == K_MIC ? mic_icon(muted, fx - ix, fy - iy) : kind == K_BAT ? bat_icon(lvl, muted, fx - ix, fy - iy) : icon_cov(kind, lvl, muted, fx - ix, fy - iy);
            float tr = cov(sd_rbox(fx, fy, (tx0 + tx1) / 2, ty, (tx1 - tx0) / 2, th / 2, th / 2));
            float fe = tx0 + (tx1 - tx0) * lvl;
            fl = lvl > 0 ? cov(sd_rbox(fx, fy, (tx0 + fe) / 2, ty, (fe - tx0) / 2, th / 2, th / 2)) : 0;
            g = fmaxf(v, fmaxf(tr * 0.22f, fl)) * ca;
        }
        uint32_t c = (uint32_t)(g * 255 + 0.5f), al = (uint32_t)(a * 255 + 0.5f);
        uint32_t cc = c * al / 255;                                           // premultiplied ARGB
        uint32_t cr = cc, cg = cc, cb = cc;
        if (ca > 0 && kind == K_BAT && fl > 0) {                              // доріжка батареї: зарядка — зелена, ≤20 % — червона, інакше біла
            int r_ = muted ? 52 : pct <= 20 ? 255 : 255, g_ = muted ? 199 : pct <= 20 ? 69 : 255, b_ = muted ? 89 : pct <= 20 ? 58 : 255;
            float m = fl * ca;
            cr = (uint32_t)(r_ * m * al / 255 + 0.5f); cg = (uint32_t)(g_ * m * al / 255 + 0.5f); cb = (uint32_t)(b_ * m * al / 255 + 0.5f);
        }
        if (ca > 0 && kind == K_CAPS) {                                       // крапка в клавіші: зелена — Caps увімкнено, сіра — вимкнено
            float cv = cov(sqrtf((fx - ix) * (fx - ix) + (fy - iy) * (fy - iy)) - 2.6f) * ca;
            if (cv > 0) { int r_ = pct ? 52 : 110, g_ = pct ? 199 : 110, b_ = pct ? 89 : 110;
                cr = (uint32_t)(r_ * cv * al / 255 + 0.5f); cg = (uint32_t)(g_ * cv * al / 255 + 0.5f); cb = (uint32_t)(b_ * cv * al / 255 + 0.5f); }
        }
        if (ca > 0 && (kind == K_TRK || kind == K_SHOT) && art_ok) {          // обкладинка / мініатюра знімка зліва, з заокругленням
            int ax = (int)(fx - (ix - AS / 2.0f)), ay = (int)(fy - (iy - AS / 2.0f));
            if (ax >= 0 && ax < AS && ay >= 0 && ay < AS) {
                float m = cov(sd_rbox(fx, fy, ix, iy, AS / 2.0f, AS / 2.0f, 6.0f)) * ca;
                const uint8_t *p = art_px + (ay * AS + ax) * 3;
                cr = (uint32_t)(p[0] * m * al / 255 + 0.5f); cg = (uint32_t)(p[1] * m * al / 255 + 0.5f); cb = (uint32_t)(p[2] * m * al / 255 + 0.5f);
            }
        }
        if (ca > 0 && kind == K_MODE) {                                       // 3 кружки: економ — 3 сірі, баланс — 2 білі + сірий, продуктивний — 3 червоні
            for (int i = 0; i < 3; i++) {
                float cv = cov(sqrtf((fx - ix - 8.0f * (i - 1)) * (fx - ix - 8.0f * (i - 1)) + (fy - iy) * (fy - iy)) - 3.2f) * ca;
                if (cv <= 0) continue;
                int r_, g_, b_;
                if (pct >= 2) { r_ = 255; g_ = 69; b_ = 58; }
                else if (pct == 1 && i < 2) { r_ = g_ = b_ = 255; }
                else { r_ = g_ = b_ = 110; }
                cr = (uint32_t)(r_ * cv * al / 255 + 0.5f); cg = (uint32_t)(g_ * cv * al / 255 + 0.5f); cb = (uint32_t)(b_ * cv * al / 255 + 0.5f);
            }
        }
        px[y * W + ox + x] = (al << 24) | (cr << 16) | (cg << 8) | cb;
    }
}

// ───────────── Wayland ─────────────
static struct wl_compositor *comp; static struct wl_shm *shm; static struct zwlr_layer_shell_v1 *lsh;
static struct wl_surface *surf; static struct zwlr_layer_surface_v1 *lsurf;
static struct wl_buffer *buf[2]; static int busy[2]; static uint32_t *pix[2];
static int configured, closed_;
// вказівник (острів): наведення тримає плашку відкритою, клік — play/pause (трек) або згорнути, колесо — ± крок
static struct wl_seat *seat; static struct wl_pointer *ptr;
static int hover, click, scroll;
static void pt_enter(void *d, struct wl_pointer *p, uint32_t s, struct wl_surface *sf, wl_fixed_t x, wl_fixed_t y) { (void)d; (void)p; (void)s; (void)sf; (void)x; (void)y; hover = 1; }
static void pt_leave(void *d, struct wl_pointer *p, uint32_t s, struct wl_surface *sf) { (void)d; (void)p; (void)s; (void)sf; hover = 0; }
static void pt_motion(void *d, struct wl_pointer *p, uint32_t t, wl_fixed_t x, wl_fixed_t y) { (void)d; (void)p; (void)t; (void)x; (void)y; }
static void pt_button(void *d, struct wl_pointer *p, uint32_t s, uint32_t t, uint32_t b, uint32_t st) { (void)d; (void)p; (void)s; (void)t; (void)b; if (st == WL_POINTER_BUTTON_STATE_PRESSED) click = 1; }
static void pt_axis(void *d, struct wl_pointer *p, uint32_t t, uint32_t ax, wl_fixed_t v) { (void)d; (void)p; (void)t; if (ax == WL_POINTER_AXIS_VERTICAL_SCROLL && v) scroll = v < 0 ? -1 : 1; }
static const struct wl_pointer_listener pt_l = { pt_enter, pt_leave, pt_motion, pt_button, pt_axis };
static void seat_caps(void *d, struct wl_seat *s, uint32_t caps) { (void)d; if ((caps & WL_SEAT_CAPABILITY_POINTER) && !ptr) { ptr = wl_seat_get_pointer(s); wl_pointer_add_listener(ptr, &pt_l, NULL); } }
static const struct wl_seat_listener seat_l = { seat_caps };   // версія 1: лише capabilities

static void reg_global(void *d, struct wl_registry *r, uint32_t name, const char *iface, uint32_t ver) {
    (void)d;
    if (!strcmp(iface, "wl_compositor")) comp = wl_registry_bind(r, name, &wl_compositor_interface, 4);
    else if (!strcmp(iface, "wl_shm")) shm = wl_registry_bind(r, name, &wl_shm_interface, 1);
    else if (!strcmp(iface, "zwlr_layer_shell_v1")) lsh = wl_registry_bind(r, name, &zwlr_layer_shell_v1_interface, ver < 4 ? ver : 4);
    else if (!strcmp(iface, "wl_seat") && !seat) { seat = wl_registry_bind(r, name, &wl_seat_interface, 1); wl_seat_add_listener(seat, &seat_l, NULL); }
}
// тіло плашки приймає вказівник лише коли повністю розкрита (інакше — клік наскрізь)
static void set_input(int kind, int on) {
    struct wl_region *rg = wl_compositor_create_region(comp);
    if (on) { int bwk = IS_TXT(kind) ? BWT : BWV; wl_region_add(rg, (W - bwk) / 2, 0, bwk, H); }
    wl_surface_set_input_region(surf, rg); wl_region_destroy(rg);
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
        char b[560]; union { struct cmsghdr h; char buf[CMSG_SPACE(sizeof(struct ucred))]; } cm;
        struct iovec io = { b, sizeof b - 1 };
        struct msghdr mh = { .msg_iov = &io, .msg_iovlen = 1, .msg_control = cm.buf, .msg_controllen = sizeof cm.buf };
        ssize_t r = recvmsg(us, &mh, MSG_DONTWAIT);
        if (r < 0) { if (errno == EINTR) continue; break; }
        struct cmsghdr *c = CMSG_FIRSTHDR(&mh); struct ucred cr;
        if (!c || c->cmsg_level != SOL_SOCKET || c->cmsg_type != SCM_CREDENTIALS) continue;
        memcpy(&cr, CMSG_DATA(c), sizeof cr);
        if (cr.uid != getuid()) continue;
        b[r] = 0; int k, p, m, nn = 0;
        if (sscanf(b, "%d %d %d%n", &k, &p, &m, &nn) < 3 || k < K_VOL || k >= K_N) continue;
        if (IS_TXT(k)) { const char *t = b + nn; if (*t == ' ') t++;
            char *ta = strchr(t, '\t'); if (ta) *ta++ = 0;
            snprintf(gtxt, sizeof gtxt, "%s", t); snprintf(gart, sizeof gart, "%s", ta ? ta : ""); txt_new = 1; }
        *kk = k; *pp = p < 0 ? 0 : p > 100 ? 100 : p; *mm = !!m; got++;
    }
    return got;
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "kosd vol|bri|kbd|mic дія | trk next|prev|toggle|show | mode cycle | caps | bat | shot файл\n"); return 2; }
    int kind = !strcmp(argv[1], "vol") ? K_VOL : !strcmp(argv[1], "bri") ? K_BRI : !strcmp(argv[1], "kbd") ? K_KBD : !strcmp(argv[1], "trk") ? K_TRK : !strcmp(argv[1], "mode") ? K_MODE
             : !strcmp(argv[1], "mic") ? K_MIC : !strcmp(argv[1], "caps") ? K_CAPS : !strcmp(argv[1], "bat") ? K_BAT : !strcmp(argv[1], "shot") ? K_SHOT : -1;
    if (kind < 0) return 2;
    const char *act = argc > 2 ? argv[2] : "show";
    int pct = 0, muted = 0;
    if (kind == K_TRK) { if (do_trk(act, &pct, gtxt, sizeof gtxt)) return 1; txt_new = 1; }
    else if (kind == K_MODE) { if (do_mode(gtxt, sizeof gtxt, &pct)) return 1; txt_new = 1; }
    else if (kind == K_CAPS) { if (do_caps(gtxt, sizeof gtxt, &pct)) return 1; txt_new = 1; }
    else if (kind == K_SHOT) { if (do_shot(argc > 2 ? argv[2] : NULL, gtxt, sizeof gtxt)) return 1; txt_new = 1; }
    else if (do_action(kind, act, &pct, &muted)) return 1;

    // вже є екземпляр → передаємо йому значення
    struct sockaddr_un sa; int sl = abstract_addr(&sa);
    int us = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0); if (us < 0) return 1;
    char msg[560]; int ml = snprintf(msg, sizeof msg, "%d %d %d%s%s\t%s", kind, pct, muted, IS_TXT(kind) ? " " : "", IS_TXT(kind) ? gtxt : "", IS_TXT(kind) ? gart : "");
    if (ml >= (int)sizeof msg) ml = sizeof msg - 1;
    // або передаємо значення живому екземпляру, або стаємо ним самі. Якщо хтось інший саме зайняв адресу
    // (або старий екземпляр саме закривається) — пробуємо ще раз, а не губимо натискання.
    { int one = 1; setsockopt(us, SOL_SOCKET, SO_PASSCRED, &one, sizeof one); }   // до bind — щоб жодне повідомлення не прийшло без підпису
    for (int i = 0;; i++) {
        // УВАГА: спершу bind. sendto на незв'язаному сокеті з SO_PASSCRED робить autobind, і наступний bind падає з EINVAL.
        if (!bind(us, (struct sockaddr *)&sa, sl)) break;
        if (errno == EADDRINUSE && sendto(us, msg, ml, 0, (struct sockaddr *)&sa, sl) == ml) return 0;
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
        if (phase == 0) { vis = ph_from + (1 - ph_from) * spring((t - ph_start) / IN_MS); if (t - ph_start >= IN_MS) { vis = 1; phase = 1; dirty = 1; set_input(kk, 1); } }
        else if (phase == 1) {                                      // острів: реакція на вказівник
            if (hover && hold_until < t + 600) hold_until = t + 600;   // наведено — тримаємо; після відведення ще 0,6 с
            if (scroll && (kk == K_VOL || kk == K_BRI || kk == K_KBD || kk == K_MIC)) {   // колесо — крок як клавішею
                int np, nm; if (!do_action(kk, scroll < 0 ? "up" : "down", &np, &nm)) { pp = np; mm = nm; dirty = 1; }
                hold_until = t + HOLD_MS; scroll = 0;
            }
            if (click) { click = 0; scroll = 0;
                if (kk == K_TRK) {                                  // клік по треку — play/pause, плашка лишається
                    char *tg[] = {"playerctl", "-p", gpl, "play-pause", NULL}; if (!gpl[0]) { tg[1] = tg[3]; tg[2] = NULL; }
                    run_wait(tg); pp = 2; dirty = 1; hold_until = t + HOLD_MS;
                } else { phase = 2; ph_start = t; ph_from = vis; set_input(kk, 0); }   // по іншій — згорнути
            }
        }
        else if (phase == 2) {
            vis = ph_from * (1 - ease((t - ph_start) / OUT_MS));
            if (t - ph_start >= OUT_MS) {
                // останній шанс: натискання, що прилетіло в цей момент, не губимо — показуємо плашку знову
                if (!recv_msgs(us, &kk, &pp, &mm)) { close(us); break; }   // закрили сокет одразу → наступний kosd стане новим екземпляром
                dirty = 1; hold_until = t + HOLD_MS; phase = 0; ph_start = t; ph_from = 0; vis = 0;
            }
        }
        if (phase == 1 && t >= hold_until) { phase = 2; ph_start = t; ph_from = 1; set_input(kk, 0); }

        if (phase != 1) dirty = 1;                                  // анімація → перемалювати кадр
        if (dirty && frame_ready) {                                // малюємо лише коли композитор готовий до кадру
            if (busy[cur]) cur ^= 1;
            if (!busy[cur]) {
                if (txt_new && IS_TXT(kk)) { txt_center = kk != K_TRK; render_text(gtxt); art_load(gart); txt_new = 0; }   // шрифт відкривається лише тут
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
            int pk = kk;
            if (recv_msgs(us, &kk, &pp, &mm)) {
                dirty = 1;
                double tn = now_ms(); hold_until = tn + HOLD_MS;
                if (phase == 2) { phase = 0; ph_start = tn; ph_from = vis; }
                else if (phase == 1 && pk != kk) set_input(kk, 1);   // інша ширина тіла → оновити область вводу
            }
        }
        if (!animating && !dirty && n <= 0 && now_ms() < hold_until) continue;   // нічого не змінилось
    }
    wl_display_flush(dpy);
    return 0;
}
