# MarkReader

[![Platform](https://img.shields.io/badge/Platform-Windows%2010%20%2F%2011%20(x64)-0969DA)](#)
[![Tech](https://img.shields.io/badge/Stack-C%2B%2B20%20%7C%20Win32%20%7C%20Direct2D%20%7C%20DirectWrite-1A7F37)](#)
[![License](https://img.shields.io/badge/License-MIT-blue)](LICENSE)

专注纯阅读体验的极简原生 Windows Markdown 阅读器。  

拒绝 Electron / WebView 浏览器套壳，基于 **C++20 + Win32 + Direct3D 11 + Direct2D 1.3 / DirectWrite + WIC** 从零构建。

> **开发声明**：本项目的初始实现由 **Gemini 4 Hydrogen** 编写与构建验证。感谢 [@lvdousha26](https://github.com/lvdousha26) 为 v1.2.1 贡献文末目录高亮修复、表格与搜索性能优化、旧编码识别，以及为 v1.2.2 贡献目录自动跟随。

<img width="2560" height="1516" alt="image" src="https://github.com/user-attachments/assets/5f63a50f-6b6d-4ac4-939a-c25833a943e5" />

---

## 核心亮点

- **专注阅读**：纯粹的阅读器定位——不追求成为重型编辑器，默认无工具面板干扰，仅在顶栏保留点击即用的应急源码微调入口。
- **超低延迟**：Windows 实测从进程冷启动到首屏窗口完整呈现仅约 **67 ms**。
- **超低占用**：单进程原生桌面应用，实测完整加载资源后内存占用仅约 **65.8 MB**，静态阅读期间 CPU 占用 **0%**。
- **超小安装包**：主程序仅约 **3.61 MB**（`3,785,728` 字节），独立安装包仅约 **3.84 MB**（`4,023,808` 字节），开箱即用。

---

## 阅读功能一览

- **完整的 LaTeX 数学公式支持**
  - 内置 [MicroTeX](https://github.com/NanoMichael/MicroTeX) 排版引擎与 Computer Modern 矢量字体，无需安装外部 TeX 发行版。
  - 支持行内公式（`$...$` 与 `\(...\)`，兼容紧邻中英文与数字排版如 `第$k$个` 且不额外留白，长公式可在顶层关系/运算符处自动折行，成对的 `\begin{…}` / `\end{…}` 保持为一个整体）与居中块级公式（`$$...$$`、`\[...\]` 及 ```` ```math ````）。
  - 侧栏大纲也会渲染标题中的行内公式，公式颜色随标题层级、选中状态和主题变化。
  - 结合 `IDWriteFontFace::GetGlyphRunOutline` 优化数学符号字重，悬停块级公式即可一键复制 LaTeX 源码。
- **现代表格与代码块**
  - 智能列宽分配与单元格边界裁剪；遇到过宽多列表格时不再硬压缩，自动启用平滑横向滚动条与 `Shift + 滚轮` / 触控板横滑浏览。
  - 支持多语言语法高亮代码块、圆角行内代码徽章、横向滚动条以及右上角一键复制按钮。
- **浏览器级浏览交互**
  - 滚动正文时，侧栏只滚动到足以露出当前章节的位置；手动滚动侧栏后，直到切换章节才会恢复跟随。
  - 正文保留源码中的单个换行，使用普通段内行距；留空行时仍按段落排版。
  - 列表项的续行要缩进到与该项正文对齐（例如 `- 项目` 后缩进两个空格）；缩进不足的正文不归入该项，无需额外留空行。
  - 支持**鼠标中键快捷滚动**：正文区域中键激活上下无级平滑滚动（`▲ • ▼`），在过宽表格/代码块上中键激活左右横向滚动（`◄ • ►`），支持轻点锁定或按住拖放。
  - 支持跨段落/表格/代码块的划词文本选取复制、内部章节与相对 `.md` 文件跳转、长文档侧栏分界线流畅调宽、文档内搜索（原生 Direct2D 输入框 + 完整 Windows 中文 IME 输入法跟随）。
- **图片、主题与缩放**
  - 通过 WIC 支持 PNG / JPEG / GIF / WebP / BMP，通过 Direct2D 原生渲染 SVG 矢量图（含 `<text>` 标注），支持本地相对路径与远程图片异步缓存，点击图片可灯箱放大预览。
  - 支持 `50% – 250%` 字号缩放以及 **亮色 (Light)**、**暗色 (Dark)**、**护眼 (Sepia)** 三套主题，支持外部文件保存自动热重载。
- **轻量应急源码微调**
  - 本软件初衷始终是轻量纯净的 **Markdown 阅读器**，不会膨胀为功能繁杂的编辑器；仅在需要临时修改几个字或公式时，点击顶栏 **编辑**（或按 `Ctrl + E`）即可原地切换为源码视图。
  - 仅包含最克制的基础能力：行号显示、Markdown 与嵌入代码块语法高亮、中文 IME 输入法跟随、撤销 / 重做（`Ctrl + Z` / `Ctrl + Y`）与保存文件；切换与返回阅读模式时内容位置自动锚定对齐，点击 **完成** 即自动保存并切回渲染阅读视图。

---

## 下载安装

前往本仓库的 [Releases](https://github.com/cxm1024/MarkReader/releases) 页面下载最新 **`MarkReaderSetup.exe`**：

- 安装包自动检测本机是否已安装旧版 MarkReader：若已安装则自动切换为覆盖更新模式（保留原有路径与快捷方式/文件关联偏好），否则执行全新安装。
- 打开文件时优先识别 BOM 和 UTF-8，并尝试识别 GBK、Big5、Shift_JIS 等旧编码。短文本的编码可能有歧义；对自动猜测编码的文件，覆盖保存为 UTF-8 前会提示确认。
- 自 v1.2.0 起，阅读器每次启动会在后台检查一次 GitHub Releases；发现新版时，顶栏显示 **更新** 按钮，点击即可下载并打开安装包，由用户确认安装。网络失败不自动重试。
- 全新安装默认安装至 `C:\Program Files\MarkReader`（无管理员权限时支持切换至自定义用户目录并自动处理 UAC 提权）。
- 支持选择是否创建桌面快捷方式与开始菜单快捷方式，并内置独立的 `Uninstall.exe` 卸载程序（支持静默安装 `/S /D=<路径>`）。

---

## 快捷键与鼠标操作

| 操作 / 快捷键 | 功能 |
| :--- | :--- |
| `Ctrl + O` / 拖放 `.md` 文件 | 打开 Markdown 文档 |
| `Ctrl + E` / 顶栏 `编辑` ↔ `完成` | 切换阅读模式与应急源码微调模式（完成时自动保存并锚定位置） |
| `Ctrl + S` / `Ctrl + Z` / `Ctrl + Y` | 编辑模式下保存文件 / 撤销 / 重做 |
| `Ctrl + B` / 顶栏侧栏图标 | 展开 / 收起大纲目录（同步动态调整阅读栏宽） |
| `Ctrl + F` / 顶栏搜索图标 | 文档内搜索（支持中文输入法，`Enter` / `Shift+Enter` 切换匹配） |
| `Ctrl + +` / `Ctrl + -` / `Ctrl + 滚轮` | 放大 / 缩小字号（`50% – 250%`） |
| `Ctrl + 0` | 重置字号为 `100%` |
| **鼠标中键**（点击或按住拖动） | 快捷滚动（正文上下滚动；宽表格 / 代码块内左右横向滚动） |
| `Shift + 滚轮` / 拖动底部滚动条 | 横向滚动过宽表格或代码块 |
| `Alt + ←` / `Alt + →` | 跨文档访问历史后退 / 前进 |
| `Ctrl + C` / `Ctrl + A` | 复制选中文本（公式还原为 `$...$`） / 全选 |
| `F5` / `Ctrl + R` | 重新加载当前文档 |
| `Esc` | 退出中键滚动 / 关闭灯箱 / 关闭搜索栏 / 清除选区 |

---

## 从源码构建（Windows + MinGW64 + CMake）

需要具备 **CMake 3.20+**、支持 C++20 的 **MinGW-w64 (GCC)**（已验证 GCC 15.2.0）以及 Windows SDK / MinGW Win32/Direct2D 头文件：

```powershell
cmake -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -S . -B build
cmake --build build -j 8
ctest --test-dir build --output-on-failure
```

构建完成后产出：
- 便携主程序：`build\MarkReader.exe`（需搭配同目录 `build\res\` 数学字体资源）
- 自解压安装包：`build\MarkReaderSetup.exe`

---

## 开源致谢

- [md4c](https://github.com/mity/md4c) (MIT License) — 高性能 C 语言 CommonMark/GFM 解析器（本项目对行内 `$` 分隔规则做了贴合中文混排的轻量增强）。
- [MicroTeX](https://github.com/NanoMichael/MicroTeX) (MIT License) — 轻量跨平台 LaTeX 公式排版引擎（本项目为其实现了 Direct2D 1.3 + DirectWrite 矢量轮廓增强渲染后端）。
- [tinyxml2](https://github.com/leethomason/tinyxml2) (zlib License) — XML 解析支持库。
