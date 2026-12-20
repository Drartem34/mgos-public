"""mgOS Налаштування — константи й бекенди: теми, blur, scale, fan, MFG, бінди, звуки.
Частина settings.py (поділ #141, AUDIT_BIGFILES §1.2). Імена спільні через `from mgset.<попередній> import *`."""
import sys
import json
import subprocess
import os
import pwd
import glob
import shutil
from pathlib import Path
from PyQt6.QtWidgets import (QApplication, QWidget, QHBoxLayout, QVBoxLayout, QGridLayout,
                             QLabel, QPushButton, QFrame, QAbstractButton, QLineEdit,
                             QStackedWidget, QColorDialog, QSizeGrip,
                             QGraphicsOpacityEffect, QFileDialog, QDialog, QRubberBand,
                             QSlider, QScrollArea, QListView, QSizePolicy, QMenu,
                             QStyledItemDelegate, QStyle)
from PyQt6.QtCore import (Qt, QEvent, QProcess,QPropertyAnimation, QVariantAnimation, QEasingCurve, QRect, QRectF, QPoint, QPointF,
                          QSize, QTimer, QAbstractListModel, QModelIndex, QRunnable, QThreadPool, pyqtSignal, QObject, QUrl)
from PyQt6.QtGui import (QPainter, QColor, QBrush, QCursor, QIcon, QPixmap, QImage, QFont, QFontDatabase,
                         QPainterPath, QPen, QLinearGradient, QRadialGradient, QFontMetrics, QFontMetricsF, QPolygonF)
import hashlib
import shlex
import threading
import math
import time
import re
from mgset.styles import *  # noqa: F401,F403


def list_themes(kind):
    """kind='icons' — теми іконок, 'cursors' — теми курсорів (з /usr/share/icons, ~/.local/share/icons, ~/.icons)."""
    out = {}
    for base in ("/usr/share/icons", os.path.expanduser("~/.local/share/icons"), os.path.expanduser("~/.icons")):
        if not os.path.isdir(base): continue
        for d in sorted(os.listdir(base)):
            path = os.path.join(base, d)
            if d in ("default", "hicolor", "locolor") or not os.path.isdir(path): continue
            has_cur = os.path.isdir(os.path.join(path, "cursors"))
            idx = os.path.join(path, "index.theme")
            if kind == "cursors":
                if has_cur: out[d] = d
            elif os.path.isfile(idx):
                try:
                    txt = open(idx, errors="ignore").read()
                except Exception:
                    continue
                if "Directories=" in txt and any(l.startswith("Directories=") and len(l.strip()) > 13 for l in txt.splitlines()):
                    name = next((l.split("=", 1)[1].strip() for l in txt.splitlines() if l.startswith("Name=")), d)
                    out[d] = name if name.lower() == d.lower() else f"{name} ({d})"
    return sorted(out.items(), key=lambda kv: kv[1].lower())


def gsettings_get(key):
    try:
        return subprocess.run(["gsettings", "get", "org.gnome.desktop.interface", key], capture_output=True, text=True, timeout=1).stdout.strip().strip("'")
    except Exception:
        return ""


def set_gtk_ini(key, value):
    """Дублює значення в ~/.config/gtk-3.0|4.0/settings.ini (для застосунків, що не читають gsettings)."""
    for v in ("gtk-3.0", "gtk-4.0"):
        f = Path.home() / ".config" / v / "settings.ini"
        try:
            lines = f.read_text().splitlines() if f.exists() else ["[Settings]"]
            done = False
            for i, l in enumerate(lines):
                if l.split("=")[0].strip() == key:
                    lines[i] = f"{key}={value}"; done = True
            if not done: lines.append(f"{key}={value}")
            f.parent.mkdir(parents=True, exist_ok=True)
            f.write_text("\n".join(lines) + "\n")
        except Exception:
            pass


def sync_sddm_path():
    p = "/usr/local/lib/mgos/sync_sddm.sh"
    return p if os.access(p, os.X_OK) else str(Path.home() / ".config" / "megumin-os" / "sync_sddm.sh")


# Набори іконок/курсорів для завантаження: (назва, опис, команда у терміналі)
_VL = "git clone --depth 1 https://github.com/vinceliuice/{r}.git /tmp/mgos-{r} && cd /tmp/mgos-{r} && ./install.sh {a}; rm -rf /tmp/mgos-{r}; echo; read -p 'Готово — Enter'"
ICON_PACKS = [
    ("MacTahoe", "Іконки macOS 26", _VL.format(r="MacTahoe-icon-theme", a="")),
    ("WhiteSur", "Іконки в стилі macOS Big Sur", _VL.format(r="WhiteSur-icon-theme", a="")),
    ("Tela", "Яскраві плоскі іконки", _VL.format(r="Tela-icon-theme", a="")),
    ("Colloid", "М'які заокруглені іконки", _VL.format(r="Colloid-icon-theme", a="")),
    ("Papirus", "Популярна тема (пакет pacman)", "sudo pacman -S --needed papirus-icon-theme; read -p 'Готово — Enter'"),
]
CURSOR_PACKS = [
    ("WhiteSur cursors", "Курсори macOS", _VL.format(r="WhiteSur-cursors", a="")),
    ("Bibata", "Сучасні курсори (AUR)", "yay -S --needed bibata-cursor-theme-bin; read -p 'Готово — Enter'"),
]


# Значення за замовчуванням для налаштувань панелей (ті самі, що в SYSui/src/sysui_common.h)
PANEL_DEFAULTS = {
    "accent_mode": "wal", "accent_color": "#9929CF", "animations": True,
    "topbar_style": "bubbles", "topbar_opacity": 80, "topbar_border": True, "topbar_lang": "flag",
    "dock_opacity": 80, "dock_border": True, "dock_border_style": "subtle", "dock_border_opacity": 100,
    "dock_icon_size": 38, "dock_magnify": True, "dock_magnify_pct": 160, "dock_reserve": False, "dock_minimize_drag": True, "dock_stash_layout": "grid",
    "cc_opacity": 78, "watchdog": True, "sys_popups": True,
    "dock_files": True, "dock_files_source": "both", "dock_files_count": 4, "dock_files_days": 3,
    "dock_q_stash": False, "dock_stash_zram": True, "dock_recent": True, "dock_fx3d": True, "dock_sysmon": True, "dock_recent_count": 15, "osd_position": "bottom", "notify_position": "bottom", "osd_beta": False,
    "sddm_theme": "pixel", "sddm_bg_mode": "wallpaper", "sddm_pixel_size": 6, "sddm_dim": 25, "sddm_blur": False,
    "sddm_clock_style": "wave", "sddm_clock24": True, "sddm_seconds": True, "sddm_pixel_avatar": False,
    "topbar_power": True, "panel_font": "SF Pro Display", "pixel_style": "waves", "eco_fs_blur": True,
}

