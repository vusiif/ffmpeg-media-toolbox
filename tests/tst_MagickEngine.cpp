#include <QtTest>

#include <QDir>
#include <QFile>
#include <QSettings>
#include <QTemporaryDir>

#include "magick/MagickCommandBuilder.h"
#include "magick/MagickLocator.h"

class MagickEngineTest : public QObject
{
    Q_OBJECT

private slots:
    void sanitizeInputPathBlocksDangerousPrefixes();
    void sanitizeColorAllowlist();

    void buildConvertFullOptions();
    void buildConvertRejectsUnsafeAndNonJpegExtent();
    void buildMultiSizeIcoFiltersAndSortsSizes();
    void buildImagesToPdfSkipsUnsafeInputs();
    void buildPdfToImagesPlacesDensityBeforeInput();
    void buildEffectsHandlesFiltersAndSafeWatermarks();
    void buildMontageModes();

    void locatorCustomPathPersistsToIni();
    void locatorRejectsInvalidPath();
    void locatorAutoDetectAndReset();
};

namespace {
QString createStubMagick(const QTemporaryDir &dir, const QString &name = QStringLiteral("magick_stub"))
{
#ifdef Q_OS_WIN
    const QString path = dir.filePath(name + QStringLiteral(".bat"));
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return {};
    }
    file.write("@echo off\r\n");
    file.write("if \"%1\"==\"-version\" (\r\n");
    file.write("  echo Version: ImageMagick 7.1.1-40 Q16-HDRI x64\r\n");
    file.write("  exit /b 0\r\n");
    file.write(")\r\n");
    file.write("exit /b 0\r\n");
    file.close();
    return QDir::cleanPath(path);
#else
    const QString path = dir.filePath(name + QStringLiteral(".sh"));
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return {};
    }
    file.write("#!/bin/sh\n");
    file.write("if [ \"$1\" = \"-version\" ]; then\n");
    file.write("  echo 'Version: ImageMagick 7.1.1-40 Q16-HDRI x64'\n");
    file.write("  exit 0\n");
    file.write("fi\n");
    file.write("exit 0\n");
    file.close();
    QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner |
                                    QFileDevice::ReadGroup | QFileDevice::ExeGroup |
                                    QFileDevice::ReadOther | QFileDevice::ExeOther);
    return QDir::cleanPath(path);
#endif
}
} // namespace

void MagickEngineTest::sanitizeInputPathBlocksDangerousPrefixes()
{
    QVERIFY(MagickCommandBuilder::sanitizeInputPath(QString()).isEmpty());
    QVERIFY(MagickCommandBuilder::sanitizeInputPath(QStringLiteral("@/etc/passwd")).isEmpty());
    QVERIFY(MagickCommandBuilder::sanitizeInputPath(QStringLiteral("@secret.txt")).isEmpty());
    QVERIFY(MagickCommandBuilder::sanitizeInputPath(QStringLiteral("-verbose")).isEmpty());
    QVERIFY(MagickCommandBuilder::sanitizeInputPath(QStringLiteral("https://example.com/a.png")).isEmpty());
    QVERIFY(MagickCommandBuilder::sanitizeInputPath(QStringLiteral("http://example.com/a.png")).isEmpty());
    QVERIFY(MagickCommandBuilder::sanitizeInputPath(QStringLiteral("mvg:evil.mvg")).isEmpty());
    QVERIFY(MagickCommandBuilder::sanitizeInputPath(QStringLiteral("ephemeral:tmp.png")).isEmpty());
    QVERIFY(MagickCommandBuilder::sanitizeInputPath(QStringLiteral("label:hello")).isEmpty());
    QVERIFY(MagickCommandBuilder::sanitizeInputPath(QStringLiteral("a\nb.png")).isEmpty());

    const QString winPath = MagickCommandBuilder::sanitizeInputPath(QStringLiteral("C:/images/photo.png"));
    QVERIFY(!winPath.isEmpty());
    QVERIFY(winPath.endsWith(QStringLiteral("images/photo.png")));

    const QString winBackslash = MagickCommandBuilder::sanitizeInputPath(QStringLiteral("C:\\images\\test.jpg"));
    QVERIFY(!winBackslash.isEmpty());
    QVERIFY(winBackslash.endsWith(QStringLiteral("images/test.jpg")));
}

