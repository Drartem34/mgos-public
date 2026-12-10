#include "theme.h"

static Tokens mkDark() {
    Tokens t;
    t.win = QColor(30, 30, 32, 238); t.sidebar = QColor(52, 52, 56, 170); t.side_border = QColor(255, 255, 255, 22);
    t.card = QColor(44, 44, 47); t.card_border = QColor(255, 255, 255, 14); t.sep = QColor(255, 255, 255, 22);
    t.text = QColor("#f5f5f7"); t.text2 = QColor("#98989f"); t.ctrl = QColor(118, 118, 128, 70); t.seg_sel = QColor(99, 99, 102);
    t.hover = QColor(255, 255, 255, 14); t.field = QColor(118, 118, 128, 50); t.win_border = QColor(255, 255, 255, 30);
    t.knob_shadow = QColor(0, 0, 0, 90); t.track_off = QColor(120, 120, 128, 90);
    return t;
}
static Tokens mkLight() {
    Tokens t;
    t.win = QColor(246, 246, 248, 242); t.sidebar = QColor(255, 255, 255, 150); t.side_border = QColor(0, 0, 0, 18);
    t.card = QColor(255, 255, 255); t.card_border = QColor(0, 0, 0, 16); t.sep = QColor(0, 0, 0, 22);
    t.text = QColor("#1d1d1f"); t.text2 = QColor("#86868b"); t.ctrl = QColor(118, 118, 128, 36); t.seg_sel = QColor(255, 255, 255);
    t.hover = QColor(0, 0, 0, 10); t.field = QColor(0, 0, 0, 16); t.win_border = QColor(0, 0, 0, 34);
    t.knob_shadow = QColor(0, 0, 0, 55); t.track_off = QColor(120, 120, 128, 52);
    return t;
}
const Tokens DARK = mkDark();
const Tokens LIGHT = mkLight();
Tokens T = mkDark();
bool g_dark = true;
QString ACCENT = "#0a84ff";
QString FONT_UI = "Inter";
QString ICON_FONT = "JetBrainsMono Nerd Font";

QColor accent() { return QColor(ACCENT); }
QColor tint(const QColor &c, int a) { QColor x(c); x.setAlpha(a); return x; }
QString hexa(const QColor &c) { return c.name(QColor::HexArgb); }
void setTheme(bool dark) { g_dark = dark; T = dark ? DARK : LIGHT; }

QFont uiFont(int px, QFont::Weight w) {
    QFont f(FONT_UI);
    f.setPixelSize(px);
    f.setWeight(w);
    return f;
}

QString build_qss() {
    const QString a = ACCENT;
    QString q = R"(
    QWidget { font-family: "@font@"; color: @text@; font-size: 13px; }
    QLabel { background: transparent; }
    QLabel[role="h1"] { font-size: 15px; font-weight: 700; }
    QLabel[role="hero"] { font-size: 21px; font-weight: 700; }
    QLabel[role="herodesc"] { font-size: 12px; color: @text2@; }
    QLabel[role="row"] { font-size: 13px; }
    QLabel[role="desc"] { font-size: 11px; color: @text2@; }
    QLabel[role="value"] { font-size: 12px; color: @text2@; }
    QLabel[role="section"] { font-size: 13px; font-weight: 700; padding-left: 6px; }
    QLabel[role="side"] { font-size: 13px; }
    QLabel[role="sidegroup"] { font-size: 11px; font-weight: 700; color: @text2@; padding-left: 10px; }
    QLabel[role="sidehdr"] { font-size: 10px; font-weight: 600; color: @text2@; padding-left: 12px; }
    QLabel[role="chev"] { font-family: "@icon@"; font-size: 13px; color: @text2@; }
    QLabel[role="tick"] { font-size: 10px; color: @text2@; }
    QScrollArea, QScrollArea > QWidget > QWidget { background: transparent; border: none; }
    QScrollBar:vertical { width: 9px; background: transparent; margin: 3px 2px; }
    QScrollBar::handle:vertical { background: @scroll@; border-radius: 3px; min-height: 30px; }
    QScrollBar::add-line, QScrollBar::sub-line, QScrollBar::add-page, QScrollBar::sub-page { height: 0; background: none; }
    QLineEdit { background: @field@; border: 1px solid transparent; border-radius: 8px;
                padding: 5px 9px; font-size: 13px; selection-background-color: @a@; }
    QLineEdit:focus { border: 1px solid @a@; }
    QLineEdit#search { padding-left: 28px; border-radius: 9px; }
    QListView#wp { background: transparent; border: none; outline: none; color: @text@; }
    QListView#wp::item { padding: 6px; border-radius: 12px; }
    QListView#wp::item:selected, QListView#wp::item:hover { background: @a60@; }
    QMenu { background: @card@; border: 1px solid @cardb@; border-radius: 10px; padding: 5px; }
    QMenu::item { padding: 5px 22px 5px 22px; border-radius: 6px; color: @text@; }
    QMenu::item:selected { background: @a@; color: white; }
    QMenu::separator { height: 1px; background: @sep@; margin: 4px 8px; }
    QToolTip { background: @card@; color: @text@; border: 1px solid @cardb@; border-radius: 6px; padding: 4px 8px; }
    QDialog { background: @dlg@; }
    )";
    const QList<QPair<QString, QString>> m = {
        {"@font@", FONT_UI}, {"@icon@", ICON_FONT}, {"@text@", T.text.name()}, {"@text2@", T.text2.name()},
        {"@scroll@", hexa(tint(T.text, 60))}, {"@field@", hexa(T.field)}, {"@a60@", hexa(tint(QColor(a), 60))},
        {"@a@", a}, {"@card@", T.card.name()}, {"@cardb@", hexa(T.card_border)}, {"@sep@", hexa(T.sep)},
        {"@dlg@", g_dark ? "#2a2a2d" : "#f5f5f7"}};
    for (const auto &kv : m) q.replace(kv.first, kv.second);   // @a60@ раніше за @a@ не потрібно: розрізняються повним токеном
    return q;
}

