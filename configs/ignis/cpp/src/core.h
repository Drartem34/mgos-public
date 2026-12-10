#pragma once
// Порт mgset/core.py: MeguminSettings — вікно, сайдбар, QStackedWidget, навігація, пошук, збереження налаштувань.
#include "nav.h"
#include "input_dev.h"
#include "pages.h"

struct SearchEntry { int page; QString title, desc; QPointer<QWidget> widget; };

class MeguminSettings : public QWidget {
    Q_OBJECT
public:
    MeguminSettings();

    // --- стан (як у Python) ---
    QString configDir, configFile, accentColor;
    QJsonObject settings;
    TouchpadBackend *tp;
    QMap<int, QStringList> pageWords;
    QList<SearchEntry> searchIndex;
    QList<SettingRow *> allRows;
    FadeStackedWidget *pages;
    AccountCard *account;
    MeguminSwitch *accentWalSwitch = nullptr;   // сторінка «Вигляд» виставляє, щоб set_custom_accent міг скинути перемикач
    int building = -1;                          // індекс сторінки, що будується (для пошукового індексу)

    // --- налаштування ---
    QJsonValue value(const QString &k, const QJsonValue &def = QJsonValue()) const;   // settings → PANEL/TP_DEFAULTS → def
    void saveSetting(const QString &key, const QJsonValue &value);
    SaveCb saver() { return [this](const QString &k, const QJsonValue &v) { saveSetting(k, v); }; }
    void applySystemSetting(const QString &key, const QJsonValue &value);
    void applyUiTheme();
    void setCustomAccent(const QString &hex);
    void setAccentFromWal(bool on);
    QString walAccentColor();
    void launchApp(const QString &cmd, bool closeUi = false);
    void launchLocalInstaller();
    void installSddmAvatar(const QPixmap &pix);

    // --- навігація ---
    void go(int index, bool record = true);
    void openPage(const QString &spec);
    void rebuildPage(const QString &pid);
    int currentPage() const { return pages->currentIndex(); }

    // --- будівельники сторінок (інтерфейс для етапів 1-3) ---
    QScrollArea *pageBase(const QString &pid, QVBoxLayout *&lay);
    void hero(QVBoxLayout *lay, const QString &pid, const QString &desc, QWidget *control = nullptr);
    void section(QVBoxLayout *lay, const QString &title);
    GroupCard *createCard(const QList<SettingRow *> &rows);
    MeguminSwitch *sw(const QString &k, bool def = false);
    MeguminSlider *sl(const QString &k, int lo, int hi, const QString &suffix = "%", const SliderOpts &o = {});
    SegmentedSelector *seg(const QString &k, const SegOptions &opts, int segWidth = 0);
    SegmentedSelector *segInt(const QString &k, const QList<QPair<int, QString>> &opts, int def = 0, int segWidth = 0);
    SegmentedSelector *segBool(const QString &k, const QList<QPair<bool, QString>> &opts, bool def = false, int segWidth = 0);
    void setSddmAvatar();

signals:
    // Кожна збережена зміна (після запису в settings.json і системного застосування). Сторінки підписуються на ключі,
    // що торкаються їхніх віджетів (sddm_*, dock_q_stash, ui_scale:*, sounds_*, fan_mode, tp_*/mm_*/mk_* …).
    void settingChanged(const QString &key, const QJsonValue &value);
    void accentChanged();

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    bool eventFilter(QObject *, QEvent *) override;

private:
    void setupIconTheme();
    QJsonObject realSystemStates();
    void initUI();
    QWidget *stubPage(int i);
    void navHistory(int d);
    void filterSidebar(const QString &text);
    void showSearchResults(const QString &q);
    void resMove(int i);
    void openResult(int pg, QWidget *w);

    QProcess *earlyIcon = nullptr, *earlyAccent = nullptr;
    QList<int> history;
    int histPos = -1;
    QWidget *sidebar;
    QLineEdit *search;
    QScrollArea *sideScroll;
    QWidget *resultsBox;
    QVBoxLayout *resultsLay;
    QList<SidebarItem *> sideItems;
    QMap<int, SideGroup *> sideGroups;
    QList<ResultRow *> resRows;
    int resCur = -1, resHits = 0;
    NavButton *backBtn, *fwdBtn;
    QLabel *pageTitle;
};
