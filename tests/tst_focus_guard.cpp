// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Tymour Kadry / ETK Technologies <https://etk-tech.com>
#include "ClipboardRestore.h"
#include "FocusGuard.h"
#include "OperationTracker.h"

#include <QDir>
#include <QFileInfo>
#include <QLocalServer>
#include <QLocalSocket>
#include <QTemporaryDir>
#include <QtTest>

using namespace dictapulse;

static QString shortTempTemplate()
{
    return QFileInfo(QStringLiteral("/dev/shm")).isWritable()
        ? QStringLiteral("/dev/shm/dpt-XXXXXX")
        : QDir::temp().filePath(QStringLiteral("dpt-XXXXXX"));
}

class TstFocusGuard : public QObject {
    Q_OBJECT
private slots:
    // ---- chunking ----
    void chunksAreSmallAndLossless()
    {
        const QString text = QStringLiteral("The quick brown fox jumps over the lazy dog.");
        const QStringList parts = chunkForTyping(text, 6);
        QCOMPARE(parts.join(QString()), text);
        for (const QString& p : parts) QVERIFY2(p.toUcs4().size() <= 7, qPrintable(p));
        QVERIFY(parts.size() > 5);
    }
    void chunksKeepArabicIntactAndLossless()
    {
        const QString text = QString::fromUtf8("مرحبا بالعالم، هذا اختبار hello world");
        QCOMPARE(chunkForTyping(text, 4).join(QString()), text);
    }
    void chunksNeverSplitCombiningMarksOrSurrogates()
    {
        // e + combining acute, an emoji (surrogate pair), Arabic letter + fatha
        const QString text = QString::fromUtf8("e\xCC\x81" "e\xCC\x81" "e\xCC\x81" "\xF0\x9F\x98\x80" "\xD8\xA8\xD9\x8E" "\xD8\xA8\xD9\x8E");
        const QStringList parts = chunkForTyping(text, 1);
        QCOMPARE(parts.join(QString()), text);
        for (const QString& p : parts) {
            const auto cps = p.toUcs4();
            QVERIFY(!cps.isEmpty());
            const auto cat = QChar::category(cps.first());
            QVERIFY2(cat != QChar::Mark_NonSpacing, "a piece must not start with a combining mark");
        }
        QCOMPARE(parts.size(), 6);
    }
    void emptyAndTinyInputs()
    {
        QVERIFY(chunkForTyping(QString(), 6).isEmpty());
        QCOMPARE(chunkForTyping(QStringLiteral("a"), 6), QStringList { "a" });
        QCOMPARE(chunkForTyping(QStringLiteral("abc"), 0).join(QString()), QStringLiteral("abc"));
    }

    // ---- event classification ----
    void eventsThatMoveFocus_data()
    {
        QTest::addColumn<QByteArray>("line");
        QTest::addColumn<bool>("moves");
        QTest::newRow("other window focused") << QByteArray("activewindowv2>>55803f7cc960") << true;
        QTest::newRow("target focused again") << QByteArray("activewindowv2>>55803fa0a1f0") << false;
        QTest::newRow("nothing focused") << QByteArray("activewindowv2>>") << true;
        QTest::newRow("target closed") << QByteArray("closewindow>>55803fa0a1f0") << true;
        QTest::newRow("other closed") << QByteArray("closewindow>>55803f7cc960") << false;
        QTest::newRow("target moved") << QByteArray("movewindowv2>>55803fa0a1f0,2,2") << true;
        QTest::newRow("new window") << QByteArray("openwindow>>55803f7cc960,1,kitty,~") << true;
        QTest::newRow("workspace switch") << QByteArray("workspacev2>>2,2") << true;
        QTest::newRow("special workspace") << QByteArray("activespecialv2>>-98,special:x,HDMI-A-2") << true;
        QTest::newRow("monitor focus") << QByteArray("focusedmonv2>>HDMI-A-2,1") << true;
        QTest::newRow("title change is harmless") << QByteArray("windowtitlev2>>55803fa0a1f0,hello") << false;
        QTest::newRow("v1 activewindow ignored (v2 carries the address)") << QByteArray("activewindow>>kitty,~") << false;
        QTest::newRow("garbage") << QByteArray("hello") << false;
    }
    void eventsThatMoveFocus()
    {
        QFETCH(QByteArray, line);
        QFETCH(bool, moves);
        QCOMPARE(eventMovesFocus(line, QStringLiteral("0x55803fa0a1f0")), moves);
    }

