#include "RunBuffs.h"
#include "../ModText.h"
#include <string>

// 说明文案中英各一份（语言批 2026-10-03 起），取用时按 ModText::IsChinese 择一；
// 绘制走宽字符路径（位图字体没有中文字形）。
// 按钮上的名字（mName）各语言同字（英文），仍走位图字体；2026-10-11 起表行另带中文名
// （mNameZh）——词条查看器中文档显示（GetRunChoiceDisplayName），按钮与图鉴标题不动。
// 数值列要和 mDesc 里的百分比对得上，改一边就改另一边；封顶条目的上限后缀
// 由 GetRunChoiceDesc 按 mMaxStacks 机械追加，别手写进 mDesc。
// 结构体尾部省略的字段 = mMaxStacks 0（无限）、mMultiplicative false（线性）。
// 2026-10-03（方案 §三 定案）：全局 8 条整表重标——火力 30%、扎根 50%、丰饶封顶 4、
// 急袭/速种改叠乘 ×0.8、储备 50、天降封顶 4、爆破不变。
// 2026-10-04（用户指令，见 docs/07 批五）：扎根每层 +50% → +150%，与六条单株血量行
// （批二统一 +150%/层）对齐——至此全部血量成长行每层数值统一 1.5。
// 2026-10-04 批 18：追加第 9 条「Precision 所有伤害 +15%」（id 8；挂点 Zombie::TakeDamage
// 总入口，乘性叠在火力基数之上）——全局表 8→9 条，单株 id 全体右移 1（检查点 v6 迁移）。
// 2026-10-04 批七（用户指令，见 docs/07 同日条目）：三处表改动——
//   ① 扎根每层 +150% → +75%（全局血量行；单株血量行保持 +150%/层 不动——用户定案
//      「只改扎根」）；
//   ② 坚果墙/高坚果两行「血量 +150%/层」整条换「巨人砸击时像地刺王一样耐砸（每次
//      -200 血）」（1 层成型）——与批 18 大蒜同机制、伤害不同（大蒜每次 -50）：
//      Zombie.cpp 巨人砸击分支按株给伤害，砸空才被吃掉（坚果 4000 血 = 挨 20 次、
//      高坚果 8000 = 挨 40 次）；
//   ③ 地刺王行「攻击间隔 ×0.75/层（至多 3 层）」整条换「血量 +200%/层（至多 3 层）」，
//      走 HEALTH 通挂点（Plant.cpp:484），无需新代码。
//   （同批还有非表项：末位顺位乘数 ×1→×2，见 Board.cpp 与 docs/03 §5.37；MOD_BUILD 29→30。）
// 2026-10-05 批八（用户指令，见 docs/07 同日条目）：灰烬/一次性族四项——
//   ① 全局「Demolition 爆破」+30% → +60%/层（一次性植物伤害）；
//   ② 樱桃/土豆雷/毁灭菇三行半径 +25% → +50%/层（只动表值与 desc，代码挂点原样；
//      其中毁灭菇那条已在批八b 整条换掉、半径还原 250——见下方批八b 注）；
//   ③ 寒冰菇行 +2 秒/层 → +4 秒/层（Zombie::HitIceTrap 钩子 200→400 帧/层）；
//   ④ 窝瓜行「压击处眩晕 +2 秒/层」整条换「砸击次数 +2/层」——UpdateSquash 改多段砸击
//      （落地还有余额就起身再砸，共 1+2n 次），原 DoSquashDamage 的 ApplyButter 挂点删。
//   （同批 MOD_BUILD 不进位：纯表值与单机表现，无协议影响。）
// 2026-10-05 批八b（用户指令，见 docs/07 同日条目）：毁灭菇行整条换「爆炸造成 50000 伤害」
//   （只可选 1 层）——取代批八 ② 的毁灭菇半径条目。Board::KillAllZombiesInRadius 与
//   Zombie::ApplyBurn 加直伤基数覆写参数（0 = 默认 1800）；覆写只换基数（厚血目标改吃
//   50000、薄血目标照旧烧死保味），全局「爆破」乘数照常叠乘。
// 2026-10-06（用户指令，见 docs/07 同日条目）：「天降」行整条重做——「天上掉阳光间隔
//   −20%/层、至多 4 层」→「夜晚/迷雾关也降阳光 + 降阳光速率 ×4、只可选 1 层」。
//   消费走专口 LawnApp::RunSkySunAtNight / RunSkySunIntervalMul，二值口径：层数 ≥1 即生效、
//   不看叠了几层（旧档这条带 2~4 层的与 1 层同效，不追溯削减——同忧郁菇上限 2→1 先例）；
//   数值列 −0.75×1 层 = ×0.25 只作文档，与 desc 的「×4」互为倒数（不参与 RunBuffMul 的
//   逐层公式——照公式旧档 4 层会出负数）。挂点 = Board.cpp 的 mSunCountDown 两处
//   （InitLevel 初始 / UpdateSunSpawning 重置）与 UpdateSunSpawning 的 StageIsNight 门。
// 2026-10-06（用户指令，见 docs/07 同日条目）：「储备」（全局原 id 5）删除——全局表 9→8 条，
//   单株 id 由「9 + 下标」全体左移 1 变「8 + 下标」（检查点 v8 迁移，RunState::Load）；
//   开局阳光改按上座顺位给（LawnApp::OnlineStartSunBonus，挂点 Board::InitLevel），不再走本表。
// 2026-10-09 权重批（docs/07 同日条目）：两表加稀有度档位（末列，§8.2/§8.7 定稿）；
//   数值对齐八处 + 两条整条重做——丰饶 −20%→−15%、小喷菇 +2→+1 颗/层、大喷菇 ×0.25→×0.5、
//   三线 cap2→cap1、南瓜头/保护伞 cap3→cap2、地刺王 +200% cap3→+150% cap2（血量族统一，
//   覆盖批七③）、×0.75 冷却族五条（辣椒/海蘑菇/磁力菇/吸金磁/加农炮）统一 ×0.8、
//   向日葵/阳光菇/双子整条重做「丰收：25% 概率多产 1 阳光/层 cap2」、土豆雷整条重做
//   「震雷：爆炸眩晕 2 秒/层 cap2」。金盏花/吸金磁 1★ 冻结（钱无用途，§8.3）。
// 2026-10-09 审计批（docs/07 同日条目）：花盆/睡莲血量行删条——不进抽取池（300 血底子
//   ≈ 无感，§8.6 评审同口径先例），表行与挂点保留供存量档生效（id 空间/检查点不动，
//   见 RunPlantUpgradeInPool）；路灯花「照亮 +1 格」2★→1★（雾关外死格不配中档）。
// 2026-10-09 全局批（用户逐条过堂定案，见 docs/07 同日条目）：全局 8 条六处——
//   ① 丰饶：产阳光间隔 −15%/层线性 → ×0.75/层叠乘（cap4 不变）——叠乘口径天然安全
//      （线性若给到 25%/层，4 层会推到 0）；4 层 = 产出速度 ×3.16，配得上 3★；
//   ② 急袭：×0.8/层 → ×0.75/层（∞ 不变；每层等效 DPS +33%）——3★ 头部强度拉满；
//   ③ 天降：降阳光速率 ×4 → ×3（消费端 LawnApp::RunSkySunIntervalMul 常量同步改）；
//   ④-⑥ 降档：扎根 2★→1★（+75%/层 广而慢，够不着中档）、爆破 2★→1★（只影响
//      一次性植物一族，场景窄）、精准 2★→1★（与火力同轴、只有一半效力）。
//   未动：火力/速种（数值与档位）、天降档位。
// 2026-10-09 经济批（用户逐条过堂定案，见 docs/07 同日条目）：经济线 8 条——
//   ① 向日葵「丰收」重做：种下立即产 1 次阳光 + 每轮 50% 概率多产 1 阳光（只可选 1 层）。
//      「种下即产」= PlantInitialize 把首轮计时压 0（下一帧裁决即落币）；50% 落币在
//      UpdateProductionPlant 向阳花分支；概率是「每轮掷一次」口径（不是每枚各掷）。
//   ② 阳光菇由概率多产改速度轴：产阳光间隔 ×0.75/层（至多 2 层叠乘）——初始等待与
//      周期重置两处都乘（口径同丰饶，「间隔型」漏一处首轮就不缩短）。
//   ③ 双子向日葵由概率多产改加量轴：每轮固定多产 2 阳光/层（至多 2 层），无条件落币。
//   ④ 墓碑吞噬者删条不进池（效用窄，用户令删）——表行与挂点保留供存量档。
//   未动：咖啡豆（+25/层）、卷心菜（0 费）、金盏花/吸金磁（钱无用途继续冻结，§8.3）。
// 2026-10-09 经济权重批（用户拍板，见 docs/07 同日条目）：加经济系数 e=3——与全局 k 同构的
//   独立旋钮，权重 = 档位基值 × (全局 ? k : 1) × (经济条 ? e : 1)（见 GetRunChoiceWeight）。
//   作用清单 8 条（IsEconomyRunChoice）：产阳光三件套（向日葵/阳光菇/双子）+ 丰饶/速种/天降
//   + 咖啡豆/卷心菜；金盏花/吸金磁不列（冻结条保持照旧，用户令）。三件套每屏出现率
//   7.7% → ~17%、一局期望 ~2.3 → ~5.4 张（普通档 29 屏口径，§8.7 静态表同步重算）。
// 2026-10-09 晚实机反馈批（用户三条，见 docs/07 同日条目、docs/03 §5.56）：
//   ① 三选一屏列顶画稀有度星标（全档；3★ 金、1★/2★ 灰，同图鉴口径，旧「只标 3★」作废）
//      ——纯 UI，RunPickDialog.cpp（本表不动）。
//   ② 仙人掌「Prickly」：+1 只/层、cap 2 → 尖刺无限穿透、cap 1（弹体标记 -1，Fire 预置）。
//   ③ 天降：降阳光速率 ×3 → ×2（消费端 LawnApp::RunSkySunIntervalMul 常量 1/3 → 1/2）。
// 2026-10-09 夜（用户续令，同上见证）：小喷菇「Spore Volley」+1 → +2 颗/层（层数 ×2
//   特判，见 Plant.cpp Fire 多发段）、档位 3★ → 2★（用户：「三星词条过弱」）；窝瓜
//   「Heavy Squash」层数上限 2 → 无限（cap 0，消费端 2×层数 余额预置无需改动）。
// 2026-10-09 深夜·稀有度质变口径批（用户拍板「3★ = 单条质变、纯数值放大无论多大不算」，
//   全池重定，见 docs/07 同日条目）：
//   ① 降 2★ 5 条：豌豆 0（Pea Volley）/双发 7/三线 18/机枪 40/西瓜 39——纯数值放大；
//   ② 升 3★ 1 条：魅惑菇 12（Devotion 连锁转化是核心身份）；
//   ③ 保 3★ 但改数值 3 条：毁灭菇 15 直伤 50000→6000（无条件清场仍是质变，砍超杀数）；
//      寒冰菇 14 冻结 +4→+6 秒/层（消费端 Zombie.cpp HitIceTrap 400→600 帧）；
//      大喷菇 10 cap 1→∞ 且 mMultiplicative false→true（×0.5/层几何叠——线性两
//      层就会撞 0.1 地板）；
//   ④ 全局同轨：火力/丰饶/急袭 3★→2★（全局 3★ 清空）。
//   非表项：魅惑菇种植冷却 3000→750（「快」档，gPlantDefs 全模式生效；同三线成本先例）。
// 2026-10-09 深夜·批 A「排山倒海」（用户拍板，见 docs/07 同日条目）：
//   ① 全局表尾追加「Mirror Rows」id 8（3★、cap 1）——种下植物时上下相邻空格免费种同款
//      （先试下格、被占/不可种试上格，只落 1 株；取用口 LawnApp::RunMirrorStacks，
//      消费挂点 Board::MouseDownWithPlant 种植分支）。RUN_BUFF_COUNT 8→9，单株 id
//      全体右移 1，旧档按检查点 v9 迁移读平。
//   ② 抽取权重基值 {1,6,3,1} → {2,12,6,1}——1★/2★ 翻倍、3★ 不动 = 3★ 相对出率减半
//      （3★ 直接降基值会撞 aW<1 地板，见 GetRunChoiceWeight；k/e 两旋钮不动）。
// 2026-10-10 全局降权（用户令「1 2星全局buff权重降低至原来一半」，见 docs/07 条目）：
//   1★/2★ 全局条在 k/e 之后再乘 0.5（新常量 RUN_GLOBAL_LOWTIER_HALF_PERMILLE = 500，
//   作用在最终权重上）；3★「排山倒海」不动。全局 9 条权重和 303 → 155（当前基值口径）。
// 2026-10-11 急袭上限 4 层（用户令「攻速buff上限改为四层」，见 docs/07 同日条目）：
//   急袭 mMaxStacks 0（无限）→ 4——×0.75 叠乘满层 ≈ ×3.16 攻速；已叠超 4 层的旧档
//   保留层数不追溯（§2.2 口径），文案「至多 4 层」由 GetRunChoiceDesc 机械追加。
static const RunBuffDef gRunBuffDefs[RUN_BUFF_COUNT] =
{
	// 末列 = 稀有度档位（权重批 2026-10-09 填档，docs/06 §8.2.1/§8.7；
	// 全局批同日调整：扎根/爆破/精准降 1★；质变口径批 2026-10-09 深夜：火力/丰饶/急袭
	// 3★→2★——全局 3★ 清空）：
	// 3★ 排山倒海（批 A 2026-10-09 追加） · 2★ 火力/丰饶/急袭/速种 · 1★ 扎根/天降/爆破/精准
	{ "Firepower", "火力",    "所有子弹伤害 +25%",      "All projectile damage +25%",       0.25f,  0, 0, false, 2 },
	{ "Deep Roots", "扎根",   "所有植物血量 +75%",      "All plant health +75%",            0.75f,  0, 0, false, 1 },
	{ "Abundance", "丰饶",    "产阳光间隔逐层 ×0.75",   "Sun production interval ×0.75/stack", -0.25f, 0, 4, true, 2 },
	{ "Swift Strikes", "急袭","植物攻击间隔逐层 ×0.8", "Plant attack interval ×0.8/stack", -0.20f,  0, 4, true, 2 },
	{ "Quick Seeds", "速种",  "种植冷却逐层 ×0.85",    "Planting cooldown ×0.85/stack",   -0.15f,  0, 0, true, 2 },
	{ "Skyfall", "天降",      "夜晚也降阳光，降阳光速率 ×2", "Sky sun also falls at night, 2x drop rate", -0.5f, 0, 1, false, 1 },
	{ "Demolition", "爆破",   "一次性植物伤害 +60%",    "Instant plant damage +60%",        0.60f,  0, 0, false, 1 },
	{ "Precision", "精准",    "所有伤害 +15%",          "All damage +15%",                  0.15f,  0, 0, false, 1 },
	{ "Mirror Rows", "排山倒海",  "种下植物时，上下相邻的空格\n免费种上一株同款", "Planting also grows a free copy\nin the empty cell above/below", 0.0f, 0, 1, false, 3 },
};

