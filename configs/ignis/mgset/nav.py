"""mgOS Налаштування — Mg Share helpers, PAGES, пошук (SideGroup/Result*).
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
from mgset.wallpapers import *  # noqa: F401,F403


# ==========================================
# 3. ГОЛОВНЕ ВІКНО & ЛОГІКА СИСТЕМИ


# ==========================================
# 5. ГОЛОВНЕ ВІКНО (macOS 26 System Settings)
# ==========================================

MGSHARE = str(Path.home() / ".local/bin/mgos-share")


def mgshare_devices():
    """[(id, ім'я, тип, онлайн, шлях аватарки)] зі служби Mg Share."""
    try:
        out = subprocess.run([MGSHARE, "devices"], capture_output=True, text=True, timeout=3).stdout
    except Exception:
        return []
    avd = Path(os.environ.get("XDG_CONFIG_HOME", str(Path.home() / ".config"))) / "mgos" / "share" / "avatars"
    res = []
    for ln in out.splitlines():
        f = ln.split("\t")
        if len(f) >= 4 and f[0]:
            av = avd / f"{f[0]}.png"
            res.append((f[0], f[1], f[2], f[3] == "1", str(av) if av.exists() else ""))
    return res


def mgshare_downloads():
    try:
        d = subprocess.run(["xdg-user-dir", "DOWNLOAD"], capture_output=True, text=True, timeout=2).stdout.strip()
    except Exception:
        d = ""
    return d if d and d != str(Path.home()) else str(Path.home() / "Downloads")


def round_pixmap(path, size):
    src = QPixmap(path)
    if src.isNull():
        return None
    src = src.scaled(size * 2, size * 2, Qt.AspectRatioMode.KeepAspectRatioByExpanding, Qt.TransformationMode.SmoothTransformation)
    pm = QPixmap(size * 2, size * 2); pm.fill(Qt.GlobalColor.transparent)
    p = QPainter(pm); p.setRenderHint(QPainter.RenderHint.Antialiasing)
    path_ = QPainterPath(); path_.addEllipse(QRectF(0, 0, size * 2, size * 2)); p.setClipPath(path_)
    p.drawPixmap(0, 0, src); p.end()
    pm.setDevicePixelRatio(2)
    return pm


class MgSharePairDialog(QDialog):
    """QR для з'єднання нового телефона: `mgos-share pair` → URL|QR| … PAIRED|id|name / EXPIRED."""
    def __init__(self, parent=None):
        super().__init__(parent)
        self.setWindowTitle("Додати пристрій — Mg Share")
        self.paired = False
        lay = QVBoxLayout(self); lay.setContentsMargins(24, 20, 24, 18); lay.setSpacing(12)
        t = QLabel("Відкрийте Mg Share на телефоні → «Додати пристрій» і наведіть камеру на код.\n"
                   "Немає застосунку? Відскануйте код звичайною камерою — там буде посилання на .apk.")
        t.setWordWrap(True); t.setProperty("role", "desc")
        lay.addWidget(t)
        self.qr = QLabel("Готую код…"); self.qr.setAlignment(Qt.AlignmentFlag.AlignCenter); self.qr.setMinimumSize(260, 260)
        lay.addWidget(self.qr)
        self.status = QLabel(""); self.status.setAlignment(Qt.AlignmentFlag.AlignCenter); self.status.setWordWrap(True)
        lay.addWidget(self.status)
        row = QHBoxLayout(); row.addStretch(); row.addWidget(LinkButton("Скасувати", self.reject)); lay.addLayout(row)
        self.proc = QProcess(self)
        self.proc.readyReadStandardOutput.connect(self._read)
        self.proc.finished.connect(lambda *_: None if self.paired else self.status.setText(self.status.text() or "Службу не вдалося запустити"))
        self.proc.start(MGSHARE, ["pair"])

    def _read(self):
        for ln in bytes(self.proc.readAllStandardOutput()).decode(errors="ignore").splitlines():
            k, _, v = ln.partition("|")
            if k == "QR":
                pm = QPixmap(v)
                if not pm.isNull():
                    self.qr.setPixmap(pm.scaled(260, 260, Qt.AspectRatioMode.KeepAspectRatio, Qt.TransformationMode.FastTransformation))
                self.status.setText("Чекаю на телефон… (код дійсний 5 хв)")
            elif k == "PAIRED":
                self.paired = True
                self.status.setText(f"З'єднано: {v.partition('|')[2]}")
                QTimer.singleShot(900, self.accept)
            elif k == "EXPIRED":
                self.status.setText("Код застарів — відкрийте «Додати» ще раз")
            elif k == "ERROR":
                self.status.setText({"nonet": "Немає мережі — під'єднайтесь до Wi-Fi"}.get(v, f"Помилка: {v}"))

    def done(self, r):
        if self.proc.state() != QProcess.ProcessState.NotRunning:
            self.proc.terminate(); self.proc.waitForFinished(800)
        super().done(r)


# (індекс сторінки, назва для --page, заголовок, гліф, колір іконки, група сайдбару)
PAGES = [
    ("wifi", "Wi-Fi", G["wifi"], "#0a84ff", 0),
    ("bluetooth", "Bluetooth", G["bt"], "#0a84ff", 0),
    ("mgshare", "Mg Share", "\U000F011C", "#30d158", 0),
    ("appearance", "Вигляд", G["palette"], "#5e5ce6", 1),
    ("wallpapers", "Шпалери", G["image"], "#32ade6", 1),
    ("pixelwp", "Піксельні шпалери", "\U000F0D74", "#bf5af2", 1),
    ("asciiwp", "Символи", "\U000F0A6B", "#30d158", 1),
    ("login", "Екран входу", "\U000F033E", "#5856d6", 1),
    ("look", "Іконки і курсор", "\U000F01BF", "#bf5af2", 1),
    ("dock", "Док", G["dock"], "#1c1c1e", 1),
    ("panels", "Панелі та віджети", G["panels"], "#ff9f0a", 1),
    ("dashboard", "Дашборд", "\U000F056E", "#34c759", 1),
    ("osd", "OSD і сповіщення", "\U000F0E1E", "#30b0c7", 1),
    ("display", "Екран", G["monitor"], "#0a84ff", 2),
    ("sound", "Звук", G["sound"], "#ff375f", 2),
    ("sounds", "Системні звуки", G["bell"], "#ff2d55", 2),
    ("trackpad", "Трекпад", G["touch"], "#8e8e93", 3),
    ("mouse", "Миша", "\U000F037D", "#8e8e93", 3),
    ("magicmouse", "Magic Mouse", "\U000F037D", "#c7c7cc", 3),
    ("keyboard", "Клавіатура", G["keyboard"], "#8e8e93", 3),
    ("magickb", "Magic Keyboard", G["keyboard"], "#c7c7cc", 3),
    ("games", "Ігри", "\U000F0297", "#ff453a", 4),
    ("kiosk", "Kiosk", "\U000F0379", "#ff9f0a", 5),
    ("power", "Продуктивність", "\U000F04C5", "#ff9f0a", 5),   # id «power» лишився — на нього посилаються --page і док
    ("monitor", "Моніторинг", "\U000F012A", "#30d158", 5),
    ("storage", "Сховище", "\U000F02CA", "#64d2ff", 5),   # #167: аналіз диска (mgset/pages_storage.py)
    ("restore", "Точки відновлення", "\U000F0B83", "#30d158", 5),   # #170: mgset/pages_restore.py + ~/.local/bin/mgos-restore
    ("system", "Система", G["cog"], "#8e8e93", 5),
    ("developer", "Розробник", "\U000F0169", "#636366", 5),
    ("help", "Довідка", "\U000F02D7", "#0a84ff", 5),
    ("about", "Про систему", G["info"], "#8e8e93", 5),
    ("profile", "Профіль", G["account"], "#ff9f0a", 5),   # вхід — картка акаунта вгорі сайдбару (окремого пункту немає)
]
PAGE_GROUPS = ["Мережа", "Оформлення", "Екран і звук", "Пристрої введення", "Ігри", "Система"]


class SideGroup(QWidget):
    """Блок сайдбару: маленький заголовок і заокруглена «скляна» підкладка під пунктами групи."""
    def __init__(self, title):
        super().__init__()
        v = QVBoxLayout(self); v.setContentsMargins(0, 0, 0, 0); v.setSpacing(3)
        self.header = QLabel(title.upper()); self.header.setProperty("role", "sidehdr")
        self.header.setStyleSheet(f"color: {T['text2']}; font-size: 10px; font-weight: 600; letter-spacing: 0.6px; padding-left: 12px;")
        v.addWidget(self.header)
        self.box = QWidget(); self.box.paintEvent = self._paint_box
        self.il = QVBoxLayout(self.box); self.il.setContentsMargins(3, 3, 3, 3); self.il.setSpacing(1)
        v.addWidget(self.box)
        self.items = []

    def add(self, it):
        self.items.append(it); self.il.addWidget(it)

    def _paint_box(self, e):
        p = QPainter(self.box); p.setRenderHint(QPainter.RenderHint.Antialiasing)
        bg = QColor(T["text"]); bg.setAlpha(9)
        p.setPen(QPen(T["side_border"], 1)); p.setBrush(bg)
        p.drawRoundedRect(QRectF(self.box.rect()).adjusted(0.5, 0.5, -0.5, -0.5), 10, 10)


class ResultHeader(QWidget):
    """Заголовок групи видачі пошуку: іконка розділу + назва."""
    def __init__(self, glyph, color, title):
        super().__init__()
        self.glyph, self.color, self.title = glyph, color, title
        self.setFixedHeight(30)

    def paintEvent(self, e):
        p = QPainter(self); p.setRenderHint(QPainter.RenderHint.Antialiasing)
        draw_squircle_icon(p, QRectF(10, 6, 18, 18), self.glyph, self.color, 11)
        f = QFont(FONT_UI); f.setPixelSize(11); f.setBold(True); p.setFont(f)
        p.setPen(QColor(T["text2"]))
        p.drawText(QRectF(36, 0, self.width() - 40, self.height()), Qt.AlignmentFlag.AlignVCenter | Qt.AlignmentFlag.AlignLeft,
                   self.title.upper())


class ResultRow(QWidget):
    """Рядок видачі: назва (збіг — жирним, акцентом) і сірий однорядковий опис."""
    clicked = pyqtSignal()

    def __init__(self, title, desc, query):
        super().__init__()
        self.title, self.desc, self.query = title, desc, query
        self.active = False
        self._hover = False
        self.setFixedHeight(44)
        self.setCursor(QCursor(Qt.CursorShape.PointingHandCursor))

    def set_active(self, v):
        self.active = v; self.update()

    def enterEvent(self, e): self._hover = True; self.update()
    def leaveEvent(self, e): self._hover = False; self.update()

    def mousePressEvent(self, e):
        if e.button() == Qt.MouseButton.LeftButton: self.clicked.emit()

    def paintEvent(self, e):
        p = QPainter(self); p.setRenderHint(QPainter.RenderHint.Antialiasing)
        r = QRectF(self.rect()).adjusted(6, 1, -6, -1)
        if self.active:
            p.setPen(Qt.PenStyle.NoPen); p.setBrush(accent()); p.drawRoundedRect(r, 9, 9)
        elif self._hover:
            p.setPen(Qt.PenStyle.NoPen); p.setBrush(T["hover"]); p.drawRoundedRect(r, 9, 9)
        white = QColor("white")
        main = white if self.active else QColor(T["text"])
        sub = QColor(255, 255, 255, 200) if self.active else QColor(T["text2"])
        hit = white if self.active else accent()
        x0, w = r.left() + 12, r.width() - 20
        f = QFont(FONT_UI); f.setPixelSize(13)
        fb = QFont(FONT_UI); fb.setPixelSize(13); fb.setBold(True)
        # розбиваємо назву на частини: до збігу / збіг / після
        i = self.title.lower().find(self.query) if self.query else -1
        parts = [(self.title, False)] if i < 0 else [(self.title[:i], False), (self.title[i:i + len(self.query)], True), (self.title[i + len(self.query):], False)]
        x = x0
        y = QRectF(0, r.top() + 4, 0, 18)
        for txt, bold in parts:
            if not txt: continue
            fnt = fb if bold else f
            fm = QFontMetricsF(fnt)
            avail = x0 + w - x
            if avail <= 4: break
            shown = fm.elidedText(txt, Qt.TextElideMode.ElideRight, avail)
            p.setFont(fnt); p.setPen(hit if bold else main)
            p.drawText(QRectF(x, y.top(), avail, 18), Qt.AlignmentFlag.AlignVCenter | Qt.AlignmentFlag.AlignLeft, shown)
            x += fm.horizontalAdvance(shown)
        if self.desc:
            f2 = QFont(FONT_UI); f2.setPixelSize(11); p.setFont(f2); p.setPen(sub)
            d = QFontMetricsF(f2).elidedText(self.desc, Qt.TextElideMode.ElideRight, w)
            p.drawText(QRectF(x0, r.top() + 22, w, 16), Qt.AlignmentFlag.AlignVCenter | Qt.AlignmentFlag.AlignLeft, d)




__all__ = [n for n in dir() if not n.startswith('__')]  # реекспорт усього (і _приватних) наступним модулям
