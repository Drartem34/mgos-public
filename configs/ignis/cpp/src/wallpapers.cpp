#include "wallpapers.h"
#include "backend.h"
#include <QCryptographicHash>
#include <QThreadPool>
#include <QPointer>
#include <QThread>

QString thumb_name(const QString &path, bool wide) {
    return QCryptographicHash::hash((path + (wide ? "|wide" : "")).toUtf8(), QCryptographicHash::Md5).toHex() + ".png";
}

static bool isVideoExt(const QString &p) {
    static const QStringList v{"mp4", "webm", "gif", "mkv", "mov"};
    return v.contains(QFileInfo(p).suffix().toLower());
}

static QString thumbSource(const QString &orig) {
    if (!QFileInfo(orig).isDir()) return orig;
    int h = QTime::currentTime().hour();
    QString per = h >= 6 && h < 12 ? "morning" : h >= 12 && h < 18 ? "day" : h >= 18 && h < 22 ? "evening" : "night";
    for (const QString &name : {per, QString("day")})
        for (const char *ext : {"jpg", "png", "jpeg", "webp", "mp4", "webm", "gif"}) {
            QString p = QString("%1/%2.%3").arg(orig, name, ext);
            if (QFileInfo::exists(p)) return p;
        }
    return orig;
}

static void makeWide(const QString &orig, const QString &thumb) {
    if (QFileInfo::exists(thumb)) return;
    QString src = thumbSource(orig);
    if (isVideoExt(src)) {
        QString vf = QString("scale=%1:%2:force_original_aspect_ratio=increase,crop=%1:%2").arg(WIDE_W).arg(WIDE_H);
        runQuiet("ffmpeg", {"-loglevel", "error", "-ss", "1", "-i", src, "-frames:v", "1", "-vf", vf, thumb, "-y"}, 30000);
        if (!QFileInfo::exists(thumb))   // ролик коротший за 1 с
            runQuiet("ffmpeg", {"-loglevel", "error", "-i", src, "-frames:v", "1", "-vf", vf, thumb, "-y"}, 30000);
        return;
    }
    QImage img(src);   // QImage безпечний для фонових потоків, на відміну від QPixmap
    if (img.isNull()) return;
    img = img.scaled(WIDE_W, WIDE_H, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    img.copy((img.width() - WIDE_W) / 2, (img.height() - WIDE_H) / 2, WIDE_W, WIDE_H).save(thumb, "PNG");
}

static void makeSquare(const QString &orig, const QString &thumb) {
    if (QFileInfo::exists(thumb)) return;
    QString src = orig;
    if (QFileInfo(orig).isDir())
        for (const char *ext : {"jpg", "png", "jpeg", "webp", "mp4", "gif"}) {
            QString p = QString("%1/day.%2").arg(orig, ext);
            if (QFileInfo::exists(p)) { src = p; break; }
        }
    if (isVideoExt(src)) {
        runQuiet("ffmpeg", {"-i", src, "-ss", "00:00:00.000", "-vframes", "1", "-s", "300x300", thumb, "-y"}, 30000);   // без shell: шляхи з лапками більше не ламають команду
    } else {
        QImage img(src);
        if (!img.isNull()) img.scaled(300, 300, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation).save(thumb, "PNG");
    }
}

QString wp_read_current() { return readText(hp(".cache/ignis/last_wallpaper.txt")).trimmed(); }

void wp_apply_file(const QString &path, bool anime4k) {
    QString target = path;
    if (QFileInfo(path).isDir()) {   // динамічні: беремо кадр за порою доби
        int h = QTime::currentTime().hour();
        QString per = h >= 6 && h < 12 ? "morning" : h >= 12 && h < 18 ? "day" : h >= 18 && h < 22 ? "evening" : "night";
        for (const char *ext : {"jpg", "png", "jpeg", "webp", "mp4", "webm", "gif"}) {
            QString t = QString("%1/%2.%3").arg(path, per, ext);
            if (QFileInfo::exists(t)) { target = t; break; }
        }
    }
    writeFileAtomic(hp(".cache/ignis/last_wallpaper.txt"), path.toUtf8());
    runQuiet("pkill", {"-x", "pixel_wallpaper"});
    QString walTarget;
    static const QStringList vid{"mp4", "webm", "gif"};
    if (vid.contains(QFileInfo(target).suffix().toLower())) {
        runQuiet("pkill", {"-9", "mpvpaper"}); runQuiet("killall", {"awww-daemon"}); QFile::remove("/tmp/mpv-socket");
        // мінімум RAM: nvdec, буфер 512 КіБ, без кешу; Anime4K — профіль wallpaper з mpv.conf
        QString opts = QString(anime4k ? "profile=wallpaper " : "config=no glsl-shaders= ") +
            "input-ipc-server=/tmp/mpv-socket loop-file=inf hwdec=auto-safe no-audio panscan=1.0 cache=no demuxer-max-bytes=512KiB demuxer-max-back-bytes=128KiB";
        QProcess pr;
        pr.setProgram("nice"); pr.setArguments({"-n", "19", "mpvpaper", "-o", opts, "*", target});   // nice 19: ігри/робота мають перевагу
        pr.setStandardOutputFile(QProcess::nullDevice()); pr.setStandardErrorFile(QProcess::nullDevice());
        pr.startDetached();
        QString safe = QFileInfo(target).fileName().replace(' ', '_');
        walTarget = hp(".cache/ignis/sddm_frame_" + safe + ".png");
        runQuiet("ffmpeg", {"-i", target, "-ss", "00:00:00.000", "-vframes", "1", walTarget, "-y"}, 30000);
    } else {
        runQuiet("pkill", {"-9", "mpvpaper"});
        if (runQuiet("pgrep", {"awww-daemon"}) != 0) { spawn("awww-daemon", {}); QThread::msleep(500); }
        spawn("awww", {"img", target, "--resize", "crop", "--transition-type", "fade", "--transition-angle", "30",
                       "--transition-fps", "60", "--transition-duration", "2"});
        walTarget = target;
    }
    runQuiet("wal", {"-q", "-t", "-i", walTarget}, 60000);   // кольори + рестарт Waybar
    runQuiet("killall", {"-SIGUSR2", "waybar"});
    runQuiet(hp(".local/bin/mgos-wp-poster"), {}, 30000);   // постер для входу/SDDM
    spawn("sudo", {"-n", sync_sddm_path()});
    spawnShell("ignis reload");   // Ignis підтягує нові кольори
}

// ---------------- моделі ----------------
WallpaperModel::WallpaperModel(const QStringList &it, QObject *parent) : QAbstractListModel(parent), items(it) {
    fallbackIcon = QIcon::fromTheme("image-loading");
}

QVariant WallpaperModel::baseData(const QModelIndex &index, int role) const {
    if (!index.isValid()) return {};
    int row = index.row();
    if (role == Qt::DisplayRole) return QFileInfo(items[row]).fileName();
    if (role == Qt::DecorationRole) {
        if (thumbnails.contains(row)) return thumbnails[row];
        if (!loading.contains(row)) {
            loading.insert(row);
            QString path = items[row];
            bool w = wide();
            QPointer<WallpaperModel> self(const_cast<WallpaperModel *>(this));
            QThreadPool::globalInstance()->start([self, row, path, w] {
                QString dir = hp(".cache/ignis/wallpaper_thumbs");
                QDir().mkpath(dir);
                QString thumb = dir + "/" + thumb_name(path, w);
                if (w) makeWide(path, thumb); else makeSquare(path, thumb);
                if (self) QMetaObject::invokeMethod(self.data(), [self, row, thumb] { if (self) self->onThumbReady(row, thumb); }, Qt::QueuedConnection);
            });
        }
        return fallbackIcon;
    }
    return {};
}
QVariant WallpaperModel::data(const QModelIndex &index, int role) const { return baseData(index, role); }

void WallpaperModel::onThumbReady(int row, const QString &thumbPath) {
    // після зміни теки старі фонові завдання ще завершуються — не чіпляємо чужу мініатюру
    if (row >= items.size() || QFileInfo(thumbPath).fileName() != thumb_name(items[row], wide())) return;
    if (QFileInfo::exists(thumbPath)) {
        thumbnails[row] = QIcon(thumbPath);
        QModelIndex idx = index(row, 0);
        emit dataChanged(idx, idx, {Qt::DecorationRole});
    }
}

void WallpaperModel::updateItems(const QStringList &n) {
    beginResetModel();
    items = n; thumbnails.clear(); loading.clear();
    endResetModel();
}

PhotoModel::PhotoModel(QObject *parent) : WallpaperModel({}, parent) {
    folderIcon = QIcon::fromTheme("folder");
    if (folderIcon.isNull()) {   // тема іконок без «folder» — малюємо свою (гліф теки у стилі macOS)
        QPixmap pm(128, 88); pm.fill(Qt::transparent);
        QPainter p(&pm); p.setRenderHint(QPainter::Antialiasing);
        QFont f(ICON_FONT); f.setPixelSize(84); p.setFont(f); p.setPen(QColor("#5ac8fa"));
        p.drawText(QRectF(0, 0, 128, 88), Qt::AlignCenter, GL(U"\U000F024B"));
        p.end();
        folderIcon = QIcon(pm);
    }
}
QVariant PhotoModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid()) return {};
    QString path = items[index.row()];
    bool isDir = QFileInfo(path).isDir();
    if (role == Qt::DisplayRole) return isDir ? QVariant(QFileInfo(path).fileName()) : QVariant();
    if (role == Qt::ToolTipRole) return QFileInfo(path).fileName();
    if (role == Qt::DecorationRole && isDir) return folderIcon;
    return baseData(index, role);
}

