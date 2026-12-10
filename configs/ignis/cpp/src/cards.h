#pragma once
// Порт mgset/cards.py (частина, потрібна каркасу): SettingRow, GroupCard, HeroCard, SidebarItem, TrafficLights, NavButton,
// AccountCard, FadeStackedWidget, ProfileCard, profile_info.
#include "widgets.h"

// Прев'ю, що реагує на наведення рядка (TrackpadPreview тощо — етап 2)
struct IModePreview {
    virtual ~IModePreview() = default;
    virtual void setMode(const QString &mode) = 0;
};

class SettingRow : public QWidget {
    Q_OBJECT
public:
    SettingRow(const QString &title, const QString &desc = {}, QWidget *control = nullptr, std::function<void()> onClick = nullptr,
               IModePreview *preview = nullptr, const QString &previewMode = {});
    QString title, description;
    QWidget *control;
    QLabel *descLbl = nullptr;
    void setDescription(const QString &d);
    void flash();
protected:
    void enterEvent(QEnterEvent *) override;
    void leaveEvent(QEvent *) override;
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
private:
    std::function<void()> onClick_;
    IModePreview *preview_;
    QString previewMode_;
    bool hover_ = false, flash_ = false;
};

class GroupCard : public QWidget {
    Q_OBJECT
public:
    explicit GroupCard(const QList<SettingRow *> &rows);
    explicit GroupCard(const QList<QWidget *> &widgets);
    explicit GroupCard(QWidget *single) : GroupCard(QList<QWidget *>{single}) {}
protected:
    void paintEvent(QPaintEvent *) override;
private:
    QList<QWidget *> rows_;
};

class PixelColorPicker : public QWidget {
    Q_OBJECT
public:
    static const QStringList COLORS;
    PixelColorPicker(const QString &current, std::function<void(const QString &)> onPick, QWidget *parent = nullptr);
    QString current;
protected:
    void mousePressEvent(QMouseEvent *) override;
    void paintEvent(QPaintEvent *) override;
private:
    std::function<void(const QString &)> onPick_;
};

class PixelPreviewCard : public QAbstractButton {
    Q_OBJECT
public:
    PixelPreviewCard(const QString &sid, const QString &name, std::function<void(const QString &)> onClick, QWidget *parent = nullptr);
    QString sid, name;
    bool active = false;
    void setImage(const QString &path);
protected:
    void paintEvent(QPaintEvent *) override;
private:
    QPixmap pix_;
};

class HeroCard : public QWidget {
    Q_OBJECT
public:
    HeroCard(const QString &glyph, const QString &color, const QString &title, const QString &desc, QWidget *control = nullptr);
protected:
    void paintEvent(QPaintEvent *) override;
private:
    QString glyph_, color_;
};

class SidebarItem : public QWidget {
    Q_OBJECT
public:
    SidebarItem(int index, const QString &glyph, const QString &color, const QString &text);
    int index;
    bool selected = false;
signals:
    void clicked(int index);
protected:
    void enterEvent(QEnterEvent *) override { hover_ = true; update(); }
    void leaveEvent(QEvent *) override { hover_ = false; update(); }
    void mousePressEvent(QMouseEvent *e) override { if (e->button() == Qt::LeftButton) emit clicked(index); }
    void paintEvent(QPaintEvent *) override;
private:
    QString glyph_, color_, text_;
    bool hover_ = false;
};

class TrafficLights : public QWidget {
    Q_OBJECT
public:
    explicit TrafficLights(QWidget *win);
protected:
    void enterEvent(QEnterEvent *) override { hover_ = true; update(); }
    void leaveEvent(QEvent *) override { hover_ = false; update(); }
    void mousePressEvent(QMouseEvent *e) override { e->accept(); }   // не віддаємо клік вікну (startSystemMove)
    void mouseReleaseEvent(QMouseEvent *) override { win_->close(); }
    void paintEvent(QPaintEvent *) override;
private:
    QWidget *win_;
    bool hover_ = false;
};

class NavButton : public QAbstractButton {
    Q_OBJECT
public:
    NavButton(const QString &glyph, std::function<void()> cb);
protected:
    void paintEvent(QPaintEvent *) override;
private:
    QString glyph_;
};

QJsonObject profile_info();   // name,user,host,os,kernel,email,bio

class AccountCard : public QWidget {
    Q_OBJECT
public:
    explicit AccountCard(std::function<void()> onClick);
    bool selected = false;
    void reload();
protected:
    void mousePressEvent(QMouseEvent *e) override { e->accept(); if (onClick_) onClick_(); }
    void paintEvent(QPaintEvent *) override;
private:
    std::function<void()> onClick_;
    QString name_;
    QPixmap pix_;
};

extern const QString PROFILE_AVATAR;

class ProfileCard : public QWidget {
    Q_OBJECT
public:
    explicit ProfileCard(std::function<void()> onAvatar);
    void reload();
protected:
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void paintEvent(QPaintEvent *) override;
private:
    QRectF avatarRect() const { return QRectF(22, (height() - 92) / 2.0, 92, 92); }
    std::function<void()> onAvatar_;
    QJsonObject info_;
    QPixmap pix_;
};

class FadeStackedWidget : public QStackedWidget {
    Q_OBJECT
public:
    using QStackedWidget::QStackedWidget;
    void fadeTo(int index);   // аналог перевизначеного setCurrentIndex у Python (метод не віртуальний у Qt)
private:
    QPropertyAnimation *anim_ = nullptr;
    QGraphicsOpacityEffect *eff_ = nullptr;
};
