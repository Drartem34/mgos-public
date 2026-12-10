#include "pickers.h"
#include "wallpapers.h"
#include <QRegularExpression>
#include <QPointer>
#include <QRubberBand>
#include <QListView>

std::function<void()> g_accentRefreshHook;
std::function<void()> g_avatarChangedHook;

static bool isHex6(const QString &s, bool hash) {
    return QRegularExpression(QRegularExpression::anchoredPattern(hash ? "#[0-9a-fA-F]{6}" : "[0-9a-fA-F]{6}")).match(s).hasMatch();
}
static QPushButton *accentButton(const QString &text, const QString &extra = {}) {
    auto *b = new QPushButton(text);
    b->setCursor(Qt::PointingHandCursor);
    b->setStyleSheet(QString("QPushButton { background: %1; color: white; border: none; border-radius: 13px; padding: 5px 16px; font-weight: 600; }").arg(ACCENT) + extra);
    return b;
}

// ================= AppearancePicker =================
AppearancePicker::AppearancePicker(bool dark, SaveCb cb, QWidget *parent) : QWidget(parent), dark_(dark), cb_(std::move(cb)) {
    setFixedSize(2 * 96 + 22, 92);
    setCursor(Qt::PointingHandCursor);
}
void AppearancePicker::mousePressEvent(QMouseEvent *e) {
    bool d = e->position().x() > width() / 2.0;
    if (d != dark_) { dark_ = d; update(); if (cb_) cb_("dark_theme", d); }
}
void AppearancePicker::paintEvent(QPaintEvent *) {
    QPainter p(this); p.setRenderHint(QPainter::Antialiasing);
    QFont f = uiFont(11);
    const char *names[] = {"Світла", "Темна"};
    for (int i = 0; i < 2; i++) {
        bool dark = i == 1;
        QRectF r(3 + i * 108, 3, 90, 58);
        bool sel = dark == dark_;
        if (sel) { p.setPen(QPen(accent(), 3)); p.setBrush(Qt::NoBrush); p.drawRoundedRect(r.adjusted(-2, -2, 2, 2), 10, 10); }
        QLinearGradient g(r.topLeft(), r.bottomRight());
        g.setColorAt(0, dark ? QColor("#2b3a67") : QColor("#7aa7ff"));
        g.setColorAt(1, dark ? QColor("#5a2d5e") : QColor("#ffb8d9"));
        p.setPen(Qt::NoPen); p.setBrush(QBrush(g)); p.drawRoundedRect(r, 8, 8);
        QRectF win(r.left() + 12, r.top() + 12, 62, 38);
        p.setBrush(dark ? QColor(36, 36, 40, 235) : QColor(250, 250, 252, 235)); p.drawRoundedRect(win, 5, 5);
        p.setBrush(dark ? QColor(60, 60, 66) : QColor(225, 225, 230)); p.drawRoundedRect(QRectF(win.left() + 4, win.top() + 9, 16, 25), 3, 3);
        p.setBrush(accent()); p.drawRoundedRect(QRectF(win.left() + 24, win.top() + 10, 30, 5), 2, 2);
        const char *tl[] = {"#ff5f57", "#febc2e", "#28c840"};
        for (int k = 0; k < 3; k++) { p.setBrush(QColor(tl[k])); p.drawEllipse(QPointF(win.left() + 5 + k * 5, win.top() + 4), 1.6, 1.6); }
        p.setFont(f); p.setPen(sel ? T.text : T.text2);
        p.drawText(QRectF(r.left(), r.bottom() + 8, r.width(), 18), Qt::AlignCenter, names[i]);
    }
}

