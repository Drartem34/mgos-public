#include "cards.h"
#include <pwd.h>
#include <unistd.h>
#include <sys/utsname.h>

// ---------------- SettingRow ----------------
SettingRow::SettingRow(const QString &t, const QString &d, QWidget *c, std::function<void()> onClick, IModePreview *pv, const QString &pm)
    : title(t), description(d), control(c), onClick_(std::move(onClick)), preview_(pv), previewMode_(pm) {
    setMinimumHeight(d.isEmpty() ? 44 : 52);
    if (onClick_ || qobject_cast<MeguminSwitch *>(c)) setCursor(Qt::PointingHandCursor);
    auto *lay = new QHBoxLayout(this);
    lay->setContentsMargins(14, 7, 14, 7);
    lay->setSpacing(12);
    auto *tl = new QVBoxLayout;
    tl->setSpacing(1);
    tl->setAlignment(Qt::AlignVCenter);
    auto *tlbl = new QLabel(t);
    tlbl->setProperty("role", "row");
    tlbl->setWordWrap(true);   // виправлення: довга назва переносилась за межі й наповзала на контрол
    tl->addWidget(tlbl);
    if (!d.isEmpty()) {
        descLbl = new QLabel(d);
        descLbl->setProperty("role", "desc");
        descLbl->setWordWrap(true);
        tl->addWidget(descLbl);
    }
    lay->addLayout(tl, 1);
    if (c) lay->addWidget(c, 0, Qt::AlignVCenter | Qt::AlignRight);
    else if (onClick_) {
        auto *ch = new QLabel(G::chev);
        ch->setProperty("role", "chev");
        lay->addWidget(ch);
    }
}
void SettingRow::setDescription(const QString &d) {
    description = d;
    if (descLbl) descLbl->setText(d);
}
void SettingRow::flash() { flash_ = true; update(); QTimer::singleShot(1800, this, [this] { flash_ = false; update(); }); }
void SettingRow::enterEvent(QEnterEvent *) { hover_ = true; if (preview_ && !previewMode_.isEmpty()) preview_->setMode(previewMode_); update(); }
void SettingRow::leaveEvent(QEvent *) { hover_ = false; update(); }
void SettingRow::paintEvent(QPaintEvent *) {
    if (!flash_ && !(hover_ && onClick_)) return;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(flash_ ? tint(accent(), 60) : T.hover);
    p.drawRoundedRect(QRectF(rect()).adjusted(4, 2, -4, -2), 8, 8);
}
// Клікабельний рядок мусить «забрати» натискання: інакше воно доходить до вікна, що починає startSystemMove,
// композитор захоплює курсор і release (а з ним дія рядка) не приходить.
void SettingRow::mousePressEvent(QMouseEvent *e) {
    if (onClick_ || qobject_cast<MeguminSwitch *>(control)) { e->accept(); return; }
    QWidget::mousePressEvent(e);
}
void SettingRow::mouseReleaseEvent(QMouseEvent *e) {
    if (e->button() == Qt::LeftButton && rect().contains(e->position().toPoint())) {
        if (onClick_) onClick_();
        else if (auto *sw = qobject_cast<MeguminSwitch *>(control)) sw->click();
    }
    QWidget::mouseReleaseEvent(e);
}

// ---------------- GroupCard / HeroCard / PixelColorPicker / PixelPreviewCard ----------------
GroupCard::GroupCard(const QList<SettingRow *> &rows) {
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 2, 0, 2);
    lay->setSpacing(0);
    for (auto *r : rows) { rows_ << r; lay->addWidget(r); }
}
GroupCard::GroupCard(const QList<QWidget *> &widgets) : rows_(widgets) {
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 2, 0, 2);
    lay->setSpacing(0);
    for (auto *w : widgets) lay->addWidget(w);
}
void GroupCard::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(T.card_border, 1));
    p.setBrush(T.card);
    p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 12, 12);
    p.setPen(QPen(T.sep, 1));
    QList<QWidget *> vis;
    for (auto *r : rows_) if (!r->isHidden()) vis << r;
    for (int i = 0; i + 1 < vis.size(); i++) {
        qreal y = vis[i]->geometry().bottom() + 0.5;
        p.drawLine(QPointF(14, y), QPointF(width() - 14, y));
    }
}

