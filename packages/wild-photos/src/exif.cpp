#include "exif.h"

#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QImageWriter>
#include <QSaveFile>
#include <QTemporaryFile>

#include <functional>

namespace {

const QByteArray kPngSignature("\x89PNG\r\n\x1a\n", 8);

bool isJpeg(const QByteArray &d)
{
    return d.size() >= 3 && uchar(d[0]) == 0xFF && uchar(d[1]) == 0xD8 && uchar(d[2]) == 0xFF;
}

bool isPng(const QByteArray &d)
{
    return d.startsWith(kPngSignature);
}

quint32 be16(const QByteArray &d, qsizetype at)
{
    return (quint32(uchar(d[at])) << 8) | uchar(d[at + 1]);
}

quint32 be32(const QByteArray &d, qsizetype at)
{
    return (be16(d, at) << 16) | be16(d, at + 2);
}

// The TIFF structure inside an EXIF block.
class Tiff
{
public:
    explicit Tiff(const QByteArray &data) : m_d(data)
    {
        if (m_d.size() < 8) {
            return;
        }
        if (m_d.startsWith("II")) {
            m_le = true;
        } else if (!m_d.startsWith("MM")) {
            return;
        }
        m_ok = u16(2) == 42;
    }

    bool ok() const { return m_ok; }
    quint32 firstIfd() const { return u32(4); }

    using Visit = std::function<void(quint16 tag, quint16 type, quint32 count, quint32 entry)>;
    // Calls visit for each entry of the directory at offset.
    void walk(quint32 offset, const Visit &visit) const
    {
        if (!m_ok || offset + 2 > quint32(m_d.size())) {
            return;
        }
        const quint32 n = u16(offset);
        for (quint32 i = 0; i < n && i < 512; i++) {
            const quint32 e = offset + 2 + i * 12;
            if (e + 12 > quint32(m_d.size())) {
                return;
            }
            visit(u16(e), u16(e + 2), u32(e + 4), e);
        }
    }

