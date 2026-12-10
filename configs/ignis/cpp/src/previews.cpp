#if 0   // ПЕРЕНЕСЕНО: Dock/Osd → previews_look.cpp; цей файл належить MgShareGuide (інша задача). Нижче — чорновик (з іншого API), не збирається.
#include "previews.h"
#include <chrono>
#include <cmath>

static double nowSec() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static inline double num(const QJsonValue &v) { return v.isBool() ? (v.toBool() ? 1.0 : 0.0) : v.toDouble(); }

QPixmap preview_wall() {
    static QString cachedPath; static QPixmap cached;
    QString path;
    QString last = readText(hp(".cache/ignis/last_wallpaper.txt")).split('\n').value(0).trimmed();
    static const QStringList vids{".mp4", ".webm", ".gif", ".mkv", ".mov"};
    bool isVid = false;
    for (const QString &e : vids) if (last.toLower().endsWith(e)) isVid = true;
    if (isVid) { QString poster = hp(".cache/megumin-os/wp_poster.jpg"); if (QFileInfo(poster).isFile()) path = poster; }
    else if (!last.isEmpty() && QFileInfo(last).isFile()) path = last;
    if (path.isEmpty()) path = readJsonFile(hp(".cache/wal/colors.json")).value("wallpaper").toString();
    if (path == cachedPath && !cached.isNull()) return cached;
    cachedPath = path;
    QImage img = (!path.isEmpty() && QFileInfo(path).isFile()) ? QImage(path) : QImage();
    cached = img.isNull() ? QPixmap() : QPixmap::fromImage(img.scaled(640, 360, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
    return cached;
}

// Шпалери «cover» у прямокутник scr (застосовується в межах поточного кліпу)
static void drawCover(QPainter &p, const QPixmap &wall, const QRectF &scr) {
    QRectF src(wall.rect());
    double sc = qMax(scr.width() / src.width(), scr.height() / src.height());
    double tw = scr.width() / sc, th = scr.height() / sc;
    p.drawPixmap(scr, wall, QRectF((src.width() - tw) / 2, (src.height() - th) / 2, tw, th));
}

// ================= DockPreview =================
static const QMap<QString, QString> &dockModes() {
    static const QMap<QString, QString> m{
        {"size", "Розмір іконок у доку"}, {"magnify", "Іконка під курсором збільшується"},
        {"bg", "Підкладка доку: 0% — іконки «висять» просто над шпалерами"}, {"border", "Контур навколо доку"},
        {"reserve", "Вікна закінчуються над доком / док лежить поверх вікон"},
        {"drag", "Перетягніть вікно на док — програма сховається, іконка лишиться"},
        {"recent", "Закриті програми — після роздільника, клік запускає знову"},
        {"files", "Недавні файли — завантаження і скопійоване"}, {"stash", "Сховані програми живуть у сховищі (Super+A)"}};
    return m;
}

DockPreview::DockPreview(MeguminSettings *s, QWidget *parent) : QWidget(parent), s_(s), t0_(nowSec()) {
    setFixedHeight(230);
    timer_ = new QTimer(this); timer_->setInterval(16);
    connect(timer_, &QTimer::timeout, this, qOverload<>(&QWidget::update));
}
double DockPreview::g(const QString &k) const { return num(s_->value(k)); }
void DockPreview::showEvent(QShowEvent *e) { timer_->start(); QWidget::showEvent(e); }
void DockPreview::hideEvent(QHideEvent *e) { timer_->stop(); QWidget::hideEvent(e); }
void DockPreview::setMode(const QString &m) { if (m != mode_) { mode_ = m; t0_ = nowSec(); } }
double DockPreview::ease(const QString &key, double target, double k) {
    double v = cur_.value(key, target);
    v += (target - v) * k;
    if (qAbs(target - v) < 0.002) v = target;
    cur_[key] = v;
    return v;
}

static void drawCursorArrow(QPainter &p, QPointF pt) {
    QPainterPath path;
    path.moveTo(pt); path.lineTo(pt + QPointF(0, 12)); path.lineTo(pt + QPointF(3.2, 9));
    path.lineTo(pt + QPointF(5.6, 13.6)); path.lineTo(pt + QPointF(7.4, 12.8)); path.lineTo(pt + QPointF(5, 8.4));
    path.lineTo(pt + QPointF(9, 8.4)); path.closeSubpath();
    p.setPen(QPen(QColor(255, 255, 255), 1)); p.setBrush(QColor(0, 0, 0));
    p.drawPath(path);
}

void DockPreview::paintEvent(QPaintEvent *) {
    QPainter p(this); p.setRenderHint(QPainter::Antialiasing);
    const double t = nowSec() - t0_;
    const double W = width(), H = height();
    const QColor a = accent();
    const QString m = mode_;
    const QPixmap wall = preview_wall();

    // ---------- «екран» ----------
    double sw_ = qMin(W - 40, 340.0), sh = sw_ * 9 / 16;
    QRectF scr((W - sw_) / 2, 10, sw_, sh);
    QPainterPath clip; clip.addRoundedRect(scr, 10, 10);
    p.save(); p.setClipPath(clip);
    if (!wall.isNull()) drawCover(p, wall, scr);
    else {
        QLinearGradient gr(scr.topLeft(), scr.bottomRight());
        gr.setColorAt(0, QColor("#2b5876")); gr.setColorAt(1, QColor("#4e4376"));
        p.fillRect(scr, QBrush(gr));
    }

    // ---------- розміри доку (у масштабі міні-екрана) ----------
    const double k = scr.width() / 1920 * 2.3;
    double isz = ease("isz", g("dock_icon_size") * k);
    double gap = isz * 0.28, pad = isz * 0.32;
    const QStringList APPS{"#0a84ff", "#ff9f0a", "#30d158", "#bf5af2", "#ff375f"};
    const QStringList RECENT{"#64d2ff", "#ffd60a", "#ac8e68", "#5e5ce6", "#ff453a", "#66d4cf"};
    int nApps = APPS.size();
    double recOn = ease("rec", gb("dock_recent") ? 1.0 : 0.0);
    int recN = qMin(int(g("dock_recent_count")) ? int(g("dock_recent_count")) : 1, 4);
    double recCnt = ease("recn", recN);
    double filOn = ease("fil", gb("dock_files") ? 1.0 : 0.0);
    double filCnt = ease("filn", qMin(int(g("dock_files_count")) ? int(g("dock_files_count")) : 1, 3));
    double secRec = (gap * 2 + 1.5 + recCnt * (isz + gap)) * recOn;
    double secFil = (gap * 2 + 1.5 + filCnt * (isz + gap)) * filOn;
    double dw = pad * 2 + nApps * isz + (nApps - 1) * gap + secRec + secFil;
    double dh = isz + pad * 1.6;
    double reserve = ease("res", gb("dock_reserve") ? 1.0 : 0.0);
    double dx = scr.center().x() - dw / 2, dy = scr.bottom() - dh - 6;
    QRectF dock(dx, dy, dw, dh);

    // ---------- вікно програми: над доком або під ним ----------
    double winBottom = scr.bottom() - 10 - (scr.bottom() - dy + 4) * reserve;
    QRectF win(scr.left() + scr.width() * 0.16, scr.top() + 14, scr.width() * 0.68, winBottom - scr.top() - 14);
    p.setPen(QPen(QColor(255, 255, 255, 40), 1)); p.setBrush(QColor(28, 28, 30, 225));
    p.drawRoundedRect(win, 7, 7);
    p.setPen(Qt::NoPen); p.setBrush(QColor(255, 255, 255, 18));
    p.drawRoundedRect(QRectF(win.left(), win.top(), win.width(), 14), 7, 7);
    const char *tl[] = {"#ff5f57", "#febc2e", "#28c840"};
    for (int i = 0; i < 3; i++) { p.setBrush(QColor(tl[i])); p.drawEllipse(QPointF(win.left() + 9 + i * 9, win.top() + 7), 2.6, 2.6); }
    p.setBrush(QColor(255, 255, 255, 22));
    for (int i = 0; i < 4; i++)
        p.drawRoundedRect(QRectF(win.left() + 14, win.top() + 24 + i * 11, win.width() * (0.7 - i * 0.12), 5), 2.5, 2.5);

    // ---------- підкладка й рамка ----------
    double op = ease("op", g("dock_opacity") / 100);
    p.setBrush(QColor(40, 40, 44, int(225 * op)));
    bool bo = gb("dock_border");
    double bop = ease("bop", bo ? g("dock_border_opacity") / 100 : 0);
    QPen pen = s_->value("dock_border_style").toString() == "accent" ? QPen(tint(a, int(255 * bop)), 2)
                                                                      : QPen(QColor(255, 255, 255, int(70 * bop)), 1);
    p.setPen(bop > 0.01 ? pen : QPen(Qt::NoPen));
    p.drawRoundedRect(dock, dh * 0.32, dh * 0.32);

    // ---------- іконки ----------
    bool hasMag = false; double cxMag = 0;
    bool magnify = gb("dock_magnify");
    double mag = magnify ? (g("dock_magnify_pct") != 0 ? g("dock_magnify_pct") : 160) / 100 : 1.0;
    if (m == "magnify") { hasMag = true; double u = (std::sin(t * 1.6) + 1) / 2; cxMag = dock.left() + pad + u * (dw - pad * 2); }

    auto icon = [&](double x, const QColor &color, int alpha, bool dot, bool file) {
        double s = isz, scale = 1.0;
        if (hasMag && mag > 1) { double d = qAbs(x + s / 2 - cxMag) / (s * 1.6); scale = 1 + (mag - 1) * std::exp(-d * d); }
        double s2 = s * scale;
        QRectF r(x + (s - s2) / 2, dock.bottom() - pad * 0.8 - s2, s2, s2);
        QColor c = color; c.setAlpha(alpha);
        if (file) {
            QPainterPath path;
            path.moveTo(r.left() + s2 * 0.18, r.top()); path.lineTo(r.right() - s2 * 0.38, r.top());
            path.lineTo(r.right() - s2 * 0.12, r.top() + s2 * 0.26); path.lineTo(r.right() - s2 * 0.12, r.bottom());
            path.lineTo(r.left() + s2 * 0.18, r.bottom()); path.closeSubpath();
            p.setPen(Qt::NoPen); p.setBrush(QColor(245, 245, 247, alpha)); p.drawPath(path);
            p.setBrush(c);
            for (int j = 0; j < 3; j++)
                p.drawRoundedRect(QRectF(r.left() + s2 * 0.3, r.top() + s2 * (0.42 + j * 0.15), s2 * 0.42, s2 * 0.07), 1, 1);
        } else {
            QLinearGradient g2(r.topLeft(), r.bottomLeft());
            g2.setColorAt(0, c.lighter(125)); g2.setColorAt(1, c);
            p.setPen(Qt::NoPen); p.setBrush(QBrush(g2));
            p.drawRoundedRect(r, s2 * 0.24, s2 * 0.24);
        }
        if (dot) {
            p.setBrush(QColor(255, 255, 255, int(alpha * 0.85)));
            p.drawEllipse(QPointF(r.center().x(), dock.bottom() - pad * 0.38), 1.4, 1.4);
        }
        return r;
    };

    double x = dock.left() + pad;
    QList<QRectF> appRects;
    for (const QString &c : APPS) { appRects << icon(x, QColor(c), 255, true, false); x += isz + gap; }
    x -= gap;

    auto separator = [&](double sx, double alpha) {
        p.setPen(Qt::NoPen); p.setBrush(QColor(255, 255, 255, int(70 * alpha)));
        p.drawRoundedRect(QRectF(sx + gap, dock.top() + pad * 0.6, 1.5, dh - pad * 1.2), 0.75, 0.75);
        return sx + gap * 2 + 1.5;
    };

    QRectF recRect(x, dock.top(), secRec, dh);
    if (recOn > 0.02) {
        p.save(); p.setClipRect(QRectF(x, dock.top() - isz, secRec, dh + isz * 2));
        double xr = separator(x, recOn);
        for (int i = 0; i < int(std::ceil(recCnt)); i++) { icon(xr, QColor(RECENT[i % RECENT.size()]), int(150 * recOn), false, false); xr += isz + gap; }
        p.restore();
    }
    x += secRec;
    QRectF filRect(x, dock.top(), secFil, dh);
    if (filOn > 0.02) {
        p.save(); p.setClipRect(QRectF(x, dock.top() - isz, secFil, dh + isz * 2));
        double xf = separator(x, filOn);
        const char *fc[] = {"#0a84ff", "#ff9f0a", "#30d158"};
        for (int i = 0; i < int(std::ceil(filCnt)); i++) { icon(xf, QColor(fc[i % 3]), int(255 * filOn), false, true); xf += isz + gap; }
        p.restore();
    }
    if (hasMag) drawCursorArrow(p, QPointF(cxMag, dock.bottom() - pad * 0.6));

    // ---------- підсвітка того, на що впливає рядок ----------
    double pulse = 0.55 + 0.45 * std::sin(t * 4);
    bool hasHl = false, hasGhost = false; QRectF hl, ghost;
    if (m == "size" || m == "magnify" || m == "bg" || m == "border") { hl = dock; hasHl = true; }
    else if (m == "reserve") { hl = win; hasHl = true; }
    else if (m == "recent") {
        if (gb("dock_recent")) { hl = recRect; hasHl = true; }
        else { double gw = gap * 2 + recN * (isz + gap); ghost = QRectF(recRect.left() - gw / 2, dock.top() - dh - 8, gw, dh); hasGhost = true; }
    } else if (m == "files") {
        if (gb("dock_files")) { hl = filRect; hasHl = true; }
        else {
            double fc = int(g("dock_files_count")) ? int(g("dock_files_count")) : 1;
            double gw = gap * 2 + qMin(fc, 3.0) * (isz + gap);
            ghost = QRectF(dock.right() - gw / 2 - pad, dock.top() - dh - 8, gw, dh); hasGhost = true;
        }
    } else if (m == "drag" || m == "stash") {
        hl = appRects[1].adjusted(-3, -3, 3, 3); hasHl = true;
        double u = std::fmod(t * 0.7, 1.0);   // мініатюра вікна «падає» в іконку
        QRectF tr(win.center().x() - 30 + (appRects[1].center().x() - win.center().x() + 30) * u,
                  win.center().y() - 18 + (appRects[1].center().y() - win.center().y() + 18) * u,
                  60 * (1 - u * 0.85), 36 * (1 - u * 0.85));
        p.setPen(QPen(QColor(255, 255, 255, int(160 * (1 - u))), 1)); p.setBrush(QColor(60, 60, 64, int(220 * (1 - u))));
        p.drawRoundedRect(tr, 4, 4);
    }
    if (hasHl && hl.width() > 1) {
        p.setBrush(Qt::NoBrush); p.setPen(QPen(tint(a, int(255 * pulse)), 2));
        p.drawRoundedRect(hl.adjusted(-3, -3, 3, 3), 9, 9);
    }
    if (hasGhost) {
        QRectF gh = ghost;
        if (gh.right() > scr.right() - 6) gh.moveRight(scr.right() - 6);
        // виправлення: привид не вилазить за ліву межу екрана
        if (gh.left() < scr.left() + 6) gh.moveLeft(scr.left() + 6);
        p.setPen(QPen(QColor(255, 255, 255, int(120 * pulse)), 1, Qt::DotLine));
        p.drawLine(QPointF(gh.center().x(), gh.bottom()), QPointF(gh.center().x(), dock.top() + 2));
        p.setPen(QPen(QColor(255, 255, 255, int(150 * pulse)), 1.5, Qt::DashLine)); p.setBrush(QColor(255, 255, 255, 18));
        p.drawRoundedRect(gh, 8, 8);
        QStringList cols = m == "recent" ? RECENT : QStringList{"#f5f5f7", "#f5f5f7", "#f5f5f7"};
        int nn = qMax(1, int((gh.width() - gap * 2) / (isz + gap)));
        p.setPen(Qt::NoPen);
        for (int j = 0; j < nn; j++) {
            p.setBrush(tint(QColor(cols[j % cols.size()]), 90));
            p.drawRoundedRect(QRectF(gh.left() + gap + j * (isz + gap), gh.center().y() - isz / 2, isz, isz), isz * 0.24, isz * 0.24);
        }
        p.setPen(QPen(QColor(255, 90, 90, 220), 2));
        p.drawLine(gh.topLeft() + QPointF(6, 6), gh.bottomRight() - QPointF(6, 6));
    }
    p.restore();

    // рамка «екрана»
    p.setBrush(Qt::NoBrush); p.setPen(QPen(T.card_border, 1)); p.drawRoundedRect(scr, 10, 10);

    // ---------- підпис ----------
    QString txt = dockModes().value(m, "Наведіть на налаштування — тут видно, що воно змінює");
    if (m == "recent" && !gb("dock_recent")) txt = "Вимкнено: закриті програми зникають із доку";
    if (m == "files" && !gb("dock_files")) txt = "Вимкнено: секції недавніх файлів у доку немає";
    if (m == "magnify" && !magnify) txt = "Збільшення вимкнено — іконки не ростуть";
    if (m == "border" && !bo) txt = "Рамку вимкнено — док без контуру";   // виправлено граматику: «доку» → «док»
    if (m == "reserve") txt = gb("dock_reserve") ? "Док завжди видно, вікна закінчуються над ним" : "Док ховається і виїжджає поверх вікон";
    QFont f = uiFont(12); p.setFont(f); p.setPen(T.text2);
    p.drawText(QRectF(8, scr.bottom() + 6, W - 16, H - scr.bottom() - 6), Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, txt);
}

// ================= OsdPreview =================
OsdPreview::OsdPreview(MeguminSettings *s, QWidget *parent) : QWidget(parent), s_(s), t0_(nowSec()) {
    setFixedHeight(220);
    timer_ = new QTimer(this); timer_->setInterval(16);
    connect(timer_, &QTimer::timeout, this, qOverload<>(&QWidget::update));
}
void OsdPreview::setMode(const QString &m) { if (m != mode_) { mode_ = m; t0_ = nowSec(); } }
double OsdPreview::ease(const QString &k, double v) {
    double c = cur_.value(k, v); c += (v - c) * 0.18;
    if (qAbs(v - c) < 0.05) c = v;
    cur_[k] = c; return c;
}

static QPointF osdPos(const QString &pos, const QRectF &scr, double w, double h) {
    double cx = scr.center().x() - w / 2, top = scr.top() + 18, bottom = scr.bottom() - h - scr.height() * 0.13, right = scr.right() - w - 8;
    if (pos == "top") return {cx, top};
    if (pos == "center") return {cx, scr.center().y() - h / 2};
    if (pos == "top-right") return {right, top};
    if (pos == "bottom-right") return {right, scr.bottom() - h - 8};
    return {cx, bottom};
}

void OsdPreview::paintEvent(QPaintEvent *) {
    QPainter p(this); p.setRenderHint(QPainter::Antialiasing);
    const double W = width(), H = height(), t = nowSec() - t0_;
    double sw_ = qMin(W - 40, 300.0), sh = sw_ * 9 / 16;
    QRectF scr((W - sw_) / 2, 10, sw_, sh);
    QPainterPath clip; clip.addRoundedRect(scr, 10, 10);
    p.save(); p.setClipPath(clip);
    const QPixmap wall = preview_wall();
    if (!wall.isNull()) drawCover(p, wall, scr); else p.fillRect(scr, QColor("#3a3f58"));
    // топбар і док
    p.setPen(Qt::NoPen); p.setBrush(QColor(20, 20, 22, 150));
    p.drawRect(QRectF(scr.left(), scr.top(), scr.width(), 9));
    p.drawRoundedRect(QRectF(scr.center().x() - 60, scr.bottom() - 18, 120, 14), 5, 5);
    double pulse = 0.55 + 0.45 * std::sin(t * 4);
    QColor a = accent();
    struct Item { QString kind, pos; double w, h; };
    Item items[2] = {{"osd", s_->value("osd_position").toString("bottom"), 70, 16}, {"notify", s_->value("notify_position").toString("bottom"), 92, 22}};
    bool same = items[0].pos == items[1].pos;
    for (const Item &it : items) {
        QPointF xy = osdPos(it.pos, scr, it.w, it.h);
        double x = xy.x(), y = xy.y();
        if (same && it.kind == "notify")   // однакова позиція — на екрані вони підуть одна над одною
            y += (it.pos != "top" && it.pos != "top-right") ? -(it.h + 4) : (items[0].h + 4);
        x = ease(it.kind + "x", x); y = ease(it.kind + "y", y);
        QRectF r(x, y, it.w, it.h);
        bool osd = it.kind == "osd", dim = !mode_.isEmpty() && mode_ != it.kind;
        double rad = osd ? it.h / 2 : 6;
        p.setBrush(QColor(28, 28, 30, dim ? 120 : 225)); p.setPen(QPen(QColor(255, 255, 255, 50), 1));
        p.drawRoundedRect(r, rad, rad);
        p.setPen(Qt::NoPen);
        if (osd) {   // іконка гучності + смужка
            p.setBrush(QColor(255, 255, 255, dim ? 120 : 230));
            p.drawEllipse(QPointF(r.left() + 9, r.center().y()), 3, 3);
            p.setBrush(QColor(255, 255, 255, 60)); p.drawRoundedRect(QRectF(r.left() + 17, r.center().y() - 2, it.w - 26, 4), 2, 2);
            p.setBrush(QColor(255, 255, 255, dim ? 120 : 230)); p.drawRoundedRect(QRectF(r.left() + 17, r.center().y() - 2, (it.w - 26) * 0.6, 4), 2, 2);
        } else {     // іконка програми + два рядки тексту
            p.setBrush(dim ? QColor(10, 132, 255, 110) : QColor("#0a84ff"));
            p.drawRoundedRect(QRectF(r.left() + 4, r.top() + 4, it.h - 8, it.h - 8), 3, 3);
            p.setBrush(QColor(255, 255, 255, dim ? 110 : 220)); p.drawRoundedRect(QRectF(r.left() + it.h + 1, r.top() + 6, it.w * 0.35, 3), 1.5, 1.5);
            p.setBrush(QColor(255, 255, 255, dim ? 60 : 130)); p.drawRoundedRect(QRectF(r.left() + it.h + 1, r.top() + 12, it.w * 0.55, 3), 1.5, 1.5);
        }
        if (mode_ == it.kind) {
            p.setBrush(Qt::NoBrush); p.setPen(QPen(tint(a, int(255 * pulse)), 2));
            double rr = osd ? it.h / 2 + 3 : 8;
            p.drawRoundedRect(r.adjusted(-3, -3, 3, 3), rr, rr);
        }
    }
    p.restore();
    p.setBrush(Qt::NoBrush); p.setPen(QPen(T.card_border, 1)); p.drawRoundedRect(scr, 10, 10);
    QString txt = mode_ == "osd" ? "Гучність, яскравість, підсвітка клавіатури і музика"
                : mode_ == "notify" ? "Сповіщення: іконка програми або сайту, від кого і текст"
                                    : "Наведіть на налаштування — підсвітиться плашка";
    p.setFont(uiFont(12)); p.setPen(T.text2);
    p.drawText(QRectF(8, scr.bottom() + 6, W - 16, H - scr.bottom() - 6), Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, txt);
}

// ================= MgShareGuide =================
const QMap<QString, QString> &MgShareGuide::modes() {
    static const QMap<QString, QString> m{
        {"pair", "Спершу один раз: Налаштування → «Додати пристрій» → у застосунку Mg Share наведіть камеру на код"},
        {"phone", "Телефон → ПК: на телефоні «Поділитися» → Mg Share → файл падає в «Отримані файли» на ПК"},
        {"pc", "Файл → на телефон: перетягніть файл на ГОДИННИК угорі екрана, відпустіть, у блоці «Надіслати» натисніть свій телефон"},
        {"link", "Посилання з телефона відкривається у браузері ПК (з ПК: mgos-share link)"}};
    return m;
}
const QStringList &MgShareGuide::order() { static const QStringList o{"pc", "phone", "link", "pair"}; return o; }

MgShareGuide::MgShareGuide(QWidget *parent) : QWidget(parent), t0_(nowSec()) {
    setFixedHeight(262);
    timer_ = new QTimer(this); timer_->setInterval(16);
    connect(timer_, &QTimer::timeout, this, qOverload<>(&QWidget::update));
}
void MgShareGuide::setMode(const QString &m) {
    if (modes().contains(m) && m != mode_) { mode_ = m; t0_ = nowSec(); if (onMode) onMode(m); }
}

static double smooth(double q) { q = qBound(0.0, q, 1.0); return q * q * (3 - 2 * q); }

void MgShareGuide::paintEvent(QPaintEvent *) {
    QPainter p(this); p.setRenderHint(QPainter::Antialiasing);
    const double t = nowSec() - t0_, W = width();
    const QColor a = accent(), green("#30d158"), ink = T.text;
    const bool dark = g_dark;
    auto E = smooth;
    // --- ноутбук ---
    const double lw = 330, lh = 186;
    double gapx = qMax(40.0, qMin(110.0, W - lw - 84 - 40));
    double lx = (W - lw - gapx - 84) / 2 + 6;
    QRectF scr(lx, 18, lw, lh);
    p.setPen(QPen(tint(ink, 60), 1.4)); p.setBrush(dark ? QColor(28, 28, 32) : QColor(60, 60, 66));
    p.drawRoundedRect(scr.adjusted(-6, -6, 6, 6), 10, 10);
    QLinearGradient g(scr.topLeft(), scr.bottomRight());
    g.setColorAt(0, tint(a, 90)); g.setColorAt(1, dark ? QColor(20, 22, 30) : QColor(200, 205, 220));
    p.setPen(Qt::NoPen); p.setBrush(QBrush(g)); p.drawRoundedRect(scr, 4, 4);
    QPolygonF base({QPointF(scr.left() - 22, scr.bottom() + 8), QPointF(scr.right() + 22, scr.bottom() + 8),
                    QPointF(scr.right() + 10, scr.bottom() + 16), QPointF(scr.left() - 10, scr.bottom() + 16)});
    p.setBrush(tint(ink, 110)); p.drawPolygon(base);
    // топбар ноутбука з «годинником»
    QRectF bar(scr.left(), scr.top(), lw, 16);
    p.setBrush(QColor(0, 0, 0, 120)); p.drawRect(bar);
    QRectF clock(scr.center().x() - 22, scr.top() + 2, 44, 12);
    p.setBrush(QColor(255, 255, 255, 40)); p.drawRoundedRect(clock, 6, 6);
    p.setFont(uiFont(9, QFont::Bold)); p.setPen(Qt::white);
    p.drawText(clock, Qt::AlignCenter, QTime::currentTime().toString("HH:mm"));
    // --- телефон ---
    const double pw_ = 84, ph_ = 160;
    double px = lx + lw + gapx;
    QRectF phone(px, 18 + (lh + 16 - ph_) / 2, pw_, ph_);
    p.setPen(QPen(tint(ink, 70), 1.4)); p.setBrush(dark ? QColor(28, 28, 32) : QColor(60, 60, 66));
    p.drawRoundedRect(phone.adjusted(-4, -4, 4, 4), 14, 14);
    QRectF ps = phone.adjusted(1, 1, -1, -1);
    p.setPen(Qt::NoPen); p.setBrush(dark ? QColor(16, 17, 22) : QColor(236, 238, 244));
    p.drawRoundedRect(ps, 11, 11);
    p.setBrush(QColor(0, 0, 0, 200)); p.drawRoundedRect(QRectF(ps.center().x() - 9, ps.top() + 4, 18, 5), 2.5, 2.5);

    auto fileIcon = [&](QPointF c, double s, QColor col, int al) {
        col.setAlpha(al);
        double w = 16 * s, h = 20 * s;
        QRectF r(c.x() - w / 2, c.y() - h / 2, w, h);
        QPolygonF poly({r.topLeft(), QPointF(r.right() - 5 * s, r.top()), QPointF(r.right(), r.top() + 5 * s), r.bottomRight(), r.bottomLeft()});
        p.setPen(QPen(QColor(255, 255, 255, al), 1.2)); p.setBrush(col); p.drawPolygon(poly);
    };
    auto fly = [&](QPointF A, QPointF B, double k) {
        double ek = E(k);
        return QPointF(A.x() + (B.x() - A.x()) * ek, A.y() + (B.y() - A.y()) * ek - 34 * std::sin(M_PI * ek));
    };
    auto toast = [&](const QRectF &r, const QString &text, double al) {
        if (al <= 0) return;
        p.setPen(Qt::NoPen); p.setBrush(tint(QColor(30, 32, 40), int(225 * al)));
        p.drawRoundedRect(r, 6, 6);
        p.setBrush(tint(green, int(255 * al))); p.drawEllipse(QPointF(r.left() + 9, r.center().y()), 4, 4);
        p.setFont(uiFont(9)); p.setPen(QColor(255, 255, 255, int(235 * al)));
        // виправлення: довгий текст не обрізається, а скорочується з «…»
        QString el = QFontMetrics(p.font()).elidedText(text, Qt::ElideRight, int(r.width() - 20));
        p.drawText(r.adjusted(17, 0, -3, 0), Qt::AlignVCenter | Qt::AlignLeft, el);
    };
    auto check = [&](QPointF c, double r, double al) {
        if (al <= 0) return;
        p.setPen(Qt::NoPen); p.setBrush(tint(green, int(255 * al))); p.drawEllipse(c, r, r);
        p.setPen(QPen(QColor(255, 255, 255, int(255 * al)), 2.2, Qt::SolidLine, Qt::RoundCap));
        p.drawPolyline(QPolygonF({QPointF(c.x() - r * .45, c.y()), QPointF(c.x() - r * .1, c.y() + r * .38), QPointF(c.x() + r * .5, c.y() - r * .35)}));
    };

    const QString m = mode_;
    if (m == "pair") {
        double k = std::fmod(t, 4.0) / 4.0;
        QRectF win(scr.center().x() - 46, scr.top() + 20, 92, 102);   // QR у вікні налаштувань
        p.setPen(Qt::NoPen); p.setBrush(QColor(250, 250, 252)); p.drawRoundedRect(win, 6, 6);
        QPointF q0(win.center().x() - 36, win.top() + 8); double cell = 72.0 / 12;
        p.setBrush(QColor(20, 20, 24));
        for (int i = 0; i < 12; i++) for (int j = 0; j < 12; j++) {
            bool fin = (i < 3 && j < 3) || (i < 3 && j > 8) || (i > 8 && j < 3);
            if (fin || ((i * 7 + j * 13 + i * j) % 5 < 2)) p.drawRect(QRectF(q0.x() + j * cell, q0.y() + i * cell, cell, cell));
        }
        p.setFont(uiFont(8)); p.setPen(QColor(60, 60, 70));
        p.drawText(QRectF(win.left(), win.bottom() - 18, win.width(), 14), Qt::AlignCenter, "Додати пристрій");
        QRectF vf = ps.adjusted(8, 22, -8, -30);   // камера телефона
        p.setPen(QPen(dark ? QColor(255, 255, 255, 200) : tint(ink, 160), 2));
        const double cs[4][4] = {{vf.left(), vf.top(), 1, 1}, {vf.right(), vf.top(), -1, 1}, {vf.left(), vf.bottom(), 1, -1}, {vf.right(), vf.bottom(), -1, -1}};
        for (auto &c : cs) { p.drawLine(QPointF(c[0], c[1]), QPointF(c[0] + 9 * c[2], c[1])); p.drawLine(QPointF(c[0], c[1]), QPointF(c[0], c[1] + 9 * c[3])); }
        if (k < 0.62) {
            double y = vf.top() + vf.height() * std::fmod(k / 0.62 * 2, 1.0);
            p.setPen(QPen(tint(a, 220), 2)); p.drawLine(QPointF(vf.left() + 3, y), QPointF(vf.right() - 3, y));
            p.setPen(QPen(tint(a, 60), 1, Qt::DashLine));   // промінь від телефона до коду
            p.drawLine(QPointF(ps.left(), ps.center().y()), QPointF(win.right(), win.center().y()));
        } else {
            double al = qMin(1.0, (k - 0.62) / 0.1);
            check(vf.center(), 14, al);
            toast(QRectF(scr.right() - 108, scr.top() + 16, 102, 18), "Телефон з'єднано", al);
        }
    } else if (m == "phone") {
        double k = std::fmod(t, 4.2) / 4.2;
        const char *gal[] = {"#0a84ff", "#ff9f0a", "#30d158", "#bf5af2", "#ff375f", "#64d2ff"};
        for (int i = 0; i < 6; i++) {
            QRectF r(ps.left() + 6 + (i % 3) * 20, ps.top() + 16 + (i / 3) * 20, 17, 17);
            p.setPen(Qt::NoPen); p.setBrush(tint(QColor(gal[i]), 200)); p.drawRoundedRect(r, 3, 3);
        }
        double sheetK = k < 0.4 ? E(qMin(1.0, k / 0.18)) : E(1 - (k - 0.4) / 0.08);
        if (sheetK > 0) {
            QRectF sh(ps.left(), ps.bottom() - 54 * sheetK, ps.width(), 54);
            p.setBrush(dark ? QColor(44, 46, 56) : QColor(255, 255, 255)); p.setPen(QPen(tint(ink, 40), 1));
            p.drawRoundedRect(sh, 9, 9);
            p.setFont(uiFont(8)); p.setPen(T.text2);
            p.drawText(QRectF(sh.left(), sh.top() + 4, sh.width(), 10), Qt::AlignCenter, "Поділитися");
            for (int i = 0; i < 3; i++) {
                QPointF c(sh.left() + 14 + i * 21, sh.top() + 27);
                bool hot = i == 0;
                double pl = 1 + ((hot && k > 0.2 && k < 0.4) ? 0.15 * std::sin(t * 9) : 0);
                p.setPen(Qt::NoPen); p.setBrush(hot ? green : tint(ink, 50)); p.drawEllipse(c, 7 * pl, 7 * pl);
            }
            p.setPen(T.text); p.setFont(uiFont(6));
            p.drawText(QRectF(sh.left(), sh.top() + 36, 30, 10), Qt::AlignCenter, "Mg Share");
        }
        QPointF A(ps.center().x(), ps.bottom() - 30), B(scr.right() - 40, scr.top() + 50);
        if (k > 0.42 && k < 0.72) fileIcon(fly(A, B, (k - 0.42) / 0.3), 1.1, a, 255);
        if (k >= 0.72) {
            double al = qMin(1.0, (k - 0.72) / 0.08);
            toast(QRectF(scr.right() - 116, scr.top() + 16, 110, 18), "Отримано: фото.jpg", al);
            QPointF fc(scr.left() + 30, scr.bottom() - 28);   // тека «Отримані»
            p.setPen(Qt::NoPen); p.setBrush(tint(QColor("#64d2ff"), int(230 * al)));
            p.drawRoundedRect(QRectF(fc.x() - 14, fc.y() - 9, 28, 20), 3, 3);
            p.setFont(uiFont(8)); p.setPen(QColor(255, 255, 255, int(220 * al)));
            p.drawText(QRectF(fc.x() - 30, fc.y() + 12, 60, 10), Qt::AlignCenter, "Отримані");
        }
    } else if (m == "pc") {
        double k = std::fmod(t, 7.0) / 7.0;
        auto callout = [&](QPointF pt, int n, const QString &text, double al, bool right = true) {
            if (al <= 0) return;
            QFont f = uiFont(10, QFont::Bold); p.setFont(f);
            double tw = QFontMetrics(f).horizontalAdvance(text);
            QRectF r(right ? pt.x() : pt.x() - tw - 30, pt.y() - 10, tw + 30, 20);
            p.setPen(Qt::NoPen); p.setBrush(QColor(0, 0, 0, int(190 * al))); p.drawRoundedRect(r, 10, 10);
            p.setBrush(tint(a, int(255 * al))); p.drawEllipse(QPointF(r.left() + 10, r.center().y()), 7, 7);
            p.setPen(QColor(255, 255, 255, int(255 * al)));
            p.drawText(QRectF(r.left() + 3, r.top(), 14, 20), Qt::AlignCenter, QString::number(n));
            p.drawText(r.adjusted(22, 0, -6, 0), Qt::AlignVCenter, text);
        };
        auto cursor = [&](QPointF c) {
            QPolygonF cur({{0, 0}, {0, 14}, {4, 10.5}, {7, 16.5}, {9.5, 15.5}, {6.5, 9.5}, {12, 9.5}});
            cur.translate(c.x(), c.y());
            p.setPen(QPen(QColor(0, 0, 0), 1)); p.setBrush(Qt::white); p.drawPolygon(cur);
        };
        QRectF fm(scr.left() + 12, bar.bottom() + 40, 110, 88);   // вікно файлового менеджера з файлом
        p.setPen(QPen(QColor(255, 255, 255, 40), 1)); p.setBrush(QColor(36, 38, 46, 240)); p.drawRoundedRect(fm, 6, 6);
        p.setPen(Qt::NoPen); p.setBrush(QColor(255, 255, 255, 18)); p.drawRoundedRect(QRectF(fm.left(), fm.top(), fm.width(), 12), 6, 6);
        for (int i = 0; i < 3; i++) { p.setBrush(QColor(255, 255, 255, 30)); p.drawRoundedRect(QRectF(fm.left() + 62, fm.top() + 22 + i * 18, 40, 8), 3, 3); }
        QPointF home(fm.left() + 30, fm.top() + 44);
        p.setFont(uiFont(8)); p.setPen(QColor(255, 255, 255, 200));
        p.drawText(QRectF(home.x() - 26, home.y() + 16, 52, 12), Qt::AlignCenter, "фото.jpg");
        QPointF target(clock.center().x(), clock.center().y() + 2);
        double drag = E((k - 0.08) / 0.27);
        if (k < 0.38) {   // пунктирна стрілка «куди нести» — видно, поки файл не кинули
            QPainterPath path(QPointF(home.x() + 10, home.y() - 12));
            path.quadTo(QPointF(home.x() + 10, target.y() + 6), QPointF(target.x() - 26, target.y() + 6));
            p.setPen(QPen(tint(QColor("#ffd60a"), 230), 2, Qt::DashLine, Qt::RoundCap)); p.setBrush(Qt::NoBrush);
            p.drawPath(path);
            QPointF tip(target.x() - 24, target.y() + 6);
            p.setPen(Qt::NoPen); p.setBrush(QColor("#ffd60a"));
            p.drawPolygon(QPolygonF({tip, QPointF(tip.x() - 8, tip.y() - 5), QPointF(tip.x() - 8, tip.y() + 5)}));
            double pr = 3 + 3 * (0.5 + 0.5 * std::sin(t * 6)) + (k > 0.3 ? 4 : 0);   // годинник пульсує — ціль
            p.setPen(QPen(QColor("#ffd60a"), 2)); p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(clock.adjusted(-pr, -pr, pr, pr), 8 + pr, 8 + pr);
        }
        if (k < 0.36) {
            QPointF c(home.x() + (target.x() - home.x()) * drag, home.y() + (target.y() + 4 - home.y()) * drag);
            fileIcon(c, 1.4, a, 255); cursor(QPointF(c.x() + 4, c.y() + 4));
        }
        double popK = k < 0.9 ? E((k - 0.36) / 0.08) : E(1 - (k - 0.9) / 0.06);   // блок «Надіслати» під годинником
        bool hasChip = false; QRectF chip;
        if (k > 0.36 && popK > 0) {
            QRectF pop(clock.center().x() - 62, bar.bottom() + 4, 124, 66 * popK);
            p.setPen(QPen(QColor(255, 255, 255, 60), 1)); p.setBrush(QColor(26, 28, 36, 245)); p.drawRoundedRect(pop, 10, 10);
            if (popK > 0.8) {
                p.setFont(uiFont(9, QFont::Bold)); p.setPen(QColor(255, 255, 255, 210));
                p.drawText(QRectF(pop.left(), pop.top() + 5, pop.width(), 11), Qt::AlignCenter, "Надіслати фото.jpg");
                chip = QRectF(pop.left() + 10, pop.top() + 24, pop.width() - 20, 30); hasChip = true;
                bool hot = k > 0.5 && k < 0.62;
                p.setPen(hot ? QPen(QColor("#ffd60a"), 2) : QPen(Qt::NoPen)); p.setBrush(tint(a, hot ? 230 : 110));
                p.drawRoundedRect(chip, 15, 15);
                p.setPen(Qt::NoPen); p.setBrush(QColor("#ff9fc8")); p.drawEllipse(QPointF(chip.left() + 15, chip.center().y()), 10, 10);
                p.setFont(uiFont(10, QFont::DemiBold)); p.setPen(Qt::white);
                p.drawText(chip.adjusted(31, 0, 0, 0), Qt::AlignVCenter, "Мій телефон");
            }
        }
        if (hasChip && k > 0.44 && k < 0.64) {
            double q = E((k - 0.44) / 0.08);
            QPointF c0(target.x() + 4, target.y() + 6), c1(chip.center().x() + 10, chip.center().y() + 2);
            cursor(QPointF(c0.x() + (c1.x() - c0.x()) * q, c0.y() + (c1.y() - c0.y()) * q));
        }
        if (k > 0.62 && k < 0.8) {
            QPointF src(clock.center().x(), bar.bottom() + 40);
            fileIcon(fly(src, ps.center(), (k - 0.62) / 0.18), 1.4, a, 255);
        }
        if (k >= 0.8) {
            double al = qMin(1.0, (k - 0.8) / 0.05);
            toast(QRectF(ps.left() + 3, ps.top() + 14, ps.width() - 6, 18), "фото.jpg ✓", al);
            check(QPointF(ps.center().x(), ps.center().y() + 10), 14, al);
        }
        callout(QPointF(fm.left(), fm.bottom() + 16), 1, "візьміть файл", k < 0.36 ? 1.0 : 0.35);
        if (k < 0.38) callout(QPointF(clock.right() + 12, clock.center().y() + 20), 2, "несіть на годинник", k > 0.04 ? 1.0 : 0.4);
        if (k > 0.42 && k < 0.8) callout(QPointF(clock.center().x() - 62, bar.bottom() + 88), 3, "натисніть на телефон", k < 0.64 ? 1.0 : 0.4);
    } else if (m == "link") {
        double k = std::fmod(t, 4.2) / 4.2;
        QRectF ab(ps.left() + 5, ps.top() + 14, ps.width() - 10, 11);
        p.setPen(Qt::NoPen); p.setBrush(tint(ink, 40)); p.drawRoundedRect(ab, 5.5, 5.5);
        p.setFont(uiFont(7)); p.setPen(T.text2); p.drawText(ab, Qt::AlignCenter, "youtu.be/…");
        for (int i = 0; i < 4; i++) { p.setPen(Qt::NoPen); p.setBrush(tint(ink, 28)); p.drawRoundedRect(QRectF(ps.left() + 6, ab.bottom() + 6 + i * 16, ps.width() - 12, 11), 3, 3); }
        QPointF A = ab.center(), B = scr.center();
        if (k > 0.18 && k < 0.5) {
            QPointF c = fly(A, B, (k - 0.18) / 0.32);
            QRectF chip(c.x() - 26, c.y() - 7, 52, 14);
            p.setPen(Qt::NoPen); p.setBrush(a); p.drawRoundedRect(chip, 7, 7);
            p.setPen(Qt::white); p.drawText(chip, Qt::AlignCenter, "посилання");
        }
        if (k >= 0.5) {
            double g_ = E((k - 0.5) / 0.15);
            double ww = 40 + (lw - 30 - 40) * g_, wh = 26 + (lh - 30 - 26) * g_;
            QRectF br(scr.center().x() - ww / 2, scr.center().y() + 6 - wh / 2, ww, wh);
            p.setPen(QPen(QColor(255, 255, 255, 60), 1)); p.setBrush(QColor(245, 245, 248)); p.drawRoundedRect(br, 5, 5);
            p.setPen(Qt::NoPen); p.setBrush(QColor(220, 222, 228)); p.drawRoundedRect(QRectF(br.left(), br.top(), br.width(), 12), 5, 5);
            if (g_ > 0.9) {
                p.setBrush(Qt::white); p.drawRoundedRect(QRectF(br.left() + 20, br.top() + 2.5, br.width() - 40, 7), 3.5, 3.5);
                p.setBrush(QColor(255, 0, 51, 210)); p.drawRoundedRect(QRectF(br.center().x() - 34, br.top() + 22, 68, 42), 4, 4);
                p.setBrush(Qt::white);
                p.drawPolygon(QPolygonF({QPointF(br.center().x() - 6, br.top() + 36), QPointF(br.center().x() - 6, br.top() + 50), QPointF(br.center().x() + 7, br.top() + 43)}));
            }
        }
    }
    p.setFont(uiFont(11)); p.setPen(T.text2);
    p.drawText(QRectF(8, 18 + lh + 24, W - 16, 30), Qt::AlignCenter | Qt::TextWordWrap, modes().value(m));
}
#endif
