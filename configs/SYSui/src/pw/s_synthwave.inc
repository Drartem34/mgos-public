    // ---- «Ретровейв» (synthwave): 3D-перспектива, каркасні гори, лазерне шосе та планета з кільцем ----
    std::vector<int> sw_m1, sw_m2;
    uint32_t sw_sky[10] = {}, sw_grid_c = 0, sw_road_c = 0, sw_mtn_c1 = 0, sw_mtn_c2 = 0;
    void synth_prepare(int cols, int rows, double hue, double s, double dim) {
        double h0 = hue + hue_lo - 15, h1 = hue + hue_hi + 22;
        for (int i = 0; i < 10; i++) {
            double k = i / 9.0;
            RGB c = hsl_rgb(h0 + (h1 - h0) * k, std::clamp(s * (0.55 + 0.4 * k), 0.2, 1.0),
                            light ? 0.95 - 0.42 * std::pow(k, 1.2) : 0.03 + 0.46 * std::pow(k, 1.5));
            sw_sky[i] = ct_pk({c.r * dim, c.g * dim, c.b * dim});
        }
        RGB gc = hsl_rgb(hue + 28, 0.95, light ? 0.38 : 0.68);
        RGB rc = hsl_rgb(hue - 18, 0.92, light ? 0.42 : 0.62);
        RGB m1 = hsl_rgb(hue + 10, std::max(s, 0.65), light ? 0.45 : 0.56);
        RGB m2 = hsl_rgb(hue - 12, std::max(s, 0.55), light ? 0.62 : 0.36);
        sw_grid_c = ct_pk({gc.r * dim, gc.g * dim, gc.b * dim});
        sw_road_c = ct_pk({rc.r * dim, rc.g * dim, rc.b * dim});
        sw_mtn_c1 = ct_pk({m1.r * dim, m1.g * dim, m1.b * dim});
        sw_mtn_c2 = ct_pk({m2.r * dim, m2.g * dim, m2.b * dim});
        int hor = (int)(rows * 0.50);
        sw_m1.resize(cols); sw_m2.resize(cols);
        for (int x = 0; x < cols; x++) {
            double fx = (double)x / std::max(1, cols - 1);
            double flank = std::clamp((std::fabs(fx - 0.5) - 0.08) / 0.42, 0.0, 1.0);
            double w1 = 0.55 + 0.3 * std::sin(x * 0.075 + t * 0.25) + 0.2 * std::sin(x * 0.19 - t * 0.15);
            double w2 = 0.5 + 0.35 * std::sin(x * 0.045 - t * 0.12 + 2.1) + 0.2 * std::cos(x * 0.13);
            sw_m1[x] = hor - (int)std::lround(rows * 0.22 * flank * w1);
            sw_m2[x] = hor - (int)std::lround(rows * 0.14 * std::pow(flank, 0.7) * w2);
        }
    }
    uint32_t synth_px(int x, int y, int cols, int rows, double bay, double hue, double s, double dim) const {
        auto pk = [&](RGB c) { return ct_pk({c.r * dim, c.g * dim, c.b * dim}); };
        int hor = (int)(rows * 0.50);
        // --- 3D-земля та неонова сітка нижче горизонту ---
        if (y >= hor) {
            double p = (double)(y - hor + 1) / std::max(1, rows - hor);
            double z = 1.6 / (p + 0.035) + t * 3.6;
            double wx = (x + 0.5 - cols * 0.5) / (rows * 0.42 * (p + 0.035));
            RGB bg = hsl_rgb(hue + hue_lo - 10, s * 0.55, light ? 0.90 - 0.25 * p : 0.025 + 0.06 * (1 - p));
            // бічні каньйони: рельєф підіймає лінії сітки
            double canyon = std::max(0.0, std::fabs(wx) - 1.25);
            double z_mod = z + canyon * 0.9 * fsin(wx * 1.4 + z * 0.5);
            double gx = std::fabs(wx - std::round(wx));
            double gz = std::fabs(z_mod - std::round(z_mod));
            double line_w = 0.045 + 0.04 * (1 - p);
            // центральна магістраль: подвійні рейки та пунктир посередині
            if (std::fabs(std::fabs(wx) - 1.22) < line_w * 1.4) return sw_road_c;
            if (std::fabs(wx) < 0.06 && std::fmod(z * 0.5, 1.0) < 0.45) return sw_grid_c;
            if (gx < line_w || gz < line_w * 1.2) {
                double pulse = 0.65 + 0.35 * fsin(z * 0.5 - t * 4.2);
                RGB lc = ct_un(canyon > 0.01 ? sw_mtn_c1 : sw_grid_c);
                return ct_pk(ct_mix(bg, lc, std::clamp(pulse * (0.4 + 0.6 * p), 0.0, 1.0)));
            }
            // неонове сяйво самого обрію
            if (y <= hor + 1) return sw_road_c;
            return pk(bg);
        }
        // --- каркасні гори над обрієм (два шари з діагональною полігональною сіткою) ---
        if (y >= sw_m1[x]) {
            int top = sw_m1[x];
            RGB body = hsl_rgb(hue - 12, s * 0.5, light ? 0.80 : 0.055);
            if (y <= top + 1) return sw_mtn_c1;
            int d1 = (x + y - top) % 7, d2 = (x - (y - top) + 700) % 9;
            if (d1 == 0 || d2 == 0 || (y - top) % 5 == 0) return ct_pk(ct_mix(body, ct_un(sw_mtn_c1), 0.65));
            return pk(body);
        }
        if (y >= sw_m2[x]) {
            int top = sw_m2[x];
            RGB body = hsl_rgb(hue - 5, s * 0.45, light ? 0.86 : 0.085);
            if (y == top) return sw_mtn_c2;
            if ((x + y) % 8 == 0 || (y - top) % 6 == 0) return ct_pk(ct_mix(body, ct_un(sw_mtn_c2), 0.5));
            return pk(body);
        }
        // --- небо + ретро-планета з орбітальним кільцем ---
        double fy = (double)y / std::max(1, hor);
        double band = std::pow(fy, 1.35) * 9.0;
        int bi = std::clamp((int)band + (bay < band - (int)band ? 1 : 0), 0, 9);
        uint32_t sky_px = sw_sky[bi];
        double scx = cols * 0.5, scy = hor * 0.52, sr = rows * 0.21;
        double dx = x + 0.5 - scx, dy = y + 0.5 - scy;
        double dist = std::sqrt(dx * dx + dy * dy);
        // орбітальне кільце (нахилений еліпс): передня дуга перекриває планету
        double rx = dx * 0.96 - dy * 0.26, ry = (dx * 0.26 + dy * 0.96) * 4.2;
        double rd = std::sqrt(rx * rx + ry * ry);
        bool in_ring = rd > sr * 1.22 && rd < sr * 1.88;
        bool ring_front = in_ring && ry > 0;
        if (ring_front) {
            double ru = (rd - sr * 1.22) / (sr * 0.66);
            if (std::fmod(ru * 4.0, 1.0) < 0.72)
                return pk(hsl_rgb(hue + 32, 0.9, light ? 0.48 : 0.78));
        }
        if (dist < sr) {
            double o = (dy + sr) / (2 * sr);
            // смуги ретро-сонця + меридіани каркасної сфери
            bool gap = o > 0.46 && std::fmod(std::fmod(y - scy - t * 1.8, 4.5) + 4.5, 4.5) < (o - 0.42) * 4.2;
            if (!gap) {
                double z_sph = std::sqrt(std::max(0.0, sr * sr - dx * dx - dy * dy));
                double lon = fatan2(dx, z_sph) + t * 0.28, lat = fatan2(dy, std::hypot(dx, z_sph));
                bool wire = std::fabs(fsin(lon * 5.0)) > 0.95 || std::fabs(fsin(lat * 6.0)) > 0.95;
                RGB c1 = hsl_rgb(hue + 38, 0.95, light ? 0.65 : 0.88);
                RGB c2 = hsl_rgb(hue - 10, 0.90, light ? 0.42 : 0.54);
                RGB pc = ct_mix(c1, c2, std::clamp(o, 0.0, 1.0));
                if (wire) pc = ct_mix(pc, {1, 1, 1}, 0.45);
                return pk(pc);
            }
        }
        if (in_ring && !ring_front) {
            double ru = (rd - sr * 1.22) / (sr * 0.66);
            if (std::fmod(ru * 4.0, 1.0) < 0.72)
                return pk(hsl_rgb(hue + 22, 0.75, light ? 0.58 : 0.58));
        }
        // зорі у верхній частині неба
        if (!light && fy < 0.65) {
            uint32_t hs = hash(x * 73856093u ^ y * 19349663u ^ 0x5177u);
            if ((hs & 511) < 4) {
                double tw = 0.5 + 0.5 * fsin(t * (0.7 + (hs >> 9) % 15 * 0.1) + (hs >> 15));
                if (tw > 0.35) return pk(hsl_rgb(hue + 25, 0.4, 0.65 + 0.3 * tw));
            }
        }
        return sky_px;
    }

