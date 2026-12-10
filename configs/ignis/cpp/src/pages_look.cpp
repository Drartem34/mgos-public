// Порт mgset/pages_look.py: appearance, wallpapers, pixelwp, asciiwp, display, sound, look.
#include "core.h"
#include "pickers.h"
#include "previews_look.h"
#include "wallpapers.h"
#include "backend.h"
#include <QListView>
#include <QPointer>
#include <QThreadPool>
#include <QGuiApplication>
#include <atomic>
#include <thread>
#include <cmath>

namespace {

struct LookState {
    QString current;                          // поточні шпалери (шлях | "pixel:id")
    QString filter = "all";
    QPointer<QListView> list;
    QPointer<WallGridModel> model;
    QPointer<QLabel> empty;
    QMap<QString, QPointer<PixelPreviewCard>> pixel, ascii;
    QMap<QString, QPointer<QWidget>> blur;
    QPointer<IconPreview> iconPreview;
    QPointer<MacPopup> iconPopup, cursorPopup;
} L;

const QString PIXEL_BIN = hp(".config/SYSui/bin/pixel_wallpaper");
const QString ASCII_DIR = hp(".local/share/mgos/ascii_walls");
const QString ASCII_GEN = hp(".local/share/mgos/recovery/scripts/ascii_wall.py");
struct AsciiWall { QString id, name, src; };
const QList<AsciiWall> ASCII_WALLS = {{"yae-miko", "Yae Miko · сакура", "yae-miko-sakura-cherry-blossoms-genshin-impact-moewalls-com.mp4"}};

void addWords(MeguminSettings *s, const QStringList &w) { if (s->building >= 0) s->pageWords[s->building] << w; }

// Перемикач з тим самим ключем на іншій сторінці (або змінений ззовні) — тримаємо синхронним
void syncSwitch(MeguminSettings *s, MeguminSwitch *w) {
    QObject::connect(s, &MeguminSettings::settingChanged, w, [w](const QString &k, const QJsonValue &v) {
        if (k == w->key && w->isChecked() != v.toBool()) w->setChecked(v.toBool());
    });
}

void clearActive() {
    for (auto &c : L.pixel) if (c) { c->active = false; c->update(); }
    for (auto &c : L.ascii) if (c) { c->active = false; c->update(); }
}

// Перебудова сторінки на місці (ceo: rebuild_page) — чистимо пошуковий індекс, щоб не лишалось привидів
void rebuildPage(MeguminSettings *s, const QString &pid) {
    int i = pageIndex(pid);
    if (i < 0 || !pageRegistry().contains(pid)) return;
    QWidget *old = s->pages->widget(i);
    for (int k = s->allRows.size() - 1; k >= 0; k--) if (old->isAncestorOf(s->allRows[k])) s->allRows.removeAt(k);
    for (int k = s->searchIndex.size() - 1; k >= 0; k--) if (s->searchIndex[k].page == i) s->searchIndex.removeAt(k);
    s->building = i;
    s->pageWords[i] = QStringList{PAGES[i].title.toLower()};
    QWidget *nw = pageRegistry()[pid](s);
    s->building = -1;
    s->pages->insertWidget(i, nw);
    s->pages->removeWidget(old);
    old->deleteLater();
    s->pages->setCurrentIndex(i);
}

}   // namespace

