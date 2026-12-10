#include "nav.h"

QList<PageDef> PAGES;
QStringList PAGE_GROUPS;
QString MGSHARE;

void initNav() {
    if (!PAGES.isEmpty()) return;
    MGSHARE = hp(".local/bin/mgos-share");
    // (id для --page, заголовок, гліф, колір іконки, група сайдбару)
    PAGES = {
        {"wifi", "Wi-Fi", G::wifi, "#0a84ff", 0},
        {"bluetooth", "Bluetooth", G::bt, "#0a84ff", 0},
        {"mgshare", "Mg Share", GL(U"\U000F011C"), "#30d158", 0},
        {"appearance", "Вигляд", G::palette, "#5e5ce6", 1},
        {"wallpapers", "Шпалери", G::image, "#32ade6", 1},
        {"pixelwp", "Піксельні шпалери", GL(U"\U000F0D74"), "#bf5af2", 1},
        {"asciiwp", "Символи", GL(U"\U000F0A6B"), "#30d158", 1},
        {"login", "Екран входу", GL(U"\U000F033E"), "#5856d6", 1},
        {"look", "Іконки і курсор", GL(U"\U000F01BF"), "#bf5af2", 1},
        {"dock", "Док", G::dock, "#1c1c1e", 1},
        {"panels", "Панелі та віджети", G::panels, "#ff9f0a", 1},
        {"dashboard", "Дашборд", GL(U"\U000F056E"), "#34c759", 1},
        {"osd", "OSD і сповіщення", GL(U"\U000F0E1E"), "#30b0c7", 1},
        {"kiosk", "Kiosk", GL(U"\U000F0379"), "#ff9f0a", 4},
        {"display", "Екран", G::monitor, "#0a84ff", 2},
        {"sound", "Звук", G::sound, "#ff375f", 2},
        {"sounds", "Системні звуки", G::bell, "#ff2d55", 2},
        {"trackpad", "Трекпад", G::touch, "#8e8e93", 3},
        {"mouse", "Миша", GL(U"\U000F037D"), "#8e8e93", 3},
        {"magicmouse", "Magic Mouse", GL(U"\U000F037D"), "#c7c7cc", 3},
        {"keyboard", "Клавіатура", G::keyboard, "#8e8e93", 3},
        {"magickb", "Magic Keyboard", G::keyboard, "#c7c7cc", 3},
        {"games", "Ігри", GL(U"\U000F0297"), "#ff453a", 5},
        {"power", "Продуктивність", GL(U"\U000F04C5"), "#ff9f0a", 4},   // id «power» лишився — на нього посилаються --page і док
        {"system", "Система", G::cog, "#8e8e93", 4},
        {"about", "Про систему", G::info, "#8e8e93", 4},
        {"help", "Довідка", GL(U"\U000F02D7"), "#0a84ff", 4},
        {"developer", "Розробник", GL(U"\U000F0169"), "#636366", 4},
        {"profile", "Профіль", G::account, "#ff9f0a", 4},   // вхід — картка акаунта вгорі сайдбару (окремого пункту немає)
    };
    PAGE_GROUPS = {"Мережа", "Оформлення", "Екран і звук", "Пристрої введення", "Система", "Ігри"};
}

int pageIndex(const QString &id) {
    for (int i = 0; i < PAGES.size(); i++) if (PAGES[i].id == id) return i;
    return -1;
}

