"""#170: Налаштування → «Точки відновлення» (група «Система»).

Проста мова, великий текст. Уся робота — у ~/.local/bin/mgos-restore (JSON); тут лише показ і кнопки.
Читання (status/list) — без пароля; створення/видалення/відновлення — через `sudo -n /usr/local/sbin/mgos-restore-root`
(правило sudoers ставить одноразова команда встановлення).
"""
import os
import json
import time
from PyQt6.QtWidgets import (QWidget, QHBoxLayout, QVBoxLayout, QLabel, QLineEdit, QMessageBox, QInputDialog)
from PyQt6.QtCore import Qt, QProcess, QTimer, QDateTime
from mgset.simple_ui import (Card, StatusCard, BigButton, BigSeg, SwitchRow, Disclosure, sep, lbl, labeled,
                             OK, WARN, BAD, OFF)

TOOL = os.path.expanduser("~/.local/bin/mgos-restore")
ROOT_TOOL = "/usr/local/sbin/mgos-restore-root"
MONTHS = ["січня", "лютого", "березня", "квітня", "травня", "червня", "липня", "серпня", "вересня", "жовтня",
          "листопада", "грудня"]
KIND = {"manual": "створено вручну", "auto": "щомісячна, автоматично", "safety": "страхова, перед відновленням"}


def nice_date(ts):
    if not ts:
        return "невідомо коли"
    t = time.localtime(ts)
    return "%d %s %d, %02d:%02d" % (t.tm_mday, MONTHS[t.tm_mon - 1], t.tm_year, t.tm_hour, t.tm_min)