// ======================= Вигляд =======================
static QWidget *buildAppearance(MeguminSettings *s) {
    QVBoxLayout *lay; QScrollArea *page = s->pageBase("appearance", lay);
    s->hero(lay, "appearance", "Тема системи, колір акценту, ефекти вікон.");
    auto *ap = new AppearancePicker(s->value("dark_theme", true).toBool(), s->saver());
    QObject::connect(s, &MeguminSettings::settingChanged, ap, [ap](const QString &k, const QJsonValue &v) { if (k == "dark_theme") ap->setDark(v.toBool()); });
    lay->addWidget(s->createCard({
        new SettingRow("Вигляд", "Світле чи темне оформлення всієї системи", ap),
        new SettingRow("Колір акценту", "Перший кружечок — колір із шпалер (pywal)", new AccentPicker(s)),
    }));
    s->section(lay, "Ефекти");
    lay->addWidget(s->createCard({
        new SettingRow("Розмиття і тіні вікон", "Скляні ефекти Hyprland", s->sw("hyprland_blur", true)),
        new SettingRow("Живі анімації", "Пружинні наведення, поява панелей SYSui", s->sw("animations", true)),
        new SettingRow("Стиль піксельних шапок", "Анімація у вікні «Про систему» і в блоці годинника",
                       new MacPopup("pixel_style", PIXEL_STYLES, s->value("pixel_style", "waves").toString(), s->saver(), 200)),
    }));
    s->section(lay, "Розмиття — детально");
    L.blur.clear();
    QList<SettingRow *> rows;
    for (const BlurSpec &b : BLUR_SPEC) {
        double mul = b.mul;
        SliderOpts o; o.width = 200;
        o.fmt = [mul](int v) -> QString {
            if (mul == 1) return QString::number(v);
            if (mul < 0.01) { QString r = QString::number(v * mul, 'f', 2); if (r.contains('.')) { while (r.endsWith('0')) r.chop(1); if (r.endsWith('.')) r.chop(1); } return r; }
            return QString::number(v) + "%";
        };
        auto *w = new MeguminSlider(b.key, int(s->value(b.key, BLUR_DEFAULTS.value(b.key)).toDouble()), b.lo, b.hi, "", s->saver(), o);
        L.blur[b.key] = w;
        rows << new SettingRow(b.title, b.desc, w);
    }
    for (const BlurBool &b : BLUR_BOOL) {
        auto *w = s->sw(b.key, b.def);
        L.blur[b.key] = w;
        rows << new SettingRow(b.title, b.desc, w);
    }
    rows << new SettingRow("Скинути розмиття", "Повернути налаштування mgOS за замовчуванням", new LinkButton("За замовчуванням", [s] {
        for (auto it = BLUR_DEFAULTS.begin(); it != BLUR_DEFAULTS.end(); ++it) {
            const QString k = it.key(); const QJsonValue d = it.value();
            s->settings[k] = d;
            QWidget *w = L.blur.value(k);
            if (auto *sl = qobject_cast<MeguminSlider *>(w)) sl->slider->setValue(int(d.toDouble()));   // підпис оновлюється сам
            else if (auto *sw = qobject_cast<MeguminSwitch *>(w)) sw->setChecked(d.toBool());
            s->saveSetting(k, d);
        }
    }));
    lay->addWidget(s->createCard(rows));
    s->section(lay, "Обліковий запис");
    lay->addWidget(s->createCard({new SettingRow("Аватарка екрана входу", "Фото в SDDM і в цьому вікні", nullptr, [s] { setSddmAvatar(s); })}));
    return page;
}
MG_REGISTER_PAGE("appearance", buildAppearance);

// ======================= Шпалери =======================
static constexpr int CH_MIN = 140;
struct ResizeHook : QObject {   // без Q_OBJECT: лише eventFilter
    using QObject::QObject;
    std::function<void()> f;
    bool eventFilter(QObject *, QEvent *e) override { if (e->type() == QEvent::Resize && f) f(); return false; }
};
static void fitWallList() {
    if (!L.list || !L.model) return;
    int cols = qMax(1, L.list->viewport()->width() / WallpaperDelegate::CW);
    int rows = (L.model->rowCount() + cols - 1) / cols;
    int h = qMax(CH_MIN, rows * WallpaperDelegate::CH + 8);
    if (L.list->height() != h) { L.list->setMinimumHeight(h); L.list->setMaximumHeight(h); }
}

static void loadWallpapers(MeguminSettings *s, const QString &category) {
    L.filter = category;
    if (!L.model) return;
    L.current = wp_read_current();
    QString dir = hp("Pictures/wallpapers");
    QStringList filtered;
    static const QStringList img{"png", "jpg", "jpeg", "webp"}, vid{"mp4", "webm", "gif"};
    for (const QFileInfo &fi : QDir(dir).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase)) {
        bool isDir = fi.isDir();
        QString ext = isDir ? QString() : fi.suffix().toLower();
        if (!isDir && !img.contains(ext) && !vid.contains(ext)) continue;
        if (category == "all" || (category == "dynamic" && isDir) || (category == "videos" && vid.contains(ext)) || (category == "images" && img.contains(ext)))
            filtered << fi.absoluteFilePath();
    }
    L.model->updateItems(filtered);
    fitWallList();
    if (L.empty) {   // виправлення: порожня/відсутня тека раніше давала порожню порожнечу без пояснень
        L.empty->setText(!QFileInfo(dir).isDir() ? "Теки ~/Pictures/wallpapers немає — покладіть туди картинки чи відео"
                         : "У цій категорії нічого немає");
        L.empty->setVisible(filtered.isEmpty());
    }
    Q_UNUSED(s);
}

static void onWallpaperSelected(MeguminSettings *s, const QModelIndex &idx) {
    if (!idx.isValid() || !L.model) return;
    QString path = L.model->items[idx.row()];
    L.current = path;
    clearActive();
    if (L.list) L.list->viewport()->update();
    bool a4k = s->value("wp_anime4k", false).toBool();
    std::thread([path, a4k] { wp_apply_file(path, a4k); }).detach();   // у фоні: ffmpeg/wal не фрізять UI
}

