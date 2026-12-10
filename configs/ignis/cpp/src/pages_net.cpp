// Порт mgset/pages_net.py: сторінки profile, wifi, bluetooth, mgshare.
#include "core.h"
#include "mgshare_guide.h"
#include <QTime>
#include <cmath>

static const QHash<QString, QString> &mgshareModes() {
    static const QHash<QString, QString> m = {
        {"pair", "Спершу один раз: Налаштування → «Додати пристрій» → у застосунку Mg Share наведіть камеру на код"},
        {"phone", "Телефон → ПК: на телефоні «Поділитися» → Mg Share → файл падає в «Отримані файли» на ПК"},
        {"pc", "Файл → на телефон: перетягніть файл на ГОДИННИК угорі екрана, відпустіть, у блоці «Надіслати» натисніть свій телефон"},
        {"link", "Посилання з телефона відкривається у браузері ПК (з ПК: mgos-share link)"},
    };
    return m;
}

MgShareGuide::MgShareGuide(QWidget *parent) : QWidget(parent) {
    setFixedHeight(262);
    clk_.start();
    timer_ = new QTimer(this);
    timer_->setInterval(16);
    connect(timer_, &QTimer::timeout, this, QOverload<>::of(&QWidget::update));
}
void MgShareGuide::showEvent(QShowEvent *e) { timer_->start(); QWidget::showEvent(e); }
void MgShareGuide::hideEvent(QHideEvent *e) { timer_->stop(); QWidget::hideEvent(e); }
void MgShareGuide::setMode(const QString &m) {
    if (mgshareModes().contains(m) && m != mode_) {
        mode_ = m; clk_.restart();
        if (onMode) onMode(m);
        update();
    }
}
qreal MgShareGuide::ease(qreal q) { q = qBound(0.0, q, 1.0); return q * q * (3.0 - 2.0 * q); }

