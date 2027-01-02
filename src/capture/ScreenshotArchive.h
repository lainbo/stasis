#pragma once

#include <QImage>
#include <QList>
#include <QObject>
#include <QSize>
#include <QTimer>

namespace stasis {

// 历史截图：复制、保存或固定过的成品图，标注和马赛克都已经画在上面。存在磁盘上，重启以后还在，过期或者太多时自动删除。
// 接着改截过的图用的是 CaptureHistory，那里存的是打码之前的整块屏幕，退出就删除。
class ScreenshotArchive : public QObject {
    Q_OBJECT

public:
    static constexpr int kMaxDays = 365;
    static constexpr int kMaxLimit = 500;

    struct Entry {
        // 截下它的时间，从 1970 年算起的毫秒数，也是文件名。
        qint64 time;
        // 单位是像素。
        QSize size;
    };

    // 图片存在 directory 里，缩略图在它里面的 thumbnails 里。
    explicit ScreenshotArchive(const QString &directory);

    // 从新到旧。用户自己删掉了文件的不在里面。
    QList<Entry> entries() const;
    // 读不出来时为空。
    QImage image(qint64 time) const;
    QImage thumbnail(qint64 time) const;
    // 在后台存下 image，存好后出现在 entries() 里。关闭了历史截图时什么也不做。
    void add(const QImage &image);
    void remove(qint64 time);
    void clear();
    // 删除过期的和超出张数的。
    void prune();

    bool isEnabled() const;
    void setEnabled(bool enabled);
    // 最多保留几天、几张，超出的马上删除。
    int days() const;
    void setDays(int days);
    int limit() const;
    void setLimit(int limit);

signals:
    // entries() 或 isEnabled() 可能变了。
    void changed();

private:
    QString imagePath(qint64 time) const;
    QString thumbnailPath(qint64 time) const;
    void removeFiles(qint64 time) const;

    const QString m_directory;
    const QString m_thumbnails;
    QTimer m_pruneTimer;
};

} // namespace stasis
