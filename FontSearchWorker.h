#ifndef FONTSEARCHWORKER_H
#define FONTSEARCHWORKER_H

#include <QStringList>
#include <QHash>
#include <QPromise>
#include "FontInfoReader.h"

struct FontSearchResult {
    QStringList paths;
    QHash<QString, float> versions;
    QHash<QString, QString> familyNames;
    QHash<QString, LicenseInfo> licenses;  // path → license info
};

class FontSearchWorker
{
public:
    FontSearchResult searchFromCache(const QString &searchText, const QString &cachePath);
    FontSearchResult buildCache(const QString &cachePath, QPromise<FontSearchResult> &promise);
    static bool hasCache(const QString &cachePath);

private:
    void loadCache(const QString &cachePath);
    void saveCache(const QString &cachePath);
    static bool isNetworkDrive(const QString &rootPath);

    QStringList m_cachedFonts;
    QHash<QString, float> m_versions;
    QHash<QString, QString> m_familyNames;
    QHash<QString, LicenseInfo> m_licenses;
};

#endif // FONTSEARCHWORKER_H
