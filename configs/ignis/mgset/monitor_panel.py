"""mgOS Налаштування — сторінка «Моніторинг» простою мовою (#163, #165, #166; Apple-стиль #168).
Простий режим: ПІДСУМОК (велика картка стану) → «Зараз» → «Що робити» → 2 графіки → «Що записувати».
Розширений режим (перемикач): усі графіки, вибір системи, список подій з фільтром. Технічне — під «Докладніше для майстрів».
Дані: ~/.local/share/mgos/monitor/{mgos,kiosk}/{input,power,lag}.jsonl (з кінця файлу, у потоці).
Графіки — QPainter. Оновлення — QTimer 6 с, лише коли панель видима. Нічого не запускає сама."""
import os
import json
import time
import bisect
import threading
import subprocess
import sys
import collections
from pathlib import Path
from PyQt6.QtWidgets import (QWidget, QVBoxLayout, QHBoxLayout, QLabel, QComboBox,
                             QTableWidget, QTableWidgetItem, QHeaderView, QAbstractItemView)
from PyQt6.QtCore import Qt, QTimer, QObject, pyqtSignal, QRectF, QPointF
from PyQt6.QtGui import QPainter, QColor, QPen, QFont, QPainterPath
from mgset.theme import T, FONT_UI, accent, text2_aa
from mgset.simple_ui import (OK, WARN, BAD, OFF, level_color, worst, lbl, badge, Card, StatusCard,
                             BigButton, BigSeg, SwitchRow, Disclosure, sep, is_dark)

MON_DIR = Path.home() / ".local/share/mgos/monitor"
DEVMON = str(Path.home() / ".local/bin/mgos-devmon")
sys.path.insert(0, str(Path.home() / ".local/bin"))
try:
    from mgos_monlib import lag_summary, lag_text, VERDICT_UA   # #166: причини лагів
except Exception:
    lag_summary = lag_text = None
    VERDICT_UA = {}
RANGES = [("900", "15 хвилин"), ("3600", "1 година"), ("21600", "6 годин"), ("86400", "Доба"), ("604800", "Тиждень")]
# «За останні …» — для речень підсумку
RANGE_FOR = {900: "За останні 15 хвилин", 3600: "За останню годину", 21600: "За останні 6 годин",
             86400: "За останню добу", 604800: "За останній тиждень"}
SESS = [("both", "Усе разом"), ("mgos", "mgOS"), ("kiosk", "Kiosk")]
SESS_NAME = {"mgos": "mgOS", "kiosk": "Kiosk", "both": "Усе разом"}
KIOSK_C = "#ff9f0a"
BAD_C = "#ff453a"
# Події людською мовою
EV_LAG, EV_GAP, EV_PH, EV_JUMP, EV_LOAD, EV_HOT, EV_BAT = ("Курсор тормозив", "Тачпад на мить завис", "Курсор рухався сам",
                                                           "Раптове навантаження", "Процесор дуже зайнятий", "Перегрів",
                                                           "Батарея швидко сідає")
TYPES = ["Усі події", EV_LAG, EV_GAP, EV_PH, EV_JUMP, EV_LOAD, EV_HOT, EV_BAT]
MAX_EVENTS = 500
# Причини лагу (вердикти mgos-lag-monitor) — простими словами + що робити
CAUSE = {
    "i2c_error": ("збій зв'язку з тачпадом", "Якщо курсор тормозить часто — перезавантажте комп'ютер."),
    "irq_storm": ("система завалена сигналами від пристроїв", "Від'єднайте зайві USB-пристрої і перезавантажте комп'ютер."),
    "cpu_throttle": ("процесор перегрівся і сам сповільнився", "Поставте ноутбук на тверду поверхню, щоб він охолов, і закрийте важкі програми."),
    "gpu_throttle": ("відеочастина перегрілась і сповільнилась", "Дайте ноутбуку охолонути; закрийте відео та ігри."),
    "io_stall": ("система чекала на диск", "Зачекайте, поки завершиться копіювання, завантаження чи оновлення."),
    "mem_stall": ("не вистачало оперативної пам'яті", "Закрийте зайві програми і вкладки браузера."),
    "low_freq+burst": ("процесор «спав» для економії і не встиг прокинутися", "Увімкніть режим «Продуктивність» або підключіть зарядку."),
    "cpu_contention": ("процесор був зайнятий іншими програмами", "Закрийте програми, які зараз не потрібні (часто це браузер)."),
    "gpu_busy": ("відеочастина була зайнята (відео, анімації)", "Призупиніть відео або анімовані шпалери."),
    "compositor_stall": ("робочий стіл не встиг намалювати кадр", "Якщо часто — перезапустіть сесію (вийти і зайти знову)."),
    "irq_thread_starved": ("сигнал від тачпада довго чекав своєї черги", "Закрийте важкі програми."),
    "device_gap": ("тачпад сам на мить замовк", "Це не через програми. Протріть тачпад; якщо часто — перезавантажте комп'ютер."),
    "sched_delay": ("система на мить відволіклась", "Нічого робити не треба, якщо це трапляється рідко."),
    "unknown": ("причину визначити не вдалося", "Скопіюйте діагностику і надішліть її для розбору."),
}
APP_NAME = {"firefox": "браузер Firefox", "isolated web": "браузер Firefox (вкладка)", "web content": "браузер Firefox (вкладка)", "chromium": "браузер Chromium", "chrome": "браузер Chrome", "brave": "браузер Brave",
            "zen": "браузер Zen", "code": "редактор VS Code", "telegram-desktop": "Telegram", "Telegram": "Telegram",
            "steam": "Steam", "mpv": "відеоплеєр", "mpvpaper": "відеошпалери", "Hyprland": "робочий стіл (Hyprland)"}


def raz(n):
    """1 раз, 2 рази, 5 разів."""
    n = int(n)
    if n % 10 == 1 and n % 100 != 11:
        return f"{n} раз"
    if 2 <= n % 10 <= 4 and not 12 <= n % 100 <= 14:
        return f"{n} рази"
    return f"{n} разів"


def app_name(n):
    for k, v in APP_NAME.items():
        if n.lower().startswith(k.lower()):
            return v
    return n


def sec(ms):
    return f"{(ms or 0) / 1000:.2f} с".replace(".", ",")


def sess_color(s):
    return QColor(KIOSK_C) if s == "kiosk" else accent()


def read_tail(path, cutoff, cap=16 << 20):
    """Рядки JSON з кінця файлу, поки t >= cutoff (не читає файл цілком)."""
    try:
        with open(path, "rb") as f:
            f.seek(0, 2)
            pos, buf = f.tell(), b""
            while pos > 0 and len(buf) < cap:
                step = min(262144, pos)
                pos -= step
                f.seek(pos)
                buf = f.read(step) + buf
                nl = buf.find(b"\n")
                if pos > 0 and nl >= 0:
                    try:
                        if json.loads(buf[nl + 1:buf.find(b"\n", nl + 1)] or b"{}").get("t", 1e18) < cutoff:
                            break
                    except Exception:
                        pass
            lines = buf.split(b"\n")
            if pos > 0:
                lines = lines[1:]
    except OSError:
        return []
    out = []
    for ln in lines:
        try:
            r = json.loads(ln)
            if r.get("t", 0) >= cutoff:
                out.append(r)
        except Exception:
            pass
    return out


