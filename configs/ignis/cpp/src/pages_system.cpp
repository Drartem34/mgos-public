// Порт mgset/pages_system.py (+ dashboard_settings.py, sddm_preview.py, StatTile/FanCurveWidget):
// сторінки login, dock, osd, kiosk, panels, dashboard, power, system, sounds.
#include "core.h"
#include "backend.h"
#include "previews_look.h"
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGraphicsOpacityEffect>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPointer>
#include <QRegularExpression>
#include <QSpinBox>
#include <QTime>
#include <cmath>

namespace {

// Допоміжне: зробити віджет напівпрозорим при вимкненні
void setDimmed(QWidget *w, bool on) {
    if (!w) return;
    w->setEnabled(on);
    if (on) {
        w->setGraphicsEffect(nullptr);
    } else {
        auto *e = new QGraphicsOpacityEffect(w);
        e->setOpacity(0.45);
        w->setGraphicsEffect(e);
    }
}

// ======================= 1. Екран входу (SDDM) =======================
class SddmPreview : public QWidget {
public:
    explicit SddmPreview(MeguminSettings *s, int width = 560, QWidget *parent = nullptr)
        : QWidget(parent), s_(s), w_(width), h_(width * 1080 / 1920) {
        setFixedSize(w_, h_);
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        loadAvatar();
    }

    void refresh() { update(); }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);

        QRectF r(0, 0, w_, h_);
        QPainterPath clip;
        clip.addRoundedRect(r, 14, 14);
        p.setClipPath(clip);

        const QString bgMode = s_->value("sddm_bg_mode", "wallpaper").toString();
        const int pixSz = qBound(3, s_->value("sddm_pixel_size", 6).toInt(), 16);
        const int dim = qBound(0, s_->value("sddm_dim", 25).toInt(), 80);
        const bool blur = s_->value("sddm_blur", false).toBool();
        const bool clock24 = s_->value("sddm_clock24", true).toBool();
        const bool showSec = s_->value("sddm_seconds", true).toBool();
        const QColor acc = accent();

