#ifndef FONTINFOREADER_H
#define FONTINFOREADER_H

#include <QString>

struct LicenseInfo {
    QString copyright;    // nameID 0: 版权声明
    QString license;      // nameID 12: 许可描述
    int riskLevel;        // 0=未知 1=开源免费 2=个人免费 3=需商业授权
    QString riskLabel() const;
};

class FontInfoReader {
public:
    static float getFontInfo(const QString &filePath);
    static QString getFontFamilyName(const QString &filePath);
    static LicenseInfo getLicenseInfo(const QString &filePath);

private:
    static QString readNameRecord(const QString &filePath, int nameID);
};

#endif // FONTINFOREADER_H
