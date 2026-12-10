#pragma once
// Порт mgset/backend.py (+ styles.py): системні виклики, таблиці значень за замовчуванням, розмиття, вентилятор, бінди, звуки.
// НЕ портовано тут (прив'язані до сторінок): StatTile, FanCurveWidget — підуть з power-сторінкою.
#include "widgets.h"

void initBackend();   // заповнює таблиці + завантажує defaults.json (викликати один раз на старті, до QApplication не обов'язково)

using NamePairs = QList<QPair<QString, QString>>;
NamePairs list_themes(const QString &kind);   // "icons" | "cursors"
QString gsettings_get(const QString &key);
void set_gtk_ini(const QString &key, const QString &value);
QString sync_sddm_path();

struct Pack { QString name, desc, cmd; };
extern QList<Pack> ICON_PACKS, CURSOR_PACKS;

// Значення за замовчуванням (JSON-типи важливі: bool/число/рядок)
extern QJsonObject PANEL_DEFAULTS, TP_DEFAULTS, MK_DEFAULTS, BLUR_DEFAULTS, SOUND_DEFAULTS;
extern const QString MM_PARAMS, MK_PARAMS;

struct BlurSpec { QString key, opt; int lo, hi; double mul; QString title, desc; };
struct BlurBool { QString key, opt, title, desc; bool def; };
extern QList<BlurSpec> BLUR_SPEC;
extern QList<BlurBool> BLUR_BOOL;
extern QString BLUR_FILE;
QString blur_value(const QString &key, const QJsonValue &raw);
QString blur_option(const QString &key);
void write_blur_conf(const QJsonObject &settings);

extern QList<double> SCALE_CANDIDATES;
extern QString DISPLAY_OVERRIDES;
QString fmt_scale(double x);
bool scale_ok(int w, int h, double x);
QJsonArray hypr_monitors();

extern QString MGOS_FAN;
QString temp_color(int t);
struct FanStatus {
    QString rpm = "0", temp = "0", profile, mode = "auto", writable = "0", split = "1";
    QList<QPair<QString, int>> sensors;
};
FanStatus fan_status();
extern QString FAN_CURVE_FILE;
extern QList<QPair<int, int>> FAN_CURVE_DEFAULT;
struct FanBand { int lo, hi; QString name; };
extern QList<FanBand> FAN_BANDS;
QList<QPair<int, int>> load_fan_curve();
void save_fan_curve(const QList<QPair<int, int>> &pts);

// mfg-unlocker / Steam
extern QString MFG_CFG, MFG_RUN, MFG_DEFAULT_DLL;
extern QStringList MFG_DLL_NAMES;
QJsonObject mfg_load();
void mfg_save(const QJsonObject &c);
NamePairs steam_games();

// Довідка: бінди Hyprland
QPair<QString, QString> describe_bind(const QJsonObject &b);   // (опис, категорія)
QStringList bind_keys(const QJsonObject &b);

class KeyChips : public QWidget {
    Q_OBJECT
public:
    explicit KeyChips(const QStringList &keys, QWidget *parent = nullptr);
protected:
    void paintEvent(QPaintEvent *) override;
private:
    QStringList keys_;
    QList<int> ws_;
    QFont f_;
};

struct SoundEvent { QString id, title, desc; };
extern QList<SoundEvent> SOUND_EVENTS;
extern QString KBD_LED;   // назва пристрою підсвітки клавіатури (порожньо — нема)
NamePairs list_sound_themes();

// PIXEL_STYLES (styles.py)
extern NamePairs PIXEL_STYLES, PIXEL_STYLES_WP;
