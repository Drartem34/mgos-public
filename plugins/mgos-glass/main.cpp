// mgOS «Рідке скло» v4 — Hyprland-плагін (власний код mgOS).
// Кожного кадру (RENDER_BEGIN) збирає ЖИВІ (анімовані) геометрії вікон і mgOS-віджетів монітора, що рендериться,
// і передає їх у screen_shader через uniform-и lg_n / lg_rect / lg_par / lg_res. Лінза завжди збігається з вікном
// (рух, resize, перехід workspace з renderOffset, fade). Шейдер без цього плагіна = прозорий (lg_n=0) — нічого не «залипає».
#include <any>
#include <sstream>
#include <fstream>
#include <iostream>
#include <format>
#include <functional>
#include <memory>
#include <optional>
#include <variant>
#include <unordered_map>
#include <stack>
#include <array>
#include <chrono>
#include <thread>
#include <mutex>
#include <regex>
#include <filesystem>
#include <list>
#include <set>
#include <deque>
#include <GLES3/gl32.h>
#include <hyprland/src/plugins/PluginAPI.hpp>
#define private public
#include <hyprland/src/render/OpenGL.hpp>
#include <hyprland/src/render/Renderer.hpp>
#include <hyprland/src/render/pass/Pass.hpp>
#include <hyprland/src/render/pass/PassElement.hpp>
#include <hyprland/src/render/Framebuffer.hpp>
#undef private
#include <hyprland/src/plugins/PluginAPI.hpp>
#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/desktop/view/Window.hpp>
#include <hyprland/src/desktop/view/LayerSurface.hpp>
#include <hyprland/src/desktop/Workspace.hpp>
#include <hyprland/src/helpers/Monitor.hpp>
#include <hyprland/src/config/ConfigValue.hpp>

#include <GLES3/gl32.h>
#include <sys/stat.h>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <string>
#include <vector>

using namespace Desktop::View;

static HANDLE                     PHANDLE = nullptr;
static SP<HOOK_CALLBACK_FN>       g_renderHook;
static constexpr int              MAXR = 32;

struct SWidget {
    float radius;
    float pillH = 0, pillBottom = 0, pillSide = 0; // >0 — видима «пігулка» всередині layer-поверхні
    bool  rim   = true;
};
// namespace → форма. topbar: суцільна смуга не малюється — капсули беруться з $XDG_RUNTIME_DIR/mgos-topbar-capsules
static const std::map<std::string, SWidget> WIDGETS = {
    {"dock", {20, 62, 8, 0}},      {"control_center", {22}}, {"runner", {18}},       {"powermenu", {22}},
    {"clipboard", {18}},           {"clock_popover", {22}},  {"wp_ribbon", {18}},    {"megumin_osd", {18}},
    {"volume_osd", {18}},          {"brightness_osd", {18}}, {"notify_osd", {18}},   {"dock_cards", {18}},
    {"dock_stash", {18}},          {"about", {22}},          {"mgos_welcome", {22}}, {"topbar", {10, 0, 0, 0, false}},
    {"launch_splash", {15}}, // заставка запуску (dock.cpp lsplash): без запису тут цикл layer-ів робив continue ДО плити → скла не було
};

struct SReg {
    float x, y, w, h, r, a, level, rim;
};

static std::vector<SReg> g_caps; // капсули topbar (логічні px від лівого верхнього кута layer-а topbar)
static long long         g_capsMtime = 0;
static std::string       g_capsPath;

static void loadCaps() {
    struct stat st;
    if (g_capsPath.empty() || stat(g_capsPath.c_str(), &st) != 0) {
        g_caps.clear();
        g_capsMtime = 0;
        return;
    }
    const long long mt = (long long)st.st_mtim.tv_sec * 1000000000LL + st.st_mtim.tv_nsec + st.st_ino; // rename → новий inode
    if (mt == g_capsMtime)
        return;
    g_capsMtime = mt;
    g_caps.clear();
    std::ifstream f(g_capsPath);
    float         x, y, w, h, r;
    while (f >> x >> y >> w >> h >> r)
        if (w > 2 && h > 2 && g_caps.size() < 16)
            g_caps.push_back({x, y, w, h, r, 1, 2, 1});
}

static std::map<std::string, std::vector<float>> g_lastMon;

// ── «Матеріал на все вікно» (#223): скло малюється окремим проходом ПІД вікном/віджетом ──
// Параметри матеріалу — ~/.config/hypr/shaders/mgos-glass-under.txt (пише mgset/liquid_shader.py лише при liquid_whole=1).
// Нема файлу → прохід вимкнено, поведінка рівно як v4 (тонка грань через screen_shader).
struct SUnderCfg {
    bool  on = false;
    float m[12] = {0};   // iorR iorG iorB depth | bezel dsp rough facet | fres k 0 0
};
static SUnderCfg   g_under;
static std::string g_underPath;
static long long   g_underMtime = -1;

