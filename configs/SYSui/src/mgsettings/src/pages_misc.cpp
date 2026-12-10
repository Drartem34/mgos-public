// Порт mgset/pages_misc.py: сторінки «Ігри» (MFG Unlocker), «Розробник», «Довідка», «Про систему».
#include "core.h"
#include <QFileDialog>
#include <QStorageInfo>
#include <QSysInfo>
#include <QThread>
#include <algorithm>
#include <cmath>

static QString expandHome(const QString &p) {
    return p.startsWith("~/") ? homePath() + p.mid(1) : p;
}

static void mfgSet(const QString &key, const QJsonValue &val) {
    QJsonObject c = mfg_load();
    c[key] = val;
    mfg_save(c);
}

static void mfgGame(const QString &appid, const QString &name, const QString &key, const QJsonValue &val) {
    QJsonObject c = mfg_load();
    QJsonObject games = c["games"].toObject();
    QJsonObject g = games.contains(appid) ? games[appid].toObject()
                                          : QJsonObject{{"name", name}, {"enabled", false}, {"dll", "version.dll"}, {"exe_dir", ""}};
    g["name"] = name;
    g[key] = val;
    games[appid] = g;
    c["games"] = games;
    mfg_save(c);
}

// ---------------- Ігри: MFG Unlocker ----------------
static QWidget *buildGames(MeguminSettings *s) {
    QVBoxLayout *lay;
    QScrollArea *page = s->pageBase("games", lay);
    s->hero(lay, "games", "MFG Unlocker — DLSS / XeSS Multi Frame Generation у Windows-іграх через Proton.");

    QJsonObject cfg = mfg_load();
    QString mod = expandHome(cfg["mod_dll"].toString());
    QString launch = MFG_RUN + " %command%";

    auto modDesc = [](const QString &p) {
        return QFile::exists(p) ? ("✓ " + p) : ("• Немає: " + p + ". Завантажте MFGUnlocker.dll з GitHub Releases");
    };

    auto *pickBtn = new LinkButton("Вибрати…", {});
    auto *modRow = new SettingRow("Файл мода", modDesc(mod), pickBtn);
    QObject::connect(pickBtn, &QAbstractButton::clicked, s, [s, modRow, modDesc] {
        QString path = QFileDialog::getOpenFileName(s, "MFGUnlocker.dll", hp("Downloads"), "DLL (*.dll)");
        if (path.isEmpty()) return;
        QDir().mkpath(QFileInfo(MFG_DEFAULT_DLL).absolutePath());
        QString chosen = path;
        if (QFileInfo(path).canonicalFilePath() == QFileInfo(MFG_DEFAULT_DLL).canonicalFilePath()) {
            chosen = MFG_DEFAULT_DLL;
        } else {
            if (QFile::exists(MFG_DEFAULT_DLL)) QFile::remove(MFG_DEFAULT_DLL);
            if (QFile::copy(path, MFG_DEFAULT_DLL)) chosen = MFG_DEFAULT_DLL;
        }
        mfgSet("mod_dll", chosen);
        QString d = modDesc(chosen);
        modRow->description = d;
        for (QLabel *l : modRow->findChildren<QLabel *>()) {
            if (l->property("role").toString() == "desc") { l->setText(d); break; }
        }
    });

    auto *ask = new MeguminSwitch("mfg_ask", cfg.value("ask").toBool(true),
                                  [](const QString &, const QJsonValue &v) { mfgSet("ask", v.toBool()); });

    lay->addWidget(s->createCard({
        modRow,
        new SettingRow("Питати перед запуском", "Вікно «З модом / Без мода» (через 15 с — з модом)", ask),
        new SettingRow("Параметри запуску Steam",
                       "Steam → Властивості гри → Параметри запуску:  " + launch,
                       new LinkButton("Скопіювати", [launch] {
                           QApplication::clipboard()->setText(launch);
                           spawn("wl-copy", {launch});
                           spawn("notify-send", {"-a", "Налаштування", "Скопіювано", launch});
                       })),
        new SettingRow("Відновити файли ігор",
                       "Прибрати мод і повернути оригінальні DLL (після краша гри)",
                       new LinkButton("Відновити", [] { spawn(MFG_RUN, {"--restore-all"}); })),
        new SettingRow("Сумісність",
                       "Потрібна гра з DLSS Frame Generation (RTX 20–50) або XeMFG; не для ігор з анти-читом. "
                       "Назву DLL для кожної гри — у docs/compatibility.md",
                       new LinkButton("Відкрити", [s] {
                           s->launchApp("xdg-open https://github.com/dashdogy/MFG-Unlocker/blob/main/docs/compatibility.md");
                       })),
    }));

    s->section(lay, "Ігри Steam");
    NamePairs games = steam_games();
    QJsonObject gamesObj = cfg["games"].toObject();
    SegOptions dllOpts;
    for (const QString &d : MFG_DLL_NAMES) dllOpts.append({d, d});

    QList<SettingRow *> rows;
    for (const auto &gm : games) {
        const QString &aid = gm.first, &name = gm.second;
        QJsonObject g = gamesObj.value(aid).toObject();
        auto *ctl = new QWidget;
        auto *h = new QHBoxLayout(ctl);
        h->setContentsMargins(0, 0, 0, 0);
        h->setSpacing(10);
        auto *pop = new MacPopup("mfg_dll:" + aid, dllOpts, g.value("dll").toString("version.dll"),
                                 [aid, name](const QString &, const QJsonValue &v) { mfgGame(aid, name, "dll", v); }, 130);
        auto *sw = new MeguminSwitch("mfg_on:" + aid, g.value("enabled").toBool(false),
                                     [aid, name](const QString &, const QJsonValue &v) { mfgGame(aid, name, "enabled", v.toBool()); });
        h->addWidget(pop);
        h->addWidget(sw);
        QString exeDir = g.value("exe_dir").toString();
        QString desc = "AppID " + aid + (exeDir.isEmpty() ? QString() : " · тека: " + exeDir);
        rows.append(new SettingRow(name, desc, ctl));
    }
    if (rows.isEmpty())
        rows.append(new SettingRow("Ігор Steam не знайдено", "Встановіть гру в Steam і відкрийте цю сторінку знову"));
    lay->addWidget(s->createCard(rows));
    return page;
}
MG_REGISTER_PAGE("games", buildGames);

