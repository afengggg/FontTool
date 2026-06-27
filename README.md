# 字体搜索工具 (Everthing)

Windows 字体搜索、预览、安装与商用授权检测工具。

## 功能

| 功能 | 说明 |
|------|------|
| 全盘字体扫描 | 自动扫描所有本地驱动器中的 `.ttf` `.otf` `.ttc` 字体文件 |
| 智能缓存 | 首次扫描后构建缓存，后续搜索毫秒级响应 |
| 字体预览 | 点击任意行即可实时渲染字体效果 |
| 家族名搜索 | 同时匹配文件名和字体家族名（如搜"黑体"可找到 `SIMHEI.TTF`） |
| 类型筛选 | 按 TTF / OTF / TTC 分类浏览 |
| 批量安装 | 多选字体后一键安装，只弹一次 UAC |
| 商用授权检测 | 自动读取字体版权声明，标注开源免费 / 仅限个人 / 需商业授权 |
| 右键菜单 | 打开文件位置、复制路径、安装此字体 |
| 已安装标记 | 绿色高亮已安装字体的行，一目了然 |

## 编译

### 依赖

- Qt 6.5+ (Core, Gui, Widgets, Concurrent)
- MinGW-w64 或 MSVC 编译器
- Windows SDK

### 构建

```bash
# 使用 qmake
qmake6 Everthing.pro -spec win32-g++ "CONFIG+=debug"
mingw32-make -j$(nproc)

# 或通过 MSYS2 UCRT64
export PATH=/c/msys64/ucrt64/bin:$PATH
mkdir build && cd build
qmake6 ../../Everthing.pro
mingw32-make -j$(nproc)
```

### 运行时 DLL

编译后将以下 DLL 复制到 exe 同目录（MSYS2 路径）：

| DLL | 来源 |
|-----|------|
| Qt6Core.dll, Qt6Gui.dll, Qt6Widgets.dll | MSYS2 Qt |
| libgcc_s_seh-1.dll, libstdc++-6.dll, libwinpthread-1.dll | MinGW 运行时 |
| libfreetype-6.dll, libharfbuzz-0.dll, libpng16-16.dll, zlib1.dll 等 | Qt 依赖 |
| platforms/qwindows.dll | Qt 平台插件 |

或使用 `windeployqt` 自动部署：
```bash
windeployqt Everthing.exe
```

## 使用说明

### 搜索

1. 在输入框输入字体名称或家族名
2. 回车或点击「搜索」
3. 首次使用会自动全盘扫描并构建缓存（显示进度条）
4. 后续搜索直接从缓存读取，秒级出结果
5. 直接回车（不输入关键词）可浏览全部缓存字体

### 缓存管理

- **自动缓存**：首次扫描后缓存到 `%LOCALAPPDATA%/Everthing/Everthing/fontcache.dat`
- **刷新缓存**：点击「刷新缓存」按钮强制重新全盘扫描（安装新字体后使用）
- 状态栏显示缓存的字体数量和最后更新时间

### 类型筛选

顶行下拉框可选择「全部类型 / TTF / OTF / TTC」进行过滤。

### 字体预览

点击表格中任意字体行，右侧面板实时渲染：
```
AaBbCc  0123456789
中文字体预览效果
The quick brown fox jumps
```
显示字体家族名以便确认字体身份。

### 安装字体

1. 点击行内「安装」按钮 → 字体加入安装队列
2. 可继续添加更多字体
3. 顶行出现「执行安装 (N)」按钮
4. 点击后弹出确认对话框，列出所有待安装字体
5. 确定后弹出单次 UAC 授权窗口即可批量安装
6. 安装完成后约 15 秒自动刷新已安装状态

也可以通过右键菜单快速安装单个字体。

### 查看版权信息

鼠标悬停在字体文件名上，显示完整 Tooltip：
```
家族名: Microsoft YaHei
版权: © 2023 Microsoft Corporation. All Rights Reserved.
许可: You may use this font as permitted by the EULA...
```

### 右键菜单

在搜索结果行上右键可：
- **打开文件所在位置** — 资源管理器定位文件
- **复制路径** — 复制完整路径到剪贴板
- **安装此字体** — 加入安装队列

## 授权风险检测

软件自动解析每个字体文件的 OpenType name 表，读取版权声明和许可描述，归类为四个等级：

| 等级 | 颜色 | 含义 | 典型关键词 |
|------|------|------|-----------|
| 开源免费 | 绿色 | 可自由商用 | SIL Open Font License, GPL, MIT, Apache, CC0 |
| 仅限个人 | 橙色 | 免费使用但不可商用 | Free for personal use, Non-commercial |
| 需商业授权 | 红色 | 商业使用须购买授权 | All Rights Reserved, Commercial license required |
| 未知 | 灰色 | 无版权声明或无法解析 | — |

**系统预装字体**（版权声明含 Microsoft / Apple / Google Noto）标记为灰色「系统预装」，其授权已随操作系统获得。

**注意**：此检测仅根据字体内置版权信息提供参考，不能替代法律建议。商业使用前请核实具体授权条款。

## 项目结构

```
Everthing.pro          — Qt 项目文件
main.cpp               — 入口，设置应用名
mainwindow.h/cpp       — 主窗口，UI 布局，搜索/安装/预览逻辑
FontSearchWorker.h/cpp — 搜索线程，缓存管理，文件系统遍历
FontInfoReader.h/cpp   — 字体文件解析：版本号、家族名、版权信息
buttondelegate.h/cpp   — 表格中的「安装」按钮代理
fontinstall.h/cpp      — 字体安装辅助类
mainwindow.ui          — Qt Designer 界面（布局已由代码接管）
```

## 技术要点

### 字体解析

- 通过 OpenType 表目录精确定位 `head`、`name` 表
- 支持 Windows Unicode (UTF-16BE)、Mac Roman (ASCII)、通用 Unicode 编码
- 版本号读取 16.16 定点数格式
- 家族名读取 nameID=1
- 版权声明读取 nameID=0，许可描述读取 nameID=12
- 正确进行 UTF-16BE → 平台字节序转换

### 搜索性能

- 首次扫描：遍历所有本地驱动器目录，`QDirIterator` 高效遍历
- 后续搜索：从缓存文件加载，内存过滤，<100ms
- 跳过网络驱动器（`GetDriveTypeW` 检测 `DRIVE_REMOTE`）
- 缓存格式（v4）：`路径 \t 版本 \t 家族名 \t 风险等级`

### UI 架构

- `QSortFilterProxyModel` 处理类型筛选和排序
- `ButtonDelegate` 在表格中绘制按钮
- 安装队列机制合并多次安装为单次 UAC 批处理
- QtConcurrent 异步搜索，`QPromise` 报告进度

## License

MIT