# Тачпад: значення за замовчуванням = mgOS/kiosk (touchpad.conf + mgos-auto.conf)
TP_DEFAULTS = {
    "tp_speed": 62, "tp_accel": "adaptive", "tp_noaccel": False, "tp_tap": True, "tp_secondary": "fingers", "tp_tap_drag": True,
    "tp_drag_lock": False, "tp_dwt": False, "tp_middle": False, "tp_natural": False, "tp_scroll": 80,
    "tp_swipe_invert": False, "tp_swipe_dist": 300, "tp_swipe_new": True, "tp_swipe_forever": True,
    # Три пальці вниз: minimize — вікно в док з анімацією, що йде за пальцями (SYSui/src/dock_genie.h) | runner | off
    "tp_swipe_down": "minimize", "tp_min_dist": 300, "genie_squash": True, "genie_grow": True, "genie_speed": 100, "genie_anim": True, "tp_swipe_up": "fullscreen", "tp_tap3": "runner", "tp_tap3_force": 0, "dock_stash_cards": True,
    "kb_delay": 250, "kb_rate": 35,
    # Миша (усі звичайні миші): значення = старий input-блок hyprland.conf (flat, 0.3)
    "ms_speed": 65, "ms_accel": "flat", "ms_natural": False, "ms_scroll": 100, "ms_left": False,
    # Apple Magic Mouse: Hyprland (курсор) + драйвер hid_magicmouse (прокрутка дотиком)
    "mm_speed": 70, "mm_accel": "adaptive", "mm_natural": True,
    "mm_scroll": True, "mm_scroll_speed": 32, "mm_scroll_accel": True, "mm_middle": False, "mm_left": False,
}
MM_PARAMS = Path("/sys/module/hid_magicmouse/parameters")
# Apple Magic Keyboard: параметри драйвера hid_apple (діють лише на клавіатури Apple)
MK_DEFAULTS = {"mk_fnmode": 1, "mk_swap_opt_cmd": 0, "mk_swap_ctrl_cmd": 0, "mk_swap_fn_leftctrl": 0, "mk_iso_layout": -1}
MK_PARAMS = Path("/sys/module/hid_apple/parameters")
TP_DEFAULTS.update(MK_DEFAULTS)

# Розмиття Hyprland: значення mgOS за замовчуванням (= hyprland.conf). Слайдери цілі → масштаб.
BLUR_FILE = Path.home() / ".config" / "hypr" / "blur-user.conf"
BLUR_SPEC = [  # ключ, опція Hyprland, мін, макс, множник (слайдер → значення), назва, опис
    ("blur_size", "size", 1, 20, 1, "Радіус", "Наскільки сильно розмите те, що під склом"),
    ("blur_passes", "passes", 1, 6, 1, "Проходи", "Більше — м'якше розмиття, але більше навантаження на GPU"),
    ("blur_noise", "noise", 0, 100, 0.001, "Зернистість", "Легкий шум, як матове скло (0 — ідеально гладко)"),
    ("blur_contrast", "contrast", 0, 200, 0.01, "Контраст", "Контраст розмитого фону"),
    ("blur_brightness", "brightness", 0, 200, 0.01, "Яскравість", "Темніше чи світліше скло"),
    ("blur_vibrancy", "vibrancy", 0, 100, 0.01, "Насиченість", "Кольори крізь скло, як vibrancy у macOS"),
    ("blur_vibrancy_dark", "vibrancy_darkness", 0, 100, 0.01, "Насиченість темних тонів", ""),
]
BLUR_BOOL = [  # ключ, опція, назва, опис, за замовчуванням
    ("blur_popups", "popups", "Розмиття меню і спливаючих вікон", "", True),
    ("blur_special", "special", "Розмиття на спеціальному робочому столі", "Scratchpad / special workspace", True),
    ("blur_xray", "xray", "Рентген", "Плаваючі вікна розмивають лише шпалери — швидше, але менш реалістично", False),
]
BLUR_DEFAULTS = {"blur_size": 5, "blur_passes": 4, "blur_noise": 12, "blur_contrast": 89, "blur_brightness": 100,
                 "blur_vibrancy": 17, "blur_vibrancy_dark": 0, "blur_popups": True, "blur_special": True, "blur_xray": False}


def blur_value(key, raw):
    for k, opt, lo, hi, mul, *_ in BLUR_SPEC:
        if k == key:
            v = raw * mul
            return str(int(v)) if mul == 1 else f"{v:.4f}"
    return "true" if raw else "false"


def blur_option(key):
    for k, opt, *_ in BLUR_SPEC:
        if k == key: return opt
    for k, opt, *_ in BLUR_BOOL:
        if k == key: return opt
    return None


def write_blur_conf(settings):
    """~/.config/hypr/blur-user.conf — підключається в кінці hyprland.conf, тому переважає його значення."""
    lines = ["# ━━ mgOS: розмиття з «Налаштувань» → Вигляд. Файл перезаписується. ━━", "decoration {", "    blur {",
             f"        enabled = {'true' if settings.get('hyprland_blur', True) else 'false'}"]
    for k, opt, *_ in BLUR_SPEC + [(b[0], b[1]) for b in BLUR_BOOL]:
        lines.append(f"        {opt} = {blur_value(k, settings.get(k, BLUR_DEFAULTS[k]))}")
    lines += ["    }", "}"]
    BLUR_FILE.parent.mkdir(parents=True, exist_ok=True)
    tmp = str(BLUR_FILE) + ".tmp"
    with open(tmp, "w") as f: f.write("\n".join(lines) + "\n")
    os.replace(tmp, BLUR_FILE)
    hc = Path.home() / ".config" / "hypr" / "hyprland.conf"
    try:
        if "blur-user.conf" not in hc.read_text():
            with open(hc, "a") as fh: fh.write("\nsource = ~/.config/hypr/blur-user.conf    # розмиття з Налаштувань\n")
    except Exception:
        pass


