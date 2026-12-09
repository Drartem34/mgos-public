"""mgOS Налаштування — AppearancePicker, HSV, AccentDialog.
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
from mgset.input_dev import *  # noqa: F401,F403


class AppearancePicker(QWidget):
    """Мініатюри «Світла / Темна» як у «Вигляд» macOS."""
    def __init__(self, is_dark, cb, parent=None):
        super().__init__(parent)
        self.dark, self.cb = is_dark, cb
        self.setFixedSize(2 * 96 + 22, 92)
        self.setCursor(QCursor(Qt.CursorShape.PointingHandCursor))

    def mousePressEvent(self, e):
        d = e.position().x() > self.width() / 2
        if d != self.dark:
            self.dark = d
            self.update()
            self.cb("dark_theme", d)

    def update_styles(self): self.update()

    def paintEvent(self, e):
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        f = QFont(FONT_UI); f.setPixelSize(11)
        for i, (name, dark) in enumerate((("Світла", False), ("Темна", True))):
            r = QRectF(3 + i * 108, 3, 90, 58)
            sel = dark == self.dark
            if sel:
                p.setPen(QPen(accent(), 3)); p.setBrush(Qt.BrushStyle.NoBrush)
                p.drawRoundedRect(r.adjusted(-2, -2, 2, 2), 10, 10)
            g = QLinearGradient(r.topLeft(), r.bottomRight())
            g.setColorAt(0, QColor("#7aa7ff") if not dark else QColor("#2b3a67"))
            g.setColorAt(1, QColor("#ffb8d9") if not dark else QColor("#5a2d5e"))
            p.setPen(Qt.PenStyle.NoPen); p.setBrush(QBrush(g))
            p.drawRoundedRect(r, 8, 8)
            win = QRectF(r.left() + 12, r.top() + 12, 62, 38)
            p.setBrush(QColor(250, 250, 252, 235) if not dark else QColor(36, 36, 40, 235))
            p.drawRoundedRect(win, 5, 5)
            p.setBrush(QColor(225, 225, 230) if not dark else QColor(60, 60, 66))
            p.drawRoundedRect(QRectF(win.left() + 4, win.top() + 9, 16, 25), 3, 3)
            p.setBrush(accent())
            p.drawRoundedRect(QRectF(win.left() + 24, win.top() + 10, 30, 5), 2, 2)
            for k, c in enumerate(("#ff5f57", "#febc2e", "#28c840")):
                p.setBrush(QColor(c)); p.drawEllipse(QPointF(win.left() + 5 + k * 5, win.top() + 4), 1.6, 1.6)
            p.setFont(f)
            p.setPen(QColor(T["text"]) if sel else QColor(T["text2"]))
            p.drawText(QRectF(r.left(), r.bottom() + 8, r.width(), 18), Qt.AlignmentFlag.AlignCenter, name)


class HsvPlane(QWidget):
    """Квадрат насиченість×яскравість + смуга відтінку для точного вибору кольору."""
    changed = pyqtSignal()

    def __init__(self):
        super().__init__()
        self.h, self.s, self.v = 0.6, 0.8, 1.0
        self.setFixedSize(240, 200)
        self.drag = None
        self.setCursor(QCursor(Qt.CursorShape.CrossCursor))

    def color(self): return QColor.fromHsvF(self.h, self.s, self.v)

    def set_color(self, c):
        h, s, v, _ = c.getHsvF()
        self.h = max(h, 0.0) if h >= 0 else self.h
        self.s, self.v = s, v
        self.update()

    def _plane(self): return QRectF(0, 0, 240, 170)
    def _bar(self): return QRectF(0, 180, 240, 16)

    def _apply(self, pos):
        if self.drag == "sv":
            r = self._plane()
            self.s = min(1, max(0, (pos.x() - r.left()) / r.width()))
            self.v = 1 - min(1, max(0, (pos.y() - r.top()) / r.height()))
        elif self.drag == "h":
            self.h = min(0.999, max(0, pos.x() / 240))
        self.update(); self.changed.emit()

    def mousePressEvent(self, e):
        self.drag = "sv" if self._plane().contains(e.position()) else ("h" if e.position().y() >= 174 else None)
        if self.drag: self._apply(e.position())

    def mouseMoveEvent(self, e):
        if self.drag: self._apply(e.position())

    def mouseReleaseEvent(self, e): self.drag = None

    def paintEvent(self, e):
        p = QPainter(self); p.setRenderHint(QPainter.RenderHint.Antialiasing)
        r = self._plane()
        path = QPainterPath(); path.addRoundedRect(r, 8, 8); p.setClipPath(path)
        p.fillRect(r, QColor.fromHsvF(self.h, 1, 1))
        g = QLinearGradient(r.left(), 0, r.right(), 0); g.setColorAt(0, QColor(255, 255, 255)); g.setColorAt(1, QColor(255, 255, 255, 0))
        p.fillRect(r, QBrush(g))
        g = QLinearGradient(0, r.top(), 0, r.bottom()); g.setColorAt(0, QColor(0, 0, 0, 0)); g.setColorAt(1, QColor(0, 0, 0))
        p.fillRect(r, QBrush(g)); p.setClipping(False)
        b = self._bar(); bp = QPainterPath(); bp.addRoundedRect(b, 8, 8); p.setClipPath(bp)
        g = QLinearGradient(b.left(), 0, b.right(), 0)
        for i in range(7): g.setColorAt(i / 6, QColor.fromHsvF(min(i / 6, 0.999), 1, 1))
        p.fillRect(b, QBrush(g)); p.setClipping(False)
        p.setBrush(Qt.BrushStyle.NoBrush)
        c = QPointF(r.left() + self.s * r.width(), r.top() + (1 - self.v) * r.height())
        p.setPen(QPen(QColor("white"), 2)); p.drawEllipse(c, 7, 7)
        p.setPen(QPen(QColor(0, 0, 0, 120), 1)); p.drawEllipse(c, 8.5, 8.5)
        hx = self.h * 240
        p.setPen(QPen(QColor("white"), 2)); p.setBrush(QColor.fromHsvF(self.h, 1, 1)); p.drawEllipse(QPointF(hx, b.center().y()), 8, 8)


class AccentColorDialog(QDialog):
    """Точний вибір акценту: HSV-квадрат, смуга відтінку, hex-поле, швидка сітка."""
    GRID = ["#0a84ff", "#5e5ce6", "#bf5af2", "#a550a7", "#f74f9e", "#ff375f", "#ff5257", "#f7821b",
            "#ffc600", "#a8d84a", "#62ba46", "#30d158", "#30b0c7", "#64d2ff", "#8c8c8c", "#ffffff"]

    def __init__(self, start, parent=None):
        super().__init__(parent)
        self.setWindowTitle("Свій акцентний колір")
        self.setModal(True)
        lay = QVBoxLayout(self); lay.setContentsMargins(20, 18, 20, 18); lay.setSpacing(12)
        self.plane = HsvPlane(); lay.addWidget(self.plane, 0, Qt.AlignmentFlag.AlignHCenter)
        row = QHBoxLayout(); row.setSpacing(10)
        self.swatch = QLabel(); self.swatch.setFixedSize(40, 30)
        self.hex = QLineEdit(); self.hex.setMaxLength(7); self.hex.setPlaceholderText("#rrggbb"); self.hex.setFixedWidth(110)
        row.addWidget(self.swatch); row.addWidget(self.hex); row.addStretch()
        lay.addLayout(row)
        grid = QGridLayout(); grid.setSpacing(6)
        for i, col in enumerate(self.GRID):
            b = QPushButton(); b.setFixedSize(24, 24); b.setCursor(QCursor(Qt.CursorShape.PointingHandCursor))
            b.setStyleSheet(f"QPushButton {{ background: {col}; border: 1px solid rgba(128,128,128,0.5); border-radius: 12px; }}")
            b.clicked.connect(lambda _=False, c=col: self.set_hex(c))
            grid.addWidget(b, i // 8, i % 8)
        lay.addLayout(grid)
        btns = QHBoxLayout(); btns.addStretch()
        btns.addWidget(LinkButton("Скасувати", self.reject))
        ok = QPushButton("Застосувати"); ok.setCursor(QCursor(Qt.CursorShape.PointingHandCursor))
        ok.setStyleSheet(f"QPushButton {{ background: {ACCENT[0]}; color: white; border: none; border-radius: 13px; padding: 5px 16px; font-weight: 600; }}")
        ok.clicked.connect(self.accept); btns.addWidget(ok)
        lay.addLayout(btns)
        self.plane.changed.connect(self._from_plane)
        self.hex.editingFinished.connect(lambda: self.set_hex(self.hex.text()))
        self.set_hex(start if re.fullmatch(r"#[0-9a-fA-F]{6}", start or "") else "#0a84ff")

    def _show(self):
        n = self.plane.color().name()
        self.swatch.setStyleSheet(f"background: {n}; border-radius: 8px; border: 1px solid rgba(128,128,128,0.5);")
        if not self.hex.hasFocus(): self.hex.setText(n)

    def _from_plane(self): self._show()

    def set_hex(self, text):
        t = text.strip()
        if re.fullmatch(r"[0-9a-fA-F]{6}", t): t = "#" + t
        if re.fullmatch(r"#[0-9a-fA-F]{6}", t):
            self.plane.set_color(QColor(t)); self.hex.setText(t.lower())
        self._show()

    def value(self): return self.plane.color().name()


class AccentPicker(QWidget):
    """Ряд кольорових кружечків акценту як у macOS. Перший — «з шпалер» (pywal)."""
    COLORS = ["#0a84ff", "#a550a7", "#f74f9e", "#ff5257", "#f7821b", "#ffc600", "#62ba46", "#8c8c8c"]

    def __init__(self, owner, parent=None):
        super().__init__(parent)
        self.owner = owner
        if not hasattr(owner, "accent_pickers"): owner.accent_pickers = []
        owner.accent_pickers.append(self)
        self.setFixedSize(26 * (len(self.COLORS) + 2) + 4, 30)
        self.setCursor(QCursor(Qt.CursorShape.PointingHandCursor))
        self.setToolTip("Перший — колір із шпалер (pywal), останній — свій колір")

    def update_styles(self): self.update()

    def mousePressEvent(self, e):
        i = int(e.position().x() // 26)
        if i == 0: self.owner.set_accent_from_wal("accent_mode", True)
        elif 1 <= i <= len(self.COLORS): self.owner.set_custom_accent(self.COLORS[i - 1])
        elif i == len(self.COLORS) + 1: self.owner.pick_accent_color()
        self.update(); self.owner.refresh_accent_views()

    def paintEvent(self, e):
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        mode = self.owner.settings.get("accent_mode", "wal")
        cur = self.owner.accent_color.lower()
        for i in range(len(self.COLORS) + 2):
            c = QPointF(13 + i * 26, 15)
            if i == 0:
                g = QLinearGradient(c - QPointF(8, 8), c + QPointF(8, 8))
                g.setColorAt(0, QColor("#ff5f9e")); g.setColorAt(0.5, QColor("#a56bff")); g.setColorAt(1, QColor("#3fb6ff"))
                p.setBrush(QBrush(g)); sel = mode != "custom"
            elif i <= len(self.COLORS):
                col = self.COLORS[i - 1]
                p.setBrush(QColor(col)); sel = mode == "custom" and cur == col.lower()
            else:
                p.setBrush(QColor(self.owner.accent_color) if mode == "custom" and cur not in [x.lower() for x in self.COLORS] else T["ctrl"])
                sel = mode == "custom" and cur not in [x.lower() for x in self.COLORS]
            p.setPen(QPen(QColor(0, 0, 0, 40), 0.8))
            p.drawEllipse(c, 9, 9)
            if i == len(self.COLORS) + 1 and not sel:
                p.setPen(QColor(T["text"])); f = QFont(FONT_UI); f.setPixelSize(13); f.setBold(True); p.setFont(f)
                p.drawText(QRectF(c.x() - 9, c.y() - 10, 18, 18), Qt.AlignmentFlag.AlignCenter, "+")
            if sel:
                p.setPen(Qt.PenStyle.NoPen); p.setBrush(QColor("white"))
                p.drawEllipse(c, 3, 3)




__all__ = [n for n in dir() if not n.startswith('__')]  # реекспорт усього (і _приватних) наступним модулям
