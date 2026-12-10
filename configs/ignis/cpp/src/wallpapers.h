#pragma once
// Порт mgset/wallpapers.py: фонові мініатюри, моделі списку (шпалери / вибір фото), делегат картки шпалер.
#include "core.h"
#include <QAbstractListModel>
#include <QStyledItemDelegate>
#include <QHash>
#include <QSet>

constexpr int WIDE_W = 400, WIDE_H = 250;   // мініатюри шпалер 16:10 (обрізані по центру, без сплющення)
QString thumb_name(const QString &path, bool wide);

class WallpaperModel : public QAbstractListModel {
    Q_OBJECT
public:
    explicit WallpaperModel(const QStringList &items = {}, QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : items.size(); }
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    void updateItems(const QStringList &newItems);
    QStringList items;
protected:
    virtual bool wide() const { return false; }
    QVariant baseData(const QModelIndex &index, int role) const;
    mutable QHash<int, QIcon> thumbnails;
    mutable QSet<int> loading;
    QIcon fallbackIcon;
private:
    void onThumbReady(int row, const QString &thumbPath);
};

// Вміст теки для вибору фото: спершу теки (з підписом), потім фото (мініатюри, без підпису)
class PhotoModel : public WallpaperModel {
    Q_OBJECT
public:
    explicit PhotoModel(QObject *parent = nullptr);
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
private:
    QIcon folderIcon;
};

// Шпалери в «Налаштуваннях»: широкі мініатюри, назва — у підказці
class WallGridModel : public WallpaperModel {
    Q_OBJECT
public:
    using WallpaperModel::WallpaperModel;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
protected:
    bool wide() const override { return true; }
};

// Застосувати шпалери (колишній apply_actual_wallpaper): блокуюча — викликати з фонового потоку. Без shell: шляхи з лапками безпечні.
void wp_apply_file(const QString &path, bool anime4k);
QString wp_read_current();   // ~/.cache/ignis/last_wallpaper.txt

// Картка шпалер у стилі macOS 26: заокруглена мініатюра, кільце акценту на поточних, тонка рамка при наведенні, значок «відео»/«динамічні»
class WallpaperDelegate : public QStyledItemDelegate {
    Q_OBJECT
public:
    WallpaperDelegate(std::function<QString()> current, QObject *parent = nullptr);
    static constexpr int CW = 198, CH = 132;
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override { return {CW, CH}; }
    void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
private:
    std::function<QString()> current_;
    QFont badgeFont_;
};
