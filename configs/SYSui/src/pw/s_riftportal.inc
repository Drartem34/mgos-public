    // ---- «Розлом» (riftportal): крупнопіксельний смугастий вихор (5 відтінків) і квадратні частинки ----
    struct RpPart { float fx, fy; int lv; };
    RpPart rp_pts[14] = {};
    float rp_cx[3] = {}, rp_cy[3] = {}, rp_breathe = 0.0f;
    uint32_t rp_pal[5] = {};
    void rift_prepare(double hue, double s, double dim) {
        // РІВНО 5 квантованих відтінків фіолетового від акценту (темний -> світло-бузковий), без білих ліній і glow
        double d_violet = std::fmod(270.0 - hue + 540.0, 360.0) - 180.0;
        double base_h = hue + d_violet * 0.72;
        // кожні ~1 с смуги ледь «дихають» (період ~1 с -> кутова частота ~6.0 рад/с)
        double br = std::sin(t * 6.0);
        rp_breathe = (float)(0.065 * br);
        static const double DK_L[5] = {0.11, 0.22, 0.36, 0.52, 0.69};
        static const double LT_L[5] = {0.54, 0.64, 0.74, 0.83, 0.91};
        static const double H_OFF[5] = {-8.0, -4.0, 0.0, 4.0, 8.0};
        static const double DK_S[5] = {0.62, 0.67, 0.70, 0.66, 0.58};
        static const double LT_S[5] = {0.55, 0.53, 0.50, 0.46, 0.42};
        for (int i = 0; i < 5; i++) {
            double hh = base_h + H_OFF[i] + (hue_lo + hue_hi) * 0.12;
            double ss = (light ? LT_S[i] : DK_S[i]) * (0.65 + 0.35 * s);
            double ll = (light ? LT_L[i] : DK_L[i]) + (light ? -0.010 : 0.012) * br;
            RGB c = hsl_rgb(hh, std::clamp(ss, 0.35, 0.80), std::clamp(ll, 0.05, 0.95));
            rp_pal[i] = ct_pk({c.r * dim, c.g * dim, c.b * dim});
        }
        // 3 центри спірального вихору, рознесені по екрану
        rp_cx[0] = (float)(-0.82 + 0.14 * std::cos(t * 0.23));
        rp_cy[0] = (float)(-0.22 + 0.14 * std::sin(t * 0.29));
        rp_cx[1] = (float)( 0.80 + 0.14 * std::sin(t * 0.26 + 1.4));
        rp_cy[1] = (float)( 0.24 + 0.14 * std::cos(t * 0.21 + 0.9));
        rp_cx[2] = (float)( 0.02 + 0.15 * std::sin(t * 0.31 + 2.5));
        rp_cy[2] = (float)( 0.04 + 0.15 * std::cos(t * 0.27 + 2.0));
        // крупні квадратні частинки (2×2 «пікселі»), що повільно піднімаються й згасають сходинками палітри
        for (int p = 0; p < 14; p++) {
            uint32_t ph = hash(p * 7919u + 0x91F7u);
            double dur = 5.0 + (ph & 255) / 255.0 * 2.6;
            double u = std::fmod(t + ((ph >> 8) & 1023) / 1024.0 * dur, dur) / dur;
            double lane = (p + 0.22 + ((ph >> 18) & 255) / 255.0 * 0.56) / 14.0;
            double x0 = 0.04 + lane * 0.90;
            double y0 = 0.24 + ((ph % 997) / 997.0) * 0.70;
            double sway = 0.015 * std::sin(t * 0.85 + p * 1.7);
            double fy = y0 - u * 0.46;
            int lv = (u < 0.10) ? 3 : (u < 0.55) ? 4 : (u < 0.82) ? 3 : (u < 0.94) ? 2 : 0;
            rp_pts[p] = {(float)(x0 + sway), (float)fy, lv};
        }
    }
    uint32_t rift_px(int x, int y, int cols, int rows, double bay) const {
        (void)bay;
        // крупний піксель: власна сітка 4×4 клітинки на один «піксель» порталу, без згладжування і дизеру
        const int B = 4;
        int bx = x / B, by = y / B;
        int bcols = std::max(1, (cols + B - 1) / B);
        int brows = std::max(1, (rows + B - 1) / B);
        double sc = 2.0 / std::max(1, brows);
        double px = (bx + 0.5 - bcols * 0.5) * sc;
        double py = (by + 0.5 - brows * 0.5) * sc;
        // початковий domain-warp для плавної течії смуг
        double wx0 = px + 0.18 * fsin(py * 2.0 + t * 0.38) + 0.10 * fcos(px * 1.6 - t * 0.29);
        double wy0 = py + 0.18 * fcos(px * 1.8 - t * 0.34) + 0.10 * fsin(py * 2.2 + t * 0.32);
        // закручування в полярних координатах довкола 3 незалежних центрів спіралі
        static const double SWIRL[3] = {5.8, -5.4, 5.0};
        static const double RAD[3] = {1.35, 1.35, 1.45};
        double wx = wx0, wy = wy0;
        for (int k = 0; k < 3; k++) {
            double dx = wx0 - rp_cx[k], dy = wy0 - rp_cy[k];
            double r = std::sqrt(dx * dx + dy * dy);
            double ang = fatan2(dy, dx);
            double twist = SWIRL[k] * std::exp(-r * RAD[k]);
            wx += (rp_cx[k] + r * fcos(ang + twist)) - wx0;
            wy += (rp_cy[k] + r * fsin(ang + twist)) - wy0;
        }
        // широкі спіральні смуги з рівномірною шириною сходинок (трикутно-синусна хвиля у спільній фазі)
        double phase = wx * 3.2 + wy * 2.3 - t * 0.72 + 0.45 * fsin(wx * 1.8 - wy * 2.0 + t * 0.48);
        double cyc = phase * 0.15915494309189535 + 0.25;
        cyc -= std::floor(cyc);
        double tri = 1.0 - std::fabs(2.0 * cyc - 1.0);
        double v = 0.65 * tri + 0.35 * (0.5 + 0.5 * fsin(phase)) + rp_breathe;
        // квантування рівно в 5 рівнів (0..4) — чіткі «сходинки» широких смуг
        int qi = std::clamp((int)std::floor(v * 5.0), 0, 4);
        // поверх — крупні квадратні частинки 2×2 «пікселі» (на тій самій сітці bx, by)
        for (int p = 0; p < 14; p++) {
            if (rp_pts[p].lv <= 0) continue;
            int pbx = (int)std::floor(rp_pts[p].fx * bcols);
            int pby = (int)std::floor(rp_pts[p].fy * brows);
            if ((bx == pbx || bx == pbx + 1) && (by == pby || by == pby + 1)) {
                qi = (qi >= rp_pts[p].lv) ? std::min(4, qi + 1) : rp_pts[p].lv;
                break;
            }
        }
        return rp_pal[qi];
    }

