"""Налаштування mgOS. Код поділено на модулі mgset/ (#141, AUDIT_BIGFILES §1.2):
  theme, widgets, styles (PIXEL_STYLES_WP), backend, input_dev, pickers, previews, cards, wallpapers, nav,
  pages_net/look/input/system/misc (mixin-и сторінок), core (MeguminSettings).
Публічний інтерфейс незмінний: `import settings` / `from settings import ...` бачить усі імена."""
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
from mgset.core import *  # noqa: F401,F403


def pick_ui_font():
    fams = set(QFontDatabase.families())
    for f in ("SF Pro Text", "SF Pro Display", "Inter", "Noto Sans"):
        if f in fams:
            return f
    return QApplication.font().family()


def headless_apply(keys):
    """settings.py --apply ключ… — застосувати збережені в settings.json значення без вікна
    (привітання mgOS пише settings.json і просить застосувати). Той самий код, що й у вікні."""
    cfg = Path.home() / ".config" / "megumin-os" / "settings.json"
    try: data = json.loads(cfg.read_text())
    except Exception: data = {}
    DN = subprocess.DEVNULL
    for key in keys:
        v = data.get(key)
        try:
            if key == "hyprland_blur":
                subprocess.run(["hyprctl", "keyword", "decoration:blur:enabled", str(bool(v)).lower()], stdout=DN, stderr=DN)
                write_blur_conf(data)
            elif key in ("sounds_enabled", "sound_theme", "sounds_input"):
                on = bool(data.get("sounds_enabled", True)); th = data.get("sound_theme", "mgos") or "mgos"
                for c in (["gsettings", "set", "org.gnome.desktop.sound", "event-sounds", "true" if on else "false"],
                          ["gsettings", "set", "org.gnome.desktop.sound", "theme-name", th],
                          ["gsettings", "set", "org.gnome.desktop.sound", "input-feedback-sounds",
                           "true" if on and data.get("sounds_input", False) else "false"]):
                    subprocess.run(c, stdout=DN, stderr=DN)
                set_gtk_ini("gtk-enable-event-sounds", 1 if on else 0)
                set_gtk_ini("gtk-sound-theme-name", th)
            elif key == "power_profile" and v:
                subprocess.run(["powerprofilesctl", "set", v], stdout=DN, stderr=DN)
            elif key.startswith(("tp_", "kb_", "ms_", "mm_")):   # тачпад/жести → touchpad-user.conf + hyprctl
                TouchpadBackend(data).apply()
            elif key in ("ui_font", "ui_font_size"):
                fam = data.get("ui_font") or "Inter"; size = int(data.get("ui_font_size") or 11)
                subprocess.run(["gsettings", "set", "org.gnome.desktop.interface", "font-name", f"{fam} {size}"], stdout=DN, stderr=DN)
                set_gtk_ini("gtk-font-name", f"{fam} {size}")
        except Exception as e:
            print(f"--apply {key}: {e}", file=sys.stderr)


if __name__ == '__main__':
    if len(sys.argv) > 2 and sys.argv[1] == "--apply":
        headless_apply(sys.argv[2:])
        sys.exit(0)
    app = QApplication(sys.argv)
    app.setDesktopFileName("megumin-settings.desktop")
    app.setApplicationName("megumin-settings")
    FONT_UI = pick_ui_font()
    for _m in list(sys.modules.values()):   # у кожному модулі mgset своя копія імені FONT_UI — оновити всі
        if getattr(_m, "__name__", "").startswith("mgset.") and hasattr(_m, "FONT_UI"): _m.FONT_UI = FONT_UI
    ex = MeguminSettings()
    # settings.py --page trackpad | --page 6  — відкрити одразу на потрібній сторінці
    if "--page" in sys.argv:
        try: ex.open_page(sys.argv[sys.argv.index("--page") + 1])
        except IndexError: pass
    ex.show()
    # Живе оновлення: змінився код «Налаштувань» (або pixel_waves.h/welcome — ні, лише цей файл) → перезапуск у тій самій сторінці.
    try:
        from PyQt6.QtCore import QFileSystemWatcher
        _src = os.path.abspath(__file__)
        _srcs = [_src] + sorted(glob.glob(os.path.join(os.path.dirname(_src), "mgset", "*.py")))
        _w = QFileSystemWatcher(_srcs); _t = QTimer(); _t.setSingleShot(True)
        def _reload():
            for _f in _srcs:
                try: compile(open(_f, encoding='utf-8').read(), _f, 'exec')   # напівготовий файл — не перезапускаємось
                except Exception: return
            pid = [pg[0] for pg in PAGES][ex.pages.currentIndex()] if 0 <= ex.pages.currentIndex() < len(PAGES) else None
            args = [a for a in sys.argv[1:] if a != "--page"]
            if "--page" in sys.argv:
                i = sys.argv.index("--page"); args = sys.argv[1:i] + sys.argv[i + 2:]
            os.execv(sys.executable, [sys.executable, _src] + args + (["--page", pid] if pid else []))
        _t.timeout.connect(_reload)
        def _changed(_):
            for _f in _srcs:
                if _f not in _w.files() and os.path.exists(_f): _w.addPath(_f)   # редактори замінюють файл — підписуємось знову
            _t.start(500)
        _w.fileChanged.connect(_changed)
    except Exception as e:
        print(f"live-reload: {e}", file=sys.stderr)
    sys.exit(app.exec())