void MgShareGuide::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    qreal t = clk_.elapsed() / 1000.0;
    int W = width();
    QColor a = accent(), green("#30d158"), ink = T.text;
    bool dark = g_dark;

    qreal lw = 330, lh = 186;
    qreal gap = qBound(40.0, W - lw - 84 - 40, 110.0);
    qreal lx = (W - lw - gap - 84) / 2.0 + 6;
    QRectF scr(lx, 18, lw, lh);
    p.setPen(QPen(tint(ink, 60), 1.4));
    p.setBrush(dark ? QColor(28, 28, 32) : QColor(60, 60, 66));
    p.drawRoundedRect(scr.adjusted(-6, -6, 6, 6), 10, 10);
    QLinearGradient g(scr.topLeft(), scr.bottomRight());
    g.setColorAt(0, tint(a, 90));
    g.setColorAt(1, dark ? QColor(20, 22, 30) : QColor(200, 205, 220));
    p.setPen(Qt::NoPen); p.setBrush(QBrush(g)); p.drawRoundedRect(scr, 4, 4);
    QPolygonF base({QPointF(scr.left() - 22, scr.bottom() + 8), QPointF(scr.right() + 22, scr.bottom() + 8),
                    QPointF(scr.right() + 10, scr.bottom() + 16), QPointF(scr.left() - 10, scr.bottom() + 16)});
    p.setBrush(tint(ink, 110)); p.drawPolygon(base);

    QRectF bar(scr.left(), scr.top(), lw, 16);
    p.setBrush(QColor(0, 0, 0, 120)); p.drawRect(bar);
    QRectF clock(scr.center().x() - 22, scr.top() + 2, 44, 12);
    p.setBrush(QColor(255, 255, 255, 40)); p.drawRoundedRect(clock, 6, 6);
    p.setFont(uiFont(9, QFont::Bold)); p.setPen(QColor(255, 255, 255));
    p.drawText(clock, Qt::AlignCenter, QTime::currentTime().toString("HH:mm"));

    qreal pw = 84, ph = 160, px = lx + lw + gap;
    QRectF phone(px, 18 + (lh + 16 - ph) / 2.0, pw, ph);
    p.setPen(QPen(tint(ink, 70), 1.4));
    p.setBrush(dark ? QColor(28, 28, 32) : QColor(60, 60, 66));
    p.drawRoundedRect(phone.adjusted(-4, -4, 4, 4), 14, 14);
    QRectF ps = phone.adjusted(1, 1, -1, -1);
    p.setPen(Qt::NoPen);
    p.setBrush(dark ? QColor(16, 17, 22) : QColor(236, 238, 244));
    p.drawRoundedRect(ps, 11, 11);
    p.setBrush(QColor(0, 0, 0, 200));
    p.drawRoundedRect(QRectF(ps.center().x() - 9, ps.top() + 4, 18, 5), 2.5, 2.5);

    auto fileIcon = [&](QPointF c, qreal s = 1.0, QColor col = QColor(), int al = 255) {
        if (!col.isValid()) col = a;
        col.setAlpha(al);
        qreal w = 16 * s, h = 20 * s;
        QRectF r(c.x() - w / 2, c.y() - h / 2, w, h);
        QPolygonF poly({r.topLeft(), QPointF(r.right() - 5 * s, r.top()), QPointF(r.right(), r.top() + 5 * s),
                        r.bottomRight(), r.bottomLeft()});
        p.setPen(QPen(QColor(255, 255, 255, al), 1.2)); p.setBrush(col); p.drawPolygon(poly);
    };
    auto fly = [](QPointF A, QPointF B, qreal k) {
        qreal ek = ease(k);
        return QPointF(A.x() + (B.x() - A.x()) * ek, A.y() + (B.y() - A.y()) * ek - 34 * std::sin(M_PI * ek));
    };
    auto toast = [&](QRectF r, const QString &text, qreal al, QColor col = QColor()) {
        if (al <= 0) return;
        p.setPen(Qt::NoPen); p.setBrush(tint(QColor(30, 32, 40), int(225 * al)));
        p.drawRoundedRect(r, 6, 6);
        p.setBrush(tint(col.isValid() ? col : green, int(255 * al)));
        p.drawEllipse(QPointF(r.left() + 9, r.center().y()), 4, 4);
        p.setFont(uiFont(9)); p.setPen(QColor(255, 255, 255, int(235 * al)));
        p.drawText(r.adjusted(17, 0, -3, 0), Qt::AlignVCenter | Qt::AlignLeft, text);
    };
    auto check = [&](QPointF c, qreal r, qreal al) {
        if (al <= 0) return;
        p.setPen(Qt::NoPen); p.setBrush(tint(green, int(255 * al))); p.drawEllipse(c, r, r);
        p.setPen(QPen(QColor(255, 255, 255, int(255 * al)), 2.2, Qt::SolidLine, Qt::RoundCap));
        p.drawPolyline(QPolygonF({QPointF(c.x() - r * 0.45, c.y()), QPointF(c.x() - r * 0.1, c.y() + r * 0.38),
                                  QPointF(c.x() + r * 0.5, c.y() - r * 0.35)}));
    };

    if (mode_ == "pair") {
        qreal k = std::fmod(t, 4.0) / 4.0;
        QRectF win(scr.center().x() - 46, scr.top() + 20, 92, 102);
        p.setPen(Qt::NoPen); p.setBrush(QColor(250, 250, 252)); p.drawRoundedRect(win, 6, 6);
        QPointF q0(win.center().x() - 36, win.top() + 8); qreal cell = 72.0 / 12.0;
        p.setBrush(QColor(20, 20, 24));
        for (int i = 0; i < 12; i++)
            for (int j = 0; j < 12; j++) {
                bool fin = (i < 3 && j < 3) || (i < 3 && j > 8) || (i > 8 && j < 3);
                if (fin || ((i * 7 + j * 13 + i * j) % 5 < 2))
                    p.drawRect(QRectF(q0.x() + j * cell, q0.y() + i * cell, cell, cell));
            }
        p.setFont(uiFont(8)); p.setPen(QColor(60, 60, 70));
        p.drawText(QRectF(win.left(), win.bottom() - 18, win.width(), 14), Qt::AlignCenter, "Додати пристрій");
        QRectF vf = ps.adjusted(8, 22, -8, -30);
        p.setPen(QPen(dark ? QColor(255, 255, 255, 200) : tint(ink, 160), 2));
        for (auto [cx_, cy_, dx, dy] : {std::tuple{vf.left(), vf.top(), 1, 1}, std::tuple{vf.right(), vf.top(), -1, 1},
                                        std::tuple{vf.left(), vf.bottom(), 1, -1}, std::tuple{vf.right(), vf.bottom(), -1, -1}}) {
            p.drawLine(QPointF(cx_, cy_), QPointF(cx_ + 9 * dx, cy_));
            p.drawLine(QPointF(cx_, cy_), QPointF(cx_, cy_ + 9 * dy));
        }
        if (k < 0.62) {
            qreal y = vf.top() + vf.height() * std::fmod(k / 0.62 * 2.0, 1.0);
            p.setPen(QPen(tint(a, 220), 2)); p.drawLine(QPointF(vf.left() + 3, y), QPointF(vf.right() - 3, y));
            p.setPen(QPen(tint(a, 60), 1, Qt::DashLine));
            p.drawLine(QPointF(ps.left(), ps.center().y()), QPointF(win.right(), win.center().y()));
        } else {
            qreal al = qMin(1.0, (k - 0.62) / 0.1);
            check(vf.center(), 14, al);
            toast(QRectF(scr.right() - 108, scr.top() + 16, 102, 18), "Телефон з'єднано", al);
        }
    } else if (mode_ == "phone") {
        qreal k = std::fmod(t, 4.2) / 4.2;
        static const char *gal[6] = {"#0a84ff", "#ff9f0a", "#30d158", "#bf5af2", "#ff375f", "#64d2ff"};
        for (int i = 0; i < 6; i++) {
            QRectF r(ps.left() + 6 + (i % 3) * 20, ps.top() + 16 + (i / 3) * 20, 17, 17);
            p.setPen(Qt::NoPen); p.setBrush(tint(QColor(gal[i]), 200)); p.drawRoundedRect(r, 3, 3);
        }
        qreal sk = k < 0.4 ? ease(qMin(1.0, k / 0.18)) : ease(1.0 - (k - 0.4) / 0.08);
        if (sk > 0) {
            QRectF sh(ps.left(), ps.bottom() - 54 * sk, ps.width(), 54);
            p.setBrush(dark ? QColor(44, 46, 56) : QColor(255, 255, 255));
            p.setPen(QPen(tint(ink, 40), 1));
            p.drawRoundedRect(sh, 9, 9);
            p.setFont(uiFont(8)); p.setPen(T.text2);
            p.drawText(QRectF(sh.left(), sh.top() + 4, sh.width(), 10), Qt::AlignCenter, "Поділитися");
            for (int i = 0; i < 3; i++) {
                QPointF c(sh.left() + 14 + i * 21, sh.top() + 27);
                bool hot = i == 0;
                qreal pulse = 1.0 + (hot && k > 0.2 && k < 0.4 ? 0.15 * std::sin(t * 9) : 0.0);
                p.setPen(Qt::NoPen); p.setBrush(hot ? green : tint(ink, 50));
                p.drawEllipse(c, 7 * pulse, 7 * pulse);
            }
            p.setPen(T.text); p.setFont(uiFont(6));
            p.drawText(QRectF(sh.left(), sh.top() + 36, 30, 10), Qt::AlignCenter, "Mg Share");
        }
        QPointF A(ps.center().x(), ps.bottom() - 30), B(scr.right() - 40, scr.top() + 50);
        if (k > 0.42 && k < 0.72) fileIcon(fly(A, B, (k - 0.42) / 0.3), 1.1);
        if (k >= 0.72) {
            qreal al = qMin(1.0, (k - 0.72) / 0.08);
            toast(QRectF(scr.right() - 116, scr.top() + 16, 110, 18), "Отримано: фото.jpg", al);
            QPointF fc(scr.left() + 30, scr.bottom() - 28);
            p.setPen(Qt::NoPen); p.setBrush(tint(QColor("#64d2ff"), int(230 * al)));
            p.drawRoundedRect(QRectF(fc.x() - 14, fc.y() - 9, 28, 20), 3, 3);
            p.setFont(uiFont(8)); p.setPen(QColor(255, 255, 255, int(220 * al)));
            p.drawText(QRectF(fc.x() - 30, fc.y() + 12, 60, 10), Qt::AlignCenter, "Отримані");
        }
    } else if (mode_ == "pc") {
        qreal k = std::fmod(t, 7.0) / 7.0;
        auto callout = [&](QPointF pt, int n, const QString &text, qreal al = 1.0) {
            if (al <= 0) return;
            QFont f = uiFont(10, QFont::Bold); p.setFont(f);
            int tw = QFontMetrics(f).horizontalAdvance(text);
            QRectF r(pt.x(), pt.y() - 10, tw + 30, 20);
            p.setPen(Qt::NoPen); p.setBrush(QColor(0, 0, 0, int(190 * al))); p.drawRoundedRect(r, 10, 10);
            p.setBrush(tint(a, int(255 * al))); p.drawEllipse(QPointF(r.left() + 10, r.center().y()), 7, 7);
            p.setPen(QColor(255, 255, 255, int(255 * al)));
            p.drawText(QRectF(r.left() + 3, r.top(), 14, 20), Qt::AlignCenter, QString::number(n));
            p.drawText(r.adjusted(22, 0, -6, 0), Qt::AlignVCenter, text);
        };
        auto cursor = [&](QPointF c) {
            QPolygonF cur({{0, 0}, {0, 14}, {4, 10.5}, {7, 16.5}, {9.5, 15.5}, {6.5, 9.5}, {12, 9.5}});
            cur.translate(c);
            p.setPen(QPen(QColor(0, 0, 0), 1)); p.setBrush(QColor(255, 255, 255)); p.drawPolygon(cur);
        };
        QRectF fm(scr.left() + 12, bar.bottom() + 40, 110, 88);
        p.setPen(QPen(QColor(255, 255, 255, 40), 1)); p.setBrush(QColor(36, 38, 46, 240)); p.drawRoundedRect(fm, 6, 6);
        p.setPen(Qt::NoPen); p.setBrush(QColor(255, 255, 255, 18)); p.drawRoundedRect(QRectF(fm.left(), fm.top(), fm.width(), 12), 6, 6);
        for (int i = 0; i < 3; i++) {
            p.setBrush(QColor(255, 255, 255, 30)); p.drawRoundedRect(QRectF(fm.left() + 62, fm.top() + 22 + i * 18, 40, 8), 3, 3);
        }
        QPointF home(fm.left() + 30, fm.top() + 44);
        p.setFont(uiFont(8)); p.setPen(QColor(255, 255, 255, 200));
        p.drawText(QRectF(home.x() - 26, home.y() + 16, 52, 12), Qt::AlignCenter, "фото.jpg");
        QPointF target(clock.center().x(), clock.center().y() + 2);
        qreal drag = ease((k - 0.08) / 0.27);
        if (k < 0.38) {
            QPainterPath path(QPointF(home.x() + 10, home.y() - 12));
            path.quadTo(QPointF(home.x() + 10, target.y() + 6), QPointF(target.x() - 26, target.y() + 6));
            p.setPen(QPen(tint(QColor("#ffd60a"), 230), 2, Qt::DashLine, Qt::RoundCap)); p.setBrush(Qt::NoBrush);
            p.drawPath(path);
            QPointF tip(target.x() - 24, target.y() + 6);
            p.setPen(Qt::NoPen); p.setBrush(QColor("#ffd60a"));
            p.drawPolygon(QPolygonF({tip, QPointF(tip.x() - 8, tip.y() - 5), QPointF(tip.x() - 8, tip.y() + 5)}));
            qreal pr = 3 + 3 * (0.5 + 0.5 * std::sin(t * 6)) + (k > 0.3 ? 4 : 0);
            p.setPen(QPen(QColor("#ffd60a"), 2)); p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(clock.adjusted(-pr, -pr, pr, pr), 8 + pr, 8 + pr);
        }
        if (k < 0.36) {
            QPointF c(home.x() + (target.x() - home.x()) * drag, home.y() + (target.y() + 4 - home.y()) * drag);
            fileIcon(c, 1.4);
            cursor(QPointF(c.x() + 4, c.y() + 4));
        }
        qreal popK = k < 0.9 ? ease((k - 0.36) / 0.08) : ease(1.0 - (k - 0.9) / 0.06);
        QRectF chip; bool hasChip = false;
        if (k > 0.36 && popK > 0) {
            QRectF pop(clock.center().x() - 62, bar.bottom() + 4, 124, 66 * popK);
            p.setPen(QPen(QColor(255, 255, 255, 60), 1)); p.setBrush(QColor(26, 28, 36, 245)); p.drawRoundedRect(pop, 10, 10);
            if (popK > 0.8) {
                p.setFont(uiFont(9, QFont::Bold)); p.setPen(QColor(255, 255, 255, 210));
                p.drawText(QRectF(pop.left(), pop.top() + 5, pop.width(), 11), Qt::AlignCenter, "Надіслати фото.jpg");
                chip = QRectF(pop.left() + 10, pop.top() + 24, pop.width() - 20, 30); hasChip = true;
                bool hot = k > 0.5 && k < 0.62;
                p.setPen(hot ? QPen(QColor("#ffd60a"), 2) : Qt::NoPen);
                p.setBrush(tint(a, hot ? 230 : 110)); p.drawRoundedRect(chip, 15, 15);
                p.setPen(Qt::NoPen); p.setBrush(QColor("#ff9fc8")); p.drawEllipse(QPointF(chip.left() + 15, chip.center().y()), 10, 10);
                p.setFont(uiFont(10, QFont::DemiBold)); p.setPen(QColor(255, 255, 255));
                p.drawText(chip.adjusted(31, 0, 0, 0), Qt::AlignVCenter, "Мій телефон");
            }
        }
        if (hasChip && k > 0.44 && k < 0.64) {
            qreal q = ease((k - 0.44) / 0.08);
            QPointF c0(target.x() + 4, target.y() + 6), c1(chip.center().x() + 10, chip.center().y() + 2);
            cursor(QPointF(c0.x() + (c1.x() - c0.x()) * q, c0.y() + (c1.y() - c0.y()) * q));
        }
        if (k > 0.62 && k < 0.8) {
            QPointF src(clock.center().x(), bar.bottom() + 40);
            fileIcon(fly(src, ps.center(), (k - 0.62) / 0.18), 1.4);
        }
        if (k >= 0.8) {
            qreal al = qMin(1.0, (k - 0.8) / 0.05);
            toast(QRectF(ps.left() + 3, ps.top() + 14, ps.width() - 6, 18), "фото.jpg ✓", al);
            check(QPointF(ps.center().x(), ps.center().y() + 10), 14, al);
        }
        callout(QPointF(fm.left(), fm.bottom() + 16), 1, "візьміть файл", k < 0.36 ? 1.0 : 0.35);
        if (k < 0.38) callout(QPointF(clock.right() + 12, clock.center().y() + 20), 2, "несіть на годинник", k > 0.04 ? 1.0 : 0.4);
        if (k > 0.42 && k < 0.8) callout(QPointF(clock.center().x() - 62, bar.bottom() + 88), 3, "натисніть на телефон", k < 0.64 ? 1.0 : 0.4);
    } else if (mode_ == "link") {
        qreal k = std::fmod(t, 4.2) / 4.2;
        QRectF ab(ps.left() + 5, ps.top() + 14, ps.width() - 10, 11);
        p.setPen(Qt::NoPen); p.setBrush(tint(ink, 40)); p.drawRoundedRect(ab, 5.5, 5.5);
        p.setFont(uiFont(7)); p.setPen(T.text2);
        p.drawText(ab, Qt::AlignCenter, "youtu.be/…");
        for (int i = 0; i < 4; i++) {
            p.setPen(Qt::NoPen); p.setBrush(tint(ink, 28));
            p.drawRoundedRect(QRectF(ps.left() + 6, ab.bottom() + 6 + i * 16, ps.width() - 12, 11), 3, 3);
        }
        QPointF A = ab.center(), B = scr.center();
        if (k > 0.18 && k < 0.5) {
            QPointF c = fly(A, B, (k - 0.18) / 0.32);
            QRectF chip(c.x() - 26, c.y() - 7, 52, 14);
            p.setPen(Qt::NoPen); p.setBrush(a); p.drawRoundedRect(chip, 7, 7);
            p.setPen(QColor(255, 255, 255)); p.drawText(chip, Qt::AlignCenter, "посилання");
        }
        if (k >= 0.5) {
            qreal g_ = ease((k - 0.5) / 0.15);
            qreal ww = 40 + (lw - 30 - 40) * g_, wh = 26 + (lh - 30 - 26) * g_;
            QRectF br(scr.center().x() - ww / 2, scr.center().y() + 6 - wh / 2, ww, wh);
            p.setPen(QPen(QColor(255, 255, 255, 60), 1)); p.setBrush(QColor(245, 245, 248)); p.drawRoundedRect(br, 5, 5);
            p.setPen(Qt::NoPen); p.setBrush(QColor(220, 222, 228)); p.drawRoundedRect(QRectF(br.left(), br.top(), br.width(), 12), 5, 5);
            if (g_ > 0.9) {
                p.setBrush(QColor(255, 255, 255)); p.drawRoundedRect(QRectF(br.left() + 20, br.top() + 2.5, br.width() - 40, 7), 3.5, 3.5);
                p.setBrush(QColor(255, 0, 51, 210)); p.drawRoundedRect(QRectF(br.center().x() - 34, br.top() + 22, 68, 42), 4, 4);
                p.setBrush(QColor(255, 255, 255));
                p.drawPolygon(QPolygonF({QPointF(br.center().x() - 6, br.top() + 36), QPointF(br.center().x() - 6, br.top() + 50),
                                         QPointF(br.center().x() + 7, br.top() + 43)}));
            }
        }
    }
    p.setFont(uiFont(11)); p.setPen(T.text2);
    p.drawText(QRectF(8, 18 + lh + 24, W - 16, 30), Qt::AlignCenter | Qt::TextWordWrap, mgshareModes().value(mode_));
}

