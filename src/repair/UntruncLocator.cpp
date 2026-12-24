#include "UntruncLocator.h"

#include "app/AppSettings.h"

#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QPointer>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QtConcurrent>

namespace {
bool isValidUntrunc(const QString &path)
{
    if (path.isEmpty()) return false;
    const QFileInfo info(path);
    return info.exists() && info.isFile() && info.isExecutable();
}
} // namespace

UntruncLocator::UntruncLocator(QObject *parent)
    : QObject(parent)
{
    scanAsync();
}

void UntruncLocator::scanAsync()
{
    const uint64_t gen = ++m_scanGeneration;
    m_scanning = true;

    QPointer<UntruncLocator> self = this;
    (void)QtConcurrent::run([self, gen]() {
        const QString found = findUntruncExecutable();
        if (!self) return;
        QMetaObject::invokeMethod(self, [self, gen, found]() {
            if (!self) return;
            if (gen != self->m_scanGeneration.load()) {
                return;
            }
            const bool newAvailable = !found.isEmpty();
            const bool changed = (newAvailable != self->m_available) || (found != self->m_untruncPath);

            self->m_untruncPath = found;
            self->m_available = newAvailable;
            self->m_scanning = false;

            if (changed) {
                emit self->availabilityChanged(self->m_available);
                emit self->pathChanged(self->m_untruncPath);
            }
            emit self->scanCompleted();
        });
    });
}

bool UntruncLocator::waitForScan(int timeoutMs)
{
    if (!m_scanning) {
        return m_available;
    }

    QEventLoop loop;
    connect(this, &UntruncLocator::scanCompleted, &loop, &QEventLoop::quit);

    QTimer timer;
    timer.setSingleShot(true);
    connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
    timer.start(timeoutMs);

    loop.exec();
    return m_available;
}

QString UntruncLocator::findUntruncExecutable()
{
    QString found;

    // 1. User specified in settings
    QSettings settings(AppSettings::organization(), AppSettings::application());
    const QString custom = settings.value(QStringLiteral("tools/untruncPath")).toString();
    if (isValidUntrunc(custom)) {
        found = QDir::toNativeSeparators(custom);
    }

    const QString appDir = QCoreApplication::applicationDirPath();

    // 2. Application runtime directory subfolders
    if (found.isEmpty()) {
        const QStringList candidates = {
            appDir + QStringLiteral("/untrunc_x64/untrunc.exe"),
            appDir + QStringLiteral("/untrunc.exe"),
            appDir + QStringLiteral("/untrunc/untrunc.exe"),
            // Dev tree relative to build directory
            appDir + QStringLiteral("/../Others/untrunc/untrunc_x64/untrunc.exe"),
            QDir::currentPath() + QStringLiteral("/Others/untrunc/untrunc_x64/untrunc.exe")
        };
        for (const QString &c : candidates) {
            if (isValidUntrunc(c)) {
                found = QDir::toNativeSeparators(QFileInfo(c).canonicalFilePath());
                break;
            }
        }
    }

    // 3. System PATH
    if (found.isEmpty()) {
        const QString pathExe = QStandardPaths::findExecutable(QStringLiteral("untrunc"));
        if (isValidUntrunc(pathExe)) {
            found = QDir::toNativeSeparators(pathExe);
        }
    }

    return found;
}

bool UntruncLocator::scan()
{
    ++m_scanGeneration;
    m_scanning = false;

    const QString found = findUntruncExecutable();
    const bool newAvailable = !found.isEmpty();
    const bool changed = (newAvailable != m_available) || (found != m_untruncPath);

    m_untruncPath = found;
    m_available = newAvailable;

    if (changed) {
        emit availabilityChanged(m_available);
        emit pathChanged(m_untruncPath);
    }
    emit scanCompleted();

    return m_available;
}

bool UntruncLocator::isAvailable() const
{
    return m_available;
}

QString UntruncLocator::untruncPath() const
{
    return m_untruncPath;
}

void UntruncLocator::setCustomPath(const QString &path)
{
    QSettings settings(AppSettings::organization(), AppSettings::application());
    settings.setValue(QStringLiteral("tools/untruncPath"), path);
    scan();
}
