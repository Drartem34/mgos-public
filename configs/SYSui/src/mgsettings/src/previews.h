#pragma once
// Порт mgset/previews.py: MgShareGuide (інші прев'ю додаються за потреби етапів 1-3).
#include "cards.h"
#include <QElapsedTimer>

class MgShareGuide : public QWidget, public IModePreview {
    Q_OBJECT
public:
    explicit MgShareGuide(QWidget *parent = nullptr);
    void setMode(const QString &mode) override;
    std::function<void(const QString &)> onMode;
protected:
    void showEvent(QShowEvent *) override;
    void hideEvent(QHideEvent *) override;
    void paintEvent(QPaintEvent *) override;
private:
    static qreal ease(qreal q);
    QString mode_ = "pc";
    QElapsedTimer clk_;
    QTimer *timer_;
};
