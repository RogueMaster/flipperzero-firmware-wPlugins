# <img src="docs/icon.svg" width="28" alt=""> App Grid

[English](README.md) · **简体中文**

**你的应用，排列得恰到好处。**

App Grid 是为 Flipper Zero 单色屏幕设计的应用启动器，提供五种风格各异的布局。

<p align="center">
  <a href="https://grid.liuu.org/?lang=zh#icons"><img src="docs/icons.png" width="128" alt="Icons · 5 × 2 大图标网格，当前选中 Clock" title="Icons"></a>
  <a href="https://grid.liuu.org/?lang=zh#compact"><img src="docs/small.png" width="128" alt="Compact · 9 × 4 网格，一屏最多 36 个图标" title="Compact"></a>
  <a href="https://grid.liuu.org/?lang=zh#list"><img src="docs/list.png" width="128" alt="List · 一屏列出四个应用名，当前选中 Clock" title="List"></a>
  <a href="https://grid.liuu.org/?lang=zh#cover"><img src="docs/cover.png" width="128" alt="Cover · Clock 图标居中放大，两侧显示相邻应用" title="Cover"></a>
  <a href="https://grid.liuu.org/?lang=zh#shelf"><img src="docs/shelf.png" width="128" alt="Shelf · Tools 一行放大，上下两行是 Sub-GHz 和 USB" title="Shelf"></a>
</p>

<p align="center">
  <a href="https://grid.liuu.org/?lang=zh"><strong>在线体验</strong></a> ·
  <a href="#安装">安装</a> ·
  <a href="#按键">按键</a> ·
  <a href="#编译">编译</a> ·
  <a href="LICENSE">MIT 许可</a>
</p>

## 安装

RogueMaster 用户请随 RM 固件编译此版本，并使用其打包的 `app_grid.fap`。下方构建仅供对应固件使用。

按设备固件下载对应的版本：

| 固件 | 最新版 |
| --- | --- |
| 官方固件 | [`app_grid-official.fap`](https://github.com/Kookiejarz/flipper-app-grid/releases/latest/download/app_grid-official.fap) |
| Momentum | [`app_grid-momentum.fap`](https://github.com/Kookiejarz/flipper-app-grid/releases/latest/download/app_grid-momentum.fap) |
| Unleashed | [`app_grid-unleashed.fap`](https://github.com/Kookiejarz/flipper-app-grid/releases/latest/download/app_grid-unleashed.fap) |

每个文件都由 GitHub Actions 针对该固件的最新正式版编译，并每周重新编译一次。[发布页](https://github.com/Kookiejarz/flipper-app-grid/releases/latest)会在每个文件旁注明对应的固件版本。其他固件请[用对应的 SDK 编译](#编译)。

1. 用 [qFlipper](https://flipperzero.one/update) 或 [Flipper Lab](https://lab.flipper.net) 将 `.fap` 文件复制到 `SD/apps/Tools/`。
2. 在 Flipper 上打开 **Apps → Tools → App Grid**。首次启动时会扫描 SD 卡。

## 按键

用方向键移动光标。**Pinned** 最多置顶 10 个应用，**Recent** 显示最近通过 App Grid 启动的 5 个应用，再往下是 SD 卡上的各个应用文件夹。

| 按键 | 短按 | 长按 |
| --- | --- | --- |
| **OK** | 打开选中的应用 | 置顶或取消置顶 |
| **Back** | 退出 App Grid | 切换到下一种布局 |

### 布局

App Grid 会记住你选的布局。点击上方的预览图或下表中的布局名称，即可在线体验。

| 布局 | 显示方式 | 切换分区 |
| --- | --- | --- |
| [Icons](https://grid.liuu.org/?lang=zh#icons) | 5 × 2 大图标，每个分区另起一行。 | 长按 ↑ 或 ↓ |
| [Compact](https://grid.liuu.org/?lang=zh#compact) | 9 × 4 网格，同一行的不同分区用虚线隔开。 | 长按 ↑ 或 ↓ |
| [List](https://grid.liuu.org/?lang=zh#list) | 一屏四行，图标旁显示应用名称。 | 短按 ← 或 → |
| [Cover](https://grid.liuu.org/?lang=zh#cover) | 选中的图标居中放大，按 ← 或 → 翻看。 | 短按 ↑ 或 ↓ |
| [Shelf](https://grid.liuu.org/?lang=zh#shelf) | 每个分区占一行，当前行放大显示。 | 短按 ↑ 或 ↓ |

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

## 编译

为设备固件配置好 [uFBT](https://github.com/flipperdevices/flipperzero-ufbt#managing-the-sdk)，在仓库根目录运行以下命令。

```sh
cd app
ufbt
```

生成的文件位于 `app/dist/app_grid.fap`。通过 USB 连接 Flipper 后，在 `app/` 目录运行 `ufbt launch` 即可安装并启动。

<details>
<summary>SDK 版本和桌面预览</summary>

[`.github/workflows/build.yml`](https://github.com/Kookiejarz/flipper-app-grid/blob/v1.6/.github/workflows/build.yml) 会在每次推送时，针对官方、Momentum 和 Unleashed 的最新正式版编译。v1.6 已通过官方 1.5.1（API 88.2）、Momentum `mntm-012`（API 87.1）和 Unleashed `unlshd-097`（API 88.30）的编译检查。实机兼容性还需在对应固件上验证。

如果 SDK 已安装到 `~/.ufbt`，也可以在仓库根目录运行 `./build_fap.sh`。

在仓库根目录运行 `bash sim/build.sh`，可以测试导航，并用[设备端界面代码](app/grid.c)生成[布局预览图](docs/preview.png)。脚本依赖 `../radio_fishing/sim` 下的画布模拟器和固件自带的 u8g2 库。请将 `U8G2` 设为该库所在的目录。

</details>
