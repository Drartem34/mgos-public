    // ---- «Гіперпростір» (vortex): 3D фрактальний гексагональний тунель із варп-іскрами ----
    uint32_t vx_pal[16] = {};
    void vortex_prepare(double hue, double s, double dim) {
        double h0 = hue + hue_lo - 18, h1 = hue + hue_hi + 28;
        for (int i = 0; i < 16; i++) {
            double k = i / 15.0;
            double hh = h0 + (h1 - h0) * std::pow(k, 0.9) + (i >= 13 ? 25 * (k - 0.8) : 0);
            double ss = std::clamp(s * (0.45 + 0.55 * std::sin(k * 3.14159)), 0.15, 1.0);
            double ll = light ? 0.96 - 0.78 * std::pow(k, 1.15) : 0.025 + 0.90 * std::pow(k, 1.35);
            RGB c = hsl_rgb(hh, ss, ll);
            vx_pal[i] = ct_pk({c.r * dim, c.g * dim, c.b * dim});
        }
    }
    uint32_t vortex_px(int x, int y, int cols, int rows, double bay) const {
        double cx = cols * (0.5 + 0.08 * fsin(t * 0.42)), cy = rows * (0.5 + 0.07 * fcos(t * 0.33));
        double sc = 2.0 / std::max(1, rows);
        double dx = (x + 0.5 - cx) * sc, dy = (y + 0.5 - cy) * sc;
        double r = std::sqrt(dx * dx + dy * dy) + 1e-4;
        double ang = fatan2(dy, dx);
        // гексагональна + октагональна деформація перерізу тунелю
        double hex = 1.0 + 0.12 * fcos(ang * 6.0 - t * 0.7 + 1.2 / (r + 0.18))
                         + 0.05 * fsin(ang * 12.0 + t * 1.1);
        double rp = r * hex;
        double z = 1.35 / (rp + 0.045) + t * 2.6;
        double twist = ang + 0.85 / (rp + 0.11) + 0.32 * fsin(z * 0.3 - t * 0.8);
        // поздовжні енергетичні ребра та поперечні кільця глибини
        double ribs = std::fabs(fsin(twist * 6.0));
        double rings = fsin(z * 2.4);
        double cells_v = fsin(twist * 12.0 + z * 1.5) * fcos(twist * 6.0 - z * 2.4);
        double E = std::pow(ribs, 3.0) * 0.58 + std::max(0.0, rings - 0.45) * 1.35
                 + std::max(0.0, cells_v) * 0.42;
        // глибинне загасання біля центру + сяюче ядро сингулярності
        double fog = std::clamp(rp * 1.45, 0.0, 1.0);
        E *= fog;
        double core = std::exp(-rp * rp * 42.0) * (0.85 + 0.15 * fsin(t * 3.5));
        E = std::max(E, core * 1.15);
        // варп-іскри, що летять на глядача
        int sec = (int)((ang + 3.14159265) * 19.1) & 127;
        uint32_t sh = hash(sec * 7919u + 17u);
        if ((sh & 3) == 0 && rp > 0.08) {
            double sp = 1.8 + (sh % 11) * 0.18;
            double head = std::fmod(t * sp + (sh >> 8) * 0.013, 1.6);
            double dr = rp - head;
            if (dr > 0 && dr < 0.22 * rp + 0.03) E = std::max(E, 0.92 + 0.15 * (1 - dr / (0.22 * rp + 0.03)));
        }
        int qi = std::clamp((int)std::floor(E * 13.5 + bay), 0, 15);
        return vx_pal[qi];
    }