static void loadUnder() {
    struct stat st;
    if (g_underPath.empty() || stat(g_underPath.c_str(), &st) != 0) {
        g_under.on   = false;
        g_underMtime = -1;
        return;
    }
    const long long mt = (long long)st.st_mtim.tv_sec * 1000000000LL + st.st_mtim.tv_nsec + st.st_ino;
    if (mt == g_underMtime)
        return;
    g_underMtime = mt;
    std::ifstream f(g_underPath);
    SUnderCfg     c;
    int           i = 0;
    while (i < 10 && f >> c.m[i])
        ++i;
    c.on    = (i == 10 && c.m[1] > 1.0f && c.m[3] >= 0.0f);
    g_under = c;
}

static bool underActive(PHLMONITOR mon) {
    return g_under.on && mon && mon->m_transform == WL_OUTPUT_TRANSFORM_NORMAL;
}

// геометрія одного вікна (фізичні px монітора, зверху-вниз); false — не малювати
static bool winReg(PHLWINDOW w, PHLMONITOR mon, SReg& out) {
    if (!w || (!w->m_isMapped && !w->m_fadingOut) || w->isHidden())
        return false; // fullscreen/maximize теж: скло під усім вікном
    if (w->m_realSize->isBeingAnimated() || w->m_realPosition->isBeingAnimated())
        return false;
    Vector2D p = w->m_realPosition->value(), z = w->m_realSize->value();
    float    a  = w->m_alpha->value() * w->m_activeInactiveAlpha->value() * w->m_movingFromWorkspaceAlpha->value();
    auto     ws = w->m_workspace;
    if (ws && !w->m_pinned) {
        p = p + ws->m_renderOffset->value();
        a *= ws->m_alpha->value();
    }
    if (w->m_isFloating && !w->m_pinned)
        p = p + w->m_floatingOffset;
    const float sc = mon->m_scale;
    float       x = p.x - mon->m_position.x, y = p.y - mon->m_position.y, ww = z.x, hh = z.y;
    if (ww < 4 || hh < 4 || a < 0.02f || x > mon->m_size.x || y > mon->m_size.y || x + ww < 0 || y + hh < 0)
        return false;
    float r = std::min<float>(w->rounding(), 30.f);
    out     = {x * sc, y * sc, ww * sc, hh * sc, std::min(r, 0.5f * std::min(ww, hh)) * sc, a, w->m_isFloating ? 1.f : 0.f, 2.f};
    return true;
}