const RunBuffDef& GetRunBuffDef(int theId)
{
	if (theId < 0 || theId >= RUN_BUFF_COUNT) return gRunBuffDefs[0];
	return gRunBuffDefs[theId];
}

// 单株升级。数值列要和 mDesc 里的百分比对得上，改一边就改另一边。
// （每层）前面的 \n 是排版用的显式换行，见 RunPickDialog 的中文排版。
// 顺序纪律（方案 §2.1/Q7）：按 SeedType 升序排，前 5 条（SeedType 0..4）永远留在原位；
// 新增条目插在自己的 SeedType 位次上。批 1 的 5 条是追加（SeedType 都大于 4）；批 2 的
// 4 条插进中段（双发 7 / 杨桃 29 / 卷心菜 32 / 机枪 40——射速族共用 Plant.cpp:956 的节奏
// 计数器，全局「急袭」同挂点）；批 3 的 3 条（阳光菇 9 / 金盏花 38 / 双子向日葵 41——
// 产出族，UpdateProductionPlant 各分支加「每层多落一枚」循环）；批 4 的 2 条（火爆辣椒
// 20 / 海蘑菇 24——种植冷却，SeedPacket.cpp:884 同挂点）；批 5 的 3 条（毁灭菇 15 / 窝瓜
// 17 / 三线 18——毁灭菇照樱桃的半径乘法，窝瓜走 DoSquashDamage 里 ApplyButter 眩晕，三线
// 纯表：每道一次 Fire，Plant.cpp:4790 的多发循环按株取数）；批 6 的 2 条（寒冰射手 5 /
// 寒冰菇 14——寒冰射手：雪豆命中后在 Projectile::DoImpact 单体分支把 ApplyChill 挂上的
// 1000 帧按单株乘数放宽（==1000 认出、更长的减速不动）；寒冰菇：Zombie::HitIceTrap 三档
// 冻结各 +200 帧/层，唯一调用者就是 IceZombies）；批 7 的 2 条（小喷菇 8 / 大喷菇 10——射程族，
// 挂点都在 Plant::GetPlantAttackRect 的攻击矩形：小喷菇带层即同 default 支一路铺到板尾（同 800px，
// FindTargetZombie 拿这矩形当开火门，弹道本身无射程上限），大喷菇每层 +80px；同批土豆雷 4 改
// 「Wide Charge」：效果从爆炸直伤 +40% 换成半径 +25%/层——直伤乘数从
// Board::KillAllZombiesInRadius 摘除，半径乘数落 Plant::DoSpecial 土豆雷支）；批 8 的 2 条（地刺 21 /
// 地刺王 46——地刺：命中的僵尸在 Plant::DoRowAreaDamage 里按层数上减速（+300 帧/层，CanBeChilled/
// max 语义同寒冰）；地刺王：Plant::SpikeweedCycleFrames 攻击循环帧数 ×单株乘数，75/69/33 三个命中点
// 同比例缩）；批 9 的 2 条（磁力菇 31 / 吸金磁 45——磁力菇：吸取后充能 1500 帧乘单株乘数
// （MagnetShroomRechargeFrames，吸僵尸装备与吸地面梯子两处共用）；吸金磁：READY 期 1/50
// 起吸门与充能 200..300 帧同步乘，吸取动画本身不动）。表内下标随插入右移：批 4
// 档里 id 16..26、批 5 档里 15/17/18、批 6 档里 15..31、批 7 档里 24..33、批 8 档里 35 的层数会错位到别的植物（批 1/批 2/批 3 档同理；开发期接受，见方案 §六）。
// 修正批 2026-10-03（方案 §2.7）：四处通用挂点此前对所有行无条件消费 mul/count——
// 语义无关的条目会静默生效（双发行每层缩双发血量 25%、寒冰行把雪豆射速拉长、
// 玉米投手够到多发循环就多发玉米、睡莲行把睡莲种植冷却 ×3）。现在条目带 mKind、
// 挂点走 RunPlantUpgradeMulKind/CountKind：只有标签相符的条目才被该挂点消费。
// 本批 14 行打标（血量 6 / 射速节奏 4 / 多发 2 / 种植冷却 2），其余默认 EFFECT。
// 批 10 2026-10-03：投手族 4 条（玉米投手 34 / 西瓜 39 / 冰西瓜 44 / 加农炮 47）——
// 玉米投手：黄油掷点 Sexy::Rand(4)==0 改 < 1+层数（3 层必出）；西瓜：IsZombieHitBySplash
// 的判定矩形宽 ×单株乘数（不动主命中矩形）；冰西瓜：命中后 1000 帧减速按单株乘数放宽
// （溅射 DoSplashDamage 与打抗火僵尸的单发分支两条路同挂）；加农炮：两处 ARMING 倒计时
//（种下 500 / 每发完 3000）走 CobCannonArmFrames 同源取整，充能/开火动画不动。
// 批 11 2026-10-03：计时/产出族 4 条（大嘴花 6 / 墓碑吞噬者 11 / 火炬树桩 22 / 咖啡豆 35）——
// 大嘴花：咬到后的消化倒计时 4000 帧 ×单株乘数（咬/吞动画不动）；墓碑吞噬者：吞掉墓碑
// 成功时额外落 25 阳光/层（真吞到才给，落币法同咖啡豆）；火炬树桩：火弹伤害两个计算点
// （溅射 DoSplashDamage 的基数、打抗火僵尸的单发分支）乘单株乘数（KindlingFireballDamage
// helper）；咖啡豆：闯关里产阳光 4+层（1 层 5 枚 = 125、2 层 6 枚 = 150；
// 2026-10-03 平调三版：基座维持 100、每层 +25——用户定的 100/125/150；
// 种植冷却加长到 12 秒）。
// 批 12 2026-10-03：弹道/索敌族 3 条（仙人掌 26 / 分裂豌豆 28 / 猫尾草 43）——
// 仙人掌：尖刺穿透（弹体 mPricklyHitsLeft 由 Fire 预置、只有仙人掌的弹带；命中继续飞，
// 并把弹体推到该僵尸身后免重撞——Projectile::DoImpact 末尾；2026-10-09 晚实机反馈由
// +1 只/层、cap 2 改为无限穿透、cap 1——-1 标记）；分裂豌豆：
// 背向弹每次 +1 颗（Fire 的 SECONDARY 分支多发循环，镜像正面 21px 错位）；猫尾草：攻击
// 目标 +1 个/层（FindTargetZombie 加排除参数，同一轮依次找第 2/3 个目标各发一颗追踪刺）。
// 表内下标随插入右移补充：批 9 档里 id 36、批 10 档里 id 14 及以后、批 11 档里 id 30 及以后、
// 批 12 档里 id 30 及以后、批 13 档里 id 20 及以后也会错位到别的植物；批 14 落地后 48 条
// 满编（表下标 == SeedType），此后版本不再有错位。
// 批 13 2026-10-03：控制/减速族 4 条（魅惑菇 12 / 缠绕海草 18 / 三叶草 25 / 大蒜 34）——
// 魅惑菇：被魅惑僵尸咬到的僵尸也倒戈（Zombie::EatZombie 命中点走 StartMindControlled，
// 1 层成型）；缠绕海草：抓取时每层多找 1 只（至多 2 层、1→3 只），额外目标存
// Plant::mExtraTanglekelpIDs，抓取/沉底/清场与主目标同一时点；三叶草：吹风中
// （BlowAwayFliers）全场僵尸减速 500 帧/层；大蒜：被驱赶换道那一刻（UpdateYuckyFace
// 的 170 帧点）减速 500 帧/层。后两者语义照地刺（CanBeChilled / max / 冰音）。
// 批 14 2026-10-03：光环/行为族 3 条（胆小菇 13 / 路灯花 25 / 忧郁菇 42）——本批后满编。
// 胆小菇：抽到后不再缩头（UpdateScaredyShroom 的贴近判定直接作废，恒 READY 照常射击，
// 1 层成型）；路灯花：迷雾关照亮范围每层 +1 格（UpdateFog 传 4+层数，ClearFogAroundPlant
// 的矩形形状随之逐层膨胀——原版 3 横 2 纵切角，膨胀语义为三常量 +1/+1/+2）；
// 忧郁菇：光环范围每层 +1 格（GetPlantAttackRect 的 240×240 矩形与 DoRowAreaDamage
// 的行差限制 ±1 同步外扩，保证纵向也真的多打一行）。
// 2026-10-04 平衡调整（用户指令，见 docs/07 同日条目）三处：
//   ① 小喷菇行「Far Spore 射程变为无限」整条换掉 → 「Spore Volley 每次多发 2 颗/层、无上限」，
//      走 SHOTCOUNT 通挂点（Plant.cpp Fire 多发循环；该株的 2 颗/层换算在循环里做）；
//      原射程挂点（GetPlantAttackRect 小喷菇支的 800px）随之还原为 230px。
//   ② 忧郁菇行层数上限 2 → 1（效果不变：+1 格光环；文案去掉「（每层）」随单层惯例）。
//   ③ 六条血量行（坚果墙/睡莲/高坚果/南瓜头/花盆/保护伞）每层 +50%/+100% 统一改 **+150%/层**。
// 2026-10-04 再调整（用户指令，见 docs/07 同日条目）：杨桃行「Star Rain 射击间隔 ×0.75/层
//   （至多 3 层）」整条更换 → 「Homing Stars 子弹变为追踪弹」（1 层成型、至多 1 层）。
//   星弹出膛后走香蒲刺同款 MOTION_HOMING（转向/命中都在 Projectile 的 homing 分支）；
//   弹种/贴图不变（照旧 PROJECTILE_STAR）、五向散开的初速保留；选敌/挂点在
//   Plant::StarFruitFire（批 12 香蒲多目标同款的距离口径，逐颗排除已锁定目标）。
// 批 18 2026-10-04（用户指令，见 docs/07 同日条目；本批 11 项，9 条行整条替换 + 1 条全局 + 1 项非表）：
//   新增全局「Precision 所有伤害 +15%」（无限；挂点 Zombie::TakeDamage 总入口——总量放大后
//   再走各分支，乘性叠在「火力」基数之上，1.20×1.15≈1.38）；
//   寒冰射手 Frostbite→Blizzard：发射冰西瓜（1 层；Fire 出口弹种换成 PROJECTILE_WINTERMELON，
//   80 伤 + 冰冻 + 溅射，直线飞行走 UpdateNormalMotion 的兜底速度，无需设初速）；
//   双发 Quick Rhythm→Pea Barrage：每次射击多发 2 颗/层（无上限；SHOTCOUNT 通挂点——
//   该株一轮 = 两次 Fire，故每层一轮净增 2 颗，满打满算的「每次 +2」）；
//   大喷菇 Thick Fumes→Fume Rush：攻击间隔 ×0.25（1 层；RHYTHM 通挂点，原射程挂点还原）；
//   卷心菜 Heavy Toss→Free Toss：种植费用变为 0（1 层；GetCost 的 run 块开头短路，卡面/
//   扣费/可用全走此口，模仿者按底座解析）；玉米投手 Buttery→Artillery：种下后变为玉米加农炮
//   （1 层；CanPlantAt 校验加农炮点位、执行器扣费后换 SEED_COBCANNON 走既有加农炮种植路径，
//   点位放不下则拦截提示、不扣阳光；原黄油率挂点还原 Sexy::Rand(4)==0）；
//   大蒜 Pungent→Iron Clove：巨人砸击时像地刺王一样耐砸（1 层；Gargantuar 砸击加分支——
//   每砸 -50 血、不反伤不震，≤0 才被吃掉；原换道减速挂点删）；
//   西瓜 Heavy Melon→Melon Barrage：每次多发 1 个西瓜/层（无上限；投手初速段内循环追加
//   完整弹道参数的同型弹，EFFECT——不进多发通环以免呆弹；原溅射范围挂点换给冰西瓜）；
//   机枪 Rapid Fire→Overclock：攻击间隔 ×0.5（1 层；RHYTHM 通挂点）；
//   冰西瓜 Winter Chill→Deep Splash：溅射半径 +50%/层（无上限；IsZombieHitBySplash 的
//   判定矩形宽 ×单株乘数，主命中不动；原「溅射减速放宽」WidenWinterMelonChill 挂点整体删）；
//   另有非表项：三线射手成本 325→150（gPlantDefs，全模式生效）。
//   id 纪律：全局表 8→9 条使单株 id 全体右移 1——旧检查点 v6 迁移（RunState::Load：
//   aVersion<6 时 id≥8 均 +1）。
// 血量型条目（批 1 的 5 条 + 坚果墙）不用专门挂点——Plant.cpp:484 的通用血量口按
// RUN_UPGRADE_KIND_HEALTH 消费（修正批起，不再对任意行生效），表里加一行标上 Kind
// 就生效（南瓜头护罩血已查证同走 mPlantHealth）。
static const RunPlantUpgradeDef gRunPlantUpgradeDefs[RUN_PLANT_UPGRADE_COUNT] =
{
	// 末列 = 稀有度档位（权重批 2026-10-09 填档，docs/06 §8.2.2/§8.7）。
	// 质变口径批 2026-10-09 深夜重定（用户拍板：3★ = 单条质变、纯数值放大不算；docs/07）：
	// 2026-10-11 晚变更：毁灭菇15 降 2★（用户令）；魅惑菇12 恢复进池（见下魅惑批注）。
	// 3★：寒冰射手5/大喷菇10/魅惑菇12/寒冰菇14/玉米投手34；
	// 1★：墓碑11/卷心菜32/咖啡豆35/金盏花38/吸金磁45（金盏花/吸金磁冻结——钱无用途，§8.3）
	//     + 路灯花25（审计批 2026-10-09 降档：雾关外死格）
	// 本批降 2★：豌豆0/双发7/三线18/西瓜39/机枪40（小喷菇8 夜批已降）。
	// 审计批 2026-10-09 删条不进池：睡莲16/花盆33（血量行对 300 血底子 ≈ 无感，见
	// RunPlantUpgradeInPool）——表行保留供存量档，池 56→54。
	// 经济批 2026-10-09 同日删条：墓碑11（效用窄，用户令删）——池 54→53。
	// 魅惑批 2026-10-11：魅惑菇12「Devotion」曾当晚短暂下架（无上限连锁倒戈太强），
	// 同晚用户令恢复——附加负面「魅惑菇种植冷却 ×6」作代价（挂点 Plant::GetRefreshTime，
	// 750cs→4500cs）。连锁效果块在 Zombie.cpp::EatZombie，docs/03 §5.78。
	{ SeedType::SEED_PEASHOOTER,   "Pea Volley", "连发",   "豌豆射手每次多发 1 颗\n（每层）",   "Peashooter fires 1 extra pea per shot\n(per stack)", 0.00f, 0, false, RUN_UPGRADE_KIND_SHOTCOUNT, 2 },
	{ SeedType::SEED_SUNFLOWER,    "Harvest", "丰收",      "种下立即产 1 次阳光\n每轮 50% 概率多产 1 阳光", "Yields sun once when planted\n50% chance of 1 extra sun per cycle", 0.00f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_CHERRYBOMB,   "Wide Blast", "巨爆",   "樱桃炸弹爆炸范围 +50%\n（每层）",   "Cherry Bomb blast radius +50%\n(per stack)",        0.50f, 0, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_WALLNUT,      "Thick Shell", "耐砸",  "巨人砸击时像地刺王一样耐砸\n（每次 -200 血）", "Survives Gargantuar smashes like a Spikerock\n(-200 HP per smash)", 0.00f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_POTATOMINE, "Quick Arm", "速熟", "出土时间变为25%，最低2秒", "Arming time becomes 25%, minimum 2 sec", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_SNOWPEA,      "Blizzard", "冰西瓜化",     "发射冰西瓜",                        "Fires winter melons",                                0.00f, 1, false, RUN_UPGRADE_KIND_EFFECT, 3 },
	{ SeedType::SEED_CHOMPER,      "Ravenous", "狼吞",     "消化时间缩短至8秒",                  "Digestion reduced to 8 sec",                         -0.80f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_REPEATER,     "Pea Barrage", "弹幕",  "每次射击多发 2 颗\n（每层）",       "Fires 2 extra peas per shot\n(per stack)",           0.00f, 0, false, RUN_UPGRADE_KIND_SHOTCOUNT, 2 },
	{ SeedType::SEED_PUFFSHROOM,   "Spore Volley", "孢子弹幕", "每次多发 2 颗\n（每层）",           "Fires 2 extra spores per shot\n(per stack)",       0.00f, 0, false, RUN_UPGRADE_KIND_SHOTCOUNT, 2 },
	{ SeedType::SEED_SUNSHROOM,    "Bright Cap", "亮顶",   "产阳光间隔逐层 ×0.75",              "Sun production interval ×0.75/stack",                -0.25f, 2, true, RUN_UPGRADE_KIND_EFFECT, 2 },
	// @pvz-online: keep the existing ID, but replace stackable haste with a single fixed-rate effect.
	{ SeedType::SEED_FUMESHROOM, "Continuous Fumes", "疾雾", "持续喷射，每秒5次伤害\n不受攻速影响", "Continuous spray: 5 hits/sec\nUnaffected by attack speed", 0.00f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_GRAVEBUSTER,  "Quick Dig", "掘金",    "吞掉墓碑额外产 25 阳光\n（每层）",  "Grave eaten yields +25 sun\n(per stack)",            0.00f, 2, false, RUN_UPGRADE_KIND_EFFECT, 1 },
	{ SeedType::SEED_HYPNOSHROOM,  "Devotion", "倒戈",     "被魅惑僵尸咬到的僵尸也变友军\n魅惑菇冷却 ×6，与吞噬军团双向降权。", "Zombies bitten by a hypnotized zombie turn friendly.\nHypno-shroom cooldown ×6. Soft exclusion with Borrowed Army.", 0.00f, 1, false, RUN_UPGRADE_KIND_EFFECT, 3 },
	{ SeedType::SEED_SCAREDYSHROOM, "Bravery", "无畏",     "敌人贴近时不再缩头",                "No longer hides when zombies get close",             0.00f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_ICESHROOM,    "Deep Freeze", "深冻",  "全场冰冻 +6 秒\n（每层）",          "Board freeze +6 sec\n(per stack)",                   0.00f, 2, false, RUN_UPGRADE_KIND_EFFECT, 3 },
	{ SeedType::SEED_DOOMSHROOM,   "Annihilation", "湮灭", "爆炸造成 6000 伤害",                "Blast deals 6000 damage",                            0.00f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_LILYPAD,      "Tough Pad", "厚叶",    "血量 +150%\n（每层）",              "Health +150%\n(per stack)",                          1.50f, 2, false, RUN_UPGRADE_KIND_HEALTH, 2 },
	{ SeedType::SEED_SQUASH,       "Heavy Squash", "连砸", "砸击次数 +2\n（每层）",             "Smashes 2 extra times\n(per stack)",                 0.00f, 0, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_THREEPEATER,  "Triple Volley", "齐射", "每条道多发 1 颗\n（每层）",                  "1 extra pea per lane\n(per stack)",                  0.00f, 0, false, RUN_UPGRADE_KIND_SHOTCOUNT, 2 },
	{ SeedType::SEED_TANGLEKELP,   "Entangle", "多缠",     "多缠 1 只僵尸\n（每层）",           "Grabs 1 extra zombie\n(per stack)",                  0.00f, 2, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_JALAPENO,     "Inferno", "炼狱",      "种植冷却逐层 ×0.8\n（每层）",       "Planting cooldown ×0.8/stack",                       -0.20f, 3, true, RUN_UPGRADE_KIND_COOLDOWN, 2 },
	{ SeedType::SEED_SPIKEWEED,    "Barbed Spikes", "倒刺", "扎过的僵尸减速 +3 秒\n（每层）",   "Zombies it pricks slowed +3 sec\n(per stack)",       0.00f, 2, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_TORCHWOOD,    "Kindling", "引燃",     "火弹伤害加成 +50%\n（每层）",       "Fire pea damage +50%\n(per stack)",                  0.50f, 2, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_TALLNUT,      "Iron Shell", "耐砸",   "巨人每次砸击扣200生命\n厚重壁垒权重降至20%", "Gargantuar smashes deal 200 HP\nMassive Bulwark weight drops to 20%", 0.00f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_SEASHROOM,    "Brine Spore", "盐孢",  "种植冷却逐层 ×0.8\n（每层）",       "Planting cooldown ×0.8/stack",                       -0.20f, 3, true, RUN_UPGRADE_KIND_COOLDOWN, 2 },
	{ SeedType::SEED_PLANTERN,     "Lantern Light", "灯火", "照亮范围 +1 格\n（每层）",         "Illumination radius +1 tile\n(per stack)",           0.00f, 2, false, RUN_UPGRADE_KIND_EFFECT, 1 },
	{ SeedType::SEED_CACTUS,       "Prickly", "锐刺",      "尖刺无限穿透",                       "Spikes pierce all zombies",                          0.00f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_BLOVER,       "Gale", "余风",         "吹风后全场僵尸减速 5 秒\n（每层）", "Slows all zombies 5 sec after blowing\n(per stack)", 0.00f, 2, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_SPLITPEA,     "Backspike", "背刺",    "背向豌豆每次 +1 颗\n（每层）",      "1 extra backward pea per shot\n(per stack)",         0.00f, 2, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_STARFRUIT,    "Homing Stars", "追踪星", "星弹追踪僵尸，飞行速度翻倍，与穿透星互斥。", "Stars home in at twice the speed. Mutually exclusive with Piercing Stars.",                                0.00f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_PUMPKINSHELL, "Hard Rind", "硬壳",    "血量 +150%\n（每层）",              "Health +150%\n(per stack)",                          1.50f, 2, false, RUN_UPGRADE_KIND_HEALTH, 2 },
	{ SeedType::SEED_MAGNETSHROOM, "Magnet Pull", "充磁",  "吸取间隔逐层 ×0.8\n（每层）",       "Recharge interval ×0.8/stack",                       -0.20f, 3, true, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_CABBAGEPULT,  "Free Toss", "免投",    "种植费用变为 0",                    "Planting cost becomes 0",                            0.00f, 1, false, RUN_UPGRADE_KIND_EFFECT, 1 },
	{ SeedType::SEED_FLOWERPOT,    "Rich Soil", "沃土",    "血量 +150%\n（每层）",              "Health +150%\n(per stack)",                          1.50f, 2, false, RUN_UPGRADE_KIND_HEALTH, 2 },
	{ SeedType::SEED_KERNELPULT,   "Artillery", "加农炮转化",    "种下后变为玉米加农炮",              "Becomes a Cob Cannon when planted",                  0.00f, 1, false, RUN_UPGRADE_KIND_EFFECT, 3 },
	{ SeedType::SEED_INSTANT_COFFEE,"Rich Roast", "醇香",  "唤醒产阳光 +25\n（每层）",          "Waking sun +25\n(per stack)",                        0.00f, 2, false, RUN_UPGRADE_KIND_EFFECT, 1 },
	{ SeedType::SEED_GARLIC,       "Iron Clove", "铁蒜",   "普通巨人每次砸击扣50生命",        "Ordinary Gargantuar smashes deal 50 HP",       0.00f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_UMBRELLA, "Imp Rebound", "弹飞小鬼", "将飞入保护范围的巨人投掷小鬼弹出场\n不影响已落地的小鬼", "Bounce incoming Gargantuar-thrown imps off the lawn\nDoes not affect grounded imps", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_MARIGOLD,     "Golden Bloom", "鎏金", "每次多产 1 枚\n（每层）",           "1 extra coin per cycle\n(per stack)",                0.00f, 3, false, RUN_UPGRADE_KIND_EFFECT, 1 },
	{ SeedType::SEED_MELONPULT,    "Melon Barrage", "瓜幕","每次多发 1 个西瓜\n（每层）",       "Fires 1 extra melon per volley\n(per stack)",        0.00f, 0, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_GATLINGPEA,   "Overclock", "超频",    "攻击间隔 ×0.5",                     "Attack interval ×0.5",                               -0.50f, 1, false, RUN_UPGRADE_KIND_RHYTHM, 1 }, // @pvz-online: 基础射速强化降为一星，为机制词条留出高星定位。
	{ SeedType::SEED_TWINSUNFLOWER, "Twin Bloom", "绽放",  "每轮固定多产 2 阳光\n（每层）",       "2 extra sun every cycle\n(per stack)",               0.00f, 2, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_GLOOMSHROOM,  "Gloom", "幽环",        "光环扩大1格\n外圈仅造成原伤害的\n60%",                    "Aura radius +1 tile\nThe outer ring deals 60% damage",                                0.00f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_CATTAIL,      "Quick Claw", "快爪",   "每层额外发射1枚追踪针\n优先不同目标，不足时补打主目标", "Extra needle/stack; prefer new foes\nFallback: primary target",                     0.00f, 2, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_WINTERMELON, "Arctic Burst", "极寒爆裂", "命中3×3区域每名敌人均受80伤害\n保留冰缓，不分摊溅射", "80 damage to each foe in 3x3\nChills; no shared splash cap", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_GOLD_MAGNET,  "Gilded Pull", "镀金",  "吸取间隔逐层 ×0.8\n（每层）",       "Recharge interval ×0.8/stack",                       -0.20f, 3, true, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_SPIKEROCK,    "Royal Thorns", "棘冠", "血量 +150%\n（每层）",              "Health +150%\n(per stack)",                          1.50f, 2, false, RUN_UPGRADE_KIND_HEALTH, 2 },
	{ SeedType::SEED_COBCANNON,    "Rapid Reload", "速装", "装填时间逐层 ×0.8\n（每层）",       "Reload time ×0.8/stack",                             -0.20f, 3, true, RUN_UPGRADE_KIND_EFFECT, 2 },
};

