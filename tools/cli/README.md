# MOD124 模型 CLI · Windows

完整解压后，在 `pvz-cli.exe` 所在目录打开 PowerShell。独立程序自带运行环境，无需安装 Python。保留 `_internal`、`resources` 和原生引擎在同一目录。

```powershell
.\pvz-cli.exe --version
.\pvz-cli.exe
```

看到 `"event":"ready"` 后，每行发送一个 UTF-8 JSON 对象，等待一行响应。可选字段 `id` 会原样返回。这里先查高坚果，再开一局快速、高压、随机模式。

```json
{"id":1,"cmd":"inspect","kind":"plant_buffs","seed":23}
{"id":2,"cmd":"new_run","mode":2,"tier":4,"random_buffs":true}
{"id":3,"cmd":"observe","summary":true}
```

若只想查看功能，输入 `{"cmd":"tools.list"}`。输入 `{"cmd":"quit"}` 正常退出。需要保留进度时先发送 `{"cmd":"save"}`。

## 开局参数

| 参数 | 含义 |
|---|---|
| `mode` | 0 完整 25 关，1 普通 10 关，2 快速 5 关，3 无尽。前三种默认追加僵王终章 |
| `tier` | 1 休闲，2 轻松，3 标准（默认），4 高压，5 噩梦 |
| `random_buffs` | 支持 true、false、1、0。默认关闭。开启后个人、团队、僵尸三个增益阶段自动抽取，个人与团队数量翻倍。仍需解锁植物和选出战卡 |
| `scene` | 无尽的起始场景，0 至 4 依次为白天、夜晚、泳池、迷雾、屋顶 |
| `scale`、`tempo` | 出怪量 0/1/2/3 对应半量、标准、双倍、四倍。波间隔 0/1/2 对应快、标准、慢 |
| `first_wave` | 0 等 30 秒，1 等 18 秒，2 等 60 秒 |
| `plant_zombies` | 0 关闭，1 从开局启用，2 夜晚起启用 |
| `ladder` | 0 用场景预设，1/2/3/4 使用 ×1/×1.2/×1.5/×2。无尽保留独立成长 |
| `zombie_buffs_per_scene`、`speed_tier` | 每场景 0 至 2 条僵尸强化。移速档位 0/1/2 对应无增长、每换场 +3%、+5% |
| `buff_multiplier` | 个人增益次数倍数，1 至 3。随机模式再乘 2 |
| `boss_flags` | 常规首领 0/1/2，开启终章再加 4。例如 6 表示首领档位 2 且开启终章。无尽只接受 0/1/2，分别关闭或每 10/5 关一次 |
| `difficulty` | 兼容旧版 CLI 的 0 至 2 档参数。传入后沿用旧版计算和开局默认值。新脚本用 `tier`，不要同时传入两者 |

未指定的高级选项跟随预设。高压首波 30 秒、换场生命约 ×1.50，噩梦首波 18 秒、生命约 ×1.65。两档的出怪点数每换场约 ×1.33。`state.run` 提供当前档位、首波秒数、个人实际倍数、个人和团队增益、僵尸强化。`hp_permille` 与 `spawn_permille` 为相对白天的场景千分比，未计入额外强化或顺位倍率。

## 逐步操作

1. `observe` 返回 `phase` 和 `action_types`。有弹窗先看 `state.dialogs` 和 `state.controls`。摘要模式会省去实体数组与控件列表。
2. 出现 `state.choice` 时，按 `items` 返回的下标选择，-1 表示放弃。可以用 `{"cmd":"choice","index":0}`。用 `act` 传入实际 `choice_id` 或 `board_id` 可以拦截过期操作。
3. 选卡页要等 `chooser.interactive` 为真且 `in_flight` 为 0。用 `seed` 选卡。达到 `required` 后用 `start`。小卡池可能自动填充。
4. 战斗时读取 `board` 的阳光、波次、可用卡槽和实体。行、列、槽位、候选下标从 0 开始。坐标点击使用 800×600 游戏画布。
5. 关间出现 `difficulty_choice` 时，发送 `{"cmd":"next_difficulty","tier":4}` 切到高压。传 0 沿用当前设置。联机仅房主可以调档。

