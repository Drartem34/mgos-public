// Порт mgset/pages_input.py: сторінки keyboard, trackpad, mouse, magicmouse, magickb.
#include "core.h"
#include <QRegularExpression>

// ---------------- Клавіатура ----------------
static QWidget *kbdLightControl(MeguminSettings *s) {
    if (KBD_LED.isEmpty()) return nullptr;
    QString base = "/sys/class/leds/" + KBD_LED;
    bool ok1 = false, ok2 = false;
    int mx = readText(base + "/max_brightness").trimmed().toInt(&ok1);
    int cur = readText(base + "/brightness").trimmed().toInt(&ok2);
    if (!ok1 || !ok2 || mx <= 0) return nullptr;
    QStringList names = (mx == 3) ? QStringList{"Вимк.", "Слабка", "Середня", "Яскрава"} : QStringList{};
    SegOptions opts;
    for (int i = 0; i <= mx; i++)
        opts.append({QString::number(i), i < names.size() ? names[i] : QString::number(i)});
    return new SegmentedSelector("kbd_light", opts, QString::number(cur),
                                 [s](const QString &k, const QJsonValue &v) { s->saveSetting(k, v.toString().toInt()); });
}

static QWidget *buildKeyboard(MeguminSettings *s) {
    QVBoxLayout *lay;
    QScrollArea *page = s->pageBase("keyboard", lay);
    QString lays = QJsonDocument::fromJson(runCapture("hyprctl", {"getoption", "input:kb_layout", "-j"}, 1000).toUtf8())
                       .object()["str"].toString();
    QString desc = lays.isEmpty() ? QString("Повтор клавіш і розкладки.")
                                  : QString("Розкладки: %1").arg(lays.toUpper().replace(',', " · "));
    s->hero(lay, "keyboard", desc);
    lay->addWidget(s->createCard({
        new SettingRow("Швидкість повтору", "Скільки символів за секунду, коли клавішу затиснуто",
                       s->sl("kb_rate", 10, 60, "", {{"Повільно", "Швидко"}, 8, 240, {}})),
        new SettingRow("Затримка перед повтором", "",
                       s->sl("kb_delay", 150, 800, "", {{"Коротка", "Довга"}, 8, 240, {}})),
    }));
    lay->addWidget(s->createCard({
        new SettingRow("Перемикання розкладки", "Alt + Shift"),
        new SettingRow("Яскравість екрана", "Fn + F2 / Fn + F3"),
    }));
    if (!KBD_LED.isEmpty()) {
        s->section(lay, "Підсвітка клавіатури");
        lay->addWidget(s->createCard({
            new SettingRow("Яскравість підсвітки",
                           "Fn + F9. Контролер ноутбука вміє лише 3 рівні + вимкнено — більше рівнів залізо не підтримує",
                           kbdLightControl(s)),
        }));
    }
    s->section(lay, "Apple Magic Keyboard");
    lay->addWidget(s->createCard({
        new SettingRow("Apple Magic Keyboard", "Окрема сторінка: верхній ряд F1–F12, Command / Option, Fn",
                       nullptr, [s] { s->openPage("magickb"); }),
    }));
    auto *t = new QLineEdit;
    t->setPlaceholderText("Перевірте повтор клавіш тут…");
    lay->addWidget(t);
    return page;
}

// ---------------- Вібрація Magic Trackpad (~/.config/mgos/haptic.json) ----------------
struct HapticState : QObject {
    QPointer<MeguminSwitch> inertiaSw;
    QList<QPointer<MeguminSwitch>> whenSws;
    explicit HapticState(QObject *p) : QObject(p) {}