static QWidget *buildWallpapers(MeguminSettings *s) {
    QVBoxLayout *lay; QScrollArea *page = s->pageBase("wallpapers", lay);
    s->hero(lay, "wallpapers", "Картинки, відео та динамічні шпалери, що змінюються протягом дня.");
    auto *pauseSw = s->sw("wp_pause_covered", true);
    syncSwitch(s, pauseSw);
    lay->addWidget(s->createCard({
        new SettingRow("Пауза відео-шпалер", "Коли відкрите вікно на весь екран", s->sw("video_optimization")),
        new SettingRow("Пауза під вікнами", "Поки вікна закривають ≥85% екрана — відео й піксельні шпалери стоять, блюр «запікається»", pauseSw),
        new SettingRow("Шейдери Anime4K", "Деблюр і апскейл «мильних» відео-шпалер", s->sw("wp_anime4k")),
        new SettingRow("Швидкий вибір", "Super + W — панель шпалер поверх усіх вікон", nullptr,
                       [s] { s->launchApp("echo show | socat - UNIX-CONNECT:" + hp(".config/SYSui/wallpapers.sock")); }),
    }));
    lay->addWidget(s->createCard({
        new SettingRow("Піксельні живі шпалери", "Аврора, захід сонця, хвилі… у кольорі акценту — окрема вкладка", nullptr,
                       [s] { s->go(pageIndex("pixelwp")); }),
    }));
    auto *fl = new QHBoxLayout;
    auto *seg = new SegmentedSelector("wp_filter", {{"all", "Всі"}, {"images", "Картинки"}, {"videos", "Відео"}, {"dynamic", "Динамічні"}}, "all",
                                      [s](const QString &, const QJsonValue &v) { loadWallpapers(s, v.toString()); });
    fl->addWidget(seg); fl->addStretch();
    fl->addWidget(new LinkButton("Оновити", [s] { loadWallpapers(s, L.filter); }));
    lay->addSpacing(6);
    lay->addLayout(fl);
    L.current = wp_read_current();
    auto *list = new QListView; list->setObjectName("wp");
    list->setViewMode(QListView::IconMode);
    list->setResizeMode(QListView::Adjust);
    list->setUniformItemSizes(true);
    list->setMovement(QListView::Static);
    list->setSelectionMode(QAbstractItemView::NoSelection);
    list->setEditTriggers(QAbstractItemView::NoEditTriggers);
    list->setMouseTracking(true);
    list->setFrameShape(QFrame::NoFrame);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list->verticalScrollBar()->setSingleStep(24);
    list->setStyleSheet("QListView#wp { background: transparent; border: none; }");
    list->viewport()->setAutoFillBackground(false);
    list->setCursor(Qt::PointingHandCursor);
    list->setItemDelegate(new WallpaperDelegate([] { return L.current; }, list));
    // виправлення: у списку була власна вертикальна прокрутка всередині прокрутки сторінки (дві смуги, колесо «застрягало»);
    // тепер список росте під вміст, а гортає лише сторінка
    list->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setMinimumHeight(CH_MIN);
    auto *hook = new ResizeHook(list); hook->f = [] { fitWallList(); };
    list->viewport()->installEventFilter(hook);
    auto *model = new WallGridModel({}, list);
    list->setModel(model);
    QObject::connect(list, &QListView::clicked, list, [s](const QModelIndex &i) { onWallpaperSelected(s, i); });
    lay->addWidget(list);
    auto *empty = new QLabel; empty->setProperty("role", "desc"); empty->setAlignment(Qt::AlignCenter); empty->setWordWrap(true);
    empty->hide();
    lay->addWidget(empty);
    L.list = list; L.model = model; L.empty = empty;
    loadWallpapers(s, "all");
    return page;
}
MG_REGISTER_PAGE("wallpapers", buildWallpapers);

// ======================= Піксельні шпалери =======================
static QString pixelThemeNow(MeguminSettings *s) {
    QString th = s->value("wp_pixel_theme", "auto").toString();
    if (th == "light" || th == "dark") return th;
    return s->value("dark_theme", true).toBool() ? "dark" : "light";
}

