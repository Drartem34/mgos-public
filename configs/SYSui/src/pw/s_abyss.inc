    // ---- «Біолюмінесценція» (abyss): океанська безодня, промені каустики, водорості та сяючі медузи ----
    std::vector<uint32_t> ab_frame;
    int ab_w = 0, ab_h = 0;
    void abyss_prepare(int cols, int rows, double hue, double s, double dim) {
        static const double BY[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
        auto bay = [&](int x, int y) { return (BY[y & 3][x & 3] + 0.5) / 16.0; };
        ab_w = cols; ab_h = rows;
        ab_frame.resize((size_t)cols * rows);
        double h_deep = hue + hue_lo - 16, h_surf = hue + hue_hi + 12;
        // 1. Фон безодні + сонячні/місячні промені каустики згори
        for (int y = 0; y < rows; y++) {
            double fy = (double)y / std::max(1, rows - 1);
            double depth = 1.0 - fy;
            for (int x = 0; x < cols; x++) {
                double b = bay(x, y);
                // діагональні промені води
                double rx = (x - y * 0.38) * 0.055;
                double ray = std::max(0.0, fsin(rx + t * 0.45) * 0.6 + fsin(rx * 2.3 - t * 0.7) * 0.4);
                double caus = std::pow(ray, 2.2) * std::pow(depth, 1.5) * 0.38;
                double lv = std::clamp(depth * 0.32 + caus + (b - 0.5) * 0.06, 0.0, 1.0);
                RGB c = hsl_rgb(h_deep + (h_surf - h_deep) * lv, std::clamp(s * (0.6 + 0.35 * lv), 0.25, 0.95),
                                light ? 0.94 - 0.55 * (1 - lv) : 0.025 + 0.38 * std::pow(lv, 1.25));
                ab_frame[(size_t)y * cols + x] = ct_pk({c.r * dim, c.g * dim, c.b * dim});
            }
        }
        auto blend = [&](int x, int y, RGB c, double a) {
            if (x < 0 || y < 0 || x >= cols || y >= rows || a <= 0) return;
            size_t p = (size_t)y * cols + x;
            RGB cur = ct_un(ab_frame[p]);
            RGB dst = {c.r * dim, c.g * dim, c.b * dim};
            ab_frame[p] = ct_pk(ct_mix(cur, dst, std::min(1.0, a)));
        };
        // 2. Водорості на дні, що плавно гойдаються течією, зі світними бруньками
        RGB kelp_dark = hsl_rgb(h_deep - 8, s * 0.5, light ? 0.42 : 0.05);
        RGB kelp_glow = hsl_rgb(hue + 35, 0.95, light ? 0.55 : 0.72);
        for (int k = 0; k < 18; k++) {
            uint32_t kh = hash(k * 131u + 29u);
            int bx = (int)((kh % 1000) / 1000.0 * cols);
            int kh_len = (int)(rows * (0.16 + 0.24 * ((kh >> 10) % 100) / 100.0));
            double ph = (kh >> 18) * 0.01;
            for (int dy = 0; dy < kh_len; dy++) {
                int y = rows - 1 - dy;
                double u = (double)dy / kh_len;
                int x = bx + (int)std::lround( std::sin(t * 1.1 + u * 3.5 + ph) * (1.5 + 4.5 * u) );
                int w = u < 0.7 ? 1 : 0;
                for (int dx = -w; dx <= w; dx++) blend(x + dx, y, kelp_dark, 0.85);
                if (dy % 7 == 4) {
                    double pulse = 0.5 + 0.5 * fsin(t * 2.0 + k + dy * 0.3);
                    blend(x + (dy % 2 ? 2 : -2), y, kelp_glow, 0.45 + 0.45 * pulse);
                }
            }
        }
        // 3. Сяючий планктон, що дрейфує у воді
        for (int i = 0; i < 45; i++) {
            uint32_t ph = hash(i * 977u + 7u);
            double px = std::fmod((ph % 1000) * 0.001 * cols + t * (1.2 + (ph % 7) * 0.3) + std::sin(t * 0.8 + i) * 4.0, (double)cols);
            double py = std::fmod(rows * 2.0 + ((ph >> 10) % 1000) * 0.001 * rows - t * (1.5 + (ph % 5) * 0.4), (double)rows);
            double tw = 0.4 + 0.6 * fsin(t * (1.5 + (i % 7) * 0.25) + i * 1.9);
            RGB spc = hsl_rgb(hue + ((i & 1) ? 32 : -18), 0.92, light ? 0.48 : 0.82);
            int ix = (int)px, iy = (int)py;
            blend(ix, iy, spc, tw);
            if (tw > 0.75) {
                blend(ix - 1, iy, spc, tw * 0.3); blend(ix + 1, iy, spc, tw * 0.3);
                blend(ix, iy - 1, spc, tw * 0.3); blend(ix, iy + 1, spc, tw * 0.3);
            }
        }
        // 4. П'ять біолюмінесцентних медуз із пульсуючими куполами та щупальцями
        for (int j = 0; j < 5; j++) {
            double jph = j * 1.37 + 0.5;
            double cycle = t * (1.9 + j * 0.15) + jph * 3.0;
            double pulse = std::sin(cycle);                     // скорочення купола
            double speed = 5.5 + j * 0.9;
            double span_y = rows + 50.0;
            double cy = rows + 25.0 - std::fmod(t * speed + j * span_y * 0.21 + std::max(0.0, pulse) * 2.2, span_y);
            double cx = cols * (0.14 + 0.18 * j) + std::sin(t * 0.45 + j * 2.1) * (cols * 0.06);
            double scale = (rows / 180.0) * (j % 2 == 0 ? 1.05 : 0.82);
            double rx = (9.5 - 1.8 * pulse) * scale;
            double ry = (6.8 + 1.4 * pulse) * scale;
            double jhue = hue + (j % 3 == 0 ? 0 : j % 3 == 1 ? 34 : -24);
            RGB c_rim = hsl_rgb(jhue + 15, 0.95, light ? 0.45 : 0.86);
            RGB c_body = hsl_rgb(jhue, 0.88, light ? 0.58 : 0.58);
            RGB c_core = hsl_rgb(jhue + 42, 0.95, light ? 0.40 : 0.92);
            // м'який ореол навколо медузи
            int hr = (int)(rx * 1.9);
            for (int dy = -hr; dy <= hr; dy++)
                for (int dx = -hr; dx <= hr; dx++) {
                    double d = std::hypot(dx, dy) / std::max(1.0, hr * 1.0);
                    if (d < 1.0) blend((int)cx + dx, (int)cy + dy, c_body, (1 - d) * (1 - d) * 0.22);
                }
            // щупальця (7 штук), що хвилясто тягнуться знизу купола
            int n_tent = 7;
            int t_len = (int)((16.0 + 4.0 * (j % 2)) * scale);
            for (int ti = 0; ti < n_tent; ti++) {
                double tx0 = cx + (ti - (n_tent - 1) * 0.5) * (rx * 0.24);
                for (int s_step = 0; s_step < t_len; s_step++) {
                    double u = (double)s_step / std::max(1, t_len);
                    double sway = std::sin(cycle - u * 4.2 + ti * 0.7) * (1.2 + 3.5 * u) * scale;
                    int tx = (int)std::lround(tx0 + sway);
                    int ty = (int)std::lround(cy + ry * 0.25 + s_step);
                    RGB tc = (ti == 3 || s_step % 3 == 0) ? c_core : c_rim;
                    blend(tx, ty, tc, (1.0 - u * 0.78) * 0.85);
                }
            }
            // купол медузи (сплюснута півсфера з фестончастим краєм)
            int irx = (int)std::ceil(rx + 2), iry = (int)std::ceil(ry + 2);
            for (int dy = -iry; dy <= (int)(ry * 0.45); dy++)
                for (int dx = -irx; dx <= irx; dx++) {
                    double nx = dx / std::max(0.5, rx), ny = dy / std::max(0.5, ry);
                    double skirt = 0.22 + 0.10 * std::cos(nx * 9.0 + cycle);
                    if (ny > skirt) continue;
                    double d2 = nx * nx + ny * ny;
                    if (d2 > 1.0) continue;
                    double d = std::sqrt(d2);
                    bool is_rim = d > 0.78 || ny > skirt - 0.12;
                    bool is_core = std::hypot(nx * 1.4, ny + 0.2) < 0.42;
                    RGB col = is_core ? c_core : is_rim ? c_rim : c_body;
                    double alpha = is_rim ? 0.95 : is_core ? 0.88 : 0.45 + 0.35 * d;
                    blend((int)cx + dx, (int)cy + dy, col, alpha);
                }
        }
    }
    uint32_t abyss_px(int x, int y) const {
        return ab_frame[(size_t)y * ab_w + x];
    }