// ---------------- Розробник ----------------
static QWidget *buildDeveloper(MeguminSettings *s) {
    QVBoxLayout *lay;
    QScrollArea *page = s->pageBase("developer", lay);
    s->hero(lay, "developer", "Інструменти для перевірки: привітання першого входу, OSD, звуки. Нічого не змінюють у системі, "
                               "крім налаштувань, які ви самі виберете в привітанні.");
    const QString W = hp(".config/SYSui/bin/welcome");
    const QString S = hp(".config/SYSui");
    auto run = [](const QString &prog, const QStringList &args = {}) {
        return [prog, args] { spawn(prog, args); };
    };
    auto sh = [](const QString &cmd) {
        return [cmd] { spawnShell(cmd); };
    };

    s->section(lay, "Привітання mgOS");
    lay->addWidget(s->createCard({
        new SettingRow("Повністю, з інтро", "Темніння → сяйво → «Привіт» мовами → налаштування. Esc — вийти",
                       new LinkButton("Запустити", run(W, {"--preview"}))),
        new SettingRow("Вигляд", "Тема і акцентний колір",
                       new LinkButton("Відкрити", run(W, {"--preview", "--page", "0"}))),
        new SettingRow("Wi-Fi", "Список мереж і підключення",
                       new LinkButton("Відкрити", run(W, {"--preview", "--page", "1"}))),
        new SettingRow("Шпалери", "Піксельні та зображення, прев'ю у фоні",
                       new LinkButton("Відкрити", run(W, {"--preview", "--page", "2"}))),
        new SettingRow("Робочий стіл", "Блюр, звуки, док, живлення, шрифт",
                       new LinkButton("Відкрити", run(W, {"--preview", "--page", "3"}))),
        new SettingRow("Усе готово", "Гарячі клавіші; «Почати роботу» — згасання і виїзд панелей",
                       new LinkButton("Відкрити", run(W, {"--preview", "--page", "4"}))),
        new SettingRow("Як після встановлення", "Те саме, що бачить новий користувач (позначку «показано» не ставить)",
                       new LinkButton("Запустити", run(W, {"--preview"}))),
    }));

    s->section(lay, "Інше");
    lay->addWidget(s->createCard({
        new SettingRow("OSD гучності", "", new LinkButton("Показати", sh(QString("echo show | socat - UNIX-CLIENT:%1/volume.sock").arg(S)))),
        new SettingRow("OSD яскравості", "", new LinkButton("Показати", sh(QString("echo show | socat - UNIX-CLIENT:%1/brightness.sock").arg(S)))),
        new SettingRow("Тестове сповіщення", "",
                       new LinkButton("Надіслати", run("notify-send", {"-a", "mgOS", "Тестове сповіщення", "Так виглядає плашка повідомлення"}))),
        new SettingRow("Звук входу", "", new LinkButton("Програти", run(hp(".local/bin/mgos-sound"), {"desktop-login"}))),
        new SettingRow("Меню живлення", "Super + O",
                       new LinkButton("Показати", sh(QString("echo show | socat - UNIX-CLIENT:%1/powermenu.sock").arg(S)))),
        new SettingRow("Перезапустити SYSui", "Док, топбар, OSD, Control Center",
                       new LinkButton("Перезапустити", run(S + "/scripts/restart_all.sh"))),
    }));
    return page;
}
MG_REGISTER_PAGE("developer", buildDeveloper);