// ================= HsvPlane =================
HsvPlane::HsvPlane() { setFixedSize(240, 200); setCursor(Qt::CrossCursor); }
void HsvPlane::setColor(const QColor &c) {
    float h, s, v, a; c.getHsvF(&h, &s, &v, &a);
    if (h >= 0) h_ = qMax(0.0f, h);   // сірі кольори мають hue = -1 — лишаємо попередній відтінок
    s_ = s; v_ = v; update();
}
void HsvPlane::apply(const QPointF &pos) {
    if (drag_ == 1) {
        QRectF r = plane();
        s_ = qBound(0.0, (pos.x() - r.left()) / r.width(), 1.0);
        v_ = 1 - qBound(0.0, (pos.y() - r.top()) / r.height(), 1.0);
    } else if (drag_ == 2) h_ = qBound(0.0, pos.x() / 240, 0.999);
    update(); emit changed();
}
void HsvPlane::mousePressEvent(QMouseEvent *e) {
    drag_ = plane().contains(e->position()) ? 1 : (e->position().y() >= 174 ? 2 : 0);
    if (drag_) apply(e->position());
}
void HsvPlane::mouseMoveEvent(QMouseEvent *e) { if (drag_) apply(e->position()); }
void HsvPlane::paintEvent(QPaintEvent *) {
    QPainter p(this); p.setRenderHint(QPainter::Antialiasing);
    QRectF r = plane();
    QPainterPath path; path.addRoundedRect(r, 8, 8); p.setClipPath(path);
    p.fillRect(r, QColor::fromHsvF(h_, 1, 1));
    QLinearGradient g(r.left(), 0, r.right(), 0); g.setColorAt(0, QColor(255, 255, 255)); g.setColorAt(1, QColor(255, 255, 255, 0));
    p.fillRect(r, QBrush(g));
    g = QLinearGradient(0, r.top(), 0, r.bottom()); g.setColorAt(0, QColor(0, 0, 0, 0)); g.setColorAt(1, QColor(0, 0, 0));
    p.fillRect(r, QBrush(g)); p.setClipping(false);
    QRectF b = bar(); QPainterPath bp; bp.addRoundedRect(b, 8, 8); p.setClipPath(bp);
    g = QLinearGradient(b.left(), 0, b.right(), 0);
    for (int i = 0; i < 7; i++) g.setColorAt(i / 6.0, QColor::fromHsvF(qMin(i / 6.0, 0.999), 1, 1));
    p.fillRect(b, QBrush(g)); p.setClipping(false);
    p.setBrush(Qt::NoBrush);
    QPointF c(r.left() + s_ * r.width(), r.top() + (1 - v_) * r.height());
    p.setPen(QPen(Qt::white, 2)); p.drawEllipse(c, 7, 7);
    p.setPen(QPen(QColor(0, 0, 0, 120), 1)); p.drawEllipse(c, 8.5, 8.5);
    double hx = qBound(8.0, h_ * 240, 232.0);   // виправлення: бігунок відтінку не вилазить за краї смуги
    p.setPen(QPen(Qt::white, 2)); p.setBrush(QColor::fromHsvF(h_, 1, 1)); p.drawEllipse(QPointF(hx, b.center().y()), 8, 8);
}