# ━━ «Рідке скло» (BETA) ━━ власні пресети поверх розмиття Hyprland: блюр + напівпрозорість вікон + «грань» рамки.
# Значення режиму — це 100% інтенсивності; між 0 і 100% — лінійно від налаштувань mgOS за замовчуванням.
LIQUID_FILE = Path.home() / ".config" / "hypr" / "liquid-glass.conf"
LIQUID_MODES = [("off", "Вимк."), ("glass", "Скло"), ("diamond", "Алмаз"), ("water", "Вода"), ("frost", "Іній"), ("crystal", "Кришталь")]
LIQUID_PRESETS = {
    # прозоре скло: чисте, трохи світліше, тонка біла грань (v4: усі грані — лише білі)
    "glass":   dict(size=7, passes=3, noise=0.004, contrast=1.00, brightness=1.08, vibrancy=0.30, vibrancy_darkness=0.10,
                    active=0.86, inactive=0.78, border="rgba(ffffff8c) rgba(ffffff2e) rgba(ffffff73) 45deg"),
    # алмаз: різке «заломлення» (мало проходів), високий контраст і насиченість, «іскра» шуму, призматична грань
    "diamond": dict(size=3, passes=2, noise=0.035, contrast=1.45, brightness=1.15, vibrancy=0.75, vibrancy_darkness=0.35,
                    active=0.88, inactive=0.80, border="rgba(ffffffb3) rgba(ffffff3d) rgba(ffffff99) 60deg"),
    # вода: глибоке м'яке розмиття, приглушений контраст, синьо-бірюзова грань
    "water":   dict(size=12, passes=4, noise=0.002, contrast=0.78, brightness=1.04, vibrancy=0.45, vibrancy_darkness=0.20,
                    active=0.82, inactive=0.72, border="rgba(ffffff80) rgba(ffffff29) rgba(ffffff66) 135deg"),
    # іній: матове зерно, світле, майже без кольору
    "frost":   dict(size=10, passes=4, noise=0.070, contrast=0.85, brightness=1.20, vibrancy=0.08, vibrancy_darkness=0.0,
                    active=0.84, inactive=0.76, border="rgba(ffffff99) rgba(ffffff47) 90deg"),
    # кришталь: чистий, високий контраст, сильна дисперсія/огранка задаються шейдером
    "crystal": dict(size=3, passes=2, noise=0.012, contrast=1.30, brightness=1.12, vibrancy=0.60, vibrancy_darkness=0.25,
                    active=0.88, inactive=0.80, border="rgba(ffffffb3) rgba(ffffff3d) rgba(ffffff99) 60deg"),
}
LIQUID_DEFAULTS = {"liquid_glass": "off", "liquid_intensity": 60, "liquid_whole": False}


def liquid_params(mode, intensity, settings=None, whole=False):
    """Параметри Hyprland для режиму; None — вимкнено."""
    p = LIQUID_PRESETS.get(mode)
    if not p: return None
    t = max(0, min(100, int(intensity))) / 100.0
    s = settings or {}
    base = {opt: float(blur_value(k, s.get(k, BLUR_DEFAULTS[k]))) for k, opt, *_ in BLUR_SPEC}
    lerp = lambda a, b: a + (b - a) * t
    out = {}
    for opt in ("size", "passes"):
        out[f"decoration:blur:{opt}"] = str(max(1, round(lerp(base[opt], p[opt]))))
    for opt in ("noise", "contrast", "brightness", "vibrancy", "vibrancy_darkness"):
        out[f"decoration:blur:{opt}"] = f"{lerp(base[opt], p[opt]):.4f}"
    # «Рідке скло»: блюр Hyprland ЛЕГКИЙ — як крапля води (мала радіус/кількість проходів), під вікнами й віджетами
    out["decoration:blur:enabled"] = "true"
    out["decoration:blur:size"] = "1"; out["decoration:blur:passes"] = "1"
    out["decoration:blur:noise"] = "0.0100"; out["decoration:blur:contrast"] = "1.0000"; out["decoration:blur:brightness"] = "1.0500"
    if whole:   # #223 «Матеріал на все вікно»: скло (заломлення+власний блюр матеріалу) малює плагін ПІД вікном;
        # блюр Hyprland перекрив би його (tiled — запечений блюр шпалер) → вимкнено
        out["decoration:blur:enabled"] = "false"
    out["general:border_size"] = "0"   # власні рамки Hyprland на час режиму вимкнено — грань малює скло; при off — border_size з hyprland.conf
    # читабельність: вікна лише ледь прозорі (власник: «нічого не читається»); скло під ними видно через прохід плагіна
    act, ina = lerp(1.0, p['active']), lerp(1.0, p['inactive'])
    out["decoration:active_opacity"] = f"{max(act, 0.96):.3f}"
    out["decoration:inactive_opacity"] = f"{max(ina, 0.94):.3f}"
    # v4: рамку Hyprland (колір, border_size) НЕ чіпаємо — власник хоче свою рамку; скло лежить ПІД вікном
    # v2: фізичне заломлення (Снелліус/Френель/Аббе/TIR) — власний screen_shader з геометрією віджетів mgOS
    from mgset.liquid_shader import write_shader
    sh = write_shader(mode, intensity, whole)
    if sh: out["decoration:screen_shader"] = sh
    return out


