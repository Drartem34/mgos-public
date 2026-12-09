    // ---- «Дах» — мінімалістична нічна сцена (власний персонаж) ----
    // Дах хмарочоса з антенами й кабелями; знизу ліворуч на краю сидить дівчина в худі й навушниках із
    // вушками (силует спиною до глядача з контровим світлом місяця), поруч ноут із логами, що біжать.
    // Праворуч — місто до обрію, збоку від центру — великий цифровий місяць зі скан-лініями в хмарах,
    // довкола дівчини левітують темні частинки. Усе в кількох відтінках акценту, як інші піксельні шпалери.
    std::vector<uint32_t> rt_base, rt_frame;
    std::vector<uint8_t> rt_dep;            // 0 небо, 1 місяць, 2 місто, 3 дах і антени, 4 дівчина/ноут
    int rt_w = 0, rt_h = 0, rt_light = -1, rt_hue = -9999;
    int rt_gx = 0, rt_gy = 0, rt_s = 1, rt_edge = 0, rt_roof = 0, rt_hor = 0;
    int rt_sx = 0, rt_sy = 0, rt_sw = 0, rt_sh = 0;          // екран ноута
    int rt_mx = 0, rt_my = 0, rt_mr = 0;                     // місяць
    struct RtWin { int x, y; float ph; };
    std::vector<RtWin> rt_wins;
    std::vector<CtAnt> rt_ants;
    RGB rt_c[16];
    // 0 небо верх, 1 небо обрій, 2 місяць, 3 скан-лінія місяця, 4 хмара, 5 підсвічений край хмари,
    // 6 дальнє місто, 7 ближнє місто, 8 вікно, 9 дах, 10 край даху, 11 силует, 12 волосся, 13 контрове світло,
    // 14 світлодіод/акцент, 15 світло екрана
    void roof_palette(double H, double s) {
        double lo = hue_lo, hi = hue_hi;
        if (!light) {
            rt_c[0] = hsl_rgb(H + lo - 10, s * 0.55, 0.045); rt_c[1] = hsl_rgb(H + hi, s * 0.6, 0.24);
            rt_c[2] = hsl_rgb(H + hi + 10, 0.5, 0.88);       rt_c[3] = hsl_rgb(H + hi + 10, 0.45, 0.6);
            rt_c[4] = hsl_rgb(H - 5, s * 0.45, 0.10);        rt_c[5] = hsl_rgb(H + hi, s * 0.55, 0.32);
            rt_c[6] = hsl_rgb(H, s * 0.45, 0.13);            rt_c[7] = hsl_rgb(H - 5, s * 0.4, 0.075);
            rt_c[8] = hsl_rgb(H + hi + 15, 0.85, 0.68);      rt_c[9] = hsl_rgb(H - 8, s * 0.3, 0.05);
            rt_c[10] = hsl_rgb(H + hi, s * 0.6, 0.28);       rt_c[11] = hsl_rgb(H - 10, 0.35, 0.03);
            rt_c[12] = hsl_rgb(H - 10, 0.3, 0.06);           rt_c[13] = hsl_rgb(H + hi + 10, 0.7, 0.64);
            rt_c[14] = hsl_rgb(H, 0.95, 0.66);               rt_c[15] = hsl_rgb(H + hi + 20, 0.6, 0.74);
        } else {
            rt_c[0] = hsl_rgb(H + lo, s * 0.35, 0.78);       rt_c[1] = hsl_rgb(H + hi, s * 0.45, 0.93);
            rt_c[2] = hsl_rgb(H + hi, 0.4, 0.99);            rt_c[3] = hsl_rgb(H + hi, 0.35, 0.87);
            rt_c[4] = hsl_rgb(H, s * 0.3, 0.86);             rt_c[5] = hsl_rgb(H + hi, s * 0.3, 0.96);
            rt_c[6] = hsl_rgb(H, s * 0.25, 0.68);            rt_c[7] = hsl_rgb(H - 5, s * 0.25, 0.52);
            rt_c[8] = hsl_rgb(H, 0.55, 0.88);                rt_c[9] = hsl_rgb(H - 8, s * 0.2, 0.30);
            rt_c[10] = hsl_rgb(H + hi, s * 0.3, 0.62);       rt_c[11] = hsl_rgb(H - 10, 0.25, 0.13);
            rt_c[12] = hsl_rgb(H - 10, 0.22, 0.18);          rt_c[13] = hsl_rgb(H + hi, 0.5, 0.80);
            rt_c[14] = hsl_rgb(H, 0.95, 0.55);               rt_c[15] = hsl_rgb(H + hi, 0.4, 0.93);
        }
    }
    void roof_build(int cols, int rows, double hue, double s) {
        static const double BY[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
        // дівчина спиною до глядача, дивиться праворуч на місто; ряд 26 — стегна на даху, нижче — ноги за краєм
        static const char* SPR[44] = {"...........K......K...........", "..........KK.....KK...........", "..........KkK...KkK...........", ".........KbbbbbbbbbK..........", "........hhhhhhhhhgghh.........", ".......hhhhhhhhhhhggghr.......", "......hhhhhhhhhhhhhhhhhr......", "......hhhhhhhhhhhhhhhhhr......", "......hhhhhhhhhhhhhhhEEr......", "......hhhhhhhhhhhhhhhELr......", "......hhhhhhhhhhhhhhhELr......", "......hhhhhhhhhhhhhhhEEr......", "......hhhhhhhhhhhhhhhhr.......", "......hhhhhhhhhhhhhhhhr.......", ".......hhhhhhhhhhhhhhr........", ".......hhhhhhhhhhhhhh.........", "......hhhh.hhhhhhhhh..........", ".....HHHHHHhhhhhhHHHH.........", "....HHHDDDDHHHHDDDHHHr........", "...HHHHHHHHHHHHHHHHHHHr.......", "...HHHHHHHHHHHHHHHHHHHHr......", "..HHHHHHHDHHHHHHHHHHHHHr......", "..HHHHHHHDHHHHHHHHHHHHHHr.....", "..HHHHHHHDHHHHHHHHHHHHHHr.....", "..HHHHHHHDHHHHHHHHHHHHHHr.....", "..HHHHHHHDHHHHHHHHHHHHHHHr....", "..HHHHHHHDHHHHHHHHHHHHHHHr....", "..HHHHHHHDHHHHHHHHHHHHHHHr....", "..HHHHHHHDHHHHHHHHHHHHHHHr....", "..HHHHHHHDHHHHHHHHHHHHHHHHr...", "..HHHHHHHDHHHHHHHHHHHHHHHHr...", "...HHHHHHDHHHHHHHHHHHHHHHHr...", "...HHHHHHHHHHHHHHHHHHHPPPPPr..", "...HHHHHHHHHHHHHHHHHPPPPPPPPr.", "...HHHHHHHHHHHHHHHHPPPPPPPPPPr", "....HHHHHHHHHHHHHHPPPPPPPPPPPP", "....PPPPPPPPPPPPPPPPPPPPPPPPPP", ".........................PPPP.", ".........................PPP..", ".........................PPP..", "........................PPP...", "........................PPP...", "........................PPP...", "........................SSSS.."};
        auto bay = [&](int x, int y) { return (BY[y & 3][x & 3] + 0.5) / 16.0; };
        rt_w = cols; rt_h = rows; rt_light = light; rt_hue = (int)std::lround(hue);
        roof_palette(rt_hue, s);
        const RGB* C = rt_c;
        size_t N = (size_t)cols * rows;
        rt_base.assign(N, ct_pk(C[0])); rt_dep.assign(N, 0); rt_wins.clear(); rt_ants.clear();
        auto put = [&](int x, int y, RGB c, int d) {
            if (x < 0 || y < 0 || x >= cols || y >= rows) return;
            size_t p = (size_t)y * cols + x; rt_base[p] = ct_pk(c); rt_dep[p] = d;
        };
        auto get = [&](int x, int y) { return ct_un(rt_base[(size_t)y * cols + x]); };
        uint32_t sd = 0xD00F5EEDu;
        auto rf = [&]() { sd = hash(sd + 0x9E3779B9u); return (sd & 0xFFFFFF) / double(0x1000000); };
        auto ri = [&](int a, int b) { return a + (int)(rf() * (b - a + 1)); };
        int S = rt_s = std::max(1, (int)std::lround(rows / 200.0));   // дівчина ~25% висоти кадру
        int hor = rt_hor = (int)(rows * 0.64);
        // небо: дизерні смуги
        for (int y = 0; y < rows; y++) {
            const int NB = 10;
            double band = std::pow(std::clamp((double)y / hor, 0.0, 1.0), 1.4) * (NB - 1);
            for (int x = 0; x < cols; x++) {
                int b = std::min(NB - 1, (int)band + (bay(x, y) < band - (int)band ? 1 : 0));
                put(x, y, ct_mix(C[0], C[1], (double)b / (NB - 1)), 0);
            }
        }
        // цифровий місяць: скан-лінії, легка тінь, ореол з дизером
        int mx = rt_mx = (int)(cols * 0.63), my = rt_my = (int)(rows * 0.27), mr = rt_mr = std::max(8, (int)(rows * 0.17));
        for (int y = my - mr * 2; y <= my + mr * 2; y++)
            for (int x = mx - mr * 2; x <= mx + mr * 2; x++) {
                if (x < 0 || y < 0 || x >= cols || y >= rows) continue;
                double dx = x + 0.5 - mx, dy = y + 0.5 - my, d = std::sqrt(dx * dx + dy * dy);
                if (d < mr) {
                    RGB c = ((y - my + mr) % 3 == 2) ? C[3] : C[2];
                    if ((dx + dy) / mr > 0.55 && bay(x, y) < ((dx + dy) / mr - 0.55) * 1.5) c = C[3];   // тінь знизу праворуч
                    put(x, y, c, 1);
                } else if (d < mr * 1.7) {
                    double g = 1 - (d - mr) / (mr * 0.7);
                    if (bay(x, y) < g * 0.45) put(x, y, ct_mix(get(x, y), C[2], light ? 0.25 : 0.12), 0);
                }
            }
        // місто: дальній шар до обрію і ближній, що йде донизу (ми на даху — місто під нами)
        for (int x = (int)(cols * 0.22); x < cols;) {
            int w = ri(4, 10), top = hor - (int)(rows * (0.03 + 0.11 * rf()));
            for (int y = top; y < rows; y++)
                for (int xx = x; xx < std::min(cols, x + w); xx++) {
                    RGB c = C[6];
                    if (y == top) c = ct_mix(c, C[1], 0.35);
                    else if ((xx - x) % 2 == 1 && (y - top) % 3 == 1 && hashf(xx * 131 + y * 977) < 0.07) c = ct_mix(c, C[8], 0.5);
                    put(xx, y, c, 2);
                }
            x += w + ri(0, 2);
        }
        for (int x = (int)(cols * 0.26); x < cols;) {
            int w = ri(8, 18), top = hor - (int)(rows * 0.10) + ri(0, (int)(rows * 0.18));
            for (int y = top; y < rows; y++)
                for (int xx = x; xx < std::min(cols, x + w); xx++) {
                    RGB c = C[7];
                    int lx = xx - x, ly = y - top;
                    if (ly == 0) c = ct_mix(c, C[1], 0.3);
                    else if (lx % 3 == 1 && ly % 3 == 1 && lx < w - 1) {
                        double h = hashf(xx * 7919 + y * 104729);
                        if (h < 0.025) rt_wins.push_back({xx, y, (float)(h * 2513)});      // ці мигають
                        else if (h < 0.1) c = ct_mix(c, C[8], 0.75);
                    }
                    double fd = std::clamp((double)(y - hor) / (rows - hor), 0.0, 1.0);   // глибина: донизу темніше
                    if (bay(xx, y) < fd * 0.8) c = ct_mix(c, C[light ? 7 : 11], 0.5);
                    put(xx, y, c, 2);
                }
            x += w + ri(1, 4);
        }
        // дах, на краю якого сидить дівчина
        int roof = rt_roof = (int)(rows * 0.80);
        rt_gy = roof - 37 * S; rt_gx = (int)(cols * 0.15); int edge = rt_edge = rt_gx + 25 * S;
        for (int y = roof; y < rows; y++)
            for (int x = 0; x < edge; x++) {
                RGB c = C[9];
                if (y == roof) c = C[10];
                else if (y == roof + 1) c = ct_mix(C[9], C[10], 0.3);
                else if (x == edge - 1) c = ct_mix(C[9], C[10], 0.45);
                put(x, y, c, 3);
            }
        // кондиціонер на даху
        {
            int ax = (int)(cols * 0.025), aw = 9 * S, ah = 5 * S;
            for (int y = roof - ah; y < roof; y++)
                for (int x = ax; x < ax + aw; x++) put(x, y, y == roof - ah ? C[10] : ((x - ax) % (2 * S) == 0 ? ct_mix(C[9], C[10], 0.2) : C[9]), 3);
        }
        // антени з перекладинами і кабелі
        auto mast = [&](int x, int h) {
            for (int y = roof - h; y < roof; y++) put(x, y, C[11], 3);
            for (int k = 1; k <= 3; k++) {
                int y = roof - h + h * k / 5, hw = 3 - k / 2;
                for (int dx = -hw; dx <= hw; dx++) put(x + dx, y, C[11], 3);
            }
            rt_ants.push_back({x, roof - h - 1, (float)(rf() * 6.28)});
        };
        auto cable = [&](double x0, double y0, double x1, double y1, double sag) {
            int a = (int)std::floor(std::min(x0, x1)), b = (int)std::ceil(std::max(x0, x1));
            int py = -1;
            for (int x = a; x <= b; x++) {
                double u = (x - x0) / (x1 - x0);
                int y = (int)std::lround(y0 + (y1 - y0) * u + sag * 4 * u * (1 - u));
                int ys = py < 0 ? y : std::min(y, py + 1), ye = py < 0 ? y : std::max(y, py - 1);
                for (int yy = std::min(ys, ye); yy <= std::max(ys, ye); yy++)
                    if (yy >= 0 && yy < rows && x >= 0 && x < cols && rt_dep[(size_t)yy * cols + x] < 3) put(x, yy, C[11], 3);
                py = y;
            }
        };
        int m1 = (int)(cols * 0.05), h1 = (int)(rows * 0.42), m2 = (int)(cols * 0.105), h2 = (int)(rows * 0.30);
        mast(m1, h1); mast(m2, h2);
        cable(m1, roof - h1, -2, rows * 0.08, rows * 0.04);
        cable(m1, roof - h1, m2, roof - h2, rows * 0.05);
        cable(m2, roof - h2, cols * 0.5, -1, rows * 0.10);
        cable(m1, roof - h1 * 2 / 3, edge - 2, roof, rows * 0.05);
        // ноут ліворуч від дівчини: основа і відкритий екран
        rt_sw = 12 * S; rt_sh = 8 * S; rt_sx = rt_gx - 13 * S; rt_sy = roof - S - rt_sh;
        for (int y = roof - S; y < roof; y++) for (int x = rt_gx - 14 * S; x < rt_gx + S; x++) put(x, y, ct_mix(C[11], C[10], 0.35), 4);
        for (int y = rt_sy; y < rt_sy + rt_sh; y++) for (int x = rt_sx; x < rt_sx + rt_sw; x++) put(x, y, C[11], 4);
        // світло екрана на даху (дизер)
        int scx = rt_sx + rt_sw / 2, scy = rt_sy + rt_sh / 2, R = 14 * S;
        for (int y = scy - R; y <= scy + R; y++)
            for (int x = scx - R; x <= scx + R; x++) {
                if (x < 0 || y < 0 || x >= cols || y >= rows) continue;
                size_t p = (size_t)y * cols + x;
                if (rt_dep[p] != 3) continue;
                double d = std::hypot(x - scx, (y - scy) * 1.4) / R;
                if (d < 1 && bay(x, y) < (1 - d) * 0.8) put(x, y, ct_mix(get(x, y), C[15], light ? 0.15 : 0.22), 3);
            }
        // дівчина
        for (int r = 0; r < 44; r++)
            for (int c = 0; c < 30; c++) {
                char ch = SPR[r][c];
                if (ch == '.') continue;
                RGB col;
                switch (ch) {
                    case 'K': case 'b': col = ct_mix(C[11], C[12], 0.6); break;
                    case 'k': col = ct_mix(C[11], C[14], 0.45); break;
                    case 'h': col = C[12]; break;
                    case 'E': col = ct_mix(C[11], C[13], 0.22); break;
                    case 'L': col = C[14]; break;
                    case 'r': col = C[13]; break;
                    case 'S': col = C[12]; break;
                    case 'D': col = ct_mix(C[11], {0, 0, 0}, 0.5); break;
                    case 'g': col = ct_mix(C[12], C[13], 0.3); break;
                    case 'P': col = ct_mix(C[11], {0, 0, 0}, 0.2); break;
                    default: col = C[11];
                }
                for (int dy = 0; dy < S; dy++) for (int dx = 0; dx < S; dx++) put(rt_gx + c * S + dx, rt_gy + r * S + dy, col, 4);
            }
    }
    void roof_prepare(int cols, int rows, double hue, double s) {
        if (cols != rt_w || rows != rt_h || (int)light != rt_light || std::lround(hue) != rt_hue) roof_build(cols, rows, hue, s);
        rt_frame = rt_base;
        const RGB* C = rt_c;
        int S = rt_s, hor = rt_hor;
        auto bl = [&](int x, int y, RGB c, double a, int maxdep) {
            if (x < 0 || y < 0 || x >= cols || y >= rows || a <= 0) return;
            size_t p = (size_t)y * cols + x;
            if (rt_dep[p] > maxdep) return;
            rt_frame[p] = ct_pk(ct_mix(ct_un(rt_frame[p]), c, std::min(1.0, a)));
        };
        // зорі
        if (!light)
            for (int y = 0; y < hor * 3 / 4; y++)
                for (int x = 0; x < cols; x++) {
                    uint32_t hs = hash(x * 73856093u ^ y * 19349663u);
                    if ((hs & 1023) >= 5) continue;
                    double tw = 0.5 + 0.5 * std::sin(t * (0.6 + (hs >> 10) % 20 * 0.08) + (hs >> 16) % 628 * 0.01);
                    bl(x, y, C[2], (1 - y / (hor * 0.75)) * (0.25 + 0.75 * tw), 0);
                }
        // хмари: пігулки, що повільно пливуть; край, ближчий до місяця, підсвічений
        for (int k = 0; k < 3; k++) {
            static const double CY[3] = {-0.15, 0.5, -1.2};     // відносно місяця: через центр, по нижній третині, високо
            double cy = rt_my + rt_mr * CY[k], cw = cols * (0.22 + 0.08 * hashf(k * 5 + 1)), chh = (k == 2 ? 1.5 : 2.6 + 0.8 * k) * S;
            double span = cols + cw * 1.2;
            double cx = std::fmod(cols * (0.45 + 0.4 * k) + t * (0.3 + 0.15 * k) * S, span) - cw * 0.6;
            for (int y = (int)(cy - chh - 2); y <= (int)(cy + chh + 2); y++)
                for (int x = (int)(cx - cw * 0.55); x <= (int)(cx + cw * 0.55); x++) {
                    double ex = std::max(0.0, std::fabs(x - cx) - cw * 0.32) / (cw * 0.18);
                    double ey = (y - cy) / (chh + 0.6 * std::sin(x * 0.21 / S + k * 2));
                    if (ex * ex + ey * ey >= 1) continue;
                    double mp = std::clamp(1 - std::hypot(x - rt_mx, y - rt_my) / (rt_mr * 2.2), 0.0, 1.0);
                    RGB c = ey < -0.45 ? ct_mix(C[4], C[5], 0.3 + 0.7 * mp) : C[4];
                    bl(x, y, c, 1, 1);
                }
        }
        // глітч місяця: раз на ~6 с смуга рядків зсувається
        {
            long slot = (long)std::floor(t / 6);
            double ph = t - slot * 6 - 1 - 3 * hashf((uint32_t)slot * 13 + 1);
            if (ph > 0 && ph < 0.3) {
                int y0 = rt_my - rt_mr + (int)(hashf((uint32_t)slot * 7) * rt_mr * 1.6), hh = (2 + (int)(hashf((uint32_t)slot * 3) * 4)) * S;
                int off = ((int)(hashf((uint32_t)(long)std::floor(t * 20)) * 5) - 2) * S;
                std::vector<uint32_t> line(cols);
                for (int y = std::max(0, y0); y < std::min(rows, y0 + hh); y++) {
                    uint32_t* row = &rt_frame[(size_t)y * cols];
                    std::copy(row, row + cols, line.begin());
                    for (int x = std::max(0, rt_mx - rt_mr - 6); x < std::min(cols, rt_mx + rt_mr + 6); x++) {
                        if (rt_dep[(size_t)y * cols + x] > 1) continue;
                        int sx = std::clamp(x - off, 0, cols - 1);
                        if (rt_dep[(size_t)y * cols + sx] <= 1) row[x] = line[sx];
                    }
                }
            }
        }
        // вікна, що мигають
        for (auto& w : rt_wins)
            if (std::sin(t * 0.35 + w.ph) > 0.1) bl(w.x, w.y, C[8], 0.8, 2);
        // вогні антен
        for (auto& a : rt_ants)
            if (std::sin(t * 1.6 + a.ph) > 0.3) {
                bl(a.x, a.y, C[14], 1, 9);
                bl(a.x - 1, a.y, C[14], 0.3, 3); bl(a.x + 1, a.y, C[14], 0.3, 3); bl(a.x, a.y - 1, C[14], 0.3, 3);
            }
        // логи на екрані ноута
        {
            int ix0 = rt_sx + S, iy0 = rt_sy + S, iw = rt_sw - 2 * S, ih = rt_sh - 2 * S;
            long scroll = (long)std::floor(t * 2.5);
            RGB bg = ct_mix(C[11], C[15], 0.12);
            for (int y = 0; y < ih; y++) {
                long row = (y / S) + scroll;
                bool line = row % 2 == 0;
                uint32_t h = hash((uint32_t)(row / 2) * 2654435761u + 7);
                int len = 2 + (int)(h % std::max(1, iw / S - 2));
                bool last = y / S >= ih / S - 1;
                for (int x = 0; x < iw; x++) {
                    RGB c = bg;
                    if (line && x / S < len) c = (h >> 9) % 5 == 0 ? C[14] : C[15];
                    if (last && x / S == 1 && std::fmod(t, 1.0) < 0.5) c = C[15];      // курсор
                    bl(ix0 + x, iy0 + y, c, 1, 9);
                }
            }
        }
        // світлодіод навушників «дихає»
        {
            double pu = 0.5 + 0.5 * std::sin(t * 1.8);
            for (int dy = 0; dy < S; dy++) for (int dx = 0; dx < S; dx++)
                bl(rt_gx + 22 * S + dx, rt_gy + 9 * S + dy, ct_mix(C[14], {1, 1, 1}, 0.45 * pu), 1, 9);
        }
        // темні частинки левітують довкола
        {
            double cx = rt_gx + 14 * S, cy = rt_gy + 17 * S;
            for (int i = 0; i < 9; i++) {
                double ang = hashf(i * 17 + 3) * 6.283 + t * (0.08 + 0.05 * hashf(i)) * ((i & 1) ? 1 : -1);
                double R = (15 + 14 * hashf(i * 3 + 1)) * S;
                int px = (int)std::lround(cx + std::cos(ang) * R * 1.3);
                int py = (int)std::lround(cy + std::sin(ang) * R * 0.55 + std::sin(t * 0.9 + i * 1.7) * 2 * S);
                int sz = (i % 3 == 0 ? 2 : 1) * S;
                for (int dy = 0; dy < sz; dy++)
                    for (int dx = 0; dx < sz; dx++) {
                        bool rim = sz > S && (dx >= sz - S || dy < S);
                        bl(px + dx, py + dy, rim ? C[13] : ct_mix(C[11], C[13], sz > S ? 0.05 : 0.35), rim ? 0.55 : 1, 9);
                    }
            }
        }
    }
    uint32_t roof_px(int x, int y, double dim) const {
        uint32_t v = rt_frame[(size_t)y * rt_w + x];
        if (dim > 0.999) return v;
        RGB c = ct_un(v);
        return ct_pk({c.r * dim, c.g * dim, c.b * dim});
    }

