"""mgOS Налаштування → «Сховище» (#167): аналіз диска, категорії, дублі, давно не використане, рекомендації, видалення.
Сканер — окремий скрипт ~/.local/bin/mgos-storage-scan (запускається лише з цієї вкладки, не демон).
Видалення: тільки після кліку + діалогу; home → Кошик (gio trash), root-дії → pkexec або готова команда для копіювання.
Вся перевірка безпеки (чорний список, git, запущені процеси) — у сканері (`delete`/`rootcmd`), UI лише показує план."""
import os
import json
import time
import math
from pathlib import Path
from PyQt6.QtWidgets import (QApplication, QWidget, QHBoxLayout, QVBoxLayout, QLabel, QPushButton, QFrame, QDialog,
                             QPlainTextEdit, QTreeWidget, QTreeWidgetItem, QTableWidget, QTableWidgetItem, QHeaderView,
                             QLineEdit, QAbstractItemView, QSizePolicy)
from PyQt6.QtCore import Qt, QProcess, QRectF, QTimer, QPointF
from PyQt6.QtGui import QPainter, QColor, QPen, QBrush, QFont, QPainterPath
from mgset.theme import T, ACCENT
from mgset.simple_ui import StatusCard, SwitchRow, level_color, OK, WARN, BAD, OFF   # #168

HOME = str(Path.home())
SCANNER = str(Path.home() / ".local/bin/mgos-storage-scan")
CACHE = Path.home() / ".cache/mgos/storage.json"
LEVEL_COL = {"green": "#30d158", "yellow": "#ffcc00", "red": "#ff453a"}
LEVEL_TXT = {"green": "🟢 безпечно", "yellow": "🟡 перевірте", "red": "🔴 не рекомендується"}
LEVEL_WORD = {"green": "✓ Безпечно", "yellow": "! Спершу перевірте", "red": "✕ Не рекомендується"}
BIG_ROLE = {"row": "s_body", "desc": "s_desc", "value": "s_desc", "section": "s_head", "hero": "s_title"}   # #168


def hs(n):
    n = float(n or 0)
    for u in ("Б", "КБ", "МБ", "ГБ", "ТБ"):
        if abs(n) < 1024 or u == "ТБ":
            return ("%.0f %s" if u in ("Б", "КБ") else "%.1f %s") % (n, u)
        n /= 1024


def ago(ts):
    if not ts: return "—"
    d = (time.time() - ts) / 86400
    if d < 1: return "сьогодні"
    if d < 60: return "%d дн. тому" % d
    if d < 730: return "%d міс. тому" % (d / 30)
    return "%.1f р. тому" % (d / 365)


def short(p):
    return "~" + p[len(HOME):] if p.startswith(HOME) else p


KNOWN_PLACES = {"/usr": "Системні програми", "/usr/lib/modules": "Драйвери ядра Linux", "~/.local/share/mgos": "Файли mgOS",
                "~/Documents": "Ваші документи", "~/.local/bin": "Ваші програми і скрипти", "~/Downloads": "Завантаження"}


def human_title(t):
    """#168: заголовок без шляхів і жаргону → (людська назва, шлях або '')."""
    def base(p): return os.path.basename(p.rstrip("/")) or p
    for pre, fmt in (("Кеш: ", "Тимчасові файли програми «%s»"), ("Старий великий файл: ", "Старий великий файл «%s»"),
                     ("Можливий залишок: ", "Залишки видаленої програми «%s»")):
        if t.startswith(pre):
            p = t[len(pre):]; return fmt % base(p), p
    if t.startswith("Python venv: "):
        p = t[13:]; par = base(os.path.dirname(p.rstrip("/")))
        return "Робоче середовище Python%s" % ("" if par in ("~", "") else " у проєкті «%s»" % par), p
    if t.startswith("node_modules: "):
        p = t[14:]; return "Бібліотеки JavaScript у проєкті «%s»" % base(os.path.dirname(p.rstrip("/"))), p
    if t.startswith(("/", "~")):
        if t in KNOWN_PLACES: return KNOWN_PLACES[t], t
        if t.startswith("~/.config/"): return "Налаштування програми «%s»" % base(t), t
        return "Папка «%s»" % base(t), t
    for a, b in (("Пакети-сироти", "Зайві пакети після видалених програм"), ("Дампи аварій (coredump)", "Звіти про збої програм"),
                 ("Дублікати файлів", "Однакові файли")):
        t = t.replace(a, b)
    return t.replace(" груп)", " груп копій)"), ""


def _dead(w):
    try: w.isVisible(); return False
    except RuntimeError: return True


def col(c, a=255):
    q = QColor(c); q.setAlpha(a); return q


def lbl(text, role=None, wrap=False, sel=False):
    l = QLabel(text)
    if sel and not wrap:   # довгі шляхи не розпирають картку — обрізаються, повний текст у підказці
        l.setSizePolicy(QSizePolicy.Policy.Ignored, QSizePolicy.Policy.Preferred); l.setMinimumWidth(40); l.setToolTip(text)
    if role: l.setProperty("role", BIG_ROLE.get(role, role))   # #168: великий читний текст
    if wrap: l.setWordWrap(True)
    if sel: l.setTextInteractionFlags(Qt.TextInteractionFlag.TextSelectableByMouse)
    return l


class Card(QFrame):
    """Скляна картка як у решти налаштувань (малюється з T при кожному paint → світла/темна тема)."""
    def __init__(self, pad=12, spacing=8):
        super().__init__()
        self.lay = QVBoxLayout(self); self.lay.setContentsMargins(pad, pad, pad, pad); self.lay.setSpacing(spacing)

    def paintEvent(self, e):
        p = QPainter(self); p.setRenderHint(QPainter.RenderHint.Antialiasing)
        p.setPen(QPen(T["card_border"], 1)); p.setBrush(T["card"])
        p.drawRoundedRect(QRectF(self.rect()).adjusted(0.5, 0.5, -0.5, -0.5), 12, 12)


class Btn(QPushButton):
    def __init__(self, text, cb=None, color=None, small=False):
        super().__init__(text)
        self.setCursor(Qt.CursorShape.PointingHandCursor)
        self._color = color
        if cb: self.clicked.connect(cb)
        h = 34 if small else 40   # #168: великі зони натискання
        self.setFixedHeight(h)
        self.restyle()

    def restyle(self):
        c = self._color
        bg = col(c, 230).name(QColor.NameFormat.HexArgb) if c else T["ctrl"].name(QColor.NameFormat.HexArgb)
        fg = "white" if c else T["text"]
        self.setStyleSheet(f"QPushButton {{ background: {bg}; color: {fg}; border: none; border-radius: 10px; padding: 0 16px;"
                           f" font-size: 15px; font-weight: 600; }} QPushButton:disabled {{ color: {T['text2']}; }}"
                           f" QPushButton:hover {{ background: {(col(c, 255) if c else T['seg_sel']).name(QColor.NameFormat.HexArgb)}; }}")