def write_liquid_conf(settings):
    """~/.config/hypr/liquid-glass.conf — підключається ПІСЛЯ blur-user.conf лише в hyprland.conf mgOS (kiosk/rime не чіпає)."""
    prm = liquid_params(settings.get("liquid_glass", "off"), settings.get("liquid_intensity", 60), settings,
                        bool(settings.get("liquid_whole", False)))
    lines = ["# ━━ mgOS: «Рідке скло» (BETA) з «Налаштувань» → Вигляд. Файл перезаписується. ━━"]
    if prm:
        from mgset.liquid_shader import PLUGIN_SO
        if PLUGIN_SO.exists():   # v4: плагін живої геометрії (лише цей конфіг mgOS, kiosk його не підключає)
            lines.append(f"plugin = {PLUGIN_SO}")
        sec = {}
        for k, v in prm.items():
            path = k.split(":")
            sec.setdefault(tuple(path[:-1]), []).append((path[-1], v))
        for path, kv in sec.items():
            ind = ""
            for p in path:
                lines.append(f"{ind}{p} {{"); ind += "    "
            lines += [f"{ind}{k} = {v}" for k, v in kv]
            for _ in path:
                ind = ind[:-4]; lines.append(f"{ind}}}")
        from mgset.liquid_shader import BLUR_RULES
        lines += [f"layerrule = {r}" for r in BLUR_RULES if "namespace topbar" not in r]   # легкий блюр під віджетами; topbar БЕЗ блюру (ні живого, ні xray-«запеченого»)
    LIQUID_FILE.parent.mkdir(parents=True, exist_ok=True)
    tmp = str(LIQUID_FILE) + ".tmp"
    with open(tmp, "w") as f: f.write("\n".join(lines) + "\n")
    os.replace(tmp, LIQUID_FILE)
    hc = Path.home() / ".config" / "hypr" / "hyprland.conf"
    try:
        if "liquid-glass.conf" not in hc.read_text():
            with open(hc, "a") as fh: fh.write("source = ~/.config/hypr/liquid-glass.conf    # «Рідке скло» (BETA) з Налаштувань\n")
    except Exception:
        pass
    return prm


def hypr_is_mgos():
    """True, якщо працює Hyprland mgOS (не kiosk/rime з власним -c конфігом) — лише тоді застосовуємо наживо."""
    for d in Path("/proc").iterdir():
        if not d.name.isdigit(): continue
        try:
            if (d / "comm").read_text().strip() not in ("Hyprland", ".Hyprland-wrapp"): continue
            args = (d / "cmdline").read_bytes().split(b"\0")
        except Exception:
            continue
        if b"-c" in args or b"--config" in args:
            i = args.index(b"-c") if b"-c" in args else args.index(b"--config")
            cfg = args[i + 1].decode(errors="ignore") if i + 1 < len(args) else ""
            return cfg.endswith("hypr/hyprland.conf")
        return True
    return False


# Масштаб інтерфейсу: лише «чисті» масштаби, за яких роздільність ділиться без залишку (як у mgos-display)
SCALE_CANDIDATES = [1, 1.2, 1.25, 4 / 3, 1.5, 1.6, 5 / 3, 2, 2.4, 2.5, 3]
DISPLAY_OVERRIDES = Path.home() / ".config" / "mgos" / "display.conf"


def fmt_scale(x):
    return ("%.6f" % x).rstrip("0").rstrip(".")


def scale_ok(w, h, x):
    n = round(x * 120)
    return n > 0 and (w * 120) % n == 0 and (h * 120) % n == 0


def hypr_monitors():
    try:
        return json.loads(subprocess.run(["hyprctl", "monitors", "-j"], capture_output=True, text=True, timeout=1).stdout)
    except Exception:
        return []


MGOS_FAN = str(Path.home() / ".local/bin/mgos-fan")


_GPU_T = {"t": None, "ts": 0.0, "busy": False}


def _gpu_temp():
    """Температура NVIDIA — nvidia-smi у фоновому потоці, кеш 10 с, UI не чекає."""
    import threading
    now = time.time()
    if not _GPU_T["busy"] and now - _GPU_T["ts"] > 10 and shutil.which("nvidia-smi"):
        _GPU_T["busy"] = True
        def run():
            try:
                out = subprocess.run(["nvidia-smi", "--query-gpu=temperature.gpu", "--format=csv,noheader,nounits"],
                                     capture_output=True, text=True, timeout=4).stdout.split()
                _GPU_T["t"] = int(float(out[0])) if out else None
            except Exception:
                _GPU_T["t"] = None
            _GPU_T["ts"] = time.time(); _GPU_T["busy"] = False
        threading.Thread(target=run, daemon=True).start()
    return _GPU_T["t"]


def temp_color(t):
    return "#30d158" if t < 60 else "#ff9f0a" if t < 80 else "#ff453a"