static std::atomic<int> g_pixGen{0};
static void renderPixelPreviews(MeguminSettings *s) {
    // Прев'ю малює сам pixel_wallpaper --poster (той самий код, що й шпалери) — у фоні, з кешем
    QString col = s->accentColor, th = pixelThemeNow(s);
    int gen = ++g_pixGen;   // нова перерисовка скасовує попередню (швидкі кліпи по акценту не накопичують потоки)
    auto cards = L.pixel;
    std::thread([col, th, gen, cards] {
        QString cache = hp(".cache/megumin-os/pixel_previews");
        QDir().mkpath(cache);
        for (const auto &st : PIXEL_STYLES_WP) {   // WP — щоб прев'ю мали й стилі лише для шпалер (чорна діра, місто)
            if (gen != g_pixGen) return;
            QString out = QString("%1/%2_%3_%4.png").arg(cache, st.first, QString(col).remove('#'), th);
            if (!QFileInfo::exists(out))
                runQuiet(PIXEL_BIN, {"--poster", out, "400x224", "--style", st.first, "--color", col, "--theme", th}, 20000);
            if (QFileInfo::exists(out)) {
                QPointer<PixelPreviewCard> c = cards.value(st.first);
                QMetaObject::invokeMethod(qApp, [c, out] { if (c) c->setImage(out); }, Qt::QueuedConnection);
            }
        }
    }).detach();
}

static bool pixelActive() { return wp_read_current().startsWith("pixel:"); }

static void pixelSyncSystem(MeguminSettings *s) {
    // Шпалери НЕ змінюють акцент (він єдиний); лише тема → потім постер, pywal і SDDM
    QString th = s->value("wp_pixel_theme", "auto").toString();
    if (s->value("wp_pixel_sync_theme", true).toBool() && (th == "light" || th == "dark"))
        if (s->value("dark_theme", true).toBool() != (th == "dark")) s->saveSetting("dark_theme", th == "dark");   // перемикач «Вигляд» оновиться за settingChanged
    std::thread([] {
        QString poster = runCapture(hp(".local/bin/mgos-wp-poster"), {}, 30000).trimmed();
        if (!poster.isEmpty()) {   // палітра pywal (термінал, рамки вікон…) — з кадру піксельних шпалер
            runQuiet("wal", {"-q", "-t", "-i", poster}, 60000);
            runQuiet("killall", {"-SIGUSR2", "waybar"});
        }
        runQuiet("sudo", {"-n", sync_sddm_path()}, 60000);
    }).detach();
}

static void pixelOption(MeguminSettings *s, const QString &key, const QJsonValue &v) {
    s->saveSetting(key, v);
    renderPixelPreviews(s);
    if (pixelActive()) pixelSyncSystem(s);   // шпалери вже стоять — оновлюються наживо
}

static void applyPixelWallpaper(MeguminSettings *s, const QString &sid) {
    spawn(PIXEL_BIN, {"--set", sid}, true);
    clearActive();
    if (L.pixel.contains(sid) && L.pixel[sid]) { L.pixel[sid]->active = true; L.pixel[sid]->update(); }
    L.current = "pixel:" + sid;
    if (L.list) L.list->viewport()->update();
    QTimer::singleShot(300, s, [s] { pixelSyncSystem(s); });
}

static QWidget *buildPixelwp(MeguminSettings *s) {
    QVBoxLayout *lay; QScrollArea *page = s->pageBase("pixelwp", lay);
    s->hero(lay, "pixelwp", "Живі піксельні шпалери. Можуть задавати акцент і світлу/темну тему системи. Поки вікно на весь екран, анімація на паузі.");
    auto *pauseSw = s->sw("wp_pause_covered", true);
    syncSwitch(s, pauseSw);
    lay->addWidget(s->createCard({
        new SettingRow("Колір шпалер", "Це акцент системи — той самий, що в «Вигляд»; шпалери його лише беруть", new AccentPicker(s)),
        new SettingRow("Колір з обкладинки альбому", "Поки грає музика, шпалери плавно беруть колір обкладинки; на паузі — назад до акценту", s->sw("wp_pixel_album_color", false)),
        new SettingRow("Тема шпалер", "Авто — як оформлення системи",
                       new SegmentedSelector("wp_pixel_theme", {{"auto", "Авто"}, {"light", "Світла"}, {"dark", "Темна"}},
                                             s->value("wp_pixel_theme", "auto").toString(),
                                             [s](const QString &k, const QJsonValue &v) { pixelOption(s, k, v); })),
        new SettingRow("Кадрів за секунду", "Плавніше — більше навантаження: 12 к/с ≈ 8–15% одного ядра, 30 к/с ≈ 20–40%",
                       new MeguminSlider("wp_pixel_fps", int(s->value("wp_pixel_fps", 12).toDouble()), 2, 30, " к/с", s->saver())),
        new SettingRow("Пауза під вікнами", "Поки вікна закривають ≥85% екрана, анімація стоїть (діє і на відео-шпалери)", pauseSw),
        new SettingRow("Від батареї", "Повільно — половина вибраних кадрів/с. На весь екран анімація завжди на паузі",
                       new SegmentedSelector("wp_pixel_battery", {{"slow", "Повільно"}, {"full", "Як від мережі"}, {"freeze", "Пауза"}},
                                             s->value("wp_pixel_battery", "slow").toString(), s->saver())),
        new SettingRow("Змінювати тему системи", "Світла/темна тема шпалер вмикає таку ж тему системи", s->sw("wp_pixel_sync_theme", true)),
    }));
    s->section(lay, "Стилі");
    auto *gridW = new QWidget; auto *grid = new QGridLayout(gridW); grid->setContentsMargins(0, 0, 0, 0); grid->setSpacing(12);
    L.pixel.clear();
    QString cur = wp_read_current();
    cur = cur.startsWith("pixel:") ? cur.mid(6) : QString();
    int i = 0;
    for (const auto &st : PIXEL_STYLES_WP) {
        auto *card = new PixelPreviewCard(st.first, st.second, [s](const QString &sid) { applyPixelWallpaper(s, sid); });
        card->active = st.first == cur;
        L.pixel[st.first] = card;
        grid->addWidget(card, i / 3, i % 3);
        i++;
    }
    grid->setColumnStretch(3, 1);
    lay->addWidget(gridW);
    QStringList words; for (const auto &st : PIXEL_STYLES_WP) words << st.second.toLower();
    addWords(s, words);
    g_accentRefreshHook = [s] { renderPixelPreviews(s); if (pixelActive()) pixelSyncSystem(s); };
    // автотема шпалер залежить від теми системи → прев'ю треба перемалювати (раніше лишались зі старої теми)
    QObject::connect(s, &MeguminSettings::settingChanged, page, [s](const QString &k, const QJsonValue &) {
        if (k == "dark_theme" && s->value("wp_pixel_theme", "auto").toString() == "auto") renderPixelPreviews(s);
    });
    renderPixelPreviews(s);
    return page;
}
MG_REGISTER_PAGE("pixelwp", buildPixelwp);

