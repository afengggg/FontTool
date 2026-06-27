#include "mainwindow.h"
#include "ui_MainWindow.h"
#include "FontSearchWorker.h"
#include <QDebug>
#include <QtConcurrent/QtConcurrent>
#include <QPromise>
#include <QStandardItemModel>
#include <QStandardPaths>
#include <QHeaderView>
#include <QTableView>
#include <QMessageBox>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFileInfo>
#include <QDateTime>
#include <QDir>
#include <QProcess>
#include <QTextStream>
#include <QFile>
#include <QTimer>
#include <QClipboard>
#include <QApplication>
#include <QDesktopServices>
#include <QFontDatabase>
#include <QAction>
#include "buttondelegate.h"
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <knownfolders.h>

#ifndef FOLDERID_Fonts
extern const GUID FOLDERID_Fonts =
    { 0xFD228CB7, 0xAE11, 0x4AE3, {0x86, 0x4C, 0x16, 0xF3, 0x91, 0x0A, 0xB8, 0xFE} };
#endif

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);
    setWindowTitle("字体搜索工具");
    resize(900, 650);

    ui->progressBar->setVisible(false);

    // 代理模型：处理类型筛选 + 排序
    m_proxy = new FontFilterProxyModel(this);
    m_proxy->setDynamicSortFilter(true);

    QVBoxLayout *mainLayout = new QVBoxLayout(ui->centralwidget);
    mainLayout->setContentsMargins(6, 6, 6, 6);
    mainLayout->setSpacing(4);

    // ---- 顶行 ----
    QHBoxLayout *topRow = new QHBoxLayout();
    topRow->setSpacing(4);
    topRow->addWidget(ui->label);
    topRow->addWidget(ui->searchLineEdit);

    searchButton = new QPushButton("搜索");
    topRow->addWidget(searchButton);

    refreshButton = new QPushButton("刷新缓存");
    topRow->addWidget(refreshButton);

    typeFilter = new QComboBox();
    typeFilter->addItems({"全部类型", "TTF", "OTF", "TTC"});
    topRow->addWidget(typeFilter);

    cancelButton = new QPushButton("取消");
    cancelButton->setVisible(false);
    topRow->addWidget(cancelButton);

    installAllButton = new QPushButton("执行安装");
    installAllButton->setVisible(false);
    topRow->addWidget(installAllButton);

    topRow->addWidget(ui->progressBar);
    topRow->addStretch();
    mainLayout->addLayout(topRow);

    scanStatusLabel = new QLabel();
    scanStatusLabel->setVisible(false);
    mainLayout->addWidget(scanStatusLabel);

    // ---- 表格 + 预览 ----
    QHBoxLayout *contentRow = new QHBoxLayout();
    contentRow->setSpacing(4);

    ui->tableView->setSortingEnabled(true);
    ui->tableView->setContextMenuPolicy(Qt::CustomContextMenu);
    contentRow->addWidget(ui->tableView, 3);

    QVBoxLayout *previewPanel = new QVBoxLayout();
    QLabel *previewTitle = new QLabel("字体预览");
    previewTitle->setStyleSheet("font-weight: bold; color: #666;");
    previewPanel->addWidget(previewTitle);

    previewLabel = new QLabel("选择一行字体即可预览\n\n"
                              "AaBbCc 0123456789\n"
                              "中文字体预览效果\n"
                              "The quick brown fox\n"
                              "字体搜索工具");
    previewLabel->setAlignment(Qt::AlignCenter);
    previewLabel->setMinimumSize(200, 150);
    previewLabel->setFrameShape(QFrame::StyledPanel);
    previewLabel->setStyleSheet("background: white; padding: 20px;");
    previewLabel->setWordWrap(true);
    previewPanel->addWidget(previewLabel, 1);
    previewPanel->addStretch();

    contentRow->addLayout(previewPanel, 1);
    mainLayout->addLayout(contentRow, 1);

    // ---- 信号 ----
    connect(searchButton, &QPushButton::clicked, this, &MainWindow::on_searchButton_clicked);
    connect(refreshButton, &QPushButton::clicked, this, &MainWindow::on_refreshButton_clicked);
    connect(cancelButton, &QPushButton::clicked, this, &MainWindow::on_cancelButton_clicked);
    connect(installAllButton, &QPushButton::clicked, this, &MainWindow::on_installAllButton_clicked);
    connect(ui->searchLineEdit, &QLineEdit::returnPressed, this, &MainWindow::on_searchButton_clicked);
    connect(typeFilter, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &MainWindow::on_typeFilterChanged);
    connect(ui->tableView, &QTableView::clicked, this, &MainWindow::on_rowSelected);
    connect(ui->tableView, &QTableView::customContextMenuRequested,
            this, &MainWindow::on_tableContextMenu);

    updateCacheStatus();
}

