"""mgOS Налаштування — ядро вікна MeguminSettings (сторінки — mixin-и mgset/pages_*.py).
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
from mgset.pages_misc import *  # noqa: F401,F403
from mgset.pages_storage import PagesStorageMixin  # #167 «Сховище»
from mgset.pages_restore import PagesRestoreMixin  # #170 «Точки відновлення»


class MeguminSettings(PagesNetMixin, PagesLookMixin, PagesInputMixin, PagesSystemMixin, PagesMiscMixin, PagesStorageMixin, PagesRestoreMixin, QWidget):
    def __init__(self):
        super().__init__()
        self.config_dir = Path.home() / ".config" / "megumin-os"
        self.config_file = self.config_dir / "settings.json"
        # повільні зовнішні виклики стартують паралельно (раніше йшли послідовно)
        self._early = {}
        try:
            self._early["icon"] = subprocess.Popen(["gsettings", "get", "org.gnome.desktop.interface", "icon-theme"],
                                                   stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
            self._early["accent"] = subprocess.Popen([str(Path.home() / ".local/bin/mgos-accent")],
                                                     stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
        except Exception: pass
        self.setup_icon_theme()
        self.accent_color = self.get_wal_accent_color()
        ACCENT[0] = self.accent_color
        self.settings = self.get_real_system_states()
        self.tp = TouchpadBackend(self.settings)
        self.history, self.hist_pos = [], -1
        self.page_words = {}
        self.all_rows = []
        self.search_index = []   # (індекс сторінки, заголовок, підказка, віджет) — з реальних рядків
        T.clear(); T.update(DARK if self.settings.get("dark_theme", True) else LIGHT)
        apply_palette()
        QApplication.instance().setStyleSheet(build_qss())
        self.initUI()

    # ---------------- стан системи ----------------
    def setup_icon_theme(self):
        try:
            pr = self._early.get("icon")
            theme = (pr.communicate(timeout=3)[0] if pr else subprocess.run(["gsettings", "get", "org.gnome.desktop.interface", "icon-theme"],
                     capture_output=True, text=True).stdout).strip().replace("'", "")
            QIcon.setThemeName(theme if theme else "WhiteSur")
        except Exception:
            QIcon.setThemeName("WhiteSur")
        paths = QIcon.themeSearchPaths()
        for p in ["/usr/share/icons", os.path.expanduser("~/.local/share/icons"), os.path.expanduser("~/.icons")]:
            if p not in paths: paths.append(p)
        QIcon.setThemeSearchPaths(paths)

    def get_wal_accent_color(self):
        # Той самий акцент, що й у всіх модулях SYSui: власний колір або розумний вибір зі шпалер (mgos-accent)
        try:
            with open(self.config_file, "r") as f:
                saved = json.load(f)
            if saved.get("accent_mode") == "custom" and str(saved.get("accent_color", "")).startswith("#"):
                return saved["accent_color"]
        except Exception: pass
        # акцент зі шпалер — той самий розумний вибір, що й у SYSui (не сирий pywal color5)
        try:
            pr = self._early.get("accent")
            o = (pr.communicate(timeout=3)[0] if pr else subprocess.run([str(Path.home() / ".local/bin/mgos-accent")],
                 capture_output=True, text=True, timeout=3).stdout).strip()
            if re.fullmatch(r"#[0-9A-Fa-f]{6}", o): return o
        except Exception: pass
        return "#C86FA3"

    def get_real_system_states(self):
        state = dict(PANEL_DEFAULTS)
        state.update(TP_DEFAULTS)
        state["video_optimization"] = False
        state["wp_anime4k"] = False
        state["dock_whitelist"] = "nautilus, kitty, wezterm, ignis, code, modrinth-app, steam, spotify"
        try:
            if self.config_file.exists():
                with open(self.config_file, "r") as f:
                    state.update(json.load(f))
        except Exception: pass

        # усі запити — паралельно: час запуску = найповільніший з них, а не сума (~0.8 с → ~0.2 с)
        cmds = {"wifi": "nmcli -t -f WIFI general", "bt": "bluetoothctl show | grep 'Powered: yes'",
                "blur": "hyprctl getoption decoration:blur:enabled -j",
                "theme": "gsettings get org.gnome.desktop.interface color-scheme",
                "night": "pgrep hyprsunset", "pp": "powerprofilesctl get"}
        procs = {k: subprocess.Popen(c, shell=True, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
                 for k, c in cmds.items()}
        out = {}
        for k, pr in procs.items():
            try: out[k] = pr.communicate(timeout=1.5)[0].strip()
            except Exception:
                pr.kill(); out[k] = ""
        state["wifi_enabled"] = out["wifi"] == "enabled"
        state["bluetooth_enabled"] = bool(out["bt"])
        try: state["hyprland_blur"] = bool(json.loads(out["blur"]).get("int", 1))
        except Exception: state["hyprland_blur"] = True
        state["dark_theme"] = "prefer-dark" in out["theme"] if out["theme"] else True
        state["night_light"] = bool(out["night"])
        state["power_profile"] = out["pp"] or "balanced"
        return state

    def get_current_accent(self):
        return self.accent_color

    def save_setting(self, key, value):
        self.settings[key] = value
        self.config_dir.mkdir(parents=True, exist_ok=True)
        # Перечитуємо файл і змінюємо ЛИШЕ один ключ: модулі SYSui (Control Center)
        # теж пишуть у settings.json, і повний перезапис затирав би їхні зміни.
        data = {}
        try:
            with open(self.config_file, "r") as f:
                data = json.load(f)
        except Exception:
            data = {}
        data[key] = value
        tmp = str(self.config_file) + ".tmp"
        with open(tmp, "w") as f:
            json.dump(data, f, indent=4, ensure_ascii=False)
        os.replace(tmp, self.config_file)
        self.apply_system_setting(key, value)

    def apply_system_setting(self, key, value):
        DEVNULL = subprocess.DEVNULL
        try:
            if key.startswith("sddm_") or key in ("accent_mode", "accent_color"):
                self.sddm_changed()
            if key == "dock_q_stash":
                self.write_close_binds(bool(value))
            if key.startswith(("tp_", "kb_", "ms_", "mm_", "mk_")):
                self.tp.apply()
                if hasattr(self, "tp_preview"): self.tp_preview.update()
                if key.startswith("mk_"):
                    self.refresh_mk_status()
                    if hasattr(self, "mk_preview"): self.mk_preview.update()
                if key.startswith("mm_"):
                    self.refresh_mm_status()
                    if hasattr(self, "mm_preview"):   # бік кліку / прокрутка змінились — перемалювати жест
                        P = self.mm_preview; cur = {"secondary_left": "secondary", "off": "scroll"}.get(P.mode, P.mode)
                        P.mode = None; P.set_mode(cur)
            elif key == "wifi_enabled":
                subprocess.Popen(["nmcli", "radio", "wifi", "on" if value else "off"], stdout=DEVNULL, stderr=DEVNULL)
            elif key == "bluetooth_enabled":
                subprocess.Popen(["bluetoothctl", "power", "on" if value else "off"], stdout=DEVNULL, stderr=DEVNULL)
            elif key == "hyprland_blur":
                subprocess.Popen(["hyprctl", "keyword", "decoration:blur:enabled", str(value).lower()], stdout=DEVNULL, stderr=DEVNULL)
                write_blur_conf(self.settings)
            elif key.startswith("blur_"):
                subprocess.Popen(["hyprctl", "keyword", f"decoration:blur:{blur_option(key)}", blur_value(key, value)], stdout=DEVNULL, stderr=DEVNULL)
                write_blur_conf(self.settings)
            elif key in ("liquid_glass", "liquid_intensity", "liquid_whole"):
                self.apply_liquid_glass()
            elif key == "kbd_light" and KBD_LED:
                subprocess.Popen(["brightnessctl", "-q", "-d", KBD_LED.name, "set", str(int(value))], stdout=DEVNULL, stderr=DEVNULL)
            elif key.startswith("ui_scale:"):
                self.apply_scale(key.split(":", 1)[1], value)
            elif key in ("sounds_enabled", "sound_theme", "sounds_volume", "sounds_input"):
                self.apply_sounds()
            elif key == "dark_theme":
                subprocess.Popen(["gsettings", "set", "org.gnome.desktop.interface", "color-scheme", "prefer-dark" if value else "default"],
                                 stdout=DEVNULL, stderr=DEVNULL)
                # GTK3 (і діалоги xdg-desktop-portal-gtk у Firefox тощо) color-scheme не читає — лише цей ключ
                set_gtk_ini("gtk-application-prefer-dark-theme", 1 if value else 0)
                self.apply_ui_theme()
            elif key == "night_light":
                if value: subprocess.Popen(["hyprsunset", "-t", "4000"], start_new_session=True, stdout=DEVNULL, stderr=DEVNULL)
                else: subprocess.Popen(["killall", "hyprsunset"], stdout=DEVNULL, stderr=DEVNULL)
            elif key == "power_profile":
                # лише процесор; кулер у «Авто» підхопить зміну сам (mgos-fan слухає D-Bus), «Крива» лишається кривою
                subprocess.Popen(["powerprofilesctl", "set", value], stdout=DEVNULL, stderr=DEVNULL)
            elif key == "fan_mode":
                subprocess.Popen([MGOS_FAN, "set", value], stdout=DEVNULL, stderr=DEVNULL)
                if getattr(self, "fan_curve_card", None): self.fan_curve_card.setVisible(value == "curve")
                QTimer.singleShot(600, self.refresh_fan)
            elif key == "volume":
                subprocess.Popen(["wpctl", "set-volume", "@DEFAULT_AUDIO_SINK@", f"{value}%"], stdout=DEVNULL, stderr=DEVNULL)
            elif key == "screen_brightness":
                subprocess.Popen(["brightnessctl", "-q", "set", f"{max(1, value)}%"], stdout=DEVNULL, stderr=DEVNULL)
        except Exception: pass

    def apply_liquid_glass(self):
        """«Рідке скло» (BETA): файл для наступних входів + наживо через hyprctl (лише в сесії mgOS, не kiosk/rime).
        Вимкнення — hyprctl reload: повертає blur-user.conf, рамку pywal і непрозорі вікна точно як було."""
        prm = write_liquid_conf(self.settings)
        if not hypr_is_mgos(): return
        if prm:
            from mgset.liquid_shader import BLUR_RULES
            # screen_shader спершу порожній — щоб Hyprland перечитав перегенерований файл з тим самим шляхом
            batch = ";".join(["keyword decoration:screen_shader [[EMPTY]]"] + [f"keyword {k} {v}" for k, v in prm.items()]
                             + [f"keyword layerrule {r}" for r in BLUR_RULES])
            subprocess.Popen(["hyprctl", "--batch", batch], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        else:
            subprocess.Popen(["hyprctl", "reload"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    def launch_app(self, cmd, close_ui=False):
        subprocess.Popen(cmd, shell=True, start_new_session=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        if close_ui: self.close()

    def launch_local_installer(self):
        """Локальний графічний інсталятор. Якщо його бінарник уже зібраний — відкриваємо одразу;
        якщо треба збирати / доставляти пакети (sudo) — у терміналі, щоб було видно пароль і помилки.
        Раніше скрипт мовчки падав без терміналу і вікно просто не з'являлося."""
        d = Path.home() / ".local" / "share" / "mgos" / "installer"
        script = d / "install-gui.sh"
        if not script.exists():
            subprocess.Popen(["notify-send", "-a", "Налаштування", "Локальний інсталятор не знайдено",
                              f"{d} порожня. Скористайтеся «Відновити систему» — вона завантажить свіжу копію."])
            return
        binp, src = d / "gui" / "mgos-installer", d / "gui" / "mgos_installer.cpp"
        ready = binp.exists() and os.access(binp, os.X_OK) and (not src.exists() or binp.stat().st_mtime >= src.stat().st_mtime)
        if ready:
            subprocess.Popen([str(script)], cwd=str(d), start_new_session=True,
                             stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        else:
            cmd = f"cd {json.dumps(str(d))} && ./install-gui.sh || {{ echo; read -rp 'Інсталятор завершився з помилкою — Enter'; }}"
            subprocess.Popen(["kitty", "--class", "mgos-recovery", "-e", "bash", "-c", cmd], start_new_session=True,
                             stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        subprocess.Popen(["notify-send", "-a", "Налаштування", "-t", "2500", "Відкриваю інсталятор mgOS…"],
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    def set_custom_accent(self, hex_color):
        self.accent_color = hex_color
        subprocess.Popen(f"hyprctl keyword general:col.active_border rgba({hex_color.replace('#','')}ff)", shell=True,
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        # Застосовується до ВСІХ модулів SYSui наживо
        self.save_setting("accent_color", hex_color)
        self.save_setting("accent_mode", "custom")
        if hasattr(self, "accent_wal_switch"): self.accent_wal_switch.setChecked(False)
        self.apply_ui_theme()

    def pick_accent_color(self):
        dlg = AccentColorDialog(self.accent_color, self)
        if dlg.exec():
            self.set_custom_accent(dlg.value())

    def refresh_accent_views(self):
        """Єдине джерело акценту: обидва блоки («Вигляд» і «Піксельні шпалери») перемальовуються й оновлюють прев'ю."""
        for w in getattr(self, "accent_pickers", []):
            try: w.update()
            except RuntimeError: pass
        if hasattr(self, "pixel_sig"): self.render_pixel_previews()
        if self.pixel_active(): self.pixel_sync_system()

    def set_accent_from_wal(self, key, value):
        self.save_setting("accent_mode", "wal" if value else "custom")
        self.accent_color = self.get_wal_accent_color()
        if hasattr(self, "accent_wal_switch"): self.accent_wal_switch.setChecked(bool(value))
        self.apply_ui_theme()

    def set_sddm_avatar(self):
        picker = AvatarPicker(self)
        if picker.exec() != QDialog.DialogCode.Accepted: return
        file_path = picker.chosen
        if not file_path: return
        dialog = ImageCropperDialog(file_path, self.accent_color, self.settings.get("dark_theme", True), self)
        if dialog.exec() == QDialog.DialogCode.Accepted:
            try:
                cropped = dialog.get_cropped_image()
                if not cropped.save(str(Path.home() / ".face.icon"), "PNG"):
                    raise Exception("Немає прав для запису у файл .face.icon")
                cropped.save(str(Path.home() / ".face"), "PNG")
                self.install_sddm_avatar(cropped)
                self.account.reload()
                try:
                    PROFILE_AVATAR.parent.mkdir(parents=True, exist_ok=True)
                    cropped.save(str(PROFILE_AVATAR), "PNG")
                except Exception:
                    pass
                if hasattr(self, "profile_card"): self.profile_card.reload()
                subprocess.Popen(["notify-send", "Аватарку встановлено", "Наступного разу в SDDM буде нове фото"])
            except Exception as e:
                subprocess.Popen(["notify-send", "-u", "critical", "Помилка", f"Деталі: {e}"])

    def install_sddm_avatar(self, pix):
        """Кругла копія для теми SDDM (Assets/avatar.png) + /usr/share/sddm/faces через sync_sddm.sh."""
        img = QImage(256, 256, QImage.Format.Format_ARGB32_Premultiplied)
        img.fill(Qt.GlobalColor.transparent)
        p = QPainter(img)
        p.setRenderHint(QPainter.RenderHint.Antialiasing); p.setRenderHint(QPainter.RenderHint.SmoothPixmapTransform)
        path = QPainterPath(); path.addEllipse(QRectF(2, 2, 252, 252))
        p.setClipPath(path)
        p.drawPixmap(0, 0, pix.scaled(256, 256, Qt.AspectRatioMode.KeepAspectRatioByExpanding, Qt.TransformationMode.SmoothTransformation))
        p.setClipping(False)
        p.setPen(QPen(QColor(255, 255, 255, 170), 3)); p.setBrush(Qt.BrushStyle.NoBrush)
        p.drawEllipse(QRectF(3, 3, 250, 250))
        p.end()
        cache = Path.home() / ".cache" / "megumin-os"
        cache.mkdir(parents=True, exist_ok=True)
        img.save(str(cache / "avatar_round.png"), "PNG")
        theme_assets = Path("/usr/share/sddm/themes/sddm-astronaut-theme/Assets")
        try:
            if os.access(theme_assets, os.W_OK):
                img.save(str(theme_assets / "avatar.png"), "PNG")
        except Exception:
            pass
        sync = Path(sync_sddm_path())
        if sync.exists():
            subprocess.Popen(["sudo", "-n", str(sync)],stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    def apply_ui_theme(self):
        ACCENT[0] = self.accent_color
        T.clear(); T.update(DARK if self.settings.get("dark_theme", True) else LIGHT)
        apply_palette()
        QApplication.instance().setStyleSheet(build_qss())
        for w in self.findChildren(QWidget):
            w.update()
        self.update()

    # ---------------- каркас ----------------
    def initUI(self):
        self.setWindowFlags(Qt.WindowType.FramelessWindowHint)
        self.setAttribute(Qt.WidgetAttribute.WA_TranslucentBackground)
        self.setWindowTitle("Налаштування")
        self.resize(980, 660)
        self.setMinimumSize(820, 520)

        root = QHBoxLayout(self)
        root.setContentsMargins(9, 9, 0, 0)
        root.setSpacing(0)

        # --- сайдбар: «скляна» панель, що плаває всередині вікна ---
        self.sidebar = QWidget()
        self.sidebar.setFixedWidth(250)
        self.sidebar.paintEvent = self._paint_sidebar
        sl = QVBoxLayout(self.sidebar)
        sl.setContentsMargins(6, 14, 6, 10)
        sl.setSpacing(2)
        tl = QHBoxLayout(); tl.setContentsMargins(12, 0, 0, 6)
        tl.addWidget(TrafficLights(self)); tl.addStretch()
        sl.addLayout(tl)

        sw = QWidget(); swl = QHBoxLayout(sw); swl.setContentsMargins(8, 4, 8, 6)
        self.search = QLineEdit(); self.search.setObjectName("search"); self.search.setPlaceholderText("Пошук")
        self.search.textChanged.connect(self.filter_sidebar)
        self.search.setFocusPolicy(Qt.FocusPolicy.ClickFocus)   # як у macOS: пошук не фокусується сам
        self._res_rows, self._res_cur = [], -1
        self.search.installEventFilter(self)
        swl.addWidget(self.search)
        ico = QLabel(G["search"], self.search); ico.setProperty("role", "chev"); ico.move(9, 6)
        sw.setFixedHeight(42)   # не даємо layout'у стискати пошук і аватарку, коли пунктів багато
        sl.addWidget(sw)

        self.account = AccountCard(lambda: self.open_page("profile"))
        sl.addWidget(self.account)
        sl.addSpacing(4)

        # пункти — у власній прокрутці: їх більше, ніж влазить у мінімальну висоту вікна
        side_scroll = QScrollArea(); side_scroll.setWidgetResizable(True); side_scroll.setFrameShape(QFrame.Shape.NoFrame)
        side_scroll.setHorizontalScrollBarPolicy(Qt.ScrollBarPolicy.ScrollBarAlwaysOff)
        side_scroll.setVerticalScrollBarPolicy(Qt.ScrollBarPolicy.ScrollBarAsNeeded)
        side_scroll.setStyleSheet("QScrollArea, QScrollArea > QWidget > QWidget { background: transparent; border: none; }")
        items_w = QWidget(); il = QVBoxLayout(items_w); il.setContentsMargins(4, 0, 6, 6); il.setSpacing(10)
        self.side_items, self.side_gaps, self.side_groups = [], [], {}
        self.results_box = QWidget(); self.results_lay = QVBoxLayout(self.results_box)
        self.results_lay.setContentsMargins(0, 0, 0, 0); self.results_lay.setSpacing(2)
        self.results_box.setVisible(False)
        il.addWidget(self.results_box)
        for i, (_, title, glyph, color, grp) in enumerate(PAGES):
            if grp not in self.side_groups:
                sg = SideGroup(PAGE_GROUPS[grp] if grp < len(PAGE_GROUPS) else "")
                self.side_groups[grp] = sg; il.addWidget(sg)
            if PAGES[i][0] == "profile": continue   # профіль відкривається карткою акаунта
            it = SidebarItem(i, glyph, color, title)
            it.clicked.connect(self.go)
            self.side_groups[grp].add(it)
            self.side_items.append(it)
        il.addStretch()
        side_scroll.setWidget(items_w)
        self.side_scroll = side_scroll
        sl.addWidget(side_scroll, 1)
        root.addWidget(self.sidebar)

        # --- вміст ---
        right = QWidget()
        rl = QVBoxLayout(right)
        rl.setContentsMargins(18, 6, 12, 0)
        rl.setSpacing(4)
        tb = QHBoxLayout(); tb.setSpacing(2)
        self.back_btn = NavButton(G["left"], lambda: self.nav_history(-1))
        self.fwd_btn = NavButton(G["right"], lambda: self.nav_history(+1))
        self.page_title = QLabel(""); self.page_title.setProperty("role", "h1")
        tb.addWidget(self.back_btn); tb.addWidget(self.fwd_btn); tb.addSpacing(8); tb.addWidget(self.page_title); tb.addStretch()
        self.toolbar = QWidget(); self.toolbar.setLayout(tb); self.toolbar.setFixedHeight(44)
        rl.addWidget(self.toolbar)

        self.pages = FadeStackedWidget()
        builders = dict(kiosk=self.create_kiosk_page, wifi=self.create_wifi_page, bluetooth=self.create_bluetooth_page, appearance=self.create_appearance_page,
                        wallpapers=self.create_wallpapers_page, pixelwp=self.create_pixelwp_page, asciiwp=self.create_asciiwp_page, display=self.create_display_page, sound=self.create_audio_page,
                        trackpad=self.create_trackpad_page, mouse=self.create_mouse_page, magicmouse=self.create_magicmouse_page, magickb=self.create_magickb_page, look=self.create_look_page, keyboard=self.create_keyboard_page, dock=self.create_dock_page, panels=self.create_panels_page,
                        power=self.create_power_page, system=self.create_system_page,
                        sounds=self.create_sounds_page, login=self.create_login_page, about=self.create_about_page, games=self.create_games_page, help=self.create_help_page, osd=self.create_osd_page,
                        monitor=self.create_monitor_page, storage=self.create_storage_page, restore=self.create_restore_page, developer=self.create_developer_page, profile=self.create_profile_page,
                        dashboard=self.create_dashboard_page, mgshare=self.create_mgshare_page)
        for i, (pid, *_r) in enumerate(PAGES):
            self._building = i
            self.page_words[i] = [PAGES[i][1].lower()]
            self.pages.addWidget(builders[pid]())
        rl.addWidget(self.pages, 1)
        grip = QHBoxLayout(); grip.addStretch(); grip.addWidget(QSizeGrip(self))
        rl.addLayout(grip)
        root.addWidget(right, 1)
        self.go(2, record=True)

    def _paint_sidebar(self, e):
        p = QPainter(self.sidebar)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        r = QRectF(self.sidebar.rect()).adjusted(0.5, 0.5, -0.5, -9.5)
        p.setPen(QPen(T["side_border"], 1))
        p.setBrush(T["sidebar"])
        p.drawRoundedRect(r, 18, 18)

    def paintEvent(self, e):
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        r = QRectF(self.rect()).adjusted(0.5, 0.5, -0.5, -0.5)
        rad = 0 if self.isMaximized() else 24
        p.setPen(QPen(T["win_border"], 1))
        p.setBrush(T["win"])
        p.drawRoundedRect(r, rad, rad)

    # ---------------- навігація ----------------
    def go(self, index, record=True):
        index = max(0, min(len(PAGES) - 1, int(index)))
        for it in self.side_items:
            it.selected = it.index == index
            it.update()
            if it.selected and getattr(self, "side_scroll", None):
                QTimer.singleShot(0, lambda w=it: self.side_scroll.ensureWidgetVisible(w, 0, 8))
        self.pages.setCurrentIndex(index)
        self.page_title.setText(PAGES[index][1])
        if hasattr(self, "account"):
            self.account.selected = PAGES[index][0] == "profile"; self.account.update()
        if record:
            self.history = self.history[:self.hist_pos + 1] + [index]
            self.hist_pos = len(self.history) - 1
        self.back_btn.setEnabled(self.hist_pos > 0)
        self.fwd_btn.setEnabled(self.hist_pos < len(self.history) - 1)
        self.back_btn.update(); self.fwd_btn.update()

    def nav_history(self, d):
        np_ = self.hist_pos + d
        if 0 <= np_ < len(self.history):
            self.hist_pos = np_
            self.go(self.history[np_], record=False)

    def open_page(self, spec):
        ids = [p[0] for p in PAGES]
        if str(spec) in ids: self.go(ids.index(str(spec)))
        else:
            try: self.go(int(spec))
            except ValueError: pass

    def filter_sidebar(self, text):
        q = text.strip().lower()
        first = None
        for it in self.side_items:
            ok = not q or any(q in w for w in self.page_words.get(it.index, []))
            it.setVisible(ok)
            if ok and first is None: first = it.index
        for g in self.side_gaps: g.setVisible(not q)
        for sg in getattr(self, "side_groups", {}).values():
            sg.setVisible(any(not it.isHidden() for it in sg.items))
        self.show_search_results(q)
        if q and first is not None and not self._res_hits: self.go(first)

    _res_hits = 0

    def show_search_results(self, q):
        while self.results_lay.count():
            w = self.results_lay.takeAt(0).widget()
            if w: w.deleteLater()
        self._res_rows, self._res_cur = [], -1
        hits, seen = [], set()
        if q:
            # спершу збіги в назві, потім — в описі
            for by_title in (True, False):
                for pg, title, desc, w in self.search_index:
                    key = (pg, title)
                    if key in seen: continue
                    if (q in title.lower()) if by_title else (q in desc.lower()):
                        seen.add(key); hits.append((pg, title, desc, w))
                        if len(hits) >= 10: break
                if len(hits) >= 10: break
        self._res_hits = len(hits)
        self.results_box.setVisible(bool(q))
        if not q: return
        if not hits:
            e = QLabel("Нічого не знайдено"); e.setProperty("role", "value"); e.setAlignment(Qt.AlignmentFlag.AlignCenter)
            e.setFixedHeight(56)
            self.results_lay.addWidget(e)
            return
        hits.sort(key=lambda h: h[0])   # групуємо за розділами (стабільно: порядок релевантності лишається всередині)
        last = None
        for pg, title, desc, w in hits:
            if pg != last:
                last = pg
                _, ptitle, glyph, color, _g = PAGES[pg]
                if self._res_rows:
                    sep = QFrame(); sep.setFixedHeight(1)
                    sep.setStyleSheet(f"background: {T['sep'].name(QColor.NameFormat.HexArgb)}; margin: 3px 12px;")
                    self.results_lay.addWidget(sep)
                self.results_lay.addWidget(ResultHeader(glyph, color, ptitle))
            row = ResultRow(title, desc if desc else PAGES[pg][1], q)
            row.clicked.connect(lambda pg=pg, w=w: self.open_result(pg, w))
            row._target = (pg, w)
            self.results_lay.addWidget(row)
            self._res_rows.append(row)
        self._res_move(0)

    def _res_move(self, i):
        if not self._res_rows: return
        i %= len(self._res_rows)
        if 0 <= self._res_cur < len(self._res_rows): self._res_rows[self._res_cur].set_active(False)
        self._res_cur = i
        self._res_rows[i].set_active(True)
        QTimer.singleShot(0, lambda: self.side_scroll.ensureWidgetVisible(self._res_rows[i], 0, 30) if i < len(self._res_rows) else None)

    def eventFilter(self, obj, ev):
        if obj is self.search and ev.type() == QEvent.Type.KeyPress and self._res_rows:
            k = ev.key()
            if k == Qt.Key.Key_Down: self._res_move(self._res_cur + 1); return True
            if k == Qt.Key.Key_Up: self._res_move(self._res_cur - 1); return True
            if k in (Qt.Key.Key_Return, Qt.Key.Key_Enter) and self._res_cur >= 0:
                self.open_result(*self._res_rows[self._res_cur]._target); return True
        return super().eventFilter(obj, ev)

    def open_result(self, pg, w):
        self.go(pg)
        def reveal():
            try:
                sa = w.parent()
                while sa is not None and not isinstance(sa, QScrollArea): sa = sa.parent()
                if sa is not None: sa.ensureWidgetVisible(w, 0, 80)
                if hasattr(w, "flash"): w.flash()
            except RuntimeError: pass
        QTimer.singleShot(60, reveal)

    # перетягування вікна за тулбар / порожнє місце (Wayland — системний move)
    def mousePressEvent(self, event):
        if event.button() == Qt.MouseButton.LeftButton and self.windowHandle():
            self.windowHandle().startSystemMove()

    # ---------------- будівельники сторінок ----------------
    def page_base(self, pid):
        idx = [p[0] for p in PAGES].index(pid)
        page = QScrollArea()
        page.setWidgetResizable(True)
        page.setFrameShape(QFrame.Shape.NoFrame)
        page.setHorizontalScrollBarPolicy(Qt.ScrollBarPolicy.ScrollBarAlwaysOff)
        holder = QWidget()
        hl = QHBoxLayout(holder); hl.setContentsMargins(0, 0, 6, 24)
        col = QWidget(); col.setMaximumWidth(660)
        lay = QVBoxLayout(col); lay.setContentsMargins(0, 4, 0, 0); lay.setSpacing(10)
        lay.setAlignment(Qt.AlignmentFlag.AlignTop)
        hl.addStretch(); hl.addWidget(col, 100); hl.addStretch()
        page.setWidget(holder)
        return page, lay

    def hero(self, lay, pid, desc, control=None):
        _, title, glyph, color, _g = PAGES[[p[0] for p in PAGES].index(pid)]
        lay.addWidget(HeroCard(glyph, color, title, desc, control))
        self.page_words[self._building].append(desc.lower())

    def section(self, lay, title):
        l = QLabel(title); l.setProperty("role", "section")
        lay.addSpacing(6)
        lay.addWidget(l)
        self.search_index.append((self._building, title, "", l))

    def create_card(self, rows):
        for r in rows:
            self.all_rows.append(r)
            self.search_index.append((self._building, r.title, r.description, r))
            self.page_words[self._building] += [r.title.lower(), r.description.lower()]
        return GroupCard(rows)

    def sw(self, k, default=False):
        return MeguminSwitch(k, bool(self.settings.get(k, default)), self.save_setting)

    def sl(self, k, lo, hi, suf="%", **kw):
        return MeguminSlider(k, self.settings.get(k, PANEL_DEFAULTS.get(k, TP_DEFAULTS.get(k, lo))), lo, hi, suf, self.save_setting, **kw)

    def seg(self, k, opts, **kw):
        return SegmentedSelector(k, opts, self.settings.get(k, PANEL_DEFAULTS.get(k, TP_DEFAULTS.get(k))), self.save_setting, **kw)



__all__ = [n for n in dir() if not n.startswith('__')]  # реекспорт усього (і _приватних) наступним модулям