    static QJsonObject cfg() { return readJsonFile(hp(".config/mgos/haptic.json")); }
    static void setDim(QWidget *w, bool on) {
        if (!w) return;
        w->setEnabled(on);
        if (on) w->setGraphicsEffect(nullptr);
        else {
            auto *e = new QGraphicsOpacityEffect(w);
            e->setOpacity(0.4);
            w->setGraphicsEffect(e);
        }
    }
    static QStringList whenList(const QJsonObject &c) {
        QJsonValue w = c.value("when");
        if (w.isString()) return {w.toString()};
        if (w.isArray()) {
            QStringList r;
            for (const auto &v : w.toArray()) r << v.toString();
            return r;
        }
        return {"move"};
    }
    void save(const QString &key, const QJsonValue &val) {
        QJsonObject c = cfg();
        if (key.startsWith("when_")) {
            QStringList w = whenList(c);
            QString k = key.mid(5);
            w.removeAll(k);
            if (val.toBool()) w << k;
            c["when"] = QJsonArray::fromStringList(w);
        } else {
            c[key] = val;
        }
        if (key == "touch") {
            bool on = val.toBool();
            if (!on) c["inertia"] = false;
            if (inertiaSw) {
                if (!on) inertiaSw->setChecked(false);
                setDim(inertiaSw, on);
            }
            for (auto &sw : whenSws) setDim(sw, on);
        }
        writeFileAtomic(hp(".config/mgos/haptic.json"), QJsonDocument(c).toJson(QJsonDocument::Compact));
        if (key == "click" || (key == "strength" && c.value("click").toBool()))
            spawn(hp(".local/bin/mgos-haptic"), {c.value("click").toBool() ? "click-on" : "click-off"});
        if (key == "touch" || key == "click") {
            QString act = (c.value("touch").toBool() || c.value("click").toBool()) ? "start" : "stop";
            spawn("systemctl", {"--user", act, "mgos-haptic-touch.service"});
        }
    }
    SaveCb saver() {
        return [this](const QString &k, const QJsonValue &v) { save(k, v); };
    }
    MeguminSwitch *inertiaSwitch() {
        QJsonObject c = cfg();
        bool on = c.value("touch").toBool();
        auto *sw = new MeguminSwitch("inertia", on && c.value("inertia").toBool(), saver());
        setDim(sw, on);
        inertiaSw = sw;
        return sw;
    }
    MeguminSwitch *whenSwitch(const QString &k) {
        QJsonObject c = cfg();
        bool on = c.value("touch").toBool();
        auto *sw = new MeguminSwitch("when_" + k, whenList(c).contains(k), saver());
        setDim(sw, on);
        whenSws << sw;
        return sw;
    }
};

