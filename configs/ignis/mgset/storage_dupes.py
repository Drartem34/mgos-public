"""mgOS Налаштування → «Сховище» → Дублікати (#169): дублі згруповані за ДЖЕРЕЛОМ, а не файл за файлом.
Дія за замовчуванням — «Об'єднати копії» (reflink-дедуплікація btrfs через сканер `dedupe`): усі файли лишаються на місцях і
працюють, диск зберігає вміст один раз. «Видалити копії» (у Кошик, з «Відмінити») — лише для Завантажень/кешів/медіа.
Будь-яка дія: клік → план (dry-run) → діалог підтвердження → виконання з прогресом і скасуванням. Захищене (🔒) не чіпається."""
import json
from PyQt6.QtWidgets import QWidget, QHBoxLayout, QVBoxLayout, QLabel, QDialog, QPushButton, QSizePolicy
from PyQt6.QtCore import Qt, QProcess, QRectF, QTimer
from PyQt6.QtGui import QPainter, QPen, QColor
from mgset.theme import T
from mgset.pages_storage import Card, Btn, Bar, hs, short, col, SCANNER

GREEN, ORANGE = "#30d158", "#ff9f0a"
BIG = 100 << 20
PAGE = 10


def L(text, px=14, bold=False, color=None, wrap=True, sel=False):
    l = QLabel(text)
    l.setWordWrap(wrap)
    c = color or T["text"]
    c = c.name() if isinstance(c, QColor) else c
    l.setStyleSheet("QLabel { font-size: %dpx; %s color: %s; background: transparent; }" % (px, "font-weight: 700;" if bold else "", c))
    if sel: l.setTextInteractionFlags(Qt.TextInteractionFlag.TextSelectableByMouse)
    return l


def big_btn(text, cb, color=None):
    b = Btn(text, cb, color)
    b.setFixedHeight(36)
    b.setStyleSheet(b.styleSheet().replace("font-size: 12px", "font-size: 14px"))
    return b


class Chip(QPushButton):
    """Перемикач-фільтр."""
    def __init__(self, text, cb):
        super().__init__(text)
        self.setCheckable(True); self.setCursor(Qt.CursorShape.PointingHandCursor); self.setFixedHeight(30)
        self.toggled.connect(lambda _=False: (self.restyle(), cb()))
        self.restyle()

    def restyle(self):
        on = self.isChecked()
        bg = col("#0a84ff", 230).name(QColor.NameFormat.HexArgb) if on else T["ctrl"].name(QColor.NameFormat.HexArgb)
        self.setStyleSheet(f"QPushButton {{ background: {bg}; color: {'white' if on else T['text']}; border: none; border-radius: 15px;"
                           f" padding: 0 14px; font-size: 13px; font-weight: 600; }}")


class SrcCard(Card):
    """Кольорова картка джерела зі смужкою кольору ліворуч."""
    def __init__(self, color):
        super().__init__(14, 8); self.color = color

    def paintEvent(self, e):
        super().paintEvent(e)
        p = QPainter(self); p.setRenderHint(QPainter.RenderHint.Antialiasing)
        p.setPen(Qt.PenStyle.NoPen); p.setBrush(col(self.color, 235))
        p.drawRoundedRect(QRectF(0, 10, 5, self.height() - 20), 2.5, 2.5)


class PlainDialog(QDialog):
    """Підтвердження простою мовою: великий текст, рядки «джерело — розмір», кнопки."""
    def __init__(self, parent, title, text, rows, buttons):
        super().__init__(parent)
        self.setWindowTitle(title); self.choice = None; self.setMinimumWidth(560)
        self.setStyleSheet(f"QDialog {{ background: {T['card'].name()}; }}")
        v = QVBoxLayout(self); v.setContentsMargins(22, 20, 22, 18); v.setSpacing(10)
        v.addWidget(L(title, 20, True))
        v.addWidget(L(text, 14))
        for a, b in rows:
            h = QHBoxLayout(); h.addWidget(L(a, 14, wrap=False), 1); h.addWidget(L(b, 14, True, wrap=False)); v.addLayout(h)
        v.addSpacing(6)
        row = QHBoxLayout(); row.addStretch()
        for code, txt, color in buttons:
            row.addWidget(big_btn(txt, lambda _=False, c=code: self._pick(c), color))
        v.addLayout(row)

    def _pick(self, c):
        self.choice = c; self.accept()


