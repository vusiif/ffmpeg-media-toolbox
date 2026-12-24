#include "OutputNaming.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QUuid>

namespace {
bool isPathTaken(const QString &candidate, const QSet<QString> &reserved)
{
    if (QFileInfo::exists(candidate)) {
        return true;
    }
    if (reserved.isEmpty()) {
        return false;
    }
    const QString cleaned = QDir::cleanPath(candidate);
    if (reserved.contains(candidate) || reserved.contains(cleaned)) {
        return true;
    }
#ifdef Q_OS_WIN
    for (const QString &entry : reserved) {
        if (QDir::cleanPath(entry).compare(cleaned, Qt::CaseInsensitive) == 0) {
            return true;
        }
    }
#endif
    return false;
}
} // namespace

QString OutputNaming::build(const QString &inputPath,
                            const QString &templ,
                            const QString &ext,
                            const QString &outputDir,
                            const QString &stamp)
{
    const QFileInfo info(inputPath);
    QString name = templ.trimmed();
    if (name.isEmpty()) {
        name = QStringLiteral("{name}.{format}");
    }

    name.replace(QStringLiteral("{name}"), info.completeBaseName());
    name.replace(QStringLiteral("{format}"), ext);

    QString finalStamp = stamp;
    if (finalStamp.isEmpty()) {
        finalStamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
    }
    const QString suffix = QStringLiteral("-out-") + finalStamp;
    const int dot = name.lastIndexOf(QLatin1Char('.'));
    if (dot > 0) {
        name.insert(dot, suffix);
    } else {
        name.append(suffix);
    }

    // Sanitize generated file name to prevent path traversal outside output directory
    name.replace(QLatin1Char('\\'), QLatin1Char('/'));
    name = QFileInfo(name).fileName();
    name.replace(QLatin1Char('/'), QLatin1Char('_'));
    name.replace(QLatin1Char('\\'), QLatin1Char('_'));
    name.replace(QLatin1Char(':'), QLatin1Char('_'));
    while (name.startsWith(QLatin1String(".."))) {
        name.remove(0, 2);
    }
    name = name.trimmed();
    if (name.isEmpty() || name == QLatin1String(".")) {
        name = QStringLiteral("output.%1").arg(ext.isEmpty() ? QStringLiteral("bin") : ext);
    }

    QString targetPath;
    if (outputDir.isEmpty()) {
        targetPath = QDir(info.absolutePath()).filePath(name);
    } else {
        targetPath = QDir(outputDir).filePath(name);
    }
    return ensureUniquePath(targetPath);
}

QString OutputNaming::ensureUniquePath(const QString &targetPath)
{
    return ensureUniquePath(targetPath, {});
}

QString OutputNaming::ensureUniquePath(const QString &targetPath, const QSet<QString> &reserved)
{
    if (targetPath.isEmpty() || !isPathTaken(targetPath, reserved)) {
        return targetPath;
    }

    const QFileInfo fi(targetPath);
    const QString dir = fi.absolutePath();
    const QString base = fi.completeBaseName();
    const QString ext = fi.suffix();

    int count = 1;
    while (count < 10000) {
        QString candidateName = ext.isEmpty()
            ? QStringLiteral("%1_%2").arg(base).arg(count)
            : QStringLiteral("%1_%2.%3").arg(base).arg(count).arg(ext);
        QString candidate = QDir(dir).filePath(candidateName);
        if (!isPathTaken(candidate, reserved)) {
            return candidate;
        }
        ++count;
    }

    const QString shortId = QUuid::createUuid().toString(QUuid::Id128).left(8);
    const QString fallbackName = ext.isEmpty()
        ? QStringLiteral("%1_%2").arg(base, shortId)
        : QStringLiteral("%1_%2.%3").arg(base, shortId, ext);
    return QDir(dir).filePath(fallbackName);
}