// ---------------- Трекпад ----------------
static QWidget *buildTrackpad(MeguminSettings *s) {
    QVBoxLayout *lay;
    QScrollArea *page = s->pageBase("trackpad", lay);
    QStringList pads = s->tp->touchpads();
    s->hero(lay, "trackpad", pads.isEmpty()
            ? QString("Тачпад не знайдено — налаштування застосуються, щойно він з'явиться.")
            : QString("Тачпад: %1").arg(pads.join(", ")));

    auto *pv = new TrackpadPreview(s->tp);
    lay->addWidget(new GroupCard(pv));
    QObject::connect(s, &MeguminSettings::settingChanged, pv, [pv](const QString &k, const QJsonValue &) {
        if (k.startsWith("tp_")) pv->update();
    });

    auto *stack = new QStackedWidget;
    auto *tabs = new SegmentedSelector("tp_tab",
                                       {{"point", "Наведення і клік"}, {"scroll", "Прокрутка"},
                                        {"gest", "Інші жести"}, {"apple", "Apple Trackpad"}},
                                       "point",
                                       [stack, pv](const QString &, const QJsonValue &v) {
                                           QString id = v.toString();
                                           static const QStringList order = {"point", "scroll", "gest", "apple"};
                                           stack->setCurrentIndex(qMax(0, order.indexOf(id)));
                                           static const QHash<QString, QString> pmap = {
                                               {"point", "pointer"}, {"scroll", "scroll"}, {"gest", "swipe"}, {"apple", "pointer"}};
                                           pv->setMode(pmap.value(id, "pointer"));
                                       },
                                       nullptr, 150);
    auto *th = new QHBoxLayout; th->addStretch(); th->addWidget(tabs); th->addStretch();
    lay->addLayout(th);

    auto R = [pv](const QString &title, const QString &desc, QWidget *ctl, const QString &mode) {
        return new SettingRow(title, desc, ctl, nullptr, pv, mode);
    };

    lay->addWidget(s->createCard({
        new SettingRow("Налаштувати жести на цьому ПК",
                       "Створює/виправляє файли жестів (3 пальці, док, Runner) і застосовує налаштування з цих вкладок",
                       new LinkButton("Налаштувати", [s] { s->tp->setup_gestures(); })),
    }));

    auto *hs = new HapticState(page);
    auto *strengthCtl = new QWidget;
    auto *slh = new QHBoxLayout(strengthCtl); slh->setContentsMargins(0, 0, 0, 0); slh->setSpacing(12);
    slh->addWidget(new MeguminSlider("strength", HapticState::cfg().value("strength").toInt(50), 0, 100, "%",
                                     hs->saver(), SliderOpts{{}, 0, 200, {}}));
    slh->addWidget(new LinkButton("Тест", [] { spawn(hp(".local/bin/mgos-haptic"), {"double"}); }));

    auto *apple = s->createCard({
        new SettingRow("Драйвер Apple-трекпада",
                       "Magic Trackpad / Magic Mouse по Bluetooth: завантажує драйвер ядра, дозволяє підключення, додає в автозапуск. Один раз на ПК, спитає пароль",
                       new LinkButton("Встановити драйвер", [s] { s->tp->install_driver(); })),
        new SettingRow("Доступ до вібрації",
                       "Один раз на ПК: дозволяє програмі писати в Magic Trackpad (hidraw) і керувати курсором (uinput). Спитає пароль",
                       new LinkButton("Дозволити", [s] { s->tp->install_haptic_access(); })),
        new SettingRow("Сила вібрації",
                       "Magic Trackpad 2 (Bluetooth): 0 — вимкнено. Якщо не вібрує — спершу натисніть «Дозволити» вище",
                       strengthCtl),
        new SettingRow("Haptic-клік як у macOS",
                       "Клік тачпада супроводжується коротким чітким імпульсом Force Touch, сила — зі слайдера вище. Одноразовий запис у тачпад, без фонового процесу; вібрація руху/скролу керується окремо нижче",
                       new MeguminSwitch("click", HapticState::cfg().value("click").toBool(), hs->saver())),
        new SettingRow("Вібрація інтерфейсу (як macOS)",
                       "Унікальні візерунки для анімацій вікон (згортання/відновлення, тягнення, зміна розміру), доку, панелей і перемикання столів. Простий клік не вібрує, фонових процесів немає. Сила — зі слайдера вище",
                       new MeguminSwitch("ui", HapticState::cfg().value("ui").toBool(), hs->saver())),
        new SettingRow("Вібрація при русі пальця (як Steam Deck)",
                       "Слабкі імпульси, поки палець ковзає по тачпаду. Фоновий процес працює лише поки увімкнено",
                       new MeguminSwitch("touch", HapticState::cfg().value("touch").toBool(), hs->saver())),
        new SettingRow("Вібрувати: рух курсора одним пальцем",
                       "Звичайне водіння курсора (за замовчуванням). Потрібна вібрація при русі",
                       hs->whenSwitch("move")),
        new SettingRow("Вібрувати: скрол двома пальцями",
                       "Прокрутка сторінок і списків, трохи рідші імпульси. Потрібна вібрація при русі",
                       hs->whenSwitch("scroll")),
        new SettingRow("Вібрувати: будь-який дотик/жест",
                       "Завжди, поки палець рухається, за будь-якої кількості пальців. Потрібна вібрація при русі",
                       hs->whenSwitch("any")),
        new SettingRow("Інерція курсора (як Steam Deck)",
                       "Після відриву пальця курсор ще котиться й слабко вібрує. Доступно лише з увімкненою вібрацією при русі",
                       hs->inertiaSwitch()),
    });

    auto *point = s->createCard({
        R("Швидкість курсора", "", s->sl("tp_speed", 0, 100, "", {{"Повільно", "Швидко"}, 10, 240, {}}), "pointer"),
        R("Без прискорення курсора", "Курсор завжди рухається з однією швидкістю, скільки б ви не прискорювали палець", s->sw("tp_noaccel"), "pointer"),
        R("Клік дотиком", "Торкання одним пальцем = клік", s->sw("tp_tap", true), "tap"),
        R("Додатковий клік", "Правий клік", s->seg("tp_secondary", {{"fingers", "Двома пальцями"}, {"corner", "У правому куті"}}), "secondary"),
        R("Перетягування дотиком", "Подвійний дотик і рух — перетягнути вікно чи файл", s->sw("tp_tap_drag", true), "drag"),
        R("Фіксація перетягування", "Можна відпустити палець і продовжити тягнути", s->sw("tp_drag_lock"), "drag"),
        R("Середній клік", "Одночасне натискання лівої та правої кнопки", s->sw("tp_middle"), "secondary"),
        R("Вимикати під час набору", "Ігнорувати випадкові дотики, коли друкуєте", s->sw("tp_dwt"), "typing"),
    });

    auto *scroll = s->createCard({
        R("Природний напрямок", "Вміст рухається за пальцями (як на телефоні)", s->sw("tp_natural"), "scroll"),
        R("Швидкість прокрутки", "", s->sl("tp_scroll", 20, 200, "%", {{}, 0, 220, {}}), "scroll"),
    });

    auto *gest = s->createCard({
        R("Змах між робочими столами", "Трьома пальцями вліво / вправо", nullptr, "swipe"),
        R("Інвертувати змах", "Стіл їде в бік руху пальців", s->sw("tp_swipe_invert"), "swipe"),
        R("Довжина змаху", "Скільки треба провести, щоб перемкнути стіл", s->sl("tp_swipe_dist", 150, 600, " px", {{}, 0, 220, {}}), "swipe"),
        R("Створювати новий стіл", "Змах за останній стіл відкриває новий", s->sw("tp_swipe_new", true), "swipe"),
        R("Кілька столів одним змахом", "Не зупинятися на сусідньому столі", s->sw("tp_swipe_forever", true), "swipe"),
        R("Три пальці вгору",
          "«Повний екран» — вікно на весь екран, короткий змах трьома пальцями вниз повертає назад. "
          "«Розгорнути» — те саме, але панель і док лишаються. У відкритому просторі жест угору повертає вікно під курсором на стіл",
          s->seg("tp_swipe_up", {{"fullscreen", "Повний екран"}, {"maximize", "Розгорнути"}, {"runner", "Runner"}, {"off", "Нічого"}}), "fullscreen"),
        R("Тап трьома пальцями", "Відкрити / сховати пошук (Runner). Увага: середній клік мишею теж відкриватиме Runner",
          s->seg("tp_tap3", {{"runner", "Runner"}, {"middle", "Середній клік"}}), "tap3"),
        R("Сила натиску для Runner",
          "Magic Trackpad, три пальці. 0% — досить дотику (тап). 25% — звичайний клік. "
          "50% — клік, а потім сильніший натиск («другий клік») відкриває Runner",
          s->segInt("tp_tap3_force", {{0, "0%"}, {25, "25%"}, {50, "50%"}}, 0), "tap3"),
        R("Три пальці вниз",
          "«Вікно в док» — як Super+Q, але вікно стікає в док за пальцями; на повноекранному вікні короткий змах лише виходить з повного екрана; "
          "не довели жест до кінця — вікно повертається на місце (захист від випадкового згортання)",
          s->seg("tp_swipe_down", {{"minimize", "Вікно в док"}, {"runner", "Сховати Runner"}, {"off", "Нічого"}}), "minimize"),
        R("Довжина жесту «вікно в док»", "Скільки провести вниз; вікно ховається, лише якщо пройдено ~¾ шляху",
          s->sl("tp_min_dist", 150, 600, " px", {{}, 0, 220, {}}), "minimize"),
        R("Анімація джина (зжаття вікна)",
          "Увімкнено — вікно стікає «лійкою» в іконку. Вимкнено — просто плавно зменшується в іконку (без вигину). Без анімацій / в еко-режимі — миттєво зникає",
          s->sw("genie_anim", true), "minimize"),
        R("«Здача» вікна в іконку",
          "Закриття/згортання (Super+Q, жест): вікно стискається в іконку програми в доці, а іконка пружно вдавлюється й відскакує. Без анімацій / в еко-режимі — просто зникає",
          s->sw("genie_squash", true), "minimize"),
        R("Відкриття з іконки",
          "Запуск програми з доку: вікно виростає з її іконки (зворотно до «здачі»). Без анімацій / в еко-режимі — з'являється миттєво",
          s->sw("genie_grow", true), "minimize"),
        R("Швидкість «здачі»", "Тривалість анімації вікно → іконка",
          s->sl("genie_speed", 50, 200, "%", {{}, 0, 220, {}}), "minimize"),
    });

    for (GroupCard *c : {point, scroll, gest, apple}) {
        auto *w = new QWidget;
        auto *l = new QVBoxLayout(w); l->setContentsMargins(0, 0, 0, 0);
        l->addWidget(c); l->addStretch();
        stack->addWidget(w);
    }
    lay->addWidget(stack);
    s->tp->ensure_source();
    return page;
}

