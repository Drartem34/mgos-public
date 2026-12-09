    // ---- «Горизонт» (як playhorizon.dev): піксельний захід сонця у відтінку акценту ----
    // Небо з дизерним градієнтом, ретро-сонце зі смугами, що повзуть, 3 шари гір із деревами
    // (паралакс), туман над обрієм, мерехтливі зорі, падаюча зоря раз на ~9 с, світлячки.
    // Повертає ARGB (0 — прозоро), колір рахується тут, а не через палітру рівнів.
    std::vector<int> hz_top[3], hz_tree[3];
    // кеш hsl→rgb на кадр: у «Заході сонця» кольорів ~30, а викликів — сотні тисяч
    struct HC { double h, s, l; RGB c; bool used; };
    mutable HC hc_tab[128] = {};
    RGB hc(double h, double s, double l) const {
        uint64_t k = (uint64_t)(int64_t)std::llround(h * 64) * 1000003u ^ (uint64_t)std::llround(s * 4096) * 7919u ^ (uint64_t)std::llround(l * 4096);
        HC& e = hc_tab[k & 127];
        if (e.used && e.h == h && e.s == s && e.l == l) return e.c;
        e = {h, s, l, hsl_rgb(h, s, lt(l)), true};
        return e.c;
    }
    void horizon_prepare(int cols, int rows) {
        int horizon = (int)(rows * 0.56);
        auto ridge_top = [&](int L, double xs) {
            static const double BASE[3] = {-0.05, 0.08, 0.22}, AMP[3] = {0.07, 0.09, 0.11}, FREQ[3] = {0.05, 0.07, 0.09};
            double hgt = std::sin(xs * FREQ[L] + L * 1.7) * 0.5 + std::sin(xs * FREQ[L] * 2.3 + L * 4.1) * 0.3
                       + std::sin(xs * FREQ[L] * 5.1 + L * 2.9) * 0.2;
            return (int)std::round(horizon + rows * BASE[L] - rows * AMP[L] * (hgt + 0.6));
        };
        for (int L = 0; L < 3; L++) {
            hz_top[L].assign(cols, 0); hz_tree[L].assign(cols, 1 << 30);
            double shift = t * (0.5 + 1.3 * L);
            for (int x = 0; x < cols; x++) hz_top[L][x] = ridge_top(L, x + shift);
            if (L == 0) continue;
            int c0 = (int)std::floor(shift) - 4, c1 = (int)std::floor(cols + shift) + 4;
            for (int c = c0; c <= c1; c++) {                             // ялинки — спрайти-трикутники
                if (hash(c * 977 + L * 31) % 17 != 0) continue;
                int ttop = ridge_top(L, c), th = 3 + L + (int)(hash(c * 13 + L) % 3);
                for (int dy = 1; dy <= th; dy++) {
                    int half = dy <= 1 ? 0 : (th - dy + 1) / 2;
                    for (int dx = -half; dx <= half; dx++) {
                        int x = (int)std::floor(c - shift) + dx;      // колонка екрана
                        if (x < 0 || x >= cols) continue;
                        hz_tree[L][x] = std::min(hz_tree[L][x], ttop - dy);
                    }
                }
            }
        }
    }
    uint32_t horizon_px(int x, int y, int cols, int rows, double bay, double hue, double s, double dim) const {
        static const double PI = 3.14159265358979;
        auto pk = [&](RGB c) {
            c.r = std::clamp(c.r * dim, 0.0, 1.0); c.g = std::clamp(c.g * dim, 0.0, 1.0); c.b = std::clamp(c.b * dim, 0.0, 1.0);
            return 0xFF000000u | (uint32_t)(c.r * 255) << 16 | (uint32_t)(c.g * 255) << 8 | (uint32_t)(c.b * 255);
        };
        auto mix = [](RGB a, RGB b, double k) { return RGB{a.r + (b.r - a.r) * k, a.g + (b.g - a.g) * k, a.b + (b.b - a.b) * k}; };
        double h_top = hue + hue_lo - 8, h_hor = hue + hue_hi + 6;     // верх неба холодніший, обрій — теплий край палітри
        int horizon = (int)(rows * 0.56);
        double fy = (double)y / rows, fx = (double)x / std::max(1, cols - 1);

        // --- гори: 3 шари (від ближнього); вершини й ялинки пораховані per-column у horizon_prepare ---
        for (int L = 2; L >= 0; L--) {
            int top = hz_top[L][x];
            bool tree = y < top && y >= hz_tree[L][x];
            if (y < top && !tree) continue;
            double haze = L == 0 ? 0.62 : L == 1 ? 0.3 : 0.0;          // атмосферна перспектива
            RGB body = light ? hsl_rgb(h_top + 6 + 8 * (2 - L), s * (0.35 + 0.15 * L), 0.36 + 0.16 * (2 - L))   // день: ближні темніші
                             : mix(hc(h_top + 6, s * 0.5, 0.06 + 0.03 * (2 - L)), hc(h_hor, s * 0.55, 0.36), haze);
            if (tree) return pk(body);                                   // ялинки — силуети
            if (y == top) {
                RGB rim = hc(h_hor + 10, s * 0.8, 0.5 + 0.08 * (2 - L));
                double glow = std::exp(-std::pow((x - cols * 0.5) / (cols * 0.3), 2));
                return pk(mix(body, rim, 0.35 + 0.6 * glow));
            }
            if (L == 0) {                                               // туман біля підніжжя дальніх гір
                double fog = std::clamp((y - horizon + rows * 0.02) / (rows * 0.1), 0.0, 1.0) * 0.7;
                if (bay < fog) body = mix(body, hc(h_hor, s * 0.6, 0.55), 0.35);
            }
            return pk(body);
        }

        // --- небо: 9 смуг з дизерингом Байєра (пікселі, без гладкого градієнта) ---
        double g = std::clamp(fy / (horizon / (double)rows), 0.0, 1.0);
        g = std::pow(g, 1.6);
        const int NB = 9;
        double band = g * (NB - 1);
        int b0 = (int)band; double fr = band - b0;
        int b = std::min(NB - 1, b0 + (bay < fr ? 1 : 0));
        double k = (double)b / (NB - 1);
        RGB sky = hc(h_top + (h_hor - h_top) * k, s * (0.55 + 0.4 * k), 0.04 + 0.52 * std::pow(k, 1.6));

        // --- сонце: верх — майже білий, низ — у колір обрію; смуги внизу повзуть униз ---
        double sr = rows * 0.24, scx = cols * 0.5, scy = horizon - rows * 0.13;
        double ddx = (x + 0.5 - scx) / 1.0, ddy = y + 0.5 - scy;
        double dist = std::sqrt(ddx * ddx + ddy * ddy);
        if (dist < sr) {
            double o = (ddy + sr) / (2 * sr);                       // 0 — верх диска
            bool gap = false;
            if (o > 0.42) {
                double period = std::max(3.0, sr / 4.5), th = 1 + (o - 0.42) / 0.58 * period * 0.6;
                gap = std::fmod(std::fmod(y - scy - t * 2.2, period) + period, period) < th;
            }
            if (!gap) {
                RGB top = hsl_rgb(h_hor + 25, 0.9, light ? 0.97 : 0.9), bot = hsl_rgb(h_hor - 5, std::max(s, 0.75), light ? 0.72 : 0.6);
                return pk(mix(top, bot, std::clamp(o, 0.0, 1.0)));
            }
        } else if (dist < sr * 2.2) {                                // ореол
            double gl = (1 - (dist - sr) / (sr * 1.2)) * (0.9 + 0.1 * std::sin(t * 0.9));
            if (bay < gl * 0.55) sky = mix(sky, hc(h_hor + 15, 0.85, 0.7), 0.35 * gl);
        }

        // --- зорі (лише високо в небі) ---
        if (!light && fy < 0.42) {
            uint32_t hs = hash(x * 73856093u ^ y * 19349663u);
            if ((hs & 1023) < 9) {
                double tw = 0.5 + 0.5 * std::sin(t * (0.5 + (hs >> 10) % 20 * 0.1) + (hs >> 16) % 628 * 0.01);
                double br = (1 - fy / 0.42) * (0.35 + 0.65 * tw);
                if (br > 0.15) sky = mix(sky, ((hs >> 20) & 1) ? RGB{0.82, 0.78, 1.0} : RGB{1.0, 0.95, 0.89}, br);
            }
        }
        // --- падаюча зоря: раз на 9 с, ~0.9 с ---
        {
            long slot = (long)std::floor(t / 9.0);
            double ph = t - slot * 9.0 - (1 + 5 * hashf(slot * 7919 + 13));
            if (ph > 0 && ph < 0.9 && hashf(slot * 31 + 7) < 0.8) {
                int dir = hashf(slot * 17 + 3) < 0.5 ? -1 : 1;
                double sx = cols * (0.15 + 0.7 * hashf(slot * 101 + 5)) + dir * ph * cols * 0.4;
                double sy = rows * (0.05 + 0.2 * hashf(slot * 211 + 9)) + ph * rows * 0.25;
                double ex = x - sx, ey = y - sy;
                double along = -(ex * dir * 0.85 + ey * 0.5), across = std::fabs(ex * 0.5 - ey * dir * 0.85);
                if (along >= 0 && along < cols * 0.08 && across < 0.6) {
                    double a = std::sin(ph / 0.9 * PI) * (1 - along / (cols * 0.08));
                    sky = mix(sky, RGB{1.0, 0.95, 0.9}, a);
                }
            }
        }
        // --- хмаринки: піксельні смужки, що пливуть, з підсвіченим низом ---
        for (int c = 0; c < 3; c++) {
            double cy = rows * (0.12 + 0.11 * c), cw = cols * (0.22 + 0.08 * hashf(c * 5 + 1));
            double cx = std::fmod(cols * hashf(c * 9 + 2) + t * (1.2 + 0.7 * c), cols + cw) - cw * 0.5;
            double ddx2 = (x - cx) / (cw * 0.5), ddy2 = (y - cy) / 2.2;
            double shape = 1 - ddx2 * ddx2 - ddy2 * ddy2 * (1 + 0.6 * std::sin(x * 0.35 + c));
            if (shape > 0) { RGB cl = hc(h_top + 10, s * 0.4, 0.18 + 0.05 * c); if (ddy2 > 0.25) cl = hc(h_hor, s * 0.7, 0.42); sky = cl; }
        }
        (void)fx;
        return pk(sky);
    }


