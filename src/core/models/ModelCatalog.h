// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Tymour Kadry / ETK Technologies <https://etk-tech.com>
#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

namespace dictapulse {

struct ModelInfo {
    QString id;
    QString name;
    QString filename;
    QString url;
    qint64 sizeBytes = 0;
    bool multilingual = false;
    QString family;        // tiny/base/small/medium/large
    QString speed;         // very fast/fast/medium/slow/very slow
    QString accuracy;      // basic/good/very good/excellent
    QString minRam;        // recommended free RAM
    QStringList languages; // empty = all whisper-supported
};

class ModelCatalog {
public:
    static const QVector<ModelInfo>& all();
    static const ModelInfo* find(const QString& id);
    static QString downloadDir();
    /// Additional read-only directories searched for model files before the
    /// download directory: env DICTAPULSE_MODEL_DIRS (colon separated) and the
    /// `models/extraDirs` setting. Lets a model that already lives on disk be
    /// used in place instead of being downloaded again.
    static QStringList extraDirs();
    static QString localPath(const ModelInfo& info);
    /// True if the model file lives in DictaPulse's own download directory, i.e. a
    /// file DictaPulse downloaded and may delete. Models found through extraDirs
    /// are only referenced and are never deleted.
    static bool isManaged(const ModelInfo& info);
};

} // namespace dictapulse
