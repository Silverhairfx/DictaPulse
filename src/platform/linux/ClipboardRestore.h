// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Tymour Kadry / ETK Technologies <https://etk-tech.com>
#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

namespace dictapulse {

/// What to put back on the clipboard after a paste. wl-copy can offer one MIME
/// type per selection, so the richest single type is kept: an image first, then
/// plain text, then whatever came first. An empty clipboard is restored as empty.
struct ClipboardSnapshot {
    bool taken = false;       // snapshot succeeded (false: do not touch the clipboard afterwards)
    bool wasEmpty = false;
    QString type;
    QByteArray data;
};

/// Pure: pick the one type worth restoring from `wl-paste --list-types` output.
QString chooseRestoreType(const QStringList& types);

/// Snapshot the current clipboard through wl-paste (data-control, works without
/// keyboard focus). Content over 16 MiB is not snapshotted (taken stays false).
ClipboardSnapshot takeClipboardSnapshot();

/// Put the snapshot back, but only if the clipboard still holds exactly
/// `transcript`, so something the user copied in the meantime is never replaced.
/// Returns true if the clipboard was restored.
bool restoreClipboardIfUnchanged(const ClipboardSnapshot& snap, const QString& transcript);

} // namespace dictapulse
