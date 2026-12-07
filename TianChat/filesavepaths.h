#pragma once

#include <QDir>
#include <QFileInfo>
#include <QString>

namespace FileSavePaths {
// Keep the empty-directory decision separate from QDir: QDir("") means cwd.
inline QString suggestedPath(const QString &downloads, const QString &home,
                             const QString &originalName, const QString &uniqueName)
{
    const QString directory = downloads.isEmpty() ? home : downloads;
    const QString fileName = QFileInfo(originalName.isEmpty()
        ? uniqueName : originalName).fileName();
    if (directory.isEmpty() || fileName.isEmpty()) {
        return {};
    }
    return QDir(directory).filePath(fileName);
}
}
