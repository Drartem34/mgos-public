#include "input_dev.h"
#include <thread>
#include <cmath>
#include <QRegularExpression>

const QString TP_FILE = QDir::homePath() + "/.config/hypr/touchpad-user.conf";

static bool tp_gesture_defined() {
    // true, якщо mgos-auto.conf підключає touchpad.conf із жестом «3, down» (є що знімати через unset)
    QString h = hp(".config/hypr/");
    if (!readText(h + "mgos-auto.conf").contains("touchpad.conf")) return false;
    return readText(h + "touchpad.conf").contains("gesture = 3, down");
}

double tp_sensitivity(double v) { return std::round((v / 50.0 - 1.0) * 100) / 100; }

// Python repr для float: -0.24 / 0.0 / 1.0
static QString pyFloat(double x) {
    QString s = QString::number(x, 'f', 2);
    while (s.endsWith('0') && !s.endsWith(".0")) s.chop(1);
    return s;
}
static QString f2(double x) { return QString::number(x, 'f', 2); }

static QStringList hyprMiceNames(bool magic) {
    QStringList r;
    QJsonObject o = QJsonDocument::fromJson(runCapture("hyprctl", {"devices", "-j"}, 1000).toUtf8()).object();
    for (const QJsonValue &v : o["mice"].toArray()) {
        QString n = v.toObject()["name"].toString(), l = n.toLower();
        if (magic ? (l.contains("magic") && !l.contains("trackpad")) : (l.contains("touchpad") || l.contains("trackpad"))) r << n;
    }
    return r;
}
QStringList TouchpadBackend::magic_mice() { return hyprMiceNames(true); }   // Apple Magic Mouse — за Bluetooth-ім'ям
QStringList TouchpadBackend::touchpads() { return hyprMiceNames(false); }

void TouchpadBackend::tap3ForceApply() {
    // Демон mgos-tap3-force живе лише коли Runner по тапу ввімкнено й сила > 0 (у kiosk не запускається)
    int f = gs("tp_tap3") == "runner" ? gi("tp_tap3_force") : 0;
    writeFileAtomic(hp(".config/mgos/tap3.json"), QJsonDocument(QJsonObject{{"force", f}}).toJson(QJsonDocument::Compact));
    spawn("systemctl", {"--user", f ? "restart" : "stop", "mgos-tap3-force.service"});
}

QString TouchpadBackend::render(const QStringList &pads, const QStringList &magic) const {
    QStringList s = {
        "# ━━ mgOS: тачпад, клавіатура, курсор з «Налаштувань» (settings.py). Файл перезаписується. ━━",
        "input {",
        QString("    repeat_delay = %1").arg(gi("kb_delay")),
        QString("    repeat_rate = %1").arg(gi("kb_rate")),
        "    sensitivity = " + pyFloat(tp_sensitivity(gd("ms_speed"))),
        "    accel_profile = " + gs("ms_accel"),
        "    natural_scroll = " + b("ms_natural"),
        "    scroll_factor = " + f2(gd("ms_scroll") / 100),
        "    left_handed = " + b("ms_left"),
        "    touchpad {",
        "        natural_scroll = " + b("tp_natural"),
        "        tap-to-click = " + b("tp_tap"),
        QString("        clickfinger_behavior = %1").arg(gs("tp_secondary") == "fingers" ? "true" : "false"),
        "        tap-and-drag = " + b("tp_tap_drag"),
        "        drag_lock = " + b("tp_drag_lock"),
        "        disable_while_typing = " + b("tp_dwt"),
        "        middle_button_emulation = " + b("tp_middle"),
        "        scroll_factor = " + f2(gd("tp_scroll") / 100),
        "    }", "}", "gestures {",
        "    workspace_swipe_invert = " + b("tp_swipe_invert"),
        QString("    workspace_swipe_distance = %1").arg(gi("tp_swipe_dist")),
        "    workspace_swipe_create_new = " + b("tp_swipe_new"),
        "    workspace_swipe_forever = " + b("tp_swipe_forever"),
        "}"};
    if (gs("tp_swipe_down") != "runner") {
        // «3 пальці вниз» з touchpad.conf (сховати Runner) знімаємо: жест читає док і сам веде анімацію.
        // unset лише якщо жест реально існує — інакше Hyprland лається «Can't remove a non-existent gesture».
        s << "# Три пальці вниз: " + QString(gs("tp_swipe_down") == "minimize" ? "вікно в док (SYSui/src/dock_genie.h)" : "вимкнено");
        if (tp_gesture_defined()) s << "gesture = 3, down, unset";
    }
    QString sock = hp(".config/SYSui/runner.sock"), up = gs("tp_swipe_up");
    static const QHash<QString, QString> upText = {{"fullscreen", "вікно на повний екран, коротко вниз — назад (SYSui/src/dock_genie.h)"},
        {"maximize", "розгорнути вікно, коротко вниз — назад (SYSui/src/dock_genie.h)"}, {"runner", "Runner"}, {"off", "вимкнено"}};
    s << "# Три пальці вгору: " + upText.value(up, up);
    if (up == "runner") s << QString("gesture = 3, up, dispatcher, exec, echo toggle | socat - UNIX-CLIENT:%1").arg(sock);
    if (gs("tp_tap3") != "runner" || gi("tp_tap3_force") > 0)
        s << "# Тап трьома пальцями: середній клік" << "unbind = , mouse:274";   // у touchpad.conf тап відкриває Runner
    QString ct = (*s_)["cursor_theme"].toString();
    int cs = (*s_)["cursor_size"].toInt();
    if (!ct.isEmpty() && cs) {
        s << "env = XCURSOR_THEME," + ct << QString("env = XCURSOR_SIZE,%1").arg(cs) << QString("env = HYPRCURSOR_SIZE,%1").arg(cs)
          << QString("exec-once = hyprctl setcursor %1 %2").arg(ct).arg(cs);
    }
    for (const QString &name : pads)
        s << "device {" << "    name = " + name << "    sensitivity = " + pyFloat(tp_sensitivity(gd("tp_speed"))) << "    accel_profile = " + tpAccel() << "}";
    for (const QString &name : magic)
        s << "device {" << "    name = " + name << "    sensitivity = " + pyFloat(tp_sensitivity(gd("mm_speed"))) << "    accel_profile = " + gs("mm_accel")
          << "    natural_scroll = " + b("mm_natural") << "    left_handed = " + b("mm_left") << "}";
    return s.join('\n') + "\n";
}