def fan_status():
    """rpm/temp/profile/mode/writable/split — напряму з sysfs, БЕЗ процесів (викликається раз на 2 с з UI-потоку).
    Кулер Samsung — лише профілі прошивки, без PWM; логіка режимів — у ~/.local/bin/mgos-fan."""
    def rd(path, default=""):
        try: return Path(path).read_text().strip()
        except Exception: return default
    st = {"rpm": "0", "temp": "0", "sensors": []}
    for h in sorted(Path("/sys/class/hwmon").glob("hwmon*")):
        name = rd(h / "name")
        if name == "acpi_fan": st["rpm"] = rd(h / "fan1_input", "0")
        elif name == "coretemp": st["temp"] = str(int(rd(h / "temp1_input", "0") or 0) // 1000)
        elif name == "nvme":
            v = rd(h / "temp1_input")
            if v.lstrip("-").isdigit() and int(v) > 0: st["sensors"].append(("NVMe", int(v) // 1000))
    g = _gpu_temp()
    if g: st["sensors"].insert(0, ("GPU", g))
    pp = "/sys/firmware/acpi/platform_profile"
    st["profile"] = rd(pp)
    st["mode"] = rd(Path.home() / ".config/mgos/fan.conf", "auto") or "auto"
    st["writable"] = "1" if os.access(pp, os.W_OK) else "0"
    st["split"] = "0" if Path("/etc/systemd/system/power-profiles-daemon.service.d/mgos-fan.conf").exists() else "1"   # 1 = PPD стоковий (старий блок прибрано — інакше гріється кіоск)
    return st


FAN_CURVE_FILE = Path.home() / ".config" / "mgos" / "fan-curve.conf"
FAN_CURVE_DEFAULT = [(40, 10), (55, 35), (70, 60), (85, 90)]
FAN_BANDS = [(0, 25, "Економ"), (25, 50, "Тихий"), (50, 75, "Баланс"), (75, 100, "Макс")]


def load_fan_curve():
    try:
        pts = sorted((int(a), int(b)) for a, b in (l.split()[:2] for l in FAN_CURVE_FILE.read_text().splitlines()
                                                    if l.strip() and l.strip()[0].isdigit()))
        return pts if len(pts) >= 2 else list(FAN_CURVE_DEFAULT)
    except Exception:
        return list(FAN_CURVE_DEFAULT)


def save_fan_curve(pts):
    FAN_CURVE_FILE.parent.mkdir(parents=True, exist_ok=True)
    tmp = str(FAN_CURVE_FILE) + ".tmp"
    with open(tmp, "w") as f:
        f.write("# mgOS: крива кулера (°C  відсоток). 0–25 економ · 25–50 тихий · 50–75 баланс · 75–100 макс\n")
        f.write("".join(f"{t} {v}\n" for t, v in pts))
    os.replace(tmp, FAN_CURVE_FILE)


class StatTile(QWidget):
    """Плитка-віджет: назва, велике значення кольором стану, підпис."""
    def __init__(self, title, parent=None):
        super().__init__(parent)
        self.title = title
        self.value, self.sub, self.color = "—", "", "#8e8e93"
        self.setMinimumSize(130, 78)
        self.setSizePolicy(QSizePolicy.Policy.Expanding, QSizePolicy.Policy.Fixed)

    def set(self, value, sub, color):
        self.value, self.sub, self.color = value, sub, color
        self.update()

    def paintEvent(self, e):
        p = QPainter(self); p.setRenderHint(QPainter.RenderHint.Antialiasing)
        rr = QRectF(self.rect()).adjusted(0.5, 0.5, -0.5, -0.5)
        p.setPen(QPen(T["card_border"], 1)); p.setBrush(T["card"]); p.drawRoundedRect(rr, 14, 14)
        f = QFont(FONT_UI); f.setPixelSize(11); f.setWeight(QFont.Weight.DemiBold); p.setFont(f)
        p.setPen(QColor(T["text2"])); p.drawText(QRectF(14, 10, self.width() - 28, 16), Qt.AlignmentFlag.AlignLeft | Qt.AlignmentFlag.AlignVCenter, self.title.upper())
        f = QFont(FONT_UI); f.setPixelSize(24); f.setWeight(QFont.Weight.Bold); p.setFont(f)
        p.setPen(QColor(self.color) if self.value != "—" else QColor(T["text2"]))
        p.drawText(QRectF(14, 27, self.width() - 28, 30), Qt.AlignmentFlag.AlignLeft | Qt.AlignmentFlag.AlignVCenter, self.value)
        if self.sub:
            f = QFont(FONT_UI); f.setPixelSize(10); p.setFont(f); p.setPen(QColor(T["text2"]))
            p.drawText(QRectF(14, 55, self.width() - 28, 14), Qt.AlignmentFlag.AlignLeft | Qt.AlignmentFlag.AlignVCenter, self.sub)


class FanCurveWidget(QWidget):
    """Сітка «температура × оберти»: крива з точками, які можна тягати. Смуги = профілі прошивки Samsung
    (кулер Galaxy Book керується лише ними). Жива точка — поточна температура CPU і реальні оберти."""
    T_MIN, T_MAX = 30, 100

    def __init__(self, on_change, parent=None):
        super().__init__(parent)
        self.on_change = on_change
        self.pts = load_fan_curve()
        self.drag = -1
        self.hover = -1
        self.live = None   # (°C, rpm)
        self.setMinimumHeight(230)
        self.setMouseTracking(True)
        self.save_timer = QTimer(self, singleShot=True, interval=350)
        self.save_timer.timeout.connect(lambda: (save_fan_curve(self.pts), self.on_change()))

    def plot(self):
        return QRectF(64, 12, self.width() - 64 - 14, self.height() - 12 - 30)

    def to_px(self, t, v):
        r = self.plot()
        return QPointF(r.left() + (t - self.T_MIN) / (self.T_MAX - self.T_MIN) * r.width(), r.bottom() - v / 100 * r.height())

    def from_px(self, pos):
        r = self.plot()
        t = self.T_MIN + (pos.x() - r.left()) / r.width() * (self.T_MAX - self.T_MIN)
        v = (r.bottom() - pos.y()) / r.height() * 100
        return t, v

    def value_at(self, t):
        p = self.pts
        if t <= p[0][0]: return p[0][1]
        if t >= p[-1][0]: return p[-1][1]
        for (x0, y0), (x1, y1) in zip(p, p[1:]):
            if t <= x1: return y0 + (y1 - y0) * (t - x0) / max(1, x1 - x0)
        return p[-1][1]

    def set_live(self, temp, rpm):
        self.live = (temp, rpm); self.update()

    def reset(self):
        self.pts = list(FAN_CURVE_DEFAULT); self.update(); self.save_timer.start()

    def _nearest(self, pos):
        best, bd = -1, 14.0
        for i, (t, v) in enumerate(self.pts):
            d = (self.to_px(t, v) - QPointF(pos)).manhattanLength()
            if d < bd: best, bd = i, d
        return best

    def mousePressEvent(self, e):
        self.drag = self._nearest(e.position())
        if self.drag < 0 and self.plot().contains(e.position()) and e.button() == Qt.MouseButton.LeftButton:
            t, v = self.from_px(e.position())          # клік по порожньому місцю — нова точка
            if len(self.pts) < 8:
                self.pts.append((int(round(t)), int(round(max(0, min(100, v))))))
                self.pts.sort(); self.drag = self.pts.index(min(self.pts, key=lambda q: abs(q[0] - t)))
                self.save_timer.start()
        elif self.drag >= 0 and e.button() == Qt.MouseButton.RightButton and len(self.pts) > 2:
            self.pts.pop(self.drag); self.drag = -1; self.save_timer.start()   # ПКМ — прибрати точку
        self.update()
        e.accept()   # не віддаємо вікну: інакше воно почне рухатися (startSystemMove)

    def mouseMoveEvent(self, e):
        if self.drag >= 0:
            t, v = self.from_px(e.position())
            lo = self.pts[self.drag - 1][0] + 2 if self.drag > 0 else self.T_MIN
            hi = self.pts[self.drag + 1][0] - 2 if self.drag < len(self.pts) - 1 else self.T_MAX
            self.pts[self.drag] = (int(round(max(lo, min(hi, t)))), int(round(max(0, min(100, v)))))
            self.save_timer.start()
        else:
            h = self._nearest(e.position())
            if h != self.hover:
                self.hover = h
                self.setCursor(QCursor(Qt.CursorShape.OpenHandCursor if h >= 0 else Qt.CursorShape.CrossCursor))
        self.update()

    def mouseReleaseEvent(self, e):
        self.drag = -1; self.update()

    def leaveEvent(self, e):
        self.hover = -1; self.update()

    def paintEvent(self, e):
        p = QPainter(self); p.setRenderHint(QPainter.RenderHint.Antialiasing)
        r = self.plot()
        acc = QColor(ACCENT[0])
        txt2 = QColor(T["text2"])
        f = QFont(FONT_UI); f.setPixelSize(10); p.setFont(f)
        # смуги профілів
        for i, (lo, hi, name) in enumerate(FAN_BANDS):
            top, bot = self.to_px(0, hi).y(), self.to_px(0, lo).y()
            c = QColor(acc); c.setAlpha(10 + i * 9)
            p.fillRect(QRectF(r.left(), top, r.width(), bot - top), c)
            p.setPen(txt2)
            p.drawText(QRectF(0, top, r.left() - 8, bot - top), Qt.AlignmentFlag.AlignRight | Qt.AlignmentFlag.AlignVCenter, name)
        # сітка
        grid = QColor(T["text2"]); grid.setAlpha(40)
        p.setPen(QPen(grid, 1, Qt.PenStyle.DotLine))
        for t in range(self.T_MIN, self.T_MAX + 1, 10):
            x = self.to_px(t, 0).x(); p.drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()))
        for v in (25, 50, 75):
            y = self.to_px(0, v).y(); p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y))
        p.setPen(QPen(grid, 1)); p.setBrush(Qt.BrushStyle.NoBrush); p.drawRoundedRect(r, 6, 6)
        p.setPen(txt2)
        for t in range(self.T_MIN, self.T_MAX + 1, 10):
            x = self.to_px(t, 0).x()
            p.drawText(QRectF(x - 20, r.bottom() + 4, 40, 14), Qt.AlignmentFlag.AlignCenter, f"{t}°")
        p.drawText(QRectF(r.left(), r.bottom() + 16, r.width(), 14), Qt.AlignmentFlag.AlignCenter, "Температура CPU")
        # крива + заливка під нею
        path = QPainterPath(self.to_px(self.T_MIN, self.pts[0][1]))
        for t, v in self.pts: path.lineTo(self.to_px(t, v))
        path.lineTo(self.to_px(self.T_MAX, self.pts[-1][1]))
        fill = QPainterPath(path); fill.lineTo(r.bottomRight()); fill.lineTo(r.bottomLeft()); fill.closeSubpath()
        g = QLinearGradient(r.topLeft(), r.bottomLeft())
        c1 = QColor(acc); c1.setAlpha(70); c2 = QColor(acc); c2.setAlpha(0)
        g.setColorAt(0, c1); g.setColorAt(1, c2)
        p.fillPath(fill, QBrush(g))
        pen = QPen(acc, 2.4); pen.setJoinStyle(Qt.PenJoinStyle.RoundJoin); pen.setCapStyle(Qt.PenCapStyle.RoundCap)
        p.setPen(pen); p.setBrush(Qt.BrushStyle.NoBrush); p.drawPath(path)
        # точки
        for i, (t, v) in enumerate(self.pts):
            c = self.to_px(t, v); rad = 7 if i in (self.drag, self.hover) else 5.5
            p.setPen(QPen(QColor("white"), 2)); p.setBrush(acc); p.drawEllipse(c, rad, rad)
            if i in (self.drag, self.hover):
                p.setPen(QColor(T["text"]))
                lbl = f"{t}°C · {v}% · {next(n for lo, hi, n in FAN_BANDS if v < hi or hi == 100)}"
                p.drawText(QRectF(c.x() - 80, c.y() - 26, 160, 14), Qt.AlignmentFlag.AlignCenter, lbl)
        # жива точка
        if self.live:
            t, rpm = self.live
            tt = max(self.T_MIN, min(self.T_MAX, t))
            c = self.to_px(tt, self.value_at(tt))
            lc = QColor("#ff9f0a")
            p.setPen(QPen(lc, 1, Qt.PenStyle.DashLine)); p.drawLine(QPointF(c.x(), r.top()), QPointF(c.x(), r.bottom()))
            p.setPen(QPen(QColor("white"), 2)); p.setBrush(lc); p.drawEllipse(c, 5, 5)
            p.setPen(lc)
            lbl = f"зараз {t}°C · " + (f"{rpm} об/хв" if rpm else "кулер стоїть")
            x = c.x() + 8 if c.x() < r.center().x() else c.x() - 168
            p.drawText(QRectF(x, r.top() + 4, 160, 14),
                       (Qt.AlignmentFlag.AlignLeft if c.x() < r.center().x() else Qt.AlignmentFlag.AlignRight) | Qt.AlignmentFlag.AlignVCenter, lbl)