// layersOnly=true — лише віджети mgOS для проходу під ними (без topbar, без вікон)
static void collect(PHLMONITOR mon, std::vector<SReg>& out, bool layersOnly = false) {
    const bool under = underActive(mon);
    const Vector2D origin = mon->m_position;
    const float    sc     = mon->m_scale;
    // rim: 0 — без грані, 1 — грань screen_shader, 2 — скло малює прохід ПІД (screen_shader з WHOLE цю область не чіпає)
    auto           push   = [&](float x, float y, float w, float h, float r, float a, float level, float rim) {
        if ((int)out.size() >= MAXR || w < 4 || h < 4 || a < 0.02f)
            return;
        x -= origin.x;
        y -= origin.y;
        if (x > mon->m_size.x || y > mon->m_size.y || x + w < 0 || y + h < 0)
            return;
        out.push_back({x * sc, y * sc, w * sc, h * sc, std::min(r, 0.5f * std::min(w, h)) * sc, a, level, rim});
    };
    const float lrim = under ? 2.f : 1.f;

    // 1) layer-и overlay(3) → top(2): віджети mgOS (над вікнами)
    for (int lv = 3; lv >= 2; --lv) {
        for (auto& ref : mon->m_layerSurfaceLayers[lv]) {
            auto ls = ref.lock();
            if (!ls || (!ls->m_mapped && !ls->m_fadingOut) || ls->isFadedOut())
                continue;
            auto it = WIDGETS.find(ls->m_namespace);
            if (it == WIDGETS.end())
                continue;
            const auto& s = it->second;
            Vector2D    p = ls->m_realPosition->value(), z = ls->m_realSize->value();
            float       a = ls->m_alpha->value();
            if (ls->m_namespace == "topbar") {
                loadCaps(); // капсули мають точну геометрію → у whole теж скло ПІД ними
                // острівець/OSD (megumin_osd, *_osd) лежить над topbar → скло капсул під ним не малюємо
                std::vector<std::array<float, 4>> cover;
                for (auto& oref : mon->m_layerSurfaceLayers[3]) {
                    auto ol = oref.lock();
                    if (!ol || !ol->m_mapped || ol->isFadedOut())
                        continue;
                    const auto& n = ol->m_namespace;
                    if (n == "megumin_osd" || n == "volume_osd" || n == "brightness_osd" || n == "notify_osd") {
                        Vector2D op = ol->m_realPosition->value(), oz = ol->m_realSize->value();
                        cover.push_back({(float)op.x, (float)op.y, (float)(op.x + oz.x), (float)(op.y + oz.y)});
                    }
                }
                for (auto& c : g_caps) {
                    bool hidden = false;
                    for (auto& o : cover)
                        if (p.x + c.x < o[2] && p.x + c.x + c.w > o[0] && p.y + c.y < o[3] && p.y + c.y + c.h > o[1])
                            hidden = true;
                    if (!hidden)
                        push(p.x + c.x, p.y + c.y, c.w, c.h, c.r, a, 2, lrim);
                }
                continue;
            }
            if (ls->m_namespace == "dock") { // реальна плашка з $XDG_RUNTIME_DIR/mgos-dock-plate
                if (const char* rt = getenv("XDG_RUNTIME_DIR")) {
                    std::ifstream pf(std::string(rt) + "/mgos-dock-plate");
                    float         px, py, pw, ph, pr;
                    if (pf >> px >> py >> pw >> ph >> pr) {
                        push(p.x + px, p.y + py, pw, ph, pr, a, 2, lrim);
                        continue;
                    }
                }
            }
            float x = p.x, y = p.y, w = z.x, h = z.y;
            if (s.pillH > 0) {
                x += s.pillSide;
                w = std::max(40.f, w - 2 * s.pillSide);
                y = y + h - s.pillBottom - s.pillH;
                h = s.pillH;
            }
            // протокол плит (SYSui): $XDG_RUNTIME_DIR/mgos-plate-<namespace> = «x y w h r» (логічні px від кута layer-а)
            if (const char* rt = getenv("XDG_RUNTIME_DIR")) {
                std::ifstream pf(std::string(rt) + "/mgos-plate-" + ls->m_namespace);
                float         px, py, pw, ph, pr;
                if (pf >> px >> py >> pw >> ph >> pr) {
                    if (s.rim)
                        push(p.x + px, p.y + py, pw, ph, pr, a, 2, lrim);
                    continue;
                }
            }
            // без плити: панель усередині великого layer-а → скла НЕ малюємо взагалі (інакше «гігантська склянка»)
            static const std::set<std::string> PANEL_IN_LAYER = {"control_center", "clock_popover", "powermenu", "wp_ribbon", "clipboard",
                                                                 "runner",         "about",         "mgos_welcome", "launch_splash"};
            if (PANEL_IN_LAYER.contains(ls->m_namespace))
                continue;
            if (w >= 0.9f * mon->m_size.x || w * h >= 0.6f * mon->m_size.x * mon->m_size.y)
                continue;
            // без плити: OSD (поверхня ≈ панель) — скло ПІД; інші (wp_ribbon, runner…) поверхня більша за панель →
            // лише тонка грань screen_shader, доки SYSui не пише для них mgos-plate-<ns> (#227)
            const auto& ns    = ls->m_namespace;
            const bool  isOsd = ns == "megumin_osd" || ns == "volume_osd" || ns == "brightness_osd" || ns == "notify_osd";
            push(x, y, w, h, s.radius, a, 2, s.rim ? (isOsd ? lrim : 1.f) : 0.f);
        }
    }
    if (layersOnly)
        return;

    // 1b) «джин» (dock_genie, layer mgos-genie): вікно в цей момент деформує SYSui — рамку скла по справжньому контуру не малюємо
    for (int lv = 0; lv < 4; ++lv)
        for (auto& ref : mon->m_layerSurfaceLayers[lv]) {
            auto ls = ref.lock();
            if (ls && ls->m_mapped && ls->m_namespace == "mgos-genie")
                return;
        }

    // 2) вікна: плаваючі над тайловими; у m_windows пізніші — вище
    for (int pass = 0; pass < 2; ++pass) {
        for (auto it = g_pCompositor->m_windows.rbegin(); it != g_pCompositor->m_windows.rend(); ++it) {
            const auto& w = *it;
            if (!w || (!w->m_isMapped && !w->m_fadingOut) || w->isHidden() || w->m_isFloating != (pass == 0))
                continue;
            if ((w->isFullscreen() && !under) || !g_pHyprRenderer->shouldRenderWindow(w, mon))
                continue;
            Vector2D p = w->m_realPosition->value(), z = w->m_realSize->value();
            // fade × opacity-правило (genie ставить opacity 0 override → рамка зникає разом з вікном) × переїзд між workspace
            float a = w->m_alpha->value() * w->m_activeInactiveAlpha->value() * w->m_movingFromWorkspaceAlpha->value();
            auto     ws = w->m_workspace;
            if (ws && !w->m_pinned) {
                p = p + ws->m_renderOffset->value();
                a *= ws->m_alpha->value();
            }
            if (w->m_isFloating && !w->m_pinned)
                p = p + w->m_floatingOffset;
            // лінза = рівно контур вікна (рамка Hyprland лишається своя, зовні; скло ПІД вікном, без відступів)
            // під час анімації (джин/відкриття/переїзд) і при дивних радіусах — не малюємо: інакше «привид» зі скошеною копією вікна
            if (w->m_realSize->isBeingAnimated() || w->m_realPosition->isBeingAnimated())
                continue;
            push(p.x, p.y, z.x, z.y, std::min<float>(w->rounding(), 30.f), a, w->m_isFloating ? 1.f : 0.f, lrim);
        }
    }
}

// ───────────── прохід «скло під вікном» ─────────────
static const char* UNDER_VS = R"(#version 300 es
precision highp float;
uniform vec4 u_rect;
uniform vec2 u_res;
void main() {
    vec2 c = vec2(float(gl_VertexID & 1), float((gl_VertexID >> 1) & 1));
    vec2 p = u_rect.xy + c * u_rect.zw;
    gl_Position = vec4(p / u_res * 2.0 - 1.0, 0.0, 1.0);
}
)";

