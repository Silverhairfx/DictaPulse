// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Tymour Kadry / ETK Technologies <https://etk-tech.com>
#include "TextInjector.h"

#include "ClipboardRestore.h"
#include "FocusGuard.h"
#include "InsertionPolicy.h"

#include <QClipboard>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDebug>
#include <QGuiApplication>
#include <QMimeData>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QThread>

#include <memory>

#include <cstdio>

namespace dictapulse {

namespace {
// KDE Plasma keyboard-layout DBus endpoint.
constexpr auto kKbdService = "org.kde.keyboard";
constexpr auto kKbdPath = "/Layouts";
constexpr auto kKbdIface = "org.kde.KeyboardLayouts";

// Layout codes that map keycode 47 → keysym "V" (i.e. paste shortcuts work).
// Non-Latin layouts (ar/eg/ru/fa/he…) remap it, breaking Ctrl+Shift+V.
bool isLatinLayout(const QString& code)
{
    static const QStringList latin = {
        "us", "gb", "de", "fr", "es", "it", "pt", "nl", "se", "no", "dk",
        "fi", "pl", "cz", "tr", "ca", "latam", "br", "ch", "be", "ie"
    };
    return latin.contains(code);
}
} // namespace

TextInjector::TextInjector(QObject* parent)
    : QObject(parent)
{
    m_hasWtype = !QStandardPaths::findExecutable("wtype").isEmpty();
    m_hasXdotool = !QStandardPaths::findExecutable("xdotool").isEmpty();
    m_hasYdotool = !QStandardPaths::findExecutable("ydotool").isEmpty();
    m_hypr = HyprlandIpc::available();

    const QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    m_isWayland = env.value("XDG_SESSION_TYPE").compare("wayland", Qt::CaseInsensitive) == 0
        || !env.value("WAYLAND_DISPLAY").isEmpty();
}

void TextInjector::copyToClipboard(const QString& text)
{
    // Set Qt's clipboard for in-app use and X11 fallback.
    // On Hyprland the selection is owned by wl-copy only. If this process owned it
    // too, any wl-paste we run while blocked in injection would wait for us to
    // serve the data and time out.
    if (!m_hypr) {
        QClipboard* cb = QGuiApplication::clipboard();
        auto* mime = new QMimeData;
        mime->setText(text);
        cb->setMimeData(mime, QClipboard::Clipboard);
    }

    // Prefer Klipper's own setter when it's running. Klipper is KDE's clipboard
    // manager and will otherwise *revert* the clipboard to its last history item
    // when an external client (wl-copy / Qt) grabs ownership - which produced
    // stale pastes. Setting through Klipper makes Klipper the authoritative
    // owner, so the content sticks.
    bool klipperOk = false;
    {
        QDBusInterface klipper("org.kde.klipper", "/klipper", "org.kde.klipper.klipper",
                               QDBusConnection::sessionBus());
        if (klipper.isValid()) {
            QDBusReply<void> reply = klipper.call("setClipboardContents", text);
            klipperOk = reply.isValid();
            std::fprintf(stderr, "[DictaPulse] klipper.setClipboardContents ok=%d\n", klipperOk);
            std::fflush(stderr);
        }
    }

    // Fall back to wl-copy only when Klipper isn't available (e.g. Klipper
    // disabled). Its forked helper holds the wl_data_source independently.
    if (!klipperOk && m_isWayland && !QStandardPaths::findExecutable("wl-copy").isEmpty()) {
        QProcess* p = new QProcess;
        p->setProcessChannelMode(QProcess::MergedChannels);
        p->start("wl-copy", { "-n", "--type", "text/plain;charset=utf-8" });
        if (p->waitForStarted(1500)) {
            p->write(text.toUtf8());
            p->closeWriteChannel();
            // This thread runs no event loop while inserting, so push the bytes out
            // now and wait for wl-copy to take the selection (it forks its server
            // and exits). Otherwise the clipboard is only set after we return.
            p->waitForBytesWritten(2000);
            p->waitForFinished(2000);
            p->deleteLater();
            std::fprintf(stderr, "[DictaPulse] wl-copy(clipboard): %lld bytes handed off\n",
                         static_cast<long long>(text.toUtf8().size()));
            std::fflush(stderr);
        } else {
            p->deleteLater();
        }
    }
}

int TextInjector::currentKbLayout()
{
    QDBusInterface kbd(kKbdService, kKbdPath, kKbdIface, QDBusConnection::sessionBus());
    if (!kbd.isValid()) return -1;
    QDBusReply<uint> reply = kbd.call("getLayout");
    return reply.isValid() ? static_cast<int>(reply.value()) : -1;
}

int TextInjector::findLatinLayout()
{
    QDBusInterface kbd(kKbdService, kKbdPath, kKbdIface, QDBusConnection::sessionBus());
    if (!kbd.isValid()) return -1;
    QDBusMessage msg = kbd.call("getLayoutsList");
    if (msg.type() != QDBusMessage::ReplyMessage || msg.arguments().isEmpty()) return -1;
    const QDBusArgument arg = msg.arguments().first().value<QDBusArgument>();
    int idx = 0;
    int found = -1;
    arg.beginArray();
    while (!arg.atEnd()) {
        arg.beginStructure();
        QString code, variant, display;
        arg >> code >> variant >> display;
        arg.endStructure();
        if (found < 0 && isLatinLayout(code)) found = idx;
        ++idx;
    }
    arg.endArray();
    return found;
}

bool TextInjector::setKbLayout(int index)
{
    if (index < 0) return false;
    QDBusInterface kbd(kKbdService, kKbdPath, kKbdIface, QDBusConnection::sessionBus());
    if (!kbd.isValid()) return false;
    QDBusReply<bool> reply = kbd.call("setLayout", static_cast<uint>(index));
    return reply.isValid() && reply.value();
}

bool TextInjector::runWtype(const QStringList& args)
{
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start("wtype", args);
    if (!p.waitForStarted(1500)) {
        std::fprintf(stderr, "[DictaPulse] wtype failed to start\n");
        std::fflush(stderr);
        return false;
    }
    if (!p.waitForFinished(15000)) {
        p.kill();
        std::fprintf(stderr, "[DictaPulse] wtype timed out\n");
        std::fflush(stderr);
        return false;
    }
    const int rc = p.exitCode();
    if (rc != 0) {
        std::fprintf(stderr, "[DictaPulse] wtype exit=%d output='%s'\n", rc, p.readAll().constData());
        std::fflush(stderr);
    }
    return rc == 0;
}

TextInjector::TypeOutcome TextInjector::typeGuarded(const QStringList& pieces,
                                                    const std::function<bool()>& stillTarget,
                                                    const std::function<bool()>& focusEventSeen)
{
    auto startOne = []() {
        auto* p = new QProcess;
        p->setProcessChannelMode(QProcess::MergedChannels);
        p->start(QStringLiteral("wtype"), { QStringLiteral("-") });
        return p;
    };
    QProcess* next = startOne();
    for (qsizetype i = 0; i < pieces.size(); ++i) {
        std::unique_ptr<QProcess> cur(next);
        next = nullptr;
        if (!cur->waitForStarted(1500)) return TypeOutcome::Failed;
        if (i == 0) QThread::msleep(25);   // let the first process reach its stdin read
        if (!stillTarget()) {
            cur->kill();
            cur->waitForFinished(500);
            return TypeOutcome::Aborted;
        }
        cur->write(pieces[i].toUtf8());
        cur->closeWriteChannel();
        cur->waitForBytesWritten(1000);
        if (i + 1 < pieces.size()) next = startOne();   // warms up while this piece is typed
        // While the piece is typed, keep watching the event stream and cut it short
        // the moment focus moves.
        bool finished = false;
        for (int waited = 0; waited < 15000; waited += 2) {
            if (cur->waitForFinished(1)) { finished = true; break; }
            if (focusEventSeen()) {
                cur->kill();
                cur->waitForFinished(500);
                delete next;
                return TypeOutcome::Aborted;
            }
        }
        if (!finished) {
            cur->kill();
            delete next;
            return TypeOutcome::Failed;
        }
        if (cur->exitStatus() != QProcess::NormalExit || cur->exitCode() != 0) {
            std::fprintf(stderr, "[DictaPulse] wtype exit=%d output='%s'\n", cur->exitCode(), cur->readAll().constData());
            std::fflush(stderr);
            delete next;
            return TypeOutcome::Failed;
        }
    }
    return TypeOutcome::Done;
}

TextInjector::Result TextInjector::injectHyprland(const QString& text, const QString& mode,
                                                  bool clipboardFallback, const InsertTarget& target)
{
    using namespace insertion;

    Inputs in;
    in.text = text;
    in.mode = mode;
    in.target = target.window;
    in.current = HyprlandIpc::activeWindow();
    in.pressEnterAfter = target.pressEnter;
    const Decision d = decide(in);

    std::fprintf(stderr,
                 "[DictaPulse] hyprland target=%s class='%s' pid=%lld now=%s class='%s' route=%d focusChanged=%d\n",
                 qUtf8Printable(target.window.address), qUtf8Printable(target.window.cls),
                 static_cast<long long>(target.window.pid),
                 qUtf8Printable(in.current.address), qUtf8Printable(in.current.cls),
                 static_cast<int>(d.route), d.focusChanged);
    std::fflush(stderr);

    if (d.route == Route::Clipboard) {
        copyToClipboard(d.text);
        return d.focusChanged ? Result::FocusChanged : Result::ClipboardOnly;
    }

    // Keystrokes from a virtual keyboard go to whichever window has focus when
    // they arrive; there is no way to address them to one window. The strongest
    // available mitigation: watch the compositor's event stream for the whole
    // insertion, type small pieces, and before every piece (and before Enter)
    // re-validate the window identity and drain the events. Any doubt aborts.
    // Residual risk: focus can still change in the few milliseconds between the
    // last check and one piece reaching the compositor.
    FocusWatcher watcher;
    const bool watching = watcher.start();
    auto stillTarget = [&]() {
        if (!watching) return false;
        const HyprWindow now = HyprlandIpc::activeWindow();
        if (!sameIdentity(target.window, now)) return false;
        return !watcher.moved(target.window.address);
    };
    // Events from before the subscription are covered by the identity check.
    auto abortToClipboard = [&]() {
        copyToClipboard(d.text);
        std::fprintf(stderr, "[DictaPulse] focus moved during insertion: aborted, text copied\n");
        std::fflush(stderr);
        return Result::FocusChanged;
    };

    bool ok = false;
    if (d.route == Route::Type) {
        const TypeOutcome outcome = typeGuarded(chunkForTyping(d.text), stillTarget,
                                                   [&]() { return !watching || watcher.moved(target.window.address); });
        if (outcome == TypeOutcome::Aborted) return abortToClipboard();
        ok = outcome == TypeOutcome::Done;
        if (!ok && clipboardFallback) {
            // Typing failed outright (nothing guaranteed about what was typed).
            if (!stillTarget()) return abortToClipboard();
            copyToClipboard(d.text);
            return Result::ClipboardOnly;
        }
    } else { // Paste (GUI applications only)
        const ClipboardSnapshot before = takeClipboardSnapshot();
        copyToClipboard(d.text);
        // Let wl-copy's helper claim the selection before the paste chord.
        QThread::msleep(150);
        if (!stillTarget()) return abortToClipboard();   // the transcript stays on the clipboard
        ok = runWtype(wtypePasteArgs(d.chord));
        if (ok) {
            // Give the target time to read the selection, then put back what the
            // user had copied before (only if nothing else was copied meanwhile).
            QThread::msleep(500);
            const bool restored = restoreClipboardIfUnchanged(before, d.text);
            std::fprintf(stderr, "[DictaPulse] clipboard %s after paste\n", restored ? "restored" : "left as is");
            std::fflush(stderr);
        }
    }
    if (!ok) {
        copyToClipboard(d.text);
        return Result::ClipboardOnly;
    }

    if (d.pressEnter) {
        if (stillTarget()) runWtype(wtypeEnterArgs());
        else std::fprintf(stderr, "[DictaPulse] focus moved: Enter not sent\n");
    }
    return Result::Inserted;
}

bool TextInjector::typeViaWtype(const QString& text)
{
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start("wtype", { "-s", "1", "--", text });
    if (!p.waitForStarted(1500)) {
        std::fprintf(stderr, "[DictaPulse] wtype failed to start\n");
        std::fflush(stderr);
        return false;
    }
    if (!p.waitForFinished(15000)) {
        p.kill();
        std::fprintf(stderr, "[DictaPulse] wtype timed out\n");
        std::fflush(stderr);
        return false;
    }
    const int rc = p.exitCode();
    const QByteArray out = p.readAll();
    std::fprintf(stderr, "[DictaPulse] wtype exit=%d output='%s'\n",
                 rc, out.constData());
    std::fflush(stderr);
    return rc == 0;
}

bool TextInjector::typeViaXdotool(const QString& text)
{
    QProcess p;
    p.start("xdotool", { "type", "--delay", "1", "--", text });
    if (!p.waitForStarted(1500)) return false;
    if (!p.waitForFinished(15000)) {
        p.kill();
        return false;
    }
    return p.exitCode() == 0;
}

bool TextInjector::typeViaYdotool(const QString& text)
{
    QProcess p;
    p.start("ydotool", { "type", "--", text });
    if (!p.waitForStarted(1500)) return false;
    if (!p.waitForFinished(15000)) {
        p.kill();
        return false;
    }
    return p.exitCode() == 0;
}

bool TextInjector::sendPasteShortcut()
{
    // Give wl-copy's detached helper time to claim the wl_data_source so the
    // compositor advertises our text to the focused window before the paste.
    QThread::msleep(150);

    // ydotool sends raw scancodes which KWin maps through the *active* keyboard
    // layout. On a non-Latin layout (Arabic/Cyrillic/…) keycode 47 is not "V",
    // so Ctrl+Shift+V never matches the app's paste binding. Temporarily switch
    // to a Latin layout for the keystroke, then restore the user's layout.
    const int originalLayout = currentKbLayout();
    const int latinLayout = findLatinLayout();
    bool switched = false;
    if (originalLayout >= 0 && latinLayout >= 0 && originalLayout != latinLayout) {
        switched = setKbLayout(latinLayout);
        if (switched) {
            std::fprintf(stderr, "[DictaPulse] kb-layout: %d → %d (Latin) for paste\n",
                         originalLayout, latinLayout);
            std::fflush(stderr);
            QThread::msleep(60); // let the layout change settle before keystroke
        }
    }

    auto tryRun = [](const QString& bin, const QStringList& args) {
        QProcess p;
        p.setProcessChannelMode(QProcess::MergedChannels);
        p.start(bin, args);
        if (!p.waitForStarted(1500)) return false;
        if (!p.waitForFinished(5000)) { p.kill(); return false; }
        const int rc = p.exitCode();
        if (rc != 0) {
            std::fprintf(stderr, "[DictaPulse] %s paste failed exit=%d output='%s'\n",
                         qUtf8Printable(bin), rc, p.readAll().constData());
            std::fflush(stderr);
        }
        return rc == 0;
    };

    // Ctrl+Shift+V works in terminals (Konsole/alacritty/kitty/foot) and as
    // paste-without-formatting in most GUI apps. With the layout now Latin,
    // keycode 47 reliably produces keysym "V".
    bool ok = false;
    if (m_isWayland && m_hasWtype && tryRun("wtype", {"-M", "ctrl", "-M", "shift", "v", "-m", "shift", "-m", "ctrl"})) ok = true;
    if (!ok && m_hasXdotool && tryRun("xdotool", {"key", "--clearmodifiers", "ctrl+shift+v"})) ok = true;
    // ydotool keycodes: 29=LeftCtrl, 42=LeftShift, 47=V.
    if (!ok && m_hasYdotool && tryRun("ydotool", {"key", "29:1", "42:1", "47:1", "47:0", "42:0", "29:0"})) ok = true;

    if (switched) {
        QThread::msleep(40);
        setKbLayout(originalLayout);
        std::fprintf(stderr, "[DictaPulse] kb-layout: restored to %d\n", originalLayout);
        std::fflush(stderr);
    }
    return ok;
}

bool TextInjector::needsPasteRoute(const QString& text)
{
    // ydotool/wtype simulate keyboard scancodes. The compositor then translates
    // those scancodes through the *current* XKB keyboard layout, so:
    //   - non-ASCII text can't be typed via scancodes at all
    //   - even ASCII text gets mangled when the user's layout is non-US
    //     (e.g. on Arabic layout, scancode for 'h' produces 'أ')
    // The only layout-safe injection path is clipboard + Shift+Insert, so
    // we always take that route on Wayland.
    Q_UNUSED(text)
    return true;
}

TextInjector::Result TextInjector::inject(const QString& text, const QString& mode, bool clipboardFallback,
                                          const InsertTarget& target)
{
    if (text.isEmpty()) return Result::Failed;

    // Hyprland: the focused window is known, so insertion is guarded against
    // focus changes and uses the virtual keyboard directly (layout independent).
    if (m_hypr && m_hasWtype) return injectHyprland(text, mode, clipboardFallback, target);

    if (mode == "clipboard") {
        copyToClipboard(text);
        return Result::ClipboardOnly;
    }

    const bool forcePaste = needsPasteRoute(text);

    if (mode == "copy-paste" || forcePaste) {
        copyToClipboard(text);
        std::fprintf(stderr, "[DictaPulse] inject route=copy-paste (forcePaste=%d)\n", forcePaste);
        std::fflush(stderr);
        if (sendPasteShortcut()) return Result::Inserted;
        return Result::ClipboardOnly;
    }

    // mode == "insert" or unknown → direct typing of ASCII
    bool typed = false;
    if (m_isWayland && m_hasWtype) typed = typeViaWtype(text);
    if (!typed && m_hasXdotool && !m_isWayland) typed = typeViaXdotool(text);
    if (!typed && m_hasYdotool) typed = typeViaYdotool(text);
    if (typed) return Result::Inserted;

    if (clipboardFallback) {
        copyToClipboard(text);
        if (sendPasteShortcut()) return Result::Inserted;
        return Result::ClipboardOnly;
    }
    return Result::Failed;
}

} // namespace dictapulse