void MagickEngineTest::sanitizeColorAllowlist()
{
    QCOMPARE(MagickCommandBuilder::sanitizeColor(QStringLiteral("white")), QStringLiteral("white"));
    QCOMPARE(MagickCommandBuilder::sanitizeColor(QStringLiteral("none")), QStringLiteral("none"));
    QCOMPARE(MagickCommandBuilder::sanitizeColor(QStringLiteral("#FFF")), QStringLiteral("#FFF"));
    QCOMPARE(MagickCommandBuilder::sanitizeColor(QStringLiteral("#112233")), QStringLiteral("#112233"));
    QCOMPARE(MagickCommandBuilder::sanitizeColor(QStringLiteral("#112233AA")), QStringLiteral("#112233AA"));

    QCOMPARE(MagickCommandBuilder::sanitizeColor(QStringLiteral("red; -write evil")), QStringLiteral("white"));
    QCOMPARE(MagickCommandBuilder::sanitizeColor(QStringLiteral("#12"), QStringLiteral("black")), QStringLiteral("black"));
    QCOMPARE(MagickCommandBuilder::sanitizeColor(QStringLiteral(""), QStringLiteral("black")), QStringLiteral("black"));
    QCOMPARE(MagickCommandBuilder::sanitizeColor(QStringLiteral("rgb(1,2,3)")), QStringLiteral("white"));
}

void MagickEngineTest::buildConvertFullOptions()
{
    MagickConvertOptions opts;
    opts.inputPath = QStringLiteral("C:/in/source.png");
    opts.outputPath = QStringLiteral("C:/out/result.jpg");
    opts.outputFormat = QStringLiteral("jpg");
    opts.cropX = 10;
    opts.cropY = 20;
    opts.cropW = 300;
    opts.cropH = 200;
    opts.resizeW = 150;
    opts.resizeH = 100;
    opts.keepAspect = false;
    opts.rotateDegrees = 90;
    opts.flipH = true;
    opts.flipV = true;
    opts.quality = 85;
    opts.targetSizeKb = 120;
    opts.stripMetadata = true;
    opts.autoTrim = true;
    opts.autoOrient = true;
    opts.backgroundColor = QStringLiteral("#FFFFFF");

    const QStringList args = MagickCommandBuilder::buildConvert(opts);
    QVERIFY(!args.isEmpty());
    QCOMPARE(args.first(), QStringLiteral("-monitor"));
    QVERIFY(args.contains(QStringLiteral("-auto-orient")));
    QVERIFY(args.contains(QStringLiteral("-fuzz")));
    QVERIFY(args.contains(QStringLiteral("-trim")));
    QVERIFY(args.contains(QStringLiteral("300x200+10+20")));
    QVERIFY(args.contains(QStringLiteral("-filter")));
    QVERIFY(args.contains(QStringLiteral("Lanczos")));
    QVERIFY(args.contains(QStringLiteral("150x100!")));
    QVERIFY(args.contains(QStringLiteral("-rotate")));
    QVERIFY(args.contains(QStringLiteral("90")));
    QVERIFY(args.contains(QStringLiteral("-flop")));
    QVERIFY(args.contains(QStringLiteral("-flip")));
    QVERIFY(args.contains(QStringLiteral("-background")));
    QVERIFY(args.contains(QStringLiteral("#FFFFFF")));
    QVERIFY(args.contains(QStringLiteral("-alpha")));
    QVERIFY(args.contains(QStringLiteral("remove")));
    QVERIFY(args.contains(QStringLiteral("off")));
    QVERIFY(args.contains(QStringLiteral("-strip")));
    QVERIFY(args.contains(QStringLiteral("-quality")));
    QVERIFY(args.contains(QStringLiteral("85")));
    QVERIFY(args.contains(QStringLiteral("jpeg:extent=120kb")));
    QVERIFY(args.last().endsWith(QStringLiteral("result.jpg")));
}

void MagickEngineTest::buildConvertRejectsUnsafeAndNonJpegExtent()
{
    MagickConvertOptions bad;
    bad.inputPath = QStringLiteral("mvg:exploit.mvg");
    bad.outputPath = QStringLiteral("C:/out/result.png");
    QVERIFY(MagickCommandBuilder::buildConvert(bad).isEmpty());

    MagickConvertOptions pngOpts;
    pngOpts.inputPath = QStringLiteral("C:/in/a.png");
    pngOpts.outputPath = QStringLiteral("C:/out/b.png");
    pngOpts.outputFormat = QStringLiteral("png");
    pngOpts.targetSizeKb = 100;
    pngOpts.backgroundColor = QStringLiteral("white");
    const QStringList args = MagickCommandBuilder::buildConvert(pngOpts);
    QVERIFY(!args.isEmpty());
    QVERIFY(!args.contains(QStringLiteral("jpeg:extent=100kb")));
    QVERIFY(!args.contains(QStringLiteral("-alpha")));
}

