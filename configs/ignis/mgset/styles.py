"""mgOS Налаштування — PIXEL_STYLES / PIXEL_STYLES_WP — реєстр піксельних стилів (правлять агенти: лише додаванням у кінець).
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
from mgset.widgets import *  # noqa: F401,F403


# Стилі піксельних шапок (SYSui/src/pixel_waves.h: about, блок годинника)
# Піксельні шпалери: ті самі стилі + «Чорна діра» (лінзує курсор і вікна; для маленьких шапок віджетів не годиться)
PIXEL_STYLES_WP = None  # заповнюється нижче
PIXEL_STYLES = [("waves", "Хвилі"), ("aurora", "Аврора"), ("horizon", "Захід сонця"), ("virus", "Вірус"), ("eq", "Еквалайзер"), ("rain", "Піксельний дощ"), ("life", "Гра «Життя»"),
                ("lava", "Плазма-лампа"), ("abyss", "Біолюмінесценція"), ("skyline", "Skyline")]
PIXEL_STYLES_WP = PIXEL_STYLES + [
    ("blackhole", "Чорна діра"), ("neoncity", "Неонове місто"), ("rooftop", "Дах"),
    ("vortex", "Гіперпростір"), ("synthwave", "Ретровейв"),
    ("crystal", "Кристали"), ("attractor", "Дивний атрактор"), ("tower", "Вежа"),
    ("riftportal", "Розлом"), ("voidfield", "Зоряна безодня"), ("torus", "Бублик"), ("knot", "Вузол"),
    ("clouds", "Хмари")]



__all__ = [n for n in dir() if not n.startswith('__')]  # реекспорт усього (і _приватних) наступним модулям
