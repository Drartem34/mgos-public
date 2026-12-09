// pixel_waves.h — піксельні хвилі (вид згори) для шапок Megumin OS:
// about_osd і GUI-інсталятор mgOS. Лише cairo + libm, без GTK.
//
//   pw::Waves w;  w.set_accent("#9929CF");  w.set_palette_css("~/.cache/wal/colors.css");
//   w.t = секунди;  w.reveal = 0..1 (поява);  w.draw(cr, width, height);
//   w.accent_now() — поточний «живий» акцент (для CSS елементів, що пливуть разом із хвилями).
//
// Будова: pw_color.h — RGB/hsl/hex/easing; тут — поля Waves, enum S_*, style_id(), style_value(), render().
// Кожен стиль — окремий фрагмент pw/s_<id>.inc, що включається ВСЕРЕДИНІ struct Waves (без власних #include/namespace).
// Новий стиль: свій pw/s_<id>.inc + #include нижче (у кінець списку) + S_* і назва в N[] (у кінець).
#pragma once
#include "pw_color.h"

namespace pw {

struct Waves {
    double hue0 = 280, sat0 = 0.7, light0 = 0.55;
    double hue_lo = -15, hue_hi = 15;  // межі відтінку відносно акценту (з палітри pywal)
    double t = 0;            // час, с
    std::vector<float> eq_lv; // «Еквалайзер»: рівні смуг 0..1 зі звуку (заповнює pixel_wallpaper, коли грає музика)
    float eq_mix = 0;        // 0 — власна анімація, 1 — повністю звук
    std::vector<float> eq_top; // «Еквалайзер»: верх кожної смуги (0..1 від верху) — рахується раз на кадр у render()
    double reveal = 1;      // 0..1 — поява (дизер-розчинення згори вниз з гребенем піни)
    int cell = 5;            // розмір «пікселя», логічні px
    double fade_from = 0.5;  // з якої висоти шапка розсипається у фон (0..1, >1 — без згасання)

    // Стиль анімації (налаштування «Стиль піксельних шапок»):
    //   "waves" — хвилі (за замовчуванням), "virus" — вірус (збудливе середовище, кільця зараження),
    //   "eq" — еквалайзер (вертикальні смуги), "rain" — піксельний дощ, "life" — гра «Життя»,
    //   "aurora" — піксельні хвилі-сяйво (як playhorizon.dev), "horizon" — піксельний захід сонця з горами,
    //   "blackhole" — гравітаційна сингулярність: тінь, акреційний диск, лінзування (курсор і вікна «засмоктує»),
    //   "neoncity" — нічний неоновий мегаполіс: вивіски, голограма, летючі машини, дощ, мокра вулиця,
    //   "rooftop" — мінімалістичний нічний дах: дівчина з ноутом, місто, цифровий місяць, частинки,
    //   "vortex" — гіперпросторовий фрактальний тунель із гексагональними кільцями та варп-іскрами,
    //   "synthwave" — ретровейв-каньйон із 3D-сіткою, каркасними горами та планетою з кільцями,
    //   "lava" — плазма-лампа (ферофлюїд / метаболи з електричними дугами між краплями),
    //   "abyss" — глибоководна біолюмінесценція: промені каустики, водорості та сяючі медузи,
    //   "crystal" — кристалічна жеода (3D-грані Вороного, сяючі жили та рухоме світло),
    //   "attractor" — 3D дивний атрактор Лоренца з кометними шлейфами на радарній сітці.
    std::string style = "waves";
    enum { S_WAVES, S_VIRUS, S_EQ, S_RAIN, S_LIFE, S_HORIZON, S_AURORA, S_BLACKHOLE, S_CITY, S_ROOF,
           S_VORTEX, S_SYNTH, S_LAVA, S_ABYSS, S_CRYSTAL, S_ATTRACTOR, S_TOWER, S_RIFT, S_VOID, S_SKYLINE, S_TORUS, S_KNOT, S_CLOUDS };
    int sid = S_WAVES;   // style як число — рахується раз на кадр (порівнювати рядки на кожен піксель дорого)
    int style_id() const {
        static const char* N[] = {"waves", "virus", "eq", "rain", "life", "horizon", "aurora", "blackhole", "neoncity", "rooftop",
                                  "vortex", "synthwave", "lava", "abyss", "crystal", "attractor", "tower", "riftportal", "voidfield", "skyline", "torus", "knot", "clouds"};
        for (int i = 0; i < 23; i++) if (style == N[i]) return i;
        return S_WAVES;
    }
    // Світла тема: фон світлий, «світло» хвиль/сяйва — насичене темніше (як негатив за яскравістю)
    bool light = false;
    double lt(double l) const { return light ? 0.96 - l * 0.7 : l; }