MainWindow::~MainWindow()
{
    if (m_loadedFontId >= 0)
        QFontDatabase::removeApplicationFont(m_loadedFontId);
    cleanupWatcher();
    delete ui;
}

// ========== 辅助 ==========

void MainWindow::cleanupWatcher()
{
    if (watcher) {
        watcher->cancel();
        watcher->waitForFinished();
        watcher->deleteLater();
        watcher = nullptr;
    }
}

void MainWindow::setControlsEnabled(bool enabled)
{
    ui->searchLineEdit->setEnabled(enabled);
    searchButton->setEnabled(enabled);
    refreshButton->setEnabled(enabled);
}

void MainWindow::clearInstallQueue()
{
    m_installQueue.clear();
    installAllButton->setVisible(false);
}

QString MainWindow::systemFontsPath() const
{
    if (m_systemFontsPathCache.isEmpty()) {
        PWSTR fontsDir = nullptr;
        if (SHGetKnownFolderPath(FOLDERID_Fonts, 0, nullptr, &fontsDir) == S_OK) {
            m_systemFontsPathCache = QString::fromWCharArray(fontsDir);
            CoTaskMemFree(fontsDir);
        } else {
            m_systemFontsPathCache = "C:\\Windows\\Fonts";
        }
    }
    return m_systemFontsPathCache;
}

bool MainWindow::isFontInstalled(const QString &fontPath) const
{
    return QFile::exists(QDir(systemFontsPath()).filePath(QFileInfo(fontPath).fileName()));
}

void MainWindow::refreshInstalledStatus()
{
    auto *model = qobject_cast<QStandardItemModel *>(m_proxy->sourceModel());
    if (!model) return;

    QString fontsDir = systemFontsPath();
    for (int row = 0; row < model->rowCount(); row++) {
        QString name = model->item(row, 1)->text();
        if (name == "未找到匹配的字体") continue;

        QString filePath = model->item(row, 2)->text();
        QString fullPath = QDir(filePath).filePath(name);
        bool installed = QFile::exists(QDir(fontsDir).filePath(name));

        auto *statusItem = model->item(row, 6);
        auto *nameItem   = model->item(row, 1);
        if (installed) {
            statusItem->setText("已安装");
            statusItem->setForeground(QBrush(QColor(0, 128, 0)));
            nameItem->setForeground(QBrush(QColor(0, 128, 0)));
        }
    }
}

void MainWindow::showFontPreview(const QString &fontPath)
{
    if (m_loadedFontId >= 0)
        QFontDatabase::removeApplicationFont(m_loadedFontId);

    m_loadedFontId = QFontDatabase::addApplicationFont(fontPath);
    if (m_loadedFontId < 0) {
        previewLabel->setFont(QFont());
        return;
    }

    QStringList families = QFontDatabase::applicationFontFamilies(m_loadedFontId);
    if (!families.isEmpty()) {
        QFont f(families.first(), 16);
        previewLabel->setFont(f);
        previewLabel->setText(
            QString("AaBbCc  0123456789\n"
                    "中文字体预览效果\n"
                    "The quick brown fox jumps\n"
                    "%1\n\n"
                    "字体家族: %2")
                .arg(QFileInfo(fontPath).fileName())
                .arg(families.first()));
    }
}