// ======================= Символьні (ASCII) шпалери =======================
static QString asciiTheme(MeguminSettings *s) { return s->value("dark_theme", true).toBool() ? "dark" : "light"; }

static void asciiRegen() {
    notify("Символьні шпалери", "Генерація запущена — це займе кілька хвилин");   // виправлення: раніше клік не давав жодного відгуку
    std::thread([] {
        for (const AsciiWall &w : ASCII_WALLS)
            runQuiet("nice", {"-n", "19", "python3", ASCII_GEN, hp("Pictures/wallpapers/") + w.src, "--name", w.id}, 4 * 3600 * 1000);
    }).detach();
}

static void applyAscii(MeguminSettings *s, const QString &sid) {
    QString mp4 = QString("%1/%2_%3.mp4").arg(ASCII_DIR, sid, asciiTheme(s));
    if (!QFileInfo::exists(mp4)) { asciiRegen(); return; }
    clearActive();
    if (L.ascii.contains(sid) && L.ascii[sid]) { L.ascii[sid]->active = true; L.ascii[sid]->update(); }
    L.current = mp4;
    if (L.list) L.list->viewport()->update();
    bool a4k = s->value("wp_anime4k", false).toBool();
    std::thread([mp4, a4k] { wp_apply_file(mp4, a4k); }).detach();
}

static QWidget *buildAscii(MeguminSettings *s) {
    QVBoxLayout *lay; QScrollArea *page = s->pageBase("asciiwp", lay);
    s->hero(lay, "asciiwp", "Анімовані символи з відеошпалер: колір кадру, моно-шрифт. Відео готове заздалегідь і грає тим самим mpvpaper, що й відео-шпалери (без окремих процесів). Тема — за темою системи.");
    s->section(lay, "Шпалери");
    auto *gridW = new QWidget; auto *grid = new QGridLayout(gridW); grid->setContentsMargins(0, 0, 0, 0); grid->setSpacing(12);
    grid->setColumnStretch(3, 1);
    L.ascii.clear();
    int i = 0;
    for (const AsciiWall &w : ASCII_WALLS) {
        auto *card = new PixelPreviewCard(w.id, w.name, [s](const QString &sid) { applyAscii(s, sid); });
        L.ascii[w.id] = card;
        grid->addWidget(card, 0, i++);
    }
    auto refresh = [s] {   // тема системи міняє і відео, і постер
        QString th = asciiTheme(s), cur = wp_read_current();
        for (const AsciiWall &w : ASCII_WALLS) {
            auto c = L.ascii.value(w.id); if (!c) continue;
            c->active = cur == QString("%1/%2_%3.mp4").arg(ASCII_DIR, w.id, th);
            QString png = QString("%1/%2_%3.png").arg(ASCII_DIR, w.id, th);
            if (QFileInfo::exists(png)) c->setImage(png); else c->update();
        }
    };
    refresh();
    QObject::connect(s, &MeguminSettings::settingChanged, page, [refresh](const QString &k, const QJsonValue &) { if (k == "dark_theme") refresh(); });
    lay->addWidget(gridW);
    addWords(s, {"символи", "ascii", "асці"});
    lay->addWidget(s->createCard({
        new SettingRow("Перегенерувати", "Заново зібрати відео з відеошпалерів (хвилини роботи CPU, лише коли натиснете)", nullptr, [] { asciiRegen(); }),
    }));
    return page;
}
MG_REGISTER_PAGE("asciiwp", buildAscii);