    cairo_surface_t* surf = nullptr;
    int sw = 0, sh = 0;

    // Стан клітинкових стилів (virus/life). Маленька сітка cols×rows, крок за часом t.
    std::vector<uint8_t> cells, cells2;
    std::string cells_style;
    long step_done = -1;
    double last_t = -1;
    uint32_t rng = 0x9E3779B9u;
    uint32_t rnd() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }
    double rndf() { return (rnd() & 0xFFFFFF) / double(0x1000000); }
    static uint32_t hash(uint32_t x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x; }
    static double hashf(uint32_t x) { return (hash(x) & 0xFFFF) / 65536.0; }

#include "pw/s_virus.inc"
#include "pw/s_life.inc"
#include "pw/s_aurora.inc"
#include "pw/s_horizon.inc"
#include "pw/s_blackhole.inc"
#include "pw/s_neoncity.inc"
#include "pw/s_rooftop.inc"
#include "pw/s_vortex.inc"
#include "pw/s_synthwave.inc"
#include "pw/s_lava.inc"
#include "pw/s_abyss.inc"
#include "pw/s_crystal.inc"
#include "pw/s_attractor.inc"
#include "pw/s_tower.inc"
#include "pw/s_riftportal.inc"
#include "pw/s_voidfield.inc"
#include "pw/s_skyline.inc"
#include "pw/s_torus.inc"
#include "pw/s_clouds.inc"
    // Рівень пікселя для стилю: 0..1 — яскравість, >0.93 — піна/акцентний «гребінь».
    double style_value(int x, int y, int cols, int rows, double fy, double bay, double cx, double cy) const {
        if (sid == S_EQ) {
            int band = x / 3;
            if (x % 3 == 2) return 0.05 + 0.06 * bay;                     // проміжок між смугами
            if (band < (int)eq_top.size()) {                               // швидкий шлях: висота смуги вже порахована на кадр
                double top = eq_top[band];
                if (fy < top - 0.5 / rows) return 0.07 + 0.05 * bay;
                if (fy < top + 1.0 / rows) return 0.97;
                return 0.55 + 0.35 * (1 - (fy - top));
            }
            double ph = hashf(band * 7 + 1) * 6.28, sp = 1.4 + 2.2 * hashf(band * 13 + 5);
            double lv = 0.5 + 0.28 * std::sin(t * sp + ph) + 0.16 * std::sin(t * sp * 2.3 + ph * 1.7)
                      + 0.1 * std::sin(t * 0.7 + band * 0.35);
            if (eq_mix > 0 && band < (int)eq_lv.size()) lv = eq_mix * (0.04 + 0.96 * eq_lv[band]) + (1 - eq_mix) * lv;
            lv = std::clamp(lv, eq_mix > 0 ? 0.04 : 0.08, 1.0);
            double top = 1.0 - lv;                                         // смуга росте знизу
            if (fy < top - 0.5 / rows) return 0.07 + 0.05 * bay;
            if (fy < top + 1.0 / rows) return 0.97;                        // «шапочка» смуги
            return 0.55 + 0.35 * (1 - (fy - top));
        }
        if (sid == S_RAIN) {
            uint32_t h = hash(x * 2654435761u + 17);
            if (x % 2 == 1 && (h & 3)) return 0.06 + 0.06 * bay;
            double sp = 7 + (h % 9), len = 5 + (h >> 8) % 9, span = rows + len + 6 + (h >> 16) % 12;
            double head = std::fmod(t * sp + hashf(x * 31 + 3) * span, span);
            double d = head - y;
            if (d >= 0 && d < 1) return 0.97;
            if (d > 0 && d < len) return 0.75 * (1 - d / len) + 0.12;
            return 0.06 + 0.06 * bay;
        }
        if (sid == S_VIRUS || sid == S_LIFE) {
            if (cells.size() != (size_t)cols * rows) return 0.1;
            uint8_t c = cells[y * cols + x];
            if (sid == S_VIRUS) {
                if (c == 1) return 0.97;
                if (c == 2) return 0.82;
                if (c > 2) return 0.62 * std::exp(-(c - 2) / 3.5) + 0.06 * (1.0 - double(c - 2) / (VK - 2)) + 0.07;  // короткий шлейф, далі — темний слід
                return 0.1 + 0.035 * std::sin(x * 0.21 + y * 0.33 + t * 0.6);     // здорові — ледь «дихають»
            }
            if (c & 0x80) return (c & 0x7F) < 2 ? 0.97 : 0.8 - std::min(0.25, (c & 0x7F) * 0.02);
            return c ? 0.1 + c * 0.06 : 0.07 + 0.04 * bay;
        }
        // waves
        double dx = x - cx, dy = (y - cy) * 1.6;
        double v = 1.25 * std::sin(x * 0.085 + y * 0.17 - t * 1.3)
                 + 0.75 * std::sin(x * 0.16 - y * 0.08 + t * 0.9)
                 + 0.45 * std::sin(x * 0.045 + y * 0.31 + t * 1.75)
                 + 0.4 * std::sin(std::sqrt(dx * dx + dy * dy) * 0.38 - t * 2.4);
        return (v / 2.85 + 1) * 0.5 - (fy - 0.5) * 0.12;
    }

