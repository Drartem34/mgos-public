"""mgOS Налаштування — сторінки: клавіатура, хаптика, трекпад, миша, Magic Mouse/KB.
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
from mgset.pages_look import *  # noqa: F401,F403


class PagesInputMixin:
    """Методи MeguminSettings: сторінки: клавіатура, хаптика, трекпад, миша, Magic Mouse/KB."""

    # --- Клавіатура ---
    def create_keyboard_page(self):
        page, lay = self.page_base("keyboard")
        try:
            lays = json.loads(subprocess.run(["hyprctl", "getoption", "input:kb_layout", "-j"], capture_output=True, text=True, timeout=1).stdout).get("str", "")
        except Exception:
            lays = ""
        self.hero(lay, "keyboard", f"Розкладки: {lays.upper().replace(',', ' · ')}" if lays else "Повтор клавіш і розкладки.")
        lay.addWidget(self.create_card([
            SettingRow("", "", "Швидкість повтору", "Скільки символів за секунду, коли клавішу затиснуто",
                       self.sl("kb_rate", 10, 60, labels=("Повільно", "Швидко"), ticks=8, width=240)),
            SettingRow("", "", "Затримка перед повтором", "", self.sl("kb_delay", 150, 800, labels=("Коротка", "Довга"), ticks=8, width=240)),
        ]))
        lay.addWidget(self.create_card([
            SettingRow("", "", "Перемикання розкладки", "Alt + Shift", None),
            SettingRow("", "", "Яскравість екрана", "Fn + F2 / Fn + F3", None),
        ]))
        if KBD_LED:
            self.section(lay, "Підсвітка клавіатури")
            lay.addWidget(self.create_card([
                SettingRow("", "", "Яскравість підсвітки",
                           "Fn + F9. Контролер ноутбука вміє лише 3 рівні + вимкнено — більше рівнів залізо не підтримує",
                           self.kbd_light_control()),
            ]))
        self.section(lay, "Apple Magic Keyboard")
        lay.addWidget(self.create_card([
            SettingRow("", "", "Apple Magic Keyboard", "Окрема сторінка: верхній ряд F1–F12, Command / Option, Fn",
                       on_click=lambda: self.open_page("magickb")),
        ]))
        t = QLineEdit(); t.setPlaceholderText("Перевірте повтор клавіш тут…")
        lay.addWidget(t)
        return page

    def kbd_light_control(self):
        if not KBD_LED: return None
        try:
            mx = int((KBD_LED / "max_brightness").read_text()); cur = int((KBD_LED / "brightness").read_text())
        except Exception:
            return None
        names = ["Вимк.", "Слабка", "Середня", "Яскрава"] if mx == 3 else [str(i) for i in range(mx + 1)]
        return SegmentedSelector("kbd_light", [(i, names[i]) for i in range(mx + 1)], cur, self.save_setting)

    # --- Вібрація Magic Trackpad (~/.config/mgos/haptic.json) ---
    @staticmethod
    def _haptic_cfg():
        try:
            return json.loads((Path.home() / ".config/mgos/haptic.json").read_text())
        except Exception:
            return {}

    def _haptic_save(self, key, value):
        c = self._haptic_cfg()
        if key.startswith("when_"):
            w = c.get("when", ["move"])
            w = [w] if isinstance(w, str) else list(w) if isinstance(w, list) else ["move"]
            k = key[5:]
            w = [x for x in w if x != k]
            if value: w.append(k)
            c["when"] = w
        else:
            c[key] = value
        if key == "touch":
            if not value:
                c["inertia"] = False   # інерція залежить від вібрації при русі
            sw = getattr(self, "_inertia_sw", None)
            try:
                if sw is not None:
                    if not value: sw.setChecked(False)
                    sw.setEnabled(bool(value))
                    sw.setGraphicsEffect(None if value else self._dim_effect())
                for s in getattr(self, "_when_sws", []):
                    s.setEnabled(bool(value))
                    s.setGraphicsEffect(None if value else self._dim_effect())
            except Exception:
                pass
        p = Path.home() / ".config/mgos/haptic.json"
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(json.dumps(c))
        if key == "click" or (key == "strength" and c.get("click")):
            # разовий запис сили кліку в прошивку (без фонового процесу)
            import subprocess
            try:
                subprocess.Popen([str(Path.home() / ".local/bin/mgos-haptic"), "click-on" if c.get("click") else "click-off"],
                                 stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            except Exception:
                pass
        if key in ("touch", "click"):
            import subprocess
            act = "start" if (c.get("touch") or c.get("click")) else "stop"
            try:
                subprocess.Popen(["systemctl", "--user", act, "mgos-haptic-touch.service"],
                                 stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            except Exception:
                pass

    @staticmethod
    def _dim_effect():
        from PyQt6.QtWidgets import QGraphicsOpacityEffect
        e = QGraphicsOpacityEffect(); e.setOpacity(0.4)
        return e

    def _haptic_inertia_sw(self):
        c = self._haptic_cfg()
        on = bool(c.get("touch"))
        sw = MeguminSwitch("inertia", on and bool(c.get("inertia")), self._haptic_save)
        sw.setEnabled(on)
        if not on:
            sw.setGraphicsEffect(self._dim_effect())
        self._inertia_sw = sw
        return sw

    def _haptic_when_sw(self, k):
        c = self._haptic_cfg()
        w = c.get("when", ["move"])
        w = [w] if isinstance(w, str) else w if isinstance(w, list) else ["move"]
        on = bool(c.get("touch"))
        sw = MeguminSwitch("when_" + k, k in w, self._haptic_save)
        sw.setEnabled(on)
        if not on:
            sw.setGraphicsEffect(self._dim_effect())
        if not hasattr(self, "_when_sws"):
            self._when_sws = []
        self._when_sws.append(sw)
        return sw

    def _haptic_test(self):
        import subprocess
        try:
            subprocess.Popen([str(Path.home() / ".local/bin/mgos-haptic"), "double"],
                             stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        except Exception:
            pass

    def _haptic_strength_ctl(self):
        w = QWidget()
        h = QHBoxLayout(w); h.setContentsMargins(0, 0, 0, 0); h.setSpacing(12)
        h.addWidget(MeguminSlider("strength", int(self._haptic_cfg().get("strength", 50)), 0, 100, "%", self._haptic_save, width=200))
        h.addWidget(LinkButton("Тест", self._haptic_test))
        return w

    # --- Трекпад ---
    def create_trackpad_page(self):
        page, lay = self.page_base("trackpad")
        pads = self.tp.touchpads()
        self.hero(lay, "trackpad", ("Тачпад: " + ", ".join(pads)) if pads else "Тачпад не знайдено — налаштування застосуються, щойно він з'явиться.")
        self.tp_preview = TrackpadPreview(self.tp)
        prev_card = GroupCard([self.tp_preview])
        lay.addWidget(prev_card)
        tabs = SegmentedSelector("tp_tab", [("point", "Наведення і клік"), ("scroll", "Прокрутка"), ("gest", "Інші жести"), ("apple", "Apple Trackpad")], "point",
                                 lambda k, v: (self.tp_stack.setCurrentIndex(["point", "scroll", "gest", "apple"].index(v)),
                                               self.tp_preview.set_mode({"point": "pointer", "scroll": "scroll", "gest": "swipe", "apple": "pointer"}[v])),
                                 seg_width=150)
        th = QHBoxLayout(); th.addStretch(); th.addWidget(tabs); th.addStretch()
        lay.addLayout(th)
        P = self.tp_preview
        R = lambda title, desc, ctl, mode: SettingRow("", "", title, desc, ctl, preview=P, preview_mode=mode)
        setup_card = self.create_card([
            SettingRow("", "", "Налаштувати жести на цьому ПК", "Створює/виправляє файли жестів (3 пальці, док, Runner) і застосовує налаштування з цих вкладок",
                       LinkButton("Налаштувати", self.tp.setup_gestures), is_last=True),
        ])
        apple = self.create_card([
            SettingRow("", "", "Драйвер Apple-трекпада", "Magic Trackpad / Magic Mouse по Bluetooth: завантажує драйвер ядра, дозволяє підключення, додає в автозапуск. Один раз на ПК, спитає пароль",
                       LinkButton("Встановити драйвер", self.tp.install_driver)),
            SettingRow("", "", "Доступ до вібрації", "Один раз на ПК: дозволяє програмі писати в Magic Trackpad (hidraw) і керувати курсором (uinput). Спитає пароль",
                       LinkButton("Дозволити", self.tp.install_haptic_access)),
            SettingRow("", "", "Сила вібрації", "Magic Trackpad 2 (Bluetooth): 0 — вимкнено. Якщо не вібрує — спершу натисніть «Дозволити» вище",
                       self._haptic_strength_ctl()),
            SettingRow("", "", "Haptic-клік як у macOS", "Клік тачпада супроводжується коротким чітким імпульсом Force Touch, сила — зі слайдера вище. Одноразовий запис у тачпад, без фонового процесу; вібрація руху/скролу керується окремо нижче",
                       MeguminSwitch("click", bool(self._haptic_cfg().get("click")), self._haptic_save)),
            SettingRow("", "", "Вібрація інтерфейсу (як macOS)", "Унікальні візерунки для анімацій вікон (згортання/відновлення, тягнення, зміна розміру), доку, панелей і перемикання столів. Простий клік не вібрує, фонових процесів немає. Сила — зі слайдера вище",
                       MeguminSwitch("ui", bool(self._haptic_cfg().get("ui")), self._haptic_save)),
            SettingRow("", "", "Вібрація при русі пальця (як Steam Deck)", "Слабкі імпульси, поки палець ковзає по тачпаду. Фоновий процес працює лише поки увімкнено",
                       MeguminSwitch("touch", bool(self._haptic_cfg().get("touch")), self._haptic_save)),
            SettingRow("", "", "Вібрувати: рух курсора одним пальцем", "Звичайне водіння курсора (за замовчуванням). Потрібна вібрація при русі",
                       self._haptic_when_sw("move")),
            SettingRow("", "", "Вібрувати: скрол двома пальцями", "Прокрутка сторінок і списків, трохи рідші імпульси. Потрібна вібрація при русі",
                       self._haptic_when_sw("scroll")),
            SettingRow("", "", "Вібрувати: будь-який дотик/жест", "Завжди, поки палець рухається, за будь-якої кількості пальців. Потрібна вібрація при русі",
                       self._haptic_when_sw("any")),
            SettingRow("", "", "Інерція курсора (як Steam Deck)", "Після відриву пальця курсор ще котиться й слабко вібрує. Доступно лише з увімкненою вібрацією при русі",
                       self._haptic_inertia_sw(), is_last=True),
        ])
        lay.addWidget(setup_card)

        point = self.create_card([
            R("Швидкість курсора", "", self.sl("tp_speed", 0, 100, labels=("Повільно", "Швидко"), ticks=10, width=240), "pointer"),
            R("Без прискорення курсора", "Курсор завжди рухається з однією швидкістю, скільки б ви не прискорювали палець", self.sw("tp_noaccel"), "pointer"),
            R("Клік дотиком", "Торкання одним пальцем = клік", self.sw("tp_tap", True), "tap"),
            R("Додатковий клік", "Правий клік", self.seg("tp_secondary", [("fingers", "Двома пальцями"), ("corner", "У правому куті")]), "secondary"),
            R("Перетягування дотиком", "Подвійний дотик і рух — перетягнути вікно чи файл", self.sw("tp_tap_drag", True), "drag"),
            R("Фіксація перетягування", "Можна відпустити палець і продовжити тягнути", self.sw("tp_drag_lock"), "drag"),
            R("Середній клік", "Одночасне натискання лівої та правої кнопки", self.sw("tp_middle"), "secondary"),
            R("Вимикати під час набору", "Ігнорувати випадкові дотики, коли друкуєте", self.sw("tp_dwt"), "typing"),
        ])
        scroll = self.create_card([
            R("Природний напрямок", "Вміст рухається за пальцями (як на телефоні)", self.sw("tp_natural"), "scroll"),
            R("Швидкість прокрутки", "", self.sl("tp_scroll", 20, 200, "%", width=220), "scroll"),
        ])
        gest = self.create_card([
            R("Змах між робочими столами", "Трьома пальцями вліво / вправо", None, "swipe"),
            R("Інвертувати змах", "Стіл їде в бік руху пальців", self.sw("tp_swipe_invert"), "swipe"),
            R("Довжина змаху", "Скільки треба провести, щоб перемкнути стіл", self.sl("tp_swipe_dist", 150, 600, " px", width=220), "swipe"),
            R("Створювати новий стіл", "Змах за останній стіл відкриває новий", self.sw("tp_swipe_new", True), "swipe"),
            R("Кілька столів одним змахом", "Не зупинятися на сусідньому столі", self.sw("tp_swipe_forever", True), "swipe"),
            R("Три пальці вгору", "«Повний екран» — вікно на весь екран, короткий змах трьома пальцями вниз повертає назад. "
              "«Розгорнути» — те саме, але панель і док лишаються. У відкритому просторі жест угору повертає вікно під курсором на стіл",
              self.seg("tp_swipe_up", [("fullscreen", "Повний екран"), ("maximize", "Розгорнути"), ("runner", "Runner"), ("off", "Нічого")]), "fullscreen"),
            R("Тап трьома пальцями", "Відкрити / сховати пошук (Runner). Увага: середній клік мишею теж відкриватиме Runner",
              self.seg("tp_tap3", [("runner", "Runner"), ("middle", "Середній клік")]), "tap3"),
            R("Сила натиску для Runner", "Magic Trackpad, три пальці. 0% — досить дотику (тап). 25% — звичайний клік. "
              "50% — клік, а потім сильніший натиск («другий клік») відкриває Runner",
              self.seg("tp_tap3_force", [(0, "0%"), (25, "25%"), (50, "50%")]), "tap3"),
            R("Три пальці вниз", "«Вікно в док» — як Super+Q, але вікно стікає в док за пальцями; на повноекранному вікні короткий змах лише виходить з повного екрана; "
              "не довели жест до кінця — вікно повертається на місце (захист від випадкового згортання)",
              self.seg("tp_swipe_down", [("minimize", "Вікно в док"), ("runner", "Сховати Runner"), ("off", "Нічого")]), "minimize"),
            R("Довжина жесту «вікно в док»", "Скільки провести вниз; вікно ховається, лише якщо пройдено ~¾ шляху",
              self.sl("tp_min_dist", 150, 600, " px", width=220), "minimize"),
            R("Анімація джина (зжаття вікна)", "Увімкнено — вікно стікає «лійкою» в іконку. Вимкнено — просто плавно зменшується в іконку (без вигину). Без анімацій / в еко-режимі — миттєво зникає",
              self.sw("genie_anim", True), "minimize"),
            R("«Здача» вікна в іконку","Закриття/згортання (Super+Q, жест): вікно стискається в іконку програми в доці, а іконка пружно вдавлюється й відскакує. Без анімацій / в еко-режимі — просто зникає",
              self.sw("genie_squash", True), "minimize"),
            R("Відкриття з іконки", "Запуск програми з доку: вікно виростає з її іконки (зворотно до «здачі»). Без анімацій / в еко-режимі — з'являється миттєво",
              self.sw("genie_grow", True), "minimize"),
            R("Швидкість «здачі»", "Тривалість анімації вікно → іконка",
              self.sl("genie_speed", 50, 200, "%", width=220), "minimize"),
        ])
        self.tp_stack = QStackedWidget()
        for c in (point, scroll, gest, apple):
            w = QWidget(); l = QVBoxLayout(w); l.setContentsMargins(0, 0, 0, 0); l.addWidget(c); l.addStretch()
            self.tp_stack.addWidget(w)
        lay.addWidget(self.tp_stack)
        self.tp.ensure_source()
        return page

    # --- Миша ---
    def mm_driver_wanted(self):
        g = self.tp.g
        return {"emulate_scroll_wheel": "Y" if g("mm_scroll") else "N",
                "scroll_speed": str(max(0, min(63, int(g("mm_scroll_speed"))))),
                "scroll_acceleration": "Y" if g("mm_scroll_accel") else "N",
                "emulate_3button": "Y" if g("mm_middle") else "N"}

    def mm_driver_status(self):
        want = self.mm_driver_wanted()
        conf = Path("/etc/modprobe.d/mgos-magicmouse.conf")
        line = "options hid_magicmouse " + " ".join(f"{k}={v}" for k, v in want.items())
        try:
            saved = conf.read_text().strip() == line
        except Exception:
            saved = False
        if not MM_PARAMS.exists():
            return saved, "Збережено — спрацює, щойно миша підключиться" if saved else "Ще не застосовано (потрібен пароль)"
        try:
            live = all((MM_PARAMS / k).read_text().strip() == v for k, v in want.items())
        except Exception:
            live = False
        ok = saved and live
        return ok, "Драйвер налаштовано" if ok else "Є незастосовані зміни (потрібен пароль)"

    def refresh_mm_status(self, *_):
        if hasattr(self, "mm_status_row"):
            ok, text = self.mm_driver_status()
            self.mm_status_row.desc_lbl.setText(("✓ " if ok else "• ") + text)

    def apply_mm_driver(self):
        """Параметри модуля hid_magicmouse: назавжди (/etc/modprobe.d) і наживо (/sys/module/...)."""
        want = self.mm_driver_wanted()
        opts = " ".join(f"{k}={v}" for k, v in want.items())
        live = "; ".join(f"echo {v} > /sys/module/hid_magicmouse/parameters/{k}" for k, v in want.items())
        root = (f"echo 'options hid_magicmouse {opts}' > /etc/modprobe.d/mgos-magicmouse.conf && "
                f"if [ -d /sys/module/hid_magicmouse ]; then {live}; else modprobe hid_magicmouse 2>/dev/null; true; fi")
        cmd = (f"echo 'Apple Magic Mouse: застосовую параметри драйвера (потрібен пароль)'; "
               f"sudo sh -c {json.dumps(root)} && echo '✓ Готово' || echo '✗ Не вдалося'; sleep 1.2")
        subprocess.Popen(["kitty", "--class", "mgos-recovery", "-e", "bash", "-c", cmd], start_new_session=True,
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        QTimer.singleShot(4000, self.refresh_mm_status)
        QTimer.singleShot(15000, self.refresh_mm_status)

    def create_mouse_page(self):
        page, lay = self.page_base("mouse")
        magic = self.tp.magic_mice()
        self.hero(lay, "mouse", "Швидкість, прокрутка й кнопки миші. Окремі налаштування для Apple Magic Mouse.")
        lay.addWidget(self.create_card([
            SettingRow("", "", "Швидкість курсора", "", self.sl("ms_speed", 0, 100, labels=("Повільно", "Швидко"), ticks=10, width=240)),
            SettingRow("", "", "Прискорення", "Рівне — для ігор і точної роботи", self.seg("ms_accel", [("flat", "Рівне"), ("adaptive", "Адаптивне")])),
            SettingRow("", "", "Природна прокрутка", "Вміст рухається за коліщатком, як на трекпаді", self.sw("ms_natural")),
            SettingRow("", "", "Швидкість прокрутки", "", self.sl("ms_scroll", 20, 300, "%", width=220)),
            SettingRow("", "", "Миша для лівої руки", "Поміняти ліву й праву кнопки", self.sw("ms_left")),
        ]))

        self.section(lay, "Apple Magic Mouse")
        lay.addWidget(self.create_card([
            SettingRow("", "", "Apple Magic Mouse", "Окрема сторінка: жести на поверхні, вторинний клік, прокрутка дотиком",
                       on_click=lambda: self.open_page("magicmouse")),
        ]))
        return page

    def mm_battery(self):
        """Заряд Magic Mouse з upower (None — не підключена / невідомо)."""
        try:
            for dev in subprocess.run(["upower", "-e"], capture_output=True, text=True, timeout=2).stdout.split():
                if "mouse" not in dev: continue
                info = subprocess.run(["upower", "-i", dev], capture_output=True, text=True, timeout=2).stdout
                if "magic" not in info.lower(): continue
                m = re.search(r"percentage:\s*(\d+)", info)
                if m: return int(m.group(1))
        except Exception:
            pass
        return None

    def create_magicmouse_page(self):
        page, lay = self.page_base("magicmouse")
        magic = self.tp.magic_mice()
        if magic:
            bat = self.mm_battery()
            state = "Підключено" + (f" · заряд {bat}%" if bat is not None else "")
        else:
            state = "Не підключена — увімкніть мишу (зелений індикатор) і підключіть у Bluetooth"
        self.hero(lay, "magicmouse", "Apple Magic Mouse: курсор, клік правою чи лівою стороною, прокрутка дотиком. "
                  "Наведіть на пункт — картинка покаже, що він робить.",
                  LinkButton("Bluetooth", lambda: self.launch_app("blueman-manager")))
        P = self.mm_preview = MagicMousePreview(self.tp)
        lay.addWidget(GroupCard([P]))
        row = lambda title, desc, ctl, mode: SettingRow("", "", title, desc, ctl, preview=P, preview_mode=mode)
        lay.addWidget(self.create_card([
            row("Стан", state, None, "point"),
        ]))
        self.section(lay, "Наведення і клік")
        lay.addWidget(self.create_card([
            row("Швидкість курсора", "Magic Mouse зазвичай повільніша за звичайну мишу",
                self.sl("mm_speed", 0, 100, labels=("Повільно", "Швидко"), ticks=10, width=240), "point"),
            row("Прискорення", "Рівне — для точної роботи", self.seg("mm_accel", [("adaptive", "Адаптивне"), ("flat", "Рівне")]), "point"),
            row("Вторинний клік", "Яким боком миші відкривати контекстне меню",
                self.seg("mm_left", [(False, "Правий бік"), (True, "Лівий бік")]), "secondary"),
            row("Середній клік", "Натискання посередині миші = середня кнопка (вкладка, вставлення)", self.sw("mm_middle"), "middle"),
        ]))
        self.section(lay, "Прокрутка дотиком")
        lay.addWidget(self.create_card([
            row("Прокрутка дотиком", "Проведіть пальцем по поверхні миші — прокрутка в усі боки", self.sw("mm_scroll", True), "scroll"),
            row("Природна прокрутка", "Як у macOS: сторінка їде за пальцем", self.sw("mm_natural", True), "scroll"),
            row("Швидкість прокрутки", "", self.sl("mm_scroll_speed", 0, 63, "", labels=("Повільно", "Швидко"), ticks=8, width=240), "scroll_h"),
            row("Інерція прокрутки", "Швидкий змах прокручує далі", self.sw("mm_scroll_accel", True), "inertia"),
        ]))
        self.section(lay, "Драйвер")
        ok, text = self.mm_driver_status()
        self.mm_status_row = SettingRow("", "", "Застосувати до драйвера", ("✓ " if ok else "• ") + text,
                                        LinkButton("Застосувати", self.apply_mm_driver))
        lay.addWidget(self.create_card([
            SettingRow("", "", "Що це", "Прокрутка дотиком, інерція і середній клік — параметри драйвера hid_magicmouse "
                       "(потрібен пароль один раз); швидкість, прискорення й бік кліку застосовуються одразу"),
            self.mm_status_row,
        ]))
        return page

    # --- Magic Keyboard ---
    @staticmethod
    def magic_keyboards():
        try:
            out = subprocess.run(["hyprctl", "devices", "-j"], capture_output=True, text=True, timeout=1).stdout
            return [k["name"] for k in json.loads(out).get("keyboards", [])
                    if "magic" in k["name"].lower() or ("apple" in k["name"].lower() and "keyboard" in k["name"].lower())]
        except Exception:
            return []

    def mk_wanted(self):
        g = self.tp.g
        return {"fnmode": str(int(g("mk_fnmode"))), "swap_opt_cmd": str(int(g("mk_swap_opt_cmd"))),
                "swap_ctrl_cmd": str(int(g("mk_swap_ctrl_cmd"))), "swap_fn_leftctrl": str(int(g("mk_swap_fn_leftctrl"))),
                "iso_layout": str(int(g("mk_iso_layout")))}

    def mk_driver_status(self):
        want = self.mk_wanted()
        line = "options hid_apple " + " ".join(f"{k}={v}" for k, v in want.items())
        try:
            saved = Path("/etc/modprobe.d/mgos-magickeyboard.conf").read_text().strip() == line
        except Exception:
            saved = False
        if not MK_PARAMS.exists():
            return saved, "Збережено — спрацює, щойно клавіатура підключиться" if saved else "Ще не застосовано (потрібен пароль)"
        try:
            live = all((MK_PARAMS / k).read_text().strip() == v for k, v in want.items())
        except Exception:
            live = False
        ok = saved and live
        return ok, "Драйвер налаштовано" if ok else "Є незастосовані зміни (потрібен пароль)"

    def refresh_mk_status(self, *_):
        if hasattr(self, "mk_status_row"):
            ok, text = self.mk_driver_status()
            self.mk_status_row.desc_lbl.setText(("✓ " if ok else "• ") + text)

    def apply_mk_driver(self):
        """Параметри модуля hid_apple: назавжди (/etc/modprobe.d) і наживо (/sys/module/...). Діють лише на клавіатури Apple."""
        want = self.mk_wanted()
        opts = " ".join(f"{k}={v}" for k, v in want.items())
        live = "; ".join(f"echo {v} > /sys/module/hid_apple/parameters/{k}" for k, v in want.items())
        root = (f"echo 'options hid_apple {opts}' > /etc/modprobe.d/mgos-magickeyboard.conf && "
                f"if [ -d /sys/module/hid_apple ]; then {live}; fi; true")
        cmd = (f"echo 'Apple Magic Keyboard: застосовую параметри драйвера (потрібен пароль)'; "
               f"sudo sh -c {json.dumps(root)} && echo '✓ Готово' || echo '✗ Не вдалося'; sleep 1.2")
        subprocess.Popen(["kitty", "--class", "mgos-recovery", "-e", "bash", "-c", cmd], start_new_session=True,
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        QTimer.singleShot(4000, self.refresh_mk_status)
        QTimer.singleShot(15000, self.refresh_mk_status)

    def mk_battery(self):
        try:
            for dev in subprocess.run(["upower", "-e"], capture_output=True, text=True, timeout=2).stdout.split():
                if "keyboard" not in dev: continue
                info = subprocess.run(["upower", "-i", dev], capture_output=True, text=True, timeout=2).stdout
                if "magic" not in info.lower() and "apple" not in info.lower(): continue
                m = re.search(r"percentage:\s*(\d+)", info)
                if m: return int(m.group(1))
        except Exception:
            pass
        return None

    def create_magickb_page(self):
        page, lay = self.page_base("magickb")
        kbs = self.magic_keyboards()
        if kbs:
            bat = self.mk_battery()
            state = "Підключено: " + ", ".join(kbs) + (f" · заряд {bat}%" if bat is not None else "")
        else:
            state = "Не підключена — увімкніть клавіатуру й підключіть у Bluetooth або кабелем"
        self.hero(lay, "magickb", "Apple Magic Keyboard: верхній ряд, клавіші Command / Option / Control і Fn. "
                  "Наведіть на пункт — схема покаже, що зміниться.",
                  LinkButton("Bluetooth", lambda: self.launch_app("blueman-manager")))
        P = self.mk_preview = MagicKeyboardPreview(self.tp)
        lay.addWidget(GroupCard([P]))
        row = lambda title, desc, ctl, mode: SettingRow("", "", title, desc, ctl, preview=P, preview_mode=mode)
        lay.addWidget(self.create_card([row("Стан", state, None, None)]))
        self.section(lay, "Клавіші")
        lay.addWidget(self.create_card([
            row("Верхній ряд", "Що натискається без Fn: медіа (яскравість, звук, музика) чи F1–F12",
                self.seg("mk_fnmode", [(1, "Медіа"), (2, "F1–F12")]), "fn"),
            row("Command і Option", "«Як на PC» — клавіша біля пробілу стає Alt, як на звичайній клавіатурі",
                self.seg("mk_swap_opt_cmd", [(0, "Як на Mac"), (1, "Як на PC")]), "optcmd"),
            row("Command як Ctrl", "⌘C, ⌘V, ⌘Z працюють як у macOS (Command = Ctrl, Control = Super)",
                self.seg("mk_swap_ctrl_cmd", [(0, "Ні"), (1, "Так")]), "ctrlcmd"),
            row("Поміняти Fn і Control", "Ctrl у лівому нижньому куті, як на ноутбуках з Windows",
                self.seg("mk_swap_fn_leftctrl", [(0, "Ні"), (1, "Так")]), "fn"),
            row("ISO-розкладка", "Клавіші ` і § / < > на європейських Magic Keyboard",
                self.seg("mk_iso_layout", [(-1, "Авто"), (0, "Ні"), (1, "Так")]), "iso"),
        ]))
        self.section(lay, "Драйвер")
        ok, text = self.mk_driver_status()
        self.mk_status_row = SettingRow("", "", "Застосувати до драйвера", ("✓ " if ok else "• ") + text,
                                        LinkButton("Застосувати", self.apply_mk_driver))
        lay.addWidget(self.create_card([
            SettingRow("", "", "Що це", "Усе тут — параметри драйвера hid_apple: діють лише на клавіатури Apple, "
                       "вбудована клавіатура ноутбука не зміниться. Потрібен пароль один раз"),
            self.mk_status_row,
        ]))
        return page



__all__ = [n for n in dir() if not n.startswith('__')]  # реекспорт усього (і _приватних) наступним модулям
