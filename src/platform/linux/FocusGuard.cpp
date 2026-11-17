// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Tymour Kadry / ETK Technologies <https://etk-tech.com>
#include "FocusGuard.h"

#include <QChar>
#include <QFileInfo>
#include <QLocalSocket>

namespace dictapulse {

namespace {
QString normAddr(QString a)
{
    a = a.trimmed().toLower();
    if (a.startsWith(QLatin1String("0x"))) a = a.mid(2);
    return a;
}
bool isCombining(char32_t cp)
{
    const auto cat = QChar::category(cp);
    return cat == QChar::Mark_NonSpacing || cat == QChar::Mark_SpacingCombining || cat == QChar::Mark_Enclosing
        || cp == 0x200D /* zero width joiner */ || cp == 0x200C /* zero width non-joiner */;
}
} // namespace

QStringList chunkForTyping(const QString& text, int maxCodePoints)
{
    QStringList out;
    if (maxCodePoints < 1) maxCodePoints = 1;
    const QList<uint> cps = text.toUcs4();
    QString cur;
    int count = 0;
    auto flush = [&]() { if (!cur.isEmpty()) { out << cur; cur.clear(); count = 0; } };
    for (qsizetype i = 0; i < cps.size(); ++i) {
        const char32_t cp = static_cast<char32_t>(cps[i]);
        // A joiner or combining mark stays with the character before it, even if
        // that makes the piece slightly longer than the limit.
        const bool attach = isCombining(cp);
        if (!attach && count >= maxCodePoints) flush();
        cur += QString::fromUcs4(&cp, 1);
        if (!attach) ++count;
        if (!attach && cp == U' ' && count >= maxCodePoints / 2 + 1) {
            // a space is a natural end of a piece, unless a combining mark follows
            if (i + 1 >= cps.size() || !isCombining(static_cast<char32_t>(cps[i + 1]))) flush();
        }
    }
    flush();
    return out;
}

bool eventMovesFocus(const QByteArray& lineIn, const QString& targetAddress)
{
    const QString line = QString::fromUtf8(lineIn).trimmed();
    const qsizetype sep = line.indexOf(QLatin1String(">>"));
    if (sep < 0) return false;
    const QString name = line.left(sep);
    const QString data = line.mid(sep + 2);
    const QString target = normAddr(targetAddress);

    if (name == QLatin1String("activewindowv2"))
        return normAddr(data) != target;                      // empty data: nothing focused
    if (name == QLatin1String("closewindow"))
        return normAddr(data) == target;
    if (name == QLatin1String("movewindowv2") || name == QLatin1String("movewindow"))
        return normAddr(data.section(QLatin1Char(','), 0, 0)) == target;
    if (name == QLatin1String("openwindow"))
        return true;                                           // a new window may take focus
    if (name == QLatin1String("workspace") || name == QLatin1String("workspacev2")
        || name == QLatin1String("focusedmon") || name == QLatin1String("focusedmonv2")
        || name == QLatin1String("activespecial") || name == QLatin1String("activespecialv2")
        || name == QLatin1String("moveworkspace") || name == QLatin1String("moveworkspacev2"))
        return true;
    return false;
}

FocusWatcher::FocusWatcher() = default;

FocusWatcher::~FocusWatcher()
{
    delete m_sock;
}

bool FocusWatcher::start()
{
    const QString path = HyprlandIpc::socketPath();
    if (path.isEmpty()) return false;
    const QString events = QFileInfo(path).absolutePath() + QStringLiteral("/.socket2.sock");
    m_sock = new QLocalSocket();
    m_sock->connectToServer(events);
    m_ok = m_sock->waitForConnected(400);
    return m_ok;
}

bool FocusWatcher::moved(const QString& targetAddress)
{
    if (!m_ok || !m_sock) return true;                         // fail closed
    // Give the compositor a moment to deliver anything already in flight.
    m_sock->waitForReadyRead(2);
    m_buf += m_sock->readAll();
    if (m_sock->state() != QLocalSocket::ConnectedState && m_sock->bytesAvailable() == 0) {
        m_ok = false;
        return true;
    }
    bool moved = false;
    qsizetype nl;
    while ((nl = m_buf.indexOf('\n')) >= 0) {
        const QByteArray line = m_buf.left(nl);
        m_buf.remove(0, nl + 1);
        if (eventMovesFocus(line, targetAddress)) moved = true;
    }
    return moved;
}

} // namespace dictapulse
