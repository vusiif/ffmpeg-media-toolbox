#include <QTest>
#include <QElapsedTimer>
#include <QFile>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include "app/AppSettings.h"
#include "repair/UntruncLocator.h"
#include "repair/UntruncProcess.h"

class tst_UntruncProcess : public QObject
{
    Q_OBJECT

private slots:
    void testLocator();
    void testLocatorNonBlockingStartup();
    void testLocatorCustomStubBinary();
    void testPredictFixedPath();
    void testPredictFixedPathGlobCharacters();
    void testStartValidatesMissingFiles();
    void testProgressSignalEmission();
};

void tst_UntruncProcess::testProgressSignalEmission()
{
    UntruncProcess proc;
    QSignalSpy progressSpy(&proc, &UntruncProcess::progressChanged);
    QSignalSpy logSpy(&proc, &UntruncProcess::logMessage);

    // Simulate untrunc output with carriage return progress lines
    QString buffer = QStringLiteral("reading atoms...\r 12.5%  \r 45%  \r 98.2%  \nsaving fixed file\n");
    proc.processOutputBuffer(buffer);

    QCOMPARE(progressSpy.count(), 3);
    QCOMPARE(progressSpy.at(0).at(0).toDouble(), 0.125);
    QCOMPARE(progressSpy.at(1).at(0).toDouble(), 0.45);
    QCOMPARE(progressSpy.at(2).at(0).toDouble(), 0.982);

    QVERIFY(logSpy.count() >= 4);
    QVERIFY(logSpy.at(0).at(0).toString().contains(QStringLiteral("reading atoms...")));
    QVERIFY(logSpy.last().at(0).toString().contains(QStringLiteral("saving fixed file")));
}

void tst_UntruncProcess::testLocatorNonBlockingStartup()
{
    // Instantiation must be fast and waitForScan must return promptly even if untrunc is absent.
    QElapsedTimer timer;
    timer.start();
    UntruncLocator locator;
    const qint64 ctorMs = timer.elapsed();
    QVERIFY(ctorMs < 1000);

    locator.waitForScan(5000);
    QVERIFY(timer.elapsed() < 3000);
}

void tst_UntruncProcess::testLocatorCustomStubBinary()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
#ifdef Q_OS_WIN
    const QString stubPath = tempDir.filePath(QStringLiteral("untrunc.exe"));
#else
    const QString stubPath = tempDir.filePath(QStringLiteral("untrunc"));
#endif
    QFile stub(stubPath);
    QVERIFY(stub.open(QIODevice::WriteOnly));
    stub.write("stub");
    stub.close();
#ifndef Q_OS_WIN
    stub.setPermissions(stub.permissions() | QFileDevice::ExeOwner);
#endif

    QSettings settings(AppSettings::organization(), AppSettings::application());
    const bool hadOldKey = settings.contains(QStringLiteral("tools/untruncPath"));
    const QVariant oldVal = settings.value(QStringLiteral("tools/untruncPath"));

    UntruncLocator locator;
    locator.setCustomPath(stubPath);
    const bool found = locator.isAvailable();
    const QString foundPath = locator.untruncPath();

    // Restore original setting so test never pollutes host state
    if (hadOldKey) {
        settings.setValue(QStringLiteral("tools/untruncPath"), oldVal);
    } else {
        settings.remove(QStringLiteral("tools/untruncPath"));
    }

    QVERIFY(found);
    QVERIFY(!foundPath.isEmpty());
    QVERIFY(foundPath.contains(QStringLiteral("untrunc")));
}

void tst_UntruncProcess::testLocator()
{
    UntruncLocator locator;
    locator.waitForScan(5000);
    if (!locator.isAvailable()) {
        QSKIP("Bundled untrunc executable is not present in this checkout");
    }
    QVERIFY(!locator.untruncPath().isEmpty());
    QVERIFY(locator.untruncPath().contains(QStringLiteral("untrunc")));
}

void tst_UntruncProcess::testPredictFixedPath()
{
    const QString ref = QStringLiteral("C:/test/sample.mp4");
    const QString corrupt = QStringLiteral("C:/test/broken.mp4");

    const QString predicted = UntruncProcess::predictFixedPath(ref, corrupt);
    QVERIFY(!predicted.isEmpty());
    QVERIFY(predicted.contains(QStringLiteral("_fixed")));
}

void tst_UntruncProcess::testPredictFixedPathGlobCharacters()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString ref = tempDir.filePath(QStringLiteral("ref.mp4"));
    const QString corrupt = tempDir.filePath(QStringLiteral("clip[1].mp4"));
    const QString unrelated = tempDir.filePath(QStringLiteral("clip1_fixed.mp4"));
    const QString matching = tempDir.filePath(QStringLiteral("clip[1]_custom_fixed.mp4"));

    for (const QString &p : {unrelated, matching}) {
        QFile f(p);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("data");
        f.close();
    }

    const QString predicted = UntruncProcess::predictFixedPath(ref, corrupt);
    QCOMPARE(predicted, matching);
}

void tst_UntruncProcess::testStartValidatesMissingFiles()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString stubProg = tempDir.filePath(QStringLiteral("untrunc.exe"));
    QFile f(stubProg);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("stub");
    f.close();

    UntruncProcess proc;
    QSignalSpy finishedSpy(&proc, &UntruncProcess::finished);
    QVERIFY(!proc.start(stubProg,
                        tempDir.filePath(QStringLiteral("missing_ref.mp4")),
                        tempDir.filePath(QStringLiteral("missing_corrupt.mp4"))));
    QCOMPARE(finishedSpy.count(), 1);
    QCOMPARE(finishedSpy.first().at(0).toBool(), false);
}

QTEST_MAIN(tst_UntruncProcess)
#include "tst_UntruncProcess.moc"