static QString mgshareSig(const QList<MgDevice> &devs) {
    QStringList parts;
    for (const auto &d : devs)
        parts << QString("%1|%2|%3|%4|%5").arg(d.id, d.name, d.type, d.online ? "1" : "0", d.avatar);
    return parts.join('\n');
}

// ---------------- Профіль ----------------
static QWidget *buildProfile(MeguminSettings *s) {
    QVBoxLayout *lay;
    QScrollArea *page = s->pageBase("profile", lay);
    auto *pc = new ProfileCard([s] { s->setSddmAvatar(); });
    lay->addWidget(pc);
    QObject::connect(s, &MeguminSettings::settingChanged, pc, [pc](const QString &k, const QJsonValue &) {
        if (k == "sddm_avatar") pc->reload();
    });
    if (s->building >= 0)
        s->pageWords[s->building] << "профіль" << "аватар" << "ім'я" << "email" << "обліковий запис";

    QJsonObject info = profile_info();
    auto field = [s, pc](const QString &key, const QString &val, const QString &ph, int width = 280) {
        auto *e = new QLineEdit(val);
        e->setPlaceholderText(ph);
        e->setFixedWidth(width);
        QObject::connect(e, &QLineEdit::editingFinished, s, [s, e, key, pc] {
            s->saveSetting(key, e->text().trimmed());
            pc->reload();
            s->account->reload();
        });
        return e;
    };

    s->section(lay, "Особисте");
    lay->addWidget(s->createCard({
        new SettingRow("Ім'я", "Показується в Налаштуваннях і на картці профілю",
                       field("profile_name", info["name"].toString(), info["user"].toString())),
        new SettingRow("Email", "Необов'язково", field("profile_email", info["email"].toString(), "name@example.com")),
        new SettingRow("Опис", "Коротко про себе", field("profile_bio", info["bio"].toString(), "Напр.: люблю піксель-арт")),
    }));

    s->section(lay, "Аватарка");
    lay->addWidget(s->createCard({
        new SettingRow("Змінити фото", "Кругла аватарка тут, в SDDM і ~/.face", nullptr, [s] { s->setSddmAvatar(); }),
    }));

    s->section(lay, "Система");
    auto val = [](const QString &t) {
        auto *l = new QLabel(t);
        l->setProperty("role", "value");
        l->setTextInteractionFlags(Qt::TextSelectableByMouse);
        return l;
    };
    lay->addWidget(s->createCard({
        new SettingRow("Користувач", "", val(info["user"].toString())),
        new SettingRow("Ім'я хоста", "", val(info["host"].toString())),
        new SettingRow("Система", "", val(info["os"].toString())),
        new SettingRow("Ядро", "", val(info["kernel"].toString())),
    }));
    return page;
}

