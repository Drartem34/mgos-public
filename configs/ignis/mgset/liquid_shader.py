"""mgOS «Рідке скло» v3 (BETA): заломлення ПО КОНТУРАХ реальних вікон і віджетів (власний GLSL screen_shader Hyprland).

Архітектура v3 (виправлення v2):
  * Всередині вікна/віджета — НІЧОГО не спотворюємо (лише блюр Hyprland через layerrule) → вміст не «пливе».
  * Тільки грань (bezel) по SDF скругленого прямокутника з реальним radius заломлює ФОН ЗЗОВНІ: зсув UV
    направлений назовні за нормаллю краю, довжина = Снелліус (refract, n_λ) × товщина профілю, і не менша
    за відстань до краю — у грані видно стиснутий фон, а не власні пікселі віджета.
  * Дисперсія RGB з числа Аббе, Френель Schlick, внутрішнє відбиття (TIR) — лише як підсвітка грані,
    без дзеркальної вибірки (через неї в v2 був ghosting на шпалері).
  * Геометрія: вікна поточних воркспейсів (hyprctl clients, rounding з decoration:rounding) + layer-и mgOS
    за namespace (dock-пігулка, OSD, popover, cc…). topbar НЕ малюється одним прямокутником на всю ширину.
v4: геометрія вже НЕ вшивається в шейдер і демона немає. Hyprland-плагін mgos-glass
  (~/.local/share/mgos/plugins/mgos-glass) щокадру передає живі анімовані рамки вікон/віджетів у uniform lg_*,
  тож лінза рухається разом з вікном (workspace, move, resize, fade). Лінза — пластина ПІД вікном: грань лише
  ЗОВНІ контуру (border_size не змінюється, вікно не меншає), колір грані — чисто білий.
"""
import json
import os
import subprocess
import sys
from pathlib import Path

SHADER_DIR = Path.home() / ".config" / "hypr" / "shaders"
SHADER_FILE = SHADER_DIR / "mgos-glass-v4.frag"  # нове ім'я: старий демон v3 бачить «не наш» шейдер і сам виходить
STATE_FILE = SHADER_DIR / "liquid-glass.json"
PLUGIN_SO = Path.home() / ".local" / "share" / "mgos" / "plugins" / "mgos-glass" / "mgos-glass.so"

# n_d (589 нм), число Аббе V_d, товщина лінзи (px логічні), ширина грані (px), шорсткість, підсилення Френеля
MATERIALS = {
    "glass":   dict(name="Скло (крон BK7)", ior=1.517, abbe=64.2, depth=26.0, bezel=11.0, rough=0.00, fres=1.0,
                    prof=3.0, gloss=0.26, dboost=4.0, spread=5.0, spec=1.0, caus=0.8),
    "diamond": dict(name="Алмаз",           ior=2.417, abbe=55.3, depth=30.0, bezel=12.0, rough=0.00, fres=1.5,
                    prof=2.6, gloss=0.17, dboost=11.0, spread=9.0, spec=1.6, caus=1.3),
    "water":   dict(name="Вода",            ior=1.333, abbe=55.7, depth=30.0, bezel=13.0, rough=0.00, fres=0.8,
                    prof=2.0, gloss=0.32, dboost=3.0, spread=4.0, spec=0.8, caus=1.0, wave=1.0),
    "frost":   dict(name="Іній (лід)",      ior=1.309, abbe=56.0, depth=22.0, bezel=10.0, rough=0.35, fres=0.7,
                    prof=3.0, gloss=0.62, dboost=1.5, spread=2.0, spec=0.6, caus=0.4),
    # свинцевий кришталь (24% PbO): n_d≈1.62, низьке число Аббе (≈33) → сильна дисперсія («райдуга»), огранка facet=ступенів
    "crystal": dict(name="Кришталь (свинцевий)", ior=1.62, abbe=33.0, depth=32.0, bezel=14.0, rough=0.00, fres=1.3, facet=4,
                    prof=2.4, gloss=0.22, dboost=7.0, spread=7.0, spec=1.3, caus=1.1),
}
# prof — показник супереліпса профілю кромки h(x)=(1-x^P)^(1/P); gloss — шорсткість GGX; dboost — художнє підсилення
# дисперсії (Коші); spread — макс. розкид R..B, px (без «розсипу»); spec/caus — сила бліку/каустики; wave — хвилі (вода)

