"""mgOS Налаштування — DockPreview, OsdPreview, MgShareGuide.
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
from mgset.pickers import *  # noqa: F401,F403


# ==========================================
# 2. РЯДКИ, ГРУПИ, САЙДБАР
# ==========================================

class DockPreview(QWidget):
    """Живе прев'ю доку (як ілюстрації в «Робочий стіл і Док» macOS): міні-екран зі шпалерами,
    вікном і доком, що повторює налаштування. Наведення на рядок підсвічує частину доку,
    на яку він впливає; вимкнене показується «привидом» — видно, що саме прибирається."""
    MODES = {
        "size": "Розмір іконок у доку",
        "magnify": "Іконка під курсором збільшується",
        "bg": "Підкладка доку: 0% — іконки «висять» просто над шпалерами",
        "border": "Контур навколо доку",
        "reserve": "Вікна закінчуються над доком / док лежить поверх вікон",
        "drag": "Перетягніть вікно на док — програма сховається, іконка лишиться",
        "recent": "Закриті програми — після роздільника, клік запускає знову",
        "files": "Недавні файли — завантаження і скопійоване",
        "stash": "Сховані програми живуть у сховищі (Super+A)",
    }
    APPS = ["#0a84ff", "#ff9f0a", "#30d158", "#bf5af2", "#ff375f"]
    RECENT = ["#64d2ff", "#ffd60a", "#ac8e68", "#5e5ce6", "#ff453a", "#66d4cf"]

    def __init__(self, settings, parent=None):
        super().__init__(parent)
        self.s = settings
        self.mode = None
        self.t0 = time.monotonic()
        self.cur = {}                 # плавні (інтерпольовані) значення
        self.wall = None
        self.setFixedHeight(230)
        self.timer = QTimer(self, interval=16)
        self.timer.timeout.connect(self.update)

    def g(self, k):
        return self.s.get(k, PANEL_DEFAULTS.get(k))

    def showEvent(self, e):
        self.timer.start(); self._load_wall(); super().showEvent(e)

    def hideEvent(self, e):
        self.timer.stop(); super().hideEvent(e)

    def set_mode(self, m):
        if m != self.mode:
            self.mode = m
            self.t0 = time.monotonic()

    def leaveEvent(self, e):
        super().leaveEvent(e)

    def _load_wall(self):
        if self.wall is not None:
            return
        home = Path.home()
        path = None
        try:
            last = (home / ".cache/ignis/last_wallpaper.txt").read_text().split("\n")[0].strip()
            if last.lower().endswith((".mp4", ".webm", ".gif", ".mkv", ".mov")):
                poster = home / ".cache/megumin-os/wp_poster.jpg"
                path = str(poster) if poster.is_file() else None
            elif last and os.path.isfile(last):
                path = last
        except Exception:
            pass
        if not path:
            try:
                path = json.load(open(home / ".cache/wal/colors.json")).get("wallpaper")
            except Exception:
                path = None
        img = QImage(path) if path and os.path.isfile(path) else QImage()
        self.wall = QPixmap.fromImage(img.scaled(640, 360, Qt.AspectRatioMode.KeepAspectRatioByExpanding,
                                                 Qt.TransformationMode.SmoothTransformation)) if not img.isNull() else QPixmap()

    def _ease(self, key, target, k=0.18):
        v = self.cur.get(key, target)
        v += (target - v) * k
        if abs(target - v) < 0.002: v = target
        self.cur[key] = v
        return v

    def paintEvent(self, e):
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        t = time.monotonic() - self.t0
        W, H = self.width(), self.height()
        a = accent()
        m = self.mode

        # ---------- «екран» ----------
        sw_ = min(W - 40, 340)
        sh = sw_ * 9 / 16
        scr = QRectF((W - sw_) / 2, 10, sw_, sh)
        clip = QPainterPath(); clip.addRoundedRect(scr, 10, 10)
        p.save(); p.setClipPath(clip)
        if self.wall and not self.wall.isNull():
            src = QRectF(self.wall.rect())
            sc = max(scr.width() / src.width(), scr.height() / src.height())
            tw, th = scr.width() / sc, scr.height() / sc
            p.drawPixmap(scr, self.wall, QRectF((src.width() - tw) / 2, (src.height() - th) / 2, tw, th))
        else:
            gr = QLinearGradient(scr.topLeft(), scr.bottomRight())
            gr.setColorAt(0, QColor("#2b5876")); gr.setColorAt(1, QColor("#4e4376"))
            p.fillRect(scr, QBrush(gr))

        # ---------- розміри доку (у масштабі міні-екрана) ----------
        k = scr.width() / 1920 * 2.3                      # іконки в прев'ю трохи більші за реальні, щоб читалось
        isz = self._ease("isz", self.g("dock_icon_size") * k)
        gap = isz * 0.28
        pad = isz * 0.32
        n_apps = len(self.APPS)
        rec_on = self._ease("rec", 1.0 if self.g("dock_recent") else 0.0)
        rec_n = min(int(self.g("dock_recent_count") or 1), 4)
        rec_cnt = self._ease("recn", rec_n)
        fil_on = self._ease("fil", 1.0 if self.g("dock_files") else 0.0)
        fil_cnt = self._ease("filn", min(int(self.g("dock_files_count") or 1), 3))
        sec_rec = (gap * 2 + 1.5 + rec_cnt * (isz + gap)) * rec_on
        sec_fil = (gap * 2 + 1.5 + fil_cnt * (isz + gap)) * fil_on
        dw = pad * 2 + n_apps * isz + (n_apps - 1) * gap + sec_rec + sec_fil
        dh = isz + pad * 1.6
        reserve = self._ease("res", 1.0 if self.g("dock_reserve") else 0.0)
        dx = scr.center().x() - dw / 2
        dy = scr.bottom() - dh - 6
        dock = QRectF(dx, dy, dw, dh)

        # ---------- вікно програми: над доком або під ним ----------
        win_bottom = scr.bottom() - 10 - (scr.bottom() - dy + 4) * reserve
        win = QRectF(scr.left() + scr.width() * 0.16, scr.top() + 14, scr.width() * 0.68, win_bottom - scr.top() - 14)
        p.setPen(QPen(QColor(255, 255, 255, 40), 1))
        p.setBrush(QColor(28, 28, 30, 225))
        p.drawRoundedRect(win, 7, 7)
        p.setPen(Qt.PenStyle.NoPen)
        p.setBrush(QColor(255, 255, 255, 18))
        p.drawRoundedRect(QRectF(win.left(), win.top(), win.width(), 14), 7, 7)
        for i, c in enumerate(("#ff5f57", "#febc2e", "#28c840")):
            p.setBrush(QColor(c)); p.drawEllipse(QPointF(win.left() + 9 + i * 9, win.top() + 7), 2.6, 2.6)
        p.setBrush(QColor(255, 255, 255, 22))
        for i in range(4):
            p.drawRoundedRect(QRectF(win.left() + 14, win.top() + 24 + i * 11, win.width() * (0.7 - i * 0.12), 5), 2.5, 2.5)

        # ---------- підкладка й рамка ----------
        op = self._ease("op", self.g("dock_opacity") / 100)
        p.setBrush(QColor(40, 40, 44, int(225 * op)))
        bo = self.g("dock_border")
        bop = self._ease("bop", (self.g("dock_border_opacity") / 100) if bo else 0)
        if self.g("dock_border_style") == "accent":
            pen = QPen(tint(a, int(255 * bop)), 2)
        else:
            pen = QPen(QColor(255, 255, 255, int(70 * bop)), 1)
        p.setPen(pen if bop > 0.01 else Qt.PenStyle.NoPen)
        p.drawRoundedRect(dock, dh * 0.32, dh * 0.32)

        # ---------- іконки ----------
        cx_mag = None
        magnify = self.g("dock_magnify")
        mag = (self.g("dock_magnify_pct") or 160) / 100 if magnify else 1.0
        if m == "magnify":   # курсор їздить по доку
            u = (math.sin(t * 1.6) + 1) / 2
            cx_mag = dock.left() + pad + u * (dw - pad * 2)

        def icon(x, color, alpha=255, dot=False, shape="app"):
            s = isz
            scale = 1.0
            if cx_mag is not None and mag > 1:
                d = abs(x + s / 2 - cx_mag) / (s * 1.6)
                scale = 1 + (mag - 1) * math.exp(-d * d)
            s2 = s * scale
            r = QRectF(x + (s - s2) / 2, dock.bottom() - pad * 0.8 - s2, s2, s2)
            c = QColor(color); c.setAlpha(alpha)
            if shape == "file":
                path = QPainterPath()
                path.moveTo(r.left() + s2 * 0.18, r.top()); path.lineTo(r.right() - s2 * 0.38, r.top())
                path.lineTo(r.right() - s2 * 0.12, r.top() + s2 * 0.26); path.lineTo(r.right() - s2 * 0.12, r.bottom())
                path.lineTo(r.left() + s2 * 0.18, r.bottom()); path.closeSubpath()
                p.setPen(Qt.PenStyle.NoPen); p.setBrush(QColor(245, 245, 247, alpha)); p.drawPath(path)
                p.setBrush(c)
                for j in range(3):
                    p.drawRoundedRect(QRectF(r.left() + s2 * 0.3, r.top() + s2 * (0.42 + j * 0.15), s2 * 0.42, s2 * 0.07), 1, 1)
            else:
                g2 = QLinearGradient(r.topLeft(), r.bottomLeft())
                g2.setColorAt(0, c.lighter(125)); g2.setColorAt(1, c)
                p.setPen(Qt.PenStyle.NoPen); p.setBrush(QBrush(g2))
                p.drawRoundedRect(r, s2 * 0.24, s2 * 0.24)
            if dot:
                p.setBrush(QColor(255, 255, 255, int(alpha * 0.85)))
                p.drawEllipse(QPointF(r.center().x(), dock.bottom() - pad * 0.38), 1.4, 1.4)
            return r

        x = dock.left() + pad
        app_rects = []
        for i, c in enumerate(self.APPS):
            app_rects.append(icon(x, c, dot=True))
            x += isz + gap
        x -= gap

        def separator(x, alpha):
            p.setPen(Qt.PenStyle.NoPen)
            p.setBrush(QColor(255, 255, 255, int(70 * alpha)))
            p.drawRoundedRect(QRectF(x + gap, dock.top() + pad * 0.6, 1.5, dh - pad * 1.2), 0.75, 0.75)
            return x + gap * 2 + 1.5

        rec_rect = QRectF(x, dock.top(), sec_rec, dh)
        if rec_on > 0.02:
            p.save(); p.setClipRect(QRectF(x, dock.top() - isz, sec_rec, dh + isz * 2))
            xr = separator(x, rec_on)
            for i in range(int(math.ceil(rec_cnt))):
                icon(xr, self.RECENT[i % len(self.RECENT)], alpha=int(150 * rec_on))
                xr += isz + gap
            p.restore()
        x += sec_rec
        fil_rect = QRectF(x, dock.top(), sec_fil, dh)
        if fil_on > 0.02:
            p.save(); p.setClipRect(QRectF(x, dock.top() - isz, sec_fil, dh + isz * 2))
            xf = separator(x, fil_on)
            for i in range(int(math.ceil(fil_cnt))):
                icon(xf, ["#0a84ff", "#ff9f0a", "#30d158"][i % 3], alpha=int(255 * fil_on), shape="file")
                xf += isz + gap
            p.restore()

        # курсор у режимі збільшення
        if cx_mag is not None:
            self._cursor(p, QPointF(cx_mag, dock.bottom() - pad * 0.6))

        # ---------- підсвітка того, на що впливає рядок ----------
        pulse = 0.55 + 0.45 * math.sin(t * 4)
        hl = None
        ghost = None
        if m in ("size", "magnify", "bg", "border"):
            hl = dock
        elif m == "reserve":
            hl = win
        elif m == "recent":
            if self.g("dock_recent"): hl = rec_rect
            else: ghost = QRectF(rec_rect.left() - (gap * 2 + rec_n * (isz + gap)) / 2, dock.top() - dh - 8, gap * 2 + rec_n * (isz + gap), dh)
        elif m == "files":
            if self.g("dock_files"): hl = fil_rect
            else:
                gw_ = gap * 2 + min(int(self.g("dock_files_count") or 1), 3) * (isz + gap)
                ghost = QRectF(dock.right() - gw_ / 2 - pad, dock.top() - dh - 8, gw_, dh)
        elif m in ("drag", "stash"):
            hl = app_rects[1].adjusted(-3, -3, 3, 3)
            # анімація: мініатюра вікна «падає» в іконку
            u = (t * 0.7) % 1.0
            tr = QRectF(win.center().x() - 30 + (app_rects[1].center().x() - win.center().x() + 30) * u,
                        win.center().y() - 18 + (app_rects[1].center().y() - win.center().y() + 18) * u,
                        60 * (1 - u * 0.85), 36 * (1 - u * 0.85))
            p.setPen(QPen(QColor(255, 255, 255, int(160 * (1 - u))), 1))
            p.setBrush(QColor(60, 60, 64, int(220 * (1 - u))))
            p.drawRoundedRect(tr, 4, 4)
        if hl is not None and hl.width() > 1:
            p.setBrush(Qt.BrushStyle.NoBrush)
            p.setPen(QPen(tint(a, int(255 * pulse)), 2))
            p.drawRoundedRect(hl.adjusted(-3, -3, 3, 3), 9, 9)
        if ghost is not None:
            gh = QRectF(ghost)
            if gh.right() > scr.right() - 6: gh.moveRight(scr.right() - 6)
            # пунктирна стрілка: звідси секцію прибрано
            p.setPen(QPen(QColor(255, 255, 255, int(120 * pulse)), 1, Qt.PenStyle.DotLine))
            p.drawLine(QPointF(gh.center().x(), gh.bottom()), QPointF(gh.center().x(), dock.top() + 2))
            pen = QPen(QColor(255, 255, 255, int(150 * pulse)), 1.5, Qt.PenStyle.DashLine)
            p.setPen(pen); p.setBrush(QColor(255, 255, 255, 18))
            p.drawRoundedRect(gh, 8, 8)
            # що саме прибрано — напівпрозорі іконки секції
            cols = self.RECENT if m == "recent" else ["#f5f5f7"] * 3
            nn = max(1, int((gh.width() - gap * 2) // (isz + gap)))
            p.setPen(Qt.PenStyle.NoPen)
            for j in range(nn):
                p.setBrush(tint(QColor(cols[j % len(cols)]), 90))
                p.drawRoundedRect(QRectF(gh.left() + gap + j * (isz + gap), gh.center().y() - isz / 2, isz, isz), isz * 0.24, isz * 0.24)
            p.setPen(QPen(QColor(255, 90, 90, 220), 2))
            p.drawLine(gh.topLeft() + QPointF(6, 6), gh.bottomRight() - QPointF(6, 6))
        p.restore()

        # рамка «екрана»
        p.setBrush(Qt.BrushStyle.NoBrush)
        p.setPen(QPen(T["card_border"], 1))
        p.drawRoundedRect(scr, 10, 10)

        # ---------- підпис ----------
        txt = self.MODES.get(m, "Наведіть на налаштування — тут видно, що воно змінює")
        if m == "recent" and not self.g("dock_recent"): txt = "Вимкнено: закриті програми зникають із доку"
        if m == "files" and not self.g("dock_files"): txt = "Вимкнено: секції недавніх файлів у доку немає"
        if m == "magnify" and not magnify: txt = "Збільшення вимкнено — іконки не ростуть"
        if m == "border" and not bo: txt = "Рамку вимкнено — доку без контуру"
        if m == "reserve": txt = ("Док завжди видно, вікна закінчуються над ним" if self.g("dock_reserve")
                                  else "Док ховається і виїжджає поверх вікон")
        f = QFont(FONT_UI); f.setPixelSize(12)
        p.setFont(f)
        p.setPen(QColor(T["text2"]))
        p.drawText(QRectF(0, scr.bottom() + 6, W, H - scr.bottom() - 6), Qt.AlignmentFlag.AlignHCenter | Qt.AlignmentFlag.AlignTop, txt)

    @staticmethod
    def _cursor(p, pt):
        path = QPainterPath()
        path.moveTo(pt); path.lineTo(pt + QPointF(0, 12)); path.lineTo(pt + QPointF(3.2, 9))
        path.lineTo(pt + QPointF(5.6, 13.6)); path.lineTo(pt + QPointF(7.4, 12.8)); path.lineTo(pt + QPointF(5, 8.4))
        path.lineTo(pt + QPointF(9, 8.4)); path.closeSubpath()
        p.setPen(QPen(QColor(255, 255, 255), 1)); p.setBrush(QColor(0, 0, 0))
        p.drawPath(path)


class OsdPreview(QWidget):
    """Міні-екран: де з'являться плашки OSD (гучність/яскравість) і сповіщення. Наведення — підсвічує плашку."""
    def __init__(self, settings, parent=None):
        super().__init__(parent)
        self.s = settings
        self.mode = None
        self.t0 = time.monotonic()
        self.cur = {}
        self.setFixedHeight(220)
        self.timer = QTimer(self, interval=16)
        self.timer.timeout.connect(self.update)
        self.wall = None

    def showEvent(self, e):
        self.timer.start()
        if self.wall is None:
            dp = DockPreview(self.s); dp._load_wall(); self.wall = dp.wall; dp.deleteLater()
        super().showEvent(e)

    def hideEvent(self, e): self.timer.stop(); super().hideEvent(e)

    def set_mode(self, m):
        if m != self.mode: self.mode = m; self.t0 = time.monotonic()

    def _ease(self, k, v):
        c = self.cur.get(k, v); c += (v - c) * 0.18
        if abs(v - c) < 0.05: c = v
        self.cur[k] = c; return c

    @staticmethod
    def _pos(pos, scr, w, h):
        cx = scr.center().x() - w / 2
        top, bottom = scr.top() + 18, scr.bottom() - h - scr.height() * 0.13
        right = scr.right() - w - 8
        return {"top": (cx, top), "center": (cx, scr.center().y() - h / 2), "top-right": (right, top),
                "bottom-right": (right, scr.bottom() - h - 8)}.get(pos, (cx, bottom))

    def paintEvent(self, e):
        p = QPainter(self); p.setRenderHint(QPainter.RenderHint.Antialiasing)
        W, H = self.width(), self.height()
        t = time.monotonic() - self.t0
        sw_ = min(W - 40, 300); sh = sw_ * 9 / 16
        scr = QRectF((W - sw_) / 2, 10, sw_, sh)
        clip = QPainterPath(); clip.addRoundedRect(scr, 10, 10)
        p.save(); p.setClipPath(clip)
        if self.wall and not self.wall.isNull():
            src = QRectF(self.wall.rect()); sc = max(scr.width() / src.width(), scr.height() / src.height())
            tw, th = scr.width() / sc, scr.height() / sc
            p.drawPixmap(scr, self.wall, QRectF((src.width() - tw) / 2, (src.height() - th) / 2, tw, th))
        else:
            p.fillRect(scr, QColor("#3a3f58"))
        # топбар і док
        p.setPen(Qt.PenStyle.NoPen); p.setBrush(QColor(20, 20, 22, 150))
        p.drawRect(QRectF(scr.left(), scr.top(), scr.width(), 9))
        p.drawRoundedRect(QRectF(scr.center().x() - 60, scr.bottom() - 18, 120, 14), 5, 5)
        pulse = 0.55 + 0.45 * math.sin(t * 4)
        a = accent()
        items = [("osd", self.s.get("osd_position", "bottom"), 70, 16), ("notify", self.s.get("notify_position", "bottom"), 92, 22)]
        same = items[0][1] == items[1][1]
        for i, (kind, pos, w, h) in enumerate(items):
            x, y = self._pos(pos, scr, w, h)
            if same and kind == "notify":   # однакова позиція — на екрані вони підуть одна над одною
                y += -(h + 4) if pos not in ("top", "top-right") else (items[0][3] + 4)
            x = self._ease(kind + "x", x); y = self._ease(kind + "y", y)
            r = QRectF(x, y, w, h)
            dim = self.mode is not None and self.mode != kind
            p.setBrush(QColor(28, 28, 30, 120 if dim else 225))
            p.setPen(QPen(QColor(255, 255, 255, 50), 1))
            p.drawRoundedRect(r, h / 2 if kind == "osd" else 6, h / 2 if kind == "osd" else 6)
            p.setPen(Qt.PenStyle.NoPen)
            if kind == "osd":   # іконка гучності + смужка
                p.setBrush(QColor(255, 255, 255, 120 if dim else 230))
                p.drawEllipse(QPointF(r.left() + 9, r.center().y()), 3, 3)
                p.setBrush(QColor(255, 255, 255, 60)); p.drawRoundedRect(QRectF(r.left() + 17, r.center().y() - 2, w - 26, 4), 2, 2)
                p.setBrush(QColor(255, 255, 255, 120 if dim else 230)); p.drawRoundedRect(QRectF(r.left() + 17, r.center().y() - 2, (w - 26) * 0.6, 4), 2, 2)
            else:               # іконка програми + два рядки тексту
                p.setBrush(QColor("#0a84ff") if not dim else QColor(10, 132, 255, 110))
                p.drawRoundedRect(QRectF(r.left() + 4, r.top() + 4, h - 8, h - 8), 3, 3)
                p.setBrush(QColor(255, 255, 255, 110 if dim else 220)); p.drawRoundedRect(QRectF(r.left() + h + 1, r.top() + 6, w * 0.35, 3), 1.5, 1.5)
                p.setBrush(QColor(255, 255, 255, 60 if dim else 130)); p.drawRoundedRect(QRectF(r.left() + h + 1, r.top() + 12, w * 0.55, 3), 1.5, 1.5)
            if self.mode == kind:
                p.setBrush(Qt.BrushStyle.NoBrush); p.setPen(QPen(tint(a, int(255 * pulse)), 2))
                p.drawRoundedRect(r.adjusted(-3, -3, 3, 3), h / 2 + 3 if kind == "osd" else 8, h / 2 + 3 if kind == "osd" else 8)
        p.restore()
        p.setBrush(Qt.BrushStyle.NoBrush); p.setPen(QPen(T["card_border"], 1)); p.drawRoundedRect(scr, 10, 10)
        txt = {"osd": "Гучність, яскравість, підсвітка клавіатури і музика",
               "notify": "Сповіщення: іконка програми або сайту, від кого і текст"}.get(self.mode, "Наведіть на налаштування — підсвітиться плашка")
        f = QFont(FONT_UI); f.setPixelSize(12); p.setFont(f); p.setPen(QColor(T["text2"]))
        p.drawText(QRectF(0, scr.bottom() + 6, W, H - scr.bottom() - 6), Qt.AlignmentFlag.AlignHCenter | Qt.AlignmentFlag.AlignTop, txt)