    ~Waves() { if (surf) cairo_surface_destroy(surf); }

    void set_accent(const std::string& hex) {
        RGB c;
        if (!parse_hex(hex, c)) c = {0.6, 0.16, 0.81};
        rgb_hsl(c, hue0, sat0, light0);
        hue_lo = -15; hue_hi = 15;
    }
    // Межі відтінку = розкид акцентних кольорів pywal (color1..6) навколо акценту.
    // Сірі/надто темні/світлі кольори ігноруються; розкид обмежено ±60°.
    void set_palette_css(const std::string& path) {
        std::ifstream f(path);
        if (!f) return;
        std::stringstream ss; ss << f.rdbuf();
        std::string css = ss.str();
        double lo = 0, hi = 0;
        for (int i = 1; i <= 6; i++) {
            std::string key = "--color" + std::to_string(i) + ":";
            auto p = css.find(key);
            if (p == std::string::npos) continue;
            auto h = css.find('#', p);
            if (h == std::string::npos) continue;
            RGB c;
            if (!parse_hex(css.substr(h, 7), c)) continue;
            double hh, s, l; rgb_hsl(c, hh, s, l);
            if (s < 0.15 || l < 0.12 || l > 0.9) continue;
            double d = std::fmod(hh - hue0 + 540.0, 360.0) - 180.0;
            if (std::fabs(d) > 40) continue;   // колір з іншої групи відтінків — хвилі не мандрують у «чужий» колір
            lo = std::min(lo, d); hi = std::max(hi, d);
        }
        lo = std::max(lo, -30.0); hi = std::min(hi, 30.0);
        if (hi - lo < 16) { double c = (lo + hi) / 2; lo = c - 8; hi = c + 8; }
        hue_lo = lo; hue_hi = hi;
    }
    // Відтінок плавно гойдається між акцентними кольорами палітри, стартуючи рівно з акценту.
    double hue_at(double tt) const {
        double c = (hue_lo + hue_hi) / 2, a = (hue_hi - hue_lo) / 2;
        double ph = std::asin(std::clamp(-c / a, -1.0, 1.0));
        double x = tt * 0.21 + 0.6 * std::sin(tt * 0.13);  // «дихання» швидкості
        return hue0 + c + a * std::sin(x + ph);
    }
    // Горизонтальний зсув градієнта (fx = 0..1), у межах чверті розкиду палітри.
    double grad(double fx) const { return (hue_hi - hue_lo) * 0.5 * (fx - 0.5); }
    double sat() const { return std::clamp(sat0, 0.4, 0.92); }