class DupesView(QWidget):
    def __init__(self, owner, d):
        super().__init__()
        self.o = owner; self.d = d
        self.groups = [dict(g, id=g.get("id", i)) for i, g in enumerate(d.get("dupes", []))]
        self.meta = {s["id"]: s for s in d.get("dupe_sources", [])}
        self.can_merge = d.get("dedupe_ok", True)
        self.open = set(); self.shown = {}; self.proc = None
        v = QVBoxLayout(self); v.setContentsMargins(0, 0, 0, 0); v.setSpacing(10)
        # --- головний підсумок ---
        hero = Card(18, 10); self.hero = hero
        self.h_big = L("", 24, True); hero.lay.addWidget(self.h_big)
        self.h_sub = L("", 14, color=T["text2"]); hero.lay.addWidget(self.h_sub)
        r = QHBoxLayout(); r.setSpacing(8)
        self.b_all = big_btn("", lambda: self.act("dedupe" if self.can_merge else "dupe-trash", None, "усі джерела"), GREEN)
        self.b_plan = big_btn("Показати, що буде зроблено", lambda: self.act("dedupe" if self.can_merge else "dupe-trash", None,
                                                                             "усі джерела", only_show=True))
        r.addWidget(self.b_all); r.addWidget(self.b_plan); r.addStretch()
        hero.lay.addLayout(r)
        f = QHBoxLayout(); f.setSpacing(8)
        self.c_big = Chip("Тільки ≥ 100 МБ", self.render); self.c_safe = Chip("Показати тільки безпечне для видалення", self.render)
        f.addWidget(self.c_big); f.addWidget(self.c_safe); f.addStretch()
        hero.lay.addLayout(f)
        # прогрес
        self.p_box = QWidget(); pl = QHBoxLayout(self.p_box); pl.setContentsMargins(0, 0, 0, 0); pl.setSpacing(10)
        self.p_bar = Bar(10); self.p_lbl = L("", 13, wrap=False); self.p_lbl.setSizePolicy(QSizePolicy.Policy.Ignored, QSizePolicy.Policy.Preferred)
        self.p_cancel = big_btn("Скасувати", self.cancel)
        pv = QVBoxLayout(); pv.addWidget(self.p_bar); pv.addWidget(self.p_lbl)
        pl.addLayout(pv, 1); pl.addWidget(self.p_cancel)
        self.p_box.hide(); hero.lay.addWidget(self.p_box)
        # результат + відміна
        rr = QHBoxLayout()
        self.res = L("", 15, True, GREEN); self.b_undo = big_btn("Відмінити останнє", self.undo)
        rr.addWidget(self.res, 1); rr.addWidget(self.b_undo)
        hero.lay.addLayout(rr)
        last = getattr(owner, "_st_dup_last", None)
        self.res.setText(last["text"] if last else ""); self.res.setVisible(bool(last))
        self.b_undo.setVisible(bool(last and last.get("undo")))
        v.addWidget(hero)
        self.list = QWidget(); self.ll = QVBoxLayout(self.list); self.ll.setContentsMargins(0, 0, 0, 0); self.ll.setSpacing(8)
        v.addWidget(self.list)
        self.render()

    # ---------- дані ----------
    def visible_groups(self):
        out = []
        for g in self.groups:
            if g.get("free", 0) <= 0: continue
            if self.c_big.isChecked() and g["free"] < BIG: continue
            if self.c_safe.isChecked() and not g.get("del"): continue
            out.append(g)
        return out

    def by_src(self):
        res = {}
        for g in self.visible_groups(): res.setdefault(g.get("src", "other"), []).append(g)
        for k in res: res[k].sort(key=lambda g: -g["free"])
        return sorted(res.items(), key=lambda kv: -sum(g["free"] for g in kv[1]))

    @staticmethod
    def ncopies(g):
        return sum(1 for x in g["prot"][1:] if not x)

    # ---------- побудова ----------
    def render(self):
        while self.ll.count():
            w = self.ll.takeAt(0).widget()
            if w: w.deleteLater()
        srcs = self.by_src()
        allg = self.visible_groups()
        tot = sum(g["free"] for g in allg)
        safe_only = self.c_safe.isChecked()
        merge = self.can_merge and not safe_only
        self.h_big.setText("Можна звільнити ≈ %s безпечно" % hs(tot))
        nprot = sum(1 for g in self.groups if g.get("free", 0) <= 0)
        sub = ("Всього зайвих копій: %d груп; можна обробити %d (%d файлів-копій). " % (
            self.d.get("dupes_total", len(self.groups)), len(allg), sum(self.ncopies(g) for g in allg)))
        if merge:
            sub += "«Об'єднати» — кожен файл лишається на своєму місці й працює, але диск зберігає його лише один раз. Нічого не видаляється."
        else:
            sub += "Копії переміщуються в Кошик — їх можна повернути кнопкою «Відмінити останнє»."
        if nprot: sub += " %d груп захищені (система, kiosk, mgOS, документи) — їх не чіпаємо." % nprot
        if self.d.get("dupes_total", 0) > len(self.groups):
            sub += " Показано %d найбільших груп із %d." % (len(self.groups), self.d["dupes_total"])
        self.h_sub.setText(sub)
        self.b_all.setText(("🟢 Об'єднати всі копії — %s" if merge else "🟢 Прибрати всі безпечні копії — %s") % hs(tot))
        self.b_all.setEnabled(tot > 0 and self.proc is None); self.b_plan.setEnabled(tot > 0 and self.proc is None)
        self.mode_all = "dedupe" if merge else "dupe-trash"
        if not srcs:
            self.ll.addWidget(L("Під цей фільтр нічого не підпадає.", 14, color=T["text2"])); return
        for sid, gs in srcs[:10]:
            self.ll.addWidget(self.src_card(sid, gs))

    def src_card(self, sid, gs):
        m = self.meta.get(sid, {"name": sid, "icon": "📁", "color": "#636366"})
        c = SrcCard(m["color"])
        free = sum(g["free"] for g in gs); cop = sum(self.ncopies(g) for g in gs)
        delg = [g for g in gs if g.get("del")]; delfree = sum(g["free"] for g in delg)
        h = QHBoxLayout(); h.setSpacing(12); h.setContentsMargins(8, 0, 0, 0)
        ic = L(m["icon"], 26, wrap=False); ic.setFixedWidth(36); h.addWidget(ic)
        tv = QVBoxLayout(); tv.setSpacing(2)
        tv.addWidget(L(m["name"], 16, True))
        tv.addWidget(L("%d копій у %d групах · можна звільнити %s" % (cop, len(gs), hs(free)), 13, color=T["text2"]))
        h.addLayout(tv, 1)
        h.addWidget(L(hs(free), 22, True, m["color"], wrap=False))
        ids = [g["id"] for g in gs]
        if self.can_merge and not self.c_safe.isChecked():
            h.addWidget(big_btn("Об'єднати", lambda _=False, i=ids, n=m["name"]: self.act("dedupe", i, n), GREEN))
        if delg:
            h.addWidget(big_btn("Видалити копії" + ("" if delfree == free else " (%s)" % hs(delfree)),
                                lambda _=False, i=[g["id"] for g in delg], n=m["name"]: self.act("dupe-trash", i, n), ORANGE))
        op = sid in self.open
        tg = big_btn("Сховати ▴" if op else "Що саме ▾", None)
        tg.clicked.connect(lambda _=False, s=sid: (self.open.symmetric_difference_update({s}), self.render()))
        h.addWidget(tg)
        c.lay.addLayout(h)
        if not self.can_merge or self.c_safe.isChecked():
            pass
        elif delg:
            c.lay.addWidget(L("Безпечніше — «Об'єднати»: файли лишаються на місцях. «Видалити копії» перемістить зайві копії в Кошик.",
                              13, color=T["text2"]))
        elif sid in ("python", "node", "dev", "games", "apps"):
            c.lay.addWidget(L("Файли програм — лише об'єднуємо, не видаляємо: усе продовжить працювати.", 13, color=T["text2"]))
        if op:
            n = self.shown.get(sid, PAGE)
            for g in gs[:n]:
                c.lay.addWidget(self.group_row(g))
            if len(gs) > n:
                more = big_btn("Ще %d — показати" % (len(gs) - n), None)
                more.clicked.connect(lambda _=False, s=sid, k=n: (self.shown.__setitem__(s, k + 20), self.render()))
                r = QHBoxLayout(); r.addWidget(more); r.addStretch(); c.lay.addLayout(r)
        return c

    def group_row(self, g):
        w = QWidget(); v = QVBoxLayout(w); v.setContentsMargins(44, 2, 0, 2); v.setSpacing(2)
        h = QHBoxLayout(); h.setSpacing(8)
        nc = self.ncopies(g)
        keep = g["names"][0] if g.get("names") else short(g["files"][0])
        lk = L("Залишимо: <b>%s</b>. Прибрати: %d %s (%s)" % (keep, nc, "копію" if nc == 1 else "копії" if nc < 5 else "копій", hs(g["free"])), 13)
        lk.setSizePolicy(QSizePolicy.Policy.Ignored, QSizePolicy.Policy.Preferred)
        h.addWidget(lk, 1)
        det = Btn("Докладніше", None, small=True); h.addWidget(det)
        v.addLayout(h)
        lines = []
        for i, p in enumerate(g["files"]):
            mark = "★ залишається" if i == 0 else ("🔒 захищено, не чіпаємо" if g["prot"][i] else "копія")
            lines.append("%s — %s" % (short(p), mark))
        dl = L("<br>".join(x.replace("&", "&amp;").replace("<", "&lt;") for x in lines), 12, color=T["text2"], sel=True)
        dl.hide(); v.addWidget(dl)
        det.clicked.connect(lambda _=False: dl.setVisible(not dl.isVisible()))
        return w

    # ---------- дії ----------
    def run(self, args, on_line, on_done):
        pr = QProcess(self); buf = {"b": b"", "last": None}
        def rd():
            buf["b"] += bytes(pr.readAllStandardOutput())
            *ls, buf["b"] = buf["b"].split(b"\n")
            for ln in ls:
                try: m = json.loads(ln)
                except Exception: continue
                if m.get("t") == "p" and on_line: on_line(m)
                else: buf["last"] = m
        def fin(*_a):
            rd()
            if buf["b"].strip():
                try: buf["last"] = json.loads(buf["b"])
                except Exception: pass
            on_done(buf["last"] or {"ok": False, "err": bytes(pr.readAllStandardError()).decode("utf-8", "replace")[-300:]})
        pr.readyReadStandardOutput.connect(rd); pr.finished.connect(fin)
        pr.start("python3", [SCANNER] + args)
        return pr

    def act(self, mode, ids, title, only_show=False):
        if self.proc is not None: return
        if ids is None: ids = [g["id"] for g in self.visible_groups()]
        if mode == "dupe-trash" and ids is not None:
            ids = [i for i in ids if any(g["id"] == i and g.get("del") for g in self.groups)]
        if not ids: return
        args = [mode, "--ids=" + ",".join(map(str, ids))]
        self.b_all.setEnabled(False); self.b_plan.setEnabled(False)
        self.res.setText("Готую план…"); self.res.show()

        def planned(res):
            self.b_all.setEnabled(True); self.b_plan.setEnabled(True); self.res.setText(""); self.res.hide()
            if not res.get("ok") or not res.get("files"):
                PlainDialog(self, "Нічого робити", res.get("err") or "Ці копії вже об'єднані, змінилися або захищені. "
                            "Натисніть «Сканувати», щоб оновити список.", [], [("ok", "Зрозуміло", None)]).exec(); return
            rows = [(s["name"], "%d файлів · %s" % (s["files"], hs(s["size"]))) for s in res.get("sources", [])]
            rows.append(("Разом", hs(res["total"])))
            if mode == "dedupe":
                t = ("Буде об'єднано %d копій. Кожен файл залишиться на своєму місці й працюватиме як раніше, але диск зберігатиме "
                     "однаковий вміст лише один раз. Перед об'єднанням система сама порівнює файли побайтово. "
                     "Звільниться ≈ %s." % (res["files"], hs(res["total"])))
                btns = [("no", "Скасувати", None), ("yes", "Об'єднати", GREEN)]
            else:
                t = ("Буде переміщено в Кошик %d копій (кожна ще раз звіряється з оригіналом). Оригінали залишаються. "
                     "Повернути можна кнопкою «Відмінити останнє». Місце звільниться після очищення Кошика: ≈ %s." % (res["files"], hs(res["total"])))
                btns = [("no", "Скасувати", None), ("yes", "Перемістити в Кошик", ORANGE)]
            if only_show:
                btns = [("no", "Закрити", None)] + btns[1:]
            dl = PlainDialog(self, ("Що буде зроблено — " if only_show else "Підтвердіть — ") + title, t, rows, btns)
            dl.exec()
            if dl.choice == "yes": self.apply(args, mode, res)
        self.run(args, None, planned)

    def apply(self, args, mode, plan):
        self.p_box.show(); self.p_bar.set(0); self.res.hide(); self.b_undo.hide()
        self.b_all.setEnabled(False); self.b_plan.setEnabled(False)
        verb = "Об'єдную" if mode == "dedupe" else "Переміщую в Кошик"
        self.p_lbl.setText(verb + "…")
        def line(m):
            self.p_bar.set(m["i"] / max(1, m["n"]))
            self.p_lbl.setText("%s %d з %d · %s · %s" % (verb, m["i"], m["n"], hs(m["bytes"]), m.get("name", "")))
        def done(r):
            self.proc = None; self.p_box.hide()
            ok_b = r.get("total", 0)
            if mode == "dedupe":
                txt = "Звільнено ≈ %s — об'єднано %d копій" % (hs(ok_b), r.get("files", 0))
            else:
                txt = "У Кошику %d копій (%s) — місце звільниться після очищення Кошика" % (r.get("files", 0), hs(ok_b))
            if r.get("canceled"): txt += " · зупинено на ваше прохання"
            if r.get("nerr"): txt += " · пропущено %d (змінились/відрізняються)" % r["nerr"]
            if not r.get("files") and not r.get("canceled"): txt = "Не вдалося: " + (r.get("err") or "; ".join(e[1] for e in r.get("errors", [])[:2]))
            self.o._st_dup_last = {"text": txt, "undo": bool(r.get("undo"))}
            self.res.setText(txt); self.res.show(); self.b_undo.setVisible(bool(r.get("undo")))
            self.b_all.setEnabled(True); self.b_plan.setEnabled(True)
            if r.get("files"): QTimer.singleShot(1500, lambda: self.o._st_scan(False))
        self.proc = self.run(args + ["--apply"], line, done)

    def cancel(self):
        if self.proc is not None:
            self.p_lbl.setText("Зупиняю після поточного файлу…")
            self.proc.terminate()

    def undo(self):
        def planned(res):
            if not res.get("ok"):
                PlainDialog(self, "Нема що відміняти", res.get("err") or "Файлів з останньої дії вже немає в Кошику.", [],
                            [("ok", "Зрозуміло", None)]).exec(); return
            dl = PlainDialog(self, "Повернути копії з Кошика?", "Буде повернуто %d файлів на їхні місця." % res["files"], [],
                             [("no", "Скасувати", None), ("yes", "Повернути", GREEN)])
            dl.exec()
            if dl.choice != "yes": return
            def done(r):
                self.o._st_dup_last = {"text": "Повернуто з Кошика: %d файлів" % r.get("files", 0), "undo": False}
                self.res.setText(self.o._st_dup_last["text"]); self.b_undo.hide()
                QTimer.singleShot(800, lambda: self.o._st_scan(False))
            self.run(["undo", "--apply"], None, done)
        self.run(["undo"], None, planned)