// Довгі операції (pkexec) — у фоновому потоці, UI не блокується
void TouchpadBackend::install_driver() {
    QString script = hp(".local/bin/mgos-apple-trackpad");
    if (!QFile::exists(script)) script = hp(".local/share/mgos/installer/scripts/mgos-apple-trackpad");
    if (!QFile::exists(script)) { notify("Драйвер трекпада", "Скрипт mgos-apple-trackpad не знайдено — оновіть mgOS"); return; }
    std::thread([script] {
        QProcess p; p.start("pkexec", {script});
        if (!p.waitForStarted() || !p.waitForFinished(180000)) { notify("Драйвер трекпада", "Не вдалося виконати"); return; }
        bool ok = p.exitCode() == 0;
        QString out = QString::fromUtf8(p.readAllStandardError() + p.readAllStandardOutput()).right(160);
        notify(QString("Драйвер Apple-трекпада ") + (ok ? "встановлено" : "не встановлено"), ok ? "Тепер увімкніть трекпад (перемикач збоку)" : out);
    }).detach();
}
void TouchpadBackend::install_haptic_access() {
    QString script = hp(".local/bin/mgos-haptic-access");
    if (!QFile::exists(script)) { notify("Вібрація трекпада", "Скрипт mgos-haptic-access не знайдено — оновіть mgOS"); return; }
    std::thread([script] {
        QProcess p; p.start("pkexec", {script});
        if (!p.waitForStarted() || !p.waitForFinished(120000)) { notify("Вібрація трекпада", "Не вдалося виконати"); return; }
        bool ok = p.exitCode() == 0;
        QString out = QString::fromUtf8(p.readAllStandardError() + p.readAllStandardOutput()).right(160);
        notify(QString("Доступ до вібрації ") + (ok ? "дозволено" : "не дозволено"), ok ? "Перепідключіть трекпад, якщо вібрація не з'явилась" : out);
    }).detach();
}

void TouchpadBackend::setup_gestures() {
    // touchpad.conf → mgos-auto.conf (порядок: touchpad.conf, потім touchpad-user.conf) → прибрати зайві/ранні source у hyprland.conf
    QString h = hp(".config/hypr/");
    QString tp = h + "touchpad.conf";
    if (!QFile::exists(tp))
        for (const QString &d : {hp(".local/share/mgos/installer/gui/"), hp(".local/share/mgos/recovery/gui/")}) {
            QString t = readText(d + "hypr-touchpad.conf");
            if (!t.isEmpty()) { writeFileAtomic(tp, t.replace("@HOME@", homePath()).toUtf8()); break; }
        }
    if (!QFile::exists(tp)) { notify("Жести тачпада", "Немає шаблону touchpad.conf — запусти інсталятор"); return; }
    const QString lineTp = "source = ~/.config/hypr/touchpad.conf    # жести 3 пальцями, плавний скрол";
    const QString lineUs = "source = ~/.config/hypr/touchpad-user.conf    # «Налаштування» → Трекпад / Клавіатура / Курсор";
    QString autoF = h + "mgos-auto.conf", hc = h + "hyprland.conf";
    QString hctxt = readText(hc);
    auto rstrip = [](QString t) { while (t.endsWith('\n')) t.chop(1); return t; };
    if (hctxt.contains("mgos-auto.conf")) {
        QString txt = QFile::exists(autoF) ? readText(autoF) : "# mgOS: автоналаштування\n";
        if (!txt.contains("touchpad.conf")) {
            if (txt.contains("touchpad-user.conf")) txt.replace("source = ~/.config/hypr/touchpad-user.conf", lineTp + "\nsource = ~/.config/hypr/touchpad-user.conf");
            else txt = rstrip(txt) + "\n" + lineTp + "\n";
        }
        if (!txt.contains("touchpad-user.conf")) txt = rstrip(txt) + "\n" + lineUs + "\n";
        writeFileAtomic(autoF, txt.toUtf8());
        QString nw = hctxt;   // ранній source у hyprland.conf (до touchpad.conf) дає «Can't remove a non-existent gesture»
        nw.remove(QRegularExpression("^source = .*touchpad-user\\.conf.*\\n?", QRegularExpression::MultilineOption));
        if (nw != hctxt) writeFileAtomic(hc, nw.toUtf8());
    } else if (QFile::exists(hc)) {
        QString nw = hctxt;
        nw.remove(QRegularExpression("^source = .*touchpad(-user)?\\.conf.*\\n?", QRegularExpression::MultilineOption));
        writeFileAtomic(hc, (rstrip(nw) + "\n\n" + lineTp + "\n" + lineUs + "\n").toUtf8());
    }
    if (QFile::exists(hc)) {   // libinput-gestures + нативні жести Hyprland = подвійне спрацювання
        QString t = readText(hc), t2 = t;
        t2.replace(QRegularExpression("^(exec-once[ \\t]*=[ \\t]*libinput-gestures)", QRegularExpression::MultilineOption), "# [mgOS: жести — нативні Hyprland] \\1");
        if (t2 != t) writeFileAtomic(hc, t2.toUtf8());
    }
    if (!QFile::exists(TP_FILE)) writeFileAtomic(TP_FILE, render(touchpads()).toUtf8());
    apply();
    runQuiet("hyprctl", {"reload"}, 5000);
    QString err = runCapture("hyprctl", {"configerrors"}, 5000).trimmed();
    if (!err.isEmpty()) notify("Жести тачпада: помилка конфігу", err.split('\n').value(0).left(160));
    else notify("Жести тачпада налаштовано", "3 пальці вбік — стільниці; вгору/вниз — вікно (док). Конфіг без помилок");
}

