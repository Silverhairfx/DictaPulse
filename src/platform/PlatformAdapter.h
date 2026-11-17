// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Tymour Kadry / ETK Technologies <https://etk-tech.com>
#pragma once

#include <QObject>
#include <QString>
#include <QVariant>

namespace dictapulse {

/// Abstract surface for desktop-environment-specific behavior. The Linux/KDE
/// adapter is the only one wired up today; future Windows/macOS/mobile shells
/// will subclass this so the core engine stays untouched.
class PlatformAdapter : public QObject {
    Q_OBJECT
public:
    enum class InjectResult {
        Inserted,
        ClipboardOnly,
        FocusChanged,  // the target window lost focus; text was only copied
        Failed,
    };

    explicit PlatformAdapter(QObject* parent = nullptr)
        : QObject(parent)
    {
    }

    virtual ~PlatformAdapter() = default;

    virtual bool registerDictationShortcut(const QString& sequence) = 0;
    virtual bool registerCancelShortcut(const QString& sequence) = 0;

    /// Inject text into the focused window/application.
    /// `mode`: "insert", "clipboard", "copy-paste"
    /// `clipboardFallback`: if insert mode fails, also copy to clipboard.
    /// `target` is whatever captureTarget() returned when this dictation started,
    /// so text always goes to the window that was focused then, never to a later
    /// capture.
    virtual InjectResult injectText(const QString& text,
                                    const QString& mode,
                                    bool clipboardFallback,
                                    const QVariant& target)
        = 0;

    virtual void showTrayMessage(const QString& title, const QString& body) = 0;
    virtual void setTrayState(const QString& state, const QString& tooltip) = 0;

    /// The focused window's application id / window class (lowercased), or empty
    /// if it can't be determined. Used by per-app output rules. Default: none.
    virtual QString activeWindowId() const { return {}; }

    /// Remember which window currently has focus. Called when dictation starts so
    /// that insertion can refuse to type into a different window later.
    virtual QVariant captureTarget() { return {}; }

    /// Opt-in: press Enter once after inserting text. Default off.
    virtual void setPressEnterAfterInsert(bool) {}

signals:
    void dictationShortcutPressed();
    /// Hold-to-talk: emitted on key press and key release when the desktop can
    /// report both (control interface bound to press/release keys).
    void pushToTalkPressed();
    void pushToTalkReleased();
    void cancelShortcutPressed();
    void trayToggleRequested();
    void trayQuitRequested();
    void traySettingsRequested();
};

} // namespace dictapulse