def nice_size(b):
    if b is None:
        return "розмір ще рахується"
    if b < 2**20:
        return "майже не займає місця"
    if b < 2**30:
        return "займає %d МБ" % (b // 2**20)
    return "займає %.1f ГБ" % (b / 2**30)


class PagesRestoreMixin:
    def create_restore_page(self):
        page, lay = self.page_base("restore")
        self.hero(lay, "restore", "Якщо після оновлення чи змін щось зламається — поверніть комп'ютер у стан, "
                                  "коли все працювало. Документи, фото і завантаження при цьому не зачіпаються.")
        self.page_words[self._building] += ["відновлення", "точка", "відкат", "резервна", "бекап", "знімок", "ядро", "оновлення"]
        self._rp_status = StatusCard()
        self._rp_status.set(OFF, "Перевіряю…", "")
        lay.addWidget(self._rp_status)

        act = Card()
        act.v.addWidget(lbl("Нова точка", "s_head"))
        act.v.addWidget(lbl("Збереже програми, налаштування, mgOS і ядро Linux у тому вигляді, як зараз. "
                            "Зазвичай займає менше хвилини.", "s_desc", wrap=True))
        self._rp_name = QLineEdit(); self._rp_name.setPlaceholderText("Назва, наприклад «Перед оновленням»")
        self._rp_name.setMinimumHeight(38); self._rp_name.setStyleSheet("font-size:15px;")
        act.v.addWidget(self._rp_name)
        row = QHBoxLayout(); row.setSpacing(10)
        self._rp_create = BigButton("Створити точку зараз", self._rp_do_create, primary=True)
        row.addWidget(self._rp_create); row.addStretch()
        act.v.addLayout(row)
        self._rp_msg = lbl("", "s_desc", wrap=True); self._rp_msg.hide()
        act.v.addWidget(self._rp_msg)
        lay.addWidget(act)

        lst = Card()
        lst.v.addWidget(lbl("Збережені точки", "s_head"))
        self._rp_list = QVBoxLayout(); self._rp_list.setSpacing(6)
        lst.v.addLayout(self._rp_list)
        lay.addWidget(lst)

        auto = Card()
        self._rp_auto = SwitchRow("Створювати автоматично раз на місяць", "Навіть якщо комп'ютер був вимкнений — "
                                  "точка з'явиться при наступному запуску.", "rp_auto", True, self._rp_set_auto)
        auto.v.addWidget(self._rp_auto)
        auto.v.addWidget(sep())
        self._rp_keep = BigSeg("rp_keep", [("3", "3"), ("6", "6"), ("12", "12")], "6", self._rp_set_keep)
        auto.v.addLayout(labeled("Скільки щомісячних точок зберігати:", self._rp_keep))
        auto.v.addWidget(lbl("Найстаріші щомісячні видаляються самі. Точки, створені вами, — тільки коли ви натиснете «Видалити».",
                             "s_desc", wrap=True))
        lay.addWidget(auto)

        tech = QWidget(); tv = QVBoxLayout(tech); tv.setContentsMargins(0, 0, 0, 0)
        self._rp_tech = lbl("", "s_mono", wrap=True)
        self._rp_tech.setTextInteractionFlags(Qt.TextInteractionFlag.TextSelectableByMouse)
        tv.addWidget(self._rp_tech)
        tc = Card(); tc.v.addWidget(Disclosure("Докладніше для майстрів", tech))
        lay.addWidget(tc)
        lay.addStretch()

        self._rp_procs = []; self._rp_busy = False; self._rp_st = {}
        orig = page.showEvent
        def on_show(e, orig=orig):
            orig(e); QTimer.singleShot(30, self._rp_refresh)
        page.showEvent = on_show
        return page

    # ── запуск команд ─────────────────────────────────────────────────────
    def _rp_run(self, args, done, root=False):
        p = QProcess(self)
        if root:
            p.setProgram("sudo"); p.setArguments(["-n", ROOT_TOOL] + args)
        else:
            p.setProgram("python3"); p.setArguments([TOOL] + args)
        def fin(*_):
            raw = bytes(p.readAllStandardOutput()).decode(errors="replace")
            err = bytes(p.readAllStandardError()).decode(errors="replace")
            try:
                d = json.loads(raw)
            except ValueError:
                d = {"ok": False, "message": (err or raw).strip()[:300] or "Немає відповіді"}
                if "password" in err or "пароль" in err or "sudo" in err:
                    d["error"] = "need_install"
            if p in self._rp_procs:
                self._rp_procs.remove(p)
            done(d)
        p.finished.connect(fin)
        self._rp_procs.append(p)
        p.start()

    def _rp_refresh(self):
        self._rp_run(["status"], self._rp_got_status)

    def _rp_got_status(self, st):
        self._rp_st = st
        self._rp_run(["list"], self._rp_got_list)

    def _rp_got_list(self, d):
        st, pts = self._rp_st, d.get("points", [])
        last = st.get("last")
        if not st.get("installed"):
            self._rp_status.set(WARN, "Точки відновлення ще не увімкнені",
                                "Потрібно один раз дати дозвіл адміністратора. Попросіть майстра виконати команду з розділу "
                                "«Докладніше для майстрів» (знизу).")
        elif not pts:
            self._rp_status.set(WARN, "Точок поки немає", "Натисніть «Створити точку зараз» — це безпечно і швидко.")
        elif not st.get("space_ok"):
            self._rp_status.set(WARN, "Мало місця на диску", "Нові точки можуть не створитися. Звільніть місце у розділі «Сховище».")
        else:
            age = (time.time() - last.get("created", 0)) / 86400
            self._rp_status.set(OK if age < 40 else WARN, "Остання точка: %s" % nice_date(last.get("created")),
                                "Все збережено ✅  Точок: %d." % len(pts) if age < 40 else
                                "Остання точка давно — варто створити нову.")
        while self._rp_list.count():
            w = self._rp_list.takeAt(0).widget()
            if w: w.deleteLater()
        if not pts:
            self._rp_list.addWidget(lbl("Тут з'являться ваші точки відновлення.", "s_desc"))
        for i, p in enumerate(pts):
            if i: self._rp_list.addWidget(sep())
            self._rp_list.addWidget(self._rp_row(p))
        c = st.get("conf", {})
        self._rp_auto.sw.blockSignals(True)
        try:
            self._rp_auto.sw.setChecked(bool(c.get("auto", True)))
        except Exception:
            pass
        self._rp_auto.sw.blockSignals(False)
        nxt = st.get("timer", {}).get("next", "")
        self._rp_auto.state.setText(("Наступна: " + nxt) if (nxt and c.get("auto", True) and st.get("installed")) else
                                    ("Вимкнено" if not c.get("auto", True) else "Почне працювати після увімкнення точок"))
        self._rp_tech.setText(
            "Встановлено: %s\nВільно на диску: %s ГБ (%s%%), мінімум для нової точки: %s ГБ / %s%%\n"
            "Ротація: щомісячних %s, страхових %s; ручні — лише вручну\nТаймер: %s\n"
            "Механізм: read-only знімок btrfs підтому @ (разом із /boot: ядро, initramfs, мікрокод) + reflink-копія "
            "~/.config, ~/.local/share/mgos, ~/.local/bin, dotfiles (без кешів і браузерів) + архів /boot/efi + manifest.json "
            "(пакети pacman, ядро, git mgOS). Сховище: top-level підтом @mgos-restore.\n"
            "Відкат: страхова точка → @ перейменовується в @mgos-restore/_trash → знімок точки стає новим @ → перезавантаження.\n"
            "Якщо система не стартує: меню GRUB → «mgOS: точки відновлення».\nІнструкція: ~/.local/share/mgos/recovery/docs/RESTORE_POINTS.md\n"
            "Увімкнути (один раз):  %s"
            % ("так" if st.get("installed") else "НІ", st.get("free_gb"), st.get("free_pct"), c.get("min_free_gb"), c.get("min_free_pct"),
               c.get("keep_auto"), c.get("keep_safety"), st.get("timer"), st.get("install_cmd", "")))
        k = str(c.get("keep_auto", 6))
        if k in ("3", "6", "12") and hasattr(self._rp_keep, "current") and self._rp_keep.current != k:
            self._rp_keep.current = k; self._rp_keep._x = ["3", "6", "12"].index(k); self._rp_keep.update()

    def _rp_row(self, p):
        w = QWidget(); h = QHBoxLayout(w); h.setContentsMargins(0, 6, 0, 6); h.setSpacing(12)
        col = QVBoxLayout(); col.setSpacing(3)
        col.addWidget(lbl(p.get("name") or "Точка", "s_row"))
        col.addWidget(lbl("%s · %s · %s" % (nice_date(p.get("created")), KIND.get(p.get("kind"), ""), nice_size(p.get("size_excl"))), "s_desc"))
        col.addWidget(lbl("Всередині: програми, налаштування, mgOS, ядро Linux" + (" — " + p["note"] if p.get("note") else ""), "s_desc", wrap=True))
        h.addLayout(col, 1)
        h.addWidget(BigButton("Відновити", lambda pid=p["id"], n=p.get("name"): self._rp_ask_restore(pid, n)), 0, Qt.AlignmentFlag.AlignVCenter)
        h.addWidget(BigButton("Видалити", lambda pid=p["id"], n=p.get("name"): self._rp_ask_delete(pid, n), danger=True), 0, Qt.AlignmentFlag.AlignVCenter)
        return w

    # ── дії ───────────────────────────────────────────────────────────────
    def _rp_say(self, text):
        self._rp_msg.setText(text); self._rp_msg.show()

    def _rp_not_installed(self, d):
        if d.get("error") in ("need_install", "need_root") or not self._rp_st.get("installed"):
            self._rp_say("Спершу потрібно один раз увімкнути точки відновлення (дозвіл адміністратора). "
                         "Команда — у розділі «Докладніше для майстрів».")
            return True
        return False

    def _rp_do_create(self):
        if self._rp_busy:
            return
        if not self._rp_st.get("installed"):
            return self._rp_not_installed({})
        self._rp_busy = True; self._rp_create.setEnabled(False); self._rp_create.setText("Створюю точку…")
        self._rp_say("⏳ Зберігаю систему і налаштування. Можна далі користуватися комп'ютером.")
        name = self._rp_name.text().strip() or "Точка вручну"
        self._rp_run(["create", "--name", name], self._rp_created, root=True)

    def _rp_created(self, d):
        self._rp_busy = False; self._rp_create.setEnabled(True); self._rp_create.setText("Створити точку зараз")
        if d.get("ok"):
            p = d.get("point", {})
            self._rp_say("✅ Точку «%s» створено за %s с, вона %s." % (p.get("name"), p.get("seconds"), nice_size(p.get("size_excl"))))
            self._rp_name.clear()
        elif not self._rp_not_installed(d):
            self._rp_say("❌ Не вдалося: " + d.get("message", ""))
        self._rp_refresh()

    def _rp_ask_delete(self, pid, name):
        r = QMessageBox.question(self, "Видалити точку?", "Видалити точку «%s»?\n\nДо неї більше не можна буде повернутися. "
                                 "Ваші файли і система не зміняться." % name)
        if r == QMessageBox.StandardButton.Yes:
            self._rp_say("⏳ Видаляю…")
            self._rp_run(["delete", pid], lambda d: (self._rp_say("✅ Видалено." if d.get("ok") else "❌ " + d.get("message", "")),
                                                     self._rp_refresh()), root=True)

    def _rp_ask_restore(self, pid, name):
        if not self._rp_st.get("installed"):
            return self._rp_not_installed({})
        box = QMessageBox(self); box.setWindowTitle("Відновити комп'ютер?")
        box.setText("Повернути комп'ютер у стан «%s»?" % name)
        box.setInformativeText(
            "Що буде:\n• програми, mgOS, налаштування і ядро Linux стануть такими, як тоді;\n"
            "• все, що ви встановили або змінили в налаштуваннях ПІСЛЯ цієї точки, зникне;\n"
            "• документи, фото, завантаження та ігри НЕ зачіпаються;\n"
            "• перед цим автоматично збережеться страхова точка — можна буде повернутися назад;\n"
            "• потрібне перезавантаження.")
        yes = box.addButton("Відновити", QMessageBox.ButtonRole.DestructiveRole)
        box.addButton("Скасувати", QMessageBox.ButtonRole.RejectRole)
        box.exec()
        if box.clickedButton() is not yes:
            return
        self._rp_say("⏳ Готую відновлення… Не вимикайте комп'ютер.")
        self._rp_run(["restore", pid], self._rp_restored, root=True)

    def _rp_restored(self, d):
        if not d.get("ok"):
            self._rp_say("❌ Не вдалося, систему не змінено: " + d.get("message", "")); return
        self._rp_say("✅ " + d.get("message", "Готово."))
        r = QMessageBox.question(self, "Перезавантажити?", "Все готово. Перезавантажити комп'ютер зараз?")
        if r == QMessageBox.StandardButton.Yes:
            QProcess.startDetached("systemctl", ["reboot"])
        self._rp_refresh()

    def _rp_set_auto(self, *a):
        on = bool(a[-1]) if a else True
        self._rp_run(["set", "--key", "auto", "--value", "1" if on else "0"], lambda d: self._rp_refresh())

    def _rp_set_keep(self, *a):
        v = str(a[-1]) if a else "6"
        self._rp_run(["set", "--key", "keep_auto", "--value", v], lambda d: self._rp_refresh())