void MagickEngineTest::buildMultiSizeIcoFiltersAndSortsSizes()
{
    MagickIconOptions opts;
    opts.inputPath = QStringLiteral("C:/in/logo.png");
    opts.outputPath = QStringLiteral("C:/out/app.ico");
    opts.sizes = {48, 8, 256, 512, 16, 48, 128};
    opts.autoTrim = true;

    const QStringList args = MagickCommandBuilder::buildMultiSizeIco(opts);
    QVERIFY(!args.isEmpty());
    QVERIFY(args.contains(QStringLiteral("-background")));
    QVERIFY(args.contains(QStringLiteral("none")));
    QVERIFY(args.contains(QStringLiteral("-trim")));
    QVERIFY(args.contains(QStringLiteral("-gravity")));
    QVERIFY(args.contains(QStringLiteral("center")));
    QVERIFY(args.contains(QStringLiteral("-resize")));
    QVERIFY(args.contains(QStringLiteral("256x256")));
    QVERIFY(args.contains(QStringLiteral("-extent")));
    QVERIFY(args.contains(QStringLiteral("icon:auto-resize=256,128,48,16")));
    QVERIFY(args.last().endsWith(QStringLiteral("app.ico")));
}

void MagickEngineTest::buildImagesToPdfSkipsUnsafeInputs()
{
    MagickImagesToPdfOptions opts;
    opts.inputPaths = {
        QStringLiteral("@evil.txt"),
        QStringLiteral("C:/in/page1.png"),
        QStringLiteral("https://evil.test/x.png"),
        QStringLiteral("C:/in/page2.jpg")
    };
    opts.outputPath = QStringLiteral("C:/out/doc.pdf");
    opts.dpi = 200;
    opts.quality = 88;

    const QStringList args = MagickCommandBuilder::buildImagesToPdf(opts);
    QVERIFY(!args.isEmpty());
    QCOMPARE(args.first(), QStringLiteral("-monitor"));
    QVERIFY(!args.join(QLatin1Char(' ')).contains(QStringLiteral("@evil.txt")));
    QVERIFY(!args.join(QLatin1Char(' ')).contains(QStringLiteral("https://")));
    QVERIFY(args.contains(QStringLiteral("-auto-orient")));
    QVERIFY(args.contains(QStringLiteral("-density")));
    QVERIFY(args.contains(QStringLiteral("200")));
    QVERIFY(args.contains(QStringLiteral("88")));
    QVERIFY(args.last().endsWith(QStringLiteral("doc.pdf")));

    opts.inputPaths = {QStringLiteral("@evil.txt"), QStringLiteral("label:x")};
    QVERIFY(MagickCommandBuilder::buildImagesToPdf(opts).isEmpty());
}

void MagickEngineTest::buildPdfToImagesPlacesDensityBeforeInput()
{
    MagickPdfToImagesOptions opts;
    opts.inputPdfPath = QStringLiteral("C:/in/slides.pdf");
    opts.outputPattern = QStringLiteral("C:/out/page_%03d.png");
    opts.dpi = 300;
    opts.quality = 95;

    const QStringList args = MagickCommandBuilder::buildPdfToImages(opts);
    QVERIFY(!args.isEmpty());
    const int densityIdx = args.indexOf(QStringLiteral("-density"));
    int inputIdx = -1;
    for (int i = 0; i < args.size(); ++i) {
        if (args.at(i).endsWith(QStringLiteral("slides.pdf"))) {
            inputIdx = i;
            break;
        }
    }
    QVERIFY(densityIdx >= 0);
    QVERIFY(inputIdx > densityIdx + 1);
    QCOMPARE(args.at(densityIdx + 1), QStringLiteral("300"));
    QVERIFY(args.contains(QStringLiteral("-quality")));
    QVERIFY(args.contains(QStringLiteral("95")));
    QVERIFY(args.last().endsWith(QStringLiteral("page_%03d.png")));
}

void MagickEngineTest::buildEffectsHandlesFiltersAndSafeWatermarks()
{
    MagickEffectsOptions opts;
    opts.inputPath = QStringLiteral("C:/in/photo.png");
    opts.outputPath = QStringLiteral("C:/out/effect.png");
    opts.brightness = 120;
    opts.saturation = 80;
    opts.grayscale = true;
    opts.autoLevel = true;
    opts.sharpenSigma = 1.5;
    opts.roundedRadius = 24;
    opts.borderWidth = 8;
    opts.borderColor = QStringLiteral("invalid;color");
    opts.watermarkImagePath = QStringLiteral("C:/in/wm.png");
    opts.watermarkText = QStringLiteral("@C:/secret.txt %[filename:base]");
    opts.watermarkPosition = QStringLiteral("top-left");
    opts.watermarkOpacity = 60;
    opts.quality = 90;

    const QStringList args = MagickCommandBuilder::buildEffects(opts);
    QVERIFY(!args.isEmpty());
    QVERIFY(args.contains(QStringLiteral("-modulate")));
    QVERIFY(args.contains(QStringLiteral("120,80,100")));
    QVERIFY(args.contains(QStringLiteral("-colorspace")));
    QVERIFY(args.contains(QStringLiteral("Gray")));
    QVERIFY(args.contains(QStringLiteral("-auto-level")));
    QVERIFY(args.contains(QStringLiteral("-unsharp")));
    QVERIFY(args.contains(QStringLiteral("0x1.50")));
    QVERIFY(args.contains(QStringLiteral("CopyOpacity")));
    QVERIFY(args.contains(QStringLiteral("-bordercolor")));
    QVERIFY(args.contains(QStringLiteral("white"))); // sanitized fallback
    QVERIFY(args.contains(QStringLiteral("dissolve")));
    QVERIFY(args.contains(QStringLiteral("compose:args=60")));
    QVERIFY(args.contains(QStringLiteral("NorthWest")));

    const int annotateIdx = args.indexOf(QStringLiteral("-annotate"));
    QVERIFY(annotateIdx >= 0 && annotateIdx + 2 < args.size());
    const QString textArg = args.at(annotateIdx + 2);
    QVERIFY(!textArg.startsWith(QLatin1Char('@')));
    QVERIFY(textArg.contains(QStringLiteral("%%[filename:base]")));
}

