#include "FontSearchWorker.h"
#include <QDebug>
#include <QDirIterator>
#include <QFile>
#include <QTextStream>
#include <QFileInfo>
#include <windows.h>

bool FontSearchWorker::hasCache(const QString &cachePath)
{
    return QFile::exists(cachePath);
}

void FontSearchWorker::loadCache(const QString &cachePath)
{
    m_cachedFonts.clear();
    m_versions.clear();
    m_familyNames.clear();
    m_licenses.clear();

    QFile file(cachePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return;

    QTextStream in(&file);
    while (!in.atEnd()) {
        QString line = in.readLine().trimmed();
        if (line.isEmpty()) continue;

        QStringList parts = line.split('\t');
        if (parts.size() >= 2) {
            QString path = parts[0];
            m_cachedFonts.append(path);
            m_versions.insert(path, parts[1].toFloat());
            if (parts.size() >= 3)
                m_familyNames.insert(path, parts[2]);
            if (parts.size() >= 4) {
                LicenseInfo lic;
                lic.riskLevel = parts[3].toInt();
                m_licenses.insert(path, lic);
            }
        }
    }
}

void FontSearchWorker::saveCache(const QString &cachePath)
{
    QDir().mkpath(QFileInfo(cachePath).absolutePath());

    QFile file(cachePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) return;

    QTextStream out(&file);
    for (const QString &path : m_cachedFonts) {
        out << path << "\t"
            << QString::number(m_versions.value(path, 0.0f), 'f', 4) << "\t"
            << m_familyNames.value(path) << "\t"
            << m_licenses.value(path).riskLevel << "\n";
    }
}

bool FontSearchWorker::isNetworkDrive(const QString &rootPath)
{
    QString root = QDir::toNativeSeparators(rootPath);
    if (root.endsWith('\\')) root.chop(1);
    return GetDriveTypeW(reinterpret_cast<LPCWSTR>(root.utf16())) == DRIVE_REMOTE;
}

FontSearchResult FontSearchWorker::searchFromCache(const QString &searchText, const QString &cachePath)
{
    if (m_cachedFonts.isEmpty())
        loadCache(cachePath);

    FontSearchResult result;
    result.versions = m_versions;
    result.familyNames = m_familyNames;
    result.licenses = m_licenses;

    if (searchText.isEmpty()) {
        result.paths = m_cachedFonts;
    } else {
        for (const QString &fontPath : m_cachedFonts) {
            int slash = qMax(fontPath.lastIndexOf('/'), fontPath.lastIndexOf('\\'));
            QString fileName = (slash >= 0) ? fontPath.mid(slash + 1) : fontPath;
            if (fileName.contains(searchText, Qt::CaseInsensitive) ||
                m_familyNames.value(fontPath).contains(searchText, Qt::CaseInsensitive))
                result.paths.append(fontPath);
        }
    }

    return result;
}

FontSearchResult FontSearchWorker::buildCache(const QString &cachePath,
                                              QPromise<FontSearchResult> &promise)
{
    m_cachedFonts.clear();
    m_versions.clear();
    m_familyNames.clear();
    m_licenses.clear();

    QFileInfoList drives = QDir::drives();

    QList<QFileInfo> localDrives;
    for (const QFileInfo &drive : drives) {
        if (!isNetworkDrive(drive.absoluteFilePath()))
            localDrives.append(drive);
    }

    int totalDirs = 0;
    for (const QFileInfo &drive : localDrives) {
        QDirIterator it(drive.absoluteFilePath(), QDir::AllDirs | QDir::NoDotAndDotDot,
                        QDirIterator::Subdirectories);
        while (it.hasNext()) { it.next(); totalDirs++; if (promise.isCanceled()) return {}; }
    }

    if (totalDirs == 0) totalDirs = 1;
    promise.setProgressRange(0, totalDirs);

    int processed = 0;
    for (const QFileInfo &drive : localDrives) {
        QDirIterator dirIt(drive.absoluteFilePath(), QDir::AllDirs | QDir::NoDotAndDotDot,
                           QDirIterator::Subdirectories);

        while (dirIt.hasNext()) {
            dirIt.next();
            processed++;
            if (promise.isCanceled()) return {};
            if (processed % 100 == 0) promise.setProgressValue(processed);

            QDir currentDir(dirIt.filePath());
            QStringList fontFiles = currentDir.entryList(
                {"*.ttf", "*.otf", "*.ttc"}, QDir::Files | QDir::NoSymLinks);

            for (const QString &fontFile : fontFiles) {
                QString fullPath = currentDir.filePath(fontFile);
                m_cachedFonts.append(fullPath);
                m_versions.insert(fullPath, FontInfoReader::getFontInfo(fullPath));
                m_familyNames.insert(fullPath, FontInfoReader::getFontFamilyName(fullPath));
                m_licenses.insert(fullPath, FontInfoReader::getLicenseInfo(fullPath));
            }
        }
    }

    promise.setProgressValue(totalDirs);
    saveCache(cachePath);

    FontSearchResult result;
    result.paths = m_cachedFonts;
    result.versions = m_versions;
    result.familyNames = m_familyNames;
    result.licenses = m_licenses;
    return result;
}
