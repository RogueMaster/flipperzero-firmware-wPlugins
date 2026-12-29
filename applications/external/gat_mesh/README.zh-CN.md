# MeshTalk 1.0

[English](README.md) · 本应用需要运行兼容固件的外接 LoRa 模组。

在 Flipper Zero 的 Apps → GPIO → MeshTalk 打开应用。Busy 表示 USART 正被其他应用占用，请退出 USB-UART Bridge 后重新打开 MeshTalk。应用不会自动开启 GPIO 5 V。

## 连接模组

**MeshCore 自动校时**　首次使用默认关闭。确认 Flipper 日期和时间正确，在 Settings → Device → RTC Time 从 Off 按左键选择北京时间 UTC+8，按 OK 保存并校时。右键从 UTC 开始，上下调小时，左右调 15 分钟，超过 UTC+14 或低于 UTC−12 回到 Off。返回键放弃未保存的修改。时区保存在 SD 卡，对所有 MeshCore 模组生效，夏令时或跨时区需自行更新。

打开 RTC Time 仅读取时间。启用后，每次连接仅当 UTC 年份为 2026–2037 且模组落后至少 4 秒时向前校时，收到确认后回读，不回拨。Drift 行的 fast 表示模组走快，slow 表示走慢。RTC OK 表示误差不超过 3 秒，RTC synced 表示校时已回读确认。Check RTC 表示时间超出范围、模组走快或无法确认结果。

