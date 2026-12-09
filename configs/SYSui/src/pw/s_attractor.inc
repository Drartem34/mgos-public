    // ---- «Дивний атрактор» (attractor): 3D хаотичний атрактор Лоренца з кометними шлейфами ----
    std::vector<uint32_t> at_frame;
    int at_w = 0, at_h = 0;
    void attractor_prepare(int cols, int rows, double hue, double s, double dim) {
        at_w = cols; at_h = rows;
        at_frame.resize((size_t)cols * rows);
        RGB bg = hsl_rgb(hue + hue_lo - 12, s * 0.45, light ? 0.94 : 0.03);
        RGB grid_c = hsl_rgb(hue, s * 0.5, light ? 0.84 : 0.08);
        uint32_t bg_pk = ct_pk({bg.r * dim, bg.g * dim, bg.b * dim});
        uint32_t gr_pk = ct_pk({grid_c.r * dim, grid_c.g * dim, grid_c.b * dim});
        int cx = cols / 2, cy = rows / 2;
        double r_hud = std::min(cols, rows) * 0.42;
        // 1. Фон із делікатною радарною сіткою та прицільними мітками
        for (int y = 0; y < rows; y++)
            for (int x = 0; x < cols; x++) {
                bool grid = (x % 16 == 0 && y % 4 == 0) || (y % 16 == 0 && x % 4 == 0);
                double d = std::hypot(x - cx, y - cy);
                if (std::fabs(d - r_hud) < 0.6 && ((x + y) & 1)) grid = true;
                at_frame[(size_t)y * cols + x] = grid ? gr_pk : bg_pk;
            }
        auto add_px = [&](int x, int y, RGB c, double a) {
            if (x < 0 || y < 0 || x >= cols || y >= rows || a <= 0) return;
            size_t p = (size_t)y * cols + x;
            RGB cur = ct_un(at_frame[p]);
            RGB dst = {c.r * dim, c.g * dim, c.b * dim};
            if (light) {
                at_frame[p] = ct_pk(ct_mix(cur, dst, std::min(1.0, a)));
            } else {
                // адитивне світіння фосфору в темній темі
                at_frame[p] = ct_pk({std::min(1.0, cur.r + dst.r * a),
                                     std::min(1.0, cur.g + dst.g * a),
                                     std::min(1.0, cur.b + dst.b * a)});
            }
        };
        // 2. Інтегруємо 75 потоків на 3D-атракторі Лоренца (dx=10(y-x), dy=x(28-z)-y, dz=xy-8/3z)
        double ang_y = t * 0.28, ang_x = 0.35 * std::sin(t * 0.17);
        double cy_a = std::cos(ang_y), sy_a = std::sin(ang_y);
        double cx_a = std::cos(ang_x), sx_a = std::sin(ang_x);
        double scale = std::min((double)cols, rows * 1.45) * 0.021;
        for (int k = 0; k < 75; k++) {
            // детермінована початкова точка + фазовий зсув уздовж траєкторії
            double lx = 0.1 + 12.0 * std::sin(k * 1.73), ly = 0.1 + 12.0 * std::cos(k * 2.19), lz = 25.0 + 8.0 * std::sin(k * 0.91);
            int warmup = 90 + (int)(std::fmod(t * 28.0 + k * 19.3, 180.0));
            const double dt = 0.0065;
            for (int s_i = 0; s_i < warmup; s_i++) {
                double dx = 10.0 * (ly - lx), dy = lx * (28.0 - lz) - ly, dz = lx * ly - (8.0 / 3.0) * lz;
                lx += dx * dt; ly += dy * dt; lz += dz * dt;
            }
            // малюємо кометний шлейф із 42 кроків
            const int TAIL = 42;
            double px0 = -1e9, py0 = -1e9;
            for (int s_i = 0; s_i < TAIL; s_i++) {
                double dx = 10.0 * (ly - lx), dy = lx * (28.0 - lz) - ly, dz = lx * ly - (8.0 / 3.0) * lz;
                lx += dx * dt; ly += dy * dt; lz += dz * dt;
                double cz = lz - 25.0;
                // 3D-обертання
                double rx = lx * cy_a + cz * sy_a;
                double rz = -lx * sy_a + cz * cy_a;
                double ry = ly * cx_a - rz * sx_a;
                double rz2 = ly * sx_a + rz * cx_a;
                double persp = 1.0 / (1.0 + rz2 * 0.012);
                double sx = cx + rx * scale * persp * 1.25;
                double sy = cy + ry * scale * persp * 0.95;
                double u = (double)s_i / (TAIL - 1);          // 0 — хвіст, 1 — голова комети
                double h_pt = hue + (k % 3 == 0 ? 0 : k % 3 == 1 ? 30 : -22) + u * 18.0;
                RGB col = hsl_rgb(h_pt, u > 0.88 ? 0.55 : std::max(s, 0.78),
                                  light ? 0.35 + 0.25 * (1 - u) : 0.42 + 0.52 * std::pow(u, 1.6));
                double alpha = std::pow(u, 1.5) * (light ? 0.75 : 0.62);
                int ix = (int)std::lround(sx), iy = (int)std::lround(sy);
                add_px(ix, iy, col, alpha);
                if (px0 > -1e8 && std::hypot(sx - px0, sy - py0) > 1.2) {
                    add_px((int)std::lround((sx + px0) * 0.5), (int)std::lround((sy + py0) * 0.5), col, alpha * 0.7);
                }
                if (s_i == TAIL - 1) {
                    add_px(ix - 1, iy, col, 0.25); add_px(ix + 1, iy, col, 0.25);
                    add_px(ix, iy - 1, col, 0.25); add_px(ix, iy + 1, col, 0.25);
                }
                px0 = sx; py0 = sy;
            }
        }
    }
    uint32_t attractor_px(int x, int y) const {
        return at_frame[(size_t)y * at_w + x];
    }