// ================= AccentColorDialog =================
AccentColorDialog::AccentColorDialog(const QString &start, QWidget *parent) : QDialog(parent) {
    setWindowTitle("Свій акцентний колір");
    setModal(true);
    auto *lay = new QVBoxLayout(this); lay->setContentsMargins(20, 18, 20, 18); lay->setSpacing(12);
    plane_ = new HsvPlane; lay->addWidget(plane_, 0, Qt::AlignHCenter);
    auto *row = new QHBoxLayout; row->setSpacing(10);
    swatch_ = new QLabel; swatch_->setFixedSize(40, 30);
    hex_ = new QLineEdit; hex_->setMaxLength(7); hex_->setPlaceholderText("#rrggbb"); hex_->setFixedWidth(110);
    row->addWidget(swatch_); row->addWidget(hex_); row->addStretch();
    lay->addLayout(row);
    static const QStringList GRID{"#0a84ff", "#5e5ce6", "#bf5af2", "#a550a7", "#f74f9e", "#ff375f", "#ff5257", "#f7821b",
                                  "#ffc600", "#a8d84a", "#62ba46", "#30d158", "#30b0c7", "#64d2ff", "#8c8c8c", "#ffffff"};
    auto *grid = new QGridLayout; grid->setSpacing(6);
    for (int i = 0; i < GRID.size(); i++) {
        auto *b = new QPushButton; b->setFixedSize(24, 24); b->setCursor(Qt::PointingHandCursor);
        b->setToolTip(GRID[i]);
        b->setStyleSheet(QString("QPushButton { background: %1; border: 1px solid rgba(128,128,128,0.5); border-radius: 12px; }").arg(GRID[i]));
        QString col = GRID[i];
        connect(b, &QPushButton::clicked, this, [this, col] { setHex(col); });
        grid->addWidget(b, i / 8, i % 8);
    }
    lay->addLayout(grid);
    auto *btns = new QHBoxLayout; btns->addStretch();
    btns->addWidget(new LinkButton("Скасувати", [this] { reject(); }));
    auto *ok = accentButton("Застосувати"); connect(ok, &QPushButton::clicked, this, &QDialog::accept);
    btns->addWidget(ok);
    lay->addLayout(btns);
    connect(plane_, &HsvPlane::changed, this, &AccentColorDialog::show_);
    connect(hex_, &QLineEdit::editingFinished, this, [this] { setHex(hex_->text()); });
    setHex(isHex6(start, true) ? start : "#0a84ff");
}
void AccentColorDialog::show_() {
    QString n = plane_->color().name();
    swatch_->setStyleSheet(QString("background: %1; border-radius: 8px; border: 1px solid rgba(128,128,128,0.5);").arg(n));
    if (!hex_->hasFocus()) hex_->setText(n);
}
void AccentColorDialog::setHex(const QString &text) {
    QString t = text.trimmed();
    if (isHex6(t, false)) t = "#" + t;
    if (isHex6(t, true)) { plane_->setColor(QColor(t)); hex_->setText(t.toLower()); }
    show_();
}

// ================= AccentPicker =================
static QList<QPointer<AccentPicker>> &accentPickers() { static QList<QPointer<AccentPicker>> l; return l; }
static const QStringList ACCENT_COLORS{"#0a84ff", "#a550a7", "#f74f9e", "#ff5257", "#f7821b", "#ffc600", "#62ba46", "#8c8c8c"};

AccentPicker::AccentPicker(MeguminSettings *owner, QWidget *parent) : QWidget(parent), owner_(owner) {
    accentPickers() << this;
    setFixedSize(26 * (ACCENT_COLORS.size() + 2) + 4, 30);
    setCursor(Qt::PointingHandCursor);
    setToolTip("Перший — колір із шпалер (pywal), останній — свій колір");
    connect(owner, &MeguminSettings::accentChanged, this, qOverload<>(&QWidget::update));
}
void AccentPicker::mousePressEvent(QMouseEvent *e) {
    int i = int(e->position().x() / 26);
    int n = ACCENT_COLORS.size();
    if (i == 0) owner_->setAccentFromWal(true);
    else if (i >= 1 && i <= n) owner_->setCustomAccent(ACCENT_COLORS[i - 1]);
    else if (i == n + 1) pickAccentColor(owner_);
    update(); refreshAccentViews(owner_);
}
void AccentPicker::paintEvent(QPaintEvent *) {
    QPainter p(this); p.setRenderHint(QPainter::Antialiasing);
    QString mode = owner_->settings.value("accent_mode").toString("wal");
    QString cur = owner_->accentColor.toLower();
    QStringList lower; for (const QString &c : ACCENT_COLORS) lower << c.toLower();
    int n = ACCENT_COLORS.size();
    for (int i = 0; i < n + 2; i++) {
        QPointF c(13 + i * 26, 15);
        bool sel;
        if (i == 0) {
            QLinearGradient g(c - QPointF(8, 8), c + QPointF(8, 8));
            g.setColorAt(0, QColor("#ff5f9e")); g.setColorAt(0.5, QColor("#a56bff")); g.setColorAt(1, QColor("#3fb6ff"));
            p.setBrush(QBrush(g)); sel = mode != "custom";
        } else if (i <= n) {
            p.setBrush(QColor(ACCENT_COLORS[i - 1])); sel = mode == "custom" && cur == lower[i - 1];
        } else {
            sel = mode == "custom" && !lower.contains(cur);
            p.setBrush(sel ? QColor(owner_->accentColor) : T.ctrl);
        }
        p.setPen(QPen(QColor(0, 0, 0, 40), 0.8));
        p.drawEllipse(c, 9, 9);
        if (i == n + 1 && !sel) {
            p.setPen(T.text); QFont f = uiFont(13, QFont::Bold); p.setFont(f);
            p.drawText(QRectF(c.x() - 9, c.y() - 10, 18, 18), Qt::AlignCenter, "+");
        }
        if (sel) { p.setPen(Qt::NoPen); p.setBrush(Qt::white); p.drawEllipse(c, 3, 3); }
    }
}