    // Колір для UI: на старті рівно системний акцент, далі пливе разом із хвилями.
    RGB accent_now() const {
        double k = smooth(t / 1.5);  // перші 1.5 с — м'який перехід від точного акценту
        double l = light0 * (1 - k) + std::clamp(light0, 0.5, 0.62) * k;
        return hsl_rgb(hue_at(t), sat0 * (1 - k) + sat() * k, l);
    }

    // Малює кадр у surf (cols×rows «пікселів», ARGB32) без масштабування.
    // pixel_wallpaper віддає surf на GPU як текстуру — масштабує відеокарта, а не процесор.
    void render(int w, int h) {
        sid = style_id();
        const int L = 6;
        static const double BAYER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
        int cols = (w + cell - 1) / cell, rows = (h + cell - 1) / cell;
        if (cols <= 0 || rows <= 0) return;
        if (!surf || sw != cols || sh != rows) {
            if (surf) cairo_surface_destroy(surf);
            surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, cols, rows);
            sw = cols; sh = rows;
        }
        cairo_surface_flush(surf);
        unsigned char* data = cairo_image_surface_get_data(surf);
        int stride = cairo_image_surface_get_stride(surf);

        double hue = hue_at(t), s = sat();
        double cx = cols * (0.5 + 0.35 * std::sin(t * 0.23)), cy = rows * (0.45 + 0.3 * std::cos(t * 0.31));
        double rv = ease_out_cubic(reveal) * 1.12;   // з запасом, щоб фронт повністю пройшов
        double dim = 0.35 + 0.65 * smooth(reveal);    // яскравість наростає разом із появою

        const int HB = 12;
        uint32_t pal[HB][L + 1];
        auto pack = [](RGB c) {
            return 0xFF000000u | (uint32_t)(c.r * 255) << 16 | (uint32_t)(c.g * 255) << 8 | (uint32_t)(c.b * 255);
        };
        for (int b = 0; b < HB; b++) {
            double hh = hue + grad((double)b / (HB - 1));  // горизонтальний градієнт у межах палітри
            for (int q = 0; q < L; q++) pal[b][q] = pack(hsl_rgb(hh, s, lt((0.13 + q * 0.085) * dim)));
            pal[b][L] = pack(light ? hsl_rgb(hh, std::max(s, 0.7), 0.4) : hsl_rgb(hh, 0.55, 0.86));  // піна
        }

