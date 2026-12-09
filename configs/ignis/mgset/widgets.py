"""mgOS Налаштування — віджети: Switch, Slider, Segmented, MacPopup, IconPreview.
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
from mgset.theme import *  # noqa: F401,F403


# ==========================================
# 1. КОНТРОЛИ У СТИЛІ macOS 26
# ==========================================

class MeguminSwitch(QAbstractButton):
    """Перемикач macOS: акцентна доріжка, білий кноб із тінню, що «тягнеться» при натисканні (Liquid Glass)."""
    def __init__(self, key, current_state, save_callback, get_accent_cb=None, parent=None):
        super().__init__(parent)
        self.key, self.save_callback = key, save_callback
        self.setCheckable(True)
        self.setChecked(bool(current_state))
        self.setFixedSize(42, 24)
        self.setCursor(QCursor(Qt.CursorShape.PointingHandCursor))
        self._pos = 1.0 if self.isChecked() else 0.0
        self._press = 0.0
        self._anim = QVariantAnimation(self, duration=220, easingCurve=QEasingCurve.Type.OutCubic)
        self._anim.valueChanged.connect(self._set_pos)
        self._panim = QVariantAnimation(self, duration=140, easingCurve=QEasingCurve.Type.OutCubic)
        self._panim.valueChanged.connect(self._set_press)
        self.toggled.connect(self._animate)
        self.clicked.connect(self.on_toggle)

    def _set_pos(self, v): self._pos = v; self.update()
    def _set_press(self, v): self._press = v; self.update()

    def _animate(self, on):
        self._anim.stop()
        self._anim.setStartValue(self._pos)
        self._anim.setEndValue(1.0 if on else 0.0)
        self._anim.start()

    def on_toggle(self):
        if self.save_callback:
            self.save_callback(self.key, self.isChecked())

    def update_styles(self): self.update()

    def mousePressEvent(self, e):
        self._panim.stop(); self._panim.setStartValue(self._press); self._panim.setEndValue(1.0); self._panim.start()
        super().mousePressEvent(e)

    def mouseReleaseEvent(self, e):
        self._panim.stop(); self._panim.setStartValue(self._press); self._panim.setEndValue(0.0); self._panim.start()
        super().mouseReleaseEvent(e)

    def paintEvent(self, e):
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        w, h = self.width(), self.height()
        off, on = T["track_off"], accent()
        c = QColor(int(off.red() + (on.red() - off.red()) * self._pos), int(off.green() + (on.green() - off.green()) * self._pos),
                   int(off.blue() + (on.blue() - off.blue()) * self._pos), int(off.alpha() + (255 - off.alpha()) * self._pos))
        p.setPen(Qt.PenStyle.NoPen)
        p.setBrush(c)
        p.drawRoundedRect(QRectF(0, 0, w, h), h / 2, h / 2)
        kh = h - 4
        kw = kh + 6 * self._press
        x = 2 + (w - 4 - kw) * self._pos
        for i, a in ((2.0, 35), (1.0, 45)):
            p.setBrush(tint(T["knob_shadow"], a))
            p.drawRoundedRect(QRectF(x, 2 + i * 0.6, kw, kh), kh / 2, kh / 2)
        p.setBrush(QColor("white"))
        p.drawRoundedRect(QRectF(x, 2, kw, kh), kh / 2, kh / 2)


class MacSlider(QSlider):
    """Повзунок macOS 26: тонка доріжка, акцентне заповнення, кноб-пігулка з тінню, опційні мітки."""
    def __init__(self, ticks=0, parent=None):
        super().__init__(Qt.Orientation.Horizontal, parent)
        self.ticks = ticks
        self.setFixedHeight(24 if not ticks else 30)
        self.setCursor(QCursor(Qt.CursorShape.PointingHandCursor))

    def _x_for(self, v):
        span = max(1, self.maximum() - self.minimum())
        return 12 + (self.width() - 24) * (v - self.minimum()) / span

    def mousePressEvent(self, e):
        self._drag(e.position().x()); super().mousePressEvent(e)

    def mouseMoveEvent(self, e):
        if e.buttons() & Qt.MouseButton.LeftButton: self._drag(e.position().x())

    def _drag(self, x):
        f = min(1, max(0, (x - 12) / max(1, self.width() - 24)))
        self.setValue(int(round(self.minimum() + f * (self.maximum() - self.minimum()))))

    def paintEvent(self, e):
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        cy = 12
        x0, x1 = 12, self.width() - 12
        xv = self._x_for(self.value())
        p.setPen(Qt.PenStyle.NoPen)
        p.setBrush(T["ctrl"])
        p.drawRoundedRect(QRectF(x0 - 2, cy - 2, x1 - x0 + 4, 4), 2, 2)
        p.setBrush(accent())
        p.drawRoundedRect(QRectF(x0 - 2, cy - 2, xv - x0 + 2, 4), 2, 2)
        if self.ticks:
            p.setBrush(QColor(T["text2"]))
            for i in range(self.ticks):
                tx = x0 + (x1 - x0) * i / (self.ticks - 1)
                p.drawRoundedRect(QRectF(tx - 1, cy + 9, 2, 5), 1, 1)
        kw, kh = 26, 16
        r = QRectF(xv - kw / 2, cy - kh / 2, kw, kh)
        p.setBrush(tint(T["knob_shadow"], 50))
        p.drawRoundedRect(r.translated(0, 1), kh / 2, kh / 2)
        p.setBrush(QColor("white"))
        p.setPen(QPen(QColor(0, 0, 0, 25), 0.6))
        p.drawRoundedRect(r, kh / 2, kh / 2)


class MeguminSlider(QWidget):
    """Повзунок зі значенням (або з підписами «Повільно … Швидко»). Зберігає з дебаунсом 250 мс."""
    def __init__(self, key, value, minimum, maximum, suffix, save_callback, get_accent_cb=None, parent=None,
                 labels=None, ticks=0, width=200, fmt=None):
        super().__init__(parent)
        self.key, self.suffix, self.fmt = key, suffix, fmt
        self.save_callback = save_callback
        lay = QVBoxLayout(self) if labels else QHBoxLayout(self)
        lay.setContentsMargins(0, 0, 0, 0)
        lay.setSpacing(0 if labels else 10)
        self.slider = MacSlider(ticks)
        self.slider.setRange(minimum, maximum)
        self.slider.setValue(int(value))
        self.slider.setFixedWidth(width)
        lay.addWidget(self.slider)
        self.label = None
        if labels:
            row = QHBoxLayout()
            row.setContentsMargins(4, 0, 4, 0)
            for i, t in enumerate(labels):
                l = QLabel(t); l.setProperty("role", "tick")
                row.addWidget(l)
                if i < len(labels) - 1: row.addStretch()
            lay.addLayout(row)
        else:
            self.label = QLabel(self._text(int(value)))
            self.label.setProperty("role", "value")
            self.label.setFixedWidth(52)
            self.label.setAlignment(Qt.AlignmentFlag.AlignRight | Qt.AlignmentFlag.AlignVCenter)
            lay.addWidget(self.label)
        self.timer = QTimer(self, singleShot=True, interval=250)
        self.timer.timeout.connect(lambda: self.save_callback(self.key, self.slider.value()))
        self.slider.valueChanged.connect(self.on_change)

    def _text(self, v):
        return self.fmt(v) if self.fmt else f"{v}{self.suffix}"

    def on_change(self, v):
        if self.label: self.label.setText(self._text(v))
        self.slider.update()
        self.timer.start()

    def update_styles(self): self.slider.update()


class SegmentedSelector(QWidget):
    """Сегментований контрол macOS: капсула з «скляним» виділенням, що плавно їде до вибраного сегмента."""
    def __init__(self, key, options, current, save_callback, get_accent_cb=None, parent=None, seg_width=None):
        super().__init__(parent)
        self.key, self.options, self.save_callback = key, options, save_callback
        ids = [o for o, _ in options]
        self.current = current if current in ids else ids[0]
        f = QFont(FONT_UI); f.setPixelSize(12); f.setWeight(QFont.Weight.Medium)
        fm = QFontMetrics(f)
        self.seg_w = seg_width or max(fm.horizontalAdvance(n) for _, n in options) + 26
        self.setFixedSize(self.seg_w * len(options) + 4, 28)
        self.setCursor(QCursor(Qt.CursorShape.PointingHandCursor))
        self._x = float(ids.index(self.current))
        self._anim = QVariantAnimation(self, duration=260, easingCurve=QEasingCurve.Type.OutBack)
        self._anim.valueChanged.connect(lambda v: (setattr(self, "_x", v), self.update()))

    @property
    def buttons(self):  # сумісність зі старим кодом
        return {o: None for o, _ in self.options}

    def select(self, opt, save=True):
        ids = [o for o, _ in self.options]
        if opt not in ids: return
        self.current = opt
        self._anim.stop(); self._anim.setStartValue(self._x); self._anim.setEndValue(float(ids.index(opt))); self._anim.start()
        if save and self.save_callback: self.save_callback(self.key, opt)

    def set_profile(self, opt): self.select(opt)

    def mousePressEvent(self, e):
        i = int((e.position().x() - 2) // self.seg_w)
        if 0 <= i < len(self.options): self.select(self.options[i][0])

    def update_styles(self): self.update()

    def paintEvent(self, e):
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        p.setPen(Qt.PenStyle.NoPen)
        p.setBrush(T["ctrl"])
        p.drawRoundedRect(QRectF(self.rect()), 14, 14)
        r = QRectF(2 + self._x * self.seg_w, 2, self.seg_w, 24)
        p.setBrush(tint(T["knob_shadow"], 40))
        p.drawRoundedRect(r.translated(0, 1), 12, 12)
        p.setBrush(T["seg_sel"])
        p.drawRoundedRect(r, 12, 12)
        f = QFont(FONT_UI); f.setPixelSize(12); f.setWeight(QFont.Weight.Medium)
        p.setFont(f)
        for i, (o, n) in enumerate(self.options):
            sel = o == self.current
            p.setPen(QColor(T["text"]) if sel else tint(T["text"], 200))
            p.drawText(QRectF(2 + i * self.seg_w, 2, self.seg_w, 24), Qt.AlignmentFlag.AlignCenter, n)


class PowerProfileSelector(SegmentedSelector):
    def __init__(self, current_profile, save_callback, get_accent_cb=None, parent=None):
        super().__init__("power_profile", [("power-saver", "Економ"), ("balanced", "Баланс"), ("performance", "Макс")],
                         current_profile, save_callback, parent=parent)


class DockWhitelistEditor(QWidget):
    def __init__(self, current_whitelist, save_callback, get_accent_cb=None, parent=None):
        super().__init__(parent)
        self.save_callback = save_callback
        layout = QHBoxLayout(self)
        layout.setContentsMargins(0, 0, 0, 0)
        self.input_field = QLineEdit(current_whitelist)
        self.input_field.setPlaceholderText("nautilus, kitty, steam...")
        self.input_field.setFixedWidth(230)
        self.input_field.editingFinished.connect(lambda: self.save_callback("dock_whitelist", self.input_field.text()))
        layout.addWidget(self.input_field)

    def update_styles(self): pass


class LinkButton(QAbstractButton):
    """Кнопка macOS (сіра капсула) для дій типу «Відкрити…»."""
    def __init__(self, text, cb, parent=None):
        super().__init__(parent)
        self.setText(text)
        f = QFont(FONT_UI); f.setPixelSize(12); f.setWeight(QFont.Weight.Medium)
        self._f = f
        self.setFixedSize(QFontMetrics(f).horizontalAdvance(text) + 26, 26)
        self.setCursor(QCursor(Qt.CursorShape.PointingHandCursor))
        # clicked(bool) не передаємо: інакше lambda e=ev отримала б False замість події → TypeError → краш
        self.clicked.connect(lambda *_: cb())

    def update_styles(self): self.update()

    def paintEvent(self, e):
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        p.setPen(Qt.PenStyle.NoPen)
        p.setBrush(tint(T["ctrl"], 150 if self.isDown() else 110 if self.underMouse() else 80) if True else T["ctrl"])
        p.drawRoundedRect(QRectF(self.rect()), 13, 13)
        p.setFont(self._f)
        p.setPen(QColor(T["text"]))
        p.drawText(QRectF(self.rect()), Qt.AlignmentFlag.AlignCenter, self.text())


class MacPopup(QAbstractButton):
    """Спливне меню macOS (pop-up button): поточне значення + «⌃⌄», список у QMenu."""
    def __init__(self, key, options, current, save_callback, width=210):
        super().__init__()
        self.key, self.save_callback = key, save_callback
        self.set_options(options, current)
        self.setFixedSize(width, 26)
        self.setCursor(QCursor(Qt.CursorShape.PointingHandCursor))
        self.clicked.connect(self.open_menu)

    def set_options(self, options, current=None):
        self.options = list(options)
        ids = [o for o, _ in self.options]
        self.current = current if current in ids else (current or (ids[0] if ids else ""))
        self.update()

    def label(self):
        for o, n in self.options:
            if o == self.current: return n
        return self.current or "—"

    def open_menu(self):
        m = QMenu(self)
        for o, n in self.options:
            act = m.addAction(("✓  " if o == self.current else "     ") + n)
            act.triggered.connect(lambda _=False, o=o: self.choose(o))
        m.exec(self.mapToGlobal(QPoint(0, self.height() + 2)))

    def choose(self, o):
        self.current = o
        self.update()
        if self.save_callback: self.save_callback(self.key, o)

    def update_styles(self): self.update()

    def paintEvent(self, e):
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        p.setPen(QPen(T["card_border"], 1))
        p.setBrush(tint(T["ctrl"], 120 if self.underMouse() else 80))
        p.drawRoundedRect(QRectF(self.rect()).adjusted(0.5, 0.5, -0.5, -0.5), 7, 7)
        f = QFont(FONT_UI); f.setPixelSize(12); p.setFont(f)
        p.setPen(QColor(T["text"]))
        el = QFontMetrics(f).elidedText(self.label(), Qt.TextElideMode.ElideRight, self.width() - 40)
        p.drawText(QRectF(10, 0, self.width() - 36, self.height()), Qt.AlignmentFlag.AlignVCenter, el)
        r = QRectF(self.width() - 22, 4, 18, 18)
        p.setPen(Qt.PenStyle.NoPen); p.setBrush(accent())
        p.drawRoundedRect(r, 5, 5)
        p.setPen(QPen(QColor("white"), 1.4))
        c = r.center()
        p.drawPolyline([QPointF(c.x() - 3, c.y() - 1.5), QPointF(c.x(), c.y() - 4.5), QPointF(c.x() + 3, c.y() - 1.5)])
        p.drawPolyline([QPointF(c.x() - 3, c.y() + 1.5), QPointF(c.x(), c.y() + 4.5), QPointF(c.x() + 3, c.y() + 1.5)])


class IconPreview(QWidget):
    """Ряд типових іконок вибраної теми (теки, термінал, браузер...)."""
    NAMES = ["folder", "user-home", "utilities-terminal", "firefox", "preferences-system", "text-x-generic",
             "image-x-generic", "audio-x-generic", "system-file-manager", "accessories-text-editor"]

    def __init__(self):
        super().__init__()
        self.theme = QIcon.themeName()
        self.setFixedHeight(64)

    def set_theme(self, t):
        self.theme = t
        self.update()

    def paintEvent(self, e):
        p = QPainter(self)
        old = QIcon.themeName()
        QIcon.setThemeName(self.theme)
        n = len(self.NAMES)
        step = max(44, (self.width() - 28) / n)
        for i, name in enumerate(self.NAMES):
            ic = QIcon.fromTheme(name)
            if ic.isNull(): continue
            x = int(14 + i * step + (step - 40) / 2)
            if x + 40 > self.width(): break
            p.drawPixmap(x, 12, ic.pixmap(40, 40))
        QIcon.setThemeName(old)




__all__ = [n for n in dir() if not n.startswith('__')]  # реекспорт усього (і _приватних) наступним модулям