const RunPlantUpgradeDef& GetRunPlantUpgradeDef(int theIndex)
{
	if (theIndex < 0 || theIndex >= RUN_PLANT_UPGRADE_COUNT) return gRunPlantUpgradeDefs[0];
	return gRunPlantUpgradeDefs[theIndex];
}

int RunPlantUpgradeIndexFor(SeedType thePlant)
{
	for (int i = 0; i < RUN_PLANT_UPGRADE_COUNT; i++)
	{
		if (gRunPlantUpgradeDefs[i].mPlant == thePlant) return i;
	}
	return -1;
}

// ── 第二 buff 表（docs/06 §8.6 评审终稿，2026-10-09 批 0 结构落地）──────────────
// 每株植物的第二条单株词条。39 条有效行按 SeedType 升序紧凑排列；9 株删条不占行：
// 睡莲16 / 缠绕海草19 / 高坚果23 / 杨桃29 / 花盆33 / 咖啡豆35 / 保护伞37 / 猫尾草43 /
// 地刺王46（评审口径「弱词条直接删、株可以没有第二 buff」）。结构复用 RunPlantUpgradeDef。
// id = RUN_BUFF_COUNT + RUN_PLANT_UPGRADE_COUNT + 表内下标 = 57..95（老 id 0..56 不动）。
// ⚠ 进池开关不在这张表上：RunPlantBuff2InPool 按下标白名单——条目要在**消费端落地批**
// 才翻真（批 0 全不进池，纯结构批）。
static const RunPlantUpgradeDef gRunPlantBuff2Defs[RUN_PLANT_BUFF2_COUNT] =
{
	{ SeedType::SEED_PEASHOOTER,    "Piercing Pea", "穿刺豌豆",  "豌豆无限穿透",                        "Peas pierce all zombies",                            0.00f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_SUNFLOWER,     "First Light", "初阳",   "种下立即产 1 次阳光",                  "Yields sun once when planted",                        0.00f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_CHERRYBOMB,    "Scorched Earth", "焦土","每层每秒造成当前本体生命1%伤害\n最低300，持续3秒", "Per stack: 1% current body HP/sec\nMinimum 300, lasts 3 sec", 0.00f, 2, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_WALLNUT,       "Thorn Wall", "荆棘之壁",    "啃食者每秒受 40 伤害\n（每层）",        "Biters take 40 damage/sec\n(per stack)",              0.00f, 2, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_POTATOMINE, "Mine Network", "雷区扩散", "爆炸后3x3空格随机埋3雷，子雷继续繁殖", "Blast plants 3 mines in nearby empty tiles; descendants reproduce", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 3 },
	{ SeedType::SEED_SNOWPEA,       "Frost Pierce", "寒冰贯通",  "雪豆无限穿透",                        "Frost peas pierce all zombies",                       0.00f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_CHOMPER,       "Chain Bite", "连锁吞",    "每层额外连吞2次，最多5口\n连锁搜敌前方2格；后续追咬2倍速", "Extra 2 bites per stack; up to 5\nChain range 2 tiles; follow-up bites at 2x speed",   0.00f, 2, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_REPEATER,      "Suppress Fire", "火力压制", "攻击间隔 ×0.7\n（每层）",              "Attack interval ×0.7\n(per stack)",                   -0.30f, 2, true, RUN_UPGRADE_KIND_RHYTHM, 2 },
	{ SeedType::SEED_PUFFSHROOM,    "Death Spore", "亡语孢子",   "被啃掉时原地爆炸\n900 伤害（每层）",     "Explodes when eaten\n900 damage (per stack)",         0.00f, 2, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_SUNSHROOM,     "Boosted Grow", "催长",  "种下后第二次产阳光前长大\n（首产 15、此后 25）", "Grows up before 2nd sun cycle\n(15 first, 25 after)", 0.00f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_FUMESHROOM,    "Fetid Breath", "腐臭之息",  "命中减速 20%，持续 3 秒",              "Hits slow zombies 20% for 3 sec",                     0.00f, 2, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_GRAVEBUSTER,   "Swift Dig", "疾掘",     "吞噬速度 ×0.5",                       "Dig speed ×0.5",                                      -0.50f, 2, true, RUN_UPGRADE_KIND_EFFECT, 1 },
	{ SeedType::SEED_HYPNOSHROOM,   "Fragrance", "迷魂香",     "被魅惑僵尸的血量与伤害 ×2\n（每层）",         "Hypnotized zombies: ×2 health & damage\n(per stack)",      1.00f, 2, true, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_SCAREDYSHROOM, "Bedrock", "磐石",       "血量变为 4000",                       "Health becomes 4000",                                 0.00f, 1, false, RUN_UPGRADE_KIND_EFFECT, 1 },
	{ SeedType::SEED_ICESHROOM,     "Frost Armor", "霜甲",   "冰冻结束后全场减速 35%\n持续 20 秒",    "After freeze: all zombies slowed 35%\nfor 20 sec",    0.00f, 1, false, RUN_UPGRADE_KIND_EFFECT, 3 },
	{ SeedType::SEED_DOOMSHROOM,    "Doom Radius", "灭世半径",   "爆炸半径 +50%\n（每层）",              "Blast radius +50%\n(per stack)",                      0.50f, 2, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_SQUASH,        "Leap Shock", "飞跃震击",    "砸击次数 ×2（每层）\n并可跳砸上下行",    "Smashes ×2 (per stack)\nCan leap to adjacent rows",   1.00f, 2, true, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_THREEPEATER,   "Trident", "贯穿",       "三线子弹无限穿透",                     "Peas pierce all zombies",                             0.00f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_JALAPENO,      "Chain Burn", "连烧",    "爆炸次数 +1\n（间隔 1 秒）",            "Burns 1 extra time\n(1 sec apart)",                   0.00f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_SPIKEWEED,     "Open Wound", "伤口加深",    "被扎的僵尸受全伤害 +30%",              "Pricked zombies take +30% damage",                    0.00f, 2, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_TORCHWOOD,     "Flame Splash", "烈焰溅射",  "过火子弹命中溅射\n造成原伤 1/3",        "Fire peas splash for 1/3 damage",                     0.00f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_SEASHROOM,     "Death Brine", "亡语孢子",   "被啃掉时原地爆炸\n900 伤害（每层）",     "Explodes when eaten\n900 damage (per stack)",         0.00f, 2, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_PLANTERN,      "Twilight", "暮光",      "照亮格内植物攻速 ×0.75",               "Plants in light attack ×0.75 speed",                  -0.25f, 2, true, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_CACTUS,        "Tri-Spike", "三向尖刺",     "改为三行发射\n（本行与上下各一行）",     "Fires in 3 rows\n(own row ± 1)",                      0.00f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_BLOVER,        "Gale Force", "狂风",    "吹风把全场僵尸推离 1 格\n（每层）",      "Blowing pushes all zombies back 1 tile\n(per stack)", 0.00f, 2, false, RUN_UPGRADE_KIND_EFFECT, 3 },
	{ SeedType::SEED_SPLITPEA,      "Free Plant", "免植",    "种植费用变为 0",                       "Planting cost becomes 0",                             0.00f, 1, false, RUN_UPGRADE_KIND_EFFECT, 1 },
	{ SeedType::SEED_PUMPKINSHELL,  "Regrow", "再生",        "每 15 秒回复 10% 血量",                "Heals 10% HP every 15 sec",                           0.00f, 2, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_MAGNETSHROOM,  "Magnet Throw", "卸甲飞掷",  "吸到的防具就地掷回\n1200 伤害（每层）",  "Throws stolen armor back\n1200 damage (per stack)",   0.00f, 2, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_CABBAGEPULT,   "Heavy Toss", "重投",    "伤害 +50%",                           "Damage +50%",                                         0.50f, 3, false, RUN_UPGRADE_KIND_EFFECT, 1 },
	{ SeedType::SEED_KERNELPULT,    "Butter Feast", "黄油盛宴",  "黄油概率 +25%\n黄油时长 +1 秒（每层）",  "Butter chance +25%\nButter duration +1 sec (per stack)", 0.00f, 2, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_GARLIC,        "Guide Garlic", "引路蒜",  "血量仅 20\n被吃时全行僵尸换道",         "Only 20 HP\nZombies in the row switch lanes when bitten", 0.00f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_MARIGOLD,      "Fortune", "富贵",       "+10% 概率产金币/钻石\n（每层）",        "+10% chance of gold/diamond\n(per stack)",            0.00f, 3, false, RUN_UPGRADE_KIND_EFFECT, 1 },
	{ SeedType::SEED_MELONPULT,     "Rolling Burst", "滚爆", "落地后向前滚 1 格\n并再炸一次",         "Rolls 1 tile and bursts again",                       0.00f, 1, false, RUN_UPGRADE_KIND_EFFECT, 3 },
	{ SeedType::SEED_GATLINGPEA, "Melon Rounds", "概率瓜弹", "每颗子弹有25%概率变为直射西瓜\n80直伤及普通西瓜溅射", "25% of bullets become straight melons\n80 damage + melon splash", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_TWINSUNFLOWER, "Solar Focus", "聚光增幅", "每5秒自动拾取全场阳光\n拾取阳光价值+20%，多株不叠加", "Auto-collect sun every 5 sec\nCollected sun +20%; no stacking", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_GLOOMSHROOM,   "Rock Flesh", "耐砸",    "基础血量变为1000，可受血量加成\n普通巨人砸击每次扣200",   "Base health becomes 1000; health buffs apply\nOrdinary Gargantuar smashes deal 200 HP", 0.00f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_WINTERMELON, "Glacial Advance", "冰川推进", "每3次主攻击释放一道三行冰浪\n每名敌人受240伤害并冻结1秒", "Every 3 attacks: three-row ice wave\n240 damage; freezes 1 sec", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 3 },
	{ SeedType::SEED_GOLD_MAGNET, "Golden Alchemy", "点石成金", "吸取的银币必定变为金币\n每枚吸取的钱币另获10阳光", "Silver turns gold when absorbed\nEach absorbed coin grants 10 sun", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_COBCANNON, "Strategic Bombardment", "战略轰炸", "目标及上下左右五点错峰轰炸\n每枚1800伤害；与转化组合降低抽取权重", "Five staggered cross-shaped strikes\n1800 each; rare with Conversion", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 3 },
	// @pvz-online: new choices use explicit IDs, never the legacy per-plant lookup.
	{ SeedType::SEED_THREEPEATER, "Fire Dispatch", "火力调度", "空道火力转给有敌人的道，总弹数不变", "Redirect idle lanes to occupied lanes; same total shots", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 3 },
	{ SeedType::SEED_SPLITPEA, "Forward Reserve", "双向调兵", "身后无敌时后嘴向前射击", "Rear mouth fires forward when no enemy is behind", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_SNOWPEA, "Ice Crystals", "冰晶分裂", "命中向上下行各发冰晶，50%基础伤害并减速", "Hits send a chilling crystal to each adjacent lane at 50% base damage", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 3 },
	{ SeedType::SEED_CHOMPER, "Digest Renewal", "消化反哺", "基础生命3000，消化完成回复30%最大生命", "Base health 3000; finishing digestion heals 30% max HP", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_SPIKEROCK, "Giant Counter", "巨人克星", "普通巨人砸击先受到1000反击伤害", "Ordinary Gargantuar smashes take 1000 counter damage first", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_PUMPKINSHELL, "Steel Shell", "钢壳南瓜", "生命减半，普通巨人每次砸击扣200生命", "Half max HP; ordinary Gargantuar smashes deal 200 HP", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_GARLIC, "Garlic Cloud", "蒜气扩散", "被啃使前方2格本行至多3只换道，间隔5秒", "Bites redirect up to 3 enemies within 2 tiles ahead; 5 sec cooldown", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_KERNELPULT, "Butter Splash", "黄油飞溅", "黄油命中使周围1格至多3个额外目标定身2秒", "Butter stuns up to 3 extra enemies within 1 tile for 2 sec", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 3 },
	{ SeedType::SEED_PLANTERN, "Battlefield Light", "战线照明", "本行敌人受到所有伤害+25%，同类不叠加", "Enemies in this lane take 25% more damage; does not stack", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_DOOMSHROOM, "Clean Blast", "无痕爆破", "爆炸不留坑，立即恢复种植条件", "Explosion leaves no crater; planting conditions recover immediately", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_WALLNUT, "Wall-nut Repair", "包扎术", "可在受伤坚果上重种，正常消耗并恢复满血", "Replant an injured Wall-nut at normal cost to restore full health", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 1 },
	{ SeedType::SEED_CACTUS, "Barbed Slow", "倒钩缓行", "尖刺命中减速20%持续3秒，与其他减速取较强值", "Spikes slow movement 20% for 3 sec; strongest slow applies", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 1 },
	{ SeedType::SEED_MARIGOLD, "Reroll Fund", "重摇基金", "存活60秒过关获1张重摇券，每关1张，最多持有2张", "Survive 60 sec to earn 1 reroll voucher on clear; hold up to 2", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	// @pvz-online: append the new choice so existing checkpoint IDs stay stable.
	{ SeedType::SEED_SCAREDYSHROOM, "Heart-Eroding Spores", "蚀心孢子", "命中额外造成当前本体生命5%伤害\n额外伤害最高5000，对Boss生效", "Hits add 5% of current body HP\nBonus capped at 5000; works on bosses", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
	{ SeedType::SEED_GLOOMSHROOM, "Jiahao-shroom", "嘉豪菇", "花盆和荷叶不算邻居\n孤立时戴上路障\n每击回4%最大生命\n伤害×4", "When alone, deal 4x damage and heal 4% HP per hit\nIgnore pots and lily pads", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 3 },
	// @pvz-online: 「Nut Bowling」（2026-10-15 用户定案）：费用变 0、冷却 3 秒，种下的坚果
	// 变成保龄球滚撞（1800 直伤/400 盾/900 具，连杀掉币保留；屋顶可用，滚动按行判定）。
	// 质变口径 3★ cap1；与老表「耐砸」、扩展表「荆棘之壁」互斥（RunChoiceBlockedByCounterpart）。
	{ SeedType::SEED_WALLNUT, "Nut Bowling", "保龄球", "费用变 0、冷却 3 秒\n种下的坚果变成保龄球滚撞", "Wall-nuts cost 0, recharge 3s\nand roll as bowling nuts", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 3 },
    // @pvz-online: append new functionality without changing stable buff IDs.
    { SeedType::SEED_CATTAIL, "Hunter Needle", "追猎", "每第4枚追踪针强化为80伤害的大针\n命中后追击附近敌人，最多命中3名不同敌人", "Every 4th needle: 80 damage\nUp to 3 different nearby foes", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 3 },
    { SeedType::SEED_CHOMPER, "Giant Bite", "噬巨", "对巨人和Boss每口造成10000伤害\n可连锁重咬，结束或咬死后进入消化", "Bites giants and bosses for 10000\nChains bites; digests after the round or a kill", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 3 },
    { SeedType::SEED_KERNELPULT, "Butter Heavy", "黄油重击", "黄油附着8秒，每秒当前本体生命1%\n每跳上限2000；盛宴每层附着+2秒", "Butter coats for 8s: 1% current body HP/sec\nCapped at 2000; Feast adds 2s per stack", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
    { SeedType::SEED_JALAPENO, "Embers", "余焰", "每次燃烧后附加3秒灼烧\n每秒当前本体生命1%，最低300", "Each burn adds 3s of embers\n1% current body HP/sec, minimum 300", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
    // Family traits use SEED_NONE so they never masquerade as a single plant's second upgrade.
    { SeedType::SEED_NONE, "Dense Fumes", "浓雾", "大喷菇和忧郁菇攻击伤害+35%\n每层线性叠加，无层数上限", "Fume-shroom and Gloom-shroom damage +35%\nAdditive per stack; unlimited stacks", 0.35f, 0, false, RUN_UPGRADE_KIND_EFFECT, 2 },
    { SeedType::SEED_NONE, "Roof Peas", "顺坡豌豆", "普通、冰和火豌豆沿屋顶坡面前进\n适用于全部豌豆射手", "Ordinary, ice and fire peas follow roof slopes\nApplies to all pea shooters", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
    { SeedType::SEED_GARLIC, "Garlic Pulse", "蒜气冲击", "种下时使本行所有敌人换至相邻可通行道路\n包括冰车和巨人；Boss和免硬控者除外", "On planting, redirect all enemies in this row\nIncludes Zomboni and giants; bosses and control immunity resist", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
    { SeedType::SEED_GATLINGPEA, "Full Auto", "火力全开", "每轮10%概率在2秒内上下各30°扫射150发穿透弹\n结束即恢复普通射击；8秒内不再触发；瓜弹生效", "10% per volley: 150 piercing shots in 2s, +/-30 degrees\nNormal fire resumes immediately; special locks 8s; Melon Rounds applies", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 3 },
    { SeedType::SEED_TALLNUT, "Massive Bulwark", "厚重壁垒", "生命 +400%\n耐砸权重降至20%", "Health +400%\nIron Shell weight drops to 20%", 4.0f, 1, false, RUN_UPGRADE_KIND_HEALTH, 3 },
    { SeedType::SEED_TANGLEKELP, "Dryland Thorns", "旱地缠刺", "可种陆地，攻击和受击同地刺\n水中保留缠绕", "Plant on land: attacks and takes hits like Spikeweed\nStill grabs zombies in water", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
    { SeedType::SEED_GOLD_MAGNET, "Global Magnet", "全屏吸金", "每次吸取全场银币、金币和钻石\n取消单次5枚上限，充能间隔不变", "Each pull collects all silver, gold and diamonds\nNo five-coin limit; recharge unchanged", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 3 },
    { SeedType::SEED_SUNSHROOM, "Tap for Sun", "掌中阳光", "不再长大。每点击一次产一枚小阳光，无冷却。", "Stops growing. Each tap produces a small sun.", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 3 },
    { SeedType::SEED_REPEATER, "Fire and Ice", "冰火双发", "每两发依次发射火豆、冰豆。", "Shots alternate fire and ice.", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 1 },
    { SeedType::SEED_CHOMPER, "Borrowed Army", "吞噬军团", "每次击杀生成同强度的魅惑副本，含关底首领。\n与倒戈双向降权。", "A kill creates a full-strength hypnotized copy.\nSoft exclusion with Devotion.", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 3 },
    { SeedType::SEED_COBCANNON, "Compact Cannon", "单格炮座", "玉米加农炮只占一格。", "Cob Cannon occupies one tile.", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
    { SeedType::SEED_GRAVEBUSTER, "Grave Dividend", "墓碑红利", "吞完一座墓碑获得100阳光。", "Finishing a grave yields 100 sun.", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
    { SeedType::SEED_GRAVEBUSTER, "Stone Bastion", "墓碑堡垒", "最大生命40000，吞碑耗时40秒。", "40,000 max HP. Digging takes 40 seconds.", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
    { SeedType::SEED_LILYPAD, "Lily Colony", "睡莲蔓生", "每10秒向四邻空水格和陆地生长，子株也能蔓生。", "Every 10 seconds, each lily spreads to empty orthogonal land and water tiles.", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 3 },
    { SeedType::SEED_CABBAGEPULT, "Cabbage Bowling", "卷心菜保龄球", "像坚果保龄球一样滚撞反弹，保留费用，冷却3秒。", "Rolls and bounces like a Bowling Nut. Normal cost, 3-second recharge.", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 3 },
    { SeedType::SEED_STARFRUIT, "Forward Stars", "前扇星阵", "五枚星弹朝前半球扇形发射。", "Fires five stars into the forward half-plane.", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
    { SeedType::SEED_STARFRUIT, "Twin Force", "重星", "星弹伤害翻倍，与追踪双向降低抽取权重。", "Star damage doubles. Soft exclusion with homing.", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
    { SeedType::SEED_CATTAIL, "Sustained Lock", "锁敌升压", "连续攻击同一主目标，伤害和攻速各乘1.15，最高各+200%，换目标清零。", "Repeat main target: 15% compounded damage and fire rate, capped at +200% each.", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 3 },
    { SeedType::SEED_NONE, "All Bowling", "全员保龄球", "非灰烬、非产阳光植物变成保龄球，可在屋顶直接放置。原价50阳光为基准和下限，碰撞伤害按原价同比增加。", "Non-ash, non-sun-producing plants become bowling balls and can launch on roofs. Impact damage scales with base sun cost, with 50 as the baseline and minimum.", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 3 },
    { SEED_NONE, "Fourfold Garden", "四重花园", "每格最多叠种4株，所有层独立作战\n底座计入层数，保留水陆种植条件", "Stack up to 4 plants per tile; all layers act independently\nSupports count; terrain requirements remain", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 3 },
    { SEED_SEASHROOM, "Explosive Sea-shroom Bowling", "水兵菇爆炸保龄球", "种下后变成红色爆炸保龄球，撞到僵尸即引爆。保留卡片费用与冷却，可直接在屋顶发射。", "Plants a red explosive bowling nut that detonates on impact. Normal seed cost and recharge. Can launch directly on roofs.", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 3 },
    { SEED_STARFRUIT, "Piercing Stars", "穿透星", "星弹穿透僵尸，与追踪星互斥。", "Stars pierce zombies. Mutually exclusive with Homing Stars.", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
    { SEED_NONE, "Long Spikes", "延伸尖刺", "地刺类攻击范围向左右各延伸一格。车辆仍需触碰才扎胎。", "Spikes attack one tile farther in both directions. Vehicles must touch the plant to burst tires.", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
    { SEED_NONE, "Unearth", "破土钩刺", "地刺类把从脚下经过的钻地矿工拉出地面。", "Spikes pull digging miners out as they pass underneath.", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
    { SEED_NONE, "Split Fire", "分火标记", "投手优先攻击没有被其他在途投掷弹瞄准的敌人。", "Lobbers prioritize enemies without an incoming lobbed shot.", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
    { SEED_UMBRELLA, "Lob Relay", "弹道接力", "主投掷弹失去目标后，途经保护伞时弹向全场最近的可命中敌人。每弹最多接力一次。", "A primary lob that loses its target can bounce once in Umbrella Leaf range toward the nearest eligible enemy anywhere on the lawn.", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
    { SEED_IMITATER, "Free Imitation", "零费模仿", "模仿者的种植花费变为0。与整列模仿互斥。", "Imitater costs 0 sun to plant. Mutually exclusive with Column Imitation.", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
    { SEED_IMITATER, "Column Imitation", "整列模仿", "模仿者花费翻倍，种下时在同列可种的格子各种一株。与零费模仿互斥。", "Imitater costs twice as much and plants in each eligible tile in its column. Mutually exclusive with Free Imitation.", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 3 },
    { SEED_IMITATER, "Complete Imitation", "全能模仿", "复制株获得该植物所有可用专属词条，未抽到的按一层。冲突形态在战前选定。", "The copy gains every available exclusive trait with at least one stack. Choose between conflicting forms before battle.", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 3 },
    { SEED_NONE, "Vertical Bowling", "纵向保龄球", "保龄球沿种植列\n上下往返 10 秒。\n爆炸球可反复引爆", "Balls roll up and down their column for 10s.\nExplosive balls can detonate repeatedly", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 2 },
    { SEED_PEASHOOTER, "Crowd Peas", "越战越勇", "发射时同行每有\n1只敌方僵尸\n豌豆大小和伤害\n各+15%", "At launch, +15% pea size and damage per foe in this lane", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 3 },
    { SEED_TALLNUT, "Tower Slam", "泰山压顶", "冷却减半，血量降至\n75%时体型翻倍\n跃起砸击3×3格\n伤害等于剩余生命\n砸后退场", "Half recharge\nGrow 2x at 75% HP\nHit a 3x3 area for\nremaining HP,\nthen vanish", 0.0f, 1, false, RUN_UPGRADE_KIND_EFFECT, 3 },
};

const RunPlantUpgradeDef& GetRunPlantBuff2Def(int theIndex)
{
	if (theIndex < 0 || theIndex >= RUN_PLANT_BUFF2_COUNT) return gRunPlantBuff2Defs[0];
	return gRunPlantBuff2Defs[theIndex];
}

float RunTallNutHealthMultiplier(int stacks)
{
    return stacks > 0 ? 1.0f + GetRunPlantBuff2Def(RUN_BUFF2_TALLNUT_VITALITY).mPerStackMul : 1.0f;
}

int RunPlantBuff2IndexFor(SeedType thePlant)
{
	for (int i = 0; i < RUN_BUFF2_DISPATCH; i++)
	{
		if (gRunPlantBuff2Defs[i].mPlant == thePlant) return i;
	}
	return -1;
}

// 进池白名单：条目在**消费端落地批**才加 case（「抽到了没效果」比「抽不到」更伤）。
// 批 0 全不进池——纯结构批，行为零变化。#1 向日葵（FIRSTLIGHT）与老条「丰收」同轴，
// 待用户定案前永不进池（docs/06 §8.6 ⚠）。
bool RunPlantBuff2InPool(int theIndex)
{
	if (theIndex >= RUN_BUFF2_DISPATCH && theIndex < RUN_PLANT_BUFF2_COUNT) return true;
	switch (theIndex)
	{
	case RUN_BUFF2_PIERCE:		// 批 1 穿透族：豌豆/寒冰/三线直射弹无限穿透（挂点 Plant::Fire）
	case RUN_BUFF2_FROSTPIERCE:
	case RUN_BUFF2_TRIDENT:
		return true;
	case RUN_BUFF2_SUPPRESS:	// 批 2 节奏/费用/伤害族：双发攻速 ×0.7/层（通用 RHYTHM 挂点）
	case RUN_BUFF2_SWIFTDIG:	// 墓碑吞噬 ×0.5/层（UpdateGraveBuster 计时）
	case RUN_BUFF2_FREEPLANT:	// 分裂豌豆 0 费（GetCost）
	case RUN_BUFF2_HEAVYTOSS:	// 卷心菜伤害 +50%/层（DoImpact 单发分支；2026-10-10 从 DoSplashDamage 挪来）
		return true;
	case RUN_BUFF2_BEDROCK:		// 批 3 血量改写族：胆小菇血量写死 4000（Plant 构造）
	case RUN_BUFF2_ROCKFLESH:	// 忧郁菇基础1000再乘生命加成；普通巨人每砸200，其他伤害正常。
	case RUN_BUFF2_GUIDE:		// 大蒜 20 血 + 被吃全行换道（EatPlant → SwitchLanes）
		return true;
	case RUN_BUFF2_DEATHSPORE:	// 批 4 死亡触发族：小喷菇被啃掉爆炸 900/层（EatPlant 死亡点）
	case RUN_BUFF2_DEATHBRINE:	// 海蘑菇同款（同挂点）
	case RUN_BUFF2_LEGACY:		// 双子向日葵自动拾取阳光增值20%（Plant::UpdatePurpleBuffs）
		return true;
	case RUN_BUFF2_FETID:		// 批 5 命中附加族：大喷菇命中软减速 20%/层 3 秒（DoRowAreaDamage）
	case RUN_BUFF2_OPENWOUND:	// 地刺：被扎者受全伤 +30%/层（Zombie::TakeDamage 查脚下格）
	case RUN_BUFF2_DEEPFREEZE:	// 冰西瓜：每6次主攻击释放三行冰浪（Plant::Fire）
		return true;
	case RUN_BUFF2_BOOSTGROW:	// 批 6 经济族：阳光菇首产后立即长大（UpdateProductionPlant）
	case RUN_BUFF2_FORTUNE:		// 金盏花 +10%/层 概率产金/钻币（同函数 MARIGOLD 分支）
	case RUN_BUFF2_GOLDTOUCH:	// 吸金磁：银币必变金币，每币额外10阳光（UpdateGoldMagnetShroom）
		return true;
	case RUN_BUFF2_SCORCHED:	// 批 7 灰烬/投掷族：樱桃焦土 DoT 300×层/秒 3 秒（DoSpecial+Zombie::Update）
	case RUN_BUFF2_DOOMRADIUS:	// 毁灭菇爆炸半径 +50%/层（DoSpecial 半径乘）
	case RUN_BUFF2_CHAINBURN:	// 辣椒爆炸次数 +1（DoSpecial 自爆倒计时重置）
	case RUN_BUFF2_ROLLING:		// 西瓜落地前滚 1 格再炸（Projectile::DoImpact 二次直伤）
	case RUN_BUFF2_MINEREGROW:	// 土豆雷引爆后 3 秒原位重埋（DoSpecial 转埋土态）
		return true;
	case RUN_BUFF2_THORNS:		// 批 8 机制杂项族：坚果啃食者 40×层/秒 反伤（Zombie::EatPlant）
	case RUN_BUFF2_CHAINBITE:	// 大嘴花咬死后有目标就再咬 +1/层（UpdateChomper）
	case RUN_BUFF2_FRAGRANCE:	// 魅惑僵尸啃咬伤害 ×2/层（Zombie::EatZombie）
	case RUN_BUFF2_FROSTARMOR:	// 寒冰菇冰冻结束全场减速 35% 20 秒（Zombie 解冻点 + ApplyAnimRate）
	case RUN_BUFF2_LEAP:		// 窝瓜砸击数 ×2/层 + 上下行跳砸（UpdateSquash/FindSquashTarget）
	case RUN_BUFF2_FLAMESPLASH:	// 火弹溅射放行 ±1 行且不摊薄（Projectile 溅射两处）
	case RUN_BUFF2_TWILIGHT:	// 路灯照亮格内植物攻速 ×0.75/层（PlantShootSpeed 灯照判定）
		return true;
	case RUN_BUFF2_TRISPIKE:	// 批 8b 机制杂项族（后半）：仙人掌三行发射（Fire 补上下行尖刺）
	case RUN_BUFF2_GALE:		// 三叶草吹风把全场僵尸推离 1 格/层（BlowAwayFliers）
	case RUN_BUFF2_REGROW:		// 南瓜头每 15 秒回 10%×层 血（UpdateAbilities PUMPKINSHELL 分支）
	case RUN_BUFF2_MAGNETTHROW:	// 磁力菇吸走防具时 1200×层 直伤（MagnetShroomAttactItem）
	case RUN_BUFF2_BUTTERFEAST:	// 玉米投手黄油率 +25%/层、时长 +1 秒/层（FindTargetAndFire 骰点 + Projectile 命中）
	case RUN_BUFF2_FIREPEA:		// 机枪射手：25%子弹替换为80伤直射西瓜（Plant::Fire）
	case RUN_BUFF2_TWINCOB:		// 玉米加农炮：十字五点错峰轰炸（Plant::Fire）
		return true;
	default:
		return false;
	}
}

const char* GetRunChoiceName(int theId)
{
    const int extras = int(RUN_BUFF_COUNT) + int(RUN_PLANT_UPGRADE_COUNT);
    if (theId == extras + RUN_BUFF2_EMO_DAMAGE || theId == extras + RUN_BUFF2_CROWD_PEA ||
        theId == extras + RUN_BUFF2_TALLNUT_SLAM || theId == extras + RUN_BUFF2_TALLNUT_VITALITY ||
        theId == int(RUN_BUFF_COUNT) + int(RUN_UPGRADE_TALLNUT) ||
        theId == int(RUN_BUFF_COUNT) + int(RUN_UPGRADE_GLOOMSHROOM))
        return GetRunChoiceDisplayName(theId);
	if (theId >= RUN_BUFF_COUNT + RUN_PLANT_UPGRADE_COUNT) return GetRunPlantBuff2Def(theId - RUN_BUFF_COUNT - RUN_PLANT_UPGRADE_COUNT).mName;
	if (theId >= RUN_BUFF_COUNT) return GetRunPlantUpgradeDef(theId - RUN_BUFF_COUNT).mName;
	return GetRunBuffDef(theId).mName;
}

// 词条查看器专用（2026-10-11 语言显示批）：按当前语言取条目显示名——中文档 mNameZh /
// 英文档 mName。三选一屏按钮与图鉴标题不经过这里：那边是位图字体/既有排版，只认英文名。
const char* GetRunChoiceDisplayName(int theId)
{
	if (theId >= RUN_BUFF_COUNT + RUN_PLANT_UPGRADE_COUNT)
	{
		const RunPlantUpgradeDef& aDef = GetRunPlantBuff2Def(theId - RUN_BUFF_COUNT - RUN_PLANT_UPGRADE_COUNT);
		return ModText::IsChinese() ? aDef.mNameZh : aDef.mName;
	}
	if (theId >= RUN_BUFF_COUNT)
	{
		const RunPlantUpgradeDef& aDef = GetRunPlantUpgradeDef(theId - RUN_BUFF_COUNT);
		return ModText::IsChinese() ? aDef.mNameZh : aDef.mName;
	}
	const RunBuffDef& aDef = GetRunBuffDef(theId);
	return ModText::IsChinese() ? aDef.mNameZh : aDef.mName;
}

// 封顶条目的说明尾部机械追加语言相称的上限后缀（方案 §2.5）：基础文案只管效果，
// 上限只在 mMaxStacks 一处维护。返回静态缓冲——屏上取到就画，别存指针。
const char* GetRunChoiceDesc(int theId)
{
	const char* aDesc;
	int aMaxStacks;
	if (theId >= RUN_BUFF_COUNT + RUN_PLANT_UPGRADE_COUNT)
	{
		const RunPlantUpgradeDef& aDef = GetRunPlantBuff2Def(theId - RUN_BUFF_COUNT - RUN_PLANT_UPGRADE_COUNT);
		aDesc = ModText::IsChinese() ? aDef.mDesc : aDef.mDescEn;
		aMaxStacks = aDef.mMaxStacks;
	}
	else if (theId >= RUN_BUFF_COUNT)
	{
		const RunPlantUpgradeDef& aDef = GetRunPlantUpgradeDef(theId - RUN_BUFF_COUNT);
		aDesc = ModText::IsChinese() ? aDef.mDesc : aDef.mDescEn;
		aMaxStacks = aDef.mMaxStacks;
	}
	else
	{
		const RunBuffDef& aDef = GetRunBuffDef(theId);
		aDesc = ModText::IsChinese() ? aDef.mDesc : aDef.mDescEn;
		aMaxStacks = aDef.mMaxStacks;
	}
	if (aMaxStacks <= 0) return aDesc;

	static std::string sCappedDesc;
	sCappedDesc = aDesc;
	if (ModText::IsChinese())
	{
		sCappedDesc += "，至多 ";
		sCappedDesc += std::to_string(aMaxStacks);
		sCappedDesc += " 层";
	}
	else
	{
		sCappedDesc += ", up to ";
		sCappedDesc += std::to_string(aMaxStacks);
		sCappedDesc += aMaxStacks == 1 ? " stack" : " stacks";
	}
	return sCappedDesc.c_str();
}

// 这条条目封顶几层（0 = 无限）。抽取过滤与屏上「已有 x/N」都走它。
int GetRunChoiceMaxStacks(int theId)
{
	if (theId >= RUN_BUFF_COUNT + RUN_PLANT_UPGRADE_COUNT) return GetRunPlantBuff2Def(theId - RUN_BUFF_COUNT - RUN_PLANT_UPGRADE_COUNT).mMaxStacks;
	if (theId >= RUN_BUFF_COUNT) return GetRunPlantUpgradeDef(theId - RUN_BUFF_COUNT).mMaxStacks;
	return GetRunBuffDef(theId).mMaxStacks;
}

// 弱词条删条（审计批 2026-10-09，docs/07 同日条目）：花盆/睡莲的血量行对 300 血底子 ≈ 无感
// （§8.6 第二 buff 评审同口径先例：这两株的新条已删）。表行与挂点保留——老档里已叠的
// 层数照常生效、id 空间与检查点一字不动——只是不再进抽取池。
// 经济批 2026-10-09 追加：墓碑吞噬者「Quick Dig」删条（效用窄，用户令删）——处置同上，
// 挂点（Plant.cpp::UpdateGraveBuster）保留供存量档。
// 魅惑批 2026-10-11 追加：魅惑菇「Devotion」曾短暂下架（无上限连锁倒戈太强），当晚即
// 恢复进池——负面代价「魅惑菇种植冷却 ×6」见 Plant::GetRefreshTime（docs/03 §5.78）。
bool RunPlantUpgradeInPool(SeedType thePlant)
{
	return thePlant != SeedType::SEED_FLOWERPOT && thePlant != SeedType::SEED_LILYPAD
		&& thePlant != SeedType::SEED_GRAVEBUSTER;
}

// 稀有度档位（权重批 2026-10-09，docs/06 §8.7）：全局/单株两类都查 mRarity。
// 两表已全量填档（75efd06，3★14/2★36/1★6，分布见 §8.2）。
int GetRunChoiceRarity(int theId)
{
	if (theId < 0) return 0;
	if (theId >= RUN_BUFF_COUNT + RUN_PLANT_UPGRADE_COUNT)
	{
		int aIdx = theId - RUN_BUFF_COUNT - RUN_PLANT_UPGRADE_COUNT;
		if (aIdx >= RUN_PLANT_BUFF2_COUNT) return 0;
		return GetRunPlantBuff2Def(aIdx).mRarity;
	}
	if (theId >= RUN_BUFF_COUNT)
	{
		int aIdx = theId - RUN_BUFF_COUNT;
		if (aIdx >= RUN_PLANT_UPGRADE_COUNT) return 0;
		return GetRunPlantUpgradeDef(aIdx).mRarity;
	}
	return GetRunBuffDef(theId).mRarity;
}

// id → 所属植物（批 0 结构）：全局 → SEED_NONE；两张单株表各查各的 mPlant。
// RunState::RollChoices 抽中一条单株条后按它把同株其余条目从候选摘除——
// 一屏三张里同一株的老/新条至多出现 1 条（§8.6.1 矛盾对互斥：寒冰射手/玉米投手
// 的新旧两条都是同株关系，被这条规则一并管住）。
SeedType GetRunChoicePlant(int theId)
{
	if (theId >= RUN_BUFF_COUNT + RUN_PLANT_UPGRADE_COUNT)
		return GetRunPlantBuff2Def(theId - RUN_BUFF_COUNT - RUN_PLANT_UPGRADE_COUNT).mPlant;
	if (theId >= RUN_BUFF_COUNT)
		return GetRunPlantUpgradeDef(theId - RUN_BUFF_COUNT).mPlant;
	return SeedType::SEED_NONE;
}

// @pvz-online: one saved family trait can belong to several plants without duplicate pool entries.
uint64_t GetRunChoicePlantMask(int theId)
{
    const int base = RUN_BUFF_COUNT + RUN_PLANT_UPGRADE_COUNT;
    if (theId == base + RUN_BUFF2_SHARED_FUMES)
        return (uint64_t(1) << SEED_FUMESHROOM) | (uint64_t(1) << SEED_GLOOMSHROOM);
    if (theId == base + RUN_BUFF2_ROOF_PEAS)
        return (uint64_t(1) << SEED_PEASHOOTER) | (uint64_t(1) << SEED_SNOWPEA) |
            (uint64_t(1) << SEED_REPEATER) | (uint64_t(1) << SEED_THREEPEATER) |
            (uint64_t(1) << SEED_SPLITPEA) | (uint64_t(1) << SEED_GATLINGPEA);
    if (theId == base + RUN_BUFF2_SPIKE_REACH || theId == base + RUN_BUFF2_SPIKE_DIGGER)
        return (uint64_t(1) << SEED_SPIKEWEED) | (uint64_t(1) << SEED_SPIKEROCK) | (uint64_t(1) << SEED_TANGLEKELP);
    if (theId == base + RUN_BUFF2_LOBBER_SPLIT)
        return (uint64_t(1) << SEED_CABBAGEPULT) | (uint64_t(1) << SEED_KERNELPULT) |
            (uint64_t(1) << SEED_MELONPULT) | (uint64_t(1) << SEED_WINTERMELON);
    SeedType plant = GetRunChoicePlant(theId);
    return plant >= 0 && plant < 64 ? uint64_t(1) << plant : 0;
}

std::vector<int> GetRunPlantChoices(SeedType plant)
{
    std::vector<int> choices;
    if (plant < 0 || plant >= 64) return choices;
    const uint64_t mask = uint64_t(1) << plant;
    const int first = RunPlantUpgradeIndexFor(plant);
    if (first >= 0 && RunPlantUpgradeInPool(plant)) choices.push_back(RUN_BUFF_COUNT + first);
    const int extraBase = RUN_BUFF_COUNT + RUN_PLANT_UPGRADE_COUNT;
    for (int index = 0; index < RUN_PLANT_BUFF2_COUNT; ++index)
        if (RunPlantBuff2InPool(index) && (GetRunChoicePlantMask(extraBase + index) & mask))
            choices.push_back(extraBase + index);
    return choices;
}

// 经济条清单（经济权重批 2026-10-09，用户拍板）：享受经济系数 e 的条目——产阳光三件套
// （向日葵/阳光菇/双子）+ 丰饶/速种/天降 + 咖啡豆/卷心菜。金盏花/吸金磁不列（冻结条保持
// 照旧——照常进池、不吃 e）。第二 buff 批 9（同日）：第二表段补「免植」（分裂豌豆 #28——
// 对齐老表卷心菜 0 费先例）与「遗泽」（双子向日葵 #41——对齐老表双子产阳先例）。
static bool IsEconomyRunChoice(int theId)
{
	if (theId < 0) return false;
	if (theId < RUN_BUFF_COUNT)
	{
		return theId == RUN_BUFF_ABUNDANCE || theId == RUN_BUFF_FASTSEED || theId == RUN_BUFF_SKYFALL;
	}
	int aIdx = theId - RUN_BUFF_COUNT;
	if (aIdx >= RUN_PLANT_UPGRADE_COUNT)
	{
		// 第二表段（批 6 经济族起）：只认局内阳光产能/费用向——「催长」（阳光菇 #9）、
		// 「免植」、双子「聚光增幅」及吸金磁「点石成金」均影响局内阳光；
        // 金盏花只产档案金币，仍不计入经济权重。
		int aIdx2 = aIdx - RUN_PLANT_UPGRADE_COUNT;
		return aIdx2 == RUN_BUFF2_BOOSTGROW || aIdx2 == RUN_BUFF2_FREEPLANT || aIdx2 == RUN_BUFF2_LEGACY || aIdx2 == RUN_BUFF2_GOLDTOUCH;
	}
	switch (GetRunPlantUpgradeDef(aIdx).mPlant)
	{
	case SeedType::SEED_SUNFLOWER:
	case SeedType::SEED_SUNSHROOM:
	case SeedType::SEED_TWINSUNFLOWER:
	case SeedType::SEED_INSTANT_COFFEE:
	case SeedType::SEED_CABBAGEPULT:
		return true;
	default:
		return false;
	}
}

// 抽取权重：未定档恒 1（零行为）；定档后 = 档位基值 1★12/2★6/3★1（2026-10-09 批 A：
// 其余档翻倍、3★ 不动 = 3★ 相对出率减半；直接降 3★ 会撞下面的 aW<1 地板），全局条再乘
// k、经济条再乘 e、1★/2★ 全局条最后减半（千分比四舍五入；三个独立旋钮，减半为用户令
// 「1 2星全局buff权重降低至原来一半」，2026-10-10）。
// RunState::RollChoices 按它做同屏加权无放回抽取。
int GetRunChoiceWeight(int theId)
{
	static const int aBase[4] = { 2, 12, 6, 1 };	// 未标 / 1★ / 2★ / 3★（批 A 前是 {1,6,3,1}）
	int aRarity = GetRunChoiceRarity(theId);
	if (aRarity < 0 || aRarity > 3) aRarity = 0;
	int aW = aBase[aRarity];
	if (aRarity > 0 && theId >= 0 && theId < RUN_BUFF_COUNT)
		aW = (aW * RUN_GLOBAL_WEIGHT_K_PERMILLE + 500) / 1000;
	if (aRarity > 0 && IsEconomyRunChoice(theId))
		aW = (aW * RUN_ECON_WEIGHT_K_PERMILLE + 500) / 1000;
	// 2026-10-10（用户令）：1★/2★ 全局条按最终权重再减半；3★ 全局（排山倒海）不动。
	if (aRarity > 0 && aRarity <= 2 && theId >= 0 && theId < RUN_BUFF_COUNT)
		aW = (aW * RUN_GLOBAL_LOWTIER_HALF_PERMILLE + 500) / 1000;
	if (aW < 1) aW = 1;
	return aW;
}

// 单株升级列顶那行【植物名】（2026-10-03 玩家反馈）：按钮名字是英文位图字体塞不下中文，
// 说明文案批 2 起多数也不含植物名（「射击间隔逐层 ×0.75」这种）——不单独标出来，
// 屏上分不清这条 buff 是哪株的。按 SeedType 查（表里一株最多一条）；新批次往表里
// 插行时这里同步加名字。全局增益（或漏了名字）→ NULL，屏上不画标题行。
// 语言批 2026-10-03：中/英各一列，按当前语言择一（英文名用官方名，与位图字体按钮/
// 种子卡上的名字对得上）。词条查看器同一张表。
static const struct { SeedType mPlant; const char* mZh; const char* mEn; } gRunPlantUpgradeNames[] =
{
	{ SeedType::SEED_PEASHOOTER,   "豌豆射手",  "Peashooter" },
	{ SeedType::SEED_SUNFLOWER,    "向日葵",    "Sunflower" },
	{ SeedType::SEED_CHERRYBOMB,   "樱桃炸弹",  "Cherry Bomb" },
	{ SeedType::SEED_WALLNUT,      "坚果墙",    "Wall-nut" },
	{ SeedType::SEED_POTATOMINE,   "土豆雷",    "Potato Mine" },
	{ SeedType::SEED_SNOWPEA,      "寒冰射手",  "Snow Pea" },
	{ SeedType::SEED_CHOMPER,      "大嘴花",    "Chomper" },
	{ SeedType::SEED_REPEATER,     "双发射手",  "Repeater" },
	{ SeedType::SEED_PUFFSHROOM,   "小喷菇",    "Puff-shroom" },
	{ SeedType::SEED_SUNSHROOM,    "阳光菇",    "Sun-shroom" },
	{ SeedType::SEED_FUMESHROOM,   "大喷菇",    "Fume-shroom" },
	{ SeedType::SEED_GRAVEBUSTER,  "墓碑吞噬者","Grave Buster" },
	{ SeedType::SEED_HYPNOSHROOM,  "魅惑菇",    "Hypno-shroom" },
	{ SeedType::SEED_SCAREDYSHROOM,"胆小菇",    "Scaredy-shroom" },
	{ SeedType::SEED_ICESHROOM,    "寒冰菇",    "Ice-shroom" },
	{ SeedType::SEED_DOOMSHROOM,   "毁灭菇",    "Doom-shroom" },
	{ SeedType::SEED_LILYPAD,      "睡莲",      "Lily Pad" },
	{ SeedType::SEED_SQUASH,       "窝瓜",      "Squash" },
	{ SeedType::SEED_THREEPEATER,  "三线射手",  "Threepeater" },
	{ SeedType::SEED_TANGLEKELP,   "缠绕海草",  "Tangle Kelp" },
	{ SeedType::SEED_JALAPENO,     "火爆辣椒",  "Jalapeno" },
	{ SeedType::SEED_SPIKEWEED,    "地刺",      "Spikeweed" },
	{ SeedType::SEED_TORCHWOOD,    "火炬树桩",  "Torchwood" },
	{ SeedType::SEED_TALLNUT,      "高坚果",    "Tall-nut" },
	{ SeedType::SEED_SEASHROOM,    "海蘑菇",    "Sea-shroom" },
	{ SeedType::SEED_PLANTERN,     "路灯花",    "Plantern" },
	{ SeedType::SEED_CACTUS,       "仙人掌",    "Cactus" },
	{ SeedType::SEED_BLOVER,       "三叶草",    "Blover" },
	{ SeedType::SEED_SPLITPEA,     "分裂豌豆",  "Split Pea" },
	{ SeedType::SEED_STARFRUIT,    "杨桃",      "Starfruit" },
	{ SeedType::SEED_PUMPKINSHELL, "南瓜头",    "Pumpkin" },
	{ SeedType::SEED_MAGNETSHROOM, "磁力菇",    "Magnet-shroom" },
	{ SeedType::SEED_CABBAGEPULT,  "卷心菜投手","Cabbage-pult" },
	{ SeedType::SEED_FLOWERPOT,    "花盆",      "Flower Pot" },
	{ SeedType::SEED_KERNELPULT,   "玉米投手",  "Kernel-pult" },
	{ SeedType::SEED_INSTANT_COFFEE,"咖啡豆",   "Coffee Bean" },
	{ SeedType::SEED_GARLIC,       "大蒜",      "Garlic" },
	{ SeedType::SEED_UMBRELLA,     "保护伞",    "Umbrella Leaf" },
	{ SeedType::SEED_MARIGOLD,     "金盏花",    "Marigold" },
	{ SeedType::SEED_MELONPULT,    "西瓜投手",  "Melon-pult" },
	{ SeedType::SEED_GATLINGPEA,   "机枪射手",  "Gatling Pea" },
	{ SeedType::SEED_TWINSUNFLOWER,"双子向日葵","Twin Sunflower" },
	{ SeedType::SEED_GLOOMSHROOM,  "忧郁菇",    "Gloom-shroom" },
	{ SeedType::SEED_CATTAIL,      "猫尾草",    "Cattail" },
	{ SeedType::SEED_WINTERMELON,  "冰西瓜",    "Winter Melon" },
	{ SeedType::SEED_GOLD_MAGNET,  "吸金磁",    "Gold Magnet" },
	{ SeedType::SEED_SPIKEROCK,    "地刺王",    "Spikerock" },
	{ SeedType::SEED_COBCANNON,    "玉米加农炮","Cob Cannon" },
};

// 按 SeedType 直查植物显示名（局内词条查看器用：那边手里是表行 + 层数，没有 id）。
const char* GetRunPlantName(SeedType thePlant)
{
	bool aChinese = ModText::IsChinese();
	for (int i = 0; i < (int)(sizeof(gRunPlantUpgradeNames) / sizeof(gRunPlantUpgradeNames[0])); i++)
	{
		if (gRunPlantUpgradeNames[i].mPlant == thePlant)
			return aChinese ? gRunPlantUpgradeNames[i].mZh : gRunPlantUpgradeNames[i].mEn;
	}
	return NULL;
}

const char* GetRunChoicePlantName(int theId)
{
    const int base = RUN_BUFF_COUNT + RUN_PLANT_UPGRADE_COUNT;
    if (theId == base + RUN_BUFF2_SHARED_FUMES) return ModText::Tr("大喷菇 / 忧郁菇", "Fume / Gloom");
    if (theId == base + RUN_BUFF2_ROOF_PEAS) return ModText::Tr("豌豆类", "Pea shooters");
    if (theId == base + RUN_BUFF2_SPIKE_REACH || theId == base + RUN_BUFF2_SPIKE_DIGGER)
        return ModText::Tr("地刺类", "Spikes");
    if (theId == base + RUN_BUFF2_LOBBER_SPLIT) return ModText::Tr("投手类", "Lobbers");
	SeedType aPlant = GetRunChoicePlant(theId);
	if (aPlant == SeedType::SEED_NONE) return NULL;
	return GetRunPlantName(aPlant);
}