// ================= AvatarPicker =================
AvatarPicker::AvatarPicker(QWidget *parent) : QDialog(parent) {
    setWindowTitle("Вибрати фото");
    resize(940, 600);
    auto *root = new QHBoxLayout(this); root->setContentsMargins(12, 12, 12, 12); root->setSpacing(12);

    auto *side = new QVBoxLayout; side->setSpacing(2);
    auto *t = new QLabel("Місця"); t->setProperty("role", "sidegroup"); side->addWidget(t);
    QString home = homePath();
    struct Place { QString name, glyph, color, path; };
    QList<Place> places{{"Домівка", GL(U"\U000F02DC"), "#8e8e93", home}, {"Зображення", G::image, "#32ade6", home + "/Pictures"},
                        {"Завантаження", GL(U"\U000F01DA"), "#0a84ff", home + "/Downloads"}, {"Робочий стіл", G::monitor, "#8e8e93", home + "/Desktop"},
                        {"Документи", GL(U"\U000F0219"), "#ff9f0a", home + "/Documents"}, {"Диск /", GL(U"\U000F02CA"), "#636366", "/"}};
    for (const QString &base : {"/run/media/" + qEnvironmentVariable("USER"), QString("/mnt"), QString("/media")}) {
        for (const QFileInfo &d : QDir(base).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
            if (d.isReadable()) places.append({d.fileName(), GL(U"\U000F02CA"), "#30d158", d.absoluteFilePath()});
    }
    for (const Place &pl : places) {
        if (!QFileInfo(pl.path).isDir()) continue;
        auto *it = new SidebarItem(places_.size(), pl.glyph, pl.color, pl.name);
        connect(it, &SidebarItem::clicked, this, &AvatarPicker::openPlace);
        places_.append({it, pl.path});
        side->addWidget(it);
    }
    side->addStretch();
    auto *sw = new QWidget; sw->setLayout(side); sw->setFixedWidth(200);
    root->addWidget(sw);

    auto *mid = new QVBoxLayout; mid->setSpacing(6);
    auto *bar = new QHBoxLayout; bar->setSpacing(2);
    backBtn_ = new NavButton(G::left, [this] { goBack(); });
    upBtn_ = new NavButton(GL(U"\U000F005D"), [this] { goUp(); });   // стрілка вгору
    pathLbl_ = new QLabel; pathLbl_->setProperty("role", "h1");
    pathLbl_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);   // виправлення: довгий шлях скорочується, не розпирає вікно
    countLbl_ = new QLabel; countLbl_->setProperty("role", "desc");
    bar->addWidget(backBtn_); bar->addWidget(upBtn_); bar->addSpacing(6);
    bar->addWidget(pathLbl_, 1); bar->addWidget(countLbl_);
    mid->addLayout(bar);
    grid_ = new QListView; grid_->setObjectName("wp");
    grid_->setViewMode(QListView::IconMode);
    grid_->setIconSize(QSize(128, 88)); grid_->setGridSize(QSize(146, 128)); grid_->setSpacing(4);
    grid_->setResizeMode(QListView::Adjust); grid_->setUniformItemSizes(true);
    grid_->setMovement(QListView::Static); grid_->setWordWrap(true);
    grid_->setTextElideMode(Qt::ElideMiddle);
    grid_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    model_ = new PhotoModel(this);
    grid_->setModel(model_);
    connect(grid_->selectionModel(), &QItemSelectionModel::currentChanged, this, [this](const QModelIndex &cur) { select(cur); });
    connect(grid_, &QListView::doubleClicked, this, &AvatarPicker::activate);
    mid->addWidget(grid_, 1);
    root->addLayout(mid, 1);

    auto *right = new QVBoxLayout; right->setSpacing(10);
    preview_ = new QLabel; preview_->setFixedSize(180, 180); preview_->setAlignment(Qt::AlignCenter);
    right->addSpacing(20); right->addWidget(preview_, 0, Qt::AlignHCenter);
    nameLbl_ = new QLabel("Оберіть фото"); nameLbl_->setProperty("role", "desc");
    nameLbl_->setWordWrap(true); nameLbl_->setAlignment(Qt::AlignCenter);
    right->addWidget(nameLbl_);
    right->addStretch();
    auto *btns = new QHBoxLayout;
    btns->addWidget(new LinkButton("Скасувати", [this] { reject(); }));
    okBtn_ = accentButton("Вибрати", "QPushButton:disabled { background: rgba(128,128,128,0.35); color: rgba(255,255,255,0.5); }");
    okBtn_->setEnabled(false);
    connect(okBtn_, &QPushButton::clicked, this, &AvatarPicker::acceptChoice);
    btns->addWidget(okBtn_);
    right->addLayout(btns);
    auto *rw = new QWidget; rw->setLayout(right); rw->setFixedWidth(210);
    root->addWidget(rw);
    drawPreview({});
    QString start = home + "/Pictures";
    openFolder(QFileInfo(start).isDir() ? start : home, false);
}
void AvatarPicker::openPlace(int i) { if (i >= 0 && i < places_.size()) openFolder(places_[i].second); }
void AvatarPicker::goUp() {
    QString c = cwd; while (c.size() > 1 && c.endsWith('/')) c.chop(1);
    QString parent = QFileInfo(c).dir().absolutePath();
    if (parent != cwd) openFolder(parent);
}
void AvatarPicker::goBack() { if (!back_.isEmpty()) openFolder(back_.takeLast(), false); }
void AvatarPicker::activate(const QModelIndex &idx) {
    if (!idx.isValid()) return;
    QString path = model_->items[idx.row()];
    if (QFileInfo(path).isDir()) openFolder(path); else { select(idx); acceptChoice(); }
}
void AvatarPicker::openFolder(const QString &path, bool record) {
    QDir d(path);
    if (!d.isReadable()) { countLbl_->setText("немає доступу"); return; }
    if (record && !cwd.isEmpty() && cwd != path) back_ << cwd;
    cwd = path;
    static const QStringList EXT{"png", "jpg", "jpeg", "webp", "bmp", "gif"};
    QStringList dirs, imgs;
    QFileInfoList all = d.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase);   // приховані (.name) пропускаємо
    for (const QFileInfo &fi : all) {
        if (fi.fileName().startsWith('.')) continue;
        if (fi.isDir()) dirs << fi.absoluteFilePath();
        else if (fi.isFile() && EXT.contains(fi.suffix().toLower())) imgs << fi.absoluteFilePath();
    }
    model_->updateItems(dirs + imgs);
    grid_->scrollToTop();
    QString shown = path.startsWith(homePath()) ? "~" + path.mid(homePath().size()) : path;
    pathLbl_->setToolTip(shown);
    pathLbl_->setText(QFontMetrics(pathLbl_->font()).elidedText(shown, Qt::ElideMiddle, 420));
    countLbl_->setText(QString("%1 фото").arg(imgs.size()) + (dirs.isEmpty() ? "" : QString(" · %1 тек").arg(dirs.size())));
    backBtn_->setEnabled(!back_.isEmpty()); upBtn_->setEnabled(path != "/");
    backBtn_->update(); upBtn_->update();
    for (auto &pl : places_) { pl.first->selected = QDir::cleanPath(pl.second) == QDir::cleanPath(path); pl.first->update(); }
    chosen.clear(); okBtn_->setEnabled(false); nameLbl_->setText("Оберіть фото"); drawPreview({});
}
void AvatarPicker::select(const QModelIndex &idx) {
    if (!idx.isValid()) return;
    QString path = model_->items[idx.row()];
    if (QFileInfo(path).isDir()) {
        chosen.clear(); okBtn_->setEnabled(false);
        nameLbl_->setText(QFileInfo(path).fileName() + " — подвійний клік, щоб відкрити"); drawPreview({});
        return;
    }
    chosen = path; okBtn_->setEnabled(true);
    nameLbl_->setText(QFileInfo(path).fileName());
    drawPreview(path);
}
void AvatarPicker::drawPreview(const QString &path) {
    const int S = 180;
    QPixmap img(S, S); img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing); p.setRenderHint(QPainter::SmoothPixmapTransform);
    QPainterPath circle; circle.addEllipse(QRectF(4, 4, S - 8, S - 8));
    QPixmap src = path.isEmpty() ? QPixmap() : QPixmap(path);
    if (!src.isNull()) {
        p.setClipPath(circle);
        QPixmap sc = src.scaled(S, S, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        p.drawPixmap((S - sc.width()) / 2, (S - sc.height()) / 2, sc);
        p.setClipping(false);
    } else {
        p.setPen(Qt::NoPen); p.setBrush(T.ctrl); p.drawPath(circle);
        QFont f(ICON_FONT); f.setPixelSize(64); p.setFont(f); p.setPen(T.text2);
        p.drawText(QRectF(0, 0, S, S), Qt::AlignCenter, G::account);
    }
    p.setPen(QPen(QColor(255, 255, 255, 150), 3)); p.setBrush(Qt::NoBrush);
    p.drawEllipse(QRectF(5, 5, S - 10, S - 10));
    p.end();
    preview_->setPixmap(img);
}