// координати FB = фізичні px монітора зверху-вниз (так само, як damage/scissor Hyprland і lg_rect у screen_shader)
static const char* UNDER_FS = R"(#version 300 es
precision highp float;
uniform sampler2D u_tex;   // копія того, що вже намальовано ПІД вікном (шпалери, нижчі вікна)
uniform vec2 u_res;
uniform vec4 u_rect;       // x y w h
uniform vec4 u_par;        // radius alpha scale level
uniform vec4 u_m0;         // iorR iorG iorB depth
uniform vec4 u_m1;         // bezel dsp rough facet
uniform vec4 u_m2;         // fres k
uniform float u_mode;      // 0 — скло під вікном, 1 — світло кромки поверх вікна
out vec4 fragColor;

float sdRound(vec2 p, vec2 b, float r) { vec2 q = abs(p) - b + r; return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - r; }
float sdf(vec2 px) { vec2 b = u_rect.zw * 0.5; return sdRound(px - u_rect.xy - b, b, u_par.x); }
float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
vec2 inRect(vec2 q) { return clamp(q, u_rect.xy + 1.5, u_rect.xy + u_rect.zw - 1.5); }   // вибірка — лише з-під цього ж вікна
// блюр — mip-рівень копії (одна вибірка): м'яка «димка» як у Apple Liquid Glass
vec3 samp(vec2 q, float lod) { return textureLod(u_tex, inRect(q) / u_res, lod).rgb; }
float trace(vec3 nrm, float eta, float thick) {
    vec3 T = refract(vec3(0.0, 0.0, -1.0), nrm, 1.0 / eta);
    return length(T.xy) / max(-T.z, 0.05) * thick;
}

