#include "FontInstall.h"
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QDebug>

int FontInstall::install(const QString &filePath)
{
    QFileInfo fi(filePath);
    QString destPath = QDir("C:/Windows/Fonts").filePath(fi.fileName());

    if (!QFile::exists(filePath)) {
        qWarning() << "源文件不存在:" << filePath;
        return -1;
    }

    if (QFile::copy(filePath, destPath)) {
        qWarning() << "字体已复制:" << filePath << "->" << destPath;
        return 1;
    } else {
        qWarning() << "字体复制失败:" << filePath;
        return -1;
    }
}