// ---------------- Миша ----------------
static QWidget *buildMouse(MeguminSettings *s) {
    QVBoxLayout *lay;
    QScrollArea *page = s->pageBase("mouse", lay);
    s->hero(lay, "mouse", "Швидкість, прокрутка й кнопки миші. Окремі налаштування для Apple Magic Mouse.");
    lay->addWidget(s->createCard({
        new SettingRow("Швидкість курсора", "", s->sl("ms_speed", 0, 100, "", {{"Повільно", "Швидко"}, 10, 240, {}})),
        new SettingRow("Прискорення", "Рівне — для ігор і точної роботи",
                       s->seg("ms_accel", {{"flat", "Рівне"}, {"adaptive", "Адаптивне"}})),
        new SettingRow("Природна прокрутка", "Вміст рухається за коліщатком, як на трекпаді", s->sw("ms_natural")),
        new SettingRow("Швидкість прокрутки", "", s->sl("ms_scroll", 20, 300, "%", {{}, 0, 220, {}})),
        new SettingRow("Миша для лівої руки", "Поміняти ліву й праву кнопки", s->sw("ms_left")),
    }));
    s->section(lay, "Apple Magic Mouse");
    lay->addWidget(s->createCard({
        new SettingRow("Apple Magic Mouse", "Окрема сторінка: жести на поверхні, вторинний клік, прокрутка дотиком",
                       nullptr, [s] { s->openPage("magicmouse"); }),
    }));
    return page;
}