    quint32 u16(quint32 at) const
    {
        if (at + 2 > quint32(m_d.size())) return 0;
        const uchar a = m_d[at], b = m_d[at + 1];
        return m_le ? (b << 8 | a) : (a << 8 | b);
    }
    quint32 u32(quint32 at) const
    {
        if (at + 4 > quint32(m_d.size())) return 0;
        return m_le ? (u16(at + 2) << 16 | u16(at)) : (u16(at) << 16 | u16(at + 2));
    }
    QString ascii(quint32 count, quint32 entry) const
    {
        const quint32 at = count <= 4 ? entry + 8 : u32(entry + 8);
        if (count == 0 || at + count > quint32(m_d.size())) {
            return {};
        }
        return QString::fromLatin1(m_d.constData() + at, int(count)).section(QChar(0), 0, 0).trimmed();
    }

private:
    const QByteArray &m_d;
    bool m_le = false;
    bool m_ok = false;
};

enum : quint16 {
    TagMake = 0x010F,
    TagModel = 0x0110,
    TagOrientation = 0x0112,
    TagDateTime = 0x0132,
    TagExifIfd = 0x8769,
    TagGpsIfd = 0x8825,
    TagDateTimeOriginal = 0x9003,
};

QDateTime parseDate(const QString &s)
{
    // "YYYY:MM:DD HH:MM:SS", local time of the camera.
    QDateTime dt = QDateTime::fromString(s.left(19), "yyyy:MM:dd HH:mm:ss");
    return dt.isValid() && dt.date().year() > 1970 ? dt : QDateTime();
}

void parseTiff(const QByteArray &data, Exif::Info &info)
{
    Tiff t(data);
    if (!t.ok()) {
        return;
    }
    quint32 exifIfd = 0, gpsIfd = 0;
    QString make, model, dateTime;
    t.walk(t.firstIfd(), [&](quint16 tag, quint16, quint32 count, quint32 e) {
        switch (tag) {
        case TagOrientation: info.orientation = int(t.u16(e + 8)); break;
        case TagMake: make = t.ascii(count, e); break;
        case TagModel: model = t.ascii(count, e); break;
        case TagDateTime: dateTime = t.ascii(count, e); break;
        case TagExifIfd: exifIfd = t.u32(e + 8); break;
        case TagGpsIfd: gpsIfd = t.u32(e + 8); break;
        }
    });
    if (exifIfd) {
        t.walk(exifIfd, [&](quint16 tag, quint16, quint32 count, quint32 e) {
            if (tag == TagDateTimeOriginal) {
                info.taken = parseDate(t.ascii(count, e));
            }
        });
    }
    if (!info.taken.isValid()) {
        info.taken = parseDate(dateTime);
    }
    if (gpsIfd) {
        // Latitude (2) or longitude (4) present means a position was saved.
        t.walk(gpsIfd, [&](quint16 tag, quint16, quint32, quint32) {
            if (tag == 2 || tag == 4) {
                info.hasLocation = true;
            }
        });
    }
    if (info.orientation < 1 || info.orientation > 8) {
        info.orientation = 1;
    }
    info.camera = model.startsWith(make) ? model : QStringList({make, model}).join(' ').trimmed();
}

// JPEG segments: calls segment(marker, start, length) for each marker
// segment (length includes the two marker bytes) and entropy(start, length)
// for the coded data between them. Stops at EOI. Returns false if the file
// is not a well-formed JPEG.
bool walkJpeg(const QByteArray &d,
              const std::function<void(uchar marker, qsizetype at, qsizetype len)> &segment,
              const std::function<void(qsizetype at, qsizetype len)> &entropy)
{
    if (!isJpeg(d)) {
        return false;
    }
    segment(0xD8, 0, 2);
    qsizetype pos = 2;
    const qsizetype n = d.size();
    while (pos + 1 < n) {
        if (uchar(d[pos]) != 0xFF) {
            return false;
        }
        while (pos + 1 < n && uchar(d[pos + 1]) == 0xFF) {
            pos++; // fill bytes
        }
        if (pos + 1 >= n) {
            return false;
        }
        const uchar marker = d[pos + 1];
        if (marker == 0xD9) {
            segment(marker, pos, 2);
            return true;
        }
        if ((marker >= 0xD0 && marker <= 0xD7) || marker == 0x01) {
            segment(marker, pos, 2);
            pos += 2;
            continue;
        }
        if (pos + 4 > n) {
            return false;
        }
        const qsizetype len = 2 + be16(d, pos + 2);
        if (len < 4 || pos + len > n) {
            return false;
        }
        segment(marker, pos, len);
        pos += len;
        if (marker == 0xDA) {
            // Coded data runs to the next marker that is not a stuffed zero
            // or a restart marker.
            qsizetype i = pos;
            while (i + 1 < n) {
                if (uchar(d[i]) == 0xFF) {
                    const uchar next = d[i + 1];
                    if (next != 0x00 && !(next >= 0xD0 && next <= 0xD7) && next != 0xFF) {
                        break;
                    }
                }
                i++;
            }
            if (i + 1 >= n) {
                return false;
            }
            entropy(pos, i - pos);
            pos = i;
        }
    }
    return false;
}

// Segments that may stay: the JFIF header, the colour profile and Adobe's
// colour transform flag. Everything else in APP0 to APP15 and every comment
// can carry location, camera, owner or editing details.
bool keepJpegSegment(const QByteArray &d, uchar marker, qsizetype at, qsizetype len)
{
    const QByteArray body = d.mid(at + 4, qMin<qsizetype>(len - 4, 12));
    if (marker == 0xE0) return body.startsWith(QByteArray("JFIF\0", 5));
    if (marker == 0xE2) return body.startsWith(QByteArray("ICC_PROFILE\0", 12));
    if (marker == 0xEE) return body.startsWith("Adobe");
    if (marker >= 0xE1 && marker <= 0xEF) return false;
    if (marker == 0xFE) return false;
    return true;
}

const QList<QByteArray> kPngMetadataChunks = {"eXIf", "tEXt", "zTXt", "iTXt", "tIME"};

bool walkPng(const QByteArray &d, const std::function<void(const QByteArray &type, qsizetype at, qsizetype len)> &chunk)
{
    if (!isPng(d)) {
        return false;
    }
    qsizetype pos = 8;
    while (pos + 12 <= d.size()) {
        const qsizetype len = 12 + qsizetype(be32(d, pos));
        if (len < 12 || pos + len > d.size()) {
            return false;
        }
        const QByteArray type = d.mid(pos + 4, 4);
        chunk(type, pos, len);
        if (type == "IEND") {
            return true;
        }
        pos += len;
    }
    return false;
}

bool stripJpeg(const QByteArray &in, QByteArray &out)
{
    out.clear();
    out.reserve(in.size());
    return walkJpeg(in,
        [&](uchar marker, qsizetype at, qsizetype len) {
            if (keepJpegSegment(in, marker, at, len)) {
                out.append(in.constData() + at, len);
            }
        },
        [&](qsizetype at, qsizetype len) { out.append(in.constData() + at, len); });
}

bool stripPng(const QByteArray &in, QByteArray &out)
{
    out = kPngSignature;
    out.reserve(in.size());
    return walkPng(in, [&](const QByteArray &type, qsizetype at, qsizetype len) {
        if (!kPngMetadataChunks.contains(type)) {
            out.append(in.constData() + at, len);
        }
    });
}

QByteArray readAll(const QString &path, qint64 limit = -1)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        return {};
    }
    return limit > 0 ? f.read(limit) : f.readAll();
}