void TouchpadBackend::ensure_source() {
    // Гарантує, що файл існує і підключений (Hyprland падає з помилкою на source неіснуючого файлу)
    if (!QFile::exists(TP_FILE)) writeFileAtomic(TP_FILE, render(touchpads()).toUtf8());
    QString hypr = hp(".config/hypr/");
    for (const char *f : {"mgos-auto.conf", "hyprland.conf"})
        if (readText(hypr + f).contains("touchpad-user.conf")) return;
    QString hc = hypr + "hyprland.conf";
    // hyprland.conf уже підключає mgos-auto.conf (той source-ить touchpad-user.conf ПІСЛЯ touchpad.conf) — не дублюємо
    if (readText(hc).contains("mgos-auto.conf")) return;
    QFile fh(hc);
    if (fh.open(QIODevice::Append)) fh.write("\nsource = ~/.config/hypr/touchpad-user.conf    # тачпад із Налаштувань\n");
}

void TouchpadBackend::apply() {
    QStringList pads = touchpads(), magic = magic_mice();
    ensure_source();
    writeFileAtomic(TP_FILE, render(pads, magic).toUtf8());
    QStringList kw = {
        "keyword input:touchpad:natural_scroll " + b("tp_natural"),
        "keyword input:touchpad:tap-to-click " + b("tp_tap"),
        QString("keyword input:touchpad:clickfinger_behavior %1").arg(gs("tp_secondary") == "fingers" ? "true" : "false"),
        "keyword input:touchpad:tap-and-drag " + b("tp_tap_drag"),
        "keyword input:touchpad:drag_lock " + b("tp_drag_lock"),
        "keyword input:touchpad:disable_while_typing " + b("tp_dwt"),
        "keyword input:touchpad:middle_button_emulation " + b("tp_middle"),
        "keyword input:touchpad:scroll_factor " + f2(gd("tp_scroll") / 100),
        "keyword gestures:workspace_swipe_invert " + b("tp_swipe_invert"),
        QString("keyword gestures:workspace_swipe_distance %1").arg(gi("tp_swipe_dist")),
        "keyword gestures:workspace_swipe_create_new " + b("tp_swipe_new"),
        "keyword gestures:workspace_swipe_forever " + b("tp_swipe_forever"),
        QString("keyword input:repeat_delay %1").arg(gi("kb_delay")),
        QString("keyword input:repeat_rate %1").arg(gi("kb_rate")),
        "keyword input:sensitivity " + pyFloat(tp_sensitivity(gd("ms_speed"))),
        "keyword input:accel_profile " + gs("ms_accel"),
        "keyword input:natural_scroll " + b("ms_natural"),
        "keyword input:scroll_factor " + f2(gd("ms_scroll") / 100),
        "keyword input:left_handed " + b("ms_left")};
    QString sock = hp(".config/SYSui/runner.sock");
    if (tp_gesture_defined()) kw << "keyword gesture 3, down, unset";   // спершу знімаємо — інакше повторне застосування дублює жест
    if (gs("tp_swipe_down") == "runner") kw << QString("keyword gesture 3, down, dispatcher, exec, echo hide | socat - UNIX-CLIENT:%1").arg(sock);
    if (gs("tp_swipe_up") == "runner") kw << QString("keyword gesture 3, up, dispatcher, exec, echo toggle | socat - UNIX-CLIENT:%1").arg(sock);
    kw << "keyword unbind , mouse:274";
    tap3ForceApply();
    if (gs("tp_tap3") == "runner" && !gi("tp_tap3_force"))
        kw << QString("keyword bind , mouse:274, exec, echo toggle | socat - UNIX-CLIENT:%1").arg(sock);
    for (const QString &n : magic)
        kw << QString("keyword device[%1]:sensitivity %2").arg(n, pyFloat(tp_sensitivity(gd("mm_speed"))))
           << QString("keyword device[%1]:accel_profile %2").arg(n, gs("mm_accel"))
           << QString("keyword device[%1]:natural_scroll %2").arg(n, b("mm_natural"))
           << QString("keyword device[%1]:left_handed %2").arg(n, b("mm_left"));
    for (const QString &n : pads)
        kw << QString("keyword device[%1]:sensitivity %2").arg(n, pyFloat(tp_sensitivity(gd("tp_speed"))))
           << QString("keyword device[%1]:accel_profile %2").arg(n, tpAccel());
    spawn("hyprctl", {"--batch", kw.join(" ; ")});
}