// ---------------- Apple Magic Mouse ----------------
static QList<QPair<QString, QString>> mmDriverWanted(TouchpadBackend *tp) {
    return {
        {"emulate_scroll_wheel", tp->gb("mm_scroll") ? "Y" : "N"},
        {"scroll_speed", QString::number(qBound(0, tp->gi("mm_scroll_speed"), 63))},
        {"scroll_acceleration", tp->gb("mm_scroll_accel") ? "Y" : "N"},
        {"emulate_3button", tp->gb("mm_middle") ? "Y" : "N"},
    };
}

static QPair<bool, QString> mmDriverStatus(TouchpadBackend *tp) {
    auto want = mmDriverWanted(tp);
    QStringList parts;
    for (const auto &kv : want) parts << kv.first + "=" + kv.second;
    QString line = "options hid_magicmouse " + parts.join(' ');
    bool saved = readText("/etc/modprobe.d/mgos-magicmouse.conf").trimmed() == line;
    if (!QDir(MM_PARAMS).exists())
        return {saved, saved ? "Збережено — спрацює, щойно миша підключиться" : "Ще не застосовано (потрібен пароль)"};
    bool live = true;
    for (const auto &kv : want) {
        if (readText(MM_PARAMS + "/" + kv.first).trimmed() != kv.second) { live = false; break; }
    }
    bool ok = saved && live;
    return {ok, ok ? "Драйвер налаштовано" : "Є незастосовані зміни (потрібен пароль)"};
}

static int upowerBattery(const QString &kind, bool requireMagic) {
    for (const QString &dev : runCapture("upower", {"-e"}, 2000).split('\n', Qt::SkipEmptyParts)) {
        if (!dev.contains(kind)) continue;
        QString info = runCapture("upower", {"-i", dev.trimmed()}, 2000);
        QString low = info.toLower();
        if (requireMagic ? !low.contains("magic") : (!low.contains("magic") && !low.contains("apple"))) continue;
        QRegularExpressionMatch m = QRegularExpression(R"(percentage:\s*(\d+))").match(info);
        if (m.hasMatch()) return m.captured(1).toInt();
    }
    return -1;
}

