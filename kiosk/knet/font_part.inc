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
static uint32_t utf8_next(const char **ps) {
    const unsigned char *s = (const unsigned char *)*ps; uint32_t c = *s; int n = 0;
    if (c < 0x80) n = 0; else if (c >= 0xF0) { c &= 7; n = 3; } else if (c >= 0xE0) { c &= 15; n = 2; } else if (c >= 0xC0) { c &= 31; n = 1; } else { *ps += 1; return '?'; }
    s++;
    for (int i = 0; i < n; i++) { if ((*s & 0xC0) != 0x80) { *ps = (const char *)s; return '?'; } c = c << 6 | (*s & 63); s++; }
    *ps = (const char *)s; return c;
}
