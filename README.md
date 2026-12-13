# PvZ Online · Windows

**MOD120 · 房间顺位与僵王终章**　[版本说明与校验文件](https://github.com/Not-a-Different-Name/PVZ-online/releases/tag/mod120-room-20261128)

Windows 和 Android 可以一起守草坪。每个人守自己的场地，漏掉的僵尸会交给下一位参战队友。参战和观战共用 6 个席位，推荐 3–5 人组队。

| 平台 | 下载 | 如何开始 |
| --- | --- | --- |
| Windows | [完整 ZIP](https://github.com/Not-a-Different-Name/PVZ-online/releases/download/mod120-room-20261128/PvZ-Online-MOD120-RoomFinale-20261128-PC.zip) | 完整解压，双击「启动游戏.bat」。 |
| Android 7.0 及以上 · ARM64 | [直接安装 APK](https://github.com/Not-a-Different-Name/PVZ-online/releases/download/mod120-room-20261128/PvZ-Online-MOD120-RoomFinale-20261128-arm64.apk) · [含说明的 ZIP](https://github.com/Not-a-Different-Name/PVZ-online/releases/download/mod120-room-20261128/PvZ-Online-MOD120-RoomFinale-20261128-Android.zip) | 使用同一签名的旧版可直接覆盖安装。 |

更新前请保存退出并备份存档。全队建议使用同一批 **RoomFinale 20261128** 客户端。文件名带「Source code」的压缩包供开发使用。

[Windows 源码](https://github.com/Not-a-Different-Name/PVZ-online/tree/pvz-online) · [Android 独立仓库](https://github.com/Not-a-Different-Name/PVZ-online-android/tree/android-port) · [主仓 Android 分支](https://github.com/Not-a-Different-Name/PVZ-online/tree/android-port)

## 怎么和朋友开一局

1. 在「在线房间」创建房间，点「复制房号」或「复制邀请」发给队友。加入时输入四位房间码。
2. 想调整防守顺序，打开「顺位与换位」向队友申请。对方答复后，房间会显示结果并刷新漏怪接力顺序。
3. 由房主开始游戏。想直接找队友，可用「一键匹配」选择快速 5 关、标准 10 关或完整 25 关。至少两名在线玩家参战后，房主即可开局。

### 怎么看顺位

**看名字左侧的顺位和下方的「漏怪接力」。** P 号标识席位。图中 P4 先守，接下来是 P2 和 P5。观众、等待下一关和离线保留的席位都跳过。

![电脑端示例房间，换位完成后漏怪按 P4、P2、P5 的顺序接力](https://raw.githubusercontent.com/Not-a-Different-Name/PVZ-online/mod120-room-20261128/release/mod120-room/room.png)

### 僵王终章怎么开

| 开局方式 | 终章规则 |
| --- | --- |
| 单人闯关、支持终章的自建房 | 默认开启。开局前可在「高级选项 → 本机操作与终章」关闭。 |
| 一键匹配 | 固定开启。快速、标准、完整模式分别在第 6、11、26 关迎战僵王。 |
| 连接不支持终章 | 选项显示「不可用」。 |

终章在常规关卡后追加黑夜屋顶战。联机时全队共同削减僵王血量。自建中继请使用 [MOD120 配套版本](https://github.com/Not-a-Different-Name/PVZ-online/releases/download/mod120-room-20261128/PvZ-Relay-MOD120-Linux-amd64.zip)。

## MOD120 还有哪些变化

- **撤销植物增益**　战斗中进入「增益 → 植物增益」，确认后移除所选词条的全部自有层数。每局一次，续档保留使用记录。
- **逆势反攻**　每种已生效的僵尸强化使全队植物伤害提高 15%。同种强化叠多层只计一次。
- **迅捷**　从第一至第五场景依次增加 0%、10%、20%、30%、40% 移速，僵王关增加 50%。
- **队伍统计**　总伤害、首领伤害和支援卡实际消耗的阳光可以同表查看，也可切换本关和本局。
- **安卓后台联机**　切换应用时会尝试保持房间连接，回到游戏后可继续使用原席位。

## 对局中常用的操作

- **观战和补位**　中途加入时先观战，可在允许的时点切换参战。战斗中从「队友 → 玩家 → 观战」临时看另一块草坪时，自己的战斗仍会继续。每 5 秒自动刷新一次，手动刷新间隔为 2 秒。
- **队友支援**　在「队友」里求阳光、切换接收支援，或点名字送阳光和支援卡。准备阶段可借植物。支援卡包括樱桃、寒冰菇、辣椒和南瓜。
- **无尽续档**　选择「继续存档」后由房主选局。全队恢复共同的开局档，缺档的玩家按补位规则加入。自定义规则和续档请用普通房间。
- **团队投票**　完成前置选择后即可投票。局内从「增益 → 全队增益」查看名称、层数和效果。
- **种植规则**　闯关紫卡可直接种，玉米加农炮仍需满足占格条件。睡莲、海蘑菇和香蒲可种在普通草地上，海草上陆需要「旱地缠刺」。屋顶需满足底座规则。
- **电脑快捷键**　V、R 和数字键用于观战，H、J 切换血量显示。

## Windows 开发

使用 Visual Studio 2022 的 MSVC x86 工具链，以 CMake 和 Ninja 构建 Release。将 [源码依赖包](https://github.com/Not-a-Different-Name/PVZ-online/releases/download/mod120-room-20261128/PvZ-Online-MOD120-Source-Dependencies.zip) 解压到源码目录的上一级，让 third_party 与源码目录并列。

脚本操作可参考 [Windows CLI 使用说明](https://github.com/Not-a-Different-Name/PVZ-online/blob/mod120-room-20261128/tools/cli/README.md)。CLI 单独发布，其版本和可用命令以对应的发布说明为准。

[本次源码清单与校验](https://github.com/Not-a-Different-Name/PVZ-online/blob/mod120-room-20261128/release/mod120-room/README.md) · [往期玩法说明](https://github.com/Not-a-Different-Name/PVZ-online/blob/c753ede501182fb1133a072258cf32644ec27cac/README.md) · [全部发布记录](https://github.com/Not-a-Different-Name/PVZ-online/releases)

感谢 [re-plants-vs-zombies](https://github.com/Patoke/re-plants-vs-zombies) 和 [PvZ-Portable](https://github.com/wszqkzqk/PvZ-Portable) 的贡献者。游戏素材和商标归各自权利人所有。源码与第三方组件请遵循各自许可，详见 [LICENSE](LICENSE)。

[支持作者](https://afdian.com/a/pvzol) · [B 站主页](https://space.bilibili.com/491197058)