static QWidget *buildMagicMouse(MeguminSettings *s) {
    QVBoxLayout *lay;
    QScrollArea *page = s->pageBase("magicmouse", lay);
    QStringList magic = s->tp->magic_mice();
    QString state;
    if (!magic.isEmpty()) {
        int bat = upowerBattery("mouse", true);
        state = QString("Підключено") + (bat >= 0 ? QString(" · заряд %1%").arg(bat) : QString());
    } else {
        state = "Не підключена — увімкніть мишу (зелений індикатор) і підключіть у Bluetooth";
    }
    s->hero(lay, "magicmouse",
            "Apple Magic Mouse: курсор, клік правою чи лівою стороною, прокрутка дотиком. "
            "Наведіть на пункт — картинка покаже, що він робить.",
            new LinkButton("Bluetooth", [s] { s->launchApp("blueman-manager"); }));

    auto *pv = new MagicMousePreview(s->tp);
    lay->addWidget(new GroupCard(pv));
    auto row = [pv](const QString &t, const QString &d, QWidget *c, const QString &m) {
        return new SettingRow(t, d, c, nullptr, pv, m);
    };
    lay->addWidget(s->createCard({row("Стан", state, nullptr, "point")}));

    s->section(lay, "Наведення і клік");
    lay->addWidget(s->createCard({
        row("Швидкість курсора", "Magic Mouse зазвичай повільніша за звичайну мишу",
            s->sl("mm_speed", 0, 100, "", {{"Повільно", "Швидко"}, 10, 240, {}}), "point"),
        row("Прискорення", "Рівне — для точної роботи",
            s->seg("mm_accel", {{"adaptive", "Адаптивне"}, {"flat", "Рівне"}}), "point"),
        row("Вторинний клік", "Яким боком миші відкривати контекстне меню",
            s->segBool("mm_left", {{false, "Правий бік"}, {true, "Лівий бік"}}, false), "secondary"),
        row("Середній клік", "Натискання посередині миші = середня кнопка (вкладка, вставлення)",
            s->sw("mm_middle"), "middle"),
    }));

    s->section(lay, "Прокрутка дотиком");
    lay->addWidget(s->createCard({
        row("Прокрутка дотиком", "Проведіть пальцем по поверхні миші — прокрутка в усі боки",
            s->sw("mm_scroll", true), "scroll"),
        row("Природна прокрутка", "Як у macOS: сторінка їде за пальцем",
            s->sw("mm_natural", true), "scroll"),
        row("Швидкість прокрутки", "",
            s->sl("mm_scroll_speed", 0, 63, "", {{"Повільно", "Швидко"}, 8, 240, {}}), "scroll_h"),
        row("Інерція прокрутки", "Швидкий змах прокручує далі",
            s->sw("mm_scroll_accel", true), "inertia"),
    }));

    s->section(lay, "Драйвер");
    auto st = mmDriverStatus(s->tp);
    auto *statusRow = new SettingRow("Застосувати до драйвера", QString(st.first ? "✓ " : "• ") + st.second);
    auto refresh = [s, statusRow] {
        auto r = mmDriverStatus(s->tp);
        statusRow->setDescription(QString(r.first ? "✓ " : "• ") + r.second);
    };
    auto apply = [s, refresh] {
        auto want = mmDriverWanted(s->tp);
        QStringList opts, live;
        for (const auto &kv : want) {
            opts << kv.first + "=" + kv.second;
            live << QString("echo %1 > /sys/module/hid_magicmouse/parameters/%2").arg(kv.second, kv.first);
        }
        QString root = QString("echo 'options hid_magicmouse %1' > /etc/modprobe.d/mgos-magicmouse.conf && "
                               "if [ -d /sys/module/hid_magicmouse ]; then %2; else modprobe hid_magicmouse 2>/dev/null; true; fi")
                           .arg(opts.join(' '), live.join("; "));
        QString rootJson = QString::fromUtf8(QJsonDocument(QJsonArray{root}).toJson(QJsonDocument::Compact));
        rootJson = rootJson.mid(1, rootJson.size() - 2);
        QString cmd = QString("echo 'Apple Magic Mouse: застосовую параметри драйвера (потрібен пароль)'; "
                              "sudo sh -c %1 && echo '✓ Готово' || echo '✗ Не вдалося'; sleep 1.2").arg(rootJson);
        QProcess::startDetached("kitty", {"--class", "mgos-recovery", "-e", "bash", "-c", cmd});
        QTimer::singleShot(4000, s, refresh);
        QTimer::singleShot(15000, s, refresh);
    };
    // Додаємо кнопку у statusRow через перевизначений layout
    auto *btn = new LinkButton("Застосувати", apply);
    statusRow->layout()->addWidget(btn);
    statusRow->control = btn;

    QObject::connect(s, &MeguminSettings::settingChanged, statusRow, [refresh, pv](const QString &k, const QJsonValue &) {
        if (!k.startsWith("mm_")) return;
        refresh();
        QString cur = pv->mode();
        if (cur == "secondary_left") cur = "secondary";
        else if (cur == "off") cur = "scroll";
        pv->resetMode();
        pv->setMode(cur);
    });

    lay->addWidget(s->createCard({
        new SettingRow("Що це",
                       "Прокрутка дотиком, інерція і середній клік — параметри драйвера hid_magicmouse "
                       "(потрібен пароль один раз); швидкість, прискорення й бік кліку застосовуються одразу"),
        statusRow,
    }));
    return page;
}