const QStringList PixelColorPicker::COLORS = {
    "#0a84ff", "#5e5ce6", "#a550a7", "#f74f9e", "#ff5257", "#f7821b", "#ffc600", "#62ba46", "#30b0c7"
};
PixelColorPicker::PixelColorPicker(const QString &cur, std::function<void(const QString &)> onPick, QWidget *parent)
    : QWidget(parent), current(cur.toLower()), onPick_(std::move(onPick)) {
    setFixedSize(26 * (COLORS.size() + 1) + 4, 30);
    setCursor(Qt::PointingHandCursor);
    setToolTip("Перший — як акцент системи");
}
void PixelColorPicker::mousePressEvent(QMouseEvent *e) {
    int i = int(e->position().x() / 26.0);
    if (i >= 0 && i <= COLORS.size()) {
        current = (i == 0) ? QString() : COLORS[i - 1].toLower();
        update();
        if (onPick_) onPick_(current);
    }
}
void PixelColorPicker::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    for (int i = 0; i <= COLORS.size(); i++) {
        QPointF c(13 + i * 26, 15);
        bool sel = false;
        if (i == 0) {
            QLinearGradient g(c - QPointF(8, 8), c + QPointF(8, 8));
            g.setColorAt(0, QColor("#ff5f9e")); g.setColorAt(0.5, QColor("#a56bff")); g.setColorAt(1, QColor("#3fb6ff"));
            p.setBrush(QBrush(g));
            sel = current.isEmpty();
        } else {
            p.setBrush(QColor(COLORS[i - 1]));
            sel = current == COLORS[i - 1].toLower();
        }
        p.setPen(QPen(QColor(0, 0, 0, 40), 0.8));
        p.drawEllipse(c, 9, 9);
        if (sel) {
            p.setBrush(Qt::NoBrush); p.setPen(QPen(T.text, 2));
            p.drawEllipse(c, 12, 12);
        }
    }
}

PixelPreviewCard::PixelPreviewCard(const QString &s, const QString &n, std::function<void(const QString &)> onClick, QWidget *parent)
    : QAbstractButton(parent), sid(s), name(n) {
    setFixedSize(200, 140);
    setCursor(Qt::PointingHandCursor);
    connect(this, &QAbstractButton::clicked, this, [this, onClick] { if (onClick) onClick(sid); });
}
void PixelPreviewCard::setImage(const QString &path) {
    QPixmap pm(path);
    pix_ = pm.isNull() ? QPixmap() : pm;
    update();
}
void PixelPreviewCard::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QRectF r(2, 2, width() - 4, 112);
    QPainterPath path; path.addRoundedRect(r, 12, 12);
    p.setClipPath(path);
    if (!pix_.isNull()) p.drawPixmap(r.toRect(), pix_);
    else p.fillRect(r, T.ctrl);
    p.setClipping(false);
    p.setPen(active ? QPen(accent(), 3) : QPen(QColor(0, 0, 0, 50), 1));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(r, 12, 12);
    p.setPen(T.text);
    p.setFont(uiFont(12, active ? QFont::Bold : QFont::Normal));
    p.drawText(QRectF(0, 118, width(), 20), Qt::AlignCenter, (active ? QString::fromUtf8("✓ ") : QString()) + name);
}

HeroCard::HeroCard(const QString &glyph, const QString &color, const QString &title, const QString &desc, QWidget *control)
    : glyph_(glyph), color_(color) {
    auto *lay = new QHBoxLayout(this);
    lay->setContentsMargins(84, 14, 16, 14);
    auto *tl = new QVBoxLayout;
    tl->setSpacing(3);
    auto *t = new QLabel(title); t->setProperty("role", "hero");
    auto *d = new QLabel(desc); d->setProperty("role", "herodesc"); d->setWordWrap(true);
    tl->addWidget(t); tl->addWidget(d);
    lay->addLayout(tl, 1);
    if (control) lay->addWidget(control, 0, Qt::AlignVCenter);
    setMinimumHeight(86);
}
void HeroCard::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(T.card_border, 1));
    p.setBrush(T.card);
    p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 12, 12);
    qreal s = 54;
    draw_squircle_icon(p, QRectF(16, (height() - s) / 2, s, s), glyph_, QColor(color_));
}

// ---------------- Sidebar / window chrome ----------------
SidebarItem::SidebarItem(int i, const QString &g, const QString &c, const QString &t) : index(i), glyph_(g), color_(c), text_(t) {
    setFixedHeight(32);
    setCursor(Qt::PointingHandCursor);
}
void SidebarItem::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QRectF r = QRectF(rect()).adjusted(8, 1, -8, -1);
    if (selected || hover_) {
        p.setPen(Qt::NoPen);
        p.setBrush(selected ? accent() : T.hover);
        p.drawRoundedRect(r, 9, 9);
    }
    draw_squircle_icon(p, QRectF(r.left() + 7, r.top() + 4, 22, 22), glyph_, QColor(color_), 13);
    p.setFont(uiFont(13));
    p.setPen(selected ? QColor("white") : T.text);
    // виправлення: довгі назви («Піксельні шпалери», «Панелі та віджети») обрізались без «…»
    QString el = QFontMetrics(p.font()).elidedText(text_, Qt::ElideRight, int(r.width() - 44));
    p.drawText(QRectF(r.left() + 38, r.top(), r.width() - 40, r.height()), Qt::AlignVCenter | Qt::AlignLeft, el);
}