        const QPixmap wall = preview_wall();
        if (bgMode == "waves") {
            QLinearGradient g(r.topLeft(), r.bottomRight());
            g.setColorAt(0, acc.darker(260));
            g.setColorAt(0.55, QColor(18, 20, 32));
            g.setColorAt(1, acc.darker(340));
            p.fillRect(r, g);
            // Стилізовані піксельні хвилі в стилі mgOS
            const int step = qMax(4, pixSz);
            for (int y = h_ * 0.45; y < h_; y += step) {
                for (int x = 0; x < w_; x += step) {
                    double wave = std::sin(x * 0.025 + y * 0.015) * 0.5 + 0.5;
                    if (wave > 0.62) {
                        QColor c = acc;
                        c.setAlpha(int(45 * (wave - 0.62) / 0.38));
                        p.fillRect(QRectF(x, y, step - 1, step - 1), c);
                    }
                }
            }
        } else if (!wall.isNull()) {
            QPixmap src = wall;
            if (bgMode == "pixel") {
                int dw = qMax(16, w_ / pixSz);
                int dh = qMax(9, h_ / pixSz);
                src = wall.scaled(dw, dh, Qt::IgnoreAspectRatio, Qt::FastTransformation)
                          .scaled(w_, h_, Qt::IgnoreAspectRatio, Qt::FastTransformation);
            } else if (blur) {
                src = wall.scaled(w_ / 6, h_ / 6, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                          .scaled(w_, h_, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            }
            QRectF sr(src.rect());
            double sc = qMax(r.width() / sr.width(), r.height() / sr.height());
            double tw = r.width() / sc, th = r.height() / sc;
            p.drawPixmap(r, src, QRectF((sr.width() - tw) / 2, (sr.height() - th) / 2, tw, th));
        } else {
            QLinearGradient g(r.topLeft(), r.bottomRight());
            g.setColorAt(0, QColor("#2b5876"));
            g.setColorAt(1, QColor("#4e4376"));
            p.fillRect(r, g);
        }

        if (dim > 0) {
            p.fillRect(r, QColor(0, 0, 0, dim * 255 / 100));
        }

        // Годинник угорі по центру
        QTime now = QTime::currentTime();
        QString fmt = clock24 ? (showSec ? "HH:mm:ss" : "HH:mm") : (showSec ? "hh:mm:ss AP" : "hh:mm AP");
        QFont cf(FONT_UI);
        cf.setPixelSize(40);
        cf.setWeight(QFont::Bold);
        p.setFont(cf);
        p.setPen(QColor(255, 255, 255, 240));
        p.drawText(QRectF(0, 26, w_, 52), Qt::AlignmentFlag::AlignCenter, now.toString(fmt));

        QFont df(FONT_UI);
        df.setPixelSize(11);
        df.setWeight(QFont::Medium);
        p.setFont(df);
        p.setPen(QColor(255, 255, 255, 190));
        p.drawText(QRectF(0, 76, w_, 18), Qt::AlignmentFlag::AlignCenter, QDate::currentDate().toString("dddd, d MMMM"));

        // Аватарка і поле пароля внизу
        const double avSz = 56;
        QRectF avRect((w_ - avSz) / 2, h_ - 130, avSz, avSz);
        if (!avatar_.isNull()) {
            p.save();
            QPainterPath ap;
            ap.addEllipse(avRect);
            p.setClipPath(ap);
            p.drawPixmap(avRect, avatar_, QRectF(avatar_.rect()));
            p.restore();
            p.setPen(QPen(QColor(255, 255, 255, 180), 1.5));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(avRect);
        } else {
            p.setPen(QPen(QColor(255, 255, 255, 150), 1.5));
            p.setBrush(tint(acc, 180));
            p.drawEllipse(avRect);
        }

        QString user = qEnvironmentVariable("USER");
        if (user.isEmpty()) user = "user";
        QFont uf(FONT_UI);
        uf.setPixelSize(12);
        uf.setWeight(QFont::DemiBold);
        p.setFont(uf);
        p.setPen(QColor(255, 255, 255, 235));
        p.drawText(QRectF(0, avRect.bottom() + 6, w_, 18), Qt::AlignmentFlag::AlignCenter, user);

        QRectF pill((w_ - 144) / 2, avRect.bottom() + 28, 144, 24);
        p.setPen(QPen(tint(acc, 170), 1));
        p.setBrush(QColor(255, 255, 255, 42));
        p.drawRoundedRect(pill, 12, 12);
        p.setPen(QColor(255, 255, 255, 210));
        QFont pf(FONT_UI);
        pf.setPixelSize(10);
        p.setFont(pf);
        p.drawText(pill, Qt::AlignmentFlag::AlignCenter, "••••••••");

        // Тонка рамка прев'ю
        p.setClipping(false);
        p.setPen(QPen(T.card_border, 1));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(r.adjusted(0.5, 0.5, -0.5, -0.5), 14, 14);
    }

private:
    void loadAvatar() {
        QString user = qEnvironmentVariable("USER");
        for (const QString &p : {QString("/usr/share/sddm/faces/%1.face.icon").arg(user), hp(".face.icon"), PROFILE_AVATAR}) {
            if (QFileInfo::exists(p)) {
                QPixmap pm(p);
                if (!pm.isNull()) { avatar_ = pm; return; }
            }
        }
    }

    MeguminSettings *s_;
    int w_, h_;
    QPixmap avatar_;
};

QWidget *buildLogin(MeguminSettings *s) {
    QVBoxLayout *lay;
    QScrollArea *page = s->pageBase("login", lay);
    s->hero(lay, "login", "Екран входу в систему (SDDM): мінімалістична тема mgOS у стилі macOS, фон — ваші шпалери, плавний перехід із заставки.");
    lay->addWidget(s->createCard({
        new SettingRow("Тема", "mgOS — мінімалістична, як на macOS; класична — попередня тема",
                       s->seg("sddm_theme", {{"pixel", "mgOS"}, {"classic", "Класична"}})),
    }));

    auto *pv = new SddmPreview(s, 560);
    auto *box = new QWidget;
    auto *bl = new QHBoxLayout(box);
    bl->setContentsMargins(0, 6, 0, 6);
    bl->addStretch();
    bl->addWidget(pv);
    bl->addStretch();
    lay->addWidget(box);

    s->section(lay, "Фон");
    GroupCard *pixelCard = s->createCard({
        new SettingRow("Фон", "Шпалери — ті самі, що на робочому столі (для відео — перший кадр, тож вхід без «стрибка»)",
                       s->seg("sddm_bg_mode", {{"wallpaper", "Шпалери"}, {"pixel", "Піксельні"}, {"waves", "Хвилі"}})),
        new SettingRow("Розмір пікселя", "Для піксельних шпалер і хвиль", s->sl("sddm_pixel_size", 3, 16, " px")),
        new SettingRow("Затемнення", "", s->sl("sddm_dim", 0, 80)),
        new SettingRow("Розмиття фону", "", s->sw("sddm_blur", false)),
    });
    lay->addWidget(pixelCard);

    s->section(lay, "Годинник");
    lay->addWidget(s->createCard({
        new SettingRow("24-годинний формат", "", s->sw("sddm_clock24", true)),
        new SettingRow("Секунди", "", s->sw("sddm_seconds", true)),
    }));

    auto *syncTimer = new QTimer(page);
    syncTimer->setSingleShot(true);
    QObject::connect(syncTimer, &QTimer::timeout, page, [] {
        if (QFile::exists(sync_sddm_path())) spawn("sudo", {"-n", sync_sddm_path()});
    });

    s->section(lay, "Застосування");
    lay->addWidget(s->createCard({
        new SettingRow("Застосувати зараз", "Зміни застосовуються самі; кнопка — оновити шпалери, акцент і аватарку на екрані входу",
                       nullptr, [syncTimer] { syncTimer->start(50); }),
    }));

    auto updateLoginState = [s, pv, pixelCard, syncTimer](bool doSync) {
        bool classic = s->value("sddm_theme", "pixel").toString() == "classic";
        pv->setVisible(!classic);
        pv->refresh();
        setDimmed(pixelCard, !classic);
        if (doSync) syncTimer->start(900);
    };
    updateLoginState(false);

    QObject::connect(s, &MeguminSettings::settingChanged, page, [updateLoginState](const QString &k, const QJsonValue &) {
        if (k.startsWith("sddm_") || k == "accent_mode" || k == "accent_color") updateLoginState(true);
    });
    QObject::connect(s, &MeguminSettings::accentChanged, pv, [pv] { pv->refresh(); });
    return page;
}

// ======================= 2. Док =======================
QString zramStatusText() {
    int rc = -1;
    QString out = runCapture(hp(".local/bin/mgos-zram"), {"json"}, 3000, &rc);
    QJsonObject z = QJsonDocument::fromJson(out.toUtf8()).object();
    if (rc != 0 || !z.value("enabled").toBool())
        return "zram ще не налаштовано — натисніть «Налаштувати zram» нижче";
    QString t = QString("zram %1 ГБ · зараз %2 МБ даних займають %3 МБ")
                    .arg(z.value("size_mb").toDouble() / 1024.0, 0, 'f', 1)
                    .arg(z.value("orig_mb").toInt())
                    .arg(z.value("used_mb").toInt());
    return z.value("pageout").toBool() ? t : t + " · стискання схованих — після «Налаштувати zram»";
}

void writeCloseBinds(bool stash) {
    const QString conf = hp(".config/hypr/mgos-close.conf");
    QString body;
    QStringList live;
    if (stash) {
        body = "# Генерується «Налаштуваннями» (Док → «Super+Q ховає програму в сховище»). Режим сховища:\n"
               "bind = SUPER, Q, exec, ~/.local/bin/mgos-close\n"
               "bind = SUPER SHIFT, Q, killactive\n";
        live = {"keyword bind SUPER,Q,exec,~/.local/bin/mgos-close", "keyword bind SUPER SHIFT,Q,killactive"};
    } else {
        body = "# Генерується «Налаштуваннями» (Док → «Super+Q ховає програму в сховище»). Звичайний режим:\n"
               "bind = SUPER, Q, killactive\n"
               "bind = SUPER SHIFT, Q, exec, hyprctl kill\n";
        live = {"keyword bind SUPER,Q,killactive", "keyword bind SUPER SHIFT,Q,exec,hyprctl kill"};
    }
    writeFileAtomic(conf, body.toUtf8());
    QStringList args{"keyword unbind SUPER,Q", "keyword unbind SUPER SHIFT,Q"};
    args << live;
    spawn("hyprctl", {"--batch", args.join(" ; ")});
}

QWidget *buildDock(MeguminSettings *s) {
    QVBoxLayout *lay;
    QScrollArea *page = s->pageBase("dock", lay);
    s->hero(lay, "dock", "Вигляд доку, збільшення іконок, закриті програми й недавні файли.");

    auto *pv = new DockPreview(s);
    lay->addWidget(new GroupCard(pv));
    auto R = [pv](const QString &t, const QString &d, QWidget *c, const QString &m = {}, std::function<void()> click = nullptr) {
        return new SettingRow(t, d, c, std::move(click), m.isEmpty() ? nullptr : pv, m);
    };

    lay->addWidget(s->createCard({
        R("Розмір іконок", "", s->sl("dock_icon_size", 28, 56, " px"), "size"),
        R("Збільшення", "Іконки ростуть під курсором", s->sw("dock_magnify", true), "magnify"),
        R("Сила збільшення", "", s->sl("dock_magnify_pct", 110, 220), "magnify"),
        R("Прозорість фону", "0% — повністю прозорий", s->sl("dock_opacity", 0, 100), "bg"),
    }));

    s->section(lay, "Поведінка");
    lay->addWidget(s->createCard({
        R("Док відсуває вікна",
          "Увімкнено — док завжди видно, вікна закінчуються над ним. Вимкнено — док ховається і виїжджає поверх вікон",
          s->sw("dock_reserve", false), "reserve"),
        R("Ховати програму перетягуванням на док",
          "Перетягніть вікно на док — програма лишиться відкритою, але без вікна. Клік по іконці — повернути",
          s->sw("dock_minimize_drag", true), "drag"),
    }));

    s->section(lay, "Сховище (Super+A)");
    lay->addWidget(s->createCard({
        R("Вікна рядом, як в Android",
          "Сховані вікна стоять в ряд карток, під кожною — кнопка «На робочий стіл». Три пальці вгору над карткою теж повертають вікно",
          s->sw("dock_stash_cards", true)),
        R("Super+Q ховає програму в сховище",
          "Вікно зникає, програма лишається відкритою — повернути кліком по іконці в доку або Super+A. Закрити назовсім — Shift+Super+Q",
          s->sw("dock_q_stash", false), "stash"),
        R("Стискати сховані програми (zram)", zramStatusText(), s->sw("dock_stash_zram", true), "stash"),
        R("Налаштувати zram", "Стиснена пам'ять у RAM замість swap на диску (потрібен пароль адміністратора)", nullptr, {},
          [s] { s->launchApp(QString("kitty --class mgos-zram-setup -e sudo %1 setup").arg(hp(".local/bin/mgos-zram"))); }),
    }));

    s->section(lay, "Рамка");
    lay->addWidget(s->createCard({
        R("Рамка", "Контур доку", s->sw("dock_border", true), "border"),
        R("Стиль рамки", "Тонка — як у топбару; акцентна — кольорова",
          s->seg("dock_border_style", {{"subtle", "Тонка"}, {"accent", "Акцентна"}}), "border"),
        R("Прозорість рамки", "", s->sl("dock_border_opacity", 0, 100), "border"),
    }));

    s->section(lay, "Закриті програми");
    lay->addWidget(s->createCard({
        R("Показувати закриті програми",
          "Недавно закриті програми лишаються в доку після роздільника — клік запускає знову, СКМ прибирає",
          s->sw("dock_recent", true), "recent"),
        R("Скільки закритих програм", "", s->sl("dock_recent_count", 1, 15, ""), "recent"),
    }));

    s->section(lay, "Вигляд іконок");
    lay->addWidget(s->createCard({
        R("3D-ефект іконок", "Легка тінь і блік по контуру іконок, як у macOS", s->sw("dock_fx3d", true)),
        R("Показувати навантаження ПК", "CPU і RAM у правій частині доку", s->sw("dock_sysmon", true)),
    }));

    s->section(lay, "Недавні файли");
    lay->addWidget(s->createCard({
        R("Показувати недавні файли", "ЛКМ — відкрити, СКМ — у теці, можна перетягнути", s->sw("dock_files", true), "files"),
        R("Джерело", "", s->seg("dock_files_source", {{"downloads", "Завантаження"}, {"clipboard", "Скопійовані"}, {"both", "Обидва"}}), "files"),
        R("Кількість", "", s->sl("dock_files_count", 1, 8, ""), "files"),
        R("Не старші за", "Старіші файли з ~/Downloads не показуються", s->sl("dock_files_days", 1, 30, " дн"), "files"),
    }));

    s->section(lay, "Поведінка");
    lay->addWidget(s->createCard({
        R("Не ховати док для", "Док лишається, якщо ці застосунки активні",
          new DockWhitelistEditor(s->value("dock_whitelist", "").toString(), s->saver())),
        R("Перезапустити док", "Застосувати налаштування", nullptr, {},
          [s] { s->launchApp("bash ~/.config/SYSui/scripts/restart_dock.sh"); }),
    }));

    QObject::connect(s, &MeguminSettings::settingChanged, page, [](const QString &k, const QJsonValue &v) {
        if (k == "dock_q_stash") writeCloseBinds(v.toBool());
    });
    return page;
}

// ======================= 3. OSD і сповіщення =======================
QWidget *buildOsd(MeguminSettings *s) {
    QVBoxLayout *lay;
    QScrollArea *page = s->pageBase("osd", lay);
    s->hero(lay, "osd", "Де з'являються плашки гучності, яскравості й музики, і окремо — плашка сповіщень з іконками програм і сайтів.");
    auto *pv = new OsdPreview(s);
    lay->addWidget(new GroupCard(pv));
    const SegOptions opts{
        {"bottom", "Знизу"}, {"top", "Зверху"}, {"center", "Центр"},
        {"top-right", "Праворуч ↑"}, {"bottom-right", "Праворуч ↓"},
    };

    s->section(lay, "Плашки OSD");
    lay->addWidget(s->createCard({
        new SettingRow("Розташування", "Гучність, яскравість, підсвітка клавіатури, музика",
                       s->seg("osd_position", opts, 78), nullptr, pv, "osd"),
    }));

    s->section(lay, "Бета");
    lay->addWidget(s->createCard({
        new SettingRow("Нове OSD (Beta)",
                       "Чорна плашка зверху поверх панелі, як у kiosk (пружне розкриття) — для гучності, яскравості й підсвітки клавіатури. "
                       "Старі плашки цих трьох типів тоді не показуються; розташування вище на неї не діє",
                       s->sw("osd_beta", false)),
        new SettingRow("Показати гучність", "", nullptr,
                       [] { spawnShell("echo show | socat - UNIX-CONNECT:$HOME/.config/SYSui/volume.sock"); }),
        new SettingRow("Показати яскравість", "", nullptr,
                       [] { spawnShell("echo show | socat - UNIX-CONNECT:$HOME/.config/SYSui/brightness.sock"); }),
        new SettingRow("Показати підсвітку клавіатури", "", nullptr,
                       [] { spawnShell("echo kbd | socat - UNIX-CONNECT:$HOME/.config/SYSui/brightness.sock"); }),
    }));

    s->section(lay, "Сповіщення");
    lay->addWidget(s->createCard({
        new SettingRow("Розташування", "Окремо від плашок OSD — щоб вони не накладались",
                       s->seg("notify_position", opts, 78), nullptr, pv, "notify"),
        new SettingRow("Іконки програм і сайтів",
                       "Програма — за її .desktop; сповіщення сайтів у браузері показують іконку сайту, браузер — значком у куті",
                       nullptr, nullptr, pv, "notify"),
        new SettingRow("Показати тестове сповіщення", "", nullptr,
                       [] {
                           spawn("notify-send", {"-a", "mgOS", "-h", "string:desktop-entry:megumin-settings",
                                                 "Тестове сповіщення", "Так виглядатиме плашка сповіщень"});
                       }, pv, "notify"),
        new SettingRow("Показати плашку гучності", "", nullptr,
                       [] { spawnShell("echo show | socat - UNIX-CONNECT:$HOME/.config/SYSui/volume.sock"); }, pv, "osd"),
    }));
    return page;
}

// ======================= 4. Kiosk =======================
QLineEdit *outageField(const QString &key, const QString &ph, int width) {
    const QString envPath = hp(".config/kioskOS/outage.env");
    auto readMap = [envPath]() {
        QMap<QString, QString> vals;
        for (const QString &ln : readText(envPath).split('\n')) {
            QString t = ln.trimmed();
            if (t.isEmpty() || t.startsWith('#') || !t.contains('=')) continue;
            int eq = t.indexOf('=');
            QString k = t.left(eq).trimmed();
            QString v = t.mid(eq + 1).trimmed();
            if ((v.startsWith('"') && v.endsWith('"')) || (v.startsWith('\'') && v.endsWith('\'')))
                v = v.mid(1, v.size() - 2);
            vals[k] = v;
        }
        return vals;
    };
    auto *e = new QLineEdit(readMap().value(key));
    e->setPlaceholderText(ph);
    e->setFixedWidth(width);
    QObject::connect(e, &QLineEdit::editingFinished, e, [e, key, envPath, readMap] {
        QString txt = e->text().trimmed();
        if (!QRegularExpression(QRegularExpression::anchoredPattern("[0-9.]*")).match(txt).hasMatch()) return;
        QMap<QString, QString> vals = readMap();
        if (txt.isEmpty()) vals.remove(key);
        else vals[key] = txt;
        QString out;
        for (auto it = vals.begin(); it != vals.end(); ++it) {
            if (!it.value().isEmpty()) out += QString("%1=\"%2\"\n").arg(it.key(), it.value());
        }
        writeFileAtomic(envPath, out.toUtf8());
        QFile::remove(hp(".cache/kioskOS/outage.cache"));
    });
    return e;
}

MeguminSwitch *kioskWaybarSwitch(const QString &module) {
    const QString cfg = hp(".config/waybar/kiosk.jsonc");
    static const QRegularExpression re(R"(("modules-right"\s*:\s*\[)([^\]]*)(\]))");
    QString t = readText(cfg);
    auto m = re.match(t);
    bool has = m.hasMatch() && m.captured(2).contains(QString("\"%1\"").arg(module));
    return new MeguminSwitch("kiosk_wb_" + module, has, [cfg, module](const QString &, const QJsonValue &v) {
        QString txt = readText(cfg);
        auto match = re.match(txt);
        if (!match.hasMatch()) return;
        QStringList items;
        for (const QString &part : match.captured(2).split(',')) {
            QString s = part.trimmed();
            if (!s.isEmpty()) items << s;
        }
        const QString q = QString("\"%1\"").arg(module);
        bool on = v.toBool();
        if (on && !items.contains(q)) {
            items.insert(module == "hyprland/language" ? 0 : qMin(1, int(items.size())), q);
        } else if (!on) {
            items.removeAll(q);
        } else {
            return;
        }
        QString updated = txt.left(match.capturedStart(2)) + items.join(", ") + txt.mid(match.capturedEnd(2));
        writeFileAtomic(cfg, updated.toUtf8());
    });
}

MeguminSwitch *kioskEmergencySwitch() {
    const QString f = hp(".config/kioskOS/outage_emergency");
    return new MeguminSwitch("kiosk_emergency", QFile::exists(f), [f](const QString &, const QJsonValue &v) {
        if (v.toBool()) {
            QDir().mkpath(QFileInfo(f).absolutePath());
            QFile file(f);
            if (file.open(QIODevice::WriteOnly)) file.close();
        } else {
            QFile::remove(f);
        }
    });
}

// «Для розробника»: сервіси моніторингу (systemctl --user start/stop; без автозапуску, після перезавантаження вимкнено)
static bool devMonOn(const QString &which) {
    return QProcess::execute("systemctl", {"--user", "is-active", "--quiet", "mgos-" + which + "-monitor.service"}) == 0;
}
static void devMonSection(MeguminSettings *s, QVBoxLayout *lay) {
    const QString devmon = hp(".local/bin/mgos-devmon");
    auto sw = [devmon](const QString &which) {
        return new MeguminSwitch("devmon_" + which, devMonOn(which), [devmon, which](const QString &, const QJsonValue &v) {
            spawn(devmon, {v.toBool() ? "start" : "stop", which});
        });
    };
    auto st = [](const QString &which) { return QString(devMonOn(which) ? "працює" : "зупинено"); };
    s->section(lay, "Для розробника");
    lay->addWidget(s->createCard({
        new SettingRow("Моніторинг курсора і тачпада",
                       "Стан: " + st("input") + ". Лог лагів/фантомів тачпада; після перезавантаження вимкнено. Окремо для mgOS і kiosk", sw("input")),
        new SettingRow("Моніторинг споживання і навантаження",
                       "Стан: " + st("power") + ". CPU, температура, PSI, RAM, батарея раз на 5 с; після перезавантаження вимкнено", sw("power")),
        new SettingRow("Показати звіт", "Середнє/макс за годину окремо для mgOS і kiosk",
                       new LinkButton("Звіт", [devmon] { spawn(devmon, {"report"}); })),
        new SettingRow("Каталог логів", "~/.local/share/mgos/monitor/{mgos,kiosk}",
                       new LinkButton("Відкрити", [devmon] { spawn(devmon, {"dir"}); })),
    }));
}

QWidget *buildKiosk(MeguminSettings *s) {
    QVBoxLayout *lay;
    QScrollArea *page = s->pageBase("kiosk", lay);
    s->hero(lay, "kiosk", "Налаштування режиму kiosk: індикатори на панелі, плашки гучності й світла, графік відключень. Зміни панелі діють після перезапуску kiosk.");
    const QString osd = hp(".config/hyprland/kioskOS/osd");

    s->section(lay, "Індикатори на панелі");
    lay->addWidget(s->createCard({
        new SettingRow("Розкладка мови", "us/ua на панелі kiosk, клік — перемкнути", kioskWaybarSwitch("hyprland/language")),
        new SettingRow("Індикатор світла", "● світло є / нема / екстрене і відлік до відключення", kioskWaybarSwitch("custom/outage")),
    }));

    s->section(lay, "Світло");
    lay->addWidget(s->createCard({
        new SettingRow("Група відключень", "Черга за графіком Yasno, напр. 3.1 — kiosk покаже плашку перед відключенням і коли світло зникне / повернеться",
                       outageField("GROUP", "3.1", 90)),
        new SettingRow("Регіон (id)", "25 — Київ; інші — у API Yasno", outageField("REGION", "25", 70)),
        new SettingRow("Оператор (id)", "902 — ДТЕК Київські електромережі", outageField("DSO", "902", 70)),
        new SettingRow("Екстрене відключення", "Позначка для індикатора й плашки (файл outage_emergency); вимкніть, коли світло є",
                       kioskEmergencySwitch()),
        new SettingRow("Показати тестову плашку світла", "", nullptr, [osd] { spawn(osd + "/kpow", {"test"}); }),
        new SettingRow("Показати плашку екстреного відключення", "", nullptr, [osd] { spawn(osd + "/kpow", {"emerg"}); }),
        new SettingRow("Графік відключень (запасний)", "Відкрити ~/.config/kioskOS/outages.conf — ручний графік, якщо Yasno недоступний",
                       nullptr, [] { spawn("xdg-open", {hp(".config/kioskOS/outages.conf")}); }),
    }));

    s->section(lay, "Шпалери «Символи»");
    lay->addWidget(s->createCard({
        new SettingRow("Готові файли для kiosk",
                       "Статичні кадри (без фонових процесів): ~/.local/share/mgos/ascii_walls/*_kiosk_*.png — kiosk їх лише відкриває, нічого не запускає",
                       nullptr, [] { spawn("xdg-open", {hp(".local/share/mgos/ascii_walls")}); }),
    }));

    s->section(lay, "Плашки kosd");
    lay->addWidget(s->createCard({
        new SettingRow("Тест: гучність", "Плашка гучності kiosk (гучність повертається на місце)", nullptr,
                       [osd] { spawn("bash", {"-c", "\"$1\" vol up; sleep 1.3; \"$1\" vol down", "_", osd + "/kosd"}); }),
        new SettingRow("Тест: яскравість", "Плашка яскравості kiosk (яскравість повертається на місце)", nullptr,
                       [osd] { spawn("bash", {"-c", "\"$1\" bri up; sleep 1.3; \"$1\" bri down", "_", osd + "/kosd"}); }),
    }));
    devMonSection(s, lay);
    return page;
}

// ======================= 5. Панелі та віджети =======================
QWidget *buildPanels(MeguminSettings *s) {
    QVBoxLayout *lay;
    QScrollArea *page = s->pageBase("panels", lay);
    s->hero(lay, "panels", "Топбар, Control Center і поведінка модулів SYSui.");

    auto *walSw = new MeguminSwitch("accent_mode", s->value("accent_mode").toString() != "custom",
                                    [s](const QString &, const QJsonValue &v) { s->setAccentFromWal(v.toBool()); });
    s->accentWalSwitch = walSw;
    QObject::connect(s, &MeguminSettings::settingChanged, walSw, [walSw](const QString &k, const QJsonValue &v) {
        if (k == "accent_mode") {
            bool on = v.toString() != "custom";
            if (walSw->isChecked() != on) walSw->setChecked(on);
        }
    });

    s->section(lay, "Топбар");
    lay->addWidget(s->createCard({
        new SettingRow("Стиль", "Бульбашки, крапки замість цифр або суцільна плашка як у macOS",
                       s->seg("topbar_style", {{"bubbles", "Бульбашки"}, {"dots", "Крапки"}, {"macos", "macOS"}})),
        new SettingRow("Мова", "Як показувати розкладку",
                       s->seg("topbar_lang", {{"flag", "Прапорець"}, {"text", "Букви"}, {"icon", "Іконка"}})),
        new SettingRow("Прозорість фону", "0% — повністю прозорий", s->sl("topbar_opacity", 0, 100)),
        new SettingRow("Рамки", "Тонкий контур бульбашок / нижній край плашки", s->sw("topbar_border", true)),
        new SettingRow("Кнопка вимкнення", "⏻ ліворуч у топбарі. Меню живлення лишається в Control Center і на Super + O",
                       s->sw("topbar_power", true)),
        new SettingRow("Блок годинника", "Клік по годиннику: календар, музика, фокус-таймер", nullptr,
                       [s] { s->launchApp("pkill -USR1 -x topbar"); }),
    }));

    s->section(lay, "Control Center");
    lay->addWidget(s->createCard({
        new SettingRow("Прозорість панелі", "", s->sl("cc_opacity", 30, 100)),
        new SettingRow("Акцент із шпалер", "Колір усіх панелей береться з pywal", walSw),
        new SettingRow("Сторож модулів", "Перезапускати модулі SYSui, якщо вони впали", s->sw("watchdog", true)),
        new SettingRow("Системні сповіщення", "Спливаючі попередження про збої", s->sw("sys_popups", true)),
    }));
    return page;
}

// ======================= 6. Дашборд =======================
struct DashField { QString key, kind, label; int minV = 0, maxV = 0; };
struct DashType { QString id, name, desc; QList<DashField> fields; QJsonObject defaults; };

const QList<DashType> &dashTypes() {
    static const QList<DashType> t{
        {"clock", "Годинник", "Великий час і дата українською",
         {{"seconds", "bool", "Секунди"}, {"date", "bool", "Дата"}},
         {{"seconds", false}, {"date", true}}},
        {"system", "Система", "Процесор, памʼять, диск, батарея",
         {{"cpu", "bool", "Процесор"}, {"temp", "bool", "Температура"}, {"ram", "bool", "Памʼять"},
          {"disk", "bool", "Диск"}, {"disk_path", "str", "Шлях диска"}, {"battery", "bool", "Батарея"}},
         {{"cpu", true}, {"ram", true}, {"disk", true}, {"battery", true}, {"temp", false}, {"disk_path", "/"}}},
        {"network", "Мережа", "Підключення, IP і швидкість", {}, {}},
        {"weather", "Погода", "wttr.in, без ключа; кешується на диску",
         {{"city", "str", "Місто (порожньо — за IP)"}, {"interval_min", "int", "Оновлювати раз на, хв", 10, 240}},
         {{"city", ""}, {"interval_min", 30}}},
        {"music", "Музика", "Поточний трек і кнопки (playerctl)", {}, {}},
        {"notes", "Нотатки", "Пишіть просто на робочому столі — збереження автоматичне",
         {{"height", "int", "Висота, px", 60, 500}},
         {{"height", 130}}},
        {"actions", "Швидкі дії", "Кнопки запуску програм і команд",
         {{"items", "actions", "Кнопки"}},
         {{"items", QJsonArray{"terminal", "files", "browser", "settings", "screenshot", "lock"}}}},
        {"calendar", "Календар", "Місяць із виділеним сьогоднішнім днем", {}, {}},
    };
    return t;
}

const DashType *findDashType(const QString &id) {
    for (const auto &dt : dashTypes()) if (dt.id == id) return &dt;
    return nullptr;
}

QJsonObject dashLoad() {
    QJsonObject d = readJsonFile(hp(".config/megumin-os/dashboard.json"));
    if (!d.isEmpty()) {
        if (!d.contains("widgets") || !d["widgets"].isArray()) d["widgets"] = QJsonArray();
        return d;
    }
    QJsonArray ws;
    for (const char *id : {"clock", "system", "weather", "music", "network", "actions", "notes", "calendar"}) {
        const DashType *dt = findDashType(id);
        QJsonObject o = dt ? dt->defaults : QJsonObject();
        o["type"] = id;
        ws.append(o);
    }
    return {{"enabled", true}, {"columns", 3}, {"position", "center"}, {"only_empty", false}, {"widgets", ws}};
}

void dashSave(const QJsonObject &cfg) {
    writeFileAtomic(hp(".config/megumin-os/dashboard.json"), QJsonDocument(cfg).toJson(QJsonDocument::Indented));
    spawn("pkill", {"-USR1", "-x", "dashboard"});
}

class DashWidgetDialog : public QDialog {
public:
    DashWidgetDialog(QWidget *parent, const QJsonObject &w) : QDialog(parent), w_(w) {
        const DashType *dt = findDashType(w.value("type").toString());
        setWindowTitle(QString("Віджет «%1»").arg(dt ? dt->name : w.value("type").toString()));
        auto *v = new QVBoxLayout(this);
        auto *form = new QFormLayout;
        v->addLayout(form);

        QList<DashField> fields = dt ? dt->fields : QList<DashField>{};
        fields << DashField{"title", "str", "Заголовок (порожньо — типовий)"}
               << DashField{"show_title", "bool", "Показувати заголовок"};
        const QJsonObject dflt = dt ? dt->defaults : QJsonObject();

        for (const auto &f : fields) {
            QJsonValue cur = w.contains(f.key) ? w[f.key]
                                               : (dflt.contains(f.key) ? dflt[f.key]
                                                                       : (f.kind == "bool" ? QJsonValue(true) : QJsonValue("")));
            QWidget *ed = nullptr;
            if (f.kind == "bool") {
                auto *c = new QCheckBox;
                c->setChecked(cur.toBool(true));
                ed = c;
            } else if (f.kind == "int") {
                auto *sp = new QSpinBox;
                sp->setRange(f.minV, f.maxV);
                sp->setValue(cur.toInt(f.minV) ? cur.toInt(f.minV) : f.minV);
                ed = sp;
            } else if (f.kind == "actions") {
                QJsonArray items = cur.isArray() ? cur.toArray() : dflt["items"].toArray();
                ed = buildActionsEditor(items);
            } else {
                ed = new QLineEdit(cur.toString());
            }
            inputs_.append({f.key, f.kind, ed});
            form->addRow(f.label, ed);
        }
        auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        bb->button(QDialogButtonBox::Ok)->setText("Зберегти");
        bb->button(QDialogButtonBox::Cancel)->setText("Скасувати");
        connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
        v->addWidget(bb);
    }

