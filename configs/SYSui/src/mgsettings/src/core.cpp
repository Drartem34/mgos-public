#include "core.h"
#include <QFileDialog>
#include <QRegularExpression>
#include <QSizeGrip>

QMap<QString, PageBuilder> &pageRegistry() {
    static QMap<QString, PageBuilder> r;
    return r;
}

MeguminSettings::MeguminSettings() {
    configDir = hp(".config/megumin-os");
    configFile = configDir + "/settings.json";
    // повільні зовнішні виклики стартують паралельно (раніше йшли послідовно)
    earlyIcon = new QProcess(this);
    earlyIcon->start("gsettings", {"get", "org.gnome.desktop.interface", "icon-theme"});
    earlyAccent = new QProcess(this);
    earlyAccent->start(hp(".local/bin/mgos-accent"), {});
    setupIconTheme();
    accentColor = walAccentColor();
    ACCENT = accentColor;
    settings = realSystemStates();
    tp = new TouchpadBackend(&settings);
    setTheme(settings.value("dark_theme").toBool(true));
    apply_palette();
    qApp->setStyleSheet(build_qss());
    initUI();
}

// ---------------- стан системи ----------------
void MeguminSettings::setupIconTheme() {
    QString theme;
    if (earlyIcon->waitForFinished(3000)) theme = QString::fromUtf8(earlyIcon->readAllStandardOutput()).trimmed().remove('\'');
    QIcon::setThemeName(theme.isEmpty() ? "WhiteSur" : theme);
    QStringList paths = QIcon::themeSearchPaths();
    for (const QString &p : {QString("/usr/share/icons"), hp(".local/share/icons"), hp(".icons")})
        if (!paths.contains(p)) paths << p;
    QIcon::setThemeSearchPaths(paths);
}

QString MeguminSettings::walAccentColor() {
    // Той самий акцент, що й у всіх модулях SYSui: власний колір або розумний вибір зі шпалер (mgos-accent)
    QJsonObject saved = readJsonFile(configFile);
    if (saved["accent_mode"].toString() == "custom" && saved["accent_color"].toString().startsWith('#')) return saved["accent_color"].toString();
    QString o;
    if (earlyAccent && earlyAccent->state() != QProcess::NotRunning) earlyAccent->waitForFinished(3000);
    if (earlyAccent && earlyAccent->exitStatus() == QProcess::NormalExit && earlyAccent->bytesAvailable() >= 0)
        o = QString::fromUtf8(earlyAccent->readAllStandardOutput()).trimmed();
    if (o.isEmpty()) o = runCapture(hp(".local/bin/mgos-accent"), {}, 3000).trimmed();
    if (QRegularExpression(QRegularExpression::anchoredPattern("#[0-9A-Fa-f]{6}")).match(o).hasMatch()) return o;
    return "#C86FA3";
}

QJsonObject MeguminSettings::realSystemStates() {
    QJsonObject state = PANEL_DEFAULTS;
    for (auto it = TP_DEFAULTS.begin(); it != TP_DEFAULTS.end(); ++it) state[it.key()] = it.value();
    state["video_optimization"] = false;
    state["wp_anime4k"] = false;
    state["dock_whitelist"] = "nautilus, kitty, wezterm, ignis, code, modrinth-app, steam, spotify";
    QJsonObject saved = readJsonFile(configFile);
    for (auto it = saved.begin(); it != saved.end(); ++it) state[it.key()] = it.value();

    // усі запити — паралельно: час запуску = найповільніший з них, а не сума
    const QList<QPair<QString, QString>> cmds = {{"wifi", "nmcli -t -f WIFI general"}, {"bt", "bluetoothctl show | grep 'Powered: yes'"},
        {"blur", "hyprctl getoption decoration:blur:enabled -j"}, {"theme", "gsettings get org.gnome.desktop.interface color-scheme"},
        {"night", "pgrep hyprsunset"}, {"pp", "powerprofilesctl get"}};
    QMap<QString, QProcess *> procs;
    for (auto &c : cmds) {
        auto *p = new QProcess(this);
        p->setStandardErrorFile(QProcess::nullDevice());
        p->start("sh", {"-c", c.second});
        procs[c.first] = p;
    }
    QMap<QString, QString> out;
    for (auto it = procs.begin(); it != procs.end(); ++it) {
        if (!it.value()->waitForFinished(1500)) it.value()->kill();
        out[it.key()] = QString::fromUtf8(it.value()->readAllStandardOutput()).trimmed();
        it.value()->deleteLater();
    }
    state["wifi_enabled"] = out["wifi"] == "enabled";
    state["bluetooth_enabled"] = !out["bt"].isEmpty();
    QJsonObject blur = QJsonDocument::fromJson(out["blur"].toUtf8()).object();
    state["hyprland_blur"] = blur.contains("int") ? blur["int"].toInt() != 0 : true;
    state["dark_theme"] = out["theme"].isEmpty() ? true : out["theme"].contains("prefer-dark");
    state["night_light"] = !out["night"].isEmpty();
    state["power_profile"] = out["pp"].isEmpty() ? QString("balanced") : out["pp"];
    return state;
}