// ---------------- TrackpadPreview ----------------
TrackpadPreview::TrackpadPreview(TouchpadBackend *backend, QWidget *parent)
    : QWidget(parent), backend_(backend) {
    setFixedHeight(196);
    clk_.start();
    timer_ = new QTimer(this);
    timer_->setInterval(16);
    connect(timer_, &QTimer::timeout, this, QOverload<>::of(&QWidget::update));
}
void TrackpadPreview::showEvent(QShowEvent *e) { timer_->start(); QWidget::showEvent(e); }
void TrackpadPreview::hideEvent(QHideEvent *e) { timer_->stop(); QWidget::hideEvent(e); }
void TrackpadPreview::setMode(const QString &m) {
    if (!m.isEmpty() && m != mode_) { mode_ = m; clk_.restart(); update(); }
}
void TrackpadPreview::paintEvent(QPaintEvent *) {
    static const QHash<QString, QString> modes = {
        {"pointer", "Курсор рухається за пальцем"}, {"tap", "Торкніться одним пальцем"},
        {"secondary", "Клік двома пальцями"}, {"drag", "Подвійний дотик і тягніть"},
        {"scroll", "Прокручуйте двома пальцями"}, {"swipe", "Змахніть трьома пальцями"},
        {"runner", "Три пальці вгору — пошук"}, {"typing", "Тачпад під час набору тексту"},
        {"minimize", "Три пальці вниз — вікно в док. Не довели до кінця — повертається"},
        {"fullscreen", "Три пальці вгору — вікно на весь екран, коротко вниз — назад"},
        {"tap3", "Торкніться трьома пальцями — Runner"},
    };
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    qreal t = clk_.elapsed() / 1000.0;
    int W = width();
    qreal pw = 250, ph = 150;
    QRectF pad((W - pw) / 2.0, 12, pw, ph);
    QLinearGradient g(pad.topLeft(), pad.bottomLeft());
    g.setColorAt(0, g_dark ? T.card.lighter(118) : QColor(236, 236, 240));
    g.setColorAt(1, g_dark ? T.card.lighter(104) : QColor(222, 222, 228));
    p.setPen(QPen(T.card_border, 1));
    p.setBrush(QBrush(g));
    p.drawRoundedRect(pad, 16, 16);
    QColor a = accent();
    auto dot = [&](qreal x, qreal y, qreal s = 1.0, int al = 230) {
        p.setBrush(tint(a, al));
        p.setPen(QPen(QColor(255, 255, 255, 160), 1.5));
        p.drawEllipse(QPointF(pad.left() + x, pad.top() + y), 11 * s, 11 * s);
    };
    qreal cx = pw / 2.0, cy = ph / 2.0;
    qreal speed = 0.5 + backend_->gd("tp_speed") / 100.0;
    int nat = backend_->gb("tp_natural") ? -1 : 1;

    if (mode_ == "pointer") {
        qreal ang = t * 1.6 * speed;
        dot(cx + 70 * std::cos(ang), cy + 38 * std::sin(2 * ang) / 1.2);
    } else if (mode_ == "tap" || mode_ == "secondary" || mode_ == "tap3") {
        qreal k = std::fmod(t, 1.3) / 1.3;
        qreal s = 1.0 - 0.25 * std::sin(qMin(1.0, k * 3.0) * M_PI);
        int al = k < 0.6 ? 230 : int(230 * (1.0 - (k - 0.6) / 0.4));
        if (mode_ == "tap") dot(cx, cy, s, al);
        else if (mode_ == "tap3") { for (int o : {-26, 0, 26}) dot(cx + o, cy - std::abs(o) * 0.3, s, al); }
        else { dot(cx - 16, cy, s, al); dot(cx + 16, cy, s, al); }
    } else if (mode_ == "drag") {
        qreal k = std::fmod(t, 2.2) / 2.2;
        qreal x = cx - 60 + 120 * qBound(0.0, (k - 0.25) / 0.6, 1.0);
        qreal s = (k < 0.12 || (k > 0.16 && k < 0.25)) ? 0.8 : 1.0;
        dot(x, cy, s);
    } else if (mode_ == "scroll") {
        qreal k = std::fmod(t, 1.4) / 1.4;
        qreal y = cy + nat * (-40 + 80 * k);
        int al = int(230 * std::sin(k * M_PI));
        dot(cx - 15, y, 1.0, al); dot(cx + 15, y, 1.0, al);
    } else if (mode_ == "swipe") {
        qreal k = std::fmod(t, 1.5) / 1.5;
        int d = backend_->gb("tp_swipe_invert") ? -1 : 1;
        qreal x = cx + d * (-60 + 120 * k);
        int al = int(230 * std::sin(k * M_PI));
        for (int o : {-26, 0, 26}) dot(x + o, cy - std::abs(o) * 0.3, 1.0, al);
    } else if (mode_ == "fullscreen") {
        qreal cyc = std::fmod(t, 3.2) / 1.6;
        bool up = cyc < 1.0;
        qreal k = std::fmod(cyc, 1.0);
        qreal q = qMin(1.0, k / 0.6), e = q * q * (3.0 - 2.0 * q);
        qreal g_ = up ? e : 1.0 - e;
        qreal ww = 110 + (pw - 16 - 110) * g_, wh = 62 + (ph - 16 - 62) * g_;
        p.setPen(QPen(tint(T.text, 70), 1.2)); p.setBrush(tint(T.text, 26));
        p.drawRoundedRect(QRectF(pad.left() + cx - ww / 2, pad.top() + cy - wh / 2, ww, wh), 8, 8);
        qreal y = cy + (up ? (30 - 60 * k) : (-14 + 28 * k));
        int al = int(230 * std::sin(qMin(1.0, k / 0.6) * M_PI));
        for (int o : {-26, 0, 26}) dot(cx + o, y - std::abs(o) * 0.3, 1.0, al);
    } else if (mode_ == "runner") {
        qreal k = std::fmod(t, 1.5) / 1.5;
        qreal y = cy + 40 - 80 * k;
        int al = int(230 * std::sin(k * M_PI));
        for (int o : {-26, 0, 26}) dot(cx + o, y - std::abs(o) * 0.3, 1.0, al);
    } else if (mode_ == "minimize") {
        qreal cyc = std::fmod(t, 4.4) / 2.2;
        bool full = cyc < 1.0;
        qreal k = std::fmod(cyc, 1.0);
        qreal reach = full ? 1.0 : 0.5;
        qreal q = (k < 0.55) ? reach * (k / 0.55) : (full ? 1.0 : reach * qMax(0.0, 1.0 - (k - 0.55) / 0.2));
        qreal e = q * q * (3.0 - 2.0 * q);
        QRectF dock(pad.left() + cx - 46, pad.bottom() - 18, 92, 12);
        p.setPen(Qt::NoPen); p.setBrush(tint(T.text, 40)); p.drawRoundedRect(dock, 6, 6);
        QPointF ic = dock.center();
        qreal ww = 120 * (1.0 - e) + 10 * e, wh = 70 * (1.0 - e) + 8 * e;
        QPointF c0(pad.left() + cx, pad.top() + 52);
        QPointF c(c0.x() + (ic.x() - c0.x()) * e, c0.y() + (ic.y() - c0.y()) * e);
        qreal topW = ww, botW = ww * (1.0 - 0.45 * std::sin(M_PI * qMin(1.0, q)));
        QPolygonF poly({QPointF(c.x() - topW / 2, c.y() - wh / 2), QPointF(c.x() + topW / 2, c.y() - wh / 2),
                        QPointF(c.x() + botW / 2, c.y() + wh / 2), QPointF(c.x() - botW / 2, c.y() + wh / 2)});
        if (!(full && k > 0.6)) {
            p.setBrush(tint(a, 70)); p.setPen(QPen(tint(a, 200), 1.2)); p.drawPolygon(poly);
        }
        if (k < 0.6) {
            int al = int(230 * std::sin(qMin(1.0, k / 0.6) * M_PI));
            qreal y = 30 + 70 * q;
            for (int o : {-26, 0, 26}) dot(cx + o, y - std::abs(o) * 0.3, 1.0, al);
        }
        p.setFont(uiFont(10)); p.setPen(T.text2);
        p.drawText(QRectF(pad.left(), pad.top() + 4, pw, 14), Qt::AlignCenter,
                   full ? "доведено → у доці" : "кинули на півдорозі → назад");
    } else if (mode_ == "typing") {
        QFont f(ICON_FONT); f.setPixelSize(44); p.setFont(f);
        p.setPen(tint(T.text, 90 + int(60 * (0.5 + 0.5 * std::sin(t * 3)))));
        p.drawText(pad, Qt::AlignCenter, G::keyboard);
    }
    p.setFont(uiFont(11)); p.setPen(T.text2);
    p.drawText(QRectF(8, pad.bottom() + 6, W - 16, 26), Qt::AlignCenter | Qt::TextWordWrap, modes.value(mode_));
}