def top_txt(top):
    return ", ".join(f"{app_name(n)} {c:.0f}%" for n, _p, c in (top or [])[:3])


def derive_events(sess, power, inp, lag=()):
    """Події: (t, сесія, вид людською мовою, деталі людською мовою, технічні деталі для підказки)."""
    ev = []
    for r in lag:
        if r.get("ev") == "LAG":
            v = r.get("verdict", "unknown")
            tech = (f"{r.get('ms', 0):.0f} мс — {VERDICT_UA.get(v, v)}" + (f"; підозра: {r['suspect']}" if r.get("suspect") else "")
                    + f"; {', '.join(t['k'] for t in r.get('triggers', []))}; {r.get('profile', '?')}/{'AC' if r.get('ac') else 'бат'}"
                    + f"; {r.get('tick_max', {}).get('favg_min', '?')} МГц, CPU {r.get('win', {}).get('cpu', 0):.0f}%")
            ev.append((r["t"], sess, EV_LAG, f"на {sec(r.get('ms', 0))} — {CAUSE.get(v, (v, ''))[0]}", tech))
    for r in inp:
        e, t = r.get("ev"), r["t"]
        if e == "EVENT-GAP":
            psi = r.get("psi") or {}
            ev.append((t, sess, EV_GAP, f"на {sec(r.get('ms'))}, пальців на тачпаді: {r.get('fingers')}",
                       f"EVENT-GAP {r.get('ms')} мс, PSI cpu {psi.get('cpu', 0):.1f}"))
        elif e == "PHANTOM-MOTION":
            ev.append((t, sess, EV_PH, "без дотику пальця", f"PHANTOM-MOTION dx={r.get('dx')} dy={r.get('dy')}"))
        elif e == "PHANTOM-CONTACTS":
            ev.append((t, sess, EV_PH, "тачпад «побачив» зайві пальці", f"PHANTOM-CONTACTS {r.get('frm')}→{r.get('to')}"))
    last = {}
    prev = None

    def emit(kind, t, txt, tech, r, gap=60):
        if t - last.get(kind, 0) >= gap:
            last[kind] = t
            tp = top_txt(r.get("top"))
            ev.append((t, sess, kind, txt + (f". Найбільше навантажують: {tp}" if tp else ""), tech))
    for r in power:
        t, b = r["t"], r.get("bat") or {}
        if prev is not None and r.get("psi_cpu", 0) - prev.get("psi_cpu", 0) >= 20:
            emit(EV_JUMP, t, "програмам різко довелося чекати на процесор",
                 f"PSI cpu {prev.get('psi_cpu', 0):.0f}→{r.get('psi_cpu', 0):.0f}", r, 30)
        if r.get("cpu", 0) >= 85:
            emit(EV_LOAD, t, f"завантажений на {r['cpu']:.0f} %", f"CPU {r['cpu']:.0f}%", r)
        if r.get("temp", 0) >= 85:
            emit(EV_HOT, t, f"процесор нагрівся до {r['temp']} °C", f"temp {r['temp']}", r)
        if b.get("status") == "Discharging" and (b.get("cap", 100) <= 15 or b.get("power_w", 0) >= 25):
            emit(EV_BAT, t, f"витрата {b.get('power_w', 0):.0f} Вт, заряд {b.get('cap')} %",
                 f"power_w {b.get('power_w', 0):.1f}, cap {b.get('cap')}", r, 120)
        prev = r
    ev.sort(key=lambda x: -x[0])
    return ev


class Exporter(QObject):
    done = pyqtSignal(str, str)


class Loader(QObject):
    done = pyqtSignal(object)

    def load(self, rng):
        def work():
            cut = time.time() - rng
            d = {s: dict(power=read_tail(MON_DIR / s / "power.jsonl", cut), input=read_tail(MON_DIR / s / "input.jsonl", cut),
                         lag=read_tail(MON_DIR / s / "lag.jsonl", cut))
                 for s in ("mgos", "kiosk")}
            nb = 60
            w = rng / nb
            for s in d:   # #166: STAT (затримка) + кошики «лагів за проміжок» для графіка
                cnt = [0] * nb
                for r in d[s]["lag"]:
                    if r.get("ev") == "LAG":
                        cnt[max(0, min(nb - 1, int((r["t"] - cut) / w)))] += 1
                has = any(r.get("ev") == "STAT" for r in d[s]["lag"]) or any(cnt)
                d[s]["lagview"] = [r for r in d[s]["lag"] if r.get("ev") == "STAT"] + \
                    ([dict(t=cut + (i + .5) * w, lag_n=c) for i, c in enumerate(cnt)] if has else [])
                d[s]["lagview"].sort(key=lambda r: r["t"])
            self.done.emit(d)
        threading.Thread(target=work, daemon=True).start()


def smooth_path(pts, gap):
    """pts: [(x,y)] у пікселях; Catmull-Rom → кубічні Безьє; розрив при x-стрибку > gap."""
    path = QPainterPath()
    seg = []
    segs = []
    for p in pts:
        if seg and p[0] - seg[-1][0] > gap:
            segs.append(seg)
            seg = []
        seg.append(p)
    if seg:
        segs.append(seg)
    for s in segs:
        path.moveTo(*s[0])
        for i in range(len(s) - 1):
            p0, p1, p2, p3 = s[max(i - 1, 0)], s[i], s[i + 1], s[min(i + 2, len(s) - 1)]
            path.cubicTo(p1[0] + (p2[0] - p0[0]) / 6, p1[1] + (p2[1] - p0[1]) / 6,
                         p2[0] - (p3[0] - p1[0]) / 6, p2[1] - (p3[1] - p1[1]) / 6, p2[0], p2[1])
    return path