QJsonValue MeguminSettings::value(const QString &k, const QJsonValue &def) const {
    if (settings.contains(k)) return settings[k];
    if (PANEL_DEFAULTS.contains(k)) return PANEL_DEFAULTS[k];
    if (TP_DEFAULTS.contains(k)) return TP_DEFAULTS[k];
    return def;
}

void MeguminSettings::saveSetting(const QString &key, const QJsonValue &v) {
    settings[key] = v;
    // Перечитуємо файл і змінюємо ЛИШЕ один ключ: модулі SYSui (Control Center) теж пишуть у settings.json
    QJsonObject data = readJsonFile(configFile);
    data[key] = v;
    writeFileAtomic(configFile, QJsonDocument(data).toJson(QJsonDocument::Indented));
    applySystemSetting(key, v);
    emit settingChanged(key, v);
}

void MeguminSettings::applySystemSetting(const QString &key, const QJsonValue &value) {
    if (key.startsWith("tp_") || key.startsWith("kb_") || key.startsWith("ms_") || key.startsWith("mm_") || key.startsWith("mk_")) {
        tp->apply();   // прев'ю/статуси оновлюють самі сторінки за сигналом settingChanged
    } else if (key == "wifi_enabled") spawn("nmcli", {"radio", "wifi", value.toBool() ? "on" : "off"});
    else if (key == "bluetooth_enabled") spawn("bluetoothctl", {"power", value.toBool() ? "on" : "off"});
    else if (key == "hyprland_blur") {
        spawn("hyprctl", {"keyword", "decoration:blur:enabled", value.toBool() ? "true" : "false"});
        write_blur_conf(settings);
    } else if (key.startsWith("blur_")) {
        spawn("hyprctl", {"keyword", "decoration:blur:" + blur_option(key), blur_value(key, value)});
        write_blur_conf(settings);
    } else if (key == "kbd_light" && !KBD_LED.isEmpty()) spawn("brightnessctl", {"-q", "-d", KBD_LED, "set", QString::number(value.toInt())});
    else if (key == "dark_theme") {
        spawn("gsettings", {"set", "org.gnome.desktop.interface", "color-scheme", value.toBool() ? "prefer-dark" : "default"});
        set_gtk_ini("gtk-application-prefer-dark-theme", value.toBool() ? "1" : "0");   // GTK3 color-scheme не читає — лише цей ключ
        applyUiTheme();
    } else if (key == "night_light") {
        if (value.toBool()) spawn("hyprsunset", {"-t", "4000"}, true); else spawn("killall", {"hyprsunset"});
    } else if (key == "power_profile") spawn("powerprofilesctl", {"set", value.toString()});   // лише процесор; кулер у «Авто» підхопить сам
    else if (key == "fan_mode") spawn(MGOS_FAN, {"set", value.toString()});
    else if (key == "volume") spawn("wpctl", {"set-volume", "@DEFAULT_AUDIO_SINK@", QString::number(value.toInt()) + "%"});
    else if (key == "screen_brightness") spawn("brightnessctl", {"-q", "set", QString::number(qMax(1, value.toInt())) + "%"});
    // ключі, що потребують сторінок (sddm_*, accent_*, dock_q_stash, ui_scale:*, sounds_*, fan_mode UI) — обробляють самі
    // сторінки за сигналом settingChanged (етапи 1-3)
}

void MeguminSettings::launchApp(const QString &cmd, bool closeUi) {
    spawnShell(cmd);
    if (closeUi) close();
}

