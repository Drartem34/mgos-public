    // ---- «Неонове місто» — кіберпанк-мегаполіс у піксель-арті (власний дизайн) ----
    // Палітра — різкий жовтий/ціан/червоний на брудно-бірюзовій темряві; смог, підсвічений містом знизу.
    // Статична основа (небо, смог, мегаблоки з поверховими смугами вікон, моноліт-вежа, естакада, ближні
    // громади, дроти, туман, віньєтка) — раз на розмір/тему в ct_base. Щокадру: прожектори в смогу, голограма-
    // емблема, вивіски з вигаданими гліфами, рекламні екрани (4 програми), летючі машини, потоки фар на
    // естакаді й вулиці, мокре дзеркало, косий дощ, зрідка — хроматичний глітч. Акцент — четвертий неон.
    enum { CD_SKY, CD_FAR, CD_MID, CD_HWY, CD_NEAR, CD_ROAD };
    std::vector<uint32_t> ct_base, ct_frame;
    std::vector<uint8_t> ct_dep, ct_vig;
    int ct_w = 0, ct_h = 0, ct_light = -1, ct_ground = 0, ct_refl = 0, ct_hwy = 0;
    // kind: 0 вертикальна вивіска, 1 бігуча, 2 неон-ребро, 3 неон-лінія даху, 4 рекламний екран
    struct CtSign { int x0, y0, w, h, col, depth, kind; uint32_t seed; };
    struct CtAnt { int x, y; float ph; };
    struct CtBeam { int x, y; float ph, sp, base; };
    std::vector<CtSign> ct_signs;
    std::vector<CtAnt> ct_ants;
    std::vector<CtBeam> ct_beams;
    int ct_holo[3] = {0, 0, 0};           // голограма-емблема: cx, cy, r
    static uint32_t ct_pk(RGB c) {
        return 0xFF000000u | (uint32_t)(std::clamp(c.r, 0.0, 1.0) * 255) << 16
             | (uint32_t)(std::clamp(c.g, 0.0, 1.0) * 255) << 8 | (uint32_t)(std::clamp(c.b, 0.0, 1.0) * 255);
    }
    static RGB ct_un(uint32_t v) { return {((v >> 16) & 255) / 255.0, ((v >> 8) & 255) / 255.0, (v & 255) / 255.0}; }
    static RGB ct_mix(RGB a, RGB b, double k) { return {a.r + (b.r - a.r) * k, a.g + (b.g - a.g) * k, a.b + (b.b - a.b) * k}; }
    static bool ct_glyph(uint32_t seed, int gi, int a, int b, int gs) {     // вигадані «ієрогліфи»: дзеркальні + риски
        uint32_t bits = hash(seed * 131 + gi * 17 + 3);
        int sx = std::min(b, gs - 1 - b);
        bool lit = (bits >> ((a * 3 + sx) % 31)) & 1;
        if (a == 0 || a == gs - 1) lit = lit || ((bits >> 30) & 1);
        return lit;
    }
    void ct_blend(int x, int y, RGB c, double a, int maxdep = 9) {
        if (x < 0 || y < 0 || x >= ct_w || y >= ct_refl || a <= 0) return;
        size_t p = (size_t)y * ct_w + x;
        if (ct_dep[p] > maxdep) return;
        ct_frame[p] = ct_pk(ct_mix(ct_un(ct_frame[p]), c, std::min(1.0, a)));
    }

    void city_build(int cols, int rows) {
        static const double BY[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
        auto bay = [&](int x, int y) { return (BY[y & 3][x & 3] + 0.5) / 16.0; };
        ct_w = cols; ct_h = rows; ct_light = light;
        size_t N = (size_t)cols * rows;
        ct_base.assign(N, 0xFF000000u); ct_dep.assign(N, 0); ct_vig.assign(N, 255);
        ct_signs.clear(); ct_ants.clear(); ct_beams.clear();
        int G = ct_ground = (int)(rows * 0.84); ct_refl = G + 3;
        int HW = ct_hwy = (int)(rows * 0.665);
        uint32_t sd = 0xC0FFEE77u;                     // фіксоване зерно — те саме місто при кожному запуску
        auto rf = [&]() { sd = hash(sd + 0x9E3779B9u); return (sd & 0xFFFFFF) / double(0x1000000); };
        auto ri = [&](int a, int b) { return a + (int)(rf() * (b - a + 1)); };
        auto put = [&](int x, int y, RGB c, int d) {
            if (x < 0 || y < 0 || x >= cols || y >= rows) return;
            size_t p = (size_t)y * cols + x; ct_base[p] = ct_pk(c); ct_dep[p] = d;
        };
        auto get = [&](int x, int y) { return ct_un(ct_base[(size_t)y * cols + x]); };
        auto dep = [&](int x, int y) { return (x < 0 || y < 0 || x >= cols || y >= rows) ? 99 : (int)ct_dep[(size_t)y * cols + x]; };

        RGB sT, sM, sH, sG, cDark, cLit, fog;
        if (light) { sT = {0.66, 0.66, 0.52}; sM = {0.88, 0.78, 0.45}; sH = {0.98, 0.64, 0.28}; sG = {1.0, 0.76, 0.42};
                     cDark = {0.80, 0.72, 0.50}; cLit = {0.97, 0.78, 0.48}; fog = {1.0, 0.80, 0.50}; }
        else       { sT = {0.012, 0.025, 0.045}; sM = {0.035, 0.13, 0.16}; sH = {0.50, 0.15, 0.11}; sG = {0.90, 0.36, 0.13};
                     cDark = {0.05, 0.10, 0.12}; cLit = {0.55, 0.20, 0.13}; fog = {0.55, 0.22, 0.14}; }
        // --- небо: бірюзова темрява → брудно-червоний смог → розпечене світло міста над обрієм ---
        for (int y = 0; y < ct_refl; y++) {
            const int NB = 14;
            double band = std::clamp((double)y / G, 0.0, 1.0) * (NB - 1);
            for (int x = 0; x < cols; x++) {
                int b = std::min(NB - 1, (int)band + (bay(x, y) < band - (int)band ? 1 : 0));
                double q = (double)b / (NB - 1);
                RGB c = q < 0.25 ? ct_mix(sT, sM, q / 0.25) : q < 0.5 ? ct_mix(sM, sH, (q - 0.25) / 0.25) : ct_mix(sH, sG, std::min(1.0, (q - 0.5) / 0.3));
                put(x, y, c, CD_SKY);
            }
        }
        // --- смог: дві хмарні смуги, підсвічені знизу ---
        for (int y = 0; y < (int)(rows * 0.5); y++)
            for (int x = 0; x < cols; x++) {
                double n = std::sin(x * 0.043 + y * 0.19) * 0.45 + std::sin(x * 0.107 - y * 0.13 + 1.7) * 0.3
                         + std::sin(x * 0.021 + 2.1) * 0.4 + (hashf(x * 7 + y * 131) - 0.5) * 0.25;
                double band = std::exp(-std::pow((y - rows * 0.10) / (rows * 0.055), 2))
                            + 0.9 * std::exp(-std::pow((y - rows * 0.29) / (rows * 0.065), 2));
                double dens = band * (n * 0.5 + 0.55);
                if (dens > 0.58 + 0.35 * bay(x, y)) {
                    double lk = std::clamp((double)y / (rows * 0.45), 0.0, 1.0);
                    RGB c = ct_mix(cDark, cLit, 0.2 + 0.7 * lk);
                    if (dens < 0.7) c = ct_mix(get(x, y), c, 0.55);                  // рвані краї
                    put(x, y, c, CD_SKY);
                }
            }
        // --- палітра будівель ---
        RGB bFar, bMid, bMega, bNear, bHwy;
        static const RGB WIN[4] = {{1.0, 0.70, 0.32}, {0.70, 0.92, 1.0}, {0.30, 0.90, 1.0}, {1.0, 0.85, 0.45}};
        if (light) { bFar = ct_mix(sH, {0.60, 0.58, 0.55}, 0.5); bMid = {0.40, 0.39, 0.40}; bMega = {0.22, 0.23, 0.27};
                     bNear = {0.15, 0.14, 0.16}; bHwy = {0.47, 0.45, 0.43}; }
        else       { bFar = ct_mix(sH, {0.05, 0.12, 0.14}, 0.72); bMid = {0.04, 0.055, 0.07}; bMega = {0.022, 0.026, 0.04};
                     bNear = {0.012, 0.012, 0.018}; bHwy = {0.075, 0.072, 0.085}; }
        // дальні мегаблоки: щільна стіна у серпанку, поверхові смуги тьмяних вікон
        auto far_block = [&](int x0, int x1, int top) {
            for (int y = std::max(0, top); y < G; y++)
                for (int x = std::max(0, x0); x <= std::min(cols - 1, x1); x++) {
                    RGB c = bFar; int ly = y - top;
                    if (ly == 0) c = ct_mix(c, sG, light ? 0.15 : 0.25);
                    else if (ly % 3 == 1 && x > x0 && x < x1 && hashf((x / 3) * 7919 + y * 104729 + x0) < (light ? 0.12 : 0.3))
                        c = ct_mix(c, light ? RGB{0.9, 0.88, 0.8} : WIN[hash(x / 3 + y) % 4], light ? 0.3 : 0.38);
                    put(x, y, c, CD_FAR);
                }
        };
        for (int x = -4; x < cols;) {
            int w = ri(6, 16), top = (int)(rows * (0.20 + 0.26 * rf()));
            far_block(x, x + w - 1, top);
            if (rf() < 0.4) far_block(x + w / 4, x + w - 1 - w / 4, top - ri(4, 10));
            x += w + ri(-3, 1);
        }
        // середні бруталістські блоки: карнизи кожні 4 ряди, між ними — смуги вікон, скошені кути даху
        auto block = [&](int x0, int x1, int top, bool chamfer) {
            int w = x1 - x0 + 1, ch = chamfer ? std::min(4, w / 4) : 0;
            for (int y = std::max(0, top); y < G; y++) {
                int cut = y - top < ch ? ch - (y - top) : 0;
                for (int x = std::max(0, x0 + cut); x <= std::min(cols - 1, x1 - cut); x++) {
                    RGB c = bMid; int lx = x - x0, ly = y - top;
                    if (ly == 0 || x == x0 + cut || x == x1 - cut) c = ct_mix(c, sG, light ? 0.12 : 0.18);   // підсвічений край
                    else if (ly % 4 == 0) c = ct_mix(c, light ? RGB{0.7, 0.68, 0.62} : RGB{0.10, 0.13, 0.15}, 0.5);  // карниз
                    else if (ly % 4 == 2 && lx >= 1 && x < x1 - cut && lx % 2 == 1) {
                        uint32_t seg = hash((uint32_t)(x0 + 1000) * 131 + (lx / 5) * 977 + (ly / 4) * 31);
                        if (!light && (seg & 255) < 90) c = ct_mix(WIN[(seg >> 8) % 4], c, 0.2 + 0.3 * hashf(x * 13 + y));
                        else if (light && (seg & 255) < 110) c = ct_mix(c, {0.70, 0.80, 0.85}, 0.35);
                        else c = ct_mix(c, light ? sT : RGB{0.10, 0.16, 0.2}, 0.3);
                    }
                    put(x, y, c, CD_MID);
                }
            }
        };
        auto mast = [&](int x, int y0, int h, int d, RGB col) {
            for (int y = y0 - h; y < y0; y++) put(x, y, col, d);
            ct_ants.push_back({x, y0 - h - 1, (float)(rf() * 6.28)});
        };
        for (int x = -6; x < cols;) {
            int w = ri(14, 32), top = (int)(rows * (0.26 + 0.28 * rf()));
            block(x, x + w - 1, top, rf() < 0.45);
            double r = rf();
            if (r < 0.35) mast(x + w / 2 + ri(-3, 3), top, ri(3, 9), CD_MID, ct_mix(bMid, sG, 0.2));
            else if (r < 0.5) ct_signs.push_back({rf() < 0.5 ? x : x + w - 1, top + 3, 1, G - top - 3, ri(0, 2), CD_MID, 2, hash(x + 77)});
            if (rf() < 0.25) ct_beams.push_back({x + w / 2, top - 1, (float)(rf() * 6.28), (float)(0.25 + 0.3 * rf()), (float)(rf() - 0.5) * 0.6f});
            x += w + ri(0, 7);
        }
        // моноліт-вежа корпорації: звужується уступами, вертикальні щілини світла, світлові пояси, шпиль
        {
            int cx = (int)(cols * 0.43), hw0 = std::max(16, cols / 11), top = (int)(rows * 0.035);
            for (int y = top; y < G; y++) {
                double f = (double)(y - top) / (G - top);
                int hw = (int)(hw0 * (0.42 + 0.58 * std::floor(f * 7) / 7.0));                 // 7 уступів
                for (int x = cx - hw; x <= cx + hw; x++) {
                    RGB c = bMega;
                    int lx = x - cx;
                    if (std::abs(lx) == hw) c = ct_mix(c, sG, light ? 0.15 : 0.22);
                    else if (lx % 4 == 0) c = ct_mix(c, light ? RGB{0.55, 0.6, 0.65} : RGB{0.0, 0.75, 0.9}, light ? 0.2 : 0.12 + 0.08 * hashf(y / 3 + x));
                    if ((y - top) % (rows / 9) == rows / 18) c = ct_mix(c, light ? RGB{0.9, 0.85, 0.6} : RGB{1.0, 0.82, 0.2}, 0.55);
                    if (y - top >= 3 && y - top <= 4) c = light ? RGB{0.5, 0.75, 0.8} : RGB{0.0, 0.85, 1.0};   // світний вінець
                    put(x, y, c, CD_MID);
                }
            }
            for (int y = 0; y < top; y++) put(cx, y, ct_mix(bMega, sG, 0.3), CD_MID);
            ct_ants.push_back({cx, 0, 1.0f});
            ct_holo[0] = cx; ct_holo[1] = top + (int)(rows * 0.13); ct_holo[2] = std::max(6, (int)(rows * 0.065));
            ct_beams.push_back({cx - hw0 / 2, top + 2, 0.0f, 0.22f, -0.35f});
            ct_beams.push_back({cx + hw0 / 2, top + 2, 2.0f, 0.18f, 0.35f});
        }
        // ще дві високі вежі по боках — щоб центр не був самотнім
        block((int)(cols * 0.62), (int)(cols * 0.62) + std::max(18, cols / 14), (int)(rows * 0.14), true);
        mast((int)(cols * 0.62) + 6, (int)(rows * 0.14), 7, CD_MID, ct_mix(bMid, sG, 0.2));
        block((int)(cols * 0.24), (int)(cols * 0.24) + std::max(16, cols / 18), (int)(rows * 0.2), false);
        // естакада: перила з ліхтарями, полотно, підсвічений низ, опори
        for (int x = 0; x < cols; x++) {
            put(x, HW - 1, (x % 3 == 0) ? ct_mix(bHwy, sG, 0.35) : bHwy, CD_HWY);
            for (int y = HW; y < HW + 3; y++) put(x, y, y == HW ? ct_mix(bHwy, {0.2, 0.2, 0.22}, 0.5) : bHwy, CD_HWY);
            put(x, HW + 3, ct_mix(bHwy, light ? RGB{0.6, 0.5, 0.4} : RGB{0.55, 0.25, 0.1}, 0.45), CD_HWY);
        }
        for (int x = 8; x < cols; x += 30)
            for (int y = HW + 4; y < G; y++) for (int dx = 0; dx < 3; dx++)
                put(x + dx, y, ct_mix(bHwy, light ? RGB{0.3, 0.3, 0.3} : RGB{0.02, 0.02, 0.03}, dx == 0 ? 0.2 : 0.5), CD_HWY);
        RGB lamp = {1.0, 0.80, 0.40};
        for (int x = 4; x < cols; x += 15) {
            put(x, HW - 2, light ? RGB{0.35, 0.35, 0.36} : RGB{0.12, 0.12, 0.14}, CD_HWY);
            put(x, HW - 3, lamp, CD_HWY);
            if (!light) for (int dy = -2; dy <= 3; dy++) for (int dx = -3; dx <= 3; dx++) {
                int xx = x + dx, yy = HW - 3 + dy;
                if ((dx || dy) && dep(xx, yy) <= CD_HWY && bay(xx, yy) < 0.45 - std::hypot(dx, dy) * 0.1)
                    put(xx, yy, ct_mix(get(xx, yy), lamp, 0.3), dep(xx, yy));
            }
        }
        // ближні громади по краях
        auto near_block = [&](int x0, int x1, int top) {
            for (int y = std::max(0, top); y < G; y++)
                for (int x = std::max(0, x0); x <= std::min(cols - 1, x1); x++) {
                    RGB c = bNear; int lx = x - x0, ly = y - top;
                    if (ly == 0) c = ct_mix(c, sG, 0.2);
                    else if (lx >= 2 && x < x1 - 1 && lx % 6 < 3 && ly >= 3 && ly % 5 == 0) {
                        uint32_t room = hash((uint32_t)(x0 + 1000) * 31 + lx / 6 * 7 + ly * 131);
                        c = (!light && (room & 255) < 55) ? ct_mix(WIN[(room >> 8) % 4], c, 0.45) : ct_mix(c, light ? sT : RGB{0.06, 0.08, 0.1}, 0.4);
                    } else if (ly % 11 == 7 && lx % 9 == 3) c = ct_mix(c, {0.25, 0.25, 0.28}, 0.5);   // кондиціонери
                    put(x, y, c, CD_NEAR);
                }
        };
        int lA = (int)(cols * 0.15), rA = (int)(cols * 0.83), rB0 = (int)(cols * 0.72);
        int tA = (int)(rows * 0.30), tB = (int)(rows * 0.50), tC = (int)(rows * 0.22), tD = (int)(rows * 0.54);
        near_block(-3, lA, tA);
        near_block(lA - 6, (int)(cols * 0.22), tB);
        near_block(rA, cols + 3, tC);
        near_block(rB0, rA + 2, tD);
        mast(lA - 5, tA, 6, CD_NEAR, ct_mix(bNear, sG, 0.2)); mast(rA + 8, tC, 10, CD_NEAR, ct_mix(bNear, sG, 0.2));
        int vs = std::max(5, cols / 60);
        // вивіски на ближніх: тісно, як у справжньому кварталі
        ct_signs.push_back({lA + 1, tA + 4, vs, (int)(rows * 0.19), 0, CD_NEAR, 0, 0x1234});
        ct_signs.push_back({lA + vs + 3, tA + 9, vs - 1, (int)(rows * 0.12), 2, CD_NEAR, 0, 0x2235});
        ct_signs.push_back({4, tA + 6, lA - 9, (int)(rows * 0.09), 0, CD_NEAR, 4, 0x10});
        ct_signs.push_back({lA + 2, tB + 4, (int)(cols * 0.22) - lA - 4, vs, 1, CD_NEAR, 1, 0x2468});
        ct_signs.push_back({4, tA + 6 + (int)(rows * 0.09) + 5, vs, (int)(rows * 0.15), 3, CD_NEAR, 0, 0x7777});
        ct_signs.push_back({rA - vs - 1, tC + 4, vs, tD - tC - 7, 0, CD_NEAR, 0, 0x5679});
        ct_signs.push_back({rA - 2 * vs - 3, tC + 10, vs - 1, (int)(rows * 0.14), 2, CD_NEAR, 0, 0x5681});
        ct_signs.push_back({rA + 4, tC + 16, cols - rA - 8, (int)(rows * 0.10), 0, CD_NEAR, 4, 0x13});
        ct_signs.push_back({rB0 + 2, tD + 4, rA - rB0 - vs - 6, (int)(rows * 0.08), 0, CD_NEAR, 4, 0x12});
        ct_signs.push_back({rB0 + 2, tD + (int)(rows * 0.08) + 7, rA - rB0 - 6, vs, 3, CD_NEAR, 1, 0x1357});
        ct_signs.push_back({rA + 4, tC + 16 + (int)(rows * 0.10) + 5, vs, (int)(rows * 0.16), 1, CD_NEAR, 0, 0x4444});
        // рекламні екрани й вивіски на середніх фасадах — лише там, де вони цілком на стіні
        auto fits = [&](int x0, int y0, int w, int h, int d) {
            for (auto& s : ct_signs)
                if (s.kind != 2 && s.kind != 3 && x0 + w + 2 > s.x0 && x0 - 2 < s.x0 + s.w && y0 + h + 2 > s.y0 && y0 - 2 < s.y0 + s.h) return false;
            for (int yy = y0 - 2; yy <= y0 + h + 1; yy++)
                for (int xx = x0 - 2; xx <= x0 + w + 1; xx++) if (dep(xx, yy) != d) return false;
            return true;
        };
        for (int tries = 0, n = 0; tries < 500 && n < 3; tries++) {
            int w = ri(12, 22), h = ri(7, 12), x0 = ri(2, cols - w - 3), y0 = ri((int)(rows * 0.18), HW - h - 4);
            if (fits(x0, y0, w, h, CD_MID)) { ct_signs.push_back({x0, y0, w, h, ri(0, 3), CD_MID, 4, hash(tries * 7 + 1)}); n++; }
        }
        for (int tries = 0, n = 0; tries < 600 && n < 7; tries++) {
            bool hz = rf() < 0.3;
            int w = hz ? ri(10, 18) : ri(3, 5), h = hz ? ri(4, 5) : ri(8, 18), x0 = ri(2, cols - w - 3), y0 = ri((int)(rows * 0.18), HW - h - 4);
            double r = rf(); int col = r < 0.42 ? 0 : r < 0.66 ? 1 : r < 0.86 ? 2 : 3;     // жовтий — головний
            if (fits(x0, y0, w, h, CD_MID)) { ct_signs.push_back({x0, y0, w, h, col, CD_MID, hz ? 1 : 0, hash(tries * 91 + 5)}); n++; }
        }
        // дроти, що провисають через передній план, з ліхтариками
        for (int k = 0; k < 2; k++) {
            double ax = cols * 0.15, ay = rows * 0.31 + k * 3, bx = cols * 0.83, by = rows * 0.23 + k * 4, sag = rows * (0.07 + 0.035 * k);
            for (int x = (int)ax; x <= (int)bx; x++) {
                double u = (x - ax) / (bx - ax);
                int y = (int)std::lround(ay + (by - ay) * u + sag * 4 * u * (1 - u));
                if (dep(x, y) < CD_NEAR) put(x, y, light ? RGB{0.12, 0.11, 0.12} : RGB{0.01, 0.01, 0.015}, CD_NEAR);
                if (k == 1 && x % 23 == 11) { put(x, y + 1, light ? RGB{0.2, 0.2, 0.2} : RGB{0.02, 0.02, 0.02}, CD_NEAR);
                                              ct_signs.push_back({x, y + 2, 1, 1, (x / 23) % 3, CD_NEAR, 3, (uint32_t)x}); }
            }
        }
        // туман біля підніжжя (і під естакадою)
        int f0 = G - (int)(rows * 0.2);
        for (int y = std::max(0, f0); y < G; y++) {
            double f = (double)(y - f0) / (G - f0);
            for (int x = 0; x < cols; x++) {
                int d = dep(x, y);
                if (d >= CD_FAR && d <= CD_HWY && bay(x, y) < f) put(x, y, ct_mix(get(x, y), fog, d == CD_FAR ? 0.3 : 0.12), d);
            }
        }
        // вулиця
        for (int y = G; y < ct_refl; y++)
            for (int x = 0; x < cols; x++)
                put(x, y, y == G ? (light ? RGB{0.3, 0.3, 0.33} : RGB{0.10, 0.09, 0.11}) : (light ? RGB{0.22, 0.22, 0.25} : RGB{0.03, 0.03, 0.04}), CD_ROAD);
        // віньєтка (множник яскравості, з дизером)
        for (int y = 0; y < rows; y++)
            for (int x = 0; x < cols; x++) {
                double vx = (double)x / cols - 0.5, vy = (double)y / rows - 0.45;
                double v = std::clamp((vx * vx * 1.2 + vy * vy * 1.4 - 0.16) * 2.0, 0.0, 1.0);
                ct_vig[(size_t)y * cols + x] = (uint8_t)(255 * (1 - (bay(x, y) < v ? 0.22 : 0.0) * (light ? 0.4 : 1)));
            }
    }

    void city_prepare(int cols, int rows, double hue, double /*dim*/) {
        static const double BY[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
        if (cols != ct_w || rows != ct_h || (int)light != ct_light) city_build(cols, rows);
        ct_frame = ct_base;
        int G = ct_ground, R0 = ct_refl, HW = ct_hwy;
        double gk = light ? 0.45 : 1.0;                 // вдень неон світить слабше
        const RGB WHITE = {1, 1, 1}, DARK = {0.03, 0.025, 0.04};
        RGB neon[4] = {{1.0, 0.92, 0.04}, {0.0, 0.90, 1.0}, {1.0, 0.04, 0.24}, hsl_rgb(hue, 0.95, 0.58)};
        // прожектори, що гойдаються в смогу (лише над небом і дальніми блоками)
        for (auto& b : ct_beams) {
            double a = b.base + 0.45 * std::sin(t * b.sp + b.ph);
            double dx = std::sin(a), dy = -std::cos(a), len = rows * 1.1;
            RGB bc = light ? RGB{1, 1, 0.92} : RGB{0.75, 0.95, 1.0};
            for (int y = 0; y < b.y; y++)
                for (int x = 0; x < cols; x++) {
                    double vx = x + 0.5 - b.x, vy = y + 0.5 - b.y;
                    double along = vx * dx + vy * dy;
                    if (along <= 0) continue;
                    double perp = std::fabs(vx * dy - vy * dx), wdt = 0.6 + along * 0.05;
                    if (perp >= wdt) continue;
                    double k = (1 - perp / wdt) * (1 - along / len);
                    if (k > 0) ct_blend(x, y, bc, k * (light ? 0.12 : 0.2), CD_FAR);
                }
        }
        // далекі потоки машин між вежами
        for (int ln = 0; ln < 2; ln++) {
            int y = (int)(rows * (0.40 + 0.08 * ln));
            double sp = ln ? -7.0 : 6.0;
            for (int x = 0; x < cols; x++) {
                double u = x - t * sp; long c = (long)std::floor(u / 5);
                if (u - c * 5 < 1 && (hash((uint32_t)c * 31 + ln) & 3) == 0) ct_blend(x, y, ln ? RGB{1, 0.2, 0.25} : RGB{1, 0.95, 0.8}, 0.85, CD_FAR);
            }
        }
        // антени
        for (auto& a : ct_ants)
            if (std::sin(t * 2.2 + a.ph) > 0.4) {
                RGB r = {1, 0.1, 0.15};
                ct_blend(a.x, a.y, r, 1);
                ct_blend(a.x - 1, a.y, r, 0.3 * gk); ct_blend(a.x + 1, a.y, r, 0.3 * gk); ct_blend(a.x, a.y - 1, r, 0.3 * gk);
            }
        // голограма-емблема: обертове кільце + вигаданий знак, напівпрозора, з мерехтінням рядків
        {
            int cx = ct_holo[0], cy = ct_holo[1], R = ct_holo[2];
            double ca = std::cos(t * 0.7), rx = R * std::max(0.08, std::fabs(ca));
            RGB hc = (long)std::floor(t / 8) & 1 ? neon[1] : neon[0];
            for (int y = cy - R - 1; y <= cy + R + 1; y++) {
                if (hashf((uint32_t)y * 7 + (uint32_t)(long)std::floor(t * 10)) < 0.08) continue;   // «зламані» рядки
                for (int x = cx - R - 1; x <= cx + R + 1; x++) {
                    double ex = (x + 0.5 - cx) / rx, ey = (y + 0.5 - cy) / R, d = std::sqrt(ex * ex + ey * ey);
                    double ring = std::fabs(d - 1) * R;
                    double a = 0;
                    if (ring < 0.9) a = 0.75;
                    else if (ring < 1.8) a = 0.2;
                    // знак: шестикутник із косою рискою, сплющується разом з кільцем
                    double ix = (x + 0.5 - cx) / std::max(0.5, std::fabs(ca)), iy = y + 0.5 - cy, r2 = R * 0.55;
                    double hex = std::max(std::fabs(iy) * 1.15 + std::fabs(ix) * 0.6, std::fabs(ix) * 1.15);
                    if (std::fabs(hex - r2) < 0.8 || (std::fabs(ix + iy * 0.8) < 0.7 && hex < r2)) a = std::max(a, 0.8);
                    else if (hex < r2) a = std::max(a, 0.12);
                    if (a > 0) ct_blend(x, y, ct_mix(hc, WHITE, a > 0.7 ? 0.25 : 0), a * (light ? 0.75 : 1), CD_MID);
                }
            }
        }
        // вивіски та екрани
        for (auto& s : ct_signs) {
            double on = 1;
            if ((s.seed & 3) == 0) {                     // кожна четверта — несправна, мерехтить
                double h = hashf((uint32_t)(long)std::floor(t * 9) * 7 + s.seed);
                on = h < 0.1 ? 0.15 : h < 0.18 ? 0.6 : 1;
            }
            RGB c = neon[s.col], cc = ct_mix(ct_mix(c, DARK, 0.75), c, on);
            double ga = on * gk;
            if (s.kind == 2 || s.kind == 3) {            // неонові ребра, лінії, ліхтарики на дротах
                for (int y = s.y0; y < s.y0 + s.h; y++)
                    for (int x = s.x0; x < s.x0 + s.w; x++) {
                        if (x < 0 || x >= cols || y < 0 || y >= G) continue;
                        if (s.kind == 2 && ct_dep[(size_t)y * cols + x] != s.depth) continue;
                        ct_blend(x, y, cc, 0.95, s.depth);
                        ct_blend(x - 1, y, c, 0.22 * ga, s.depth); ct_blend(x + 1, y, c, 0.22 * ga, s.depth);
                        if (s.kind == 3) { ct_blend(x, y - 1, c, 0.22 * ga, s.depth); ct_blend(x, y + 1, c, 0.22 * ga, s.depth); }
                    }
                continue;
            }
            RGB halo = c;
            if (s.kind == 4) {
                int prog = s.seed % 4;
                halo = prog == 0 ? neon[0] : prog == 1 ? neon[2] : prog == 2 ? neon[1] : neon[3];
                if (hashf((uint32_t)(long)std::floor(t * 12) * 3 + s.seed) < 0.025) on = 0.1;   // екран «смикається»
                ga = on * gk;
            }
            for (int y = s.y0 - 2; y < s.y0 + s.h + 2; y++)       // ореол
                for (int x = s.x0 - 2; x < s.x0 + s.w + 2; x++) {
                    int o = std::max(std::max(s.x0 - x, x - (s.x0 + s.w - 1)), std::max(s.y0 - y, y - (s.y0 + s.h - 1)));
                    if (o > 0) ct_blend(x, y, halo, (o == 1 ? 0.28 : 0.08) * ga, s.depth);
                }
            if (s.kind == 4) {                           // рекламний екран
                int prog = s.seed % 4, iw = s.w - 2, ih = s.h - 2;
                long ph = (long)std::floor(t / 2.5);
                for (int y = 0; y < s.h; y++)
                    for (int x = 0; x < s.w; x++) {
                        int X = s.x0 + x, Y = s.y0 + y;
                        if (x == 0 || y == 0 || x == s.w - 1 || y == s.h - 1) { ct_blend(X, Y, light ? RGB{0.2, 0.2, 0.22} : RGB{0.1, 0.1, 0.12}, 1, 9); continue; }
                        int ix = x - 1, iy = y - 1;
                        RGB p;
                        if (prog == 0) {                 // жовто-чорні смуги «hazard» + чорна плашка з бігучими гліфами
                            bool band = iy >= ih / 3 && iy < ih - ih / 3;
                            if (!band) p = ((ix + iy + (long)std::floor(t * 6)) / 2) % 2 ? neon[0] : DARK;
                            else {
                                int gs = std::max(2, ih - 2 * (ih / 3) - 1), a = ix + (int)std::floor(t * 5), b = iy - ih / 3;
                                p = (a % (gs + 1) < gs && b < gs && ct_glyph(s.seed, a / (gs + 1), a % (gs + 1), b, gs)) ? neon[0] : DARK;
                            }
                        } else if (prog == 1) {          // червоний пульс із великим гліфом
                            double pu = 0.55 + 0.45 * std::fabs(std::sin(t * 2.6));
                            int gs = std::min(iw, ih), gx = ix - (iw - gs) / 2;
                            bool lit = gx >= 0 && gx < gs && ct_glyph(s.seed + ph, 0, iy * 5 / std::max(1, ih), gx * 5 / std::max(1, gs), 5);
                            p = lit ? WHITE : ct_mix(DARK, neon[2], pu * (iy % 2 ? 0.8 : 1));
                        } else if (prog == 2) {          // «еквалайзер» ціан → акцент
                            double lv = 0.5 + 0.4 * std::sin(t * 4 + ix * 0.8 + s.seed) * std::sin(t * 1.3 + ix * 0.3);
                            bool lit = iy >= ih * (1 - lv);
                            p = lit ? ct_mix(neon[1], neon[3], (double)iy / std::max(1, ih)) : RGB{0.02, 0.05, 0.08};
                        } else {                         // текст, що прокручується вгору на акценті
                            int row = iy + (int)std::floor(t * 4);
                            bool lit = row % 3 != 2 && (hash((uint32_t)(row / 3) * 131 + ix / 2 + s.seed) & 3) != 0 && ix > 0 && ix < iw - 1;
                            p = lit ? ct_mix(neon[3], WHITE, 0.6) : ct_mix(DARK, neon[3], 0.35);
                        }
                        ct_blend(X, Y, ct_mix(DARK, p, on), 1, 9);
                    }
                continue;
            }
            int iw = s.w - 2, ih = s.h - 2;
            int gs = s.kind == 0 ? iw : ih;
            int ng = std::max(1, (s.kind == 0 ? ih : iw) / (gs + 1));
            double seq = std::fmod(t * 1.6 + (s.seed % 13), ng + 3.0);
            long scroll = s.kind == 1 ? (long)std::floor(t * 7) : 0;
            for (int y = 0; y < s.h; y++)
                for (int x = 0; x < s.w; x++) {
                    int X = s.x0 + x, Y = s.y0 + y;
                    if (x == 0 || y == 0 || x == s.w - 1 || y == s.h - 1) { ct_blend(X, Y, cc, 1, 9); continue; }
                    int a = s.kind == 0 ? y - 1 : x - 1 + (int)scroll, b = s.kind == 0 ? x - 1 : y - 1;
                    int gi = a / (gs + 1), ga2 = a % (gs + 1);
                    bool lit = ga2 < gs && gs >= 2 && ct_glyph(s.seed, gi, ga2, b, gs);
                    if (s.kind == 0 && (s.seed & 4) && gi > seq) lit = false;
                    ct_blend(X, Y, lit ? ct_mix(cc, WHITE, 0.3 * on) : ct_mix(DARK, c, 0.12 * on), 1, 9);
                }
        }
        // летючі машини: нижчі лінії — ближчі й більші; частина за вежами, дві — перед середніми блоками
        RGB carb = light ? RGB{0.22, 0.22, 0.26} : RGB{0.09, 0.085, 0.11};
        for (int ln = 0; ln < 8; ln++) {
            double ly = rows * (0.12 + 0.065 * ln);
            int dir = (ln & 1) ? -1 : 1, len = ln >= 5 ? 7 : ln >= 3 ? 5 : 4;
            int md = ln % 3 == 0 ? CD_FAR : ln >= 6 ? CD_HWY : CD_MID;
            double sp = (ln >= 5 ? 11 : 5) + 4 * hashf(ln * 11 + 2), span = cols + 40;
            for (int k = 0; k < 2; k++) {
                double p = std::fmod(t * sp + hashf(ln * 37 + k * 101) * span, span) - 20;
                int x0 = dir > 0 ? (int)p : cols - 1 - (int)p;
                int y0 = (int)(ly + 1.5 * std::sin(t * 0.8 + ln + k * 2));
                for (int i = 0; i < len; i++) {
                    int x = x0 - dir * i;
                    if (i >= 1 && i <= len - 2) ct_blend(x, y0, i == 1 ? RGB{0.35, 0.6, 0.75} : carb, 1, md);
                    ct_blend(x, y0 + 1, carb, 1, md);
                    if (i >= 1 && i <= len - 2) ct_blend(x, y0 + 2, neon[(ln + k) % 4], 0.35 * gk, md);
                }
                ct_blend(x0, y0 + 1, {1, 0.97, 0.8}, 1, md);
                for (int b = 1; b <= 4; b++) ct_blend(x0 + dir * b, y0 + 1, {1, 0.95, 0.7}, (0.6 - b * 0.13) * gk, md);
                int tx = x0 - dir * (len - 1);
                ct_blend(tx, y0 + 1, {1, 0.05, 0.12}, 1, md);
                ct_blend(tx - dir, y0 + 1, {1, 0.05, 0.12}, 0.3 * gk, md);
            }
        }
        // потоки фар: на естакаді й на вулиці
        auto stream = [&](int y, double sp, int per, RGB col, uint32_t salt, int d) {
            for (int x = 0; x < cols; x++) {
                double u = x - t * sp; long c = (long)std::floor(u / per);
                if (u - c * per < 2 && (hash((uint32_t)c * 7 + salt) & 3)) {
                    size_t p = (size_t)y * cols + x;
                    if (ct_dep[p] == d) ct_blend(x, y, col, 0.95, d);
                }
            }
        };
        stream(HW + 1, 24, 8, {1, 0.08, 0.15}, 1, CD_HWY);
        stream(HW + 2, -29, 10, {1, 0.95, 0.75}, 5, CD_HWY);
        stream(G + 1, 18, 11, {1, 0.08, 0.15}, 9, CD_ROAD);
        stream(G + 2, -22, 13, {1, 0.95, 0.75}, 13, CD_ROAD);
        // мокра вулиця: дзеркало з хвилястим зсувом, смуги калюж і сплески дощу
        RGB wet = light ? RGB{0.30, 0.30, 0.33} : RGB{0.015, 0.015, 0.025};
        uint32_t rs = (uint32_t)(long)std::floor(t * 6);
        for (int y = R0; y < rows; y++) {
            double dd = (double)(y - R0) / std::max(1, rows - R0);
            int sy = std::max(0, R0 - 1 - (int)((y - R0) * 1.3));
            for (int x = 0; x < cols; x++) {
                int wob = (int)std::lround(std::sin(y * 1.3 + t * 2.6 + x * 0.05) * (0.5 + 1.8 * dd));
                int sx = std::clamp(x + wob, 0, cols - 1);
                RGB c = ct_mix(wet, ct_un(ct_frame[(size_t)sy * cols + sx]), light ? 0.55 : 0.6 - 0.25 * dd);
                if ((y + x / 7) % 4 == 0) c = ct_mix(c, wet, 0.3);
                uint32_t hs = hash(x * 73856093u ^ y * 19349663u ^ rs * 83492791u);
                if ((hs & 1023) < 3) c = ct_mix(c, {0.7, 0.8, 1.0}, 0.6);
                ct_frame[(size_t)y * cols + x] = ct_pk(c);
            }
        }
        // косий дощ
        RGB rc = light ? RGB{0.55, 0.6, 0.65} : RGB{0.5, 0.62, 0.75};
        double ra = light ? 0.28 : 0.34;
        for (int y = 0; y < R0; y++)
            for (int x = 0; x < cols; x++) {
                uint32_t lane = x + y / 3, h = hash(lane * 2654435761u + 77);
                if (h % 5) continue;
                double sp = 45 + h % 30, len = 3 + (h >> 8) % 4, span = rows + len + (h >> 12) % 40;
                double d = std::fmod(t * sp + hashf(lane * 31 + 9) * span, span) - y;
                if (d >= 0 && d < len) ct_blend(x, y, rc, ra * (1 - d / len));
            }
        // глітч: раз на ~7 с на чверть секунди смуга рядків зсувається з розщепленням каналів
        {
            long slot = (long)std::floor(t / 7);
            double ph = t - slot * 7 - 2 - 3 * hashf((uint32_t)slot * 13 + 1);
            if (ph > 0 && ph < 0.25) {
                int y0 = (int)(hashf((uint32_t)slot * 7 + 3) * rows * 0.8), hh = 2 + (int)(hashf((uint32_t)slot * 5) * rows * 0.12);
                std::vector<uint32_t> line(cols);
                uint32_t fs = (uint32_t)(long)std::floor(t * 30);
                for (int y = y0; y < std::min(rows, y0 + hh); y++) {
                    int off = (int)(hashf((uint32_t)y * 31 + fs) * 7) - 3;
                    uint32_t* row = &ct_frame[(size_t)y * cols];
                    std::copy(row, row + cols, line.begin());
                    for (int x = 0; x < cols; x++) {
                        uint32_t a = line[std::clamp(x - off, 0, cols - 1)], r = line[std::clamp(x - off - 2, 0, cols - 1)];
                        row[x] = (a & 0xFF00FFFFu) | (r & 0x00FF0000u);
                    }
                }
            }
        }
        (void)BY;
    }
    uint32_t city_px(int x, int y, double dim) const {
        size_t p = (size_t)y * ct_w + x;
        uint32_t v = ct_frame[p];
        double k = dim * ct_vig[p] / 255.0;
        if (k > 0.999) return v;
        RGB c = ct_un(v);
        return ct_pk({c.r * k, c.g * k, c.b * k});
    }