# 5 довжин хвиль (мкм) і їхній внесок у R,G,B (сума по кожному каналу = 1 → білий лишається білим, без кольорових смуг)
SPECTRUM = [(0.64, (0.55, 0.00, 0.00)), (0.59, (0.40, 0.35, 0.00)), (0.55, (0.05, 0.45, 0.05)),
            (0.50, (0.00, 0.20, 0.40)), (0.45, (0.00, 0.00, 0.55))]


def spectral_iors(ior, abbe, boost):
    """n(λ) за Коші n=A+B/λ², B з числа Аббе (лінії F 486 і C 656 нм), розкид підсилено boost."""
    b = (ior - 1.0) / abbe / (1 / 0.48613 ** 2 - 1 / 0.65627 ** 2)
    return [ior + boost * b * (1 / l ** 2 - 1 / 0.58756 ** 2) for l, _ in SPECTRUM]

# mgOS-віджети: namespace → радіус кутів, «пігулка» всередині layer-поверхні. rim=False — лише блюр, без грані
WIDGETS = {
    "topbar": dict(radius=10.0, rim=False),   # капсули всередині GTK — геометрії ззовні немає; суцільну лінію не малюємо
    "dock": dict(radius=20.0, pill=(62.0, 8.0, 0.0)),  # висота пігулки, відступ знизу, бічний відступ
    "control_center": dict(radius=22.0), "runner": dict(radius=18.0), "powermenu": dict(radius=22.0),
    "clipboard": dict(radius=18.0), "clock_popover": dict(radius=22.0), "wp_ribbon": dict(radius=18.0),
    "megumin_osd": dict(radius=18.0), "volume_osd": dict(radius=18.0), "brightness_osd": dict(radius=18.0),
    "notify_osd": dict(radius=18.0), "dock_cards": dict(radius=18.0), "dock_stash": dict(radius=18.0),
    "about": dict(radius=22.0), "mgos_welcome": dict(radius=22.0), "launch_splash": dict(radius=30.0),
}
BLUR_RULES = [f"blur on, ignore_alpha 0.25, match:namespace {ns}" for ns in WIDGETS] + \
             ["xray on, match:namespace topbar", "xray off, match:namespace dock"]
MAX_REGIONS = 32  # = MAXR у плагіні


def dispersion_iors(ior, abbe):
    """Показники для R/G/B з числа Аббе: Δn = (n_d-1)/V_d між лініями C (656 нм) і F (486 нм)."""
    dn = (ior - 1.0) / abbe
    dn *= 7.0   # художнє підсилення: реальний розкид завеликий для ока
    return ior - 0.5 * dn, ior, ior + 0.5 * dn


def schlick_r0(ior):
    return ((ior - 1.0) / (ior + 1.0)) ** 2


def _hypr(cmd):
    """Запит до Hyprland через сокет (без fork hyprctl); фолбек — hyprctl."""
    sig, rt = os.environ.get("HYPRLAND_INSTANCE_SIGNATURE"), os.environ.get("XDG_RUNTIME_DIR")
    if sig and rt:
        import socket
        try:
            with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as s:
                s.settimeout(1.0)
                s.connect(f"{rt}/hypr/{sig}/.socket.sock")
                s.sendall(cmd.encode())
                buf = b""
                while True:
                    ch = s.recv(65536)
                    if not ch:
                        break
                    buf += ch
                return buf.decode(errors="replace")
        except OSError:
            pass
    try:
        parts = cmd.split("/", 1)[1].split(" ") if cmd.startswith("j/") else cmd.split(" ")
        args = ["hyprctl"] + parts + (["-j"] if cmd.startswith("j/") else [])
        return subprocess.run(args, capture_output=True, text=True, timeout=2).stdout
    except Exception:
        return ""


def _hj(cmd):
    try:
        return json.loads(_hypr("j/" + cmd))
    except Exception:
        return None


def plugin_loaded():
    return "mgos-glass" in _hypr("plugin list")