void MeguminSettings::launchLocalInstaller() {
    // Локальний графічний інсталятор: зібраний — відкриваємо одразу; інакше у терміналі (видно пароль і помилки)
    QString d = hp(".local/share/mgos/installer"), script = d + "/install-gui.sh";
    if (!QFile::exists(script)) {
        spawn("notify-send", {"-a", "Налаштування", "Локальний інсталятор не знайдено",
                              d + " порожня. Скористайтеся «Відновити систему» — вона завантажить свіжу копію."});
        return;
    }
    QFileInfo bin(d + "/gui/mgos-installer"), src(d + "/gui/mgos_installer.cpp");
    bool ready = bin.exists() && bin.isExecutable() && (!src.exists() || bin.lastModified() >= src.lastModified());
    QProcess p;
    p.setStandardOutputFile(QProcess::nullDevice()); p.setStandardErrorFile(QProcess::nullDevice());
    if (ready) { p.setProgram(script); p.setWorkingDirectory(d); }
    else {
        QString cmd = QString("cd '%1' && ./install-gui.sh || { echo; read -rp 'Інсталятор завершився з помилкою — Enter'; }").arg(d);
        p.setProgram("kitty"); p.setArguments({"--class", "mgos-recovery", "-e", "bash", "-c", cmd});
    }
    p.startDetached();
    spawn("notify-send", {"-a", "Налаштування", "-t", "2500", "Відкриваю інсталятор mgOS…"});
}

void MeguminSettings::setCustomAccent(const QString &hex) {
    accentColor = hex;
    spawnShell(QString("hyprctl keyword general:col.active_border rgba(%1ff)").arg(QString(hex).remove('#')));
    saveSetting("accent_color", hex);   // застосовується до ВСІХ модулів SYSui наживо
    saveSetting("accent_mode", "custom");
    if (accentWalSwitch) accentWalSwitch->setChecked(false);
    applyUiTheme();
}

void MeguminSettings::setAccentFromWal(bool on) {
    saveSetting("accent_mode", on ? "wal" : "custom");
    // виправлення: при перемиканні на «власний» колір береться збережений акцент, а не повторний запит mgos-accent
    accentColor = (!on && settings["accent_color"].toString().startsWith('#')) ? settings["accent_color"].toString() : walAccentColor();
    if (accentWalSwitch) accentWalSwitch->setChecked(on);
    applyUiTheme();
}