// ========== 缓存状态 ==========

void MainWindow::updateCacheStatus()
{
    QString cachePath = getCachePath();
    QFileInfo fi(cachePath);
    if (fi.exists()) {
        QFile f(cachePath);
        int count = 0;
        if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            QTextStream in(&f);
            while (!in.atEnd()) {
                if (!in.readLine().trimmed().isEmpty()) count++;
            }
        }
        ui->statusbar->showMessage(
            QString("缓存: %1 个字体 | 更新时间: %2")
                .arg(count)
                .arg(fi.lastModified().toString("yyyy-MM-dd hh:mm")));
    } else {
        ui->statusbar->showMessage("无缓存 — 首次搜索将全盘扫描");
    }
}

// ========== 搜索 ==========

void MainWindow::on_searchButton_clicked()
{
    QString searchText = ui->searchLineEdit->text().trimmed();

    clearInstallQueue();
    QString cachePath = getCachePath();

    if (FontSearchWorker::hasCache(cachePath)) {
        cleanupWatcher();
        watcher = new QFutureWatcher<FontSearchResult>(this);
        connect(watcher, &QFutureWatcher<FontSearchResult>::finished,
                this, &MainWindow::searchFinished);

        auto future = QtConcurrent::run([](QPromise<FontSearchResult> &promise,
                                           const QString &text,
                                           const QString &cache) {
            FontSearchWorker worker;
            promise.addResult(worker.searchFromCache(text, cache));
        }, searchText, cachePath);
        watcher->setFuture(future);
    } else {
        startFullScan(cachePath, searchText);
    }
}

// ========== 全量扫描 ==========

void MainWindow::startFullScan(const QString &cachePath, const QString &searchText)
{
    cleanupWatcher();
    setControlsEnabled(false);

    ui->progressBar->setVisible(true);
    ui->progressBar->setValue(0);
    cancelButton->setVisible(true);
    installAllButton->setVisible(false);
    scanStatusLabel->setText("正在统计目录...");
    scanStatusLabel->setVisible(true);

    watcher = new QFutureWatcher<FontSearchResult>(this);
    connect(watcher, &QFutureWatcher<FontSearchResult>::finished,
            this, &MainWindow::searchFinished);
    connect(watcher, &QFutureWatcher<FontSearchResult>::progressValueChanged,
            this, &MainWindow::updateProgress);
    connect(watcher, &QFutureWatcher<FontSearchResult>::progressRangeChanged,
            this, [this](int min, int max) {
                ui->progressBar->setRange(min, max);
                scanStatusLabel->setText(QString("扫描中... 共 %1 个目录").arg(max));
            });

    auto future = QtConcurrent::run([](QPromise<FontSearchResult> &promise,
                                       const QString &cache,
                                       const QString &text) {
        FontSearchWorker worker;
        FontSearchResult all = worker.buildCache(cache, promise);
        if (promise.isCanceled()) return;

        FontSearchResult filtered;
        filtered.versions = all.versions;
        filtered.familyNames = all.familyNames;
        filtered.licenses = all.licenses;
        for (const QString &font : all.paths) {
            int slash = qMax(font.lastIndexOf('/'), font.lastIndexOf('\\'));
            QString name = (slash >= 0) ? font.mid(slash + 1) : font;
            if (text.isEmpty() ||
                name.contains(text, Qt::CaseInsensitive) ||
                all.familyNames.value(font).contains(text, Qt::CaseInsensitive))
                filtered.paths.append(font);
        }
        promise.addResult(filtered);
    }, cachePath, searchText);
    watcher->setFuture(future);
}

// ========== 取消 ==========

void MainWindow::on_cancelButton_clicked()
{
    if (watcher && watcher->isRunning()) {
        watcher->cancel();
        scanStatusLabel->setText("已取消");
        setControlsEnabled(true);
    }
}

