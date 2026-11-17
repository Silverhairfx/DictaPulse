// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Tymour Kadry / ETK Technologies <https://etk-tech.com>
#pragma once

#include "Settings.h"
#include "core/hardware/HardwareInfo.h"
#include "core/OperationTracker.h"
#include "core/models/ModelManager.h"

#include <QObject>
#include <QPointer>
#include <QString>
#include <QThread>
#include <QElapsedTimer>
#include <QTimer>
#include <QVariant>

namespace dictapulse {

class AudioCapture;
class CleanupService;
class PlatformAdapter;
class ProfileStats;
class SecretStore;
class TextProcessor;
class WhisperEngine;

/// Central state machine: wires global shortcuts → audio capture → whisper →
/// text injection. Exposes state and signals to QML.
class Controller : public QObject {
    Q_OBJECT

    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusTextChanged)
    Q_PROPERTY(double level READ level NOTIFY levelChanged)
    Q_PROPERTY(QString lastTranscript READ lastTranscript NOTIFY lastTranscriptChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)
    Q_PROPERTY(QString detectedLanguage READ detectedLanguage NOTIFY detectedLanguageChanged)
    Q_PROPERTY(Settings* settings READ settings CONSTANT)
    Q_PROPERTY(ModelManager* models READ models CONSTANT)
    Q_PROPERTY(HardwareInfo* hardware READ hardware CONSTANT)

public:
    explicit Controller(Settings* settings,
                        ModelManager* models,
                        HardwareInfo* hardware,
                        PlatformAdapter* platform,
                        CleanupService* cleanup,
                        SecretStore* secrets,
                        ProfileStats* stats,
                        QObject* parent = nullptr);
    ~Controller() override;

    QString state() const { return m_state; }
    QString statusText() const { return m_statusText; }
    double level() const { return m_level; }
    QString lastTranscript() const { return m_lastTranscript; }
    QString lastError() const { return m_lastError; }
    QString detectedLanguage() const { return m_detectedLanguage; }
    Settings* settings() const { return m_settings; }
    ModelManager* models() const { return m_models; }
    HardwareInfo* hardware() const { return m_hardware; }

    Q_INVOKABLE void toggleDictation();
    Q_INVOKABLE void startDictation();
    Q_INVOKABLE void stopDictation();
    Q_INVOKABLE void cancelDictation();
    /// Hold-to-talk from a control interface that reports press and release.
    Q_INVOKABLE void pushToTalkPressed();
    Q_INVOKABLE void pushToTalkReleased();
    Q_INVOKABLE void clearError();
    Q_INVOKABLE void applyShortcuts();
    /// Checks the selected model and starts loading it on the worker thread. Never
    /// blocks: the control socket and the UI keep running while a cold model loads.
    Q_INVOKABLE bool ensureModelLoaded();
    Q_INVOKABLE QString keySequenceFromEvent(int key, int modifiers) const;
    Q_INVOKABLE QString modifierLabel(int modifiers) const;
    Q_INVOKABLE void showSettingsWindow();
    Q_INVOKABLE void quitApp();
    /// The window class/app-id of the currently focused window - used by the
    /// per-app rules page to show "Detected: <app>" and help authoring rules.
    Q_INVOKABLE QString activeWindowId() const;

signals:
    void stateChanged();
    void statusTextChanged();
    void levelChanged();
    void lastTranscriptChanged();
    void lastErrorChanged();
    void detectedLanguageChanged();
    void overlayRequested(bool show);
    void settingsRequested();
    void notify(const QString& title, const QString& body);

private slots:
    void onCaptureStarted();
    void onCaptureStopped();
    void onCaptureLevel(double rms);
    void onSilenceDetected();
    void onCaptureError(const QString& message);
    void onModelLoadDone(const QString& key, bool ok);
    void onDictationShortcut();
    void onPttPressed() { pushToTalkPressed(); }
    void onPttReleased() { pushToTalkReleased(); }
    void onCancelShortcut();
    void onTraySettings();
    void onTrayQuit();

private:
    void setState(const QString& newState, const QString& status);
    void setError(const QString& err);
    void runTranscription();
    void finalizeInjection(OperationTracker::Id op, const QVariant& target,
                           const QString& text, const QString& mode, bool fallback);
    QString activeLanguage() const;
    void reloadProfileRules();       // dictionary + voice templates → TextProcessor
    QString resolveOutputMode() const; // per-app rule override or default

    Settings* m_settings;
    ModelManager* m_models;
    HardwareInfo* m_hardware;
    PlatformAdapter* m_platform;
    CleanupService* m_cleanup = nullptr;
    SecretStore* m_secrets = nullptr;
    ProfileStats* m_stats = nullptr;
    AudioCapture* m_capture = nullptr;
    WhisperEngine* m_engine = nullptr;
    TextProcessor* m_text = nullptr;
    QThread m_workerThread;

    QString m_state = "idle";
    QString m_statusText = "Ready";
    double m_level = 0.0;
    QString m_lastTranscript;
    QString m_lastError;
    QString m_detectedLanguage;
    QString m_effectiveOutputMode; // resolved at dictation start (per-app aware)
    QString m_dictationApp;        // focused app captured at dictation start
    bool m_dictationActive = false;   // the microphone is recording
    OperationTracker m_ops;           // busy from start until the text is inserted or dropped
    QVariant m_target;                // destination captured when the current dictation started
    QString m_loadedKey;              // model path + backend of the loaded (or loading) model
    bool m_pttHeld = false;       // started by a hold-to-talk press, ends on release
    QElapsedTimer m_pttTimer;
};

} // namespace dictapulse