    QJsonObject resultWidget() const {
        QJsonObject w = w_;
        for (const auto &in : inputs_) {
            if (in.kind == "bool") {
                w[in.key] = static_cast<QCheckBox *>(in.w)->isChecked();
            } else if (in.kind == "int") {
                w[in.key] = static_cast<QSpinBox *>(in.w)->value();
            } else if (in.kind == "actions") {
                QSet<QString> chosen;
                for (const auto &p : actChecks_) if (p.second->isChecked()) chosen.insert(p.first);
                QJsonArray items;
                for (const QString &k : actOrder_) if (chosen.contains(k)) items.append(k);
                for (const auto &a : actDefs()) if (chosen.contains(a.first) && !actOrder_.contains(a.first)) items.append(a.first);
                for (const QString &ln : actCustom_->toPlainText().split('\n')) {
                    if (!ln.contains('|')) continue;
                    int idx = ln.indexOf('|');
                    QString lab = ln.left(idx).trimmed(), cmd = ln.mid(idx + 1).trimmed();
                    if (!cmd.isEmpty()) items.append(QJsonObject{{"label", lab.isEmpty() ? QString("Дія") : lab}, {"cmd", cmd}});
                }
                w[in.key] = items;
            } else {
                QString s = static_cast<QLineEdit *>(in.w)->text().trimmed();
                if (!s.isEmpty()) w[in.key] = s;
                else w.remove(in.key);
            }
        }
        return w;
    }

private:
    static const QList<QPair<QString, QString>> &actDefs() {
        static const QList<QPair<QString, QString>> a{
            {"terminal", "Термінал"}, {"files", "Файли"}, {"browser", "Браузер"}, {"settings", "Налаштування"},
            {"screenshot", "Знімок області"}, {"lock", "Блокування"}, {"wallpapers", "Шпалери"},
            {"music", "Пауза / відтворення"}, {"monitor", "Монітор системи (btop)"},
        };
        return a;
    }

