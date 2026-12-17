// Reads the few EXIF fields the library needs and writes copies of photos
// with every metadata block removed. Written here rather than linking
// libexif because both jobs only need the container formats (JPEG segments,
// PNG chunks) and the TIFF directory layout, and stripping must never
// depend on a library understanding every tag.
#pragma once

#include <QDateTime>
#include <QString>

namespace Exif {

struct Info {
    QDateTime taken;      // DateTimeOriginal, else DateTime; invalid if absent
    int orientation = 1;  // EXIF orientation, 1 to 8
    bool hasLocation = false;
    QString camera;       // Make and Model, if present
};

Info read(const QString &path);

// Writes a copy of src to dst without location, camera or any other
// metadata. Photos whose orientation lives only in EXIF are rotated into
// the pixels first, so they still show the right way up.
// Returns false and fills error when the copy could not be made clean.
bool writeClean(const QString &src, const QString &dst, QString *error);

// True if the file still carries EXIF, XMP, IPTC, text chunks or comments.
bool hasMetadata(const QString &path);

// The file name a clean copy should use (the format can change from WebP or
// GIF to PNG, because only JPEG and PNG are rewritten block by block).
QString cleanFileName(const QString &src);

}
