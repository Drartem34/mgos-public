    // ---- «Кристали» (crystal): 3D-грані Вороного (жеода), сяючі розломи та рухоме джерело світла ----
    static constexpr int CR_GX = 8, CR_GY = 5;
    struct CrSeed { float x, y, nx, ny, h_off; };
    CrSeed cr_seeds[CR_GX * CR_GY] = {};
    float cr_lx = 0, cr_ly = 0;
    void crystal_prepare(int cols, int rows) {
        double cw = (double)cols / CR_GX, ch = (double)rows / CR_GY;
        for (int gy = 0; gy < CR_GY; gy++)
            for (int gx = 0; gx < CR_GX; gx++) {
                int id = gy * CR_GX + gx;
                uint32_t h = hash(id * 7919u + 0xC215u);
                double ph1 = (h & 1023) * 0.00614, ph2 = ((h >> 10) & 1023) * 0.00614;
                double sx = (gx + 0.5 + 0.36 * std::sin(t * 0.35 + ph1)) * cw;
                double sy = (gy + 0.5 + 0.36 * std::cos(t * 0.29 + ph2)) * ch;
                double na = ph1 * 2.0 + 0.25 * std::sin(t * 0.4 + id);
                cr_seeds[id] = {(float)sx, (float)sy, (float)std::cos(na), (float)std::sin(na),
                                (float)(((int)(h >> 20) % 41) - 20)};
            }
        cr_lx = (float)(cols * (0.5 + 0.38 * std::cos(t * 0.52)));
        cr_ly = (float)(rows * (0.5 + 0.34 * std::sin(t * 0.39)));
    }
    uint32_t crystal_px(int x, int y, int cols, int rows, double bay, double hue, double s, double dim) const {
        float px = x + 0.5f, py = y + 0.5f;
        int gx0 = std::clamp((int)(px * CR_GX / cols), 0, CR_GX - 1);
        int gy0 = std::clamp((int)(py * CR_GY / rows), 0, CR_GY - 1);
        float d1 = 1e9f, d2 = 1e9f;
        int best = 0;
        for (int dy = -1; dy <= 1; dy++)
            for (int dx = -1; dx <= 1; dx++) {
                int gx = std::clamp(gx0 + dx, 0, CR_GX - 1);
                int gy = std::clamp(gy0 + dy, 0, CR_GY - 1);
                int id = gy * CR_GX + gx;
                float d = std::hypot(px - cr_seeds[id].x, py - cr_seeds[id].y);
                if (d < d1) { d2 = d1; d1 = d; best = id; }
                else if (d < d2 && id != best) { d2 = d; }
            }
        const CrSeed& cs = cr_seeds[best];
        float edge = d2 - d1;
        // сяючі енергетичні жили вздовж стиків кристалів
        if (edge < 1.35f) {
            double pulse = 0.65 + 0.35 * fsin(px * 0.09 + py * 0.09 - t * 2.8);
            double core = std::clamp(1.0 - edge / 1.35, 0.0, 1.0);
            RGB vc = hsl_rgb(hue + 28, 0.95, light ? 0.35 + 0.25 * (1 - core) : 0.55 + 0.40 * core * pulse);
            return ct_pk({vc.r * dim, vc.g * dim, vc.b * dim});
        }
        // 3D-освітлення грані кристала + внутрішні смуги заломлення
        float lx = cr_lx - px, ly = cr_ly - py, lz = rows * 0.28f;
        float ll = std::sqrt(lx * lx + ly * ly + lz * lz) + 1e-5f;
        lx /= ll; ly /= ll; lz /= ll;
        float ndotl = std::max(0.0f, cs.nx * lx * 0.65f + cs.ny * ly * 0.65f + 0.76f * lz);
        float spec = std::pow(ndotl, 7.0f);
        double refract = 0.5 + 0.5 * fsin((px - cs.x) * cs.nx * 0.42 + (py - cs.y) * cs.ny * 0.42);
        double bev = std::clamp((edge - 1.35) / 4.5, 0.0, 1.0);
        double lv = (0.18 + 0.52 * ndotl + 0.14 * refract) * (0.75 + 0.25 * bev) + 0.35 * spec;
        int q = std::clamp((int)std::floor(lv * 8.0 + bay), 0, 8);
        double qk = q / 8.0;
        RGB fc = hsl_rgb(hue + cs.h_off * 0.7, std::clamp(s * (0.55 + 0.4 * (1 - spec * 0.6)), 0.15, 0.95),
                         light ? 0.94 - 0.58 * qk : 0.05 + 0.82 * std::pow(qk, 1.2));
        return ct_pk({fc.r * dim, fc.g * dim, fc.b * dim});
    }