bool writeAll(const QString &path, const QByteArray &data)
{
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        return false;
    }
    f.write(data);
    return f.commit();
}

// Decodes with the orientation applied and encodes again. Used when the
// orientation lives only in EXIF, and for formats we do not edit in place.
bool reencode(const QString &src, const QByteArray &format, QByteArray &out)
{
    QImageReader reader(src);
    reader.setAutoTransform(true);
    const QImage image = reader.read();
    if (image.isNull()) {
        return false;
    }
    QTemporaryFile tmp;
    if (!tmp.open()) {
        return false;
    }
    QImageWriter writer(&tmp, format);
    if (format == "jpeg") {
        writer.setQuality(95);
    }
    if (!writer.write(image)) {
        return false;
    }
    tmp.flush();
    tmp.seek(0);
    out = tmp.readAll();
    return true;
}

}

namespace Exif {

Info read(const QString &path)
{
    Info info;
    // Metadata sits at the start of the file; 256 KB covers every camera
    // we have seen, including ones that embed a large preview.
    const QByteArray d = readAll(path, 256 * 1024);
    if (isJpeg(d)) {
        bool done = false;
        walkJpeg(d,
            [&](uchar marker, qsizetype at, qsizetype len) {
                if (!done && marker == 0xE1 && d.mid(at + 4, 6) == QByteArray("Exif\0\0", 6)) {
                    parseTiff(d.mid(at + 10, len - 10), info);
                    done = true;
                }
            },
            [](qsizetype, qsizetype) {});
    } else if (isPng(d)) {
        walkPng(d, [&](const QByteArray &type, qsizetype at, qsizetype len) {
            if (type == "eXIf") {
                parseTiff(d.mid(at + 8, len - 12), info);
            }
        });
    }
    return info;
}

bool hasMetadata(const QString &path)
{
    const QByteArray d = readAll(path);
    bool found = false;
    if (isJpeg(d)) {
        walkJpeg(d,
            [&](uchar marker, qsizetype at, qsizetype len) {
                if (!keepJpegSegment(d, marker, at, len)) found = true;
            },
            [](qsizetype, qsizetype) {});
    } else if (isPng(d)) {
        walkPng(d, [&](const QByteArray &type, qsizetype, qsizetype) {
            if (kPngMetadataChunks.contains(type)) found = true;
        });
    } else {
        return true; // not a format we can vouch for
    }
    return found;
}

QString cleanFileName(const QString &src)
{
    const QFileInfo fi(src);
    const QString ext = fi.suffix().toLower();
    if (ext == "jpg" || ext == "jpeg" || ext == "png") {
        return fi.fileName();
    }
    return fi.completeBaseName() + ".png";
}

bool writeClean(const QString &src, const QString &dst, QString *error)
{
    auto fail = [&](const QString &why) {
        if (error) *error = why;
        QFile::remove(dst);
        return false;
    };
    const QByteArray in = readAll(src);
    if (in.isEmpty()) {
        return fail(QStringLiteral("Could not read the photo"));
    }
    const Info info = read(src);
    QByteArray body, out;
    bool ok = false;
    if (isJpeg(in)) {
        if (info.orientation != 1) {
            ok = reencode(src, "jpeg", body) && stripJpeg(body, out);
        } else {
            ok = stripJpeg(in, out);
        }
    } else if (isPng(in)) {
        if (info.orientation != 1) {
            ok = reencode(src, "png", body) && stripPng(body, out);
        } else {
            ok = stripPng(in, out);
        }
    } else {
        ok = reencode(src, "png", body) && stripPng(body, out);
    }
    if (!ok) {
        return fail(QStringLiteral("This photo could not be cleaned"));
    }
    if (!writeAll(dst, out)) {
        return fail(QStringLiteral("Could not write the copy"));
    }
    if (hasMetadata(dst)) {
        return fail(QStringLiteral("Details could not be removed from this photo"));
    }
    return true;
}

}