// ---------------- Довідка: усі бінди ----------------
static QWidget *buildHelp(MeguminSettings *s) {
    QVBoxLayout *lay;
    QScrollArea *page = s->pageBase("help", lay);
    const QJsonArray binds = QJsonDocument::fromJson(runCapture("hyprctl", {"binds", "-j"}, 2000).toUtf8()).array();
    s->hero(lay, "help", QString("Усі сполучення клавіш mgOS — %1 біндів Hyprland, наживо з поточного конфігу. "
                                 "Пошук зліва шукає і тут.").arg(binds.size()));

    const QStringList order = {"Застосунки", "Вікна", "Робочі столи", "Знімки екрана", "Звук і медіа", "Оформлення", "Система", "Інше"};
    struct BindItem { QString text, desc; QStringList keys; };
    QMap<QString, QList<BindItem>> groups;
    QSet<QString> seen;

    for (const QJsonValue &v : binds) {
        QJsonObject b = v.toObject();
        auto [text, cat] = describe_bind(b);
        QStringList keys = bind_keys(b);
        QString sig = keys.join('+') + '\x1f' + text;
        if (seen.contains(sig)) continue;   // однакові бінди з різних файлів — показуємо раз
        seen.insert(sig);

        QStringList flags;
        if (b["locked"].toBool()) flags << "працює на заблокованому екрані";
        if (b["repeat"].toBool()) flags << "повторюється при утриманні";
        if (b["release"].toBool()) flags << "на відпускання";

        QString disp = b["dispatcher"].toString(), arg = b["arg"].toString();
        QString raw = (disp == "exec") ? arg : (disp + " " + arg).trimmed();
        QString desc = (raw.size() > 110 ? raw.left(110) + "…" : raw) + (flags.isEmpty() ? QString() : " · " + flags.join(", "));
        groups[cat].append({text, desc, keys});
    }

    for (const QString &cat : order) {
        QList<BindItem> items = groups.value(cat);
        if (items.isEmpty()) continue;
        std::sort(items.begin(), items.end(), [](const BindItem &a, const BindItem &b) { return a.text < b.text; });
        s->section(lay, QString("%1 · %2").arg(cat).arg(items.size()));
        QList<SettingRow *> rows;
        for (const auto &it : items) rows.append(new SettingRow(it.text, it.desc, new KeyChips(it.keys)));
        lay->addWidget(s->createCard(rows));
    }

    s->section(lay, "Поза Hyprland");
    const QList<BindItem> extra = {
        {"Перемикання розкладки", "XKB: grp:alt_shift_toggle", {"Alt", "Shift"}},
        {"Підсвітка клавіатури", "Прошивка ноутбука (3 рівні + вимк.)", {"Fn", "F9"}},
        {"Яскравість екрана", "Fn-клавіші → XF86MonBrightness", {"Fn", "F2 / F3"}},
        {"Робочі столи", "Жест тачпада", {"3 пальці", "← →"}},
        {"Пошук і запуск (Runner)", "Жест тачпада", {"3 пальці", "↑"}},
        {"Сховати Runner", "Жест тачпада", {"3 пальці", "↓"}},
        {"Меню MFG Unlocker у грі", "Лише в іграх з MFG Unlocker", {"Backspace"}},
    };
    QList<SettingRow *> extraRows;
    for (const auto &it : extra) extraRows.append(new SettingRow(it.text, it.desc, new KeyChips(it.keys)));
    lay->addWidget(s->createCard(extraRows));
    return page;
}
MG_REGISTER_PAGE("help", buildHelp);