class MgShareGuide(QWidget):
    """Анімована інструкція Mg Share: ноутбук ліворуч, телефон праворуч, сцена — за вибраним кроком."""
    MODES = {
        "pair": "Спершу один раз: Налаштування → «Додати пристрій» → у застосунку Mg Share наведіть камеру на код",
        "phone": "Телефон → ПК: на телефоні «Поділитися» → Mg Share → файл падає в «Отримані файли» на ПК",
        "pc": "Файл → на телефон: перетягніть файл на ГОДИННИК угорі екрана, відпустіть, у блоці «Надіслати» натисніть свій телефон",
        "link": "Посилання з телефона відкривається у браузері ПК (з ПК: mgos-share link)",
    }
    ORDER = ["pc", "phone", "link", "pair"]

    def __init__(self, parent=None):
        super().__init__(parent)
        self.mode, self.t0 = "pc", time.monotonic()
        self.on_mode = None
        self.setFixedHeight(262)
        self.timer = QTimer(self, interval=16)
        self.timer.timeout.connect(self.update)

    def showEvent(self, e): self.timer.start(); super().showEvent(e)
    def hideEvent(self, e): self.timer.stop(); super().hideEvent(e)

    def set_mode(self, m):
        if m in self.MODES and m != self.mode:
            self.mode, self.t0 = m, time.monotonic()
            if self.on_mode: self.on_mode(m)

    @staticmethod
    def _ease(q):
        q = min(1.0, max(0.0, q))
        return q * q * (3 - 2 * q)

    def paintEvent(self, e):
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        t = time.monotonic() - self.t0
        W = self.width()
        a = accent()
        green = QColor("#30d158")
        dark = T is not LIGHT
        ink = QColor(T["text"])
        E = self._ease
        # --- ноутбук ---
        lw, lh = 330, 186
        gap = max(40.0, min(110.0, W - lw - 84 - 40))
        lx = (W - lw - gap - 84) / 2 + 6
        scr = QRectF(lx, 18, lw, lh)
        p.setPen(QPen(tint(ink, 60), 1.4)); p.setBrush(QColor(28, 28, 32) if dark else QColor(60, 60, 66))
        p.drawRoundedRect(scr.adjusted(-6, -6, 6, 6), 10, 10)
        g = QLinearGradient(scr.topLeft(), scr.bottomRight())
        g.setColorAt(0, tint(a, 90)); g.setColorAt(1, QColor(20, 22, 30) if dark else QColor(200, 205, 220))
        p.setPen(Qt.PenStyle.NoPen); p.setBrush(QBrush(g)); p.drawRoundedRect(scr, 4, 4)
        base = QPolygonF([QPointF(scr.left() - 22, scr.bottom() + 8), QPointF(scr.right() + 22, scr.bottom() + 8),
                          QPointF(scr.right() + 10, scr.bottom() + 16), QPointF(scr.left() - 10, scr.bottom() + 16)])
        p.setBrush(tint(ink, 110)); p.drawPolygon(base)
        # топбар ноутбука з «годинником»
        bar = QRectF(scr.left(), scr.top(), lw, 16)
        p.setBrush(QColor(0, 0, 0, 120)); p.drawRect(bar)
        clock = QRectF(scr.center().x() - 22, scr.top() + 2, 44, 12)
        p.setBrush(QColor(255, 255, 255, 40)); p.drawRoundedRect(clock, 6, 6)
        f = QFont(FONT_UI); f.setPixelSize(9); f.setWeight(QFont.Weight.Bold); p.setFont(f); p.setPen(QColor(255, 255, 255))
        p.drawText(clock, Qt.AlignmentFlag.AlignCenter, time.strftime("%H:%M"))
        # --- телефон ---
        pw_, ph_ = 84, 160
        px = lx + lw + gap
        phone = QRectF(px, 18 + (lh + 16 - ph_) / 2, pw_, ph_)
        p.setPen(QPen(tint(ink, 70), 1.4)); p.setBrush(QColor(28, 28, 32) if dark else QColor(60, 60, 66))
        p.drawRoundedRect(phone.adjusted(-4, -4, 4, 4), 14, 14)
        ps = phone.adjusted(1, 1, -1, -1)
        p.setPen(Qt.PenStyle.NoPen); p.setBrush(QColor(16, 17, 22) if dark else QColor(236, 238, 244))
        p.drawRoundedRect(ps, 11, 11)
        p.setBrush(QColor(0, 0, 0, 200)); p.drawRoundedRect(QRectF(ps.center().x() - 9, ps.top() + 4, 18, 5), 2.5, 2.5)

        def file_icon(c, s=1.0, col=None, al=255):
            col = QColor(col or a); col.setAlpha(al)
            w, h = 16 * s, 20 * s
            r = QRectF(c.x() - w / 2, c.y() - h / 2, w, h)
            poly = QPolygonF([r.topLeft(), QPointF(r.right() - 5 * s, r.top()), QPointF(r.right(), r.top() + 5 * s),
                              r.bottomRight(), r.bottomLeft()])
            p.setPen(QPen(QColor(255, 255, 255, al), 1.2)); p.setBrush(col); p.drawPolygon(poly)

        def fly(A, B, k):
            ek = E(k)
            return QPointF(A.x() + (B.x() - A.x()) * ek, A.y() + (B.y() - A.y()) * ek - 34 * math.sin(math.pi * ek))

        def toast(r, text, al, col=None):
            if al <= 0: return
            p.setPen(Qt.PenStyle.NoPen); p.setBrush(tint(QColor(30, 32, 40), int(225 * al)))
            p.drawRoundedRect(r, 6, 6)
            p.setBrush(tint(col or green, int(255 * al))); p.drawEllipse(QPointF(r.left() + 9, r.center().y()), 4, 4)
            f = QFont(FONT_UI); f.setPixelSize(9); p.setFont(f); p.setPen(QColor(255, 255, 255, int(235 * al)))
            p.drawText(r.adjusted(17, 0, -3, 0), Qt.AlignmentFlag.AlignVCenter | Qt.AlignmentFlag.AlignLeft, text)

        def check(c, r, al):
            if al <= 0: return
            p.setPen(Qt.PenStyle.NoPen); p.setBrush(tint(green, int(255 * al))); p.drawEllipse(c, r, r)
            p.setPen(QPen(QColor(255, 255, 255, int(255 * al)), 2.2, cap=Qt.PenCapStyle.RoundCap))
            p.drawPolyline(QPolygonF([QPointF(c.x() - r * .45, c.y()), QPointF(c.x() - r * .1, c.y() + r * .38),
                                      QPointF(c.x() + r * .5, c.y() - r * .35)]))

        m = self.mode
        if m == "pair":
            k = (t % 4.0) / 4.0
            # QR у вікні налаштувань
            win = QRectF(scr.center().x() - 46, scr.top() + 20, 92, 102)
            p.setPen(Qt.PenStyle.NoPen); p.setBrush(QColor(250, 250, 252)); p.drawRoundedRect(win, 6, 6)
            q0 = QPointF(win.center().x() - 36, win.top() + 8); cell = 72 / 12
            p.setBrush(QColor(20, 20, 24))
            for i in range(12):
                for j in range(12):
                    fin = (i < 3 and j < 3) or (i < 3 and j > 8) or (i > 8 and j < 3)
                    if fin or ((i * 7 + j * 13 + i * j) % 5 < 2):
                        p.drawRect(QRectF(q0.x() + j * cell, q0.y() + i * cell, cell, cell))
            f = QFont(FONT_UI); f.setPixelSize(8); p.setFont(f); p.setPen(QColor(60, 60, 70))
            p.drawText(QRectF(win.left(), win.bottom() - 18, win.width(), 14), Qt.AlignmentFlag.AlignCenter, "Додати пристрій")
            # камера телефона
            vf = ps.adjusted(8, 22, -8, -30)
            p.setPen(QPen(QColor(255, 255, 255, 200) if dark else tint(ink, 160), 2))
            for cx_, cy_, dx, dy in ((vf.left(), vf.top(), 1, 1), (vf.right(), vf.top(), -1, 1),
                                     (vf.left(), vf.bottom(), 1, -1), (vf.right(), vf.bottom(), -1, -1)):
                p.drawLine(QPointF(cx_, cy_), QPointF(cx_ + 9 * dx, cy_)); p.drawLine(QPointF(cx_, cy_), QPointF(cx_, cy_ + 9 * dy))
            if k < 0.62:
                y = vf.top() + vf.height() * ((k / 0.62 * 2) % 1)
                p.setPen(QPen(tint(a, 220), 2)); p.drawLine(QPointF(vf.left() + 3, y), QPointF(vf.right() - 3, y))
                # промінь від телефона до коду
                p.setPen(QPen(tint(a, 60), 1, Qt.PenStyle.DashLine))
                p.drawLine(QPointF(ps.left(), ps.center().y()), QPointF(win.right(), win.center().y()))
            else:
                al = min(1.0, (k - 0.62) / 0.1)
                check(vf.center(), 14, al)
                toast(QRectF(scr.right() - 108, scr.top() + 16, 102, 18), "Телефон з'єднано", al)
        elif m == "phone":
            k = (t % 4.2) / 4.2
            # галерея на телефоні
            for i in range(6):
                r = QRectF(ps.left() + 6 + (i % 3) * 20, ps.top() + 16 + (i // 3) * 20, 17, 17)
                p.setPen(Qt.PenStyle.NoPen); p.setBrush(tint(QColor(["#0a84ff", "#ff9f0a", "#30d158", "#bf5af2", "#ff375f", "#64d2ff"][i]), 200))
                p.drawRoundedRect(r, 3, 3)
            sheet_k = E(min(1.0, k / 0.18)) if k < 0.4 else E(1 - (k - 0.4) / 0.08)
            if sheet_k > 0:
                sh = QRectF(ps.left(), ps.bottom() - 54 * sheet_k, ps.width(), 54)
                p.setBrush(QColor(44, 46, 56) if dark else QColor(255, 255, 255)); p.setPen(QPen(tint(ink, 40), 1))
                p.drawRoundedRect(sh, 9, 9)
                f = QFont(FONT_UI); f.setPixelSize(8); p.setFont(f); p.setPen(QColor(T["text2"]))
                p.drawText(QRectF(sh.left(), sh.top() + 4, sh.width(), 10), Qt.AlignmentFlag.AlignCenter, "Поділитися")
                for i in range(3):
                    c = QPointF(sh.left() + 14 + i * 21, sh.top() + 27)
                    hot = i == 0
                    pulse = 1 + (0.15 * math.sin(t * 9) if hot and 0.2 < k < 0.4 else 0)
                    p.setPen(Qt.PenStyle.NoPen); p.setBrush(green if hot else tint(ink, 50)); p.drawEllipse(c, 7 * pulse, 7 * pulse)
                p.setPen(QColor(T["text"])); f.setPixelSize(6); p.setFont(f)
                p.drawText(QRectF(sh.left(), sh.top() + 36, 30, 10), Qt.AlignmentFlag.AlignCenter, "Mg Share")
            A = QPointF(ps.center().x(), ps.bottom() - 30); B = QPointF(scr.right() - 40, scr.top() + 50)
            if 0.42 < k < 0.72:
                file_icon(fly(A, B, (k - 0.42) / 0.3), 1.1)
            if k >= 0.72:
                al = min(1.0, (k - 0.72) / 0.08)
                toast(QRectF(scr.right() - 116, scr.top() + 16, 110, 18), "Отримано: фото.jpg", al)
                # тека «Отримані»
                fc = QPointF(scr.left() + 30, scr.bottom() - 28)
                p.setPen(Qt.PenStyle.NoPen); p.setBrush(tint(QColor("#64d2ff"), int(230 * al)))
                p.drawRoundedRect(QRectF(fc.x() - 14, fc.y() - 9, 28, 20), 3, 3)
                f = QFont(FONT_UI); f.setPixelSize(8); p.setFont(f); p.setPen(QColor(255, 255, 255, int(220 * al)))
                p.drawText(QRectF(fc.x() - 30, fc.y() + 12, 60, 10), Qt.AlignmentFlag.AlignCenter, "Отримані")
        elif m == "pc":
            k = (t % 7.0) / 7.0
            def callout(pt, n, text, al=1.0, right=True):
                if al <= 0: return
                f = QFont(FONT_UI); f.setPixelSize(10); f.setWeight(QFont.Weight.Bold); p.setFont(f)
                tw = QFontMetrics(f).horizontalAdvance(text)
                r = QRectF(pt.x() if right else pt.x() - tw - 30, pt.y() - 10, tw + 30, 20)
                p.setPen(Qt.PenStyle.NoPen); p.setBrush(QColor(0, 0, 0, int(190 * al))); p.drawRoundedRect(r, 10, 10)
                p.setBrush(tint(a, int(255 * al))); p.drawEllipse(QPointF(r.left() + 10, r.center().y()), 7, 7)
                p.setPen(QColor(255, 255, 255, int(255 * al)))
                p.drawText(QRectF(r.left() + 3, r.top(), 14, 20), Qt.AlignmentFlag.AlignCenter, str(n))
                p.drawText(r.adjusted(22, 0, -6, 0), Qt.AlignmentFlag.AlignVCenter, text)
            def cursor(c):
                cur = QPolygonF([QPointF(0, 0), QPointF(0, 14), QPointF(4, 10.5), QPointF(7, 16.5), QPointF(9.5, 15.5), QPointF(6.5, 9.5), QPointF(12, 9.5)])
                cur.translate(c.x(), c.y())
                p.setPen(QPen(QColor(0, 0, 0), 1)); p.setBrush(QColor(255, 255, 255)); p.drawPolygon(cur)
            # вікно файлового менеджера з файлом
            fm = QRectF(scr.left() + 12, bar.bottom() + 40, 110, 88)
            p.setPen(QPen(QColor(255, 255, 255, 40), 1)); p.setBrush(QColor(36, 38, 46, 240)); p.drawRoundedRect(fm, 6, 6)
            p.setPen(Qt.PenStyle.NoPen); p.setBrush(QColor(255, 255, 255, 18)); p.drawRoundedRect(QRectF(fm.left(), fm.top(), fm.width(), 12), 6, 6)
            for i in range(3):
                p.setBrush(QColor(255, 255, 255, 30)); p.drawRoundedRect(QRectF(fm.left() + 62, fm.top() + 22 + i * 18, 40, 8), 3, 3)
            home = QPointF(fm.left() + 30, fm.top() + 44)
            f = QFont(FONT_UI); f.setPixelSize(8); p.setFont(f); p.setPen(QColor(255, 255, 255, 200))
            p.drawText(QRectF(home.x() - 26, home.y() + 16, 52, 12), Qt.AlignmentFlag.AlignCenter, "фото.jpg")
            target = QPointF(clock.center().x(), clock.center().y() + 2)
            drag = E((k - 0.08) / 0.27)
            # пунктирна стрілка «куди нести» — видно, поки файл не кинули
            if k < 0.38:
                path = QPainterPath(QPointF(home.x() + 10, home.y() - 12))
                path.quadTo(QPointF(home.x() + 10, target.y() + 6), QPointF(target.x() - 26, target.y() + 6))
                p.setPen(QPen(tint(QColor("#ffd60a"), 230), 2, Qt.PenStyle.DashLine, Qt.PenCapStyle.RoundCap)); p.setBrush(Qt.BrushStyle.NoBrush)
                p.drawPath(path)
                tip = QPointF(target.x() - 24, target.y() + 6)
                p.setPen(Qt.PenStyle.NoPen); p.setBrush(QColor("#ffd60a"))
                p.drawPolygon(QPolygonF([tip, QPointF(tip.x() - 8, tip.y() - 5), QPointF(tip.x() - 8, tip.y() + 5)]))
                # годинник пульсує — ціль
                pr = 3 + 3 * (0.5 + 0.5 * math.sin(t * 6)) + (4 if k > 0.3 else 0)
                p.setPen(QPen(QColor("#ffd60a"), 2)); p.setBrush(Qt.BrushStyle.NoBrush)
                p.drawRoundedRect(clock.adjusted(-pr, -pr, pr, pr), 8 + pr, 8 + pr)
            if k < 0.36:
                c = QPointF(home.x() + (target.x() - home.x()) * drag, home.y() + (target.y() + 4 - home.y()) * drag)
                file_icon(c, 1.4)
                cursor(QPointF(c.x() + 4, c.y() + 4))
            # блок «Надіслати» під годинником
            pop_k = E((k - 0.36) / 0.08) if k < 0.9 else E(1 - (k - 0.9) / 0.06)
            chip = None
            if k > 0.36 and pop_k > 0:
                pop = QRectF(clock.center().x() - 62, bar.bottom() + 4, 124, 66 * pop_k)
                p.setPen(QPen(QColor(255, 255, 255, 60), 1)); p.setBrush(QColor(26, 28, 36, 245)); p.drawRoundedRect(pop, 10, 10)
                if pop_k > 0.8:
                    f = QFont(FONT_UI); f.setPixelSize(9); f.setWeight(QFont.Weight.Bold); p.setFont(f); p.setPen(QColor(255, 255, 255, 210))
                    p.drawText(QRectF(pop.left(), pop.top() + 5, pop.width(), 11), Qt.AlignmentFlag.AlignCenter, "Надіслати фото.jpg")
                    chip = QRectF(pop.left() + 10, pop.top() + 24, pop.width() - 20, 30)
                    hot = 0.5 < k < 0.62
                    p.setPen(QPen(QColor("#ffd60a"), 2) if hot else Qt.PenStyle.NoPen)
                    p.setBrush(tint(a, 230 if hot else 110)); p.drawRoundedRect(chip, 15, 15)
                    p.setPen(Qt.PenStyle.NoPen); p.setBrush(QColor("#ff9fc8")); p.drawEllipse(QPointF(chip.left() + 15, chip.center().y()), 10, 10)
                    f = QFont(FONT_UI); f.setPixelSize(10); f.setWeight(QFont.Weight.DemiBold); p.setFont(f); p.setPen(QColor(255, 255, 255))
                    p.drawText(chip.adjusted(31, 0, 0, 0), Qt.AlignmentFlag.AlignVCenter, "Мій телефон")
            if chip is not None and 0.44 < k < 0.64:
                q = E((k - 0.44) / 0.08)
                c0 = QPointF(target.x() + 4, target.y() + 6); c1 = QPointF(chip.center().x() + 10, chip.center().y() + 2)
                cursor(QPointF(c0.x() + (c1.x() - c0.x()) * q, c0.y() + (c1.y() - c0.y()) * q))
            if 0.62 < k < 0.8:
                src = QPointF(clock.center().x(), bar.bottom() + 40)
                file_icon(fly(src, QPointF(ps.center().x(), ps.center().y()), (k - 0.62) / 0.18), 1.4)
            if k >= 0.8:
                al = min(1.0, (k - 0.8) / 0.05)
                toast(QRectF(ps.left() + 3, ps.top() + 14, ps.width() - 6, 18), "фото.jpg ✓", al)
                check(QPointF(ps.center().x(), ps.center().y() + 10), 14, al)
            # підказки-кроки
            callout(QPointF(fm.left(), fm.bottom() + 16), 1, "візьміть файл", 1.0 if k < 0.36 else 0.35)
            if k < 0.38:
                callout(QPointF(clock.right() + 12, clock.center().y() + 20), 2, "несіть на годинник", 1.0 if k > 0.04 else 0.4)
            if 0.42 < k < 0.8:
                callout(QPointF(clock.center().x() - 62, bar.bottom() + 88), 3, "натисніть на телефон", 1.0 if k < 0.64 else 0.4)
        elif m == "link":
            k = (t % 4.2) / 4.2
            ab = QRectF(ps.left() + 5, ps.top() + 14, ps.width() - 10, 11)
            p.setPen(Qt.PenStyle.NoPen); p.setBrush(tint(ink, 40)); p.drawRoundedRect(ab, 5.5, 5.5)
            f = QFont(FONT_UI); f.setPixelSize(7); p.setFont(f); p.setPen(QColor(T["text2"]))
            p.drawText(ab, Qt.AlignmentFlag.AlignCenter, "youtu.be/…")
            for i in range(4):
                p.setPen(Qt.PenStyle.NoPen); p.setBrush(tint(ink, 28)); p.drawRoundedRect(QRectF(ps.left() + 6, ab.bottom() + 6 + i * 16, ps.width() - 12, 11), 3, 3)
            A = QPointF(ab.center().x(), ab.center().y()); B = QPointF(scr.center().x(), scr.center().y())
            if 0.18 < k < 0.5:
                c = fly(A, B, (k - 0.18) / 0.32)
                chip = QRectF(c.x() - 26, c.y() - 7, 52, 14)
                p.setPen(Qt.PenStyle.NoPen); p.setBrush(a); p.drawRoundedRect(chip, 7, 7)
                p.setPen(QColor(255, 255, 255)); p.drawText(chip, Qt.AlignmentFlag.AlignCenter, "посилання")
            if k >= 0.5:
                g_ = E((k - 0.5) / 0.15)
                ww, wh = 40 + (lw - 30 - 40) * g_, 26 + (lh - 30 - 26) * g_
                br = QRectF(scr.center().x() - ww / 2, scr.center().y() + 6 - wh / 2, ww, wh)
                p.setPen(QPen(QColor(255, 255, 255, 60), 1)); p.setBrush(QColor(245, 245, 248)); p.drawRoundedRect(br, 5, 5)
                p.setPen(Qt.PenStyle.NoPen); p.setBrush(QColor(220, 222, 228)); p.drawRoundedRect(QRectF(br.left(), br.top(), br.width(), 12), 5, 5)
                if g_ > 0.9:
                    p.setBrush(QColor(255, 255, 255)); p.drawRoundedRect(QRectF(br.left() + 20, br.top() + 2.5, br.width() - 40, 7), 3.5, 3.5)
                    p.setBrush(QColor(255, 0, 51, 210)); p.drawRoundedRect(QRectF(br.center().x() - 34, br.top() + 22, 68, 42), 4, 4)
                    p.setBrush(QColor(255, 255, 255))
                    p.drawPolygon(QPolygonF([QPointF(br.center().x() - 6, br.top() + 36), QPointF(br.center().x() - 6, br.top() + 50),
                                             QPointF(br.center().x() + 7, br.top() + 43)]))
        f = QFont(FONT_UI); f.setPixelSize(11); p.setFont(f); p.setPen(QColor(T["text2"]))
        p.drawText(QRectF(8, 18 + lh + 24, W - 16, 30), Qt.AlignmentFlag.AlignCenter | Qt.TextFlag.TextWordWrap, self.MODES.get(m, ""))




__all__ = [n for n in dir() if not n.startswith('__')]  # реекспорт усього (і _приватних) наступним модулям
