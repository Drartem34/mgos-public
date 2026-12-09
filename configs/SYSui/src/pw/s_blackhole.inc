    // ---- «Чорна діра» — гравітаційна сингулярність у піксель-арті ----
    // Абсолютно чорна тінь, тонке фотонне кільце, майже ребром — акреційний диск (кеплерівське
    // обертання, ліва сторона яскравіша — доплерівське підсилення), над і під тінню — вигнуте
    // лінзою зображення дальнього боку диска. Фон (зорі, туманність) і «привиди» вікон та курсора
    // беруться через рівняння точкової лінзи β = θ − θE²/θ, тож біля діри вони викривляються,
    // розтягуються в дуги й з'являються з протилежного боку (кільце Ейнштейна).
    // Привиди видно лише там, де лінза помітно зсуває картинку — під самими вікнами їх немає.
    struct BHRect { float x0, y0, x1, y1; bool active; };
    std::vector<BHRect> bh_wins;           // у клітинках сітки
    double bh_cx = -1e9, bh_cy = -1e9;     // курсор, у клітинках
    std::vector<uint32_t> bh_pal;          // 12 рівнів світла диска
    RGB bh_bg[16][4], bh_star, bh_acc, bh_rim, bh_cur;   // кольори на кадр (hsl_rgb на кожен піксель дорогий)
    // «Засмоктування»: від країв вікон, звернених до діри, відриваються пікселі (справжні кольори
    // вікна — з маленького знімка екрана bh_shot, або синтетичні, якщо знімка нема) і по спіралі
    // падають у діру, нагріваючись до кольору диска та гаснучи за горизонтом подій.
    struct BHPart { float x, y, vx, vy, life; uint32_t c; };
    std::vector<BHPart> bh_parts;
    std::vector<uint32_t> bh_shot; int bh_shot_w = 0, bh_shot_h = 0;   // знімок екрана в сітці клітинок
    double bh_last_t = -1, bh_spawn_acc = 0;
    bool bh_draw_wins = false;   // прев'ю: малювати самі «вікна» (у системі на їхньому місці справжні)
    uint32_t bh_win_color(const BHRect& w, double px, double py, int cols, int rows) const {
        if (!bh_shot.empty() && cols > 0 && rows > 0) {
            int sx = std::clamp((int)(px * bh_shot_w / cols), 0, bh_shot_w - 1), sy = std::clamp((int)(py * bh_shot_h / rows), 0, bh_shot_h - 1);
            return bh_shot[sy * bh_shot_w + sx] | 0xFF000000u;
        }
        // синтетичне «вікно»: заголовок у кольорі акценту, тіло темне з рядками «тексту»
        auto pk = [](RGB c) { return 0xFF000000u | (uint32_t)(c.r * 255) << 16 | (uint32_t)(c.g * 255) << 8 | (uint32_t)(c.b * 255); };
        if (py - w.y0 < 2.5) return pk(bh_acc);
        int ly = (int)(py - w.y0), lx = (int)(px - w.x0);
        if (ly % 3 == 1 && lx > 2 && (hash(ly * 131 + (int)w.x0) % 40) + 5 > lx % 45) return pk(RGB{0.82, 0.82, 0.88});
        return pk(RGB{0.11, 0.11, 0.14});
    }
    void blackhole_particles(int cols, int rows) {
        double dt = t - bh_last_t;
        if (bh_last_t < 0 || dt < 0 || dt > 0.5) dt = 0.05;
        bh_last_t = t;
        if (dt <= 0) return;
        const double hx = cols * 0.5, hy = rows * 0.5, Rs = rows * 0.13, Rinf = rows * 1.1;
        // народження: точки периметра, повернуті до діри; ближче вікно — більше пікселів
        for (const auto& w : bh_wins) {
            double nx = std::clamp(hx, (double)w.x0, (double)w.x1), ny = std::clamp(hy, (double)w.y0, (double)w.y1);
            double d = std::hypot(nx - hx, ny - hy);
            if (d < Rs) continue;                                    // діра під вікном
            double strength = std::clamp((Rinf - d) / Rinf, 0.08, 1.0);
            double per = 2 * ((w.x1 - w.x0) + (w.y1 - w.y0));
            bh_spawn_acc += per * strength * strength * 2.8 * dt;
            int n = (int)bh_spawn_acc; bh_spawn_acc -= n;
            for (int i = 0; i < n * 3 && n > 0 && bh_parts.size() < 5000; i++) {
                double u = rndf() * per, px, py, ex, ey;   // точка на периметрі і зовнішня нормаль
                double W = w.x1 - w.x0, H = w.y1 - w.y0;
                if (u < W) { px = w.x0 + u; py = w.y0; ex = 0; ey = -1; }
                else if (u < W + H) { px = w.x1; py = w.y0 + (u - W); ex = 1; ey = 0; }
                else if (u < 2 * W + H) { px = w.x1 - (u - W - H); py = w.y1; ex = 0; ey = 1; }
                else { px = w.x0; py = w.y1 - (u - 2 * W - H); ex = -1; ey = 0; }
                double tx = hx - px, ty = hy - py, tl = std::sqrt(tx * tx + ty * ty) + 1e-6;
                double face = (ex * tx + ey * ty) / tl;
                if (face <= 0.05 || rndf() > face) continue;          // лише боки, звернені до діри
                if (--n < 0) break;
                uint32_t c = bh_win_color(w, px - ex * 0.8, py - ey * 0.8, cols, rows);   // колір з краю вікна
                double sp = 2 + 4 * rndf();
                bh_parts.push_back({(float)(px + ex * 0.6), (float)(py + ey * 0.6),
                                    (float)(tx / tl * sp - ty / tl * sp * 0.6), (float)(ty / tl * sp + tx / tl * sp * 0.6), 0, c});
            }
        }
        // рух: тяжіння ~1/r^1.5 + закручування, легке гальмування — спіраль
        int steps = dt > 0.06 ? 2 : 1; double h = dt / steps;
        for (int st = 0; st < steps; st++)
            for (auto& p : bh_parts) {
                double rx = hx - p.x, ry = hy - p.y, r = std::sqrt(rx * rx + ry * ry) + 1e-6;
                double a = 3800.0 / std::pow(std::max(r, Rs * 0.8), 1.5);
                double ux = rx / r, uy = ry / r;
                p.vx += (ux * a - uy * a * 0.55) * h; p.vy += (uy * a + ux * a * 0.55) * h;
                double k = 1 - 0.25 * h; p.vx *= k; p.vy *= k;
                double v = std::sqrt(p.vx * p.vx + p.vy * p.vy);
                if (v > 140) { p.vx *= 140 / v; p.vy *= 140 / v; }
                p.x += p.vx * h; p.y += p.vy * h; p.life += h;
            }
        bh_parts.erase(std::remove_if(bh_parts.begin(), bh_parts.end(), [&](const BHPart& p) {
            double r = std::hypot(p.x - hx, p.y - hy);
            return r < Rs || p.life > 14 || p.x < -20 || p.y < -20 || p.x > cols + 20 || p.y > rows + 20;
        }), bh_parts.end());
    }
    void blackhole_draw_particles(unsigned char* data, int stride, int cols, int rows) const {
        const double hx = cols * 0.5, hy = rows * 0.5, Rs = rows * 0.13;
        RGB hot = hsl_rgb(hue0 + 35, 0.6, 0.88);
        auto put = [&](int x, int y, uint32_t c, double a) {
            if (x < 0 || y < 0 || x >= cols || y >= rows) return;
            uint32_t* px = (uint32_t*)(data + y * stride) + x, o = *px;
            auto ch = [&](int sh) { return (uint32_t)std::lround(((o >> sh) & 255) * (1 - a) + ((c >> sh) & 255) * a) << sh; };
            *px = 0xFF000000u | ch(16) | ch(8) | ch(0);
        };
        if (bh_draw_wins)
            for (const auto& w : bh_wins)
                for (int y = std::max(0, (int)w.y0); y < std::min(rows, (int)w.y1); y++)
                    for (int x = std::max(0, (int)w.x0); x < std::min(cols, (int)w.x1); x++)
                        put(x, y, bh_win_color(w, x + 0.5, y + 0.5, cols, rows), 1);
        for (const auto& p : bh_parts) {
            double r = std::hypot(p.x - hx, p.y - hy);
            double heat = std::clamp((Rs * 3.2 - r) / (Rs * 2.2), 0.0, 1.0);   // біля діри — розпечені
            uint32_t c = p.c;
            if (heat > 0) {
                RGB o{((c >> 16) & 255) / 255.0, ((c >> 8) & 255) / 255.0, (c & 255) / 255.0};
                RGB m{o.r + (hot.r - o.r) * heat, o.g + (hot.g - o.g) * heat, o.b + (hot.b - o.b) * heat};
                c = 0xFF000000u | (uint32_t)(m.r * 255) << 16 | (uint32_t)(m.g * 255) << 8 | (uint32_t)(m.b * 255);
            }
            double fade = std::clamp((r - Rs) / (Rs * 0.4), 0.0, 1.0) * std::min(1.0, (double)p.life * 4);
            put((int)p.x, (int)p.y, c, fade);
            // хвіст — спагетифікація: що швидше, то довший
            double v = std::hypot(p.vx, p.vy);
            int tail = std::min(4, (int)(v / 25));
            for (int k = 1; k <= tail; k++)
                put((int)(p.x - p.vx / v * k), (int)(p.y - p.vy / v * k), c, fade * (0.6 - 0.12 * k));
        }
    }
    void blackhole_prepare(double hue, double s, double dim) {
        for (int b = 0; b < 16; b++)
            for (int l = 0; l < 4; l++) bh_bg[b][l] = hsl_rgb(hue + hue_lo * 0.6 + 12 * (b / 15.0), s * 0.55, 0.012 + 0.03 * l);
        bh_star = hsl_rgb(hue + 30, 0.4, 0.9); bh_acc = hsl_rgb(hue, std::max(s, 0.6), 0.62);
        bh_rim = hsl_rgb(hue + 20, 0.5, 0.85); bh_cur = hsl_rgb(hue + 25, 0.8, 0.7);
        bh_pal.resize(12);
        for (int i = 0; i < 12; i++) {
            double k = i / 11.0;
            // зовні — глибокий акцент, всередині — тепліший і майже білий
            RGB c = hsl_rgb(hue + hue_lo + (40 - hue_lo) * std::pow(k, 1.4), std::clamp(s * (1.0 - 0.75 * std::pow(k, 3)), 0.0, 1.0),
                            0.08 + 0.88 * std::pow(k, 1.1));
            bh_pal[i] = 0xFF000000u | (uint32_t)(std::clamp(c.r * dim, 0.0, 1.0) * 255) << 16
                      | (uint32_t)(std::clamp(c.g * dim, 0.0, 1.0) * 255) << 8 | (uint32_t)(std::clamp(c.b * dim, 0.0, 1.0) * 255);
        }
    }
    // швидкі sin/atan2 для «Чорної діри» (точності ~1e-3 вистачає для пікселів, а коштують у ~5 разів менше)
    static double fsin(double x) {
        x = x * 0.15915494309189535; x -= std::floor(x + 0.5);           // → [-0.5, 0.5) обертів
        double y = x * (8 - 16 * std::fabs(x));                           // парабола
        return y * (0.775 + 0.225 * std::fabs(y));                        // уточнення
    }
    static double fcos(double x) { return fsin(x + 1.5707963267948966); }
    static double fatan2(double y, double x) {
        double ax = std::fabs(x), ay = std::fabs(y), mx = std::max(ax, ay);
        if (mx == 0) return 0;
        double a = std::min(ax, ay) / mx, s2 = a * a;
        double r = ((-0.0464964749 * s2 + 0.15931422) * s2 - 0.327622764) * s2 * a + a;
        if (ay > ax) r = 1.5707963267948966 - r;
        if (x < 0) r = 3.141592653589793 - r;
        return y < 0 ? -r : r;
    }
    static double fhyp(double a, double b) { return std::sqrt(a * a + b * b); }
    double swirl_t = 0;
    uint32_t blackhole_px(int x, int y, int cols, int rows, double bay, double hue, double s, double dim) const {
        auto pk = [&](RGB c) {
            return 0xFF000000u | (uint32_t)(std::clamp(c.r * dim, 0.0, 1.0) * 255) << 16
                 | (uint32_t)(std::clamp(c.g * dim, 0.0, 1.0) * 255) << 8 | (uint32_t)(std::clamp(c.b * dim, 0.0, 1.0) * 255);
        };
        auto mix = [](RGB a, RGB b, double k) { return RGB{a.r + (b.r - a.r) * k, a.g + (b.g - a.g) * k, a.b + (b.b - a.b) * k}; };
        const double cx = cols * 0.5, cy = rows * 0.5;
        const double Rs = rows * 0.13;                       // радіус тіні
        double dx = x + 0.5 - cx, dy = y + 0.5 - cy;
        double r = std::sqrt(dx * dx + dy * dy);

        // --- світло диска: прямий диск + лінзоване гало + фотонне кільце ---
        const double inc = 0.15, tilt = -0.07;               // майже ребром, трохи нахилений
        double dyb = dy - tilt * dx, dz = dyb / inc;
        double rd = std::sqrt(dx * dx + dz * dz);
        const double Rin = Rs * 1.3, Rout = Rs * 4.3;
        double I = 0;
        if (rd > Rin && rd < Rout && (r > Rs || dyb > 0)) {  // дальня половина за тінню схована
            double u = (rd - Rin) / (Rout - Rin);
            double ang = fatan2(dz, dx);
            double om = (Rin / rd) * std::sqrt(Rin / rd);              // Кеплер: всередині швидше
            double sw = 0.62 + 0.38 * fsin(rd * 1.25 - t * om * 2.2 + ang * 3) * fsin(rd * 0.45 + ang * 2 - t * om * 1.3);
            double edge = smooth(u / 0.05) * smooth((1 - u) / 0.3);
            I = (1 - u) * std::sqrt(1 - u) * sw * edge * (1 + 0.5 * (-dx / std::max(rd, 1.0))) * 1.25;
        }
        if (r > Rs * 0.97 && r < Rs * 2.1) {                 // дальній бік диска, вигнутий над і під тінню
            double a = fatan2(dy, dx), sa = std::fabs(fsin(a));
            double Rh = Rs * (1.2 + 0.12 * sa), w = Rs * (0.07 + 0.13 * sa);
            double d = (r - Rh) / w;
            double h = std::exp(-d * d) * (0.45 + 0.55 * sa) * (1 + 0.45 * (-fcos(a)));
            I += h * (0.82 + 0.18 * fsin(a * 6 - t * 1.6 + r * 0.7));
        }
        { double d = (r - Rs * 1.02) / 0.8; I += std::exp(-d * d) * 0.95; }   // фотонне кільце

        RGB bg{0, 0, 0};
        bool shadow = r < Rs;
        if (!shadow) {
            // --- фон через точкову лінзу + «закручування» простору біля діри ---
            const double E = Rs * 1.85;
            double k = (r - E * E / r) / r;                   // <0 — зображення з протилежного боку
            double sx = dx * k, sy = dy * k, qx, qy;
            if (r < Rs * 7) {                                  // далі закручування менше пікселя — не рахуємо
                double swirl = 1.1 * (Rs * Rs) / (r * r) + swirl_t * (Rs / r);
                double cs = fcos(swirl), sn = fsin(swirl);
                qx = cx + sx * cs - sy * sn; qy = cy + sx * sn + sy * cs;
            } else { qx = cx + sx; qy = cy + sy; }
            double shift = fhyp(qx - (x + 0.5), qy - (y + 0.5));
            double e2 = E * E / (r * r), mag = std::min(3.0, 1.0 / std::max(0.05, std::fabs(1 - e2 * e2)));

            // туманність — 3 рівні з дизерингом
            double neb = 0.5 + 0.25 * fsin(qx * 0.045 + t * 0.03) * fsin(qy * 0.06 - qx * 0.021)
                       + 0.25 * fsin(qx * 0.013 - qy * 0.029 + 1.3);
            int lv = std::clamp((int)(neb * 3 + bay - 0.5), 0, 3);
            bg = bh_bg[std::clamp((int)(qy * 15 / rows), 0, 15)][lv];   // завжди «нічна», і у світлій темі

            // зорі (сітка в координатах джерела — лінза їх тягне в дуги)
            int ix = (int)std::floor(qx), iy = (int)std::floor(qy);
            uint32_t hs = hash((uint32_t)ix * 73856093u ^ (uint32_t)iy * 19349663u ^ 0xB1ACu);
            if ((hs & 511) < 5) {
                double tw = 0.55 + 0.45 * fsin(t * (0.4 + (hs >> 10) % 17 * 0.12) + (hs >> 16) % 628 * 0.01);
                RGB sc = ((hs >> 20) & 1) ? RGB{0.85, 0.82, 1.0} : bh_star;
                bg = mix(bg, sc, std::min(1.0, tw * (0.55 + 0.25 * mag)));
            }

            // привиди вікон і курсора — лише там, де лінза помітно зсунула картинку
            double gw = std::clamp((shift - 1.5) / 4.0, 0.0, 1.0);
            if (gw > 0) {
                double cd = fhyp(qx - bh_cx, qy - bh_cy);
                if (cd < 3.2) bg = mix(bg, cd < 1.3 ? RGB{1, 0.97, 0.95} : bh_cur, (cd < 1.3 ? 1.0 : 0.5) * gw);
            }
            // тонке гравітаційне «затемнення» перед тінню
            if (r < Rs * 1.5) { double f = (r - Rs) / (Rs * 0.5); bg = mix(RGB{0, 0, 0}, bg, f * f); }
        }

        // світло диска поверх фону — 12 рівнів з дизерингом Байєра
        double q = std::clamp(I, 0.0, 1.35) / 1.35 * 11 + (bay - 0.5);
        int qi = (int)std::floor(q);
        if (qi >= 1 && !bh_pal.empty()) return bh_pal[std::min(qi, 11)];
        if (shadow) return 0xFF000000u;
        return pk(bg);
    }