    QWidget *buildActionsEditor(const QJsonArray &items) {
        auto *box = new QWidget;
        auto *l = new QVBoxLayout(box);
        l->setContentsMargins(0, 0, 0, 0);
        QStringList customLines;
        for (const auto &v : items) {
            if (v.isString()) actOrder_ << v.toString();
            else if (v.isObject()) {
                QJsonObject o = v.toObject();
                customLines << QString("%1 | %2").arg(o["label"].toString(), o["cmd"].toString());
            }
        }
        for (const auto &a : actDefs()) {
            auto *c = new QCheckBox(a.second);
            c->setChecked(actOrder_.contains(a.first));
            actChecks_.append({a.first, c});
            l->addWidget(c);
        }
        l->addWidget(new QLabel("Свої кнопки — рядок «Назва | команда»:"));
        actCustom_ = new QPlainTextEdit(customLines.join('\n'));
        actCustom_->setFixedHeight(70);
        l->addWidget(actCustom_);
        return box;
    }

    struct In { QString key, kind; QWidget *w; };
    QJsonObject w_;
    QList<In> inputs_;
    QList<QPair<QString, QCheckBox *>> actChecks_;
    QStringList actOrder_;
    QPlainTextEdit *actCustom_ = nullptr;
};

QWidget *buildDashboard(MeguminSettings *s) {
    QVBoxLayout *lay;
    QScrollArea *page = s->pageBase("dashboard", lay);
    s->hero(lay, "dashboard", "Віджети на робочому столі 1: годинник, система, мережа, погода, музика, нотатки, швидкі дії, календар.");

    const QJsonObject cfg = dashLoad();
    auto setOpt = [](const QString &key, const QJsonValue &val) {
        QJsonObject c = dashLoad();
        c[key] = val;
        dashSave(c);
    };

    s->section(lay, "Дашборд");
    lay->addWidget(s->createCard({
        new SettingRow("Увімкнути дашборд",
                       "Віджети на робочому столі 1. Без вікон — видно, з вікнами — ховається і не оновлюється",
                       new MeguminSwitch("dashboard_enabled", cfg.value("enabled").toBool(false), [](const QString &, const QJsonValue &v) {
                           bool on = v.toBool();
                           QJsonObject c = dashLoad();
                           c["enabled"] = on;
                           dashSave(c);
                           const QString bin = hp(".config/SYSui/bin/dashboard");
                           if (on && runQuiet("pgrep", {"-x", "dashboard"}) != 0 && QFile::exists(bin))
                               spawn("hyprctl", {"dispatch", "exec", bin});
                           else if (!on)
                               spawn("pkill", {"-x", "dashboard"});
                       })),
        new SettingRow("Колонки", "",
                       new SegmentedSelector("dash_columns", {{"2", "2"}, {"3", "3"}, {"4", "4"}},
                                             QString::number(cfg.value("columns").toInt(3)),
                                             [setOpt](const QString &, const QJsonValue &v) { setOpt("columns", v.toString().toInt()); })),
        new SettingRow("Розташування", "",
                       new SegmentedSelector("dash_position", {{"left", "Ліворуч"}, {"center", "Центр"}, {"right", "Праворуч"}},
                                             cfg.value("position").toString("center"),
                                             [setOpt](const QString &, const QJsonValue &v) { setOpt("position", v); })),
        new SettingRow("Лише на порожньому столі", "Вимкніть, щоб дашборд лишався під вікнами робочого столу 1",
                       new MeguminSwitch("dash_only_empty", cfg.value("only_empty").toBool(false),
                                         [setOpt](const QString &, const QJsonValue &v) { setOpt("only_empty", v.toBool()); })),
    }));

    s->section(lay, "Віджети");
    auto *holder = new QWidget;
    auto *hl = new QVBoxLayout(holder);
    hl->setContentsMargins(0, 0, 0, 0);
    lay->addWidget(holder);

    auto *curCard = new QPointer<GroupCard>();
    auto rebuild = std::make_shared<std::function<void()>>();
    auto mutate = [rebuild](const std::function<void(QJsonArray &)> &fn) {
        QJsonObject c = dashLoad();
        QJsonArray ws = c["widgets"].toArray();
        fn(ws);
        c["widgets"] = ws;
        dashSave(c);
        (*rebuild)();
    };

    *rebuild = [s, holder, hl, curCard, mutate, rebuild]() {
        if (*curCard) {
            hl->removeWidget(*curCard);
            (*curCard)->deleteLater();
        }
        const QJsonArray ws = dashLoad()["widgets"].toArray();
        QList<SettingRow *> rows;
        auto mkBtn = [](const QString &text, const QString &tip, const std::function<void()> &fn) {
            auto *b = new QPushButton(text);
            b->setToolTip(tip);
            b->setFixedSize(30, 26);
            b->setFlat(true);
            b->setCursor(Qt::PointingHandCursor);
            QObject::connect(b, &QPushButton::clicked, b, fn);
            return b;
        };

        for (int i = 0; i < ws.size(); i++) {
            const QJsonObject w = ws[i].toObject();
            const QString t = w.value("type").toString();
            const DashType *dt = findDashType(t);
            const QString name = dt ? dt->name : t;
            const QString desc = dt ? dt->desc : QString("Невідомий тип");

            auto *ctl = new QWidget;
            auto *cl = new QHBoxLayout(ctl);
            cl->setContentsMargins(0, 0, 0, 0);
            cl->setSpacing(2);

            auto *up = mkBtn("↑", "Вище", [mutate, i] {
                mutate([i](QJsonArray &arr) {
                    QJsonValue item = arr[i];
                    arr.removeAt(i);
                    arr.insert(i - 1, item);
                });
            });
            auto *dn = mkBtn("↓", "Нижче", [mutate, i] {
                mutate([i](QJsonArray &arr) {
                    QJsonValue item = arr[i];
                    arr.removeAt(i);
                    arr.insert(i + 1, item);
                });
            });
            up->setEnabled(i > 0);
            dn->setEnabled(i < ws.size() - 1);
            cl->addWidget(up);
            cl->addWidget(dn);
            if (dt) {
                cl->addWidget(mkBtn("⚙", "Налаштувати", [s, rebuild, i] {
                    QJsonObject c = dashLoad();
                    QJsonArray arr = c["widgets"].toArray();
                    DashWidgetDialog dlg(s, arr[i].toObject());
                    if (dlg.exec() == QDialog::Accepted) {
                        arr[i] = dlg.resultWidget();
                        c["widgets"] = arr;
                        dashSave(c);
                        (*rebuild)();
                    }
                }));
            }
            cl->addWidget(mkBtn("✕", "Видалити", [mutate, i] {
                mutate([i](QJsonArray &arr) { arr.removeAt(i); });
            }));
            auto *sw = new MeguminSwitch(QString("dash_w%1").arg(i), w.value("enabled").toBool(true),
                                         [mutate, i](const QString &, const QJsonValue &v) {
                                             mutate([i, v](QJsonArray &arr) {
                                                 QJsonObject obj = arr[i].toObject();
                                                 obj["enabled"] = v.toBool();
                                                 arr[i] = obj;
                                             });
                                         });
            cl->addSpacing(6);
            cl->addWidget(sw);
            QString title = w.value("title").toString().isEmpty() ? name : w.value("title").toString();
            rows.append(new SettingRow(QString("%1. %2").arg(i + 1).arg(title), desc, ctl));
        }

        auto *addBtn = new QPushButton("Додати віджет  ▾");
        addBtn->setCursor(Qt::PointingHandCursor);
        auto *menu = new QMenu(addBtn);
        for (const auto &dt : dashTypes()) {
            menu->addAction(dt.name, [mutate, dt] {
                mutate([dt](QJsonArray &arr) {
                    QJsonObject o = dt.defaults;
                    o["type"] = dt.id;
                    arr.append(o);
                });
            });
        }
        addBtn->setMenu(menu);
        rows.append(new SettingRow("Додати віджет", "Віджети розкладаються по колонках у цьому порядку", addBtn));
        *curCard = new GroupCard(rows);
        hl->addWidget(*curCard);
    };
    QObject::connect(holder, &QObject::destroyed, [curCard] { delete curCard; });
    (*rebuild)();

    lay->addWidget(s->createCard({
        new SettingRow("Перезапустити дашборд", "Якщо віджети «завмерли»", nullptr, [] {
            const QString cfgPath = hp(".config/megumin-os/dashboard.json");
            const QString bin = hp(".config/SYSui/bin/dashboard");
            spawnShell(QString("pkill -x dashboard; sleep 0.4; grep -q '\"enabled\": *false' '%1' || hyprctl dispatch exec '%2'")
                           .arg(cfgPath, bin));
        }),
    }));
    return page;
}

// ======================= 7. Продуктивність / Батарея =======================
class StatTile : public QWidget {
public:
    explicit StatTile(const QString &title, QWidget *parent = nullptr)
        : QWidget(parent), title_(title) {
        setMinimumSize(130, 78);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }

