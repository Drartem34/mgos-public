#include "widgets.h"

// ---------------- MeguminSwitch ----------------
MeguminSwitch::MeguminSwitch(const QString &k, bool state, SaveCb cb, QWidget *parent)
    : QAbstractButton(parent), key(k), cb_(std::move(cb)) {
    setCheckable(true);
    setChecked(state);
    setFixedSize(42, 24);
    setCursor(Qt::PointingHandCursor);
    pos_ = isChecked() ? 1.0 : 0.0;
    anim_ = new QVariantAnimation(this);
    anim_->setDuration(220); anim_->setEasingCurve(QEasingCurve::OutCubic);
    connect(anim_, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { pos_ = v.toReal(); update(); });
    panim_ = new QVariantAnimation(this);
    panim_->setDuration(140); panim_->setEasingCurve(QEasingCurve::OutCubic);
    connect(panim_, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { press_ = v.toReal(); update(); });
    connect(this, &QAbstractButton::toggled, this, [this](bool on) {
        anim_->stop(); anim_->setStartValue(pos_); anim_->setEndValue(on ? 1.0 : 0.0); anim_->start();
    });
    connect(this, &QAbstractButton::clicked, this, [this] { if (cb_) cb_(key, isChecked()); });
}
void MeguminSwitch::mousePressEvent(QMouseEvent *e) {
    panim_->stop(); panim_->setStartValue(press_); panim_->setEndValue(1.0); panim_->start();
    QAbstractButton::mousePressEvent(e);
}
void MeguminSwitch::mouseReleaseEvent(QMouseEvent *e) {
    panim_->stop(); panim_->setStartValue(press_); panim_->setEndValue(0.0); panim_->start();
    QAbstractButton::mouseReleaseEvent(e);
}
void MeguminSwitch::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    qreal w = width(), h = height();
    QColor off = T.track_off, on = accent();
    QColor c(int(off.red() + (on.red() - off.red()) * pos_), int(off.green() + (on.green() - off.green()) * pos_),
             int(off.blue() + (on.blue() - off.blue()) * pos_), int(off.alpha() + (255 - off.alpha()) * pos_));
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    p.drawRoundedRect(QRectF(0, 0, w, h), h / 2, h / 2);
    qreal kh = h - 4, kw = kh + 6 * press_, x = 2 + (w - 4 - kw) * pos_;
    const std::pair<qreal, int> sh[] = {{2.0, 35}, {1.0, 45}};
    for (auto [i, a] : sh) {
        p.setBrush(tint(T.knob_shadow, a));
        p.drawRoundedRect(QRectF(x, 2 + i * 0.6, kw, kh), kh / 2, kh / 2);
    }
    p.setBrush(QColor("white"));
    p.drawRoundedRect(QRectF(x, 2, kw, kh), kh / 2, kh / 2);
}

// ---------------- MacSlider ----------------
MacSlider::MacSlider(int t, QWidget *parent) : QSlider(Qt::Horizontal, parent), ticks(t) {
    setFixedHeight(t ? 30 : 24);
    setCursor(Qt::PointingHandCursor);
}
qreal MacSlider::xFor(int v) const {
    qreal span = qMax(1, maximum() - minimum());
    return 12 + (width() - 24) * (v - minimum()) / span;
}
void MacSlider::drag(qreal x) {
    qreal f = qBound(0.0, (x - 12) / qMax(1, width() - 24), 1.0);
    setValue(int(qRound(minimum() + f * (maximum() - minimum()))));
}
// Виправлення: базовий QSlider при кліку по доріжці додавав pageStep поверх нашого стрибка — керуємо сами.
void MacSlider::mousePressEvent(QMouseEvent *e) {
    if (e->button() != Qt::LeftButton) { e->ignore(); return; }
    setSliderDown(true); drag(e->position().x()); e->accept();
}
void MacSlider::mouseMoveEvent(QMouseEvent *e) {
    if (e->buttons() & Qt::LeftButton) drag(e->position().x());
}
void MacSlider::mouseReleaseEvent(QMouseEvent *e) { setSliderDown(false); e->accept(); }
void MacSlider::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    qreal cy = height() == 30 ? 12 : 12, x0 = 12, x1 = width() - 12, xv = xFor(value());
    p.setPen(Qt::NoPen);
    p.setBrush(T.ctrl);
    p.drawRoundedRect(QRectF(x0 - 2, cy - 2, x1 - x0 + 4, 4), 2, 2);
    p.setBrush(accent());
    p.drawRoundedRect(QRectF(x0 - 2, cy - 2, xv - x0 + 2, 4), 2, 2);
    if (ticks > 1) {
        p.setBrush(T.text2);
        for (int i = 0; i < ticks; i++) {
            qreal tx = x0 + (x1 - x0) * i / (ticks - 1);
            p.drawRoundedRect(QRectF(tx - 1, cy + 9, 2, 5), 1, 1);
        }
    }
    qreal kw = 26, kh = 16;
    QRectF r(xv - kw / 2, cy - kh / 2, kw, kh);
    p.setBrush(tint(T.knob_shadow, 50));
    p.drawRoundedRect(r.translated(0, 1), kh / 2, kh / 2);
    p.setBrush(QColor("white"));
    p.setPen(QPen(QColor(0, 0, 0, 25), 0.6));
    p.drawRoundedRect(r, kh / 2, kh / 2);
}

