"""mgOS Налаштування — прості «як у Apple» віджети для сторінок Моніторинг і Сховище (#168).
Великий читний текст (≥13 px, основний 16 px), великі кнопки (≥40 px), стан — кольором І словом.
Кольори беруться з T під час малювання, тому світла/темна тема підхоплюється без перезапуску."""
from PyQt6.QtWidgets import QWidget, QVBoxLayout, QHBoxLayout, QLabel, QAbstractButton, QFrame, QSizePolicy
from PyQt6.QtCore import Qt, QRectF
from PyQt6.QtGui import QPainter, QColor, QFont, QFontMetrics, QPen, QCursor
from mgset.theme import T, DARK, FONT_UI, accent, tint, text2_aa
from mgset.widgets import SegmentedSelector, MeguminSwitch

OK, WARN, BAD, OFF = "ok", "warn", "bad", "off"
WORD = {OK: "Все добре", WARN: "Варто звернути увагу", BAD: "Проблема", OFF: "Немає даних"}
ICON = {OK: "✓", WARN: "!", BAD: "✕", OFF: "?"}


def is_dark():
    return T["text"] == DARK["text"]


def level_color(lv):
    """Кольори Apple з достатнім контрастом у кожній темі."""
    d = is_dark()
    return QColor({OK: "#30d158" if d else "#248a3d", WARN: "#ff9f0a" if d else "#b25000",
                   BAD: "#ff453a" if d else "#d70015", OFF: T["text2"] if d else "#6e6e73"}[lv])


def worst(levels):
    order = [OFF, OK, WARN, BAD]
    return max(levels or [OFF], key=order.index)


def lbl(text="", role="s_body", wrap=True, sel=False):
    l = QLabel(text)
    l.setProperty("role", role)
    l.setWordWrap(wrap)
    l.setTextFormat(Qt.TextFormat.RichText if "<" in text else Qt.TextFormat.AutoText)
    if sel:
        l.setTextInteractionFlags(Qt.TextInteractionFlag.TextSelectableByMouse)
    return l


def badge(lv, text=None):
    """Кольоровий значок + слово стану (для QLabel RichText)."""
    c = level_color(lv).name()
    return f"<span style='color:{c};font-weight:700'>{ICON[lv]} {text or WORD[lv]}</span>"


class Card(QFrame):
    """Картка як у Системних налаштуваннях: фон T.card, радіус 12, багато повітря."""
    def __init__(self, pad=18, spacing=10, level=None):
        super().__init__()
        self.level = level
        self.v = QVBoxLayout(self)
        self.v.setContentsMargins(pad, pad, pad, pad)
        self.v.setSpacing(spacing)

    def set_level(self, lv):
        self.level = lv
        self.update()

    def paintEvent(self, e):
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        r = QRectF(self.rect()).adjusted(0.5, 0.5, -0.5, -0.5)
        p.setPen(QPen(T["card_border"], 1))
        p.setBrush(T["card"])
        p.drawRoundedRect(r, 12, 12)
        if self.level:
            c = level_color(self.level)
            p.setBrush(tint(c, 34 if is_dark() else 26))
            p.setPen(QPen(tint(c, 150), 1.5))
            p.drawRoundedRect(r, 12, 12)


class StatusIcon(QWidget):
    """Великий круглий значок стану (✓ ! ✕ ?)."""
    def __init__(self, size=48):
        super().__init__()
        self.lv = OFF
        self.setFixedSize(size, size)

    def set_level(self, lv):
        self.lv = lv
        self.update()

    def paintEvent(self, e):
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        p.setPen(Qt.PenStyle.NoPen)
        p.setBrush(level_color(self.lv))
        p.drawEllipse(QRectF(self.rect()).adjusted(1, 1, -1, -1))
        f = QFont(FONT_UI); f.setPixelSize(int(self.width() * 0.5)); f.setWeight(QFont.Weight.Bold)
        p.setFont(f)
        p.setPen(QColor("white"))
        p.drawText(QRectF(self.rect()), Qt.AlignmentFlag.AlignCenter, ICON[self.lv])


class StatusCard(Card):
    """ПІДСУМОК: великий значок + заголовок 24 px + 1–2 речення 16 px."""
    def __init__(self):
        super().__init__(pad=20, spacing=6, level=OFF)
        h = QHBoxLayout(); h.setSpacing(16)
        self.icon = StatusIcon(52)
        h.addWidget(self.icon, 0, Qt.AlignmentFlag.AlignTop)
        col = QVBoxLayout(); col.setSpacing(6)
        self.head = lbl("", "s_title")
        self.body = lbl("", "s_body")
        col.addWidget(self.head); col.addWidget(self.body)
        h.addLayout(col, 1)
        self.v.addLayout(h)
        self.extra = QHBoxLayout(); self.extra.setSpacing(10)
        self.v.addLayout(self.extra)

    def set(self, lv, head, body):
        self.set_level(lv)
        self.icon.set_level(lv)
        self.head.setText(head)
        self.body.setText(body)