void main() {
    vec2  px = gl_FragCoord.xy;
    float sc = max(u_par.z, 0.5);
    float d  = -sdf(px);                       // відстань від краю вглиб (px)
    if (d < -1.0) discard;
    float aa = clamp(d + 0.5, 0.0, 1.0);
    vec3  IOR = u_m0.xyz; float DEPTH = u_m0.w;
    float BEZEL = u_m1.x, DSP = u_m1.y, ROUGH = u_m1.z, FACET = u_m1.w, FRES = u_m2.x, K = u_m2.y;

    vec2 g = vec2(sdf(px + vec2(2, 0)) - sdf(px - vec2(2, 0)), sdf(px + vec2(0, 2)) - sdf(px - vec2(0, 2)));
    g = length(g) > 1e-4 ? normalize(g) : vec2(0.0, -1.0);   // нормаль назовні
    vec2  c  = u_rect.xy + u_rect.zw * 0.5;
    float mb = 0.5 * min(u_rect.z, u_rect.w);
    // «подушка»: опуклий профіль на всю площу — широка грань (до 55% півширини) + пологий купол у центрі
    float W  = min(mb, clamp(BEZEL * sc * 2.4, 14.0 * sc, 28.0 * sc));   // грань — вузька смуга краю, далі плавно (блюр+купол)
    float x  = clamp(d / W, 0.0, 1.0);          // 0 — край, 1 — пласка середина
    // огранка (кришталь) НЕ квантує заломлення — сходинки давали «квадрати» на фоні; лише іскри на ребрах нижче
    float t  = 1.0 - x;
    float h  = sqrt(max(1.0 - t * t, 0.0));
    float slope = t / max(h, 0.15);
    vec3  nrm = normalize(vec3(g * slope, 1.0));
    if (ROUGH > 0.0) {
        vec2 j = vec2(hash(floor(px * 0.5)), hash(floor(px * 0.5) + 17.0)) - 0.5;
        nrm = normalize(nrm + vec3(j * ROUGH * 0.6, 0.0));
    }
    if (u_mode > 0.5) {
        // прохід ПІСЛЯ вікна: лише світло (кромка, Френель, фаска, райдужка) у вузькій смузі краю — вміст не зсувається й не розмивається
        if (d > W + 2.0) discard;
        float R0o = pow((IOR.g - 1.0) / (IOR.g + 1.0), 2.0);
        float Fo  = R0o + (1.0 - R0o) * pow(1.0 - clamp(nrm.z, 0.0, 1.0), 3.0);
        float lt  = dot(g, normalize(vec2(-0.55, -0.83)));
        float rim = exp(-d * d / (2.0 * sc * sc));
        float ch  = smoothstep(0.0, 1.5 * sc, d) * (1.0 - smoothstep(3.0 * sc, 7.0 * sc, d));
        float hue = fract(atan(g.y, g.x) / 6.28318 + x * 0.8);
        vec3  rb  = 0.5 + 0.5 * cos(6.28318 * (hue + vec3(0.0, 0.33, 0.67)));
        float wv  = clamp(rim * 0.45 * FRES + ch * max(lt, 0.0) * 0.30 * FRES + Fo * FRES * 0.18 * t * t, 0.0, 0.7);
        float ir  = DSP * 0.5 * t * t * FRES;
        vec3  c   = vec3(wv) + rb * ir;              // адитивне світло (premultiplied, alpha мала)
        float A   = clamp(u_par.y, 0.0, 1.0) * aa;
        fragColor = vec4(c * A, wv * 0.6 * A);
        return;
    }
    float thick = DEPTH * sc * 1.4;
    vec2  dome  = (px - c) * (0.05 + 0.05 * K);  // купол: легке збільшення по всій площі (центр теж «лінза»)
    float oR = trace(nrm, IOR.r, thick), oG = trace(nrm, IOR.g, thick), oB = trace(nrm, IOR.b, thick);
    float sR = 1.0 - DSP, sB = 1.0 + DSP;
    // м'який гладкий блюр як в еталоні Apple: глибше у вікні — сильніший, на грані — чіткіше заломлення; іній — найсильніший
    float lod = mix(1.0, 2.6 + 0.8 * K + ROUGH * 1.0, smoothstep(0.0, 0.5, x)) + log2(sc);
    float rad = exp2(lod) * 1.6;
    vec2  q   = px - dome - g * oG;
    vec3  col = vec3(0.0);
    for (int i = 0; i < 8; i++) {                // 8 вибірок по спіралі з mip-рівня → без «квадратиків» mip-фільтра
        float an = float(i) * 2.39996 + hash(floor(px)) * 0.8;
        col += samp(q + vec2(cos(an), sin(an)) * rad * sqrt((float(i) + 0.5) / 8.0), lod);
    }
    col *= 0.125;
    // дисперсія RGB — біля грані (там і видно райдужну кайму заломлення)
    float eR = t * t;
    col.r = mix(col.r, samp(px - dome * sR - g * oR * sR, lod * 0.5).r, eR);
    col.b = mix(col.b, samp(px - dome * sB - g * oB * sB, lod * 0.5).b, eR);
    col *= 1.0 - (0.10 + 0.15 * K);              // легкий темний відтінок під вмістом — текст/іконки читаються
    if (ROUGH > 0.0) {
        float lum = dot(col, vec3(0.299, 0.587, 0.114));
        col = mix(col, vec3(lum), ROUGH * 0.3) + ROUGH * 0.05 + (hash(floor(px)) - 0.5) * ROUGH * 0.08;
    }
    // Френель (Schlick) від нахилу профілю + серпанок від краю вглиб
    float R0 = pow((IOR.g - 1.0) / (IOR.g + 1.0), 2.0);
    float F  = R0 + (1.0 - R0) * pow(1.0 - clamp(nrm.z, 0.0, 1.0), 3.0);
    col = mix(col, vec3(1.0), clamp(F * FRES * 0.45, 0.0, 0.45));
    col = mix(col, vec3(1.0), clamp(R0 * FRES * 1.5 * exp(-d / (W * 0.6)), 0.0, 0.15));
    // райдужка: тонка «плівка» по грані, відтінок за кутом нормалі і глибиною
    float hue = fract(atan(g.y, g.x) / 6.28318 + x * 0.8);
    vec3  rb  = 0.5 + 0.5 * cos(6.28318 * (hue + vec3(0.0, 0.33, 0.67)));
    col += (rb - 0.5) * DSP * 0.30 * pow(t, 2.0) * FRES * (0.4 + 0.6 * K);
    // фаска + блік: світло зверху-ліворуч
    float lit = dot(g, normalize(vec2(-0.55, -0.83)));
    float chamf = smoothstep(0.0, 1.5 * sc, d) * (1.0 - smoothstep(3.0 * sc, 7.0 * sc, d));
    col += vec3(1.0) * chamf * max(lit, 0.0) * 0.30 * FRES;
    col *= 1.0 - chamf * max(-lit, 0.0) * 0.20;
    col += vec3(1.0) * exp(-d * d / (2.4 * sc * sc)) * 0.22 * FRES;
    if (FACET > 0.5)   // кришталь: лише одна тонка іскриста фаска біля краю (без концентричних «рамок» углиб)
        col += vec3(1.0) * exp(-pow((d - 9.0 * sc) / (1.2 * sc), 2.0)) * 0.12 * FRES * max(lit, 0.2);
    vec2 uv = (px - u_rect.xy) / max(u_rect.zw, vec2(1.0));
    col += vec3(exp(-pow(((uv.x + uv.y) * 0.5 - 0.14) / 0.16, 2.0)) * 0.05 * FRES);
    col += vec3(pow(max(dot(nrm, normalize(vec3(-0.5, -0.6, 0.62))), 0.0), 30.0) * 0.12 * FRES);
    float A = clamp(u_par.y, 0.0, 1.0) * aa;
    fragColor = vec4(clamp(col, 0.0, 1.0) * A, A);
}
)";

struct SUnderGL {
    GLuint prog = 0, vao = 0, tex = 0, fbo = 0;
    int    w = 0, h = 0;
    bool   failed = false;
    GLint  uTex = -1, uRes = -1, uRect = -1, uPar = -1, uM0 = -1, uM1 = -1, uM2 = -1, uMode = -1;
};
static SUnderGL g_gl;
static int      g_logN = 0;

static void ulog(const std::string& s) {
    if (g_logN++ > 40)
        return;
    std::ofstream f("/tmp/lgwhole/plugin.log", std::ios::app);
    if (f)
        f << s << "\n";
}