// ======================= Екран =======================
static void applyScale(const QString &name, const QString &value, bool remove) {
    // Пише ~/.config/mgos/display.conf (його читає mgos-display при кожному вході й підключенні) і застосовує зараз
    QStringList lines = readText(DISPLAY_OVERRIDES).split('\n', Qt::SkipEmptyParts);
    QStringList kept;
    for (const QString &l : lines) { QStringList w = l.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts); if (w.isEmpty() || w[0] != name) kept << l; }
    if (!remove) kept << QString("%1  %2").arg(name, value);
    writeFileAtomic(DISPLAY_OVERRIDES, (kept.join('\n') + (kept.isEmpty() ? "" : "\n")).toUtf8());
    spawn("/usr/local/bin/mgos-display", {"apply", "--profile", "mgos"});
}

static QWidget *buildDisplay(MeguminSettings *s) {
    QVBoxLayout *lay; QScrollArea *page = s->pageBase("display", lay);
    s->hero(lay, "display", "Яскравість, нічне світло та розташування моніторів.");
    QList<SettingRow *> rows;
    QStringList bl = runCapture("brightnessctl", {"-m"}, 1000).trimmed().split(',');
    if (bl.size() > 3) {
        bool ok = false; int cur = bl[3].remove('%').toInt(&ok);
        if (ok) { SliderOpts o; o.width = 220; rows << new SettingRow("Яскравість", "Також Fn+F2 / Fn+F3", new MeguminSlider("screen_brightness", cur, 1, 100, "%", s->saver(), o)); }
    }
    rows << new SettingRow("Нічне світло", "Теплий фільтр (hyprsunset, 4000K)", s->sw("night_light"));
    if (!KBD_LED.isEmpty()) {
        QString base = "/sys/class/leds/" + KBD_LED;
        bool ok1 = false, ok2 = false;
        int mx = readText(base + "/max_brightness").trimmed().toInt(&ok1), cur = readText(base + "/brightness").trimmed().toInt(&ok2);
        if (ok1 && ok2 && mx > 0) {
            const QStringList names = mx == 3 ? QStringList{"Вимк.", "Слабка", "Середня", "Яскрава"} : QStringList{};
            SegOptions opts;
            for (int i = 0; i <= mx; i++) opts.append({QString::number(i), i < names.size() ? names[i] : QString::number(i)});
            rows << new SettingRow("Підсвітка клавіатури", "Fn + F9 · 3 рівні + вимкнено",
                                   new SegmentedSelector("kbd_light", opts, QString::number(cur),
                                                         [s](const QString &k, const QJsonValue &v) { s->saveSetting(k, v.toString().toInt()); }));
        }
    }
    lay->addWidget(s->createCard(rows));
    s->section(lay, "Масштаб інтерфейсу");
    QList<SettingRow *> srows;
    for (const QJsonValue &mv : hypr_monitors()) {
        QJsonObject m = mv.toObject();
        int w = m["width"].toInt(), h = m["height"].toInt();
        double cur = m["scale"].toDouble(1);
        SegOptions opts;
        for (double x : SCALE_CANDIDATES)
            if (scale_ok(w, h, x) && std::lround(h / x) >= 600)
                opts.append({fmt_scale(x), QString("%1%  ·  як %2×%3").arg(std::lround(x * 100)).arg(std::lround(w / x)).arg(std::lround(h / x))});
        QString curs = "1";
        double best = 1e9;
        for (const auto &o : opts) { double d = qAbs(o.first.toDouble() - cur); if (d < best) { best = d; curs = o.first; } }
        if (opts.isEmpty()) opts.append({fmt_scale(cur), fmt_scale(cur)}), curs = fmt_scale(cur);   // виправлення: порожній список без жодного варіанта
        QString name = m["name"].toString();
        QString dsc = m["description"].toString().split(" 0x").value(0);
        QString desc = QString("%1 · %2×%3. Більше — крупніші вікна, текст і панелі").arg(dsc.isEmpty() ? name : dsc).arg(w).arg(h);
        bool builtin = name.startsWith("eDP") || name.startsWith("LVDS") || name.startsWith("DSI");
        srows << new SettingRow(builtin ? "Вбудований екран" : name, desc, new MacPopup("ui_scale:" + name, opts, curs, s->saver(), 240));
    }
    srows << new SettingRow("Автоматично", "Підібрати масштаб за щільністю пікселів (як після встановлення)", new LinkButton("За замовчуванням", [s] {
        QJsonObject data = readJsonFile(s->configFile);
        for (const QJsonValue &mv : hypr_monitors()) {
            QString n = mv.toObject()["name"].toString();
            applyScale(n, QString(), true);
            s->settings.remove("ui_scale:" + n);
            data.remove("ui_scale:" + n);   // виправлення: раніше ключ лишався у settings.json і «повертав» старий масштаб
        }
        writeFileAtomic(s->configFile, QJsonDocument(data).toJson(QJsonDocument::Indented));
        QTimer::singleShot(900, s, [s] { rebuildPage(s, "display"); });
    }));
    srows << new SettingRow("Монітори", "Роздільність і розташування (wdisplays)", nullptr, [s] { s->launchApp("wdisplays"); });
    lay->addWidget(s->createCard(srows));
    static bool connected = false;   // сторінка перебудовується — підписка має бути одна
    if (!connected) {
        connected = true;
        QObject::connect(s, &MeguminSettings::settingChanged, s, [](const QString &k, const QJsonValue &v) {
            if (k.startsWith("ui_scale:")) applyScale(k.mid(9), v.toString(), false);
        });
    }
    return page;
}
MG_REGISTER_PAGE("display", buildDisplay);