// ---------------- MeguminSlider ----------------
MeguminSlider::MeguminSlider(const QString &k, int value, int lo, int hi, const QString &suffix, SaveCb cb, const SliderOpts &o, QWidget *parent)
    : QWidget(parent), key(k), suffix_(suffix), fmt_(o.fmt), cb_(std::move(cb)) {
    QBoxLayout *lay;
    if (!o.labels.isEmpty()) lay = new QVBoxLayout(this); else lay = new QHBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(o.labels.isEmpty() ? 10 : 0);
    slider = new MacSlider(o.ticks);
    slider->setRange(lo, hi);
    slider->setValue(value);
    slider->setFixedWidth(o.width);
    lay->addWidget(slider);
    if (!o.labels.isEmpty()) {
        auto *row = new QHBoxLayout;
        row->setContentsMargins(4, 0, 4, 0);
        for (int i = 0; i < o.labels.size(); i++) {
            auto *l = new QLabel(o.labels[i]); l->setProperty("role", "tick");
            row->addWidget(l);
            if (i < o.labels.size() - 1) row->addStretch();
        }
        lay->addLayout(row);
    } else {
        label = new QLabel(text(value));
        label->setProperty("role", "value");
        label->setFixedWidth(52);
        label->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        lay->addWidget(label);
    }
    timer_ = new QTimer(this);
    timer_->setSingleShot(true); timer_->setInterval(250);   // збереження з дебаунсом
    connect(timer_, &QTimer::timeout, this, [this] { if (cb_) cb_(key, slider->value()); });
    connect(slider, &QSlider::valueChanged, this, [this](int v) {
        if (label) label->setText(text(v));
        slider->update();
        timer_->start();
    });
}
QString MeguminSlider::text(int v) const { return fmt_ ? fmt_(v) : QString::number(v) + suffix_; }

// ---------------- SegmentedSelector ----------------
SegmentedSelector::SegmentedSelector(const QString &k, const SegOptions &options, const QString &current, SaveCb cb, QWidget *parent, int segWidth)
    : QWidget(parent), key(k), opts_(options), cb_(std::move(cb)) {
    QStringList ids;
    for (auto &o : opts_) ids << o.first;
    cur_ = ids.contains(current) ? current : ids.value(0);
    QFontMetrics fm(uiFont(12, QFont::Medium));
    int mx = 0;
    for (auto &o : opts_) mx = qMax(mx, fm.horizontalAdvance(o.second));
    segW_ = segWidth ? segWidth : mx + 26;
    setFixedSize(segW_ * opts_.size() + 4, 28);
    setCursor(Qt::PointingHandCursor);
    x_ = ids.indexOf(cur_);
    anim_ = new QVariantAnimation(this);
    anim_->setDuration(260); anim_->setEasingCurve(QEasingCurve::OutBack);
    connect(anim_, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { x_ = v.toReal(); update(); });
}
void SegmentedSelector::select(const QString &opt, bool save) {
    int i = -1;
    for (int j = 0; j < opts_.size(); j++) if (opts_[j].first == opt) i = j;
    if (i < 0) return;
    cur_ = opt;
    anim_->stop(); anim_->setStartValue(x_); anim_->setEndValue(qreal(i)); anim_->start();
    if (save && cb_) cb_(key, opt);
}
void SegmentedSelector::mousePressEvent(QMouseEvent *e) {
    int i = int((e->position().x() - 2) / segW_);
    if (e->position().x() >= 2 && i >= 0 && i < opts_.size()) select(opts_[i].first);
}
void SegmentedSelector::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(T.ctrl);
    p.drawRoundedRect(QRectF(rect()), 14, 14);
    // Виправлення: OutBack-перельот виштовхував «пігулку» за межі капсули на крайніх сегментах — затискаємо
    qreal xc = qBound(0.0, x_, qreal(opts_.size() - 1));
    QRectF r(2 + xc * segW_, 2, segW_, 24);
    p.setBrush(tint(T.knob_shadow, 40));
    p.drawRoundedRect(r.translated(0, 1), 12, 12);
    p.setBrush(T.seg_sel);
    p.drawRoundedRect(r, 12, 12);
    p.setFont(uiFont(12, QFont::Medium));
    for (int i = 0; i < opts_.size(); i++) {
        bool sel = opts_[i].first == cur_;
        p.setPen(sel ? T.text : tint(T.text, 200));
        p.drawText(QRectF(2 + i * segW_, 2, segW_, 24), Qt::AlignCenter, opts_[i].second);
    }
}

PowerProfileSelector::PowerProfileSelector(const QString &current, SaveCb cb, QWidget *parent)
    : SegmentedSelector("power_profile", {{"power-saver", "Економ"}, {"balanced", "Баланс"}, {"performance", "Макс"}}, current, std::move(cb), parent) {}

