// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Tymour Kadry / ETK Technologies <https://etk-tech.com>
#pragma once

#include <QByteArray>
#include <QString>

namespace dictapulse {

/// Hard limits for test audio files.
constexpr qint64 kMaxWavFileBytes = 64LL * 1024 * 1024;
constexpr qint64 kMaxWavSeconds = 600;

/// Parses a 16-bit PCM WAV file and converts it to 16 kHz mono signed 16-bit
/// samples (little endian). Every chunk length is validated against the data that
/// is actually present; nothing is trusted. Returns false and sets `error` for
/// anything that is not a well-formed file within the limits.
bool parseWavTo16kMono(const QByteArray& raw, QByteArray* pcmOut, QString* error);

} // namespace dictapulse
