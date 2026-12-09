    // ---- «Вежа» — тиха lo-fi сцена (власний персонаж) ----
    // Знизу праворуч на уламку руїн сидить дівчина в навушниках спиною до глядача й дивиться на далеку
    // вежу, зарослу квітами, у серпанку. З боків — квітучі гілки, що ледь гойдаються, падають пелюстки,
    // пливуть смуги туману, біля вершини кружляють птахи. Верх кадру — порожнє небо з дизерингом.
    // Темна тема — мрійливі сутінки, світла — пастельний день; усе у відтінках акценту.
    static const char* const* girl_spr() {      // 30×44, дивиться праворуч; ряд 36 — стегна на опорі
        static const char* S[44] = {
            "...........K......K...........", "..........KK.....KK...........", "..........KkK...KkK...........",
            ".........KbbbbbbbbbK..........", "........hhhhhhhhhgghh.........", ".......hhhhhhhhhhhggghr.......",
            "......hhhhhhhhhhhhhhhhhr......", "......hhhhhhhhhhhhhhhhhr......", "......hhhhhhhhhhhhhhhEEr......",
            "......hhhhhhhhhhhhhhhELr......", "......hhhhhhhhhhhhhhhELr......", "......hhhhhhhhhhhhhhhEEr......",
            "......hhhhhhhhhhhhhhhhr.......", "......hhhhhhhhhhhhhhhhr.......", ".......hhhhhhhhhhhhhhr........",
            ".......hhhhhhhhhhhhhh.........", "......hhhh.hhhhhhhhh..........", ".....HHHHHHhhhhhhHHHH.........",
            "....HHHDDDDHHHHDDDHHHr........", "...HHHHHHHHHHHHHHHHHHHr.......", "...HHHHHHHHHHHHHHHHHHHHr......",
            "..HHHHHHHDHHHHHHHHHHHHHr......", "..HHHHHHHDHHHHHHHHHHHHHHr.....", "..HHHHHHHDHHHHHHHHHHHHHHr.....",
            "..HHHHHHHDHHHHHHHHHHHHHHr.....", "..HHHHHHHDHHHHHHHHHHHHHHHr....", "..HHHHHHHDHHHHHHHHHHHHHHHr....",
            "..HHHHHHHDHHHHHHHHHHHHHHHr....", "..HHHHHHHDHHHHHHHHHHHHHHHr....", "..HHHHHHHDHHHHHHHHHHHHHHHHr...",
            "..HHHHHHHDHHHHHHHHHHHHHHHHr...", "...HHHHHHDHHHHHHHHHHHHHHHHr...", "...HHHHHHHHHHHHHHHHHHHPPPPPr..",
            "...HHHHHHHHHHHHHHHHHPPPPPPPPr.", "...HHHHHHHHHHHHHHHHPPPPPPPPPPr", "....HHHHHHHHHHHHHHPPPPPPPPPPPP",
            "....PPPPPPPPPPPPPPPPPPPPPPPPPP", ".........................PPPP.", ".........................PPP..",
            ".........................PPP..", "........................PPP...", "........................PPP...",
            "........................PPP...", "........................SSSS.."};
        return S;
    }
    std::vector<uint32_t> tw_base, tw_frame;
    std::vector<uint8_t> tw_dep;            // 0 небо, 1 вежа/далечінь, 2 земля, 3 уламок, 4 дівчина
    int tw_w = 0, tw_h = 0, tw_light = -1, tw_hue = -9999;
    int tw_s = 1, tw_gx = 0, tw_gy = 0, tw_hor = 0, tw_tx = 0, tw_ttop = 0, tw_ledx = 0, tw_ledy = 0;
    int tw_ring = 0, tw_hw0 = 5, tw_winx = 0, tw_winy = 0;
    struct TwSeg { float x0, y0, x1, y1, w, th; };        // гілка: відрізок, w — гнучкість, th — товщина
    struct TwBloom { float x, y, r, w; uint32_t seed; uint8_t kind; }; // 0 гроно цвіту, 1 бутон, 2 листочки
    struct TwTuft { int x, y, h; bool flower; uint32_t seed; };
    std::vector<TwSeg> tw_segs;
    std::vector<TwBloom> tw_blooms;
    struct TwPt { int16_t x, y; uint8_t tone; };
    std::vector<TwPt> tw_tree[3];                // дерева: 3 шари гойдання (стовбур / гілки / кінчики), тон 1–4 цвіт, 5–7 кора
    std::vector<std::vector<uint8_t>> tw_cspr;   // кеш форми кожної маси крони: тон 0..4 на клітинку (2R×2R)
    std::vector<TwBloom> tw_canopy;      // сакура: великі маси крони (x, y, r, гнучкість, seed, kind=0 ліве дерево / 1 права крона)
    std::vector<TwTuft> tw_tufts;
    RGB tw_c[16];
    // 0 небо верх, 1 небо обрій, 2 серпанок, 3 вежа, 4 тінь вежі, 5 лоза, 6 квітка, 7 світла квітка,
    // 8 земля, 9 уламок, 10 край уламка, 11 силует, 12 волосся, 13 контрове світло, 14 світлодіод, 15 гілка
    void tower_palette(double H, double s) {
        double lo = hue_lo, hi = hue_hi;
        bool D = !light;
        auto L = [&](double n, double d) { return D ? n : d; };
        tw_c[0] = hsl_rgb(H + lo - 20, s * L(0.45, 0.35), L(0.10, 0.82));
        tw_c[1] = hsl_rgb(H + hi + 12, s * L(0.5, 0.45), L(0.40, 0.95));
        tw_c[2] = hsl_rgb(H + hi + 5, s * L(0.38, 0.3), L(0.32, 0.90));
        tw_c[3] = hsl_rgb(H + lo - 10, s * L(0.3, 0.22), L(0.20, 0.70));
        tw_c[4] = hsl_rgb(H + lo - 12, s * L(0.3, 0.22), L(0.15, 0.62));
        tw_c[5] = ct_mix(tw_c[3], hsl_rgb(150, 0.35, L(0.22, 0.52)), 0.55);
        tw_c[6] = hsl_rgb(H + hi + 25, 0.7, L(0.68, 0.76));
        tw_c[7] = hsl_rgb(H + hi + 30, 0.6, L(0.84, 0.92));
        tw_c[8] = hsl_rgb(H + lo, s * L(0.3, 0.25), L(0.16, 0.74));
        tw_c[9] = hsl_rgb(H - 10, s * L(0.2, 0.15), L(0.09, 0.44));
        tw_c[10] = hsl_rgb(H + hi, s * L(0.3, 0.25), L(0.22, 0.62));
        tw_c[11] = hsl_rgb(H - 10, 0.3, L(0.05, 0.20));
        tw_c[12] = hsl_rgb(H - 10, 0.28, L(0.08, 0.26));
        tw_c[13] = hsl_rgb(H + hi + 10, 0.6, L(0.64, 0.86));
        tw_c[14] = hsl_rgb(H, 0.9, L(0.66, 0.56));
        tw_c[15] = hsl_rgb(H - 15, 0.25, L(0.07, 0.30));
    }
    void tower_build(int cols, int rows, double hue, double s) {
        static const double BY[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
        auto bay = [&](int x, int y) { return (BY[y & 3][x & 3] + 0.5) / 16.0; };
        tw_w = cols; tw_h = rows; tw_light = light; tw_hue = (int)std::lround(hue);
        tower_palette(tw_hue, s);
        const RGB* C = tw_c;
        size_t N = (size_t)cols * rows;
        tw_base.assign(N, ct_pk(C[0])); tw_dep.assign(N, 0);
        tw_segs.clear(); tw_blooms.clear(); tw_tufts.clear(); tw_canopy.clear(); for (auto& L : tw_tree) L.clear(); tw_cspr.clear();
        auto put = [&](int x, int y, RGB c, int d) {
            if (x < 0 || y < 0 || x >= cols || y >= rows) return;
            size_t p = (size_t)y * cols + x; tw_base[p] = ct_pk(c); tw_dep[p] = d;
        };
        auto get = [&](int x, int y) { return ct_un(tw_base[(size_t)y * cols + x]); };
        uint32_t sd = 0x70BE12u;
        auto rf = [&]() { sd = hash(sd + 0x9E3779B9u); return (sd & 0xFFFFFF) / double(0x1000000); };
        int S = tw_s = std::max(1, (int)std::lround(rows / 200.0));
        int hor = tw_hor = (int)(rows * 0.68);
        // небо: м'які дизерні смуги, верх — спокійний
        for (int y = 0; y < rows; y++) {
            const int NB = 12;
            double band = std::pow(std::clamp((double)y / hor, 0.0, 1.0), 1.7) * (NB - 1);
            for (int x = 0; x < cols; x++) {
                int b = std::min(NB - 1, (int)band + (bay(x, y) < band - (int)band ? 1 : 0));
                put(x, y, ct_mix(C[0], C[1], (double)b / (NB - 1)), 0);
            }
        }
        // далекі руїни вздовж обрію, в серпанку
        for (int x = 0; x < cols;) {
            int w = 4 + (int)(rf() * 10), h = (int)(rows * (0.01 + 0.05 * rf()));
            bool ruin = rf() < 0.5;
            for (int xx = x; xx < std::min(cols, x + w); xx++) {
                int top = hor - h - (ruin ? (int)(hash(xx * 31) % 3) : 0);
                for (int y = top; y < hor + 2; y++) put(xx, y, ct_mix(C[2], C[3], 0.35), 1);
            }
            x += w + (int)(rf() * 8);
        }
        // вежа: стрункий стовбур з контрфорсами, балкон-кільце, пролом у стіні, арочні вікна, лоза та грона квітів
        int tx = tw_tx = (int)(cols * 0.34), ttop = tw_ttop = (int)(rows * 0.24), tbase = hor + 2;
        int hw0 = tw_hw0 = std::max(5, cols / 42);
        int ring = tw_ring = ttop + (tbase - ttop) / 3;
        tw_winx = tx - std::max(1, hw0 / 3);
        tw_winy = ring + (tbase - ring) / 4;
        for (int y = ttop - 3; y < tbase; y++) {
            double f = std::clamp((double)(y - ttop) / (tbase - ttop), 0.0, 1.0);
            int buttress = f > 0.74 ? (int)std::lround((f - 0.74) * 8 * S) : 0;
            int hw = (int)std::lround(hw0 * (0.7 + 0.3 * f)) + (std::abs(y - ring) <= 1 ? 2 * S : 0) + buttress;
            for (int x = tx - hw; x <= tx + hw; x++) {
                int jag = y < ttop + 3 * S ? (int)(hash((x / S) * 977 + 5) % (5 * S)) : 0;   // обламаний край
                if (y < ttop + 3 * S - jag) continue;
                // пролом у стіні справа нижче балкона
                if (f > 0.43 && f < 0.56) {
                    double bf = 1.0 - std::fabs(f - 0.495) / 0.065;
                    int bdepth = (int)std::lround(hw * 0.65 * bf) + (int)(hash((y / S) * 73) % (2 * S + 1));
                    if (x > tx + hw - bdepth) continue;
                }
                int lx = x - (tx - hw);
                RGB c = lx > hw * 2 * 0.60 ? C[4] : C[3];                                   // світло зліва
                if (lx == 0) c = ct_mix(C[3], C[1], 0.28);                                  // контровий відблиск зліва
                // карнизи та пілястри
                if (std::abs(y - ring) <= 1) c = (y == ring - 1) ? ct_mix(C[3], C[1], 0.22) : C[4];
                else if (y == ring + 2 || (y - ttop) % (12 * S) == 0) c = ct_mix(C[3], C[4], 0.65);
                else if (std::abs(x - tx) == hw - 2 * S && f > 0.12 && f < 0.85) c = ct_mix(c, C[4], 0.35);
                // край пролому — темніший сколений камінь
                if (f > 0.42 && f < 0.57 && x >= tx + hw - (int)std::lround(hw * 0.65 * (1.0 - std::fabs(f - 0.495) / 0.065)) - 2 * S)
                    c = ct_mix(C[4], {0, 0, 0}, 0.18);
                // арочні вікна (два ряди по вертикалі: вгорі та під балконом)
                int wy = (y - ttop) % (12 * S), wh = 5 * S;
                int wx1 = tx - std::max(1, hw0 / 3), wx2 = tx + std::max(1, hw0 / 3);
                for (int wx : {wx1, wx2}) {
                    int dxw = std::abs(x - wx);
                    bool in_arch = (wy >= 3 * S && wy < 3 * S + wh) &&
                                   ((wy == 3 * S && dxw == 0) || (wy > 3 * S && dxw <= S));
                    if (in_arch && std::abs(y - ring) > 3 * S && f > 0.08 && f < 0.88) {
                        c = ct_mix(C[4], {0, 0, 0}, 0.42);
                        if (wy == 3 * S + wh - 1) c = ct_mix(C[3], C[1], 0.20);             // підвіконня
                    }
                }
                // лоза та квіти на стінах вежі
                double vn = std::sin(x * 0.9 + y * 0.23) + std::sin(y * 0.11 + x * 0.3) * 0.8 + (hashf(x * 13 + y * 7) - 0.5);
                double vine = std::clamp((f - 0.42) * 2.2, 0.0, 1.0) + (y < ttop + (tbase - ttop) / 4 ? 0.78 : 0);
                if (vn + vine > 1.45) {
                    c = C[5];
                    if (hashf(x * 131 + y * 17) < 0.22) c = hashf(x + y * 3) < 0.5 ? C[6] : C[7];
                }
                c = ct_mix(c, C[2], 0.24 + 0.36 * f);                                       // серпанок густішає донизу
                put(x, y, c, 1);
            }
        }
        // пишні грона квітів на обламаній верхівці вежі
        for (int k = 0; k < 9; k++) {
            double cx = tx - hw0 * 0.95 + (k / 8.0) * hw0 * 1.9;
            double cy = ttop + 1.5 * S - hashf(k * 13 + 5) * 3.5 * S + (std::fabs(cx - tx) / hw0) * 1.5 * S;
            double cr = (1.6 + 1.5 * hashf(k * 29 + 3)) * S;
            for (int yy = (int)(cy - cr - 1); yy <= (int)(cy + cr + 1); yy++)
                for (int xx = (int)(cx - cr - 1); xx <= (int)(cx + cr + 1); xx++) {
                    double d = std::hypot(xx - cx, yy - cy) / cr;
                    if (d > 1.0 || (d > 0.65 && (hash(xx * 37 + yy * 13 + k) & 3) == 0)) continue;
                    uint32_t h = hash(xx * 131 + yy * 17 + k * 7);
                    RGB col = (h % 5 == 0) ? C[7] : (h % 5 < 3) ? C[6] : C[5];
                    put(xx, yy, ct_mix(col, C[2], 0.18), 1);
                }
        }
        // земля: луг у серпанку з квітковими цятками, густішими ближче
        for (int y = hor; y < rows; y++) {
            double f = (double)(y - hor) / (rows - hor);
            for (int x = 0; x < cols; x++) {
                if (tw_dep[(size_t)y * cols + x] == 1 && y < hor + 2) continue;
                RGB c = ct_mix(ct_mix(C[2], C[8], 0.4), C[8], f);
                if (bay(x, y) < 0.5 - f * 0.4 && (y - hor) % 3 == 0) c = ct_mix(c, C[2], 0.3);
                if (hashf(x * 7919 + y * 104729) < 0.003 + 0.016 * f) c = ct_mix(c, hashf(x * 3 + y) < 0.5 ? C[6] : C[7], 0.35 + 0.5 * f);
                put(x, y, c, 2);
            }
        }
        // проміжний план між обрієм і уламком: малі руїни та дерева в серпанку
        {
            static const double MX[6] = {0.09, 0.18, 0.25, 0.46, 0.55, 0.62};
            static const double MY[6] = {0.26, 0.40, 0.20, 0.30, 0.45, 0.24};
            for (int m = 0; m < 6; m++) {
                int mx = (int)(cols * MX[m]), my = hor + (int)((rows - hor) * MY[m]);
                double mf = MY[m];
                RGB mc = ct_mix(C[2], ct_mix(C[4], C[9], 0.55), 0.55 + 0.30 * mf);
                RGB ml = ct_mix(C[2], C[5], 0.48 + 0.32 * mf);
                if (m % 2 == 0) {
                    // маленька напівзруйнована арка / колона з мохом
                    int mw = (4 + (m % 3) * 2) * S, mh = (8 + (m % 2) * 3) * S;
                    for (int yy = my - mh; yy <= my; yy++)
                        for (int xx = mx - mw; xx <= mx + mw; xx++) {
                            int dy = yy - (my - mh), dx = std::abs(xx - mx);
                            if (dy < (int)(hash(xx * 19 + m) % (2 * S + 1))) continue;
                            if (dy > 3 * S && dx < mw / 2) continue;                         // отвір арки
                            double fog_k = std::clamp((double)(my - yy) / std::max(1, mh), 0.35, 1.0);
                            RGB col = dy <= 2 * S && hashf(xx * 13 + yy) < 0.5 ? ml : mc;
                            put(xx, yy, ct_mix(get(xx, yy), col, fog_k * 0.90), 2);
                        }
                } else {
                    // м'яке розлоге деревце в серпанку з кількома квітами
                    int tr_h = (5 + m) * S;
                    for (int yy = my - tr_h; yy <= my; yy++) put(mx + (my - yy) / (3 * S), yy, mc, 2);
                    double cr = (3.5 + (m % 2) * 1.2) * S, cx = mx + 1.2 * S, cy = my - tr_h;
                    for (int yy = (int)(cy - cr); yy <= (int)(cy + cr); yy++)
                        for (int xx = (int)(cx - cr * 1.3); xx <= (int)(cx + cr * 1.3); xx++) {
                            double d = std::hypot((xx - cx) / 1.25, yy - cy) / cr;
                            if (d > 1.0 || (d > 0.7 && (hash(xx * 23 + yy * 7) & 1))) continue;
                            RGB col = (hash(xx * 41 + yy * 13) % 7 == 0) ? ct_mix(C[2], C[6], 0.55) : ml;
                            put(xx, yy, ct_mix(get(xx, yy), col, 0.82), 2);
                        }
                }
            }
        }
        // уламок знизу праворуч: природний нерівний силует зі сколами, тріщини, мох, трава і квіти
        int gx = tw_gx = (int)(cols * 0.69), seat = rows - (int)(rows * 0.20);
        tw_gy = seat - 37 * S;
        int bx0 = gx + 3 * S;                                                  // ліве ребро під дівчиною
        std::vector<int> rtop(cols, rows);
        for (int x = bx0 - 4 * S; x < cols; x++) {
            int top = seat;
            if (x < bx0) {
                // нижній відколотий уступ зліва біля основи
                top = seat + (int)((rows - seat) * 0.55) + (bx0 - x) * 2 + (int)(hash((x / S) * 19) % (2 * S + 1));
            } else if (x > gx + 29 * S) {
                int dx = x - (gx + 29 * S);
                int step = (dx / (4 * S)) * S + (int)(hash((x / (2 * S)) * 37 + 11) % (2 * S + 1));
                top = seat + step - (x > cols - 11 * S ? (x - (cols - 11 * S)) / 3 : 0);
            }
            rtop[std::clamp(x, 0, cols - 1)] = top;
            for (int y = top; y < rows; y++) {
                // нерівний лівий край зі сколами та нависаючою плитою зверху
                if (x < bx0 + 4 * S) {
                    int dy = y - seat;
                    int indent = (dy < 4 * S) ? 0 : (dy < 10 * S) ? 2 * S : (dy < 18 * S) ? S : -2 * S;
                    indent += (int)(hash((y / (2 * S)) * 53 + 7) % (2 * S + 1)) - S;
                    if (x < bx0 + indent) continue;
                }
                RGB c = C[9];
                int dy = y - top;
                if (dy == 0) c = C[10];
                else if (dy == 1 && (hash(x * 13) & 1)) c = ct_mix(C[9], C[10], 0.55);
                else if (x <= bx0 + 2 * S && (tw_dep[(size_t)y * cols + std::max(0, x - 1)] < 3))
                    c = ct_mix(C[9], C[10], 0.45);                             // підсвічений скол зліва
                // природні кам'яні шви й гіллясті тріщини (без регулярної сітки крапок)
                int by_blk = (y - seat) / (6 * S), bx_blk = (x - bx0 + (by_blk & 1) * 7 * S) / (13 * S);
                if ((y - seat) % (6 * S) == 0 && (hash(bx_blk * 31 + by_blk) & 3) != 0 && dy > 2 * S)
                    c = ct_mix(C[9], {0, 0, 0}, 0.25);
                int crk1 = (x - (gx + 16 * S)) - dy / 2 - (int)(std::sin(dy * 0.35) * 1.5 * S);
                int crk2 = (x - (gx + 40 * S)) + dy / 2 + (int)(std::cos(dy * 0.28) * 1.5 * S);
                if ((std::abs(crk1) <= (S > 1 ? 1 : 0) && dy < 18 * S) || (std::abs(crk2) <= (S > 1 ? 1 : 0) && dy < 14 * S))
                    c = ct_mix(C[9], {0, 0, 0}, 0.38);
                // мох зверху уламка
                int moss_h = 1 + (int)(hash((x / S) * 23 + 5) % (3 * S));
                if (dy <= moss_h && hashf(x * 17 + y * 3) < 0.55)
                    c = dy == 0 ? ct_mix(C[5], C[10], 0.25) : C[5];
                put(x, y, c, 3);
            }
        }
        // пучки трави та квіточки на уламку (координати зберігаємо, анімуємо з вітром у tower_prepare)
        for (int x = bx0 + S; x < cols - 2 * S; x += 2 * S) {
            if (x >= gx + 4 * S && x <= gx + 27 * S) continue;                 // місце, де сидить дівчина
            uint32_t h = hash((x / S) * 131 + 19);
            if ((h % 5) < 2) {
                int ty = rtop[std::clamp(x, 0, cols - 1)];
                int gh = (2 + (h >> 4) % 4) * S;
                bool flw = ((h >> 8) % 3) == 0;
                tw_tufts.push_back({x, ty, gh, flw, h});
            }
        }
        for (int k = 0; k < 2; k++) {                                          // арматура — з верху уламка
            int ax = cols - (24 + 6 * k) * S, ay = 0;
            while (ay < rows && tw_dep[(size_t)ay * cols + ax] != 3) ay++;
            for (int i = 0; i < 8 * S; i++) put(ax + i / 3, ay - i, C[11], 3);
        }
        // дівчина — дзеркальний спрайт (дивиться ліворуч на вежу)
        const char* const* SPR = girl_spr();
        for (int r = 0; r < 44; r++)
            for (int c = 0; c < 30; c++) {
                char ch = SPR[r][29 - c];
                if (ch == '.') continue;
                RGB col;
                switch (ch) {
                    case 'K': case 'b': col = ct_mix(C[11], C[12], 0.6); break;
                    case 'k': col = ct_mix(C[11], C[14], 0.45); break;
                    case 'h': col = C[12]; break;
                    case 'g': col = ct_mix(C[12], C[13], 0.3); break;
                    case 'E': col = ct_mix(C[11], C[13], 0.22); break;
                    case 'L': col = C[14]; tw_ledx = gx + c * S; tw_ledy = tw_gy + r * S; break;
                    case 'r': col = C[13]; break;
                    case 'S': col = C[12]; break;
                    case 'D': col = ct_mix(C[11], {0, 0, 0}, 0.5); break;
                    case 'P': col = ct_mix(C[11], {0, 0, 0}, 0.2); break;
                    default: col = C[11];
                }
                for (int dy = 0; dy < S; dy++) for (int dx = 0; dx < S; dx++) put(gx + c * S + dx, tw_gy + r * S + dy, col, 4);
            }
        // пишні квітучі гілки з боків (глибина 4–5, грона вздовж усієї гілки, бутони й листочки; верх ~30% спокійний)
        auto branch = [&](double x0, double y0, double ang, double len, double wid, int depth, double flex0) {
            struct B { double x, y, a, l, w, f; int d; };
            std::vector<B> st = {{x0, y0, ang, len, wid, flex0, depth}};
            double min_y = rows * 0.285;
            while (!st.empty()) {
                B b = st.back(); st.pop_back();
                double a = b.a;
                if (b.y + std::sin(a) * b.l < min_y) {
                    a = (std::cos(a) >= 0) ? (0.10 + 0.22 * rf()) : (3.14159 - 0.10 - 0.22 * rf());
                }
                double x1 = b.x + std::cos(a) * b.l, y1 = b.y + std::sin(a) * b.l;
                double f1 = b.f + b.l / (len * 2.5);
                tw_segs.push_back({(float)b.x, (float)b.y, (float)x1, (float)y1, (float)b.f, (float)b.w});
                // густі грона цвіту та листочки вздовж усього сегмента гілки (від самого краю кадру до кінчиків)
                int n_along = (b.d >= 4) ? 4 : (b.d >= 2) ? 2 : 1;
                for (int k = 1; k <= n_along; k++) {
                    double u = (double)k / (n_along + 0.2);
                    double ort = (rf() - 0.5) * (b.d >= 3 ? 3.6 : 2.0) * S;
                    double bx = b.x + (x1 - b.x) * u - std::sin(a) * ort;
                    double by = b.y + (y1 - b.y) * u + std::cos(a) * ort;
                    float bf = (float)(b.f + (f1 - b.f) * u);
                    float br = (float)((b.d >= 3 ? 2.6 + 1.8 * rf() : (b.d == 2 ? 2.0 + 1.4 * rf() : 1.5 + 1.0 * rf())) * S);
                    tw_blooms.push_back({(float)bx, (float)by, br, bf, (uint32_t)(rf() * 1e6), 0});
                    if (rf() < 0.78) {
                        double la = a + (rf() < 0.5 ? 1.0 : -1.0);
                        tw_blooms.push_back({(float)(bx + std::cos(la) * br * 0.9), (float)(by + std::sin(la) * br * 0.9),
                                             (float)((1.4 + 0.8 * rf()) * S), bf, (uint32_t)(rf() * 1e6), 2});
                    }
                }
                if (b.d == 0 || b.l < 2.2 * S) {
                    tw_blooms.push_back({(float)x1, (float)y1, (float)((1.5 + 1.1 * rf()) * S), (float)f1, (uint32_t)(rf() * 1e6), 0});
                    for (int bk = 0; bk < 2; bk++) {
                        double ba = a + (bk == 0 ? 0.28 : -0.32) + (rf() - 0.5) * 0.18;
                        double bd = (2.0 + 1.3 * rf()) * S;
                        tw_blooms.push_back({(float)(x1 + std::cos(ba) * bd), (float)(y1 + std::sin(ba) * bd),
                                             (float)((1.1 + 0.5 * rf()) * S), (float)(f1 + 0.06), (uint32_t)(rf() * 1e6), 1});
                    }
                    continue;
                }
                double sp1 = 0.26 + 0.22 * rf(), sp2 = -0.24 - 0.22 * rf();
                st.push_back({x1, y1, a + sp1, b.l * (0.72 + 0.05 * rf()), std::max((double)S, b.w * 0.70), f1, b.d - 1});
                if (b.d >= 2 || rf() < 0.65)
                    st.push_back({x1, y1, a + sp2, b.l * (0.66 + 0.05 * rf()), std::max((double)S, b.w * 0.68), f1, b.d - 1});
                // короткі бічні пагони біля основи гілки (щоб біля краю кадру було пишно)
                if (b.d >= 4) {
                    double mx = b.x + (x1 - b.x) * 0.45, my = b.y + (y1 - b.y) * 0.45;
                    double sa = a + (rf() < 0.5 ? 0.55 : -0.50);
                    st.push_back({mx, my, sa, b.l * 0.55, std::max((double)S, b.w * 0.62), b.f + 0.08, 2});
                }
            }
        };
        // САКУРА: природні дерева — кривий стовбур, що звужується, рекурсивні криві гілки (5 рівнів, по черзі
        // ліво/право, асиметрія), цвіт нерівними гронцями на кінцях і вздовж верхніх гілок з просвітами неба.
        // Усе розкладено в 3 шари гойдання й кешовано тут; щокадру — лише зсув шарів.
        (void)branch;
        auto layer_of = [](double f) { return f < 0.25 ? 0 : f < 0.6 ? 1 : 2; };
        auto stamp_bark = [&](double x, double y, double th, double nxn, double nyn, double f) {
            int r = std::max(0, (int)std::floor(th / 2)), L = layer_of(f);
            for (int dy = -r; dy <= r; dy++)
                for (int dx = -r; dx <= r; dx++) {
                    if (dx * dx + dy * dy > r * r + r) continue;
                    double side = (dx * nxn + dy * nyn) / std::max(1, r);        // -1 світлий бік (ліво-верх), +1 тіньовий
                    uint8_t tone = th >= 2.5 ? (side < -0.45 ? 6 : side > 0.45 ? 7 : 5) : 5;
                    tw_tree[L].push_back({(int16_t)std::lround(x + dx), (int16_t)std::lround(y + dy), tone});
                }
        };
        std::vector<std::array<double, 4>> clusters;     // x, y, r, flex
        double xmin_l = -1e9, xmax_l = cols * 0.25, xmin_r = cols * 0.74, xmax_r = 1e9;
        std::function<void(double, double, double, double, double, int, double, int)> grow =
            [&](double x, double y, double ang, double len, double th, int depth, double f, int side) {
            int steps = std::max(2, (int)std::lround(len));
            double th1 = th * 0.66;
            for (int i = 0; i < steps; i++) {
                double u = (double)i / steps, w = th + (th1 - th) * u;
                ang += (rf() - 0.5) * 0.16;                                              // кривизна
                if (depth <= 2) ang += 0.012 * (std::cos(ang) >= 0 ? 1 : -1) * (ang < 0 ? 1 : 0.3);   // кінці трохи никнуть
                if (y < rows * 0.06) ang += (std::cos(ang) >= 0 ? 0.12 : -0.12);         // не лізти в самий верх
                if (side == 0 && x > xmax_l) ang += (std::sin(ang) < 0 ? -0.15 : 0.15);  // ліве дерево не заходить на вежу
                if (side == 1 && x < xmin_r) ang += (std::sin(ang) < 0 ? 0.15 : -0.15);
                double nx = std::cos(ang), ny = std::sin(ang);
                double ff = f + u * len / (rows * 0.55);
                stamp_bark(x, y, w, -ny * (nx >= 0 ? 1 : -1), nx * (nx >= 0 ? 1 : -1), ff);
                if (depth <= 2 && i % 3 == 1 && rf() < 0.55)
                    clusters.push_back({x + (rf() - 0.5) * 3, y + (rf() - 0.5) * 3, (1.6 + 1.6 * rf()) * (depth == 0 ? 1.0 : 1.25), ff});
                x += nx; y += ny;
            }
            double fe = f + len / (rows * 0.55);
            if (depth == 0) { clusters.push_back({x, y, 2.6 + 2.4 * rf(), fe}); return; }
            double spread = 0.32 + 0.3 * rf(), longer = rf() < 0.5 ? 1 : -1;
            grow(x, y, ang + spread, len * (0.70 + 0.12 * longer), th1 * 0.82, depth - 1, fe, side);
            grow(x, y, ang - spread * (0.8 + 0.4 * rf()), len * (0.70 - 0.12 * longer), th1 * 0.74, depth - 1, fe, side);
            if (depth >= 3 && rf() < 0.6) grow(x, y, ang + (rf() - 0.5) * 0.3, len * 0.55, th1 * 0.6, depth - 2, fe, side);
        };
        (void)xmin_l; (void)xmax_r;
        double TH = std::max(4.0, rows * 0.040);
        grow(cols * 0.012, rows * 1.03, -1.40, rows * 0.30, TH, 5, 0.0, 0);              // ліве дерево
        grow(cols + 2.0, rows * 0.13, 3.14159 - 0.30, cols * 0.075, TH * 0.75, 4, 0.05, 1);   // права гілка над дівчиною
        // гронця цвіту: нерівні, з дірками, світло згори-зліва, окремі квіточки по краю
        std::sort(clusters.begin(), clusters.end(), [](auto& a, auto& b) { return a[1] > b[1]; });   // нижні — позаду
        uint32_t ck = 0;
        for (auto& q : clusters) {
            double cx = q[0], cy = q[1], R = q[2]; int L = layer_of(q[3] + 0.15); ck++;
            tw_canopy.push_back({(float)cx, (float)cy, (float)R, (float)q[3], ck * 2654435761u, 0});
            int H = (int)std::ceil(R + 2);
            for (int dy = -H; dy <= H; dy++)
                for (int dx = -H; dx <= H; dx++) {
                    double nx = dx / R, ny = dy / (R * 0.9), d = std::sqrt(nx * nx + ny * ny);
                    uint32_t h = hash(ck * 977 + (uint32_t)(dx + 32) * 131 + (uint32_t)(dy + 32) * 7919);
                    double edge = 1.0 + 0.28 * (hashf(ck * 31 + (uint32_t)std::lround(std::atan2(ny, nx) * 3 + 10)) - 0.5);
                    uint8_t tone = 0;
                    if (d <= edge) {
                        if (d > 0.45 && (h & 15) < 2) continue;                          // просвіти
                        double v = -(nx * 0.5 + ny * 0.8) * 0.55 + ((h >> 8 & 255) / 255.0 - 0.5) * 0.6;
                        tone = v > 0.40 ? 4 : v > 0.08 ? 3 : v > -0.30 ? 2 : 1;
                    } else if (d <= edge + 0.6 && (h & 31) < 4) tone = (h >> 6) & 1 ? 3 : 4;   // окремі квіточки
                    if (tone) tw_tree[L].push_back({(int16_t)std::lround(cx + dx), (int16_t)std::lround(cy + dy), tone});
                }
        }
    }
    void tower_prepare(int cols, int rows, double hue, double s) {
        if (cols != tw_w || rows != tw_h || (int)light != tw_light || std::lround(hue) != tw_hue) tower_build(cols, rows, hue, s);
        tw_frame = tw_base;
        static const double BY[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
        auto bay = [&](int x, int y) { return (BY[y & 3][x & 3] + 0.5) / 16.0; };
        const RGB* C = tw_c;
        int S = tw_s, hor = tw_hor;
        auto bl = [&](int x, int y, RGB c, double a, int maxdep) {
            if (x < 0 || y < 0 || x >= cols || y >= rows || a <= 0) return;
            size_t p = (size_t)y * cols + x;
            if (tw_dep[p] > maxdep) return;
            tw_frame[p] = ct_pk(ct_mix(ct_un(tw_frame[p]), c, std::min(1.0, a)));
        };
        // рідкі зорі в сутінках (лише темна тема, дуже стримано)
        if (!light)
            for (int y = 0; y < rows / 3; y++)
                for (int x = 0; x < cols; x++) {
                    uint32_t hs = hash(x * 73856093u ^ y * 19349663u ^ 0x7077u);
                    if ((hs & 2047) >= 4) continue;
                    double tw = 0.5 + 0.5 * std::sin(t * (0.4 + (hs >> 11) % 13 * 0.07) + (hs >> 16) % 628 * 0.01);
                    bl(x, y, C[7], (1 - y / (rows / 3.0)) * 0.6 * tw, 0);
                }
        // у світлій темі — ледь помітні дизерні промені світла згори-збоку (нижче верхніх 28% неба)
        if (light) {
            RGB sun_c = ct_mix(C[1], {1.0, 0.99, 0.95}, 0.55);
            for (int y = (int)(rows * 0.25); y < (int)(rows * 0.78); y++) {
                double fy = (double)y / rows;
                double vfade = smooth((fy - 0.25) / 0.14) * (1.0 - smooth((fy - 0.50) / 0.28));
                if (vfade <= 0.02) continue;
                for (int x = 0; x < (int)(cols * 0.75); x++) {
                    double u = (x - y * 0.62) / (cols * 0.085);
                    double beam = 0.5 + 0.3 * fsin(u + t * 0.08) + 0.2 * fsin(u * 2.1 - t * 0.05 + 1.2);
                    double strength = std::max(0.0, beam - 0.62) * 2.6 * vfade * (1.0 - (double)x / (cols * 0.75));
                    if (strength > bay(x, y) * 0.85) bl(x, y, sun_c, 0.22, 2);
                }
            }
        }
        // 2 м'які хмаринки в середній зоні неба (верх ~30% залишається спокійним і чистим)
        for (int ck = 0; ck < 2; ck++) {
            double cy = rows * (0.37 + 0.11 * ck), cw = cols * (0.18 + 0.05 * ck), ch = (2.2 + 0.6 * ck) * S;
            double span = cols + cw * 2;
            double cx = std::fmod(cols * (0.22 + 0.48 * ck) + t * (0.35 + 0.15 * ck) * S, span) - cw;
            RGB cl_top = ct_mix(C[1], C[7], light ? 0.35 : 0.18);
            RGB cl_bot = ct_mix(C[0], C[2], 0.65);
            for (int y = (int)(cy - ch * 2); y <= (int)(cy + ch * 1.5); y++)
                for (int x = (int)(cx - cw * 0.6); x <= (int)(cx + cw * 0.6); x++) {
                    double dx = (x - cx) / (cw * 0.5), dy = (y - cy) / ch;
                    double puff = 0.35 * fsin(dx * 4.2 + ck * 2.1) + 0.2 * fcos(dx * 7.5 - ck);
                    double d = dx * dx + (dy + puff * (dy < 0 ? 0.7 : 0.2)) * (dy + puff * (dy < 0 ? 0.7 : 0.2));
                    if (d >= 1.0) continue;
                    if (d > 0.55 && bay(x, y) > (1.0 - d) * 2.2) continue;
                    bl(x, y, dy < 0.15 ? cl_top : cl_bot, light ? 0.55 : 0.38, 0);
                }
        }
        // вежа: у темній темі — тепле віконце, що м'яко мерехтить; лоза з балкона-кільця ледь гойдається
        if (!light) {
            double flk = 0.68 + 0.22 * std::sin(t * 2.1) + 0.10 * std::cos(t * 5.3 + 0.8);
            RGB w_core = {1.0, 0.82, 0.42}, w_halo = {0.95, 0.58, 0.25};
            for (int dy = -2 * S; dy <= 3 * S; dy++)
                for (int dx = -2 * S; dx <= 2 * S; dx++) {
                    double d = std::hypot(dx / (double)S, (dy - 0.5 * S) / (double)S);
                    if (std::abs(dx) <= (dy == -S ? 0 : S) && dy >= -S && dy <= 2 * S)
                        bl(tw_winx + dx, tw_winy + dy, w_core, 0.85 * flk, 1);
                    else if (d < 2.8)
                        bl(tw_winx + dx, tw_winy + dy, w_halo, (1.0 - d / 2.8) * 0.28 * flk, 1);
                }
        }
        for (int vk = 0; vk < 5; vk++) {
            int vx0 = tw_tx - tw_hw0 + (vk * tw_hw0 * 2) / 4;
            int vlen = (5 + (hash(vk * 37 + 3) % 7)) * S;
            for (int dy = 1; dy <= vlen; dy++) {
                double u = (double)dy / vlen;
                int sway = (int)std::lround(std::sin(t * 0.9 + vk * 1.4 + u * 2.2) * (1.2 * u * S));
                RGB vc = (dy == vlen || (dy % (3 * S) == 0 && (vk & 1))) ? C[6] : ct_mix(C[5], C[2], 0.30);
                bl(vx0 + sway, tw_ring + 1 + dy, vc, 0.9, 1);
            }
        }
        // туман: три смуги, що повільно пливуть (одна перетинає вежу)
        for (int k = 0; k < 3; k++) {
            static const double YY[3] = {0.50, 0.64, 0.71};
            double cy = rows * YY[k], hh = rows * (0.018 + 0.01 * k), sp = (0.4 + 0.25 * k) * S;
            for (int y = (int)(cy - hh * 2); y <= (int)(cy + hh * 2); y++)
                for (int x = 0; x < cols; x++) {
                    double n = 0.5 + 0.3 * std::sin((x + t * sp) * 0.035 + k * 2) + 0.2 * std::sin((x - t * sp * 0.6) * 0.09 + k);
                    double a = std::exp(-std::pow((y - cy) / hh, 2)) * n;
                    if (bay(x, y) < a * 0.75) bl(x, y, C[2], 0.45, 2);
                }
        }
        // птахи біля вершини: «v», що махають крилами
        for (int i = 0; i < 3; i++) {
            double a = t * (0.18 + 0.05 * i) + i * 2.1;
            int bx = (int)std::lround(tw_tx + std::cos(a) * rows * (0.10 + 0.03 * i));
            int by = (int)std::lround(tw_ttop - rows * 0.04 + std::sin(a * 1.7) * rows * 0.02 - i * 2);
            bool up = std::fmod(t * 3 + i, 1.0) < 0.5;
            RGB bc = ct_mix(C[11], C[2], 0.35);
            bl(bx, by, bc, 1, 1);
            bl(bx - 1, by + (up ? -1 : 0), bc, 1, 1); bl(bx + 1, by + (up ? -1 : 0), bc, 1, 1);
            if (S > 1) { bl(bx - 2, by + (up ? -2 : 1), bc, 1, 1); bl(bx + 2, by + (up ? -2 : 1), bc, 1, 1); }
        }
        // пучки трави та квіточки на уламку, що гойдаються від вітру
        for (auto& tf : tw_tufts) {
            double w_sway = std::sin(t * 1.3 + tf.x * 0.15) * 0.8 - 0.5;       // вітер ліворуч
            for (int b = -1; b <= 1; b++) {
                int bh = std::max(S, tf.h - std::abs(b) * S);
                for (int dy = 1; dy <= bh; dy++) {
                    double u = (double)dy / bh;
                    int gx_p = tf.x + b * S + (int)std::lround((w_sway + b * 0.4) * u * S);
                    int gy_p = tf.y - dy;
                    RGB gc = u > 0.65 ? ct_mix(C[5], C[10], 0.35) : C[5];
                    bl(gx_p, gy_p, gc, 0.95, 3);
                    if (b == 0 && dy == bh && tf.flower) {
                        RGB fc = (tf.seed & 1) ? C[6] : C[7];
                        bl(gx_p, gy_p - 1, fc, 1.0, 3);
                        if (S > 1) bl(gx_p - 1, gy_p - 1, fc, 0.85, 3);
                    }
                }
            }
        }
        // 3 пасма волосся дівчини ззаду/на потилиці, у кольорі волосся, ледь гойдаються від вітру (поверх girl_spr)
        for (int st = 0; st < 3; st++) {
            int hx0 = tw_gx + (st == 1 ? 23 : 22) * S, hy0 = tw_gy + (10 + st * 2) * S;
            int hlen = (3 + (st == 1 ? 1 : 0)) * S;
            double wave = std::sin(t * 1.6 + st * 1.2);
            for (int i = 1; i <= hlen; i++) {
                double u = (double)i / hlen;
                int px = hx0 + i;
                int py = hy0 + (int)std::lround((u * 1.4 + wave * 0.55 * u) * S);
                for (int dy = 0; dy < S; dy++) bl(px, py + dy, C[12], 0.98, 9);
            }
        }
        // гілки, листочки, бутони й цвіт із гойданням (гілки товщі біля краю кадру, проплітаються крізь цвіт)
        double sw = std::sin(t * 0.55), sw2 = std::sin(t * 0.9 + 1.3);
        auto off = [&](float f) { return std::make_pair((sw * 1.6 + sw2 * 0.5) * f * S, (sw2 * 0.8) * f * S); };
        RGB bark_hi = ct_mix(C[15], C[3], 0.28);
        RGB fl_mid = ct_mix(C[6], C[14], 0.40), fl_shd = ct_mix(C[6], C[15], 0.32), bud_c = ct_mix(C[6], C[14], 0.62);
        RGB leaf_hi = ct_mix(C[5], C[7], 0.18), leaf_dk = ct_mix(C[5], C[15], 0.35);
        auto draw_bloom = [&](const TwBloom& b) {
            auto [ox, oy] = off(b.w);
            double cx = b.x + ox, cy = b.y + oy;
            if (b.kind == 2) {
                double ang = (b.seed % 628) * 0.01, cs = std::cos(ang), sn = std::sin(ang);
                int r = (int)std::ceil(b.r) + 1;
                for (int dy = -r; dy <= r; dy++)
                    for (int dx = -r; dx <= r; dx++) {
                        double u = (dx * cs + dy * sn) / b.r, v = (-dx * sn + dy * cs) / (b.r * 0.52);
                        if (u * u + v * v <= 1.0)
                            bl((int)cx + dx, (int)cy + dy, v < 0 ? leaf_hi : (u > 0.3 ? leaf_dk : C[5]), 0.95, 9);
                    }
            } else if (b.kind == 1) {
                int r = std::max(S, (int)std::lround(b.r));
                for (int dy = -r; dy <= r; dy++)
                    for (int dx = -r; dx <= r; dx++) {
                        if (dx * dx + dy * dy > r * r + 1) continue;
                        RGB bc = (dy > 0) ? C[5] : (dx == 0 && dy == -r ? C[7] : bud_c);
                        bl((int)cx + dx, (int)cy + dy, bc, 1, 9);
                    }
            } else {
                for (int y = (int)(cy - b.r - 1); y <= (int)(cy + b.r + 1); y++)
                    for (int x = (int)(cx - b.r - 1); x <= (int)(cx + b.r + 1); x++) {
                        double d = std::hypot(x + 0.5 - cx, y + 0.5 - cy) / b.r;
                        if (d >= 1.05) continue;
                        uint32_t h = hash(b.seed + (uint32_t)(x - (int)cx + 16) * 31 + (uint32_t)(y - (int)cy + 16) * 977);
                        if (d > 0.72 && (h & 3) == 0) continue;
                        if (d > 0.82 && (h % 5 == 0)) {
                            bl(x, y, (h & 4) ? C[5] : leaf_dk, 0.92, 9);
                            continue;
                        }
                        uint32_t sel = (h >> 3) % 8;
                        RGB c = (sel <= 1) ? C[7] : (sel <= 4) ? C[6] : (sel <= 6) ? fl_mid : bud_c;
                        if (x + 0.5 < cx && y + 0.5 > cy && d > 0.42) c = fl_shd;
                        bl(x, y, c, 1, 9);
                    }
            }
        };
        for (auto& b : tw_blooms) if (b.kind != 1 && (b.seed & 3) != 0) draw_bloom(b);
        for (auto& g : tw_segs) {
            double len = std::hypot(g.x1 - g.x0, g.y1 - g.y0);
            int n = std::max(1, (int)std::ceil(len));
            for (int i = 0; i <= n; i++) {
                double u = (double)i / n, f = g.w + u * len / (rows * 0.4);
                int wdt = std::max(1, (int)std::lround(g.th * (1.0 - 0.16 * u)));
                auto [ox, oy] = off((float)f);
                double x = g.x0 + (g.x1 - g.x0) * u + ox, y = g.y0 + (g.y1 - g.y0) * u + oy;
                for (int dy = 0; dy < wdt; dy++)
                    for (int dx = 0; dx < wdt; dx++)
                        bl((int)x + dx, (int)y + dy, (dy == 0 && wdt >= 2 * S) ? bark_hi : C[15], 1, 9);
            }
        }
        for (auto& b : tw_blooms) if (b.kind == 1 || (b.seed & 3) == 0) draw_bloom(b);
        // крона сакури: кожна маса — 4 тони (тінь, основний, світлий, відблиск), світло згори-зліва,
        // фактура «гронами» 2×2, рваний дизерний край, кілька пасм цвіту звисають униз
        RGB sk_sh = light ? hsl_rgb(330, 0.32, 0.66) : hsl_rgb(322, 0.30, 0.36);
        RGB sk_md = light ? hsl_rgb(340, 0.55, 0.80) : hsl_rgb(338, 0.45, 0.58);
        RGB sk_lt = light ? hsl_rgb(345, 0.62, 0.88) : hsl_rgb(342, 0.55, 0.72);
        RGB sk_hi = light ? hsl_rgb(350, 0.70, 0.95) : hsl_rgb(348, 0.60, 0.86);
        const RGB SK[5] = {{0, 0, 0}, sk_sh, sk_md, sk_lt, sk_hi};
        {   // дерева: 3 шари з різним гойданням (стовбур нерухомий, кінчики — найбільше)
            const RGB TT[8] = {{0, 0, 0}, sk_sh, sk_md, sk_lt, sk_hi, C[15], ct_mix(C[15], C[3], light ? 0.45 : 0.35), ct_mix(C[15], {0, 0, 0}, 0.35)};
            static const float LF[3] = {0.0f, 0.45f, 1.0f};
            for (int L = 0; L < 3; L++) {
                auto [ox, oy] = off(LF[L]);
                int dx = (int)std::lround(ox), dy = (int)std::lround(oy);
                for (const auto& q : tw_tree[L]) bl(q.x + dx, q.y + dy, TT[q.tone], 1, 9);
            }
        }
        for (size_t bi = 0; bi < tw_canopy.size() && bi < tw_cspr.size(); bi++) {
            const auto& b = tw_canopy[bi]; const auto& m = tw_cspr[bi];
            auto [ox, oy] = off(b.w);
            int H = (int)std::ceil(b.r * 1.2), D = 2 * H + 1;
            int x0 = (int)b.x - H + (int)std::lround(ox), y0 = (int)b.y - H + (int)std::lround(oy);
            for (int j = 0; j < D; j++)
                for (int i = 0; i < D; i++) { uint8_t tn = m[j * D + i]; if (tn) bl(x0 + i, y0 + j, SK[tn], 1, 9); }
            for (int k = 0; k < 2; k++) {                                              // 1–2 короткі звислі пасма
                if ((b.seed >> (k + 3)) & 1) continue;
                int hx = x0 + H + (int)(b.r * (k ? 0.35 : -0.3)), hy = y0 + H + (int)(b.r * 0.8);
                int len = (int)((1 + (b.seed >> (k * 3)) % 3) * S);
                for (int i = 0; i < len; i++) bl(hx, hy + i, i < S ? sk_md : sk_lt, 0.9, 9);
            }
        }
        // пелюстки: частина зривається безпосередньо з квітучих гілок, решта кружляє в потоці вітру
        for (int i = 0; i < 28; i++) {
            double x, y;
            if (i < 16 && !tw_canopy.empty()) {
                const auto& b = tw_canopy[(i * 5) % tw_canopy.size()];
                auto [ox, oy] = off(b.w);
                double dur = 7.0 + 3.0 * hashf(i * 23 + 5);
                double age = std::fmod(t + hashf(i * 41 + 9) * dur, dur);
                double vx = -(3.2 + 2.5 * hashf(i * 11 + 2)) * S;
                double vy = (4.2 + 3.0 * hashf(i * 7 + 1)) * S;
                x = b.x + ox + age * vx + std::sin(t * 1.6 + i * 1.3) * 2.2 * S;
                y = b.y + oy + b.r * 0.6 + age * vy + std::cos(t * 1.1 + i) * 1.0 * S;
            } else {
                double vy = (5 + 4 * hashf(i * 7 + 1)) * S, vx = -(2 + 3 * hashf(i * 11 + 2)) * S;
                double spanx = cols + 20, spany = rows + 10;
                x = std::fmod(hashf(i * 13 + 3) * spanx + t * vx, spanx); if (x < 0) x += spanx; x -= 10;
                y = std::fmod(hashf(i * 17 + 4) * spany + t * vy, spany) - 5;
                x += std::sin(t * (1.2 + hashf(i)) + i) * 2.5 * S;
            }
            RGB c = i % 3 ? (light ? hsl_rgb(340, 0.55, 0.82) : hsl_rgb(338, 0.45, 0.62)) : (light ? hsl_rgb(350, 0.7, 0.95) : hsl_rgb(348, 0.6, 0.84));
            int sz = (i % 4 == 0 ? 2 : 1) * S;
            bool flip = std::fmod(t * 2 + i * 0.37, 1.0) < 0.5;                     // пелюстка перевертається
            for (int dy = 0; dy < sz; dy++) for (int dx = 0; dx < (flip && sz > S ? S : sz); dx++) bl((int)x + dx, (int)y + dy, c, 0.9, 9);
        }
        // світлодіод навушників «дихає»
        {
            double pu = 0.5 + 0.5 * std::sin(t * 1.6);
            for (int dy = 0; dy < S; dy++) for (int dx = 0; dx < S; dx++)
                bl(tw_ledx + dx, tw_ledy + dy, ct_mix(C[14], {1, 1, 1}, 0.45 * pu), 1, 9);
        }
        (void)hor;
    }
    uint32_t tower_px(int x, int y, double dim) const {
        uint32_t v = tw_frame[(size_t)y * tw_w + x];
        if (dim > 0.999) return v;
        RGB c = ct_un(v);
        return ct_pk({c.r * dim, c.g * dim, c.b * dim});
    }