        if (sid == S_AURORA) aurora_prepare(cols, rows, hue, s, dim);
        if (sid == S_HORIZON) horizon_prepare(cols, rows);
        if (sid == S_CITY) city_prepare(cols, rows, hue, dim);
        else if (!ct_frame.empty()) { ct_frame.clear(); ct_frame.shrink_to_fit(); ct_base.clear(); ct_base.shrink_to_fit(); ct_dep.clear(); ct_dep.shrink_to_fit(); ct_w = 0; }
        if (sid == S_ROOF) roof_prepare(cols, rows, hue, s);
        else if (!rt_frame.empty()) { rt_frame.clear(); rt_frame.shrink_to_fit(); rt_base.clear(); rt_base.shrink_to_fit(); rt_dep.clear(); rt_dep.shrink_to_fit(); rt_w = 0; }
        if (sid == S_BLACKHOLE) { blackhole_prepare(hue, s, dim); blackhole_particles(cols, rows); swirl_t = 0.15 * std::sin(t * 0.2); }
        if (sid == S_VORTEX) vortex_prepare(hue, s, dim);
        if (sid == S_SYNTH) synth_prepare(cols, rows, hue, s, dim);
        else if (!sw_m1.empty()) { sw_m1.clear(); sw_m1.shrink_to_fit(); sw_m2.clear(); sw_m2.shrink_to_fit(); }
        if (sid == S_LAVA) lava_prepare(cols, rows, hue, s, dim);
        if (sid == S_ABYSS) abyss_prepare(cols, rows, hue, s, dim);
        else if (!ab_frame.empty()) { ab_frame.clear(); ab_frame.shrink_to_fit(); ab_w = 0; }
        if (sid == S_CRYSTAL) crystal_prepare(cols, rows);
        if (sid == S_ATTRACTOR) attractor_prepare(cols, rows, hue, s, dim);
        else if (!at_frame.empty()) { at_frame.clear(); at_frame.shrink_to_fit(); at_w = 0; }
        if (sid == S_TOWER) tower_prepare(cols, rows, hue, s);
        else if (!tw_frame.empty()) { tw_frame.clear(); tw_frame.shrink_to_fit(); tw_base.clear(); tw_base.shrink_to_fit(); tw_dep.clear(); tw_dep.shrink_to_fit(); tw_w = 0; }
        if (sid == S_RIFT) rift_prepare(hue, s, dim);
        if (sid == S_VOID) void_prepare(cols, rows, hue, s, dim);
        else if (!vf_frame.empty()) { vf_frame.clear(); vf_frame.shrink_to_fit(); vf_acc.clear(); vf_acc.shrink_to_fit(); vf_w = 0; }
        if (sid == S_SKYLINE) skyline_prepare(cols, rows, hue, s, dim);
        if (sid == S_TORUS || sid == S_KNOT) torus_prepare(cols, rows, hue, s, dim, sid == S_TORUS ? 0 : 1);
        else if (!tr_frame.empty()) { tr_frame.clear(); tr_frame.shrink_to_fit(); tr_z.clear(); tr_z.shrink_to_fit(); tr_v.clear(); tr_v.shrink_to_fit(); tr_m.clear(); tr_g.clear(); tr_s.clear(); tr_tmp.clear(); tr_w = 0; }
        if (sid == S_CLOUDS) clouds_prepare(cols, rows, hue, s, dim);
        else if (!cl_nhi.empty()) { cl_nhi.clear(); cl_nhi.shrink_to_fit(); cl_nlo.clear(); cl_nlo.shrink_to_fit(); }
        // «Еквалайзер»: висоти смуг — раз на кадр (раніше 3 синуси на кожен піксель, ~8 мс/кадр);
        // палітра світлішає вгору екрана: низ — базовий відтінок, верх — найсвітліший (Байєр змішує рівні)
        const int EGB = 8;
        static uint32_t eqpal[EGB][HB][L + 1];
        if (sid == S_EQ) {
            eq_top.clear();
            int nb = (cols + 2) / 3;
            for (int band = 0; band < nb; band++) {
                double ph = hashf(band * 7 + 1) * 6.28, sp = 1.4 + 2.2 * hashf(band * 13 + 5);
                double lv = 0.5 + 0.28 * std::sin(t * sp + ph) + 0.16 * std::sin(t * sp * 2.3 + ph * 1.7)
                          + 0.1 * std::sin(t * 0.7 + band * 0.35);
                if (eq_mix > 0 && band < (int)eq_lv.size()) lv = eq_mix * (0.04 + 0.96 * eq_lv[band]) + (1 - eq_mix) * lv;
                eq_top.push_back((float)(1.0 - std::clamp(lv, eq_mix > 0 ? 0.04 : 0.08, 1.0)));
            }
            for (int g = 0; g < EGB; g++) {
                double k = (double)g / (EGB - 1);                          // 0 — низ, 1 — верх
                for (int b = 0; b < HB; b++) {
                    double hh = hue + grad((double)b / (HB - 1));
                    if (!light) {                                          // темна: вгору яскравіше й трохи тепліше
                        hh += 10 * k;
                        for (int q = 0; q < L; q++) eqpal[g][b][q] = pack(hsl_rgb(hh, s, std::min(0.82, (0.13 + q * 0.085) * dim * (0.72 + 0.62 * k))));
                        eqpal[g][b][L] = pack(hsl_rgb(hh, 0.55, 0.78 + 0.14 * k));
                    } else {                                               // світла: знизу насичений, вгору пастельний
                        hh -= 10 * k;
                        double ss = s * (1 - 0.3 * k);
                        for (int q = 0; q < L; q++) eqpal[g][b][q] = pack(hsl_rgb(hh, ss, lt((0.13 + q * 0.085) * dim * (1.12 - 0.5 * k))));
                        eqpal[g][b][L] = pack(hsl_rgb(hh, std::max(ss, 0.6), 0.36 + 0.2 * k));
                    }
                }
            }
        } else if (!eq_top.empty()) { eq_top.clear(); eq_top.shrink_to_fit(); }
        if (sid == S_VIRUS) cells_advance(cols, rows, 11);
        else if (sid == S_LIFE) cells_advance(cols, rows, 7);
        else if (!cells.empty()) { cells.clear(); cells.shrink_to_fit(); cells2.clear(); cells2.shrink_to_fit(); cells_style.clear(); }