    void set(const QString &value, const QString &sub, const QString &color) {
        value_ = value;
        sub_ = sub;
        color_ = color;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QRectF rr = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        p.setPen(QPen(T.card_border, 1));
        p.setBrush(T.card);
        p.drawRoundedRect(rr, 14, 14);

        QFont f = uiFont(11, QFont::DemiBold);
        p.setFont(f);
        p.setPen(T.text2);
        p.drawText(QRectF(14, 10, width() - 28, 16), Qt::AlignLeft | Qt::AlignVCenter, title_.toUpper());

        f = uiFont(24, QFont::Bold);
        p.setFont(f);
        p.setPen(value_ != "—" ? QColor(color_) : T.text2);
        p.drawText(QRectF(14, 27, width() - 28, 30), Qt::AlignLeft | Qt::AlignVCenter, value_);

        if (!sub_.isEmpty()) {
            p.setFont(uiFont(10));
            p.setPen(T.text2);
            p.drawText(QRectF(14, 55, width() - 28, 14), Qt::AlignLeft | Qt::AlignVCenter, sub_);
        }
    }

private:
    QString title_, value_ = "—", sub_, color_ = "#8e8e93";
};

class FanCurveWidget : public QWidget {
public:
    static constexpr int T_MIN = 30;
    static constexpr int T_MAX = 100;