// ======================= Звук =======================
static QWidget *buildSound(MeguminSettings *s) {
    QVBoxLayout *lay; QScrollArea *page = s->pageBase("sound", lay);
    s->hero(lay, "sound", "Гучність виходу, пристрої та мікшер застосунків.");
    QList<SettingRow *> rows;
    QStringList parts = runCapture("wpctl", {"get-volume", "@DEFAULT_AUDIO_SINK@"}, 1000).split(' ', Qt::SkipEmptyParts);
    if (parts.size() > 1) {
        bool ok = false; double v = QString(parts[1]).replace(',', '.').toDouble(&ok);
        if (ok) { SliderOpts o; o.width = 220; rows << new SettingRow("Гучність виходу", "Також клавіші гучності", new MeguminSlider("volume", qMin(int(std::lround(v * 100)), 150), 0, 150, "%", s->saver(), o)); }
    }
    rows << new SettingRow("Мікшер", "Гучність застосунків і вибір пристроїв (pavucontrol)", nullptr, [s] { s->launchApp("pavucontrol"); });
    rows << new SettingRow("Звук у Control Center", "Швидкі перемикачі виходу й входу в панелі SYSui", nullptr,
                           [s] { s->launchApp("echo 'page|sound' | socat - UNIX-CLIENT:" + hp(".config/SYSui/cc.sock")); });
    lay->addWidget(s->createCard(rows));
    return page;
}
MG_REGISTER_PAGE("sound", buildSound);

// ======================= Іконки, курсор, шрифти =======================
static void applyLook(MeguminSettings *s, const QString &key, const QJsonValue &value) {
    s->settings[key] = value;
    if (key == "icon_theme") {
        spawn("gsettings", {"set", "org.gnome.desktop.interface", "icon-theme", value.toString()});
        set_gtk_ini("gtk-icon-theme-name", value.toString());
        QIcon::setThemeName(value.toString());
        if (L.iconPreview) L.iconPreview->setIconTheme(value.toString());
    } else if (key == "cursor_theme" || key == "cursor_size") {
        QString ct = s->settings.value("cursor_theme").toString();
        if (ct.isEmpty()) ct = gsettings_get("cursor-theme");
        if (ct.isEmpty()) ct = "Adwaita";
        int cs = s->settings.value("cursor_size").toInt(); if (!cs) cs = 24;
        spawn("gsettings", {"set", "org.gnome.desktop.interface", "cursor-theme", ct});
        spawn("gsettings", {"set", "org.gnome.desktop.interface", "cursor-size", QString::number(cs)});
        spawn("hyprctl", {"setcursor", ct, QString::number(cs)});
        set_gtk_ini("gtk-cursor-theme-name", ct); set_gtk_ini("gtk-cursor-theme-size", QString::number(cs));
        writeFileAtomic(hp(".local/share/icons/default/index.theme"), QString("[Icon Theme]\nName=Default\nInherits=%1\n").arg(ct).toUtf8());
        s->saveSetting("cursor_theme", ct);
        s->saveSetting("cursor_size", cs);
        s->tp->apply();   // env XCURSOR_* у згенерованому конфігу Hyprland
        return;
    } else if (key == "ui_font" || key == "ui_font_size") {
        QString fam = s->settings.value("ui_font").toString(); if (fam.isEmpty()) fam = "Inter";
        int size = s->settings.value("ui_font_size").toInt(); if (!size) size = 11;
        QString fs = QString("%1 %2").arg(fam).arg(size);
        spawn("gsettings", {"set", "org.gnome.desktop.interface", "font-name", fs});
        set_gtk_ini("gtk-font-name", fs);
    }
    s->saveSetting(key, value);
}

