#pragma once
// Порт mgset/nav.py: PAGES, групи сайдбару, SideGroup, ResultHeader/ResultRow, Mg Share допоміжні.
#include "cards.h"

struct PageDef { QString id, title, glyph, color; int group; };
extern QList<PageDef> PAGES;        // порядок = індекси QStackedWidget
extern QStringList PAGE_GROUPS;
void initNav();                     // заповнює PAGES (залежить від гліфів) — викликати на старті

int pageIndex(const QString &id);   // -1, якщо немає

struct MgDevice { QString id, name, type; bool online; QString avatar; };
QList<MgDevice> mgshare_devices();
QString mgshare_downloads();
extern QString MGSHARE;
QPixmap round_pixmap(const QString &path, int size);

class MgSharePairDialog : public QDialog {
    Q_OBJECT
public:
    explicit MgSharePairDialog(QWidget *parent = nullptr);
    bool paired = false;
    void done(int r) override;
private:
    void readOut();
    QLabel *qr, *status;
    QProcess *proc;
};

class SideGroup : public QWidget {
    Q_OBJECT
public:
    explicit SideGroup(const QString &title);
    void add(SidebarItem *it);
    QList<SidebarItem *> items;
protected:
    bool eventFilter(QObject *o, QEvent *e) override;
private:
    QLabel *header;
    QWidget *box;
    QVBoxLayout *il;
};

class ResultHeader : public QWidget {
    Q_OBJECT
public:
    ResultHeader(const QString &glyph, const QString &color, const QString &title);
protected:
    void paintEvent(QPaintEvent *) override;
private:
    QString glyph_, color_, title_;
};

class ResultRow : public QWidget {
    Q_OBJECT
public:
    ResultRow(const QString &title, const QString &desc, const QString &query);
    void setActive(bool v) { active_ = v; update(); }
    int page = -1;
    QPointer<QWidget> target;
signals:
    void clicked();
protected:
    void enterEvent(QEnterEvent *) override { hover_ = true; update(); }
    void leaveEvent(QEvent *) override { hover_ = false; update(); }
    void mousePressEvent(QMouseEvent *e) override { if (e->button() == Qt::LeftButton) emit clicked(); }
    void paintEvent(QPaintEvent *) override;
private:
    QString title_, desc_, query_;
    bool active_ = false, hover_ = false;
};