void MeguminSettings::installSddmAvatar(const QPixmap &pix) {
    // Кругла копія для теми SDDM (Assets/avatar.png) + /usr/share/sddm/faces через sync_sddm.sh
    QImage img(256, 256, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing); p.setRenderHint(QPainter::SmoothPixmapTransform);
    QPainterPath path; path.addEllipse(QRectF(2, 2, 252, 252));
    p.setClipPath(path);
    p.drawPixmap(0, 0, pix.scaled(256, 256, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
    p.setClipping(false);
    p.setPen(QPen(QColor(255, 255, 255, 170), 3)); p.setBrush(Qt::NoBrush);
    p.drawEllipse(QRectF(3, 3, 250, 250));
    p.end();
    QDir().mkpath(hp(".cache/megumin-os"));
    img.save(hp(".cache/megumin-os/avatar_round.png"), "PNG");
    QString assets = "/usr/share/sddm/themes/sddm-astronaut-theme/Assets";
    if (QFileInfo(assets).isWritable()) img.save(assets + "/avatar.png", "PNG");
    if (QFile::exists(sync_sddm_path())) spawn("sudo", {"-n", sync_sddm_path()});
}

void MeguminSettings::applyUiTheme() {
    ACCENT = accentColor;
    setTheme(settings.value("dark_theme").toBool(true));
    apply_palette();
    qApp->setStyleSheet(build_qss());
    for (QWidget *w : findChildren<QWidget *>()) w->update();
    update();
    emit accentChanged();   // «Вигляд»/«Піксельні шпалери» перемальовують прев'ю за цим сигналом
}

// ---------------- каркас ----------------
void MeguminSettings::initUI() {
    setWindowFlags(Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setWindowTitle("Налаштування");
    resize(980, 660);
    setMinimumSize(820, 520);

    auto *root = new QHBoxLayout(this);
    root->setContentsMargins(9, 9, 0, 0);
    root->setSpacing(0);

    // --- сайдбар: «скляна» панель, що плаває всередині вікна ---
    sidebar = new QWidget;
    sidebar->setFixedWidth(250);
    sidebar->installEventFilter(this);   // малює підкладку (eventFilter, Paint)
    auto *sl_ = new QVBoxLayout(sidebar);
    sl_->setContentsMargins(6, 14, 6, 10);
    sl_->setSpacing(2);
    auto *tl = new QHBoxLayout; tl->setContentsMargins(12, 0, 0, 6);
    tl->addWidget(new TrafficLights(this)); tl->addStretch();
    sl_->addLayout(tl);

    auto *sw_ = new QWidget; auto *swl = new QHBoxLayout(sw_); swl->setContentsMargins(8, 4, 8, 6);
    search = new QLineEdit; search->setObjectName("search"); search->setPlaceholderText("Пошук");
    search->setClearButtonEnabled(true);   // виправлення: у пошуку не було способу швидко очистити запит
    connect(search, &QLineEdit::textChanged, this, &MeguminSettings::filterSidebar);
    search->setFocusPolicy(Qt::ClickFocus);   // як у macOS: пошук не фокусується сам
    search->installEventFilter(this);
    swl->addWidget(search);
    auto *ico = new QLabel(G::search, search); ico->setProperty("role", "chev"); ico->move(9, 6);
    ico->setAttribute(Qt::WA_TransparentForMouseEvents);
    sw_->setFixedHeight(42);   // не даємо layout'у стискати пошук і аватарку, коли пунктів багато
    sl_->addWidget(sw_);

    account = new AccountCard([this] { openPage("profile"); });
    sl_->addWidget(account);
    sl_->addSpacing(4);

    // пункти — у власній прокрутці: їх більше, ніж влазить у мінімальну висоту вікна
    sideScroll = new QScrollArea; sideScroll->setWidgetResizable(true); sideScroll->setFrameShape(QFrame::NoFrame);
    sideScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    sideScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    auto *itemsW = new QWidget; auto *il = new QVBoxLayout(itemsW); il->setContentsMargins(4, 0, 6, 6); il->setSpacing(10);
    resultsBox = new QWidget; resultsLay = new QVBoxLayout(resultsBox);
    resultsLay->setContentsMargins(0, 0, 0, 0); resultsLay->setSpacing(2);
    resultsBox->setVisible(false);
    il->addWidget(resultsBox);
    // Виправлення: групи створювались у порядку появи в PAGES (Kiosk, група 4, ставала над «Екран і звук»);
    // тепер — суворо за номером групи, пункти всередині — у порядку PAGES.
    for (int g = 0; g < PAGE_GROUPS.size(); g++) {
        SideGroup *sg = nullptr;
        for (int i = 0; i < PAGES.size(); i++) {
            if (PAGES[i].group != g || PAGES[i].id == "profile") continue;   // профіль відкривається карткою акаунта
            if (!sg) { sg = new SideGroup(PAGE_GROUPS[g]); sideGroups[g] = sg; il->addWidget(sg); }
            auto *it = new SidebarItem(i, PAGES[i].glyph, PAGES[i].color, PAGES[i].title);
            connect(it, &SidebarItem::clicked, this, [this](int idx) { go(idx); });
            sg->add(it);
            sideItems << it;
        }
    }
    il->addStretch();
    sideScroll->setWidget(itemsW);
    sl_->addWidget(sideScroll, 1);
    root->addWidget(sidebar);

    // --- вміст ---
    auto *right = new QWidget;
    auto *rl = new QVBoxLayout(right);
    rl->setContentsMargins(18, 6, 12, 0);
    rl->setSpacing(4);
    auto *tb = new QHBoxLayout; tb->setSpacing(2);
    backBtn = new NavButton(G::left, [this] { navHistory(-1); });
    fwdBtn = new NavButton(G::right, [this] { navHistory(+1); });
    pageTitle = new QLabel; pageTitle->setProperty("role", "h1");
    tb->addWidget(backBtn); tb->addWidget(fwdBtn); tb->addSpacing(8); tb->addWidget(pageTitle); tb->addStretch();
    auto *toolbar = new QWidget; toolbar->setLayout(tb); toolbar->setFixedHeight(44);
    rl->addWidget(toolbar);

    pages = new FadeStackedWidget;
    for (int i = 0; i < PAGES.size(); i++) {
        building = i;
        pageWords[i] = QStringList{PAGES[i].title.toLower()};
        auto &reg = pageRegistry();
        pages->addWidget(reg.contains(PAGES[i].id) ? reg[PAGES[i].id](this) : stubPage(i));
    }
    building = -1;
    rl->addWidget(pages, 1);
    auto *grip = new QHBoxLayout; grip->addStretch(); grip->addWidget(new QSizeGrip(this));
    rl->addLayout(grip);
    root->addWidget(right, 1);
    // Виправлення: Python відкривав індекс 2 (Mg Share) — спадок старої нумерації; стартуємо з першого пункту меню
    go(0, true);
}

QWidget *MeguminSettings::stubPage(int i) {
    QVBoxLayout *lay;
    QScrollArea *page = pageBase(PAGES[i].id, lay);
    hero(lay, PAGES[i].id, "Ця сторінка ще не портована на C++ (триває міграція з Python). Користуйтесь Python-версією: settings.py.");
    return page;
}

void MeguminSettings::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    qreal rad = isMaximized() ? 0 : 24;
    p.setPen(QPen(T.win_border, 1));
    p.setBrush(T.win);
    p.drawRoundedRect(r, rad, rad);
}

// ---------------- навігація ----------------
void MeguminSettings::go(int index, bool record) {
    index = qBound(0, index, int(PAGES.size()) - 1);
    for (SidebarItem *it : sideItems) {
        it->selected = it->index == index;
        it->update();
        if (it->selected) QTimer::singleShot(0, this, [this, it] { sideScroll->ensureWidgetVisible(it, 0, 8); });
    }
    pages->fadeTo(index);
    pageTitle->setText(PAGES[index].title);
    account->selected = PAGES[index].id == "profile";
    account->update();
    if (record) {
        history = history.mid(0, histPos + 1);
        history << index;
        histPos = history.size() - 1;
    }
    backBtn->setEnabled(histPos > 0);
    fwdBtn->setEnabled(histPos < history.size() - 1);
    backBtn->update(); fwdBtn->update();
}

void MeguminSettings::navHistory(int d) {
    int np = histPos + d;
    if (np >= 0 && np < history.size()) { histPos = np; go(history[np], false); }
}

void MeguminSettings::openPage(const QString &spec) {
    int i = pageIndex(spec);
    if (i >= 0) { go(i); return; }
    bool ok; int n = spec.toInt(&ok);
    if (ok) go(n);
}

void MeguminSettings::rebuildPage(const QString &pid) {
    int idx = pageIndex(pid);
    if (idx < 0 || !pageRegistry().contains(pid)) return;
    bool cur = pages->currentIndex() == idx;
    searchIndex.erase(std::remove_if(searchIndex.begin(), searchIndex.end(),
                                     [idx](const SearchEntry &e) { return e.page == idx; }), searchIndex.end());
    building = idx;
    pageWords[idx] = QStringList{PAGES[idx].title.toLower()};
    QWidget *nw = pageRegistry()[pid](this);
    building = -1;
    QWidget *old = pages->widget(idx);
    pages->insertWidget(idx, nw);
    if (old) { pages->removeWidget(old); old->deleteLater(); }
    if (cur) pages->setCurrentIndex(idx);
}

void MeguminSettings::filterSidebar(const QString &text) {
    QString q = text.trimmed().toLower();
    int first = -1;
    for (SidebarItem *it : sideItems) {
        bool ok = q.isEmpty();
        if (!ok) for (const QString &w : pageWords.value(it->index)) if (w.contains(q)) { ok = true; break; }
        it->setVisible(ok);
        if (ok && first < 0) first = it->index;
    }
    for (SideGroup *sg : sideGroups) {
        bool any = false;
        for (SidebarItem *it : sg->items) if (!it->isHidden()) any = true;
        sg->setVisible(any);
    }
    showSearchResults(q);
    if (!q.isEmpty() && first >= 0 && !resHits) go(first);
}

void MeguminSettings::showSearchResults(const QString &q) {
    while (resultsLay->count()) {
        QLayoutItem *li = resultsLay->takeAt(0);
        if (QWidget *w = li->widget()) w->deleteLater();
        delete li;
    }
    resRows.clear(); resCur = -1;
    QList<SearchEntry> hits; QSet<QString> seen;
    if (!q.isEmpty()) {
        // спершу збіги в назві, потім — в описі
        for (bool byTitle : {true, false}) {
            for (const SearchEntry &e : searchIndex) {
                QString key = QString::number(e.page) + "|" + e.title;
                if (seen.contains(key) || !e.widget) continue;
                if (byTitle ? e.title.toLower().contains(q) : e.desc.toLower().contains(q)) {
                    seen.insert(key); hits << e;
                    if (hits.size() >= 10) break;
                }
            }
            if (hits.size() >= 10) break;
        }
    }
    resHits = hits.size();
    resultsBox->setVisible(!q.isEmpty());
    if (q.isEmpty()) return;
    if (hits.isEmpty()) {
        auto *e = new QLabel("Нічого не знайдено"); e->setProperty("role", "value"); e->setAlignment(Qt::AlignCenter);
        e->setFixedHeight(56);
        resultsLay->addWidget(e);
        return;
    }
    std::stable_sort(hits.begin(), hits.end(), [](const SearchEntry &a, const SearchEntry &b) { return a.page < b.page; });   // групуємо за розділами
    int last = -1;
    for (const SearchEntry &h : hits) {
        if (h.page != last) {
            last = h.page;
            const PageDef &pd = PAGES[h.page];
            if (!resRows.isEmpty()) {
                auto *sep = new QFrame; sep->setFixedHeight(1);
                sep->setStyleSheet(QString("background: %1; margin: 3px 12px;").arg(hexa(T.sep)));
                resultsLay->addWidget(sep);
            }
            resultsLay->addWidget(new ResultHeader(pd.glyph, pd.color, pd.title));
        }
        auto *row = new ResultRow(h.title, h.desc.isEmpty() ? PAGES[h.page].title : h.desc, q);
        row->page = h.page; row->target = h.widget;
        int pg = h.page; QPointer<QWidget> w = h.widget;
        connect(row, &ResultRow::clicked, this, [this, pg, w] { if (w) openResult(pg, w); });
        resultsLay->addWidget(row);
        resRows << row;
    }
    resMove(0);
}

void MeguminSettings::resMove(int i) {
    if (resRows.isEmpty()) return;
    i = ((i % resRows.size()) + resRows.size()) % resRows.size();
    if (resCur >= 0 && resCur < resRows.size()) resRows[resCur]->setActive(false);
    resCur = i;
    resRows[i]->setActive(true);
    QPointer<ResultRow> r = resRows[i];
    QTimer::singleShot(0, this, [this, r] { if (r) sideScroll->ensureWidgetVisible(r, 0, 30); });
}

bool MeguminSettings::eventFilter(QObject *obj, QEvent *ev) {
    if (obj == sidebar && ev->type() == QEvent::Paint) {
        QPainter p(sidebar);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(T.side_border, 1));
        p.setBrush(T.sidebar);
        p.drawRoundedRect(QRectF(sidebar->rect()).adjusted(0.5, 0.5, -0.5, -9.5), 18, 18);
        return false;
    }
    if (obj == search && ev->type() == QEvent::KeyPress && !resRows.isEmpty()) {
        int k = static_cast<QKeyEvent *>(ev)->key();
        if (k == Qt::Key_Down) { resMove(resCur + 1); return true; }
        if (k == Qt::Key_Up) { resMove(resCur - 1); return true; }
        if ((k == Qt::Key_Return || k == Qt::Key_Enter) && resCur >= 0) {
            ResultRow *r = resRows[resCur];
            if (r->target) openResult(r->page, r->target);
            return true;
        }
    }
    return QWidget::eventFilter(obj, ev);
}

void MeguminSettings::openResult(int pg, QWidget *wp) {
    go(pg);
    QPointer<QWidget> w = wp;
    QTimer::singleShot(60, this, [w] {
        if (!w) return;
        QWidget *sa = w->parentWidget();
        while (sa && !qobject_cast<QScrollArea *>(sa)) sa = sa->parentWidget();
        if (sa) static_cast<QScrollArea *>(sa)->ensureWidgetVisible(w, 0, 80);
        if (auto *row = qobject_cast<SettingRow *>(w)) row->flash();
    });
}

// перетягування вікна за тулбар / порожнє місце (Wayland — системний move)
void MeguminSettings::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton && windowHandle()) windowHandle()->startSystemMove();
}