static GLuint compileOne(GLenum type, const char* src) {
    GLuint sh = glCreateShader(type);
    glShaderSource(sh, 1, &src, nullptr);
    glCompileShader(sh);
    GLint ok = 0;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char buf[1024] = {0};
        glGetShaderInfoLog(sh, sizeof(buf) - 1, nullptr, buf);
        ulog(std::string("shader compile failed: ") + buf);
        glDeleteShader(sh);
        return 0;
    }
    return sh;
}

static bool ensureGL(int w, int h) {
    if (g_gl.failed)
        return false;
    if (!g_gl.prog) {
        GLuint vs = compileOne(GL_VERTEX_SHADER, UNDER_VS), fs = compileOne(GL_FRAGMENT_SHADER, UNDER_FS);
        if (!vs || !fs) {
            if (vs) glDeleteShader(vs);
            if (fs) glDeleteShader(fs);
            g_gl.failed = true;
            return false;
        }
        GLuint p = glCreateProgram();
        glAttachShader(p, vs);
        glAttachShader(p, fs);
        glLinkProgram(p);
        glDeleteShader(vs);
        glDeleteShader(fs);
        GLint ok = 0;
        glGetProgramiv(p, GL_LINK_STATUS, &ok);
        if (!ok) {
            ulog("program link failed");
            glDeleteProgram(p);
            g_gl.failed = true;
            return false;
        }
        g_gl.prog = p;
        g_gl.uTex = glGetUniformLocation(p, "u_tex");
        g_gl.uRes = glGetUniformLocation(p, "u_res");
        g_gl.uRect = glGetUniformLocation(p, "u_rect");
        g_gl.uPar = glGetUniformLocation(p, "u_par");
        g_gl.uM0 = glGetUniformLocation(p, "u_m0");
        g_gl.uM1 = glGetUniformLocation(p, "u_m1");
        g_gl.uM2 = glGetUniformLocation(p, "u_m2");
        g_gl.uMode = glGetUniformLocation(p, "u_mode");
        GLint prevVao = 0;
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prevVao);
        glGenVertexArrays(1, &g_gl.vao);
        glBindVertexArray(prevVao);
        ulog("under-glass program ok");
    }
    if (g_gl.w != w || g_gl.h != h || !g_gl.tex) {
        GLint prevTex = 0, prevFb = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevFb);
        if (g_gl.fbo) glDeleteFramebuffers(1, &g_gl.fbo);
        if (g_gl.tex) glDeleteTextures(1, &g_gl.tex);
        glGenTextures(1, &g_gl.tex);
        glBindTexture(GL_TEXTURE_2D, g_gl.tex);
        glTexStorage2D(GL_TEXTURE_2D, 6, GL_RGBA8, w, h);   // 6 mip-рівнів — блюр «димки»
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 5);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glGenFramebuffers(1, &g_gl.fbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_gl.fbo);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_gl.tex, 0);
        const GLenum st = glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, prevFb);
        glBindTexture(GL_TEXTURE_2D, prevTex);
        if (st != GL_FRAMEBUFFER_COMPLETE) {
            ulog("copy fbo incomplete");
            glDeleteFramebuffers(1, &g_gl.fbo);
            glDeleteTextures(1, &g_gl.tex);
            g_gl.fbo = g_gl.tex = 0;
            g_gl.w = g_gl.h = 0;
            return false;
        }
        g_gl.w = w;
        g_gl.h = h;
    }
    return true;
}

class CUnderGlassElement : public IPassElement {
  public:
    CUnderGlassElement(std::vector<SReg>&& regs, float scale, bool overlay = false) : m_regs(std::move(regs)), m_scale(scale), m_overlay(overlay) {}
    virtual ~CUnderGlassElement() = default;

