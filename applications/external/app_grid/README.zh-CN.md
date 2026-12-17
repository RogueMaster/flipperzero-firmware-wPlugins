# <img src="docs/icon.svg" width="28" height="28" alt=""> App Grid

[English](README.md) · **简体中文**

**全新布局，焕然一新**

[**在线体验**](https://grid.liuu.org/?lang=zh) · [**下载 .fap**](https://github.com/Kookiejarz/flipper-app-grid/releases/latest/download/app_grid.fap) · [安装](#安装) · [编译](#编译) · [MIT 许可](LICENSE)

## 选择布局

点击预览图，试试这五种布局。置顶应用排在最前面，接着是最近用过的 5 个应用。

| 预览 | 布局 |
| --- | --- |
| <a href="https://grid.liuu.org/?lang=zh#icons"><img src="docs/icons.png" width="192" alt="置顶区第一行选中了时钟"></a> | **Icons** · 5 × 2<br>大图标，每个分区从新的一行开始。 |
| <a href="https://grid.liuu.org/?lang=zh#compact"><img src="docs/small.png" width="192" alt="一屏显示 36 个图标的紧凑网格"></a> | **Compact** · 9 × 4<br>不同文件夹的图标可以排在同一行，一屏最多显示 36 个。 |
| <a href="https://grid.liuu.org/?lang=zh#list"><img src="docs/list.png" width="192" alt="按名称列出的四个置顶应用，当前选中时钟"></a> | **List** · 4 行<br>图标旁显示应用名称，方便区分相似的图标。 |
| <a href="https://grid.liuu.org/?lang=zh#cover"><img src="docs/cover.png" width="192" alt="时钟图标居中放大，左右各有两个小图标"></a> | **Cover** · 居中放大<br>左右翻看应用，选中的图标显示在正中间。 |
| <a href="https://grid.liuu.org/?lang=zh#shelf"><img src="docs/shelf.png" width="192" alt="Tools 行放大，上下分别是 Sub-GHz 和 USB"></a> | **Shelf** · 每个分区一行<br>放大当前行，同时保留上下相邻的分区。 |

长按 **Back** 切换布局，App Grid 会记住你的选择。退出应用后，光标会回到原来的位置。

## 安装

用 [qFlipper](https://flipperzero.one/update) 或 [Flipper Lab](https://lab.flipper.net) 将 `app_grid.fap` 复制到 `SD/apps/Tools/`，然后在设备上打开 **Apps → Tools → App Grid**。

下载版适用于 Unleashed `unlshd-092`。使用其他固件时，请[用对应的 SDK 编译](#编译)。

## 按键

| 按键 | 操作 |
| --- | --- |
| 方向键 | 移动光标 |
| OK | 打开应用 |
| 长按 OK | 置顶或取消置顶，最多置顶 10 个应用 |
| Back | 退出 App Grid |
| 长按 Back | 切换布局 |

要跳到相邻分区，在 Icons 或 Compact 中长按 **↑ / ↓**，在 List 中按 **← / →**，在 Cover 或 Shelf 中按 **↑ / ↓**。

<details>
<summary>应用目录与缓存</summary>

App Grid 会扫描 `SD/apps/` 下最多三层子目录，最多显示 32 个一级目录中的 500 个应用，实际数量受可用内存限制。比如，`Games/Arcade/` 下的应用归入 **Games** 分区。直接放在 `SD/apps/` 下的文件会被跳过。

首次扫描后，App Grid 会先显示缓存的列表，再在后台检查文件路径和大小。若替换后的文件路径和大小都没变，旧图标或名称可能仍会显示。退出 App Grid 后，只需删除 `SD/apps_data/app_grid/index.bin` 即可刷新。置顶、最近使用记录和布局保存在同目录的 `state.bin` 里。

</details>

## 编译

为设备固件配置好 [uFBT](https://github.com/flipperdevices/flipperzero-ufbt)，在此应用目录运行以下命令。

```sh
ufbt
```

生成的文件位于 `dist/app_grid.fap`。通过 USB 连接设备后，可以在此应用目录下运行 `ufbt launch` 安装并启动应用。

<details>
<summary>已验证的 SDK 和桌面预览</summary>

1.5 版已经用官方 1.5.1 SDK（API 88.2）和 Unleashed `unlshd-092` SDK（API 88.4）编译通过。实际运行情况取决于设备固件。

如果 `~/.ufbt` 已配置 SDK，也可以在[上游仓库](https://github.com/Kookiejarz/flipper-app-grid/tree/8ae62fc23d473cfb12720a93aea733e1e33c6bd5)根目录运行 `./build_fap.sh`。

运行 `bash sim/build.sh` 可测试导航，并用[应用的界面代码](grid.c)生成[完整预览图](docs/preview.png)。这一步需要 `../radio_fishing/sim` 中的画布模拟器和固件的 u8g2 库。可以用 `U8G2` 指定库目录。

</details>