    explicit FanCurveWidget(std::function<void()> onChange, QWidget *parent = nullptr)
        : QWidget(parent), onChange_(std::move(onChange)), pts_(load_fan_curve()) {
        setMinimumHeight(230);
        setMouseTracking(true);
        saveTimer_ = new QTimer(this);
        saveTimer_->setSingleShot(true);
        saveTimer_->setInterval(350);
        connect(saveTimer_, &QTimer::timeout, this, [this] {
            save_fan_curve(pts_);
            if (onChange_) onChange_();
        });
    }

    void setLive(int temp, int rpm) {
        live_ = {temp, rpm};
        hasLive_ = true;
        update();
    }

    void reset() {
        pts_ = FAN_CURVE_DEFAULT;
        update();
        saveTimer_->start();
    }

protected:
    void mousePressEvent(QMouseEvent *e) override {
        drag_ = nearest(e->position());
        if (drag_ < 0 && plot().contains(e->position()) && e->button() == Qt::LeftButton) {
            auto [t, v] = fromPx(e->position());
            if (pts_.size() < 8) {
                int nt = int(std::round(t));
                int nv = int(std::round(qBound(0.0, v, 100.0)));
                pts_.append({nt, nv});
                std::sort(pts_.begin(), pts_.end());
                for (int i = 0; i < pts_.size(); i++) {
                    if (pts_[i].first == nt && pts_[i].second == nv) { drag_ = i; break; }
                }
                saveTimer_->start();
            }
        } else if (drag_ >= 0 && e->button() == Qt::RightButton && pts_.size() > 2) {
            pts_.removeAt(drag_);
            drag_ = -1;
            saveTimer_->start();
        }
        update();
        e->accept();
    }

    void mouseMoveEvent(QMouseEvent *e) override {
        if (drag_ >= 0) {
            auto [t, v] = fromPx(e->position());
            int lo = drag_ > 0 ? pts_[drag_ - 1].first + 2 : T_MIN;
            int hi = drag_ < pts_.size() - 1 ? pts_[drag_ + 1].first - 2 : T_MAX;
            pts_[drag_] = {int(std::round(qBound(double(lo), t, double(hi)))),
                           int(std::round(qBound(0.0, v, 100.0)))};
            saveTimer_->start();
        } else {
            int h = nearest(e->position());
            if (h != hover_) {
                hover_ = h;
                setCursor(QCursor(h >= 0 ? Qt::OpenHandCursor : Qt::CrossCursor));
            }
        }
        update();
    }

    void mouseReleaseEvent(QMouseEvent *) override {
        drag_ = -1;
        update();
    }

    void leaveEvent(QEvent *) override {
        hover_ = -1;
        update();
    }

    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r = plot();
        const QColor acc = accent();
        p.setFont(uiFont(10));

        for (int i = 0; i < FAN_BANDS.size(); i++) {
            const auto &b = FAN_BANDS[i];
            double top = toPx(0, b.hi).y(), bot = toPx(0, b.lo).y();
            p.fillRect(QRectF(r.left(), top, r.width(), bot - top), tint(acc, 10 + i * 9));
            p.setPen(T.text2);
            p.drawText(QRectF(0, top, r.left() - 8, bot - top), Qt::AlignRight | Qt::AlignVCenter, b.name);
        }

        QColor grid = tint(T.text2, 40);
        p.setPen(QPen(grid, 1, Qt::DotLine));
        for (int t = T_MIN; t <= T_MAX; t += 10) {
            double x = toPx(t, 0).x();
            p.drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
        }
        for (int v : {25, 50, 75}) {
            double y = toPx(0, v).y();
            p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
        }
        p.setPen(QPen(grid, 1));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(r, 6, 6);

        p.setPen(T.text2);
        for (int t = T_MIN; t <= T_MAX; t += 10) {
            double x = toPx(t, 0).x();
            p.drawText(QRectF(x - 20, r.bottom() + 4, 40, 14), Qt::AlignCenter, QString("%1°").arg(t));
        }
        p.drawText(QRectF(r.left(), r.bottom() + 16, r.width(), 14), Qt::AlignCenter, "Температура CPU");

        QPainterPath path(toPx(T_MIN, pts_[0].second));
        for (const auto &pt : pts_) path.lineTo(toPx(pt.first, pt.second));
        path.lineTo(toPx(T_MAX, pts_.last().second));
        QPainterPath fill(path);
        fill.lineTo(r.bottomRight());
        fill.lineTo(r.bottomLeft());
        fill.closeSubpath();
        QLinearGradient g(r.topLeft(), r.bottomLeft());
        g.setColorAt(0, tint(acc, 70));
        g.setColorAt(1, tint(acc, 0));
        p.fillPath(fill, QBrush(g));
        QPen pen(acc, 2.4);
        pen.setJoinStyle(Qt::RoundJoin);
        pen.setCapStyle(Qt::RoundCap);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);

        for (int i = 0; i < pts_.size(); i++) {
            QPointF c = toPx(pts_[i].first, pts_[i].second);
            double rad = (i == drag_ || i == hover_) ? 7.0 : 5.5;
            p.setPen(QPen(Qt::white, 2));
            p.setBrush(acc);
            p.drawEllipse(c, rad, rad);
            if (i == drag_ || i == hover_) {
                p.setPen(T.text);
                QString band = "Макс";
                for (const auto &b : FAN_BANDS) {
                    if (pts_[i].second < b.hi || b.hi == 100) { band = b.name; break; }
                }
                QString lbl = QString("%1°C · %2% · %3").arg(pts_[i].first).arg(pts_[i].second).arg(band);
                p.drawText(QRectF(c.x() - 80, c.y() - 26, 160, 14), Qt::AlignCenter, lbl);
            }
        }

