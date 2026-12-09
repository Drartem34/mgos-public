"""mgOS Налаштування — сторінки: ігри/MFG, розробник, довідка, про систему, застосування шпалер.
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
from mgset.pages_system import *  # noqa: F401,F403


class PagesMiscMixin:
    """Методи MeguminSettings: сторінки: ігри/MFG, розробник, довідка, про систему, застосування шпалер."""

    # --- Ігри: MFG Unlocker ---
    def create_games_page(self):
        page, lay = self.page_base("games")
        self.hero(lay, "games", "MFG Unlocker — DLSS / XeSS Multi Frame Generation у Windows-іграх через Proton.")
        cfg = mfg_load()
        self.mfg_cfg = cfg
        mod = Path(os.path.expanduser(cfg["mod_dll"]))
        launch = f"{MFG_RUN} %command%"

        self.mfg_mod_row = SettingRow("", "", "Файл мода",
                                      (f"✓ {mod}" if mod.exists() else f"• Немає: {mod}. Завантажте MFGUnlocker.dll з GitHub Releases"),
                                      LinkButton("Вибрати…", self.mfg_pick_dll))
        ask = MeguminSwitch("mfg_ask", bool(cfg.get("ask", True)), lambda k, v: self.mfg_set(ask=bool(v)))
        lay.addWidget(self.create_card([
            self.mfg_mod_row,
            SettingRow("", "", "Питати перед запуском", "Вікно «З модом / Без мода» (через 15 с — з модом)", ask),
            SettingRow("", "", "Параметри запуску Steam", f"Steam → Властивості гри → Параметри запуску:  {launch}",
                       LinkButton("Скопіювати", lambda: (subprocess.run(["wl-copy", launch]),
                                                        subprocess.Popen(["notify-send", "-a", "Налаштування", "Скопійовано", launch])))),
            SettingRow("", "", "Відновити файли ігор", "Прибрати мод і повернути оригінальні DLL (після краша гри)",
                       LinkButton("Відновити", lambda: subprocess.Popen([MFG_RUN, "--restore-all"]))),
            SettingRow("", "", "Сумісність", "Потрібна гра з DLSS Frame Generation (RTX 20–50) або XeMFG; не для ігор з анти-читом. "
                       "Назву DLL для кожної гри — у docs/compatibility.md", LinkButton("Відкрити",
                       lambda: self.launch_app("xdg-open https://github.com/dashdogy/MFG-Unlocker/blob/main/docs/compatibility.md"))),
        ]))

        self.section(lay, "Ігри Steam")
        games = steam_games()
        rows = []
        for aid, name in games:
            g = cfg["games"].get(aid, {})
            ctl = QWidget(); h = QHBoxLayout(ctl); h.setContentsMargins(0, 0, 0, 0); h.setSpacing(10)
            pop = MacPopup(f"mfg_dll:{aid}", [(d, d) for d in MFG_DLL_NAMES], g.get("dll", "version.dll"),
                           lambda k, v, a=aid, n=name: self.mfg_game(a, n, dll=v), width=130)
            sw = MeguminSwitch(f"mfg_on:{aid}", bool(g.get("enabled")), lambda k, v, a=aid, n=name: self.mfg_game(a, n, enabled=bool(v)))
            h.addWidget(pop); h.addWidget(sw)
            rows.append(SettingRow("", "", name, f"AppID {aid}" + (f" · тека: {g['exe_dir']}" if g.get("exe_dir") else ""), ctl))
        if not rows:
            rows.append(SettingRow("", "", "Ігор Steam не знайдено", "Встановіть гру в Steam і відкрийте цю сторінку знову"))
        lay.addWidget(self.create_card(rows))
        return page

    def mfg_set(self, **kw):
        c = mfg_load(); c.update(kw); mfg_save(c); self.mfg_cfg = c

    def mfg_game(self, appid, name, **kw):
        c = mfg_load()
        g = c["games"].setdefault(appid, {"name": name, "enabled": False, "dll": "version.dll", "exe_dir": ""})
        g["name"] = name; g.update(kw)
        mfg_save(c); self.mfg_cfg = c

    def mfg_pick_dll(self):
        path, _ = QFileDialog.getOpenFileName(self, "MFGUnlocker.dll", str(Path.home() / "Downloads"), "DLL (*.dll)")
        if not path: return
        MFG_DEFAULT_DLL.parent.mkdir(parents=True, exist_ok=True)
        try:
            if Path(path).resolve() != MFG_DEFAULT_DLL.resolve(): shutil.copy2(path, MFG_DEFAULT_DLL)
            self.mfg_set(mod_dll=str(MFG_DEFAULT_DLL))
        except Exception:
            self.mfg_set(mod_dll=path)
        self.rebuild_page("games")

    # --- Довідка: усі бінди ---
    # --- Розробник: перегляд привітання та інших «одноразових» екранів, щоб поклацати ---
    def create_developer_page(self):
        page, lay = self.page_base("developer")
        self.hero(lay, "developer", "Інструменти для перевірки: привітання першого входу, OSD, звуки. Нічого не змінюють у системі, "
                                    "крім налаштувань, які ви самі виберете в привітанні.")
        W = str(Path.home() / ".config/SYSui/bin/welcome")
        S = Path.home() / ".config/SYSui"
        def run(*cmd):
            return lambda: subprocess.Popen(list(cmd), start_new_session=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        def sh(cmd):
            return lambda: subprocess.Popen(cmd, shell=True, start_new_session=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        self.section(lay, "Привітання mgOS")
        lay.addWidget(self.create_card([
            SettingRow("", "", "Повністю, з інтро", "Темніння → сяйво → «Привіт» мовами → налаштування. Esc — вийти", LinkButton("Запустити", run(W, "--preview"))),
            SettingRow("", "", "Вигляд", "Тема і акцентний колір", LinkButton("Відкрити", run(W, "--preview", "--page", "0"))),
            SettingRow("", "", "Wi-Fi", "Список мереж і підключення", LinkButton("Відкрити", run(W, "--preview", "--page", "1"))),
            SettingRow("", "", "Шпалери", "Піксельні та зображення, прев'ю у фоні", LinkButton("Відкрити", run(W, "--preview", "--page", "2"))),
            SettingRow("", "", "Робочий стіл", "Блюр, звуки, док, живлення, шрифт", LinkButton("Відкрити", run(W, "--preview", "--page", "3"))),
            SettingRow("", "", "Усе готово", "Гарячі клавіші; «Почати роботу» — згасання і виїзд панелей", LinkButton("Відкрити", run(W, "--preview", "--page", "4"))),
            SettingRow("", "", "Як після встановлення", "Те саме, що бачить новий користувач (позначку «показано» не ставить)",
                       LinkButton("Запустити", run(W, "--preview"))),
        ]))
        self.section(lay, "Інше")
        lay.addWidget(self.create_card([
            SettingRow("", "", "OSD гучності", "", LinkButton("Показати", sh(f"echo show | socat - UNIX-CLIENT:{S}/volume.sock"))),
            SettingRow("", "", "OSD яскравості", "", LinkButton("Показати", sh(f"echo show | socat - UNIX-CLIENT:{S}/brightness.sock"))),
            SettingRow("", "", "Тестове сповіщення", "", LinkButton("Надіслати", run("notify-send", "-a", "mgOS", "Тестове сповіщення", "Так виглядає плашка повідомлення"))),
            SettingRow("", "", "Звук входу", "", LinkButton("Програти", run(str(Path.home() / ".local/bin/mgos-sound"), "desktop-login"))),
            SettingRow("", "", "Меню живлення", "Super + O", LinkButton("Показати", sh(f"echo show | socat - UNIX-CLIENT:{S}/powermenu.sock"))),
            SettingRow("", "", "Перезапустити SYSui", "Док, топбар, OSD, Control Center", LinkButton("Перезапустити", run(str(S / "scripts" / "restart_all.sh")))),
        ]))
        lay.addStretch()
        return page

    def create_help_page(self):
        page, lay = self.page_base("help")
        try:
            binds = json.loads(subprocess.run(["hyprctl", "binds", "-j"], capture_output=True, text=True, timeout=2).stdout)
        except Exception:
            binds = []
        self.hero(lay, "help", f"Усі сполучення клавіш mgOS — {len(binds)} біндів Hyprland, наживо з поточного конфігу. "
                               "Пошук зліва шукає і тут.")
        order = ["Застосунки", "Вікна", "Робочі столи", "Знімки екрана", "Звук і медіа", "Оформлення", "Система", "Інше"]
        groups = {c: [] for c in order}
        seen = set()
        for b in binds:
            text, cat = describe_bind(b)
            keys = bind_keys(b)
            sig = (tuple(keys), text)
            if sig in seen: continue           # однакові бінди з різних файлів — показуємо раз
            seen.add(sig)
            flags = [n for f, n in (("locked", "працює на заблокованому екрані"), ("repeat", "повторюється при утриманні"),
                                    ("release", "на відпускання")) if b.get(f)]
            raw = b.get("arg", "") if b.get("dispatcher") == "exec" else f"{b.get('dispatcher', '')} {b.get('arg', '')}".strip()
            desc = (raw[:110] + "…" if len(raw) > 110 else raw) + (" · " + ", ".join(flags) if flags else "")
            groups.setdefault(cat, []).append((text, desc, keys))
        for cat in order:
            items = sorted(groups.get(cat, []), key=lambda t: t[0])
            if not items: continue
            self.section(lay, f"{cat} · {len(items)}")
            lay.addWidget(self.create_card([SettingRow("", "", t, d, KeyChips(k)) for t, d, k in items]))

        self.section(lay, "Поза Hyprland")
        extra = [("Перемикання розкладки", "XKB: grp:alt_shift_toggle", ["Alt", "Shift"]),
                 ("Підсвітка клавіатури", "Прошивка ноутбука (3 рівні + вимк.)", ["Fn", "F9"]),
                 ("Яскравість екрана", "Fn-клавіші → XF86MonBrightness", ["Fn", "F2 / F3"]),
                 ("Робочі столи", "Жест тачпада", ["3 пальці", "← →"]),
                 ("Пошук і запуск (Runner)", "Жест тачпада", ["3 пальці", "↑"]),
                 ("Сховати Runner", "Жест тачпада", ["3 пальці", "↓"]),
                 ("Меню MFG Unlocker у грі", "Лише в іграх з MFG Unlocker", ["Backspace"])]
        lay.addWidget(self.create_card([SettingRow("", "", t, d, KeyChips(k)) for t, d, k in extra]))
        return page

    # --- Про систему ---
    def create_about_page(self):
        page, lay = self.page_base("about")
        rd = lambda f: (Path(f).read_text(errors="ignore").strip() if Path(f).exists() else "")
        sh = lambda c: (subprocess.run(c, shell=True, capture_output=True, text=True, timeout=2).stdout.strip())
        vendor = rd("/sys/class/dmi/id/sys_vendor").replace("SAMSUNG ELECTRONICS CO., LTD.", "Samsung")
        model = (rd("/sys/class/dmi/id/product_family") or "") + " " + rd("/sys/class/dmi/id/product_name")
        title = f"{vendor} {model.strip()}".strip() or "Комп'ютер"
        cpu = next((l.split(":", 1)[1].strip() for l in rd("/proc/cpuinfo").splitlines() if l.startswith("model name")), "")
        cpu = cpu.replace("(R)", "").replace("(TM)", "").replace(" CPU", "").replace("11th Gen ", "").replace("12th Gen ", "").replace("13th Gen ", "")
        cores = os.cpu_count() or 0
        mem = next((int(l.split()[1]) for l in rd("/proc/meminfo").splitlines() if l.startswith("MemTotal")), 0)
        gpu = ""
        try:
            for l in sh("lspci -mm").splitlines():
                if "VGA" in l or "3D controller" in l or "Display controller" in l:
                    parts = [x.strip('"') for x in shlex.split(l)]
                    name = parts[3].split("[")[-1].rstrip("]") if "[" in parts[3] else parts[3]
                    gpu = f"{gpu} · {name}" if gpu else name
        except Exception: pass
        try:
            st = os.statvfs("/")
            disk = f"{st.f_bavail * st.f_frsize / 1e9:.0f} ГБ вільно з {st.f_blocks * st.f_frsize / 1e9:.0f} ГБ"
        except Exception: disk = ""
        mons = hypr_monitors()
        disp = " · ".join(f"{m.get('width')}×{m.get('height')} @ {round(m.get('refreshRate', 60))} Гц, масштаб {fmt_scale(float(m.get('scale', 1)))}" for m in mons)
        inst = Path.home() / ".local/share/mgos/installer"
        mg = sh(f"git -C '{inst}' log -1 --format='%cd · %h' --date=format:'%d.%m.%Y'") if inst.exists() else ""
        try: hv = json.loads(sh("hyprctl version -j")).get("tag", "").lstrip("v")
        except Exception: hv = ""
        try:
            up = float(rd("/proc/uptime").split()[0]); upt = f"{int(up // 3600)} год {int(up % 3600 // 60)} хв"
        except Exception: upt = ""
        bat = ""
        for b in Path("/sys/class/power_supply").glob("BAT*"):
            try:
                full, design = int(rd(b / "energy_full") or rd(b / "charge_full")), int(rd(b / "energy_full_design") or rd(b / "charge_full_design"))
                bat = f"{rd(b / 'capacity')}% · здоров'я {round(full * 100 / design)}% · циклів {rd(b / 'cycle_count') or '—'}"
            except Exception: pass
        self.hero(lay, "about", title)
        val = lambda t: (lambda l: (l.setProperty("role", "value"), l.setWordWrap(True), l.setMaximumWidth(330),
                                     l.setAlignment(Qt.AlignmentFlag.AlignRight | Qt.AlignmentFlag.AlignVCenter),
                                     l.setTextInteractionFlags(Qt.TextInteractionFlag.TextSelectableByMouse), l)[-1])(QLabel(t))
        info = [("Процесор", f"{cpu} · {cores} потоків" if cpu else ""), ("Графіка", gpu), ("Пам'ять", f"{mem / 1048576:.0f} ГБ" if mem else ""),
                ("Накопичувач", disk), ("Екран", disp), ("Батарея", bat)]
        lay.addWidget(self.create_card([SettingRow("", "", k, "", val(v)) for k, v in info if v]))
        self.section(lay, "Програмне забезпечення")
        sw_rows = [("mgOS", mg or "—"), ("Ядро Linux", os.uname().release), ("Hyprland", hv), ("Ім'я комп'ютера", os.uname().nodename),
                   ("Час роботи", upt)]
        lay.addWidget(self.create_card([SettingRow("", "", k, "", val(v)) for k, v in sw_rows if v]))
        lay.addWidget(self.create_card([
            SettingRow("", "", "Детальніше", "Навантаження, температури, оновлення", LinkButton("Відкрити", lambda: self.launch_app(
                f"echo show | socat - UNIX-CLIENT:{Path.home()}/.config/SYSui/about.sock"))),
            SettingRow("", "", "Привітання mgOS", "Показати знову екран першого входу (Esc — закрити)",
                       LinkButton("Показати", lambda: subprocess.Popen([str(Path.home() / ".config/SYSui/bin/welcome"), "--preview"],
                                                                       start_new_session=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))),
            SettingRow("", "", "Скопіювати звіт", "Усе з цієї сторінки — для підтримки чи форуму", LinkButton("Скопіювати", lambda: QApplication.clipboard().setText(
                "\n".join([title] + [f"{k}: {v}" for k, v in info + sw_rows if v])))),
        ]))
        return page

    # ---------------- застосування шпалер (як було) ----------------
    def on_wallpaper_selected(self, index):
        path = self.wp_model.items[index.row()]
        self.current_wallpaper = path
        self.wp_list.viewport().update()
        # Запускаємо зміну шпалер у фоні, щоб не фрізити UI на час роботи ffmpeg/wal
        threading.Thread(target=self.apply_actual_wallpaper, args=(path,), daemon=True).start()

    def apply_actual_wallpaper(self, path):
        import datetime
        LAST_WALLPAPER_FILE = os.path.expanduser("~/.cache/ignis/last_wallpaper.txt")
        
        # Логіка для динамічних
        target_path = path
        if os.path.isdir(path):
            hour = datetime.datetime.now().hour
            period = "morning" if 6 <= hour < 12 else "day" if 12 <= hour < 18 else "evening" if 18 <= hour < 22 else "night"
            for ext in ['jpg', 'png', 'jpeg', 'webp', 'mp4', 'webm', 'gif']:
                test = os.path.join(path, f"{period}.{ext}")
                if os.path.exists(test): 
                    target_path = test
                    break

        with open(LAST_WALLPAPER_FILE, "w") as f: f.write(path)
        subprocess.run(["pkill", "-x", "pixel_wallpaper"], stderr=subprocess.DEVNULL)
        
        ext = target_path.lower().split('.')[-1]
        is_video = ext in ['mp4', 'webm', 'gif']
        
        if is_video:
            subprocess.run("pkill -9 mpvpaper; killall awww-daemon; rm -f /tmp/mpv-socket", shell=True, stderr=subprocess.DEVNULL)
            anime4k_enabled = self.settings.get("wp_anime4k", False)
            # Оптимізована команда для мінімального споживання RAM:
            # - profile=wallpaper: легші M-шейдери, 30fps, cache=no, idle priority
            # - config=yes: дозволяємо mpv.conf, але задаємо профіль явно
            # - nvdec: вся декодування на GPU, CPU не навантажений
            # - demuxer-max-bytes=512KiB: буфер в RAM мінімальний
            if anime4k_enabled:
                mpv_opts = (
                    "profile=wallpaper "
                    "input-ipc-server=/tmp/mpv-socket "
                    "loop-file=inf "
                    "hwdec=auto-safe "
                    "no-audio "
                    "panscan=1.0 "
                    "cache=no "
                    "demuxer-max-bytes=512KiB "
                    "demuxer-max-back-bytes=128KiB"
                )
            else:
                mpv_opts = (
                    "config=no "
                    "glsl-shaders= "
                    "input-ipc-server=/tmp/mpv-socket "
                    "loop-file=inf "
                    "hwdec=auto-safe "
                    "no-audio "
                    "panscan=1.0 "
                    "cache=no "
                    "demuxer-max-bytes=512KiB "
                    "demuxer-max-back-bytes=128KiB"
                )
            # nice -n 19: знижуємо пріоритет CPU до мінімального (ігри/робота мають перевагу)
            os.system(f"nohup nice -n 19 mpvpaper -o '{mpv_opts}' '*' '{target_path}' >/dev/null 2>&1 &")
            safe_name = os.path.basename(target_path).replace(" ", "_")
            frame_target = os.path.expanduser(f"~/.cache/ignis/sddm_frame_{safe_name}.png")
            subprocess.run(f"ffmpeg -i '{target_path}' -ss 00:00:00.000 -vframes 1 '{frame_target}' -y", shell=True, stderr=subprocess.DEVNULL)
            wal_target = frame_target
        else:
            subprocess.run("pkill -9 mpvpaper; pgrep awww-daemon || (awww-daemon & sleep 0.5)", shell=True, stderr=subprocess.DEVNULL)
            subprocess.Popen(f"awww img '{target_path}' --resize crop --transition-type fade --transition-angle 30 --transition-fps 60 --transition-duration 2", shell=True)
            wal_target = target_path

        # Генеруємо кольори та рестартимо Waybar
        subprocess.run(f"wal -q -t -i '{wal_target}'", shell=True)
        subprocess.run("killall -SIGUSR2 waybar", shell=True)
        subprocess.run(f"{Path.home()}/.local/bin/mgos-wp-poster", shell=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)  # постер для входу/SDDM
        subprocess.Popen(["sudo", "-n", sync_sddm_path()])
        subprocess.Popen("ignis reload", shell=True) # Перезапуск Ignis для підтягування кольорів    


__all__ = [n for n in dir() if not n.startswith('__')]  # реекспорт усього (і _приватних) наступним модулям
