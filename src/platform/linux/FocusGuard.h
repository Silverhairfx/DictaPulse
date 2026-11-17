// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Tymour Kadry / ETK Technologies <https://etk-tech.com>
#pragma once

#include "HyprlandIpc.h"

#include <QByteArray>
#include <QString>
#include <QStringList>

class QLocalSocket;

namespace dictapulse {

/// Splits text into small pieces on code point boundaries, never inside a
/// surrogate pair or between a base character and its combining marks, and
/// preferring to end a piece after a space. Each piece is typed separately so
/// that focus can be re-checked between pieces.
QStringList chunkForTyping(const QString& text, int maxCodePoints = 6);

/// True when one line from Hyprland's event socket (`.socket2.sock`) means the
/// destination window may no longer be the one that receives keystrokes:
/// another window focused (or none), the target closed or moved, a workspace,
/// special workspace or monitor switch, or a new window opening.
bool eventMovesFocus(const QByteArray& line, const QString& targetAddress);

/// Watches Hyprland's event socket for the duration of one insertion. Events are
/// queued by the compositor and read between pieces. If the connection cannot be
/// made or is lost the watcher reports "moved": the guard fails closed.
class FocusWatcher {
public:
    FocusWatcher();
    ~FocusWatcher();
    bool start();
    /// Reads pending events; true if any of them (or a lost connection) means
    /// focus may have moved away from `targetAddress`.
    bool moved(const QString& targetAddress);

private:
    QLocalSocket* m_sock = nullptr;
    QByteArray m_buf;
    bool m_ok = false;
};

} // namespace dictapulse