// ---------------- MagicKeyboardPreview ----------------
MagicKeyboardPreview::MagicKeyboardPreview(TouchpadBackend *backend, QWidget *parent)
    : QWidget(parent), backend_(backend) {
    setFixedHeight(200);
}
void MagicKeyboardPreview::setMode(const QString &m) { mode_ = m; update(); }

QList<QPair<QString, QString>> MagicKeyboardPreview::roles() const {
    QMap<QString, QString> r = {{"fn", "Fn"}, {"control", "Ctrl"}, {"option", "Alt"}, {"command", "Super"}};
    if (backend_->gi("mk_swap_fn_leftctrl")) std::swap(r["fn"], r["control"]);
    if (backend_->gi("mk_swap_ctrl_cmd")) std::swap(r["control"], r["command"]);
    if (backend_->gi("mk_swap_opt_cmd")) std::swap(r["option"], r["command"]);
    return {{"fn", r["fn"]}, {"control", r["control"]}, {"option", r["option"]}, {"command", r["command"]}};
}

void MagicKeyboardPreview::paintEvent(QPaintEvent *) {
    static const QStringList media = {
        GL(U"\U000F00DE"), GL(U"\U000F00DF"), GL(U"\U000F0570"), GL(U"\U000F0349"),
        GL(U"\U000F030C"), GL(U"\U000F030C"), GL(U"\U000F04AE"), GL(U"\U000F040A"),
        GL(U"\U000F04AD"), GL(U"\U000F075F"), GL(U"\U000F057F"), GL(U"\U000F057E")
    };
    static const QHash<QString, QString> defRoles = {{"fn", "Fn"}, {"control", "Ctrl"}, {"option", "Alt"}, {"command", "Super"}};
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    int W = width(); QColor a = accent();
    qreal bw = qMin(560, W - 40), x0 = (W - bw) / 2.0;
    QRectF body(x0, 14, bw, 150);
    p.setPen(QPen(T.card_border, 1));
    p.setBrush(g_dark ? T.card.lighter(112) : QColor(238, 238, 242));
    p.drawRoundedRect(body, 14, 14);
    auto key = [&](const QRectF &r, bool hi = false) {
        p.setPen(QPen(hi ? tint(a, 220) : T.card_border, hi ? 1.4 : 1.0));
        p.setBrush(hi ? tint(a, 45) : tint(T.text, 14));
        p.drawRoundedRect(r, 5, 5);
    };
    bool fkeys = backend_->gi("mk_fnmode") == 2;
    qreal kw = (bw - 24 - 13 * 4) / 13.0;
    for (int i = 0; i < 13; i++) {
        QRectF r(x0 + 12 + i * (kw + 4), 26, kw, 24);
        key(r, mode_ == "fn" && i > 0);
        p.setPen(T.text);
        if (i == 0) {
            p.setFont(uiFont(9)); p.drawText(r, Qt::AlignCenter, "esc");
        } else if (fkeys) {
            p.setFont(uiFont(10, QFont::Bold)); p.drawText(r, Qt::AlignCenter, QString("F%1").arg(i));
        } else {
            QFont ic(ICON_FONT); ic.setPixelSize(13); p.setFont(ic);
            p.drawText(r, Qt::AlignCenter, media[i - 1]);
        }
    }
    for (int row = 0; row < 3; row++) {
        int n = 13 - row;
        qreal kw2 = (bw - 24 - (n - 1) * 4) / n;
        for (int i = 0; i < n; i++) key(QRectF(x0 + 12 + i * (kw2 + 4), 56 + row * 22, kw2, 18));
    }
    qreal y = 124, h = 30, x = x0 + 12;
    auto rl = roles();
    QStringList hiKeys;
    if (mode_ == "fn") hiKeys = {"fn", "control"};
    else if (mode_ == "optcmd") hiKeys = {"option", "command"};
    else if (mode_ == "ctrlcmd") hiKeys = {"control", "command"};
    auto lbl = [&](const QRectF &r, const QString &name, const QString &role) {
        key(r, hiKeys.contains(name));
        p.setFont(uiFont(9)); p.setPen(T.text2);
        p.drawText(r.adjusted(0, 3, 0, 0), Qt::AlignHCenter | Qt::AlignTop, name);
        bool changed = role != defRoles.value(name);
        p.setFont(uiFont(10, QFont::Bold)); p.setPen(changed ? tint(a, 255) : T.text);
        p.drawText(r.adjusted(0, 0, 0, -3), Qt::AlignHCenter | Qt::AlignBottom, role);
    };
    QMap<QString, QString> rr;
    for (const auto &pr : rl) {
        rr[pr.first] = pr.second;
        QRectF r(x, y, pr.first != "command" ? 44 : 54, h);
        lbl(r, pr.first, pr.second);
        x += r.width() + 4;
    }
    QRectF space(x, y, bw - 24 - (x - x0 - 12) - 2 * 58, h);
    key(space); x += space.width() + 4;
    for (const QString &name : {QString("command"), QString("option")}) {
        QRectF r(x, y, 54, h); lbl(r, name, rr[name]); x += 58;
    }
    QString txt = "Наведіть на пункт — тут видно, що він змінює";
    if (mode_ == "fn") txt = QString("Верхній ряд: ") + (fkeys ? "F1–F12, медіа — з Fn" : "яскравість, звук, музика; F1–F12 — з Fn");
    else if (mode_ == "optcmd") txt = "Під клавішею — що вона робить у Linux (Super — клавіша mgOS, як ⌘)";
    else if (mode_ == "ctrlcmd") txt = "Command працює як Ctrl — звичні ⌘C / ⌘V копіюють і вставляють";
    else if (mode_ == "iso") txt = "ISO-розкладка: міняє місцями клавіші ` і § / < >";
    p.setFont(uiFont(11)); p.setPen(T.text2);
    p.drawText(QRectF(8, body.bottom() + 8, W - 16, 20), Qt::AlignCenter, txt);
}