def downsample(pts, n):
    if len(pts) <= n:
        return pts
    k = len(pts) / n
    out = []
    for i in range(n):
        ch = pts[int(i * k):int((i + 1) * k)]
        if ch:
            out.append((ch[len(ch) // 2][0], sum(c[1] for c in ch) / len(ch)))
    return out


def _font(px, bold=False):
    f = QFont(FONT_UI)
    f.setPixelSize(px)
    if bold:
        f.setWeight(QFont.Weight.DemiBold)
    return f


class Chart(QWidget):
    """Лінійний (ліва/права осі) або «тачпадний» графік. series: (підпис, getter(row)->val|None, вісь 'l'|'r', стиль False|True|'dot').
    Легенда — словами зі зразком лінії, підписи осей 12–13 px, лише 3 позначки на осі."""
    LEG_H = 26

    def __init__(self, title, series, unit_l, unit_r="", fixed_l=None, fixed_r=None, bars=False, ac_band=False, src=None,
                 empty="Немає записів — увімкніть стеження внизу сторінки"):
        super().__init__()
        self.src = src
        self.title, self.series, self.unit_l, self.unit_r = title, series, unit_l, unit_r
        self.fixed_l, self.fixed_r, self.bars, self.ac_band = fixed_l, fixed_r, bars, ac_band
        self.empty_txt = empty
        self.data, self.sessions, self.rng, self.events = {}, [], 900, []
        self.hover = None
        self.lines, self.buckets, self.ac, self.nb = {}, {}, {}, 48
        self.t0 = self.t1 = time.time()
        self.setMinimumHeight(230)
        self.setMouseTracking(True)

    def set_data(self, data, sessions, rng, events):
        self.data, self.sessions, self.rng, self.events = data, sessions, rng, events
        self._build()
        self.update()

    def _build(self):
        self.t1 = time.time()
        self.t0 = self.t1 - self.rng
        self.lines = {}   # (sess, i) -> [(t, v)]
        for s in self.sessions:
            rows = self.data.get(s, {}).get(self.src or ("input" if self.bars else "power"), [])
            if self.bars:
                continue
            for i, (_l, g, _a, _d) in enumerate(self.series):
                pts = []
                for r in rows:
                    try:
                        v = g(r)
                    except Exception:
                        v = None
                    if v is not None:
                        pts.append((r["t"], float(v)))
                self.lines[(s, i)] = pts
        self.buckets = {}
        self.nb = 120   # кошики: <=120 точок на сесію незалежно від діапазону
        if self.bars:
            w = self.rng / self.nb
            for s in self.sessions:
                b = [[0, 0, 0, 0.0, 0.0] for _ in range(self.nb)]   # паузи, фантоми, ACT-с, Σшвидкість, Σподії
                for r in self.data.get(s, {}).get("input", []):
                    k = min(self.nb - 1, int((r["t"] - self.t0) / w))
                    if k < 0:
                        continue
                    ev = r.get("ev")
                    if ev == "EVENT-GAP":
                        b[k][0] += 1
                    elif str(ev or "").startswith("PHANTOM"):
                        b[k][1] += 1
                    elif ev == "ACT":
                        b[k][2] += 1
                        b[k][3] += float(r.get("speed") or 0)
                        b[k][4] += float(r.get("events") or 0)
                self.buckets[s] = b
        self.ac = {s: [(r["t"], (r.get("bat") or {}).get("ac", 0)) for r in self.data.get(s, {}).get("power", [])] for s in self.sessions} if self.ac_band else {}

    def has_data(self):
        return any(self.lines.values()) if not self.bars else any(self.data.get(s, {}).get("input") for s in self.sessions)

    def stats_text(self):
        """Короткий підсумок графіка простими словами."""
        if self.bars:
            out = []
            for s in self.sessions:
                b = self.buckets.get(s, [])
                na = sum(x[2] for x in b)
                mv = f"палець рухався {na} с" if na else "руху не записано"
                pre = f"{SESS_NAME[s]}: " if len(self.sessions) > 1 else ""
                out.append(f"{pre}{mv}; тачпад завис {raz(sum(x[0] for x in b))}; курсор рухався сам {raz(sum(x[1] for x in b))}")
            return "<br>".join(out)
        out = []
        for s in self.sessions:
            parts = []
            for i, (lab, _g, ax, _d) in enumerate(self.series):
                v = [p[1] for p in self.lines.get((s, i), [])]
                if v:
                    u = (self.unit_l if ax == "l" else self.unit_r).strip()
                    parts.append(f"{lab.split(',')[0]}: у середньому {sum(v) / len(v):.0f} {u}, найбільше {max(v):.0f} {u}")
            if parts:
                out.append((f"{SESS_NAME[s]} — " if len(self.sessions) > 1 else "") + "; ".join(parts))
        return "<br>".join(out)

    def stats_tech(self):
        out = []
        for s in self.sessions:
            for i, (lab, _g, _a, _d) in enumerate(self.series):
                v = [p[1] for p in self.lines.get((s, i), [])]
                if v:
                    out.append(f"{s} {lab}: avg {sum(v) / len(v):.1f} / max {max(v):.1f} / min {min(v):.1f} (n={len(v)})")
        return "\n".join(out)

    def _rect(self):
        return QRectF(56, self.LEG_H + 14, self.width() - 56 - (56 if self.has_right() else 16), self.height() - self.LEG_H - 14 - 30)

    def has_right(self):
        return self.bars or any(a == "r" for _l, _g, a, _d in self.series)

    def _range(self, axis):
        fx = self.fixed_l if axis == "l" else self.fixed_r
        if fx:
            return fx
        v = [p[1] for (s, i), pts in self.lines.items() if self.series[i][2] == axis for p in pts]
        if not v:
            return (0, 1)
        lo, hi = min(v), max(v)
        pad = max((hi - lo) * 0.15, hi * 0.05, 0.5)
        return (max(0, lo - pad) if lo - pad > 0 else 0, hi + pad)

    def mouseMoveEvent(self, e):
        self.hover = e.position()
        self.update()

    def leaveEvent(self, e):
        self.hover = None
        self.update()

    @staticmethod
    def _pen_style(d):
        return Qt.PenStyle.DotLine if d == "dot" else Qt.PenStyle.DashLine if d else Qt.PenStyle.SolidLine

    def paintEvent(self, _e):
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        p.setBrush(QColor(T["card"]))
        p.setPen(QPen(QColor(T["card_border"]), 1))
        p.drawRoundedRect(QRectF(0.5, 0.5, self.width() - 1, self.height() - 1), 12, 12)
        txt2, txt = QColor(text2_aa()), QColor(T["text"])
        r = self._rect()
        if not self.has_data():
            p.setFont(_font(15))
            p.setPen(txt2)
            p.drawText(QRectF(self.rect()).adjusted(20, 0, -20, 0), Qt.AlignmentFlag.AlignCenter | Qt.TextFlag.TextWordWrap, self.empty_txt)
            return
        p.setFont(_font(12))
        sep_c = QColor(T["sep"])
        span = self.t1 - self.t0
        X = lambda t: r.left() + (t - self.t0) / span * r.width()
        fmt = "%d.%m" if self.rng >= 6 * 86400 else "%H:%M"
        for i in range(4):   # 4 рідкі позначки часу
            x = r.left() + r.width() * i / 3
            p.setPen(QPen(sep_c, 1))
            p.drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()))
            p.setPen(txt2)
            tm = "зараз" if i == 3 else time.strftime(fmt, time.localtime(self.t0 + span * i / 3))
            al = Qt.AlignmentFlag.AlignRight if i == 3 else Qt.AlignmentFlag.AlignLeft if i == 0 else Qt.AlignmentFlag.AlignHCenter
            p.drawText(QRectF(x - (60 if i == 3 else 0 if i == 0 else 30), r.bottom() + 6, 60, 18), al, tm)
        if self.bars:
            self._paint_bars(p, r, sep_c, txt2, X)
        else:
            self._paint_lines(p, r, sep_c, txt2, X)
            for t, s, kind, _d, _x in self.events:   # події — червоні крапки знизу
                if self.t0 <= t <= self.t1 and s in self.sessions:
                    p.setPen(Qt.PenStyle.NoPen)
                    p.setBrush(QColor(BAD_C))
                    p.drawEllipse(QPointF(X(t), r.bottom() - 4), 3, 3)
        if self.hover and r.contains(self.hover):
            self._paint_hover(p, r, X, txt, txt2)

    def _yscale(self, r, axis):
        lo, hi = self._range(axis)
        return lo, hi, (lambda v: r.bottom() - (v - lo) / ((hi - lo) or 1) * r.height())

    def _paint_lines(self, p, r, sep_c, txt2, X):
        lo, hi, _ = self._yscale(r, "l")
        p.setFont(_font(12))
        for i in range(3):
            y = r.bottom() - r.height() * i / 2
            p.setPen(QPen(sep_c, 1))
            p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y))
            p.setPen(txt2)
            p.drawText(QRectF(0, y - 9, 50, 18), Qt.AlignmentFlag.AlignRight | Qt.AlignmentFlag.AlignVCenter,
                       f"{lo + (hi - lo) * i / 2:.0f}{self.unit_l}")
        if self.has_right():
            lo2, hi2, _ = self._yscale(r, "r")
            for i in range(3):
                y = r.bottom() - r.height() * i / 2
                p.setPen(txt2)
                p.drawText(QRectF(r.right() + 6, y - 9, 50, 18), Qt.AlignmentFlag.AlignLeft | Qt.AlignmentFlag.AlignVCenter,
                           f"{lo2 + (hi2 - lo2) * i / 2:.0f}{self.unit_r}")
        for s, pts in self.ac.items():   # зелений фон — від мережі
            c = QColor("#30d158"); c.setAlpha(40)
            for k in range(len(pts) - 1):
                if pts[k][1]:
                    p.fillRect(QRectF(X(pts[k][0]), r.top(), max(1, X(pts[k + 1][0]) - X(pts[k][0])), r.height()), c)
        p.save()
        p.setClipRect(r.adjusted(-1, -2, 1, 2))
        for (s, i), pts in self.lines.items():
            if not pts:
                continue
            _l, _g, ax, dash = self.series[i]
            _lo, _hi, Y = self._yscale(r, ax)
            px = downsample([(X(t), Y(v)) for t, v in pts], 320)
            gap = max(24.0, r.width() * 0.08)
            c = sess_color(s)
            pen = QPen(c, 2.4)
            pen.setCapStyle(Qt.PenCapStyle.RoundCap)
            pen.setStyle(self._pen_style(dash))
            p.setPen(pen)
            p.setBrush(Qt.BrushStyle.NoBrush)
            p.drawPath(smooth_path(px, gap))
            if len(px) <= 6:  # мало точок — видимі маркери
                p.setPen(Qt.PenStyle.NoPen)
                p.setBrush(c)
                for x, y in px:
                    p.drawEllipse(QPointF(x, y), 3.5, 3.5)
        p.restore()
        self._legend(p, [(l, d) for l, _g, _a, d in self.series])

    def _legend(self, p, items):
        """Легенда словами: зразок лінії + підпис (13 px), далі кольори систем, якщо їх дві."""
        p.setFont(_font(13))
        fm = p.fontMetrics()
        x, y = 16.0, 10.0 + self.LEG_H / 2
        c0 = sess_color(self.sessions[0]) if self.sessions else accent()
        for lab, d in items:
            if isinstance(d, QColor):
                p.setPen(Qt.PenStyle.NoPen); p.setBrush(d)
                p.drawRoundedRect(QRectF(x, y - 5, 18, 10), 3, 3)
            else:
                pen = QPen(c0, 2.6); pen.setStyle(self._pen_style(d)); p.setPen(pen)
                p.drawLine(QPointF(x, y), QPointF(x + 18, y))
            p.setPen(QColor(T["text"]))
            p.drawText(QRectF(x + 24, y - 10, fm.horizontalAdvance(lab) + 4, 20), Qt.AlignmentFlag.AlignVCenter, lab)
            x += 24 + fm.horizontalAdvance(lab) + 18
        if len(self.sessions) > 1:
            for s in self.sessions:
                p.setPen(Qt.PenStyle.NoPen); p.setBrush(sess_color(s))
                p.drawEllipse(QPointF(x + 5, y), 5, 5)
                p.setPen(QColor(T["text"]))
                n = SESS_NAME[s]
                p.drawText(QRectF(x + 14, y - 10, fm.horizontalAdvance(n) + 4, 20), Qt.AlignmentFlag.AlignVCenter, n)
                x += 14 + fm.horizontalAdvance(n) + 14

    def _paint_bars(self, p, r, sep_c, txt2, X):
        """Тачпад: площа — швидкість пальця; пунктир — скільки сигналів за секунду; зверху червоні риски (завис) і жовті (рух сам)."""
        sp = [x[3] / x[2] for b in self.buckets.values() for x in b if x[2]]
        evs = [x[4] / x[2] for b in self.buckets.values() for x in b if x[2]]
        ms, me = max(sp + [10.0]) * 1.1, max(evs + [10.0]) * 1.1
        for i in range(3):
            y = r.bottom() - r.height() * i / 2
            p.setPen(QPen(sep_c, 1))
            p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y))
        p.setPen(txt2)
        p.drawText(QRectF(0, r.top() - 9, 50, 18), Qt.AlignmentFlag.AlignRight | Qt.AlignmentFlag.AlignVCenter, "швидко")
        p.drawText(QRectF(0, r.bottom() - 9, 50, 18), Qt.AlignmentFlag.AlignRight | Qt.AlignmentFlag.AlignVCenter, "стоїть")
        bw = r.width() / self.nb
        p.save()
        p.setClipRect(r.adjusted(-1, -2, 1, 2))

        def flush(seg, c):
            if not seg:
                return
            fill = QColor(c); fill.setAlpha(80)
            path = QPainterPath()
            path.moveTo(seg[0][0], r.bottom())
            for x, y in seg:
                path.lineTo(x, y)
            path.lineTo(seg[-1][0], r.bottom())
            path.closeSubpath()
            p.setPen(Qt.PenStyle.NoPen); p.setBrush(fill); p.drawPath(path)
            p.setPen(QPen(c, 2)); p.setBrush(Qt.BrushStyle.NoBrush)
            lp = QPainterPath(); lp.moveTo(*seg[0])
            for q in seg[1:]:
                lp.lineTo(*q)
            p.drawPath(lp)
            if len(seg) == 1:
                p.setPen(Qt.PenStyle.NoPen); p.setBrush(c); p.drawEllipse(QPointF(*seg[0]), 3, 3)

        for s in self.sessions:
            c = sess_color(s)
            bk = self.buckets.get(s, [])
            seg = []
            for k, x in enumerate(bk):
                if x[2]:
                    seg.append((r.left() + (k + 0.5) * bw, r.bottom() - min(1.0, x[3] / x[2] / ms) * r.height()))
                else:
                    flush(seg, c); seg = []
            flush(seg, c)
            p.setPen(QPen(c, 1.5, Qt.PenStyle.DashLine)); p.setBrush(Qt.BrushStyle.NoBrush)
            prev = None
            for k, x in enumerate(bk):
                if x[2]:
                    pt = QPointF(r.left() + (k + 0.5) * bw, r.bottom() - min(1.0, x[4] / x[2] / me) * r.height())
                    if prev is not None:
                        p.drawLine(prev, pt)
                    prev = pt
                else:
                    prev = None
            for k, x in enumerate(bk):
                cx = r.left() + (k + 0.5) * bw
                if x[0]:
                    p.setPen(QPen(QColor(BAD_C), 3)); p.drawLine(QPointF(cx, r.top() + 2), QPointF(cx, r.top() + 18))
                if x[1]:
                    p.setPen(QPen(QColor("#ffd60a"), 3)); p.drawLine(QPointF(cx + 4, r.top() + 2), QPointF(cx + 4, r.top() + 18))
        p.restore()
        self._legend(p, [("Рух пальця", tint_c(sess_color(self.sessions[0]) if self.sessions else accent(), 140)),
                         ("Завис", QColor(BAD_C)), ("Рух сам", QColor("#ffd60a"))])

    def _paint_hover(self, p, r, X, txt, txt2):
        hx = self.hover.x()
        t = self.t0 + (hx - r.left()) / r.width() * (self.t1 - self.t0)
        lines = [time.strftime("%H:%M:%S", time.localtime(t))]
        if self.bars:
            k = min(self.nb - 1, max(0, int((t - self.t0) / (self.rng / self.nb))))
            for s in self.sessions:
                g, ph, na, sp, ev = self.buckets.get(s, [[0, 0, 0, 0, 0]] * self.nb)[k]
                mv = f"палець рухався {na} с, " if na else ""
                lines.append(f"{SESS_NAME[s]}: {mv}завис {raz(g)}, рух сам {raz(ph)}")
        else:
            for (s, i), pts in self.lines.items():
                if not pts:
                    continue
                j = bisect.bisect_left([q[0] for q in pts], t)
                j = min(j, len(pts) - 1)
                if j > 0 and abs(pts[j - 1][0] - t) < abs(pts[j][0] - t):
                    j -= 1
                if abs(pts[j][0] - t) < max(30, self.rng / 40):
                    ax = self.series[i][2]
                    pre = f"{SESS_NAME[s]} · " if len(self.sessions) > 1 else ""
                    lines.append(f"{pre}{self.series[i][0].split(',')[0]}: {pts[j][1]:.0f}{self.unit_l if ax == 'l' else self.unit_r}")
            near = [e for e in self.events if e[1] in self.sessions and abs(X(e[0]) - hx) < 6]
            for e in near[:3]:
                lines.append(f"⚠ {e[2]}: {e[3][:60]}")
        p.setPen(QPen(txt2, 1, Qt.PenStyle.DotLine))
        p.drawLine(QPointF(hx, r.top()), QPointF(hx, r.bottom()))
        p.setFont(_font(13))
        fm = p.fontMetrics()
        w = max(fm.horizontalAdvance(l) for l in lines) + 18
        h = len(lines) * 19 + 10
        bx = hx + 12 if hx + 12 + w < self.width() else hx - 12 - w
        box = QRectF(max(2, bx), r.top() + 4, w, h)
        bg = QColor(T["win"]); bg.setAlpha(245)
        p.setPen(QPen(QColor(T["win_border"]), 1))
        p.setBrush(bg)
        p.drawRoundedRect(box, 8, 8)
        p.setPen(txt)
        for n, l in enumerate(lines):
            p.drawText(QRectF(box.left() + 9, box.top() + 5 + n * 19, w, 19), Qt.AlignmentFlag.AlignVCenter, l)