        if (hasLive_) {
            int t = live_.first, rpm = live_.second;
            int tt = qBound(T_MIN, t, T_MAX);
            QPointF c = toPx(tt, valueAt(tt));
            QColor lc("#ff9f0a");
            p.setPen(QPen(lc, 1, Qt::DashLine));
            p.drawLine(QPointF(c.x(), r.top()), QPointF(c.x(), r.bottom()));
            p.setPen(QPen(Qt::white, 2));
            p.setBrush(lc);
            p.drawEllipse(c, 5, 5);
            p.setPen(lc);
            QString lbl = QString("зараз %1°C · %2").arg(t).arg(rpm ? QString("%1 об/хв").arg(rpm) : QString("кулер стоїть"));
            double x = c.x() < r.center().x() ? c.x() + 8 : c.x() - 168;
            p.drawText(QRectF(x, r.top() + 4, 160, 14),
                       (c.x() < r.center().x() ? Qt::AlignLeft : Qt::AlignRight) | Qt::AlignVCenter, lbl);
        }
    }

private:
    QRectF plot() const { return QRectF(64, 12, width() - 64 - 14, height() - 12 - 30); }
    QPointF toPx(double t, double v) const {
        QRectF r = plot();
        return QPointF(r.left() + (t - T_MIN) / (T_MAX - T_MIN) * r.width(), r.bottom() - v / 100.0 * r.height());
    }
    QPair<double, double> fromPx(const QPointF &pos) const {
        QRectF r = plot();
        return {T_MIN + (pos.x() - r.left()) / r.width() * (T_MAX - T_MIN),
                (r.bottom() - pos.y()) / r.height() * 100.0};
    }
    double valueAt(double t) const {
        if (pts_.isEmpty()) return 0;
        if (t <= pts_.first().first) return pts_.first().second;
        if (t >= pts_.last().first) return pts_.last().second;
        for (int i = 0; i + 1 < pts_.size(); i++) {
            if (t <= pts_[i + 1].first) {
                return pts_[i].second + (pts_[i + 1].second - pts_[i].second) * (t - pts_[i].first)
                                            / qMax(1, pts_[i + 1].first - pts_[i].first);
            }
        }
        return pts_.last().second;
    }
    int nearest(const QPointF &pos) const {
        int best = -1;
        double bd = 14.0;
        for (int i = 0; i < pts_.size(); i++) {
            double d = (toPx(pts_[i].first, pts_[i].second) - pos).manhattanLength();
            if (d < bd) { bd = d; best = i; }
        }
        return best;
    }

    std::function<void()> onChange_;
    QList<QPair<int, int>> pts_;
    QTimer *saveTimer_;
    int drag_ = -1, hover_ = -1;
    QPair<int, int> live_{0, 0};
    bool hasLive_ = false;
};

QString batterySummary() {
    const QDir ps("/sys/class/power_supply");
    for (const QString &d : ps.entryList({"BAT*"}, QDir::Dirs | QDir::NoDotAndDotDot)) {
        QString cap = readText(ps.filePath(d) + "/capacity").trimmed();
        QString st = readText(ps.filePath(d) + "/status").trimmed();
        if (!cap.isEmpty()) {
            QString stUa = "від мережі";
            if (st == "Charging") stUa = "заряджається";
            else if (st == "Discharging") stUa = "від батареї";
            else if (st == "Full") stUa = "заряджена";
            return QString("Заряд %1% · %2").arg(cap, stUa);
        }
    }
    return {};
}

QWidget *buildPower(MeguminSettings *s) {
    QVBoxLayout *lay;
    QScrollArea *page = s->pageBase("power", lay);
    QString bat = batterySummary();
    s->hero(lay, "power", bat.isEmpty() ? QString("Температури, кулери та режим живлення.") : bat);
    if (s->building >= 0)
        s->pageWords[s->building] << "батарея" << "температура" << "кулер" << "вентилятор" << "продуктивність" << "сенсори";

    auto *tiles = new QWidget;
    auto *tl = new QHBoxLayout(tiles);
    tl->setContentsMargins(0, 0, 0, 0);
    tl->setSpacing(10);
    auto *tileCpu = new StatTile("Процесор");
    auto *tileGpu = new StatTile("Відеокарта");
    auto *tileFan = new StatTile("Кулер");
    auto *tileNvme = new StatTile("Диск NVMe");
    for (auto *t : {tileCpu, tileGpu, tileFan, tileNvme}) tl->addWidget(t);
    lay->addWidget(tiles);

    s->section(lay, "Живлення");
    lay->addWidget(s->createCard({
        new SettingRow("Режим живлення", "Економ — довше від батареї, Макс — для ігор",
                       new PowerProfileSelector(s->value("power_profile", "balanced").toString(), s->saver())),
        new SettingRow("Споживання енергії", "Що з'їдає батарею (btop)", nullptr, [s] { s->launchApp("kitty -e btop"); }),
    }));

    s->section(lay, "Економія та оптимізація");
    lay->addWidget(s->createCard({
        new SettingRow("Запечений блюр на весь екран",
                       "Поки вікно на весь екран, відео-шпалери на паузі — розмиття не перераховується і майже нічого не коштує, "
                       "а після виходу перехід непомітний",
                       s->sw("eco_fs_blur", true)),
        new SettingRow("Запечений блюр віджетів",
                       "Віджети (годинник, док, runner…) малюють розмиті шпалери самі, коли на столі немає вікон. "
                       "Вимкни — повернеться звичайне живе розмиття Hyprland",
                       s->sw("baked_blur", true)),
    }));

    s->section(lay, "Кулер");
    FanStatus fs = fan_status();
    s->settings["fan_mode"] = fs.mode;   // правда — у mgos-fan, не в settings.json
    auto *fanSel = new SegmentedSelector("fan_mode",
                                         {{"auto", "Авто"}, {"quiet", "Тихий"}, {"balanced", "Баланс"},
                                          {"performance", "Макс"}, {"curve", "Крива"}},
                                         fs.mode, s->saver());
    auto *fanRow = new SettingRow("Режим кулера", "Зараз: …", fanSel);
    QList<SettingRow *> fanRows{fanRow};
    if (fs.writable != "1" || fs.split != "1") {
        fanRows.append(new SettingRow("Дозволити керування кулером",
                                      "Один раз потрібен пароль: права на профіль прошивки кулера",
                                      new LinkButton("Дозволити", [s] {
                                          QString cmd = QString("echo 'mgOS: дозволяю керування кулером (потрібен пароль один раз)'; "
                                                                "sudo %1 install && echo '✓ Готово' || echo '✗ Не вдалося'; sleep 1.2")
                                                            .arg(MGOS_FAN);
                                          spawn("kitty", {"--class", "mgos-recovery", "-e", "bash", "-c", cmd});
                                          auto poll = std::make_shared<std::function<void(int)>>();
                                          *poll = [s, poll](int n) {
                                              FanStatus st = fan_status();
                                              if (st.writable == "1" && st.split == "1") {
                                                  spawn(MGOS_FAN, {"set", s->value("fan_mode", "auto").toString()});
                                                  s->rebuildPage("power");
                                              } else if (n < 40) {
                                                  QTimer::singleShot(1500, s, [poll, n] { (*poll)(n + 1); });
                                              }
                                          };
                                          QTimer::singleShot(3000, s, [poll] { (*poll)(0); });
                                      })));
    }
    lay->addWidget(s->createCard(fanRows));

    auto *fanCurveCard = new QWidget;
    auto *cl = new QVBoxLayout(fanCurveCard);
    cl->setContentsMargins(0, 0, 0, 0);
    cl->setSpacing(6);
    auto *fanCurve = new FanCurveWidget([s] {
        if (s->value("fan_mode").toString() == "curve") spawn(MGOS_FAN, {"set", "curve"});
    });
    auto *hint = new QLabel("Тягніть точки: при якій температурі які оберти. Клік по порожньому місцю — нова точка, правий клік — прибрати. "
                            "Прошивка Samsung вміє лише 4 рівні, тому реальні оберти змінюються сходинками за смугами.");
    hint->setProperty("role", "desc");
    hint->setWordWrap(true);
    auto *box = new QWidget;
    auto *bl = new QVBoxLayout(box);
    bl->setContentsMargins(14, 12, 14, 10);
    bl->setSpacing(6);
    bl->addWidget(fanCurve);
    bl->addWidget(hint);
    auto *rl2 = new QHBoxLayout;
    rl2->addStretch();
    rl2->addWidget(new LinkButton("За замовчуванням", [fanCurve] { fanCurve->reset(); }));
    bl->addLayout(rl2);
    cl->addWidget(new GroupCard(box));
    lay->addWidget(fanCurveCard);
    fanCurveCard->setVisible(fs.mode == "curve");

    auto once = std::make_shared<bool>(false);
    auto refreshFan = [s, fanRow, tileCpu, tileGpu, tileFan, tileNvme, fanCurve, once]() {
        if (*once && !(fanRow->isVisible() && s->isVisible())) return;
        *once = true;
        FanStatus st = fan_status();
        int rpm = st.rpm.toInt();
        QString spin = rpm ? QString("%1 об/хв").arg(rpm) : QString("зупинений");
        static const QMap<QString, QString> names{
            {"low-power", "економ"}, {"quiet", "тихий"}, {"balanced", "баланс"}, {"performance", "макс"},
        };
        QString prof = names.value(st.profile, st.profile.isEmpty() ? QString("?") : st.profile);
        fanRow->setDescription(QString("Зараз: %1 · CPU %2°C · крива прошивки «%3»")
                                   .arg(spin, st.temp.isEmpty() ? QString("?") : st.temp, prof));

        int cpu = st.temp.toInt();
        int gpu = 0, nvme = 0;
        for (const auto &p : st.sensors) {
            if (p.first == "GPU") gpu = p.second;
            else if (p.first == "NVMe") nvme = p.second;
        }
        tileCpu->set(cpu ? QString("%1°C").arg(cpu) : "—", "", temp_color(cpu));
        tileGpu->set(gpu ? QString("%1°C").arg(gpu) : "—", "", temp_color(gpu));
        tileFan->set(rpm ? QString::number(rpm) : "стоїть", rpm ? "об/хв" : "", ACCENT);
        QString nvCol = nvme < 55 ? "#30d158" : (nvme < 70 ? "#ff9f0a" : "#ff453a");
        tileNvme->set(nvme ? QString("%1°C").arg(nvme) : "—", "", nvCol);
        fanCurve->setLive(cpu, rpm);
    };
    refreshFan();

    auto *fanTimer = new QTimer(page);
    fanTimer->setInterval(2000);
    QObject::connect(fanTimer, &QTimer::timeout, page, refreshFan);
    fanTimer->start();

    QObject::connect(s, &MeguminSettings::settingChanged, page, [s, fanCurveCard, refreshFan](const QString &k, const QJsonValue &v) {
        if (k == "fan_mode") {
            fanCurveCard->setVisible(v.toString() == "curve");
            QTimer::singleShot(600, s, refreshFan);
        }
    });
    return page;
}