# MFG Unlocker (github.com/dashdogy/MFG-Unlocker): конфіг спільний з ~/.local/bin/mfg-unlocker-run
MFG_CFG = Path.home() / ".config" / "mfg-unlocker" / "config.json"
MFG_RUN = str(Path.home() / ".local" / "bin" / "mfg-unlocker-run")
MFG_DEFAULT_DLL = Path.home() / ".local" / "share" / "mfg-unlocker" / "MFGUnlocker.dll"
MFG_DLL_NAMES = ["version.dll", "winmm.dll", "dinput8.dll", "dxgi.dll", "d3d12.dll", "d3d11.dll", "dsound.dll",
                 "wininet.dll", "winhttp.dll", "binkw64.dll", "bink2w64.dll", "xinput1_3.dll", "xinput1_4.dll"]
STEAM_TOOLS = ("proton", "steam linux runtime", "steamworks", "steamvr")


def mfg_load():
    try: c = json.loads(MFG_CFG.read_text())
    except Exception: c = {}
    c.setdefault("mod_dll", str(MFG_DEFAULT_DLL)); c.setdefault("ask", True); c.setdefault("timeout_default", True)
    c.setdefault("games", {})
    return c


def mfg_save(c):
    MFG_CFG.parent.mkdir(parents=True, exist_ok=True)
    tmp = str(MFG_CFG) + ".tmp"
    with open(tmp, "w") as f: json.dump(c, f, ensure_ascii=False, indent=2)
    os.replace(tmp, MFG_CFG)


