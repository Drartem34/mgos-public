"""mgOS Налаштування — сторінки: профіль, Wi-Fi, Bluetooth, Mg Share.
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
from mgset.nav import *  # noqa: F401,F403


class PagesNetMixin:
    """Методи MeguminSettings: сторінки: профіль, Wi-Fi, Bluetooth, Mg Share."""

    # --- Профіль ---
    def create_profile_page(self):
        page, lay = self.page_base("profile")
        self.profile_card = ProfileCard(self.set_sddm_avatar)
        lay.addWidget(self.profile_card)
        self.page_words[self._building] += ["профіль", "аватар", "ім'я", "email", "обліковий запис"]
        info = profile_info()

        def field(key, val, ph, width=280):
            e = QLineEdit(val); e.setPlaceholderText(ph); e.setFixedWidth(width)
            def done(e=e, key=key):
                self.save_setting(key, e.text().strip())
                self.profile_card.reload(); self.account.reload()
            e.editingFinished.connect(done)
            return e

        self.section(lay, "Особисте")
        lay.addWidget(self.create_card([
            SettingRow("", "", "Ім'я", "Показується в Налаштуваннях і на картці профілю",
                       control=field("profile_name", info["name"], info["user"])),
            SettingRow("", "", "Email", "Необов'язково", control=field("profile_email", info["email"], "name@example.com")),
            SettingRow("", "", "Опис", "Коротко про себе", control=field("profile_bio", info["bio"], "Напр.: люблю піксель-арт")),
        ]))
        self.section(lay, "Аватарка")
        lay.addWidget(self.create_card([
            SettingRow("", "", "Змінити фото", "Кругла аватарка тут, в SDDM і ~/.face",
                       on_click=self.set_sddm_avatar),
        ]))
        self.section(lay, "Система")

        def val(t):
            l = QLabel(t); l.setProperty("role", "value"); l.setTextInteractionFlags(Qt.TextInteractionFlag.TextSelectableByMouse)
            return l
        lay.addWidget(self.create_card([
            SettingRow("", "", "Користувач", control=val(info["user"])),
            SettingRow("", "", "Ім'я хоста", control=val(info["host"])),
            SettingRow("", "", "Система", control=val(info["os"])),
            SettingRow("", "", "Ядро", control=val(info["kernel"])),
        ]))
        return page

    # --- Wi-Fi / Bluetooth ---
    def create_wifi_page(self):
        page, lay = self.page_base("wifi")
        self.hero(lay, "wifi", "Бездротова мережа. Список мереж і паролі — у менеджері мереж.",
                  self.sw("wifi_enabled"))
        lay.addWidget(self.create_card([
            SettingRow("", "", "Мережі та підключення", "Вибір мережі, пароль, VPN (nmtui)",
                       on_click=lambda: self.launch_app("kitty -e nmtui")),
            SettingRow("", "", "Control Center", "Швидке перемикання мереж у панелі SYSui",
                       on_click=lambda: self.launch_app(f"echo 'page|network' | socat - UNIX-CLIENT:{Path.home()}/.config/SYSui/cc.sock")),
        ]))
        return page

    def create_bluetooth_page(self):
        page, lay = self.page_base("bluetooth")
        self.hero(lay, "bluetooth", "Навушники, миші, геймпади та інші бездротові пристрої.", self.sw("bluetooth_enabled"))
        lay.addWidget(self.create_card([
            SettingRow("", "", "Пристрої", "Пошук і підключення (bluetuith)", on_click=lambda: self.launch_app("kitty -e bluetuith")),
            SettingRow("", "", "Менеджер Blueman", "Розширені налаштування та передача файлів", on_click=lambda: self.launch_app("blueman-manager")),
        ]))
        return page

    # --- Mg Share: свої телефони ---
    def create_mgshare_page(self):
        page, lay = self.page_base("mgshare")
        self.hero(lay, "mgshare", "Обмін файлами з телефоном через Wi-Fi: список з'єднаних пристроїв, додати новий або забути старий.")
        # інструкція: анімація + кроки; наведення на рядки нижче теж перемикає сцену
        G_ = MgShareGuide()
        steps = SegmentedSelector("mgshare_step", [("pc", "ПК → телефон"), ("phone", "Телефон → ПК"),
                                                   ("link", "Посилання"), ("pair", "Додати телефон")], "pc",
                                  lambda k, v: G_.set_mode(v), seg_width=128)
        G_.on_mode = lambda m: steps.select(m, save=False)
        self.section(lay, "Як користуватись")
        sh = QHBoxLayout(); sh.addStretch(); sh.addWidget(steps); sh.addStretch()
        lay.addLayout(sh)
        lay.addWidget(GroupCard([G_]))
        devs = mgshare_devices()
        self._mgshare_sig = repr(devs)
        self.section(lay, "Мої пристрої")
        rows = []
        for did, name, kind, online, av in devs:
            ctl = QWidget(); cl = QHBoxLayout(ctl); cl.setContentsMargins(0, 0, 0, 0); cl.setSpacing(10)
            if av and (pm := round_pixmap(av, 28)) is not None:
                al = QLabel(); al.setPixmap(pm); cl.addWidget(al)
            btn = LinkButton("Забути", lambda: None)
            def forget(b=btn, i=did, n=name):
                if b.text() != "Точно забути?":   # друге натискання підтверджує
                    b.setText("Точно забути?"); b.setFixedWidth(QFontMetrics(b._f).horizontalAdvance(b.text()) + 26); b.update()
                    return
                subprocess.run([MGSHARE, "forget", i], timeout=3)
                self.rebuild_page("mgshare")
            btn.clicked.connect(lambda *_, f=forget: f())
            cl.addWidget(btn)
            what = "Ноутбук" if kind == "laptop" else "Телефон"
            rows.append(SettingRow("", "", name, f"{what} · {'● на зв\'язку' if online else 'не видно (застосунок закритий або інша мережа)'}", ctl))
        if not rows:
            rows.append(SettingRow("", "", "Ще немає пристроїв", "Натисніть «Додати пристрій» і відскануйте код телефоном"))
        lay.addWidget(self.create_card(rows))

        def add():
            if MgSharePairDialog(self).exec():
                self.rebuild_page("mgshare")
        lay.addWidget(self.create_card([
            SettingRow("", "", "Додати пристрій", "QR-код для з'єднання з телефоном (застосунок Mg Share)", LinkButton("Додати…", add), on_click=add,
                       preview=G_, preview_mode="pair"),
            SettingRow("", "", "Отримані файли", f"Файли з телефона падають у {mgshare_downloads().replace(str(Path.home()), '~')}",
                       LinkButton("Відкрити", lambda: subprocess.Popen(["xdg-open", mgshare_downloads()])),
                       on_click=lambda: subprocess.Popen(["xdg-open", mgshare_downloads()]), preview=G_, preview_mode="phone"),
        ]))
        # статус «на зв'язку» оновлюється сам, поки сторінка відкрита
        if not getattr(self, "_mgshare_timer", None):
            self._mgshare_timer = QTimer(self); self._mgshare_timer.setInterval(8000)
            def tick():
                ids = [p[0] for p in PAGES]
                if self.pages.currentIndex() == ids.index("mgshare") and repr(mgshare_devices()) != self._mgshare_sig:
                    self.rebuild_page("mgshare")
            self._mgshare_timer.timeout.connect(tick); self._mgshare_timer.start()
        return page



__all__ = [n for n in dir() if not n.startswith('__')]  # реекспорт усього (і _приватних) наступним модулям
