# <img src="docs/icon.svg" width="28" alt=""> App Grid

[English](README.md) · **简体中文**

**你的Flipper，焕然一新。**

App Grid 为 Flipper Zero 提供 **13 种布局**，让你按自己的习惯查找和启动应用。

<p align="center">
  <a href="https://grid.liuu.org/?lang=zh#icons"><img src="docs/icons.png" width="128" alt="Icons · 5 × 2 大图标网格，当前选中 Clock" title="Icons"></a>
  <a href="https://grid.liuu.org/?lang=zh#compact"><img src="docs/small.png" width="128" alt="Compact · 9 × 4 网格，一屏最多 36 个图标" title="Compact"></a>
  <a href="https://grid.liuu.org/?lang=zh#list"><img src="docs/list.png" width="128" alt="List · 一屏列出四个应用名，当前选中 Clock" title="List"></a>
  <a href="https://grid.liuu.org/?lang=zh#cover"><img src="docs/cover.png" width="128" alt="Cover · Clock 图标居中放大，两侧显示相邻应用" title="Cover"></a>
  <a href="https://grid.liuu.org/?lang=zh#shelf"><img src="docs/shelf.png" width="128" alt="Shelf · Tools 一行放大，上下两行是 Sub-GHz 和 USB" title="Shelf"></a>
  <a href="https://grid.liuu.org/?lang=zh#flow"><img src="docs/flow.png" width="128" alt="Flow · 选中的 Clock 正对前方，两侧图标向后翻转" title="Flow"></a>
</p>

<p align="center">
  <a href="https://grid.liuu.org/?lang=zh"><strong>在线体验</strong></a> ·
  <a href="#安装">安装</a> ·
  <a href="#按键">按键</a> ·
  <a href="#速度">速度</a> ·
  <a href="#编译">编译</a> ·
  <a href="LICENSE">MIT 许可</a>
</p>

## 安装

