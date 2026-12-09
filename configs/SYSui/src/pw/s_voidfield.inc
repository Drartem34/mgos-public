    // ---- «Зоряна безодня» (voidfield): політ у безодню — 3D-зоряне поле з перспективою ----
    // Кожна зірка має (x, y, z); камера повільно летить уперед (z рівномірно зменшується), проєкція
    // sx = cx + (x − камера)/z·f. Стану немає: z і місце народження — функції часу та номера «циклу» зірки,
    // тож кадр детермінований для будь-якого t (постери). Яскравість і розмір ∝ 1/z (субклітинкове AA),
    // у близьких — радіальний шлейф назовні; центр — темна пустота з пилом, навколо — туманне кільце
    // (дизер Байєра, 3 тони), що повільно обертається; віньєтка. Буфери перевиділяються лише при зміні розміру.
    static constexpr int VF_N = 1000;
    struct VfStar { float ph, tw_sp, tw_ph; };
    VfStar vf_st[VF_N] = {};
    bool vf_built = false;
    int vf_w = 0, vf_h = 0;
    std::vector<float> vf_acc;        // на клітинку: r·a, g·a, b·a, a — накопичення зірок
    std::vector<uint32_t> vf_frame;
    void void_prepare(int cols, int rows, double hue, double s, double dim) {
        const double NEAR = 0.05, FAR = 2.4, V = 0.075, RNG = FAR - NEAR;   // V — одиниць глибини за секунду
        if (!vf_built) {
            vf_built = true;
            for (int i = 0; i < VF_N; i++) {
                uint32_t h = hash((uint32_t)i * 0x9E3779B1u + 0x27D4EB2Fu), h2 = hash(h ^ 0xA5A5A5A5u);
                vf_st[i].ph = (float)((h & 0xFFFFFF) / 16777216.0);
                vf_st[i].tw_sp = (float)(0.6 + (h2 & 255) / 255.0 * 1.6);
                vf_st[i].tw_ph = (float)(((h2 >> 8) & 1023) * 0.0061359);
            }
        }
        if (vf_w != cols || vf_h != rows || vf_frame.size() != (size_t)cols * rows) {
            vf_w = cols; vf_h = rows;
            vf_acc.assign((size_t)cols * rows * 4, 0.0f);
            vf_frame.assign((size_t)cols * rows, 0u);
        } else std::fill(vf_acc.begin(), vf_acc.end(), 0.0f);

        // Палітра глибини: 0 — найближчі (майже білі з відтінком ціану), 15 — найдальші (синьо-фіолетові)
        double acc_pull = std::clamp(std::fmod(hue - 216.0 + 540.0, 360.0) - 180.0, -30.0, 30.0) * 0.25;
        double h_near = 184.0 + acc_pull * 0.5 + hue_hi * 0.3, h_far = 252.0 + acc_pull + hue_lo * 0.3;
        RGB pal[16];
        for (int j = 0; j < 16; j++) {
            double k = j / 15.0;
            double hh = h_near + (h_far - h_near) * k;
            double sat = std::clamp(0.30 + 0.55 * std::min(1.0, k * 2.5) + (s - 0.65) * 0.2, 0.2, 0.95);
            double l = 0.93 - 0.30 * std::sqrt(k);
            pal[j] = light ? hsl_rgb(hh, std::min(0.95, sat + 0.15), lt(l)) : hsl_rgb(hh, sat, l);
        }
        RGB c_flare = light ? hsl_rgb(h_near - 8.0, 0.8, 0.14) : hsl_rgb(h_near - 8.0, 0.45, 0.97);

        float* A = vf_acc.data();
        // Квадрат півшириною hs з центром (px, py) — площа перекриття з клітинками (AA); великі — з округленими кутами
        auto splat = [&](double px, double py, double hs, const RGB& c, double w) {
            if (w <= 0.004) return;
            int x0 = (int)std::floor(px - hs), x1 = (int)std::floor(px + hs);
            int y0 = (int)std::floor(py - hs), y1 = (int)std::floor(py + hs);
            if (x1 < 0 || y1 < 0 || x0 >= cols || y0 >= rows) return;
            x0 = std::max(x0, 0); y0 = std::max(y0, 0); x1 = std::min(x1, cols - 1); y1 = std::min(y1, rows - 1);
            double rr = hs * 1.2 + 0.5;
            for (int yy = y0; yy <= y1; yy++) {
                double oy = std::min(py + hs, yy + 1.0) - std::max(py - hs, (double)yy);
                if (oy <= 0) continue;
                for (int xx = x0; xx <= x1; xx++) {
                    double ox = std::min(px + hs, xx + 1.0) - std::max(px - hs, (double)xx);
                    if (ox <= 0) continue;
                    double a = ox * oy * w;
                    if (hs > 0.9) {
                        double ddx = xx + 0.5 - px, ddy = yy + 0.5 - py;
                        a *= std::clamp(rr - std::sqrt(ddx * ddx + ddy * ddy), 0.0, 1.0);
                    }
                    float* p = A + ((size_t)yy * cols + xx) * 4;
                    p[0] += (float)(c.r * a); p[1] += (float)(c.g * a); p[2] += (float)(c.b * a); p[3] += (float)a;
                }
            }
        };

        // Точка сходу ледь пливе (ліссажу), камера трохи зсувається вбік — живий 3D-паралакс
        double vcx = cols * (0.5 + 0.05 * std::sin(t * 0.037) + 0.02 * std::sin(t * 0.061 + 2.0));
        double vcy = rows * (0.47 + 0.045 * std::sin(t * 0.029 + 1.3));
        double camx = 0.06 * std::sin(t * 0.021 + 0.7), camy = 0.04 * std::sin(t * 0.027);
        double f = rows * 0.42;
        for (int i = 0; i < VF_N; i++) {
            const VfStar& S = vf_st[i];
            double u = t * V / RNG + S.ph;
            double cyc = std::floor(u);
            double z = FAR - (u - cyc) * RNG;
            uint32_t h = hash((uint32_t)i * 0x9E3779B1u ^ (uint32_t)(int64_t)cyc * 0x85EBCA77u);
            uint32_t h2 = hash(h ^ 0x68E31DA4u);
            double wx = ((h & 0xFFFF) / 65535.0 - 0.5) * 3.0;
            double wy = (((h >> 16) & 0xFFFF) / 65535.0 - 0.5) * 1.8;
            if (std::fabs(wx) < 0.04 && std::fabs(wy) < 0.04) wx = wx < 0 ? -0.06 : 0.06;
            double iz = 1.0 / z;
            double hx = vcx + (wx - camx) * iz * f, hy = vcy + (wy - camy) * iz * f;
            double izt = 1.0 / std::min(FAR, z + V * 0.6);                 // де зірка була ~0.6 с тому
            double tx = vcx + (wx - camx) * izt * f, ty = vcy + (wy - camy) * izt * f;
            if ((hx < -3 && tx < -3) || (hx > cols + 3 && tx > cols + 3) || (hy < -3 && ty < -3) || (hy > rows + 3 && ty > rows + 3))
                continue;
            double fin = std::clamp((FAR - z) / 0.35, 0.0, 1.0);           // плавна поява вдалині
            double b = std::min(1.0, std::pow(0.30 * iz, 1.5)) * fin * fin;   // далекі — майже фон
            b *= 0.80 + 0.20 * fsin(t * S.tw_sp + S.tw_ph);
            double fl = 0.0;                                                // рідкісний м'який спалах
            if ((h2 & 1023) < 12) {
                double zc = 0.32 + ((h2 >> 10) & 255) / 255.0 * 0.4;
                double q = 1.0 - std::fabs(z - zc) / 0.06;
                if (q > 0) fl = q * q * (3.0 - 2.0 * q);
            }
            int pj = std::clamp((int)((z - 0.12) / 1.5 * 15.0 + 0.5), 0, 15);
            const RGB& c = pal[pj];
            double hs = std::clamp(0.30 + 0.12 * iz, 0.5, 1.55);
            // Радіальний шлейф назовні від точки сходу (хвіст — ближче до центру), згасає до кінця
            double tdx = tx - hx, tdy = ty - hy, len = std::sqrt(tdx * tdx + tdy * tdy);
            double tk = std::clamp((0.75 - z) / 0.4, 0.0, 1.0);
            if (len > 0.8 && tk > 0.0) {
                int n = std::min(80, (int)(len * 2.0) + 1);
                double wst = b * tk * 0.85 * len / n;
                for (int j = 1; j <= n; j++) {
                    double p = (double)j / n, g = 1.0 - p;
                    splat(hx + tdx * p, hy + tdy * p, 0.5, c, wst * g * g);
                }
            }
            splat(hx, hy, hs, fl > 0.0 ? ct_mix(c, c_flare, fl) : c, std::min(1.0, b + fl));
            if (fl > 0.02)
                for (int a = 1; a <= 4; a++) {
                    double o = hs + a - 0.5, w = fl * 0.7 * (1.0 - a / 5.0);
                    splat(hx + o, hy, 0.5, c_flare, w); splat(hx - o, hy, 0.5, c_flare, w);
                    splat(hx, hy + o, 0.5, c_flare, w); splat(hx, hy - o, 0.5, c_flare, w);
                }
        }

        // Фон: майже чорний з ледь бірюзовим; пустота в центрі, туманне кільце (3 тони дизеру), пил, віньєтка
        RGB tone[4];
        if (!light) {
            tone[0] = hsl_rgb(185.0 + acc_pull * 0.2, 0.55, 0.030);
            tone[1] = hsl_rgb(h_far - 8.0, 0.50, 0.052);
            tone[2] = hsl_rgb(h_far - 28.0, 0.50, 0.076);
            tone[3] = hsl_rgb(h_near + 18.0, 0.45, 0.104);
        } else {
            tone[0] = hsl_rgb(185.0 + acc_pull * 0.2, 0.22, 0.950);
            tone[1] = hsl_rgb(h_far - 8.0, 0.22, 0.938);
            tone[2] = hsl_rgb(h_far - 28.0, 0.24, 0.924);
            tone[3] = hsl_rgb(h_near + 18.0, 0.22, 0.908);
        }
        const RGB& dust_c = pal[13];
        double R0 = rows * 0.13, Rn = rows * 0.30, Rw = rows * 0.17;
        double iR0 = 1.0 / (R0 * 2.2), iRw = 1.0 / Rw, iRd = 1.0 / (R0 * 2.6);
        double ca = std::cos(t * 0.017), sa = std::sin(t * 0.017);
        for (int y = 0; y < rows; y++) {
            double dy = y + 0.5 - vcy, ey = (y + 0.5) / rows * 2.0 - 1.0;
            uint32_t* out = vf_frame.data() + (size_t)y * cols;
            const float* P = A + (size_t)y * cols * 4;
            for (int x = 0; x < cols; x++, P += 4) {
                double dx = x + 0.5 - vcx, d = std::sqrt(dx * dx + dy * dy);
                static const uint8_t VB[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
                double bay = (VB[y & 3][x & 3] + 0.5) / 16.0;
                int ti = 0;
                double rr = (d - Rn) * iRw;
                if (rr > -1.0 && rr < 1.0) {
                    double ring = 1.0 - rr * rr; ring *= ring;
                    double u = dx * ca - dy * sa, v = dx * sa + dy * ca;
                    double n = 0.5 + 0.5 * fsin(u * 0.05 + 1.8 * fsin(v * 0.034 + 0.7));
                    n *= 0.55 + 0.45 * fsin(v * 0.07 - u * 0.025 + 2.0);
                    ti = std::clamp((int)(ring * n * 3.2 + bay), 0, 3);
                }
                RGB c = tone[ti];
                double vd = std::min(1.0, d * iR0); vd = vd * vd * (3.0 - 2.0 * vd);
                double ex = (x + 0.5) / cols * 2.0 - 1.0;
                double vig = 1.0 - 0.30 * (ex * ex * 0.8 + ey * ey);
                if (!light) {
                    double k = (0.35 + 0.65 * vd) * vig;
                    c = {c.r * k, c.g * k, c.b * k};
                } else {
                    double k = 0.6 + 0.4 * vd, e = 0.92 + 0.08 * vig;
                    c = {(1.0 - (1.0 - c.r) * k) * e, (1.0 - (1.0 - c.g) * k) * e, (1.0 - (1.0 - c.b) * k) * e};
                }
                // Дрібний пил біля точки сходу: густішає до центру, ледь мерехтить
                double dz = 1.0 - std::min(1.0, d * iRd);
                if (dz > 0.0) {
                    uint32_t hh = hash((uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ 0x5bd1e995u);
                    if ((hh & 255) < dz * 40.0) {
                        double tw = 0.5 + 0.5 * fsin(t * (0.4 + ((hh >> 8) & 15) * 0.08) + ((hh >> 12) & 1023) * 0.0061);
                        c = ct_mix(c, dust_c, (0.05 + 0.08 * tw) * dz);
                    }
                }
                double a = P[3];
                if (a > 0.003) {
                    double ia = 1.0 / a;
                    c = ct_mix(c, RGB{P[0] * ia, P[1] * ia, P[2] * ia}, std::min(1.0, a));
                }
                out[x] = ct_pk({c.r * dim, c.g * dim, c.b * dim});
            }
        }
    }
    uint32_t void_px(int x, int y, int cols, int rows, double bay) const {
        (void)cols; (void)rows; (void)bay;
        return vf_frame[(size_t)y * vf_w + x];
    }