// ---------------- Mg Share ----------------
QList<MgDevice> mgshare_devices() {
    QString out = runCapture(MGSHARE, {"devices"}, 3000);
    QString avd = qEnvironmentVariable("XDG_CONFIG_HOME", hp(".config")) + "/mgos/share/avatars/";
    QList<MgDevice> res;
    for (const QString &ln : out.split('\n')) {
        const QStringList f = ln.split('\t');
        if (f.size() >= 4 && !f[0].isEmpty()) {
            QString av = avd + f[0] + ".png";
            res.append({f[0], f[1], f[2], f[3] == "1", QFile::exists(av) ? av : QString()});
        }
    }
    return res;
}
QString mgshare_downloads() {
    QString d = runCapture("xdg-user-dir", {"DOWNLOAD"}, 2000).trimmed();
    return (!d.isEmpty() && d != homePath()) ? d : hp("Downloads");
}
QPixmap round_pixmap(const QString &path, int size) {
    QPixmap src(path);
    if (src.isNull()) return {};
    src = src.scaled(size * 2, size * 2, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    QPixmap pm(size * 2, size * 2);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath pp; pp.addEllipse(QRectF(0, 0, size * 2, size * 2));
    p.setClipPath(pp);
    // виправлення: KeepAspectRatioByExpanding дає пікселі більші за квадрат — центруємо, а не притискаємо до (0,0)
    p.drawPixmap((size * 2 - src.width()) / 2, (size * 2 - src.height()) / 2, src);
    p.end();
    pm.setDevicePixelRatio(2);
    return pm;
}

MgSharePairDialog::MgSharePairDialog(QWidget *parent) : QDialog(parent) {
    setWindowTitle("Додати пристрій — Mg Share");
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(24, 20, 24, 18); lay->setSpacing(12);
    auto *t = new QLabel("Відкрийте Mg Share на телефоні → «Додати пристрій» і наведіть камеру на код.\n"
                         "Немає застосунку? Відскануйте код звичайною камерою — там буде посилання на .apk.");
    t->setWordWrap(true); t->setProperty("role", "desc");
    lay->addWidget(t);
    qr = new QLabel("Готую код…"); qr->setAlignment(Qt::AlignCenter); qr->setMinimumSize(260, 260);
    lay->addWidget(qr);
    status = new QLabel; status->setAlignment(Qt::AlignCenter); status->setWordWrap(true);
    lay->addWidget(status);
    auto *row = new QHBoxLayout; row->addStretch(); row->addWidget(new LinkButton("Скасувати", [this] { reject(); })); lay->addLayout(row);
    setMinimumWidth(420);   // виправлення: довгий опис стискав діалог і текст обрізався
    proc = new QProcess(this);
    connect(proc, &QProcess::readyReadStandardOutput, this, &MgSharePairDialog::readOut);
    connect(proc, &QProcess::finished, this, [this] { if (!paired && status->text().isEmpty()) status->setText("Службу не вдалося запустити"); });
    connect(proc, &QProcess::errorOccurred, this, [this] { if (status->text().isEmpty()) status->setText("Службу не вдалося запустити"); });
    proc->start(MGSHARE, {"pair"});
}
void MgSharePairDialog::readOut() {
    for (const QString &ln : QString::fromUtf8(proc->readAllStandardOutput()).split('\n')) {
        int i = ln.indexOf('|');
        QString k = i < 0 ? ln : ln.left(i), v = i < 0 ? QString() : ln.mid(i + 1);
        if (k == "QR") {
            QPixmap pm(v);
            if (!pm.isNull()) qr->setPixmap(pm.scaled(260, 260, Qt::KeepAspectRatio, Qt::FastTransformation));
            status->setText("Чекаю на телефон… (код дійсний 5 хв)");
        } else if (k == "PAIRED") {
            paired = true;
            status->setText("З'єднано: " + v.section('|', 1));
            QTimer::singleShot(900, this, &QDialog::accept);
        } else if (k == "EXPIRED") status->setText("Код застарів — відкрийте «Додати» ще раз");
        else if (k == "ERROR") status->setText(v == "nonet" ? QString("Немає мережі — під'єднайтесь до Wi-Fi") : "Помилка: " + v);
    }
}
void MgSharePairDialog::done(int r) {
    if (proc->state() != QProcess::NotRunning) { proc->terminate(); proc->waitForFinished(800); }
    QDialog::done(r);
}

// ---------------- SideGroup ----------------
SideGroup::SideGroup(const QString &title) {
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0); v->setSpacing(3);
    header = new QLabel(title.toUpper());
    header->setProperty("role", "sidehdr");   // колір/розмір — із глобального QSS (раніше фарбувався при створенні й не слідував темі)
    QFont f = header->font(); f.setLetterSpacing(QFont::AbsoluteSpacing, 0.6); header->setFont(f);
    v->addWidget(header);
    box = new QWidget;
    box->installEventFilter(this);   // малюємо підкладку у paintEvent коробки
    il = new QVBoxLayout(box);
    il->setContentsMargins(3, 3, 3, 3); il->setSpacing(1);
    v->addWidget(box);
}
void SideGroup::add(SidebarItem *it) { items << it; il->addWidget(it); }
bool SideGroup::eventFilter(QObject *o, QEvent *e) {
    if (o == box && e->type() == QEvent::Paint) {
        QPainter p(box);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(T.side_border, 1)); p.setBrush(tint(T.text, 9));
        p.drawRoundedRect(QRectF(box->rect()).adjusted(0.5, 0.5, -0.5, -0.5), 10, 10);
        return false;   // дочірні віджети малюються далі
    }
    return QWidget::eventFilter(o, e);
}

