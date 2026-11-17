// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Tymour Kadry / ETK Technologies <https://etk-tech.com>
#include "ControlChannel.h"

#include <QDir>
#include <QFileInfo>
#include <QLockFile>
#include <QLocalServer>
#include <QLocalSocket>
#include <QStandardPaths>

namespace dictapulse {

namespace {
const QStringList& commands()
{
    static const QStringList v = {
        QStringLiteral("ping"),
        QStringLiteral("status"),
        QStringLiteral("toggle"),
        QStringLiteral("ptt-press"),
        QStringLiteral("ptt-release"),
        QStringLiteral("cancel"),
        QStringLiteral("show"),
        QStringLiteral("quit"),
    };
    return v;
}
} // namespace

ControlChannel::ControlChannel(QObject* parent)
    : QObject(parent)
{
}

QString ControlChannel::socketPath()
{
#ifdef DICTAPULSE_TEST_HOOKS
    // Test builds only: run a second, isolated instance.
    const QString override = qEnvironmentVariable("DICTAPULSE_CONTROL_SOCKET");
    if (!override.isEmpty()) return override;
#endif
    QString dir = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (dir.isEmpty()) dir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    return dir + QStringLiteral("/dictapulse/control.sock");
}

bool ControlChannel::isKnownCommand(const QString& command)
{
    return commands().contains(command);
}

bool ControlChannel::send(const QString& command, QString* reply, int timeoutMs)
{
    QLocalSocket sock;
    sock.connectToServer(socketPath());
    if (!sock.waitForConnected(timeoutMs)) return false;
    sock.write(command.toUtf8() + '\n');
    if (!sock.waitForBytesWritten(timeoutMs)) return false;
    if (!sock.waitForReadyRead(timeoutMs)) return false;
    const QByteArray line = sock.readLine().trimmed();
    if (reply) *reply = QString::fromUtf8(line);
    return line.startsWith("ok");
}

namespace {
QLockFile*& lockHandle()
{
    static QLockFile* g = nullptr;
    return g;
}
QString lockPath()
{
    return QFileInfo(ControlChannel::socketPath()).absolutePath() + QStringLiteral("/instance.lock");
}
} // namespace

bool ControlChannel::acquireInstanceLock()
{
    if (lockHandle()) return true;
    const QString path = lockPath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile::setPermissions(QFileInfo(path).absolutePath(),
                          QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    auto* lock = new QLockFile(path);
    lock->setStaleLockTime(0);   // only a dead holder makes a lock stale, never age
    if (!lock->tryLock(0)) {
        delete lock;
        return false;
    }
    lockHandle() = lock;
    return true;
}

bool ControlChannel::holdsInstanceLock()
{
    return lockHandle() != nullptr;
}

void ControlChannel::releaseInstanceLock()
{
    delete lockHandle();
    lockHandle() = nullptr;
}

bool ControlChannel::listen()
{
    if (!holdsInstanceLock()) return false;

    const QString path = socketPath();
    // We own the instance, so whatever file is there is ours to replace.
    QLocalServer::removeServer(path);

    m_server = new QLocalServer(this);
    m_server->setSocketOptions(QLocalServer::UserAccessOption);
    if (!m_server->listen(path)) return false;
    connect(m_server, &QLocalServer::newConnection, this, &ControlChannel::onNewConnection);
    return true;
}

void ControlChannel::onNewConnection()
{
    while (QLocalSocket* sock = m_server->nextPendingConnection()) {
        connect(sock, &QLocalSocket::disconnected, sock, &QObject::deleteLater);
        connect(sock, &QLocalSocket::readyRead, sock, [this, sock]() {
            while (sock->canReadLine()) {
                const QString cmd = QString::fromUtf8(sock->readLine()).trimmed();
                QByteArray reply = "ok\n";
                if (!isKnownCommand(cmd))
                    reply = "error unknown command\n";
                else if (cmd == QLatin1String("status"))
                    reply = "ok " + (m_status ? m_status() : QStringLiteral("unknown")).toUtf8() + "\n";

                // Answer first: acting on a command can block this thread for seconds
                // (the first dictation loads the model), and the key bind that sent
                // it should not be left waiting.
                sock->write(reply);
                sock->flush();

                auto later = [this](auto signal) {
                    QMetaObject::invokeMethod(this, signal, Qt::QueuedConnection);
                };
                if (cmd == QLatin1String("toggle")) later(&ControlChannel::toggleRequested);
                else if (cmd == QLatin1String("ptt-press")) later(&ControlChannel::pttPressed);
                else if (cmd == QLatin1String("ptt-release")) later(&ControlChannel::pttReleased);
                else if (cmd == QLatin1String("cancel")) later(&ControlChannel::cancelRequested);
                else if (cmd == QLatin1String("show")) later(&ControlChannel::showRequested);
                else if (cmd == QLatin1String("quit")) later(&ControlChannel::quitRequested);
            }
        });
    }
}

} // namespace dictapulse