// ---------------- Про систему ----------------
static QStringList splitQuoted(const QString &line) {
    QStringList out;
    QString cur;
    bool inQ = false;
    for (QChar ch : line) {
        if (ch == '"') { inQ = !inQ; continue; }
        if (ch.isSpace() && !inQ) { if (!cur.isEmpty()) { out << cur; cur.clear(); } }
        else cur += ch;
    }
    if (!cur.isEmpty()) out << cur;
    return out;
}

static QWidget *buildAbout(MeguminSettings *s) {
    QVBoxLayout *lay;
    QScrollArea *page = s->pageBase("about", lay);
    auto rd = [](const QString &f) { return readText(f).trimmed(); };

    QString vendor = rd("/sys/class/dmi/id/sys_vendor").replace("SAMSUNG ELECTRONICS CO., LTD.", "Samsung");
    QString model = (rd("/sys/class/dmi/id/product_family") + " " + rd("/sys/class/dmi/id/product_name")).trimmed();
    QString title = (vendor + " " + model).trimmed();
    if (title.isEmpty()) title = "Комп'ютер";

    QString cpu;
    for (const QString &l : rd("/proc/cpuinfo").split('\n')) {
        if (l.startsWith("model name")) { cpu = l.section(':', 1).trimmed(); break; }
    }
    for (const char *rm : {"(R)", "(TM)", " CPU", "11th Gen ", "12th Gen ", "13th Gen "}) cpu.replace(rm, "");
    int cores = qMax(0, QThread::idealThreadCount());

    qulonglong memKb = 0;
    for (const QString &l : rd("/proc/meminfo").split('\n')) {
        if (l.startsWith("MemTotal")) { memKb = l.split(' ', Qt::SkipEmptyParts).value(1).toULongLong(); break; }
    }

    QString gpu;
    for (const QString &l : runCapture("lspci", {"-mm"}, 2000).split('\n')) {
        if (l.contains("VGA") || l.contains("3D controller") || l.contains("Display controller")) {
            QStringList parts = splitQuoted(l);
            if (parts.size() > 3) {
                QString name = parts[3];
                if (name.contains('[')) name = name.section('[', -1).remove(']');
                gpu = gpu.isEmpty() ? name : (gpu + " · " + name);
            }
        }
    }

    QString disk;
    QStorageInfo rootStorage = QStorageInfo::root();
    if (rootStorage.isValid() && rootStorage.bytesTotal() > 0) {
        disk = QString("%1 ГБ вільно з %2 ГБ")
                   .arg(qRound(rootStorage.bytesAvailable() / 1e9))
                   .arg(qRound(rootStorage.bytesTotal() / 1e9));
    }

    QStringList dispList;
    for (const QJsonValue &v : hypr_monitors()) {
        QJsonObject m = v.toObject();
        dispList << QString("%1×%2 @ %3 Гц, масштаб %4")
                        .arg(m["width"].toInt())
                        .arg(m["height"].toInt())
                        .arg(qRound(m["refreshRate"].toDouble(60)))
                        .arg(fmt_scale(m["scale"].toDouble(1.0)));
    }
    QString disp = dispList.join(" · ");

    QString inst = hp(".local/share/mgos/installer");
    QString mg = QFileInfo::exists(inst) ? runCapture("git", {"-C", inst, "log", "-1", "--format=%cd · %h", "--date=format:%d.%m.%Y"}, 2000).trimmed() : QString();
    QString hv = QJsonDocument::fromJson(runCapture("hyprctl", {"version", "-j"}, 2000).toUtf8()).object().value("tag").toString();
    if (hv.startsWith('v')) hv.remove(0, 1);

    QString upt;
    double upSec = rd("/proc/uptime").split(' ', Qt::SkipEmptyParts).value(0).toDouble();
    if (upSec > 0) upt = QString("%1 год %2 хв").arg(int(upSec) / 3600).arg((int(upSec) % 3600) / 60);

    QString bat;
    for (const QString &bname : QDir("/sys/class/power_supply").entryList({"BAT*"}, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        QString b = "/sys/class/power_supply/" + bname;
        double full = (rd(b + "/energy_full").isEmpty() ? rd(b + "/charge_full") : rd(b + "/energy_full")).toDouble();
        double design = (rd(b + "/energy_full_design").isEmpty() ? rd(b + "/charge_full_design") : rd(b + "/energy_full_design")).toDouble();
        if (design > 0) {
            QString cyc = rd(b + "/cycle_count");
            bat = QString("%1% · здоров'я %2% · циклів %3")
                      .arg(rd(b + "/capacity"))
                      .arg(qRound(full * 100.0 / design))
                      .arg(cyc.isEmpty() ? QString("—") : cyc);
        }
    }

    s->hero(lay, "about", title);
    auto val = [](const QString &t) {
        auto *l = new QLabel(t);
        l->setProperty("role", "value");
        l->setWordWrap(true);
        l->setMaximumWidth(330);
        l->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        l->setTextInteractionFlags(Qt::TextSelectableByMouse);
        return l;
    };

    const QList<QPair<QString, QString>> info = {
        {"Процесор", cpu.isEmpty() ? QString() : QString("%1 · %2 потоків").arg(cpu).arg(cores)},
        {"Графіка", gpu},
        {"Пам'ять", memKb ? QString("%1 ГБ").arg(qRound(memKb / 1048576.0)) : QString()},
        {"Накопичувач", disk},
        {"Екран", disp},
        {"Батарея", bat},
    };
    QList<SettingRow *> hwRows;
    for (const auto &kv : info) {
        if (!kv.second.isEmpty()) hwRows.append(new SettingRow(kv.first, "", val(kv.second)));
    }
    if (!hwRows.isEmpty()) lay->addWidget(s->createCard(hwRows));

    s->section(lay, "Програмне забезпечення");
    const QList<QPair<QString, QString>> swInfo = {
        {"mgOS", mg.isEmpty() ? QString("—") : mg},
        {"Ядро Linux", QSysInfo::kernelVersion()},
        {"Hyprland", hv},
        {"Ім'я комп'ютера", QSysInfo::machineHostName()},
        {"Час роботи", upt},
    };
    QList<SettingRow *> swRows;
    for (const auto &kv : swInfo) {
        if (!kv.second.isEmpty()) swRows.append(new SettingRow(kv.first, "", val(kv.second)));
    }
    lay->addWidget(s->createCard(swRows));

    QStringList reportLines = {title};
    for (const auto &kv : info) if (!kv.second.isEmpty()) reportLines << (kv.first + ": " + kv.second);
    for (const auto &kv : swInfo) if (!kv.second.isEmpty()) reportLines << (kv.first + ": " + kv.second);
    QString reportText = reportLines.join('\n');

    lay->addWidget(s->createCard({
        new SettingRow("Детальніше", "Навантаження, температури, оновлення",
                       new LinkButton("Відкрити", [s] {
                           s->launchApp(QString("echo show | socat - UNIX-CLIENT:%1").arg(hp(".config/SYSui/about.sock")));
                       })),
        new SettingRow("Привітання mgOS", "Показати знову екран першого входу (Esc — закрити)",
                       new LinkButton("Показати", [] { spawn(hp(".config/SYSui/bin/welcome"), {"--preview"}); })),
        new SettingRow("Скопіювати звіт", "Усе з цієї сторінки — для підтримки чи форуму",
                       new LinkButton("Скопіювати", [reportText] {
                           QApplication::clipboard()->setText(reportText);
                           notify("Скопіювано", "Звіт про систему в буфері обміну");
                       })),
    }));
    return page;
}
MG_REGISTER_PAGE("about", buildAbout);