TrafficLights::TrafficLights(QWidget *win) : win_(win) {
    setFixedSize(16, 16);
    setCursor(Qt::PointingHandCursor);
}
void TrafficLights::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QPointF ctr(7, 8);
    p.setPen(QPen(QColor(0, 0, 0, 40), 0.6));
    p.setBrush(QColor("#ff5f57"));
    p.drawEllipse(ctr, 6.5, 6.5);
    if (hover_) {
        QFont f = uiFont(11, QFont::Bold);
        p.setFont(f);
        p.setPen(QColor(0, 0, 0, 150));
        p.drawText(QRectF(ctr.x() - 7, ctr.y() - 8, 14, 15), Qt::AlignCenter, QString::fromUtf8("×"));
    }
}

NavButton::NavButton(const QString &g, std::function<void()> cb) : glyph_(g) {
    setFixedSize(30, 28);
    setCursor(Qt::PointingHandCursor);
    connect(this, &QAbstractButton::clicked, this, [cb] { if (cb) cb(); });
}
void NavButton::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (underMouse() && isEnabled()) {
        p.setPen(Qt::NoPen); p.setBrush(T.hover);
        p.drawRoundedRect(QRectF(rect()), 8, 8);
    }
    QFont f(ICON_FONT); f.setPixelSize(18); p.setFont(f);
    p.setPen(isEnabled() ? T.text : tint(T.text2, 110));
    p.drawText(QRectF(rect()), Qt::AlignCenter, glyph_);
}

// ---------------- Профіль ----------------
const QString PROFILE_AVATAR = QDir::homePath() + "/.config/megumin-os/avatar.png";

QJsonObject profile_info() {
    QJsonObject s = readJsonFile(hp(".config/megumin-os/settings.json"));
    QString user = qEnvironmentVariable("USER", "user"), gecos;
    if (struct passwd *pw = getpwuid(getuid())) {
        user = QString::fromLocal8Bit(pw->pw_name);
        gecos = QString::fromLocal8Bit(pw->pw_gecos).split(',').value(0).trimmed();
    }
    QString osname = "mgOS";
    for (const QString &ln : readText("/etc/os-release").split('\n'))
        if (ln.startsWith("PRETTY_NAME=")) { osname = ln.mid(12).trimmed(); osname.remove('"'); break; }
    struct utsname u; QString host, kern;
    if (uname(&u) == 0) { host = u.nodename; kern = u.release; }
    QString pn = s.value("profile_name").toString().trimmed();
    return QJsonObject{{"name", !pn.isEmpty() ? pn : (!gecos.isEmpty() ? gecos : user)}, {"user", user}, {"host", host},
                       {"os", osname}, {"kernel", kern}, {"email", s.value("profile_email").toString().trimmed()},
                       {"bio", s.value("profile_bio").toString().trimmed()}};
}

