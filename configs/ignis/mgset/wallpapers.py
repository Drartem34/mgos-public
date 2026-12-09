"""mgOS Налаштування — шпалери: Thumbnail, моделі, делегат, AvatarPicker, ImageCropper.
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
from mgset.cards import *  # noqa: F401,F403


# ==========================================
# 3. МІНІАТЮРИ ШПАЛЕР (lazy load)
# ==========================================

class WorkerSignals(QObject):
    thumb_ready = pyqtSignal(int, str) # row_index, thumb_path

WIDE_W, WIDE_H = 400, 250   # мініатюри шпалер 16:10 (обрізані по центру, без сплющення)


def thumb_name(path, wide):
    return hashlib.md5((path + ("|wide" if wide else "")).encode()).hexdigest() + ".png"


class ThumbnailWorker(QRunnable):
    def __init__(self, index, original_path, wide=False):
        super().__init__()
        self.index = index
        self.original_path = original_path
        self.wide = wide
        self.signals = WorkerSignals()
        self.cache_dir = os.path.expanduser("~/.cache/ignis/wallpaper_thumbs")
        os.makedirs(self.cache_dir, exist_ok=True)

    def run(self):
        thumb_path = os.path.join(self.cache_dir, thumb_name(self.original_path, self.wide))
        if self.wide:
            self.run_wide(thumb_path)
        else:
            self.run_square(thumb_path)
        self.signals.thumb_ready.emit(self.index, thumb_path)

    def _source(self):
        source_path = self.original_path
        if os.path.isdir(self.original_path):
            h = time.localtime().tm_hour
            per = "morning" if 6 <= h < 12 else "day" if 12 <= h < 18 else "evening" if 18 <= h < 22 else "night"
            for name in (per, "day"):
                for ext in ['jpg', 'png', 'jpeg', 'webp', 'mp4', 'webm', 'gif']:
                    p = os.path.join(self.original_path, f"{name}.{ext}")
                    if os.path.exists(p):
                        return p
        return source_path

    def run_wide(self, thumb_path):
        if os.path.exists(thumb_path):
            return
        src = self._source()
        if src.lower().split('.')[-1] in ('mp4', 'webm', 'gif', 'mkv', 'mov'):
            vf = f"scale={WIDE_W}:{WIDE_H}:force_original_aspect_ratio=increase,crop={WIDE_W}:{WIDE_H}"
            subprocess.run(["ffmpeg", "-loglevel", "error", "-ss", "1", "-i", src, "-frames:v", "1", "-vf", vf, thumb_path, "-y"],
                           stderr=subprocess.DEVNULL, stdout=subprocess.DEVNULL)
            if not os.path.exists(thumb_path):   # ролик коротший за 1 с
                subprocess.run(["ffmpeg", "-loglevel", "error", "-i", src, "-frames:v", "1", "-vf", vf, thumb_path, "-y"],
                               stderr=subprocess.DEVNULL, stdout=subprocess.DEVNULL)
            return
        img = QImage(src)
        if img.isNull():
            return
        img = img.scaled(WIDE_W, WIDE_H, Qt.AspectRatioMode.KeepAspectRatioByExpanding, Qt.TransformationMode.SmoothTransformation)
        img.copy((img.width() - WIDE_W) // 2, (img.height() - WIDE_H) // 2, WIDE_W, WIDE_H).save(thumb_path, "PNG")

    def run_square(self, thumb_path):
        if not os.path.exists(thumb_path):
            source_path = self.original_path
            if os.path.isdir(self.original_path):
                for ext in ['jpg', 'png', 'jpeg', 'webp', 'mp4', 'gif']:
                    p = os.path.join(self.original_path, f"day.{ext}")
                    if os.path.exists(p):
                        source_path = p
                        break
            
            ext = source_path.lower().split('.')[-1]
            if ext in ['mp4', 'webm', 'gif']:
                subprocess.run(f"ffmpeg -i '{source_path}' -ss 00:00:00.000 -vframes 1 -s 300x300 '{thumb_path}' -y", shell=True, stderr=subprocess.DEVNULL, stdout=subprocess.DEVNULL)
            else:
                # QImage безпечний для фонових потоків, на відміну від QPixmap
                img = QImage(source_path)
                if not img.isNull():
                    img.scaled(300, 300, Qt.AspectRatioMode.KeepAspectRatioByExpanding, Qt.TransformationMode.SmoothTransformation).save(thumb_path, "PNG")


class WallpaperModel(QAbstractListModel):
    wide = False

    def __init__(self, items):
        super().__init__()
        self.items = items
        self.thumbnails = {}
        self.loading = set()
        self.pool = QThreadPool.globalInstance()
        self.fallback_icon = QIcon.fromTheme("image-loading")

    def rowCount(self, parent=QModelIndex()):
        return len(self.items)

    def data(self, index, role=Qt.ItemDataRole.DisplayRole):
        if not index.isValid(): return None
        row = index.row()
        path = self.items[row]

        if role == Qt.ItemDataRole.DisplayRole:
            return os.path.basename(path)
            
        elif role == Qt.ItemDataRole.DecorationRole:
            if row in self.thumbnails:
                return self.thumbnails[row]
            
            if row not in self.loading:
                self.loading.add(row)
                worker = ThumbnailWorker(row, path, self.wide)
                worker.signals.thumb_ready.connect(self.on_thumb_ready)
                self.pool.start(worker)
                
            return self.fallback_icon
        return None

    def on_thumb_ready(self, row, thumb_path):
        # після зміни теки старі фонові завдання ще завершуються — не чіпляємо чужу мініатюру
        if row >= len(self.items) or os.path.basename(thumb_path) != thumb_name(self.items[row], self.wide):
            return
        if os.path.exists(thumb_path):
            self.thumbnails[row] = QIcon(thumb_path)
            idx = self.index(row, 0)
            self.dataChanged.emit(idx, idx, [Qt.ItemDataRole.DecorationRole])

    def update_items(self, new_items):
        self.beginResetModel()
        self.items = new_items
        self.thumbnails.clear()
        self.loading.clear()
        self.endResetModel()


class PhotoModel(WallpaperModel):
    """Вміст теки для вибору фото: спершу теки (з підписом), потім фото (мініатюри, без підпису)."""
    def __init__(self, items):
        super().__init__(items)
        self.folder_icon = QIcon.fromTheme("folder")
        if self.folder_icon.isNull():   # тема іконок без «folder» — малюємо свою (гліф теки у стилі macOS)
            pm = QPixmap(128, 88); pm.fill(Qt.GlobalColor.transparent)
            p = QPainter(pm); p.setRenderHint(QPainter.RenderHint.Antialiasing)
            f = QFont(ICON_FONT); f.setPixelSize(84); p.setFont(f); p.setPen(QColor("#5ac8fa"))
            p.drawText(QRectF(0, 0, 128, 88), Qt.AlignmentFlag.AlignCenter, "\U000F024B")
            p.end()
            self.folder_icon = QIcon(pm)

    def data(self, index, role=Qt.ItemDataRole.DisplayRole):
        if not index.isValid(): return None
        path = self.items[index.row()]
        is_dir = os.path.isdir(path)
        if role == Qt.ItemDataRole.DisplayRole:
            return os.path.basename(path) if is_dir else None
        if role == Qt.ItemDataRole.ToolTipRole:
            return os.path.basename(path)
        if role == Qt.ItemDataRole.DecorationRole and is_dir:
            return self.folder_icon
        return super().data(index, role)


class WallGridModel(WallpaperModel):
    """Шпалери в «Налаштуваннях»: широкі мініатюри, назва — у підказці."""
    wide = True

    def data(self, index, role=Qt.ItemDataRole.DisplayRole):
        if not index.isValid(): return None
        if role == Qt.ItemDataRole.DisplayRole: return None
        if role == Qt.ItemDataRole.ToolTipRole:
            n = os.path.basename(self.items[index.row()])
            return n.rsplit(".", 1)[0] if "." in n else n
        if role == Qt.ItemDataRole.UserRole: return self.items[index.row()]
        if role == Qt.ItemDataRole.DecorationRole and index.row() not in self.thumbnails:
            super().data(index, role)   # запускає фонову генерацію
            return None
        return super().data(index, role)


class WallpaperDelegate(QStyledItemDelegate):
    """Картка шпалер у стилі macOS 26: заокруглена мініатюра, кільце акценту на поточних,
    тонка рамка при наведенні, значок «відео» / «динамічні»."""
    CELL = QSize(198, 132)

    def __init__(self, owner):
        super().__init__(owner)
        self.owner = owner
        self.badge_font = QFont(ICON_FONT); self.badge_font.setPixelSize(13)

    def sizeHint(self, option, index):
        return self.CELL

    def paint(self, p, option, index):
        p.save()
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        p.setRenderHint(QPainter.RenderHint.SmoothPixmapTransform)
        path_str = index.data(Qt.ItemDataRole.UserRole) or ""
        r = QRectF(option.rect).adjusted(7, 7, -7, -7)
        hover = bool(option.state & QStyle.StateFlag.State_MouseOver)
        current = path_str == self.owner.current_wallpaper
        clip = QPainterPath(); clip.addRoundedRect(r, 12, 12)
        icon = index.data(Qt.ItemDataRole.DecorationRole)
        if isinstance(icon, QIcon) and not icon.isNull():
            pm = icon.pixmap(QSize(WIDE_W, WIDE_H))
            p.setClipPath(clip)
            src = QRectF(pm.rect())
            # cover: обрізаємо під пропорції картки
            ar, sr = r.width() / r.height(), src.width() / max(1, src.height())
            if sr > ar:
                w = src.height() * ar; src = QRectF(src.x() + (src.width() - w) / 2, src.y(), w, src.height())
            else:
                h = src.width() / ar; src = QRectF(src.x(), src.y() + (src.height() - h) / 2, src.width(), h)
            p.drawPixmap(r, pm, src)
            p.setClipping(False)
        else:
            p.setPen(Qt.PenStyle.NoPen); p.setBrush(T["field"]); p.drawPath(clip)
        # тонкий внутрішній контур, як у macOS
        p.setBrush(Qt.BrushStyle.NoBrush)
        p.setPen(QPen(QColor(255, 255, 255, 34) if T["text"] == DARK["text"] else QColor(0, 0, 0, 30), 1))
        p.drawRoundedRect(r.adjusted(0.5, 0.5, -0.5, -0.5), 12, 12)
        # значок типу
        ext = path_str.lower().rsplit(".", 1)[-1] if "." in os.path.basename(path_str) else ""
        glyph = "\U000F040A" if ext in ("mp4", "webm", "gif", "mkv", "mov") else ("\U000F0150" if os.path.isdir(path_str) else "")
        if glyph:
            b = QRectF(r.left() + 7, r.top() + 7, 24, 20)
            p.setPen(Qt.PenStyle.NoPen); p.setBrush(QColor(0, 0, 0, 120)); p.drawRoundedRect(b, 10, 10)
            p.setFont(self.badge_font); p.setPen(QColor(255, 255, 255, 235))
            p.drawText(b, Qt.AlignmentFlag.AlignCenter, glyph)
        if current:
            p.setPen(QPen(QColor(ACCENT[0]), 3)); p.setBrush(Qt.BrushStyle.NoBrush)
            p.drawRoundedRect(r.adjusted(-3.5, -3.5, 3.5, 3.5), 15, 15)
            c = QRectF(r.right() - 27, r.bottom() - 27, 20, 20)
            p.setPen(QPen(QColor(255, 255, 255), 1.5)); p.setBrush(QColor(ACCENT[0])); p.drawEllipse(c)
            p.setFont(self.badge_font); p.setPen(QColor(255, 255, 255))
            p.drawText(c, Qt.AlignmentFlag.AlignCenter, "\U000F012C")
        elif hover:
            p.setPen(QPen(QColor(T["text2"]), 2)); p.setBrush(Qt.BrushStyle.NoBrush)
            p.drawRoundedRect(r.adjusted(-3, -3, 3, 3), 15, 15)
        p.restore()


class AvatarPicker(QDialog):
    """Провідник для вибору фото з будь-якого місця на ПК — з мініатюрами (системний GTK-діалог прев'ю не має)
    і круглим прев'ю аватарки. Теки відкриваються подвійним кліком; не блокує програму."""
    EXT = ('png', 'jpg', 'jpeg', 'webp', 'bmp', 'gif')

    def __init__(self, parent=None):
        super().__init__(parent)
        self.setWindowTitle("Вибрати фото")
        self.resize(940, 600)
        self.chosen, self.cwd, self.back = "", "", []
        root = QHBoxLayout(self)
        root.setContentsMargins(12, 12, 12, 12)
        root.setSpacing(12)

        side = QVBoxLayout(); side.setSpacing(2)
        t = QLabel("Місця"); t.setProperty("role", "sidegroup"); side.addWidget(t)
        self.places = []
        home = Path.home()
        places = [("Домівка", "\U000F02DC", "#8e8e93", home), ("Зображення", G["image"], "#32ade6", home / "Pictures"),
                  ("Завантаження", "\U000F01DA", "#0a84ff", home / "Downloads"), ("Робочий стіл", G["monitor"], "#8e8e93", home / "Desktop"),
                  ("Документи", "\U000F0219", "#ff9f0a", home / "Documents"), ("Диск /", "\U000F02CA", "#636366", Path("/"))]
        for base in (Path("/run/media") / os.environ.get("USER", ""), Path("/mnt"), Path("/media")):
            try:
                for d in sorted(base.iterdir()):
                    if d.is_dir() and os.access(d, os.R_OK): places.append((d.name, "\U000F02CA", "#30d158", d))
            except Exception:
                pass
        for name, glyph, color, path in places:
            if not path.is_dir(): continue
            it = SidebarItem(len(self.places), glyph, color, name)
            it.clicked.connect(self.open_place)
            self.places.append((it, str(path)))
            side.addWidget(it)
        side.addStretch()
        sw = QWidget(); sw.setLayout(side); sw.setFixedWidth(200)
        root.addWidget(sw)

        mid = QVBoxLayout(); mid.setSpacing(6)
        bar = QHBoxLayout(); bar.setSpacing(2)
        self.back_btn = NavButton(G["left"], self.go_back)
        self.up_btn = NavButton("\U000F005D", self.go_up)   # стрілка вгору
        self.path_lbl = QLabel(""); self.path_lbl.setProperty("role", "h1")
        self.count_lbl = QLabel(""); self.count_lbl.setProperty("role", "desc")
        bar.addWidget(self.back_btn); bar.addWidget(self.up_btn); bar.addSpacing(6)
        bar.addWidget(self.path_lbl, 1); bar.addWidget(self.count_lbl)
        mid.addLayout(bar)
        self.grid = QListView(); self.grid.setObjectName("wp")
        self.grid.setViewMode(QListView.ViewMode.IconMode)
        self.grid.setIconSize(QSize(128, 88)); self.grid.setGridSize(QSize(146, 128)); self.grid.setSpacing(4)
        self.grid.setResizeMode(QListView.ResizeMode.Adjust); self.grid.setUniformItemSizes(True)
        self.grid.setMovement(QListView.Movement.Static); self.grid.setWordWrap(True)
        self.grid.setTextElideMode(Qt.TextElideMode.ElideMiddle)
        self.model = PhotoModel([])
        self.grid.setModel(self.model)
        self.grid.selectionModel().currentChanged.connect(lambda cur, prev: self.select(cur))
        self.grid.doubleClicked.connect(self.activate)
        mid.addWidget(self.grid, 1)
        root.addLayout(mid, 1)

        right = QVBoxLayout(); right.setSpacing(10)
        self.preview = QLabel(); self.preview.setFixedSize(180, 180)
        self.preview.setAlignment(Qt.AlignmentFlag.AlignCenter)
        right.addSpacing(20); right.addWidget(self.preview, 0, Qt.AlignmentFlag.AlignHCenter)
        self.name_lbl = QLabel("Оберіть фото"); self.name_lbl.setProperty("role", "desc")
        self.name_lbl.setWordWrap(True); self.name_lbl.setAlignment(Qt.AlignmentFlag.AlignCenter)
        right.addWidget(self.name_lbl)
        right.addStretch()
        btns = QHBoxLayout()
        btns.addWidget(LinkButton("Скасувати", self.reject))
        self.ok_btn = QPushButton("Вибрати")
        self.ok_btn.setCursor(QCursor(Qt.CursorShape.PointingHandCursor))
        self.ok_btn.setStyleSheet(f"QPushButton {{ background: {ACCENT[0]}; color: white; border: none; border-radius: 13px; padding: 5px 16px; font-weight: 600; }}"
                                  "QPushButton:disabled { background: rgba(128,128,128,0.35); color: rgba(255,255,255,0.5); }")
        self.ok_btn.setEnabled(False)
        self.ok_btn.clicked.connect(self.accept_choice)
        btns.addWidget(self.ok_btn)
        right.addLayout(btns)
        rw = QWidget(); rw.setLayout(right); rw.setFixedWidth(210)
        root.addWidget(rw)
        self.draw_preview(None)
        start = home / "Pictures"
        self.open_folder(str(start if start.is_dir() else home), record=False)

    # ---- навігація ----
    def open_place(self, i):
        if 0 <= i < len(self.places): self.open_folder(self.places[i][1])

    def go_up(self):
        parent = os.path.dirname(self.cwd.rstrip("/")) or "/"
        if parent != self.cwd: self.open_folder(parent)

    def go_back(self):
        if self.back: self.open_folder(self.back.pop(), record=False)

    def activate(self, idx):
        if not idx.isValid(): return
        path = self.model.items[idx.row()]
        if os.path.isdir(path): self.open_folder(path)
        else: self.select(idx); self.accept_choice()

    def open_folder(self, path, record=True):
        try:
            names = sorted(os.listdir(path), key=str.lower)
        except Exception:
            self.count_lbl.setText("немає доступу")
            return
        if record and self.cwd and self.cwd != path: self.back.append(self.cwd)
        self.cwd = path
        dirs = [os.path.join(path, n) for n in names if not n.startswith(".") and os.path.isdir(os.path.join(path, n))]
        imgs = [os.path.join(path, n) for n in names if not n.startswith(".") and n.lower().rsplit(".", 1)[-1] in self.EXT
                and os.path.isfile(os.path.join(path, n))]
        self.model.update_items(dirs + imgs)
        self.grid.scrollToTop()
        shown = path.replace(str(Path.home()), "~", 1) if path.startswith(str(Path.home())) else path
        self.path_lbl.setText(shown)
        self.count_lbl.setText(f"{len(imgs)} фото" + (f" · {len(dirs)} тек" if dirs else ""))
        self.back_btn.setEnabled(bool(self.back)); self.up_btn.setEnabled(path != "/")
        self.back_btn.update(); self.up_btn.update()
        for it, p in self.places:
            it.selected = os.path.normpath(p) == os.path.normpath(path); it.update()
        self.chosen = ""; self.ok_btn.setEnabled(False); self.name_lbl.setText("Оберіть фото"); self.draw_preview(None)

    def select(self, idx):
        if not idx.isValid(): return
        path = self.model.items[idx.row()]
        if os.path.isdir(path):
            self.chosen = ""; self.ok_btn.setEnabled(False)
            self.name_lbl.setText(os.path.basename(path) + " — подвійний клік, щоб відкрити"); self.draw_preview(None)
            return
        self.chosen = path
        self.ok_btn.setEnabled(True)
        self.name_lbl.setText(os.path.basename(path))
        self.draw_preview(path)

    def draw_preview(self, path):
        S = 180
        img = QPixmap(S, S); img.fill(Qt.GlobalColor.transparent)
        p = QPainter(img)
        p.setRenderHint(QPainter.RenderHint.Antialiasing); p.setRenderHint(QPainter.RenderHint.SmoothPixmapTransform)
        circle = QPainterPath(); circle.addEllipse(QRectF(4, 4, S - 8, S - 8))
        src = QPixmap(path) if path else QPixmap()
        if not src.isNull():
            p.setClipPath(circle)
            sc = src.scaled(S, S, Qt.AspectRatioMode.KeepAspectRatioByExpanding, Qt.TransformationMode.SmoothTransformation)
            p.drawPixmap((S - sc.width()) // 2, (S - sc.height()) // 2, sc)
            p.setClipping(False)
        else:
            p.setPen(Qt.PenStyle.NoPen); p.setBrush(T["ctrl"]); p.drawPath(circle)
            f = QFont(ICON_FONT); f.setPixelSize(64); p.setFont(f); p.setPen(QColor(T["text2"]))
            p.drawText(QRectF(0, 0, S, S), Qt.AlignmentFlag.AlignCenter, G["account"])
        p.setPen(QPen(QColor(255, 255, 255, 150), 3)); p.setBrush(Qt.BrushStyle.NoBrush)
        p.drawEllipse(QRectF(5, 5, S - 10, S - 10))
        p.end()
        self.preview.setPixmap(img)

    def accept_choice(self):
        if self.chosen: self.accept()


# ==========================================
# 4. ВІКНО ОБРІЗАННЯ ФОТО (CROPPER)
# ==========================================

class ImageCropperDialog(QDialog):
    def __init__(self, image_path, accent_color, is_dark, parent=None):
        super().__init__(parent)
        self.setWindowTitle("Обрізати аватарку")
        self.setFixedSize(540, 600)
        
        bg_col = "#242424" if is_dark else "#F5F5F5"
        text_col = "white" if is_dark else "black"
        self.setStyleSheet(f"QDialog {{ background-color: {bg_col}; color: {text_col}; }}")
        
        layout = QVBoxLayout(self)
        
        lbl = QLabel("Натисни і тягни мишкою, щоб виділити квадрат:")
        lbl.setStyleSheet("font-weight: bold; font-size: 14px;")
        layout.addWidget(lbl)
        
        self.original_pixmap = QPixmap(image_path)
        self.display_pixmap = self.original_pixmap.scaled(500, 500, Qt.AspectRatioMode.KeepAspectRatio, Qt.TransformationMode.SmoothTransformation)
        
        self.image_label = QLabel()
        self.image_label.setPixmap(self.display_pixmap)
        self.image_label.setFixedSize(self.display_pixmap.size())
        
        img_layout = QHBoxLayout()
        img_layout.addStretch()
        img_layout.addWidget(self.image_label)
        img_layout.addStretch()
        layout.addLayout(img_layout)
        
        btn_layout = QHBoxLayout()
        btn_layout.addStretch()
        
        cancel_btn = QPushButton("Скасувати")
        save_btn = QPushButton("Зберегти")
        
        cancel_btn.setStyleSheet(f"QPushButton {{ background-color: rgba(100,100,100,0.3); color: {text_col}; border-radius: 8px; padding: 8px 16px; border: none; font-weight: bold; }}")
        save_btn.setStyleSheet(f"QPushButton {{ background-color: {accent_color}; color: white; border-radius: 8px; padding: 8px 16px; border: none; font-weight: bold; }}")
        cancel_btn.setCursor(QCursor(Qt.CursorShape.PointingHandCursor))
        save_btn.setCursor(QCursor(Qt.CursorShape.PointingHandCursor))
        
        btn_layout.addWidget(cancel_btn)
        btn_layout.addWidget(save_btn)
        layout.addLayout(btn_layout)
        
        cancel_btn.clicked.connect(self.reject)
        save_btn.clicked.connect(self.accept)
        
        # Логіка виділення
        self.rubberBand = QRubberBand(QRubberBand.Shape.Rectangle, self.image_label)
        s = min(self.display_pixmap.width(), self.display_pixmap.height())
        self.rubberBand.setGeometry((self.display_pixmap.width()-s)//2, (self.display_pixmap.height()-s)//2, s, s)
        self.rubberBand.show()
        
        self.origin = QPoint()
        self.dragging = False
        
        self.image_label.mousePressEvent = self.img_press
        self.image_label.mouseMoveEvent = self.img_move
        self.image_label.mouseReleaseEvent = self.img_release

    def img_press(self, event):
        self.origin = event.pos()
        self.rubberBand.setGeometry(QRect(self.origin, QSize()))
        self.dragging = True

    def img_move(self, event):
        if not self.dragging: return
        diff = event.pos() - self.origin
        side = min(abs(diff.x()), abs(diff.y()))
        x = self.origin.x() if diff.x() > 0 else self.origin.x() - side
        y = self.origin.y() if diff.y() > 0 else self.origin.y() - side
        rect = QRect(x, y, side, side).intersected(self.image_label.rect())
        self.rubberBand.setGeometry(rect)

    def img_release(self, event):
        self.dragging = False

    def get_cropped_image(self):
        rect = self.rubberBand.geometry()
        ratio_x = self.original_pixmap.width() / self.display_pixmap.width()
        ratio_y = self.original_pixmap.height() / self.display_pixmap.height()
        
        orig_rect = QRect(
            int(rect.x() * ratio_x), int(rect.y() * ratio_y),
            int(rect.width() * ratio_x), int(rect.height() * ratio_y)
        )
        return self.original_pixmap.copy(orig_rect).scaled(256, 256, Qt.AspectRatioMode.KeepAspectRatio, Qt.TransformationMode.SmoothTransformation)




__all__ = [n for n in dir() if not n.startswith('__')]  # реекспорт усього (і _приватних) наступним модулям