// ========== 刷新 ==========

void MainWindow::on_refreshButton_clicked()
{
    clearInstallQueue();
    QFile::remove(getCachePath());
    updateCacheStatus();
    startFullScan(getCachePath(), ui->searchLineEdit->text().trimmed());
}

// ========== 类型筛选（使用 QSortFilterProxyModel） ==========

void MainWindow::on_typeFilterChanged(int)
{
    applyTypeFilter(typeFilter->currentText());
}

void MainWindow::applyTypeFilter(const QString &filter)
{
    if (filter == "全部类型")
        m_proxy->setTypeFilter("");
    else
        m_proxy->setTypeFilter("." + filter.toLower());
}

// ========== 预览 + 右键菜单 ==========

void MainWindow::on_rowSelected(const QModelIndex &proxyIndex)
{
    QModelIndex srcIdx = m_proxy->mapToSource(proxyIndex);
    auto *model = qobject_cast<QStandardItemModel *>(m_proxy->sourceModel());
    if (!model) return;

    int row = srcIdx.row();
    QString name = model->item(row, 1)->text();
    if (name == "未找到匹配的字体") return;

    QString filePath = model->item(row, 2)->text();
    showFontPreview(QDir(filePath).filePath(name));
}

void MainWindow::on_tableContextMenu(const QPoint &pos)
{
    QModelIndex proxyIndex = ui->tableView->indexAt(pos);
    if (!proxyIndex.isValid()) return;

    QModelIndex srcIdx = m_proxy->mapToSource(proxyIndex);
    auto *model = qobject_cast<QStandardItemModel *>(m_proxy->sourceModel());
    if (!model) return;

    int row = srcIdx.row();
    QString name = model->item(row, 1)->text();
    if (name == "未找到匹配的字体") return;

    QString filePath = model->item(row, 2)->text();
    QString fullPath = QDir(filePath).filePath(name);

    QMenu menu(this);

    QAction *openAction = menu.addAction("打开文件所在位置");
    connect(openAction, &QAction::triggered, this, [fullPath]() {
        QProcess::startDetached("explorer", {"/select,", QDir::toNativeSeparators(fullPath)});
    });

    QAction *copyAction = menu.addAction("复制路径");
    connect(copyAction, &QAction::triggered, this, [fullPath]() {
        QApplication::clipboard()->setText(QDir::toNativeSeparators(fullPath));
    });

    if (isFontInstalled(fullPath)) {
        menu.addAction("已安装")->setEnabled(false);
    } else {
        QAction *installAction = menu.addAction("安装此字体");
        connect(installAction, &QAction::triggered, this, [this, fullPath, name]() {
            if (!m_installQueue.contains(fullPath))
                m_installQueue.append(fullPath);
            installAllButton->setText(QString("执行安装 (%1)").arg(m_installQueue.size()));
            installAllButton->setVisible(true);
            ui->statusbar->showMessage(
                QString("已加入安装队列: %1 (共 %2 个)")
                    .arg(name).arg(m_installQueue.size()), 3000);
            QTimer::singleShot(3000, this, &MainWindow::updateCacheStatus);
        });
    }

    menu.exec(ui->tableView->viewport()->mapToGlobal(pos));
}

// ========== 批量安装 ==========

