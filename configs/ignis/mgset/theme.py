"""mgOS Налаштування — палітри DARK/LIGHT, QSS, малювання, гліфи G.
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


# ==========================================
# 0. ТЕМА «macOS 26» (Liquid Glass): токени кольорів
# ==========================================
DARK = dict(win=QColor(30, 30, 32, 238), sidebar=QColor(52, 52, 56, 170), side_border=QColor(255, 255, 255, 22),
            card=QColor(44, 44, 47), card_border=QColor(255, 255, 255, 14), sep=QColor(255, 255, 255, 22),
            text="#f5f5f7", text2="#98989f", ctrl=QColor(118, 118, 128, 70), seg_sel=QColor(99, 99, 102),
            hover=QColor(255, 255, 255, 14), field=QColor(118, 118, 128, 50), win_border=QColor(255, 255, 255, 30),
            knob_shadow=QColor(0, 0, 0, 90), track_off=QColor(120, 120, 128, 90))
LIGHT = dict(win=QColor(246, 246, 248, 242), sidebar=QColor(255, 255, 255, 150), side_border=QColor(0, 0, 0, 18),
             card=QColor(255, 255, 255), card_border=QColor(0, 0, 0, 16), sep=QColor(0, 0, 0, 22),
             text="#1d1d1f", text2="#86868b", ctrl=QColor(118, 118, 128, 36), seg_sel=QColor(255, 255, 255),
             hover=QColor(0, 0, 0, 10), field=QColor(0, 0, 0, 16), win_border=QColor(0, 0, 0, 34),
             knob_shadow=QColor(0, 0, 0, 55), track_off=QColor(120, 120, 128, 52))
T = dict(DARK)
ACCENT = ["#0a84ff"]
FONT_UI = "Inter"
ICON_FONT = "JetBrainsMono Nerd Font"


def accent():
    return QColor(ACCENT[0])


def text2_aa():
    """Другорядний текст з контрастом WCAG AA (у світлій темі #86868b на білому — лише 3.6:1)."""
    return T["text2"] if T["text"] == DARK["text"] else "#6e6e73"


def tint(c, a):
    c = QColor(c)
    c.setAlpha(a)
    return c


def build_qss():
    t = T
    a = ACCENT[0]
    return f"""
    QWidget {{ font-family: "{FONT_UI}"; color: {t['text']}; font-size: 13px; }}
    QLabel {{ background: transparent; }}
    QLabel[role="h1"] {{ font-size: 15px; font-weight: 700; }}
    QLabel[role="hero"] {{ font-size: 21px; font-weight: 700; }}
    QLabel[role="herodesc"] {{ font-size: 12px; color: {t['text2']}; }}
    QLabel[role="row"] {{ font-size: 13px; }}
    QLabel[role="desc"] {{ font-size: 11px; color: {t['text2']}; }}
    QLabel[role="value"] {{ font-size: 12px; color: {t['text2']}; }}
    QLabel[role="section"] {{ font-size: 13px; font-weight: 700; padding-left: 6px; }}
    QLabel[role="side"] {{ font-size: 13px; }}
    QLabel[role="sidegroup"] {{ font-size: 11px; font-weight: 700; color: {t['text2']}; padding-left: 10px; }}
    QLabel[role="chev"] {{ font-family: "{ICON_FONT}"; font-size: 13px; color: {t['text2']}; }}
    QLabel[role="tick"] {{ font-size: 10px; color: {t['text2']}; }}
    QLabel[role="s_title"] {{ font-size: 24px; font-weight: 700; }}
    QLabel[role="s_head"] {{ font-size: 19px; font-weight: 700; }}
    QLabel[role="s_body"] {{ font-size: 16px; }}
    QLabel[role="s_row"] {{ font-size: 16px; font-weight: 600; }}
    QLabel[role="s_desc"] {{ font-size: 14px; color: {text2_aa()}; }}
    QLabel[role="s_mono"] {{ font-size: 13px; color: {text2_aa()}; }}
    QScrollArea, QScrollArea > QWidget > QWidget {{ background: transparent; border: none; }}
    QScrollBar:vertical {{ width: 9px; background: transparent; margin: 3px 2px; }}
    QScrollBar::handle:vertical {{ background: {tint(t['text'], 60).name(QColor.NameFormat.HexArgb)}; border-radius: 3px; min-height: 30px; }}
    QScrollBar::add-line, QScrollBar::sub-line, QScrollBar::add-page, QScrollBar::sub-page {{ height: 0; background: none; }}
    QLineEdit {{ background: {t['field'].name(QColor.NameFormat.HexArgb)}; border: 1px solid transparent; border-radius: 8px;
                 padding: 5px 9px; font-size: 13px; selection-background-color: {a}; }}
    QLineEdit:focus {{ border: 1px solid {a}; }}
    QLineEdit#search {{ padding-left: 28px; border-radius: 9px; }}
    QListView#wp {{ background: transparent; border: none; outline: none; color: {t['text']}; }}
    QListView#wp::item {{ padding: 6px; border-radius: 12px; }}
    QListView#wp::item:selected, QListView#wp::item:hover {{ background: {tint(a, 60).name(QColor.NameFormat.HexArgb)}; }}
    QMenu {{ background: {t['card'].name()}; border: 1px solid {t['card_border'].name(QColor.NameFormat.HexArgb)}; border-radius: 10px; padding: 5px; }}
    QMenu::item {{ padding: 5px 22px 5px 22px; border-radius: 6px; color: {t['text']}; }}
    QMenu::item:selected {{ background: {a}; color: white; }}
    QMenu::separator {{ height: 1px; background: {t['sep'].name(QColor.NameFormat.HexArgb)}; margin: 4px 8px; }}
    QToolTip {{ background: {t['card'].name()}; color: {t['text']}; border: 1px solid {t['card_border'].name(QColor.NameFormat.HexArgb)}; border-radius: 6px; padding: 4px 8px; }}
    QDialog {{ background: {'#2a2a2d' if T is not LIGHT and T['text'] == DARK['text'] else '#f5f5f7'}; }}
    """


def apply_palette():
    """Палітра Qt під тему: стандартні діалоги (вибір кольору, файлів) не лишаються білими з білим текстом."""
    from PyQt6.QtGui import QPalette
    app = QApplication.instance()
    app.setStyle("Fusion")
    dark = T["text"] == DARK["text"]
    pal = QPalette()
    bg, base, txt = (QColor(36, 36, 40), QColor(28, 28, 31), QColor(T["text"])) if dark else \
                    (QColor(246, 246, 248), QColor(255, 255, 255), QColor(T["text"]))
    R = QPalette.ColorRole
    for role, c in ((R.Window, bg), (R.Base, base), (R.AlternateBase, bg.lighter(110) if dark else bg.darker(103)),
                    (R.Button, bg.lighter(118) if dark else QColor(255, 255, 255)), (R.WindowText, txt), (R.Text, txt),
                    (R.ButtonText, txt), (R.ToolTipBase, bg), (R.ToolTipText, txt), (R.PlaceholderText, QColor(T["text2"])),
                    (R.Highlight, accent()), (R.HighlightedText, QColor("white")), (R.BrightText, QColor("white")),
                    (R.Link, accent())):
        pal.setColor(role, c)
    pal.setColor(QPalette.ColorGroup.Disabled, R.Text, QColor(T["text2"]))
    pal.setColor(QPalette.ColorGroup.Disabled, R.ButtonText, QColor(T["text2"]))
    app.setPalette(pal)


def pick_image_file(parent, title):
    """Системний вибір файлу (GTK4 через zenity — темна тема, як у всій системі); запасний — Qt-діалог."""
    try:
        r = subprocess.run(["zenity", "--file-selection", f"--title={title}", f"--filename={Path.home()}/Pictures/",
                            "--file-filter=Зображення | *.png *.jpg *.jpeg *.webp *.PNG *.JPG *.JPEG",
                            "--file-filter=Усі файли | *"], capture_output=True, text=True,
                           # без порталу: інакше діалог малює xdg-desktop-portal-gtk (GTK3, світлий Adwaita);
                           # власний діалог GTK4/libadwaita слідує темній темі системи
                           env=dict(os.environ, GDK_DEBUG="no-portals"))
        if r.returncode == 0 and r.stdout.strip():
            return r.stdout.strip()
        if r.returncode in (0, 1):   # 1 — користувач натиснув «Скасувати»
            return ""
    except FileNotFoundError:
        pass
    path, _ = QFileDialog.getOpenFileName(parent, title, str(Path.home()), "Images (*.png *.jpg *.jpeg *.webp)")
    return path


def rounded(p, rect, r):
    path = QPainterPath()
    path.addRoundedRect(QRectF(rect), r, r)
    return path


def draw_squircle_icon(p, rect, glyph, color, glyph_px=None):
    """Кольорова «сквіркл»-іконка як у сайдбарі System Settings (білий гліф на градієнті)."""
    rect = QRectF(rect)
    r = rect.width() * 0.26
    c = QColor(color)
    g = QLinearGradient(rect.topLeft(), rect.bottomLeft())
    g.setColorAt(0, c.lighter(122))
    g.setColorAt(1, c.darker(108))
    p.setPen(Qt.PenStyle.NoPen)
    p.setBrush(QBrush(g))
    p.drawPath(rounded(p, rect, r))
    p.setPen(QPen(QColor(255, 255, 255, 40), 0.8))
    p.setBrush(Qt.BrushStyle.NoBrush)
    p.drawPath(rounded(p, rect.adjusted(0.4, 0.4, -0.4, -0.4), r))
    f = QFont(ICON_FONT)
    f.setPixelSize(int(glyph_px or rect.width() * 0.62))
    p.setFont(f)
    p.setPen(QColor("white"))
    p.drawText(rect, Qt.AlignmentFlag.AlignCenter, glyph)


# Гліфи Nerd Font (Material Design Icons)
G = dict(wifi="\U000F05A9", bt="\U000F00AF", palette="\U000F03D8", image="\U000F02E9", monitor="\U000F0379",
         sound="\U000F057E", cog="\U000F0493", search="\U000F0349", panels="\U000F056E", battery="\U000F0079",
         touch="\U000F0741", dock="\U000F10A9", account="\U000F0004", keyboard="\U000F030C", bell="\U000F009A",
         info="\U000F02FC", power="\U000F0425", update="\U000F06B0", shield="\U000F0498", chev="\U000F0142",
         left="\U000F0141", right="\U000F0142", laptop="\U000F0322")




__all__ = [n for n in dir() if not n.startswith('__')]  # реекспорт усього (і _приватних) наступним модулям