    virtual void draw(const CRegion& damage) {
        if (m_regs.empty() || !g_under.on)
            return;
        CFramebuffer* fb = g_pHyprOpenGL->m_renderData.currentFB;
        if (!fb || !fb->isAllocated())
            return;
        const int W = (int)fb->m_size.x, H = (int)fb->m_size.y;
        if (W < 8 || H < 8 || W > 16384 || H > 16384)
            return;
        while (glGetError() != GL_NO_ERROR) {}
        if (!ensureGL(W, H))
            return;

        // що саме треба малювати: damage ∩ області
        CRegion todo;
        for (auto& r : m_regs)
            todo.add(CBox{r.x, r.y, r.w, r.h});
        todo.intersect(damage);
        todo.intersect(0, 0, W, H);
        if (todo.empty())
            return;
        CBox ext = todo.getExtents();

        GLint prevRead = 0, prevDraw = 0, prevProg = 0, prevVao = 0, prevActive = 0, prevTex = 0, vp[4], sc[4];
        GLint bSrcRGB = 0, bDstRGB = 0, bSrcA = 0, bDstA = 0;
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &prevRead);
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevDraw);
        glGetIntegerv(GL_CURRENT_PROGRAM, &prevProg);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prevVao);
        glGetIntegerv(GL_ACTIVE_TEXTURE, &prevActive);
        glGetIntegerv(GL_VIEWPORT, vp);
        glGetIntegerv(GL_SCISSOR_BOX, sc);
        glGetIntegerv(GL_BLEND_SRC_RGB, &bSrcRGB);
        glGetIntegerv(GL_BLEND_DST_RGB, &bDstRGB);
        glGetIntegerv(GL_BLEND_SRC_ALPHA, &bSrcA);
        glGetIntegerv(GL_BLEND_DST_ALPHA, &bDstA);
        const GLboolean scOn = glIsEnabled(GL_SCISSOR_TEST), blOn = glIsEnabled(GL_BLEND);
        glActiveTexture(GL_TEXTURE0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);

        // 1) копія того, що вже під вікном (лише bbox damage-у)
        const GLuint src = fb->getFBID();
        const int    x0 = std::max(0, (int)std::floor(ext.x)), y0 = std::max(0, (int)std::floor(ext.y));
        const int    x1 = std::min(W, (int)std::ceil(ext.x + ext.w)), y1 = std::min(H, (int)std::ceil(ext.y + ext.h));
        glDisable(GL_SCISSOR_TEST);
        if (!m_overlay) { // світлу кромки поверх вікна копія фону не потрібна
            glBindFramebuffer(GL_READ_FRAMEBUFFER, src);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_gl.fbo);
            glBlitFramebuffer(x0, y0, x1, y1, x0, y0, x1, y1, GL_COLOR_BUFFER_BIT, GL_NEAREST);
            glBindFramebuffer(GL_READ_FRAMEBUFFER, prevRead);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, prevDraw);
        }
        const GLenum blitErr = glGetError();
        if (blitErr != GL_NO_ERROR) {
            ulog(std::format("blit error 0x{:x} src={} {}x{}", blitErr, src, W, H));
        } else {
            // 2) скло: заломлення/дисперсія/Френель по всій площі, вікно ляже зверху штатно
            glUseProgram(g_gl.prog);
            glBindVertexArray(g_gl.vao);
            glBindTexture(GL_TEXTURE_2D, g_gl.tex);
            if (!m_overlay)
                glGenerateMipmap(GL_TEXTURE_2D);
            glUniform1f(g_gl.uMode, m_overlay ? 1.f : 0.f);
            glUniform1i(g_gl.uTex, 0);
            glUniform2f(g_gl.uRes, (float)W, (float)H);
            glUniform4f(g_gl.uM0, g_under.m[0], g_under.m[1], g_under.m[2], g_under.m[3]);
            glUniform4f(g_gl.uM1, g_under.m[4], g_under.m[5], g_under.m[6], g_under.m[7]);
            glUniform4f(g_gl.uM2, g_under.m[8], g_under.m[9], 0.f, 0.f);
            glViewport(0, 0, W, H);
            glEnable(GL_BLEND);
            glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
            glEnable(GL_SCISSOR_TEST);
            // нижчі області першими (m_regs: верхній шар — першим)
            for (auto it = m_regs.rbegin(); it != m_regs.rend(); ++it) {
                const auto& r = *it;
                CRegion     rr;
                rr.add(CBox{r.x, r.y, r.w, r.h});
                rr.intersect(todo);
                if (rr.empty())
                    continue;
                glUniform4f(g_gl.uRect, r.x, r.y, r.w, r.h);
                glUniform4f(g_gl.uPar, r.r, r.a, m_scale, r.level);
                rr.forEachRect([](const pixman_box32_t& b) {
                    glScissor(b.x1, b.y1, b.x2 - b.x1, b.y2 - b.y1);
                    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
                });
            }
            const GLenum e = glGetError();
            if (e != GL_NO_ERROR)
                ulog(std::format("draw error 0x{:x}", e));
        }

        // відновити стан GL, який Hyprland кешує
        glBindTexture(GL_TEXTURE_2D, prevTex);
        glActiveTexture(prevActive);
        glBindVertexArray(prevVao);
        glUseProgram(prevProg);
        glViewport(vp[0], vp[1], vp[2], vp[3]);
        glScissor(sc[0], sc[1], sc[2], sc[3]);
        if (scOn) glEnable(GL_SCISSOR_TEST); else glDisable(GL_SCISSOR_TEST);
        if (blOn) glEnable(GL_BLEND); else glDisable(GL_BLEND);
        glBlendFuncSeparate(bSrcRGB, bDstRGB, bSrcA, bDstA);
    }
    virtual bool needsLiveBlur() {
        return false;
    }
    virtual bool needsPrecomputeBlur() {
        return false;
    }
    virtual const char* passName() {
        return "CMgosUnderGlass";
    }
    virtual std::optional<CBox> boundingBox() {
        if (m_regs.empty())
            return std::nullopt;
        CRegion u;
        for (auto& r : m_regs)
            u.add(CBox{r.x, r.y, r.w, r.h});
        CBox b = u.getExtents();
        const float s = m_scale > 0 ? m_scale : 1.f;
        return CBox{b.x / s, b.y / s, b.w / s, b.h / s};   // логічні px монітора
    }

  private:
    std::vector<SReg> m_regs;
    float             m_scale   = 1.f;
    bool              m_overlay = false;
};

static std::set<void*> g_doneWinPost; // ті, над якими вже намальовано світло кромки
static std::set<void*> g_doneWin;// вікна, під якими вже додано скло в цьому кадрі (tiled мають 2 проходи: main+popup)