void MainWindow::on_installAllButton_clicked()
{
    if (m_installQueue.isEmpty()) return;

    QString fontsDir = systemFontsPath();
    QStringList names;
    for (const QString &f : m_installQueue)
        names << QFileInfo(f).fileName();

    auto reply = QMessageBox::question(this, "确认安装",
        QString("将安装 %1 个字体到 %2：\n\n%3\n\n点击确定后将弹出 UAC 授权窗口。")
            .arg(m_installQueue.size())
            .arg(fontsDir)
            .arg(names.join("\n")));
    if (reply != QMessageBox::Yes) return;

    QString batPath = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation))
                          .filePath("everthing_install_fonts.bat");

    QFile bat(batPath);
    if (!bat.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(this, "错误", "无法创建安装脚本");
        return;
    }

    QTextStream out(&bat);
    for (const QString &font : m_installQueue) {
        QFileInfo fi(font);
        QString winFont = font;
        winFont.replace('/', '\\');
        out << "copy /y \"" << winFont << "\" \""
            << QDir::toNativeSeparators(fontsDir) << "\\\"\n";
        out << "REG add \"HKLM\\software\\Microsoft\\Windows NT\\CurrentVersion\\Fonts\""
            << " /v \"" << fi.completeBaseName() << "\""
            << " /t REG_SZ"
            << " /d \"" << fi.fileName() << "\""
            << " /f\n";
    }
    out << "del \"%~f0\"\n";
    bat.close();

    ShellExecuteW(nullptr, L"runas", L"cmd.exe",
                  QString("/c \"" + batPath + "\"").toStdWString().c_str(),
                  nullptr, SW_SHOWNORMAL);

    int count = m_installQueue.size();
    clearInstallQueue();
    ui->statusbar->showMessage(
        QString("已提交 %1 个字体安装 — 5 秒后刷新状态栏").arg(count), 8000);
    QTimer::singleShot(8000, this, &MainWindow::updateCacheStatus);
    // 延迟刷新已安装状态（等待 UAC 完成）
    QTimer::singleShot(15000, this, &MainWindow::refreshInstalledStatus);
}

// ========== 缓存路径 ==========

QString MainWindow::getCachePath()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation))
        .filePath("fontcache.dat");
}

// ========== 搜索完成 ==========