// ---------------- будівельники сторінок ----------------
QScrollArea *MeguminSettings::pageBase(const QString &pid, QVBoxLayout *&lay) {
    Q_UNUSED(pid);
    auto *page = new QScrollArea;
    page->setWidgetResizable(true);
    page->setFrameShape(QFrame::NoFrame);
    page->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *holder = new QWidget;
    auto *hl = new QHBoxLayout(holder); hl->setContentsMargins(0, 0, 6, 24);
    auto *col = new QWidget; col->setMaximumWidth(660);
    lay = new QVBoxLayout(col); lay->setContentsMargins(0, 4, 0, 0); lay->setSpacing(10);
    lay->setAlignment(Qt::AlignTop);
    hl->addStretch(); hl->addWidget(col, 100); hl->addStretch();
    page->setWidget(holder);
    return page;
}

void MeguminSettings::hero(QVBoxLayout *lay, const QString &pid, const QString &desc, QWidget *control) {
    int i = pageIndex(pid);
    if (i < 0) return;
    const PageDef &pd = PAGES[i];
    lay->addWidget(new HeroCard(pd.glyph, pd.color, pd.title, desc, control));
    if (building >= 0) pageWords[building] << desc.toLower();
}

void MeguminSettings::section(QVBoxLayout *lay, const QString &title) {
    auto *l = new QLabel(title); l->setProperty("role", "section");
    lay->addSpacing(6);
    lay->addWidget(l);
    searchIndex.append({building, title, "", l});
}

