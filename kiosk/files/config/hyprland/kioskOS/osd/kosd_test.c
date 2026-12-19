// Тест рендера kosd без Wayland: малює плашки у буфер і зберігає PNG (×3). Збірка/запуск: make test
#define main kosd_main
#include "kosd.c"
#undef main

static uint32_t crc_t[256];
static uint32_t crc(uint32_t c, const uint8_t *p, size_t n) {
    for (size_t i = 0; i < n; i++) c = crc_t[(c ^ p[i]) & 255] ^ (c >> 8);
    return c;
}
static void chunk(FILE *f, const char *t, const uint8_t *d, uint32_t n) {
    uint8_t h[8] = { n >> 24, n >> 16, n >> 8, n, t[0], t[1], t[2], t[3] };
    fwrite(h, 1, 8, f); if (n) fwrite(d, 1, n, f);
    uint32_t c = ~crc(crc(~0u, (const uint8_t *)t, 4), d, n);
    uint8_t e[4] = { c >> 24, c >> 16, c >> 8, c }; fwrite(e, 1, 4, f);
}
static void write_png(const char *path, const uint8_t *rgb, int w, int h) {
    for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; crc_t[i] = c; }
    size_t rl = w * 3 + 1, raw = rl * h; uint8_t *r = malloc(raw);
    for (int y = 0; y < h; y++) { r[y * rl] = 0; memcpy(r + y * rl + 1, rgb + (size_t)y * w * 3, w * 3); }
    size_t nb = (raw + 65534) / 65535, zn = 2 + raw + nb * 5 + 4; uint8_t *z = malloc(zn), *q = z;
    *q++ = 0x78; *q++ = 1; uint32_t a = 1, b = 0;
    for (size_t i = 0; i < raw; i++) { a = (a + r[i]) % 65521; b = (b + a) % 65521; }
    for (size_t o = 0; o < raw; o += 65535) {
        size_t l = raw - o > 65535 ? 65535 : raw - o;
        *q++ = o + l >= raw; *q++ = l; *q++ = l >> 8; *q++ = ~l; *q++ = ~l >> 8; memcpy(q, r + o, l); q += l;
    }
    uint32_t ad = b << 16 | a; *q++ = ad >> 24; *q++ = ad >> 16; *q++ = ad >> 8; *q++ = ad;
    FILE *f = fopen(path, "wb"); fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
    uint8_t ih[13] = { w >> 24, w >> 16, w >> 8, w, h >> 24, h >> 16, h >> 8, h, 8, 2, 0, 0, 0 };
    chunk(f, "IHDR", ih, 13); chunk(f, "IDAT", z, q - z); chunk(f, "IEND", NULL, 0); fclose(f);
    free(r); free(z);
}

int main(int argc, char **argv) {
    const char *out = argc > 1 ? argv[1] : "kosd_test.png";
    struct { int kind, pct, m; const char *txt; float s; int art; } cs[] = {
        { K_VOL, 60, 0, NULL, 1.0f, 0 },
        { K_TRK, 0, 0, "Підйом — Океан Ельзи", 1.0f, 1 },
        { K_TRK, 1, 0, "Bohemian Rhapsody \xE2\x80\x94 Queen", 1.0f, 0 },
        { K_TRK, 2, 0, "Дуже довга назва композиції, що точно не вміститься в плашку \xE2\x80\x94 Виконавець з довгим іменем", 1.0f, 1 },
        { K_TRK, 0, 0, "Їжак і йод — Щука Ґ", 0.7f, 0 },
        { K_MIC, 70, 0, NULL, 1.0f, 0 },                            // мікрофон
        { K_MIC, 70, 1, NULL, 1.0f, 0 },                            // мікрофон вимкнено (перекреслений)
        { K_BAT, 85, 1, NULL, 1.0f, 0 },                            // батарея заряджається (зелена доріжка, блискавка)
        { K_BAT, 15, 0, NULL, 1.0f, 0 },                            // батарея ≤20 % (червона)
        { K_CAPS, 1, 0, "Caps Lock увімкнено", 1.0f, 0 },
        { K_SHOT, 0, 0, "Знімок збережено", 1.0f, 1 },              // мініатюра знімка
        { K_SHOT, 0, 0, "Знімок збережено", 1.0f, 0 },              // без мініатюри — значок камери
        { K_MODE, 2, 0, "Режим: Продуктивний", 1.0f, 0 },
    };
    int n = sizeof cs / sizeof *cs, S = 3, OW = W * S, OH = H * n * S;
    uint8_t *img = malloc((size_t)OW * OH * 3); static uint32_t px[W * H];
    for (int i = 0; i < n; i++) {
        if (cs[i].txt) { txt_center = cs[i].kind != K_TRK; render_text(cs[i].txt); }
        art_ok = cs[i].art;                                         // імітація обкладинки/мініатюри: градієнт з «колом»
        for (int y = 0; y < AS; y++) for (int x = 0; x < AS; x++) { uint8_t *q = art_px + (y * AS + x) * 3; q[0] = 40 + x * 7; q[1] = 200 - y * 6; q[2] = ((x - 14) * (x - 14) + (y - 14) * (y - 14) < 60) ? 240 : 90; }
        draw(px, cs[i].kind, cs[i].pct, cs[i].m, cs[i].s);
        for (int y = 0; y < H * S; y++) for (int x = 0; x < W * S; x++) {
            uint32_t p = px[(y / S) * W + x / S], al = p >> 24; int bg = 90 + (x / 16 + y / 16) % 2 * 10;   // «шахівка» як фон
            uint8_t *o = img + ((size_t)(i * H * S + y) * OW + x) * 3;
            for (int c = 0; c < 3; c++) { uint32_t v = (p >> (16 - 8 * c)) & 255; o[c] = v + bg * (255 - al) / 255; }
        }
    }
    write_png(out, img, OW, OH); free(img); return 0;
}