        for (int y = 0; y < rows; y++) {
            uint32_t* row = (uint32_t*)(data + y * stride);
            double fy = (double)y / rows;
            double fade = fade_from < 1 ? (fy - fade_from) / (1 - fade_from) : 0;   // >=1 — без згасання
            for (int x = 0; x < cols; x++) {
                double bay = (BAYER[y & 3][x & 3] + 0.5) / 16.0;
                if (fade > 0 && bay < fade) { row[x] = 0; continue; }
                // поява: піксель видно, коли його поріг (висота + дизер) нижчий за фронт
                double thr = 0.6 * fy + 0.4 * bay;
                if (thr > rv) { row[x] = 0; continue; }
                int b = std::min(HB - 1, x * HB / cols);
                if (rv < 1.1 && thr > rv - 0.07) { row[x] = pal[b][L]; continue; }  // гребінь фронту
                if (sid == S_HORIZON) { row[x] = horizon_px(x, y, cols, rows, bay, hue, s, dim); continue; }
                if (sid == S_AURORA) { row[x] = aurora_px(x, y, cols, rows, hue); continue; }
                if (sid == S_CITY) { row[x] = city_px(x, y, dim); continue; }
                if (sid == S_ROOF) { row[x] = roof_px(x, y, dim); continue; }
                if (sid == S_TOWER) { row[x] = tower_px(x, y, dim); continue; }
                if (sid == S_BLACKHOLE) { row[x] = blackhole_px(x, y, cols, rows, bay, hue, s, dim); continue; }
                if (sid == S_VORTEX) { row[x] = vortex_px(x, y, cols, rows, bay); continue; }
                if (sid == S_SYNTH) { row[x] = synth_px(x, y, cols, rows, bay, hue, s, dim); continue; }
                if (sid == S_LAVA) { row[x] = lava_px(x, y, cols, rows, bay); continue; }
                if (sid == S_ABYSS) { row[x] = abyss_px(x, y); continue; }
                if (sid == S_CRYSTAL) { row[x] = crystal_px(x, y, cols, rows, bay, hue, s, dim); continue; }
                if (sid == S_ATTRACTOR) { row[x] = attractor_px(x, y); continue; }
                if (sid == S_RIFT) { row[x] = rift_px(x, y, cols, rows, bay); continue; }
                if (sid == S_VOID) { row[x] = void_px(x, y, cols, rows, bay); continue; }
                if (sid == S_SKYLINE) { row[x] = sk_px(x, y, cols, rows, bay); continue; }

                if (sid == S_TORUS || sid == S_KNOT) { row[x] = torus_px(x, y); continue; }

                if (sid == S_CLOUDS) { row[x] = clouds_px(x, y, cols, rows, bay); continue; }
                double v = style_value(x, y, cols, rows, fy, bay, cx, cy);
                double vq = v + (bay - 0.5) / L;
                if (sid == S_EQ) {
                    int g = std::clamp((int)((1 - fy) * (EGB - 1) + bay), 0, EGB - 1);   // дизер між рівнями градієнта
                    row[x] = vq > 0.93 ? eqpal[g][b][L] : eqpal[g][b][std::clamp((int)(vq * L), 0, L - 1)];
                    continue;
                }
                if (vq > 0.93) { row[x] = pal[b][L]; continue; }
                row[x] = pal[b][std::clamp((int)(vq * L), 0, L - 1)];
            }
        }
        if (sid == S_BLACKHOLE) blackhole_draw_particles(data, stride, cols, rows);
        else if (!bh_parts.empty()) { bh_parts.clear(); bh_parts.shrink_to_fit(); }
        cairo_surface_mark_dirty(surf);
    }

    void draw(cairo_t* cr, int w, int h) {
        render(w, h);
        if (!surf) return;
        cairo_save(cr);
        cairo_scale(cr, cell, cell);
        cairo_set_source_surface(cr, surf, 0, 0);
        cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_NEAREST);
        cairo_paint(cr);
        cairo_restore(cr);
    }
};

}  // namespace pw