    void watcherFailsClosedWithoutASocket()
    {
        qunsetenv("HYPRLAND_INSTANCE_SIGNATURE");
        FocusWatcher w;
        QVERIFY(!w.start());
        QVERIFY(w.moved(QStringLiteral("0xA")));   // unknown means moved
    }

    void watcherSeesEventsOverARealSocket()
    {
        QTemporaryDir runtime(shortTempTemplate());
        QVERIFY(runtime.isValid());
        const QString sig = QStringLiteral("sig_1");
        QVERIFY(QDir().mkpath(runtime.path() + "/hypr/" + sig));
        const QString base = runtime.path() + "/hypr/" + sig;
        QLocalServer req, ev;
        QVERIFY(req.listen(base + "/.socket.sock"));
        QVERIFY(ev.listen(base + "/.socket2.sock"));
        qputenv("XDG_RUNTIME_DIR", runtime.path().toUtf8());
        qputenv("HYPRLAND_INSTANCE_SIGNATURE", sig.toUtf8());

        bool startOk = false, quiet = true, moved = false, afterSame = true;
        QThread* t = QThread::create([&]() {
            FocusWatcher w;
            startOk = w.start();
            QThread::msleep(100);
            quiet = !w.moved(QStringLiteral("0xAAAA"));    // nothing sent yet
            QThread::msleep(400);                            // server sends events meanwhile
            moved = w.moved(QStringLiteral("0xAAAA"));
            afterSame = w.moved(QStringLiteral("0xAAAA"));  // consumed: no new events
        });
        t->start();
        QSignalSpy conn(&ev, &QLocalServer::newConnection);
        QTRY_VERIFY_WITH_TIMEOUT(conn.count() > 0, 3000);
        QLocalSocket* s = ev.nextPendingConnection();
        QTest::qWait(200);
        s->write("activewindowv2>>aaaa\nwindowtitlev2>>aaaa,x\nactivewindowv2>>bbbb\n");
        s->flush();
        QTRY_VERIFY_WITH_TIMEOUT(t->isFinished(), 5000);
        t->deleteLater();
        QVERIFY(startOk);
        QVERIFY(quiet);
        QVERIFY(moved);
        QVERIFY(!afterSame);
    }

    // ---- clipboard restore ----
    void restoreTypeChoice()
    {
        QCOMPARE(chooseRestoreType({ "text/html", "text/plain;charset=utf-8", "text/plain" }), QStringLiteral("text/plain;charset=utf-8"));
        QCOMPARE(chooseRestoreType({ "text/plain", "image/png" }), QStringLiteral("image/png"));
        QCOMPARE(chooseRestoreType({ "text/plain" }), QStringLiteral("text/plain"));
        QCOMPARE(chooseRestoreType({ "application/x-thing" }), QStringLiteral("application/x-thing"));
        QVERIFY(chooseRestoreType({}).isEmpty());
        QVERIFY(chooseRestoreType({ "", "  " }).isEmpty());
    }

    // ---- operation tracking ----
    void cancelledOperationCompletionIsStale()
    {
        OperationTracker t;
        const auto op = t.begin();
        QVERIFY(op != OperationTracker::kNone);
        QVERIFY(t.isCurrent(op));
        t.cancel();
        QVERIFY(!t.isCurrent(op));          // its transcription/cleanup result must be dropped
        QVERIFY(!t.finish(op));
    }
    void newOperationCannotStartWhileBusy()
    {
        OperationTracker t;
        const auto a = t.begin();
        QCOMPARE(t.begin(), OperationTracker::kNone);   // busy until finalized
        QVERIFY(t.busy());
        QVERIFY(t.finish(a));
        QVERIFY(!t.busy());
        QVERIFY(t.begin() != OperationTracker::kNone);
    }
    void supersededOperationNeverActs()
    {
        OperationTracker t;
        const auto a = t.begin();
        t.cancel();
        const auto b = t.begin();
        QVERIFY(b != a);
        QVERIFY(!t.isCurrent(a));           // old cleanup result arrives while b is running
        QVERIFY(t.isCurrent(b));
        QVERIFY(!t.finish(a));
        QVERIFY(t.busy());                  // finishing a stale id does not end b
    }
    void noneIsNeverCurrent()
    {
        OperationTracker t;
        QVERIFY(!t.isCurrent(OperationTracker::kNone));
    }
};

QTEST_GUILESS_MAIN(TstFocusGuard)
#include "tst_focus_guard.moc"