static void onRender(void*, SCallbackInfo&, std::any data) {
    const auto stage = std::any_cast<eRenderStage>(data);
    if (stage == RENDER_PRE_WINDOW || stage == RENDER_POST_WINDOW || stage == RENDER_POST_WINDOWS) {
        auto mon = g_pHyprOpenGL->m_renderData.pMonitor.lock();
        if (!underActive(mon) || g_gl.failed)
            return;
        std::vector<SReg> regs;
        if (stage != RENDER_POST_WINDOWS) {
            auto w = g_pHyprOpenGL->m_renderData.currentWindow.lock();
            auto& done = stage == RENDER_PRE_WINDOW ? g_doneWin : g_doneWinPost;
            if (!w || done.contains(w.get()))
                return;
            done.insert(w.get());
            SReg r;
            if (!winReg(w, mon, r))
                return;
            regs.push_back(r);
        } else {
            collect(mon, regs, true);
            std::erase_if(regs, [](const SReg& r) { return r.rim < 1.5f; });
        }
        if (!regs.empty())
            g_pHyprRenderer->m_renderPass.add(makeUnique<CUnderGlassElement>(std::move(regs), mon->m_scale, stage == RENDER_POST_WINDOW));
        return;
    }
    if (stage != RENDER_BEGIN)
        return;
    g_doneWin.clear();
    g_doneWinPost.clear();
    loadUnder();
    const GLuint prog = g_pHyprOpenGL->m_finalScreenShader.program;
    auto         mon  = g_pHyprOpenGL->m_renderData.pMonitor.lock();
    if (!prog || !mon)
        return;
    const GLint locN = glGetUniformLocation(prog, "lg_n");
    if (locN < 0)
        return; // screen_shader не наш
    std::vector<SReg> regs;
    collect(mon, regs);

    // прохід «під» вибирає пікселі з усієї площі вікна → якщо частина вікна в damage, перемалювати його цілим
    // (інакше в незачеплених damage-ем місцях копія містила б старий вміст вікна — «привид» тексту)
    if (underActive(mon)) {
        auto& dmg = g_pHyprOpenGL->m_renderData.damage;
        for (auto& r : regs) {
            if (r.rim < 1.5f)
                continue;
            CRegion box;
            box.add(CBox{r.x, r.y, r.w, r.h});
            if (!box.copy().intersect(dmg).empty())
                dmg.add(box);
        }
    }

    std::vector<float> rect, par;
    for (auto& r : regs) {
        rect.insert(rect.end(), {r.x, r.y, r.w, r.h});
        par.insert(par.end(), {r.r, r.a, r.level, r.rim});
    }
    glProgramUniform1i(prog, locN, (GLint)regs.size());
    if (!regs.empty()) {
        glProgramUniform4fv(prog, glGetUniformLocation(prog, "lg_rect"), regs.size(), rect.data());
        glProgramUniform4fv(prog, glGetUniformLocation(prog, "lg_par"), regs.size(), par.data());
    }
    const GLint locRes = glGetUniformLocation(prog, "lg_res");
    if (locRes >= 0)
        glProgramUniform2f(prog, locRes, mon->m_transformedSize.x, mon->m_transformedSize.y);
    const GLint locSc = glGetUniformLocation(prog, "lg_scale");
    if (locSc >= 0)
        glProgramUniform1f(prog, locSc, mon->m_scale);

    // геометрія змінилась → повна перемальовка наступного кадру (грань ЗОВНІ вікна не входить у його damage)
    std::vector<float> key = rect;
    key.insert(key.end(), par.begin(), par.end());
    key.push_back((float)prog);
    auto& last = g_lastMon[mon->m_name];
    if (last != key) {
        last = key;
        g_pHyprRenderer->damageMonitor(mon);
    }
}

APICALL EXPORT std::string PLUGIN_API_VERSION() {
    return HYPRLAND_API_VERSION;
}

APICALL EXPORT PLUGIN_DESCRIPTION_INFO PLUGIN_INIT(HANDLE handle) {
    PHANDLE = handle;
    if (const char* rt = getenv("XDG_RUNTIME_DIR"))
        g_capsPath = std::string(rt) + "/mgos-topbar-capsules";
    if (const char* home = getenv("HOME"))
        g_underPath = std::string(home) + "/.config/hypr/shaders/mgos-glass-under.txt";
    g_renderHook = HyprlandAPI::registerCallbackDynamic(PHANDLE, "render", onRender);
    return {"mgos-glass", "mgOS Liquid Glass: live window/widget geometry for the glass screen shader", "mgOS", "4.0"};
}

APICALL EXPORT void PLUGIN_EXIT() {
    g_renderHook.reset();
    g_pHyprRenderer->m_renderPass.removeAllOfType("CMgosUnderGlass");
    if (g_gl.fbo) glDeleteFramebuffers(1, &g_gl.fbo);
    if (g_gl.tex) glDeleteTextures(1, &g_gl.tex);
    if (g_gl.vao) glDeleteVertexArrays(1, &g_gl.vao);
    if (g_gl.prog) glDeleteProgram(g_gl.prog);
    g_gl = {};
}
