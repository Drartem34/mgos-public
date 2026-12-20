"""mgOS Налаштування — сторінки: оформлення, шпалери, піксельні/ASCII, екран, звук, вигляд.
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
from mgset.pages_net import *  # noqa: F401,F403
from mgset.liquid_shader import MATERIALS as LIQUID_MATERIALS, schlick_r0


class LiquidMaterialIcon(QWidget):
    """Власна геометрична міні-іконка оптичного матеріалу для секції «Рідке скло»."""
    def __init__(self, mat_id):
        super().__init__()
        self.mat_id = mat_id
        self.setFixedSize(28, 28)

    def paintEvent(self, e):
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        r = QRectF(2, 2, 24, 24)
        palettes = {
            "glass":   (QColor(180, 225, 255, 190), QColor(120, 175, 235, 120), QColor(255, 255, 255, 210)),
            "diamond": (QColor(225, 195, 255, 220), QColor(135, 225, 255, 150), QColor(255, 255, 255, 235)),
            "water":   (QColor(110, 225, 255, 200), QColor(50, 130, 240, 150),  QColor(225, 250, 255, 215)),
            "frost":   (QColor(230, 242, 255, 215), QColor(175, 205, 235, 150), QColor(255, 255, 255, 230)),
            "crystal": (QColor(255, 215, 240, 220), QColor(160, 215, 255, 160), QColor(255, 255, 255, 240)),
        }
        c1, c2, edge = palettes.get(self.mat_id, palettes["glass"])
        grad = QLinearGradient(r.topLeft(), r.bottomRight())
        grad.setColorAt(0.0, c1)
        grad.setColorAt(1.0, c2)
        p.setPen(QPen(edge, 1.2))
        p.setBrush(grad)
        if self.mat_id == "glass":
            p.drawRoundedRect(r.adjusted(1.5, 2.5, -1.5, -2.5), 6, 6)
            p.setPen(QPen(QColor(255, 255, 255, 180), 1.4, Qt.PenStyle.SolidLine, Qt.PenCapStyle.RoundCap))
            p.drawLine(QPointF(7, 9), QPointF(14, 6.5))
        elif self.mat_id == "diamond":
            pts = QPolygonF([QPointF(14, 3), QPointF(24, 10), QPointF(14, 25), QPointF(4, 10)])
            p.drawPolygon(pts)
            p.setPen(QPen(QColor(255, 255, 255, 160), 1.0))
            p.drawLine(QPointF(4, 10), QPointF(24, 10))
            p.drawLine(QPointF(14, 3), QPointF(14, 25))
        elif self.mat_id == "crystal":   # огранений шестикутник
            pts = QPolygonF([QPointF(14, 2.5), QPointF(23.5, 8), QPointF(23.5, 19), QPointF(14, 25.5), QPointF(4.5, 19), QPointF(4.5, 8)])
            p.drawPolygon(pts)
            p.setPen(QPen(QColor(255, 255, 255, 170), 1.0))
            for a, b2 in ((QPointF(14, 2.5), QPointF(14, 14)), (QPointF(4.5, 8), QPointF(14, 14)), (QPointF(23.5, 8), QPointF(14, 14)),
                          (QPointF(14, 14), QPointF(14, 25.5))):
                p.drawLine(a, b2)
        elif self.mat_id == "water":
            path = QPainterPath()
            path.moveTo(14, 3)
            path.cubicTo(21, 11, 23, 15, 23, 18.5)
            path.arcTo(QRectF(5, 11, 18, 14), 0, -180)
            path.cubicTo(5, 15, 7, 11, 14, 3)
            p.drawPath(path)
            p.setPen(QPen(QColor(255, 255, 255, 190), 1.3, Qt.PenStyle.SolidLine, Qt.PenCapStyle.RoundCap))
            p.drawArc(QRectF(8.5, 14.5, 6, 6), 130 * 16, 75 * 16)
        else:  # frost: 6-променевий кристал
            p.drawRoundedRect(r.adjusted(1.5, 1.5, -1.5, -1.5), 7, 7)
            p.setPen(QPen(QColor(255, 255, 255, 225), 1.4, Qt.PenStyle.SolidLine, Qt.PenCapStyle.RoundCap))
            cx, cy = 14.0, 14.0
            for k in range(3):
                ang = math.radians(k * 60 + 30)
                dx, dy = math.cos(ang) * 7.2, math.sin(ang) * 7.2
                p.drawLine(QPointF(cx - dx, cy - dy), QPointF(cx + dx, cy + dy))
        p.end()


class LiquidMaterialChip(QWidget):
    """Картка матеріалу з іконкою, назвою, n та числом Аббе."""
    def __init__(self, mat_id, mat, selected, on_select):
        super().__init__()
        self.mat_id, self.selected, self.on_select = mat_id, selected, on_select
        self._hover = False
        self.setCursor(QCursor(Qt.CursorShape.PointingHandCursor))
        lay = QHBoxLayout(self)
        lay.setContentsMargins(10, 8, 10, 8)
        lay.setSpacing(10)
        lay.addWidget(LiquidMaterialIcon(mat_id), 0, Qt.AlignmentFlag.AlignVCenter)
        tl = QVBoxLayout()
        tl.setSpacing(1)
        name_lbl = QLabel(mat["name"])
        name_lbl.setProperty("role", "row")
        f = name_lbl.font(); f.setWeight(QFont.Weight.DemiBold); name_lbl.setFont(f)
        spec_lbl = QLabel(f"n = {mat['ior']} · Аббе {mat['abbe']:g} · R₀ = {schlick_r0(mat['ior']) * 100:.1f}%")
        spec_lbl.setProperty("role", "desc")
        spec_lbl.setWordWrap(True)
        tl.addWidget(name_lbl)
        tl.addWidget(spec_lbl)
        lay.addLayout(tl, 1)

    def set_selected(self, sel):
        if self.selected != sel:
            self.selected = sel
            self.update()

    def enterEvent(self, e):
        self._hover = True; self.update()

    def leaveEvent(self, e):
        self._hover = False; self.update()

    def mousePressEvent(self, e):
        if e.button() == Qt.MouseButton.LeftButton:
            e.accept(); return
        super().mousePressEvent(e)

    def mouseReleaseEvent(self, e):
        if e.button() == Qt.MouseButton.LeftButton and self.rect().contains(e.position().toPoint()):
            self.on_select(self.mat_id)
        super().mouseReleaseEvent(e)

    def paintEvent(self, e):
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        rect = QRectF(self.rect()).adjusted(0.5, 0.5, -0.5, -0.5)
        if self.selected:
            p.setBrush(tint(accent(), 36))
            p.setPen(QPen(tint(accent(), 170), 1.2))
        else:
            p.setBrush(T["hover"] if self._hover else tint(T["ctrl"], 42))
            p.setPen(QPen(T["card_border"], 1))
        p.drawRoundedRect(rect, 9, 9)
        p.end()


class LiquidGlassModeRow(QWidget):
    """Рядок вибору режиму «Рідке скло»: заголовок + перемикач згори, картки матеріалів окремим блоком нижче."""
    def __init__(self, current, save_cb):
        super().__init__()
        self.title = "Режим"
        self.description = "Рідке скло заломлення матеріал скло алмаз вода іній"
        self._chips = {}
        self._save_cb = save_cb
        root = QVBoxLayout(self)
        root.setContentsMargins(14, 10, 14, 12)
        root.setSpacing(10)

        top = QHBoxLayout()
        top.setSpacing(12)
        tl = QVBoxLayout()
        tl.setSpacing(2)
        t_lbl = QLabel("Режим")
        t_lbl.setProperty("role", "row")
        d_lbl = QLabel("Справжнє заломлення на гранях віджетів (Снелліус, Френель, дисперсія RGB, повне внутрішнє відбиття). Вікна стають напівпрозорими.")
        d_lbl.setProperty("role", "desc")
        d_lbl.setWordWrap(True)
        tl.addWidget(t_lbl)
        tl.addWidget(d_lbl)
        top.addLayout(tl, 1)

        def on_mode(k, v):
            self._sync_chips(v)
            self._save_cb(k, v)

        self.selector = SegmentedSelector("liquid_glass", LIQUID_MODES, current, on_mode)
        top.addWidget(self.selector, 0, Qt.AlignmentFlag.AlignVCenter | Qt.AlignmentFlag.AlignRight)
        root.addLayout(top)

        grid = QGridLayout()
        grid.setContentsMargins(0, 0, 0, 0)
        grid.setSpacing(8)
        for idx, (mid, mat) in enumerate(LIQUID_MATERIALS.items()):
            chip = LiquidMaterialChip(mid, mat, mid == current, lambda m: self.selector.select(m))
            self._chips[mid] = chip
            grid.addWidget(chip, idx // 2, idx % 2)
        root.addLayout(grid)

    def _sync_chips(self, mode):
        for mid, chip in self._chips.items():
            chip.set_selected(mid == mode)

    def update_theme(self, is_dark):
        self.selector.update_styles()
        for chip in self._chips.values():
            chip.update()


class PagesLookMixin:
    """Методи MeguminSettings: сторінки: оформлення, шпалери, піксельні/ASCII, екран, звук, вигляд."""

    # --- Вигляд ---
    def create_appearance_page(self):
        page, lay = self.page_base("appearance")
        self.hero(lay, "appearance", "Тема системи, колір акценту, ефекти вікон.")
        self.appearance_picker = AppearancePicker(self.settings.get("dark_theme", True), self.save_setting)
        lay.addWidget(self.create_card([
            SettingRow("", "", "Вигляд", "Світле чи темне оформлення всієї системи", self.appearance_picker),
            SettingRow("", "", "Колір акценту", "Перший кружечок — колір із шпалер (pywal)", AccentPicker(self)),
        ]))
        self.section(lay, "Ефекти")
        lay.addWidget(self.create_card([
            SettingRow("", "", "Розмиття і тіні вікон", "Скляні ефекти Hyprland", self.sw("hyprland_blur", True)),
            SettingRow("", "", "Живі анімації", "Пружинні наведення, поява панелей SYSui", self.sw("animations", True)),
            SettingRow("", "", "Анімація запуску", "Іконка в доку пружинить, скляне вікно зі спінером до появи програми",
                       self.sw("launch_anim", True)),
            SettingRow("", "", "Стиль піксельних шапок", "Анімація у вікні «Про систему» і в блоці годинника",
                       MacPopup("pixel_style", PIXEL_STYLES, self.settings.get("pixel_style", "waves"), self.save_setting, width=200)),
        ]))
        self.section(lay, "Рідке скло · BETA")
        lay.addWidget(self.create_card([
            LiquidGlassModeRow(self.settings.get("liquid_glass", "off"), self.save_setting),
            SettingRow("", "", "Інтенсивність", "0% — як звичайне розмиття mgOS, 100% — повний ефект режиму",
                       MeguminSlider("liquid_intensity", self.settings.get("liquid_intensity", 60), 0, 100, "%", self.save_setting, width=200)),
            SettingRow("", "", "Матеріал на все вікно", "Ті ж властивості матеріалу (заломлення, дисперсія, Френель, зернистість, блюр) по всій площі вікна, а не лише по краю",
                       self.sw("liquid_whole", False)),
        ]))
        self.section(lay, "Розмиття — детально")
        self.blur_widgets = {}
        rows = []
        for k, opt, lo, hi, mul, title, desc in BLUR_SPEC:
            fmt = (lambda v: str(v)) if mul == 1 else (lambda v, m=mul: f"{v * m:.2f}".rstrip("0").rstrip(".") if m < 0.01 else f"{v}%")
            w = MeguminSlider(k, self.settings.get(k, BLUR_DEFAULTS[k]), lo, hi, "", self.save_setting, width=200, fmt=fmt)
            self.blur_widgets[k] = w
            rows.append(SettingRow("", "", title, desc, w))
        for k, opt, title, desc, d in BLUR_BOOL:
            w = self.sw(k, d)
            self.blur_widgets[k] = w
            rows.append(SettingRow("", "", title, desc, w))
        rows.append(SettingRow("", "", "Скинути розмиття", "Повернути налаштування mgOS за замовчуванням",
                               LinkButton("За замовчуванням", self.reset_blur)))
        lay.addWidget(self.create_card(rows))
        self.section(lay, "Обліковий запис")
        lay.addWidget(self.create_card([
            SettingRow("", "", "Аватарка екрана входу", "Фото в SDDM і в цьому вікні", on_click=self.set_sddm_avatar),
        ]))
        return page

    # --- Шпалери ---
    def create_wallpapers_page(self):
        page, lay = self.page_base("wallpapers")
        self.hero(lay, "wallpapers", "Картинки, відео та динамічні шпалери, що змінюються протягом дня.")
        lay.addWidget(self.create_card([
            SettingRow("", "", "Пауза відео-шпалер", "Коли відкрите вікно на весь екран", self.sw("video_optimization")),
            SettingRow("", "", "Пауза під вікнами", "Поки вікна закривають ≥85% екрана — відео й піксельні шпалери стоять, блюр «запікається»",
                       MeguminSwitch("wp_pause_covered", bool(self.settings.get("wp_pause_covered", True)), self.save_setting)),
            SettingRow("", "", "Шейдери Anime4K", "Деблюр і апскейл «мильних» відео-шпалер", self.sw("wp_anime4k")),
            SettingRow("", "", "Швидкий вибір", "Super + W — панель шпалер поверх усіх вікон",
                       on_click=lambda: self.launch_app(f"echo show | socat - UNIX-CONNECT:{Path.home()}/.config/SYSui/wallpapers.sock")),
        ]))
        lay.addWidget(self.create_card([
            SettingRow("", "", "Піксельні живі шпалери", "Аврора, захід сонця, хвилі… у кольорі акценту — окрема вкладка",
                       on_click=lambda: self.go([p[0] for p in PAGES].index("pixelwp"))),
        ]))
        fl = QHBoxLayout()
        self.wp_seg = SegmentedSelector("wp_filter", [("all", "Всі"), ("images", "Картинки"), ("videos", "Відео"), ("dynamic", "Динамічні")],
                                        "all", lambda k, v: self.load_wallpapers(v))
        fl.addWidget(self.wp_seg); fl.addStretch()
        fl.addWidget(LinkButton("Оновити", lambda: self.load_wallpapers(self.current_wp_filter)))
        lay.addSpacing(6)
        lay.addLayout(fl)
        self.current_wallpaper = self.read_current_wallpaper()
        self.wp_list = QListView(); self.wp_list.setObjectName("wp")
        self.wp_list.setViewMode(QListView.ViewMode.IconMode)
        self.wp_list.setResizeMode(QListView.ResizeMode.Adjust)
        self.wp_list.setUniformItemSizes(True)
        self.wp_list.setMovement(QListView.Movement.Static)
        self.wp_list.setSelectionMode(QListView.SelectionMode.NoSelection)
        self.wp_list.setMouseTracking(True)
        self.wp_list.setFrameShape(QFrame.Shape.NoFrame)
        self.wp_list.setHorizontalScrollBarPolicy(Qt.ScrollBarPolicy.ScrollBarAlwaysOff)
        self.wp_list.setVerticalScrollMode(QListView.ScrollMode.ScrollPerPixel)
        self.wp_list.verticalScrollBar().setSingleStep(24)
        self.wp_list.setStyleSheet("QListView#wp { background: transparent; border: none; }")
        self.wp_list.viewport().setAutoFillBackground(False)
        self.wp_list.setCursor(QCursor(Qt.CursorShape.PointingHandCursor))
        self.wp_list.setItemDelegate(WallpaperDelegate(self))
        self.wp_list.setMinimumHeight(520)
        self.wp_model = WallGridModel([])
        self.wp_list.setModel(self.wp_model)
        self.wp_list.clicked.connect(self.on_wallpaper_selected)
        lay.addWidget(self.wp_list)
        self.current_wp_filter = "all"
        self.load_wallpapers("all")
        return page

    # --- Піксельні шпалери ---
    PIXEL_BIN = Path.home() / ".config/SYSui/bin/pixel_wallpaper"

    def create_pixelwp_page(self):
        page, lay = self.page_base("pixelwp")
        self.hero(lay, "pixelwp", "Живі піксельні шпалери. Можуть задавати акцент і світлу/темну тему системи. "
                                  "Поки вікно на весь екран, анімація на паузі.")
        g = lambda k, d: self.settings.get(k, d)
        lay.addWidget(self.create_card([
            SettingRow("", "", "Колір шпалер", "Це акцент системи — той самий, що в «Вигляд»; шпалери його лише беруть",
                       AccentPicker(self)),
            SettingRow("", "", "Колір з обкладинки альбому", "Поки грає музика, шпалери плавно беруть колір обкладинки; на паузі — назад до акценту",
                       MeguminSwitch("wp_pixel_album_color", bool(g("wp_pixel_album_color", False)), self.save_setting)),
            SettingRow("", "", "Тема шпалер", "Авто — як оформлення системи",
                       SegmentedSelector("wp_pixel_theme", [("auto", "Авто"), ("light", "Світла"), ("dark", "Темна")],
                                         g("wp_pixel_theme", "auto"), lambda k, v: self.pixel_option(k, v))),
            SettingRow("", "", "Кадрів за секунду", "Плавніше — більше навантаження: 12 к/с ≈ 8–15% одного ядра, 30 к/с ≈ 20–40%",
                       MeguminSlider("wp_pixel_fps", g("wp_pixel_fps", 12), 2, 30, " к/с", self.save_setting)),
            SettingRow("", "", "Пауза під вікнами", "Поки вікна закривають ≥85% екрана, анімація стоїть (діє і на відео-шпалери)",
                       MeguminSwitch("wp_pause_covered", bool(g("wp_pause_covered", True)), self.save_setting)),
            SettingRow("", "", "Від батареї", "Повільно — половина вибраних кадрів/с. На весь екран анімація завжди на паузі",
                       SegmentedSelector("wp_pixel_battery", [("slow", "Повільно"), ("full", "Як від мережі"), ("freeze", "Пауза")],
                                         g("wp_pixel_battery", "slow"), self.save_setting)),
            SettingRow("", "", "Змінювати тему системи", "Світла/темна тема шпалер вмикає таку ж тему системи",
                       MeguminSwitch("wp_pixel_sync_theme", bool(g("wp_pixel_sync_theme", True)), self.save_setting)),
        ]))
        self.section(lay, "Стилі")
        grid_w = QWidget(); grid = QGridLayout(grid_w); grid.setContentsMargins(0, 0, 0, 0); grid.setSpacing(12)
        self.pixel_cards = {}
        cur = self.read_current_wallpaper()
        cur = cur[6:] if cur.startswith("pixel:") else ""
        for i, (sid, name) in enumerate(PIXEL_STYLES_WP):
            card = PixelPreviewCard(sid, name, self.apply_pixel_wallpaper)
            card.active = sid == cur
            self.pixel_cards[sid] = card
            grid.addWidget(card, i // 3, i % 3)
        lay.addWidget(grid_w)
        self.page_words[self._building] += [n.lower() for _, n in PIXEL_STYLES_WP]
        self.pixel_sig = PixelPreviewSignals()
        self.pixel_sig.ready.connect(lambda sid, path: sid in self.pixel_cards and self.pixel_cards[sid].set_image(path))
        self.render_pixel_previews()
        return page

    # --- Символьні (ASCII) шпалери ---
    ASCII_DIR = Path.home() / ".local/share/mgos/ascii_walls"
    ASCII_GEN = Path.home() / ".local/share/mgos/recovery/scripts/ascii_wall.py"
    ASCII_WALLS = [("yae-miko", "Yae Miko · сакура", "yae-miko-sakura-cherry-blossoms-genshin-impact-moewalls-com.mp4")]

    def ascii_theme(self):
        return "dark" if self.settings.get("dark_theme", True) else "light"

    def create_asciiwp_page(self):
        page, lay = self.page_base("asciiwp")
        self.hero(lay, "asciiwp", "Анімовані символи з відеошпалер: колір кадру, моно-шрифт. Відео готове заздалегідь "
                                  "і грає тим самим mpvpaper, що й відео-шпалери (без окремих процесів). Тема — за темою системи.")
        self.section(lay, "Шпалери")
        grid_w = QWidget(); grid = QGridLayout(grid_w); grid.setContentsMargins(0, 0, 0, 0); grid.setSpacing(12)
        th = self.ascii_theme()
        cur = self.read_current_wallpaper()
        self.ascii_cards = {}
        for i, (sid, name, src) in enumerate(self.ASCII_WALLS):
            card = PixelPreviewCard(sid, name, self.apply_ascii_wallpaper)
            card.active = cur == str(self.ASCII_DIR / f"{sid}_{th}.mp4")
            png = self.ASCII_DIR / f"{sid}_{th}.png"
            if png.exists(): card.set_image(str(png))
            self.ascii_cards[sid] = card
            grid.addWidget(card, 0, i)
        lay.addWidget(grid_w)
        self.page_words[self._building] += ["символи", "ascii", "асці"]
        lay.addWidget(self.create_card([
            SettingRow("", "", "Перегенерувати", "Заново зібрати відео з відеошпалерів (хвилини роботи CPU, лише коли натиснете)",
                       on_click=self.ascii_regen),
        ]))
        self.section(lay, "Шпалери kiosk")
        lay.addWidget(self.create_card(self.kiosk_wall_rows()))
        return page

    def apply_ascii_wallpaper(self, sid):
        mp4 = self.ASCII_DIR / f"{sid}_{self.ascii_theme()}.mp4"
        if not mp4.exists():
            self.ascii_regen(); return
        for k, c in self.ascii_cards.items():
            c.active = k == sid; c.update()
        self.current_wallpaper = str(mp4)
        threading.Thread(target=self.apply_actual_wallpaper, args=(str(mp4),), daemon=True).start()

    def ascii_regen(self):
        def work():
            for sid, _n, src in self.ASCII_WALLS:
                subprocess.run(["nice", "-n", "19", "python3", str(self.ASCII_GEN),
                                str(Path.home() / "Pictures/wallpapers" / src), "--name", sid],
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        threading.Thread(target=work, daemon=True).start()

    def pixel_theme_now(self):
        th = self.settings.get("wp_pixel_theme", "auto")
        if th in ("light", "dark"): return th
        return "dark" if self.settings.get("dark_theme", True) else "light"

    def render_pixel_previews(self):
        """Прев'ю малює сам pixel_wallpaper --poster (той самий код, що й шпалери) — у фоні, з кешем."""
        col = self.accent_color
        th = self.pixel_theme_now()
        cache = Path.home() / ".cache/megumin-os/pixel_previews"; cache.mkdir(parents=True, exist_ok=True)
        sig = self.pixel_sig
        def work():
            for sid, _ in PIXEL_STYLES_WP:   # WP — щоб прев'ю мали й стилі лише для шпалер (чорна діра, місто)
                out = cache / f"{sid}_{col.lstrip('#')}_{th}.png"
                if not out.exists():
                    subprocess.run([str(self.PIXEL_BIN), "--poster", str(out), "400x224", "--style", sid,
                                    "--color", col, "--theme", th], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                if out.exists(): sig.ready.emit(sid, str(out))
        threading.Thread(target=work, daemon=True).start()

    def pixel_active(self):
        return self.read_current_wallpaper().startswith("pixel:")

    def pixel_option(self, key, value):
        self.save_setting(key, value)
        self.render_pixel_previews()
        if self.pixel_active(): self.pixel_sync_system()   # шпалери вже стоять — оновлюються наживо

    def apply_pixel_wallpaper(self, sid):
        subprocess.Popen([str(self.PIXEL_BIN), "--set", sid], start_new_session=True,
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        for k, c in getattr(self, "pixel_cards", {}).items():
            c.active = k == sid; c.update()
        self.current_wallpaper = "pixel:" + sid
        QTimer.singleShot(300, self.pixel_sync_system)

    def pixel_sync_system(self):
        """Шпалери НЕ змінюють акцент (він єдиний: accent_mode/accent_color); лише тема → потім постер, pywal і SDDM."""
        th = self.settings.get("wp_pixel_theme", "auto")
        if self.settings.get("wp_pixel_sync_theme", True) and th in ("light", "dark"):
            if bool(self.settings.get("dark_theme", True)) != (th == "dark"):
                self.save_setting("dark_theme", th == "dark")
                if hasattr(self, "appearance_picker"):
                    self.appearance_picker.dark = th == "dark"; self.appearance_picker.update()
        home = Path.home()
        def work():
            poster = subprocess.run([str(home / ".local/bin/mgos-wp-poster")], capture_output=True, text=True).stdout.strip()
            if poster:   # палітра pywal (термінал, рамки вікон…) — з кадру піксельних шпалер
                subprocess.run(["wal", "-q", "-t", "-i", poster], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                subprocess.run(["killall", "-SIGUSR2", "waybar"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            subprocess.run(["sudo", "-n", sync_sddm_path()], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        threading.Thread(target=work, daemon=True).start()

    def read_current_wallpaper(self):
        try:
            return Path(os.path.expanduser("~/.cache/ignis/last_wallpaper.txt")).read_text().strip()
        except Exception:
            return ""

    def load_wallpapers(self, category):
        self.current_wp_filter = category
        wp_dir = os.path.expanduser("~/Pictures/wallpapers")
        if not os.path.exists(wp_dir): return
        valid_img, valid_vid = ('png', 'jpg', 'jpeg', 'webp'), ('mp4', 'webm', 'gif')
        filtered = []
        self.current_wallpaper = self.read_current_wallpaper()
        for f in sorted(os.listdir(wp_dir), key=str.lower):
            path = os.path.join(wp_dir, f)
            is_dir = os.path.isdir(path)
            ext = path.lower().split('.')[-1] if not is_dir else ""
            if not is_dir and ext not in valid_img + valid_vid: continue
            if category == "all": filtered.append(path)
            elif category == "dynamic" and is_dir: filtered.append(path)
            elif category == "videos" and ext in valid_vid: filtered.append(path)
            elif category == "images" and ext in valid_img: filtered.append(path)
        self.wp_model.update_items(filtered)

    # --- Екран ---
    def create_display_page(self):
        page, lay = self.page_base("display")
        self.hero(lay, "display", "Яскравість, нічне світло та розташування моніторів.")
        rows = []
        try:
            cur = int(subprocess.run(["brightnessctl", "-m"], capture_output=True, text=True, timeout=1).stdout.split(",")[3].rstrip("%"))
            rows.append(SettingRow("", "", "Яскравість", "Також Fn+F2 / Fn+F3",
                                   MeguminSlider("screen_brightness", cur, 1, 100, "%", self.save_setting, width=220)))
        except Exception:
            pass
        rows += [
            SettingRow("", "", "Нічне світло", "Теплий фільтр (hyprsunset, 4000K)", self.sw("night_light")),
        ]
        kc = self.kbd_light_control()
        if kc: rows.append(SettingRow("", "", "Підсвітка клавіатури", "Fn + F9 · 3 рівні + вимкнено", kc))
        lay.addWidget(self.create_card(rows))
        self.section(lay, "Масштаб інтерфейсу")
        srows = []
        for m in hypr_monitors():
            w, h, cur = m.get("width", 0), m.get("height", 0), float(m.get("scale", 1))
            opts = []
            for x in SCALE_CANDIDATES:
                if scale_ok(w, h, x) and round(h / x) >= 600:
                    opts.append((fmt_scale(x), f"{round(x * 100)}%  ·  як {round(w / x)}×{round(h / x)}"))
            curs = fmt_scale(min((float(o[0]) for o in opts), key=lambda v: abs(v - cur))) if opts else "1"
            name = m.get("name", "")
            desc = f"{m.get('description', '').split(' 0x')[0] or name} · {w}×{h}. Більше — крупніші вікна, текст і панелі"
            srows.append(SettingRow("", "", "Вбудований екран" if name.startswith(("eDP", "LVDS", "DSI")) else name, desc,
                                    MacPopup(f"ui_scale:{name}", opts, curs, self.save_setting, width=240)))
        srows.append(SettingRow("", "", "Автоматично", "Підібрати масштаб за щільністю пікселів (як після встановлення)",
                                LinkButton("За замовчуванням", self.reset_scale)))
        srows.append(SettingRow("", "", "Монітори", "Роздільність і розташування (wdisplays)", on_click=lambda: self.launch_app("wdisplays")))
        lay.addWidget(self.create_card(srows))
        return page

    def apply_scale(self, name, value):
        """Пише ~/.config/mgos/display.conf (його читає mgos-display при кожному вході й підключенні) і застосовує зараз."""
        lines = []
        try: lines = DISPLAY_OVERRIDES.read_text().splitlines()
        except Exception: pass
        lines = [l for l in lines if not (l.split() and l.split()[0] == name)]
        if value is not None: lines.append(f"{name}  {value}")
        DISPLAY_OVERRIDES.parent.mkdir(parents=True, exist_ok=True)
        DISPLAY_OVERRIDES.write_text("\n".join(lines) + ("\n" if lines else ""))
        subprocess.Popen(["/usr/local/bin/mgos-display", "apply", "--profile", "mgos"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    def reset_scale(self):
        for m in hypr_monitors():
            self.apply_scale(m.get("name", ""), None)
            self.settings.pop(f"ui_scale:{m.get('name', '')}", None)
        QTimer.singleShot(900, lambda: self.rebuild_page("display"))

    def rebuild_page(self, pid):
        ids = [p[0] for p in PAGES]
        i = ids.index(pid)
        old = self.pages.widget(i)
        self._building = i
        new = getattr(self, f"create_{'audio' if pid == 'sound' else pid}_page")()
        self.pages.insertWidget(i, new)
        self.pages.removeWidget(old); old.deleteLater()
        self.pages.setCurrentIndex(i)

    def reset_blur(self):
        for k, d in BLUR_DEFAULTS.items():
            self.settings[k] = d
            w = self.blur_widgets.get(k)
            if isinstance(w, MeguminSlider):
                w.slider.blockSignals(True); w.slider.setValue(int(d)); w.slider.blockSignals(False)
                if w.label: w.label.setText(w._text(int(d)))
                w.slider.update()
            elif w is not None and hasattr(w, "setChecked"):
                w.blockSignals(True); w.setChecked(bool(d)); w._animate(bool(d)) if hasattr(w, "_animate") else None; w.blockSignals(False)
            self.save_setting(k, d)

    # --- Звук ---
    def create_audio_page(self):
        page, lay = self.page_base("sound")
        self.hero(lay, "sound", "Гучність виходу, пристрої та мікшер застосунків.")
        rows = []
        try:
            out = subprocess.run(["wpctl", "get-volume", "@DEFAULT_AUDIO_SINK@"], capture_output=True, text=True, timeout=1).stdout
            vol = int(round(float(out.split()[1].replace(",", ".")) * 100))
            rows.append(SettingRow("", "", "Гучність виходу", "", MeguminSlider("volume", min(vol, 150), 0, 150, "%", self.save_setting, width=220)))
        except Exception:
            pass
        rows += [
            SettingRow("", "", "Мікшер", "Гучність застосунків і вибір пристроїв (pavucontrol)", on_click=lambda: self.launch_app("pavucontrol")),
            SettingRow("", "", "Звук у Control Center", "", on_click=lambda: self.launch_app(f"echo 'page|sound' | socat - UNIX-CLIENT:{Path.home()}/.config/SYSui/cc.sock")),
        ]
        lay.addWidget(self.create_card(rows))
        return page

    # --- Іконки, курсор, шрифти ---
    def apply_look(self, key, value):
        DN = subprocess.DEVNULL
        self.settings[key] = value
        if key == "icon_theme":
            subprocess.Popen(["gsettings", "set", "org.gnome.desktop.interface", "icon-theme", value], stdout=DN, stderr=DN)
            set_gtk_ini("gtk-icon-theme-name", value)
            QIcon.setThemeName(value)
            self.icon_preview.set_theme(value)
        elif key in ("cursor_theme", "cursor_size"):
            ct = self.settings.get("cursor_theme") or gsettings_get("cursor-theme") or "Adwaita"
            cs = int(self.settings.get("cursor_size") or 24)
            subprocess.Popen(["gsettings", "set", "org.gnome.desktop.interface", "cursor-theme", ct], stdout=DN, stderr=DN)
            subprocess.Popen(["gsettings", "set", "org.gnome.desktop.interface", "cursor-size", str(cs)], stdout=DN, stderr=DN)
            subprocess.Popen(["hyprctl", "setcursor", ct, str(cs)], stdout=DN, stderr=DN)
            set_gtk_ini("gtk-cursor-theme-name", ct); set_gtk_ini("gtk-cursor-theme-size", cs)
            d = Path.home() / ".local" / "share" / "icons" / "default"
            try:
                d.mkdir(parents=True, exist_ok=True)
                (d / "index.theme").write_text(f"[Icon Theme]\nName=Default\nInherits={ct}\n")
            except Exception: pass
            self.save_setting("cursor_theme", ct)
            self.save_setting("cursor_size", cs)
            self.tp.apply()   # env XCURSOR_* у згенерованому конфігу Hyprland
            return
        elif key in ("ui_font", "ui_font_size"):
            fam = self.settings.get("ui_font") or "Inter"
            size = int(self.settings.get("ui_font_size") or 11)
            subprocess.Popen(["gsettings", "set", "org.gnome.desktop.interface", "font-name", f"{fam} {size}"], stdout=DN, stderr=DN)
            set_gtk_ini("gtk-font-name", f"{fam} {size}")
        self.save_setting(key, value)

    def refresh_theme_lists(self):
        self.icon_popup.set_options(list_themes("icons"), gsettings_get("icon-theme"))
        self.cursor_popup.set_options(list_themes("cursors"), gsettings_get("cursor-theme"))

    def create_look_page(self):
        page, lay = self.page_base("look")
        self.hero(lay, "look", "Тема іконок, курсор миші, шрифт інтерфейсу. Нові набори можна завантажити нижче.")
        cur_icons = gsettings_get("icon-theme")
        self.icon_popup = MacPopup("icon_theme", list_themes("icons"), cur_icons, self.apply_look, width=240)
        self.icon_preview = IconPreview(); self.icon_preview.set_theme(cur_icons or QIcon.themeName())
        lay.addWidget(self.create_card([
            SettingRow("", "", "Тема іконок", "Застосунки підхоплять після перезапуску", self.icon_popup),
        ]))
        lay.addWidget(GroupCard([self.icon_preview]))
        self.section(lay, "Курсор миші")
        try: cs = int(gsettings_get("cursor-size") or 24)
        except ValueError: cs = 24
        self.cursor_popup = MacPopup("cursor_theme", list_themes("cursors"), gsettings_get("cursor-theme"), self.apply_look, width=240)
        lay.addWidget(self.create_card([
            SettingRow("", "", "Стиль курсора", "", self.cursor_popup),
            SettingRow("", "", "Розмір курсора", "", MeguminSlider("cursor_size", cs, 16, 64, " px", self.apply_look, width=200)),
        ]))
        self.section(lay, "Шрифти")
        fn = gsettings_get("font-name") or "Inter 11"
        parts = fn.rsplit(" ", 1)
        fam, size = (parts[0], int(parts[1])) if len(parts) == 2 and parts[1].isdigit() else (fn, 11)
        fams = sorted(set(f for f in QFontDatabase.families() if not f.startswith(".")
                          and any(k in f for k in ("SF Pro", "Inter", "Noto Sans", "Cantarell", "Roboto", "Ubuntu", "JetBrains", "Fira", "Open Sans", "DejaVu Sans"))))
        if fam not in fams: fams.insert(0, fam)
        lay.addWidget(self.create_card([
            SettingRow("", "", "Шрифт інтерфейсу", "GTK-застосунки та діалоги", MacPopup("ui_font", [(f, f) for f in fams], fam, self.apply_look, width=240)),
            SettingRow("", "", "Розмір тексту", "", MeguminSlider("ui_font_size", size, 8, 16, " pt", self.apply_look, width=200)),
            SettingRow("", "", "Шрифт панелей", "Топбар, док, Control Center, OSD. Значки — окремим легким шрифтом",
                       MacPopup("panel_font", [(f, f) for f in fams if "Nerd Font Mono" not in f],
                                self.settings.get("panel_font", "SF Pro Display"), self.save_setting, width=240)),
        ]))
        self.section(lay, "Завантажити іконки")
        run = lambda cmd: (lambda: self.launch_app("kitty -e bash -c " + json.dumps(cmd)))
        lay.addWidget(self.create_card([SettingRow("", "", n, d, LinkButton("Встановити", run(c))) for n, d, c in ICON_PACKS]))
        self.section(lay, "Завантажити курсори")
        lay.addWidget(self.create_card([SettingRow("", "", n, d, LinkButton("Встановити", run(c))) for n, d, c in CURSOR_PACKS] + [
            SettingRow("", "", "Оновити списки", "Після встановлення нових тем", on_click=self.refresh_theme_lists)]))
        return page



__all__ = [n for n in dir() if not n.startswith('__')]  # реекспорт усього (і _приватних) наступним модулям