def load_plugin():
    """Плагін mgos-glass (живі геометрії кожного кадру). Лише mgOS, не kiosk."""
    if os.environ.get("MGOS_KIOSK") or not PLUGIN_SO.exists():
        return False
    if plugin_loaded():
        return True
    _hypr(f"plugin load {PLUGIN_SO}")
    return plugin_loaded()


def build_shader(mode, intensity, scale=1.0, whole=False):
    """v4: геометрія НЕ вшита — приходить з плагіна mgos-glass щокадру (uniform lg_*). Без плагіна lg_n=0 → шейдер прозорий."""
    m = MATERIALS[mode]
    k = max(0.0, min(100.0, float(intensity))) / 100.0
    nr, ng, nb = dispersion_iors(m["ior"], m["abbe"])
    f = lambda v: f"{v:.5f}"
    # спектр (#224): 5 довжин хвиль, кожна зі своїм n(λ); LF — частка розкиду R..B для кожної
    ns = spectral_iors(m["ior"], m["abbe"], m.get("dboost", 4.0))
    span = (ns[-1] - ns[0]) or 1.0
    lf = ", ".join(f((v - ns[2]) / span) for v in ns)
    lw = ", ".join(f"vec3({f(w[0])}, {f(w[1])}, {f(w[2])})" for _, w in SPECTRUM)
    kl = k ** 0.6   # плавне масштабування світлових ефектів слайдером (0 → нічого)
    return f"""#version 300 es
// mgOS «Рідке скло» v4 — {m['name']}: n_d={m['ior']}, V_d={m['abbe']}. Згенеровано mgset/liquid_shader.py — не редагувати.
// Лінза — скляна пластина ПІД вікном/віджетом, трохи більша за нього: видно лише її грань ЗОВНІ контуру.
precision highp float;
in vec2 v_texcoord;
uniform sampler2D tex;
out vec4 fragColor;

uniform int  lg_n;            // кількість областей (плагін mgos-glass, кожен кадр)
uniform vec4 lg_rect[{MAX_REGIONS}];      // x, y, w, h — фізичні px монітора, зверху-вниз; порядок — від верхнього шару
uniform vec4 lg_par[{MAX_REGIONS}];       // radius, alpha, level (0 тайл, 1 плав., 2 віджет), rim
uniform vec2 lg_res;
uniform float lg_scale;         // масштаб монітора (BEZEL/DEPTH задані в логічних px)

const vec3  IOR   = vec3({f(nr)}, {f(ng)}, {f(nb)});
const float DEPTH = {f(m['depth'] * k * 1.8)};
const float BEZEL = {f(m['bezel'] * max(k, 0.3) * 1.0)};
const float DSP   = {f(min(0.5, 20.0 / m['abbe']))};   // розкид зміщення R/B відносно G (дисперсія)
const float ROUGH = {f(m['rough'])};
const float FACET = {f(m.get('facet', 0))};
const float FRES  = {f(m['fres'] * max(k, 0.3) * 1.7)};
const bool  WHOLE = {'true' if whole else 'false'};   // «Матеріал на все вікно»: колірні властивості матеріалу по всій площі (без зсуву UV)
// #224 фізика грані: профіль-супереліпс, спектр із 5 хвиль, GGX, каустика, rim
const float PROF  = {f(m.get('prof', 3.0))};          // P супереліпса h(x)=(1-x^P)^(1/P)
const float NRED  = {f(ns[0])};                         // n(640 нм)
const float NBLUE = {f(ns[-1])};                        // n(450 нм)
const float SPREAD = {f(m.get('spread', 5.0))};       // макс. розкид R..B, px
const float LF[5] = float[5]({lf});
const vec3  LW[5] = vec3[5]({lw});
const float GLOSS = {f(m.get('gloss', 0.3))};
const float SPECK = {f(m.get('spec', 1.0) * kl)};
const float CAUSK = {f(m.get('caus', 1.0) * kl)};
const float LITK  = {f(m['fres'] * kl)};
const float WAVE  = {f(m.get('wave', 0.0))};
const float TINT  = {f(0.24 * kl / 0.794)};           // затемнення фону всередині скла (≈20% при 68), лише WHOLE

float sdRound(vec2 p, vec2 b, float r) {{
    r = clamp(r, 0.0, min(b.x, b.y));
    vec2 q = abs(p) - b + r;
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - r;
}}
float sdi(int i, vec2 px) {{
    vec2 b = lg_rect[i].zw * 0.5;
    return sdRound(px - lg_rect[i].xy - b, b, lg_par[i].x);
}}
vec2 sdGrad(int i, vec2 px) {{
    vec2 b = lg_rect[i].zw * 0.5;
    float r = clamp(lg_par[i].x, 0.0, min(b.x, b.y));
    vec2 p = px - lg_rect[i].xy - b;
    vec2 q = abs(p) - b + r;
    vec2 s = vec2(p.x >= 0.0 ? 1.0 : -1.0, p.y >= 0.0 ? 1.0 : -1.0);
    if (q.x > 0.0 || q.y > 0.0) {{
        vec2 m = max(q, 0.0);
        float len = length(m);
        return len > 1e-5 ? s * (m / len) : s * normalize(vec2(1.0, 1.0));
    }}
    return q.x > q.y ? vec2(s.x, 0.0) : vec2(0.0, s.y);
}}
float hash(vec2 p) {{ return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }}
float vnoise(vec2 p) {{
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + vec2(1.0, 0.0)), u.x),
               mix(hash(i + vec2(0.0, 1.0)), hash(i + vec2(1.0, 1.0)), u.x), u.y);
}}
vec3 wholeFx(vec3 col, vec2 px, int ri, float din, vec2 g, float bz) {{
    // лише колір/яскравість — вибірка текстури НЕ зміщується, текст вікна на місці
    float t = exp(-din / (bz * 5.0));                                   // градієнт від краю вглиб
    vec2 uv = (px - lg_rect[ri].xy) / max(lg_rect[ri].zw, vec2(1.0));
    float R0 = pow((IOR.g - 1.0) / (IOR.g + 1.0), 2.0);
    col = mix(col, vec3(1.0), clamp(R0 * FRES * 1.2 * t, 0.0, 0.12));   // Френель-серпанок від краю
    float dg = (uv.x + uv.y) * 0.5;
    col += vec3(exp(-pow((dg - 0.14) / 0.16, 2.0)) * 0.05 * FRES);      // діагональний блік (світло зверху-ліворуч)
    float lit = dot(g, normalize(vec2(-0.55, -0.83)));
    col += vec3(0.9, 0.25, -0.5) * lit * DSP * 0.10 * t * FRES;         // тонована дисперсійна підсвітка
    if (ROUGH > 0.0) {{
        float lum = dot(col, vec3(0.299, 0.587, 0.114));
        col = mix(col, vec3(lum), ROUGH * 0.3) + ROUGH * 0.05;
        col += (hash(floor(px)) - 0.5) * ROUGH * 0.10;                   // зерно інею
    }}
    return col;
}}

float trace(vec3 nrm, float eta, float thick) {{          // Снелліус: зсув (px) крізь товщину пластини
    vec3 T = refract(vec3(0.0, 0.0, -1.0), nrm, 1.0 / eta);
    return length(T.xy) / max(-T.z, 0.05) * thick;
}}
float profH(float x) {{ return pow(max(1.0 - pow(clamp(x, 0.0, 1.0), PROF), 0.0), 1.0 / PROF); }}
float profSlope(float x) {{   // -dh/dx супереліпса: 0 у плоскому центрі (C1-перехід), крута біля краю
    float xc = clamp(x, 1e-4, 0.985);
    return min(pow(xc, PROF - 1.0) * pow(1.0 - pow(xc, PROF), 1.0 / PROF - 1.0), 5.0);
}}
float facetSlope(float i) {{ return (profH(i / FACET) - profH((i + 1.0) / FACET)) * FACET; }}   // хорда грані
vec3 tintFx(vec3 c, int ri, float t) {{   // легкий темний відтінок + насиченість фону: вміст (іконки/текст) читається
    if (lg_par[ri].z < 0.5 || t <= 0.0) return c;                      // лише плаваючі вікна й віджети, не тайли
    float lum = dot(c, vec3(0.299, 0.587, 0.114));
    c = mix(vec3(lum), c, 1.0 + 0.8 * t);                              // +насиченість
    return clamp(c * (1.0 - t * (1.0 - 0.75 * smoothstep(0.55, 0.9, lum))), 0.0, 1.0);   // яскраве (текст/іконки) майже не темніє
}}

void main() {{
    vec4 base = texture(tex, v_texcoord);
    int n = min(lg_n, {MAX_REGIONS});
    if (n <= 0 || DEPTH <= 0.0 || lg_res.x < 1.0) {{ fragColor = base; return; }}
    vec2 px = v_texcoord * lg_res;
    float sc = lg_scale > 0.0 ? lg_scale : 1.0;
    float BZ = BEZEL * sc;

    // v4.1: скло лежить ПІД вікном/віджетом, рівно в його контурі — назовні НІЧОГО не малюється (без відступів).
    // Видно лише тонку грань по внутрішньому краю верхньої області, що містить піксель.
    int ri = -1; float d = 0.0, din = 0.0; bool inner = false;
    for (int i = 0; i < n; i++) {{
        float di = sdi(i, px);
        float bzi = min(BZ, 0.7 * max(lg_par[i].x, 2.0));    // грань не ширша за 70% радіуса — інакше сингулярність нормалі в кутах («крапки»)
        if (di < 0.0 && WHOLE && lg_par[i].w > 1.5) break;   // #223: це скло малює плагін ПІД вікном — тут вміст не чіпаємо
        if (di < 0.0) {{ if (lg_par[i].w > 0.5 && (WHOLE || -di < bzi)) {{ ri = i; d = -di; BZ = bzi; din = -di; inner = -di >= bzi; }} break; }}
    }}
    if (ri < 0) {{ fragColor = base; return; }}
    if (inner) {{   // «на все вікно»: глибше за грань — лише колірні властивості матеріалу
        vec2 gi = vec2(sdi(ri, px + vec2(2, 0)) - sdi(ri, px - vec2(2, 0)), sdi(ri, px + vec2(0, 2)) - sdi(ri, px - vec2(0, 2)));
        gi = length(gi) > 1e-4 ? normalize(gi) : vec2(0.0, -1.0);
        fragColor = vec4(mix(base.rgb, clamp(wholeFx(base.rgb, px, ri, din, gi, BZ), 0.0, 1.0), lg_par[ri].y), base.a);
        fragColor.rgb = tintFx(fragColor.rgb, ri, TINT * lg_par[ri].y);
        return;
    }}
    d = BZ - d;                                          // далі як раніше: x=0 — у глибині, x=1 — на самому краю

    vec2 g = sdGrad(ri, px);                                  // точна аналітична нормаль SDF без стрибків у кутах
    float x = clamp(d / BZ, 0.0, 1.0);                        // 1 — край вікна, 0 — внутрішній кінець грані
    float pxu = sc / BZ;                                       // 1 фізичний px у координаті x
    // (1) профіль — опукла лінза-супереліпс h(x)=(1-x^P)^(1/P): плоский центр (h'=0) плавно → крута кромка
    float h = profH(x);
    float slope, slope1;
    if (FACET > 0.5) {{   // кришталь: плоскі грані (хорди профілю), ребро розмите на ~1 px — без іскор на дугах
        float fu = x * FACET;
        float fi = min(floor(fu), FACET - 1.0), ff = fu - fi;
        float db = min(ff, 1.0 - ff) * BZ / (FACET * sc);
        float nb = clamp(ff > 0.5 ? fi + 1.0 : fi - 1.0, 0.0, FACET - 1.0);
        slope = mix(facetSlope(fi), facetSlope(nb), 0.5 * (1.0 - smoothstep(0.0, 1.0, db)));
        slope1 = slope;
    }} else {{
        slope = profSlope(x);
        slope1 = profSlope(x + pxu);
    }}
    vec2 tg = vec2(-g.y, g.x);
    vec2 tilt = g * slope;
    vec2 dir = g;
    if (WAVE > 0.0) {{   // вода: м'які хвилі вздовж контуру (повільний синусоїдальний рельєф)
        vec2 q = px / sc;
        float w = sin(dot(q, vec2(0.061, 0.043))) * sin(dot(q, vec2(-0.037, 0.071)) + 1.7);
        tilt += (g * 0.5 + tg) * w * WAVE * (0.25 + 0.2 * slope);
        dir = normalize(g + tg * w * WAVE * 0.25);
    }}
    if (ROUGH > 0.0) {{   // іній: плавний шум нормалі (value noise, без попіксельних «іскор»)
        vec2 np = px * (0.35 / sc);
        tilt += (vec2(vnoise(np), vnoise(np + vec2(17.3, 9.1))) - 0.5) * ROUGH * 1.6 * smoothstep(0.0, 1.5 * sc, din);
    }}
    vec3 nrm = normalize(vec3(tilt, 1.0));

    // (2) заломлення за Снеллом крізь товщину пластини + дисперсія: 5 довжин хвиль, кожна зі своїм n(λ)
    float thick = DEPTH * sc * (0.2 + 0.8 * h);
    float o0 = din + 2.0 * sc + trace(nrm, IOR.g, thick);       // вибірка завжди ЗА краєм вікна (фон, не вміст)
    float dT = clamp(trace(nrm, NBLUE, thick) - trace(nrm, NRED, thick), 0.0, SPREAD * sc);   // обмежений розкид — без «розсипу»
    vec2 uvMin = vec2(0.5) / lg_res;
    vec2 uvMax = vec2(1.0) - uvMin;
    vec2 gs = dir / lg_res;
    vec3 col = vec3(0.0);
    for (int s = 0; s < 5; s++)
        col += LW[s] * texture(tex, clamp(v_texcoord + gs * (o0 + dT * LF[s]), uvMin, uvMax)).rgb;
    if (ROUGH > 0.0) col = mix(col, vec3(dot(col, vec3(0.299, 0.587, 0.114))), ROUGH * 0.35) + ROUGH * 0.06;

    // (3) Френель (Schlick), GGX-блік від світла зверху-ліворуч (+ слабке контрсвітло), каустика, внутрішня тінь, rim
    float R0 = pow((IOR.g - 1.0) / (IOR.g + 1.0), 2.0);
    float F = R0 + (1.0 - R0) * pow(1.0 - clamp(nrm.z, 0.0, 1.0), 5.0);
    col = mix(col, vec3(0.93, 0.96, 1.0), clamp(F * LITK * 0.9, 0.0, 0.45));
    float lit = dot(g, normalize(vec2(-0.55, -0.83)));
    float ga = GLOSS * GLOSS;
    float dn = abs(slope1 - slope) / (1.0 + slope * slope);   // зміна нормалі за 1 px → ширший блік (без мерехтливих точок)
    float a2 = ga * ga + 0.5 * dn * dn;
    vec3 L1 = normalize(vec3(-0.42, -0.62, 0.66)), L2 = normalize(vec3(0.42, 0.62, 0.66));
    vec3 H1 = normalize(L1 + vec3(0.0, 0.0, 1.0)), H2 = normalize(L2 + vec3(0.0, 0.0, 1.0));
    float n1 = max(dot(nrm, H1), 0.0), n2 = max(dot(nrm, H2), 0.0);
    float D1 = a2 / (3.14159 * pow(n1 * n1 * (a2 - 1.0) + 1.0, 2.0));
    float D2 = a2 / (3.14159 * pow(n2 * n2 * (a2 - 1.0) + 1.0, 2.0));
    float Fh = R0 + (1.0 - R0) * pow(1.0 - dot(L1, H1), 5.0);
    float spec = Fh * 0.25 * (D1 * max(dot(nrm, L1), 0.0) + 0.35 * D2 * max(dot(nrm, L2), 0.0));
    col += vec3(1.0, 0.98, 0.94) * min(spec * SPECK, 0.9);
    float sx = max(0.08, 1.2 * pxu);
    float caus = exp(-pow((x - 0.32) / sx, 2.0));              // каустика: світло, сфокусоване кромкою, біля внутрішнього краю фаски
    col += vec3(1.0, 0.97, 0.90) * caus * (0.04 + 0.20 * max(-lit, 0.0)) * CAUSK;
    float shad = smoothstep(0.32, 0.55, x) * (1.0 - smoothstep(0.72, 0.95, x));
    col *= 1.0 - shad * (0.05 + 0.18 * max(-lit, 0.0)) * min(LITK, 1.2);   // внутрішня тінь (TIR) на тіньовому боці
    if (FACET > 0.5) {{   // ребра огранки: лінія ~1 px (гаусс у фізичних px — однакова товщина і на дугах)
        float db = abs(fract(x * FACET + 0.5) - 0.5) * BZ / (FACET * sc);
        float fmask = smoothstep(0.10, 0.25, x) * (1.0 - smoothstep(0.90, 1.0, x));
        col += vec3(1.0) * exp(-db * db * 1.4) * fmask * (0.05 + 0.20 * max(lit, 0.0)) * LITK;
    }}
    float rd = (din / sc - 0.6) / 0.65;
    col += vec3(1.0) * exp(-rd * rd) * (0.16 + 0.45 * max(lit, 0.0) + 0.22 * max(-lit, 0.0)) * LITK;   // тонкий яскравий rim-light по контуру
    if (WHOLE) col = wholeFx(col, px, ri, din, g, BZ);
    // (4) AA: зовнішній край ~1 фізичний px; плавний вхід у плоску частину
    float a = lg_par[ri].y * smoothstep(0.0, 0.3, x) * smoothstep(0.0, sc, din);
    fragColor = vec4(mix(base.rgb, clamp(col, 0.0, 1.0), a), base.a);
    if (WHOLE) fragColor.rgb = tintFx(fragColor.rgb, ri, TINT * lg_par[ri].y * (1.0 - smoothstep(0.0, 1.0, x)));   // tint вгасає до кромки
}}
"""


