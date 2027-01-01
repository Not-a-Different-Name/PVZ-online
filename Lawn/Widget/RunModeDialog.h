#ifndef __RUNMODEDIALOG_H__
#define __RUNMODEDIALOG_H__

#include "LawnDialog.h"

// ButtonWidget 不用前向声明：LawnDialog.h → widget/Dialog.h 已在 namespace Sexy 里
// 声明过，这里再来一份全局的会和 using namespace Sexy 撞成二义（C2872）。
class LawnStoneButton;
class CjkStoneButton;

// @pvz-online: M4-b 选模式页。点大墓碑开新局时先问一句"这一局打多长"：
// 三张卡片横排（画法照 ChallengeScreen 的小游戏卡：石板边框 + 缩略图标 + 卡上名字），
// 点哪张 = 选哪个时长档，底部一枚"取消"石头按钮 = 关弹窗不开局（等待必须有出路）。
// MOD_BUILD 27 起再多一行"出怪难度"（轻松/标准/高压三枚小石头按钮，选中 = 按下态贴图，
// 点了不关弹窗）：房主定全队出怪倍率（乘在顺位乘数上，见 Board::PickZombieWaves）。
// 阻塞式 WaitForResult 收结果：返回值是卡片按钮编号（RunModeDialog_Mode0 = 完整版，
// 往后依序普通/快速）或 Dialog::ID_NO（取消）；换算回档位、读 mDiffSel 在 LawnApp 一侧做
// （读成员安全：WaitForResult 的自动收摊是 SafeDeleteList 延迟删，框架自己也这么读 mResult）。
// 联机不另问：只有主机走到这一页，选完由 START_LEVEL 的模式字节 + 难度字节带动队友。
// @pvz-online: 无尽变体（MOD_BUILD 37，2026-10-10）：theEndlessScene >= 0 时本页改当
// 「无尽设置」——三张时长卡整行撤掉，原位摆一行锁定的环境名（白天/夜晚/泳池/浓雾/屋顶，
// 由点的那张 Endless 卡定死）；出怪难度行与「高级选项…」对单机也摆（无尽单机同样吃这些档）；
// 底行多一枚「开始」按钮（RunModeDialog_Start）——结果 id 换成它，取消照旧。时长档固定
// 为 RunState::RUN_MODE_ENDLESS，由 LawnApp 一侧的 StartRun 带走场景号。
class RunModeDialog : public LawnDialog
{
public:
	enum
	{
		RunModeDialog_Mode0 = 100,	// 与 RunPickDialog 的选卡同段：避开 Dialog::ID_YES/NO（1000+）
		RunModeDialog_Mode1,
		RunModeDialog_Mode2,
		RunModeDialog_Diff0 = 110,	// 难度预设五档
		RunModeDialog_Diff1,
		RunModeDialog_Diff2,
        RunModeDialog_Diff3,
        RunModeDialog_Diff4,
		RunModeDialog_Options = 115,	// 「高级选项…」按钮（MOD_BUILD 35）：开 RunOptionsDialog
		RunModeDialog_Start = 120	// 无尽变体的「开始」（MOD_BUILD 37）
	};

	ButtonWidget*		mCardButtons[3];	// 三张模式卡（隐形占位收点击，画在 Dialog::Draw 里）；无尽变体不收、不画
	ButtonWidget*		mDiffButtons[5];	// 难度预设五枚（mShowDiff 为假时全 nullptr）；选中 = mInverted
	bool				mShowDiff;			// 联机主机（或无尽变体）才有难度行与「高级选项…」
	int					mEndlessScene;		// >= 0 = 无尽变体（锁定的场景 0..4）；-1 = 普通选模式页
	int					mDiffSel;
    bool mRandomBuffs = false;
    void ChoosePreset(int tier);
    void RefreshPresetCaption();
	// 高级选项值（批 C 起）：由弹出的 RunOptionsDialog 回填（取消不改），LawnApp 在
	// WaitForResult 之后与 mDiffSel 一起读走、传进 StartRun。
	int					mScaleSel;			// RunState::RUN_SCALE_*（默认标准）
	int					mTempoSel;			// RunState::RUN_TEMPO_*（默认标准）
	int					mZombotanySel;		// 植物僵尸混入开关（0 关 1 开，默认关）
	int					mBossSel;			// 巨型 boss 档（0 关 / 1 仅末关 / 2 末关+场景3，默认 2；无尽档恒按关处理）
	int					mBuffMultSel;		// 增益倍选档（RunState::RUN_BUFFMULT_*，默认 ×1；MOD_BUILD 43）
	int					mLadderSel;			// 场景难度阶梯档（RunState::RUN_LADDER_*，默认现状 STD；MOD_BUILD 45）
	int					mZombieBuffSel;		// 僵尸 buff 档（0 关 / 1 / 2，默认 1 条；MOD_BUILD 45）
	int					mSpeedSel; // 僵尸移速成长档（0 无 / 1 ×1.03 / 2 ×1.05，默认无；2026-10-16）
	int mFirstWaveSel;
    int mEndlessOptions=141;
	CjkStoneButton*	mCancelButton;		// 取消 = 关弹窗不开局
	CjkStoneButton*	mStartButton;		// 无尽变体的「开始」（普通页 nullptr）
	ButtonWidget*		mOptionsButton;		// 「高级选项…」（mShowDiff 为假时 nullptr）
	int					mCancelWidth;		// 构造时按标签量好（石材贴图整段），Resize 直接用
	int					mStartWidth;
	int					mOptionsWidth;
	int					mDiffWidths[5];		// 五枚难度按钮的宽度（等宽，取最长标签量好）
	int					mDiffCaptionY;		// "出怪难度"一行的顶部（ModText 顶对齐口径）
	std::string			mTitle;				// UTF-8 原样（绘制走 ModText::WideFromUtf8）
	std::string			mCardNames[3];		// 卡上名字（UTF-8 原样）
	std::string			mSceneLine;			// 无尽变体锁定的环境名（UTF-8 原样，摆在三卡原位）
	std::string			mDiffLabels[5];		// 难度按钮标签（UTF-8 原样）
	std::string			mDiffCaption;		// 难度行的小标题（UTF-8 原样）
	int					mTitleY;			// 标题顶部（ModText 顶对齐口径）
	int					mSceneY;			// 环境名一行顶部（无尽变体）

public:
	RunModeDialog(LawnApp* theApp, bool theShowDiff, int theEndlessScene = -1);
	virtual ~RunModeDialog();

	virtual void		Draw(Graphics* g);
	virtual void		Resize(int theX, int theY, int theWidth, int theHeight);
	virtual void		AddedToManager(WidgetManager* theWidgetManager);
	virtual void		RemovedFromManager(WidgetManager* theWidgetManager);
	virtual void		ButtonPress(int theId);
	virtual void		ButtonDepress(int theId);
	virtual void		KeyDown(KeyCode theKey);
};

#endif