// ---------------- Результати пошуку ----------------
ResultHeader::ResultHeader(const QString &g, const QString &c, const QString &t) : glyph_(g), color_(c), title_(t) { setFixedHeight(30); }
void ResultHeader::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    draw_squircle_icon(p, QRectF(10, 6, 18, 18), glyph_, QColor(color_), 11);
    p.setFont(uiFont(11, QFont::Bold));
    p.setPen(T.text2);
    p.drawText(QRectF(36, 0, width() - 40, height()), Qt::AlignVCenter | Qt::AlignLeft, title_.toUpper());
}

ResultRow::ResultRow(const QString &t, const QString &d, const QString &q) : title_(t), desc_(d), query_(q) {
    setFixedHeight(44);
    setCursor(Qt::PointingHandCursor);
}
void ResultRow::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QRectF r = QRectF(rect()).adjusted(6, 1, -6, -1);
    if (active_ || hover_) { p.setPen(Qt::NoPen); p.setBrush(active_ ? accent() : T.hover); p.drawRoundedRect(r, 9, 9); }
    QColor white("white");
    QColor mainC = active_ ? white : T.text, sub = active_ ? QColor(255, 255, 255, 200) : T.text2, hit = active_ ? white : accent();
    qreal x0 = r.left() + 12, w = r.width() - 20;
    QFont f = uiFont(13), fb = uiFont(13, QFont::Bold);
    // назву ділимо на частини: до збігу / збіг / після
    int i = query_.isEmpty() ? -1 : title_.toLower().indexOf(query_);
    QList<QPair<QString, bool>> parts;
    if (i < 0) parts = {{title_, false}};
    else parts = {{title_.left(i), false}, {title_.mid(i, query_.size()), true}, {title_.mid(i + query_.size()), false}};
    qreal x = x0;
    for (auto &[txt, bold] : parts) {
        if (txt.isEmpty()) continue;
        const QFont &fnt = bold ? fb : f;
        QFontMetricsF fm(fnt);
        qreal avail = x0 + w - x;
        if (avail <= 4) break;
        QString shown = fm.elidedText(txt, Qt::ElideRight, avail);
        p.setFont(fnt); p.setPen(bold ? hit : mainC);
        p.drawText(QRectF(x, r.top() + 4, avail, 18), Qt::AlignVCenter | Qt::AlignLeft, shown);
        x += fm.horizontalAdvance(shown);
    }
    if (!desc_.isEmpty()) {
        QFont f2 = uiFont(11);
        p.setFont(f2); p.setPen(sub);
        p.drawText(QRectF(x0, r.top() + 22, w, 16), Qt::AlignVCenter | Qt::AlignLeft, QFontMetricsF(f2).elidedText(desc_, Qt::ElideRight, w));
    }
}
