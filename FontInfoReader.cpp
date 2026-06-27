#include "FontInfoReader.h"
#include <QFile>
#include <QDebug>

static inline uint16_t readU16(const unsigned char *p) {
    return (uint16_t(p[0]) << 8) | uint16_t(p[1]);
}
static inline uint32_t readU32(const unsigned char *p) {
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16)
         | (uint32_t(p[2]) << 8)  |  uint32_t(p[3]);
}

// UTF-16BE → native (LE on x86) 转换
static QString fromUtf16BE(const unsigned char *src, int byteLen)
{
    if (byteLen < 2) return {};
    QByteArray le(byteLen, Qt::Uninitialized);
    for (int i = 0; i < byteLen; i += 2) {
        le[i]     = src[i + 1];
        le[i + 1] = src[i];
    }
    return QString::fromUtf16(reinterpret_cast<const char16_t *>(le.constData()), byteLen / 2);
}

// 通过 OpenType 表目录精确定位指定标签的表，返回 nullptr 表示未找到
static const unsigned char *findTable(const char *data, size_t fileSize,
                                      const char tag[4],
                                      uint32_t &tableOffset, uint32_t &tableLength)
{
    if (fileSize < 12) return nullptr;

    uint16_t numTables = readU16(reinterpret_cast<const unsigned char *>(data) + 4);
    const unsigned char *dir = reinterpret_cast<const unsigned char *>(data) + 12;

    for (int i = 0; i < numTables; i++) {
        const unsigned char *entry = dir + i * 16;
        if (entry + 16 > reinterpret_cast<const unsigned char *>(data + fileSize))
            break;

        if (memcmp(entry, tag, 4) == 0) {
            tableOffset = readU32(entry + 8);
            tableLength = readU32(entry + 12);
            if (tableOffset + tableLength <= fileSize)
                return reinterpret_cast<const unsigned char *>(data) + tableOffset;
        }
    }
    return nullptr;
}

float FontInfoReader::getFontInfo(const QString &filePath)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) return 0.0f;
    QByteArray buffer = file.readAll();
    file.close();
    if (buffer.size() < 12) return 0.0f;

    const char *data = buffer.constData();

    uint32_t off, len;
    const unsigned char *table = findTable(data, buffer.size(), "head", off, len);
    if (!table || len < 16 || readU32(table + 12) != 0x5F0F3CF5) return 0.0f;

    return float(readU32(table + 4)) / 65536.0f;
}

// ========== 通用 name 表读取器 ==========

QString FontInfoReader::readNameRecord(const QString &filePath, int nameID)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) return {};
    QByteArray buffer = file.readAll();
    file.close();
    if (buffer.size() < 12) return {};

    const char *data = buffer.constData();

    uint32_t tableOffset, tableLength;
    const unsigned char *table = findTable(data, buffer.size(), "name", tableOffset, tableLength);
    if (!table || tableLength < 6) return {};

    uint16_t count     = readU16(table + 2);
    uint16_t strOffset = readU16(table + 4);

    struct Candidate { QString text; int prio; } best;

    for (int i = 0; i < count && (table + 6 + i * 12 + 12) <= (table + tableLength); i++) {
        const unsigned char *rec = table + 6 + i * 12;
        if (readU16(rec + 6) != nameID) continue;

        uint16_t platformID = readU16(rec);
        uint16_t encodingID = readU16(rec + 2);
        uint16_t languageID = readU16(rec + 4);
        uint16_t length     = readU16(rec + 8);
        uint16_t offset     = readU16(rec + 10);

        const unsigned char *str = table + strOffset + offset;
        if (str + length > reinterpret_cast<const unsigned char *>(data) + buffer.size())
            continue;
        if (length == 0) continue;

        int prio = 0;
        QString text;

        // Windows Unicode BMP (UTF-16BE) — 最高优先级
        if (platformID == 3 && encodingID == 1) {
            text = fromUtf16BE(str, length);
            if (languageID == 0x0804) prio = 30;     // zh-CN
            else if (languageID == 0x0409) prio = 20; // en-US
            else prio = 10;
        }
        // Unicode (UTF-16BE, platform-independent)
        else if (platformID == 0 && (encodingID == 3 || encodingID == 4)) {
            text = fromUtf16BE(str, length);
            prio = 5;
        }
        // Mac Roman — 仅处理 ASCII 范围作为回退
        else if (platformID == 1 && encodingID == 0) {
            QByteArray raw(reinterpret_cast<const char *>(str), length);
            // 检查是否为纯 ASCII（Mac Roman 中 0-127 与 ASCII 一致）
            bool isAscii = true;
            for (int j = 0; j < raw.size(); j++) {
                if (static_cast<unsigned char>(raw[j]) >= 0x80) { isAscii = false; break; }
            }
            if (isAscii) {
                text = QString::fromLatin1(raw);
                prio = 3;
            }
        }
        // Windows Symbol / other — 最低优先级 ASCII 回退
        else if (platformID == 3 && encodingID == 0) {
            text = QString::fromLatin1(QByteArray(reinterpret_cast<const char *>(str), length));
            prio = 1;
        }

        if (prio > best.prio && !text.trimmed().isEmpty()) {
            best.prio = prio;
            best.text = text.trimmed();
        }
    }
    return best.text;
}

QString FontInfoReader::getFontFamilyName(const QString &filePath)
{
    return readNameRecord(filePath, 1);  // nameID 1 = 字体家族名
}

// ========== 版权 / 许可信息 ==========

LicenseInfo FontInfoReader::getLicenseInfo(const QString &filePath)
{
    LicenseInfo info;
    info.copyright = readNameRecord(filePath, 0);   // nameID 0 = 版权声明
    info.license   = readNameRecord(filePath, 12);  // nameID 12 = 许可描述

    QString combined = (info.copyright + " " + info.license).toLower();

    // 归类许可风险等级
    if (combined.contains("open font license") ||
        combined.contains("ofl") ||
        combined.contains("gnu general public") ||
        combined.contains("gpl") ||
        combined.contains("apache") ||
        combined.contains("cc0") ||
        combined.contains("public domain") ||
        combined.contains("mit license")) {
        info.riskLevel = 1;  // 开源 / 免费可商用
    }
    else if (combined.contains("free for personal") ||
             combined.contains("personal use only") ||
             combined.contains("non-commercial") ||
             combined.contains("个人使用") ||
             combined.contains("非商业") ||
             combined.contains("免费商用") ||
             combined.contains("google") && combined.contains("noto")) {
        info.riskLevel = 2;  // 仅个人免费
    }
    else if (combined.contains("all rights reserved") ||
             combined.contains("commercial") ||
             combined.contains("purchase") ||
             combined.contains("license required") ||
             combined.contains("商业授权") ||
             combined.contains("商用须授权") ||
             combined.contains("禁止") ||
             combined.contains("不得")) {
        info.riskLevel = 3;  // 需商业授权
    }
    else {
        info.riskLevel = 0;  // 未知
    }

    return info;
}

QString LicenseInfo::riskLabel() const
{
    switch (riskLevel) {
    case 1: return "开源免费";
    case 2: return "仅限个人";
    case 3: return "需商业授权";
    default: return "未知";
    }
}
