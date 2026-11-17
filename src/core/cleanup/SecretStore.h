// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Tymour Kadry / ETK Technologies <https://etk-tech.com>
#pragma once

#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>

namespace dictapulse {

// Thin wrapper over QtKeychain (KWallet / libsecret on Linux) for API keys.
// Secrets live in the OS secure store, never in QSettings and never in a
// plaintext fallback. After an async read they're mirrored in an in-memory cache
// so request-time access is synchronous.
//
// Without a secure store (built without QtKeychain, or no keyring service is
// running) a key can still be used for the current session, but it is NOT saved
// and the UI says so: `persistent` is false and `lastError` explains why.
class SecretStore : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool persistent READ persistent NOTIFY persistentChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY errorChanged)
public:
    explicit SecretStore(QObject* parent = nullptr);

    /// True while keys written here survive a restart (secure store available).
    bool persistent() const { return m_persistent; }
    QString lastError() const { return m_lastError; }

    // Synchronous cache access (populated by preload() / setKey()).
    QString key(const QString& id) const { return m_cache.value(id); }
    Q_INVOKABLE bool hasKey(const QString& id) const { return !m_cache.value(id).isEmpty(); }

    // Persist to the secure store (async); the cache updates immediately so the
    // value is usable right away for this session.
    Q_INVOKABLE void setKey(const QString& id, const QString& value);
    Q_INVOKABLE void clearKey(const QString& id);

    // Load the given ids from the secure store into the cache. Call at startup.
    void preload(const QStringList& ids);

signals:
    void changed(const QString& id);
    void persistentChanged();
    void errorChanged();

private:
    void reportError(const QString& message, bool storeUnavailable);

    QHash<QString, QString> m_cache;
#ifdef DICTAPULSE_HAVE_KEYCHAIN
    bool m_persistent = true;
#else
    bool m_persistent = false;
#endif
    QString m_lastError;
};

} // namespace dictapulse