static QWidget *buildLook(MeguminSettings *s) {
    QVBoxLayout *lay; QScrollArea *page = s->pageBase("look", lay);
    s->hero(lay, "look", "Тема іконок, курсор миші, шрифт інтерфейсу. Нові набори можна завантажити нижче.");
    SaveCb look = [s](const QString &k, const QJsonValue &v) { applyLook(s, k, v); };
    QString curIcons = gsettings_get("icon-theme");
    L.iconPopup = new MacPopup("icon_theme", list_themes("icons"), curIcons, look, 240);
    L.iconPreview = new IconPreview;
    L.iconPreview->setIconTheme(curIcons.isEmpty() ? QIcon::themeName() : curIcons);
    lay->addWidget(s->createCard({new SettingRow("Тема іконок", "Застосунки підхоплять після перезапуску", L.iconPopup)}));
    lay->addWidget(new GroupCard(static_cast<QWidget *>(L.iconPreview)));
    s->section(lay, "Курсор миші");
    bool ok = false; int cs = gsettings_get("cursor-size").toInt(&ok); if (!ok) cs = 24;
    L.cursorPopup = new MacPopup("cursor_theme", list_themes("cursors"), gsettings_get("cursor-theme"), look, 240);
    SliderOpts so; so.width = 200;
    lay->addWidget(s->createCard({
        new SettingRow("Стиль курсора", "", L.cursorPopup),
        new SettingRow("Розмір курсора", "", new MeguminSlider("cursor_size", cs, 16, 64, " px", look, so)),
    }));
    s->section(lay, "Шрифти");
    QString fn = gsettings_get("font-name"); if (fn.isEmpty()) fn = "Inter 11";
    QString fam = fn; int size = 11;
    int sp = fn.lastIndexOf(' ');
    if (sp > 0) { bool nok = false; int n = fn.mid(sp + 1).toInt(&nok); if (nok) { fam = fn.left(sp); size = n; } }
    QSet<QString> set;
    for (const QString &f : QFontDatabase::families()) {
        if (f.startsWith('.')) continue;
        for (const char *k : {"SF Pro", "Inter", "Noto Sans", "Cantarell", "Roboto", "Ubuntu", "JetBrains", "Fira", "Open Sans", "DejaVu Sans"})
            if (f.contains(k)) { set.insert(f); break; }
    }
    QStringList fams = QStringList(set.begin(), set.end()); fams.sort();
    if (!fams.contains(fam)) fams.prepend(fam);
    SegOptions all, panel;
    for (const QString &f : fams) { all.append({f, f}); if (!f.contains("Nerd Font Mono")) panel.append({f, f}); }
    lay->addWidget(s->createCard({
        new SettingRow("Шрифт інтерфейсу", "GTK-застосунки та діалоги", new MacPopup("ui_font", all, fam, look, 240)),
        new SettingRow("Розмір тексту", "", new MeguminSlider("ui_font_size", size, 8, 16, " pt", look, so)),
        new SettingRow("Шрифт панелей", "Топбар, док, Control Center, OSD. Значки — окремим легким шрифтом",
                       new MacPopup("panel_font", panel, s->value("panel_font", "SF Pro Display").toString(), s->saver(), 240)),
    }));
    auto run = [s](const QString &cmd) {
        QString q = cmd; q.replace("'", "'\\''");   // одинарні лапки: шлях/команда доходять до bash у kitty без зайвого розбору
        return [s, q] { s->launchApp("kitty -e bash -c '" + q + "'"); };
    };
    s->section(lay, "Завантажити іконки");
    QList<SettingRow *> ir;
    for (const Pack &p : ICON_PACKS) ir << new SettingRow(p.name, p.desc, new LinkButton("Встановити", run(p.cmd)));
    lay->addWidget(s->createCard(ir));
    s->section(lay, "Завантажити курсори");
    QList<SettingRow *> cr;
    for (const Pack &p : CURSOR_PACKS) cr << new SettingRow(p.name, p.desc, new LinkButton("Встановити", run(p.cmd)));
    cr << new SettingRow("Оновити списки", "Після встановлення нових тем", nullptr, [] {
        if (L.iconPopup) L.iconPopup->setOptions(list_themes("icons"), gsettings_get("icon-theme"));
        if (L.cursorPopup) L.cursorPopup->setOptions(list_themes("cursors"), gsettings_get("cursor-theme"));
    });
    lay->addWidget(s->createCard(cr));
    return page;
}
MG_REGISTER_PAGE("look", buildLook);