// ================= ImageCropperDialog =================
ImageCropperDialog::ImageCropperDialog(const QString &imagePath, const QString &accentCol, bool dark, QWidget *parent) : QDialog(parent) {
    setWindowTitle("Обрізати аватарку");
    setFixedSize(540, 600);
    QString bg = dark ? "#242424" : "#F5F5F5", tc = dark ? "white" : "black";
    setStyleSheet(QString("QDialog { background-color: %1; color: %2; }").arg(bg, tc));
    auto *layout = new QVBoxLayout(this);
    auto *lbl = new QLabel("Натисни і тягни мишкою, щоб виділити квадрат:");
    lbl->setStyleSheet(QString("font-weight: bold; font-size: 14px; color: %1;").arg(tc));
    layout->addWidget(lbl);
    orig_ = QPixmap(imagePath);
    disp_ = orig_.scaled(500, 480, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    img_ = new QLabel; img_->setPixmap(disp_); img_->setFixedSize(disp_.size());
    img_->setCursor(Qt::CrossCursor);
    auto *il = new QHBoxLayout; il->addStretch(); il->addWidget(img_); il->addStretch();
    layout->addLayout(il);
    layout->addStretch();
    auto *bl = new QHBoxLayout; bl->addStretch();
    auto *cancel = new QPushButton("Скасувати"), *save = new QPushButton("Зберегти");
    cancel->setStyleSheet(QString("QPushButton { background-color: rgba(100,100,100,0.3); color: %1; border-radius: 8px; padding: 8px 16px; border: none; font-weight: bold; }").arg(tc));
    save->setStyleSheet(QString("QPushButton { background-color: %1; color: white; border-radius: 8px; padding: 8px 16px; border: none; font-weight: bold; }").arg(accentCol));
    cancel->setCursor(Qt::PointingHandCursor); save->setCursor(Qt::PointingHandCursor);
    bl->addWidget(cancel); bl->addWidget(save);
    layout->addLayout(bl);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(save, &QPushButton::clicked, this, &QDialog::accept);
    band_ = new QRubberBand(QRubberBand::Rectangle, img_);
    int s = qMin(disp_.width(), disp_.height());
    band_->setGeometry((disp_.width() - s) / 2, (disp_.height() - s) / 2, s, s);
    band_->show();
    img_->installEventFilter(this);
    save->setEnabled(valid());   // виправлення: з нечитабельним файлом «Зберегти» не активне (раніше — ділення на нуль)
}
bool ImageCropperDialog::eventFilter(QObject *o, QEvent *e) {
    if (o != img_) return QDialog::eventFilter(o, e);
    auto *me = dynamic_cast<QMouseEvent *>(e);
    if (e->type() == QEvent::MouseButtonPress && me) {
        origin_ = me->position().toPoint(); band_->setGeometry(QRect(origin_, QSize())); dragging_ = true; return true;
    } else if (e->type() == QEvent::MouseMove && me && dragging_) {
        QPoint diff = me->position().toPoint() - origin_;
        int side = qMin(qAbs(diff.x()), qAbs(diff.y()));
        int x = diff.x() > 0 ? origin_.x() : origin_.x() - side, y = diff.y() > 0 ? origin_.y() : origin_.y() - side;
        band_->setGeometry(QRect(x, y, side, side).intersected(img_->rect()));
        return true;
    } else if (e->type() == QEvent::MouseButtonRelease) { dragging_ = false; return true; }
    return QDialog::eventFilter(o, e);
}
QPixmap ImageCropperDialog::croppedImage() const {
    if (orig_.isNull() || disp_.isNull()) return {};
    QRect rect = band_->geometry();
    if (rect.width() < 4 || rect.height() < 4) { int s = qMin(disp_.width(), disp_.height()); rect = QRect((disp_.width() - s) / 2, (disp_.height() - s) / 2, s, s); }   // виправлення: порожнє виділення → центральний квадрат
    double rx = double(orig_.width()) / disp_.width(), ry = double(orig_.height()) / disp_.height();
    QRect o(int(rect.x() * rx), int(rect.y() * ry), int(rect.width() * rx), int(rect.height() * ry));
    return orig_.copy(o).scaled(256, 256, Qt::KeepAspectRatio, Qt::SmoothTransformation);
}

// ================= вільні функції =================
void pickAccentColor(MeguminSettings *s) {
    AccentColorDialog dlg(s->accentColor, s);
    if (dlg.exec()) s->setCustomAccent(dlg.value());
}

void refreshAccentViews(MeguminSettings *) {
    // Єдине джерело акценту: обидва блоки («Вигляд» і «Піксельні шпалери») перемальовуються й оновлюють прев'ю
    for (auto &w : accentPickers()) if (w) w->update();
    if (g_accentRefreshHook) g_accentRefreshHook();
}

void setSddmAvatar(MeguminSettings *s) {
    AvatarPicker picker(s);
    if (picker.exec() != QDialog::Accepted || picker.chosen.isEmpty()) return;
    ImageCropperDialog dlg(picker.chosen, s->accentColor, s->value("dark_theme", true).toBool(), s);
    if (!dlg.valid()) { notify("Помилка", "Не вдалося прочитати зображення"); return; }
    if (dlg.exec() != QDialog::Accepted) return;
    QPixmap cropped = dlg.croppedImage();
    if (cropped.isNull() || !cropped.save(hp(".face.icon"), "PNG")) {
        spawn("notify-send", {"-u", "critical", "Помилка", "Деталі: Немає прав для запису у файл .face.icon"});
        return;
    }
    cropped.save(hp(".face"), "PNG");
    s->installSddmAvatar(cropped);
    s->account->reload();
    QDir().mkpath(QFileInfo(PROFILE_AVATAR).absolutePath());
    cropped.save(PROFILE_AVATAR, "PNG");
    if (g_avatarChangedHook) g_avatarChangedHook();
    spawn("notify-send", {"Аватарку встановлено", "Наступного разу в SDDM буде нове фото"});
}