def steam_games():
    """[(appid, назва)] встановлених ігор Steam (без Proton/Runtime) з усіх бібліотек."""
    out, seen = [], set()
    for root in (Path.home() / ".local/share/Steam", Path.home() / ".steam/steam",
                 Path.home() / ".var/app/com.valvesoftware.Steam/.local/share/Steam"):
        vdf = root / "steamapps" / "libraryfolders.vdf"
        if not vdf.exists(): continue
        libs = [ln.strip().split('"')[3] for ln in vdf.read_text(errors="ignore").splitlines()
                if ln.strip().startswith('"path"') and len(ln.strip().split('"')) >= 4]
        for lib in libs:
            for acf in Path(lib, "steamapps").glob("appmanifest_*.acf"):
                kv = {}
                for ln in acf.read_text(errors="ignore").splitlines():
                    pr = ln.strip().split('"')
                    if len(pr) >= 4 and pr[1] in ("appid", "name"): kv[pr[1]] = pr[3]
                aid, name = kv.get("appid"), kv.get("name", "")
                if aid and aid not in seen and not name.lower().startswith(STEAM_TOOLS):
                    seen.add(aid); out.append((aid, name))
    return sorted(out, key=lambda g: g[1].lower())

# ---------- Довідка: усі бінди ----------
MODBITS = [(64, "Super"), (4, "Ctrl"), (8, "Alt"), (1, "Shift"), (2, "Caps"), (32, "Mod3"), (128, "Mod5")]
KEYNAMES = {"mouse:272": "ЛКМ", "mouse:273": "ПКМ", "mouse:274": "Коліщатко", "mouse_down": "Коліщатко ↓",
            "mouse_up": "Коліщатко ↑", "SPACE": "Space", "ESCAPE": "Esc", "RETURN": "Enter", "Alt_L": "Alt",
            "XF86AudioRaiseVolume": "Гучн +", "XF86AudioLowerVolume": "Гучн −", "XF86AudioMute": "Без звуку",
            "XF86AudioPlay": "▶︎❙❙", "XF86AudioNext": "⏭", "XF86AudioPrev": "⏮", "XF86MonBrightnessUp": "Яскр +",
            "XF86MonBrightnessDown": "Яскр −", "Print": "PrtSc", "left": "←", "right": "→", "up": "↑", "down": "↓",
            "l": "←", "r": "→", "u": "↑", "d": "↓", "fn": "Fn"}
EXEC_RULES = [   # (підрядок команди, опис, категорія)
    ("toggle-window launcher", "Запуск програм (Ignis)", "Застосунки"), ("runner.sock", "Пошук і запуск (Runner)", "Застосунки"),
    ("powermenu.sock", "Меню вимкнення", "Система"), ("clipboard.sock", "Історія буфера обміну", "Система"),
    ("cc.sock", "Центр керування", "Система"), ("about.sock", "Про систему (вікно)", "Система"),
    ("wallpapers.sock", "Шпалери", "Оформлення"), ("settings.py", "Налаштування", "Система"),
    ("dispatch exit", "Вийти з Hyprland", "Система"), ("mgos-close", "Сховати вікно в сховище доку (програма лишається відкритою)", "Вікна"), ("hyprctl kill", "Примусово закрити вікно (клікнути по ньому)", "Вікна"),
    ("togglefloating", "Плаваюче вікно 1000×600", "Вікна"), ("Toggled All Float", "Плаваючий режим для всіх", "Вікна"),
    ("resurrect.sh", "Відновити сесію Hyprland", "Система"), ("toggle-power-save", "Режим енергозбереження", "Система"),
    ("toggle-mode.sh", "Перемкнути режим mgOS", "Система"), ("dunstctl close-all", "Закрити всі сповіщення", "Система"),
    ("slurp", "Знімок області → буфер", "Знімки екрана"), ("grim - | wl-copy", "Знімок екрана → буфер", "Знімки екрана"),
    ("grim ~/Pictures", "Знімок екрана → ~/Pictures/screenshots", "Знімки екрана"), ("dunst/screenshot", "Сповіщення про знімок", "Знімки екрана"),
    ("flameshot", "Flameshot (редактор знімка)", "Знімки екрана"), ("hyprpicker -a", "Піпетка кольору", "Знімки екрана"),
    ("set-mute", "Вимкнути / увімкнути звук", "Звук і медіа"), ("5%+", "Гучніше", "Звук і медіа"), ("5%-", "Тихіше", "Звук і медіа"),
    ("play-pause", "Відтворення / пауза", "Звук і медіа"), ("media.sh next", "Наступний трек", "Звук і медіа"),
    ("media.sh previous", "Попередній трек", "Звук і медіа"), ("echo up", "Яскравість екрана +", "Звук і медіа"),
    ("echo down", "Яскравість екрана −", "Звук і медіа"), ('mpv "$(wl-paste)"', "Відкрити посилання з буфера в mpv", "Застосунки"),
    ("claude", "Claude (термінал)", "Застосунки"), ("fastfetch", "Термінал з fastfetch", "Застосунки"),
    ("btop", "Диспетчер процесів (btop)", "Застосунки"), ("bluetuith", "Bluetooth у терміналі", "Застосунки"),
    ("fish -c yy", "Файли (yazi)", "Застосунки"), ("nautilus", "Файли (Nautilus)", "Застосунки"),
    ("cool-retro-term", "Ретро-термінал", "Застосунки"), ("SLOWSHELL", "SlowShell", "Застосунки"), ("firefox", "Firefox", "Застосунки"),
    ("wezterm", "Термінал (WezTerm)", "Застосунки"), ("wofi", "Wofi", "Застосунки"), ("killall waybar", "Сховати Waybar", "Оформлення"),
    ("waybar", "Показати Waybar", "Оформлення"), ("timeWALL", "Шпалери за часом доби", "Оформлення"),
    ("switcher", "Перемикач вікон", "Вікна"), ("ignis", "Ignis", "Система"),
]
DIR_UA = {"l": "ліворуч", "r": "праворуч", "u": "вгору", "d": "вниз", "left": "ліворуч", "right": "праворуч", "up": "вгору", "down": "вниз"}


