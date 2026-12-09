    // ---- «Аврора» — піксельні хвилі з playhorizon.dev (PixelAurora), у відтінку акценту ----
    // Дві «завіси» світла, що повільно хвилюються (передня ~80% висоти, задня ~60%): над краєм
    // завіси — сяйво з променями, біля краю — гаусів пік. Сума квантується в 10-кольорову
    // палітру з дизерингом Байєра 8×8. Плюс мерехтливі зорі та піксельний місяць 12×12.
    std::vector<float> au_front, au_frays, au_back, au_brays;
    std::vector<uint32_t> au_pal;
    void aurora_prepare(int cols, int rows, double hue, double s, double dim) {
        double H = rows * cell;
        au_front.resize(cols); au_frays.resize(cols); au_back.resize(cols); au_brays.resize(cols);
        for (int c = 0; c < cols; c++) {
            double a = (c + 0.5) * cell;
            au_front[c] = H * (0.8 + 0.07 * std::sin(0.004 * a + 0.32 * t) + 0.035 * std::sin(0.011 * a - 0.55 * t));
            au_frays[c] = 0.55 + 0.45 * std::sin(0.03 * a + 2.6 * std::sin(0.005 * a + 0.38 * t) + 0.25 * t);
            au_back[c]  = H * (0.6 + 0.06 * std::sin(0.003 * a - 0.21 * t + 2) + 0.03 * std::sin(0.009 * a + 0.4 * t));
            au_brays[c] = 0.5 + 0.5 * std::sin(0.022 * a - 2 * std::sin(0.004 * a - 0.27 * t) - 0.18 * t);
        }
        // палітра як в оригіналі (#100a1f → #ab3a75: темний → насичений), але по відтінках акценту
        au_pal.resize(10);
        double h0 = hue + hue_lo - 10, h1 = hue + hue_hi + 8;
        for (int i = 0; i < 10; i++) {
            double k = i / 9.0;
            RGB c = hsl_rgb(h0 + (h1 - h0) * k, std::clamp(s * (0.5 + 0.45 * k), 0.0, 1.0),
                            light ? 0.94 - 0.5 * std::pow(k, 1.15) : 0.07 + 0.42 * std::pow(k, 1.15));
            au_pal[i] = 0xFF000000u | (uint32_t)(std::clamp(c.r * dim, 0.0, 1.0) * 255) << 16
                      | (uint32_t)(std::clamp(c.g * dim, 0.0, 1.0) * 255) << 8 | (uint32_t)(std::clamp(c.b * dim, 0.0, 1.0) * 255);
        }
    }
    uint32_t aurora_px(int x, int y, int cols, int rows, double hue) const {
        static const int B8[64] = {0,32,8,40,2,34,10,42,48,16,56,24,50,18,58,26,12,44,4,36,14,46,6,38,60,28,52,20,62,30,54,22,
                                   3,35,11,43,1,33,9,41,51,19,59,27,49,17,57,25,15,47,7,39,13,45,5,37,63,31,55,23,61,29,53,21};
        static const char* MOON[12] = {"aaaaaaaaaaab","abbaaaaaaabb","abccbaaaabcb","abccbaaaaabb","aabbaaaaaaab","aaaaaabbaaab",
                                       "aaaaabccbaab","abbaabccbaab","bccbaabbaabb","abbaaaaaabcb","aaaaaaaaaabb","abbbbbbbbbbb"};
        auto sm = [](double e) { return e <= 0 ? 0.0 : e >= 1 ? 1.0 : e * e * (3 - 2 * e); };
        double H = rows * cell;
        // місяць: справа вгорі, з ореолом
        int mx = (int)(cols * 0.78), my = std::max(2, (int)(32.0 / cell));
        if (x >= mx && x < mx + 12 && y >= my && y < my + 12) {
            char ch = MOON[y - my][x - mx];
            RGB c = ch == 'a' ? hsl_rgb(hue + 40, 0.9, 0.92) : ch == 'b' ? hsl_rgb(hue + 35, 0.45, 0.8) : hsl_rgb(hue + 30, 0.3, 0.65);
            return 0xFF000000u | (uint32_t)(c.r * 255) << 16 | (uint32_t)(c.g * 255) << 8 | (uint32_t)(c.b * 255);
        }
        double ty = (y + 0.5) * cell;
        double w = 0.24 * H, M = 2 * std::pow(0.03 * H, 2);
        double v1 = std::min(140.0, 0.2 * H), j1 = std::min(100.0, 0.15 * H);
        double base = 0.25 + ty / H * 0.35, edge = sm(ty / v1) * sm((H - ty) / j1);
        double f = au_front[x] - ty, hb = au_back[x] - ty;
        double p = (base + (f > 0 ? std::exp(-f / w) * au_frays[x] : std::exp(-(f * f) / M)) * 7.5
                         + (hb > 0 ? std::exp(-hb / w) * au_brays[x] : std::exp(-(hb * hb) / M)) * 2.5) * edge;
        // ореол місяця
        double cxm = mx + 6, cym = my + 6, R = 2.4 * 12;
        double dm = std::max(std::fabs(y + 0.5 - cym), std::fabs(x + 0.5 - cxm));
        if (dm < R) p += 5 * (1 + 0.08 * std::sin(0.7 * t)) * sm(ty / 40) * std::pow(1 - dm / R, 2);
        int v = (int)std::floor(p);
        int jv = p - v > (B8[(y & 7) * 8 + (x & 7)] + 0.5) / 64.0 ? v + 1 : v;
        uint32_t px = au_pal[std::clamp(jv, 0, 9)];
        // зорі (верхня частина), мерехтять
        if (!light && ty < std::min(0.3 * H, 160.0) + 32) {
            uint32_t hs = hash(x * 2654435761u ^ (y * 40503u + 7));
            if ((hs % 30u) == 0 && (hs >> 8) % 6 == 0) {
                double r = 0.5 + 0.5 * std::sin(t * (0.6 + 1.4 * ((hs >> 12) % 100) / 100.0) + ((hs >> 20) % 63) * 0.1);
                if (r >= 0.35) { RGB c = r > 0.8 ? hsl_rgb(hue + 20, 0.6, 0.94) : hsl_rgb(hue, 0.35, 0.64);
                    px = 0xFF000000u | (uint32_t)(c.r * 255) << 16 | (uint32_t)(c.g * 255) << 8 | (uint32_t)(c.b * 255); }
            }
        }
        return px;
    }

