#pragma once
// Порт mgset/pickers.py (AppearancePicker, HsvPlane, AccentColorDialog, AccentPicker) + AvatarPicker/ImageCropperDialog з wallpapers.py
// та core.set_sddm_avatar / pick_accent_color / refresh_accent_views (як вільні функції — core.h не чіпаємо).
#include "core.h"

class AppearancePicker : public QWidget {
    Q_OBJECT
public:
    AppearancePicker(bool dark, SaveCb cb, QWidget *parent = nullptr);
    void setDark(bool d) { dark_ = d; update(); }
    bool dark() const { return dark_; }
protected:
    void mousePressEvent(QMouseEvent *) override;
    void paintEvent(QPaintEvent *) override;
private:
    bool dark_;
    SaveCb cb_;
};

class HsvPlane : public QWidget {
    Q_OBJECT
public:
    HsvPlane();
    QColor color() const { return QColor::fromHsvF(h_, s_, v_); }
    void setColor(const QColor &c);
signals:
    void changed();
protected:
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override { drag_ = 0; }
    void paintEvent(QPaintEvent *) override;
private:
    QRectF plane() const { return {0, 0, 240, 170}; }
    QRectF bar() const { return {0, 180, 240, 16}; }
    void apply(const QPointF &pos);
    double h_ = 0.6, s_ = 0.8, v_ = 1.0;
    int drag_ = 0;   // 0 — нічого, 1 — SV, 2 — відтінок
};

class AccentColorDialog : public QDialog {
    Q_OBJECT
public:
    explicit AccentColorDialog(const QString &start, QWidget *parent = nullptr);
    QString value() const { return plane_->color().name(); }
private:
    void setHex(const QString &text);
    void show_();
    HsvPlane *plane_;
    QLabel *swatch_;
    QLineEdit *hex_;
};

class AccentPicker : public QWidget {
    Q_OBJECT
public:
    explicit AccentPicker(MeguminSettings *owner, QWidget *parent = nullptr);
protected:
    void mousePressEvent(QMouseEvent *) override;
    void paintEvent(QPaintEvent *) override;
private:
    MeguminSettings *owner_;
};

class PhotoModel;
class AvatarPicker : public QDialog {
    Q_OBJECT
public:
    explicit AvatarPicker(QWidget *parent = nullptr);
    QString chosen;
private:
    void openPlace(int i);
    void goUp();
    void goBack();
    void activate(const QModelIndex &idx);
    void openFolder(const QString &path, bool record = true);
    void select(const QModelIndex &idx);
    void drawPreview(const QString &path);
    void acceptChoice() { if (!chosen.isEmpty()) accept(); }
    QString cwd;
    QStringList back_;
    QList<QPair<SidebarItem *, QString>> places_;
    NavButton *backBtn_, *upBtn_;
    QLabel *pathLbl_, *countLbl_, *preview_, *nameLbl_;
    QListView *grid_;
    PhotoModel *model_;
    QPushButton *okBtn_;
};

class ImageCropperDialog : public QDialog {
    Q_OBJECT
public:
    ImageCropperDialog(const QString &imagePath, const QString &accent, bool dark, QWidget *parent = nullptr);
    bool valid() const { return !orig_.isNull(); }
    QPixmap croppedImage() const;
protected:
    bool eventFilter(QObject *o, QEvent *e) override;
private:
    QPixmap orig_, disp_;
    QLabel *img_;
    QRubberBand *band_;
    QPoint origin_;
    bool dragging_ = false;
};

// --- вільні функції (колишні методи MeguminSettings) ---
void pickAccentColor(MeguminSettings *s);         // діалог точного вибору → s->setCustomAccent
void refreshAccentViews(MeguminSettings *s);      // перемалювати всі AccentPicker + хук сторінки піксельних шпалер
void setSddmAvatar(MeguminSettings *s);           // провідник → кроп → ~/.face(.icon), SDDM, картки профілю
extern std::function<void()> g_accentRefreshHook; // ставить сторінка «Піксельні шпалери» (перерендер прев'ю + синхронізація теми)
extern std::function<void()> g_avatarChangedHook; // ставить сторінка «Профіль» (profile_card.reload)