从 [Flipper 官方应用目录](https://lab.flipper.net/apps/app_grid) 安装，也可以按固件下载对应的版本。

| 固件 | 最新版 |
| --- | --- |
| 官方固件 | [`app_grid-official.fap`](https://github.com/Kookiejarz/flipper-app-grid/releases/latest/download/app_grid-official.fap) |
| Momentum | [`app_grid-momentum.fap`](https://github.com/Kookiejarz/flipper-app-grid/releases/latest/download/app_grid-momentum.fap) |
| Unleashed | [`app_grid-unleashed.fap`](https://github.com/Kookiejarz/flipper-app-grid/releases/latest/download/app_grid-unleashed.fap) |

每个文件都由 GitHub Actions 针对该固件的最新正式版编译，并每周重新编译一次。[发布页](https://github.com/Kookiejarz/flipper-app-grid/releases/latest)会在每个文件旁注明对应的固件版本。其他固件请[用对应的 SDK 编译](#编译)。

1. 用 [qFlipper](https://flipperzero.one/update) 或 [Flipper Lab](https://lab.flipper.net) 将 `.fap` 文件复制到 `SD/apps/Tools/`。
2. 在 Flipper 上打开 **Apps → Tools → App Grid**。首次启动时会扫描 SD 卡。

### 一键打开

把 App Grid 设为桌面快捷方式后，在桌面按 ← 就能直接打开它，相当于一个装着所有应用的主菜单：

| 固件 | 在 Flipper 上设置 |
| --- | --- |
| 官方固件 | **Settings → Desktop → Set Quick Access Apps → Default Mode → Left - Press → [Select App]**，然后选择 **Tools → App Grid** |
| Momentum | **Settings → Desktop → Keybinds Setup → Press → Left → External App**，然后选择 **Tools → App Grid** |
| Unleashed | **Settings → Desktop → Favorite App - Left Short → [Select App]**，然后选择 **Tools → App Grid** |

也可以用其他按键，比如长按 ← 或 →。

## 按键

用方向键移动光标。**Pinned** 最多置顶 10 个应用，**Recent** 显示最近通过 App Grid 启动的 5 个应用，再往下是 SD 卡上的各个应用文件夹。

| 按键 | 短按 | 长按 |
| --- | --- | --- |
| **OK** | 打开选中的应用 | 置顶或取消置顶 |
| **Back** | 退出 App Grid | 打开设置 |

### 布局

长按 **Back** 打开设置，选择布局和选中应用的标记样式：Filled、Outline、Dots、Corners 或 Lift。← 和 → 修改当前项，OK 或 Back 关闭设置。App Grid 会记住你的选择。点击上方的预览图或下表中的布局名称，即可在线体验。

| 布局 | 显示方式 | 切换分区 |
| --- | --- | --- |
| [Icons](https://grid.liuu.org/?lang=zh#icons) | 5 × 2 大图标，每个分区另起一行。 | 长按 ↑ 或 ↓ |
| [Compact](https://grid.liuu.org/?lang=zh#compact) | 9 × 4 网格，同一行的不同分区用虚线隔开。 | 长按 ↑ 或 ↓ |
| [List](https://grid.liuu.org/?lang=zh#list) | 一屏四行，图标旁显示应用名称。 | 短按 ← 或 → |
| [Cover](https://grid.liuu.org/?lang=zh#cover) | 选中的图标居中放大，按 ← 或 → 翻看。 | 短按 ↑ 或 ↓ |
| [Shelf](https://grid.liuu.org/?lang=zh#shelf) | 每个分区占一行，当前行放大显示。 | 短按 ↑ 或 ↓ |
| [Flow](https://grid.liuu.org/?lang=zh#flow) | 选中的应用正对着你，下方有倒影，两侧向后翻转。 | 短按 ↑ 或 ↓ |
| [Dock](https://grid.liuu.org/?lang=zh#dock) | 单行图标，越靠近光标越大。 | 短按 ↑ 或 ↓ |
| [Ring](https://grid.liuu.org/?lang=zh#ring) | 图标围成一圈，选中的应用转到前方。 | 短按 ↑ 或 ↓ |
| [Tiles](https://grid.liuu.org/?lang=zh#tiles) | 3 × 2 个图标，每个图标下方都有名称。 | 长按 ↑ 或 ↓ |
| [Pages](https://grid.liuu.org/?lang=zh#pages) | 每次只看一个文件夹，每页 4 × 2 个图标。 | 长按 ↑ 或 ↓ |
| [Columns](https://grid.liuu.org/?lang=zh#columns) | 左栏是文件夹，右栏是应用。 | 短按 ← 或 → |
| [Wheel](https://grid.liuu.org/?lang=zh#wheel) | 上下滚动，选中的应用在中央放大。 | 短按 ← 或 → |
| [Stack](https://grid.liuu.org/?lang=zh#stack) | 当前应用在最前，后面露出同一文件夹的三张卡片。 | 短按 ← 或 → |

<details>
<summary>为什么找不到刚装的应用？</summary>

把 `.fap` 放进 `SD/apps/` 下的子文件夹。App Grid 会跳过直接放在 `SD/apps/` 里的文件，最多向下扫描三层文件夹。例如，`SD/apps/Games/Arcade/snake.fap` 会归到 **Games** 分区。

索引最多可收录 32 个一级文件夹中的 500 个应用，实际容量取决于可用内存。

</details>

<details>
<summary>更新应用后，为什么还是旧图标或旧名称？</summary>

首次扫描后，App Grid 会先显示缓存的应用列表，再在后台检查文件路径和大小。如果更新后这两项都没变，App Grid 可能检测不到这次更新。

退出 App Grid，只删除 `SD/apps_data/app_grid/index.bin`，然后重新打开 App Grid。置顶、最近使用记录和布局设置都存在同目录的 `state.bin` 里，请保留这个文件。

</details>

<details>
<summary>为什么有的应用显示一个字母，而不是图标？</summary>

这个应用本身没有图标，App Grid 就用它名称的首个字母或数字画一个。固件自带的设置应用则配有手绘图标。想给其他应用补图标，请看[图标规范](icons/README.md)：一张 10 × 10 的黑白 PNG，加一行代码即可。欢迎[参与贡献](CONTRIBUTING.md)。

</details>

## 速度

在官方固件和 Unleashed 上，App Grid 2.0 直接把图标写进屏幕缓冲区，不再逐点绘制。最繁忙的 Compact 布局绘制一屏的时间减少了一半。

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/speed-zh-dark.svg">
  <img src="docs/speed-zh-light.svg" width="720" alt="绘制一屏所需时间，1.6 对比 2.0：Compact 10.8 毫秒降到 5.5 毫秒，Icons 5.3 降到 3.8，Shelf 4.9 降到 4.1，Cover 3.3 降到 2.9，List 6.4 降到 5.8">
</picture>

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/saved-zh-dark.svg">
  <img src="docs/saved-zh-light.svg" width="720" alt="2.0 节省的绘制时间：Compact 49%，Icons 28%，Shelf 15%，Cover 13%，List 9%">
</picture>

打开时，App Grid 直接用上次保存的索引显示网格，同时在后台检查 SD 卡，只重新读取新增或改动过的应用。

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/scan-zh-dark.svg">
  <img src="docs/scan-zh-light.svg" width="720" alt="SD 卡上有 110 个应用时：显示网格 17 毫秒，检查 SD 卡 0.12 秒，首次扫描 1.25 秒">
</picture>

以上数据在运行 Unleashed 的 Flipper Zero 上测得，每种布局绘制 40 帧取平均，共测两轮。1.6 一栏是关闭新绘制方式后的 2.0，绘制图标的方式与 1.6 相同。Momentum 的 SDK 不开放屏幕缓冲区，因此仍逐点绘制图标。数据和绘图脚本见 [`tools/speed_charts.py`](https://github.com/Kookiejarz/flipper-app-grid/blob/2190d9468fcdbabcc34731ebc4b07a64f29d5ee6/tools/speed_charts.py)。

## 编译

为设备固件配置好 [uFBT](https://github.com/flipperdevices/flipperzero-ufbt#managing-the-sdk)，在仓库根目录运行以下命令。

```sh
cd app
ufbt
```

生成的文件位于 `app/dist/app_grid.fap`。通过 USB 连接 Flipper 后，在 `app/` 目录运行 `ufbt launch` 即可安装并启动。

<details>
<summary>SDK 版本和桌面预览</summary>

[`.github/workflows/build.yml`](https://github.com/Kookiejarz/flipper-app-grid/blob/2190d9468fcdbabcc34731ebc4b07a64f29d5ee6/.github/workflows/build.yml) 会在每次推送时，针对官方、Momentum 和 Unleashed 的最新正式版编译。Release 页面会注明每个文件对应的固件版本和 API。这些检查只覆盖编译，实机兼容性还需在对应固件上验证。

如果 SDK 已安装到 `~/.ufbt`，也可以在仓库根目录运行 `./build_fap.sh`。

在仓库根目录运行 `bash sim/build.sh`，可以测试导航，并用[设备端渲染代码](render.c)生成[布局预览图](docs/preview.png)。脚本依赖 `../radio_fishing/sim` 下的画布模拟器和固件自带的 u8g2 库。请将 `U8G2` 设为该库所在的目录。

</details>