class Bar(QWidget):
    """Тонка смуга прогресу/заповнення."""
    def __init__(self, h=8):
        super().__init__(); self.setFixedHeight(h); self.v = 0.0; self.color = None; self.busy = False; self._ph = 0
        self._t = QTimer(self); self._t.timeout.connect(self._tick)

    def set(self, v, color=None):
        self.v = max(0.0, min(1.0, v)); self.color = color; self.update()

    def set_busy(self, b):
        self.busy = b
        self._t.start(40) if b else self._t.stop()
        self.update()

    def _tick(self):
        self._ph = (self._ph + 0.02) % 1.0; self.update()

    def paintEvent(self, e):
        p = QPainter(self); p.setRenderHint(QPainter.RenderHint.Antialiasing)
        r = QRectF(self.rect()); rad = r.height() / 2
        p.setPen(Qt.PenStyle.NoPen); p.setBrush(T["track_off"]); p.drawRoundedRect(r, rad, rad)
        p.setBrush(QColor(self.color or ACCENT[0]))
        if self.busy and self.v <= 0:
            w = r.width() * 0.25; x = (r.width() + w) * self._ph - w
            p.drawRoundedRect(QRectF(max(0, x), 0, min(w, r.width() - max(0, x)), r.height()), rad, rad)
        elif self.v > 0:
            p.drawRoundedRect(QRectF(0, 0, max(r.height(), r.width() * self.v), r.height()), rad, rad)


class DiskRing(QWidget):
    """Кільце заповнення основного розділу."""
    def __init__(self, used, total, label):
        super().__init__(); self.used, self.total, self.label = used, total, label
        self.setFixedSize(132, 132)

    def paintEvent(self, e):
        p = QPainter(self); p.setRenderHint(QPainter.RenderHint.Antialiasing)
        r = QRectF(10, 10, 112, 112)
        frac = self.used / self.total if self.total else 0
        c = "#30d158" if frac < 0.75 else "#ffcc00" if frac < 0.9 else "#ff453a"
        p.setPen(QPen(T["track_off"], 12, cap=Qt.PenCapStyle.RoundCap)); p.drawArc(r, 0, 360 * 16)
        p.setPen(QPen(QColor(c), 12, cap=Qt.PenCapStyle.RoundCap)); p.drawArc(r, 90 * 16, -int(360 * 16 * frac))
        p.setPen(QColor(T["text"])); f = QFont(); f.setPixelSize(22); f.setBold(True); p.setFont(f)
        p.drawText(QRectF(0, 38, 132, 30), Qt.AlignmentFlag.AlignCenter, "%d%%" % round(frac * 100))
        f.setPixelSize(14); f.setBold(False); p.setFont(f); p.setPen(QColor(T["text2"]))
        p.drawText(QRectF(0, 68, 132, 20), Qt.AlignmentFlag.AlignCenter, self.label)


class Donut(QWidget):
    """Кільцева діаграма категорій + легенда; клік по сектору/рядку легенди → on_pick(cat)."""
    def __init__(self, cats, on_pick):
        super().__init__()
        self.cats = [c for c in cats if c["size"] > 0]
        self.total = sum(c["size"] for c in self.cats) or 1
        self.on_pick = on_pick; self.sel = None; self.hover = None
        self.setMouseTracking(True)
        self.rows = max(8, math.ceil(len(self.cats) / 2))
        self.setMinimumHeight(max(220, 22 * len(self.cats) + 16))
        self.setCursor(Qt.CursorShape.PointingHandCursor)

    def _ring(self):
        s = min(self.height() - 20, 200)
        return QRectF(10, (self.height() - s) / 2, s, s)

    def _legend_rect(self, i):
        x0 = self._ring().right() + 26
        return QRectF(x0, 8 + i * 22, self.width() - x0 - 6, 20)

    def _hit(self, pos):
        for i in range(len(self.cats)):
            if self._legend_rect(i).contains(pos): return i
        r = self._ring(); c = r.center()
        dx, dy = pos.x() - c.x(), pos.y() - c.y(); d = math.hypot(dx, dy)
        if r.width() / 2 - 30 <= d <= r.width() / 2 + 4:
            ang = (90 - math.degrees(math.atan2(-dy, dx))) % 360   # за годинниковою від 12-ї
            acc = 0
            for i, ct in enumerate(self.cats):
                acc += ct["size"] / self.total * 360
                if ang <= acc: return i
        return None

    def mouseMoveEvent(self, e):
        h = self._hit(e.position())
        if h != self.hover: self.hover = h; self.update()

    def leaveEvent(self, e):
        self.hover = None; self.update()

    def mousePressEvent(self, e):
        h = self._hit(e.position())
        if h is not None:
            self.sel = h; self.update(); self.on_pick(self.cats[h])

    def paintEvent(self, e):
        p = QPainter(self); p.setRenderHint(QPainter.RenderHint.Antialiasing)
        r = self._ring(); start = 90 * 16
        for i, c in enumerate(self.cats):
            span = -c["size"] / self.total * 360 * 16
            w = 30 if i in (self.hover, self.sel) else 24
            rr = r.adjusted(15, 15, -15, -15)
            p.setPen(QPen(QColor(c["color"]), w, cap=Qt.PenCapStyle.FlatCap))
            p.drawArc(rr, int(start), int(span) if abs(span) >= 16 else -16)
            start += span
        p.setPen(QColor(T["text"])); f = QFont(); f.setPixelSize(17); f.setBold(True); p.setFont(f)
        foc = self.cats[self.hover if self.hover is not None else self.sel] if (self.hover is not None or self.sel is not None) else None
        p.drawText(QRectF(r.x(), r.center().y() - 20, r.width(), 22), Qt.AlignmentFlag.AlignCenter, hs(foc["size"] if foc else self.total))
        f.setPixelSize(13); f.setBold(False); p.setFont(f); p.setPen(QColor(T["text2"]))
        p.drawText(QRectF(r.x() + 34, r.center().y() + 2, r.width() - 68, 30), Qt.AlignmentFlag.AlignHCenter | Qt.TextFlag.TextWordWrap,
                   foc["name"] if foc else "проскановано")
        f.setPixelSize(14)
        for i, c in enumerate(self.cats):
            lr = self._legend_rect(i)
            if i in (self.hover, self.sel):
                p.setPen(Qt.PenStyle.NoPen); p.setBrush(T["hover"]); p.drawRoundedRect(lr, 6, 6)
            p.setPen(Qt.PenStyle.NoPen); p.setBrush(QColor(c["color"]))
            p.drawRoundedRect(QRectF(lr.x() + 4, lr.y() + 5, 10, 10), 3, 3)
            f.setBold(i == self.sel); p.setFont(f); p.setPen(QColor(T["text"]))
            p.drawText(lr.adjusted(22, 0, -150, 0), Qt.AlignmentFlag.AlignVCenter, c["name"])
            p.setPen(QColor(T["text2"]))
            p.drawText(lr.adjusted(0, 0, -6, 0), Qt.AlignmentFlag.AlignVCenter | Qt.AlignmentFlag.AlignRight,
                       "%s  %4.1f%%" % (hs(c["size"]), c["size"] / self.total * 100))


