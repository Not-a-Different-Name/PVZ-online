# PvZ Online · Android

**MOD124 · 泰山压顶与五档难度**　[版本说明与校验文件](https://github.com/Not-a-Different-Name/PVZ-online/releases/tag/mod124-full-20261229)

Windows 和 Android 可以一起守草坪。每个人守自己的场地，漏掉的僵尸会交给下一位参战队友。参战和观战共用 6 个席位，推荐 3–5 人组队。

**[下载 Android APK](https://github.com/Not-a-Different-Name/PVZ-online-android/releases/download/mod124-full-20261229-android/PvZ-Online-MOD124-TowerSlam-20261229-arm64.apk)** · [Android 完整 ZIP](https://github.com/Not-a-Different-Name/PVZ-online-android/releases/download/mod124-full-20261229-android/PvZ-Online-MOD124-TowerSlam-20261229-Android.zip) · [Windows 队友下载](https://github.com/Not-a-Different-Name/PVZ-online/releases/download/mod124-full-20261229/PvZ-Online-MOD124-TowerSlam-20261229-PC.zip)

需要 Android 7.0 或更高版本和 ARM64 设备。APK 可直接安装，ZIP 内另附说明和校验清单。更新同签名版本时请覆盖安装，先卸载会丢失本地数据。

联机时切到其他应用，游戏会通过前台服务保持房间连接。回到游戏可以继续使用原席位。系统强制结束进程或长时间断网仍可能断线。

[安卓文件 SHA-256](https://github.com/Not-a-Different-Name/PVZ-online-android/releases/download/mod124-full-20261229-android/SHA256SUMS)

更新前请保存退出并备份存档。

**夸克网盘 v0.9**　[Windows 压缩包](https://pan.quark.cn/s/1acdaddd6839) · [安卓压缩包](https://pan.quark.cn/s/d8f9c7f8fc3d)。游戏主菜单也可点「游戏更新」→「重新获取」查看最新链接。

**GitHub 备用下载**　[MOD124 双端发布页](https://github.com/Not-a-Different-Name/PVZ-online/releases/tag/mod124-full-20261229)。联机请全队统一使用同一批客户端，网盘 v0.9 与 GitHub MOD124 的跨包联机兼容性尚未核实。

文件名带「Source code」的压缩包供开发使用。

[Windows 源码](https://github.com/Not-a-Different-Name/PVZ-online/tree/pvz-online) · [Android 独立仓库](https://github.com/Not-a-Different-Name/PVZ-online-android/tree/android-port) · [主仓 Android 分支](https://github.com/Not-a-Different-Name/PVZ-online/tree/android-port)

## MOD124 更新

- **高坚果「泰山压顶」**　种植冷却减至 15 秒。生命首次降至 75% 或以下时体型翻倍，有目标后跳起砸击，对落点及周围八格的每只敌人造成等于自身剩余生命的伤害，随后退场。
- **五档难度**　休闲、轻松、标准、高压、噩梦可选。高压首波等待 30 秒，噩梦等待 18 秒。默认换场时，两档的僵尸生命和护具分别约乘 1.50 和 1.65。
- **随机模式**　在「更多设置」开启后，个人、团队和僵尸增益都由系统抽取，个人和团队增益数量翻倍。解锁植物和出战选卡仍由玩家决定。
- **植物与团队增益**　孤立的「嘉豪菇」戴上路障，伤害变为四倍。「越战越勇」按同行敌人数放大豌豆并增加伤害，每只加 15%。「终极对决」给当前植物的兼容专属增益各加一层，同时获得四条随机僵尸强化。
- **保龄球与首领**　拿到保龄球转换增益后，可抽到沿种植列上下滚动 10 秒的「纵向保龄球」。修复模仿者保龄球停住、僵王回血后反复抬头的问题。巨人获得投掷强化后，生命降到 75% 即可投掷，有 10% 概率扔出房车。

## 怎么和朋友开一局

1. 在「在线房间」创建房间，点「复制房号」或「复制邀请」发给队友。加入时输入四位房间码。
2. 想调整防守顺序，打开「顺位与换位」向队友申请。对方答复后，房间会显示结果并刷新漏怪接力顺序。
3. 由房主开始游戏。想直接找队友，可用「一键匹配」选择快速 5 关、标准 10 关或完整 25 关。至少两名在线玩家参战后，房主即可开局。

### 怎么看顺位

**看名字左侧的顺位和下方的「漏怪接力」。** P 号标识席位。图中 P4 先守，接下来是 P2 和 P5。观众、等待下一关和离线保留的席位都跳过。

![电脑端示例房间，换位完成后漏怪按 P4、P2、P5 的顺序接力](https://raw.githubusercontent.com/Not-a-Different-Name/PVZ-online/mod124-full-20261229/release/mod120-room/room.png)

### 僵王终章怎么开

| 开局方式 | 终章规则 |
| --- | --- |
| 单人闯关、支持终章的自建房 | 默认开启。开局前可在「高级选项 → 本机操作与终章」关闭。 |
| 一键匹配 | 固定开启。快速、标准、完整模式分别在第 6、11、26 关迎战僵王。 |
| 连接不支持终章 | 选项显示「不可用」。 |

终章在常规关卡后追加黑夜屋顶战。联机时全队共同削减僵王血量。自建中继请使用 [MOD124 配套版本](https://github.com/Not-a-Different-Name/PVZ-online/releases/download/mod124-full-20261229/PvZ-Relay-MOD124-Linux-amd64.zip)。

## 其他常用功能

- **撤销植物增益**　战斗中进入「增益 → 植物增益」，确认后移除所选词条的全部自有层数。每局一次，续档保留使用记录。
- **逆势反攻**　每种已生效的僵尸强化使全队植物伤害提高 15%。同种强化叠多层只计一次。
- **迅捷**　从第一至第五场景依次增加 0%、10%、20%、30%、40% 移速，僵王关增加 50%。
- **队伍统计**　总伤害、首领伤害和支援卡实际消耗的阳光可以同表查看，也可切换本关和本局。

## 对局中常用的操作

- **观战和补位**　中途加入时先观战，可在允许的时点切换参战。战斗中从「队友 → 玩家 → 观战」临时看另一块草坪时，自己的战斗仍会继续。每 5 秒自动刷新一次，手动刷新间隔为 2 秒。
- **队友支援**　在「队友」里求阳光、切换接收支援，或点名字送阳光和支援卡。准备阶段可借植物。支援卡包括樱桃、寒冰菇、辣椒和南瓜。
- **无尽续档**　选择「继续存档」后由房主选局。全队恢复共同的开局档，缺档的玩家按补位规则加入。自定义规则和续档请用普通房间。
- **团队投票**　完成前置选择后即可投票。局内从「增益 → 全队增益」查看名称、层数和效果。
- **种植规则**　闯关紫卡可直接种，玉米加农炮仍需满足占格条件。睡莲、海蘑菇和香蒲可种在普通草地上，海草上陆需要「旱地缠刺」。屋顶需满足底座规则。

## Android 开发

目标平台为 arm64-v8a，最低 API 24。使用 Android SDK 36、NDK 28.2.13676358、CMake 3.22.1 和 Gradle 8.12。移植背景和历史配置见 [开发文档](DEVELOPMENT.md)。

[独立仓库发布页](https://github.com/Not-a-Different-Name/PVZ-online-android/releases/tag/mod124-full-20261229-android) 提供同一份 APK。提交 Android 改动请选择 android-port 分支。

[本次源码清单与校验](https://github.com/Not-a-Different-Name/PVZ-online/blob/mod124-full-20261229-android/release/mod124/README.md) · [往期玩法说明](https://github.com/Not-a-Different-Name/PVZ-online/blob/2e174e0b9bfa9574b55c652676cbbb485fbf6209/README.md) · [全部发布记录](https://github.com/Not-a-Different-Name/PVZ-online/releases)

感谢 [re-plants-vs-zombies](https://github.com/Patoke/re-plants-vs-zombies) 和 [PvZ-Portable](https://github.com/wszqkzqk/PvZ-Portable) 的贡献者。游戏素材和商标归各自权利人所有。源码与第三方组件请遵循各自许可，详见 [LICENSE](LICENSE)。

[支持作者](https://afdian.com/a/pvzol) · [B 站主页](https://space.bilibili.com/491197058)