// ---------------- DockWhitelistEditor ----------------
DockWhitelistEditor::DockWhitelistEditor(const QString &current, SaveCb cb, QWidget *parent) : QWidget(parent) {
    auto *l = new QHBoxLayout(this);
    l->setContentsMargins(0, 0, 0, 0);
    input = new QLineEdit(current);
    input->setPlaceholderText("nautilus, kitty, steam...");
    input->setFixedWidth(230);
    connect(input, &QLineEdit::editingFinished, this, [this, cb] { if (cb) cb("dock_whitelist", input->text()); });
    l->addWidget(input);
}

// ---------------- LinkButton ----------------
LinkButton::LinkButton(const QString &text, std::function<void()> cb, QWidget *parent) : QAbstractButton(parent) {
    setCursor(Qt::PointingHandCursor);
    setLabel(text);
    connect(this, &QAbstractButton::clicked, this, [cb] { if (cb) cb(); });
}
void LinkButton::setLabel(const QString &t) {
    setText(t);
    f_ = uiFont(12, QFont::Medium);
    setFixedSize(QFontMetrics(f_).horizontalAdvance(t) + 26, 26);
    update();
}
void LinkButton::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(tint(T.ctrl, isDown() ? 150 : underMouse() ? 110 : 80));
    p.drawRoundedRect(QRectF(rect()), 13, 13);
    p.setFont(f_);
    p.setPen(T.text);
    p.drawText(QRectF(rect()), Qt::AlignCenter, text());
}

// ---------------- MacPopup ----------------
MacPopup::MacPopup(const QString &k, const SegOptions &options, const QString &current, SaveCb cb, int width, QWidget *parent)
    : QAbstractButton(parent), key(k), cb_(std::move(cb)) {
    setOptions(options, current);
    setFixedSize(width, 26);
    setCursor(Qt::PointingHandCursor);
    connect(this, &QAbstractButton::clicked, this, &MacPopup::openMenu);
}
void MacPopup::setOptions(const SegOptions &options, const QString &current) {
    opts_ = options;
    bool has = false;
    for (auto &o : opts_) if (o.first == current) has = true;
    cur_ = has ? current : (!current.isEmpty() ? current : (opts_.isEmpty() ? QString() : opts_[0].first));
    update();
}
QString MacPopup::labelText() const {
    for (auto &o : opts_) if (o.first == cur_) return o.second;
    return cur_.isEmpty() ? QString::fromUtf8("—") : cur_;
}
void MacPopup::openMenu() {
    QMenu m(this);
    for (auto &o : opts_) {
        QString id = o.first;
        QAction *a = m.addAction((o.first == cur_ ? "✓  " : "     ") + o.second);
        connect(a, &QAction::triggered, this, [this, id] {
            cur_ = id; update();
            if (cb_) cb_(key, id);
        });
    }
    m.exec(mapToGlobal(QPoint(0, height() + 2)));
}
void MacPopup::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(T.card_border, 1));
    p.setBrush(tint(T.ctrl, underMouse() ? 120 : 80));
    p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 7, 7);
    QFont f = uiFont(12);
    p.setFont(f);
    p.setPen(T.text);
    QString el = QFontMetrics(f).elidedText(labelText(), Qt::ElideRight, width() - 40);
    p.drawText(QRectF(10, 0, width() - 36, height()), Qt::AlignVCenter | Qt::AlignLeft, el);
    QRectF r(width() - 22, 4, 18, 18);
    p.setPen(Qt::NoPen); p.setBrush(accent());
    p.drawRoundedRect(r, 5, 5);
    p.setPen(QPen(QColor("white"), 1.4));
    QPointF c = r.center();
    const QPointF up[] = {{c.x() - 3, c.y() - 1.5}, {c.x(), c.y() - 4.5}, {c.x() + 3, c.y() - 1.5}};
    const QPointF dn[] = {{c.x() - 3, c.y() + 1.5}, {c.x(), c.y() + 4.5}, {c.x() + 3, c.y() + 1.5}};
    p.drawPolyline(up, 3);
    p.drawPolyline(dn, 3);
}

// ---------------- IconPreview ----------------
IconPreview::IconPreview(QWidget *parent) : QWidget(parent), theme_(QIcon::themeName()) { setFixedHeight(64); }
void IconPreview::paintEvent(QPaintEvent *) {
    static const QStringList names = {"folder", "user-home", "utilities-terminal", "firefox", "preferences-system", "text-x-generic",
                                      "image-x-generic", "audio-x-generic", "system-file-manager", "accessories-text-editor"};
    QPainter p(this);
    QString old = QIcon::themeName();
    QIcon::setThemeName(theme_);
    qreal step = qMax(44.0, (width() - 28.0) / names.size());
    for (int i = 0; i < names.size(); i++) {
        QIcon ic = QIcon::fromTheme(names[i]);
        if (ic.isNull()) continue;
        int x = int(14 + i * step + (step - 40) / 2);
        if (x + 40 > width()) break;
        p.drawPixmap(x, 12, ic.pixmap(40, 40));
    }
    QIcon::setThemeName(old);
}