// ---------------- Apple Magic Keyboard ----------------
static QStringList magicKeyboards() {
    QStringList r;
    QJsonObject o = QJsonDocument::fromJson(runCapture("hyprctl", {"devices", "-j"}, 1000).toUtf8()).object();
    for (const QJsonValue &v : o["keyboards"].toArray()) {
        QString n = v.toObject()["name"].toString(), l = n.toLower();
        if (l.contains("magic") || (l.contains("apple") && l.contains("keyboard"))) r << n;
    }
    return r;
}

static QList<QPair<QString, QString>> mkWanted(TouchpadBackend *tp) {
    return {
        {"fnmode", QString::number(tp->gi("mk_fnmode"))},
        {"swap_opt_cmd", QString::number(tp->gi("mk_swap_opt_cmd"))},
        {"swap_ctrl_cmd", QString::number(tp->gi("mk_swap_ctrl_cmd"))},
        {"swap_fn_leftctrl", QString::number(tp->gi("mk_swap_fn_leftctrl"))},
        {"iso_layout", QString::number(tp->gi("mk_iso_layout"))},
    };
}

static QPair<bool, QString> mkDriverStatus(TouchpadBackend *tp) {
    auto want = mkWanted(tp);
    QStringList parts;
    for (const auto &kv : want) parts << kv.first + "=" + kv.second;
    QString line = "options hid_apple " + parts.join(' ');
    bool saved = readText("/etc/modprobe.d/mgos-magickeyboard.conf").trimmed() == line;
    if (!QDir(MK_PARAMS).exists())
        return {saved, saved ? "Збережено — спрацює, щойно клавіатура підключиться" : "Ще не застосовано (потрібен пароль)"};
    bool live = true;
    for (const auto &kv : want) {
        if (readText(MK_PARAMS + "/" + kv.first).trimmed() != kv.second) { live = false; break; }
    }
    bool ok = saved && live;
    return {ok, ok ? "Драйвер налаштовано" : "Є незастосовані зміни (потрібен пароль)"};
}

