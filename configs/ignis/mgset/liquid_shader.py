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
    "glass":   dict(name="Скло (крон BK7)", ior=1.517, abbe=64.2, depth=26.0, bezel=12.0, rough=0.00, fres=1.0),
    "diamond": dict(name="Алмаз",           ior=2.417, abbe=55.3, depth=30.0, bezel=14.0, rough=0.00, fres=1.5),
    "water":   dict(name="Вода",            ior=1.333, abbe=55.7, depth=34.0, bezel=16.0, rough=0.00, fres=0.8),
    "frost":   dict(name="Іній (лід)",      ior=1.309, abbe=56.0, depth=22.0, bezel=10.0, rough=0.35, fres=0.7),
}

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


def build_shader(mode, intensity, scale=1.0):
    """v4: геометрія НЕ вшита — приходить з плагіна mgos-glass щокадру (uniform lg_*). Без плагіна lg_n=0 → шейдер прозорий."""
    m = MATERIALS[mode]
    k = max(0.0, min(100.0, float(intensity))) / 100.0
    nr, ng, nb = dispersion_iors(m["ior"], m["abbe"])
    f = lambda v: f"{v:.5f}"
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
const float ROUGH = {f(m['rough'])};
const float FRES  = {f(m['fres'] * max(k, 0.3) * 1.7)};

float sdRound(vec2 p, vec2 b, float r) {{
    vec2 q = abs(p) - b + r;
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - r;
}}
float sdi(int i, vec2 px) {{
    vec2 b = lg_rect[i].zw * 0.5;
    return sdRound(px - lg_rect[i].xy - b, b, lg_par[i].x);
}}
float hash(vec2 p) {{ return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }}

float trace(vec3 nrm, float eta, float thick) {{          // Снелліус: зсув (px) крізь товщину пластини
    vec3 T = refract(vec3(0.0, 0.0, -1.0), nrm, 1.0 / eta);
    return length(T.xy) / max(-T.z, 0.05) * thick;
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
    int ri = -1; float d = 0.0;
    for (int i = 0; i < n; i++) {{
        float di = sdi(i, px);
        if (di < 0.0) {{ if (lg_par[i].w > 0.5 && -di < BZ) {{ ri = i; d = -di; }} break; }}
    }}
    if (ri < 0) {{ fragColor = base; return; }}
    d = BZ - d;                                          // далі як раніше: x=0 — у глибині, x=1 — на самому краю

    vec2 g = vec2(sdi(ri, px + vec2(1, 0)) - sdi(ri, px - vec2(1, 0)),
                  sdi(ri, px + vec2(0, 1)) - sdi(ri, px - vec2(0, 1)));
    g = length(g) > 1e-4 ? normalize(g) : vec2(0.0, -1.0);   // нормаль назовні
    float x = clamp(d / BZ, 0.0, 1.0);                        // 0 — край вікна, 1 — край пластини
    float h = sqrt(max(1.0 - x * x, 0.0));                    // опукла кромка (чверть кола)
    float slope = x / max(h, 0.12);
    vec3 nrm = normalize(vec3(g * slope, 1.0));
    if (ROUGH > 0.0) {{
        vec2 j = vec2(hash(floor(px * 0.5)), hash(floor(px * 0.5) + 17.0)) - 0.5;
        nrm = normalize(nrm + vec3(j * ROUGH, 0.0));
    }}
    float thick = DEPTH * sc * (0.25 + 0.75 * h);
    vec2 gs = g / lg_res;                                      // вибірка ще далі НАЗОВНІ — фон, не вміст вікна
    vec3 col = vec3(texture(tex, clamp(v_texcoord + gs * trace(nrm, IOR.r, thick), 0.0, 1.0)).r,
                    texture(tex, clamp(v_texcoord + gs * trace(nrm, IOR.g, thick), 0.0, 1.0)).g,
                    texture(tex, clamp(v_texcoord + gs * trace(nrm, IOR.b, thick), 0.0, 1.0)).b);
    if (ROUGH > 0.0) col = mix(col, vec3(dot(col, vec3(0.299, 0.587, 0.114))), ROUGH * 0.3) + ROUGH * 0.05;

    float cosT = clamp(nrm.z, 0.0, 1.0);
    float R0 = pow((IOR.g - 1.0) / (IOR.g + 1.0), 2.0);
    float F = R0 + (1.0 - R0) * pow(1.0 - cosT, 5.0);
    col = mix(col, vec3(1.0), clamp(F * FRES * 0.3, 0.0, 0.18));          // чисто біле скло, без кольору
    col += vec3(1.0) * smoothstep(0.62, 0.95, x) * (1.0 - smoothstep(0.95, 1.0, x)) * 0.10 * FRES;  // світла кромка
    float spec = pow(max(dot(nrm, normalize(vec3(-0.5, -0.6, 0.62))), 0.0), 30.0);
    col += vec3(spec * 0.12 * FRES);
    float a = lg_par[ri].y * smoothstep(0.0, 0.2, x) * 1.0;                  // fade разом з вікном; плавно в глибину
    fragColor = vec4(mix(base.rgb, clamp(col, 0.0, 1.0), a), base.a);
}}
"""


def render(mode, intensity, path=SHADER_FILE):
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_suffix(".tmp")
    tmp.write_text(build_shader(mode, intensity))
    tmp.replace(path)
    return path


def write_shader(mode, intensity):
    """Генерує шейдер для режиму; повертає шлях або None (вимкнено). Вантажить плагін mgos-glass (живі геометрії)."""
    if mode not in MATERIALS:
        try:
            STATE_FILE.unlink()
        except FileNotFoundError:
            pass
        return None
    STATE_FILE.parent.mkdir(parents=True, exist_ok=True)
    STATE_FILE.write_text(json.dumps({"mode": mode, "intensity": float(intensity)}))
    render(mode, intensity)
    if os.environ.get("HYPRLAND_INSTANCE_SIGNATURE"):
        load_plugin()
    return str(SHADER_FILE)


if __name__ == "__main__":  # python3 liquid_shader.py glass 60 → згенерувати і надрукувати шлях
    print(write_shader(sys.argv[1] if len(sys.argv) > 1 else "glass", sys.argv[2] if len(sys.argv) > 2 else 60))
    for k_, m_ in MATERIALS.items():
        print(k_, "IOR RGB=%.4f/%.4f/%.4f" % dispersion_iors(m_["ior"], m_["abbe"]), "R0=%.4f" % schlick_r0(m_["ior"]))
