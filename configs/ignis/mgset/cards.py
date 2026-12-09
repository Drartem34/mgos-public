"""mgOS Налаштування — SettingRow, картки, сайдбар, Profile/Account, FadeStacked.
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
from mgset.previews import *  # noqa: F401,F403


class SettingRow(QWidget):
    def __init__(self, icon_name, fallback_emoji, title, description="", control=None, is_last=False, on_click=None,
                 preview=None, preview_mode=None):
        super().__init__()
        self.icon_name, self.on_click_callback, self.control = icon_name, on_click, control
        self.title, self.description = title, description
        self.preview, self.preview_mode = preview, preview_mode
        self._hover = False
        self.setMinimumHeight(52 if description else 44)
        if on_click or isinstance(control, MeguminSwitch):
            self.setCursor(QCursor(Qt.CursorShape.PointingHandCursor))
        lay = QHBoxLayout(self)
        lay.setContentsMargins(14, 7, 14, 7)
        lay.setSpacing(12)
        tl = QVBoxLayout()
        tl.setSpacing(1)
        tl.setAlignment(Qt.AlignmentFlag.AlignVCenter)
        self.title_lbl = QLabel(title)
        self.title_lbl.setProperty("role", "row")
        tl.addWidget(self.title_lbl)
        if description:
            self.desc_lbl = QLabel(description)
            self.desc_lbl.setProperty("role", "desc")
            self.desc_lbl.setWordWrap(True)
            tl.addWidget(self.desc_lbl)
        lay.addLayout(tl, 1)
        if control is not None:
            lay.addWidget(control, 0, Qt.AlignmentFlag.AlignVCenter | Qt.AlignmentFlag.AlignRight)
        elif on_click:
            ch = QLabel(G["chev"]); ch.setProperty("role", "chev")
            lay.addWidget(ch)

    def flash(self):
        self._flash = True
        self.update()
        QTimer.singleShot(1800, self._unflash)

    def _unflash(self):
        self._flash = False
        self.update()

    def update_theme(self, is_dark):
        if self.control is not None and hasattr(self.control, "update_styles"):
            self.control.update_styles()
        self.update()

    def enterEvent(self, e):
        self._hover = True
        if self.preview and self.preview_mode: self.preview.set_mode(self.preview_mode)
        self.update()

    def leaveEvent(self, e):
        self._hover = False
        self.update()

    def paintEvent(self, e):
        if getattr(self, "_flash", False):
            p = QPainter(self)
            p.setRenderHint(QPainter.RenderHint.Antialiasing)
            p.setPen(Qt.PenStyle.NoPen)
            c = QColor(ACCENT[0]); c.setAlpha(60)
            p.setBrush(c)
            p.drawRoundedRect(QRectF(self.rect()).adjusted(4, 2, -4, -2), 8, 8)
            p.end()
        if self._hover and self.on_click_callback:
            p = QPainter(self)
            p.setRenderHint(QPainter.RenderHint.Antialiasing)
            p.setPen(Qt.PenStyle.NoPen)
            p.setBrush(T["hover"])
            p.drawRoundedRect(QRectF(self.rect()).adjusted(4, 2, -4, -2), 8, 8)

    def mousePressEvent(self, event):
        # Клікабельний рядок мусить «забрати» натискання: інакше воно доходить до вікна,
        # яке починає startSystemMove — композитор захоплює курсор, і release (а з ним
        # і дія рядка) вже не приходить. Через це не працювали всі рядки-посилання.
        if self.on_click_callback or isinstance(self.control, MeguminSwitch):
            event.accept()
            return
        super().mousePressEvent(event)

    def mouseReleaseEvent(self, event):
        if event.button() == Qt.MouseButton.LeftButton and self.rect().contains(event.position().toPoint()):
            if self.on_click_callback:
                self.on_click_callback()
            elif isinstance(self.control, MeguminSwitch):
                self.control.click()
        super().mouseReleaseEvent(event)


class PixelColorPicker(QWidget):
    """Колір піксельних шпалер: перший кружечок — акцент системи, далі — свої кольори."""
    COLORS = ["#0a84ff", "#5e5ce6", "#a550a7", "#f74f9e", "#ff5257", "#f7821b", "#ffc600", "#62ba46", "#30b0c7"]

    def __init__(self, current, on_pick):
        super().__init__()
        self.current, self.on_pick = (current or "").lower(), on_pick
        self.setFixedSize(26 * (len(self.COLORS) + 1) + 4, 30)
        self.setCursor(QCursor(Qt.CursorShape.PointingHandCursor))
        self.setToolTip("Перший — як акцент системи")

    def update_styles(self): self.update()

    def mousePressEvent(self, e):
        i = int(e.position().x() // 26)
        if 0 <= i <= len(self.COLORS):
            self.current = "" if i == 0 else self.COLORS[i - 1].lower()
            self.update(); self.on_pick(self.current)

    def paintEvent(self, e):
        p = QPainter(self); p.setRenderHint(QPainter.RenderHint.Antialiasing)
        for i in range(len(self.COLORS) + 1):
            c = QPointF(13 + i * 26, 15)
            if i == 0:
                g = QLinearGradient(c - QPointF(8, 8), c + QPointF(8, 8))
                g.setColorAt(0, QColor("#ff5f9e")); g.setColorAt(0.5, QColor("#a56bff")); g.setColorAt(1, QColor("#3fb6ff"))
                p.setBrush(QBrush(g)); sel = self.current == ""
            else:
                p.setBrush(QColor(self.COLORS[i - 1])); sel = self.current == self.COLORS[i - 1].lower()
            p.setPen(QPen(QColor(0, 0, 0, 40), 0.8)); p.drawEllipse(c, 9, 9)
            if sel:
                p.setBrush(Qt.BrushStyle.NoBrush); p.setPen(QPen(QColor(T["text"]), 2)); p.drawEllipse(c, 12, 12)


class PixelPreviewCard(QAbstractButton):
    """Мініатюра піксельних шпалер (кадр, намальований самим pixel_wallpaper) + назва."""
    def __init__(self, sid, name, on_click):
        super().__init__()
        self.sid, self.name, self.pix, self.active = sid, name, None, False
        self.setFixedSize(200, 140)
        self.setCursor(QCursor(Qt.CursorShape.PointingHandCursor))
        self.clicked.connect(lambda: on_click(sid))

    def set_image(self, path):
        pm = QPixmap(path)
        self.pix = pm if not pm.isNull() else None
        self.update()

    def paintEvent(self, e):
        p = QPainter(self); p.setRenderHint(QPainter.RenderHint.Antialiasing)
        r = QRectF(2, 2, self.width() - 4, 112)
        path = QPainterPath(); path.addRoundedRect(r, 12, 12)
        p.setClipPath(path)
        if self.pix: p.drawPixmap(r.toRect(), self.pix)
        else: p.fillRect(r, QColor(T["ctrl"]))
        p.setClipping(False)
        p.setPen(QPen(QColor(ACCENT[0]), 3) if self.active else QPen(QColor(0, 0, 0, 50), 1))
        p.setBrush(Qt.BrushStyle.NoBrush); p.drawRoundedRect(r, 12, 12)
        p.setPen(QColor(T["text"])); f = QFont(FONT_UI); f.setPixelSize(12); f.setBold(self.active); p.setFont(f)
        p.drawText(QRectF(0, 118, self.width(), 20), Qt.AlignmentFlag.AlignCenter, ("✓ " if self.active else "") + self.name)


class PixelPreviewSignals(QObject):
    ready = pyqtSignal(str, str)   # sid, path


class GroupCard(QWidget):
    """Згрупована «inset»-картка macOS: заокруглений фон, тонкі роздільники між рядками."""
    def __init__(self, rows):
        super().__init__()
        self.rows = rows
        lay = QVBoxLayout(self)
        lay.setContentsMargins(0, 2, 0, 2)
        lay.setSpacing(0)
        for r in rows:
            lay.addWidget(r)

    def paintEvent(self, e):
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        p.setPen(QPen(T["card_border"], 1))
        p.setBrush(T["card"])
        p.drawRoundedRect(QRectF(self.rect()).adjusted(0.5, 0.5, -0.5, -0.5), 12, 12)
        p.setPen(QPen(T["sep"], 1))
        vis = [r for r in self.rows if r.isVisible()]
        for r in vis[:-1]:
            y = r.geometry().bottom() + 0.5
            p.drawLine(QPointF(14, y), QPointF(self.width() - 14, y))


class HeroCard(QWidget):
    """Шапка панелі: велика кольорова іконка, назва, опис (як у Wi-Fi / Bluetooth у macOS)."""
    def __init__(self, glyph, color, title, desc, control=None):
        super().__init__()
        self.glyph, self.color = glyph, color
        lay = QHBoxLayout(self)
        lay.setContentsMargins(84, 14, 16, 14)
        tl = QVBoxLayout(); tl.setSpacing(3)
        t = QLabel(title); t.setProperty("role", "hero")
        d = QLabel(desc); d.setProperty("role", "herodesc"); d.setWordWrap(True)
        tl.addWidget(t); tl.addWidget(d)
        lay.addLayout(tl, 1)
        if control is not None:
            lay.addWidget(control, 0, Qt.AlignmentFlag.AlignVCenter)
        self.setMinimumHeight(86)

    def paintEvent(self, e):
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        p.setPen(QPen(T["card_border"], 1))
        p.setBrush(T["card"])
        p.drawRoundedRect(QRectF(self.rect()).adjusted(0.5, 0.5, -0.5, -0.5), 12, 12)
        s = 54
        draw_squircle_icon(p, QRectF(16, (self.height() - s) / 2, s, s), self.glyph, self.color)


class SidebarItem(QWidget):
    clicked = pyqtSignal(int)

    def __init__(self, index, glyph, color, text):
        super().__init__()
        self.index, self.glyph, self.color, self.text = index, glyph, color, text
        self.selected = False
        self._hover = False
        self.setFixedHeight(32)
        self.setCursor(QCursor(Qt.CursorShape.PointingHandCursor))

    def enterEvent(self, e): self._hover = True; self.update()
    def leaveEvent(self, e): self._hover = False; self.update()

    def mousePressEvent(self, e):
        if e.button() == Qt.MouseButton.LeftButton: self.clicked.emit(self.index)

    def paintEvent(self, e):
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        r = QRectF(self.rect()).adjusted(8, 1, -8, -1)
        if self.selected:
            p.setPen(Qt.PenStyle.NoPen); p.setBrush(accent())
            p.drawRoundedRect(r, 9, 9)
        elif self._hover:
            p.setPen(Qt.PenStyle.NoPen); p.setBrush(T["hover"])
            p.drawRoundedRect(r, 9, 9)
        draw_squircle_icon(p, QRectF(r.left() + 7, r.top() + 4, 22, 22), self.glyph, self.color, 13)
        f = QFont(FONT_UI); f.setPixelSize(13)
        p.setFont(f)
        p.setPen(QColor("white") if self.selected else QColor(T["text"]))
        p.drawText(QRectF(r.left() + 38, r.top(), r.width() - 40, r.height()),
                   Qt.AlignmentFlag.AlignVCenter | Qt.AlignmentFlag.AlignLeft, self.text)


class TrafficLights(QWidget):
    """Кнопки вікна macOS: закрити / згорнути / на весь екран; символи з'являються при наведенні."""
    def __init__(self, win):
        super().__init__()
        self.win = win
        self.setFixedSize(16, 16)
        self._hover = False
        self.setCursor(QCursor(Qt.CursorShape.PointingHandCursor))

    def enterEvent(self, e): self._hover = True; self.update()
    def leaveEvent(self, e): self._hover = False; self.update()

    def mousePressEvent(self, e):
        self.win.close()

    def paintEvent(self, e):
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        for i, (c, sym) in enumerate((("#ff5f57", "×"),)):
            ctr = QPointF(7 + i * 20, 8)
            p.setPen(QPen(QColor(0, 0, 0, 40), 0.6))
            p.setBrush(QColor(c))
            p.drawEllipse(ctr, 6.5, 6.5)
            if self._hover:
                f = QFont(FONT_UI); f.setPixelSize(11); f.setBold(True); p.setFont(f)
                p.setPen(QColor(0, 0, 0, 150))
                p.drawText(QRectF(ctr.x() - 7, ctr.y() - 8, 14, 15), Qt.AlignmentFlag.AlignCenter, sym)


