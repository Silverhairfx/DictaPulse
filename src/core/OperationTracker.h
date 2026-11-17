// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Tymour Kadry / ETK Technologies <https://etk-tech.com>
#pragma once

#include <QtGlobal>

namespace dictapulse {

/// Identity of one dictation from the moment it starts until its text has been
/// inserted (or it failed or was cancelled). Asynchronous steps (transcription,
/// cleanup) carry the id they started with and only act if it is still current,
/// so a cancelled or superseded dictation can never insert text. A new dictation
/// cannot begin while one is still busy.
class OperationTracker {
public:
    using Id = quint64;
    static constexpr Id kNone = 0;

    /// Starts an operation. Returns kNone if one is already busy.
    Id begin()
    {
        if (m_current != kNone) return kNone;
        m_current = ++m_counter;
        return m_current;
    }
    bool busy() const { return m_current != kNone; }
    Id current() const { return m_current; }
    bool isCurrent(Id id) const { return id != kNone && id == m_current; }

    /// Ends the operation if `id` is still the current one. Returns whether it was.
    bool finish(Id id)
    {
        if (!isCurrent(id)) return false;
        m_current = kNone;
        return true;
    }
    /// Cancels whatever is current; anything still in flight becomes stale.
    void cancel() { m_current = kNone; }

private:
    Id m_counter = 0;
    Id m_current = kNone;
};

} // namespace dictapulse
