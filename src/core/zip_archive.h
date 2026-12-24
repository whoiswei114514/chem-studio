#pragma once
#include <QByteArray>
#include <QMap>
#include <QString>

namespace chem {

// Validates a relative archive entry path against directory traversal and unsafe characters.
bool isSafeZipEntryPath(const QString& entryPath);

// Reads all regular file entries from a ZIP archive (Store method 0 or Deflate method 8).
// Rejects path traversal, invalid CRC32 checksums, and decompression bombs.
bool readZipArchive(const QString& path, QMap<QString, QByteArray>* entries, QString* error = nullptr,
                    qint64 maxTotalUncompressed = 128 * 1024 * 1024);

// Writes a standard ZIP archive using zlib Deflate (method 8) or Store (method 0) for tiny entries.
bool writeZipArchive(const QString& path, const QMap<QString, QByteArray>& entries, QString* error = nullptr);

} // namespace chem
