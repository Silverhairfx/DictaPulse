// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Tymour Kadry / ETK Technologies <https://etk-tech.com>
#include "ClipboardRestore.h"

#include <QProcess>
#include <QStandardPaths>

#include <cstdio>

namespace dictapulse {

namespace {
constexpr qint64 kMaxClipboardBytes = 16LL * 1024 * 1024;

bool have(const char* exe) { return !QStandardPaths::findExecutable(QString::fromLatin1(exe)).isEmpty(); }

// Runs a command and returns stdout; ok=false on failure or timeout.
QByteArray run(const QString& exe, const QStringList& args, bool* ok, int timeoutMs = 1500)
{
    QProcess p;
    p.start(exe, args);
    if (!p.waitForStarted(1000) || !p.waitForFinished(timeoutMs)) {
        p.kill();
        if (ok) *ok = false;
        return {};
    }
    if (ok) *ok = p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
    if (!(p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0))
        std::fprintf(stderr, "[DictaPulse] %s exited %d: %s\n", qUtf8Printable(exe), p.exitCode(),
                     p.readAllStandardError().left(120).constData());
    return p.readAllStandardOutput();
}
} // namespace

QString chooseRestoreType(const QStringList& typesIn)
{
    QStringList types;
    for (const QString& t : typesIn)
        if (!t.trimmed().isEmpty()) types << t.trimmed();
    for (const QString& t : types)
        if (t.startsWith(QLatin1String("image/"))) return t;
    for (const QString& t : types)
        if (t == QLatin1String("text/plain;charset=utf-8")) return t;
    for (const QString& t : types)
        if (t == QLatin1String("text/plain")) return t;
    return types.isEmpty() ? QString() : types.first();
}

ClipboardSnapshot takeClipboardSnapshot()
{
    ClipboardSnapshot s;
    if (!have("wl-paste")) return s;
    bool ok = false;
    const QByteArray list = run(QStringLiteral("wl-paste"), { QStringLiteral("--list-types") }, &ok);
    if (!ok) {
        // "Nothing is copied" exits non-zero with no types.
        if (list.trimmed().isEmpty()) {
            s.taken = true;
            s.wasEmpty = true;
        }
        return s;
    }
    const QStringList types = QString::fromUtf8(list).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    const QString type = chooseRestoreType(types);
    if (type.isEmpty()) {
        s.taken = true;
        s.wasEmpty = true;
        return s;
    }
    const QByteArray data = run(QStringLiteral("wl-paste"), { QStringLiteral("--no-newline"), QStringLiteral("--type"), type }, &ok, 3000);
    if (!ok || data.size() > kMaxClipboardBytes) return s;
    s.taken = true;
    s.type = type;
    s.data = data;
    return s;
}

bool restoreClipboardIfUnchanged(const ClipboardSnapshot& snap, const QString& transcript)
{
    if (!snap.taken || !have("wl-copy") || !have("wl-paste")) {
        std::fprintf(stderr, "[DictaPulse] clipboard restore skipped: no snapshot (taken=%d)\n", snap.taken);
        return false;
    }
    bool ok = false;
    const QByteArray now = run(QStringLiteral("wl-paste"), { QStringLiteral("--no-newline") }, &ok);
    if (!ok || QString::fromUtf8(now) != transcript) {
        std::fprintf(stderr, "[DictaPulse] clipboard restore skipped: clipboard changed (ok=%d now=[%s])\n", ok, now.left(40).constData());   // the user copied something else
        return false;
    }
    if (snap.wasEmpty) {
        run(QStringLiteral("wl-copy"), { QStringLiteral("--clear") }, &ok);
        return ok;
    }
    QProcess p;
    p.start(QStringLiteral("wl-copy"), { QStringLiteral("--type"), snap.type });
    if (!p.waitForStarted(1000)) return false;
    p.write(snap.data);
    p.closeWriteChannel();
    p.waitForBytesWritten(2000);                // flush now: this thread runs no event loop
    const bool done = p.waitForFinished(2000);   // wl-copy forks its server and exits
    return done && p.exitCode() == 0;
}

} // namespace dictapulse
