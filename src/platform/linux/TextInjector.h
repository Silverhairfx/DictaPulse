// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Tymour Kadry / ETK Technologies <https://etk-tech.com>
#pragma once

#include "HyprlandIpc.h"

#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>

namespace dictapulse {

/// Where the text is meant to go (Hyprland): the window focused when dictation
/// started, and whether to press Enter once afterwards.
struct InsertTarget {
    HyprWindow window;
    bool pressEnter = false;
};

/// Handles text insertion on Wayland (wtype) and X11 (xdotool fallback), with
/// clipboard-based output as the safe fallback path.
class TextInjector : public QObject {
    Q_OBJECT
public:
    enum class Result {
        Inserted,
        ClipboardOnly,
        FocusChanged,
        Failed,
    };

    explicit TextInjector(QObject* parent = nullptr);

    Result inject(const QString& text, const QString& mode, bool clipboardFallback,
                  const InsertTarget& target = InsertTarget());

    static bool needsPasteRoute(const QString& text);

    bool wtypeAvailable() const { return m_hasWtype; }
    bool xdotoolAvailable() const { return m_hasXdotool; }
    bool ydotoolAvailable() const { return m_hasYdotool; }
    bool isWayland() const { return m_isWayland; }

private:
    Result injectHyprland(const QString& text, const QString& mode, bool clipboardFallback,
                          const InsertTarget& target);
    bool runWtype(const QStringList& args);
    enum class TypeOutcome { Done, Aborted, Failed };
    /// Types the pieces one after another. A wtype process per piece is started
    /// early (it parks on stdin) so that, once `stillTarget()` has approved the
    /// destination, the text reaches the compositor within about a millisecond
    /// instead of after a process start. `stillTarget` runs before every piece;
    /// `focusEventSeen` is polled while a piece is being typed and kills it on a focus event.
    TypeOutcome typeGuarded(const QStringList& pieces, const std::function<bool()>& stillTarget,
                            const std::function<bool()>& focusEventSeen);
    bool typeViaWtype(const QString& text);
    bool typeViaXdotool(const QString& text);
    bool typeViaYdotool(const QString& text);
    void copyToClipboard(const QString& text);
    bool sendPasteShortcut();

    // KDE keyboard-layout switching (DBus) so paste keysyms aren't mangled
    // by a non-Latin active layout.
    static int currentKbLayout();
    static int findLatinLayout();
    static bool setKbLayout(int index);

    bool m_hasWtype = false;
    bool m_hasXdotool = false;
    bool m_hasYdotool = false;
    bool m_isWayland = false;
    bool m_hypr = false;
};

} // namespace dictapulse