void MagickEngineTest::buildMontageModes()
{
    MagickMontageOptions opts;
    opts.inputPaths = {
        QStringLiteral("C:/in/1.png"),
        QStringLiteral("C:/in/2.png"),
        QStringLiteral("C:/in/3.png")
    };
    opts.outputPath = QStringLiteral("C:/out/joined.png");
    opts.spacing = 10;
    opts.padding = 4;
    opts.backgroundColor = QStringLiteral("#202020");
    opts.quality = 90;

    opts.mode = QStringLiteral("horizontal");
    QStringList args = MagickCommandBuilder::buildMontage(opts);
    QVERIFY(!args.isEmpty());
    QCOMPARE(args.first(), QStringLiteral("montage"));
    QVERIFY(args.contains(QStringLiteral("3x1")));
    QVERIFY(args.contains(QStringLiteral("+10+10")));
    QVERIFY(args.contains(QStringLiteral("#202020")));
    QVERIFY(args.contains(QStringLiteral("-border")));
    QVERIFY(args.contains(QStringLiteral("4")));

    opts.mode = QStringLiteral("vertical");
    args = MagickCommandBuilder::buildMontage(opts);
    QVERIFY(args.contains(QStringLiteral("1x3")));

    opts.mode = QStringLiteral("grid");
    opts.columns = 2;
    args = MagickCommandBuilder::buildMontage(opts);
    QVERIFY(args.contains(QStringLiteral("2x")));
}

void MagickEngineTest::locatorCustomPathPersistsToIni()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString iniPath = dir.filePath(QStringLiteral("settings.ini"));
    const QString stub = createStubMagick(dir);
    QVERIFY(!stub.isEmpty());

    {
        MagickLocator locator(iniPath);
        QSignalSpy spy(&locator, &MagickLocator::pathsChanged);
        locator.setCustomPath(stub);
        QVERIFY(locator.isValid());
        QCOMPARE(QDir::cleanPath(locator.magickPath()), stub);
        QVERIFY(locator.magickVersion().contains(QStringLiteral("ImageMagick")));
        QVERIFY(spy.count() >= 1);
    }

    QSettings verify(iniPath, QSettings::IniFormat);
    QCOMPARE(verify.value(QStringLiteral("magick/customPath")).toBool(), true);
    QCOMPARE(QDir::cleanPath(verify.value(QStringLiteral("magick/path")).toString()), stub);

    MagickLocator reloaded(iniPath);
    QVERIFY(reloaded.isValid());
    QCOMPARE(QDir::cleanPath(reloaded.magickPath()), stub);
    QVERIFY(reloaded.magickVersion().contains(QStringLiteral("ImageMagick")));
}

void MagickEngineTest::locatorRejectsInvalidPath()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString iniPath = dir.filePath(QStringLiteral("settings.ini"));
    const QString stub = createStubMagick(dir);
    QVERIFY(!stub.isEmpty());

    MagickLocator locator(iniPath);
    locator.setCustomPath(stub);
    QVERIFY(locator.isValid());

    locator.setCustomPath(dir.filePath(QStringLiteral("missing_magick.exe")));
    QVERIFY(!locator.isValid());
    QVERIFY(locator.magickPath().isEmpty());
}

void MagickEngineTest::locatorAutoDetectAndReset()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString iniPath = dir.filePath(QStringLiteral("settings.ini"));

    MagickLocator locator(iniPath);
    locator.resetToAutoDetect();
    // Detection result depends on host environment; simply verify state consistency.
    QCOMPARE(locator.isValid(), !locator.magickPath().isEmpty());
    QVERIFY(locator.waitForDetection(500) == locator.isValid());
}

QTEST_GUILESS_MAIN(MagickEngineTest)
#include "tst_MagickEngine.moc"
