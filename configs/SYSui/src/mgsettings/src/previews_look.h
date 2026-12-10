#pragma once
// Порт mgset/previews.py (DockPreview, OsdPreview). MgShareGuide живе в previews.h/.cpp (інша задача).
// Малюються таймером 16 мс лише коли видимі.
#include "core.h"

QPixmap preview_wall();   // шпалери для міні-екранів (кадр відео / pywal) — кешується за шляхом

class DockPreview : public QWidget, public IModePreview {
    Q_OBJECT
public:
    explicit DockPreview(MeguminSettings *s, QWidget *parent = nullptr);
    void setMode(const QString &m) override;
protected:
    void showEvent(QShowEvent *) override;
    void hideEvent(QHideEvent *) override;
    void paintEvent(QPaintEvent *) override;
private:
    double g(const QString &k) const;
    bool gb(const QString &k) const { return g(k) != 0; }
    double ease(const QString &key, double target, double k = 0.18);
    MeguminSettings *s_;
    QString mode_;
    double t0_;
    QHash<QString, double> cur_;
    QTimer *timer_;
};

class OsdPreview : public QWidget, public IModePreview {
    Q_OBJECT
public:
    explicit OsdPreview(MeguminSettings *s, QWidget *parent = nullptr);
    void setMode(const QString &m) override;
protected:
    void showEvent(QShowEvent *e) override { timer_->start(); QWidget::showEvent(e); }
    void hideEvent(QHideEvent *e) override { timer_->stop(); QWidget::hideEvent(e); }
    void paintEvent(QPaintEvent *) override;
private:
    double ease(const QString &k, double v);
    MeguminSettings *s_;
    QString mode_;
    double t0_;
    QHash<QString, double> cur_;
    QTimer *timer_;
};
