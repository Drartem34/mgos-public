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

static void collect(PHLMONITOR mon, std::vector<SReg>& out) {
    const Vector2D origin = mon->m_position;
    const float    sc     = mon->m_scale;
    auto           push   = [&](float x, float y, float w, float h, float r, float a, float level, bool rim) {
        if ((int)out.size() >= MAXR || w < 4 || h < 4 || a < 0.02f)
            return;
        x -= origin.x;
        y -= origin.y;
        if (x > mon->m_size.x || y > mon->m_size.y || x + w < 0 || y + h < 0)
            return;
        out.push_back({x * sc, y * sc, w * sc, h * sc, std::min(r, 0.5f * std::min(w, h)) * sc, a, level, rim ? 1.f : 0.f});
    };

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
                loadCaps();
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
                        push(p.x + c.x, p.y + c.y, c.w, c.h, c.r, a, 2, true);
                }
                continue;
            }
            if (ls->m_namespace == "dock") { // реальна плашка з $XDG_RUNTIME_DIR/mgos-dock-plate
                if (const char* rt = getenv("XDG_RUNTIME_DIR")) {
                    std::ifstream pf(std::string(rt) + "/mgos-dock-plate");
                    float         px, py, pw, ph, pr;
                    if (pf >> px >> py >> pw >> ph >> pr) {
                        push(p.x + px, p.y + py, pw, ph, pr, a, 2, true);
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
            push(x, y, w, h, s.radius, a, 2, s.rim);
        }
    }

    // 2) вікна: плаваючі над тайловими; у m_windows пізніші — вище
    for (int pass = 0; pass < 2; ++pass) {
        for (auto it = g_pCompositor->m_windows.rbegin(); it != g_pCompositor->m_windows.rend(); ++it) {
            const auto& w = *it;
            if (!w || (!w->m_isMapped && !w->m_fadingOut) || w->isHidden() || w->m_isFloating != (pass == 0))
                continue;
            if (w->isFullscreen() || !g_pHyprRenderer->shouldRenderWindow(w, mon))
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
            push(p.x, p.y, z.x, z.y, w->rounding(), a, w->m_isFloating ? 1.f : 0.f, true);
        }
    }
}

static void onRender(void*, SCallbackInfo&, std::any data) {
    if (std::any_cast<eRenderStage>(data) != RENDER_BEGIN)
        return;
    const GLuint prog = g_pHyprOpenGL->m_finalScreenShader.program;
    auto         mon  = g_pHyprOpenGL->m_renderData.pMonitor.lock();
    if (!prog || !mon)
        return;
    const GLint locN = glGetUniformLocation(prog, "lg_n");
    if (locN < 0)
        return; // screen_shader не наш
    std::vector<SReg> regs;
    collect(mon, regs);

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
    g_renderHook = HyprlandAPI::registerCallbackDynamic(PHANDLE, "render", onRender);
    return {"mgos-glass", "mgOS Liquid Glass: live window/widget geometry for the glass screen shader", "mgOS", "4.0"};
}

APICALL EXPORT void PLUGIN_EXIT() {
    g_renderHook.reset();
}
