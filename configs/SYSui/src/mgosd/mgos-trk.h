// mgos-trk.h — плашка музики для mgos-kosd (порт дії `trk` з kiosk kosd.c; kosd.c лишається самодостатнім).
// Перед #include потрібно визначити TW (ширина області тексту) і H (висота буфера). Без shell, шрифт не кешується.
#include <stdint.h>
#include <spawn.h>
#include <sys/wait.h>
#include <sys/mman.h>
extern char **environ;

static char gtxt[232]; static int txt_new;     // текст треку («назва — виконавець»)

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

// ───────────── трек: playerctl, лише музичні плеєри ─────────────
static const char *music_allow[] = { "spotify", "spotifyd", "ncspot", "mpd", "mpv", "vlc", "rhythmbox", "strawberry", "clementine",
    "lollypop", "amarok", "audacious", "deadbeef", "cmus", "mopidy", "elisa", "quodlibet", "youtube-music", "tidal-hifi",
    "yandex-music", "feishin", "psst", "amberol", "g4music", "musikcube", "moc", "mpris-proxy", "plexamp", NULL };
static int is_music_player(const char *name, size_t n) {          // "spotify.instance123" → "spotify"
    for (int i = 0; music_allow[i]; i++) { size_t l = strlen(music_allow[i]); if (n >= l && !strncmp(name, music_allow[i], l) && (n == l || name[l] == '.')) return 1; }
    return 0;
}
// вибирає плеєр: той, що грає (spotify у пріоритеті), інакше перший музичний; "" — немає
static void pick_player(char *out, size_t sz) {
    char list[1024], name[128], best[128] = "", any[128] = ""; out[0] = 0;
    char *a[] = {"playerctl", "-l", NULL}; run_read(a, list, sizeof list);
    for (char *p = list; *p;) {
        char *e = strchr(p, '\n'); size_t n = e ? (size_t)(e - p) : strlen(p);
        if (n > 0 && n < sizeof name && is_music_player(p, n)) {
            memcpy(name, p, n); name[n] = 0;
            if (!any[0]) memcpy(any, name, n + 1);
            char st[32]; char *s[] = {"playerctl", "-p", name, "status", NULL}; run_read(s, st, sizeof st);
            if (!strncmp(st, "Playing", 7) && (!best[0] || !strncmp(name, "spotify", 7))) memcpy(best, name, n + 1);
        }
        if (!e) break;
        p = e + 1;
    }
    snprintf(out, sz, "%s", best[0] ? best : any);
}
static void read_meta(const char *pl, char *out, size_t sz) {      // "назва\tвиконавець"
    char *a[] = {"playerctl", "-p", (char *)pl, "metadata", "--format", "{{title}}\t{{artist}}", NULL};
    run_read(a, out, sz);
    char *nl = strchr(out, '\n'); if (nl) *nl = 0;
}
// виконує дію, чекає оновлення метаданих і формує txt = "назва — виконавець"; icon: 0 next, 1 prev, 2 toggle/show
static int do_trk(const char *act, int *icon, char *txt, size_t sz) {
    int show = !strcmp(act, "show");
    *icon = !strcmp(act, "next") ? 0 : !strcmp(act, "prev") ? 1 : (!strcmp(act, "toggle") || show) ? 2 : -1;
    if (*icon < 0) return -1;
    char pl[128], before[256], cur[256];
    pick_player(pl, sizeof pl);
    if (!pl[0]) return -1;                                              // немає музичного плеєра — плашки не буде
    read_meta(pl, before, sizeof before);
    if (!show) {
        char *nx[] = {"playerctl", "-p", pl, "next", NULL}, *pv[] = {"playerctl", "-p", pl, "previous", NULL}, *tg[] = {"playerctl", "-p", pl, "play-pause", NULL};
        run_wait(*icon == 0 ? nx : *icon == 1 ? pv : tg);
        memcpy(cur, before, sizeof cur);
        if (*icon < 2) for (int i = 0; i < 5; i++) {                     // плеєр міняє трек не миттєво
            usleep(80000); read_meta(pl, cur, sizeof cur);
            if (cur[0] && strcmp(cur, before)) break;
        }
    } else memcpy(cur, before, sizeof cur);
    char *tab = strchr(cur, '\t'), *art = ""; if (tab) { *tab = 0; art = tab + 1; }
    if (!cur[0] && !art[0]) return -1;
    if (art[0] && cur[0]) snprintf(txt, sz, "%.110s \xE2\x80\x94 %.110s", cur, art);
    else snprintf(txt, sz, "%.220s", cur[0] ? cur : art);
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
// рендерить рядок у tmask (TW×H, 8-біт покриття). Шрифт відкривається і закривається тут.
static void render_text(const char *txt) {
    memset(tmask, 0, sizeof tmask); memset(acc, 0, sizeof acc);
    static const char *fonts[] = { "/usr/share/fonts/apple-fonts/SF-Compact.ttf", "/usr/share/fonts/TTF/DejaVuSans.ttf", "/usr/share/fonts/noto/NotoSans-Regular.ttf", NULL };
    Font F; int ok = 0;
    for (int i = 0; fonts[i] && !ok; i++) ok = !font_open(&F, fonts[i]);
    if (!ok) return;
    const float px = 13.0f, sc = px / F.upm, base = TBASE;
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
    float x = txt_center && tot < TW - 2 ? (TW - tot) / 2 : 1.0f; const float id[6] = { 1, 0, 0, 1, 0, 0 };   // txt_center — визначає включач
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