QVariant WallGridModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || role == Qt::DisplayRole) return {};
    if (role == Qt::ToolTipRole) {
        QString n = QFileInfo(items[index.row()]).fileName();
        int dot = n.lastIndexOf('.');
        return dot > 0 ? n.left(dot) : n;
    }
    if (role == Qt::UserRole) return items[index.row()];
    if (role == Qt::DecorationRole && !thumbnails.contains(index.row())) { baseData(index, role); return {}; }   // запускає фонову генерацію
    return baseData(index, role);
}

// ---------------- делегат ----------------
WallpaperDelegate::WallpaperDelegate(std::function<QString()> cur, QObject *parent) : QStyledItemDelegate(parent), current_(std::move(cur)) {
    badgeFont_ = QFont(ICON_FONT); badgeFont_.setPixelSize(13);
}

void WallpaperDelegate::paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const {
    p->save();
    p->setRenderHint(QPainter::Antialiasing); p->setRenderHint(QPainter::SmoothPixmapTransform);
    QString pathStr = index.data(Qt::UserRole).toString();
    QRectF r = QRectF(option.rect).adjusted(7, 7, -7, -7);
    bool hover = option.state & QStyle::State_MouseOver;
    bool current = !pathStr.isEmpty() && pathStr == current_();
    QPainterPath clip; clip.addRoundedRect(r, 12, 12);
    QIcon icon = qvariant_cast<QIcon>(index.data(Qt::DecorationRole));
    if (!icon.isNull()) {
        QPixmap pm = icon.pixmap(QSize(WIDE_W, WIDE_H));
        p->setClipPath(clip);
        QRectF src(pm.rect());
        double ar = r.width() / r.height(), sr = src.width() / qMax(1.0, src.height());   // cover: обрізаємо під пропорції картки
        if (sr > ar) { double w = src.height() * ar; src = QRectF(src.x() + (src.width() - w) / 2, src.y(), w, src.height()); }
        else { double h = src.width() / ar; src = QRectF(src.x(), src.y() + (src.height() - h) / 2, src.width(), h); }
        p->drawPixmap(r, pm, src);
        p->setClipping(false);
    } else {
        p->setPen(Qt::NoPen); p->setBrush(T.field); p->drawPath(clip);
    }
    // тонкий внутрішній контур, як у macOS
    p->setBrush(Qt::NoBrush);
    p->setPen(QPen(g_dark ? QColor(255, 255, 255, 34) : QColor(0, 0, 0, 30), 1));
    p->drawRoundedRect(r.adjusted(0.5, 0.5, -0.5, -0.5), 12, 12);
    // значок типу
    QString glyph = isVideoExt(pathStr) ? GL(U"\U000F040A") : (QFileInfo(pathStr).isDir() ? GL(U"\U000F0150") : QString());
    if (!glyph.isEmpty()) {
        QRectF b(r.left() + 7, r.top() + 7, 24, 20);
        p->setPen(Qt::NoPen); p->setBrush(QColor(0, 0, 0, 120)); p->drawRoundedRect(b, 10, 10);
        p->setFont(badgeFont_); p->setPen(QColor(255, 255, 255, 235));
        p->drawText(b, Qt::AlignCenter, glyph);
    }
    if (current) {
        p->setPen(QPen(QColor(ACCENT), 3)); p->setBrush(Qt::NoBrush);
        p->drawRoundedRect(r.adjusted(-3.5, -3.5, 3.5, 3.5), 15, 15);
        QRectF c(r.right() - 27, r.bottom() - 27, 20, 20);
        p->setPen(QPen(Qt::white, 1.5)); p->setBrush(QColor(ACCENT)); p->drawEllipse(c);
        p->setFont(badgeFont_); p->setPen(Qt::white);
        p->drawText(c, Qt::AlignCenter, GL(U"\U000F012C"));
    } else if (hover) {
        p->setPen(QPen(T.text2, 2)); p->setBrush(Qt::NoBrush);
        p->drawRoundedRect(r.adjusted(-3, -3, 3, 3), 15, 15);
    }
    p->restore();
}