class NavButton(QAbstractButton):
    def __init__(self, glyph, cb):
        super().__init__()
        self.glyph = glyph
        self.setFixedSize(30, 28)
        self.setCursor(QCursor(Qt.CursorShape.PointingHandCursor))
        self.clicked.connect(cb)

    def paintEvent(self, e):
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        if self.underMouse() and self.isEnabled():
            p.setPen(Qt.PenStyle.NoPen); p.setBrush(T["hover"]); p.drawRoundedRect(QRectF(self.rect()), 8, 8)
        f = QFont(ICON_FONT); f.setPixelSize(18); p.setFont(f)
        p.setPen(QColor(T["text"]) if self.isEnabled() else tint(T["text2"], 110))
        p.drawText(QRectF(self.rect()), Qt.AlignmentFlag.AlignCenter, self.glyph)


class AccountCard(QWidget):
    def __init__(self, on_click):
        super().__init__()
        self.on_click = on_click
        self.setFixedHeight(54)
        self.setCursor(QCursor(Qt.CursorShape.PointingHandCursor))
        try:
            pw = pwd.getpwuid(os.getuid())
            self.name = (pw.pw_gecos.split(",")[0] or pw.pw_name).strip() or pw.pw_name
        except Exception:
            self.name = os.environ.get("USER", "user")
        self.reload()

    selected = False

    def reload(self):
        self.pix = QPixmap(str(Path.home() / ".face.icon"))
        pn = profile_info().get("name")
        if pn: self.name = pn
        self.update()

    def mousePressEvent(self, e):
        e.accept()   # не віддаємо клік вікну (інакше startSystemMove з'їдає дію)
        self.on_click()

    def paintEvent(self, e):
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        p.setRenderHint(QPainter.RenderHint.SmoothPixmapTransform)
        if self.selected:
            p.setPen(Qt.PenStyle.NoPen); p.setBrush(T["hover"])
            p.drawRoundedRect(QRectF(self.rect()).adjusted(6, 2, -6, -2), 10, 10)
        r = QRectF(14, 9, 36, 36)
        path = QPainterPath(); path.addEllipse(r)
        if not self.pix.isNull():
            p.save(); p.setClipPath(path)
            p.drawPixmap(r.toRect(), self.pix.scaled(72, 72, Qt.AspectRatioMode.KeepAspectRatioByExpanding,
                                                     Qt.TransformationMode.SmoothTransformation))
            p.restore()
        else:
            g = QLinearGradient(r.topLeft(), r.bottomLeft())
            g.setColorAt(0, QColor("#a1a1a6")); g.setColorAt(1, QColor("#6e6e73"))
            p.setPen(Qt.PenStyle.NoPen); p.setBrush(QBrush(g)); p.drawEllipse(r)
            f = QFont(FONT_UI); f.setPixelSize(16); f.setBold(True); p.setFont(f); p.setPen(QColor("white"))
            p.drawText(r, Qt.AlignmentFlag.AlignCenter, self.name[:1].upper())
        f = QFont(FONT_UI); f.setPixelSize(13); f.setWeight(QFont.Weight.DemiBold); p.setFont(f)
        p.setPen(QColor(T["text"]))
        p.drawText(QRectF(60, 9, self.width() - 64, 19), Qt.AlignmentFlag.AlignVCenter, self.name)
        f.setPixelSize(11); f.setWeight(QFont.Weight.Normal); p.setFont(f)
        p.setPen(QColor(T["text2"]))
        p.drawText(QRectF(60, 27, self.width() - 64, 17), Qt.AlignmentFlag.AlignVCenter, "Обліковий запис mgOS")


