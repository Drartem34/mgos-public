    // ---- «Хмари» — псевдо-3D політ камери над/крізь хмарні шари ----
    // Два шари хмар під камерою (ближній яскравий і дальній темніший — паралакс у прогалинах), стеля хмар над
    // обрієм при похмурій погоді і кілька «пухнастиків», крізь які камера пролітає (розчиняються дизером).
    // Сонце рахується локально з широти/довготи і часу (схід/захід/ніч), світить спереду: краї хмар з боку
    // сонця підсвічені, на заході — теплі відтінки (усе — зсуви відтінку акценту). Погода й координати —
    // з кешу дашборда або власного кешу (wttr.in за IP, раз на 30 хв, у фоновому потоці, не блокує кадр).
    // Тест без мережі: MGOS_CLOUDS_WX=clear|partly|cloudy|rain|snow|storm|fog, MGOS_CLOUDS_HOUR=0..24.
    std::vector<float> cl_nhi, cl_nlo;           // тайлова 256×256 fbm-текстура шуму і її mip-рівні 128..8 (без мерехтіння вдалині)
    size_t cl_moff[6] = {0};
    uint32_t cl_sky[5][24], cl_cld[6][10], cl_rain = 0, cl_sun = 0, cl_moon = 0, cl_star = 0;
    double cl_hy = 0, cl_cov = 0.5, cl_dim = 1, cl_fogk = 0, cl_sunx = 0, cl_suny = 0, cl_sunr = 0, cl_suna = 0;
    double cl_day = 1, cl_gold = 0, cl_night = 0, cl_T = 0, cl_glowr = 1, cl_moona = 0;
    int cl_wx = 1;
    double cl_lat = 50.45, cl_lon = 30.52;       // офлайн-дефолт (Київ), поки немає кешу
    long long cl_poll = 0;
    struct ClPuff { float sx, sy, rr, al, pz; int seed; };
    ClPuff cl_pf[8]; int cl_np = 0;

    static int cl_code_wx(int c) {               // код wttr.in → 0 ясно,1 мінливо,2 хмарно,3 дощ,4 сніг,5 гроза,6 туман
        switch (c) {
            case 113: return 0; case 116: return 1; case 119: case 122: return 2;
            case 143: case 248: case 260: return 6;
            case 200: case 386: case 389: case 392: case 395: return 5;
            case 179: case 227: case 230: case 323: case 326: case 329: case 332: case 335: case 338: case 368: case 371: return 4;
            default: return c ? 3 : 1;
        }
    }
    static double cl_num_after(const std::string& s, const std::string& key, size_t from = 0) {
        size_t p = s.find("\"" + key + "\"", from);
        if (p == std::string::npos) return NAN;
        p = s.find_first_of("-0123456789", p + key.size() + 2);
        return p == std::string::npos ? NAN : atof(s.c_str() + p);
    }
    // Розбір j1-відповіді wttr.in: код погоди і координати найближчого місця
    static bool cl_parse_j1(const std::string& s, int& code, double& lat, double& lon) {
        size_t cc = s.find("current_condition");
        if (cc == std::string::npos) return false;
        double c = cl_num_after(s, "weatherCode", cc);
        if (std::isnan(c)) return false;
        code = (int)c;
        size_t na = s.find("nearest_area");
        if (na != std::string::npos) {
            double a = cl_num_after(s, "latitude", na), o = cl_num_after(s, "longitude", na);
            if (!std::isnan(a) && !std::isnan(o)) { lat = a; lon = o; }
        }
        return true;
    }
    // Раз на хвилину — дешеве читання кешу; застарів (>30 хв) — разовий фоновий потік з curl.
    void clouds_weather_poll() {
        long long now = (long long)time(nullptr);
        if (now - cl_poll < 60 && cl_poll) return;
        cl_poll = now;
        const char* hm = getenv("HOME");
        std::string home = hm ? hm : "/tmp";
        std::string mine = home + "/.cache/megumin-os/clouds_weather.txt";
        long long ts = 0; int code = 0; double la = cl_lat, lo = cl_lon;
        { std::ifstream f(mine); if (f >> ts >> la >> lo >> code) { cl_lat = la; cl_lon = lo; cl_wx = cl_code_wx(code); } else ts = 0; }
        if (now - ts < 1800) return;
        {   // дашборд уже тягнув погоду (його кеш свіжий) — беремо звідти, без мережі
            std::ifstream f(home + "/.cache/mgos/dashboard_weather.json");
            if (f) {
                std::stringstream ss; ss << f.rdbuf(); std::string s = ss.str();
                double dts = cl_num_after(s, "ts");
                if (!std::isnan(dts) && now - (long long)dts < 1800 && cl_parse_j1(s, code, la, lo)) {
                    cl_lat = la; cl_lon = lo; cl_wx = cl_code_wx(code);
                    std::ofstream o(mine); o << (long long)dts << ' ' << la << ' ' << lo << ' ' << code << '\n';
                    return;
                }
            }
        }
        if (t < 6) return;                         // постер/прев'ю — без мережі
        static std::atomic<bool> busy{false};
        if (busy.exchange(true)) return;
        std::thread([mine, la, lo]() {
            std::string out; char buf[4096];
            if (FILE* p = popen("curl -sf -m 15 -A curl 'https://wttr.in/?format=j1' 2>/dev/null", "r")) {
                size_t n; while ((n = fread(buf, 1, sizeof buf, p)) > 0) out.append(buf, n);
                pclose(p);
            }
            int code = 0; double a = la, o = lo;
            bool ok = cl_parse_j1(out, code, a, o);
            std::string tmp = mine + ".tmp";
            {   // невдача — теж пишемо (зі старим кодом/дефолтом), щоб не смикати мережу щохвилини
                std::ofstream f(tmp);
                f << (long long)time(nullptr) - (ok ? 0 : 1500) << ' ' << a << ' ' << o << ' ' << (ok ? code : 116) << '\n';
            }
            rename(tmp.c_str(), mine.c_str());
            busy = false;
        }).detach();
    }
    // Висота і азимут сонця (градуси) — спрощена формула NOAA, точність ~1°
    static void cl_sun_pos(double unix_t, double lat, double lon, double& elev, double& az) {
        const double R = M_PI / 180;
        double d = unix_t / 86400.0 - 10957.5;
        double g = (357.529 + 0.98560028 * d) * R, q = 280.459 + 0.98564736 * d;
        double L = (q + 1.915 * std::sin(g) + 0.020 * std::sin(2 * g)) * R, e = (23.439 - 3.6e-7 * d) * R;
        double ra = std::atan2(std::cos(e) * std::sin(L), std::cos(L)), dec = std::asin(std::sin(e) * std::sin(L));
        double gmst = std::fmod(18.697374558 + 24.06570982441908 * d, 24.0);
        double ha = (gmst * 15 + lon) * R - ra, la = lat * R;
        elev = std::asin(std::sin(la) * std::sin(dec) + std::cos(la) * std::cos(dec) * std::cos(ha)) / R;
        az = std::atan2(-std::sin(ha), std::tan(dec) * std::cos(la) - std::sin(la) * std::cos(ha)) / R;
    }
    void clouds_noise() {
        const int N = 256;
        cl_nhi.assign(N * N, 0);
        auto vn = [](int x, int y, int per, uint32_t seed) {      // тайлова value-noise з періодом per
            auto at = [per, seed](int i, int j) { return hashf(((i % per + per) % per) * 73856093u ^ ((j % per + per) % per) * 19349663u ^ seed); };
            return std::function<double(double, double)>([=](double u, double v) {
                int i = (int)std::floor(u), j = (int)std::floor(v);
                double fx = u - i, fy = v - j; fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
                double a = at(i, j), b = at(i + 1, j), c = at(i, j + 1), d = at(i + 1, j + 1);
                return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
            });
        };
        std::vector<std::function<double(double, double)>> oc;
        for (int o = 0; o < 5; o++) oc.push_back(vn(0, 0, 4 << o, 0xC10D5u + o * 977u));
        for (int y = 0; y < N; y++)
            for (int x = 0; x < N; x++) {
                double hi = 0, a = 0.5, sum = 0;
                for (int o = 0; o < 5; o++) {
                    double f = (4 << o) / (double)N, v = oc[o](x * f, y * f);
                    hi += a * v;
                    sum += a; a *= 0.5;
                }
                cl_nhi[y * N + x] = (float)(hi / sum);
            }
        auto stretch = [](std::vector<float>& v) {                 // розтягнути контраст у 0..1
            float mn = 1, mx = 0; for (float f : v) { mn = std::min(mn, f); mx = std::max(mx, f); }
            for (float& f : v) f = (f - mn) / std::max(1e-3f, mx - mn);
        };
        stretch(cl_nhi);
        cl_nlo.clear();
        std::vector<float> pv = cl_nhi, lv;
        for (int k = 1; k < 6; k++) {                // box-фільтр 2×2, кожен рівень знову розтягнутий до 0..1
            int n = N >> k, pn = n * 2;
            lv.assign(n * n, 0);
            for (int y = 0; y < n; y++)
                for (int x = 0; x < n; x++)
                    lv[y * n + x] = 0.25f * (pv[2 * y * pn + 2 * x] + pv[2 * y * pn + 2 * x + 1] +
                                             pv[(2 * y + 1) * pn + 2 * x] + pv[(2 * y + 1) * pn + 2 * x + 1]);
            stretch(lv);
            cl_moff[k] = cl_nlo.size();
            cl_nlo.insert(cl_nlo.end(), lv.begin(), lv.end());
            pv.swap(lv);
        }
    }
    // Вибірка з mip-рівня k (u, v — у текселях рівня 0)
    float cl_mtex(int k, double u, double v) const {
        if (k <= 0) return cl_tex(cl_nhi, u, v);
        int n = 256 >> k, m = n - 1;
        u = u / (1 << k) - 0.5; v = v / (1 << k) - 0.5;
        double fu = std::floor(u), fv = std::floor(v);
        int i = (int)fu & m, j = (int)fv & m, i1 = (i + 1) & m, j1 = (j + 1) & m;
        float fx = (float)(u - fu), fy = (float)(v - fv);
        const float* T = cl_nlo.data() + cl_moff[k];
        float a = T[j * n + i], b = T[j * n + i1], c = T[j1 * n + i], d = T[j1 * n + i1];
        return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
    }
    static float cl_tex(const std::vector<float>& T, double u, double v) {
        double fu = std::floor(u), fv = std::floor(v);
        int i = (int)fu & 255, j = (int)fv & 255, i1 = (i + 1) & 255, j1 = (j + 1) & 255;
        float fx = (float)(u - fu), fy = (float)(v - fv);
        float a = T[j * 256 + i], b = T[j * 256 + i1], c = T[j1 * 256 + i], d = T[j1 * 256 + i1];
        return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
    }
    void clouds_prepare(int cols, int rows, double hue, double s, double dim) {
        if (cl_nhi.empty()) clouds_noise();
        clouds_weather_poll();
        double unix_t = (double)time(nullptr);
        const char* eh = getenv("MGOS_CLOUDS_HOUR");
        if (eh && *eh) {
            time_t n = time(nullptr); struct tm lt_; localtime_r(&n, &lt_);
            lt_.tm_hour = 0; lt_.tm_min = 0; lt_.tm_sec = 0;
            unix_t = (double)mktime(&lt_) + atof(eh) * 3600;
        }
        if (const char* ew = getenv("MGOS_CLOUDS_WX")) {
            static const char* W[] = {"clear", "partly", "cloudy", "rain", "snow", "storm", "fog"};
            for (int i = 0; i < 7; i++) if (!strcmp(ew, W[i])) cl_wx = i;
        }
        double elev, az; cl_sun_pos(unix_t, cl_lat, cl_lon, elev, az);
        (void)az;                                    // камера летить назустріч сонцю — азимут задає лише «курс»
        static const double COV[] = {0.34, 0.5, 0.7, 0.8, 0.74, 0.9, 0.62};
        static const double DIM[] = {1.0, 0.94, 0.76, 0.64, 0.84, 0.5, 0.74};
        static const double FOG[] = {0.0, 0.05, 0.15, 0.3, 0.3, 0.25, 0.8};
        cl_cov = COV[cl_wx]; cl_dim = DIM[cl_wx]; cl_fogk = FOG[cl_wx];
        cl_day = smooth((elev + 7) / 19);            // 0 — ніч (сонце нижче -7°), 1 — день (вище 12°)
        cl_gold = std::exp(-std::pow((elev - 3) / 8, 2)) * (0.35 + 0.65 * cl_dim);   // схід/захід — золоті краї
        cl_night = 1 - cl_day;
        double flash = 0;
        if (cl_wx == 5) {                            // гроза: зрідка подвійний спалах
            long k = (long)std::floor(t / 6.5);
            double tp = t - k * 6.5 - hashf((uint32_t)k * 31u + 7) * 4;
            if (tp > 0 && tp < 0.6) flash = std::exp(-tp * 14) + 0.7 * std::exp(-std::fabs(tp - 0.28) * 22);
            flash = std::min(1.0, flash);
        }
        cl_hy = rows * (0.42 + 0.012 * std::sin(t * 0.13));
        cl_T = t * 0.55;
        cl_sunx = cols * (0.36 + 0.04 * std::sin(t * 0.021));
        cl_suny = cl_hy - std::clamp(elev, -10.0, 70.0) / 38.0 * cl_hy;
        cl_sunr = rows * 0.05;
        cl_glowr = rows * (0.35 + 0.35 * cl_gold);
        cl_suna = smooth((elev + 2.5) / 4) * std::clamp(1 - (cl_cov - 0.62) * 3.2, 0.0, 1.0);
        cl_moona = smooth((cl_night - 0.6) / 0.3) * std::clamp(1 - (cl_cov - 0.6) * 3.0, 0.0, 1.0);

        // Відтінки — лише зсуви акценту: холодний (тіні, зеніт), базовий (світло хмар), теплий (захід, сонце)
        double dw = std::fmod(20.0 - hue + 720.0, 360.0); if (dw > 180) dw -= 360;   // напрям до «теплого» боку кола
        double sh = std::fabs(dw) > 120 ? 40.0 : std::copysign(std::min(40.0, std::fabs(dw) * 0.45 + 6), dw);
        double hc = hue + hue_lo - 14, hw = hue + sh + (sh > 0 ? hue_hi : hue_lo) * 0.3, hb = hue;
        double ss = light ? s * 0.62 : s * 0.7;
        auto col = [&](double h, double sat, double b) {         // «фізична» яскравість b → світлота теми
            b = std::clamp(b * (0.4 + 0.6 * dim), 0.0, 1.0);
            return light ? hsl_rgb(h, sat * (0.55 + 0.45 * b), 0.46 + 0.48 * b) : hsl_rgb(h, sat, 0.02 + 0.6 * std::pow(b, 1.3));
        };
        auto mixc = [](RGB a, RGB b, double k) { return RGB{a.r + (b.r - a.r) * k, a.g + (b.g - a.g) * k, a.b + (b.b - a.b) * k}; };
        auto pack = [](RGB c) {
            return 0xFF000000u | (uint32_t)(std::clamp(c.r, 0.0, 1.0) * 255) << 16 | (uint32_t)(std::clamp(c.g, 0.0, 1.0) * 255) << 8 |
                   (uint32_t)(std::clamp(c.b, 0.0, 1.0) * 255);
        };
        double D = cl_dim, F = 0.55 * flash;
        double bz = (0.07 + 0.36 * cl_day) * D + F, bh = (0.2 + 0.45 * cl_day + 0.2 * cl_gold) * (0.55 + 0.45 * D) + F;
        double hh_hor = hc + (hw - hc) * std::min(1.0, 0.25 + 0.85 * cl_gold);
        RGB horizon_c;
        for (int g = 0; g < 5; g++) {
            double gk = g / 4.0 * (0.25 + 0.75 * std::max(cl_gold, cl_day * 0.6)) * (0.3 + 0.7 * cl_suna + 0.2 * cl_day);
            for (int i = 0; i < 24; i++) {
                double p = i / 23.0;
                double h = hc + (hh_hor - hc) * p * p + (hw - hh_hor) * gk;
                double b = bz + (bh - bz) * std::pow(p, 1.6) + 0.32 * gk;
                cl_sky[g][i] = pack(col(h, ss * (0.75 + 0.3 * gk), b));
            }
        }
        horizon_c = col(hh_hor + (hw - hh_hor) * 0.15, ss * 0.8, bh + 0.05);
        // Хмари: [туман 0..5][світло 0..9] — тінь (холодна) → освітлене (база) → край до сонця (теплий)
        double bs = (0.1 + 0.16 * cl_day) * D + F * 0.8, bl = (0.36 + 0.42 * cl_day) * (0.45 + 0.55 * D) + F;
        for (int f = 0; f < 6; f++) {
            double fk = std::min(1.0, f / 5.0 * (1 + cl_fogk * 0.5));
            for (int k = 0; k < 10; k++) {
                double q = k / 9.0;
                double h = hc + (hb - hc) * q + (q > 0.65 ? (hw - hb) * (q - 0.65) / 0.35 * (0.3 + 0.7 * cl_gold) : 0);
                double b = bs + (bl - bs) * q + (q > 0.8 ? 0.12 * (q - 0.8) / 0.2 * (0.4 + cl_gold) : 0);
                RGB c = col(h, ss * (0.6 + 0.45 * q * (0.4 + cl_gold)), b);
                cl_cld[f][k] = pack(mixc(c, horizon_c, fk));
            }
        }
        cl_rain = pack(col(hc + 8, ss * 0.5, bh + 0.12));
        cl_sun = pack(light ? hsl_rgb(hw, s * 0.75, 0.8 - 0.06 * cl_gold) : hsl_rgb(hw, s * 0.8, 0.8 - 0.12 * cl_gold));
        cl_moon = pack(col(hc + 10, ss * 0.35, 0.8));
        cl_star = pack(col(hc + 20, ss * 0.4, 0.62));

        // «Пухнастики» на висоті камери — летять назустріч і розчиняються, коли камера проходить крізь них
        cl_np = std::min(8, 2 + (int)(cl_cov * 4));
        for (int i = 0; i < cl_np; i++) {
            double sp = 0.8 + 0.5 * hashf(i * 17 + 3);
            double ph = std::fmod(t * 0.045 * sp + hashf(i * 29 + 1), 1.0);
            double pz = 7.0 * (1 - ph) + 0.12;
            double px = (hashf(i * 7 + 11) - 0.5) * 2.2, py = 0.02 + 0.12 * hashf(i * 13 + 5);
            if (std::fabs(px) < 0.25) px = px < 0 ? -0.3 : 0.3;
            ClPuff& P = cl_pf[i];
            P.pz = (float)pz; P.seed = i;
            P.sx = (float)(cols * 0.5 + px / pz * rows);
            P.sy = (float)(cl_hy + py / pz * rows);
            P.rr = (float)(0.32 / pz * rows);
            P.al = (float)(smooth(pz / 0.9) * smooth((7.1 - pz) / 2.0));
        }
        std::sort(cl_pf, cl_pf + cl_np, [](const ClPuff& a, const ClPuff& b) { return a.pz > b.pz; });
        clouds_rows(cols, rows);
    }
    // Шар хмар на відстані z (рядок): >=0 — індекс світла (0..9), -1 — прогалина. k — mip-рівень рядка.
    int clouds_layer(double x, int cols, int rows, double z, int k, double ofs, double thr, double bay, double fq) const {
        double wx = (x - cols * 0.5) / rows * z;
        double u = (wx + ofs + t * 0.04) * fq, v = (z + cl_T + ofs) * fq;
        float d = cl_mtex(k, u, v);
        if (k == 0) d += (cl_tex(cl_nhi, u * 3.7 + 91, v * 3.7 + 17) - 0.5f) * 0.22f;   // поблизу — дрібна деталь
        double a = (d - thr) / (0.1 + 0.05 * k);
        if (a < bay) return -1;
        float d2 = cl_mtex(k, u, v + 10.0 * (1 << k / 2));             // сонце попереду: густина спадає до сонця → підсвічений край
        double q = 0.42 + (d - d2) * 5.5 * (0.5 + cl_day) + std::min(1.0, a) * 0.18 - (d - thr) * 0.4;
        return std::clamp((int)(q * 9 + bay), 0, 9);
    }
    // Покадрові таблиці по рядках/стовпцях: глибина й mip шарів, індекс неба, сяйво сонця (exp розкладено на x·y)
    std::vector<float> cl_rz, cl_rzb, cl_rp, cl_gy, cl_gx, cl_sway; std::vector<int8_t> cl_rk, cl_rkb;
    void clouds_rows(int cols, int rows) {
        cl_rz.assign(rows, 0); cl_rzb.assign(rows, 0); cl_rp.assign(rows, 0); cl_gy.assign(rows, 0);
        cl_rk.assign(rows, 0); cl_rkb.assign(rows, 0); cl_sway.assign(rows, 0); cl_gx.assign(cols, 0);
        double hy = cl_hy, gr2 = cl_glowr * cl_glowr;
        for (int y = 0; y < rows; y++) {
            double fy = y + 0.5;
            double dyy = (fy - cl_suny) * 1.4;
            cl_gy[y] = (float)std::exp(-dyy * dyy / gr2);
            cl_rp[y] = (float)(std::pow(std::clamp(fy / hy, 0.0, 1.0), 0.85) * 23);
            cl_sway[y] = (float)(2 * std::sin(t * 0.6 + fy * 0.08));
            double dy = std::fabs(fy - hy) / rows;
            if (dy < 1e-3) dy = 1e-3;
            auto lod = [&](double h, double fq) {
                double tpp = fq / rows * std::max(h / dy, h / (dy * dy));
                return std::log2(std::max(1.0, tpp));
            };
            if (fy >= hy) {
                cl_rz[y] = (float)(0.16 / dy); cl_rzb[y] = (float)(0.5 / dy);
                double la = lod(0.16, 110), lb = lod(0.5, 110);
                cl_rk[y] = (int8_t)std::clamp((int)(la * 16), 0, 127);   // ×16 — дробова частина mip для дизера
                cl_rkb[y] = (int8_t)std::clamp((int)(lb * 16), 0, 127);
            } else {
                cl_rz[y] = (float)(0.3 / dy);
                cl_rk[y] = (int8_t)std::clamp((int)(lod(0.3, 70) * 16), 0, 127);
            }
        }
        for (int x = 0; x < cols; x++) { double dx = x - cl_sunx; cl_gx[x] = (float)std::exp(-dx * dx / gr2); }
    }
    uint32_t clouds_px(int x, int y, int cols, int rows, double bay) const {
        double fy = y + 0.5, hy = cl_hy;
        uint32_t out;
        auto sky = [&]() {
            double g = cl_gx[x] * cl_gy[y];
            return cl_sky[std::clamp((int)(g * 4 + bay * 0.9), 0, 4)][std::clamp((int)(cl_rp[y] + bay), 0, 23)];
        };
        auto mip = [&](int8_t k16) { return std::min(5, (int)(k16 / 16.0 + bay)); };
        if (fy < hy) {                               // небо: зорі, місяць, сонце, стеля хмар
            out = sky();
            if (cl_night > 0.3 && cl_cov < 0.85) {
                uint32_t h = hash(x * 92821u + y * 68917u);
                if ((h & 1023) < 4 && fy < hy * 0.8 && hashf(h) * 0.7 + 0.3 * std::sin(t * 1.3 + (h >> 10)) < cl_night - 0.15) out = cl_star;
            }
            if (cl_moona > 0) {
                double mx = x - cols * 0.74, my = fy - hy * 0.3, mr = std::max(3.0, rows * 0.035);
                double d1 = mx * mx + my * my, d2 = (mx + mr * 0.45) * (mx + mr * 0.45) + (my - mr * 0.2) * (my - mr * 0.2);
                if (d1 < mr * mr && d2 > mr * mr * 0.8 && bay < cl_moona) out = cl_moon;
            }
            bool on_sun = false;
            if (cl_suna > 0.45) {                    // диск зменшується за щільнішої хмарності (без дизерних «дірок»)
                double dx = x - cl_sunx, dyy = fy - cl_suny, r = cl_sunr * (0.45 + 0.55 * cl_suna);
                if (dx * dx + dyy * dyy < r * r) { out = cl_sun; on_sun = true; }
            }
            if (cl_cov > 0.55) {                     // стеля хмар: темні черева з підсвіченими краями
                double z = cl_rz[y];
                if (z < 40) {
                    double wx = (x - cols * 0.5) / rows * z;
                    const double FQ = 70;
                    double u = (wx + 37 + t * 0.03) * FQ, v = (z + cl_T * 1.2 + 91) * FQ;
                    int k = mip(cl_rk[y]);
                    float d = cl_mtex(k, u, v), thr = (float)(1.05 - (cl_cov - 0.45) * 1.25);
                    if ((d - thr) / 0.1 > bay + (on_sun ? 0.6 : 0)) {
                        float d2 = cl_mtex(k, u, v + 9.0 * (1 << k / 2));
                        double q = 0.22 + (d2 - d) * 4.5 + cl_suna * 0.15;
                        int f = std::clamp((int)(z / 40 * 5 + 0.6 * cl_fogk * 5 + bay), 0, 5);
                        out = cl_cld[f][std::clamp((int)(q * 9 + bay), 0, 9)];
                    }
                }
            }
        } else if ((fy - hy) / rows < 0.004) {
            out = sky();
        } else {                                     // під обрієм: ближній шар → дальній → імла внизу
            double zmax = 26 * (1 - 0.6 * cl_fogk);
            double thr = 1.0 - cl_cov, z = cl_rz[y];
            int q = clouds_layer(x, cols, rows, z, mip(cl_rk[y]), 0, thr, bay, 110);
            if (q >= 0) {
                int f = std::clamp((int)(z / zmax * 5 + bay), 0, 5);
                out = cl_cld[f][q];
            } else {
                double zb = cl_rzb[y];
                int qb = clouds_layer(x * 0.98, cols, rows, zb, mip(cl_rkb[y]), 53.7, thr - 0.12, bay, 110);
                if (qb >= 0) {
                    int f = std::clamp((int)(zb / zmax * 5 + 1.4 + bay), 0, 5);
                    out = cl_cld[f][std::max(0, qb / 2)];
                } else {
                    int f = std::clamp((int)(z / zmax * 5 + 2.5 + bay), 0, 5);
                    out = cl_cld[f][0];
                }
            }
        }
        for (int i = 0; i < cl_np; i++) {            // пухнастики (від дальніх до ближніх)
            const ClPuff& P = cl_pf[i];
            double ly = (fy - P.sy) / (P.rr * 0.7);
            if (ly < -1.4 || ly > 1.2) continue;
            double lx = (x - P.sx) / P.rr;
            if (lx < -1.4 || lx > 1.4) continue;
            double nz = cl_tex(cl_nhi, lx * 70 + P.seed * 41, ly * 50 + P.seed * 23);
            double m = 1 - lx * lx * 1.1 - ly * ly;   // купчаста хмара: основне тіло + 3 «горбки» зверху, пласке дно
            for (int b = 0; b < 3; b++) {
                double bx = lx - (b - 1) * 0.5 - (hashf(P.seed * 5 + b) - 0.5) * 0.3, by = ly + 0.35 + 0.3 * hashf(P.seed * 9 + b);
                double rb = 0.32 + 0.16 * hashf(P.seed * 3 + b);
                m = std::max(m, 1 - (bx * bx + by * by) / (rb * rb));
            }
            m += (nz - 0.5) * 0.7 - std::max(0.0, ly - 0.15) * 3;
            if (m <= 0 || P.al * std::min(1.0, m * 5) < bay) continue;
            double nz2 = cl_tex(cl_nhi, lx * 70 + P.seed * 41, (ly - 0.12) * 50 + P.seed * 23);
            double q = 0.5 - ly * 0.45 + (nz - nz2) * 3.0 + (P.sy > cl_suny ? 0.1 : 0) - (1 - std::min(1.0, m * 3)) * 0.1;
            int f = std::clamp((int)(P.pz / 26 * 5 + cl_fogk * 2 + bay * 0.8), 0, 5);
            out = cl_cld[f][std::clamp((int)(q * 9 + bay), 0, 9)];
        }
        if (cl_wx == 3 || cl_wx == 5) {              // дощ: косі риски
            int xs = x + (int)(fy * 0.28);
            uint32_t h = hash(xs * 7919u + 13);
            if (h % (cl_wx == 5 ? 3 : 4) == 0) {
                double sp = 55 + (h >> 4) % 40, len = 2 + (h >> 10) % 3, span = rows + 20;
                double d = std::fmod(t * sp + hashf(h) * span, span) - fy;
                if (d >= 0 && d < len && bay < 0.75) out = cl_rain;
            }
        } else if (cl_wx == 4) {                     // сніг: повільні пластівці з погойдуванням
            double yy = fy - t * (4.5 + 2 * hashf(x / 5 * 3 + 1));
            double xx = x + cl_sway[y];
            int cxi = (int)std::floor(xx / 5), cyi = (int)std::floor(yy / 5);
            uint32_t h = hash(cxi * 73856093u ^ cyi * 19349663u);
            if (h % 9 == 0 && (int)(xx - cxi * 5) == (int)(h >> 8) % 5 && (int)(yy - cyi * 5) == (int)(h >> 12) % 5) out = cl_moon;
        }
        return out;
    }

