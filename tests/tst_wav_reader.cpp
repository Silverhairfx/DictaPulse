// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Tymour Kadry / ETK Technologies <https://etk-tech.com>
#include "WavReader.h"

#include <QtTest>

using namespace dictapulse;

namespace {
void put16(QByteArray& b, quint16 v) { b.append(char(v & 0xFF)); b.append(char(v >> 8)); }
void put32(QByteArray& b, quint32 v) { put16(b, v & 0xFFFF); put16(b, v >> 16); }

QByteArray wav(int channels, int rate, int bits, int frames, int format = 1, int fmtLen = 16,
               quint32 dataLenOverride = 0xFFFFFFFE, bool truncate = false)
{
    QByteArray d;
    d.append("RIFF"); put32(d, 0); d.append("WAVE");
    d.append("fmt "); put32(d, fmtLen);
    put16(d, format); put16(d, channels); put32(d, rate);
    put32(d, rate * channels * bits / 8); put16(d, channels * bits / 8); put16(d, bits);
    for (int i = 16; i < fmtLen; ++i) d.append('\0');
    const int bytes = frames * channels * bits / 8;
    d.append("data"); put32(d, dataLenOverride == 0xFFFFFFFE ? quint32(bytes) : dataLenOverride);
    for (int i = 0; i < bytes; ++i) d.append(char(i & 0x7F));
    if (truncate) d.chop(bytes / 2);
    return d;
}
} // namespace

class TstWavReader : public QObject {
    Q_OBJECT
private slots:
    void validMono16k()
    {
        QByteArray out; QString err;
        QVERIFY2(parseWavTo16kMono(wav(1, 16000, 16, 1600), &out, &err), qPrintable(err));
        QCOMPARE(out.size(), 3200);
    }
    void resamplesAndDownmixes()
    {
        QByteArray out; QString err;
        QVERIFY2(parseWavTo16kMono(wav(2, 48000, 16, 4800), &out, &err), qPrintable(err));
        QCOMPARE(out.size(), 1600 * 2);
    }
    void rejectsNonWav()
    {
        QByteArray out;
        QVERIFY(!parseWavTo16kMono("hello", &out, nullptr));
        QVERIFY(!parseWavTo16kMono(QByteArray(), &out, nullptr));
    }
    void rejectsShortFmtChunk()
    {
        QByteArray out; QString err;
        QVERIFY(!parseWavTo16kMono(wav(1, 16000, 16, 100, 1, 8), &out, &err));
    }
    void rejectsNonPcmAnd8Bit()
    {
        QByteArray out;
        QVERIFY(!parseWavTo16kMono(wav(1, 16000, 16, 100, 3), &out, nullptr));
        QVERIFY(!parseWavTo16kMono(wav(1, 16000, 8, 100), &out, nullptr));
    }
    void rejectsAbsurdParameters()
    {
        QByteArray out;
        QVERIFY(!parseWavTo16kMono(wav(0, 16000, 16, 100), &out, nullptr));
        QVERIFY(!parseWavTo16kMono(wav(99, 16000, 16, 100), &out, nullptr));
        QVERIFY(!parseWavTo16kMono(wav(1, 10, 16, 100), &out, nullptr));
        QVERIFY(!parseWavTo16kMono(wav(1, 4000000, 16, 100), &out, nullptr));
    }
    void clampsDeclaredDataLengthToTheFile()
    {
        QByteArray out; QString err;
        // data chunk claims 4 GiB but the file only holds 200 frames
        QVERIFY2(parseWavTo16kMono(wav(1, 16000, 16, 200, 1, 16, 0xFFFFFFF0u), &out, &err), qPrintable(err));
        QCOMPARE(out.size(), 400);
    }
    void rejectsChunkLengthBeyondFile()
    {
        QByteArray d = wav(1, 16000, 16, 100);
        d[16] = char(0xFF); d[17] = char(0xFF); d[18] = char(0xFF); d[19] = char(0x7F); // fmt length 2 GiB
        QByteArray out;
        QVERIFY(!parseWavTo16kMono(d, &out, nullptr));
    }
    void rejectsOversizedFiles()
    {
        QByteArray big(int(kMaxWavFileBytes + 1), '\0');
        QByteArray out;
        QVERIFY(!parseWavTo16kMono(big, &out, nullptr));
    }
    void rejectsEmptyData()
    {
        QByteArray out;
        QVERIFY(!parseWavTo16kMono(wav(1, 16000, 16, 0), &out, nullptr));
    }
};

QTEST_GUILESS_MAIN(TstWavReader)
#include "tst_wav_reader.moc"