UNDER_FILE = SHADER_DIR / "mgos-glass-under.txt"  # #223: параметри проходу «скло під вікном» для плагіна (є лише при whole)


def under_params(mode, intensity):
    """Ті самі константи, що в build_shader: iorR iorG iorB depth bezel dsp rough facet fres k."""
    m = MATERIALS[mode]
    k = max(0.0, min(100.0, float(intensity))) / 100.0
    nr, ng, nb = dispersion_iors(m["ior"], m["abbe"])
    return [nr, ng, nb, m["depth"] * k * 1.8, m["bezel"] * max(k, 0.3), min(0.5, 20.0 / m["abbe"]),
            m["rough"], float(m.get("facet", 0)), m["fres"] * max(k, 0.3) * 1.7, k]


def write_under(mode, intensity, whole):
    if whole and mode in MATERIALS:
        tmp = UNDER_FILE.with_suffix(".tmp")
        tmp.write_text(" ".join(f"{v:.5f}" for v in under_params(mode, intensity)) + "\n")
        tmp.replace(UNDER_FILE)
    else:
        try:
            UNDER_FILE.unlink()
        except FileNotFoundError:
            pass


def render(mode, intensity, path=SHADER_FILE, whole=False):
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_suffix(".tmp")
    tmp.write_text(build_shader(mode, intensity, whole=whole))
    tmp.replace(path)
    return path