- 聊天页按右键进入 Settings。Radio mode 默认为 Auto detect，先试上次成功连接的协议，首次先试 Meshtastic。也可以手选 Meshtastic 或 MeshCore，按 OK 保存到 `radio.bin` 并重连。切换只改变 Flipper 的串口协议，模组仍运行原有固件，两种网络之间不会转发消息。
- 标题栏 MT 或 MC 表示当前尝试或使用的协议。Linking 表示仍在握手。Radio info 可查看连接、错误计数，MeshCore 在线时还显示协议版本、MHz、带宽（kHz）、扩频因子、编码率和功率。按 OK 重新连接。
- Meshtastic 进入 Settings → LoRa settings。上下浏览组合预设，例如美国可选 US / Long Fast。左右键快速跳到其他地区。Unset 时 US 只是草稿初值。按 OK 查看确认页，右键选中 Apply 后按 OK，一次应用地区和调制预设，恢复自动频率和自动槽位，保留校准频偏。首次设置会开启发射，固件也可能生成身份并改变节点号。此页不配置频道名称或共享密钥。
- MeshCore 的 Settings → LoRa settings → Region preset 提供 27 组[官方接口中的社区预设](https://api.meshcore.nz/api/v1/config)，包括标记为 legacy 的旧网络参数。选中后只把频率、带宽、SF 和 CR 填入草稿，保留原功率和路径哈希长度。部分网络另有路径哈希要求。按 Review & save 核对，取消可返回。
- 两种协议的 Settings 前五项依次为 Radio mode、LoRa settings、Device、Radio info 和 Flipper alerts。进入 Device 编辑名称，再选择 Review & save。MeshCore 的 Name 最多 31 个 UTF-8 字节。确认页默认 Cancel，右键选择 Apply 并按 OK 确认。应用只在同一模组回读一致后显示 Settings verified。MeshCore 改名不会修改蓝牙设备名或自动发送通告。如需让附近节点更新名称，可另行使用 Send advert。
- MeshCore 的 Settings → TX power 显示当前功率和固件报告的上限。方向键每次调整 1 dBm，应用最高允许 22 dBm，且不超过模组报告值。按 OK 核对，默认取消。确认后应用会重新读取配置。请按当地限制计入天线增益。
- 手动微调仅在需要时使用。Meshtastic 已设地区后在 LoRa settings 长按 OK，进入当前已保存配置的微调页。MeshCore 进入 Settings → LoRa settings。上下选行，Freq 按 OK 进入逐位编辑，左右移位、上下改数字、OK 放入草稿，Back 放弃本次数字修改。BW、SF、CR 用左右键调整。频率输入单位为 MHz，精度为 1 kHz，150–960 MHz 为输入范围。请按模组和天线支持的频段及当地规定设置，APP 不检查当地频谱授权。要与同网设备通信，双方需匹配射频参数。
- Settings → Device → Bluetooth 在两种协议下操作一致。先断开手机蓝牙连接，再用 Flipper 设置。Bluetooth 按 OK 切换开关。BLE PIN 显示同步时的配对码，按 OK 查看或隐藏，10 秒后自动隐藏。APP 不将配对码写入 SD 卡。Meshtastic 的 Random 和 None 分别表示随机配对码和无配对码。只修改开关会保留原模式，固定码被屏蔽时显示 Unavailable。
- Change PIN 用左右键选位、上下键修改，OK 暂存六位固定码（100000 到 999999）。Reset PIN 暂存默认值 123456。选择 Apply to radio，按右键选择 Apply，再按 OK 写入。模组会重启，可能丢失尚未读取的消息。Settings verified 表示已重新同步并核对开关和配对码。Back 可在提交前取消。改码不会保证解除已有绑定，必要时先在手机忽略设备再重新配对。MeshCore 需要本次支持蓝牙设置的固件，关闭蓝牙后仍可用串口开启。
- Settings → Device 可以修改 Meshtastic 长名和短名（上限分别为 24 和 4 个 UTF-8 字节）。按 OK 编辑，完成后选 Review & save 确认。模组可能广播更新后的名称。
- Device → Reset config... 会清除模组设置、名称、频道及频道密钥、节点库和模组历史。请先备份。默认取消，右键选中后长按 OK 才会发送。使用仅重置配置的命令，本项目目标固件保留设备私钥和 BLE 配对。Flipper 本地历史不会被此命令删除。Region reset 仅表示重启后读到地区未设置，不能逐项确认清除结果。
- Meshtastic 的 Auto 表示由固件按区域和频道槽位选频，页面不显示计算后的中心频率。手动修改频率保留预设，Use auto frequency 清除手动覆盖，原频偏继续生效。修改 BW、SF、CR 会切换到 MT custom。Use modem preset 恢复模组原预设及其默认编码率，不切换预设编号。MeshCore 使用直接频率并保留转发开关，需先断开手机 BLE。
- Review & save 先核对草稿，默认 Cancel。按右键选择 Apply，再按 OK 写入本机模组。Back 可在提交前返回。Meshtastic 可能重启，请等待回读。Settings verified 表示配置回读一致，不能证明实际空中通信成功。若显示 Not confirmed，先重新连接并检查当前值。功率、区域和频道槽位在此页不修改。
- MeshCore 配合支持串口的 Companion 固件，蓝牙接管提示和模组提醒需要相应的固件扩展。手机 BLE 接管时应用显示 BLE 并暂停聊天和设置命令，仍可通过本地串口上报电量。手机断开后重新读取身份、频道和联系人。长时间未收到恢复通知时应用重新探测，模组仍由手机独占。手机和 Flipper 共用收件队列，取走的消息不会同时出现在另一端。切换时可能丢失回执和未发草稿，建议先完成手头会话。
- 使用配套 GAT562 固件时，MeshTalk 识别模组后通过本地串口上报 Flipper 电量，之后每 30 秒更新一次。请保持应用运行。模组启动时以及连续 90 秒没有有效读数时显示 100%，有效的 0% 会保留。手机显示取决于客户端刷新周期。Meshtastic 直接使用百分比，MeshCore 使用 3.00–4.20 V 的等效电压，客户端换算可能有舍入误差。该电压不能用于判断实际供电。模组正常遥测也可能将电量分享给其他节点。
- MeshCore 的 Send advert 短按 OK 立即发送零跳通告，可能包含位置。结果弹窗显示 1 秒后自动回到原菜单。Accepted 表示模组已接受请求，附近节点是否收到仍取决于无线链路。首次发射前请确认天线和当地合法射频参数。通过手机配置区域及频道后断开 BLE。

## 聊天

正常退出时，MeshTalk 会通知 Meshtastic 结束串口会话，接收在途数据并保存记录。下次连接时，Meshtastic 在配置同步后推送仍在队列中的消息，MeshCore 则由应用主动读队列。离线期间模组需持续供电。队列容量有限，重启、溢出或其他客户端已取走的消息可能无法补收。强制退出或断电可能跳过断开通知。

- Meshtastic 启动进入 Primary。MeshCore 使用首个已配置频道，最多读取 32 个频道。Read only 表示当前频道未配置，仍可浏览已有消息。按 OK 打字，键盘保存即发送，返回取消。发送上限为 100 个 ASCII 字符，非 ASCII 来信以问号显示。
- 在聊天页长按 OK 打开 Quick。上下选择，左右查看较长的内容，短按 OK 立即发到顶部显示的会话。离线时不会排队补发。
- 从第一条按上可跳到末尾的 + Add message。长按已有条目可选 Edit 或 Delete，删除需再次选 Delete 确认。键盘保存只修改常用语。所有会话共用最多 16 条，每条最多 100 个 ASCII 字符，保存在 Flipper 的应用数据目录中。列表满时需先删除一条再新增。
- 左键打开 Chats，光标定位到当前会话。频道排在联系人前，多频道时显示槽号和名称，星号标出未读。Meshtastic 读取模组上报的 0–7 号槽位，历史频道也会保留。上下选择，按 OK 进入。联系人最多 96 个，列表不表示实时在线。
- 进入会话显示三行正文和底部按钮。有消息时首次按上或下，隐藏按钮并展开到五行，再按上下滚动。发送普通或快捷消息后跳到最新消息，按钮保持隐藏。浏览历史时按返回跳到最新消息，保持五行。已在最新消息时按返回，从私聊或其他频道回到主频道，或从主频道退出。重新进入会话时恢复按钮。
- 省略号表示正在提交，单勾表示模组已接收，双箭头表示检测到转发，双勾表示私聊目标节点已确认。双勾不代表已读。MeshCore 频道只显示提交结果，私聊使用模组提供的确认码和等待时间。Meshtastic 频道和私聊都会请求回执。
- Meshtastic 等待提交结果 8 秒、等待回执 90 秒。问号表示结果未知，时钟表示回执超时，叉号表示拒绝或路由错误。迟到的回执仍可更新状态。没有回执也可能已送达。
- 收到模组重启通知后，应用等待串口空闲约 350 毫秒再重新获取配置，不自动重发。

## 聊天记录

在 Chats 选中频道或联系人，长按 OK，选择 Clear history。右侧显示本地条数，Empty 表示没有消息。核对会话和条数，默认选中 Cancel。按下方向键选 Clear local history，再按 OK 确认。Back 取消并返回菜单。清除不可撤销，仅影响这台 Flipper 上当前节点的该会话，保留频道、联系人和常用语。结果页显示剩余条数。清空副频道后使用带频道标记的新存档格式，旧版应用无法读取该格式。

识别本机后，从 Flipper microSD 卡恢复该身份所有频道和私聊合计最近 24 条消息。超出时先淘汰最早的一条。恢复记录不会触发新消息通知或自动发送。省略号恢复为问号，等待回执的单勾恢复为时钟。MeshCore 频道单勾保留。

有变化时通常每半秒写一次，正常退出时补写。记录在应用数据目录中以两份未加密的二进制文件交替保存。Meshtastic 使用 `chat-节点ID-0.bin` 和 `chat-节点ID-1.bin`，MeshCore 使用 `mc-完整公钥-0.bin` 和 `mc-完整公钥-1.bin`，私聊同时核对对方的完整公钥。频道历史按槽位保存，重配同一槽位后旧消息仍可见，换群前请按需清空。突然断电可能丢失最近变化。最新文件损坏时尝试上一份。出现 SD error 时请检查存储卡。删除联系人并得到确认后会同步清理该联系人的本地私信。

## 联系人管理

在 Chats 中选中联系人或频道，短按 OK 进入聊天，长按 OK 打开对应菜单。前 3 项均为 Open chat、Tone 和 Clear history。联系人还有详情、收藏和删除选项。

- Open chat 打开私聊。Node details 显示名称、缓存私信数和节点信息。左右翻到 Activity，时间格式为年-月-日 时:分。MT 显示最近听到节点的时间和跳数。MC 显示公钥前 6 字节、角色、出站路径和广播时间。Adv UTC 是广播携带的时间，Adv RX 是本次连接期间 Flipper 看到广播通知的时间。DM RX 是本地缓存中最近收到的私信到达 Flipper 的时间，离线补收也按到达时间记录。RX 使用 Flipper 时钟，缺失时显示 `--`。新版本兼容旧记录，含接收时间的新记录使用 MCH2/MTH3，旧版应用无法读取这种新格式。
- MC 节点详情按 OK 查询 Telemetry，再按 OK 刷新，上下滚动，返回键回到详情。每行开头数字是传感器通道。只显示对端实际返回的数据，温度可能来自 MCU，Level 是通用百分比。若对端未授权或不在通信范围内，可能超时。前缀冲突时禁用查询。使用官方 CMD_SEND_BINARY_REQ 和请求编号关联回复。
- MeshCore 的 Settings → Permissions 控制别人能读取哪些本机数据。基础遥测、位置、环境数据可分别选择 Deny（拒绝）、By contact（按联系人）、Allow all（全部允许）。基础遥测含电量和可用的 MCU 温度，未获基础授权时不会返回任何遥测。Advert GPS 单独控制通告是否携带位置。
- 选 By contact 后，已有的联系人授权会生效。在联系人菜单进入 Permissions 可逐项授权。左右修改，选 Save to radio 按 OK 写入，回读一致后显示 Saved。保存前按返回键放弃修改。
- Add favorite / Remove favorite 修改模组收藏状态。收藏以 + 标记。
- Delete contact 默认选中 Cancel。选中 Delete contact + DMs 并按 OK 会从本机模组删除联系人，确认成功后清除 Flipper 上对应的私信。对方仍可重新出现。Change not confirmed 表示未确认删除，私信保留。若存储卡写入失败，界面会提示本地清理结果。

## 通知

聊天页按右键进入 Settings，两种协议第六项均为 Radio alerts。模组提醒和 Flipper alerts 独立保存，也可能同时响。退出应用后，模组仍需供电且能接收消息。

- Notifications 为总开关，Message LED 和 Msg buzzer 分别控制来信灯和声音。按 OK 切换，Buzzer tone 可选 Short、Double、Chime。修改后选 Apply to radio，返回可取消未提交的修改。Saved 表示回读一致。Not confirmed 时重新打开核对，部分选项可能已经写入。
- Meshtastic 使用 External Notification 和原生 RTTTL。Custom 表示其他铃声，-- 表示未取得铃声。只有主动换音并应用才会覆盖原铃声。先保存并回读铃声，再写开关，模组可能重启。保留原有引脚和时长，蜂鸣器仍受设备全局模式限制。
- MeshCore 需要支持 Radio alerts 的新版 Companion 固件。默认总开关关闭，私信比频道提示音高且多一拍。手机占用蓝牙时请先断开，再由 Flipper 调整设置。
- Flipper alerts 中，Blue LED、Buzzer 和 Vibration 按 OK 切换。Buzzer 是来信声音总开关，首次使用默认只开蓝灯。Channels 和 Direct msg 分别设置频道和私信提示音，默认 Chime、Double。左右或 OK 切换并试听，长按 OK 重听。试听不受 Buzzer 开关限制。可选 Silent、Chime、Ping、Double、Rise、Drop。
- 在 Chats 选中频道或联系人并长按 OK，选择 Tone，左右切换该会话音效，长按 OK 重听。Default 跟随 Channels 或 Direct msg，Silent 仅静音该会话。独立设置按协议和频道编号或联系人 ID 保存，替换同一槽位的频道会沿用设置。每种协议最多保存 96 个联系人音效，改回 Default 可释放名额。同一批消息只响一次，优先播放未静音的私信。设置立即保存到 SD 卡，SD error 表示写入失败。本机提醒仅应用运行时生效，受系统音量和振动设置影响。

## 构建和测试

在应用根目录按[英文说明](README.md#build-and-install)安装 uFBT，运行 `ufbt`。主机测试使用 `python run_tests.py`。两种协议都使用 115200 8N1。Meshtastic 使用 PROTO，超时 250 ms，关闭 Echo 和 Override console。串口引脚应以实际模组为准。

## GitHub 自动构建和应用商店发布

将应用目录作为 `mtoolstec` 下公开仓库的根目录。推送、PR 和手动运行 Actions 都会生成 release 和 dev 两套 FAP，稳定版固件下载 `MeshTalk-release` 开头的压缩包。

首次上架需加入权利人确认的开源许可证 `LICENSE` 和 qFlipper 原始截图 `images/01.png` 等，第一张用于预览。请检查截图中是否有私信或设备标识。将 `FLIPPER_CATALOG_TOKEN` 配置为仓库 Secret，授权向 `mtoolstec/flipper-application-catalog` 推送分支并向官方 Catalog 发起 PR。

正式发布时，更新 `application.fam` 的版本，在 `CHANGELOG.md` 顶部写入对应的 `v1.0:` 段落，检查 `CATALOG.md` 和 `.github/catalog-pr.md` 内的 AI 使用说明。将默认分支本次推送的最后一条提交标题写为 `release: 1.0`，版本号按实际替换。仅打标签或手动运行不会提交 PR。

测试、两个 SDK 构建和官方打包校验通过后，工作流向官方 Catalog 发起 PR。请核对 PR 内容并完成作者清单。后续版本号须高于已上架版本。重复运行会复用相同分支和已有的开放 PR，出现内容冲突时停止。
