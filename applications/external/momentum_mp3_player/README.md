# Momentum MP3 Player (Flipper Zero FAP)

为运行 **Momentum Firmware** 的 Flipper Zero 设计的原生 MP3 音乐播放器（`.fap`）。直接从 microSD 卡实时软解码 `.mp3` 文件，无需电脑预先转换为 `.wav`。

---

## 硬件说明（务必了解）

Flipper Zero（STM32WB55，64 MHz Cortex-M4F）没有独立音频 DAC 和耳机接口，内置发声单元是 **压电蜂鸣器**（连接 `PB8 / TIM16_CH1`）。

本程序采用 **10-bit 62.5 kHz PWM 载波 + 15.625 kHz 采样中断** 输出单声道音频：
- 优点：**开箱即用**，无需外接硬件。
- 限制：受压电蜂鸣器物理频响限制，音量较小、低音几乎没有、音色偏“单薄/蜂鸣”，适合听旋律/人声/提示音或折腾把玩。
- 进阶建议：若希望真正听歌，推荐后续为音频输出层扩展外接 **I2S 功放（如 MAX98357A）** 或 **PAM8403 + RC 低通滤波** 模块（详见 `audio_pwm.c`）。

---

## 功能特性

- **真实 MP3 实时解码**：基于轻量单头文件解码库 `minimp3`（CC0 协议，MPEG-1/2/2.5 Layer III，支持 CBR/VBR）
- **ID3v2 标签跳过**：自动跳过文件头部的封面/元数据，缩短切歌延迟
- **自动重采样**：内置 Q16 定点线性插值重采样（8 kHz–48 kHz → 15,625 Hz 单声道，立体声自动混音）
- **文件列表**：默认扫描 `/ext/music`，忽略隐藏文件（如 `._*`），不区分大小写字母排序，最多 128 首，支持滚动条与长标题跑马灯
- **原生文件浏览器**：在列表界面长按 `Right` 可调用 Momentum 自带文件浏览器，选择任意目录或 `.mp3` 并记住路径
- **循环模式**：`R:OFF`（顺序播完停止）/ `R:ALL`（列表循环）/ `R:1`（单曲循环）
- **随机播放**：Fisher-Yates 洗牌算法，切到随机时将当前曲目固定在首位，不会刚切就重复；一轮播完重新洗牌并避免首尾连播
- **基础控制与进度**：播放/暂停、上一首/下一首（播放超过 3 秒时按上一首回到本曲开头）、快进/快退 ±5 秒、音量 0–100%（二次方响度曲线）、进度条与 5 段实时电平表
- **设置持久化**：自动保存到 `/ext/apps_data/mp3_player/settings.cfg`（音量、循环、随机、上次目录）

---

## 按键操作

### 文件列表界面 (`List`)
| 按键 | 功能 |
|---|---|
| `Up` / `Down` | 上下移动光标（支持长按连发与首尾循环） |
| `OK`（短按） | 播放选中曲目并进入播放界面 |
| `OK`（长按） | 重新扫描当前目录 |
| `Right`（短按） | 进入当前播放界面 |
| `Right`（长按） | 打开系统文件浏览器切换目录/歌曲 |
| `Left`（短按） | 切换循环模式（OFF → ALL → 1） |
| `Left`（长按） | 开关随机播放 |
| `Back` | 退出程序并保存设置 |

### 播放界面 (`Now Playing`)
| 按键 | 功能 |
|---|---|
| `OK`（短按） | 播放 / 暂停 |
| `OK`（长按） | 切换循环模式（OFF → ALL → 1） |
| `Up` / `Down`（短按/连发） | 音量 +5% / -5% |
| `Up`（长按） | 开关随机播放 |
| `Left`（短按） | 播放 ≥3s 时重播本曲，否则上一首 |
| `Right`（短按） | 下一首 |
| `Left` / `Right`（长按） | 快退 -5s / 快进 +5s（按码率估算偏移） |
| `Back`（短按） | 返回文件列表（**后台继续播放**） |
| `Back`（长按） | 退出程序 |

---

## 编译与安装（Momentum Firmware）

1. **安装 `ufbt` 并切换到 Momentum SDK 索引**（确保与你设备上固件版本一致，避免 API mismatch）：
   ```bash
   python3 -m pip install --upgrade ufbt
   ufbt update --index-url=https://up.momentum-fw.dev/firmware/directory.json
   ```

2. **下载第三方解码库 `minimp3.h`（CC0）**：
   ```bash
   cd momentum_mp3_player
   ./third_party/fetch_minimp3.sh
   ```
   （也可以手动从 `https://raw.githubusercontent.com/lieff/minimp3/master/minimp3.h` 下载并保存为 `third_party/minimp3.h`。）

3. **编译 FAP**：
   ```bash
   ufbt build
   ```
   编译产物位于 `dist/momentum_mp3_player.fap`。

4. **安装到 Flipper Zero**：
   - 方法 A：USB 连接并关闭 qFlipper 后直接运行 `ufbt launch`。
   - 方法 B：将 `dist/momentum_mp3_player.fap` 复制到 SD 卡的 `/ext/apps/Media/` 目录。

5. **放入音乐**：
   将 `.mp3` 文件复制到 SD 卡 `/ext/music/` 目录（建议 64–128 kbps、单声道、22.05/44.1 kHz 的 MP3 以降低 CPU 负载和 SD 卡读取压力）。

---

## 内存预算（STM32WB55）

| 模块 | 估算占用 |
|---|---|
| 主线程栈 | 4 KB |
| 解码线程栈（`minimp3` `mp3dec_scratch_t`） | 24 KB |
| `mp3dec_t` + 输入缓冲（6 KB）+ PCM（4.6 KB）+ 输出块（2 KB） | ~19 KB（堆） |
| 音频环形缓冲（2048 × `uint16_t`） | 4 KB |
| 播放列表（动态分配文件名，最多 128 首） | ~2–4 KB |
| **合计** | **约 53–55 KB** |

---

## 本地单元测试

播放列表排序、过滤、循环、Fisher-Yates 洗牌、ID3v2 解析与定点重采样可在电脑上直接用 GCC 验证：

```bash
gcc -Wall -Wextra -Werror -std=c11 -DHOST_TEST -O2 \
  -I. playlist.c mp3_decoder.c tests/test_playlist.c \
  -o /tmp/test_mp3_player && /tmp/test_mp3_player
```
