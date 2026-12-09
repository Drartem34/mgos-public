    // ---- «Плазма-лампа» (lava): метаболи / ферофлюїд із відблисками та електричними дугами ----
    struct LvBall { float x, y, r2; };
    LvBall lv_balls[10] = {};
    uint32_t lv_pal[16] = {};
    void lava_prepare(int cols, int rows, double hue, double s, double dim) {
        double mr = std::min(cols, rows);
        for (int i = 0; i < 10; i++) {
            double fi = i * 0.6283 + 0.4;
            double spx = 0.28 + 0.07 * (i % 4), spy = 0.22 + 0.09 * ((i + 1) % 5);
            double bx = cols * (0.5 + 0.36 * std::sin(t * spx + fi * 2.1) * std::cos(t * 0.13 + i));
            double by = rows * (0.5 + 0.38 * std::sin(t * spy + fi * 1.3) + 0.08 * std::cos(t * 0.45 - i * 1.7));
            double rad = mr * (0.095 + 0.045 * ((i * 7) % 5) / 4.0) * (0.9 + 0.1 * std::sin(t * 0.9 + i));
            lv_balls[i] = {(float)bx, (float)by, (float)(rad * rad)};
        }
        double h0 = hue + hue_lo - 12, h1 = hue + hue_hi + 36;
        for (int i = 0; i < 16; i++) {
            double k = i / 15.0;
            double hh = h0 + (h1 - h0) * std::pow(k, 1.1);
            double ss = std::clamp(s * (0.5 + 0.5 * std::sin(k * 3.14)), 0.2, 1.0);
            double ll = light ? 0.95 - 0.72 * std::pow(k, 1.2) : 0.03 + 0.90 * std::pow(k, 1.3);
            RGB c = hsl_rgb(hh, ss, ll);
            lv_pal[i] = ct_pk({c.r * dim, c.g * dim, c.b * dim});
        }
    }
    uint32_t lava_px(int x, int y, int cols, int rows, double bay) const {
        float px = x + 0.5f, py = y + 0.5f;
        float field = 0.0f, gx = 0.0f, gy = 0.0f;
        for (int i = 0; i < 10; i++) {
            float dx = px - lv_balls[i].x, dy = py - lv_balls[i].y;
            float d2 = dx * dx + dy * dy + 6.0f;
            float w = lv_balls[i].r2 / d2;
            field += w;
            float g = w / d2;
            gx -= dx * g; gy -= dy * g;
        }
        // всередині краплі метабола: об'ємне освітлення + відблиск Френеля
        if (field >= 1.0f) {
            float gl = std::sqrt(gx * gx + gy * gy) + 1e-5f;
            float nx = gx / gl, ny = gy / gl;
            float spec = std::max(0.0f, (-0.55f * nx - 0.75f * ny));   // світло згори-ліворуч
            double core = std::clamp((field - 1.0) * 0.55, 0.0, 1.0);
            double rim = std::exp(-std::pow((field - 1.08) * 7.0, 2));
            double v = 0.45 + 0.38 * core + 0.28 * std::pow(spec, 3.0) + 0.22 * rim;
            int qi = std::clamp((int)std::floor(v * 14.0 + bay), 6, 15);
            return lv_pal[qi];
        }
        // зовні: електричні плазмові нитки вздовж силових ліній між близькими краплями
        double aura = std::pow(std::clamp((double)field, 0.0, 1.0), 1.8) * 0.42;
        if (field > 0.38f) {
            double ang = fatan2(gy, gx);
            double arc = fsin(ang * 7.0 + field * 9.5 - t * 3.8) * fcos(ang * 5.0 - field * 6.0 + t * 2.4);
            if (arc > 0.62) aura += (arc - 0.62) * 2.4 * (field - 0.35);
        }
        // легка фонова сітка капсули
        if ((x % 8 == 0 && y % 8 == 0) && aura < 0.12) aura += 0.08;
        int qi = std::clamp((int)std::floor(aura * 14.0 + bay), 0, 14);
        return lv_pal[qi];
    }