void apply_palette() {
    // Палітра Qt під тему: стандартні діалоги (вибір кольору, файлів) не лишаються білими з білим текстом.
    QApplication::setStyle("Fusion");
    QPalette pal;
    QColor bg = g_dark ? QColor(36, 36, 40) : QColor(246, 246, 248);
    QColor base = g_dark ? QColor(28, 28, 31) : QColor(255, 255, 255);
    QColor txt = T.text;
    using R = QPalette::ColorRole;
    const QList<QPair<R, QColor>> roles = {
        {R::Window, bg}, {R::Base, base}, {R::AlternateBase, g_dark ? bg.lighter(110) : bg.darker(103)},
        {R::Button, g_dark ? bg.lighter(118) : QColor(255, 255, 255)}, {R::WindowText, txt}, {R::Text, txt},
        {R::ButtonText, txt}, {R::ToolTipBase, bg}, {R::ToolTipText, txt}, {R::PlaceholderText, T.text2},
        {R::Highlight, accent()}, {R::HighlightedText, QColor("white")}, {R::BrightText, QColor("white")}, {R::Link, accent()}};
    for (const auto &r : roles) pal.setColor(r.first, r.second);
    pal.setColor(QPalette::Disabled, R::Text, T.text2);
    pal.setColor(QPalette::Disabled, R::ButtonText, T.text2);
    QApplication::setPalette(pal);
}

QString pick_image_file(QWidget *parent, const QString &title) {
    // Системний вибір файлу (GTK4 через zenity — темна тема); запасний — Qt-діалог.
    QProcess p;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("GDK_DEBUG", "no-portals");   // без порталу діалог GTK3-Adwaita світлий; власний GTK4 слідує темі
    p.setProcessEnvironment(env);
    p.start("zenity", {"--file-selection", "--title=" + title, "--filename=" + homePath() + "/Pictures/",
                       "--file-filter=Зображення | *.png *.jpg *.jpeg *.webp *.PNG *.JPG *.JPEG", "--file-filter=Усі файли | *"});
    if (p.waitForStarted(2000)) {
        p.waitForFinished(-1);   // чекаємо відповіді користувача
        QString out = QString::fromUtf8(p.readAllStandardOutput()).trimmed();
        if (p.exitCode() == 0 && !out.isEmpty()) return out;
        if (p.exitCode() == 0 || p.exitCode() == 1) return {};   // 1 — «Скасувати»
    }
    return QFileDialog::getOpenFileName(parent, title, homePath(), "Images (*.png *.jpg *.jpeg *.webp)");
}

QPainterPath rounded(const QRectF &r, qreal rad) {
    QPainterPath p;
    p.addRoundedRect(r, rad, rad);
    return p;
}

void draw_squircle_icon(QPainter &p, QRectF rect, const QString &glyph, const QColor &color, int glyphPx) {
    // Кольорова «сквіркл»-іконка як у сайдбарі System Settings (білий гліф на градієнті)
    qreal r = rect.width() * 0.26;
    QColor c(color);
    QLinearGradient g(rect.topLeft(), rect.bottomLeft());
    g.setColorAt(0, c.lighter(122));
    g.setColorAt(1, c.darker(108));
    p.setPen(Qt::NoPen);
    p.setBrush(QBrush(g));
    p.drawPath(rounded(rect, r));
    p.setPen(QPen(QColor(255, 255, 255, 40), 0.8));
    p.setBrush(Qt::NoBrush);
    p.drawPath(rounded(rect.adjusted(0.4, 0.4, -0.4, -0.4), r));
    QFont f(ICON_FONT);
    f.setPixelSize(glyphPx ? glyphPx : int(rect.width() * 0.62));
    p.setFont(f);
    p.setPen(QColor("white"));
    p.drawText(rect, Qt::AlignCenter, glyph);
}
