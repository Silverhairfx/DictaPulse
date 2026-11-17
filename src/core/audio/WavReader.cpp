// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Tymour Kadry / ETK Technologies <https://etk-tech.com>
#include "WavReader.h"

#include <QVector>

#include <algorithm>

namespace dictapulse {

namespace {
quint16 rd16(const QByteArray& b, qint64 off)
{
    return static_cast<quint16>(static_cast<quint8>(b[off]) | (static_cast<quint8>(b[off + 1]) << 8));
}
quint32 rd32(const QByteArray& b, qint64 off)
{
    return static_cast<quint32>(rd16(b, off)) | (static_cast<quint32>(rd16(b, off + 2)) << 16);
}
bool fail(QString* e, const QString& m)
{
    if (e) *e = m;
    return false;
}
} // namespace

bool parseWavTo16kMono(const QByteArray& raw, QByteArray* pcmOut, QString* error)
{
    constexpr int kTargetRate = 16000;
    const qint64 size = raw.size();
    if (size > kMaxWavFileBytes) return fail(error, QStringLiteral("file too large"));
    if (size < 12 || raw.mid(0, 4) != "RIFF" || raw.mid(8, 4) != "WAVE")
        return fail(error, QStringLiteral("not a RIFF/WAVE file"));

    bool haveFmt = false;
    int channels = 0, rate = 0, bits = 0, format = 0;
    qint64 dataOff = -1, dataLen = 0;

    qint64 off = 12;
    while (off + 8 <= size) {
        const QByteArray id = raw.mid(off, 4);
        const qint64 len = rd32(raw, off + 4);
        const qint64 body = off + 8;
        if (len > size - body) {
            // A declared length beyond the end of the file: only tolerated for the
            // data chunk, which is clamped to what is really there.
            if (id != "data") return fail(error, QStringLiteral("chunk length exceeds file"));
        }
        if (id == "fmt ") {
            if (len < 16) return fail(error, QStringLiteral("fmt chunk too short"));
            format = rd16(raw, body);
            channels = rd16(raw, body + 2);
            rate = static_cast<int>(rd32(raw, body + 4));
            bits = rd16(raw, body + 14);
            haveFmt = true;
        } else if (id == "data") {
            dataOff = body;
            dataLen = std::min<qint64>(len, size - body);
            break;
        }
        off = body + len + (len & 1);
    }
    if (!haveFmt) return fail(error, QStringLiteral("no fmt chunk"));
    if (dataOff < 0) return fail(error, QStringLiteral("no data chunk"));
    if (format != 1) return fail(error, QStringLiteral("not PCM"));
    if (bits != 16) return fail(error, QStringLiteral("not 16-bit"));
    if (channels < 1 || channels > 8) return fail(error, QStringLiteral("unsupported channel count"));
    if (rate < 8000 || rate > 192000) return fail(error, QStringLiteral("unsupported sample rate"));

    const qint64 frames = dataLen / (2LL * channels);
    if (frames <= 0) return fail(error, QStringLiteral("no audio data"));
    if (frames > static_cast<qint64>(rate) * kMaxWavSeconds) return fail(error, QStringLiteral("audio too long"));

    QVector<qint16> mono(static_cast<int>(frames));
    for (qint64 i = 0; i < frames; ++i) {
        int sum = 0;
        for (int c = 0; c < channels; ++c) {
            const qint64 o = dataOff + (i * channels + c) * 2;
            sum += static_cast<qint16>(rd16(raw, o));
        }
        mono[static_cast<int>(i)] = static_cast<qint16>(sum / channels);
    }

    const qint64 outFrames = frames * kTargetRate / rate;
    if (outFrames <= 0) return fail(error, QStringLiteral("no audio data"));
    QByteArray out;
    out.resize(static_cast<qsizetype>(outFrames * 2));
    auto* o = reinterpret_cast<qint16*>(out.data());
    for (qint64 i = 0; i < outFrames; ++i) {
        const double pos = static_cast<double>(i) * rate / kTargetRate;
        const qint64 i0 = std::min<qint64>(static_cast<qint64>(pos), frames - 1);
        const qint64 i1 = std::min<qint64>(i0 + 1, frames - 1);
        const double frac = pos - static_cast<double>(i0);
        o[i] = static_cast<qint16>(mono[static_cast<int>(i0)] * (1.0 - frac) + mono[static_cast<int>(i1)] * frac);
    }
    if (pcmOut) *pcmOut = out;
    return true;
}

} // namespace dictapulse
