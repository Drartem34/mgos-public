"""mgOS Налаштування — сторінки: zram, SDDM/вхід, док, OSD, kiosk (дослівно), панелі, живлення, система, звуки.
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
from mgset.pages_input import *  # noqa: F401,F403


class PagesSystemMixin:
    """Методи MeguminSettings: сторінки: zram, SDDM/вхід, док, OSD, kiosk (дослівно), панелі, живлення, система, звуки."""

    # --- Док ---
    def zram_status_text(self):
        try:
            z = json.loads(subprocess.run([str(Path.home() / ".local/bin/mgos-zram"), "json"], capture_output=True, text=True, timeout=3).stdout)
        except Exception:
            z = {}
        if not z.get("enabled"):
            return "zram ще не налаштовано — натисніть «Налаштувати zram» нижче"
        t = f"zram {z['size_mb'] / 1024:.1f} ГБ · зараз {z['orig_mb']} МБ даних займають {z['used_mb']} МБ"
        return t if z.get("pageout") else t + " · стискання схованих — після «Налаштувати zram»"

    def write_close_binds(self, stash):
        """Super+Q: закрити (звично) або сховати в сховище доку; Shift+Super+Q — закрити назовсім."""
        conf = Path.home() / ".config/hypr/mgos-close.conf"
        if stash:
            body = ("# Генерується «Налаштуваннями» (Док → «Super+Q ховає програму в сховище»). Режим сховища:\n"
                    "bind = SUPER, Q, exec, ~/.local/bin/mgos-close\n"
                    "bind = SUPER SHIFT, Q, killactive\n")
            live = ["keyword bind SUPER,Q,exec,~/.local/bin/mgos-close", "keyword bind SUPER SHIFT,Q,killactive"]
        else:
            body = ("# Генерується «Налаштуваннями» (Док → «Super+Q ховає програму в сховище»). Звичайний режим:\n"
                    "bind = SUPER, Q, killactive\n"
                    "bind = SUPER SHIFT, Q, exec, hyprctl kill\n")
            live = ["keyword bind SUPER,Q,killactive", "keyword bind SUPER SHIFT,Q,exec,hyprctl kill"]
        try:
            conf.write_text(body)
        except Exception as e:
            print("mgos-close.conf:", e)
        subprocess.Popen(["hyprctl", "--batch", " ; ".join(["keyword unbind SUPER,Q", "keyword unbind SUPER SHIFT,Q"] + live)],
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    # --- Екран входу (SDDM) ---
    def sddm_conf(self):
        """Значення для theme.conf теми mgOS Pixel — ті самі, що пише sync_sddm.sh."""
        g = lambda k: self.settings.get(k, PANEL_DEFAULTS.get(k))
        acc = self.settings.get("accent_color", "") if self.settings.get("accent_mode") == "custom" else ""
        if not re.fullmatch(r"#[0-9A-Fa-f]{6}", str(acc)):
            acc = "#9929CF"
            try:
                r = subprocess.run([str(Path.home() / ".local/bin/mgos-accent")], capture_output=True, text=True, timeout=3)
                if re.fullmatch(r"#[0-9A-Fa-f]{6}", r.stdout.strip()): acc = r.stdout.strip()
            except Exception:
                pass
        poster = subprocess.run([str(Path.home() / ".local/bin/mgos-wp-poster"), "--cached"], capture_output=True, text=True).stdout.strip()
        tf = lambda v: "true" if v else "false"
        return {"Background": QUrl.fromLocalFile(poster).toString() if poster else "Backgrounds/wallpaper.jpg",
                "BackgroundMode": g("sddm_bg_mode"), "PixelSize": g("sddm_pixel_size"), "Dim": g("sddm_dim"),
                "Blur": tf(g("sddm_blur")), "Accent": acc, "ClockStyle": g("sddm_clock_style"),
                "Clock24": tf(g("sddm_clock24")), "ShowSeconds": tf(g("sddm_seconds")), "PixelAvatar": tf(g("sddm_pixel_avatar"))}

    def sddm_changed(self, sync=True):
        if getattr(self, "sddm_preview", None) is not None:
            self.sddm_preview.update_config(self.sddm_conf())
            classic = self.settings.get("sddm_theme", "pixel") == "classic"
            self.sddm_preview.setVisible(not classic)
            if hasattr(self, "sddm_pixel_card"): self.sddm_pixel_card.setEnabled(not classic)
        if not sync:
            return
        # застосувати в системі (root-скрипт через sudo -n), з дебаунсом — повзунки шлють багато змін
        if not hasattr(self, "_sddm_sync"):
            self._sddm_sync = QTimer(self); self._sddm_sync.setSingleShot(True)
            self._sddm_sync.timeout.connect(lambda: subprocess.Popen(
                ["sudo", "-n", sync_sddm_path()],
                stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))
        self._sddm_sync.start(900)

    def create_login_page(self):
        page, lay = self.page_base("login")
        self.hero(lay, "login", "Екран входу в систему (SDDM): мінімалістична тема mgOS у стилі macOS, фон — ваші шпалери, плавний перехід із заставки.")
        lay.addWidget(self.create_card([
            SettingRow("", "", "Тема", "mgOS — мінімалістична, як на macOS; класична — попередня тема",
                       self.seg("sddm_theme", [("pixel", "mgOS"), ("classic", "Класична")])),
        ]))
        try:
            from sddm_preview import SddmPreview
            self.sddm_preview = SddmPreview(560)
            box = QWidget(); bl = QHBoxLayout(box); bl.setContentsMargins(0, 6, 0, 6)
            bl.addStretch(); bl.addWidget(self.sddm_preview); bl.addStretch()
            lay.addWidget(box)
        except Exception as e:
            self.sddm_preview = None
            print("sddm preview:", e)
        self.section(lay, "Фон")
        self.sddm_pixel_card = self.create_card([
            SettingRow("", "", "Фон", "Шпалери — ті самі, що на робочому столі (для відео — перший кадр, тож вхід без «стрибка»)",
                       self.seg("sddm_bg_mode", [("wallpaper", "Шпалери"), ("pixel", "Піксельні"), ("waves", "Хвилі")])),
            SettingRow("", "", "Розмір пікселя", "Для піксельних шпалер і хвиль", self.sl("sddm_pixel_size", 3, 16, " px")),
            SettingRow("", "", "Затемнення", "", self.sl("sddm_dim", 0, 80)),
            SettingRow("", "", "Розмиття фону", "", self.sw("sddm_blur", False)),
        ])
        lay.addWidget(self.sddm_pixel_card)
        self.section(lay, "Годинник")
        lay.addWidget(self.create_card([
            SettingRow("", "", "24-годинний формат", "", self.sw("sddm_clock24", True)),
            SettingRow("", "", "Секунди", "", self.sw("sddm_seconds", True)),
        ]))
        self.section(lay, "Застосування")
        lay.addWidget(self.create_card([
            SettingRow("", "", "Застосувати зараз", "Зміни застосовуються самі; кнопка — оновити шпалери, акцент і аватарку на екрані входу",
                       on_click=lambda: self.sddm_changed()),
        ]))
        if self.sddm_preview is not None:   # прев'ю малюється лише коли сторінку відкрито
            self.sddm_preview.update_config(self.sddm_conf())
            self.sddm_preview.setVisible(self.settings.get("sddm_theme", "pixel") != "classic")
        return page

    def create_dock_page(self):
        page, lay = self.page_base("dock")
        self.hero(lay, "dock", "Вигляд доку, збільшення іконок, закриті програми й недавні файли.")
        self.dock_preview = DockPreview(self.settings)
        lay.addWidget(GroupCard([self.dock_preview]))
        lay.addWidget(self.create_card([
            SettingRow("", "", "Розмір іконок", "", self.sl("dock_icon_size", 28, 56, " px")),
            SettingRow("", "", "Збільшення", "Іконки ростуть під курсором", self.sw("dock_magnify", True)),
            SettingRow("", "", "Сила збільшення", "", self.sl("dock_magnify_pct", 110, 220)),
            SettingRow("", "", "Прозорість фону", "0% — повністю прозорий", self.sl("dock_opacity", 0, 100)),
        ]))
        self.section(lay, "Поведінка")
        lay.addWidget(self.create_card([
            SettingRow("", "", "Док відсуває вікна", "Увімкнено — док завжди видно, вікна закінчуються над ним. "
                       "Вимкнено — док ховається і виїжджає поверх вікон", self.sw("dock_reserve", False)),
            SettingRow("", "", "Ховати програму перетягуванням на док",
                       "Перетягніть вікно на док — програма лишиться відкритою, але без вікна. Клік по іконці — повернути",
                       self.sw("dock_minimize_drag", True)),
        ]))
        self.section(lay, "Сховище (Super+A)")
        self.zram_row = SettingRow("", "", "Стискати сховані програми (zram)", self.zram_status_text(),
                                   self.sw("dock_stash_zram", True))
        lay.addWidget(self.create_card([
            SettingRow("", "", "Вікна рядом, як в Android",
                       "Сховані вікна стоять в ряд карток, під кожною — кнопка «На робочий стіл». "
                       "Три пальці вгору над карткою теж повертають вікно", self.sw("dock_stash_cards", True)),
            SettingRow("", "", "Super+Q ховає програму в сховище",
                       "Вікно зникає, програма лишається відкритою — повернути кліком по іконці в доку або Super+A. "
                       "Закрити назовсім — Shift+Super+Q", self.sw("dock_q_stash", False)),
            self.zram_row,
            SettingRow("", "", "Налаштувати zram", "Стиснена пам'ять у RAM замість swap на диску (потрібен пароль адміністратора)",
                       on_click=lambda: self.launch_app(f"kitty --class mgos-zram-setup -e sudo {Path.home()}/.local/bin/mgos-zram setup")),
        ]))
        self.section(lay, "Рамка")
        lay.addWidget(self.create_card([
            SettingRow("", "", "Рамка", "Контур доку", self.sw("dock_border", True)),
            SettingRow("", "", "Стиль рамки", "Тонка — як у топбару; акцентна — кольорова",
                       self.seg("dock_border_style", [("subtle", "Тонка"), ("accent", "Акцентна")])),
            SettingRow("", "", "Прозорість рамки", "", self.sl("dock_border_opacity", 0, 100)),
        ]))
        self.section(lay, "Закриті програми")
        lay.addWidget(self.create_card([
            SettingRow("", "", "Показувати закриті програми", "Недавно закриті програми лишаються в доку після роздільника — клік запускає знову, СКМ прибирає",
                       self.sw("dock_recent", True)),
            SettingRow("", "", "Скільки закритих програм", "", self.sl("dock_recent_count", 1, 15, "")),
        ]))
        self.section(lay, "Вигляд іконок")
        lay.addWidget(self.create_card([
            SettingRow("", "", "3D-ефект іконок", "Легка тінь і блік по контуру іконок, як у macOS", self.sw("dock_fx3d", True)),
            SettingRow("", "", "Показувати навантаження ПК", "CPU і RAM у правій частині доку", self.sw("dock_sysmon", True)),
        ]))
        self.section(lay, "Недавні файли")
        lay.addWidget(self.create_card([
            SettingRow("", "", "Показувати недавні файли", "ЛКМ — відкрити, СКМ — у теці, можна перетягнути", self.sw("dock_files", True)),
            SettingRow("", "", "Джерело", "", self.seg("dock_files_source", [("downloads", "Завантаження"), ("clipboard", "Скопійовані"), ("both", "Обидва")])),
            SettingRow("", "", "Кількість", "", self.sl("dock_files_count", 1, 8, "")),
            SettingRow("", "", "Не старші за", "Старіші файли з ~/Downloads не показуються", self.sl("dock_files_days", 1, 30, " дн")),
        ]))
        self.section(lay, "Поведінка")
        lay.addWidget(self.create_card([
            SettingRow("", "", "Не ховати док для", "Док лишається, якщо ці застосунки активні",
                       DockWhitelistEditor(self.settings.get("dock_whitelist", ""), self.save_setting)),
            SettingRow("", "", "Перезапустити док", "Застосувати налаштування", on_click=lambda: self.launch_app("bash ~/.config/SYSui/scripts/restart_dock.sh")),
        ]))
        # наведення на рядок → прев'ю показує, на що він впливає
        modes = {"Розмір іконок": "size", "Збільшення": "magnify", "Сила збільшення": "magnify", "Прозорість фону": "bg",
                 "Док відсуває вікна": "reserve", "Ховати програму перетягуванням на док": "drag",
                 "Стискати сховані програми (zram)": "stash", "Super+Q ховає програму в сховище": "stash",
                 "Рамка": "border", "Стиль рамки": "border", "Прозорість рамки": "border",
                 "Показувати закриті програми": "recent", "Скільки закритих програм": "recent",
                 "Показувати недавні файли": "files", "Джерело": "files", "Кількість": "files", "Не старші за": "files"}
        for row in page.findChildren(SettingRow):
            if row.title in modes:
                row.preview, row.preview_mode = self.dock_preview, modes[row.title]
        return page

    # --- OSD і сповіщення ---
    def create_osd_page(self):
        page, lay = self.page_base("osd")
        self.hero(lay, "osd", "Де з'являються плашки гучності, яскравості й музики, і окремо — плашка сповіщень з іконками програм і сайтів.")
        P = OsdPreview(self.settings)
        self.osd_preview = P
        lay.addWidget(GroupCard([P]))
        opts = [("bottom", "Знизу"), ("top", "Зверху"), ("center", "Центр"), ("top-right", "Праворуч ↑"), ("bottom-right", "Праворуч ↓")]
        self.section(lay, "Плашки OSD")
        lay.addWidget(self.create_card([
            SettingRow("", "", "Розташування", "Гучність, яскравість, підсвітка клавіатури, музика",
                       self.seg("osd_position", opts, seg_width=78), preview=P, preview_mode="osd"),
        ]))
        self.section(lay, "Бета")
        lay.addWidget(self.create_card([
            SettingRow("", "", "Нове OSD (Beta)",
                       "Чорна плашка зверху поверх панелі, як у kiosk (пружне розкриття) — для гучності, яскравості й підсвітки клавіатури. "
                       "Старі плашки цих трьох типів тоді не показуються; розташування вище на неї не діє",
                       self.sw("osd_beta", False)),
            SettingRow("", "", "Показати гучність", "", on_click=lambda: subprocess.Popen(["bash", "-c", "echo show | socat - UNIX-CONNECT:$HOME/.config/SYSui/volume.sock"])),
            SettingRow("", "", "Показати яскравість", "", on_click=lambda: subprocess.Popen(["bash", "-c", "echo show | socat - UNIX-CONNECT:$HOME/.config/SYSui/brightness.sock"])),
            SettingRow("", "", "Показати підсвітку клавіатури", "", on_click=lambda: subprocess.Popen(["bash", "-c", "echo kbd | socat - UNIX-CONNECT:$HOME/.config/SYSui/brightness.sock"])),
        ]))
        self.section(lay, "Сповіщення")
        lay.addWidget(self.create_card([
            SettingRow("", "", "Розташування", "Окремо від плашок OSD — щоб вони не накладались",
                       self.seg("notify_position", opts, seg_width=78), preview=P, preview_mode="notify"),
            SettingRow("", "", "Іконки програм і сайтів",
                       "Програма — за її .desktop; сповіщення сайтів у браузері показують іконку сайту, браузер — значком у куті", None,
                       preview=P, preview_mode="notify"),
            SettingRow("", "", "Показати тестове сповіщення", "",
                       on_click=lambda: subprocess.Popen(["notify-send", "-a", "mgOS", "-h", "string:desktop-entry:megumin-settings",
                                                          "Тестове сповіщення", "Так виглядатиме плашка сповіщень"]),
                       preview=P, preview_mode="notify"),
            SettingRow("", "", "Показати плашку гучності", "",
                       on_click=lambda: subprocess.Popen(["bash", "-c", "echo show | socat - UNIX-CONNECT:$HOME/.config/SYSui/volume.sock"]),
                       preview=P, preview_mode="osd"),
        ]))
        return page

    def _outage_field(self, key, ph, width):
        """Поле ~/.config/kioskOS/outage.env (його читає waybar-індикатор світла в kiosk)."""
        env = Path.home() / ".config" / "kioskOS" / "outage.env"
        vals = {}
        try:
            for ln in env.read_text().splitlines():
                if "=" in ln and not ln.lstrip().startswith("#"):
                    k, v = ln.split("=", 1); vals[k.strip()] = v.strip().strip('"\'')
        except OSError:
            pass
        e = QLineEdit(vals.get(key, "")); e.setPlaceholderText(ph); e.setFixedWidth(width)
        def done(e=e, key=key):
            import re
            if not re.fullmatch(r"[0-9.]*", e.text().strip()): return
            vals[key] = e.text().strip()
            env.parent.mkdir(parents=True, exist_ok=True)
            env.write_text("".join('%s="%s"\n' % (k, v) for k, v in vals.items() if v))
            try: (Path.home() / ".cache" / "kioskOS" / "outage.cache").unlink()   # новий запит при наступному оновленні
            except OSError: pass
        e.editingFinished.connect(done)
        return e

    # --- Kiosk ---
    def _kiosk_waybar_switch(self, module):
        """Перемикач модуля в modules-right панелі waybar kiosk (діє після перезапуску kiosk)."""
        import re
        cfg = Path.home() / ".config" / "waybar" / "kiosk.jsonc"
        def has():
            try:
                m = re.search(r'"modules-right"\s*:\s*\[([^\]]*)\]', cfg.read_text())
                return bool(m) and ('"%s"' % module) in m.group(1)
            except OSError:
                return False
        def set_(_k, on):
            try:
                t = cfg.read_text()
                m = re.search(r'("modules-right"\s*:\s*\[)([^\]]*)(\])', t)
                if not m: return
                items = [x.strip() for x in m.group(2).split(",") if x.strip()]
                q = '"%s"' % module
                if on and q not in items:
                    items.insert(0 if module == "hyprland/language" else min(1, len(items)), q)
                elif not on:
                    items = [x for x in items if x != q]
                else:
                    return
                cfg.write_text(t[:m.start(2)] + ", ".join(items) + t[m.end(2):])
            except OSError:
                pass
        return MeguminSwitch("kiosk_wb_" + module, has(), set_)

    def _kiosk_emergency_switch(self):
        f = Path.home() / ".config" / "kioskOS" / "outage_emergency"
        def set_(_k, on):
            try:
                if on:
                    f.parent.mkdir(parents=True, exist_ok=True); f.touch()
                else:
                    f.unlink()
            except OSError:
                pass
        return MeguminSwitch("kiosk_emergency", f.exists(), set_)

    # --- Шпалери kiosk (спільно для сторінок Kiosk і «Символи») ---
    KWENV = Path.home() / ".config" / "kioskOS" / "wallpaper.env"
    def _kw_get(self):
        d = {"MODE": "none", "PAUSE_COVERED": "1", "PAUSE_BATTERY": "1", "ECO": "1", "HOT_C": "75"}
        try:
            for ln in self.KWENV.read_text().splitlines():
                if "=" in ln: k, v = ln.split("=", 1); d[k.strip()] = v.strip()
        except OSError: pass
        return d
    def _kw_set(self, **kw):
        d = self._kw_get(); d.update({k: str(v) for k, v in kw.items()})
        try:
            self.KWENV.parent.mkdir(parents=True, exist_ok=True)
            self.KWENV.write_text("".join("%s=%s\n" % kv for kv in d.items()))
            subprocess.Popen([str(Path.home() / ".config/hyprland/kioskOS/kiosk-wall.sh")])
        except OSError: pass
    def kiosk_wall_rows(self):
        d = self._kw_get()
        sw = lambda key, env: MeguminSwitch(key, d[env] == "1", lambda _k, on: self._kw_set(**{env: 1 if on else 0}))
        return [
            SettingRow("", "", "Шпалери kiosk", "«Символи» (рекомендовано) — статичний кадр через swaybg, ≈0 CPU і без нагріву. «Анімовані» — відео 960×540 (mpvpaper): кожен кадр будить CPU/GPU, від батареї ≈+4…5 Вт в еко-режимі (1080p 6 к/с було +15 Вт). «Без шпалер» — чорний фон",
                       control=SegmentedSelector("kiosk_wall", [("none", "Без шпалер"), ("symbols", "Символи"), ("symbols_anim", "Символи (анімовані)")], d["MODE"], lambda _k, v: self._kw_set(MODE=v))),
            SettingRow("", "", "Еко-анімація (3 к/с)", "Вдвічі менше кадрів і нагріву; вимкнено — 6 к/с", sw("kiosk_wp_eco", "ECO")),
            SettingRow("", "", "Пауза відео-шпалер", "Коли відкрите вікно на весь екран", sw("kiosk_wp_pause_fs", "PAUSE_COVERED")),
            SettingRow("", "", "Пауза на батареї", "Від батареї анімація стоїть кадром (перевіряється при перемиканні вікон/столів, без фонового опитування)",
                       sw("kiosk_wp_pause_bat", "PAUSE_BATTERY")),
            SettingRow("", "", "Пауза при перегріві", "CPU ≥75 °C — анімація стоїть кадром, оживає нижче 65 °C (перевірка на подіях вікон)",
                       MeguminSwitch("kiosk_wp_hot", d["HOT_C"] != "0", lambda _k, on: self._kw_set(HOT_C=75 if on else 0))),
        ]

    # --- Для розробника: сервіси моніторингу (systemctl --user start/stop; без автозапуску) ---
    def dev_monitor_section(self, lay, default_sess="mgos"):
        devmon = str(Path.home() / ".local/bin/mgos-devmon")
        def state(which):
            try:
                return subprocess.run([devmon, "status", which], capture_output=True, text=True, timeout=3).stdout.strip() == "on"
            except Exception:
                return False
        def toggle(which):
            return lambda _k, on: subprocess.Popen([devmon, "start" if on else "stop", which])
        def txt(which):
            return "працює" if state(which) else "зупинено"
        self.section(lay, "Для розробника")
        lay.addWidget(self.create_card([
            SettingRow("", "", "Моніторинг курсора і тачпада", "Стан: " + txt("input") + ". Лог лагів/фантомів тачпада; стартує разом із сесією першим, якщо ввімкнено. Окремо для mgOS і kiosk",
                       MeguminSwitch("devmon_input", state("input"), toggle("input"))),
            SettingRow("", "", "Моніторинг споживання і навантаження", "Стан: " + txt("power") + ". CPU, температура, PSI, RAM, батарея раз на 5 с; стартує разом із сесією першим, якщо ввімкнено",
                       MeguminSwitch("devmon_power", state("power"), toggle("power"))),
            SettingRow("", "", "Показати звіт", "Середнє/макс за годину окремо для mgOS і kiosk",
                       LinkButton("Звіт", lambda: subprocess.Popen([devmon, "report"]))),
            SettingRow("", "", "Каталог логів", "~/.local/share/mgos/monitor/{mgos,kiosk}",
                       LinkButton("Відкрити", lambda: subprocess.Popen([devmon, "dir"]))),
        ]))
        from mgset.monitor_panel import MonitorPanel
        lay.addWidget(MonitorPanel(default_sess))

    def monitor_link_row(self, lay):
        lay.addWidget(self.create_card([
            SettingRow("", "", "Моніторинг", "Графіки навантаження, споживання, тачпада і список подій",
                       LinkButton("Відкрити", lambda: self.open_page("monitor"))),
        ]))

    def create_monitor_page(self):
        page, lay = self.page_base("monitor")
        self.hero(lay, "monitor", "Показує, чи не гальмує комп'ютер (курсор, тачпад, процесор, батарея), чому — і що з цим робити.")
        devmon = str(Path.home() / ".local/bin/mgos-devmon")
        from mgset.monitor_panel import MonitorPanel   # #168: простий режим + «Розширений режим» + «Докладніше для майстрів»
        lay.addWidget(MonitorPanel("both", devmon=devmon))
        for w in ("курсор", "тачпад", "лаг", "процесор", "батарея", "температура", "діагностика", "графіки", "події"):
            self.page_words[self._building].append(w)
        return page

    def create_kiosk_page(self):
        page, lay = self.page_base("kiosk")
        self.hero(lay, "kiosk", "Налаштування режиму kiosk: індикатори на панелі, плашки гучності й світла, графік відключень. Зміни панелі діють після перезапуску kiosk.")
        home = Path.home()
        osd = home / ".config/hyprland/kioskOS/osd"
        self.section(lay, "Індикатори на панелі")
        lay.addWidget(self.create_card([
            SettingRow("", "", "Розкладка мови", "us/ua на панелі kiosk, клік — перемкнути",
                       control=self._kiosk_waybar_switch("hyprland/language")),
            SettingRow("", "", "Індикатор світла", "● світло є / нема / екстрене і відлік до відключення",
                       control=self._kiosk_waybar_switch("custom/outage")),
        ]))
        self.section(lay, "Світло")
        lay.addWidget(self.create_card([
            SettingRow("", "", "Група відключень", "Черга за графіком Yasno, напр. 3.1 — kiosk покаже плашку перед відключенням і коли світло зникне / повернеться",
                       control=self._outage_field("GROUP", "3.1", 90)),
            SettingRow("", "", "Регіон (id)", "25 — Київ; інші — у API Yasno", control=self._outage_field("REGION", "25", 70)),
            SettingRow("", "", "Оператор (id)", "902 — ДТЕК Київські електромережі", control=self._outage_field("DSO", "902", 70)),
            SettingRow("", "", "Екстрене відключення", "Позначка для індикатора й плашки (файл outage_emergency); вимкніть, коли світло є",
                       control=self._kiosk_emergency_switch()),
            SettingRow("", "", "Показати тестову плашку світла", "", on_click=lambda: subprocess.Popen([str(osd / "kpow"), "test"])),
            SettingRow("", "", "Показати плашку екстреного відключення", "", on_click=lambda: subprocess.Popen([str(osd / "kpow"), "emerg"])),
            SettingRow("", "", "Графік відключень (запасний)", "Відкрити ~/.config/kioskOS/outages.conf — ручний графік, якщо Yasno недоступний",
                       on_click=lambda: subprocess.Popen(["xdg-open", str(home / ".config/kioskOS/outages.conf")])),
        ]))
        self.section(lay, "Шпалери kiosk")
        lay.addWidget(self.create_card(self.kiosk_wall_rows()))
        self.section(lay, "Плашки kosd")
        lay.addWidget(self.create_card([
            SettingRow("", "", "Тест: гучність", "Плашка гучності kiosk (гучність повертається на місце)",
                       on_click=lambda: subprocess.Popen(["bash", "-c", '"$1" vol up; sleep 1.3; "$1" vol down', "_", str(osd / "kosd")])),
            SettingRow("", "", "Тест: яскравість", "Плашка яскравості kiosk (яскравість повертається на місце)",
                       on_click=lambda: subprocess.Popen(["bash", "-c", '"$1" bri up; sleep 1.3; "$1" bri down', "_", str(osd / "kosd")])),
        ]))
        self.monitor_link_row(lay)
        return page

    # --- Панелі та віджети ---
    def create_panels_page(self):
        page, lay = self.page_base("panels")
        self.hero(lay, "panels", "Топбар, Control Center і поведінка модулів SYSui.")
        self.accent_wal_switch = MeguminSwitch("accent_mode", self.settings.get("accent_mode") != "custom", self.set_accent_from_wal)
        self.section(lay, "Топбар")
        lay.addWidget(self.create_card([
            SettingRow("", "", "Стиль", "Бульбашки, крапки замість цифр або суцільна плашка як у macOS",
                       self.seg("topbar_style", [("bubbles", "Бульбашки"), ("dots", "Крапки"), ("macos", "macOS")])),
            SettingRow("", "", "Мова", "Як показувати розкладку", self.seg("topbar_lang", [("flag", "Прапорець"), ("text", "Букви"), ("icon", "Іконка")])),
            SettingRow("", "", "Прозорість фону", "0% — повністю прозорий", self.sl("topbar_opacity", 0, 100)),
            SettingRow("", "", "Рамки", "Тонкий контур бульбашок / нижній край плашки", self.sw("topbar_border", True)),
            SettingRow("", "", "Кнопка вимкнення", "⏻ ліворуч у топбарі. Меню живлення лишається в Control Center і на Super + O", self.sw("topbar_power", True)),
            SettingRow("", "", "Блок годинника", "Клік по годиннику: календар, музика, фокус-таймер",
                       on_click=lambda: self.launch_app("pkill -USR1 -x topbar")),
        ]))
        self.section(lay, "Control Center")
        lay.addWidget(self.create_card([
            SettingRow("", "", "Прозорість панелі", "", self.sl("cc_opacity", 30, 100)),
            SettingRow("", "", "Акцент із шпалер", "Колір усіх панелей береться з pywal", self.accent_wal_switch),
            SettingRow("", "", "Сторож модулів", "Перезапускати модулі SYSui, якщо вони впали", self.sw("watchdog", True)),
            SettingRow("", "", "Системні сповіщення", "Спливаючі попередження про збої", self.sw("sys_popups", True)),
        ]))
        return page

    # --- Дашборд робочого столу 1 (логіка — dashboard_settings.py) ---
    def create_dashboard_page(self):
        page, lay = self.page_base("dashboard")
        self.hero(lay, "dashboard", "Віджети на робочому столі 1: годинник, система, мережа, погода, музика, нотатки, швидкі дії, календар.")
        import dashboard_settings
        dashboard_settings.build_page(self, lay, SettingRow, MeguminSwitch, SegmentedSelector, GroupCard)
        return page

    # --- Батарея ---
    def create_power_page(self):
        page, lay = self.page_base("power")
        bat = ""
        for d in glob.glob("/sys/class/power_supply/BAT*"):
            try:
                cap = open(d + "/capacity").read().strip()
                st = open(d + "/status").read().strip()
                bat = f"Заряд {cap}% · " + {"Charging": "заряджається", "Discharging": "від батареї", "Full": "заряджена"}.get(st, "від мережі")
            except Exception: pass
        self.hero(lay, "power", bat or "Температури, кулери та режим живлення.")
        try: self.page_words[self._building] += ["батарея", "температура", "кулер", "вентилятор", "продуктивність", "сенсори"]
        except Exception: pass
        tiles = QWidget(); tl = QHBoxLayout(tiles); tl.setContentsMargins(0, 0, 0, 0); tl.setSpacing(10)
        self.perf_tiles = {k: StatTile(n) for k, n in (("cpu", "Процесор"), ("gpu", "Відеокарта"), ("fan1", "Кулер"), ("nvme", "Диск NVMe"))}
        for t in self.perf_tiles.values(): tl.addWidget(t)
        lay.addWidget(tiles)
        self.section(lay, "Живлення")
        lay.addWidget(self.create_card([
            SettingRow("", "", "Режим живлення", "Економ — довше від батареї, Макс — для ігор",
                       PowerProfileSelector(self.settings.get("power_profile", "balanced"), self.save_setting)),
            SettingRow("", "", "Споживання енергії", "Що з'їдає батарею (btop)", on_click=lambda: self.launch_app("kitty -e btop")),
        ]))
        self.section(lay, "Економія та оптимізація")
        lay.addWidget(self.create_card([
            SettingRow("", "", "Запечений блюр на весь екран",
                       "Поки вікно на весь екран, відео-шпалери на паузі — розмиття не перераховується і майже нічого не коштує, "
                       "а після виходу перехід непомітний",
                       self.sw("eco_fs_blur", True)),
            SettingRow("", "", "Запечений блюр віджетів",
                       "Віджети (годинник, док, runner…) малюють розмиті шпалери самі, коли на столі немає вікон. "
                       "Вимкни — повернеться звичайне живе розмиття Hyprland",
                       self.sw("baked_blur", True)),
        ]))
        self.section(lay, "Кулер")
        self.fan_selector = SegmentedSelector("fan_mode", [("auto", "Авто"), ("quiet", "Тихий"), ("balanced", "Баланс"),
                                                           ("performance", "Макс"), ("curve", "Крива")],
                                              fan_status().get("mode", "auto"), self.save_setting)
        self.fan_row = SettingRow("", "", "Режим кулера", "Зараз: …", self.fan_selector)
        rows = [self.fan_row]
        fs = fan_status()
        if fs.get("writable") != "1" or fs.get("split") != "1":
            rows.append(SettingRow("", "", "Дозволити керування кулером",
                                   "Один раз потрібен пароль: права на профіль прошивки кулера",
                                   LinkButton("Дозволити", self.install_fan_rule)))
        lay.addWidget(self.create_card(rows))
        # графік кривої: видно завжди, працює в режимі «Крива»
        self.fan_curve_card = QWidget(); cl = QVBoxLayout(self.fan_curve_card); cl.setContentsMargins(0, 0, 0, 0); cl.setSpacing(6)
        self.fan_curve = FanCurveWidget(lambda: self.settings.get("fan_mode") == "curve" and
                                        subprocess.Popen([MGOS_FAN, "set", "curve"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))
        hint = QLabel("Тягніть точки: при якій температурі які оберти. Клік по порожньому місцю — нова точка, правий клік — прибрати. "
                      "Прошивка Samsung вміє лише 4 рівні, тому реальні оберти змінюються сходинками за смугами.")
        hint.setProperty("role", "desc"); hint.setWordWrap(True)
        box = QWidget(); bl = QVBoxLayout(box); bl.setContentsMargins(14, 12, 14, 10); bl.setSpacing(6)
        bl.addWidget(self.fan_curve); bl.addWidget(hint)
        rl2 = QHBoxLayout(); rl2.addStretch(); rl2.addWidget(LinkButton("За замовчуванням", self.fan_curve.reset)); bl.addLayout(rl2)
        cl.addWidget(GroupCard([box]))
        lay.addWidget(self.fan_curve_card)
        self.settings["fan_mode"] = fan_status().get("mode", "auto")   # правда — у mgos-fan, не в settings.json
        self.fan_curve_card.setVisible(self.settings["fan_mode"] == "curve")
        self.refresh_fan()
        if not getattr(self, "fan_timer", None):
            self.fan_timer = QTimer(self, interval=2000)
            self.fan_timer.timeout.connect(self.refresh_fan)
            self.fan_timer.start()
        return page

    def refresh_fan(self):
        row = getattr(self, "fan_row", None)
        if row is None: return
        # оновлюємо лише видиму сторінку «Батарея» і лише коли вікно не згорнуте
        if getattr(self, "_fan_once", False) and not (row.isVisible() and self.isVisible()): return
        self._fan_once = True
        st = fan_status()
        rpm = int(st.get("rpm", "0") or 0)
        spin = f"{rpm} об/хв" if rpm else "зупинений"
        names = {"low-power": "економ", "quiet": "тихий", "balanced": "баланс", "performance": "макс"}
        txt = f"Зараз: {spin} · CPU {st.get('temp', '?')}°C · крива прошивки «{names.get(st.get('profile', ''), st.get('profile', '?'))}»"
        try: row.desc_lbl.setText(txt)
        except Exception: pass
        tiles = getattr(self, "perf_tiles", None)
        if tiles:
            try:
                cpu = int(st.get("temp", "0") or 0)
                sens = dict(st.get("sensors", []))
                tiles["cpu"].set(f"{cpu}°C" if cpu else "—", "", temp_color(cpu))
                g = sens.get("GPU")
                tiles["gpu"].set(f"{g}°C" if g else "—", "", temp_color(g or 0))
                tiles["fan1"].set(f"{rpm}" if rpm else "стоїть", "об/хв" if rpm else "", ACCENT[0])
                n = sens.get("NVMe")
                tiles["nvme"].set(f"{n}°C" if n else "—", "", "#30d158" if (n or 0) < 55 else "#ff9f0a" if (n or 0) < 70 else "#ff453a")
            except RuntimeError: pass
        fc = getattr(self, "fan_curve", None)
        if fc is not None:
            try: fc.set_live(int(st.get("temp", "0") or 0), rpm)
            except Exception: pass

    def install_fan_rule(self):
        cmd = (f"echo 'mgOS: дозволяю керування кулером (потрібен пароль один раз)'; "
               f"sudo {MGOS_FAN} install && echo '✓ Готово' || echo '✗ Не вдалося'; sleep 1.2")
        subprocess.Popen(["kitty", "--class", "mgos-recovery", "-e", "bash", "-c", cmd], start_new_session=True,
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        def check(n=0):
            st = fan_status()
            if st.get("writable") == "1" and st.get("split") == "1":
                subprocess.Popen([MGOS_FAN, "set", self.settings.get("fan_mode", "auto")], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                self.rebuild_page("power")
            elif n < 40: QTimer.singleShot(1500, lambda: check(n + 1))
        QTimer.singleShot(3000, check)

    # --- Система ---
    def create_system_page(self):
        page, lay = self.page_base("system")
        self.hero(lay, "system", "Оновлення, моніторинг і перезапуск оболонки mgOS.")
        lay.addWidget(self.create_card([
            SettingRow("", "", "Про систему", "Залізо, версія mgOS", on_click=lambda: self.launch_app(f"echo show | socat - UNIX-CLIENT:{Path.home()}/.config/SYSui/about.sock")),
            SettingRow("", "", "Оновлення", "Пакети системи (yay)", on_click=lambda: self.launch_app("kitty -e yay")),
            SettingRow("", "", "Монітор ресурсів", "btop", on_click=lambda: self.launch_app("kitty -e btop")),
        ]))
        self.section(lay, "Оболонка")
        lay.addWidget(self.create_card([
            SettingRow("", "", "Перезапустити Ignis", "Підняти оболонку після збою", on_click=lambda: self.launch_app("ignis quit; sleep 0.6; hyprctl dispatch exec 'ignis init'")),
            SettingRow("", "", "Перезапустити модулі SYSui", "Топбар, док, Control Center та OSD", on_click=lambda: self.launch_app("bash ~/.config/SYSui/scripts/restart_all.sh")),
        ]))
        self.section(lay, "Відновлення")
        lay.addWidget(self.create_card([
            SettingRow("", "", "Відновити систему", "Свіжий інсталятор mgOS із GitHub: повернути конфіги, панелі й тему або перевстановити",
                       LinkButton("Відкрити інсталятор", lambda: self.launch_app("kitty --class mgos-recovery -e ~/.local/bin/mgos-recovery"))),
            SettingRow("", "", "Локальний інсталятор", "Копія, з якої систему було встановлено (~/.local/share/mgos/installer)",
                       LinkButton("Відкрити", self.launch_local_installer)),
        ]))
        self.monitor_link_row(lay)
        return page

    # --- Системні звуки ---
    def create_sounds_page(self):
        page, lay = self.page_base("sounds")
        self.hero(lay, "sounds", "Звуки сповіщень, зарядки, гучності та знімків екрана. Тема mgOS — м'які «скляні» тони.")
        g = lambda k: self.settings.get(k, SOUND_DEFAULTS[k])
        self.snd_widgets = {
            "sounds_enabled": MeguminSwitch("sounds_enabled", bool(g("sounds_enabled")), self.save_setting),
            "sounds_volume": MeguminSlider("sounds_volume", g("sounds_volume"), 0, 100, "%", self.save_setting, width=200),
        }
        themes = list_sound_themes() or [("mgos", "mgOS")]
        self.snd_theme = MacPopup("sound_theme", themes, g("sound_theme"), self.save_setting, width=220)
        lay.addWidget(self.create_card([
            SettingRow("", "", "Системні звуки", "Увімкнено за замовчуванням", self.snd_widgets["sounds_enabled"]),
            SettingRow("", "", "Гучність системних звуків", "Окремо від гучності музики й відео", self.snd_widgets["sounds_volume"]),
            SettingRow("", "", "Звукова тема", "Застосунки GTK і Firefox теж її використовують", self.snd_theme),
            SettingRow("", "", "Звук натискань у меню", "Клацання кнопок у застосунках GTK", self.sw("sounds_input", False)),
            SettingRow("", "", "Звук підключення Bluetooth", "Коли Bluetooth-пристрій підключається чи відключається", self.sw("bt_sound", True)),
            SettingRow("", "", "Звук підключення Bluetooth: вибір", "Що грати при підключенні",
                       MacPopup("bt_sound_connect", [(e, t) for e, t, _ in SOUND_EVENTS], self.settings.get("bt_sound_connect", "bt-c2"), self.save_setting, width=220)),
            SettingRow("", "", "Звук відключення Bluetooth: вибір", "Що грати при відключенні",
                       MacPopup("bt_sound_disconnect", [(e, t) for e, t, _ in SOUND_EVENTS], self.settings.get("bt_sound_disconnect", "bt-d2"), self.save_setting, width=220)),
            SettingRow("", "", "Вібрація", "У цьому ноутбуці й у Magic Mouse немає вібромотора — вмикати нічого", None),
        ]))
        self.section(lay, "Звуки подій")
        off = set(self.settings.get("sounds_off", []))
        rows = []
        for ev, title, desc in SOUND_EVENTS:
            box = QWidget(); bl = QHBoxLayout(box); bl.setContentsMargins(0, 0, 0, 0); bl.setSpacing(12)
            bl.addWidget(LinkButton("▶  Прослухати", lambda e=ev: subprocess.Popen([str(Path.home() / ".local/bin/mgos-sound"), e, "--force"])))
            bl.addWidget(MeguminSwitch(f"snd:{ev}", ev not in off, self.toggle_sound_event))
            rows.append(SettingRow("", "", title, desc, box))
        lay.addWidget(self.create_card(rows))
        lay.addWidget(self.create_card([
            SettingRow("", "", "Скинути звуки", "Тема mgOS, гучність 70%, усі події увімкнено", LinkButton("За замовчуванням", self.reset_sounds)),
        ]))
        return page

    def toggle_sound_event(self, key, on):
        ev = key.split(":", 1)[1]
        off = set(self.settings.get("sounds_off", []))
        (off.discard if on else off.add)(ev)
        self.save_setting("sounds_off", sorted(off))

    def reset_sounds(self):
        for k, v in SOUND_DEFAULTS.items(): self.save_setting(k, v)
        self.save_setting("sounds_off", [])
        self.rebuild_page("sounds")

    def apply_sounds(self):
        on = bool(self.settings.get("sounds_enabled", True))
        th = self.settings.get("sound_theme", "mgos") or "mgos"
        cmds = [["gsettings", "set", "org.gnome.desktop.sound", "event-sounds", "true" if on else "false"],
                ["gsettings", "set", "org.gnome.desktop.sound", "theme-name", th],
                ["gsettings", "set", "org.gnome.desktop.sound", "input-feedback-sounds",
                 "true" if on and self.settings.get("sounds_input", False) else "false"]]
        for c in cmds: subprocess.Popen(c, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        set_gtk_ini("gtk-enable-event-sounds", 1 if on else 0)
        set_gtk_ini("gtk-sound-theme-name", th)



__all__ = [n for n in dir() if not n.startswith('__')]  # реекспорт усього (і _приватних) наступним модулям