// ---------------- Wi-Fi / Bluetooth ----------------
static QWidget *buildWifi(MeguminSettings *s) {
    QVBoxLayout *lay;
    QScrollArea *page = s->pageBase("wifi", lay);
    s->hero(lay, "wifi", "Бездротова мережа. Список мереж і паролі — у менеджері мереж.", s->sw("wifi_enabled"));
    lay->addWidget(s->createCard({
        new SettingRow("Мережі та підключення", "Вибір мережі, пароль, VPN (nmtui)", nullptr,
                       [s] { s->launchApp("kitty -e nmtui"); }),
        new SettingRow("Control Center", "Швидке перемикання мереж у панелі SYSui", nullptr,
                       [s] { s->launchApp(QString("echo 'page|network' | socat - UNIX-CLIENT:%1/.config/SYSui/cc.sock").arg(homePath())); }),
    }));
    return page;
}

static QWidget *buildBluetooth(MeguminSettings *s) {
    QVBoxLayout *lay;
    QScrollArea *page = s->pageBase("bluetooth", lay);
    s->hero(lay, "bluetooth", "Навушники, миші, геймпади та інші бездротові пристрої.", s->sw("bluetooth_enabled"));
    lay->addWidget(s->createCard({
        new SettingRow("Пристрої", "Пошук і підключення (bluetuith)", nullptr,
                       [s] { s->launchApp("kitty -e bluetuith"); }),
        new SettingRow("Менеджер Blueman", "Розширені налаштування та передача файлів", nullptr,
                       [s] { s->launchApp("blueman-manager"); }),
    }));
    return page;
}