class NumItem(QTableWidgetItem):
    def __init__(self, text, key):
        super().__init__(text); self.key = key

    def __lt__(self, other):
        return self.key < getattr(other, "key", 0)


class ConfirmDialog(QDialog):
    """Підтвердження зі списком і розміром. Повертає код кнопки в self.choice."""
    def __init__(self, parent, title, text, lines, buttons):
        super().__init__(parent)
        self.setWindowTitle(title); self.choice = None; self.resize(620, 420)
        self.setStyleSheet(f"QDialog {{ background: {T['card'].name()}; }}")
        v = QVBoxLayout(self)
        h = lbl(title, "hero"); v.addWidget(h)
        v.addWidget(lbl(text, "row", wrap=True, sel=True))
        if lines:
            ed = QPlainTextEdit("\n".join(lines)); ed.setReadOnly(True)
            ed.setStyleSheet(f"QPlainTextEdit {{ background: {T['field'].name(QColor.NameFormat.HexArgb)}; border-radius: 8px;"
                             f" color: {T['text']}; font-family: monospace; font-size: 13px; }}")
            v.addWidget(ed, 1)
        row = QHBoxLayout(); row.addStretch()
        for code, txt, color in buttons:
            b = Btn(txt, lambda _=False, c=code: self._pick(c), color)
            row.addWidget(b)
        v.addLayout(row)

    def _pick(self, c):
        self.choice = c; self.accept()


