    // ---- «Бублик» (torus) і «Вузол» (knot): обертовий 3D піксельний об'єкт по центру ----
    // Обидва — трубка радіуса tr_r уздовж замкненої кривої (коло для тора, трилисник для вузла).
    // Крива + ортонормальна рамка (паралельне перенесення) рахуються раз; щокадру рамку обертаємо
    // (по 9 множень на точку кривої), а точки поверхні — лінійні комбінації в просторі камери,
    // проєкція з перспективою і z-буфер (сплатинг з запасом щільності ~1.5 точки/клітинку — без дір).
    // Освітлення: дифуз + блік + контурне світло, туман за глибиною; тло — м'яке світіння і тінь
    // (розмита маска на півроздільності, тінь зсунута від світла). Дизер Байєра, палітра з акценту.
    struct TrNode { float c[3], a[3], b[3]; };
    std::vector<TrNode> tr_curve;
    int tr_kind = -1;
    float tr_r = 0.4f, tr_len = 6.28f;
    int tr_w = 0, tr_h = 0;
    std::vector<float> tr_z, tr_v, tr_m, tr_g, tr_s, tr_tmp;
    std::vector<uint32_t> tr_frame;
    static constexpr int TR_NL = 12, TR_NB = 8;
    uint32_t tr_pal[TR_NL] = {}, tr_bg[TR_NB] = {};
    void tr_build(int kind) {
        tr_kind = kind;
        const int N = 720;
        tr_curve.assign(N, {});
        auto C = [&](double u, double* p) {
            if (kind == 0) { p[0] = std::cos(u); p[1] = std::sin(u); p[2] = 0; return; }
            // трилисник: (sin u + 2 sin 2u, cos u − 2 cos 2u, −sin 3u) / 3
            p[0] = (std::sin(u) + 2 * std::sin(2 * u)) / 3.0;
            p[1] = (std::cos(u) - 2 * std::cos(2 * u)) / 3.0;
            p[2] = -std::sin(3 * u) * 0.42;
        };
        tr_r = kind == 0 ? 0.36f : 0.17f;
        double len = 0, pp[3], p0[3];
        C(0, p0);
        double prev[3] = {p0[0], p0[1], p0[2]};
        double a[3] = {0, 0, 1};
        for (int i = 0; i < N; i++) {
            double u = 6.283185307179586 * i / N;
            double p[3], q[3];
            C(u, p); C(u + 1e-3, q);
            double T[3] = {q[0] - p[0], q[1] - p[1], q[2] - p[2]};
            double tl = std::sqrt(T[0] * T[0] + T[1] * T[1] + T[2] * T[2]); T[0] /= tl; T[1] /= tl; T[2] /= tl;
            if (i == 0) { a[0] = -p[0]; a[1] = -p[1]; a[2] = 0.3; }
            // паралельне перенесення: прибираємо з a складову вздовж T
            double d = a[0] * T[0] + a[1] * T[1] + a[2] * T[2];
            a[0] -= d * T[0]; a[1] -= d * T[1]; a[2] -= d * T[2];
            double al = std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]); a[0] /= al; a[1] /= al; a[2] /= al;
            double b[3] = {T[1] * a[2] - T[2] * a[1], T[2] * a[0] - T[0] * a[2], T[0] * a[1] - T[1] * a[0]};
            TrNode& n = tr_curve[i];
            for (int k = 0; k < 3; k++) { n.c[k] = (float)p[k]; n.a[k] = (float)a[k]; n.b[k] = (float)b[k]; }
            len += std::sqrt((p[0] - prev[0]) * (p[0] - prev[0]) + (p[1] - prev[1]) * (p[1] - prev[1]) + (p[2] - prev[2]) * (p[2] - prev[2]));
            prev[0] = p[0]; prev[1] = p[1]; prev[2] = p[2];
        }
        (void)pp;
        tr_len = (float)len;
    }
    // коробкове розмиття радіуса r (рядки, потім стовпці), ковзна сума
    void tr_blur(std::vector<float>& a, int w, int h, int r) {
        if (r < 1) return;
        tr_tmp.resize((size_t)w * h);
        float k = 1.0f / (2 * r + 1);
        for (int y = 0; y < h; y++) {
            const float* s = &a[(size_t)y * w]; float* o = &tr_tmp[(size_t)y * w];
            float acc = 0;
            for (int i = -r; i <= r; i++) acc += s[std::clamp(i, 0, w - 1)];
            for (int x = 0; x < w; x++) {
                o[x] = acc * k;
                acc += s[std::min(x + r + 1, w - 1)] - s[std::max(x - r, 0)];
            }
        }
        for (int x = 0; x < w; x++) {
            float acc = 0;
            for (int i = -r; i <= r; i++) acc += tr_tmp[(size_t)std::clamp(i, 0, h - 1) * w + x];
            for (int y = 0; y < h; y++) {
                a[(size_t)y * w + x] = acc * k;
                acc += tr_tmp[(size_t)std::min(y + r + 1, h - 1) * w + x] - tr_tmp[(size_t)std::max(y - r, 0) * w + x];
            }
        }
    }
    void torus_prepare(int cols, int rows, double hue, double s, double dim, int kind) {
        if (tr_kind != kind || tr_curve.empty()) tr_build(kind);
        size_t n = (size_t)cols * rows;
        int hw = (cols + 1) / 2, hh = (rows + 1) / 2;
        if (tr_w != cols || tr_h != rows) {
            tr_w = cols; tr_h = rows;
            tr_z.assign(n, 0); tr_v.assign(n, 0); tr_frame.assign(n, 0);
            tr_m.assign((size_t)hw * hh, 0); tr_g.assign((size_t)hw * hh, 0); tr_s.assign((size_t)hw * hh, 0);
        }
        // ---- палітри ----
        double hc = hue + (hue_lo + hue_hi) * 0.1;
        for (int i = 0; i < TR_NL; i++) {
            double k = (double)i / (TR_NL - 1);                       // 0 — тінь, 1 — блік
            double hh2 = hc + (hue_lo - hc + hue) * 0.0 + (k - 0.5) * (hue_hi - hue_lo) * 0.9;
            RGB c;
            if (!light) c = hsl_rgb(hh2, std::clamp(s * (1.0 - 0.45 * k * k * k), 0.25, 0.95), 0.06 + 0.66 * std::pow(k, 1.1) + 0.18 * k * k * k * k);
            else c = hsl_rgb(hh2, std::clamp(s * (0.95 - 0.35 * k * k), 0.3, 0.95), 0.20 + 0.62 * k + 0.12 * k * k * k * k);
            tr_pal[i] = ct_pk({std::min(1.0, c.r) * dim, std::min(1.0, c.g) * dim, std::min(1.0, c.b) * dim});
        }
        for (int i = 0; i < TR_NB; i++) {
            double k = (double)i / (TR_NB - 1);                       // 0 — глибока тінь, 1 — найсильніше світіння
            RGB c;
            if (!light) c = hsl_rgb(hc + (k - 0.3) * 10, std::clamp(s * (0.55 + 0.35 * k), 0.2, 0.9), 0.025 + 0.20 * k * k + 0.03 * k);
            else c = hsl_rgb(hc - (k - 0.3) * 8, std::clamp(s * (0.35 + 0.35 * k), 0.15, 0.85), 0.80 + 0.12 * std::min(1.0, k * 3) - 0.0 * k);
            tr_bg[i] = ct_pk({c.r * dim, c.g * dim, c.b * dim});
        }
        // ---- обертання ----
        // повноцінне «кувиркання»: безперервне обертання навколо горизонтальної X, вертикальної Y і повільно Z
        // з несинхронними швидкостями (рад/с); кути ростуть лінійно — жодних стрибків. Світло нерухоме (у просторі камери).
        double ax, ay, az;
        if (kind == 0) { ax = 0.9 + t * 0.50; ay = 0.3 + t * 0.37; az = t * 0.21; }
        else { ax = 0.6 + t * 0.43; ay = 1.1 + t * 0.31; az = t * 0.19; }
        double cX = std::cos(ax), sX = std::sin(ax), cY = std::cos(ay), sY = std::sin(ay), cZ = std::cos(az), sZ = std::sin(az);
        // M = Rx · Ry · Rz
        double M[9] = {cY * cZ, -cY * sZ, sY,
                       sX * sY * cZ + cX * sZ, -sX * sY * sZ + cX * cZ, -sX * cY,
                       -cX * sY * cZ + sX * sZ, cX * sY * sZ + sX * cZ, cX * cY};
        double R = rows * (kind == 0 ? 0.25 : 0.34);                  // масштаб об'єкта в клітинках
        double D = 4.2;                                               // відстань камери (в одиницях об'єкта)
        double f = R * D;
        double ocx = cols * 0.5, ocy = rows * (0.49 + 0.012 * std::sin(t * 0.6));
        // світло зверху-зліва, трохи спереду (камера дивиться вздовж +z)
        double Lx = -0.52, Ly = -0.62, Lz = -0.58;
        { double l = std::sqrt(Lx * Lx + Ly * Ly + Lz * Lz); Lx /= l; Ly /= l; Lz /= l; }
        double Hx = Lx, Hy = Ly, Hz = Lz - 1; { double l = std::sqrt(Hx * Hx + Hy * Hy + Hz * Hz); Hx /= l; Hy /= l; Hz /= l; }
        // ---- сплатинг ----
        std::fill(tr_z.begin(), tr_z.end(), 1e9f);
        double scl = R * D / (D - 1.0);                               // найбільше збільшення (ближній край)
        int NU = std::clamp((int)(tr_len * scl * 1.15), 64, 4000);
        int NV = std::clamp((int)(6.283 * tr_r * scl * 1.2) + 8, 16, 800);
        static thread_local std::vector<float> cv, sv;
        if ((int)cv.size() != NV) { cv.resize(NV); sv.resize(NV); for (int j = 0; j < NV; j++) { cv[j] = (float)std::cos(6.283185307 * j / NV); sv[j] = (float)std::sin(6.283185307 * j / NV); } }
        int NC = (int)tr_curve.size();
        float rr = tr_r;
        float spin = (float)(t * 0.6);                                // «бігуча» смуга вздовж трубки
        for (int i = 0; i < NU; i++) {
            double fu = (double)i * NC / NU;
            int i0 = (int)fu; double w1 = fu - i0; int i1 = (i0 + 1) % NC;
            const TrNode& n0 = tr_curve[i0]; const TrNode& n1 = tr_curve[i1];
            double c[3], a[3], b[3];
            for (int k = 0; k < 3; k++) { c[k] = n0.c[k] + (n1.c[k] - n0.c[k]) * w1; a[k] = n0.a[k] + (n1.a[k] - n0.a[k]) * w1; b[k] = n0.b[k] + (n1.b[k] - n0.b[k]) * w1; }
            float C3[3], A3[3], B3[3];
            for (int k = 0; k < 3; k++) {
                C3[k] = (float)(M[k * 3] * c[0] + M[k * 3 + 1] * c[1] + M[k * 3 + 2] * c[2]);
                A3[k] = (float)(M[k * 3] * a[0] + M[k * 3 + 1] * a[1] + M[k * 3 + 2] * a[2]);
                B3[k] = (float)(M[k * 3] * b[0] + M[k * 3 + 1] * b[1] + M[k * 3 + 2] * b[2]);
            }
            double uu = 6.283185307 * i / NU;
            // ледь помітні смуги вздовж трубки — щоб обертання тора навколо осі було видно
            float band = (float)(kind == 0 ? 0.06 * fsin(uu * 12 + spin) : 0.05 * fsin(uu * 18 - spin));
            for (int j = 0; j < NV; j++) {
                float nx = cv[j] * A3[0] + sv[j] * B3[0], ny = cv[j] * A3[1] + sv[j] * B3[1], nz = cv[j] * A3[2] + sv[j] * B3[2];
                float pz = C3[2] + rr * nz;
                // відкидаємо звернені від камери точки (перспектива: вектор до камери ≈ (−p) з камерою в −D)
                float px = C3[0] + rr * nx, py = C3[1] + rr * ny;
                if (nx * px + ny * py + nz * (pz + (float)D) > 0.02f) continue;
                float iz = (float)(f / (D + pz));
                int sx = (int)(ocx + px * iz), sy = (int)(ocy + py * iz);
                if ((unsigned)sx >= (unsigned)cols || (unsigned)sy >= (unsigned)rows) continue;
                size_t p = (size_t)sy * cols + sx;
                if (pz >= tr_z[p]) continue;
                tr_z[p] = pz;
                float dif = std::max(0.0f, (nx * (float)Lx + ny * (float)Ly + nz * (float)Lz));
                float sp = std::max(0.0f, (nx * (float)Hx + ny * (float)Hy + nz * (float)Hz));
                sp *= sp; sp *= sp; sp *= sp; sp *= sp; sp *= sp;              // ^32
                float fill = std::max(0.0f, nx * 0.55f + ny * 0.62f - nz * 0.2f);     // слабке відбите світло знизу-справа
                float rim = 1.0f + nz; rim = rim * rim * 0.5f;                  // контурне світло (nz≈−1 — до камери)
                float fog = 1.0f - 0.22f * (pz + 1.0f);                         // далі — темніше
                float v = (0.07f + 0.17f * fill + 0.66f * dif + 0.12f * (1 - rim) * 0.0f + 0.22f * rim * (0.5f + 0.5f * (float)light) ) * fog + band + 0.55f * sp;
                tr_v[p] = std::clamp(v, 0.0f, 1.0f);
            }
        }
        // латання одиночних дірок сплатингу: порожня клітинка між двома зайнятими сусідами (по горизонталі/вертикалі)
        for (int y = 1; y + 1 < rows; y++) for (int x = 1; x + 1 < cols; x++) {
            size_t p = (size_t)y * cols + x;
            if (tr_z[p] < 1e8f) continue;
            size_t a = 0, b = 0;
            if (tr_z[p - 1] < 1e8f && tr_z[p + 1] < 1e8f) { a = p - 1; b = p + 1; }
            else if (tr_z[p - cols] < 1e8f && tr_z[p + cols] < 1e8f) { a = p - cols; b = p + cols; }
            else continue;
            if (std::fabs(tr_z[a] - tr_z[b]) > tr_r) continue;          // різні гілки трубки — справжній проміжок
            tr_z[p] = 0.5f * (tr_z[a] + tr_z[b]); tr_v[p] = 0.5f * (tr_v[a] + tr_v[b]);
        }
        // ---- маска на півроздільності -> світіння і тінь ----
        std::fill(tr_m.begin(), tr_m.end(), 0.0f);
        for (int y = 0; y < rows; y++) for (int x = 0; x < cols; x++)
            if (tr_z[(size_t)y * cols + x] < 1e8f) tr_m[(size_t)(y >> 1) * hw + (x >> 1)] += 0.25f;
        tr_g = tr_m; tr_s = tr_m;
        int rg = std::max(2, (int)(R * 0.16)), rs = std::max(1, (int)(R * 0.07));
        tr_blur(tr_g, hw, hh, rg); tr_blur(tr_g, hw, hh, rg);
        tr_blur(tr_s, hw, hh, rs); tr_blur(tr_s, hw, hh, rs);
        int shx = (int)std::lround(R * 0.20), shy = (int)std::lround(R * 0.24);   // тінь зсунута від світла (у півклітинках)
        double pulse = 0.85 + 0.15 * std::sin(t * 0.9);
        // ---- кадр ----
        static const double BY[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
        double inv = 1.0 / std::max(1, rows);
        for (int y = 0; y < rows; y++) {
            uint32_t* o = &tr_frame[(size_t)y * cols];
            for (int x = 0; x < cols; x++) {
                double bay = (BY[y & 3][x & 3] + 0.5) / 16.0 - 0.5;
                size_t p = (size_t)y * cols + x;
                if (tr_z[p] < 1e8f) {
                    int q = (int)std::floor(tr_v[p] * (TR_NL - 1) + 0.5 + bay);
                    o[x] = tr_pal[std::clamp(q, 0, TR_NL - 1)];
                    continue;
                }
                // тло: білінійна вибірка півроздільних світіння і тіні
                double gx = x * 0.5 - 0.25, gy = y * 0.5 - 0.25;
                int x0 = std::clamp((int)gx, 0, hw - 1), y0 = std::clamp((int)gy, 0, hh - 1);
                int x1 = std::min(x0 + 1, hw - 1), y1 = std::min(y0 + 1, hh - 1);
                double fx = std::clamp(gx - x0, 0.0, 1.0), fy = std::clamp(gy - y0, 0.0, 1.0);
                auto bil = [&](const std::vector<float>& a, int ox, int oy) {
                    int ax0 = std::clamp(x0 - ox, 0, hw - 1), ax1 = std::clamp(x1 - ox, 0, hw - 1);
                    int ay0 = std::clamp(y0 - oy, 0, hh - 1), ay1 = std::clamp(y1 - oy, 0, hh - 1);
                    double t0 = a[(size_t)ay0 * hw + ax0] * (1 - fx) + a[(size_t)ay0 * hw + ax1] * fx;
                    double t1 = a[(size_t)ay1 * hw + ax0] * (1 - fx) + a[(size_t)ay1 * hw + ax1] * fx;
                    return t0 * (1 - fy) + t1 * fy;
                };
                double g = bil(tr_g, 0, 0) * (1.0 - 0.8 * bil(tr_s, 0, 0)), sh = bil(tr_s, shx, shy);   // світіння — лише назовні (не в отворі)
                // тонкий темний контур навколо силуету (темна тема) — чітко видно отвір і перехрестя
                if (!light && ((x > 0 && tr_z[p - 1] < 1e8f) || (x + 1 < cols && tr_z[p + 1] < 1e8f) ||
                               (y > 0 && tr_z[p - cols] < 1e8f) || (y + 1 < rows && tr_z[p + cols] < 1e8f))) { o[x] = tr_bg[0]; continue; }
                double dx = (x - ocx) * inv, dy = (y - ocy) * inv;
                double vig = std::max(0.0, 1.0 - std::sqrt(dx * dx + dy * dy) * 0.9);
                double bv = 0.16 + 0.16 * vig + 1.25 * g * pulse - 0.30 * sh;
                int q = (int)std::floor(bv * (TR_NB - 1) + 0.5 + bay);
                o[x] = tr_bg[std::clamp(q, 0, TR_NB - 1)];
            }
        }
    }
    uint32_t torus_px(int x, int y) const { return tr_frame[(size_t)y * tr_w + x]; }