// ======================= 8. Система =======================
QWidget *buildSystem(MeguminSettings *s) {
    QVBoxLayout *lay;
    QScrollArea *page = s->pageBase("system", lay);
    s->hero(lay, "system", "Оновлення, моніторинг і перезапуск оболонки mgOS.");

    lay->addWidget(s->createCard({
        new SettingRow("Про систему", "Залізо, версія mgOS", nullptr,
                       [s] { s->launchApp(QString("echo show | socat - UNIX-CLIENT:%1").arg(hp(".config/SYSui/about.sock"))); }),
        new SettingRow("Оновлення", "Пакети системи (yay)", nullptr, [s] { s->launchApp("kitty -e yay"); }),
        new SettingRow("Монітор ресурсів", "btop", nullptr, [s] { s->launchApp("kitty -e btop"); }),
    }));

    s->section(lay, "Оболонка");
    lay->addWidget(s->createCard({
        new SettingRow("Перезапустити Ignis", "Підняти оболонку після збою", nullptr,
                       [s] { s->launchApp("ignis quit; sleep 0.6; hyprctl dispatch exec 'ignis init'"); }),
        new SettingRow("Перезапустити модулі SYSui", "Топбар, док, Control Center та OSD", nullptr,
                       [s] { s->launchApp("bash ~/.config/SYSui/scripts/restart_all.sh"); }),
    }));

    s->section(lay, "Відновлення");
    lay->addWidget(s->createCard({
        new SettingRow("Відновити систему",
                       "Свіжий інсталятор mgOS із GitHub: повернути конфіги, панелі й тему або перевстановити",
                       new LinkButton("Відкрити інсталятор",
                                      [s] { s->launchApp("kitty --class mgos-recovery -e ~/.local/bin/mgos-recovery"); })),
        new SettingRow("Локальний інсталятор",
                       "Копія, з якої систему було встановлено (~/.local/share/mgos/installer)",
                       new LinkButton("Відкрити", [s] { s->launchLocalInstaller(); })),
    }));
    devMonSection(s, lay);
    return page;
}

// ======================= 9. Системні звуки =======================
void applySounds(MeguminSettings *s) {
    bool on = s->value("sounds_enabled", true).toBool(true);
    QString th = s->value("sound_theme", "mgos").toString();
    if (th.isEmpty()) th = "mgos";
    bool inp = s->value("sounds_input", false).toBool(false);
    spawn("gsettings", {"set", "org.gnome.desktop.sound", "event-sounds", on ? "true" : "false"});
    spawn("gsettings", {"set", "org.gnome.desktop.sound", "theme-name", th});
    spawn("gsettings", {"set", "org.gnome.desktop.sound", "input-feedback-sounds", (on && inp) ? "true" : "false"});
    set_gtk_ini("gtk-enable-event-sounds", on ? "1" : "0");
    set_gtk_ini("gtk-sound-theme-name", th);
}

QWidget *buildSounds(MeguminSettings *s) {
    QVBoxLayout *lay;
    QScrollArea *page = s->pageBase("sounds", lay);
    s->hero(lay, "sounds", "Звуки сповіщень, зарядки, гучності та знімків екрана. Тема mgOS — м'які «скляні» тони.");

    auto g = [s](const QString &k) { return s->value(k, SOUND_DEFAULTS.value(k)); };
    NamePairs themes = list_sound_themes();
    if (themes.isEmpty()) themes.append(QPair<QString, QString>{"mgos", "mgOS"});

    SegOptions evOpts;
    for (const auto &ev : SOUND_EVENTS) evOpts.append(QPair<QString, QString>{ev.id, ev.title});

    lay->addWidget(s->createCard({
        new SettingRow("Системні звуки", "Увімкнено за замовчуванням",
                       new MeguminSwitch("sounds_enabled", g("sounds_enabled").toBool(true), s->saver())),
        new SettingRow("Гучність системних звуків", "Окремо від гучності музики й відео",
                       new MeguminSlider("sounds_volume", g("sounds_volume").toInt(70), 0, 100, "%", s->saver(), {{}, 0, 200, {}})),
        new SettingRow("Звукова тема", "Застосунки GTK і Firefox теж її використовують",
                       new MacPopup("sound_theme", themes, g("sound_theme").toString("mgos"), s->saver(), 220)),
        new SettingRow("Звук натискань у меню", "Клацання кнопок у застосунках GTK", s->sw("sounds_input", false)),
        new SettingRow("Звук підключення Bluetooth", "Коли Bluetooth-пристрій підключається чи відключається", s->sw("bt_sound", true)),
        new SettingRow("Звук підключення Bluetooth: вибір", "Що грати при підключенні",
                       new MacPopup("bt_sound_connect", evOpts, s->value("bt_sound_connect", "bt-c2").toString(), s->saver(), 220)),
        new SettingRow("Звук відключення Bluetooth: вибір", "Що грати при відключенні",
                       new MacPopup("bt_sound_disconnect", evOpts, s->value("bt_sound_disconnect", "bt-d2").toString(), s->saver(), 220)),
        new SettingRow("Вібрація", "У цьому ноутбуці й у Magic Mouse немає вібромотора — вмикати нічого"),
    }));

    s->section(lay, "Звуки подій");
    QSet<QString> off;
    for (const auto &v : s->value("sounds_off", QJsonArray()).toArray()) off.insert(v.toString());

    auto toggleEvent = [s](const QString &key, const QJsonValue &val) {
        QString ev = key.mid(4);
        QStringList list;
        for (const auto &v : s->value("sounds_off", QJsonArray()).toArray()) list << v.toString();
        list.removeAll(ev);
        if (!val.toBool()) list << ev;
        list.sort();
        s->saveSetting("sounds_off", QJsonArray::fromStringList(list));
    };

    QList<SettingRow *> rows;
    for (const auto &ev : SOUND_EVENTS) {
        auto *box = new QWidget;
        auto *bl = new QHBoxLayout(box);
        bl->setContentsMargins(0, 0, 0, 0);
        bl->setSpacing(12);
        QString id = ev.id;
        bl->addWidget(new LinkButton("▶  Прослухати", [id] { spawn(hp(".local/bin/mgos-sound"), {id, "--force"}); }));
        bl->addWidget(new MeguminSwitch("snd:" + id, !off.contains(id), toggleEvent));
        rows.append(new SettingRow(ev.title, ev.desc, box));
    }
    lay->addWidget(s->createCard(rows));

    lay->addWidget(s->createCard({
        new SettingRow("Скинути звуки", "Тема mgOS, гучність 70%, усі події увімкнено",
                       new LinkButton("За замовчуванням", [s] {
                           for (auto it = SOUND_DEFAULTS.begin(); it != SOUND_DEFAULTS.end(); ++it)
                               s->saveSetting(it.key(), it.value());
                           s->saveSetting("sounds_off", QJsonArray());
                           s->rebuildPage("sounds");
                       })),
    }));

    QObject::connect(s, &MeguminSettings::settingChanged, page, [s](const QString &k, const QJsonValue &) {
        if (k == "sounds_enabled" || k == "sound_theme" || k == "sounds_volume" || k == "sounds_input")
            applySounds(s);
    });
    return page;
}

}   // namespace

MG_REGISTER_PAGE("login", buildLogin);
MG_REGISTER_PAGE("dock", buildDock);
MG_REGISTER_PAGE("osd", buildOsd);
MG_REGISTER_PAGE("kiosk", buildKiosk);
MG_REGISTER_PAGE("panels", buildPanels);
MG_REGISTER_PAGE("dashboard", buildDashboard);
MG_REGISTER_PAGE("power", buildPower);
MG_REGISTER_PAGE("system", buildSystem);
MG_REGISTER_PAGE("sounds", buildSounds);
