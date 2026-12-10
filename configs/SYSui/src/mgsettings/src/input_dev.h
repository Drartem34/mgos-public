#pragma once
// Порт mgset/input_dev.py: TouchpadBackend + TrackpadPreview, MagicKeyboardPreview, MagicMousePreview.
#include "backend.h"
#include "cards.h"
#include <QElapsedTimer>

extern const QString TP_FILE;
double tp_sensitivity(double v);   // 0..100 → -1..1

class TouchpadBackend {
public:
    explicit TouchpadBackend(const QJsonObject *settings) : s_(settings) {}
    static QStringList magic_mice();
    static QStringList touchpads();
    QString render(const QStringList &pads, const QStringList &magic = {}) const;
    void apply();
    void install_driver();
    void install_haptic_access();
    void setup_gestures();
    void ensure_source();
    QJsonValue g(const QString &k) const { return s_->contains(k) ? (*s_)[k] : TP_DEFAULTS[k]; }
    int gi(const QString &k) const { return g(k).toVariant().toInt(); }
    double gd(const QString &k) const { return g(k).toVariant().toDouble(); }
    QString gs(const QString &k) const { return g(k).toVariant().toString(); }
    bool gb(const QString &k) const { return g(k).toBool(); }
private:
    QString b(const QString &k) const { return g(k).toBool() ? "true" : "false"; }
    QString tpAccel() const { return g("tp_noaccel").toBool() ? "flat" : gs("tp_accel"); }
    void tap3ForceApply();
    const QJsonObject *s_;   // спільний із вікном (як dict у Python): зміни видно одразу
};

class TrackpadPreview : public QWidget, public IModePreview {
    Q_OBJECT
public:
    explicit TrackpadPreview(TouchpadBackend *backend, QWidget *parent = nullptr);
    void setMode(const QString &m) override;
protected:
    void showEvent(QShowEvent *) override;
    void hideEvent(QHideEvent *) override;
    void paintEvent(QPaintEvent *) override;
private:
    TouchpadBackend *backend_;
    QString mode_ = "pointer";
    QElapsedTimer clk_;
    QTimer *timer_;
};

class MagicKeyboardPreview : public QWidget, public IModePreview {
    Q_OBJECT
public:
    explicit MagicKeyboardPreview(TouchpadBackend *backend, QWidget *parent = nullptr);
    void setMode(const QString &m) override;
protected:
    void paintEvent(QPaintEvent *) override;
private:
    QList<QPair<QString, QString>> roles() const;
    TouchpadBackend *backend_;
    QString mode_;
};

class MagicMousePreview : public QWidget, public IModePreview {
    Q_OBJECT
public:
    explicit MagicMousePreview(TouchpadBackend *backend, QWidget *parent = nullptr);
    void setMode(const QString &m) override;
    QString mode() const { return mode_; }
    void resetMode() { mode_.clear(); }
protected:
    void showEvent(QShowEvent *) override;
    void hideEvent(QHideEvent *) override;
    void paintEvent(QPaintEvent *) override;
private:
    static QPainterPath mousePath(qreal cx, qreal top, qreal w, qreal h);
    TouchpadBackend *backend_;
    QString mode_ = "point";
    QElapsedTimer clk_;
    QTimer *timer_;
};