void MainWindow::searchFinished()
{
    ui->progressBar->setVisible(false);
    cancelButton->setVisible(false);
    scanStatusLabel->setVisible(false);
    setControlsEnabled(true);

    FontSearchResult result = watcher->result();

    auto *model = new QStandardItemModel(this);
    model->setHorizontalHeaderLabels({"#", "文件名", "路径", "大小", "修改日期", "版本", "状态", "授权风险", "操作"});

    if (result.paths.isEmpty()) {
        auto *hint = new QStandardItem("未找到匹配的字体");
        hint->setForeground(QBrush(Qt::gray));
        model->appendRow({new QStandardItem(), hint, new QStandardItem(), new QStandardItem(),
                          new QStandardItem(), new QStandardItem(), new QStandardItem(),
                          new QStandardItem(), new QStandardItem()});
    } else {
        int rowNum = 0;
        for (const QString &filePath : result.paths) {
            QFileInfo fi(filePath);

            auto *itemIdx    = new QStandardItem();
            itemIdx->setData(++rowNum, Qt::DisplayRole);
            auto *itemName   = new QStandardItem(fi.fileName());
            auto *itemPath   = new QStandardItem(fi.path());
            auto *itemSize   = new QStandardItem(QString::number(fi.size() / 1024) + " KB");
            auto *itemDate   = new QStandardItem(fi.lastModified().toString("yyyy-MM-dd"));

            float version = result.versions.value(filePath, 0.0f);
            auto *itemVer = new QStandardItem(QString::number(version, 'f', 2));

            bool installed = isFontInstalled(filePath);
            QString family  = result.familyNames.value(filePath);
            LicenseInfo lic = result.licenses.value(filePath);

            auto *itemStatus = new QStandardItem(installed ? "已安装" : "");
            auto *itemRisk   = new QStandardItem();
            auto *itemAction = new QStandardItem();

            // 授权风险：始终基于版权信息，不因已安装而隐藏
            {
                // 检查是否为已知系统厂商预装字体
                QString copyrightLower = lic.copyright.toLower();
                bool isOem = installed && (
                    copyrightLower.contains("microsoft corporation") ||
                    copyrightLower.contains("apple inc") ||
                    copyrightLower.contains("apple computer") ||
                    copyrightLower.contains("google") && copyrightLower.contains("noto"));

                if (isOem) {
                    itemRisk->setText("系统预装");
                    itemRisk->setForeground(QBrush(QColor(100, 100, 100)));
                } else {
                    itemRisk->setText(lic.riskLabel());
                    switch (lic.riskLevel) {
                    case 1: itemRisk->setForeground(QBrush(QColor(0, 128, 0))); break;
                    case 2: itemRisk->setForeground(QBrush(QColor(200, 150, 0))); break;
                    case 3: itemRisk->setBackground(QBrush(QColor(255, 200, 200)));
                             itemRisk->setForeground(QBrush(QColor(180, 0, 0))); break;
                    default: itemRisk->setForeground(QBrush(Qt::gray)); break;
                    }
                }
            }

            // Tooltip（版权 + 许可 + 家族名）
            QStringList tips;
            if (qFuzzyCompare(version, 0.0f))
                tips << "⚠ 无法读取字体版本信息，文件可能已损坏";
            if (!family.isEmpty())
                tips << "家族名: " + family;
            if (!lic.copyright.isEmpty())
                tips << "版权: " + lic.copyright;
            if (!lic.license.isEmpty())
                tips << "许可: " + lic.license;
            itemName->setToolTip(tips.join("\n"));

            // 标红：版本不可读
            if (qFuzzyCompare(version, 0.0f)) {
                QBrush red(Qt::red);
                for (auto *it : {itemIdx, itemName, itemPath, itemSize, itemDate, itemVer, itemStatus, itemRisk, itemAction})
                    it->setBackground(red);
            }

            // 已安装 → 绿色
            if (installed) {
                QBrush green(QColor(0, 128, 0));
                itemStatus->setForeground(green);
                itemName->setForeground(green);
            }

            model->appendRow({itemIdx, itemName, itemPath, itemSize, itemDate, itemVer, itemStatus, itemRisk, itemAction});
        }
    }

    // 通过代理模型连接表格
    m_proxy->setSourceModel(model);
    ui->tableView->setModel(m_proxy);
    ui->tableView->setSelectionMode(QAbstractItemView::SingleSelection);
    ui->tableView->horizontalHeader()->setStretchLastSection(false);
    ui->tableView->setSortingEnabled(true);

    // 恢复类型筛选状态
    applyTypeFilter(typeFilter->currentText());

    ButtonDelegate *delegate = new ButtonDelegate(this);
    connect(delegate, &ButtonDelegate::buttonClicked, this, [this, model](int proxyRow) {
        QModelIndex srcIdx = m_proxy->mapToSource(m_proxy->index(proxyRow, 0));
        int row = srcIdx.row();
        if (model->item(row, 1)->text() == "未找到匹配的字体") return;

        QString fileName = model->item(row, 1)->text();
        QString filePath = model->item(row, 2)->text();
        QString fullPath = QDir(filePath).filePath(fileName);

        if (!m_installQueue.contains(fullPath))
            m_installQueue.append(fullPath);

        installAllButton->setText(QString("执行安装 (%1)").arg(m_installQueue.size()));
        installAllButton->setVisible(true);
        ui->statusbar->showMessage(
            QString("已加入安装队列: %1 (共 %2 个)")
                .arg(fileName).arg(m_installQueue.size()), 3000);
        QTimer::singleShot(3000, this, &MainWindow::updateCacheStatus);
    });

    ui->tableView->setItemDelegateForColumn(8, delegate);
    ui->tableView->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    ui->tableView->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    ui->tableView->setTextElideMode(Qt::ElideRight);
    ui->tableView->resizeColumnsToContents();
    ui->tableView->setColumnWidth(7, 90);
    ui->tableView->setColumnWidth(8, 100);
    ui->tableView->sortByColumn(0, Qt::AscendingOrder);

    updateCacheStatus();
    cleanupWatcher();
}

void MainWindow::updateProgress(int value)
{
    ui->progressBar->setValue(value);
}