class PagesStorageMixin:
    ST_ADV = False   # #168: розширений режим сторінки «Сховище»
    # ---------- сторінка ----------
    def create_storage_page(self):
        page, lay = self.page_base("storage")
        self.hero(lay, "storage", "Показує, чим зайнятий диск, і допомагає безпечно звільнити місце. "
                                  "Без вашої згоди нічого не видаляється — файли спершу йдуть у Кошик.")
        self.page_words[self._building] += ["диск", "місце", "дублікати", "кеш", "видалити", "очистити", "сховище", "пакети", "сироти"]
        top = Card(12, 6)
        r = QHBoxLayout(); r.setSpacing(8)
        self._st_status = lbl("Диск ще не перевірено", "value", wrap=True)
        self._st_btn = Btn("Перевірити диск", lambda: self._st_scan(False), ACCENT[0])
        self._st_full = Btn("Ретельно", lambda: self._st_scan(True))
        self._st_full.setToolTip("Повна перевірка всього диска, 1–3 хвилини")
        self._st_cancel = Btn("Скасувати", self._st_cancel_scan); self._st_cancel.hide()
        r.addWidget(self._st_status, 1); r.addWidget(self._st_btn); r.addWidget(self._st_full); r.addWidget(self._st_cancel)
        top.lay.addLayout(r)
        self._st_bar = Bar(6); self._st_bar.hide(); top.lay.addWidget(self._st_bar)
        lay.addWidget(top)
        self._st_body = QWidget(); self._st_bl = QVBoxLayout(self._st_body)
        self._st_bl.setContentsMargins(0, 0, 0, 0); self._st_bl.setSpacing(10)
        lay.addWidget(self._st_body)
        self._st_proc = None; self._st_data = None; self._st_loaded = False; self._st_busy = []
        orig = page.showEvent
        def on_show(e, orig=orig):
            orig(e)
            if not self._st_loaded:
                self._st_loaded = True
                QTimer.singleShot(50, self._st_first_show)
        page.showEvent = on_show
        return page

    def _st_first_show(self):
        fresh = CACHE.exists() and time.time() - CACHE.stat().st_mtime < 86400
        if CACHE.exists(): self._st_load()
        if not fresh: self._st_scan(False)

    # ---------- скан ----------
    def _st_scan(self, full):
        if self._st_proc is not None: return
        pr = QProcess(self)
        self._st_proc = pr; self._st_used = 1; self._st_buf = b""
        pr.readyReadStandardOutput.connect(self._st_read)
        pr.finished.connect(self._st_done)
        self._st_btn.setEnabled(False); self._st_full.setEnabled(False); self._st_cancel.show()
        self._st_bar.show(); self._st_bar.set(0); self._st_bar.set_busy(True)
        self._st_status.setText("Перевіряю диск…" + (" Ретельна перевірка триває 1–3 хвилини." if full else ""))
        pr.start("python3", [SCANNER, "scan"] + (["--full"] if full else []))

    def _st_read(self):
        pr = self._st_proc
        if pr is None: return
        self._st_buf += bytes(pr.readAllStandardOutput())
        *lines, self._st_buf = self._st_buf.split(b"\n")
        for ln in lines:
            try: m = json.loads(ln)
            except Exception: continue
            t = m.get("t")
            if t == "start": self._st_used = max(1, m.get("used", 1))
            elif t == "p":
                self._st_bar.set(min(0.95, m["bytes"] / self._st_used / 1.5))
                self._st_status.setText("Перевіряю диск… переглянуто %d папок (%s)" % (m["dirs"], hs(m["bytes"])))
                self._st_status.setToolTip(short(m.get("path", "")))
            elif t == "phase":
                self._st_status.setText(m["phase"] + "…")

    def _st_cancel_scan(self):
        if self._st_proc is not None:
            self._st_canceled = True
            self._st_proc.terminate()

    def _st_done(self, code, _st):
        self._st_proc = None
        self._st_btn.setEnabled(True); self._st_full.setEnabled(True); self._st_cancel.hide()
        self._st_bar.set_busy(False); self._st_bar.hide()
        if getattr(self, "_st_canceled", False):
            self._st_canceled = False
            self._st_status.setText("Перевірку зупинено" + (" — показано попередній результат." if self._st_data else "."))
            return
        if code != 0:
            self._st_status.setText("Не вдалося перевірити диск. Натисніть «Перевірити диск» ще раз (код помилки %s)." % code); return
        self._st_load()

    # ---------- побудова ----------
    def _st_load(self):
        try: d = json.loads(CACHE.read_text())
        except Exception as e:
            self._st_status.setText("Не вдалося прочитати результат перевірки. Натисніть «Перевірити диск»."); self._st_status.setToolTip(str(e)); return
        self._st_data = d
        today = time.strftime("%d.%m") == time.strftime("%d.%m", time.localtime(d["time"]))
        self._st_status.setText("Перевірено %s." % (time.strftime("сьогодні о %H:%M" if today else "%d.%m о %H:%M", time.localtime(d["time"]))))
        self._st_status.setToolTip("Скан: %s · %d каталогів за %.0f с%s" % (
            "повний" if d.get("full") else "інкрементальний",
            d.get("dirs", 0), d.get("took", 0), " · без root недоступно %d каталогів" % d["denied"] if d.get("denied") else ""))
        while self._st_bl.count():
            it = self._st_bl.takeAt(0)
            w = it.widget()
            if w is not None: w.deleteLater()
        B = self._st_bl
        # #168: простий режим — підсумок, що займає місце, що можна звільнити; решта — у «Розширеному режимі»
        B.addWidget(self._st_summary(d))
        self._st_sec(B, "Що можна звільнити"); B.addWidget(lbl("Почніть із зелених пунктів — їх можна видалити без ризику.", "desc", wrap=True))
        B.addWidget(self._st_recs(d))
        # #169: однакові файли — у простому режимі, згруповані за джерелом (≤10 карток), а не 60 сторінок копій
        self._st_sec(B, "Однакові файли (дублікати)"); B.addWidget(self._st_dupes(d))
        self._st_sec(B, "Що займає місце"); B.addWidget(self._st_cats(d))
        adv_card = Card(18, 0)
        adv_row = SwitchRow("Розширений режим", "Розділи диска, усі папки і файли, однакові файли (дублікати), пакети — для тих, хто хоче розібратися глибше.",
                            "st_adv", PagesStorageMixin.ST_ADV, lambda _k, on: self._st_set_adv(on))
        adv_card.lay.addWidget(adv_row); B.addSpacing(6); B.addWidget(adv_card)
        self._st_adv = QWidget(); A = QVBoxLayout(self._st_adv); A.setContentsMargins(0, 0, 0, 0); A.setSpacing(10)
        self._st_sec(A, "Розділи диска"); A.addWidget(self._st_disks(d))
        self._st_sec(A, "Найбільші папки і файли"); A.addWidget(self._st_tree(d))
        self._st_sec(A, "Повтори бібліотек і версій програм"); A.addWidget(self._st_libdup(d))
        self._st_sec(A, "Програми: коли встановлено, коли використано, розмір"); A.addWidget(self._st_table(d))
        self._st_adv.setVisible(PagesStorageMixin.ST_ADV)
        B.addWidget(self._st_adv)

    def _st_set_adv(self, on):
        PagesStorageMixin.ST_ADV = on
        if getattr(self, "_st_adv", None) is not None: self._st_adv.setVisible(on)
        for x in getattr(self, "_st_paths", []):
            if not _dead(x): x.setVisible(on)

    def _st_summary(self, d):
        """ПІДСУМОК: скільки вільно (кільце) і скільки можна безпечно звільнити — одним реченням."""
        disks = sorted(d.get("disks", []), key=lambda x: -x["total"])
        sc = StatusCard()
        if not disks:
            sc.set(OFF, "Немає даних про диск", "Натисніть «Перевірити диск» угорі."); return sc
        m = disks[0]
        free = m["free"] / m["total"] if m["total"] else 0
        lv = OK if free > 0.25 else WARN if free > 0.10 else BAD
        safe = d.get("safe", 0)
        head = {OK: "Місця достатньо", WARN: "Місця стає мало", BAD: "Диск майже заповнений"}[lv]
        body = "Вільно %s з %s." % (hs(m["free"]), hs(m["total"]))
        body += (" Можна безпечно звільнити ще ≈ %s — це кеші й тимчасові файли (список нижче)." % hs(safe)) if safe else " Звільняти нічого не потрібно."
        sc.set(lv, head, body)
        sc.extra.addWidget(DiskRing(m["used"], m["total"], "зайнято")); sc.extra.addStretch()
        return sc

    def _st_sec(self, B, title):
        l = lbl(title, "section"); B.addSpacing(4); B.addWidget(l)

    def _st_disks(self, d):
        c = Card(14, 8)
        disks = sorted(d.get("disks", []), key=lambda x: -x["total"])
        if not disks: c.lay.addWidget(lbl("Немає даних", "desc")); return c
        main = disks[0]
        row = QHBoxLayout(); row.setSpacing(16)
        row.addWidget(DiskRing(main["used"], main["total"], "зайнято"))
        info = QVBoxLayout(); info.setSpacing(3)
        info.addWidget(lbl("<b>%s</b> · %s · %s" % (main["dev"], main["fs"], ", ".join(main.get("mounts", [])[:6])), "row", wrap=True))
        info.addWidget(lbl("Усього %s · зайнято %s · вільно %s" % (hs(main["total"]), hs(main["used"]), hs(main["free"])), "row"))
        b = main.get("btrfs") or {}
        if b:
            parts = []
            for k, n in (("data", "дані"), ("metadata", "метадані"), ("system", "system")):
                if k in b: parts.append("%s %s: %s / %s" % (n, b[k][0], hs(b[k][2]), hs(b[k][1])))
            info.addWidget(lbl(" · ".join(parts), "desc", wrap=True))
            if "Device unallocated" in b:
                info.addWidget(lbl("Нерозподілено: %s · вільно (оцінка btrfs): %s" % (hs(b["Device unallocated"]), hs(b.get("Free (estimated)", 0))), "desc"))
        if main.get("subvols"):
            info.addWidget(lbl("Підтоми: " + ", ".join("%s → %s" % (s[1] or "?", s[0]) for s in main["subvols"]), "desc", wrap=True))
        extra = []
        if main.get("compress"): extra.append("стиснення %s" % main["compress"])
        sc, used = d.get("scanned", 0), d.get("used", 0)
        if sc > used: extra.append("файли займали б %s без стиснення/reflink — економія ≈ %s" % (hs(sc), hs(sc - used)))
        elif used > sc: extra.append("невраховано %s (метадані, снапшоти, каталоги без доступу)" % hs(used - sc))
        snaps = main.get("snapshots")
        extra.append("снапшоти: %s" % ("%d" % snaps if snaps is not None else
                                        ("є каталоги " + ", ".join(d.get("snapshots", [])) if d.get("snapshots") else "не знайдено (точний список — лише з root)")))
        info.addWidget(lbl(" · ".join(extra), "desc", wrap=True))
        if d.get("noatime"):
            info.addWidget(lbl("Розділ змонтовано з noatime — «останнє використання» оцінюється за часом зміни файлів (mtime).", "desc", wrap=True))
        info.addStretch()
        row.addLayout(info, 1)
        c.lay.addLayout(row)
        for x in disks[1:]:
            h = QHBoxLayout()
            h.addWidget(lbl("%s (%s)" % (x["mount"], x["fs"]), "row")); h.addStretch()
            h.addWidget(lbl("%s / %s" % (hs(x["used"]), hs(x["total"])), "value"))
            c.lay.addLayout(h)
            br = Bar(6); br.set(x["used"] / x["total"] if x["total"] else 0); c.lay.addWidget(br)
        return c

    def _st_cats(self, d):
        c = Card(12, 8)
        det = QWidget(); dl = QVBoxLayout(det); dl.setContentsMargins(4, 0, 4, 0); dl.setSpacing(2)
        def pick(cat):
            while dl.count():
                w = dl.takeAt(0).widget()
                if w: w.deleteLater()
            dl.addWidget(lbl("<b>%s</b> — %s. Найбільші місця:" % (cat["name"], hs(cat["size"])), "row"))
            for p, s in cat.get("top", [])[:12]:
                h = QWidget(); hl = QHBoxLayout(h); hl.setContentsMargins(0, 0, 0, 0)
                hl.addWidget(lbl(p, "desc", sel=True), 1); hl.addWidget(lbl(hs(s), "value"))
                dl.addWidget(h)
            if not cat.get("top"): dl.addWidget(lbl("Окремих великих каталогів немає", "desc"))
        c.lay.addWidget(Donut(d.get("cats", []), pick))
        c.lay.addWidget(det)
        c.lay.addWidget(lbl("Клікніть категорію, щоб побачити, де саме лежать дані. Розміри — як на диску до стиснення btrfs.", "desc", wrap=True))
        return c

    # ---------- рекомендації ----------
    def _st_recs(self, d):
        c = Card(10, 4)
        recs = d.get("recs", [])
        self._st_rec_page = 0
        box = QWidget(); bl = QVBoxLayout(box); bl.setContentsMargins(0, 0, 0, 0); bl.setSpacing(4)
        c.lay.addWidget(box)
        more = Btn("Показати ще", None, small=True)
        c.lay.addWidget(more, 0, Qt.AlignmentFlag.AlignHCenter)
        def render():
            n = 6 * (self._st_rec_page + 1)   # #168: мінімум елементів — 6, далі «Показати ще»
            while bl.count():
                w = bl.takeAt(0).widget()
                if w: w.deleteLater()
            for r in recs[:n]: bl.addWidget(self._st_rec_row(r))
            more.setVisible(len(recs) > n)
        def nxt():
            self._st_rec_page += 1; render()
        more.clicked.connect(nxt)
        render()
        if not recs: c.lay.addWidget(lbl("Рекомендацій немає — диск охайний.", "desc"))
        return c

    def _st_rec_row(self, r):
        w = QWidget(); ov = QVBoxLayout(w); ov.setContentsMargins(4, 8, 4, 8); ov.setSpacing(4)
        h = QHBoxLayout(); h.setSpacing(10); ov.addLayout(h)
        lvc = level_color({"green": OK, "yellow": WARN, "red": BAD}[r["level"]]).name()
        dot = QLabel("●"); dot.setStyleSheet("color: %s; font-size: 18px;" % lvc); dot.setFixedWidth(18)
        dot.setToolTip(LEVEL_TXT[r["level"]])
        h.addWidget(dot, 0, Qt.AlignmentFlag.AlignTop)
        v = QVBoxLayout(); v.setSpacing(2)
        ttl, where = human_title(r["title"])   # #168: без шляхів у простому режимі
        tl = lbl("<b>%s</b>" % ttl, "row", wrap=True); tl.setToolTip(where); v.addWidget(tl)
        v.addWidget(lbl("<span style='color:%s;font-weight:700'>%s</span>" % (lvc, LEVEL_WORD[r["level"]]), "desc"))
        h.addLayout(v, 1)
        # пояснення — на всю ширину під рядком (у вузькій колонці поруч з кнопкою текст обрізався)
        why = r["why"].replace("Кеш застосунку, створюється заново автоматично",
                               "програма зберігає тут копії для швидкості й сама створить їх знову").replace("(blake2b), жорсткі посилання/reflink не враховано", "— це копії одного й того самого файлу")
        for t in ("Чому: " + why, "Якщо видалити: " + r["effect"]):
            l = lbl(t, "desc", wrap=True); l.setContentsMargins(28, 0, 0, 0); ov.addWidget(l)
        if where:   # шлях — лише в Розширеному режимі
            pl = lbl("Де лежить: " + where, "desc", sel=True); pl.setContentsMargins(28, 0, 0, 0)
            pl.setVisible(PagesStorageMixin.ST_ADV); ov.addWidget(pl)
            self._st_paths = [x for x in getattr(self, "_st_paths", []) if not _dead(x)] + [pl]
        h.addWidget(lbl("<b>%s</b>" % hs(r["size"]), "row"), 0, Qt.AlignmentFlag.AlignTop)
        k = r["kind"]
        if k in ("trash", "root", "trash-empty") and r["level"] != "red":
            b = Btn("В Кошик" if k == "trash" else "Очистити", None, "#ff453a" if r["level"] == "green" else "#ff9f0a", small=True)
            b.clicked.connect(lambda _=False, r=r, b=b: self._st_act(r, b))
            h.addWidget(b, 0, Qt.AlignmentFlag.AlignTop)
        elif k == "dupes":
            h.addWidget(lbl("див. «Однакові файли»\nнижче", "desc"), 0, Qt.AlignmentFlag.AlignTop)
        return w

    def _st_act(self, r, btn):
        k = r["kind"]
        if k == "trash": self._st_trash(r["paths"], btn)
        elif k == "root": self._st_root(r["rkind"], btn)
        elif k == "trash-empty":
            dl = ConfirmDialog(self, "Очистити Кошик", "Буде остаточно видалено вміст Кошика (%s). Відновити буде неможливо." % hs(r["size"]),
                               [], [("no", "Скасувати", None), ("yes", "Очистити Кошик", "#ff453a")])
            dl.exec()
            if dl.choice == "yes":
                self._st_run(["trash-empty", "--apply"], lambda res: self._st_after(btn, res.get("ok"), res.get("err", "")))

    def _st_run(self, args, cb):
        """Неблокуючий виклик сканера; cb(json)."""
        pr = QProcess(self)
        self._st_busy.append(pr)
        def fin(*_a):
            out = bytes(pr.readAllStandardOutput()).decode("utf-8", "replace").strip().splitlines()
            try: res = json.loads(out[-1]) if out else {}
            except Exception: res = {"ok": False, "err": "\n".join(out)[-300:]}
            if pr in self._st_busy: self._st_busy.remove(pr)
            cb(res)
        pr.finished.connect(fin)
        pr.start("python3", [SCANNER] + args)

    def _st_trash(self, paths, btn=None):
        if btn: btn.setEnabled(False); btn.setText("Перевірка…")
        def planned(res):
            items = res.get("items", [])
            ok = [i for i in items if i["ok"]]; bad = [i for i in items if not i["ok"]]
            lines = ["✔ %s  (%s)" % (short(i["path"]), hs(i["size"])) for i in ok] + \
                    ["⛔ %s — %s" % (short(i["path"]), i["reason"]) for i in bad]
            if btn: btn.setEnabled(True); btn.setText("В Кошик")
            if not ok:
                ConfirmDialog(self, "Видалення заблоковано", "Жоден шлях не можна видалити з міркувань безпеки:", lines,
                              [("ok", "Зрозуміло", None)]).exec(); return
            dl = ConfirmDialog(self, "Перемістити в Кошик?",
                               "Буде переміщено в Кошик %d об'єкт(ів), звільниться ≈ %s після очищення Кошика. "
                               "Відновити можна з Кошика." % (len(ok), hs(res.get("total", 0))) +
                               (" Заблоковані рядки (⛔) не чіпаються." if bad else ""),
                               lines, [("no", "Скасувати", None), ("yes", "В Кошик", "#ff453a")])
            dl.exec()
            if dl.choice != "yes": return
            if btn: btn.setEnabled(False); btn.setText("…")
            self._st_run(["delete", "--apply", "--"] + [i["path"] for i in ok],
                         lambda r2: self._st_after(btn, all(i.get("done") for i in r2.get("items", []) if i["ok"]),
                                                   "; ".join(i.get("reason", "") for i in r2.get("items", []) if i["ok"] and not i.get("done"))))
        self._st_run(["delete", "--"] + list(paths), planned)

    def _st_root(self, kind, btn):
        def planned(res):
            if not res.get("ok"):
                ConfirmDialog(self, "Нічого робити", res.get("reason", ""), [], [("ok", "OK", None)]).exec(); return
            cmd = res["cmd"]
            if not res.get("perms"):
                ic = res.get("install_cmd", "")
                dl = ConfirmDialog(self, "Права не видано",
                                   "Щоб чистити сховище без пароля, один раз видайте права (polkit). Виконайте в терміналі:",
                                   [ic, "", "Або виконайте дію вручну:", cmd],
                                   [("no", "Закрити", None), ("copy", "Видати права (копіювати команду)", "#ff453a")])
                dl.exec()
                if dl.choice == "copy":
                    QApplication.clipboard().setText(ic)
                    if btn: btn.setText("Команду скопійовано")
                return
            dl = ConfirmDialog(self, "Очистити сховище?",
                               "Буде виконано з правами адміністратора (без пароля, лише білий список дій):",
                               [cmd] + (["", "Пакети: " + " ".join(res["argv"][3:])] if kind == "orphans" else []),
                               [("no", "Скасувати", None), ("copy", "Копіювати команду", None), ("yes", "Виконати", "#ff453a")])
            dl.exec()
            if dl.choice == "copy":
                QApplication.clipboard().setText(cmd); btn.setText("Скопійовано")
            elif dl.choice == "yes":
                btn.setEnabled(False); btn.setText("pkexec…")
                def done(r2):
                    if not r2.get("ok"):
                        QApplication.clipboard().setText(cmd)
                        ConfirmDialog(self, "Не виконано", "pkexec не спрацював або скасовано. Команду скопійовано — виконайте в терміналі:",
                                      [cmd, "", r2.get("err", "")], [("ok", "OK", None)]).exec()
                    self._st_after(btn, r2.get("ok"), r2.get("err", ""))
                self._st_run(["rootcmd", kind, "--apply"], done)
        self._st_run(["rootcmd", kind], planned)

    def _st_after(self, btn, ok, err):
        if btn is not None:
            try:
                btn.setEnabled(not ok); btn.setText("Готово ✓" if ok else "Помилка"); btn.setToolTip(err or "")
            except RuntimeError: pass
        if ok: QTimer.singleShot(400, lambda: self._st_scan(False))

    # ---------- дерево ----------
    def _st_tree(self, d):
        c = Card(8, 6)
        tw = QTreeWidget(); tw.setColumnCount(3); tw.setHeaderLabels(["Назва", "Розмір", "Змінено"])
        tw.setMinimumHeight(360); tw.setAlternatingRowColors(False); tw.setUniformRowHeights(True)
        tw.setStyleSheet(f"QTreeWidget {{ background: transparent; border: none; color: {T['text']}; font-size: 14px; }}"
                         f" QHeaderView::section {{ background: transparent; color: {T['text2']}; border: none; padding: 3px; }}"
                         f" QTreeWidget::item:selected {{ background: {QColor(ACCENT[0]).name()}; color: white; }}")
        hd = tw.header(); hd.setSectionResizeMode(0, QHeaderView.ResizeMode.Stretch)
        hd.setSectionResizeMode(1, QHeaderView.ResizeMode.ResizeToContents); hd.setSectionResizeMode(2, QHeaderView.ResizeMode.ResizeToContents)
        root = d.get("tree") or {}
        tot = root.get("s", 1) or 1
        def mk(parent, node, path):
            it = QTreeWidgetItem(parent, ["📁 " + node["n"], hs(node["s"]), ago(node.get("m"))])
            it.setData(0, Qt.ItemDataRole.UserRole, (node, path))
            it.setToolTip(0, short(path) + "  (%.1f%% від проскан.)" % (node["s"] / tot * 100))
            it.setTextAlignment(1, Qt.AlignmentFlag.AlignRight | Qt.AlignmentFlag.AlignVCenter)
            if node.get("c") or node.get("f"):
                QTreeWidgetItem(it, ["…"])   # заглушка для лінивого розкриття
            return it
        def expand(it):
            data = it.data(0, Qt.ItemDataRole.UserRole)
            if not data or (it.childCount() == 1 and it.child(0).text(0) != "…"): return
            if it.childCount() != 1 or it.child(0).text(0) != "…": return
            it.takeChildren()
            node, path = data
            items = [("d", ch) for ch in node.get("c", [])] + [("f", f) for f in node.get("f", [])]
            items.sort(key=lambda x: -(x[1]["s"] if x[0] == "d" else x[1][1]))
            for kind, x in items:
                if kind == "d": mk(it, x, (path.rstrip("/") + "/" + x["n"]))
                else:
                    fi = QTreeWidgetItem(it, ["📄 " + x[0], hs(x[1]), ago(x[2])])
                    fi.setToolTip(0, short(path.rstrip("/") + "/" + x[0]))
                    fi.setTextAlignment(1, Qt.AlignmentFlag.AlignRight | Qt.AlignmentFlag.AlignVCenter)
            if node.get("o"):
                QTreeWidgetItem(it, ["… інші дрібніші каталоги", hs(node["o"]), ""])
        tw.itemExpanded.connect(expand)
        if root:
            r0 = mk(tw, root, "/"); r0.setExpanded(True)
            h = d.get("home")
            if h:   # одразу розкрити шлях до домашнього каталогу
                cur = r0
                for part in h.strip("/").split("/"):
                    expand(cur)
                    nxt = next((cur.child(i) for i in range(cur.childCount()) if cur.child(i).text(0) == "📁 " + part), None)
                    if nxt is None: break
                    nxt.setExpanded(True); cur = nxt
        c.lay.addWidget(tw)
        # топ файлів
        c.lay.addWidget(lbl("<b>Найбільші файли</b>", "row"))
        for f in d.get("top_files", [])[:12]:
            w = QWidget(); hl = QHBoxLayout(w); hl.setContentsMargins(2, 0, 2, 0); hl.setSpacing(8)
            hl.addWidget(lbl(f["path"], "desc", sel=True), 1)
            hl.addWidget(lbl(ago(f["mtime"]), "desc")); hl.addWidget(lbl(hs(f["size"]), "value"))
            if f["path"].startswith("~/"):
                p = HOME + f["path"][1:]
                b = Btn("В кошик", None, small=True); b.clicked.connect(lambda _=False, p=p, b=b: self._st_trash([p], b))
                hl.addWidget(b)
            c.lay.addWidget(w)
        return c

    # ---------- дублікати ----------
    def _st_dupes(self, d):
        if d.get("dupe_sources") is not None:   # #169: групи за джерелом + «Об'єднати копії» (mgset/storage_dupes.py)
            from mgset.storage_dupes import DupesView
            return DupesView(self, d)
        c = Card(10, 4)
        groups = d.get("dupes", [])
        c.lay.addWidget(lbl("Знайдено <b>%d</b> груп однакових файлів ≥ 1 МБ, зайво ≈ <b>%s</b>. Порівняння: розмір → blake2b; "
                            "жорсткі посилання та reflink-копії btrfs не вважаються дублем. 🔒 — захищена копія (лишається)." %
                            (d.get("dupes_total", 0), hs(d.get("dupes_waste", 0))), "row", wrap=True))
        box = QWidget(); bl = QVBoxLayout(box); bl.setContentsMargins(0, 0, 0, 0); bl.setSpacing(6)
        c.lay.addWidget(box)
        nav = QHBoxLayout(); prev = Btn("‹", None, small=True); nxt = Btn("›", None, small=True); pl = lbl("", "desc")
        nav.addStretch(); nav.addWidget(prev); nav.addWidget(pl); nav.addWidget(nxt); nav.addStretch()
        c.lay.addLayout(nav)
        st = {"p": 0}; per = 8
        pages = max(1, math.ceil(len(groups) / per))
        def render():
            while bl.count():
                w = bl.takeAt(0).widget()
                if w: w.deleteLater()
            for g in groups[st["p"] * per:(st["p"] + 1) * per]:
                w = QWidget(); v = QVBoxLayout(w); v.setContentsMargins(4, 4, 4, 4); v.setSpacing(1)
                hh = QHBoxLayout()
                hh.addWidget(lbl("<b>%d копій × %s</b>" % (len(g["files"]), hs(g["size"])), "row")); hh.addStretch()
                prot = g.get("prot") or [False] * len(g["files"])
                victims = [p for i, p in enumerate(g["files"]) if i > 0 and not prot[i]]
                if victims:
                    b = Btn("Лишити першу, решту в кошик (%s)" % hs(g["size"] * len(victims)), None, "#ff9f0a", small=True)
                    b.clicked.connect(lambda _=False, v_=victims, b=b: self._st_trash(v_, b))
                    hh.addWidget(b)
                else:
                    hh.addWidget(lbl("усі зайві копії захищені", "desc"))
                v.addLayout(hh)
                for i, p in enumerate(g["files"]):
                    mark = "🔒 " if prot[i] else ("★ " if i == 0 else "  ")
                    v.addWidget(lbl(mark + short(p) + ("   ← лишається" if i == 0 else ""), "desc", sel=True))
                bl.addWidget(w)
            pl.setText("%d / %d" % (st["p"] + 1, pages))
            prev.setEnabled(st["p"] > 0); nxt.setEnabled(st["p"] < pages - 1)
        prev.clicked.connect(lambda: (st.__setitem__("p", max(0, st["p"] - 1)), render()))
        nxt.clicked.connect(lambda: (st.__setitem__("p", min(pages - 1, st["p"] + 1)), render()))
        render()
        return c

    # ---------- дублі бібліотек ----------
    def _st_libdup(self, d):
        c = Card(12, 4)
        L = d.get("libdup", {})
        sec = [("venv", "Python venv", "Кожен venv — окрема копія бібліотек"), ("node", "node_modules (верхнього рівня)", "Кожен проєкт тягне свої пакети"),
               ("electron", "Вбудовані Chromium/Electron (CEF)", "Застосунки, що несуть власний браузерний рушій"),
               ("qt", "Вбудовані копії Qt", "Застосунки з власною Qt поза /usr/lib"), ("wine", "Wine-префікси", "Кожен префікс — окремий «Windows»"),
               ("proton", "Версії Proton / сумісності", ""), ("kernels", "Ядра (/usr/lib/modules)", "Тримайте щонайменше одне робоче + запасне"),
               ("toolchains", "Rust toolchains", ""), ("flatpak", "Flatpak runtimes", "")]
        any_ = False
        for k, title, why in sec:
            items = L.get(k) or []
            if not items: continue
            any_ = True
            tot = sum(i["size"] for i in items)
            c.lay.addWidget(lbl("<b>%s</b> — %d шт., %s%s" % (title, len(items), hs(tot), (" · " + why) if why else ""), "row", wrap=True))
            for i in sorted(items, key=lambda x: -x["size"])[:8]:
                h = QWidget(); hl = QHBoxLayout(h); hl.setContentsMargins(14, 0, 2, 0)
                hl.addWidget(lbl(short(i["path"]), "desc", sel=True), 1)
                hl.addWidget(lbl("змін. " + ago(i.get("mtime")), "desc")); hl.addWidget(lbl(hs(i["size"]), "value"))
                c.lay.addWidget(h)
            if len(items) > 8: c.lay.addWidget(lbl("   … ще %d" % (len(items) - 8), "desc"))
        pm = L.get("pacman_multi") or []
        pc = d.get("pacman_cache") or {}
        c.lay.addWidget(lbl("<b>Кеш pacman</b> — старих версій %s (%d файлів), поточних %s%s" % (
            hs(pc.get("old", 0)), pc.get("oldn", 0), hs(pc.get("keep", 0)),
            ("; кілька версій: " + ", ".join("%s×%d" % (n, k) for n, k, s in pm[:10])) if pm else ""), "row", wrap=True))
        if not any_: c.lay.addWidget(lbl("Дублів бібліотек не знайдено", "desc"))
        return c

    # ---------- таблиця ----------
    def _st_table(self, d):
        c = Card(8, 6)
        fl = QHBoxLayout()
        q = QLineEdit(); q.setPlaceholderText("Фільтр за назвою…"); fl.addWidget(q, 1)
        chips = {}
        for code, txt in (("all", "Усе"), ("pkg", "Пакети"), ("app", "З ярликом"), ("orphan", "Сироти"),
                          ("data", "Дані застосунків"), ("left", "Залишки"), ("old", "Давно (>90 дн.)")):
            b = QPushButton(txt); b.setCheckable(True); b.setCursor(Qt.CursorShape.PointingHandCursor); b.setFixedHeight(32)
            b.setStyleSheet(f"QPushButton {{ background: {T['ctrl'].name(QColor.NameFormat.HexArgb)}; border: none; border-radius: 6px;"
                            f" padding: 0 10px; font-size: 14px; color: {T['text']}; }}"
                            f" QPushButton:checked {{ background: {ACCENT[0]}; color: white; }}")
            chips[code] = b; fl.addWidget(b)
        chips["all"].setChecked(True)
        c.lay.addLayout(fl)
        tb = QTableWidget(); tb.setColumnCount(6)
        tb.setHorizontalHeaderLabels(["Назва", "Тип", "Розмір", "Встановлено", "Використано", "Потрібен для"])
        tb.setEditTriggers(QAbstractItemView.EditTrigger.NoEditTriggers); tb.setSelectionBehavior(QAbstractItemView.SelectionBehavior.SelectRows)
        tb.verticalHeader().setVisible(False); tb.setShowGrid(False); tb.setMinimumHeight(420); tb.setWordWrap(False)
        tb.setStyleSheet(f"QTableWidget {{ background: transparent; border: none; color: {T['text']}; font-size: 14px; }}"
                         f" QHeaderView::section {{ background: transparent; color: {T['text2']}; border: none; padding: 3px; font-weight: 600; }}"
                         f" QTableWidget::item:selected {{ background: {ACCENT[0]}; color: white; }}")
        hd = tb.horizontalHeader(); hd.setSectionResizeMode(0, QHeaderView.ResizeMode.Stretch)
        for i, wdt in ((1, 112), (2, 72), (3, 80), (4, 96), (5, 90)):
            hd.setSectionResizeMode(i, QHeaderView.ResizeMode.Interactive); tb.setColumnWidth(i, wdt)
        tb.setHorizontalScrollBarPolicy(Qt.ScrollBarPolicy.ScrollBarAlwaysOff); tb.setTextElideMode(Qt.TextElideMode.ElideMiddle)
        rows = []
        now = time.time()
        for p in d.get("pkgs", []):
            last = p.get("last") or 0
            kind = "пакет" + (" (залежність)" if p["dep"] else "")
            tags = {"pkg"} | ({"app"} if p.get("app") else set()) | ({"orphan"} if p.get("orphan") else set())
            if (last and now - last > 90 * 86400) or (not last and now - p["inst"] > 90 * 86400 and d.get("noatime")): tags.add("old")
            rows.append((p["name"] + ("  ⚠ сирота" if p.get("orphan") else ""), kind, p["size"], p["inst"], last,
                         ", ".join(p.get("req", [])[:6]) + (" …" if p.get("nreq", 0) > 6 else ""), tags,
                         p.get("desc", "") + "\nВерсія: " + p.get("ver", "")))
        for a in d.get("appdirs", []):
            tags = {"data"} | ({"left"} if a.get("leftover") else set())
            last = max(a.get("mtime", 0), a.get("atime", 0))
            if now - last > 90 * 86400: tags.add("old")
            rows.append((a["name"] + ("  ⚠ залишок?" if a.get("leftover") else ""), "дані " + a["base"], a["size"], 0, last, "", tags, a["path"]))
        for k, t in (("venv", "venv"), ("node", "node_modules")):
            for a in (d.get("libdup", {}).get(k) or []):
                tags = {"data"} | ({"old"} if now - a["mtime"] > 90 * 86400 else set())
                rows.append(("/".join(short(a["path"]).split("/")[-2:]), t, a["size"], 0, a["mtime"], "", tags, a["path"]))
        tb.setSortingEnabled(False); tb.setRowCount(len(rows))
        for i, (n, kind, size, inst, last, req, tags, tip) in enumerate(rows):
            it = QTableWidgetItem(n); it.setToolTip(tip); it.setData(Qt.ItemDataRole.UserRole, tags)
            tb.setItem(i, 0, it); tb.setItem(i, 1, QTableWidgetItem(kind))
            si = NumItem(hs(size), size); si.setTextAlignment(Qt.AlignmentFlag.AlignRight | Qt.AlignmentFlag.AlignVCenter); tb.setItem(i, 2, si)
            tb.setItem(i, 3, NumItem(time.strftime("%d.%m.%Y", time.localtime(inst)) if inst else "—", inst))
            tb.setItem(i, 4, NumItem(ago(last), last))
            ri = QTableWidgetItem(req or "—"); ri.setToolTip(req); tb.setItem(i, 5, ri)
        tb.setSortingEnabled(True); tb.sortItems(2, Qt.SortOrder.DescendingOrder)
        def apply_filter(*_a):
            txt = q.text().lower().strip()
            on = [k for k, b in chips.items() if b.isChecked() and k != "all"]
            for r in range(tb.rowCount()):
                it = tb.item(r, 0); tags = it.data(Qt.ItemDataRole.UserRole) or set()
                vis = (not txt or txt in it.text().lower()) and all(k in tags for k in on)
                tb.setRowHidden(r, not vis)
        def chip(code):
            if code == "all":
                for k, b in chips.items(): b.setChecked(k == "all")
            else:
                chips["all"].setChecked(not any(b.isChecked() for k, b in chips.items() if k != "all"))
            apply_filter()
        for code, b in chips.items(): b.clicked.connect(lambda _=False, c_=code: chip(c_))
        q.textChanged.connect(apply_filter)
        c.lay.addWidget(tb)
        c.lay.addWidget(lbl("Встановлено — з бази pacman. «Використано» — atime виконуваних файлів пакета"
                            + (" (недоступно: noatime — для пакетів показано «—»)" if d.get("noatime") else "")
                            + "; для даних — найсвіжіша зміна файлів. Пакети видаляйте через рекомендацію «Сироти» або pacman.",
                            "desc", wrap=True))
        return c
