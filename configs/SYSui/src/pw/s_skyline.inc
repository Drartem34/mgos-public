    // ---- Skyline (sk_*): піксельний Nissan-подібний спорткупе їде дорогою (вид збоку); повз — ліхтарі, дерева, знаки,
    //      зупинки, будівлі та зустрічні авто. Без буферів: усе аналітично, колір — з малої палітри sk_c. ----
    enum { SKY0 = 0, SKFAR = 8, SKWIN = 9, SKWIN2 = 10, SKTREE = 11, SKTREE2 = 12, SKPOLE = 13, SKGLOW = 14, SKROAD = 15,
           SKROAD2 = 16, SKLANE = 17, SKKERB = 18, SKB0 = 19, SKB1 = 20, SKB2 = 21, SKB3 = 22, SKGLASS = 23, SKGLASS2 = 24,
           SKTIRE = 25, SKRIM = 26, SKTAIL = 27, SKHEAD = 28, SKBEAM = 29, SKSTAR = 30, SKNEON = 31, SKSIGN = 32,
           SKONC = 33, SKSHEL = 34 };
    uint32_t sk_c[36] = {};
    int sk_gy = 0; double sk_k = 1, sk_ws = 9;
    static uint32_t sk_pack(RGB c) {
        auto q = [](double v) { return (uint32_t)(std::clamp(v, 0.0, 1.0) * 255); };
        return 0xFF000000u | q(c.r) << 16 | q(c.g) << 8 | q(c.b);
    }
    void skyline_prepare(int cols, int rows, double hue, double s, double dim) {
        sk_gy = (int)(rows * 0.80);
        sk_k = std::max(0.25, std::min(cols * 0.44, rows * 1.1)) / 100.0;
        sk_ws = (cols * 0.26) / (6.8 * sk_k);
        double hs = std::max(s, 0.5);
        auto C = [&](double h, double ss, double l) { return sk_pack(hsl_rgb(h, ss, std::clamp(l, 0.0, 1.0))); };
        auto D = [&](double dk, double lg) { return light ? lg : dk * dim; };   // яскравість: ніч (з появою) / день
        for (int i = 0; i < 8; i++) {                                           // небо: від зеніту до горизонту
            double f = i / 7.0, g = std::pow(f, 1.3);
            sk_c[SKY0 + i] = C(hue - 18 + 46 * f, hs * (light ? 0.55 : 0.8), light ? 0.80 + 0.14 * g : (0.045 + 0.27 * g) * dim);
        }
        sk_c[SKFAR] = C(hue, 0.35, D(0.085, 0.60));  sk_c[SKWIN] = C(hue + 42, 0.8, D(0.72, 0.62)); sk_c[SKWIN2] = C(hue, 0.3, D(0.15, 0.68));
        sk_c[SKTREE] = C(hue + 95, 0.35, D(0.11, 0.33)); sk_c[SKTREE2] = C(hue + 95, 0.4, D(0.19, 0.45));
        sk_c[SKPOLE] = C(hue, 0.15, D(0.05, 0.22)); sk_c[SKGLOW] = C(46, 0.9, 0.78);
        sk_c[SKROAD] = C(hue, 0.18, D(0.085, 0.40)); sk_c[SKROAD2] = C(hue, 0.18, D(0.13, 0.46));
        sk_c[SKLANE] = C(hue, 0.2, D(0.72, 0.95)); sk_c[SKKERB] = C(hue, 0.2, D(0.2, 0.64));
        sk_c[SKB0] = C(hue, hs * 0.8, 0.22 * (0.4 + 0.6 * dim)); sk_c[SKB1] = C(hue, hs, 0.38 * (0.4 + 0.6 * dim));
        sk_c[SKB2] = C(hue, hs, 0.55 * (0.4 + 0.6 * dim)); sk_c[SKB3] = C(hue, hs * 0.7, 0.80 * (0.4 + 0.6 * dim));
        sk_c[SKGLASS] = C(hue + 10, 0.4, 0.07); sk_c[SKGLASS2] = C(hue + 10, 0.5, 0.36);
        sk_c[SKTIRE] = C(hue, 0.1, 0.04); sk_c[SKRIM] = C(hue, 0.1, 0.72);
        sk_c[SKTAIL] = C(2, 0.9, 0.55); sk_c[SKHEAD] = C(50, 0.5, 0.95); sk_c[SKBEAM] = C(50, 0.6, 0.78);
        sk_c[SKSTAR] = C(hue + 30, 0.3, 0.88); sk_c[SKNEON] = C(hue + 8, 0.95, 0.62);
        sk_c[SKSIGN] = C(hue + 150, 0.7, D(0.42, 0.5)); sk_c[SKONC] = C(hue + 180, 0.4, 0.15);
        sk_c[SKSHEL] = C(hue + 20, 0.5, D(0.5, 0.78));
    }
    // профіль даху/капота (у «одиницях авто»: u 0..100 вздовж, v вгору)
    static double sk_top(double u) {
        static const double P[][2] = {{2, 12}, {3, 16}, {27, 16.3}, {35, 26}, {58, 26}, {74, 16.8}, {95, 14.2}, {99, 10}, {99, 5}};
        for (int i = 0; i < 8; i++)
            if (u <= P[i + 1][0]) { double a = (u - P[i][0]) / (P[i + 1][0] - P[i][0]); return P[i][1] + a * (P[i + 1][1] - P[i][1]); }
        return 0;
    }
    // 0 — прозоро. flip: авто їде ліворуч (зустрічне, темне).
    uint32_t sk_car_px(double u, double v, double bay, bool flip) const {
        if (flip) u = 100 - u;
        static const double WX[2] = {22, 79};
        double bob = flip ? 0 : 0.35 * std::sin(t * 10.7) + 0.2 * std::sin(t * 4.3), vb = v - bob;
        for (int i = 0; i < 2; i++) {
            double dx = u - WX[i], dy = v - 6.8, d = std::sqrt(dx * dx + dy * dy);
            if (d < 6.8) {
                if (flip) return sk_c[SKTIRE];
                if (d < 4.3) {
                    if (d < 1.4) return sk_c[SKRIM];
                    double sp = std::fmod(std::atan2(dy, dx) * (5 / 6.2831853) - t * sk_ws * (1 / 6.2831853) * 5 + 40.0, 1.0);
                    return sp < 0.3 ? sk_c[SKRIM] : sk_c[SKTIRE];
                }
                return sk_c[SKTIRE];
            }
        }
        if (u < 2 || u > 99 || vb < 4.5) {
            if (!flip && u >= 2 && u <= 9 && vb >= 19 && vb <= 20.8) return sk_c[SKB0];            // спойлер
            return 0;
        }
        double top = sk_top(u);
        if (!flip && ((u > 3.8 && u < 5.2) || (u > 7.6 && u < 9)) && vb > top && vb < 19) return sk_c[SKB0];   // стійки спойлера
        if (!flip && u >= 2 && u <= 9 && vb >= 19 && vb <= 20.8) return sk_c[SKB1];
        if (vb > top) return 0;
        for (int i = 0; i < 2; i++) {
            double dx = u - WX[i], dy = v - 6.8;
            if (dx * dx + dy * dy < 8.4 * 8.4) return sk_c[SKTIRE];                                   // арка
        }
        if (flip) {                                                                                    // зустрічне: силует із вікном і фарою
            if (u > 94 && vb > 10.5 && vb < 13) return sk_c[SKHEAD];
            if (u < 5.2 && vb > 10 && vb < 13.5) return sk_c[SKTAIL];
            double xl = 27 + (vb - 16.3) / 9.7 * 8 + 2.5, xr = 58 + (26 - vb) / 9.2 * 16 - 2.5;
            if (vb > 17.8 && vb < 24.5 && u > xl && u < xr) return sk_c[SKWIN2];
            return sk_c[SKONC];
        }
        double xl = 27 + (vb - 16.3) / 9.7 * 8 + 2.5, xr = 58 + (26 - vb) / 9.2 * 16 - 2.5;
        if (vb > 17.8 && vb < 24.5 && u > xl && u < xr) {                                             // скло
            if (u > 47.5 && u < 49.5) return sk_c[SKB1];                                              // B-стійка
            return std::fmod(u + vb * 0.8 + 100, 13.0) < 2.2 ? sk_c[SKGLASS2] : sk_c[SKGLASS];
        }
        if (u < 5.4 && vb > 9.5 && vb < 13.8) return sk_c[SKTAIL];                                    // задні ліхтарі
        if (u > 93.5 && vb > 10.5 && vb < 13.2) return sk_c[SKHEAD];                                  // фара
        if (u > 96 && vb > 7 && vb < 9) return sk_c[SKB3];
        if (vb > 8.0 && vb < 8.9 && u > 12 && u < 90) return sk_c[SKB0];                              // лінія порогу
        if (u > 51 && u < 52 && vb > 8.9 && vb < 16.5) return sk_c[SKB0];                             // шов дверей
        if (u > 44 && u < 49.5 && vb > 14 && vb < 14.9) return sk_c[SKB3];                            // ручка
        double r = (vb - 4.5) / std::max(1.0, top - 4.5), q = r * 3.2 + (bay - 0.5) * 0.9;
        if (r > 0.9) return sk_c[SKB3];
        return q > 2.1 ? sk_c[SKB2] : q > 1.0 ? sk_c[SKB1] : sk_c[SKB0];
    }
    uint32_t sk_px(int x, int y, int cols, int rows, double bay) const {
        const int gy = sk_gy; const double k = sk_k, spd = cols * 0.26;
        const int yr0 = gy - (int)(rows * 0.085), ypv = yr0 - std::max(2, (int)(rows * 0.03));
        const double offm = t * spd, offf = t * spd * 2.1, offr = t * cols * 0.02;
        // 1. передній план: тонкі стовпи, що миготять перед авто
        {   double sp = cols * 0.66, wx = x + offf; long n = (long)std::floor(wx / sp);
            if (hash((uint32_t)n * 977u + 3) % 3 == 0) {
                double lx = wx - n * sp - sp * 0.35;
                if (lx >= 0 && lx < std::max(1.0, 2.4 * k) && y > rows * 0.1) return sk_c[SKPOLE];
            }
        }
        // 2. наше авто
        double cx0 = cols * 0.5 - 50 * k, u = (x + 0.5 - cx0) / k, v = (gy - y - 0.5) / k;
        if (u >= -1 && u <= 101 && v >= -1 && v <= 30) { uint32_t c = sk_car_px(u, v, bay, false); if (c) return c; }
        // 3. зустрічне авто (дальня смуга, менше), раз на ~6 с
        {   const double P = 6.0; long sl = (long)std::floor(t / P);
            if (hashf((uint32_t)sl * 31u + 7) < 0.7) {
                double kk = k * 0.78, vel = cols * 0.62, xp = cols * 1.1 - (t - sl * P) * vel;
                int gy2 = gy - (int)(rows * 0.05);
                double uu = (x + 0.5 - xp) / kk, vv = (gy2 - y - 0.5) / kk;
                if (uu >= 0 && uu <= 100 && vv >= -1 && vv <= 30) {
                    uint32_t c = sk_car_px(uu, vv, bay, true);
                    if (c) return c;
                }
            }
        }
        uint32_t out;
        if (y >= yr0) {                                                         // дорога
            out = (y > gy + (int)(rows * 0.09) && (bay < 0.5)) ? sk_c[SKROAD2] : sk_c[SKROAD];
            if (y <= yr0 + 1) out = sk_c[SKKERB];
            else {
                int th = std::max(1, (int)(0.8 * k));
                double wr = x + offm; int yc = gy - (int)(rows * 0.04);
                if (std::abs(y - yc) < th && std::fmod(wr, cols * 0.12) < cols * 0.06) out = sk_c[SKLANE];
                int ye = gy + (int)(rows * 0.12);
                if (std::abs(y - ye) < th && std::fmod(x + offf, cols * 0.16) < cols * 0.08) out = sk_c[SKLANE];
                if (hash(((uint32_t)((x + offf * 1.4) / 2) << 12) ^ (uint32_t)(y * 131 + 5)) % 41 == 0) out = sk_c[SKROAD2];
            }
        } else if (y >= ypv) out = sk_c[SKKERB];                                // тротуар
        else {
            // небо
            double fs = std::clamp((double)y / std::max(1, ypv), 0.0, 1.0);
            out = sk_c[SKY0 + std::clamp((int)(fs * 7.0 + (bay - 0.5) * 0.9 + 0.5), 0, 7)];
            // місяць / сонце, зорі
            double mx = cols * 0.8, my = rows * 0.2, mr = std::max(3.0, rows * 0.055), md = std::hypot(x - mx, y - my);
            if (md < mr) out = light ? sk_c[SKGLOW] : sk_c[SKSTAR];
            else if (!light && md < mr * 1.9 && bay < 0.2 * (1 - (md - mr) / (mr * 0.9))) out = sk_c[SKSTAR];
            else if (!light && y < ypv * 0.55 && hash((uint32_t)x * 7919u + (uint32_t)y * 104729u) % 400 == 0
                     && std::sin(t * 2 + x) > -0.3) out = sk_c[SKSTAR];
            // далекі будівлі
            double wxf = x + offr, fw = std::max(6.0, cols * 0.05); long m = (long)std::floor(wxf / (fw * 2));
            double hb = rows * (0.1 + 0.3 * hashf((uint32_t)m * 7 + 1));
            if (y >= ypv - (int)hb) {
                out = sk_c[SKFAR];
                int wi = (int)wxf;
                if (!light && wi % 4 == 1 && y % 5 == 2 && hash((uint32_t)(wi / 4) * 31u + (uint32_t)(y / 5) * 17u) % 3 == 0) out = sk_c[SKWIN];
                else if (light && wi % 4 == 1 && y % 5 == 2) out = sk_c[SKWIN2];
            }
        }
        // 4. об'єкти узбіччя (повз авто)
        {   double W = std::max(30.0, cols * 0.2), wx = x + offm; long n = (long)std::floor(wx / W);
            uint32_t h = hash((uint32_t)n * 2654435761u + 11);
            double lx = wx - n * W, cxm = W * (0.3 + 0.4 * ((h >> 8) & 255) / 255.0), dx = lx - cxm;
            int ty = h % 7, w1 = std::max(1, (int)std::lround(1.3 * k));
            if (ty <= 1) {                                                        // ліхтар
                int yt = yr0 - (int)(rows * 0.4);
                double armx = cols * 0.04;
                if (std::abs(dx) < w1 * 0.5 + 0.3 && y >= yt && y <= yr0) return sk_c[SKPOLE];
                if (dx > 0 && dx < armx && y >= yt && y < yt + w1) return sk_c[SKPOLE];
                double hx = dx - armx, hy = y - (yt + w1);
                if (hx > -2 && hx < 2 && hy >= 0 && hy < 2) return sk_c[SKHEAD];
                if (!light) { double d = std::hypot(hx, hy * 1.2), R = rows * 0.17; if (d < R && bay < 0.55 * (1 - d / R)) return sk_c[SKGLOW]; }
            } else if (ty <= 3) {                                                 // дерево
                double R = rows * 0.085; int yb = yr0 - (int)(rows * 0.11);
                if (std::abs(dx) < w1 * 0.5 + 0.5 && y >= yb && y <= yr0) return sk_c[SKPOLE];
                double d = std::hypot(dx, y - (yb - R * 0.55));
                if (d < R) return std::hypot(dx + R * 0.3, y - (yb - R * 0.55) + R * 0.3) < R * 0.55 + (bay - 0.5) * R * 0.3 ? sk_c[SKTREE2] : sk_c[SKTREE];
            } else if (ty == 4) {                                                 // дорожній знак
                int yt = yr0 - (int)(rows * 0.26); double sw = cols * 0.05, sh = rows * 0.08;
                if (std::abs(dx) < w1 * 0.5 + 0.3 && y >= yt && y <= yr0) return sk_c[SKPOLE];
                if (dx > -sw * 0.5 && dx < sw * 0.5 && y >= yt - sh && y < yt) {
                    bool edge = dx < -sw * 0.5 + 1.2 || dx > sw * 0.5 - 1.2 || y < yt - sh + 1.2 || y >= yt - 1.2;
                    return edge ? sk_c[SKLANE] : sk_c[SKSIGN];
                }
            } else if (ty == 5) {                                                 // автобусна зупинка
                double sw = cols * 0.11, sh = rows * 0.13;
                if (dx > -sw * 0.5 && dx < sw * 0.5 && y >= yr0 - sh && y <= yr0) {
                    if (y < yr0 - sh + 2 || dx < -sw * 0.5 + 1.5 || dx > sw * 0.5 - 1.5) return sk_c[SKPOLE];
                    return (!light && bay < 0.7) || light ? sk_c[SKSHEL] : out;
                }
            }
        }
        // 5. світло фар і неонова підсвітка під авто (поверх фону)
        if (!light) {
            if (u > 99 && u < 170 && std::abs(v - 11.6) < 1 + (u - 99) * 0.13 && bay < 0.6 * (1 - (u - 99) / 71.0)) return sk_c[SKBEAM];
            if (u > 8 && u < 92 && v < 0 && v > -6 && bay < 0.55 * (1 + v / 6.0)) return sk_c[SKNEON];
        }
        return out;
    }

