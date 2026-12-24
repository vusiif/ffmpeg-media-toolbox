#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>

#include "output/OutputNaming.h"

namespace {
const QString kStamp = QStringLiteral("20260102-030405");
} // namespace

class OutputNamingTest : public QObject
{
    Q_OBJECT

private slots:
    void emptyTemplateUsesDefault();
    void explicitTokensAreReplaced();
    void repeatedTokensAreAllReplaced();
    void multiDotBaseNameIsKept();
    void customOutputDirectoryIsUsed();
    void blankTemplateFallsBackToDefault();
    void nameWithoutExtensionGetsSuffixAtEnd();
    void stampIsUnconditional();
    void defaultStampIsGenerated();
    void ensureUniquePathReturnsSameWhenFileDoesNotExist();
    void ensureUniquePathAppendsIndexWhenFileExists();
    void ensureUniquePathRespectsReservedSet();
    void pathTraversalIsNeutralized();
};

void OutputNamingTest::emptyTemplateUsesDefault()
{
    QCOMPARE(OutputNaming::build(QStringLiteral("C:/media/clip.mkv"), QString(),
                                 QStringLiteral("mp4"), QString(), kStamp),
             QStringLiteral("C:/media/clip-out-20260102-030405.mp4"));
}

void OutputNamingTest::explicitTokensAreReplaced()
{
    QCOMPARE(OutputNaming::build(QStringLiteral("C:/media/clip.mkv"),
                                 QStringLiteral("{name}.{format}"),
                                 QStringLiteral("mp4"), QString(), kStamp),
             QStringLiteral("C:/media/clip-out-20260102-030405.mp4"));
    QCOMPARE(OutputNaming::build(QStringLiteral("C:/media/clip.mkv"),
                                 QStringLiteral("{name}_{format}.{format}"),
                                 QStringLiteral("gif"), QString(), kStamp),
             QStringLiteral("C:/media/clip_gif-out-20260102-030405.gif"));
}

void OutputNamingTest::repeatedTokensAreAllReplaced()
{
    QCOMPARE(OutputNaming::build(QStringLiteral("C:/media/clip.mkv"),
                                 QStringLiteral("{name}-{name}.{format}"),
                                 QStringLiteral("mp4"), QString(), kStamp),
             QStringLiteral("C:/media/clip-clip-out-20260102-030405.mp4"));
}

void OutputNamingTest::multiDotBaseNameIsKept()
{
    QCOMPARE(OutputNaming::build(QStringLiteral("C:/media/a.b.mkv"), QString(),
                                 QStringLiteral("mp4"), QString(), kStamp),
             QStringLiteral("C:/media/a.b-out-20260102-030405.mp4"));
}

void OutputNamingTest::customOutputDirectoryIsUsed()
{
    QCOMPARE(OutputNaming::build(QStringLiteral("C:/media/clip.mkv"), QString(),
                                 QStringLiteral("mp4"), QStringLiteral("D:/out"), kStamp),
             QStringLiteral("D:/out/clip-out-20260102-030405.mp4"));
}

void OutputNamingTest::blankTemplateFallsBackToDefault()
{
    QCOMPARE(OutputNaming::build(QStringLiteral("C:/media/clip.mkv"),
                                 QStringLiteral("   "),
                                 QStringLiteral("mp4"), QString(), kStamp),
             QStringLiteral("C:/media/clip-out-20260102-030405.mp4"));
}

void OutputNamingTest::nameWithoutExtensionGetsSuffixAtEnd()
{
    QCOMPARE(OutputNaming::build(QStringLiteral("C:/media/clip.mkv"),
                                 QStringLiteral("{name}"),
                                 QStringLiteral("mp4"), QString(), kStamp),
             QStringLiteral("C:/media/clip-out-20260102-030405"));
}

void OutputNamingTest::stampIsUnconditional()
{
    // Even when the container changes and no overwrite is possible, the stamp
    // is applied so re-runs with different parameters never clobber each other.
    const QString path = OutputNaming::build(QStringLiteral("C:/media/clip.mp4"), QString(),
                                             QStringLiteral("mkv"), QString(), kStamp);
    QCOMPARE(path, QStringLiteral("C:/media/clip-out-20260102-030405.mkv"));
}

void OutputNamingTest::defaultStampIsGenerated()
{
    const QString path = OutputNaming::build(QStringLiteral("C:/media/clip.mkv"), QString(),
                                             QStringLiteral("mp4"));
    const QRegularExpression re(
        QStringLiteral("^C:/media/clip-out-\\d{8}-\\d{6}\\.mp4$"));
    const QRegularExpressionMatch match = re.match(path);
    QVERIFY2(match.hasMatch(), qPrintable(path));
}

void OutputNamingTest::ensureUniquePathReturnsSameWhenFileDoesNotExist()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString nonExistent = tempDir.filePath(QStringLiteral("unique_nonexistent_xyz123.mp4"));
    QCOMPARE(OutputNaming::ensureUniquePath(nonExistent), nonExistent);
}

void OutputNamingTest::ensureUniquePathAppendsIndexWhenFileExists()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString base = tempDir.filePath(QStringLiteral("collision_test.mp4"));
    QFile f1(base);
    QVERIFY(f1.open(QIODevice::WriteOnly));
    f1.write("test1");
    f1.close();

    const QString unique1 = OutputNaming::ensureUniquePath(base);
    QCOMPARE(unique1, tempDir.filePath(QStringLiteral("collision_test_1.mp4")));

    QFile f2(unique1);
    QVERIFY(f2.open(QIODevice::WriteOnly));
    f2.write("test2");
    f2.close();

    const QString unique2 = OutputNaming::ensureUniquePath(base);
    QCOMPARE(unique2, tempDir.filePath(QStringLiteral("collision_test_2.mp4")));
}

void OutputNamingTest::ensureUniquePathRespectsReservedSet()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString base = tempDir.filePath(QStringLiteral("batch_clip.mp4"));
    QSet<QString> reserved;
    reserved.insert(base);

    const QString unique1 = OutputNaming::ensureUniquePath(base, reserved);
    QCOMPARE(unique1, tempDir.filePath(QStringLiteral("batch_clip_1.mp4")));

    reserved.insert(unique1);
    const QString unique2 = OutputNaming::ensureUniquePath(base, reserved);
    QCOMPARE(unique2, tempDir.filePath(QStringLiteral("batch_clip_2.mp4")));
}

void OutputNamingTest::pathTraversalIsNeutralized()
{
    // Directory traversal sequences in template must not escape output directory
    const QString result1 = OutputNaming::build(QStringLiteral("C:/media/clip.mkv"),
                                                QStringLiteral("../../etc/passwd.{format}"),
                                                QStringLiteral("mp4"),
                                                QStringLiteral("D:/safe_out"),
                                                kStamp);
    QCOMPARE(result1, QStringLiteral("D:/safe_out/passwd-out-20260102-030405.mp4"));

    // Directory traversal sequences in input file path must also stay within output directory
    const QString result2 = OutputNaming::build(QStringLiteral("C:/media/../../traversal.mkv"),
                                                QString(),
                                                QStringLiteral("mp4"),
                                                QStringLiteral("D:/safe_out"),
                                                kStamp);
    QCOMPARE(result2, QStringLiteral("D:/safe_out/traversal-out-20260102-030405.mp4"));
}

QTEST_GUILESS_MAIN(OutputNamingTest)
#include "tst_OutputNaming.moc"