def tint_c(c, a):
    c = QColor(c)
    c.setAlpha(a)
    return c


def _g(k, sub=None):
    if sub:
        return lambda r: (r.get(sub) or {}).get(k)
    return lambda r: r.get(k)


class FactRow(QWidget):
    """Рядок «Зараз»: речення (16 px) + пояснення (14 px) + стан словом і кольором справа."""
    def __init__(self):
        super().__init__()
        h = QHBoxLayout(self); h.setContentsMargins(0, 4, 0, 4); h.setSpacing(14)
        col = QVBoxLayout(); col.setSpacing(2)
        self.t = lbl("", "s_row"); self.d = lbl("", "s_desc")
        col.addWidget(self.t); col.addWidget(self.d)
        h.addLayout(col, 1)
        self.b = lbl("", "s_body", wrap=False)
        h.addWidget(self.b, 0, Qt.AlignmentFlag.AlignVCenter)

    def set(self, lv, title, desc, word=None):
        self.t.setText(title)
        self.d.setText(desc)
        self.d.setVisible(bool(desc))
        self.b.setText(badge(lv, word))


class ServiceSwitches(QWidget):
    """«Що записувати»: перемикачі сервісів (mgos-devmon start/stop input|power|lag) звичайними реченнями."""
    SVC = [("input", "Записувати, коли курсор чи тачпад гальмує", "Помічає, коли тачпад на мить зависає або курсор рухається сам."),
           ("power", "Записувати навантаження, температуру і батарею", "Раз на 5 секунд. Майже не навантажує комп'ютер."),
           ("lag", "Шукати причину, коли курсор тормозить", "Працює лише, поки ви рухаєте курсор, і пояснює, чому він тормозив.")]

    def __init__(self, devmon=DEVMON):
        super().__init__()
        self.devmon = devmon
        self.rows = {}
        v = QVBoxLayout(self); v.setContentsMargins(0, 0, 0, 0); v.setSpacing(0)
        for n, (key, title, sub) in enumerate(self.SVC):
            if n:
                v.addWidget(sep())
            row = SwitchRow(title, sub, "devmon_" + key, False, lambda _k, on, k=key: self.toggle(k, on))
            self.rows[key] = row
            v.addWidget(row)
        self.timer = QTimer(self); self.timer.setInterval(4000)
        self.timer.timeout.connect(self.update_state)

    def showEvent(self, e):
        super().showEvent(e); self.timer.start(); self.update_state()

    def hideEvent(self, e):
        super().hideEvent(e); self.timer.stop()

    def _on(self, key):
        try:
            return subprocess.run([self.devmon, "status", key], capture_output=True, text=True, timeout=3).stdout.strip() == "on"
        except Exception:
            return False

    def any_on(self):
        return any(self._on(k) for k in self.rows)

    def toggle(self, key, on=None):
        if on is None:
            on = not self._on(key)
        subprocess.Popen([self.devmon, "start" if on else "stop", key])
        QTimer.singleShot(1200, self.update_state)

    def start_all(self):
        for k in self.rows:
            if not self._on(k):
                subprocess.Popen([self.devmon, "start", k])
        QTimer.singleShot(1500, self.update_state)

    def update_state(self):
        for key, row in self.rows.items():
            on = self._on(key)
            if row.sw.isChecked() != on:
                row.sw.setChecked(on)
            row.state.setText(badge(OK, "Зараз записує") if on else badge(OFF, "Вимкнено"))


