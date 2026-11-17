// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Tymour Kadry / ETK Technologies <https://etk-tech.com>
#include "PathPolicy.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

using namespace dictapulse;

class TstPathPolicy : public QObject {
    Q_OBJECT
    static void touch(const QString& p) { QFile f(p); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); }
private slots:
    void managedFileIsInside()
    {
        QTemporaryDir d; QVERIFY(d.isValid());
        QVERIFY(QDir().mkpath(d.path() + "/managed"));
        touch(d.path() + "/managed/ggml-base.bin");
        QVERIFY(isInsideDirectory(d.path() + "/managed/ggml-base.bin", d.path() + "/managed"));
    }
    void referencedFileElsewhereIsNotInside()
    {
        QTemporaryDir d; QVERIFY(d.isValid());
        QVERIFY(QDir().mkpath(d.path() + "/managed"));
        QVERIFY(QDir().mkpath(d.path() + "/shared"));
        touch(d.path() + "/shared/whisper-large-v3-q8_0.gguf");
        QVERIFY(!isInsideDirectory(d.path() + "/shared/whisper-large-v3-q8_0.gguf", d.path() + "/managed"));
    }
    void siblingWithSamePrefixIsNotInside()
    {
        QTemporaryDir d; QVERIFY(d.isValid());
        QVERIFY(QDir().mkpath(d.path() + "/models"));
        QVERIFY(QDir().mkpath(d.path() + "/models-extra"));
        touch(d.path() + "/models-extra/a.bin");
        QVERIFY(!isInsideDirectory(d.path() + "/models-extra/a.bin", d.path() + "/models"));
    }
    void dotDotTraversalIsResolved()
    {
        QTemporaryDir d; QVERIFY(d.isValid());
        QVERIFY(QDir().mkpath(d.path() + "/managed"));
        QVERIFY(QDir().mkpath(d.path() + "/shared"));
        touch(d.path() + "/shared/a.bin");
        QVERIFY(!isInsideDirectory(d.path() + "/managed/../shared/a.bin", d.path() + "/managed"));
    }
    void symlinkOutOfTheManagedDirectoryIsNotInside()
    {
        QTemporaryDir d; QVERIFY(d.isValid());
        QVERIFY(QDir().mkpath(d.path() + "/managed"));
        QVERIFY(QDir().mkpath(d.path() + "/shared"));
        touch(d.path() + "/shared/a.bin");
        QVERIFY(QFile::link(d.path() + "/shared/a.bin", d.path() + "/managed/a.bin"));
        QVERIFY(!isInsideDirectory(d.path() + "/managed/a.bin", d.path() + "/managed"));
    }
    void missingFileIsNotInside()
    {
        QTemporaryDir d; QVERIFY(d.isValid());
        QVERIFY(!isInsideDirectory(d.path() + "/managed/none.bin", d.path()));
    }
};

QTEST_GUILESS_MAIN(TstPathPolicy)
#include "tst_path_policy.moc"