AccountCard::AccountCard(std::function<void()> onClick) : onClick_(std::move(onClick)) {
    setFixedHeight(54);
    setCursor(Qt::PointingHandCursor);
    reload();
}
void AccountCard::reload() {
    pix_ = QPixmap(hp(".face.icon"));
    name_ = profile_info().value("name").toString();
    update();
}
static void drawAvatar(QPainter &p, const QRectF &r, const QPixmap &pix, const QString &name, int px) {
    QPainterPath path; path.addEllipse(r);
    if (!pix.isNull()) {
        p.save(); p.setClipPath(path);
        p.drawPixmap(r.toRect(), pix.scaled(int(r.width() * 2), int(r.height() * 2), Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
        p.restore();
    } else {
        QLinearGradient g(r.topLeft(), r.bottomLeft());
        g.setColorAt(0, QColor("#a1a1a6")); g.setColorAt(1, QColor("#6e6e73"));
        p.setPen(Qt::NoPen); p.setBrush(QBrush(g)); p.drawEllipse(r);
        p.setFont(uiFont(px, QFont::Bold)); p.setPen(QColor("white"));
        p.drawText(r, Qt::AlignCenter, name.left(1).toUpper());
    }
}
void AccountCard::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    if (selected) {
        p.setPen(Qt::NoPen); p.setBrush(T.hover);
        p.drawRoundedRect(QRectF(rect()).adjusted(6, 2, -6, -2), 10, 10);
    }
    drawAvatar(p, QRectF(14, 9, 36, 36), pix_, name_, 16);
    QFont f = uiFont(13, QFont::DemiBold);
    p.setFont(f); p.setPen(T.text);
    p.drawText(QRectF(60, 9, width() - 64, 19), Qt::AlignVCenter, QFontMetrics(f).elidedText(name_, Qt::ElideRight, width() - 64));
    p.setFont(uiFont(11)); p.setPen(T.text2);
    p.drawText(QRectF(60, 27, width() - 64, 17), Qt::AlignVCenter, QString::fromUtf8("Обліковий запис mgOS"));
}

ProfileCard::ProfileCard(std::function<void()> onAvatar) : onAvatar_(std::move(onAvatar)) {
    setMinimumHeight(132);
    setMouseTracking(true);
    reload();
}
void ProfileCard::reload() {
    info_ = profile_info();
    pix_ = QPixmap(QFile::exists(PROFILE_AVATAR) ? PROFILE_AVATAR : hp(".face.icon"));
    update();
}
void ProfileCard::mousePressEvent(QMouseEvent *e) { e->accept(); if (avatarRect().contains(e->position()) && onAvatar_) onAvatar_(); }
void ProfileCard::mouseMoveEvent(QMouseEvent *e) {
    setCursor(avatarRect().contains(e->position()) ? Qt::PointingHandCursor : Qt::ArrowCursor);
}
void ProfileCard::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.setPen(QPen(T.card_border, 1)); p.setBrush(T.card);
    p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 12, 12);
    QRectF r = avatarRect();
    drawAvatar(p, r, pix_, info_.value("name").toString(), 38);
    p.setPen(QPen(accent(), 2.5)); p.setBrush(Qt::NoBrush);
    p.drawEllipse(r.adjusted(-3, -3, 3, 3));
    QRectF b(r.right() - 26, r.bottom() - 26, 28, 28);   // значок «камера/олівець» у куті аватарки
    p.setPen(QPen(T.card, 2.5)); p.setBrush(accent()); p.drawEllipse(b);
    QFont ic(ICON_FONT); ic.setPixelSize(14); p.setFont(ic); p.setPen(QColor("white"));
    p.drawText(b, Qt::AlignCenter, GL(U"\U000F03EB"));
    qreal x = r.right() + 22, w = width() - r.right() - 40;
    QString bio = info_.value("bio").toString();
    qreal y = height() / 2.0 - (bio.isEmpty() ? 30 : 40);
    QFont f = uiFont(22, QFont::Bold);
    p.setFont(f); p.setPen(T.text);
    p.drawText(QRectF(x, y, w, 28), Qt::AlignVCenter, QFontMetrics(f).elidedText(info_.value("name").toString(), Qt::ElideRight, int(w))); y += 30;
    f = uiFont(12); p.setFont(f); p.setPen(T.text2);
    QString email = info_.value("email").toString();
    QString sub = info_.value("user").toString() + "@" + info_.value("host").toString() + (email.isEmpty() ? "" : "  ·  " + email);
    p.drawText(QRectF(x, y, w, 18), Qt::AlignVCenter, QFontMetrics(f).elidedText(sub, Qt::ElideRight, int(w))); y += 19;
    p.drawText(QRectF(x, y, w, 18), Qt::AlignVCenter,
               QString::fromUtf8("%1 · ядро %2").arg(info_.value("os").toString(), info_.value("kernel").toString())); y += 21;
    if (!bio.isEmpty()) {
        p.setPen(T.text);
        p.drawText(QRectF(x, y, w, 18), Qt::AlignVCenter, QFontMetrics(f).elidedText(bio, Qt::ElideRight, int(w)));
    }
}

// ---------------- FadeStackedWidget ----------------
void FadeStackedWidget::fadeTo(int index) {
    if (index == currentIndex()) return;
    // виправлення: швидке перемикання лишало на попередній сторінці напівпрозорий ефект — скидаємо перед новим
    if (anim_) { anim_->stop(); }
    if (eff_) { if (QWidget *w = qobject_cast<QWidget *>(eff_->parent())) w->setGraphicsEffect(nullptr); eff_ = nullptr; }
    setCurrentIndex(index);
    QWidget *widget = currentWidget();
    if (!widget) return;
    eff_ = new QGraphicsOpacityEffect(widget);
    widget->setGraphicsEffect(eff_);   // QWidget бере володіння ефектом
    if (!anim_) anim_ = new QPropertyAnimation(this);
    anim_->setTargetObject(eff_);
    anim_->setPropertyName("opacity");
    anim_->setDuration(180);
    anim_->setStartValue(0.0);
    anim_->setEndValue(1.0);
    anim_->setEasingCurve(QEasingCurve::OutCubic);
    disconnect(anim_, nullptr, nullptr, nullptr);
    connect(anim_, &QPropertyAnimation::finished, this, [this, widget] { widget->setGraphicsEffect(nullptr); eff_ = nullptr; });
    anim_->start();
}
