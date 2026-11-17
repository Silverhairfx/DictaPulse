// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Tymour Kadry / ETK Technologies <https://etk-tech.com>
#include "PathPolicy.h"

#include <QDir>
#include <QFileInfo>

namespace dictapulse {

bool isInsideDirectory(const QString& file, const QString& dir)
{
    const QFileInfo fi(file);
    const QString canonFile = fi.canonicalFilePath();   // empty if it does not exist
    const QString canonDir = QDir(dir).canonicalPath();
    if (canonFile.isEmpty() || canonDir.isEmpty()) return false;
    const QString prefix = canonDir.endsWith(QLatin1Char('/')) ? canonDir : canonDir + QLatin1Char('/');
    return canonFile.startsWith(prefix);
}

} // namespace dictapulse