// ---------------- Mg Share ----------------
static QWidget *buildMgshare(MeguminSettings *s) {
    QVBoxLayout *lay;
    QScrollArea *page = s->pageBase("mgshare", lay);
    s->hero(lay, "mgshare", "Обмін файлами з телефоном через Wi-Fi: список з'єднаних пристроїв, додати новий або забути старий.");

    auto *G_ = new MgShareGuide;
    auto *steps = new SegmentedSelector("mgshare_step",
                                        {{"pc", "ПК → телефон"}, {"phone", "Телефон → ПК"},
                                         {"link", "Посилання"}, {"pair", "Додати телефон"}},
                                        "pc", [G_](const QString &, const QJsonValue &v) { G_->setMode(v.toString()); },
                                        nullptr, 128);
    G_->onMode = [steps](const QString &m) { steps->select(m, false); };

    s->section(lay, "Як користуватись");
    auto *sh = new QHBoxLayout; sh->addStretch(); sh->addWidget(steps); sh->addStretch();
    lay->addLayout(sh);
    lay->addWidget(new GroupCard(G_));

    QList<MgDevice> devs = mgshare_devices();
    QString sig = mgshareSig(devs);
    s->section(lay, "Мої пристрої");
    QList<SettingRow *> rows;
    for (const MgDevice &d : devs) {
        auto *ctl = new QWidget;
        auto *cl = new QHBoxLayout(ctl); cl->setContentsMargins(0, 0, 0, 0); cl->setSpacing(10);
        if (!d.avatar.isEmpty()) {
            QPixmap pm = round_pixmap(d.avatar, 28);
            if (!pm.isNull()) {
                auto *al = new QLabel; al->setPixmap(pm); cl->addWidget(al);
            }
        }
        auto *btn = new LinkButton("Забути", nullptr);
        QString did = d.id;
        QObject::connect(btn, &QAbstractButton::clicked, s, [s, btn, did] {
            if (btn->text() != "Точно забути?") {
                btn->setLabel("Точно забути?");
                return;
            }
            QProcess::execute(MGSHARE, {"forget", did});
            s->rebuildPage("mgshare");
        });
        cl->addWidget(btn);
        QString what = d.type == "laptop" ? "Ноутбук" : "Телефон";
        QString desc = QString("%1 · %2").arg(what, d.online ? "● на зв'язку" : "не видно (застосунок закритий або інша мережа)");
        rows << new SettingRow(d.name, desc, ctl);
    }
    if (rows.isEmpty())
        rows << new SettingRow("Ще немає пристроїв", "Натисніть «Додати пристрій» і відскануйте код телефоном");
    lay->addWidget(s->createCard(rows));

    auto add = [s] {
        MgSharePairDialog dlg(s);
        if (dlg.exec() == QDialog::Accepted) s->rebuildPage("mgshare");
    };
    QString dlDir = mgshare_downloads();
    QString dlShort = dlDir;
    dlShort.replace(homePath(), "~");
    lay->addWidget(s->createCard({
        new SettingRow("Додати пристрій", "QR-код для з'єднання з телефоном (застосунок Mg Share)",
                       new LinkButton("Додати…", add), add, G_, "pair"),
        new SettingRow("Отримані файли", "Файли з телефона падають у " + dlShort,
                       new LinkButton("Відкрити", [dlDir] { spawn("xdg-open", {dlDir}); }),
                       [dlDir] { spawn("xdg-open", {dlDir}); }, G_, "phone"),
    }));

    // статус «на зв'язку» оновлюється сам, поки сторінка відкрита
    auto *timer = new QTimer(page);
    timer->setInterval(8000);
    QObject::connect(timer, &QTimer::timeout, s, [s, sig] {
        if (s->currentPage() == pageIndex("mgshare") && mgshareSig(mgshare_devices()) != sig)
            s->rebuildPage("mgshare");
    });
    timer->start();
    return page;
}

MG_REGISTER_PAGE("profile", buildProfile);
MG_REGISTER_PAGE("wifi", buildWifi);
MG_REGISTER_PAGE("bluetooth", buildBluetooth);
MG_REGISTER_PAGE("mgshare", buildMgshare);