GroupCard *MeguminSettings::createCard(const QList<SettingRow *> &rows) {
    for (SettingRow *r : rows) {
        allRows << r;
        searchIndex.append({building, r->title, r->description, r});
        pageWords[building] << r->title.toLower() << r->description.toLower();
    }
    return new GroupCard(rows);
}

MeguminSwitch *MeguminSettings::sw(const QString &k, bool def) { return new MeguminSwitch(k, value(k, def).toBool(), saver()); }

MeguminSlider *MeguminSettings::sl(const QString &k, int lo, int hi, const QString &suffix, const SliderOpts &o) {
    return new MeguminSlider(k, int(value(k, lo).toDouble()), lo, hi, suffix, saver(), o);
}

SegmentedSelector *MeguminSettings::seg(const QString &k, const SegOptions &opts, int segWidth) {
    return new SegmentedSelector(k, opts, value(k, QString()).toVariant().toString(), saver(), nullptr, segWidth);
}

SegmentedSelector *MeguminSettings::segInt(const QString &k, const QList<QPair<int, QString>> &opts, int def, int segWidth) {
    SegOptions so;
    for (const auto &o : opts) so.append({QString::number(o.first), o.second});
    int cur = value(k, def).toVariant().toInt();
    return new SegmentedSelector(k, so, QString::number(cur),
                                 [this](const QString &key, const QJsonValue &v) { saveSetting(key, v.toString().toInt()); },
                                 nullptr, segWidth);
}

