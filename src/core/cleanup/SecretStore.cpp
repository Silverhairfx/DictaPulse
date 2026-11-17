// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Tymour Kadry / ETK Technologies <https://etk-tech.com>
#include "SecretStore.h"

#ifdef DICTAPULSE_HAVE_KEYCHAIN
#include <qt6keychain/keychain.h>
#endif

#include <QDebug>

namespace dictapulse {

namespace {
constexpr auto kService = "DictaPulse";
}

SecretStore::SecretStore(QObject* parent)
    : QObject(parent)
{
#ifndef DICTAPULSE_HAVE_KEYCHAIN
    m_lastError = tr("Secure key storage is not available in this build. Keys are kept for this session only.");
#endif
}

void SecretStore::reportError(const QString& message, bool storeUnavailable)
{
    qWarning().noquote() << "[DictaPulse] secret store:" << message;
    if (m_lastError != message) {
        m_lastError = message;
        emit errorChanged();
    }
    if (storeUnavailable && m_persistent) {
        m_persistent = false;
        emit persistentChanged();
    }
}

void SecretStore::setKey(const QString& id, const QString& value)
{
    // The cache is updated at once so the key is usable for this session.
    if (value.isEmpty()) {
        clearKey(id);
        return;
    }
    m_cache.insert(id, value);
    emit changed(id);

#ifdef DICTAPULSE_HAVE_KEYCHAIN
    auto* job = new QKeychain::WritePasswordJob(QString::fromLatin1(kService), this);
    job->setAutoDelete(true);
    job->setInsecureFallback(false);   // never fall back to plaintext storage
    job->setKey(id);
    job->setTextData(value);
    connect(job, &QKeychain::Job::finished, this, [this](QKeychain::Job* j) {
        if (j->error() == QKeychain::NoError) return;
        const bool unavailable = j->error() == QKeychain::NoBackendAvailable
                              || j->error() == QKeychain::NotImplemented;
        reportError(tr("The key could not be saved to the system keyring (%1). It is kept for this session only.")
                        .arg(j->errorString()),
                    unavailable);
    });
    job->start();
#else
    reportError(tr("Secure key storage is not available in this build. The key is kept for this session only."), false);
#endif
}

void SecretStore::clearKey(const QString& id)
{
    m_cache.remove(id);
    emit changed(id);
#ifdef DICTAPULSE_HAVE_KEYCHAIN
    auto* job = new QKeychain::DeletePasswordJob(QString::fromLatin1(kService), this);
    job->setAutoDelete(true);
    job->setInsecureFallback(false);
    job->setKey(id);
    connect(job, &QKeychain::Job::finished, this, [this](QKeychain::Job* j) {
        if (j->error() == QKeychain::NoError || j->error() == QKeychain::EntryNotFound) return;
        reportError(tr("The key could not be removed from the system keyring (%1).").arg(j->errorString()),
                    j->error() == QKeychain::NoBackendAvailable);
    });
    job->start();
#endif
}

void SecretStore::preload(const QStringList& ids)
{
#ifdef DICTAPULSE_HAVE_KEYCHAIN
    for (const QString& id : ids) {
        auto* job = new QKeychain::ReadPasswordJob(QString::fromLatin1(kService), this);
        job->setAutoDelete(true);
        job->setInsecureFallback(false);
        job->setKey(id);
        connect(job, &QKeychain::Job::finished, this, [this, id](QKeychain::Job* j) {
            auto* rj = static_cast<QKeychain::ReadPasswordJob*>(j);
            if (rj->error() == QKeychain::NoError) {
                if (!rj->textData().isEmpty()) {
                    m_cache.insert(id, rj->textData());
                    emit changed(id);
                }
                return;
            }
            if (rj->error() == QKeychain::EntryNotFound) return;   // nothing stored yet
            reportError(tr("The system keyring could not be read (%1).").arg(rj->errorString()),
                        rj->error() == QKeychain::NoBackendAvailable
                            || rj->error() == QKeychain::NotImplemented);
        });
        job->start();
    }
#else
    Q_UNUSED(ids)
#endif
}

} // namespace dictapulse
