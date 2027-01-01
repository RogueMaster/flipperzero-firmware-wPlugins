# Flipper-CN-Passport-Check-2026

**Passport Check** 是一款在 Flipper Zero 上离线运行的 NFC 应用。它读取中国电子护照的文档签名证书（DSC），与 2026 年 12 月披露的 58 张证书比对，并单独标注中国吊销清单中的另外两条记录。

**[下载 Passport Check 1.3（单个 FAP）](https://github.com/ElgoogUdiab/Flipper-CN-Passport-Check-2026/releases/download/v1.3/passport_check.fap)** · [版本说明与校验值](https://github.com/ElgoogUdiab/Flipper-CN-Passport-Check-2026/releases/tag/v1.3) · [源码构建](#从源码构建) · [参与贡献](CONTRIBUTING.md)

屏幕上的 **2026-11-29** 是内置吊销清单的签发日期。`No match` 仅表示没有命中这份历史名单。应用不判断护照真伪、当前有效性或能否通关。

## 用 iPhone 安装

将 Release 中的 `passport_check.fap` 保存到 iPhone 的“文件”。名单已内置，无需另外下载数据库。此构建使用官方固件 1.5.1 的 SDK（F7，API 88.2）。其他固件需匹配 API 主版本并提供应用依赖的接口，详见 [Flipper FAP 兼容性说明](https://developer.flipper.net/flipperzero/doxygen/apps_on_sd_card.html)。

1. 给 Flipper 装好 microSD 卡，用 [Flipper Mobile App](https://docs.flipper.net/zero/mobile-app) 通过蓝牙连接。
2. 进入 **Options → File Manager → apps → NFC**。文件管理器从 SD 卡的 `/ext` 开始。缺少目录时用 **＋ → Folder** 新建。
3. 选择 **＋ → Import**，从 iPhone 的“文件”中选择 `passport_check.fap`，等待传输完成。[iOS 端导入菜单](https://github.com/flipperdevices/Flipper-iOS-App/blob/dev/Flipper/iOS/UI/Options/FileManager/FileManagerListing.swift)
4. 在 Flipper 打开 **Apps → NFC → Passport Check 1.3**。遇到 API 不兼容时，先核对固件版本，用匹配的 SDK 重编译。此应用没有上架应用目录。

## 感应测试

选 **Test NFC link**，可以在输入护照信息前尝试激活芯片。取下护照套，远离其他卡片和金属，单独放平一本护照。中国电子普通护照的芯片在[封三，即封底内侧](https://ca.china-embassy.gov.cn/lsyw/lszj/hzlxz00/202307/t20230718_11114506.htm)。把 Flipper 背面贴近这页，每个位置保持约 5 秒再小幅挪动。测试不发送护照应用命令，不保存 UID 或任何身份资料。

看扫描结束后的结果，扫描时右上角的 NFC A / NFC B 只表示正在尝试的协议。测试不发送 BAC 认证命令，不读取证书。单独放一本护照，避免把其他卡的应答误认为护照。

| 结果 | 说明 |
| --- | --- |
| ISO 14443-4A ready 或 ISO 14443-4B ready | 已建立 NFC 连接。按 OK 进入护照信息录入，再执行实际查询 |
| A reply / no 4A link | 收到 Type A 初始响应，重新激活时没有建立 ISO-DEP 连接 |
| B reply / no 4B link | 收到 Type B 初始响应，下一行显示 ATQB 格式、ISO-DEP 标志、ATTRIB 超时或 CID 不符等原因 |
| No A/B reply | 约 30 秒内没有收到可识别的 A/B 响应。未锁定故障原因，无法据此判断芯片损坏或证书状态 |

若是 B，`ATTRIB 10  CID 0` 表示应答首字节为十六进制 10，缓冲区参数 MBLI 为 1，CID 为 0。该返回值可触发 [Flipper 官方固件 1.5.1 的 CID 判断](https://github.com/flipperdevices/flipperzero-firmware/blob/1.5.1/lib/nfc/protocols/iso14443_3b/iso14443_3b_poller_i.c#L143-L149)误判。可参见 [ST 的 ATTRIB 示例](https://www.st.com/resource/en/user_manual/um1084-cr95hf-development-software-stmicroelectronics.pdf#page=80)。测试画面只展示协议状态与该字节，不显示卡片标识。BAC 和主动认证属于其他阶段，无法用于判断 A/B 类型。

常规读卡优先使用固件原有 A/B 轮询。未连接时会交替延长场开启等待时间，并在后续 B 轮询中使用应用内的兼容实现，分开处理 MBLI 和 CID。保持位置至少 5 秒。此实现限单卡、106 kbit/s、CID 0、短命令，支持有界的分块和等待时间扩展。不会在 BAC 认证失败后自动重试。固件和系统 NFC 应用不受影响。

## 查一本护照

只读取你本人或经持有人同意检查的护照。进入 **Read passport**，参考照片页底部两行机读码的第二行，从左往右数，第一位算 1。

| 输入项 | 位置 | 格式 |
| --- | --- | --- |
| Passport no. | 第 1–9 位 | 9 个原样字符，包括填充符 `<` |
| Birth | 第 14–19 位 | 出生日期 YYMMDD |
| Expiry | 第 22–27 位 | 到期日期 YYMMDD |

用方向键选择字符，OK 输入，短按返回删除。填满每一项会自动换页。**Check MRZ** 最右列的数字应分别和第 10、20、28 位相同。若有误，用上下键选中对应行，按 OK 重填。选最下面一行按 OK 开始读卡，把 Flipper 背面贴近打开的中国电子普通护照封底内侧，读到芯片后保持不动。扫描时会轮流尝试 NFC-A 和 NFC-B。出现错误时，按 OK 回到核对页，再自行决定是否重试。

| 屏幕 | 含义 |
| --- | --- |
| 2026 match | 签名证书序列号和完整 DER 的 SHA-256 指纹都命中这 58 张之一 |
| Other CRL hit | 签发机构和序列号符合另两条吊销记录之一，未归入本次披露 |
| No match | 同签发机构，未命中这份历史快照。不能据此推断当前有效性 |
| Inconclusive | 签发机构、序列号吻合，但证书指纹不符，需进一步核实 |
| Out of scope | 无法匹配中国大陆这份清单的签发机构 |
| No result | 未完成查询，包括读卡失败、不支持的文件格式或无法唯一定位签名证书 |

结果页按 OK 查看证书 SHA-256。命中时可就签名证书向发证机关核实。**长按返回**清除本次查询并回到主菜单。主菜单短按返回退出。

## 兼容性和排查

- 修复部分中国护照将 EF.SOD 的 CMS 内容类型标成 `id-data` 导致的识别失败。遇到这个通用标记时会额外检查 LDS 结构、数据组编号和摘要列表，再匹配唯一签名证书。已在 [gmrtd 的 CN 样例](https://github.com/gmrtd/gmrtd/blob/main/document/sod_test.go#L200) 上复现旧版错误并验证修复。该样例没有打包进应用。
- 传输问题会显示步骤、状态字和返回长度。若显示 `BAC auth`，先对照三个机读码字段和校验位。若显示 `SOD / ...`，说明已进入证书解析阶段。排查只需要错误信息，不需要证件资料或核对页照片。

## 范围和隐私

- NFC 路径支持 TD3、BAC 与安全报文，只选择并读取 EF.SOD，不请求姓名、照片或指纹数据组。只支持 PACE 的芯片无法直接读取。没有自动尝试其他证件号或日期的逻辑。
- 应用不保存输入，不写日志或 SD 卡，不联网。读取成功会清空输入。失败后为方便手动修正会在内存中暂留输入，长按返回或闲置约两分钟可清空。输入及核对页会显示所填信息，注意屏幕旁观和远程投屏。
- 可选的 **Open SOD / DSC file** 仅用于已有文件，支持二进制 EF.SOD、去掉 77 外层的 CMS 和 DER 格式的单张签名证书，最大 8192 字节。原文件会留在 SD 卡。不要上传个人的 EF.SOD。只检查证书时，无法证明它来自哪本护照。
- 仅解析需要的 DER 结构。通过 CMS SignerInfo 按签发机构加序列号或 Subject Key Identifier 选择唯一签名证书。未做完整被动认证、证书路径或 CMS 签名验证。参阅 [ICAO 9303 第 10 部分](https://www.icao.int/publications/documents/9303_p10_cons_en.pdf) 与[第 11 部分](https://www.icao.int/publications/documents/9303_p11_cons_en.pdf)。
- 1.3 版已在 Flipper Zero 上实测读取和比对。自动化测试使用公开证书、合成数据和固定协议报文，覆盖 BAC、Type B 激活、分块读取和签名证书匹配。其他芯片和固件组合仍可能出现兼容性问题。
- 反馈问题时只需提供应用版本、固件版本、感应测试结果及错误代码。请勿提交护照照片、机读码、UID、EF.SOD 或含个人资料的截图。

## 名单和复现

- [ICAO PKD 的 CHN.crl](https://pkddownload2.icao.int/CRLs/CHN.crl) 第 13834 号，签发于 2026-11-29 16:06:37 UTC，下次更新时间 2027-02-27 16:06:37 UTC。这里固定为当时的 60 条记录，设备不自动更新。源地址的内容将随时间变化。
- [公开的签名证书指纹表](https://github.com/hannob/passportcerts/blob/main/README.md) 中签发机构为 China Passport Country Signing Certificate 的 58 条记录已整理到 `data/incident.csv`。原 README 的 Git blob 为 `e326f0f229af6af2c06669d9e670eace863036a6f73cb6c3c7e143c3fc9241b1`。测试样本 `tests/public_dsc.pem` 是其中一张公开证书，不含任何持证人信息。
- `data/csca.der` 取自 [德国 BSI Master List](https://www.bsi.bund.de/SharedDocs/Downloads/DE/BSI/ElekAusweise/CSCA/GermanMasterList.zip?__blob=publicationFile) 的 2026-12-03 版本。原始 .ml 文件 SHA-256 为 `314405f53100cc903008e083428a0cba71c9339a515fbcf2199a386a554400c5`。取证书时以 BSI HTTPS 下载为信任来源，检查了 CMS 内容签名，未另行建立德国签名证书的信任链。生成脚本固定三份输入的摘要，核对 CSCA 自签名、CRL 签名、签发机构、密钥标识和 58 条记录的包含关系。
- [ICAO 对 DSC 和 CRL 的说明](https://www.icao.int/icao-pkd/epassport-basics)及[中国不同签发地区的区分](https://www.icao.int/icao-pkd/frequently-asked-questions)。

### 从源码构建

在本目录执行，需 Python 3.12、主机 C 编译器和首次下载工具链的网络。已有 `app/snapshot.h` 时，只构建 FAP 可直接在 `app` 目录运行匹配版本的 uFBT。

```sh
python3.12 -m venv .build-env
. .build-env/bin/activate
python -m pip install -r requirements-dev.txt
export UFBT_HOME="$PWD/.ufbt"
ufbt update --hw-target f7 --url https://update.flipperzero.one/builds/firmware/1.5.1/flipper-z-f7-sdk-1.5.1.zip
python tools/make_list.py --check
python tests/test_app.py
(cd app && ufbt)
python tests/arm_smoke.py
```

构建产物在 `app/dist/passport_check.fap`。上述命令固定使用官方 F7 SDK 1.5.1，[固件目录](https://update.flipperzero.one/firmware/directory.json)给出的 SDK 包 SHA-256 为 `dfde39df32ba8a9789b26afc1d702579ad8399a1c285770637cfe3287b2e2ffe`。也可以用 `ufbt update --hw-target f7 --local /path/to/flipper-z-f7-sdk-1.5.1.zip` 导入已下载的 SDK。链接顺序可能随构建环境变化，Release 的文件校验值只对应发布的安装包。

测试在主机编译同一套 C 源码，用 ICAO 附录 D 的测试向量和合成文件验证 BAC、消息完整性、EF.SOD 读取、签名证书选择、异常和清单匹配。重建清单时运行 `python tools/make_list.py`。更新历史快照需独立复核来源和范围，不能直接用实时 CRL 覆盖。

## 致谢与许可证

- 感谢 **Hanno Böck** [披露问题并整理受影响的签名证书](https://github.com/hannob/passportcerts/blob/main/README.md)，以及 **ICAO PKD** 和德国 **BSI** 提供公开的吊销清单和证书资料。
- 感谢 [Flipper Devices](https://github.com/flipperdevices/flipperzero-firmware)、[Mbed TLS](https://github.com/Mbed-TLS/mbedtls) 和 [gmrtd](https://github.com/gmrtd/gmrtd) 的维护者提供开发工具、密码库和兼容性样例。相关手机端项目可参考 **cyyself** 的 [PassportChecker](https://github.com/cyyself/PassportChecker)。
- 项目由 [ElgoogUdiab](https://github.com/ElgoogUdiab) 维护，开发与测试使用了 OpenAI Codex。欢迎按[贡献指南](CONTRIBUTING.md)反馈问题或提交改进。

本项目的原创代码和文档使用 [MIT 许可证](LICENSE)。`app/vendor/` 中的 Mbed TLS v3.6.2 文件保留[上游许可](app/vendor/LICENSE)，本次分发采用 Apache-2.0 选项。公开证书、吊销清单及其他第三方资料各自适用原有条款，详见[第三方来源与许可说明](THIRD_PARTY_NOTICES.md)。