SegmentedSelector *MeguminSettings::segBool(const QString &k, const QList<QPair<bool, QString>> &opts, bool def, int segWidth) {
    SegOptions so;
    for (const auto &o : opts) so.append({o.first ? QString("true") : QString("false"), o.second});
    bool cur = value(k, def).toBool(def);
    return new SegmentedSelector(k, so, cur ? QString("true") : QString("false"),
                                 [this](const QString &key, const QJsonValue &v) { saveSetting(key, v.toString() == "true"); },
                                 nullptr, segWidth);
}

void MeguminSettings::setSddmAvatar() {
    QString path = QFileDialog::getOpenFileName(this, "Вибрати фото", hp("Pictures"),
                                                "Зображення (*.png *.jpg *.jpeg *.webp *.bmp)");
    if (path.isEmpty()) return;
    QPixmap src(path);
    if (src.isNull()) {
        spawn("notify-send", {"-u", "critical", "Помилка", "Не вдалося відкрити зображення"});
        return;
    }
    int s = qMin(src.width(), src.height());
    QPixmap sq = src.copy((src.width() - s) / 2, (src.height() - s) / 2, s, s)
                    .scaled(512, 512, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    if (!sq.save(hp(".face.icon"), "PNG")) {
        spawn("notify-send", {"-u", "critical", "Помилка", "Немає прав для запису у файл .face.icon"});
        return;
    }
    sq.save(hp(".face"), "PNG");
    installSddmAvatar(sq);
    account->reload();
    QDir().mkpath(QFileInfo(PROFILE_AVATAR).absolutePath());
    sq.save(PROFILE_AVATAR, "PNG");
    spawn("notify-send", {"Аватарку встановлено", "Наступного разу в SDDM буде нове фото"});
    emit settingChanged("sddm_avatar", path);
}