def describe_bind(b):
    d, a = b.get("dispatcher", ""), b.get("arg", "")
    if b.get("description"): return b["description"], "Інше"
    if d == "exec":
        for sub, text, cat in EXEC_RULES:
            if sub in a: return text, cat
        return a.split()[0].split("/")[-1] if a else "Команда", "Інше"
    if d == "workspace": return f"Робочий стіл {a}", "Робочі столи"
    if d in ("movetoworkspace", "movetoworkspacesilent"):
        return f"Перенести вікно на стіл {a}" + (" (без переходу)" if d.endswith("silent") else ""), "Робочі столи"
    if d == "togglespecialworkspace":
        return ("Сховище доку (сховані вікна)" if a == "mgos-dock" else "Схованка (scratchpad)"), "Робочі столи"
    if d == "workspaceopt": return f"Опція столу: {a}", "Робочі столи"
    m = {"killactive": "Закрити вікно", "fullscreen": "На весь екран", "togglefloating": "Плаваюче вікно",
         "togglegroup": "Згрупувати вікна (вкладки)", "moveoutofgroup": "Винести вікно з групи",
         "changegroupactive": "Наступна вкладка групи", "pin": "Закріпити поверх усіх"}
    if d in m: return m[d], "Вікна"
    if d == "layoutmsg": return ("Змінити напрям поділу" if "togglesplit" in a else f"Розкладка: {a}"), "Вікна"
    if d == "movefocus": return f"Фокус {DIR_UA.get(a, a)}", "Вікна"
    if d == "movewindow": return f"Посунути вікно {DIR_UA.get(a, a)}", "Вікна"
    if d == "swapwindow": return f"Поміняти вікно {DIR_UA.get(a, a)}", "Вікна"
    if d == "resizeactive": return f"Змінити розмір: {a}", "Вікна"
    if d == "mouse": return ("Перетягнути вікно" if "move" in a else "Змінити розмір мишею"), "Вікна"
    return f"{d} {a}".strip(), "Інше"


def bind_keys(b):
    keys = [n for bit, n in MODBITS if b.get("modmask", 0) & bit]
    k = b.get("key", "")
    keys.append(KEYNAMES.get(k, KEYNAMES.get(k.upper(), k.upper() if len(k) == 1 else k)))
    return keys


class KeyChips(QWidget):
    """Клавіші як «кейкапи» macOS: Super + Shift + S."""
    def __init__(self, keys):
        super().__init__()
        self.keys = keys
        f = QFont(FONT_UI); f.setPixelSize(11); f.setWeight(QFont.Weight.DemiBold); self.f = f
        fm = QFontMetrics(f)
        self.ws = [max(22, fm.horizontalAdvance(k) + 14) for k in keys]
        self.setFixedSize(sum(self.ws) + 14 * (len(keys) - 1) + 2, 24)

    def paintEvent(self, e):
        p = QPainter(self); p.setRenderHint(QPainter.RenderHint.Antialiasing); p.setFont(self.f)
        x = 1
        for i, (k, w) in enumerate(zip(self.keys, self.ws)):
            r = QRectF(x, 1, w, 21)
            p.setPen(QPen(T["card_border"], 1)); p.setBrush(T["field"]); p.drawRoundedRect(r, 5, 5)
            p.setPen(QColor(T["text"])); p.drawText(r, Qt.AlignmentFlag.AlignCenter, k)
            x += w
            if i < len(self.keys) - 1:
                p.setPen(QColor(T["text2"])); p.drawText(QRectF(x, 1, 14, 21), Qt.AlignmentFlag.AlignCenter, "+")
                x += 14

KBD_LED = next(iter(sorted(Path("/sys/class/leds").glob("*kbd_backlight*"))), None)

# Системні звуки: події freedesktop, які грає mgos-sound (або програми через libcanberra)
SOUND_EVENTS = [
    ("message-new-instant", "Сповіщення", "Нове повідомлення, нагадування"),
    ("desktop-login", "Вхід у систему", "Після входу в mgOS"),
    ("desktop-logout", "Вихід і вимкнення", "Перед вимкненням і перезапуском (вимкнено — без затримки)"),
    ("power-plug", "Зарядку підключено", ""),
    ("power-unplug", "Зарядку відключено", ""),
    ("audio-volume-change", "Зміна гучності", "Тихий «тік» клавішами гучності"),
    ("screen-capture", "Знімок екрана", "Shift+Print, Alt+F12, Super+Shift+S"),
    ("device-added", "Пристрій підключено", "USB"),
    ("device-removed", "Пристрій відключено", "USB"),
    ("bt-c2", "BT підключено: Краплі", ""),
    ("bt-d2", "BT відключено: Краплі", ""),
    ("bt-c4", "BT підключено: Дерево", ""),
    ("bt-d4", "BT відключено: Дерево", ""),
    ("complete", "Готово", "Завершене завантаження, копіювання"),
    ("dialog-warning", "Попередження", ""),
    ("dialog-error", "Помилка", ""),
    ("trash-empty", "Кошик очищено", ""),
    ("battery-low", "Низький заряд", ""),
    ("message-sent-instant", "Надіслано", "Файл чи повідомлення пішли"),
]
SOUND_DEFAULTS = {"sounds_enabled": True, "sounds_volume": 70, "sound_theme": "mgos", "sounds_input": False}

# «Заводські» значення mgOS = знімок налаштувань автора (sync_from_system.sh → ~/.config/megumin-os/defaults.json,
# інсталятор кладе його разом із settings.json). Кнопки «За замовчуванням» повертають саме до них.
def _load_factory_defaults():
    try:
        fd = json.loads((Path.home() / ".config" / "megumin-os" / "defaults.json").read_text())
    except Exception:
        return
    for table in (PANEL_DEFAULTS, TP_DEFAULTS, BLUR_DEFAULTS, SOUND_DEFAULTS):
        for k in table:
            if k in fd and type(fd[k]) == type(table[k]):
                table[k] = fd[k]
_load_factory_defaults()


def list_sound_themes():
    out = {}
    for base in (Path.home() / ".local/share/sounds", Path("/usr/share/sounds")):
        try:
            for d in sorted(base.iterdir()):
                idx = d / "index.theme"
                if not idx.exists(): continue
                name = d.name
                for l in idx.read_text(errors="ignore").splitlines():
                    if l.startswith("Name="): name = l[5:].strip(); break
                out.setdefault(d.name, name)
        except Exception:
            pass
    return [(k, v) for k, v in out.items()]



__all__ = [n for n in dir() if not n.startswith('__')]  # реекспорт усього (і _приватних) наступним модулям
