#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QFutureWatcher>
#include <QPushButton>
#include <QLabel>
#include <QComboBox>
#include <QMenu>
#include <QSortFilterProxyModel>
#include "FontSearchWorker.h"

QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE

// 字体类型筛选代理模型
class FontFilterProxyModel : public QSortFilterProxyModel
{
    Q_OBJECT
public:
    explicit FontFilterProxyModel(QObject *parent = nullptr)
        : QSortFilterProxyModel(parent) {}

    void setTypeFilter(const QString &ext) {
        m_extFilter = ext.toLower();
        invalidateFilter();
    }

protected:
    bool filterAcceptsRow(int row, const QModelIndex &parent) const override {
        QModelIndex idx = sourceModel()->index(row, 0, parent);
        QString name = sourceModel()->data(idx).toString();
        if (name == "未找到匹配的字体") return true;
        if (m_extFilter.isEmpty()) return true;
        return name.toLower().endsWith(m_extFilter);
    }

private:
    QString m_extFilter;
};

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

private slots:
    void on_searchButton_clicked();
    void searchFinished();
    void updateProgress(int value);
    void on_refreshButton_clicked();
    void on_cancelButton_clicked();
    void on_installAllButton_clicked();
    void on_rowSelected(const QModelIndex &index);
    void on_tableContextMenu(const QPoint &pos);
    void on_typeFilterChanged(int index);
    QString getCachePath();

private:
    void startFullScan(const QString &cachePath, const QString &searchText);
    void cleanupWatcher();
    void updateCacheStatus();
    void setControlsEnabled(bool enabled);
    void clearInstallQueue();
    void applyTypeFilter(const QString &filter);
    void refreshInstalledStatus();
    bool isFontInstalled(const QString &fontPath) const;
    QString systemFontsPath() const;
    void showFontPreview(const QString &fontPath);

    Ui::MainWindow *ui;
    QFutureWatcher<FontSearchResult> *watcher = nullptr;
    QPushButton *searchButton = nullptr;
    QPushButton *refreshButton = nullptr;
    QPushButton *cancelButton = nullptr;
    QPushButton *installAllButton = nullptr;
    QComboBox *typeFilter = nullptr;
    QLabel *scanStatusLabel = nullptr;
    QLabel *previewLabel = nullptr;
    FontFilterProxyModel *m_proxy = nullptr;
    QStringList m_installQueue;
    mutable QString m_systemFontsPathCache;
    int m_loadedFontId = -1;
};

#endif // MAINWINDOW_H