| 命令 | 字段及用途 |
|---|---|
| `state`、`observe` | 完整查询或带阶段提示的查询。后者可加 `summary:true` |
| `step`、`advance` | `frames` 为 0 到 10000。后者按 `events` 提前停止。位值 1 弹窗、2 过关、4 掉落物、8 敌人接近。可相加，默认 15，传 0 只按帧数或切换草坪停止 |
| `inspect`、`plant_buffs` | 前者带 `kind:"plant_buffs"`。都传入 `seed` 0 至 48，返回 `details.buffs`。高坚果 23、忧郁菇 42、模仿者 48 |
| `choice`、`reroll` | 候选 `index` 或重摇锁定的 `locked_index`，-1 不锁定，保留原费用 |
| `seed`、`start` | 普通选卡 `seed` 0 至 47，开始战斗。模仿者的选择弹窗可通过原生控件操作 |
| `plant`、`shovel` | `row`、`col`。种植还要传卡槽 `slot` |
| `collect`、`cob` | 收取 `coin_id`。玉米炮指定 `plant_id`、`row`、`col` |
| `pause`、`menu` | `enabled:1` 暂停，0 继续。`menu` 通过游戏入口退关 |
| `click`、`key` | `x`、`y`、`button` 1 左键或 -1 右键。键盘用 `key` 传 Win32 虚拟键码 |
| `screenshot` | PNG 保存在数据目录的 `screenshots/帧号.png` |
| `team_vote`、`zombie_vote` | 团队票传启用控件的 `value` 作为 `index`。僵尸投票看 `state.zombie_vote.items`。两者 -1 弃权 |
| `save`、`continue`、`saves`、`profile` | 保存、按 `mode` 继续、列举无尽槽、菜单中按 `profile_id` 切换档案。无尽可用 `scene` 与十进制字符串 `slot` 指定存档 |
| `quit` | 结束会话并释放档案锁 |

供脚本或模型使用的组合指令如下。用当次响应的真实 ID 替换示例数值。

```json
{"cmd":"act","action":"choice","choice_id":1,"index":0}
{"cmd":"act","action":"plant","board_id":1,"slot":0,"row":2,"col":0}
{"cmd":"tools.register","name":"wait_drop","steps":[{"cmd":"advance","frames":"$n","events":7}]}
{"cmd":"tools.call","name":"wait_drop","args":{"n":600}}
{"cmd":"tools.remove","name":"wait_drop"}
{"cmd":"sequence","steps":[{"cmd":"step","frames":15},{"cmd":"observe","summary":true}]}
```

`act` 的 `control` 动作可以按 `control_id`、完整 `label` 或两者精确匹配启用的按钮。同步弹窗可能返回 `pending:true`，继续发指令处理弹窗即可。每个会话可注册 32 个流程，单个 `sequence` 最多 24 步。切换草坪、新弹窗、停止事件或失败会中断本次序列，查看 `completed` 和 `remaining`。

## 联机

全队使用 MOD124。包内有局域网托管程序。在单独的终端运行 `.\resources\pvz-lan-host.exe -private -port 27777`，再从两个独立 CLI 会话分别建房和加入。第二个会话要指定单独的 `--data-root`。把示例房号替换成房主 `state.network.room` 的值。

```json
{"cmd":"room_host","server":"127.0.0.1","port":27777}
{"cmd":"room_join","server":"127.0.0.1","port":27777,"room":"ABCD"}
```

上面两行分属两个进程。也可以用 `host`、`join` 直连，默认端口 27888。房间内可用 `swap` 或 `gift_sun` 指定 `seat`，用 `swap_answer`、`start_answer` 传 `accept` 0 或 1。`room_role` 的 `role` 1 参战、2 观战。选卡确认用 `ready` 的 `enabled` 1 或 0。菜单中用 `disconnect` 断开。联机时空闲也会驱动游戏时钟，单人时空闲停帧。

## 档案与示例

默认数据根目录为包内 `cli-data`，首次启动会创建。可用 `--data-root "C:\PvZData"` 指定包含 userdata 子目录的位置。同一数据目录一次只允许一个 CLI。显式使用 `--shared-data` 才会自动选择本机图形版的数据目录，先正常退出图形版。每次启动前会将已有 userdata 复制到该目录的 `cli-backups`。普通闯关按原生检查点恢复，无尽支持原生草坪存档。不同版本的进度请先备份再尝试读取。

运行 CLI 只需要完整包。想查看自动操作的例子可以阅读 `example_agent.py`。有 Python 3.10 以上环境时运行 `python .\example_agent.py`，脚本会用临时档案开局、自动选择、尝试种植并结束。指定一个新的目录如 `python .\example_agent.py .\example-data` 即可保留截图和进度。

本包使用 Windows 桌面会话、Win32 与 DirectDraw。图形窗口位于独立桌面。无需手动点击，也没有安卓或原生 Linux 启动程序。