// ---------------- MagicMousePreview ----------------
MagicMousePreview::MagicMousePreview(TouchpadBackend *backend, QWidget *parent)
    : QWidget(parent), backend_(backend) {
    setFixedHeight(238);
    clk_.start();
    timer_ = new QTimer(this);
    timer_->setInterval(16);
    connect(timer_, &QTimer::timeout, this, QOverload<>::of(&QWidget::update));
}
void MagicMousePreview::showEvent(QShowEvent *e) { timer_->start(); QWidget::showEvent(e); }
void MagicMousePreview::hideEvent(QHideEvent *e) { timer_->stop(); QWidget::hideEvent(e); }
void MagicMousePreview::setMode(const QString &m0) {
    QString m = m0;
    if (m == "secondary" && backend_->gb("mm_left")) m = "secondary_left";
    if ((m == "scroll" || m == "scroll_h" || m == "inertia") && !backend_->gb("mm_scroll")) m = "off";
    if (!m.isEmpty() && m != mode_) { mode_ = m; clk_.restart(); update(); }
}
QPainterPath MagicMousePreview::mousePath(qreal cx, qreal top, qreal w, qreal h) {
    QPainterPath path;
    path.moveTo(cx, top);
    path.cubicTo(cx + w * 0.50, top, cx + w * 0.5, top + h * 0.22, cx + w * 0.5, top + h * 0.52);
    path.cubicTo(cx + w * 0.5, top + h * 0.84, cx + w * 0.40, top + h, cx, top + h);
    path.cubicTo(cx - w * 0.40, top + h, cx - w * 0.5, top + h * 0.84, cx - w * 0.5, top + h * 0.52);
    path.cubicTo(cx - w * 0.5, top + h * 0.22, cx - w * 0.50, top, cx, top);
    path.closeSubpath();
    return path;
}
void MagicMousePreview::paintEvent(QPaintEvent *) {
    static const QHash<QString, QString> modes = {
        {"point", "Рухайте мишею — курсор іде слідом"},
        {"secondary", "Натисніть правою стороною — контекстне меню"},
        {"secondary_left", "Натисніть лівою стороною — контекстне меню"},
        {"middle", "Натисніть посередині — середня кнопка (посилання в новій вкладці)"},
        {"scroll", "Проведіть одним пальцем угору чи вниз — прокрутка"},
        {"scroll_h", "Проведіть пальцем ліворуч чи праворуч — прокрутка вбік"},
        {"inertia", "Швидко змахніть — сторінка прокручується далі за інерцією"},
        {"off", "Прокрутку дотиком вимкнено — поверхня працює лише як кнопка"},
    };
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    qreal t = clk_.elapsed() / 1000.0;
    int W = width(), H = height();
    QColor a = accent();
    int nat = backend_->gb("mm_natural") ? -1 : 1;

    qreal mw = 92, mh = 170;
    qreal mcx = W * 0.5 - 150, mtop = 16;
    qreal speed = 0.6 + backend_->gd("mm_speed") / 100.0;
    if (mode_ == "point") {
        qreal ang = t * 1.5;
        mcx += 10 * std::cos(ang); mtop += 6 * std::sin(2 * ang);
    }
    for (int i = 0; i < 6; i++) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, g_dark ? 14 : 9));
        p.drawEllipse(QPointF(mcx + 4, mtop + mh * 0.56 + 8), mw * 0.5 + 6 - i * 1.5, mh * 0.5 + 4 - i * 1.5);
    }
    QPainterPath base = mousePath(mcx, mtop + 3, mw + 6, mh + 4);
    QLinearGradient g(mcx - mw / 2, 0, mcx + mw / 2, 0);
    g.setColorAt(0, QColor("#9ea1a7")); g.setColorAt(0.5, QColor("#d9dbdf")); g.setColorAt(1, QColor("#8e9197"));
    p.setBrush(QBrush(g)); p.setPen(QPen(QColor(0, 0, 0, 40), 1)); p.drawPath(base);

    QPainterPath top = mousePath(mcx, mtop, mw, mh);
    QLinearGradient gt(0, mtop, 0, mtop + mh);
    gt.setColorAt(0, QColor("#ffffff")); gt.setColorAt(0.55, QColor("#f3f4f6")); gt.setColorAt(1, QColor("#e3e5e9"));
    p.setBrush(QBrush(gt)); p.setPen(QPen(QColor(0, 0, 0, 28), 1)); p.drawPath(top);

    QRadialGradient hl(QPointF(mcx - mw * 0.18, mtop + mh * 0.22), mw * 0.6);
    hl.setColorAt(0, QColor(255, 255, 255, 170)); hl.setColorAt(1, QColor(255, 255, 255, 0));
    p.setBrush(QBrush(hl)); p.setPen(Qt::NoPen); p.drawPath(top);

    p.save(); p.setClipPath(top);
    auto zone = [&](qreal x, qreal w_, int al) { p.setBrush(tint(a, al)); p.drawRect(QRectF(x, mtop, w_, mh * 0.55)); };
    auto finger = [&](qreal x, qreal y, int al = 230, qreal s = 1.0) {
        p.setBrush(tint(a, al)); p.setPen(QPen(QColor(255, 255, 255, qMin(255, al)), 2));
        p.drawEllipse(QPointF(x, y), 12 * s, 12 * s); p.setPen(Qt::NoPen);
    };
    qreal k = std::fmod(t, 1.6) / 1.6;
    qreal press = k < 0.34 ? std::sin(qMin(1.0, k * 3.0) * M_PI) : 0.0;
    if (mode_ == "secondary" || mode_ == "secondary_left") {
        bool right = mode_ == "secondary";
        zone(right ? mcx : mcx - mw / 2, mw / 2, int(40 + 70 * press));
        finger(mcx + (right ? 22 : -22), mtop + mh * 0.28, 230, 1.0 - 0.2 * press);
    } else if (mode_ == "middle") {
        p.setBrush(tint(a, int(40 + 70 * press))); p.drawRect(QRectF(mcx - 14, mtop, 28, mh * 0.55));
        finger(mcx, mtop + mh * 0.28, 230, 1.0 - 0.2 * press);
    } else if (mode_ == "scroll" || mode_ == "inertia") {
        qreal dur = mode_ == "inertia" ? 1.0 : 1.5;
        qreal kk = std::fmod(t, dur) / dur;
        qreal span = mode_ == "inertia" ? 34.0 : 56.0;
        qreal mul = mode_ == "inertia" ? 2.2 : 1.0;
        qreal y = mtop + mh * 0.34 + (-span / 2 + span * qMin(1.0, kk * mul));
        int al = int(230 * std::sin(qMin(1.0, kk * mul) * M_PI));
        for (int j = 0; j < 5; j++) {
            p.setBrush(tint(a, qMax(0, al / (3 + j * 2))));
            p.drawEllipse(QPointF(mcx, y - (j + 1) * 6), 9 - j, 9 - j);
        }
        finger(mcx, y, al);
    } else if (mode_ == "scroll_h") {
        qreal kk = std::fmod(t, 1.5) / 1.5;
        qreal x = mcx - 26 + 52 * kk;
        int al = int(230 * std::sin(kk * M_PI));
        finger(x, mtop + mh * 0.32, al);
    }
    p.restore();

    // --- міні-екран ---
    qreal sw_ = 236, sh_ = 162;
    QRectF scr(W * 0.5 - 20, 22, sw_, sh_);
    p.setPen(QPen(T.card_border, 1));
    QLinearGradient sg(scr.topLeft(), scr.bottomLeft());
    sg.setColorAt(0, g_dark ? T.card.lighter(122) : QColor(246, 246, 248));
    sg.setColorAt(1, g_dark ? T.card.lighter(108) : QColor(232, 232, 236));
    p.setBrush(QBrush(sg)); p.drawRoundedRect(scr, 12, 12);
    static const char *dots[3] = {"#ff5f57", "#febc2e", "#28c840"};
    for (int i = 0; i < 3; i++) {
        p.setPen(Qt::NoPen); p.setBrush(QColor(dots[i]));
        p.drawEllipse(QPointF(scr.left() + 14 + i * 12, scr.top() + 12), 4, 4);
    }
    QRectF body(scr.left() + 10, scr.top() + 26, sw_ - 20, sh_ - 34);
    p.save(); p.setClipRect(body);
    QColor lineC = tint(T.text, 38);
    auto pageLines = [&](qreal dy) {
        for (int i = -12; i < 24; i++) {
            qreal y = body.top() + 6 + i * 14 + dy;
            if (y < body.top() - 14 || y > body.bottom() + 14) continue;
            qreal w_ = body.width() * (i % 4 ? 0.92 : 0.55) - (std::abs(i * 17) % 40);
            p.setBrush((i % 7 == 0) ? tint(a, 160) : lineC); p.setPen(Qt::NoPen);
            p.drawRoundedRect(QRectF(body.left() + 6, y, w_, 6), 3, 3);
        }
    };
    auto cursor = [&](qreal x, qreal y) {
        QPainterPath path;
        path.moveTo(x, y); path.lineTo(x, y + 16); path.lineTo(x + 4.5, y + 12);
        path.lineTo(x + 8, y + 18); path.lineTo(x + 10.5, y + 17); path.lineTo(x + 7, y + 11); path.lineTo(x + 12, y + 11);
        path.closeSubpath();
        p.setBrush(QColor("black")); p.setPen(QPen(QColor("white"), 1.4)); p.drawPath(path);
    };
    if (mode_ == "scroll" || mode_ == "inertia" || mode_ == "off") {
        qreal dy = 0;
        if (mode_ == "scroll") dy = -nat * 60 * (std::fmod(t, 1.5) / 1.5);
        else if (mode_ == "inertia") {
            qreal kk = std::fmod(t, 2.2) / 2.2;
            dy = -nat * 160 * (1.0 - std::pow(1.0 - kk, 3));
        }
        pageLines(dy);
    } else if (mode_ == "scroll_h") {
        qreal dx = -nat * 70 * (std::fmod(t, 1.5) / 1.5);
        for (int i = -2; i < 6; i++) {
            qreal x = body.left() + 8 + i * 70 + std::fmod(dx, 70.0);
            p.setBrush(tint(a, 70 + (std::abs(i) % 3) * 40)); p.setPen(Qt::NoPen);
            p.drawRoundedRect(QRectF(x, body.top() + 14, 60, body.height() - 28), 8, 8);
        }
    } else {
        pageLines(0);
    }
    p.restore();
    if (mode_ == "point") {
        qreal ang = t * 1.5;
        cursor(scr.center().x() + 60 * speed * std::cos(ang), scr.center().y() + 30 * speed * std::sin(2 * ang) / 1.2);
    } else if (mode_ == "secondary" || mode_ == "secondary_left" || mode_ == "middle") {
        qreal cx_ = scr.center().x() - 30, cy_ = scr.center().y() - 10;
        cursor(cx_, cy_);
        qreal k2 = std::fmod(t, 1.6) / 1.6;
        if (k2 > 0.18) {
            int al = k2 < 0.85 ? 255 : int(255 * (1.0 - (k2 - 0.85) / 0.15));
            if (mode_ == "middle") {
                QRectF tab(scr.left() + 60, scr.top() + 4, 70, 16);
                p.setBrush(tint(a, al)); p.setPen(Qt::NoPen); p.drawRoundedRect(tab, 5, 5);
                p.setPen(tint(QColor("white"), al)); p.setFont(uiFont(10, QFont::Bold));
                p.drawText(tab, Qt::AlignCenter, "+ вкладка");
            } else {
                QRectF menu(cx_ + 10, cy_ + 8, 92, 70);
                p.setBrush(tint(g_dark ? T.card.lighter(140) : QColor("white"), al));
                p.setPen(QPen(tint(T.text, al / 6), 1)); p.drawRoundedRect(menu, 7, 7);
                for (int i = 0; i < 4; i++) {
                    QRectF r(menu.left() + 6, menu.top() + 6 + i * 15, menu.width() - 12, 12);
                    if (i == 1) { p.setBrush(tint(a, al)); p.setPen(Qt::NoPen); p.drawRoundedRect(r, 3, 3); }
                    p.setBrush(i != 1 ? tint(T.text, al / 3) : tint(QColor("white"), al)); p.setPen(Qt::NoPen);
                    p.drawRoundedRect(QRectF(r.left() + 5, r.top() + 4, r.width() * (0.5 + 0.1 * i), 4), 2, 2);
                }
            }
        }
    }
    p.setFont(uiFont(12)); p.setPen(T.text2);
    p.drawText(QRectF(8, H - 26, W - 16, 22), Qt::AlignCenter, modes.value(mode_));
}
