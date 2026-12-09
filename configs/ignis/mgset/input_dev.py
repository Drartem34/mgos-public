"""mgOS Налаштування — TouchpadBackend + прев'ю трекпада/Magic Keyboard/Magic Mouse.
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
from mgset.backend import *  # noqa: F401,F403


TP_FILE = Path.home() / ".config" / "hypr" / "touchpad-user.conf"


def _tp_gesture_defined():
    """True, якщо mgos-auto.conf підключає touchpad.conf із жестом «3, down» (є що знімати через unset)."""
    try:
        h = Path.home() / ".config" / "hypr"
        if "touchpad.conf" not in (h / "mgos-auto.conf").read_text():
            return False
        return "gesture = 3, down" in (h / "touchpad.conf").read_text()
    except Exception:
        return False


def tp_sensitivity(v):  # 0..100 → -1..1
    return round(v / 50.0 - 1.0, 2)


class TouchpadBackend:
    """Пише ~/.config/hypr/touchpad-user.conf (підключається після touchpad.conf / mgos-auto.conf)
    і застосовує зміни наживо через hyprctl --batch — без перезавантаження Hyprland."""
    def __init__(self, settings):
        self.s = settings

    def _tap3_force_apply(self):
        """Демон mgos-tap3-force живе лише коли Runner по тапу ввімкнено й сила > 0 (у kiosk не запускається)."""
        import subprocess
        f = int(self.g("tp_tap3_force") or 0) if self.g("tp_tap3") == "runner" else 0
        p = Path.home() / ".config/mgos/tap3.json"
        try:
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_text(json.dumps({"force": f}))
            subprocess.Popen(["systemctl", "--user", "restart" if f else "stop", "mgos-tap3-force.service"],
                             stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        except Exception:
            pass

    def g(self, k):
        return self.s.get(k, TP_DEFAULTS[k])

    def _tp_accel(self):
        """«Однакова швидкість» → flat (без прискорення курсора), інакше обраний профіль."""
        return "flat" if self.g("tp_noaccel") else self.g("tp_accel")

    @staticmethod
    def magic_mice():
        """Apple Magic Mouse (1/2/USB-C) — Hyprland називає її за Bluetooth-ім'ям, напр. «apple-magic-mouse»."""
        try:
            out = subprocess.run(["hyprctl", "devices", "-j"], capture_output=True, text=True, timeout=1).stdout
            return [m["name"] for m in json.loads(out).get("mice", []) if "magic" in m["name"].lower() and "trackpad" not in m["name"].lower()]
        except Exception:
            return []

    @staticmethod
    def touchpads():
        try:
            out = subprocess.run(["hyprctl", "devices", "-j"], capture_output=True, text=True, timeout=1).stdout
            return [m["name"] for m in json.loads(out).get("mice", []) if "touchpad" in m["name"].lower() or "trackpad" in m["name"].lower()]
        except Exception:
            return []

    def _b(self, k): return "true" if self.g(k) else "false"

    def render(self, pads, magic=()):
        s = [
            "# ━━ mgOS: тачпад, клавіатура, курсор з «Налаштувань» (settings.py). Файл перезаписується. ━━",
            "input {",
            f"    repeat_delay = {int(self.g('kb_delay'))}",
            f"    repeat_rate = {int(self.g('kb_rate'))}",
            f"    sensitivity = {tp_sensitivity(self.g('ms_speed'))}",
            f"    accel_profile = {self.g('ms_accel')}",
            f"    natural_scroll = {self._b('ms_natural')}",
            f"    scroll_factor = {self.g('ms_scroll') / 100:.2f}",
            f"    left_handed = {self._b('ms_left')}",
            "    touchpad {",
            f"        natural_scroll = {self._b('tp_natural')}",
            f"        tap-to-click = {self._b('tp_tap')}",
            f"        clickfinger_behavior = {'true' if self.g('tp_secondary') == 'fingers' else 'false'}",
            f"        tap-and-drag = {self._b('tp_tap_drag')}",
            f"        drag_lock = {self._b('tp_drag_lock')}",
            f"        disable_while_typing = {self._b('tp_dwt')}",
            f"        middle_button_emulation = {self._b('tp_middle')}",
            f"        scroll_factor = {self.g('tp_scroll') / 100:.2f}",
            "    }", "}", "gestures {",
            f"    workspace_swipe_invert = {self._b('tp_swipe_invert')}",
            f"    workspace_swipe_distance = {int(self.g('tp_swipe_dist'))}",
            f"    workspace_swipe_create_new = {self._b('tp_swipe_new')}",
            f"    workspace_swipe_forever = {self._b('tp_swipe_forever')}",
            "}",
        ]
        if self.g("tp_swipe_down") != "runner":
            # «3 пальці вниз» з touchpad.conf (сховати Runner) знімаємо: жест читає док і сам веде анімацію.
            # unset лише якщо жест реально існує (touchpad.conf підключено в mgos-auto.conf) — інакше Hyprland
            # лається «Can't remove a non-existent gesture».
            s += ["# Три пальці вниз: " + ("вікно в док (SYSui/src/dock_genie.h)" if self.g("tp_swipe_down") == "minimize" else "вимкнено")]
            if _tp_gesture_defined():
                s.append("gesture = 3, down, unset")
        sock = Path.home() / ".config/SYSui/runner.sock"
        up = self.g("tp_swipe_up")
        s += ["# Три пальці вгору: " + {"fullscreen": "вікно на повний екран, коротко вниз — назад (SYSui/src/dock_genie.h)",
                                        "maximize": "розгорнути вікно, коротко вниз — назад (SYSui/src/dock_genie.h)",
                                        "runner": "Runner", "off": "вимкнено"}.get(up, up),
              ]
        # «up» у touchpad.conf не визначено — знімати нічого (unset неіснуючого жесту = помилка конфігу)
        if up == "runner":
            s.append(f"gesture = 3, up, dispatcher, exec, echo toggle | socat - UNIX-CLIENT:{sock}")
        if self.g("tp_tap3") != "runner" or int(self.g("tp_tap3_force") or 0) > 0:
            # у touchpad.conf тап трьома пальцями (= середній клік) відкриває Runner — повертаємо звичайний клік
            s += ["# Тап трьома пальцями: середній клік", "unbind = , mouse:274"]
        ct, cs = self.s.get("cursor_theme"), self.s.get("cursor_size")
        if ct and cs:
            s += [f"env = XCURSOR_THEME,{ct}", f"env = XCURSOR_SIZE,{int(cs)}", f"env = HYPRCURSOR_SIZE,{int(cs)}",
                  f"exec-once = hyprctl setcursor {ct} {int(cs)}"]
        for name in pads:
            s += ["device {", f"    name = {name}", f"    sensitivity = {tp_sensitivity(self.g('tp_speed'))}",
                  f"    accel_profile = {self._tp_accel()}", "}"]
        for name in magic:
            s += ["device {", f"    name = {name}", f"    sensitivity = {tp_sensitivity(self.g('mm_speed'))}",
                  f"    accel_profile = {self.g('mm_accel')}", f"    natural_scroll = {self._b('mm_natural')}",
                  f"    left_handed = {self._b('mm_left')}", "}"]
        return "\n".join(s) + "\n"

    @staticmethod
    def _notify(title, body=""):
        try: subprocess.Popen(["notify-send", "-a", "mgOS", title, body])
        except Exception: pass

    def install_driver(self):
        """Apple Magic Trackpad/Mouse: hid_magicmouse + BlueZ без bonding (потрібен пароль — polkit). Працює на будь-якому ПК."""
        script = Path.home() / ".local/bin/mgos-apple-trackpad"
        if not script.exists():
            script = Path.home() / ".local/share/mgos/installer/scripts/mgos-apple-trackpad"
        if not script.exists():
            self._notify("Драйвер трекпада", "Скрипт mgos-apple-trackpad не знайдено — оновіть mgOS")
            return
        def run():
            try:
                r = subprocess.run(["pkexec", str(script)], capture_output=True, text=True, timeout=180)
                ok = r.returncode == 0
                self._notify("Драйвер Apple-трекпада " + ("встановлено" if ok else "не встановлено"),
                             "Тепер увімкніть трекпад (перемикач збоку)" if ok else (r.stderr or r.stdout)[-160:])
            except Exception as e:
                self._notify("Драйвер трекпада", str(e)[:160])
        threading.Thread(target=run, daemon=True).start()

    def install_haptic_access(self):
        """Дозволити вібрацію Magic Trackpad: udev-правила hidraw + uinput (потрібен пароль — polkit). Один раз на ПК."""
        script = Path.home() / ".local/bin/mgos-haptic-access"
        if not script.exists():
            self._notify("Вібрація трекпада", "Скрипт mgos-haptic-access не знайдено — оновіть mgOS")
            return
        def run():
            try:
                r = subprocess.run(["pkexec", str(script)], capture_output=True, text=True, timeout=120)
                ok = r.returncode == 0
                self._notify("Доступ до вібрації " + ("дозволено" if ok else "не дозволено"),
                             "Перепідключіть трекпад, якщо вібрація не з'явилась" if ok else (r.stderr or r.stdout)[-160:])
            except Exception as e:
                self._notify("Вібрація трекпада", str(e)[:160])
        threading.Thread(target=run, daemon=True).start()

    def setup_gestures(self):
        """Підготувати жести на цьому ПК: touchpad.conf → mgos-auto.conf (порядок: touchpad.conf, потім touchpad-user.conf)
        → прибрати зайві/ранні source у hyprland.conf → перезавантаження → перевірка помилок конфігу."""
        h = Path.home() / ".config/hypr"
        try:
            tp = h / "touchpad.conf"
            if not tp.exists():
                for d in (Path.home() / ".local/share/mgos/installer/gui", Path.home() / ".local/share/mgos/recovery/gui"):
                    t = d / "hypr-touchpad.conf"
                    if t.exists():
                        tp.write_text(t.read_text().replace("@HOME@", str(Path.home()))); break
            if not tp.exists():
                self._notify("Жести тачпада", "Немає шаблону touchpad.conf — запусти інсталятор"); return
            line_tp = "source = ~/.config/hypr/touchpad.conf    # жести 3 пальцями, плавний скрол"
            line_us = "source = ~/.config/hypr/touchpad-user.conf    # «Налаштування» → Трекпад / Клавіатура / Курсор"
            auto, hc = h / "mgos-auto.conf", h / "hyprland.conf"
            hctxt = hc.read_text() if hc.exists() else ""
            if "mgos-auto.conf" in hctxt:
                txt = auto.read_text() if auto.exists() else "# mgOS: автоналаштування\n"
                if "touchpad.conf" not in txt:
                    txt = txt.replace("source = ~/.config/hypr/touchpad-user.conf", line_tp + "\nsource = ~/.config/hypr/touchpad-user.conf", 1) \
                        if "touchpad-user.conf" in txt else txt.rstrip("\n") + "\n" + line_tp + "\n"
                if "touchpad-user.conf" not in txt:
                    txt = txt.rstrip("\n") + "\n" + line_us + "\n"
                auto.write_text(txt)
                # ранній source у hyprland.conf (до touchpad.conf) дає «Can't remove a non-existent gesture»
                new = re.sub(r"(?m)^source = .*touchpad-user\.conf.*\n?", "", hctxt)
                if new != hctxt:
                    hc.write_text(new)
            elif hc.exists():
                new = re.sub(r"(?m)^source = .*touchpad(-user)?\.conf.*\n?", "", hctxt).rstrip("\n") + "\n\n" + line_tp + "\n" + line_us + "\n"
                hc.write_text(new)
            # libinput-gestures + нативні жести Hyprland = подвійне спрацювання
            if hc.exists():
                t = hc.read_text()
                t2 = re.sub(r"(?m)^(exec-once[ \t]*=[ \t]*libinput-gestures)", r"# [mgOS: жести — нативні Hyprland] \1", t)
                if t2 != t:
                    hc.write_text(t2)
            TP_FILE.parent.mkdir(parents=True, exist_ok=True)
            if not TP_FILE.exists():
                TP_FILE.write_text(self.render(self.touchpads()))
            self.apply()
            subprocess.run(["hyprctl", "reload"], capture_output=True, timeout=5)
            err = subprocess.run(["hyprctl", "configerrors"], capture_output=True, text=True, timeout=5).stdout.strip()
            if err:
                self._notify("Жести тачпада: помилка конфігу", err.splitlines()[0][:160])
            else:
                self._notify("Жести тачпада налаштовано", "3 пальці вбік — стільниці; вгору/вниз — вікно (док). Конфіг без помилок")
        except Exception as e:
            self._notify("Жести тачпада", "Помилка: " + str(e)[:160])

    def ensure_source(self):
        """Гарантує, що файл існує і підключений (Hyprland падає з помилкою на source неіснуючого файлу)."""
        TP_FILE.parent.mkdir(parents=True, exist_ok=True)
        if not TP_FILE.exists():
            TP_FILE.write_text(self.render(self.touchpads()))
        line = "source = ~/.config/hypr/touchpad-user.conf"
        hypr = Path.home() / ".config" / "hypr"
        for f in ("mgos-auto.conf", "hyprland.conf"):
            p = hypr / f
            try:
                if p.exists() and "touchpad-user.conf" in p.read_text():
                    return
            except Exception:
                pass
        try:
            hc = hypr / "hyprland.conf"
            # hyprland.conf уже підключає mgos-auto.conf (він сам source-ить touchpad-user.conf ПІСЛЯ touchpad.conf);
            # рядок раніше за touchpad.conf дає «Can't remove a non-existent gesture»
            if hc.exists() and "mgos-auto.conf" in hc.read_text():
                return
            with open(hc, "a") as fh:
                fh.write(f"\n{line}    # тачпад із Налаштувань\n")
        except Exception:
            pass

    def apply(self):
        pads, magic = self.touchpads(), self.magic_mice()
        try:
            self.ensure_source()
            tmp = str(TP_FILE) + ".tmp"
            with open(tmp, "w") as f:
                f.write(self.render(pads, magic))
            os.replace(tmp, TP_FILE)
        except Exception:
            pass
        kw = [
            f"keyword input:touchpad:natural_scroll {self._b('tp_natural')}",
            f"keyword input:touchpad:tap-to-click {self._b('tp_tap')}",
            f"keyword input:touchpad:clickfinger_behavior {'true' if self.g('tp_secondary') == 'fingers' else 'false'}",
            f"keyword input:touchpad:tap-and-drag {self._b('tp_tap_drag')}",
            f"keyword input:touchpad:drag_lock {self._b('tp_drag_lock')}",
            f"keyword input:touchpad:disable_while_typing {self._b('tp_dwt')}",
            f"keyword input:touchpad:middle_button_emulation {self._b('tp_middle')}",
            f"keyword input:touchpad:scroll_factor {self.g('tp_scroll') / 100:.2f}",
            f"keyword gestures:workspace_swipe_invert {self._b('tp_swipe_invert')}",
            f"keyword gestures:workspace_swipe_distance {int(self.g('tp_swipe_dist'))}",
            f"keyword gestures:workspace_swipe_create_new {self._b('tp_swipe_new')}",
            f"keyword gestures:workspace_swipe_forever {self._b('tp_swipe_forever')}",
            f"keyword input:repeat_delay {int(self.g('kb_delay'))}",
            f"keyword input:repeat_rate {int(self.g('kb_rate'))}",
            f"keyword input:sensitivity {tp_sensitivity(self.g('ms_speed'))}",
            f"keyword input:accel_profile {self.g('ms_accel')}",
            f"keyword input:natural_scroll {self._b('ms_natural')}",
            f"keyword input:scroll_factor {self.g('ms_scroll') / 100:.2f}",
            f"keyword input:left_handed {self._b('ms_left')}",
        ]
        sock = Path.home() / ".config/SYSui/runner.sock"
        if _tp_gesture_defined():
            kw.append("keyword gesture 3, down, unset")   # спершу знімаємо — інакше повторне застосування дублює жест
        if self.g("tp_swipe_down") == "runner":
            kw.append(f"keyword gesture 3, down, dispatcher, exec, echo hide | socat - UNIX-CLIENT:{sock}")
        if self.g("tp_swipe_up") == "runner":
            kw.append(f"keyword gesture 3, up, dispatcher, exec, echo toggle | socat - UNIX-CLIENT:{sock}")
        kw.append("keyword unbind , mouse:274")
        self._tap3_force_apply()
        if self.g("tp_tap3") == "runner" and not int(self.g("tp_tap3_force") or 0):
            kw.append(f"keyword bind , mouse:274, exec, echo toggle | socat - UNIX-CLIENT:{sock}")
        for name in magic:
            kw += [f"keyword device[{name}]:sensitivity {tp_sensitivity(self.g('mm_speed'))}",
                   f"keyword device[{name}]:accel_profile {self.g('mm_accel')}",
                   f"keyword device[{name}]:natural_scroll {self._b('mm_natural')}",
                   f"keyword device[{name}]:left_handed {self._b('mm_left')}"]
        for name in pads:
            kw += [f"keyword device[{name}]:sensitivity {tp_sensitivity(self.g('tp_speed'))}",
                   f"keyword device[{name}]:accel_profile {self._tp_accel()}"]
        subprocess.Popen(["hyprctl", "--batch", " ; ".join(kw)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


class TrackpadPreview(QWidget):
    """Анімоване прев'ю як у панелі «Трекпад» macOS: показує жест рядка, над яким курсор."""
    MODES = {
        "pointer": "Курсор рухається за пальцем", "tap": "Торкніться одним пальцем", "secondary": "Клік двома пальцями",
        "drag": "Подвійний дотик і тягніть", "scroll": "Прокручуйте двома пальцями", "swipe": "Змахніть трьома пальцями",
        "runner": "Три пальці вгору — пошук", "typing": "Тачпад під час набору тексту",
        "minimize": "Три пальці вниз — вікно в док. Не довели до кінця — повертається",
        "fullscreen": "Три пальці вгору — вікно на весь екран, коротко вниз — назад",
        "tap3": "Торкніться трьома пальцями — Runner",
    }

    def __init__(self, backend, parent=None):
        super().__init__(parent)
        self.backend = backend
        self.mode = "pointer"
        self.t0 = time.monotonic()
        self.setFixedHeight(190)
        self.timer = QTimer(self, interval=16)
        self.timer.timeout.connect(self.update)

    def showEvent(self, e): self.timer.start(); super().showEvent(e)
    def hideEvent(self, e): self.timer.stop(); super().hideEvent(e)

    def set_mode(self, m):
        if m and m != self.mode:
            self.mode = m
            self.t0 = time.monotonic()

    def paintEvent(self, e):
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        t = time.monotonic() - self.t0
        W, H = self.width(), self.height()
        pw_, ph = 250, 150
        pad = QRectF((W - pw_) / 2, 12, pw_, ph)
        # «екран» з курсором ліворуч і трекпад по центру
        g = QLinearGradient(pad.topLeft(), pad.bottomLeft())
        base = QColor(T["card"])
        g.setColorAt(0, base.lighter(118) if T is not LIGHT else QColor(236, 236, 240))
        g.setColorAt(1, base.lighter(104) if T is not LIGHT else QColor(222, 222, 228))
        p.setPen(QPen(T["card_border"], 1))
        p.setBrush(QBrush(g))
        p.drawRoundedRect(pad, 16, 16)
        a = accent()
        dot = lambda x, y, s=1.0, al=230: (p.setBrush(tint(a, al)), p.setPen(QPen(QColor(255, 255, 255, 160), 1.5)),
                                           p.drawEllipse(QPointF(pad.left() + x, pad.top() + y), 11 * s, 11 * s))
        m = self.mode
        cx, cy = pw_ / 2, ph / 2
        speed = 0.5 + self.backend.g("tp_speed") / 100
        nat = -1 if self.backend.g("tp_natural") else 1
        if m == "pointer":
            ang = t * 1.6 * speed
            dot(cx + 70 * math.cos(ang), cy + 38 * math.sin(2 * ang) / 1.2)
        elif m in ("tap", "secondary", "tap3"):
            k = (t % 1.3) / 1.3
            s = 1.0 - 0.25 * math.sin(min(1, k * 3) * math.pi)
            al = 230 if k < 0.6 else int(230 * (1 - (k - 0.6) / 0.4))
            if m == "tap": dot(cx, cy, s, al)
            elif m == "tap3":
                for o in (-26, 0, 26): dot(cx + o, cy - abs(o) * 0.3, s, al)
            else: dot(cx - 16, cy, s, al); dot(cx + 16, cy, s, al)
        elif m == "drag":
            k = (t % 2.2) / 2.2
            x = cx - 60 + 120 * min(1, max(0, (k - 0.25) / 0.6))
            s = 0.8 if (k < 0.12 or 0.16 < k < 0.25) else 1.0
            dot(x, cy, s)
        elif m == "scroll":
            k = (t % 1.4) / 1.4
            y = cy + nat * (-40 + 80 * k)
            al = int(230 * math.sin(k * math.pi))
            dot(cx - 15, y, 1, al); dot(cx + 15, y, 1, al)
        elif m == "swipe":
            k = (t % 1.5) / 1.5
            d = -1 if self.backend.g("tp_swipe_invert") else 1
            x = cx + d * (-60 + 120 * k)
            al = int(230 * math.sin(k * math.pi))
            for o in (-26, 0, 26): dot(x + o, cy - abs(o) * 0.3, 1, al)
        elif m == "fullscreen":
            # вікно росте до країв, поки пальці йдуть угору; потім короткий змах униз — назад
            cyc = (t % 3.2) / 1.6
            up = cyc < 1
            k = cyc % 1
            q = min(1.0, k / 0.6); e = q * q * (3 - 2 * q)
            g_ = e if up else 1 - e
            ww, wh = 110 + (pw_ - 16 - 110) * g_, 62 + (ph - 16 - 62) * g_
            p.setPen(QPen(tint(T["text"], 70), 1.2)); p.setBrush(tint(T["text"], 26))
            p.drawRoundedRect(QRectF(pad.left() + cx - ww / 2, pad.top() + cy - wh / 2, ww, wh), 8, 8)
            y = cy + (30 - 60 * k if up else -14 + 28 * k)
            al = int(230 * math.sin(min(1.0, k / 0.6) * math.pi))
            for o in (-26, 0, 26): dot(cx + o, y - abs(o) * 0.3, 1, al)
        elif m == "runner":
            k = (t % 1.5) / 1.5
            y = cy + 40 - 80 * k
            al = int(230 * math.sin(k * math.pi))
            for o in (-26, 0, 26): dot(cx + o, y - abs(o) * 0.3, 1, al)
        elif m == "minimize":
            # два цикли: довели жест до кінця → вікно стікає в док; кинули на півдорозі → пружинить назад
            cyc = (t % 4.4) / 2.2
            full = cyc < 1
            k = cyc % 1
            reach = 1.0 if full else 0.5
            if k < 0.55: q = reach * (k / 0.55)                      # пальці ведуть
            elif full: q = 1.0                                       # доведено — лишається в доці
            else: q = reach * max(0.0, 1 - (k - 0.55) / 0.2)         # відпустили рано — назад
            e = q * q * (3 - 2 * q)
            dock = QRectF(pad.left() + cx - 46, pad.bottom() - 18, 92, 12)
            p.setPen(Qt.PenStyle.NoPen); p.setBrush(tint(T["text"], 40)); p.drawRoundedRect(dock, 6, 6)
            ic = QPointF(dock.center().x(), dock.center().y())
            ww, wh = 120 * (1 - e) + 10 * e, 70 * (1 - e) + 8 * e
            c0 = QPointF(pad.left() + cx, pad.top() + 52)
            c = QPointF(c0.x() + (ic.x() - c0.x()) * e, c0.y() + (ic.y() - c0.y()) * e)
            top_w, bot_w = ww, ww * (1 - 0.45 * math.sin(math.pi * min(1.0, q)))
            poly = QPolygonF([QPointF(c.x() - top_w / 2, c.y() - wh / 2), QPointF(c.x() + top_w / 2, c.y() - wh / 2),
                              QPointF(c.x() + bot_w / 2, c.y() + wh / 2), QPointF(c.x() - bot_w / 2, c.y() + wh / 2)])
            if not (full and k > 0.6):
                p.setBrush(tint(a, 70)); p.setPen(QPen(tint(a, 200), 1.2)); p.drawPolygon(poly)
            if k < 0.6:
                al = int(230 * math.sin(min(1.0, k / 0.6) * math.pi))
                y = 30 + 70 * q   # пальці над «тачпадом» рухаються вниз разом із прогресом
                for o in (-26, 0, 26): dot(cx + o, y - abs(o) * 0.3, 1, al)
            f = QFont(FONT_UI); f.setPixelSize(10); p.setFont(f); p.setPen(QColor(T["text2"]))
            p.drawText(QRectF(pad.left(), pad.top() + 4, pw_, 14), Qt.AlignmentFlag.AlignCenter,
                       "доведено → у доці" if full else "кинули на півдорозі → назад")
        elif m == "typing":
            f = QFont(ICON_FONT); f.setPixelSize(44); p.setFont(f)
            p.setPen(tint(T["text"], 90 + int(60 * (0.5 + 0.5 * math.sin(t * 3)))))
            p.drawText(pad, Qt.AlignmentFlag.AlignCenter, G["keyboard"])
        f = QFont(FONT_UI); f.setPixelSize(11); p.setFont(f)
        p.setPen(QColor(T["text2"]))
        p.drawText(QRectF(0, pad.bottom() + 6, W, 18), Qt.AlignmentFlag.AlignCenter, self.MODES.get(m, ""))


class MagicKeyboardPreview(QWidget):
    """Схема Magic Keyboard: верхній ряд (медіа чи F1–F12) і нижній ряд — що робить кожна клавіша з поточними налаштуваннями."""
    MEDIA = ["\U000F00DE", "\U000F00DF", "\U000F0570", "\U000F0349", "\U000F030C", "\U000F030C",
             "\U000F04AE", "\U000F040A", "\U000F04AD", "\U000F075F", "\U000F057F", "\U000F057E"]

    def __init__(self, backend, parent=None):
        super().__init__(parent)
        self.backend = backend
        self.mode = None
        self.setFixedHeight(200)

    def set_mode(self, m):
        self.mode = m; self.update()

    DEFAULT_ROLES = {"fn": "Fn", "control": "Ctrl", "option": "Alt", "command": "Super"}

    def roles(self):
        """Фізична клавіша → що вона робить (у тому ж порядку, як hid_apple міняє коди клавіш)."""
        g = lambda k: int(self.backend.g(k))
        r = dict(self.DEFAULT_ROLES)
        if g("mk_swap_fn_leftctrl"): r["fn"], r["control"] = r["control"], r["fn"]
        if g("mk_swap_ctrl_cmd"): r["control"], r["command"] = r["command"], r["control"]
        if g("mk_swap_opt_cmd"): r["option"], r["command"] = r["command"], r["option"]
        return [(k, r[k]) for k in ("fn", "control", "option", "command")]

    def paintEvent(self, e):
        p = QPainter(self); p.setRenderHint(QPainter.RenderHint.Antialiasing)
        W = self.width(); a = accent()
        bw = min(560, W - 40); x0 = (W - bw) / 2
        body = QRectF(x0, 14, bw, 150)
        p.setPen(QPen(T["card_border"], 1)); p.setBrush(QColor(T["card"]).lighter(112) if T is not LIGHT else QColor(238, 238, 242))
        p.drawRoundedRect(body, 14, 14)
        key = lambda r, hi=False: (p.setPen(QPen(tint(a, 220) if hi else T["card_border"], 1.4 if hi else 1)),
                                   p.setBrush(tint(a, 45) if hi else tint(T["text"], 14)),
                                   p.drawRoundedRect(r, 5, 5))
        fkeys = int(self.backend.g("mk_fnmode")) == 2
        # верхній ряд
        kw = (bw - 24 - 13 * 4) / 13
        for i in range(13):
            r = QRectF(x0 + 12 + i * (kw + 4), 26, kw, 24)
            key(r, self.mode == "fn" and i > 0)
            p.setPen(QColor(T["text"]))
            if i == 0:
                f = QFont(FONT_UI); f.setPixelSize(9); p.setFont(f); p.drawText(r, Qt.AlignmentFlag.AlignCenter, "esc"); continue
            if fkeys:
                f = QFont(FONT_UI); f.setPixelSize(10); f.setBold(True); p.setFont(f)
                p.drawText(r, Qt.AlignmentFlag.AlignCenter, f"F{i}")
            else:
                f = QFont(ICON_FONT); f.setPixelSize(13); p.setFont(f)
                p.drawText(r, Qt.AlignmentFlag.AlignCenter, self.MEDIA[i - 1])
        # середні ряди — просто сітка
        for row in range(3):
            n = 13 - row
            kw2 = (bw - 24 - (n - 1) * 4) / n
            for i in range(n):
                key(QRectF(x0 + 12 + i * (kw2 + 4), 56 + row * 22, kw2, 18))
        # нижній ряд: fn control option command [space] command option
        y = 124; h = 30
        roles = self.roles()
        x = x0 + 12
        hi_keys = {"fn": ("fn", "control"), "optcmd": ("option", "command"), "ctrlcmd": ("control", "command")}.get(self.mode, ())
        def lbl(r, name, role):
            key(r, name in hi_keys)
            f = QFont(FONT_UI); f.setPixelSize(9); p.setFont(f); p.setPen(QColor(T["text2"]))
            p.drawText(r.adjusted(0, 3, 0, 0), Qt.AlignmentFlag.AlignHCenter | Qt.AlignmentFlag.AlignTop, name)
            changed = role != self.DEFAULT_ROLES[name]   # змінені клавіші — кольором акценту
            f.setPixelSize(10); f.setBold(True); p.setFont(f); p.setPen(tint(a, 255) if changed else QColor(T["text"]))
            p.drawText(r.adjusted(0, 0, 0, -3), Qt.AlignmentFlag.AlignHCenter | Qt.AlignmentFlag.AlignBottom, role)
        for name, role in roles:
            r = QRectF(x, y, 44 if name != "command" else 54, h); lbl(r, name, role); x += r.width() + 4
        space = QRectF(x, y, bw - 24 - (x - x0 - 12) - 2 * 58, h); key(space); x += space.width() + 4
        rr = dict(roles)
        for name in ("command", "option"):
            r = QRectF(x, y, 54, h); lbl(r, name, rr[name]); x += 58
        f = QFont(FONT_UI); f.setPixelSize(11); p.setFont(f); p.setPen(QColor(T["text2"]))
        txt = {"fn": "Верхній ряд: " + ("F1–F12, медіа — з Fn" if fkeys else "яскравість, звук, музика; F1–F12 — з Fn"),
               "optcmd": "Під клавішею — що вона робить у Linux (Super — клавіша mgOS, як ⌘)",
               "ctrlcmd": "Command працює як Ctrl — звичні ⌘C / ⌘V копіюють і вставляють",
               "iso": "ISO-розкладка: міняє місцями клавіші ` і § / < >"}.get(self.mode, "Наведіть на пункт — тут видно, що він змінює")
        p.drawText(QRectF(0, body.bottom() + 8, W, 18), Qt.AlignmentFlag.AlignCenter, txt)


class MagicMousePreview(QWidget):
    """Прев'ю як у панелі «Миша» macOS: Magic Mouse згори з пальцями/зонами кліку і міні-екран з результатом жесту."""
    MODES = {
        "point": "Рухайте мишею — курсор іде слідом",
        "secondary": "Натисніть правою стороною — контекстне меню",
        "secondary_left": "Натисніть лівою стороною — контекстне меню",
        "middle": "Натисніть посередині — середня кнопка (посилання в новій вкладці)",
        "scroll": "Проведіть одним пальцем угору чи вниз — прокрутка",
        "scroll_h": "Проведіть пальцем ліворуч чи праворуч — прокрутка вбік",
        "inertia": "Швидко змахніть — сторінка прокручується далі за інерцією",
        "off": "Прокрутку дотиком вимкнено — поверхня працює лише як кнопка",
    }

    def __init__(self, backend, parent=None):
        super().__init__(parent)
        self.backend = backend
        self.mode = "point"
        self.t0 = time.monotonic()
        self.setFixedHeight(238)
        self.timer = QTimer(self, interval=16)
        self.timer.timeout.connect(self.update)

    def showEvent(self, e): self.timer.start(); super().showEvent(e)
    def hideEvent(self, e): self.timer.stop(); super().hideEvent(e)

    def set_mode(self, m):
        if m == "secondary" and self.backend.g("mm_left"): m = "secondary_left"
        if m in ("scroll", "scroll_h", "inertia") and not self.backend.g("mm_scroll"): m = "off"
        if m and m != self.mode:
            self.mode = m
            self.t0 = time.monotonic()

    @staticmethod
    def mouse_path(cx, top, w, h):
        """Силует Magic Mouse згори: вужчий заокруглений перед, ширша спинка."""
        path = QPainterPath()
        path.moveTo(cx, top)
        path.cubicTo(cx + w * 0.50, top, cx + w * 0.5, top + h * 0.22, cx + w * 0.5, top + h * 0.52)
        path.cubicTo(cx + w * 0.5, top + h * 0.84, cx + w * 0.40, top + h, cx, top + h)
        path.cubicTo(cx - w * 0.40, top + h, cx - w * 0.5, top + h * 0.84, cx - w * 0.5, top + h * 0.52)
        path.cubicTo(cx - w * 0.5, top + h * 0.22, cx - w * 0.50, top, cx, top)
        path.closeSubpath()
        return path

    def paintEvent(self, e):
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        t = time.monotonic() - self.t0
        W, H = self.width(), self.height()
        m, a = self.mode, accent()
        nat = -1 if self.backend.g("mm_natural") else 1

        # ---------- миша ----------
        mw, mh = 92, 170
        mcx = W * 0.5 - 150
        mtop = 16
        # рух усієї миші в режимі «курсор»
        speed = 0.6 + self.backend.g("mm_speed") / 100
        ox = oy = 0.0
        if m == "point":
            ang = t * 1.5
            ox, oy = 10 * math.cos(ang), 6 * math.sin(2 * ang)
        mcx += ox; mtop += oy
        # тінь
        for i in range(6):
            p.setPen(Qt.PenStyle.NoPen)
            p.setBrush(QColor(0, 0, 0, 14 if T is not LIGHT else 9))
            p.drawEllipse(QPointF(mcx + 4, mtop + mh * 0.56 + 8), mw * 0.5 + 6 - i * 1.5, mh * 0.5 + 4 - i * 1.5)
        # алюмінієва основа
        base = self.mouse_path(mcx, mtop + 3, mw + 6, mh + 4)
        g = QLinearGradient(mcx - mw / 2, 0, mcx + mw / 2, 0)
        g.setColorAt(0, QColor("#9ea1a7")); g.setColorAt(0.5, QColor("#d9dbdf")); g.setColorAt(1, QColor("#8e9197"))
        p.setBrush(QBrush(g)); p.setPen(QPen(QColor(0, 0, 0, 40), 1))
        p.drawPath(base)
        # глянцева сенсорна поверхня
        top = self.mouse_path(mcx, mtop, mw, mh)
        g = QLinearGradient(0, mtop, 0, mtop + mh)
        g.setColorAt(0, QColor("#ffffff")); g.setColorAt(0.55, QColor("#f3f4f6")); g.setColorAt(1, QColor("#e3e5e9"))
        p.setBrush(QBrush(g)); p.setPen(QPen(QColor(0, 0, 0, 28), 1))
        p.drawPath(top)
        hl = QRadialGradient(QPointF(mcx - mw * 0.18, mtop + mh * 0.22), mw * 0.6)
        hl.setColorAt(0, QColor(255, 255, 255, 170)); hl.setColorAt(1, QColor(255, 255, 255, 0))
        p.setBrush(QBrush(hl)); p.setPen(Qt.PenStyle.NoPen)
        p.drawPath(top)

        p.save()
        p.setClipPath(top)
        zone = lambda x, w_, al: (p.setBrush(tint(a, al)), p.drawRect(QRectF(x, mtop, w_, mh * 0.55)))
        def finger(x, y, al=230, s=1.0):
            p.setBrush(tint(a, al)); p.setPen(QPen(QColor(255, 255, 255, min(255, al)), 2))
            p.drawEllipse(QPointF(x, y), 12 * s, 12 * s); p.setPen(Qt.PenStyle.NoPen)
        k = (t % 1.6) / 1.6
        press = math.sin(min(1, k * 3) * math.pi) if k < 0.34 else 0
        if m in ("secondary", "secondary_left"):
            right = m == "secondary"
            zone(mcx if right else mcx - mw / 2, mw / 2, int(40 + 70 * press))
            finger(mcx + (22 if right else -22), mtop + mh * 0.28, 230, 1 - 0.2 * press)
        elif m == "middle":
            p.setBrush(tint(a, int(40 + 70 * press))); p.drawRect(QRectF(mcx - 14, mtop, 28, mh * 0.55))
            finger(mcx, mtop + mh * 0.28, 230, 1 - 0.2 * press)
        elif m in ("scroll", "inertia"):
            kk = (t % (1.0 if m == "inertia" else 1.5)) / (1.0 if m == "inertia" else 1.5)
            span = 34 if m == "inertia" else 56
            y = mtop + mh * 0.34 + (-span / 2 + span * min(1, kk * (2.2 if m == "inertia" else 1)))
            al = int(230 * math.sin(min(1, kk * (2.2 if m == "inertia" else 1)) * math.pi))
            for j in range(5):   # слід пальця
                p.setBrush(tint(a, max(0, al // (3 + j * 2)))); p.drawEllipse(QPointF(mcx, y - (j + 1) * 6), 9 - j, 9 - j)
            finger(mcx, y, al)
        elif m == "scroll_h":
            kk = (t % 1.5) / 1.5
            x = mcx - 26 + 52 * kk
            al = int(230 * math.sin(kk * math.pi))
            finger(x, mtop + mh * 0.32, al)
        elif m == "point":
            pass
        p.restore()

        # ---------- міні-екран ----------
        sw_, sh_ = 236, 162
        scr = QRectF(W * 0.5 - 20, 22, sw_, sh_)
        p.setPen(QPen(T["card_border"], 1))
        g = QLinearGradient(scr.topLeft(), scr.bottomLeft())
        base_c = QColor(T["card"])
        g.setColorAt(0, base_c.lighter(122) if T is not LIGHT else QColor(246, 246, 248))
        g.setColorAt(1, base_c.lighter(108) if T is not LIGHT else QColor(232, 232, 236))
        p.setBrush(QBrush(g)); p.drawRoundedRect(scr, 12, 12)
        for i, c in enumerate(("#ff5f57", "#febc2e", "#28c840")):
            p.setPen(Qt.PenStyle.NoPen); p.setBrush(QColor(c)); p.drawEllipse(QPointF(scr.left() + 14 + i * 12, scr.top() + 12), 4, 4)
        body = QRectF(scr.left() + 10, scr.top() + 26, sw_ - 20, sh_ - 34)
        p.save(); p.setClipRect(body)
        line_c = tint(T["text"], 38)
        def page_lines(dy, dx=0.0):
            for i in range(-12, 24):
                y = body.top() + 6 + i * 14 + (dy % 14 if dy else 0) + (dy - dy % 14 if dy else 0)
                if y < body.top() - 14 or y > body.bottom() + 14: continue
                w_ = body.width() * (0.92 if i % 4 else 0.55) - (i * 17 % 40)
                p.setBrush(tint(a, 160) if i % 7 == 0 else line_c); p.setPen(Qt.PenStyle.NoPen)
                p.drawRoundedRect(QRectF(body.left() + 6 + dx, y, w_, 6), 3, 3)
        def cursor(x, y):
            path = QPainterPath(); path.moveTo(x, y); path.lineTo(x, y + 16); path.lineTo(x + 4.5, y + 12)
            path.lineTo(x + 8, y + 18); path.lineTo(x + 10.5, y + 17); path.lineTo(x + 7, y + 11); path.lineTo(x + 12, y + 11); path.closeSubpath()
            p.setBrush(QColor("black")); p.setPen(QPen(QColor("white"), 1.4)); p.drawPath(path)
        if m in ("scroll", "inertia", "off"):
            if m == "scroll":
                kk = (t % 1.5) / 1.5
                dy = -nat * 60 * kk
            elif m == "inertia":
                kk = (t % 2.2) / 2.2
                dy = -nat * 160 * (1 - (1 - kk) ** 3)
            else:
                dy = 0
            page_lines(dy)
        elif m == "scroll_h":
            kk = (t % 1.5) / 1.5
            dx = -nat * 70 * kk
            for i in range(-2, 6):
                x = body.left() + 8 + i * 70 + dx % 70
                p.setBrush(tint(a, 70 + (i % 3) * 40)); p.setPen(Qt.PenStyle.NoPen)
                p.drawRoundedRect(QRectF(x, body.top() + 14, 60, body.height() - 28), 8, 8)
        else:
            page_lines(0)
        p.restore()
        if m == "point":
            ang = t * 1.5
            cursor(scr.center().x() + 60 * speed * math.cos(ang), scr.center().y() + 30 * speed * math.sin(2 * ang) / 1.2)
        elif m in ("secondary", "secondary_left", "middle"):
            cx_, cy_ = scr.center().x() - 30, scr.center().y() - 10
            cursor(cx_, cy_)
            k = (t % 1.6) / 1.6
            if k > 0.18:
                al = 255 if k < 0.85 else int(255 * (1 - (k - 0.85) / 0.15))
                if m == "middle":   # нова вкладка
                    tab = QRectF(scr.left() + 60, scr.top() + 4, 70, 16)
                    p.setBrush(tint(a, al)); p.setPen(Qt.PenStyle.NoPen); p.drawRoundedRect(tab, 5, 5)
                    p.setPen(tint(QColor("white"), al)); f = QFont(FONT_UI); f.setPixelSize(10); f.setBold(True); p.setFont(f)
                    p.drawText(tab, Qt.AlignmentFlag.AlignCenter, "+ вкладка")
                else:               # контекстне меню
                    menu = QRectF(cx_ + 10, cy_ + 8, 92, 70)
                    p.setBrush(tint(QColor(T["card"]).lighter(140) if T is not LIGHT else QColor("white"), al))
                    p.setPen(QPen(tint(T["text"], al // 6), 1)); p.drawRoundedRect(menu, 7, 7)
                    for i in range(4):
                        r = QRectF(menu.left() + 6, menu.top() + 6 + i * 15, menu.width() - 12, 12)
                        if i == 1: p.setBrush(tint(a, al)); p.setPen(Qt.PenStyle.NoPen); p.drawRoundedRect(r, 3, 3)
                        p.setBrush(tint(T["text"], al // 3) if i != 1 else tint(QColor("white"), al)); p.setPen(Qt.PenStyle.NoPen)
                        p.drawRoundedRect(QRectF(r.left() + 5, r.top() + 4, r.width() * (0.5 + 0.1 * i), 4), 2, 2)
        f = QFont(FONT_UI); f.setPixelSize(12); p.setFont(f)
        p.setPen(QColor(T["text2"]))
        p.drawText(QRectF(0, H - 26, W, 20), Qt.AlignmentFlag.AlignCenter, self.MODES.get(m, ""))




__all__ = [n for n in dir() if not n.startswith('__')]  # реекспорт усього (і _приватних) наступним модулям
