#pragma once
// Порт mgset/theme.py: палітри DARK/LIGHT, QSS, малювання, гліфи.
#include <QtWidgets>
#include "util.h"

struct Tokens {
    QColor win, sidebar, side_border, card, card_border, sep, ctrl, seg_sel, hover, field, win_border, knob_shadow, track_off;
    QColor text, text2;
};
extern Tokens T;              // поточні токени (як dict T у Python)
extern const Tokens DARK, LIGHT;
extern bool g_dark;           // T == DARK
extern QString ACCENT;        // "#0a84ff"
extern QString FONT_UI, ICON_FONT;

QColor accent();
QColor tint(const QColor &c, int a);
QString hexa(const QColor &c);             // #AARRGGBB для QSS
void setTheme(bool dark);                  // T = DARK/LIGHT
QString build_qss();
void apply_palette();
QString pick_image_file(QWidget *parent, const QString &title);
QPainterPath rounded(const QRectF &r, qreal rad);
void draw_squircle_icon(QPainter &p, QRectF rect, const QString &glyph, const QColor &color, int glyphPx = 0);
QFont uiFont(int px, QFont::Weight w = QFont::Normal);

inline QString GL(const char32_t *s) { return QString::fromUcs4(s); }
// Гліфи Nerd Font (Material Design Icons)
namespace G {
inline const QString wifi = GL(U"\U000F05A9"), bt = GL(U"\U000F00AF"), palette = GL(U"\U000F03D8"), image = GL(U"\U000F02E9"),
    monitor = GL(U"\U000F0379"), sound = GL(U"\U000F057E"), cog = GL(U"\U000F0493"), search = GL(U"\U000F0349"),
    panels = GL(U"\U000F056E"), battery = GL(U"\U000F0079"), touch = GL(U"\U000F0741"), dock = GL(U"\U000F10A9"),
    account = GL(U"\U000F0004"), keyboard = GL(U"\U000F030C"), bell = GL(U"\U000F009A"), info = GL(U"\U000F02FC"),
    power = GL(U"\U000F0425"), update = GL(U"\U000F06B0"), shield = GL(U"\U000F0498"), chev = GL(U"\U000F0142"),
    left = GL(U"\U000F0141"), right = GL(U"\U000F0142"), laptop = GL(U"\U000F0322");
}