class BigButton(QAbstractButton):
    """Кнопка-дієслово: висота 40, текст 15 px. primary — акцентна заливка (одна на екран)."""
    def __init__(self, text, cb=None, primary=False, danger=False):
        super().__init__()
        self.primary, self.danger = primary, danger
        self._f = QFont(FONT_UI); self._f.setPixelSize(15); self._f.setWeight(QFont.Weight.DemiBold)
        self.setText(text)
        self.setCursor(QCursor(Qt.CursorShape.PointingHandCursor))
        self.setSizePolicy(QSizePolicy.Policy.Fixed, QSizePolicy.Policy.Fixed)
        if cb:
            self.clicked.connect(lambda *_: cb())

    def setText(self, t):
        super().setText(t)
        self.setFixedSize(QFontMetrics(self._f).horizontalAdvance(t) + 36, 40)
        self.update()

    def update_styles(self):
        self.update()

    def paintEvent(self, e):
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        p.setPen(Qt.PenStyle.NoPen)
        dim = not self.isEnabled()
        if self.primary:
            c = accent()
            if self.isDown():
                c = c.darker(115)
            p.setBrush(tint(c, 110) if dim else c)
            fg = QColor("white")
        else:
            p.setBrush(tint(T["ctrl"], 170 if self.isDown() else 135 if self.underMouse() else 100))
            fg = level_color(BAD) if self.danger else QColor(T["text"])
        p.drawRoundedRect(QRectF(self.rect()), 10, 10)
        p.setFont(self._f)
        p.setPen(tint(fg, 120) if dim else fg)
        p.drawText(QRectF(self.rect()), Qt.AlignmentFlag.AlignCenter, self.text())


class BigSeg(SegmentedSelector):
    """Сегментований вибір з великим текстом (14 px, висота 36)."""
    PX, H = 14, 36

    def __init__(self, key, options, current, cb):
        super().__init__(key, options, current, cb)
        f = QFont(FONT_UI); f.setPixelSize(self.PX); f.setWeight(QFont.Weight.Medium)
        self.seg_w = max(QFontMetrics(f).horizontalAdvance(n) for _, n in options) + 30
        self.setFixedSize(self.seg_w * len(options) + 4, self.H)

    def paintEvent(self, e):
        p = QPainter(self)
        p.setRenderHint(QPainter.RenderHint.Antialiasing)
        p.setPen(Qt.PenStyle.NoPen)
        p.setBrush(T["ctrl"])
        p.drawRoundedRect(QRectF(self.rect()), 10, 10)
        r = QRectF(2 + self._x * self.seg_w, 2, self.seg_w, self.H - 4)
        p.setBrush(tint(T["knob_shadow"], 40))
        p.drawRoundedRect(r.translated(0, 1), 8, 8)
        p.setBrush(T["seg_sel"])
        p.drawRoundedRect(r, 8, 8)
        f = QFont(FONT_UI); f.setPixelSize(self.PX); f.setWeight(QFont.Weight.Medium)
        p.setFont(f)
        for i, (o, n) in enumerate(self.options):
            sel = o == self.current
            if sel:
                f.setWeight(QFont.Weight.DemiBold); p.setFont(f)
            p.setPen(QColor(T["text"]) if sel else tint(T["text"], 210))
            p.drawText(QRectF(2 + i * self.seg_w, 2, self.seg_w, self.H - 4), Qt.AlignmentFlag.AlignCenter, n)
            f.setWeight(QFont.Weight.Medium); p.setFont(f)


def labeled(text, w):
    """«Підпис: [контрол]» в один рядок."""
    h = QHBoxLayout(); h.setSpacing(12)
    h.addWidget(lbl(text, "s_row", wrap=False))
    h.addWidget(w)
    h.addStretch()
    return h


class SwitchRow(QWidget):
    """Перемикач звичайним реченням + підпис 1 рядок. Клік по всьому рядку теж перемикає."""
    def __init__(self, title, sub, key, state, cb):
        super().__init__()
        self.setMinimumHeight(64)
        h = QHBoxLayout(self); h.setContentsMargins(0, 6, 0, 6); h.setSpacing(14)
        col = QVBoxLayout(); col.setSpacing(3)
        self.title = lbl(title, "s_row")
        self.sub = lbl(sub, "s_desc")
        self.state = lbl("", "s_desc", wrap=False)
        col.addWidget(self.title); col.addWidget(self.sub); col.addWidget(self.state)
        h.addLayout(col, 1)
        self.sw = MeguminSwitch(key, state, cb)
        h.addWidget(self.sw, 0, Qt.AlignmentFlag.AlignVCenter)
        self.setCursor(QCursor(Qt.CursorShape.PointingHandCursor))

    def mousePressEvent(self, e):
        e.accept()

    def mouseReleaseEvent(self, e):
        if self.rect().contains(e.position().toPoint()):
            self.sw.click()


def sep():
    f = QFrame()
    f.setFixedHeight(1)
    f.setStyleSheet(f"background:{T['sep'].name(QColor.NameFormat.HexArgb)};border:none;")
    return f


class Disclosure(QWidget):
    """Прогресивне розкриття: «▸ Докладніше для майстрів» → вміст."""
    def __init__(self, title, content, opened=False):
        super().__init__()
        v = QVBoxLayout(self); v.setContentsMargins(0, 0, 0, 0); v.setSpacing(8)
        self.title = title
        self.btn = QLabel()
        self.btn.setProperty("role", "s_row")
        self.btn.setCursor(QCursor(Qt.CursorShape.PointingHandCursor))
        self.btn.setMinimumHeight(40)
        self.btn.mousePressEvent = lambda e: (e.accept(), self.toggle())
        v.addWidget(self.btn)
        self.content = content
        v.addWidget(content)
        self.set_open(opened)

    def set_open(self, o):
        self.opened = o
        self.content.setVisible(o)
        self.btn.setText(("▾  " if o else "▸  ") + self.title)
        self.btn.setStyleSheet(f"color:{accent().name()};")

    def toggle(self):
        self.set_open(not self.opened)
