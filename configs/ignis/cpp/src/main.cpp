// Налаштування mgOS — C++/Qt6 порт settings.py. CLI як у Python-версії:
//   mgsettings --apply ключ…      застосувати збережені значення без вікна (headless_apply)
//   mgsettings --page <id|індекс> відкрити одразу на сторінці
//   mgsettings --shots <тека>     (службове) відрендерити всі сторінки в PNG через grab(), для QT_QPA_PLATFORM=offscreen
#include "core.h"
#include <QFileSystemWatcher>

static void headless_apply(const QStringList &keys) {
    QJsonObject data = readJsonFile(hp(".config/megumin-os/settings.json"));
    for (const QString &key : keys) {
        QJsonValue v = data.value(key);
        if (key == "hyprland_blur") {
            runQuiet("hyprctl", {"keyword", "decoration:blur:enabled", v.toBool() ? "true" : "false"});
            write_blur_conf(data);
        } else if (key == "sounds_enabled" || key == "sound_theme" || key == "sounds_input") {
            bool on = data.value("sounds_enabled").toBool(true);
            QString th = data.value("sound_theme").toString("mgos");
            if (th.isEmpty()) th = "mgos";
            runQuiet("gsettings", {"set", "org.gnome.desktop.sound", "event-sounds", on ? "true" : "false"});
            runQuiet("gsettings", {"set", "org.gnome.desktop.sound", "theme-name", th});
            runQuiet("gsettings", {"set", "org.gnome.desktop.sound", "input-feedback-sounds",
                                   on && data.value("sounds_input").toBool(false) ? "true" : "false"});
            set_gtk_ini("gtk-enable-event-sounds", on ? "1" : "0");
            set_gtk_ini("gtk-sound-theme-name", th);
        } else if (key == "power_profile" && !v.toString().isEmpty()) {
            runQuiet("powerprofilesctl", {"set", v.toString()});
        } else if (key.startsWith("tp_") || key.startsWith("kb_") || key.startsWith("ms_") || key.startsWith("mm_")) {   // тачпад/жести → touchpad-user.conf + hyprctl
            TouchpadBackend(&data).apply();
        } else if (key == "ui_font" || key == "ui_font_size") {
            QString fam = data.value("ui_font").toString(); if (fam.isEmpty()) fam = "Inter";
            int size = data.value("ui_font_size").toInt(); if (!size) size = 11;
            QString fs = QString("%1 %2").arg(fam).arg(size);
            runQuiet("gsettings", {"set", "org.gnome.desktop.interface", "font-name", fs});
            set_gtk_ini("gtk-font-name", fs);
        }
    }
}

static QString pickUiFont() {
    const QStringList fams = QFontDatabase::families();
    for (const char *f : {"SF Pro Text", "SF Pro Display", "Inter", "Noto Sans"})
        if (fams.contains(f)) return f;
    return QApplication::font().family();
}

int main(int argc, char **argv) {
    initBackend();
    initNav();
    QStringList args;
    for (int i = 1; i < argc; i++) args << QString::fromLocal8Bit(argv[i]);
    if (args.size() > 1 && args[0] == "--apply") {
        QCoreApplication app(argc, argv);
        headless_apply(args.mid(1));
        return 0;
    }
    QApplication app(argc, argv);
    QApplication::setDesktopFileName("megumin-settings.desktop");
    QApplication::setApplicationName("megumin-settings");
    FONT_UI = pickUiFont();

    MeguminSettings ex;
    int pi = args.indexOf("--page");
    if (pi >= 0 && pi + 1 < args.size()) ex.openPage(args[pi + 1]);

    int si = args.indexOf("--shots");
    if (si >= 0 && si + 1 < args.size()) {
        QString dir = args[si + 1];
        QDir().mkpath(dir);
        ex.show();
        for (int i = 0; i < PAGES.size(); i++) {
            ex.go(i);
            QEventLoop loop; QTimer::singleShot(260, &loop, &QEventLoop::quit); loop.exec();   // дочекатись fade-анімації
            ex.grab().save(QString("%1/%2_%3.png").arg(dir).arg(i, 2, 10, QChar('0')).arg(PAGES[i].id));
        }
        return 0;
    }
    ex.show();

    // Живе оновлення: перезібрали бінарник → перезапуск у тій самій сторінці (як watcher у Python-версії)
    const QString exe = QCoreApplication::applicationFilePath();
    auto *w = new QFileSystemWatcher({exe}, &app);
    auto *t = new QTimer(&app); t->setSingleShot(true);
    QObject::connect(t, &QTimer::timeout, &app, [&ex, exe, args] {
        if (!QFileInfo(exe).isExecutable() || QFileInfo(exe).size() == 0) return;   // збірка ще не завершена
        QStringList a = args;
        int i = a.indexOf("--page");
        if (i >= 0) a.remove(i, qMin(2, int(a.size()) - i));
        a << "--page" << PAGES[ex.currentPage()].id;
        QProcess::startDetached(exe, a);
        QCoreApplication::quit();
    });
    QObject::connect(w, &QFileSystemWatcher::fileChanged, &app, [w, exe, t](const QString &) {
        if (!w->files().contains(exe) && QFile::exists(exe)) w->addPath(exe);   // лінкер замінює файл — підписуємось знову
        t->start(700);
    });
    return app.exec();
}