PROFILE_AVATAR = Path.home() / ".config" / "megumin-os" / "avatar.png"


def profile_info():
    """Профіль: ім'я/email/опис з settings.json (profile_*), решта — з системи."""
    try:
        with open(Path.home() / ".config" / "megumin-os" / "settings.json") as f:
            s = json.load(f)
    except Exception:
        s = {}
    try:
        pw = pwd.getpwuid(os.getuid()); user = pw.pw_name
        gecos = (pw.pw_gecos.split(",")[0] or "").strip()
    except Exception:
        user, gecos = os.environ.get("USER", "user"), ""
    osname = "mgOS"
    try:
        for ln in open("/etc/os-release"):
            if ln.startswith("PRETTY_NAME="): osname = ln.split("=", 1)[1].strip().strip('"'); break
    except Exception:
        pass
    u = os.uname()
    return {"name": (s.get("profile_name") or "").strip() or gecos or user, "user": user, "host": u.nodename,
            "os": osname, "kernel": u.release, "email": (s.get("profile_email") or "").strip(),
            "bio": (s.get("profile_bio") or "").strip()}


class ProfileCard(QWidget):
    """Велика картка профілю вгорі сторінки «Профіль»: кругла аватарка (клік — змінити), ім'я, user@host, опис."""
    def __init__(self, on_avatar):
        super().__init__()
        self.on_avatar = on_avatar
        self.setMinimumHeight(132)
        self.setMouseTracking(True)
        self.reload()

    def reload(self):
        self.info = profile_info()
        src = PROFILE_AVATAR if PROFILE_AVATAR.exists() else Path.home() / ".face.icon"
        self.pix = QPixmap(str(src))
        self.update()

    def _avatar_rect(self):
        return QRectF(22, (self.height() - 92) / 2, 92, 92)

    def mousePressEvent(self, e):
        e.accept()
        if self._avatar_rect().contains(e.position()): self.on_avatar()

    def mouseMoveEvent(self, e):
        on = self._avatar_rect().contains(e.position())
        self.setCursor(QCursor(Qt.CursorShape.PointingHandCursor if on else Qt.CursorShape.ArrowCursor))

    def paintEvent(self, e):
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing); p.setRenderHint(QPainter.RenderHint.SmoothPixmapTransform)
        p.setPen(QPen(T["card_border"], 1)); p.setBrush(T["card"])
        p.drawRoundedRect(QRectF(self.rect()).adjusted(0.5, 0.5, -0.5, -0.5), 12, 12)
        r = self._avatar_rect()
        path = QPainterPath(); path.addEllipse(r)
        if not self.pix.isNull():
            p.save(); p.setClipPath(path)
            p.drawPixmap(r.toRect(), self.pix.scaled(184, 184, Qt.AspectRatioMode.KeepAspectRatioByExpanding,
                                                     Qt.TransformationMode.SmoothTransformation))
            p.restore()
        else:
            g = QLinearGradient(r.topLeft(), r.bottomLeft())
            g.setColorAt(0, QColor("#a1a1a6")); g.setColorAt(1, QColor("#6e6e73"))
            p.setPen(Qt.PenStyle.NoPen); p.setBrush(QBrush(g)); p.drawEllipse(r)
            f = QFont(FONT_UI); f.setPixelSize(38); f.setBold(True); p.setFont(f); p.setPen(QColor("white"))
            p.drawText(r, Qt.AlignmentFlag.AlignCenter, self.info["name"][:1].upper())
        p.setPen(QPen(QColor(ACCENT[0]), 2.5)); p.setBrush(Qt.BrushStyle.NoBrush)
        p.drawEllipse(r.adjusted(-3, -3, 3, 3))
        # значок «камера/олівець» у куті аватарки
        b = QRectF(r.right() - 26, r.bottom() - 26, 28, 28)
        p.setPen(QPen(T["card"], 2.5)); p.setBrush(QColor(ACCENT[0])); p.drawEllipse(b)
        f = QFont(ICON_FONT)
        f.setPixelSize(14); p.setFont(f); p.setPen(QColor("white"))
        p.drawText(b, Qt.AlignmentFlag.AlignCenter, "\U000F03EB")
        x, w = r.right() + 22, self.width() - r.right() - 40
        i = self.info
        f = QFont(FONT_UI); f.setPixelSize(22); f.setWeight(QFont.Weight.Bold); p.setFont(f); p.setPen(QColor(T["text"]))
        y = self.height() / 2 - (40 if i["bio"] else 30)
        p.drawText(QRectF(x, y, w, 28), Qt.AlignmentFlag.AlignVCenter, i["name"]); y += 30
        f.setPixelSize(12); f.setWeight(QFont.Weight.Normal); p.setFont(f); p.setPen(QColor(T["text2"]))
        sub = f"{i['user']}@{i['host']}" + (f"  ·  {i['email']}" if i["email"] else "")
        p.drawText(QRectF(x, y, w, 18), Qt.AlignmentFlag.AlignVCenter, sub); y += 19
        p.drawText(QRectF(x, y, w, 18), Qt.AlignmentFlag.AlignVCenter, f"{i['os']} · ядро {i['kernel']}"); y += 21
        if i["bio"]:
            p.setPen(QColor(T["text"]))
            p.drawText(QRectF(x, y, w, 18), Qt.AlignmentFlag.AlignVCenter,
                       p.fontMetrics().elidedText(i["bio"], Qt.TextElideMode.ElideRight, int(w)))


class FadeStackedWidget(QStackedWidget):
    def setCurrentIndex(self, index):
        if index == self.currentIndex(): return
        super().setCurrentIndex(index)
        widget = self.currentWidget()
        effect = QGraphicsOpacityEffect(widget)
        widget.setGraphicsEffect(effect)
        self.anim = QPropertyAnimation(effect, b"opacity")
        self.anim.setDuration(180)
        self.anim.setStartValue(0.0)
        self.anim.setEndValue(1.0)
        self.anim.setEasingCurve(QEasingCurve.Type.OutCubic)
        self.anim.finished.connect(lambda: widget.setGraphicsEffect(None))
        self.anim.start()




__all__ = [n for n in dir() if not n.startswith('__')]  # реекспорт усього (і _приватних) наступним модулям
