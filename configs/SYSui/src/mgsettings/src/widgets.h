#pragma once
// Порт mgset/widgets.py: Switch, Slider, Segmented, MacPopup, LinkButton, IconPreview.
#include "theme.h"

class MeguminSwitch : public QAbstractButton {
    Q_OBJECT
public:
    MeguminSwitch(const QString &key, bool state, SaveCb cb, QWidget *parent = nullptr);
    QString key;
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
private:
    SaveCb cb_;
    qreal pos_, press_ = 0;
    QVariantAnimation *anim_, *panim_;
};

class MacSlider : public QSlider {
    Q_OBJECT
public:
    explicit MacSlider(int ticks = 0, QWidget *parent = nullptr);
    int ticks;
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
private:
    qreal xFor(int v) const;
    void drag(qreal x);
};

struct SliderOpts {
    QStringList labels;     // «Повільно … Швидко» замість значення
    int ticks = 0;
    int width = 200;
    std::function<QString(int)> fmt;
};

class MeguminSlider : public QWidget {
    Q_OBJECT
public:
    MeguminSlider(const QString &key, int value, int lo, int hi, const QString &suffix, SaveCb cb, const SliderOpts &o = {}, QWidget *parent = nullptr);
    MacSlider *slider;
    QLabel *label = nullptr;
    QString key;
private:
    QString text(int v) const;
    QString suffix_;
    std::function<QString(int)> fmt_;
    SaveCb cb_;
    QTimer *timer_;
};

using SegOptions = QList<QPair<QString, QString>>;

class SegmentedSelector : public QWidget {
    Q_OBJECT
public:
    SegmentedSelector(const QString &key, const SegOptions &options, const QString &current, SaveCb cb, QWidget *parent = nullptr, int segWidth = 0);
    void select(const QString &opt, bool save = true);
    QString current() const { return cur_; }
    QString key;
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
private:
    SegOptions opts_;
    QString cur_;
    SaveCb cb_;
    int segW_;
    qreal x_;
    QVariantAnimation *anim_;
};

class PowerProfileSelector : public SegmentedSelector {
    Q_OBJECT
public:
    PowerProfileSelector(const QString &current, SaveCb cb, QWidget *parent = nullptr);
};

class DockWhitelistEditor : public QWidget {
    Q_OBJECT
public:
    DockWhitelistEditor(const QString &current, SaveCb cb, QWidget *parent = nullptr);
    QLineEdit *input;
};

class LinkButton : public QAbstractButton {
    Q_OBJECT
public:
    LinkButton(const QString &text, std::function<void()> cb, QWidget *parent = nullptr);
    void setLabel(const QString &t);
protected:
    void paintEvent(QPaintEvent *) override;
private:
    QFont f_;
};

class MacPopup : public QAbstractButton {
    Q_OBJECT
public:
    MacPopup(const QString &key, const SegOptions &options, const QString &current, SaveCb cb, int width = 210, QWidget *parent = nullptr);
    void setOptions(const SegOptions &options, const QString &current = QString());
    QString current() const { return cur_; }
    QString key;
protected:
    void paintEvent(QPaintEvent *) override;
private:
    QString labelText() const;
    void openMenu();
    SegOptions opts_;
    QString cur_;
    SaveCb cb_;
};

class IconPreview : public QWidget {
    Q_OBJECT
public:
    explicit IconPreview(QWidget *parent = nullptr);
    void setIconTheme(const QString &t) { theme_ = t; update(); }
protected:
    void paintEvent(QPaintEvent *) override;
private:
    QString theme_;
};