class MonitorPanel(QWidget):
    ADV = False   # розширений режим (пам'ятається, доки відкриті Налаштування)

    def __init__(self, default_sess="both", parent=None, devmon=DEVMON, switches=True):
        super().__init__(parent)
        self.rng, self.sess, self.data, self._busy = 3600, default_sess, {}, False
        self.devmon = devmon
        self.loader = Loader()
        self.loader.done.connect(self._loaded)
        self.exporter = Exporter()
        self.exporter.done.connect(self._exported)
        lay = QVBoxLayout(self)
        lay.setContentsMargins(0, 4, 0, 0)
        lay.setSpacing(14)
        # 1. Період
        self.rng_sel = BigSeg("mon_rng", RANGES, str(self.rng), lambda _k, v: self._set(rng=int(v)))
        lay.addLayout(self._labeled("Показати за:", self.rng_sel))
        self.note = lbl("", "s_desc"); self.note.hide()
        lay.addWidget(self.note)
        # 2. ПІДСУМОК
        self.status = StatusCard()
        self.btn_enable = BigButton("Увімкнути стеження", self._enable_all, primary=True)
        self.status.extra.addWidget(self.btn_enable); self.status.extra.addStretch()
        lay.addWidget(self.status)
        # 3. Зараз
        lay.addWidget(lbl("Зараз", "s_head"))
        now = Card(pad=18, spacing=6)
        self.facts = [FactRow() for _ in range(4)]
        for n, f in enumerate(self.facts):
            if n:
                now.v.addWidget(sep())
            now.v.addWidget(f)
        lay.addWidget(now)
        # 4. Що робити
        lay.addWidget(lbl("Що робити", "s_head"))
        todo = Card(pad=18, spacing=12)
        self.advice = lbl("", "s_body")
        todo.v.addWidget(self.advice)
        bh = QHBoxLayout(); bh.setSpacing(10)
        bh.addWidget(BigButton("Скопіювати діагностику", self._export))
        bh.addWidget(BigButton("Показати звіт", lambda: subprocess.Popen([self.devmon, "report"])))
        bh.addStretch()
        todo.v.addLayout(bh)
        self.exp_lbl = lbl("", "s_desc"); self.exp_lbl.hide()
        todo.v.addWidget(self.exp_lbl)
        lay.addWidget(todo)
        # 5. Графіки: простий режим — 2, розширений — усі
        self.charts = [
            Chart("Наскільки зайнятий процесор", [("Завантаження", _g("cpu"), "l", False), ("Програми чекають черги", _g("psi_cpu"), "l", "dot")], "%", fixed_l=(0, 100)),
            Chart("Затримка курсора", [("Звичайна", _g("lat_p95"), "l", False), ("Найбільша", _g("lat_max"), "l", "dot")],
                  " мс", "", src="lagview",
                  empty="Немає записів. Увімкніть «Шукати причину, коли курсор тормозить» унизу сторінки"),
            Chart("Швидкість і температура процесора", [("Швидкість, МГц", _g("favg"), "l", False), ("Температура", _g("temp"), "r", True)], "", "°", fixed_r=(30, 100)),
            Chart("Батарея", [("Витрата, Вт", _g("power_w", "bat"), "l", False), ("Заряд", _g("cap", "bat"), "r", True)], " Вт", "%", fixed_r=(0, 100), ac_band=True),
            Chart("Тачпад", [], "", bars=True),
        ]
        CAPTION = [
            "Чим вище лінія, тим більше процесор зайнятий. До 70 % — нормально; якщо довго біля 100 % — комп'ютер гальмує. "
            "Червоні крапки внизу — моменти, коли щось пішло не так.",
            "Скільки мілісекунд проходить від руху пальця до руху курсора. До 20 мс оку непомітно; понад 50 мс курсор помітно смикається. "
            "Червоні крапки внизу — моменти, коли курсор тормозив.",
            "Коли процесор нагрівається понад 85 °C, він сам сповільнюється, щоб охолонути, — тоді все гальмує.",
            "Зелений фон — ноутбук заряджається від мережі. Чим більше ват, тим швидше сідає батарея.",
            "Площа — як швидко рухався палець. Червоні риски вгорі — тачпад на мить завис; жовті — курсор рухався сам.",
        ]
        self.stat_lbls = []
        self.adv_box = QWidget()
        av = QVBoxLayout(self.adv_box); av.setContentsMargins(0, 0, 0, 0); av.setSpacing(14)
        lay.addWidget(lbl("Графіки", "s_head"))
        for n, (c, cap) in enumerate(zip(self.charts, CAPTION)):
            box = QVBoxLayout(); box.setSpacing(6)
            box.addWidget(lbl(c.title, "s_row"))
            box.addWidget(c)
            box.addWidget(lbl(cap, "s_desc"))
            s = lbl("", "s_desc", sel=True)
            self.stat_lbls.append(s)
            box.addWidget(s)
            (lay if n < 2 else av).addLayout(box)
        # 6. Що записувати
        self.sw = None
        if switches:
            lay.addWidget(lbl("Що записувати", "s_head"))
            sc = Card(pad=18, spacing=0)
            sc.v.addWidget(lbl("Записи потрібні, щоб знайти, чому гальмує комп'ютер. Увімкнене стеження запускається саме "
                               "разом із системою (окремо для mgOS і Kiosk).", "s_desc"))
            self.sw = ServiceSwitches(devmon)
            sc.v.addWidget(self.sw)
            lay.addWidget(sc)
        # 7. Розширений режим
        adv_card = Card(pad=18, spacing=0)
        self.adv_row = SwitchRow("Розширений режим", "Усі графіки, вибір системи і повний список подій — для тих, хто хоче розібратися глибше.",
                                 "mon_adv", self.ADV, lambda _k, on: self._set_adv(on))
        adv_card.v.addWidget(self.adv_row)
        lay.addWidget(adv_card)
        lay.addWidget(self.adv_box)
        self.sess_sel = BigSeg("mon_sess", SESS, default_sess, lambda _k, v: self._set(sess=v))
        av.insertLayout(0, self._labeled("Яку систему показувати:", self.sess_sel))
        av.addWidget(lbl("Причини гальмування", "s_head"))
        self.lag_lbl = lbl("", "s_body", sel=True)
        av.addWidget(self.lag_lbl)
        hl = QHBoxLayout()
        hl.addWidget(lbl("Усі події", "s_head", wrap=False))
        hl.addStretch()
        self.cb = QComboBox(); self.cb.addItems(TYPES)
        self.cb.setMinimumHeight(36)
        self.cb.setStyleSheet("QComboBox{font-size:15px;padding:4px 12px;}")
        self.cb.currentIndexChanged.connect(self._fill)
        hl.addWidget(self.cb)
        av.addLayout(hl)
        av.addWidget(lbl("Наведіть мишку на рядок, щоб побачити технічні подробиці.", "s_desc"))
        self.tbl = QTableWidget(0, 4)
        self.tbl.setHorizontalHeaderLabels(["Коли", "Де", "Що сталося", "Подробиці"])
        self.tbl.setEditTriggers(QAbstractItemView.EditTrigger.NoEditTriggers)
        self.tbl.setSelectionBehavior(QAbstractItemView.SelectionBehavior.SelectRows)
        self.tbl.verticalHeader().hide()
        self.tbl.verticalHeader().setDefaultSectionSize(34)
        self.tbl.setFixedHeight(380)
        self.tbl.setWordWrap(False)
        self.tbl.setStyleSheet("QTableWidget{font-size:14px;} QHeaderView::section{font-size:14px;font-weight:600;padding:6px;}")
        h = self.tbl.horizontalHeader()
        for i in range(3):
            h.setSectionResizeMode(i, QHeaderView.ResizeMode.ResizeToContents)
        h.setSectionResizeMode(3, QHeaderView.ResizeMode.Stretch)
        av.addWidget(self.tbl)
        # 8. Докладніше для майстрів
        tech = QWidget()
        tv = QVBoxLayout(tech); tv.setContentsMargins(0, 0, 0, 0); tv.setSpacing(8)
        tv.addWidget(lbl(
            "Записи: ~/.local/share/mgos/monitor/{mgos,kiosk}/ — input.jsonl (тачпад), power.jsonl (навантаження), lag.jsonl (причини).<br>"
            "Керування: mgos-devmon start|stop|status input|power|lag. Звіт: mgos-devmon report; експорт: mgos-monitor-report --export.<br>"
            "Терміни: «програми чекають черги» = PSI cpu some avg10; «звичайна затримка» = p95 доставки подій evdev→Hyprland; "
            "«тачпад завис» = EVENT-GAP; «курсор рухався сам» = PHANTOM-MOTION/CONTACTS; «рух пальця» = ACT; "
            "«процесор «спав»» = низька частота + сплеск (EPP/профіль).", "s_mono", sel=True))
        self.tech_lbl = lbl("", "s_mono", sel=True)
        self.tech_lbl.setTextFormat(Qt.TextFormat.PlainText)
        tv.addWidget(self.tech_lbl)
        th = QHBoxLayout()
        th.addWidget(BigButton("Відкрити папку із записами", lambda: subprocess.Popen([self.devmon, "dir"])))
        th.addStretch()
        tv.addLayout(th)
        lay.addWidget(Disclosure("Докладніше для майстрів", tech))
        self.adv_box.setVisible(self.ADV)
        self._auto = False
        self.events = []
        self.timer = QTimer(self)
        self.timer.setInterval(6000)
        self.timer.timeout.connect(lambda: self.isVisible() and self.refresh())

    @staticmethod
    def _labeled(text, w):
        h = QHBoxLayout(); h.setSpacing(12)
        h.addWidget(lbl(text, "s_row", wrap=False))
        h.addWidget(w)
        h.addStretch()
        return h

    def showEvent(self, e):
        super().showEvent(e)
        self.timer.start()
        self.refresh()

    def hideEvent(self, e):
        super().hideEvent(e)
        self.timer.stop()

    def _set_adv(self, on):
        MonitorPanel.ADV = on
        self.adv_box.setVisible(on)

    def _enable_all(self):
        if self.sw:
            self.sw.start_all()
        else:
            for k in ("input", "power", "lag"):
                subprocess.Popen([self.devmon, "start", k])
        self.btn_enable.setText("Стеження вмикається…")
        self.btn_enable.setEnabled(False)
        QTimer.singleShot(7000, self.refresh)

    def _set(self, **kw):
        self._auto = False
        self.__dict__.update(kw)
        if "rng" in kw:
            self.refresh()
        else:
            self._render()

    def refresh(self):
        if self._busy:
            return
        self._busy = True
        self.loader.load(self.rng)

    def _loaded(self, d):
        self._busy = False
        self.data = d
        ss = self._sessions()
        has = any(d.get(s, {}).get(k) for s in ss for k in ("power", "input", "lag"))
        order = [int(r) for r, _l in RANGES]
        if not has and self.rng in order and order.index(self.rng) < len(order) - 1:
            self.rng = order[order.index(self.rng) + 1]   # порожньо — автоматично ширший діапазон
            self._auto = True
            self.refresh()
            return
        if self._auto and has:
            self.rng_sel.select(str(self.rng), save=False)
        self.note.setVisible(self._auto and has)
        self.note.setText(f"Свіжих записів немає, тому показано за період «{dict((int(r), l) for r, l in RANGES).get(self.rng, '')}».")
        self._render()

    def _sessions(self):
        return ["mgos", "kiosk"] if self.sess == "both" else [self.sess]

    # ---------- ПІДСУМОК і «Зараз» простими словами ----------
    def _summary(self, ss, shown):
        per = RANGE_FOR.get(self.rng, "За вибраний час")
        power = sorted((r for s in ss for r in self.data.get(s, {}).get("power", [])), key=lambda r: r["t"])
        has_inp = any(self.data.get(s, {}).get(k) for s in ss for k in ("input", "lag"))
        cnt = collections.Counter(e[2] for e in shown)
        n_lag, n_gap, n_ph = cnt[EV_LAG], cnt[EV_GAP], cnt[EV_PH]
        hours = max(self.rng / 3600, 1)
        lv_cur = OFF
        if has_inp:
            n = n_lag + n_gap
            rate = n / hours
            lv_cur = OK if n <= 2 and n_ph == 0 else BAD if rate >= 6 else WARN
        # причина: вердикти діагностики → інакше тачпад/навантаження
        recs = [r for s in ss for r in self.data.get(s, {}).get("lag", [])]
        verd = collections.Counter(r.get("verdict", "unknown") for r in recs if r.get("ev") == "LAG")
        load_app = collections.Counter(n for r in power if r.get("cpu", 0) >= 70 for n, _p, _c in (r.get("top") or [])[:1])
        causes, advice = [], []
        if verd:
            v = verd.most_common(1)[0][0]
            causes.append(CAUSE.get(v, (v, ""))[0])
            advice.append(CAUSE.get(v, ("", ""))[1])
        elif n_gap:
            causes.append(CAUSE["device_gap"][0]); advice.append(CAUSE["device_gap"][1])
        if load_app:
            app = app_name(load_app.most_common(1)[0][0])
            causes.append(f"{app} сильно навантажує процесор")
            advice.append(f"Закрийте {app} або зайві вкладки, якщо комп'ютер гальмує.")
        if n_ph:
            advice.append("Курсор рухався сам: протріть тачпад сухою тканиною і не торкайтеся його долонею під час набору тексту.")
        # Зараз
        last = power[-1] if power else None
        rows = []
        if last:
            cpu = [r.get("cpu", 0) for r in power]
            c = last.get("cpu", 0)
            lv = OK if c < 70 else WARN if c < 90 else BAD
            rows.append((lv, f"Процесор завантажений на {c:.0f} %",
                         f"У середньому {sum(cpu) / len(cpu):.0f} %, найбільше {max(cpu):.0f} %. До 70 % — нормально.",
                         {OK: "Нормально", WARN: "Сильно зайнятий", BAD: "Перевантажений"}[lv]))
            tp = last.get("temp")
            if tp:
                lv = OK if tp < 80 else WARN if tp < 90 else BAD
                rows.append((lv, f"Температура процесора {tp:.0f} °C", "Нормально — до 80 °C. Гарячий процесор сповільнюється.",
                             {OK: "Нормальна", WARN: "Гарячий", BAD: "Перегрівається"}[lv]))
                if lv != OK:
                    advice.append("Ноутбук гарячий: поставте його на тверду поверхню і не закривайте отвори для повітря.")
            b = last.get("bat") or {}
            if b.get("cap") is not None:
                cap, w, st = b.get("cap", 0), b.get("power_w", 0) or 0, b.get("status", "")
                if st == "Discharging":
                    lv = BAD if cap <= 15 else WARN if w >= 20 else OK
                    rows.append((lv, f"Батарея: розряджається, {w:.0f} Вт", f"Заряд {cap} %." + (" Батарея сідає швидко." if w >= 20 else ""),
                                 {OK: "Нормально", WARN: "Швидко сідає", BAD: "Мало заряду"}[lv]))
                    if cap <= 15:
                        advice.append("Заряд низький — підключіть зарядку.")
                else:
                    word = "заряджається" if st == "Charging" else "від мережі"
                    rows.append((OK, f"Батарея: {word}, заряд {cap} %", "Ноутбук підключений до мережі.", "Нормально"))
            if time.time() - last["t"] > 90:
                rows[0] = (rows[0][0], rows[0][1], rows[0][2] + f" Дані на {time.strftime('%H:%M', time.localtime(last['t']))}.", rows[0][3])
        else:
            rows.append((OFF, "Навантаження не записується", "Увімкніть «Записувати навантаження, температуру і батарею» унизу.", "Вимкнено"))
        if has_inp:
            if n_lag + n_gap == 0:
                rows.append((lv_cur, "Курсор не тормозив", f"{per} тачпад працював плавно." if n_ph == 0
                             else f"Але курсор рухався сам {raz(n_ph)}.", None if n_ph == 0 else "Рухався сам"))
            else:
                rows.append((lv_cur, f"Курсор тормозив {raz(n_lag + n_gap)}",
                             f"Тачпад на мить зависав {raz(n_gap)}, діагностика помітила {raz(n_lag)}, курсор рухався сам {raz(n_ph)}.", None))
        else:
            rows.append((OFF, "За курсором не стежать", "Увімкніть «Записувати, коли курсор чи тачпад гальмує» унизу.", "Вимкнено"))
        levels = [r[0] for r in rows if r[0] != OFF]
        lv = worst(levels) if levels else OFF
        # заголовок + 1–2 речення
        if lv == OFF:
            head = "Стеження вимкнене"
            body = "Поки нічого не записується, тому показати нема чого. Увімкніть стеження — і тут з'явиться, чи гальмує комп'ютер і чому."
        else:
            head = {OK: "Все гаразд", WARN: "Варто звернути увагу", BAD: "Є проблема"}[lv]
            parts = []
            if has_inp and n_lag + n_gap:
                parts.append(f"{per} курсор тормозив {raz(n_lag + n_gap)}.")
            elif has_inp:
                parts.append(f"{per} курсор жодного разу не тормозив.")
            if causes and lv != OK:
                parts.append(f"Найчастіша причина: {causes[0]}.")
            for r in rows:
                if r[0] in (WARN, BAD) and not r[1].startswith("Курсор"):
                    parts.append(f"{r[1]} — {r[3].lower()}.")
            if lv == OK and not parts:
                parts.append(f"{per} комп'ютер працював без помітних гальмувань.")
            body = " ".join(parts[:3])
        if not advice:
            advice = ["Нічого робити не потрібно — усе працює нормально."] if lv in (OK,) else \
                     ["Спершу увімкніть стеження (кнопка вгорі), попрацюйте як зазвичай — і тут з'являться поради."] if lv == OFF else \
                     ["Якщо гальмування заважає — скопіюйте діагностику і надішліть її для розбору."]
        return lv, head, body, rows, list(dict.fromkeys(advice))

    def _render(self):
        ss = self._sessions()
        ev = []
        for s in ("mgos", "kiosk"):
            ev += derive_events(s, self.data.get(s, {}).get("power", []), self.data.get(s, {}).get("input", []),
                                self.data.get(s, {}).get("lag", []))
        ev.sort(key=lambda x: -x[0])
        self.events = ev
        shown = [e for e in ev if e[1] in ss]
        lv, head, body, rows, advice = self._summary(ss, shown)
        self.status.set(lv, head, body)
        any_on = self.sw.any_on() if self.sw else True
        self.btn_enable.setVisible(lv == OFF or not any_on)
        if self.btn_enable.isVisible() and any_on:
            self.btn_enable.setText("Стеження вмикається…"); self.btn_enable.setEnabled(False)
        elif not any_on:
            self.btn_enable.setText("Увімкнути стеження"); self.btn_enable.setEnabled(True)
        for f, r in zip(self.facts, rows + [None] * 4):
            f.setVisible(r is not None)
            if r:
                f.set(*r)
        self.advice.setText("<br>".join(f"•&nbsp; {a}" for a in advice[:4]))
        tech = []
        for c, l in zip(self.charts, self.stat_lbls):
            c.set_data(self.data, ss, self.rng, shown)
            l.setText(c.stats_text() if c.has_data() else "")
            l.setVisible(c.has_data())
            if c.has_data():
                tech.append(f"[{c.title}]\n{c.stats_tech()}")
        self._fill()
        recs = [r for s in ss for r in self.data.get(s, {}).get("lag", [])]
        if lag_summary:
            o = lag_summary(recs)
            tech.insert(0, "[Діагностика лагу — технічно]\n" + lag_text(o))
            if o["lags"]:
                lines = [f"Діагностика помітила {raz(o['lags'])}, найдовше — {sec(o['maxms'])}."]
                tot = o["lags"]
                for k, n in o["verdict"].most_common(4):
                    lines.append(f"•&nbsp; {CAUSE.get(k, (VERDICT_UA.get(k, k), ''))[0].capitalize()} — {raz(n)} з {tot}")
                if o["procs"]:
                    lines.append("Найчастіше в цей час працювали: " + ", ".join(app_name(k) for k, _n in o["procs"].most_common(4)) + ".")
                self.lag_lbl.setText("<br>".join(lines))
            elif o["stat_n"]:
                self.lag_lbl.setText("Діагностика стежила за рухом курсора і не помітила жодного гальмування. ✓")
            else:
                self.lag_lbl.setText("Даних немає. Увімкніть «Шукати причину, коли курсор тормозить» і порухайте курсор.")
        self.tech_lbl.setText("\n\n".join(tech))

    def _export(self):
        """Експорт у потоці (UI не блокується); результат — через сигнал."""
        hrs = max(1, self.rng // 3600)
        self.exp_lbl.setText("Збираю діагностику…"); self.exp_lbl.show()

        def work():
            try:
                out = subprocess.run([str(Path.home() / ".local/bin/mgos-monitor-report"), "--export", "--hours", str(hrs)],
                                     capture_output=True, text=True, timeout=30).stdout.strip()
                if out:
                    self.exporter.done.emit("✓ Готово: діагностику скопійовано. Вставте її (Ctrl+V) у повідомлення для підтримки.",
                                            "Також збережено у файл: " + out.replace(str(Path.home()), "~"))
                else:
                    self.exporter.done.emit("Не вдалося зібрати діагностику. Спробуйте ще раз за хвилину.", "")
            except Exception as ex:
                self.exporter.done.emit("Не вдалося зібрати діагностику. Спробуйте ще раз за хвилину.", str(ex))
        threading.Thread(target=work, daemon=True).start()

    def _exported(self, msg, tip):
        self.exp_lbl.setText(msg)
        self.exp_lbl.setToolTip(tip)

    def _fill(self, *_):
        ss = self._sessions()
        kind = self.cb.currentText()
        rows = [e for e in self.events if e[1] in ss and (kind == TYPES[0] or e[2] == kind)][:MAX_EVENTS]
        self.tbl.setRowCount(len(rows))
        today = time.strftime("%d.%m")
        for i, (t, s, k, d, tech) in enumerate(rows):
            day = time.strftime("%d.%m", time.localtime(t))
            when = time.strftime("%H:%M:%S" if day == today else "%d.%m о %H:%M", time.localtime(t))
            for j, v in enumerate((when, SESS_NAME[s], k, d)):
                it = QTableWidgetItem(v)
                it.setToolTip(tech)
                if j == 1:
                    it.setForeground(sess_color(s))
                self.tbl.setItem(i, j, it)
