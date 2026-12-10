#include "previews_look.h"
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
        if (gh.left() < scr.left() + 6) gh.moveLeft(scr.left() + 6);   // виправлення: привид не вилазить за ліву межу екрана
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
    p.setFont(uiFont(12)); p.setPen(T.text2);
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
    p.setPen(Qt::NoPen); p.setBrush(QColor(20, 20, 22, 150));   // топбар і док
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
