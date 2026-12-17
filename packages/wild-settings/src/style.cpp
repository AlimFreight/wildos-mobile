#include "style.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>

#include <algorithm>
#include <numeric>
#include <QFile>
#include <QImage>
#include <QImageReader>
#include <QStandardPaths>
#include <QUrl>

StyleConfig::StyleConfig(QObject *parent)
    : QObject(parent)
    , m_style(configDir() + "/style.conf", QSettings::IniFormat)
    , m_shell(configDir() + "/shell.conf", QSettings::IniFormat)
{
    QDir().mkpath(configDir());
    // Editors and QSettings replace the file rather than write in place, so
    // watch the directory and re-add the files after each change.
    m_reread.setSingleShot(true);
    m_reread.setInterval(150);
    connect(&m_reread, &QTimer::timeout, this, [this] {
        m_style.sync();
        m_shell.sync();
        watch();
        emit changed();
        emit privacyChanged();
    });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, &m_reread, qOverload<>(&QTimer::start));
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_reread, qOverload<>(&QTimer::start));
    watch();
}

QString StyleConfig::configDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/wildos";
}

void StyleConfig::watch()
{
    const QStringList paths = {configDir(), m_style.fileName(), m_shell.fileName()};
    for (const QString &p : paths) {
        if (QFile::exists(p) && !m_watcher.files().contains(p) && !m_watcher.directories().contains(p)) {
            m_watcher.addPath(p);
        }
    }
}

void StyleConfig::put(const QString &key, const QVariant &value)
{
    if (m_style.value(key) == value) {
        return;
    }
    m_style.setValue(key, value);
    m_style.sync();
    emit changed();
}

void StyleConfig::putShell(const QString &key, const QVariant &value)
{
    if (m_shell.contains(key) && m_shell.value(key) == value) {
        return;
    }
    m_shell.setValue(key, value);
    m_shell.sync();
    emit privacyChanged();
}

void StyleConfig::apply(const QVariantMap &values)
{
    for (auto it = values.cbegin(); it != values.cend(); ++it) {
        m_style.setValue(it.key(), it.value());
    }
    m_style.sync();
    emit changed();
}

bool StyleConfig::welcomeDone() const
{
    return QFile::exists(configDir() + "/welcome-done");
}

void StyleConfig::setWelcomeDone()
{
    QFile f(configDir() + "/welcome-done");
    if (f.open(QIODevice::WriteOnly)) {
        f.write("1\n");
    }
}

QStringList StyleConfig::pictures() const
{
    QList<QFileInfo> found;
    const QString root = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    QDirIterator it(root, {"*.jpg", "*.jpeg", "*.png", "*.webp", "*.JPG", "*.JPEG", "*.PNG"}, QDir::Files,
                    QDirIterator::Subdirectories);
    while (it.hasNext() && found.size() < 500) {
        found << QFileInfo(it.next());
    }
    std::sort(found.begin(), found.end(), [](const QFileInfo &a, const QFileInfo &b) {
        return a.lastModified() > b.lastModified();
    });
    QStringList out;
    for (const QFileInfo &f : found) {
        out << f.absoluteFilePath();
    }
    return out;
}

QStringList StyleConfig::paletteFor(const QString &path) const
{
    const QString file = path.startsWith("file://") ? QUrl(path).toLocalFile() : path;
    if (const auto it = m_palettes.constFind(file); it != m_palettes.constEnd()) {
        return *it;
    }
    QImageReader reader(file);
    reader.setAutoTransform(true);
    // A thumbnail is plenty for the main colours and keeps this instant.
    const QSize full = reader.size();
    if (full.isValid()) {
        reader.setScaledSize(full.scaled(64, 64, Qt::KeepAspectRatio));
    }
    const QImage img = reader.read().convertToFormat(QImage::Format_RGB32);
    QStringList out;
    if (img.isNull()) {
        return out;
    }

    struct P { double r, g, b; };
    QList<P> px;
    px.reserve(img.width() * img.height());
    for (int y = 0; y < img.height(); ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            px.append({double(qRed(line[x])), double(qGreen(line[x])), double(qBlue(line[x]))});
        }
    }

    // k-means with k = 5, seeded evenly through the pixels so the result is
    // the same every time for the same picture.
    const int k = 5;
    QList<P> c(k);
    for (int i = 0; i < k; ++i) {
        c[i] = px[(px.size() - 1) * i / (k - 1)];
    }
    QList<int> owner(px.size(), 0);
    QList<int> count(k, 0);
    for (int round = 0; round < 12; ++round) {
        QList<P> sum(k, P{0, 0, 0});
        count.fill(0);
        for (int i = 0; i < px.size(); ++i) {
            int best = 0;
            double bestD = 1e18;
            for (int j = 0; j < k; ++j) {
                const double dr = px[i].r - c[j].r, dg = px[i].g - c[j].g, db = px[i].b - c[j].b;
                const double d = dr * dr + dg * dg + db * db;
                if (d < bestD) {
                    bestD = d;
                    best = j;
                }
            }
            owner[i] = best;
            sum[best].r += px[i].r;
            sum[best].g += px[i].g;
            sum[best].b += px[i].b;
            ++count[best];
        }
        for (int j = 0; j < k; ++j) {
            if (count[j] > 0) {
                c[j] = {sum[j].r / count[j], sum[j].g / count[j], sum[j].b / count[j]};
            }
        }
    }

    QList<int> order(k);
    std::iota(order.begin(), order.end(), 0);
    std::sort(order.begin(), order.end(), [&](int a, int b) { return count[a] > count[b]; });
    for (int j : order) {
        QColor col = QColor::fromRgbF(c[j].r / 255, c[j].g / 255, c[j].b / 255).toHsl();
        // As the design's swatches: light and moderately saturated, so they
        // work as fills under dark ink and as text on dark surfaces.
        const float s = qBound(0.35f, col.hslSaturationF() * 1.2f, 0.85f);
        const float l = qBound(0.70f, col.lightnessF(), 0.86f);
        col.setHslF(col.hslHueF() < 0 ? 0 : col.hslHueF(), col.hslHueF() < 0 ? 0.0f : s, l);
        out.append(col.name());
    }
    m_palettes.insert(file, out);
    return out;
}