def write_shader(mode, intensity, whole=False):
    """Генерує шейдер для режиму; повертає шлях або None (вимкнено). Вантажить плагін mgos-glass (живі геометрії)."""
    if mode not in MATERIALS:
        try:
            STATE_FILE.unlink()
        except FileNotFoundError:
            pass
        write_under(mode, 0, False)
        return None
    STATE_FILE.parent.mkdir(parents=True, exist_ok=True)
    STATE_FILE.write_text(json.dumps({"mode": mode, "intensity": float(intensity), "whole": bool(whole)}))
    write_under(mode, intensity, whole)
    render(mode, intensity, whole=whole)
    if os.environ.get("HYPRLAND_INSTANCE_SIGNATURE"):
        load_plugin()
    return str(SHADER_FILE)


if __name__ == "__main__":  # python3 liquid_shader.py glass 60 → згенерувати і надрукувати шлях
    print(write_shader(sys.argv[1] if len(sys.argv) > 1 else "glass", sys.argv[2] if len(sys.argv) > 2 else 60))
    for k_, m_ in MATERIALS.items():
        print(k_, "IOR RGB=%.4f/%.4f/%.4f" % dispersion_iors(m_["ior"], m_["abbe"]), "R0=%.4f" % schlick_r0(m_["ior"]))