static QWidget *buildMagicKb(MeguminSettings *s) {
    QVBoxLayout *lay;
    QScrollArea *page = s->pageBase("magickb", lay);
    QStringList kbs = magicKeyboards();
    QString state;
    if (!kbs.isEmpty()) {
        int bat = upowerBattery("keyboard", false);
        state = QString("Підключено: %1%2").arg(kbs.join(", "), bat >= 0 ? QString(" · заряд %1%").arg(bat) : QString());
    } else {
        state = "Не підключена — увімкніть клавіатуру й підключіть у Bluetooth або кабелем";
    }
    s->hero(lay, "magickb",
            "Apple Magic Keyboard: верхній ряд, клавіші Command / Option / Control і Fn. "
            "Наведіть на пункт — схема покаже, що зміниться.",
            new LinkButton("Bluetooth", [s] { s->launchApp("blueman-manager"); }));

    auto *pv = new MagicKeyboardPreview(s->tp);
    lay->addWidget(new GroupCard(pv));
    auto row = [pv](const QString &t, const QString &d, QWidget *c, const QString &m) {
        return new SettingRow(t, d, c, nullptr, pv, m);
    };
    lay->addWidget(s->createCard({row("Стан", state, nullptr, {})}));

    s->section(lay, "Клавіші");
    lay->addWidget(s->createCard({
        row("Верхній ряд", "Що натискається без Fn: медіа (яскравість, звук, музика) чи F1–F12",
            s->segInt("mk_fnmode", {{1, "Медіа"}, {2, "F1–F12"}}, 1), "fn"),
        row("Command і Option", "«Як на PC» — клавіша біля пробілу стає Alt, як на звичайній клавіатурі",
            s->segInt("mk_swap_opt_cmd", {{0, "Як на Mac"}, {1, "Як на PC"}}, 0), "optcmd"),
        row("Command як Ctrl", "⌘C, ⌘V, ⌘Z працюють як у macOS (Command = Ctrl, Control = Super)",
            s->segInt("mk_swap_ctrl_cmd", {{0, "Ні"}, {1, "Так"}}, 0), "ctrlcmd"),
        row("Поміняти Fn і Control", "Ctrl у лівому нижньому куті, як на ноутбуках з Windows",
            s->segInt("mk_swap_fn_leftctrl", {{0, "Ні"}, {1, "Так"}}, 0), "fn"),
        row("ISO-розкладка", "Клавіші ` і § / < > на європейських Magic Keyboard",
            s->segInt("mk_iso_layout", {{-1, "Авто"}, {0, "Ні"}, {1, "Так"}}, -1), "iso"),
    }));

    s->section(lay, "Драйвер");
    auto st = mkDriverStatus(s->tp);
    auto *statusRow = new SettingRow("Застосувати до драйвера", QString(st.first ? "✓ " : "• ") + st.second);
    auto refresh = [s, statusRow] {
        auto r = mkDriverStatus(s->tp);
        statusRow->setDescription(QString(r.first ? "✓ " : "• ") + r.second);
    };
    auto apply = [s, refresh] {
        auto want = mkWanted(s->tp);
        QStringList opts, live;
        for (const auto &kv : want) {
            opts << kv.first + "=" + kv.second;
            live << QString("echo %1 > /sys/module/hid_apple/parameters/%2").arg(kv.second, kv.first);
        }
        QString root = QString("echo 'options hid_apple %1' > /etc/modprobe.d/mgos-magickeyboard.conf && "
                               "if [ -d /sys/module/hid_apple ]; then %2; fi; true")
                           .arg(opts.join(' '), live.join("; "));
        QString rootJson = QString::fromUtf8(QJsonDocument(QJsonArray{root}).toJson(QJsonDocument::Compact));
        rootJson = rootJson.mid(1, rootJson.size() - 2);
        QString cmd = QString("echo 'Apple Magic Keyboard: застосовую параметри драйвера (потрібен пароль)'; "
                              "sudo sh -c %1 && echo '✓ Готово' || echo '✗ Не вдалося'; sleep 1.2").arg(rootJson);
        QProcess::startDetached("kitty", {"--class", "mgos-recovery", "-e", "bash", "-c", cmd});
        QTimer::singleShot(4000, s, refresh);
        QTimer::singleShot(15000, s, refresh);
    };
    auto *btn = new LinkButton("Застосувати", apply);
    statusRow->layout()->addWidget(btn);
    statusRow->control = btn;

    QObject::connect(s, &MeguminSettings::settingChanged, statusRow, [refresh, pv](const QString &k, const QJsonValue &) {
        if (!k.startsWith("mk_")) return;
        refresh();
        pv->update();
    });

    lay->addWidget(s->createCard({
        new SettingRow("Що це",
                       "Усе тут — параметри драйвера hid_apple: діють лише на клавіатури Apple, "
                       "вбудована клавіатура ноутбука не зміниться. Потрібен пароль один раз"),
        statusRow,
    }));
    return page;
}

MG_REGISTER_PAGE("keyboard", buildKeyboard);
MG_REGISTER_PAGE("trackpad", buildTrackpad);
MG_REGISTER_PAGE("mouse", buildMouse);
MG_REGISTER_PAGE("magicmouse", buildMagicMouse);
MG_REGISTER_PAGE("magickb", buildMagicKb);
