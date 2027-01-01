#include "Run/RunImitation.h"
#include "Run/RunStacking.h"
#include "Run/RunPlantTraits.h"
#include <unordered_map>
#include "Lawn/Observer/ObserverIsolation.h"
#include <climits>
#include "Run/RunSpeciesRuntime.h"
#include "TeamPlay.h"
#include "Run/RunSpeciesRules.h"
#include <memory>
#include <new>
#include <unordered_set>
#include "Run/EndlessLawn.h"
#include "Widget/NextWaveControl.h"
#include "CoopPlay.h"
#include "Widget/CoopHud.h"
#include "Widget/DamageStatsView.h"
#include <time.h>
#include "Run/RunMath.h"
#include "Run/AnimationAdmission.h"
#include "Run/FrostArmorBatch.h"
#include "ZenGarden.h"
#include "BoardInclude.h"
#include "Lawn/Observer/ObserverBoard.h"
#include "Widget/AdmissionBoard.h"
#include "System/Music.h"
#include "System/SaveGame.h"
#include "Widget/LawnDialog.h"
#include "System/PlayerInfo.h"
#include "System/PoolEffect.h"
#include "System/PopDRMComm.h"
#include "System/TypingCheck.h"
#include "System/ReanimationLawn.h"
#include "Widget/StoreScreen.h"
#include "Widget/AwardScreen.h"
#include "../Sexy.TodLib/Trail.h"
#include "Widget/ChallengeScreen.h"
#include "../Sexy.TodLib/TodDebug.h"
#include "../Sexy.TodLib/TodFoley.h"
#include "Widget/SeedChooserScreen.h"
#include "../Sexy.TodLib/Attachment.h"
#include "../Sexy.TodLib/Reanimator.h"
#include "widget/Dialog.h"
#include "misc/MTRand.h"
#include "../Sexy.TodLib/TodParticle.h"
#include "graphics/SysFont.h"
#include "../Sexy.TodLib/EffectSystem.h"
#include "../Sexy.TodLib/TodStringFile.h"
#include "graphics/ImageFont.h"
#include "sound/BassLoader.h"
#include "sound/SoundManager.h"
#include "widget/ButtonWidget.h"
#include "widget/WidgetManager.h"
#include "sound/SoundInstance.h"

//#define SEXY_PERF_ENABLED
#include "misc/PerfTimer.h"
#include "Widget/AchievementsWidget.h"
#include "Online/NetSession.h"
#include "Online/QuickChat.h"
#include "ModText.h"
#include "Run/RunState.h"
#include "Run/RunBuffs.h"
#include "Run/RunZombieRoster.h"

//#define SEXY_MEMTRACE
//#include "../SexyAppFramework/memmgr.h"
#include "Run/GarlicPulse.h"

bool gShownMoreSunTutorial = false;

// @pvz-online: 发阳光档位（MOD_BUILD 38，2026-10-10 用户定案）——档位 100（发送方扣）、
// 税 10（到账 90）、冷却 300 帧 ≈ 5 秒（按发送方各自计）、选择态 500 帧 ≈ 5 秒无操作自动退。
// 交互（2026-10-10 用户改版）：按 G 进选择态、1-6 直选队友席位。实现在 TrySendSunGift
//（漏怪传递段旁）。天降演出固定三枚面额币（50+25+15），只作视觉示意、金额以横幅为准。
static const int	kSunGiftAmount = 100;
static const int	kSunGiftTax = 10;
static const int	kSunGiftSelectFrames = 500;
static const int	kSunGiftCooldownFrames = 300;

// @pvz-online: 局内快捷聊天的中文绘制自 2026-10-03 语言批起走 ModText 的宽字符直绘
// （UTF-8 → UTF-16 → TextOutW，与系统码页脱钩）；原先这里有一份 Utf8ToAnsi +
// SysFont(TextOutA) 的本地助手，已并入 Lawn/ModText。

// 把种子卡图（图集 cel / Plant::DrawSeedType，种子栏同源）缩放画在 (theX, theY) 左上角。
// SeedPacketDrawSeed 的两条内部支路都按 g 的变换绘制，所以用"平移 + 缩放"的子图形：
// 让 (0, 0) 映射到 (theX, theY)、1 单位映射到 theScale 像素，两条支路大小就一致了。
static void QuickChatDrawEmote(Graphics* g, float theX, float theY, SeedType theSeed, float theScale)
{
	Graphics anEmoteG(*g);
	anEmoteG.mTransX += theX * anEmoteG.mScaleX;
	anEmoteG.mTransY += theY * anEmoteG.mScaleY;
	anEmoteG.mScaleX *= theScale;
	anEmoteG.mScaleY *= theScale;
	SeedPacketDrawSeed(&anEmoteG, 0.0f, 0.0f, theSeed, SeedType::SEED_NONE, 0.0f, 0.0f, 1.0f);
}

//0x407B50
// GOTY @Patoke: 0x40A3C0
Board::Board(LawnApp* theApp)
{
    RunSpeciesRuntime::Reset(this);
	mApp = theApp;
	if (AttachOriginDiagEnabled() && mApp->mBoard == nullptr) AttachOriginClear();
    NextWave::Reset(this);
	mApp->mBoard = this;
	TodHesitationTrace("preboard");

	try { mZombies.DataArrayInitialize(2048U, "zombies"); }
	catch (const std::bad_alloc&) { mZombies.DataArrayInitialize(1024U, "zombies"); TodLog("[capacity] zombies: using original 1024-slot pool"); }
	mPlants.DataArrayInitialize(1024U, "plants");
	try { mProjectiles.DataArrayInitialize(ObserverIsolation::Active()?256U:4096U, "projectiles"); }
	catch (const std::bad_alloc&) { mProjectiles.DataArrayInitialize(ObserverIsolation::Active()?128U:2048U, "projectiles"); TodLog("[capacity] projectiles: using original 2048-slot pool"); }
	mCoins.DataArrayInitialize(1024U, "coins");
	mLawnMowers.DataArrayInitialize(32U, "lawnmowers");
	mGridItems.DataArrayInitialize(128U, "griditems");
	TodHesitationTrace("board dataarrays");
	mRunBossZombieID = ZombieID::ZOMBIEID_NULL;
	mSunGiftCooldownFrames = 0;
	mSunGiftSelectFrames = 0;

	mApp->mEffectSystem->EffectSystemFreeAll();
	mBoardRandSeed = mApp->mAppRandSeed;
	if (mApp->IsSurvivalMode())
	{
		mBoardRandSeed = Rand();
	}
	mCoinBankFadeCount = 0;
	mChatBannerCount = 0;
	mChatPanelOpen = false;
	mChatEmotePage = false;
	mChatPanelTimer = 0;
	mChatInputCooldown = 0;
	mRelayBatchCount = 0;
	mWatchSnapshotTicker = 0;
	mHasRemoteSnapshot = false;
	mWatchEndSeen = NetSession::WatchEnd::NONE;
	mWatchNoticeTimer = 0;
	mWatchKeyHeld = false;
	mWatchRearmBlocked = false;
	mWatchKeyHandled = false;
	mWatchLastSeat = NetProto::SEAT_UNSET;
	mLevel = 0;
	mCursorObject = new CursorObject();
	mCursorPreview = new CursorPreview();
	mSeedBank = new SeedBank();
	mCutScene = new CutScene();
	mSpecialGraveStoneX = -1;
	mSpecialGraveStoneY = -1;
	for (int i = 0; i < MAX_GRID_SIZE_X; i++)
	{
		for (int j = 0; j < MAX_GRID_SIZE_Y; j++)
		{
			mGridSquareType[i][j] = GridSquareType::GRIDSQUARE_GRASS;
			mGridCelLook[i][j] = Rand(20);
			mGridCelOffset[i][j][0] = Rand(10) - 5;
			mGridCelOffset[i][j][1] = Rand(10) - 5;
		}

		for (int k = 0; k < MAX_GRID_SIZE_Y + 1; k++)
		{
			mGridCelFog[i][k] = 0;
		}
	}
	mFogOffset = 0.0f;
	mSunCountDown = 0;
	mShakeCounter = 0;
	mShakeAmountX = 0;
	mShakeAmountY = 0;
	mPaused = false;
	mLevelAwardSpawned = false;
	mFlagRaiseCounter = 0;
	mIceTrapCounter = 0;
	mLevelComplete = false;
	mBoardFadeOutCounter = -1;
	mNextSurvivalStageCounter = 0;
	mScoreNextMowerCounter = 0;
	mProgressMeterWidth = 0;
	mPoolSparklyParticleID = ParticleSystemID::PARTICLESYSTEMID_NULL;
	mFogBlownCountDown = 0;
	mFwooshCountDown = 0;
	mTimeStopCounter = 0;
	mCobCannonCursorDelayCounter = 0;
	mCobCannonMouseX = 0;
	mCobCannonMouseY = 0;
	mDroppedFirstCoin = false;
	mBonusLawnMowersRemaining = 0;
	mEnableGraveStones = false;
	mHelpIndex = AdviceType::ADVICE_NONE;
	mEffectCounter = 0;
	mDrawCount = 0;
	mRiseFromGraveCounter = 0;
	mFinalWaveSoundCounter = 0;
	mKilledYeti = false;
	mTriggeredLawnMowers = 0;
	mPlayTimeActiveLevel = 0;
	mPlayTimeInactiveLevel = 0;
	mMaxSunPlants = 0;
	mStartDrawTime = 0;
	mIntervalDrawTime = 0;
	mIntervalDrawCountStart = 0;
	mPreloadTime = 0;
	mGameID = _time64(nullptr);
	mMinFPS = 1000.0f;
	mGravesCleared = 0;
	mPlantsEaten = 0;
	mPlantsShoveled = 0;
	mCoinsCollected = 0;
	mDiamondsCollected = 0;
	mPottedPlantsCollected = 0;
	mChocolateCollected = 0;
	mPeaShooterUsed = false; // @Patoke: added construct
	mCatapultPlantsUsed = false; // @Patoke: added construct
	mLevelCoinsCollected = 0;
	mGargantuarsKillsByCornCob = 0;
	mMushroomAndCoffeeBeansOnly = true; // @Patoke: added construct
	mMushroomsUsed = false; // @Patoke: added construct
	for (int y = 0; y < MAX_GRID_SIZE_Y; y++)
	{
		for (int x = 0; x < 12; x++)
		{
			mFwooshID[y][x] = ReanimationID::REANIMATIONID_NULL;
		}
	}
	mFinalBossKilled = false;
	mPrevMouseX = -1;
	mPrevMouseY = -1;
	mMustacheMode = mApp->mMustacheMode;
	mSuperMowerMode = mApp->mSuperMowerMode;
	mFutureMode = mApp->mFutureMode;
	mPinataMode = mApp->mPinataMode;
	mDanceMode = mApp->mDanceMode;
	mDaisyMode = mApp->mDaisyMode;
	mSukhbirMode = mApp->mSukhbirMode;
	mShowShovel = false;
	mToolTip = new ToolTipWidget();
	mDebugFont = new SysFont("Arial Unicode MS", 10, true, false, false);
	mAdvice = new MessageWidget(mApp);
	mBackground = BackgroundType::BACKGROUND_1_DAY;
	mMainCounter = 0;
	mTutorialState = TutorialState::TUTORIAL_OFF;
	mTutorialTimer = -1;
	mTutorialParticleID = ParticleSystemID::PARTICLESYSTEMID_NULL;
	mChallenge = new Challenge();
	mClip = false;
	mDebugTextMode = DebugTextMode::DEBUG_TEXT_NONE;
	mMenuButton = new GameButton(0);
	mMenuButton->mDrawStoneButton = true;
	mStoreButton = nullptr;
	mIgnoreMouseUp = false;

	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN || mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM)
	{
		mMenuButton->SetLabel(_S("[MAIN_MENU_BUTTON]"));
		mMenuButton->Resize(628, -10, 163, 46);

		mStoreButton = new GameButton(1);
		mStoreButton->mButtonImage = IMAGE_ZENSHOPBUTTON;
		mStoreButton->mOverImage = IMAGE_ZENSHOPBUTTON_HIGHLIGHT;
		mStoreButton->mDownImage = IMAGE_ZENSHOPBUTTON_HIGHLIGHT;
		mStoreButton->mParentWidget = this;
		mStoreButton->Resize(678, 33, IMAGE_ZENSHOPBUTTON->mWidth, 40);
	}
	else
	{
		mMenuButton->SetLabel(_S("[MENU_BUTTON]"));
		mMenuButton->Resize(681, -10, 117, 46);
	}

	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND)
	{
		mStoreButton = new GameButton(1);
		mStoreButton->mDrawStoneButton = true;
		mStoreButton->mBtnNoDraw = true;
		mStoreButton->mDisabled = true;
	}

	if (mApp->mGameMode == GameMode::GAMEMODE_UPSELL)
	{
		mMenuButton->SetLabel(_S("[MAIN_MENU_BUTTON]"));
		mMenuButton->Resize(628, -10, 163, 46);

		mStoreButton = new GameButton(1);
		mStoreButton->mDrawStoneButton = true;
		mStoreButton->mBtnNoDraw = true;
		mStoreButton->SetLabel(_S("[GET_FULL_VERSION_BUTTON]"));
	}
}

//0x408670、0x408690
namespace {
std::unordered_map<Board*, std::vector<std::vector<ZombieType>>> gPendingEliteWaves;
}

Board::~Board()
{
    gPendingEliteWaves.erase(this);
    if(mApp->mOnlineSession)mApp->mOnlineSession->SetObserverBoard(0,false);
    mObserverView.reset();
    RunSpeciesRuntime::Reset(this);
    NextWave::Reset(this);
	delete mAdvice;
	delete mCursorObject;
	delete mCursorPreview;
	delete mSeedBank;
	if (mMenuButton)
	{
		delete mMenuButton;
	}
	if (mStoreButton)
	{
		delete mStoreButton;
	}
	mZombies.DataArrayDispose();
	mPlants.DataArrayDispose();
	mProjectiles.DataArrayDispose();
	mCoins.DataArrayDispose();
	mLawnMowers.DataArrayDispose();
	mGridItems.DataArrayDispose();
	if (mToolTip)
	{
		delete mToolTip;
	}
	if (mDebugFont)
	{
		delete mDebugFont;
	}
	delete mCutScene;
	delete mChallenge;
}

void BoardInitForPlayer()
{
	gShownMoreSunTutorial = false;
}

//0x408A70
// GOTY @Patoke: 0x40B320
void Board::DisposeBoard()
{
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
		mApp->mZenGarden->LeaveGarden();
	if (mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM)
		mChallenge->TreeOfWisdomLeave();

	mApp->mSoundSystem->StopFoley(FoleyType::FOLEY_RAIN);
	mApp->mZenGarden->mBoard = nullptr;
	mApp->CrazyDaveDie();
	mApp->mEffectSystem->EffectSystemFreeAll();
}

//0x408B00
bool Board::AreEnemyZombiesOnScreen()
{
    if (RunSpeciesRuntime::Pending(this)) return true;
    if (mDeferredPlantSetup.IsWaiting()) return true;
    if (mRiseFromGraveCounter > 0 || mDeferredZombieSpawns.HasPending()) return true;
	Zombie* aZombie = nullptr;
	while (IterateZombies(aZombie))
	{
		if ((aZombie->mHasHead || IsRunBossZombie(aZombie) || aZombie->mZombieType == ZombieType::ZOMBIE_BOSS) && !aZombie->IsDeadOrDying() && !aZombie->mMindControlled)
		{
			return true;
		}
	}
	return false;
}

// Bosses remain required enemies even after losing a head or moving off screen.
bool Board::HasLivingBoss()
{
    Zombie* zombie = nullptr;
    while (IterateZombies(zombie))
    {
        if (!zombie->IsDeadOrDying() && !zombie->mMindControlled &&
            (IsRunBossZombie(zombie) || zombie->mZombieType == ZombieType::ZOMBIE_BOSS)) return true;
    }
    return false;
}

//0x408B60
// GOTY @Patoke: 0x40B4A0
int Board::CountZombiesOnScreen()
{
	int aCount = 0;
	Zombie* aZombie = nullptr;
	while (IterateZombies(aZombie))
	{
		if (aZombie->mHasHead && !aZombie->IsDeadOrDying() && !aZombie->mMindControlled && aZombie->IsOnBoard())
		{
			aCount++;
		}
	}
	return aCount;
}

// GOTY @Patoke: 0x40B3B0
int Board::GetLiveGargantuarCount() {
	int aCount = 0;
	Zombie* aZombie = nullptr;
	while (IterateZombies(aZombie))
	{
		if (aZombie->mDead && aZombie->mHasHead && !aZombie->IsDeadOrDying() && aZombie->IsOnBoard() && (aZombie->mZombieType == ZombieType::ZOMBIE_GARGANTUAR || aZombie->mZombieType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR))
		{
			aCount++;
		}
	}
	return aCount;
}

//0x408BF0
int Board::CountUntriggerLawnMowers()
{
	int aCount = 0;
	LawnMower* aLawnMower = nullptr;
	while (IterateLawnMowers(aLawnMower))
	{
		if (aLawnMower->mMowerState != LawnMowerState::MOWER_TRIGGERED && aLawnMower->mMowerState != LawnMowerState::MOWER_SQUISHED)
		{
			aCount++;
		}
	}
	return aCount;
}

//0x408C30
void Board::TryToSaveGame()
{
    if(ObserverIsolation::Active()){return;}

    if(mApp->GetRunState() && mApp->GetRunState()->IsNewEndless()) {
        mApp->GetRunState()->Save(mApp->mPlayerInfo->mId);return;
    }

	// @pvz-online: 联机局不写档。这里存的是"这一局打到哪儿了、下次接着打"的续玩存档，
	// 联机的一盘棋是两边一起走的，没有"下次我一个人接着打"这回事。三个调用点
	// （退关、清桌面、关窗）都从这一个口子走，所以在这儿早退就够。
	// 闯关局同理：一局 25 关记在自己的检查点里，"接着打"由 CONTINUE RUN 负责，
	// 不走原版的续玩存档（那会去动 user%d.dat 里的 mLevel）。
	if (mApp->IsOnlineGame() || mApp->IsRunMode()) return;

	std::string aFileName = GetSavedGameName(mApp->mGameMode, mApp->mPlayerInfo->mId);

	if (NeedSaveGame())
	{
		if (mBoardFadeOutCounter > 0)
		{
			CompleteEndLevelSequenceForSaving();
			return;
		}

		MkDir(GetAppDataFolder() + "userdata");
		mApp->mMusic->GameMusicPause(true);
		LawnSaveGame(this, aFileName);
		mApp->ClearUpdateBacklog();
		SurvivalSaveScore();
	}
}

//0x408DA0
bool Board::NeedSaveGame()
{
	return 
		mApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_ICE && 
		mApp->mGameMode != GameMode::GAMEMODE_UPSELL && 
		mApp->mGameMode != GameMode::GAMEMODE_INTRO && 
		mApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN && 
		mApp->mGameMode != GameMode::GAMEMODE_TREE_OF_WISDOM && 
		mApp->mGameScene == GameScenes::SCENE_PLAYING;
}

void Board::SaveGame(const std::string& theFileName)
{ 
	LawnSaveGame(this, theFileName);
}

// GOTY @Patoke: 0x40B739
void Board::ResetFPSStats()
{
	DWORD aTickCount = GetTickCount();
	mStartDrawTime = aTickCount;
	mIntervalDrawTime = aTickCount;
	mDrawCount = 1;
	mIntervalDrawCountStart = 1;
}

//0x408DE0
// GOTY @Patoke: 0x40B710
bool Board::LoadGame(const std::string& theFileName)
{
	if (!LawnLoadGame(this, theFileName))
		return false;

	LoadBackgroundImages();
	mApp->ClearUpdateBacklog();
	ResetFPSStats();
	UpdateLayers();
	mApp->mMusic->RestoreGameMusicAfterLoad();
	return true;
}

//0x408E40
GridItem* Board::GetGridItemAt(GridItemType theGridItemType, int theGridX, int theGridY)
{
	GridItem* aGridItem = nullptr;
	while (IterateGridItems(aGridItem))
	{
		if (aGridItem->mGridX == theGridX && aGridItem->mGridY == theGridY && aGridItem->mGridItemType == theGridItemType)
		{
			return aGridItem;
		}
	}
	return nullptr;
}

//0x408E90
GridItem* Board::GetRake()
{
	GridItem* aGridItem = nullptr;
	while (IterateGridItems(aGridItem))
	{
		if (aGridItem->mGridItemType == GridItemType::GRIDITEM_RAKE)
		{
			return aGridItem;
		}
	}
	return nullptr;
}

GridItem* Board::GetCraterAt(int theGridX, int theGridY)
{
	return GetGridItemAt(GridItemType::GRIDITEM_CRATER, theGridX, theGridY);
}

GridItem* Board::GetGraveStoneAt(int theGridX, int theGridY)
{
	return GetGridItemAt(GridItemType::GRIDITEM_GRAVESTONE, theGridX, theGridY);
}

GridItem* Board::GetLadderAt(int theGridX, int theGridY)
{
	return GetGridItemAt(GridItemType::GRIDITEM_LADDER, theGridX, theGridY);
}

GridItem* Board::GetScaryPotAt(int theGridX, int theGridY)
{
	return GetGridItemAt(GridItemType::GRIDITEM_SCARY_POT, theGridX, theGridY);
}

/*
GridItem* Board::GetSquirrelAt(int theGridX, int theGridY)
{
	return GetGridItemAt(GridItemType::GRIDITEM_SQUIRREL, theGridX, theGridY);
}
*/

GridItem* Board::GetZenToolAt(int theGridX, int theGridY)
{
	return GetGridItemAt(GridItemType::GRIDITEM_ZEN_TOOL, theGridX, theGridY);
}

//0x408ED0
bool Board::CanAddGraveStoneAt(int theGridX, int theGridY)
{
	if (mGridSquareType[theGridX][theGridY] != GridSquareType::GRIDSQUARE_GRASS && mGridSquareType[theGridX][theGridY] != GridSquareType::GRIDSQUARE_HIGH_GROUND)
	{
		return false;
	}

	GridItem* aGridItem = nullptr;
	while (IterateGridItems(aGridItem))
	{
		if (aGridItem->mGridX == theGridX && aGridItem->mGridY == theGridY)
		{
			if (aGridItem->mGridItemType == GridItemType::GRIDITEM_GRAVESTONE || 
				aGridItem->mGridItemType == GridItemType::GRIDITEM_CRATER || 
				aGridItem->mGridItemType == GridItemType::GRIDITEM_LADDER)
				return false;
		}
	}
	return true;
}

int Board::MakeRenderOrder(RenderLayer theRenderLayer, int theRow, int theLayerOffset)
{
	return theRow * (int)RenderLayer::RENDER_LAYER_ROW_OFFSET + theRenderLayer + theLayerOffset;
}

//0x408F40
GridItem* Board::AddALadder(int theGridX, int theGridY)
{
	GridItem* aLadder = mGridItems.DataArrayAlloc();
	aLadder->mGridItemType = GridItemType::GRIDITEM_LADDER;
	aLadder->mRenderOrder = MakeRenderOrder(RenderLayer::RENDER_LAYER_PLANT, theGridY, 800);
	aLadder->mGridX = theGridX;
	aLadder->mGridY = theGridY;
	return aLadder;
}

//0x408F80
GridItem* Board::AddACrater(int theGridX, int theGridY)
{
	GridItem* aCrater = mGridItems.DataArrayAlloc();
	aCrater->mGridItemType = GridItemType::GRIDITEM_CRATER;
	aCrater->mRenderOrder = MakeRenderOrder(RenderLayer::RENDER_LAYER_GROUND, theGridY, 1);
	aCrater->mGridX = theGridX;
	aCrater->mGridY = theGridY;
	return aCrater;
}

GridItem* Board::AddAGraveStone(int theGridX, int theGridY)
{
	GridItem* aGraveStone = mGridItems.DataArrayAlloc();
	aGraveStone->mGridItemType = GridItemType::GRIDITEM_GRAVESTONE;
	aGraveStone->mGridItemCounter = -Rand(50);
	aGraveStone->mRenderOrder = MakeRenderOrder(RenderLayer::RENDER_LAYER_GRAVE_STONE, theGridY, 3);
	aGraveStone->mGridX = theGridX;
	aGraveStone->mGridY = theGridY;
	return aGraveStone;
}

//0x408FC0
void Board::AddGraveStones(int theGridX, int theCount, MTRand& theLevelRNG)
{
	TOD_ASSERT(theCount <= MAX_GRID_SIZE_Y);

	// 这里姑且加一个原版没有的、对于本列能否生成墓碑的判断
	// 如果没有这个判断，当本列不存在足够多的格子可以放置墓碑时，游戏会卡死
	//GridItem* aGridItem = nullptr;
	//bool aAllowGraveStone[MAX_GRID_SIZE_Y] = { false };
	int aGridAllowGraveStonesCount = 0;
	for (int y = 0; y < MAX_GRID_SIZE_Y; y++)
	{
		if (CanAddGraveStoneAt(theGridX, y))
		{
			aGridAllowGraveStonesCount++;
		}
	}
	theCount = std::min(theCount, aGridAllowGraveStonesCount);

	int i = 0;
	while (i < theCount)
	{
		int aGridY = theLevelRNG.Next((unsigned long)MAX_GRID_SIZE_Y);
		//if (aAllowGraveStone[aGridY])
		//{
		//	aAllowGraveStone[aGridY] = false;
		//	GridItem* aGraveStone = AddAGraveStone(theGridX, aGridY);
		//	++i;
		//}
		// 上述写法虽然效率更高，但当 AddAGraveStone() 函数被修改后，不能保证 aAllowGraveStone 仍然有效
		// 故这里仍然采用如下的原版的写法，仅在上面对 theCount 进行修正
		if (CanAddGraveStoneAt(theGridX, aGridY))
		{
			GridItem* aGraveStone = AddAGraveStone(theGridX, aGridY);
			(void)aGraveStone; // unused
			++i;
		}
	}
}

//0x409050
int Board::GetNumWavesPerFlag()
{
	return (mApp->IsFirstTimeAdventureMode() && mNumWaves < 10) ? mNumWaves : 10;
}

//0x409080
bool Board::IsFlagWave(int theWaveNumber)
{
	if (mApp->IsFirstTimeAdventureMode() && mLevel == 1)
		return false;

	int aWavesPerFlag = GetNumWavesPerFlag();
	return theWaveNumber % aWavesPerFlag == aWavesPerFlag - 1;
}

//0x4090F0
void ZombiePickerInitForWave(ZombiePicker* theZombiePicker)
{
	memset(theZombiePicker, 0, sizeof(ZombiePicker));
}

//0x409170
void ZombiePickerInit(ZombiePicker* theZombiePicker)
{
	ZombiePickerInitForWave(theZombiePicker);
	memset(theZombiePicker->mAllWavesZombieTypeCount, 0, sizeof(theZombiePicker->mAllWavesZombieTypeCount));
}

// @pvz-online: 闯关里僵尸的"点数值"（M4-a 用户定案"再激进一档"）：巨人系两只从 10 压到 4。
// 准入判定（PickZombieType）与扣点必须走同一口径，不然"买得起"和"扣多少"对不上。
static int RunZombieValue(ZombieType theZombieType)
{
	if (theZombieType == ZombieType::ZOMBIE_GARGANTUAR || theZombieType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR)
	{
		return RunState::RUN_GARGANTUAR_VALUE;
	}
	return GetZombieDefinition(theZombieType).mZombieValue;
}

//0x409240
void Board::PutZombieInWave(ZombieType theZombieType, int theWaveNumber, ZombiePicker* theZombiePicker)
{
	TOD_ASSERT(theWaveNumber < MAX_ZOMBIE_WAVES && theZombiePicker->mZombieCount < MAX_ZOMBIES_IN_WAVE);
	mZombiesInWave[theWaveNumber][theZombiePicker->mZombieCount++] = theZombieType;
	if (theZombiePicker->mZombieCount < MAX_ZOMBIES_IN_WAVE)
	{
		mZombiesInWave[theWaveNumber][theZombiePicker->mZombieCount] = ZombieType::ZOMBIE_INVALID;
	}
	int aZombieValue = mApp->IsRunMode() ? RunZombieValue(theZombieType) : GetZombieDefinition(theZombieType).mZombieValue;
	theZombiePicker->mZombiePoints -= aZombieValue;
	theZombiePicker->mZombieTypeCount[theZombieType]++;
	theZombiePicker->mAllWavesZombieTypeCount[theZombieType]++;
}

//0x409290
void Board::PutInMissingZombies(int theWaveNumber, ZombiePicker* theZombiePicker)
{
	for (ZombieType aZombieType = ZombieType::ZOMBIE_NORMAL; aZombieType < ZombieType::NUM_ZOMBIE_TYPES; aZombieType = (ZombieType)((int)aZombieType + 1))
	{
		if (theZombiePicker->mZombieTypeCount[(int)aZombieType] <= 0 && aZombieType != ZombieType::ZOMBIE_YETI && CanZombieSpawnOnLevel(aZombieType, mLevel))
		{
			PutZombieInWave(aZombieType, theWaveNumber, theZombiePicker);
		}
	}
}

//0x4092E0
void Board::ApplyVotedWavePlan()
{
    const auto* run = mApp->IsRunMode() ? mApp->GetRunState() : nullptr;
    if (!run || !run->ZombieBuffCount(RunSpeciesRules::ELITE_WAVES) || mCurrentWave != 0) return;
    auto pending = gPendingEliteWaves.find(this);
    if (pending == gPendingEliteWaves.end()) return;
    for (int wave = 0; wave < mNumWaves && wave < static_cast<int>(pending->second.size()); ++wave) {
        const auto& planned = pending->second[wave];
        if (planned.empty()) continue;
        auto& types = mZombiesInWave[wave];
        std::copy(planned.begin(), planned.end(), types);
        std::fill(types + planned.size(), types + MAX_ZOMBIES_IN_WAVE, ZombieType::ZOMBIE_INVALID);
    }
    gPendingEliteWaves.erase(pending);
}

void Board::PickZombieWaves()
{
    gPendingEliteWaves.erase(this);
    // @pvz-online: generate every original wave before reducing; preserve all shared RNG calls.
    std::vector<int> crowdProtectedPrefix(MAX_ZOMBIE_WAVES, 0);
	// ====================================================================================================
	// ▲ 设定关卡总波数
	// ====================================================================================================
	if (mApp->IsAdventureMode())
	{
		if (mApp->IsWhackAZombieLevel())
		{
			mNumWaves = 8;
		}
		else
		{
			mNumWaves = gZombieWaves[ClampInt(mLevel - (IsRunBossFinale() ? 2 : 1), 0, 49)];
			// @pvz-online: 闯关不吃"+10"这一勺：波数固定是波表的原始值，
			// 谁玩、在哪个档案上玩都一样。难度靠关卡号、场景阶梯和怪的种类涨。
			if (!mApp->IsFirstTimeAdventureMode() && !mApp->IsMiniBossLevel() && !mApp->IsRunMode())
			{
				mNumWaves = mNumWaves < 10 ? 20 : mNumWaves + 10;
			}
		}
	}
	else
	{
		GameMode aGameMode = mApp->mGameMode;
		if (mApp->IsSurvivalMode() || aGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND)
			mNumWaves = GetNumWavesPerSurvivalStage();
		else if (aGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN || aGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM || mApp->IsSquirrelLevel())
			mNumWaves = 0;
		else if (aGameMode == GameMode::GAMEMODE_CHALLENGE_WHACK_A_ZOMBIE)
			mNumWaves = 12;
		else if (aGameMode == GameMode::GAMEMODE_CHALLENGE_WALLNUT_BOWLING || aGameMode == GameMode::GAMEMODE_CHALLENGE_AIR_RAID ||
				 aGameMode == GameMode::GAMEMODE_CHALLENGE_GRAVE_DANGER || aGameMode == GameMode::GAMEMODE_CHALLENGE_HIGH_GRAVITY ||
				 aGameMode == GameMode::GAMEMODE_CHALLENGE_PORTAL_COMBAT || aGameMode == GameMode::GAMEMODE_CHALLENGE_WAR_AND_PEAS ||
				 aGameMode == GameMode::GAMEMODE_CHALLENGE_INVISIGHOUL)
			mNumWaves = 20;
		else if (mApp->IsStormyNightLevel() || mApp->IsLittleTroubleLevel() || mApp->IsBungeeBlitzLevel() ||
				 aGameMode == GameMode::GAMEMODE_CHALLENGE_COLUMN || mApp->IsShovelLevel() || aGameMode == GameMode::GAMEMODE_CHALLENGE_WAR_AND_PEAS_2 ||
				 aGameMode == GameMode::GAMEMODE_CHALLENGE_WALLNUT_BOWLING_2 || aGameMode == GameMode::GAMEMODE_CHALLENGE_POGO_PARTY)
			mNumWaves = 30;
		else
			mNumWaves = 40;
	}

	// ====================================================================================================
	// ▲ 一些准备工作
	// ====================================================================================================
	ZombiePicker aZombiePicker;
	ZombiePickerInit(&aZombiePicker);
	ZombieType aIntroZombieType = GetIntroducedZombieType();
	TOD_ASSERT(mNumWaves <= MAX_ZOMBIE_WAVES);

	// ====================================================================================================
	// ▲ 遍历每一波并填充每波的出怪列表
	// ====================================================================================================
	for (int aWave = 0; aWave < mNumWaves; aWave++)
	{
		ZombiePickerInitForWave(&aZombiePicker);
		mZombiesInWave[aWave][0] = ZombieType::ZOMBIE_INVALID;

		bool aIsFlagWave = IsFlagWave(aWave);
		bool aIsFinalWave = aWave == mNumWaves - 1;

		if (mApp->IsBungeeBlitzLevel() && aIsFlagWave)
		{
			// 蹦极闪电战关卡的每大波固定刷出 5 只蹦极僵尸
			for (int _i = 0; _i < 5; _i++)
				PutZombieInWave(ZombieType::ZOMBIE_BUNGEE, aWave, &aZombiePicker);

            crowdProtectedPrefix[aWave] = aZombiePicker.mZombieCount;
			if (!aIsFinalWave)
				continue;
		}

		// ------------------------------------------------------------------------------------------------
		// △ 计算该波的僵尸总点数
		// ------------------------------------------------------------------------------------------------
		int& aZombiePoints = aZombiePicker.mZombiePoints;
		// 根据关卡计算本波的基础僵尸点数
		if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND)
		{
			aZombiePoints = (mChallenge->mSurvivalStage * GetNumWavesPerSurvivalStage() + aWave + 10) * 2 / 5 + 1;
		}
		else if (mApp->IsSurvivalMode() && mChallenge->mSurvivalStage > 0)
		{
			aZombiePoints = (mChallenge->mSurvivalStage * GetNumWavesPerSurvivalStage() + aWave) * 2 / 5 + 1;
		}
		else if (mApp->IsRunMode())
		{
			// 闯关（M4-a）：固定走"通关后"的出怪曲线。绝不挂在 HasFinishedAdventure 上——
			// 两个玩家的档案进度不同会让同一关的波表都不一样（R5 遗留的确定性漏洞）。
			// 2026-10-03（用户定案"丰富僵尸种类、不要减少僵尸数量"）：起步 +2 点/波——
			// 权重平铺后强怪占比上升，这点增幅把总只数抬回并略超原量，前期也能买得起多样怪。
			aZombiePoints = aWave * 2 / 5 + 3;
		}
		else if (mApp->IsAdventureMode() && mApp->HasFinishedAdventure() && mLevel != 5)
		{
			aZombiePoints = aWave * 2 / 5 + 1;
		}
		else
		{
			aZombiePoints = aWave / 3 + 1;
		}

		// 闯关的难度阶梯（M4-a）：数量随场景档同乘 ×1.5/场景（血量在 ZombieInitialize 里缩放）。
		// 乘在旗帜波 ×2.5 之前：旗帜波的总点数也一起吃这个系数。整数乘除，两端逐位一致。
        // Presets apply scale exactly once, retaining fractional seat multipliers
        // until the wave budget and cap are computed. Keep old runs reproducible.
        const RunState* rules = mApp->IsRunMode() ? mApp->GetRunState() : nullptr;
        const bool combinedScale = rules && (rules->IsNewEndless() || rules->mRules.tier);
		if (mApp->IsRunMode())
		{
			if(!combinedScale)aZombiePoints = aZombiePoints * mApp->GetRunState()->GetDifficultyPermille() / 1000;
		}

		// Seat spawn baseline is capped at x8; start sun and boss seat scaling retain the original curve.
		int aSeatMult = mApp->OnlineSpawnMultiplierForSeat(mApp->mOnlineSession ? mApp->mOnlineSession->GetLocalSeat() : 0);

		// @pvz-online: 出怪难度档（2026-10-03 用户定案）：房主开局前选的全局旋钮，
		// 直接乘在顺位乘数上——轻松 ×0.5 / 高压 ×2.0，乘后向下取整、保底 1 倍
		// （末位 2×0.5 保底 1；顺位形状 32:16:8:4:2:2 在高压下翻倍变 64:32:16:8:4:4）。
		// 只在闯关局生效；非闯关局这两个值恒为标准档，乘出来还是原值。
		// MOD_BUILD 37 起这段不再躲在 if (aSeatMult > 1) 里：单机（×1）的无尽局也要吃
		// 难度/规模档（无尽选项页对单机就摆这一行）。普通单机局档位恒为标准（×1 恒等）、
		// 行为逐位不变。
		int aSpawnPermille = aSeatMult * 1000;
        if(combinedScale)
            aSpawnPermille=EndlessRules::SpawnPermille(aSeatMult, rules->mRules.tier ? 1000 : RunState::DiffPermilleFor(rules->mDiff), RunState::ScalePermilleFor(rules->mScale));
		if (mApp->IsRunMode() && mApp->GetRunState() != nullptr && !combinedScale)
		{
			aSeatMult = aSeatMult * RunState::DiffPermilleFor(mApp->GetRunState()->mDiff) / 1000;
			if (aSeatMult < 1) aSeatMult = 1;

			// @pvz-online: 高级选项·规模档（批 C，MOD_BUILD 35）：难度档之后再乘一档
			// 出怪规模（少 ×0.5 / 多 ×2 / 海量 ×4），乘后向下取整、保底 1——与难度档
			// 同一条纪律（每波数量封顶在下面 aWaveZombieCap 随同一倍率放大后钳硬顶）。
			aSeatMult = aSeatMult * RunState::ScalePermilleFor(mApp->GetRunState()->mScale) / 1000;
			if (aSeatMult < 1) aSeatMult = 1;
		}

		if(combinedScale)
            aZombiePoints=std::max(1,(int)((long long)aZombiePoints*mApp->GetRunState()->GetDifficultyPermille()*aSpawnPermille/1000000));
        else aZombiePoints *= aSeatMult;

		// 旗帜波的特殊调整
		if (aIsFlagWave)
		{
			int aPlainZombiesNum = std::min(aZombiePoints, 8);
			aZombiePoints *= 2.5f;

			if (mApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_WAR_AND_PEAS && mApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_WAR_AND_PEAS_2)
			{
				for (int _i = 0; _i < aPlainZombiesNum; _i++)
				{
					PutZombieInWave(ZombieType::ZOMBIE_NORMAL, aWave, &aZombiePicker);
				}
				PutZombieInWave(ZombieType::ZOMBIE_FLAG, aWave, &aZombiePicker);
			}
		}

		// 部分关卡的多倍出怪
		if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_COLUMN)
		{
			aZombiePoints *= 6;
		}
		else if (mApp->IsLittleTroubleLevel() || mApp->IsWallnutBowlingLevel())
		{
			aZombiePoints *= 4;
		}
		else if (mApp->IsMiniBossLevel())
		{
			aZombiePoints *= 3;
		}
		else if (mApp->IsStormyNightLevel() && mApp->IsAdventureMode())
		{
			aZombiePoints *= 3;
		}
		else if (mApp->IsShovelLevel() || mApp->IsBungeeBlitzLevel() || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_PORTAL_COMBAT || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_INVISIGHOUL)
		{
			aZombiePoints *= 2;
		}
		
		// ------------------------------------------------------------------------------------------------
		// △ 向出怪列表中加入固定刷出的僵尸
		// ------------------------------------------------------------------------------------------------
		// 部分新出现的僵尸会在特定波固定刷出
		// @pvz-online: 闯关里"初次登场固定刷一只"也要过名单（M4-a）：原版按 startingLevel==mLevel
		// 找登场怪，闯关抽的是中后段关号，会撞上原版意义上的登场怪（如 L40 的雪人）——
		// 名单里没有它就不许塞。
		if (aIntroZombieType != ZombieType::ZOMBIE_INVALID && aIntroZombieType != ZombieType::ZOMBIE_DUCKY_TUBE &&
			(!mApp->IsRunMode() || CanZombieSpawnOnLevel(aIntroZombieType, mLevel)))
		{
			bool aSpawnIntro = false;
			if ((aIntroZombieType == ZombieType::ZOMBIE_DIGGER || aIntroZombieType == ZombieType::ZOMBIE_BALLOON))
			{
				if (aWave + 1== 7 || aIsFinalWave)
				{
					aSpawnIntro = true;
				}
			}
			else if (aIntroZombieType == ZombieType::ZOMBIE_YETI)
			{
				if (aWave == mNumWaves / 2 && !mApp->mSawYeti)
				{
					aSpawnIntro = true;
				}
			}
			else if (aWave == mNumWaves / 2 || aIsFinalWave)
			{
				aSpawnIntro = true;
			}

			if (aSpawnIntro)
			{
				PutZombieInWave(aIntroZombieType, aWave, &aZombiePicker);
			}
		}

		// 5-10 关卡的最后一波加入一只伽刚特尔
		if (mLevel == 50 && aIsFinalWave && !IsRunBossFinale())
		{
			PutZombieInWave(ZombieType::ZOMBIE_GARGANTUAR, aWave, &aZombiePicker);
		}
		// 冒险模式关卡的最后一波会出现本关卡可能出现的所有僵尸
		// @pvz-online: 闯关不调它（M4-a 用户定案"关掉"）：名单里的怪本来就全程按权重出，
		// "末波挨个露面"反而把没抽到的高价怪硬塞进最后一波，破坏"点数多出强怪"的节奏。
		if (mApp->IsAdventureMode() && aIsFinalWave && !mApp->IsRunMode())
		{
			PutInMissingZombies(aWave, &aZombiePicker);
		}
		// 柱子关卡的特殊出怪
		if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_COLUMN)
		{
			// 每大波的第 5 小波，固定出现 10 只扶梯僵尸
			if (aWave % 10 == 5)
			{
				for (int _i = 0; _i < 10; _i++)
				{
					PutZombieInWave(ZombieType::ZOMBIE_LADDER, aWave, &aZombiePicker);
				}
			}

			// 每大波的第 8 小波，固定出现 10 只玩偶匣僵尸
			if (aWave % 10 == 8)
			{
				for (int _i = 0; _i < 10; _i++)
				{
					PutZombieInWave(ZombieType::ZOMBIE_JACK_IN_THE_BOX, aWave, &aZombiePicker);
				}
			}

			// 第 19/29 小波，固定出现 3/5 只伽刚特尔
			if (aWave == 19)
			{
				for (int _i = 0; _i < 3; _i++)
				{
					PutZombieInWave(ZombieType::ZOMBIE_GARGANTUAR, aWave, &aZombiePicker);
				}
			}
			if (aWave == 29)
			{
				for (int _i = 0; _i < 5; _i++)
				{
					PutZombieInWave(ZombieType::ZOMBIE_GARGANTUAR, aWave, &aZombiePicker);
				}
			}
		}
		
		// ------------------------------------------------------------------------------------------------
		// △ 剩余的僵尸点数用于向列表中补充随机僵尸
		// ------------------------------------------------------------------------------------------------
		// @pvz-online: 闯关"数量封顶"（M4-a 定案）：点数不封顶，但一波最多 RUN_WAVE_ZOMBIE_CAP 只；
		// 预算花不完的零头直接作废——富余的点数靠 PickZombieType 的强僵尸优先花在质量上。
		// 联机再按席位顺位乘数同倍放大（2026-10-03 幂次口径：六人局 1 号位 32 倍 → 闯关上限
		// 20×32 = 640 只、高压再 ×2.0 → 1280 只（仍小于数组上限）；非闯关 50×32 = 1600 = 数组上限，正好兜住）；
		// 非闯关基准 = 原版 50，数组上限 MAX_ZOMBIES_IN_WAVE 按基准×32 留量。
		int aWaveZombieCap = (mApp->IsRunMode() ? RunState::RUN_WAVE_ZOMBIE_CAP : WAVE_ZOMBIE_CAP_BASE) * aSeatMult;
		if(combinedScale)
            aWaveZombieCap=std::max(1,RunState::RUN_WAVE_ZOMBIE_CAP*aSpawnPermille/1000);
        // @pvz-online: 高级选项·规模档（批 C）把顺位乘数顶到 ×128（×32 顺位 × ×4 规模）：
		// 非闯关 50×128 = 6400 会撞 MAX_ZOMBIES_IN_WAVE 的数组上限并触发断言——钳回硬顶
		// 减一。原基准 50×32 本来就正好贴着上限，这里只是把"贴着"变成"钳着"。
		if (aWaveZombieCap > MAX_ZOMBIES_IN_WAVE - 1) aWaveZombieCap = MAX_ZOMBIES_IN_WAVE - 1;
        if(mApp->IsRunMode() && mApp->GetRunState()->IsNewEndless()) {
            // Scripted flag-wave entries must obey the same low-scale cap as random entries.
            if(aZombiePicker.mZombieCount>aWaveZombieCap && mZombiesInWave[aWave][aZombiePicker.mZombieCount-1]==ZombieType::ZOMBIE_FLAG)
                std::swap(mZombiesInWave[aWave][0],mZombiesInWave[aWave][aZombiePicker.mZombieCount-1]);
            while(aZombiePicker.mZombieCount>aWaveZombieCap) {
                int index=--aZombiePicker.mZombieCount;
                ZombieType type=mZombiesInWave[aWave][index];
                if(type>=0 && type<ZombieType::NUM_ZOMBIE_TYPES)--aZombiePicker.mZombieTypeCount[(int)type];
                mZombiesInWave[aWave][index]=ZombieType::ZOMBIE_INVALID;
            }
        }
        crowdProtectedPrefix[aWave] = aZombiePicker.mZombieCount;
		while (aZombiePoints > 0 && aZombiePicker.mZombieCount < aWaveZombieCap)
		{
			ZombieType aZombieType = PickZombieType(aZombiePoints, aWave, &aZombiePicker);
			PutZombieInWave(aZombieType, aWave, &aZombiePicker);
		}

		// @pvz-online: 每波构成落日志（47，取证惯例——「出怪不对」类报障直接对 log.txt
		// 对数，不再靠猜 RNG）。只闯关局记；伴舞不入波表，日志里见不到（落地才翻）。
		if (mApp->IsRunMode())
		{
			char aWaveLog[512];
			int aLeft = aZombiePoints > 0 ? aZombiePoints : 0;
			int aLen = snprintf(aWaveLog, sizeof(aWaveLog), "[wave] lvl=%d wave=%d/%d pts_left=%d picks=%d:",
				mLevel, aWave + 1, mNumWaves, aLeft, aZombiePicker.mZombieCount);
			for (int aZombieType = 0; aZombieType < ZombieType::NUM_ZOMBIE_TYPES && aLen > 0 && aLen < (int)sizeof(aWaveLog) - 1; aZombieType++)
			{
				int aCnt = aZombiePicker.mZombieTypeCount[aZombieType];
				if (aCnt <= 0) continue;
				const ZombieDefinition& aLogDef = GetZombieDefinition((ZombieType)aZombieType);
				char aZName[48];
				int aNameLen = 0;
				while (aLogDef.mZombieName[aNameLen] != _S('\0') && aNameLen < (int)sizeof(aZName) - 1)
				{
					aZName[aNameLen] = (char)aLogDef.mZombieName[aNameLen];
					aNameLen++;
				}
				aZName[aNameLen] = '\0';
				int aWritten = snprintf(aWaveLog + aLen, sizeof(aWaveLog) - aLen, " %s x%d", aZName, aCnt);
				if (aWritten < 0) break;
				aLen += aWritten;
			}
			TodLog("%s", aWaveLog);
		}
	}
    // A ballot can finish after the lawn was built. Keep an elite plan from
    // the original waves so a late vote does not thin an already reduced table.
    const auto* run = mApp->IsRunMode() ? mApp->GetRunState() : nullptr;
    if (!run) return;
    const bool eliteWaves = run->ZombieBuffCount(RunSpeciesRules::ELITE_WAVES) > 0;
    const int level = run->GetPlayingLevelIndex();
    const int period = RunState::LevelsPerScene(run->mMode);
    const bool pendingVote = !eliteWaves && run->GetZombieBuffPerScene() > 0 &&
        level > 0 && period > 0 && level % period == 0;
    auto* pendingPlan = pendingVote ? &gPendingEliteWaves[this] : nullptr;
    if (!eliteWaves && !pendingPlan && !run->UsesCrowdCompression()) return;
    if (pendingPlan) pendingPlan->resize(mNumWaves);
    for (int wave = 0; wave < mNumWaves; ++wave) {
        auto& types = mZombiesInWave[wave];
        int count = 0;
        while (count < MAX_ZOMBIES_IN_WAVE && types[count] != ZombieType::ZOMBIE_INVALID) ++count;
        if (count == 0 || count >= MAX_ZOMBIES_IN_WAVE) continue;
        std::vector<int> protectedIndices;
        for (int i = 0; i < count; ++i)
            if (i < crowdProtectedPrefix[wave] || types[i] == ZombieType::ZOMBIE_FLAG)
                protectedIndices.push_back(i);
        const uint32_t seed = CrowdRules::Mix(static_cast<uint32_t>(run->GetLevelSeed()) ^ static_cast<uint32_t>(wave));
        std::vector<int> kept;
        if (pendingPlan && CrowdRules::PlanWave(count, run->mCrowdRule, seed, protectedIndices, kept, true)) {
            auto& plannedTypes = (*pendingPlan)[wave];
            plannedTypes.reserve(kept.size());
            for (int index : kept) plannedTypes.push_back(types[index]);
        }
        if (!eliteWaves && (!run->UsesCrowdCompression() || count <= CrowdRules::THRESHOLD)) continue;
        if (!CrowdRules::PlanWave(count, run->mCrowdRule, seed, protectedIndices, kept, eliteWaves)) continue;
        for (size_t i = 0; i < kept.size(); ++i) types[i] = types[kept[i]];
        std::fill(types + kept.size(), types + count, ZombieType::ZOMBIE_INVALID);
        TodLog("[crowd] wave=%d original=%d retained=%u", wave+1, count, static_cast<unsigned>(kept.size()));
    }

}

//0x40A110
int Board::GetLevelRandSeed()
{
	// @pvz-online: 联机局里两边的波表必须同源，客户端直接用主机广播的那一份——
	// 本机自己算永远对不上（这个式子里有各自的存档 ID 和各自的开局随机数）。
	int anOnlineLevel = 0, anOnlineSeed = 0;
	if (mApp->GetOnlineStartOverride(anOnlineLevel, anOnlineSeed))
		return anOnlineSeed;

	// 非冒险模式才碰 mChallenge（原式就是如此），所以先分流再取生存阶段
	int aSurvivalStage = mApp->IsAdventureMode() ? 0 : mChallenge->mSurvivalStage;
	return ComputeLevelRandSeed(mBoardRandSeed, mApp->IsAdventureMode(), mApp->mPlayerInfo->mId,
		mApp->mPlayerInfo->mFinishedAdventure, mLevel, aSurvivalStage, (int)mApp->mGameMode);
}

// @pvz-online: 算式只此一份。GetLevelRandSeed 用它算本机自己的种子，
// 主机开局广播用它算要广播出去的那一份（那时棋盘还没建，没法问 mBoard）。
int Board::ComputeLevelRandSeed(int theBoardRandSeed, bool theAdventureMode, int thePlayerId,
	int theFinishedAdventure, int theLevel, int theSurvivalStage, int theGameMode)
{
	int aRndSeed = thePlayerId + theBoardRandSeed;
	if (theAdventureMode)
	{
		aRndSeed += theFinishedAdventure * 101 + theLevel;
	}
	else
	{
		aRndSeed += theSurvivalStage * 101 + theGameMode;
	}
	return aRndSeed;
}

//0x40A160
// GOTY @Patoke: 0x40C9F0
void Board::LoadBackgroundImages()
{
	switch (mBackground)
	{
	case BackgroundType::BACKGROUND_1_DAY:
		TodLoadResources("DelayLoad_Background1");
		if ((mApp->IsAdventureMode() && mLevel <= 4) || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_RESODDED)
		{
			TodLoadResources("DelayLoad_BackgroundUnsodded");
		}
		break;

	case BackgroundType::BACKGROUND_2_NIGHT:
		TodLoadResources("DelayLoad_Background2");
		break;

	case BackgroundType::BACKGROUND_3_POOL:
		TodLoadResources("DelayLoad_Background3");
		break;

	case BackgroundType::BACKGROUND_4_FOG:
		TodLoadResources("DelayLoad_Background4");
		break;

	case BackgroundType::BACKGROUND_5_ROOF:
		TodLoadResources("DelayLoad_Background5");
		break;

	case BackgroundType::BACKGROUND_6_BOSS:
		TodLoadResources("DelayLoad_Background6");
		break;

	case BackgroundType::BACKGROUND_GREENHOUSE:
		TodLoadResources("DelayLoad_GreenHouseGarden");
		TodLoadResources("DelayLoad_GreenHouseOverlay");
		break;

	case BackgroundType::BACKGROUND_TREEOFWISDOM:
		ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_TREEOFWISDOM, true);
		break;

	case BackgroundType::BACKGROUND_ZOMBIQUARIUM:
		TodLoadResources("DelayLoad_Zombiquarium");
		TodLoadResources("DelayLoad_GreenHouseOverlay");
		break;

	case BackgroundType::BACKGROUND_MUSHROOM_GARDEN:
		TodLoadResources("DelayLoad_MushroomGarden");
		break;

	default:
		TOD_ASSERT();
		break;
	}
}

//0x40A550
void Board::PickBackground()
{
	switch (mApp->mGameMode)
	{
	case GameMode::GAMEMODE_ADVENTURE:
		if (mLevel <= 1 * LEVELS_PER_AREA)
		{
			mBackground = BackgroundType::BACKGROUND_1_DAY;
		}
		else if (mLevel <= 2 * LEVELS_PER_AREA)
		{
			mBackground = BackgroundType::BACKGROUND_2_NIGHT;
		}
		else if (mLevel <= 3 * LEVELS_PER_AREA)
		{
			mBackground = BackgroundType::BACKGROUND_3_POOL;
		}
		else if (mApp->IsScaryPotterLevel())
		{
			mBackground = BackgroundType::BACKGROUND_2_NIGHT;
		}
		else if (mLevel <= 4 * LEVELS_PER_AREA)
		{
			mBackground = BackgroundType::BACKGROUND_4_FOG;
		}
		else if (mLevel < FINAL_LEVEL)
		{
			mBackground = BackgroundType::BACKGROUND_5_ROOF;
		}
		else if (mLevel == FINAL_LEVEL)
		{
			mBackground = BackgroundType::BACKGROUND_6_BOSS;
		}
		else
		{
			mBackground = BackgroundType::BACKGROUND_1_DAY;
		}
		break;

	case GameMode::GAMEMODE_SURVIVAL_NORMAL_STAGE_1:
	case GameMode::GAMEMODE_SURVIVAL_HARD_STAGE_1:
	case GameMode::GAMEMODE_SURVIVAL_ENDLESS_STAGE_1:
	case GameMode::GAMEMODE_CHALLENGE_WAR_AND_PEAS:
	case GameMode::GAMEMODE_CHALLENGE_WALLNUT_BOWLING:
	case GameMode::GAMEMODE_CHALLENGE_SLOT_MACHINE:
	case GameMode::GAMEMODE_CHALLENGE_SEEING_STARS:
	case GameMode::GAMEMODE_CHALLENGE_WALLNUT_BOWLING_2:
	case GameMode::GAMEMODE_CHALLENGE_ART_CHALLENGE_WALLNUT:
	case GameMode::GAMEMODE_CHALLENGE_SUNNY_DAY:
	case GameMode::GAMEMODE_CHALLENGE_RESODDED:
	case GameMode::GAMEMODE_CHALLENGE_BIG_TIME:
	case GameMode::GAMEMODE_CHALLENGE_ART_CHALLENGE_SUNFLOWER:
	case GameMode::GAMEMODE_CHALLENGE_ICE:
	case GameMode::GAMEMODE_CHALLENGE_SHOVEL:
	case GameMode::GAMEMODE_CHALLENGE_SQUIRREL:
		mBackground = BackgroundType::BACKGROUND_1_DAY;
		break;

	case GameMode::GAMEMODE_SURVIVAL_NORMAL_STAGE_2:
	case GameMode::GAMEMODE_SURVIVAL_HARD_STAGE_2:
	case GameMode::GAMEMODE_SURVIVAL_ENDLESS_STAGE_2:
	case GameMode::GAMEMODE_CHALLENGE_BEGHOULED:
	case GameMode::GAMEMODE_CHALLENGE_BEGHOULED_TWIST:
	case GameMode::GAMEMODE_CHALLENGE_PORTAL_COMBAT:
	case GameMode::GAMEMODE_CHALLENGE_WHACK_A_ZOMBIE:
	case GameMode::GAMEMODE_CHALLENGE_GRAVE_DANGER:
	case GameMode::GAMEMODE_SCARY_POTTER_1:
	case GameMode::GAMEMODE_SCARY_POTTER_2:
	case GameMode::GAMEMODE_SCARY_POTTER_3:
	case GameMode::GAMEMODE_SCARY_POTTER_4:
	case GameMode::GAMEMODE_SCARY_POTTER_5:
	case GameMode::GAMEMODE_SCARY_POTTER_6:
	case GameMode::GAMEMODE_SCARY_POTTER_7:
	case GameMode::GAMEMODE_SCARY_POTTER_8:
	case GameMode::GAMEMODE_SCARY_POTTER_9:
	case GameMode::GAMEMODE_SCARY_POTTER_ENDLESS:
	case GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_1:
	case GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_2:
	case GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_3:
	case GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_4:
	case GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_5:
	case GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_6:
	case GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_7:
	case GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_8:
	case GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_9:
	case GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_ENDLESS:
		mBackground = BackgroundType::BACKGROUND_2_NIGHT;
		break;

	case GameMode::GAMEMODE_SURVIVAL_NORMAL_STAGE_3:
	case GameMode::GAMEMODE_SURVIVAL_HARD_STAGE_3:
	case GameMode::GAMEMODE_SURVIVAL_ENDLESS_STAGE_3:
	case GameMode::GAMEMODE_CHALLENGE_LITTLE_TROUBLE:
	case GameMode::GAMEMODE_CHALLENGE_BOBSLED_BONANZA:
	case GameMode::GAMEMODE_CHALLENGE_SPEED:
	case GameMode::GAMEMODE_CHALLENGE_LAST_STAND:
	case GameMode::GAMEMODE_CHALLENGE_WAR_AND_PEAS_2:
	case GameMode::GAMEMODE_UPSELL:
	case GameMode::GAMEMODE_INTRO:
		mBackground = BackgroundType::BACKGROUND_3_POOL;
		break;

	case GameMode::GAMEMODE_SURVIVAL_NORMAL_STAGE_4:
	case GameMode::GAMEMODE_SURVIVAL_HARD_STAGE_4:
	case GameMode::GAMEMODE_SURVIVAL_ENDLESS_STAGE_4:
	case GameMode::GAMEMODE_CHALLENGE_RAINING_SEEDS:
	case GameMode::GAMEMODE_CHALLENGE_INVISIGHOUL:
	case GameMode::GAMEMODE_CHALLENGE_AIR_RAID:
	case GameMode::GAMEMODE_CHALLENGE_STORMY_NIGHT:
		mBackground = BackgroundType::BACKGROUND_4_FOG;
		break;

	case GameMode::GAMEMODE_SURVIVAL_NORMAL_STAGE_5:
	case GameMode::GAMEMODE_SURVIVAL_HARD_STAGE_5:
	case GameMode::GAMEMODE_SURVIVAL_ENDLESS_STAGE_5:
	case GameMode::GAMEMODE_CHALLENGE_COLUMN:
	case GameMode::GAMEMODE_CHALLENGE_POGO_PARTY:
	case GameMode::GAMEMODE_CHALLENGE_HIGH_GRAVITY:
	case GameMode::GAMEMODE_CHALLENGE_BUNGEE_BLITZ:
		mBackground = BackgroundType::BACKGROUND_5_ROOF;
		break;

	case GameMode::GAMEMODE_CHALLENGE_FINAL_BOSS:
		mBackground = BackgroundType::BACKGROUND_6_BOSS;
		break;

	case GameMode::GAMEMODE_CHALLENGE_ZOMBIQUARIUM:
		mBackground = BackgroundType::BACKGROUND_ZOMBIQUARIUM;
		break;

	case GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN:
		mBackground = BackgroundType::BACKGROUND_GREENHOUSE;
		break;

	case GameMode::GAMEMODE_TREE_OF_WISDOM:
		mBackground = BackgroundType::BACKGROUND_TREEOFWISDOM;
		break;

	default:
		TOD_ASSERT();
		break;
	}
	LoadBackgroundImages();

	if (mBackground == BackgroundType::BACKGROUND_1_DAY || mBackground == BackgroundType::BACKGROUND_GREENHOUSE || mBackground == BackgroundType::BACKGROUND_TREEOFWISDOM)
	{
		mPlantRow[0] = PlantRowType::PLANTROW_NORMAL;
		mPlantRow[1] = PlantRowType::PLANTROW_NORMAL;
		mPlantRow[2] = PlantRowType::PLANTROW_NORMAL;
		mPlantRow[3] = PlantRowType::PLANTROW_NORMAL;
		mPlantRow[4] = PlantRowType::PLANTROW_NORMAL;
		mPlantRow[5] = PlantRowType::PLANTROW_DIRT;

		if (mApp->IsAdventureMode() && mApp->IsFirstTimeAdventureMode())
		{
			if (mLevel == 1)
			{
				mPlantRow[0] = PlantRowType::PLANTROW_DIRT;
				mPlantRow[1] = PlantRowType::PLANTROW_DIRT;
				mPlantRow[3] = PlantRowType::PLANTROW_DIRT;
				mPlantRow[4] = PlantRowType::PLANTROW_DIRT;
			}
			else if (mLevel == 2 || mLevel == 3)
			{
				mPlantRow[0] = PlantRowType::PLANTROW_DIRT;
				mPlantRow[4] = PlantRowType::PLANTROW_DIRT;
			}
		}
		else if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_RESODDED)
		{
			mPlantRow[0] = PlantRowType::PLANTROW_DIRT;
			mPlantRow[4] = PlantRowType::PLANTROW_DIRT;
		}
	}
	else if (mBackground == BackgroundType::BACKGROUND_2_NIGHT)
	{
		mPlantRow[0] = PlantRowType::PLANTROW_NORMAL;
		mPlantRow[1] = PlantRowType::PLANTROW_NORMAL;
		mPlantRow[2] = PlantRowType::PLANTROW_NORMAL;
		mPlantRow[3] = PlantRowType::PLANTROW_NORMAL;
		mPlantRow[4] = PlantRowType::PLANTROW_NORMAL;
		mPlantRow[5] = PlantRowType::PLANTROW_DIRT;
	}
	else if (mBackground == BackgroundType::BACKGROUND_3_POOL || mBackground == BackgroundType::BACKGROUND_ZOMBIQUARIUM || mBackground == BackgroundType::BACKGROUND_4_FOG)
	{
		mPlantRow[0] = PlantRowType::PLANTROW_NORMAL;
		mPlantRow[1] = PlantRowType::PLANTROW_NORMAL;
		mPlantRow[2] = PlantRowType::PLANTROW_POOL;
		mPlantRow[3] = PlantRowType::PLANTROW_POOL;
		mPlantRow[4] = PlantRowType::PLANTROW_NORMAL;
		mPlantRow[5] = PlantRowType::PLANTROW_NORMAL;
	}
	else if (mBackground == BackgroundType::BACKGROUND_5_ROOF || mBackground == BackgroundType::BACKGROUND_6_BOSS)
	{
		mPlantRow[0] = PlantRowType::PLANTROW_NORMAL;
		mPlantRow[1] = PlantRowType::PLANTROW_NORMAL;
		mPlantRow[2] = PlantRowType::PLANTROW_NORMAL;
		mPlantRow[3] = PlantRowType::PLANTROW_NORMAL;
		mPlantRow[4] = PlantRowType::PLANTROW_NORMAL;
		mPlantRow[5] = PlantRowType::PLANTROW_DIRT;
	}
	else
	{
		TOD_ASSERT();
	}

	for (int x = 0; x < MAX_GRID_SIZE_X; x++)
	{
		for (int y = 0; y < MAX_GRID_SIZE_Y; y++)
		{
			if (mPlantRow[y] == PlantRowType::PLANTROW_DIRT)
			{
				mGridSquareType[x][y] = GridSquareType::GRIDSQUARE_DIRT;
			}
			else if (mPlantRow[y] == PlantRowType::PLANTROW_POOL && x >= 0 && x <= 8)
			{
				mGridSquareType[x][y] = GridSquareType::GRIDSQUARE_POOL;
			}
			else if (mPlantRow[y] == PlantRowType::PLANTROW_HIGH_GROUND && x >= 4 && x <= 8)
			{
				mGridSquareType[x][y] = GridSquareType::GRIDSQUARE_HIGH_GROUND;
			}
		}
	}

	MTRand aLevelRNG(GetLevelRandSeed());
	if (StageHasGraveStones())
	{
		if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_GRAVE_DANGER)
		{
			AddGraveStones(6, RandRangeInt(1, 2), aLevelRNG);
			AddGraveStones(7, RandRangeInt(1, 3), aLevelRNG);
			AddGraveStones(8, RandRangeInt(2, 3), aLevelRNG);
		}
		else if (mApp->IsWhackAZombieLevel())
		{
			mChallenge->WhackAZombiePlaceGraves(9);
		}
		else if (mBackground == BackgroundType::BACKGROUND_2_NIGHT)
		{
			if (mApp->IsSurvivalNormal(mApp->mGameMode))
			{
				AddGraveStones(5, 1, aLevelRNG);
				AddGraveStones(6, 1, aLevelRNG);
				AddGraveStones(7, 1, aLevelRNG);
				AddGraveStones(8, 2, aLevelRNG);
			}
			else if (!mApp->IsAdventureMode())
			{
				AddGraveStones(4, 1, aLevelRNG);
				AddGraveStones(5, 1, aLevelRNG);
				AddGraveStones(6, 2, aLevelRNG);
				AddGraveStones(7, 2, aLevelRNG);
				AddGraveStones(8, 3, aLevelRNG);
			}
			else if (mLevel == 11 || mLevel == 12 || mLevel == 13)
			{
				AddGraveStones(6, 1, aLevelRNG);
				AddGraveStones(7, 1, aLevelRNG);
				AddGraveStones(8, 2, aLevelRNG);
			}
			else if (mLevel == 14 || mLevel == 16)
			{
				AddGraveStones(5, 1, aLevelRNG);
				AddGraveStones(6, 1, aLevelRNG);
				AddGraveStones(7, 2, aLevelRNG);
				AddGraveStones(8, 3, aLevelRNG);
			}
			else if (mLevel == 17 || mLevel == 18 || mLevel == 19)
			{
				AddGraveStones(4, 1, aLevelRNG);
				AddGraveStones(5, 2, aLevelRNG);
				AddGraveStones(6, 2, aLevelRNG);
				AddGraveStones(7, 3, aLevelRNG);
				AddGraveStones(8, 3, aLevelRNG);
			}
			else if (mLevel >= 20)
			{
				AddGraveStones(3, 1, aLevelRNG);
				AddGraveStones(4, 2, aLevelRNG);
				AddGraveStones(5, 2, aLevelRNG);
				AddGraveStones(6, 2, aLevelRNG);
				AddGraveStones(7, 3, aLevelRNG);
				AddGraveStones(8, 3, aLevelRNG);
			}
			else
			{
				TOD_ASSERT();
			}
		}
	}
	PickSpecialGraveStone();
}

//0x40AB10
void Board::InitZombieWavesForLevel(int theForLevel)
{
	if (mApp->IsWhackAZombieLevel() || (mApp->IsWallnutBowlingLevel() && !mApp->IsFirstTimeAdventureMode()))
	{
		mChallenge->InitZombieWaves();
		return;
	}

	for (int aZombieType = ZombieType::ZOMBIE_NORMAL; aZombieType < ZombieType::NUM_ZOMBIE_TYPES; aZombieType++)
	{
		mZombieAllowed[aZombieType] = CanZombieSpawnOnLevel((ZombieType)aZombieType, theForLevel);
	}
}

bool Board::IsZombieWaveDistributionOk()
{
	// @pvz-online: 闯关不承诺"名单里的怪都得露面"（末波露面机制被有意关掉），
	// 这条原版契约在闯关里不成立——放行，免得 debug 构建被自己的断言炸掉。
	if (!mApp->IsAdventureMode() || mApp->IsRunMode())
		return true;

	int aZombieTypeCount[(int)ZombieType::NUM_ZOMBIE_TYPES] = { 0 };
	for (int aWave = 0; aWave < mNumWaves; aWave++)
	{
		for (int aIndex = 0; aIndex < MAX_ZOMBIES_IN_WAVE; aIndex++)
		{
			ZombieType aZombieType = mZombiesInWave[aWave][aIndex];
			if (aZombieType == ZombieType::ZOMBIE_INVALID)
			{
				break;
			}

			TOD_ASSERT(aZombieType >= 0 && aZombieType < ZombieType::NUM_ZOMBIE_TYPES);
			aZombieTypeCount[(int)aZombieType]++;
		}
	}

	for (ZombieType aZombieType = ZombieType::ZOMBIE_NORMAL; aZombieType < ZombieType::NUM_ZOMBIE_TYPES; aZombieType = (ZombieType)((int)aZombieType + 1))
	{
		if (aZombieType != ZombieType::ZOMBIE_YETI && CanZombieSpawnOnLevel(aZombieType, mLevel) && aZombieTypeCount[(int)aZombieType] == 0)
		{
			TodTraceAndLog("Didn't spawn required zombie %s, level %d", SexyStringToStringFast(GetZombieDefinition(aZombieType).mZombieName), mLevel);
			return false;
		}
	}
	return true;
}

//0x40ABB0
void Board::InitZombieWaves()
{
    NextWave::Reset(this);
	memset(mZombieAllowed, false, sizeof(mZombieAllowed));
	if (mApp->IsAdventureMode())
	{
		InitZombieWavesForLevel(mLevel);
	}
	else
	{
		mChallenge->InitZombieWaves();
	}
	PickZombieWaves();
	TOD_ASSERT(IsZombieWaveDistributionOk());

	mCurrentWave = 0;
	mTotalSpawnedWaves = 0;
	mApp->mSawYeti = false;
	if (mApp->IsFirstTimeAdventureMode() && mLevel == 2)
	{
		mZombieCountDown = ZOMBIE_COUNTDOWN * 2;
	}
	else if (mApp->IsSurvivalMode() && mChallenge->mSurvivalStage > 0)
	{
		mZombieCountDown = ZOMBIE_COUNTDOWN_RANGE;
	}
	else
	{
		mZombieCountDown = ZOMBIE_COUNTDOWN_FIRST_WAVE;
	}

	if (mApp->IsRunMode() && (!mApp->GetRunState()->IsEndless() || mApp->GetRunState()->IsNewEndless()))
		mZombieCountDown = mApp->GetRunState()->FirstWaveDelayTicks();

	mWaveHealth.start = 0;
    mWaveSpawnRetry = {};
	mLastBungeeWave = 0;
	mProgressMeterWidth = 0;
	mHugeWaveCountDown = 0;
	mLevelAwardSpawned = false;
	mZombieCountDownStart = mZombieCountDown;
	mWaveHealth.next = -1;
    SyncLegacyWaveHealth();
}

//0x40ACB0
void Board::FreezeEffectsForCutscene(bool theFreeze)
{
	TodParticleSystem* aParticle = nullptr;
	while (IterateParticles(aParticle))
	{
		if (aParticle->mEffectType == ParticleEffect::PARTICLE_GRAVE_BUSTER)
		{
			if (aParticle->mEffectType == ParticleEffect::PARTICLE_POOL_SPARKLY && mIceTrapCounter == 0)
			{
				aParticle->mDontUpdate = theFreeze;
			}
		}
	}

	Reanimation* aReanim = nullptr;
	while (IterateReanimations(aReanim))
	{
		if (aReanim->mReanimationType == ReanimationType::REANIM_SLEEPING)
		{
			aReanim->mAnimRate = theFreeze ? 0.0f : RandRangeFloat(6, 8);
		}
	}
}

//0x40AD60
void Board::InitSurvivalStage()
{
	RefreshSeedPacketFromCursor();
	mApp->mSoundSystem->GamePause(true);
	FreezeEffectsForCutscene(true);
	mLevelComplete = false;
	InitZombieWaves();
	mApp->mGameScene = GameScenes::SCENE_LEVEL_INTRO;
	mApp->ShowSeedChooserScreen();
	mCutScene->StartLevelIntro();
	mSeedBank->UpdateWidth();

	for (int i = 0; i < SEEDBANK_MAX; i++)
	{
		SeedPacket* aPacket = &mSeedBank->mSeedPackets[i];
		aPacket->mX = GetSeedPacketPositionX(i);
		aPacket->mPacketType = SeedType::SEED_NONE;
	}

	if (StageHasFog())
	{
		mFogBlownCountDown = FOG_BLOW_RETURN_TIME;
	}
	for (int j = 0; j < MAX_GRID_SIZE_Y; j++)
	{
		mWaveRowGotLawnMowered[j] = -100;
	}
}

// @pvz-online: 无尽局原地续关（无尽续草坪批，MOD_BUILD 37）：过关不清草坪——植物、阳光、
// 推车和格子上的一切原样续到下一关，只把"下一关"的东西排上。草坪不用重建：无尽锁场景，
// 关在 5 个原型里轮转，背景 / 行数 / 格位都一样（PickBackground 按背景定行数）。
// 和原版生存的 InitSurvivalStage 是兄弟函数：那边换的是"阶段"（连选卡带开场都重来一遍），
// 这边换的是"关"——选卡与开场由 LawnApp 一侧收尾（ReleaseRunIntro / TryKeepEndlessLawn），
// 这里只管波次那一摊。调用点都在"三选一做完、开场放开之前"的那一刻，和建新场的节奏对齐。
void Board::InitEndlessRunStage()
{
	RunState* aRun = mApp->GetRunState();
	if (aRun == nullptr) return;
    mApp->mDamageStats.BeginLevel(this);

	// 关序号 / 种子的覆盖值跟着新一关换：选卡候选、墓碑这类"关级随机"读的就是它
	// （建新场时这一步在 EnterRunLevel，这条路上没人替它做）。
	mApp->SetOnlineStartOverride(aRun->GetLevel(), aRun->GetLevelSeed());
	mLevel = aRun->GetLevel();

	RefreshSeedPacketFromCursor();
	mRunBossZombieID = ZombieID::ZOMBIEID_NULL;
    mLevelComplete = false;
	// 联机局的草坪在等待期一直开着：棋盘上可能留着队友漏过来、还没走完的怪。
	// 新一关各就各位，这些上一关的尾巴不能接着走——它们会啃新关的植物，
	// 摸到房子那一边还会把推车误碰掉。单机局的怪在过关时已经清完，这儿是空转。
	RemoveAllZombies();
	InitZombieWaves();
	mBoardFadeOutCounter = -1;	// 单机过关的白幕倒计时在这一刻才真正落定

	if (StageHasFog())
	{
		mFogBlownCountDown = FOG_BLOW_RETURN_TIME;
	}
	for (int i = 0; i < MAX_GRID_SIZE_Y; i++)
	{
		mWaveRowGotLawnMowered[i] = -100;
	}
}

//0x40AE70
Rect Board::GetShovelButtonRect()
{
	Rect aRect(GetSeedBankExtraWidth() + 456, 0, Sexy::IMAGE_SHOVELBANK->GetWidth(), Sexy::IMAGE_SEEDBANK->GetHeight());
	if (mApp->IsSlotMachineLevel() || mApp->IsSquirrelLevel())
	{
		aRect.mX = 600;
	}
    if(mApp->IsOnlineGame()&&!mApp->IsLocalOnlyMode(mApp->mGameMode))
        aRect=Rect(604,0,48,Sexy::IMAGE_SEEDBANK->GetHeight());
	return aRect;
}

//0x40AF00
void Board::GetZenButtonRect(GameObjectType theObjectType, Rect& theRect)
{
	// 此函数与内测版的差异在于，内测版在此函数中通过下列语句先取得了铲子按钮矩形：
	// Rect aRect = GetShovelButtonRect();
	// 而原版需要在函数调用前先自行取得铲子按钮矩形，并将该矩形作为参数传递给此函数，
	// 原版中此函数有将 theRect 的引用作为返回值，但并无直接使用返回值的情况。
	// 此处为了防止误用返回值而出现问题，故删除其返回值，如需调用可按照如下方式：
	// Rect aButtonRect = GetShovelButtonRect();
	// GetZenButtonRect(xxx, aButtonRect);

	// @ Minerscale Zen Garden button locations
	if (mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM)
	{
		theRect.mX = 30;
		/*
		if (theObjectType == GameObjectType::OBJECT_TYPE_NEXT_GARDEN)
		{
			theRect.mX = 30;
		}
		//return theRect;
		*/
	} else {
		theRect.mX = 0;
	}
	
	bool usable = true;
	for (int anObject = GameObjectType::OBJECT_TYPE_WATERING_CAN; anObject <= GameObjectType::OBJECT_TYPE_NEXT_GARDEN; anObject++)
	{
		// 只要有一个按钮不可用，则所有可用按钮排列的起始横坐标为 30
		if (!CanUseGameObject((GameObjectType)anObject))
		{
			usable = false;
		}
	}
	if (usable)
	{
		theRect.mX = 0;
	}

	for (int anObject = GameObjectType::OBJECT_TYPE_WATERING_CAN; anObject < theObjectType; anObject++)
	{
		// 每存在一个序号小于目标的可用按钮，则目标按钮的横坐标增加 70
		if (CanUseGameObject((GameObjectType)anObject))
		{
			theRect.mX += 70;//Sexy::IMAGE_SHOVELBANK->GetWidth();
		}
	}
	//return theRect;
}

//0x40AF90
// GOTY @Patoke: 0x40D840
void Board::InitLevel()
{
    NextWave::Reset(this);
    mApp->mDamageStats.BeginLevel(this);
	mMainCounter = 0;
	mEnableGraveStones = false;
	mSodPosition = 0;
	mPrevBoardResult = mApp->mBoardResult;
	mRunBossZombieID = ZombieID::ZOMBIEID_NULL;	// @pvz-online: 关底巨型 boss 每关重置
	
	GameMode aGameMode = mApp->mGameMode;
	if (aGameMode != GameMode::GAMEMODE_TREE_OF_WISDOM && aGameMode != GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
	{
		mApp->mMusic->StopAllMusic();
	}
	// 赋值当前关卡
	// @pvz-online: 联机局的关卡由主机广播决定（客户端跑的是主机那一关），
	// 但 mPlayerInfo->mLevel 一个字都不动——那是本机自己的存档进度，成长是 M4 的事。
	int anOnlineLevel = 0, anOnlineSeed = 0;
	if (mApp->GetOnlineStartOverride(anOnlineLevel, anOnlineSeed))
		mLevel = anOnlineLevel;
	else
		mLevel = mApp->IsAdventureMode() ? mApp->mPlayerInfo->mLevel : 0;
	// 设定关卡背景
	PickBackground();
	// 设定关卡出怪
	InitZombieWaves();
	// 设定关卡初始阳光数量
	if (aGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED || aGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED_TWIST ||
		mApp->IsScaryPotterLevel() || mApp->IsWhackAZombieLevel())
	{
		mSunMoney = 0;
	}
	else if (aGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND)
	{
		mSunMoney = 5000;
	}
	else if (mApp->IsIZombieLevel())
	{
		mSunMoney = 150;
	}
	else if (mApp->IsFirstTimeAdventureMode() && mLevel == 1)
	{
		mSunMoney = 150;
	}
	else
	{
		mSunMoney = 50;
	}
	// @pvz-online: 顺位开局阳光（2026-10-06 用户定案，取代本批删除的「储备」词条）：联机局
	// 按上座顺位从后往前加 0/0/100/200/300/500（末两席同为 ×2 → 都 0）；单机 / 单人 = 0。
	// 加在整段分支之后——开局阳光是本关规矩给的多少都照给。
	mSunMoney += mApp->OnlineStartSunBonus();
    mApp->mPreparationBuiltSeat=mApp->mOnlineSession?mApp->mOnlineSession->GetLocalSeat():0;
    mApp->mPreparationBuiltSunBonus=mApp->OnlineStartSunBonus();
    mApp->mPreparationBuiltMultiplier=mApp->OnlineSeatMultiplier();
	// @pvz-online: 开局阳光保底（2026-10-06 用户补令「开局至少50阳光」）：闯关局任何席位、
	// 任何关卡的开局阳光不低于 50——基础 50 打底 + 顺位加成只加不减，这里是显式钉死。
	if (mApp->IsRunMode() && mSunMoney < 50)
	{
		mSunMoney = 50;
	}

	// 初始化行选择数组
	memset(mRowPickingArray, 0, sizeof(mRowPickingArray));
	// 初始化每行的基础数据
	for (int aRow = 0; aRow < MAX_GRID_SIZE_Y; aRow++)
	{
		mWaveRowGotLawnMowered[aRow] = -100;
		mIceMinX[aRow] = BOARD_ICE_START;
		mIceTimer[aRow] = 0;
		mIceParticleID[aRow] = ParticleSystemID::PARTICLESYSTEMID_NULL;
		mRowPickingArray[aRow].mItem = aRow;
	}
	// 初始化阳光掉落
	mNumSunsFallen = 0;
	// @pvz-online: 已有「天降」时夜晚/迷雾也初始化倒计时，间隔减半（速率 ×2）。
	if (!StageIsNight() || mApp->RunSkySunAtNight())
	{
		mSunCountDown = (int)(RandRangeInt(425, 700) * mApp->RunSkySunIntervalMul() + 0.5f);
	}
	// 初始化字幕播放记录
	memset(mHelpDisplayed, 0, sizeof(mHelpDisplayed));
	// 初始化卡槽及卡牌
	mSeedBank->mNumPackets = GetNumSeedsInBank();
	mSeedBank->UpdateWidth();
	for (int i = 0; i < SEEDBANK_MAX; i++)
	{
		SeedPacket* aPacket = &mSeedBank->mSeedPackets[i];
		aPacket->mIndex = i;
		aPacket->mX = GetSeedPacketPositionX(i);
		aPacket->mY = 8;
		aPacket->mPacketType = SeedType::SEED_NONE;
	}
	// 设定固定卡牌
	if (mApp->IsSlotMachineLevel())
	{
		TOD_ASSERT(mSeedBank->mNumPackets == 3);
		mSeedBank->mSeedPackets[0].SetPacketType(SeedType::SEED_SUNFLOWER);
		mSeedBank->mSeedPackets[1].SetPacketType(SeedType::SEED_PEASHOOTER);
		mSeedBank->mSeedPackets[2].SetPacketType(SeedType::SEED_SNOWPEA);
	}
	else if (aGameMode == GameMode::GAMEMODE_CHALLENGE_ICE)
	{
		TOD_ASSERT(mSeedBank->mNumPackets == 6);
		mSeedBank->mSeedPackets[0].SetPacketType(SeedType::SEED_PEASHOOTER);
		mSeedBank->mSeedPackets[1].SetPacketType(SeedType::SEED_CHERRYBOMB);
		mSeedBank->mSeedPackets[2].SetPacketType(SeedType::SEED_WALLNUT);
		mSeedBank->mSeedPackets[3].SetPacketType(SeedType::SEED_REPEATER);
		mSeedBank->mSeedPackets[4].SetPacketType(SeedType::SEED_SNOWPEA);
		mSeedBank->mSeedPackets[5].SetPacketType(SeedType::SEED_CHOMPER);
	}
	else if (aGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_1)
	{
		TOD_ASSERT(mSeedBank->mNumPackets == 3);
		mSeedBank->mSeedPackets[0].SetPacketType(SeedType::SEED_ZOMBIE_NORMAL);
		mSeedBank->mSeedPackets[1].SetPacketType(SeedType::SEED_ZOMBIE_PAIL);
		mSeedBank->mSeedPackets[2].SetPacketType(SeedType::SEED_ZOMBIE_FOOTBALL);
	}
	else if (aGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_2)
	{
		TOD_ASSERT(mSeedBank->mNumPackets == 3);
		mSeedBank->mSeedPackets[0].SetPacketType(SeedType::SEED_ZOMBIE_NORMAL);
		mSeedBank->mSeedPackets[1].SetPacketType(SeedType::SEED_ZOMBIE_SCREEN_DOOR);
		mSeedBank->mSeedPackets[2].SetPacketType(SeedType::SEED_ZOMBIE_PAIL);
	}
	else if (aGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_3)
	{
		TOD_ASSERT(mSeedBank->mNumPackets == 3);
		mSeedBank->mSeedPackets[0].SetPacketType(SeedType::SEED_ZOMBIE_NORMAL);
		mSeedBank->mSeedPackets[1].SetPacketType(SeedType::SEED_ZOMBIE_PAIL);
		mSeedBank->mSeedPackets[2].SetPacketType(SeedType::SEED_ZOMBIE_DIGGER);
	}
	else if (aGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_4)
	{
		TOD_ASSERT(mSeedBank->mNumPackets == 3);
		mSeedBank->mSeedPackets[0].SetPacketType(SeedType::SEED_ZOMBIE_NORMAL);
		mSeedBank->mSeedPackets[1].SetPacketType(SeedType::SEED_ZOMBIE_PAIL);
		mSeedBank->mSeedPackets[2].SetPacketType(SeedType::SEED_ZOMBIE_LADDER);
	}
	else if (aGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_5)
	{
		TOD_ASSERT(mSeedBank->mNumPackets == 4);
		mSeedBank->mSeedPackets[0].SetPacketType(SeedType::SEED_ZOMBIE_NORMAL);
		mSeedBank->mSeedPackets[1].SetPacketType(SeedType::SEED_ZOMBIE_PAIL);
		mSeedBank->mSeedPackets[2].SetPacketType(SeedType::SEED_ZOMBIE_BUNGEE);
		mSeedBank->mSeedPackets[3].SetPacketType(SeedType::SEED_ZOMBIE_BALLOON);
	}
	else if (aGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_6)
	{
		TOD_ASSERT(mSeedBank->mNumPackets == 4);
		mSeedBank->mSeedPackets[0].SetPacketType(SeedType::SEED_ZOMBIE_NORMAL);
		mSeedBank->mSeedPackets[1].SetPacketType(SeedType::SEED_ZOMBIE_POLEVAULTER);
		mSeedBank->mSeedPackets[2].SetPacketType(SeedType::SEED_ZOMBIE_PAIL);
		mSeedBank->mSeedPackets[3].SetPacketType(SeedType::SEED_ZOMBIE_GARGANTUAR);
	}
	else if (aGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_7)
	{
		TOD_ASSERT(mSeedBank->mNumPackets == 4);
		mSeedBank->mSeedPackets[0].SetPacketType(SeedType::SEED_ZOMBIE_NORMAL);
		mSeedBank->mSeedPackets[1].SetPacketType(SeedType::SEED_ZOMBIE_POLEVAULTER);
		mSeedBank->mSeedPackets[2].SetPacketType(SeedType::SEED_ZOMBIE_PAIL);
		mSeedBank->mSeedPackets[3].SetPacketType(SeedType::SEED_ZOMBIE_DANCER);
	}
	else if (aGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_8)
	{
		TOD_ASSERT(mSeedBank->mNumPackets == 6);
		mSeedBank->mSeedPackets[0].SetPacketType(SeedType::SEED_ZOMBIE_IMP);
		mSeedBank->mSeedPackets[1].SetPacketType(SeedType::SEED_ZOMBIE_TRAFFIC_CONE);
		mSeedBank->mSeedPackets[2].SetPacketType(SeedType::SEED_ZOMBIE_PAIL);
		mSeedBank->mSeedPackets[3].SetPacketType(SeedType::SEED_ZOMBIE_BUNGEE);
		mSeedBank->mSeedPackets[4].SetPacketType(SeedType::SEED_ZOMBIE_DIGGER);
		mSeedBank->mSeedPackets[5].SetPacketType(SeedType::SEED_ZOMBIE_LADDER);
	}
	else if (aGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_9)
	{
		TOD_ASSERT(mSeedBank->mNumPackets == 8);
		mSeedBank->mSeedPackets[0].SetPacketType(SeedType::SEED_ZOMBIE_IMP);
		mSeedBank->mSeedPackets[1].SetPacketType(SeedType::SEED_ZOMBIE_TRAFFIC_CONE);
		mSeedBank->mSeedPackets[2].SetPacketType(SeedType::SEED_ZOMBIE_POLEVAULTER);
		mSeedBank->mSeedPackets[3].SetPacketType(SeedType::SEED_ZOMBIE_PAIL);
		mSeedBank->mSeedPackets[4].SetPacketType(SeedType::SEED_ZOMBIE_BUNGEE);
		mSeedBank->mSeedPackets[5].SetPacketType(SeedType::SEED_ZOMBIE_DIGGER);
		mSeedBank->mSeedPackets[6].SetPacketType(SeedType::SEED_ZOMBIE_LADDER);
		mSeedBank->mSeedPackets[7].SetPacketType(SeedType::SEED_ZOMBIE_FOOTBALL);
	}
	else if (aGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_ENDLESS)
	{
		TOD_ASSERT(mSeedBank->mNumPackets == 9);
		mSeedBank->mSeedPackets[0].SetPacketType(SeedType::SEED_ZOMBIE_IMP);
		mSeedBank->mSeedPackets[1].SetPacketType(SeedType::SEED_ZOMBIE_TRAFFIC_CONE);
		mSeedBank->mSeedPackets[2].SetPacketType(SeedType::SEED_ZOMBIE_POLEVAULTER);
		mSeedBank->mSeedPackets[3].SetPacketType(SeedType::SEED_ZOMBIE_PAIL);
		mSeedBank->mSeedPackets[4].SetPacketType(SeedType::SEED_ZOMBIE_BUNGEE);
		mSeedBank->mSeedPackets[5].SetPacketType(SeedType::SEED_ZOMBIE_DIGGER);
		mSeedBank->mSeedPackets[6].SetPacketType(SeedType::SEED_ZOMBIE_LADDER);
		mSeedBank->mSeedPackets[7].SetPacketType(SeedType::SEED_ZOMBIE_FOOTBALL);
		mSeedBank->mSeedPackets[8].SetPacketType(SeedType::SEED_ZOMBIE_DANCER);
	}
	else if (mApp->IsScaryPotterLevel())
	{
		TOD_ASSERT(mSeedBank->mNumPackets == 1);
		mSeedBank->mSeedPackets[0].SetPacketType(SeedType::SEED_CHERRYBOMB);
	}
	else if (mApp->IsWhackAZombieLevel())
	{
		TOD_ASSERT(mSeedBank->mNumPackets == 3);
		mSeedBank->mSeedPackets[0].SetPacketType(SeedType::SEED_POTATOMINE);
		mSeedBank->mSeedPackets[1].SetPacketType(SeedType::SEED_GRAVEBUSTER);
		mSeedBank->mSeedPackets[2].SetPacketType(mApp->IsAdventureMode() ? SeedType::SEED_CHERRYBOMB : SeedType::SEED_ICESHROOM);
	}
	else if (mApp->IsRunMode() && !ChooseSeedsOnCurrentLevel())
	{
		// 闯关的卡槽按这一局的卡池填（卡池 ≤10 时全带上、直接开打，不进选卡界面）。
		// R1 的卡池还只有两株，之后每关递增，池子攒过 10 格才会轮到玩家自己挑。
		FillSeedBankFromRunPool();
	}
	else if (!ChooseSeedsOnCurrentLevel() && !HasConveyorBeltSeedBank())
	{
		mSeedBank->mNumPackets = GetNumSeedsInBank();
		// 卡槽错误的关卡，依次填充所有卡牌
		for (int i = 0; i < mSeedBank->mNumPackets; i++)
		{
			mSeedBank->mSeedPackets[i].SetPacketType((SeedType)i);
		}
	}
	// 将所有子控件标记为已变动
	MarkAllDirty();
	
	mPaused = false;
	mOutOfMoneyCounter = 0;
	if (StageHasFog())
	{
		mFogBlownCountDown = 200;
		mFogOffset = 1065 - LeftFogColumn() * 80;
	}
	// 关卡玩法相关的初始化
	mDeferredPlantSetup.flags |= DeferredPlantSetup::INIT;
	mChallenge->InitLevel();
	CompleteDeferredPlantSetup();
}

Reanimation* Board::CreateRakeReanim(float theRakeX, float theRakeY, int theRenderOrder)
{
	Reanimation* aReanim = mApp->AddReanimation(theRakeX + 20, theRakeY, theRenderOrder, REANIM_RAKE);
	if (!aReanim) return nullptr;
	aReanim->mAnimRate = 0;
	aReanim->mLoopType = ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD;
	aReanim->mIsAttachment = true;
	return aReanim;
}

//0x40B9C0
void Board::PlaceRake()
{
	// @pvz-online: 联机/闯关局不吃档案里买的耙子（系统排查 §5.9）——商店优势不该变成
	// 某个席位的战斗加成，口径与 InitLawnMowers 的"房前不留兜底"一致。
	if (mApp->IsOnlineGame() || mApp->IsRunMode())
		return;

	if (!mApp->mPlayerInfo->mPurchases[(int)StoreItem::STORE_ITEM_RAKE])
		return;

	int aGridX = 7;
	if (mApp->IsScaryPotterLevel())
	{
		GridItem* aGridItem = nullptr;
		while (IterateGridItems(aGridItem))
		{
			if (aGridItem->mGridItemType == GridItemType::GRIDITEM_SCARY_POT && aGridItem->mGridX <= aGridX && aGridItem->mGridX > 0)
			{
				aGridX = aGridItem->mGridX - 1;
			}
		}
	}
	else
	{
		if (!StageHasZombieWalkInFromRight() || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED ||
			mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED_TWIST || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BOBSLED_BONANZA)
			return;
	}

	int aPickCount = 0;
	TodWeightedArray aPickArray[MAX_GRID_SIZE_Y];
	for (int aRow = 0; aRow < MAX_GRID_SIZE_Y; aRow++)
	{
		if (aRow != 5 && mPlantRow[aRow] == PlantRowType::PLANTROW_NORMAL)
		{
			aPickArray[aPickCount].mWeight = 1;
			aPickArray[aPickCount].mItem = aRow;
			aPickCount++;
		}
	}
	if (aPickCount == 0)
		return;

	int aGridY = TodPickFromWeightedArray(aPickArray, aPickCount);
	mApp->mPlayerInfo->mPurchases[(int)StoreItem::STORE_ITEM_RAKE]--;
	GridItem* aRake = mGridItems.DataArrayAlloc();
	aRake->mGridItemType = GridItemType::GRIDITEM_RAKE;
	aRake->mGridX = aGridX;
	aRake->mGridY = aGridY;
	aRake->mPosX = GridToPixelX(aGridX, aGridY);
	aRake->mPosY = GridToPixelY(aGridX, aGridY);
	aRake->mRenderOrder = MakeRenderOrder(RenderLayer::RENDER_LAYER_GRAVE_STONE, aGridY, 9);
	aRake->mGridItemReanimID = mApp->ReanimationGetID(CreateRakeReanim(aRake->mPosX, aRake->mPosY, 0)); // Lmao gotta pass in the right coords
	aRake->mGridItemState = GridItemState::GRIDITEM_STATE_RAKE_ATTRACTING;
}

//0x40BC70
void Board::InitLawnMowers()
{
	GameMode aGameMode = mApp->mGameMode;
	// 这里优化一下原版的代码，事先列举一些不创建小推车的关卡
	// @pvz-online: 末位推车（2026-10-03 用户定案）：漏怪链的末位玩家、多人局，每行发一台车——
	// 链到他为止，再漏就是全队败，房前给他留一重兜底。整局一次性：用过的行记在 RunState
	// （检查点 v5），跨关不再补。非末位照旧没有车：他们的漏怪要传给队友，房前不留兜底；
	// 单机闯关也没有（房前不留兜底，早先已拍板）。
	bool aOnlineLastSeat = mApp->IsOnlineGame() && mApp->mOnlineSession->IsLastRelaySeat();
	if ((!aOnlineLastSeat && (mApp->IsOnlineGame() || mApp->IsRunMode())) ||
		aGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED || aGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED_TWIST ||
		aGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN || aGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM ||
		aGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND || aGameMode == GameMode::GAMEMODE_CHALLENGE_ZOMBIQUARIUM ||
		mApp->IsSquirrelLevel() || mApp->IsIZombieLevel() ||
		// 末位联机不认屋顶清洁车的购买位：全队的兜底不挂在一件商店购买上（车本身照旧
		// 按场景定型——屋顶关是屋顶清洁车型，见 LawnMowerInitialize）
		(!aOnlineLastSeat && StageHasRoof() && !mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_ROOF_CLEANER]))
		return;

	for (int aRow = 0; aRow < MAX_GRID_SIZE_Y; aRow++)
	{
		// 这一局（闯关）已经用掉的行不再发车——RunState 里跨关、跨检查点记着
		if (aOnlineLastSeat && mApp->IsRunMode() && (mApp->GetRunState()->mMowerUsedRows & (1u << aRow)) != 0)
			continue;

		if ((aGameMode == GameMode::GAMEMODE_CHALLENGE_RESODDED && aRow <= 4) ||
			(mApp->IsAdventureMode() && mLevel == 35) ||   // 这里原版没有对于行的判断，故冒险模式 4-5 关卡有 6 行小推车
			(!mApp->IsScaryPotterLevel() && mPlantRow[aRow] != PlantRowType::PLANTROW_DIRT))  // 除冒险模式 4-5 关卡外的破罐者模式关卡无小推车
		{
			LawnMower* aLawnMower = mLawnMowers.DataArrayAlloc();
			aLawnMower->LawnMowerInitialize(aRow);
			aLawnMower->mVisible = false;
		}
	}
}

//0x40BD30
bool Board::ChooseSeedsOnCurrentLevel()
{
	// @pvz-online: 闯关的卡槽按卡池填：装得下（≤10 格）就全带上、直接开打，
	// 装不下才轮到玩家自己挑 10 株（原版选卡界面，R2 里把候选改成卡池）。
	if (mApp->IsRunMode())
		return (int)mApp->GetRunState()->GetUsablePool().size() > RunState::RUN_SEED_SLOTS;

	if (mApp->IsChallengeWithoutSeedBank() || HasConveyorBeltSeedBank())
		return false;

	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ICE || 
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED_TWIST || 
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZOMBIQUARIUM)
		return false;

	if (mApp->IsIZombieLevel() || mApp->IsSlotMachineLevel())
		return false;

	return (!mApp->IsFirstTimeAdventureMode() || mLevel > 7);
}

// @pvz-online: 闯关的卡槽按这一局的卡池填（卡池 ≤10 时全带上、直接开打，不进选卡界面）。
// InitLevel 建场时调一次；三选一做完、放开开场之前还要再调一次（LawnApp::UpdateRunPick）——
// 那几屏会把新植物放进卡池，而卡池 ≤10 的关卡全程不开选卡界面，不重填的话这一关
// 新选的植物赶不上。卡池 >10 的关卡不用调：玩家挑完 10 株，卡槽由选卡界面自己填。
void Board::FillSeedBankFromRunPool()
{
	RunState* aRun = mApp->GetRunState();
	mSeedBank->mNumPackets = GetNumSeedsInBank();
	for (int i = 0; i < mSeedBank->mNumPackets; i++)
	{
		mSeedBank->mSeedPackets[i].SetPacketType(aRun->GetUsablePool()[i]);
	}
	mSeedBank->UpdateWidth();
}

//0x40BE00
// GOTY @Patoke: 0x40E6A0
void Board::StartLevel()
{
    auto& setup = mDeferredPlantSetup;
    setup.flags |= DeferredPlantSetup::START;
    if ((setup.flags & DeferredPlantSetup::INIT) || !mChallenge->StartLevel()) return;
    setup.flags &= ~DeferredPlantSetup::START;
	mCoinBankFadeCount = 0;
	mApp->mLastLevelStats->Reset();


	if (mApp->mGameMode == GameMode::GAMEMODE_SURVIVAL_ENDLESS_STAGE_1 ||
		mApp->mGameMode == GameMode::GAMEMODE_SURVIVAL_ENDLESS_STAGE_2 ||
		mApp->mGameMode == GameMode::GAMEMODE_SURVIVAL_ENDLESS_STAGE_3 ||
		mApp->mGameMode == GameMode::GAMEMODE_SURVIVAL_ENDLESS_STAGE_4 ||
		mApp->mGameMode == GameMode::GAMEMODE_SURVIVAL_ENDLESS_STAGE_5) 
	{
		if (GetSurvivalFlagsCompleted() >= 20) {
			if (mApp->mPlayerInfo && !mApp->mPlayerInfo->mEarnedAchievements[Immortal])
			{
				ReportAchievement::GiveAchievement(mApp, Immortal, true);
			}
		}
	}

	if (mApp->IsSurvivalMode() && mChallenge->mSurvivalStage > 0)
	{
		mApp->EraseFile(GetSavedGameName(mApp->mGameMode, mApp->mPlayerInfo->mId));
		FreezeEffectsForCutscene(false);
		mApp->mSoundSystem->GamePause(false);
	}

	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ICE || 
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN || 
		mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM ||
		mApp->mGameMode == GameMode::GAMEMODE_UPSELL || 
		mApp->mGameMode == GameMode::GAMEMODE_INTRO || 
		mApp->IsFinalBossLevel())
		return;

	mApp->mMusic->StartGameMusic();
}

//0x40BF10
LawnMower* Board::GetBottomLawnMower()
{
	LawnMower* aLawnMower = nullptr;
	LawnMower* aBottomMower = nullptr;
	while (IterateLawnMowers(aLawnMower))
	{
		if (aLawnMower->mMowerState == LawnMowerState::MOWER_TRIGGERED || aLawnMower->mMowerState == LawnMowerState::MOWER_SQUISHED)
			continue;

		if (aBottomMower == nullptr || aBottomMower->mRow < aLawnMower->mRow)
		{
			aBottomMower = aLawnMower;
		}
	}
	return aBottomMower;
}

//0x40BF60
// GOTY @Patoke: 0x40E860
void Board::UpdateLevelEndSequence()
{
	if (HasLivingBoss()) return;
    // The last death can precede a deferred spawn/cleanup. Recheck once the
    // final wave and all pending work have drained, even without another death.
    const auto* run = mApp->GetRunState();
    if (run && run->IsEndless() && mApp->mGameScene == SCENE_PLAYING &&
        !mApp->mRunIntroHeld && mApp->mBoardResult != BOARDRESULT_LOST &&
        !HasLevelAwardDropped() && !mLevelComplete && mNumWaves > 0 &&
        mCurrentWave == mNumWaves && mWaveSpawnRetry.wave < 0 &&
        !AreEnemyZombiesOnScreen())
    {
        mLevelAwardSpawned = true;
        mApp->mBoardResult = BOARDRESULT_WON;
        RemoveAllZombies();
        FadeOutLevel();
    }
	if (mNextSurvivalStageCounter > 0)
	{
		if (!IsScaryPotterDaveTalking())
		{
			mNextSurvivalStageCounter--;
			if (mApp->IsAdventureMode() && mApp->IsScaryPotterLevel() && mNextSurvivalStageCounter == 300)
			{
				mApp->CrazyDaveEnter();
				mApp->CrazyDaveTalkIndex(mChallenge->mSurvivalStage == 0 ? 2700 : 2800);
				mChallenge->PuzzleNextStageClear();
				mNextSurvivalStageCounter = 100;
			}
		}

		if (mNextSurvivalStageCounter == 1 && mApp->IsSurvivalMode())
		{
			TryToSaveGame();
		}

		if (!mNextSurvivalStageCounter)
		{
			if (mApp->IsScaryPotterLevel())
			{
				if (mApp->IsAdventureMode())
					return;

				if (!IsFinalScaryPotterStage())
				{
					mChallenge->PuzzleNextStageClear();
					mChallenge->ScaryPotterPopulate();
				}
			}
			else if (LawnApp::IsEndlessIZombie(mApp->mGameMode))
			{
				mChallenge->PuzzleNextStageClear();
                mDeferredPlantSetup.flags |= DeferredPlantSetup::NEXT_I_ZOMBIE;
                CompleteDeferredPlantSetup();
			}
			else if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND)
			{
				ClearAdvice(AdviceType::ADVICE_NONE);
			}
			else
			{
				mLevelComplete = true;
				RemoveZombiesForRepick();
			}
			return;
		}
	}

	if (mBoardFadeOutCounter < 0)
		return;

	mBoardFadeOutCounter--;
	if (mBoardFadeOutCounter == 0)
	{
		mLevelComplete = true;
		return;
	}
	if (mBoardFadeOutCounter == 300)
	{
		if (!IsSurvivalStageWithRepick() && !(mLevel == 9 || mLevel == 19 || mLevel == 29 || mLevel == 39 || mLevel == 49))
		{
			mApp->PlaySample(Sexy::SOUND_LIGHTFILL);
		}
	}

	if (mScoreNextMowerCounter > 0)
	{
		mScoreNextMowerCounter--;
		if (mScoreNextMowerCounter)
		{
			return;
		}
	}

	// @pvz-online: 无尽局原地续关（无尽续草坪批）：和 FadeOutLevel 一处口径——推车留到下一关。
	bool aEndlessRun = mApp->IsRunMode() && mApp->GetRunState()->IsEndless();
	if (CanDropLoot() && !IsSurvivalStageWithRepick() && !aEndlessRun)
	{
		mScoreNextMowerCounter = 40;
		LawnMower* aLawnMower = GetBottomLawnMower();
		if (aLawnMower)
		{
			AddCoin(aLawnMower->mPosX + 40, aLawnMower->mPosY + 40, CoinType::COIN_GOLD, CoinMotion::COIN_MOTION_LAWNMOWER_COIN);
			SoundInstance* aSoundInstance = mApp->mSoundManager->GetSoundInstance(Sexy::SOUND_POINTS);
			if (aSoundInstance)
			{
				aSoundInstance->Play(false, true);
				float aPitch = ClampFloat(6 - CountUntriggerLawnMowers(), 0.0f, 6.0f);
				aSoundInstance->AdjustPitch(aPitch);
			}
			aLawnMower->Die();
		}
	}
}

//0x40C2C0
void Board::CompleteEndLevelSequenceForSaving()
{
	if (CanDropLoot())
	{
		LawnMower* aLawnMower = nullptr;
		while (IterateLawnMowers(aLawnMower))
		{
			if (aLawnMower->mMowerState != LawnMowerState::MOWER_TRIGGERED && aLawnMower->mMowerState != LawnMowerState::MOWER_SQUISHED)
			{
				int aCoinValue = Coin::GetCoinValue(CoinType::COIN_GOLD);
				mApp->mPlayerInfo->AddCoins(aCoinValue);
				mCoinsCollected += aCoinValue;
			}
		}
	}

	Coin* aCoin = nullptr;
	while (IterateCoins(aCoin))
	{
		if (aCoin->mIsBeingCollected)
		{
			aCoin->ScoreCoin();
		}
		else
		{
			aCoin->Die();
		}
	}
	
	mApp->UpdatePlayerProfileForFinishingLevel();
}

//0x40C3E0
void Board::FadeOutLevel()
{
	if (HasLivingBoss()) return;
	// @pvz-online: 联机局不淡出。淡出一开始这块棋盘就锁上了（mBoardFadeOutCounter >= 0
	// 挡住鼠标），可"我这块草坪清干净了"不等于这一关结束——队友那儿漏过来的怪随时还会
	// 走上我这块草坪，得能接着种。棋盘就停在"波次打完、怪随时会来"的状态里，
	// 收摊由 LawnApp::UpdateOnlineEnd 按"所有席位都清完"统一做。
	// （刷怪不会因此重开：mLevelAwardSpawned 一置位，UpdateZombieSpawning 就永远早退了。）
	if (mApp->IsOnlineGame()) return;

	if (mApp->mGameScene != GameScenes::SCENE_PLAYING)
	{
		RefreshSeedPacketFromCursor();
		mApp->mLastLevelStats->Reset();
		mLevelComplete = true;
	}

	bool aNeedSoundEffect = true;
	if (mApp->IsScaryPotterLevel() && !IsFinalScaryPotterStage())
	{
		aNeedSoundEffect = false;
	}
	else if (IsSurvivalStageWithRepick() || IsLastStandStageWithRepick() || mApp->IsEndlessIZombie(mApp->mGameMode))
	{
		aNeedSoundEffect = false;
	}
	if (aNeedSoundEffect)
	{
		mApp->mMusic->StopAllMusic();
		if (mApp->IsAdventureMode() && mLevel == 50)
		{
			mApp->PlayFoley(FoleyType::FOLEY_FINAL_FANFARE);
		}
		else if (mApp->TrophiesNeedForGoldSunflower() == 1)
		{
			mApp->PlayFoley(FoleyType::FOLEY_FINAL_FANFARE);
		}
		else
		{
			mApp->PlayFoley(FoleyType::FOLEY_WINMUSIC);
		}
	}

	if (mApp->IsScaryPotterLevel() && !IsFinalScaryPotterStage())
	{
		mNextSurvivalStageCounter = 500;
		if (mApp->IsAdventureMode())
		{
			ClearAdvice(AdviceType::ADVICE_NONE);
		}
		else
		{
			mLevelAwardSpawned = true;
			SexyString aStreakStr = mApp->IsEndlessScaryPotter(mApp->mGameMode) ? _S("[ADVICE_MORE_SCARY_POTS]") : _S("[ADVICE_3_IN_A_ROW]");
			SexyString aMessage = TodReplaceNumberString(aStreakStr, _S("{STREAK}"), mChallenge->mSurvivalStage + 1);
			PuzzleSaveStreak();
			ClearAdvice(AdviceType::ADVICE_NONE);
			DisplayAdvice(aMessage, MessageStyle::MESSAGE_STYLE_BIG_MIDDLE, AdviceType::ADVICE_NONE);
		}
		return;
	}

	if (mApp->IsEndlessIZombie(mApp->mGameMode))
	{
		mNextSurvivalStageCounter = 500;
		SexyString aMessage = TodReplaceNumberString(_S("[ADVICE_MORE_IZOMBIE]"), _S("{STREAK}"), mChallenge->mSurvivalStage + 1);
		PuzzleSaveStreak();
		ClearAdvice(AdviceType::ADVICE_NONE);
		DisplayAdvice(aMessage, MessageStyle::MESSAGE_STYLE_BIG_MIDDLE, AdviceType::ADVICE_NONE);
		return;
	}

	if (IsLastStandStageWithRepick())
	{
		mNextSurvivalStageCounter = 500;
		mChallenge->LastStandCompletedStage();
		return;
	}

	if (!IsSurvivalStageWithRepick())
	{
		RefreshSeedPacketFromCursor();
		mApp->mLastLevelStats->mUnusedLawnMowers = CountUntriggerLawnMowers();

		mBoardFadeOutCounter = 600;
		if (mLevel == 9 || mLevel == 19 || mLevel == 29 || mLevel == 39 || mLevel == 49)
		{
			mBoardFadeOutCounter = 500;
		}

		// @pvz-online: 无尽局原地续关（无尽续草坪批）：推车跟着草坪续到下一关，不折金币
		//（原版"用不上就换钱"的奖赏在无尽里等于把保命的家伙收走）。
		bool aEndlessRun = mApp->IsRunMode() && mApp->GetRunState()->IsEndless();
		if (CanDropLoot() && !aEndlessRun)
		{
			mScoreNextMowerCounter = 200;
		}

		Coin* aCoin = nullptr;
		while (IterateCoins(aCoin))
		{
			aCoin->TryAutoCollectAfterLevelAward();
		}
	}
	else
	{
		TOD_ASSERT(mApp->IsSurvivalMode());
		mNextSurvivalStageCounter = 500;
		DisplayAdvice(_S("[ADVICE_MORE_ZOMBIES]"), MessageStyle::MESSAGE_STYLE_BIG_MIDDLE, AdviceType::ADVICE_NONE);
		mApp->mMusic->FadeOut(500);
		mApp->PlaySample(Sexy::SOUND_HUGE_WAVE);
		for (int aRow = 0; aRow < MAX_GRID_SIZE_Y; aRow++)
		{
			mIceTimer[aRow] = mNextSurvivalStageCounter;
		}
	}

	mApp->SetCursor(CURSOR_POINTER);
}

void Board::DisplayAdvice(const SexyString& theAdvice, MessageStyle theMessageStyle, AdviceType theHelpIndex)
{
	if (theHelpIndex != AdviceType::ADVICE_NONE)
	{
		if (mHelpDisplayed[theHelpIndex])
			return;

		mHelpDisplayed[theHelpIndex] = true;
	}

	mAdvice->SetLabel(theAdvice, theMessageStyle);
	mHelpIndex = theHelpIndex;
}

//0x40CA10
void Board::DisplayAdviceAgain(const SexyString& theAdvice, MessageStyle theMessageStyle, AdviceType theHelpIndex)
{
	if (theHelpIndex != AdviceType::ADVICE_NONE)
	{
		mHelpDisplayed[theHelpIndex] = false;
	}
	DisplayAdvice(theAdvice, theMessageStyle, theHelpIndex);
}

//0x40CA50
void Board::ClearAdviceImmediately()
{
	ClearAdvice(AdviceType::ADVICE_NONE);
	mAdvice->mDuration = 0;
}

//0x40CAB0
void Board::ClearAdvice(AdviceType theHelpIndex)
{
	if (theHelpIndex == AdviceType::ADVICE_NONE || theHelpIndex == mHelpIndex)
	{
		mAdvice->ClearLabel();
		mHelpIndex = AdviceType::ADVICE_NONE;
	}
}

//0x40CB10
Coin* Board::AddCoin(int theX, int theY, CoinType theCoinType, CoinMotion theCoinMotion)
{
	Coin* aCoin = mCoins.DataArrayAlloc();
	aCoin->CoinInitialize(theX, theY, theCoinType, theCoinMotion);
	if (mApp->IsFirstTimeAdventureMode() && mLevel == 1)
	{
		DisplayAdvice(_S("[ADVICE_CLICK_ON_SUN]"), MessageStyle::MESSAGE_STYLE_TUTORIAL_LEVEL1_STAY, AdviceType::ADVICE_CLICK_ON_SUN);
	}
	return aCoin;
}

//0x40CCE0
bool Board::IsPlantInCursor()
{
	return 
		mCursorObject->mCursorType == CursorType::CURSOR_TYPE_PLANT_FROM_BANK || 
		mCursorObject->mCursorType == CursorType::CURSOR_TYPE_PLANT_FROM_USABLE_COIN || 
		mCursorObject->mCursorType == CursorType::CURSOR_TYPE_PLANT_FROM_GLOVE || 
		mCursorObject->mCursorType == CursorType::CURSOR_TYPE_PLANT_FROM_DUPLICATOR || 
		mCursorObject->mCursorType == CursorType::CURSOR_TYPE_PLANT_FROM_WHEEL_BARROW;
}

//0x40CD10
// GOTY @Patoke: 0x40F600
SeedType Board::GetSeedTypeInCursor()
{
	if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_WHEEELBARROW)
	{
		PottedPlant* aPottedPlant = mApp->mZenGarden->GetPottedPlantInWheelbarrow();
		if (aPottedPlant)
		{
			return aPottedPlant->mSeedType;
		}
	}

	if (!IsPlantInCursor())
	{
		return SeedType::SEED_NONE;
	}
	return mCursorObject->mType == SeedType::SEED_IMITATER ? mCursorObject->mImitaterType : mCursorObject->mType;
}

//0x40CD80
void Board::RefreshSeedPacketFromCursor()
{
	if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_PLANT_FROM_USABLE_COIN)
	{
		mCoins.DataArrayTryToGet(mCursorObject->mCoinID)->DroppedUsableSeed();
	}
	else if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_PLANT_FROM_BANK)
	{
		TOD_ASSERT(mCursorObject->mSeedBankIndex >= 0 && mCursorObject->mSeedBankIndex < mSeedBank->mNumPackets);
		mSeedBank->mSeedPackets[mCursorObject->mSeedBankIndex].Activate();
	}
	ClearCursor();
}

//0x40CE00
bool Board::IsPoolSquare(int theGridX, int theGridY)
{
	if (theGridX >= 0 && theGridY >= 0)
	{
		TOD_ASSERT(theGridX < MAX_GRID_SIZE_X && theGridY < MAX_GRID_SIZE_Y);
		return mGridSquareType[theGridX][theGridY] == GridSquareType::GRIDSQUARE_POOL;
	}
	return false;
}

//0x40CE20
// Called before spending sun, killing an upgraded plant or consuming the selected packet.


// Called before spending sun, killing an upgraded plant or consuming the selected packet.
bool Board::PreparePlantAnimations(SeedType seed, unsigned int count)
{
    if (!count || !mPlants.mBlock || !mPlants.DataArrayCanAllocate(count) || !mApp || !mApp->mEffectSystem ||
        !mApp->mEffectSystem->mReanimationHolder) return false;
    unsigned int need = GetPlantDefinition(seed).mReanimationType == ReanimationType::REANIM_NONE ? 0U : 1U;
    switch (seed)
    {
    case SeedType::SEED_PEASHOOTER: case SeedType::SEED_SNOWPEA:
    case SeedType::SEED_REPEATER: case SeedType::SEED_LEFTPEATER: case SeedType::SEED_GATLINGPEA: need += 1; break;
    case SeedType::SEED_SPLITPEA: need += 2; break;
    case SeedType::SEED_THREEPEATER: need += 3; break;
    default: break;
    }
    // Sleep indicators are optional, but account for them during synchronous initialization.
    if (Plant::IsNocturnal(seed) && !StageIsNight() && !mApp->IsRunMode()) ++need;
    return mApp->mEffectSystem->mReanimationHolder->MakeRoomForPlant(need * count);
}

Plant* Board::NewPlant(int theGridX, int theGridY, SeedType theSeedType, SeedType theImitaterType)
{
    if (RunStacking::Enabled(mApp) && RunStacking::Full(this,theGridX,theGridY,theSeedType==SEED_IMITATER?theImitaterType:theSeedType)) return nullptr;
	const SeedType animatedType = theSeedType == SEED_IMITATER && RunPlantTraits::ImitatedBowling(mApp, theImitaterType)
        ? theImitaterType : theSeedType;
    if (!PreparePlantAnimations(animatedType)) return nullptr;
	Plant* aPlant = mPlants.DataArrayAlloc();
	aPlant->mIsOnBoard = true;
	aPlant->PlantInitialize(theGridX, theGridY, theSeedType, theImitaterType);
	return aPlant;
}

//0x40CE60
void Board::DoPlantingEffects(int theGridX, int theGridY, Plant* thePlant)
{
	int aXPos = GridToPixelX(theGridX, theGridY) + 41;
	int aYPos = GridToPixelY(theGridX, theGridY) + 74;
	if (thePlant)
	{
		if (thePlant->mSeedType == SeedType::SEED_LILYPAD)
		{
			aYPos += 15;
		}
		else if (thePlant->mSeedType == SeedType::SEED_FLOWERPOT)
		{
			aYPos += 30;
		}
	}
	
	if (mBackground == BackgroundType::BACKGROUND_GREENHOUSE)
	{
		mApp->PlayFoley(FoleyType::FOLEY_CERAMIC);
		return;
	}
	if (mBackground == BackgroundType::BACKGROUND_ZOMBIQUARIUM)
	{
		mApp->PlayFoley(FoleyType::FOLEY_PLANT_WATER);
		return;
	}
	if (Plant::IsFlying(thePlant->mSeedType))
	{
		mApp->PlayFoley(FoleyType::FOLEY_PLANT);
		return;
	}

	if (IsPoolSquare(theGridX, theGridY))
	{
		mApp->PlayFoley(FoleyType::FOLEY_PLANT_WATER);
		mApp->AddTodParticle(aXPos, aYPos, RenderLayer::RENDER_LAYER_TOP, ParticleEffect::PARTICLE_PLANTING_POOL);
	}
	else
	{
		mApp->PlayFoley(FoleyType::FOLEY_PLANT);
		mApp->AddTodParticle(aXPos, aYPos, RenderLayer::RENDER_LAYER_TOP, ParticleEffect::PARTICLE_PLANTING);
	}
}

//0x40D120
// GOTY @Patoke: 0x40FA10
Plant* Board::AddPlant(int theGridX, int theGridY, SeedType theSeedType, SeedType theImitaterType)
{
    const SeedType effectiveSeed = theSeedType == SEED_IMITATER ? theImitaterType : theSeedType;
    if (RunPlantTraits::ExplosiveSeaShroomBowling(mApp, effectiveSeed))
    {
        theSeedType = SEED_EXPLODE_O_NUT;
        theImitaterType = SEED_NONE;
    }
	Plant* aPlant = NewPlant(theGridX, theGridY, theSeedType, theImitaterType);
	if (!aPlant) return nullptr;
	DoPlantingEffects(theGridX, theGridY, aPlant);
	mChallenge->PlantAdded(aPlant);
    if (RunPlantTraits::AllBowling(mApp, aPlant->mSeedType))
        mApp->PlaySample(Sexy::SOUND_BOWLING);
    else
        RunGarlicPulse::OnPlanted(this, aPlant);

	int aSunPlantsCount = CountPlantByType(SeedType::SEED_SUNSHROOM) + CountPlantByType(SeedType::SEED_SUNFLOWER);
	if (aSunPlantsCount > mMaxSunPlants)
	{
		mMaxSunPlants = aSunPlantsCount;  //mMaxSunPlants = max(aSunPlantsCount, mMaxSunPlants);
	}

	// @Patoke: implemented
	if (theSeedType == SeedType::SEED_PEASHOOTER ||
		theSeedType == SeedType::SEED_SNOWPEA ||
		theSeedType == SeedType::SEED_REPEATER ||
		theSeedType == SeedType::SEED_THREEPEATER ||
		theSeedType == SeedType::SEED_SPLITPEA ||
		theSeedType == SeedType::SEED_GATLINGPEA)
	{
		mPeaShooterUsed = true;
	}
	if (theSeedType == SeedType::SEED_CABBAGEPULT ||
		theSeedType == SeedType::SEED_KERNELPULT ||
		theSeedType == SeedType::SEED_MELONPULT ||
		theSeedType == SeedType::SEED_WINTERMELON)
	{
		mCatapultPlantsUsed = true;
	}

	bool aIsFungi = Plant::IsFungus(theSeedType);
	if (!Plant::IsFlying(theSeedType) && !aIsFungi) {
		mMushroomAndCoffeeBeansOnly = false;
	}
	if (aIsFungi) {
		mMushroomsUsed = true;
	}

	return aPlant;
}

//0x40D1A0
// GOTY @Patoke: 0x40FBA0
Plant* Board::GetPumpkinAt(int theGridX, int theGridY)
{
	Plant* aPlant = nullptr;
	while (IteratePlants(aPlant))
	{
		if (aPlant->mPlantCol == theGridX && aPlant->mRow == theGridY && !aPlant->NotOnGround() && aPlant->mSeedType == SeedType::SEED_PUMPKINSHELL &&
            !RunPlantTraits::AllBowling(mApp, aPlant->mSeedType))
		{
			return aPlant;
		}
	}
	return nullptr;
}

//0x40D220
Plant* Board::GetFlowerPotAt(int theGridX, int theGridY)
{
	Plant* aPlant = nullptr;
	while (IteratePlants(aPlant))
	{
		if (aPlant->mPlantCol == theGridX && aPlant->mRow == theGridY && !aPlant->NotOnGround() && aPlant->mSeedType == SeedType::SEED_FLOWERPOT &&
            !RunPlantTraits::AllBowling(mApp, aPlant->mSeedType))
		{
			return aPlant;
		}
	}
	return nullptr;
}

//0x40D2A0
void Board::GetPlantsOnLawn(int theGridX, int theGridY, PlantsOnLawn* thePlantOnLawn)
{
	thePlantOnLawn->mLilypadPlant = nullptr;
	thePlantOnLawn->mFlowerPotPlant = nullptr;
	thePlantOnLawn->mUnderPlant = nullptr;
	thePlantOnLawn->mPumpkinPlant = nullptr;
	thePlantOnLawn->mFlyingPlant = nullptr;
	thePlantOnLawn->mNormalPlant = nullptr;

	if (theGridX < 0 || theGridX >= MAX_GRID_SIZE_X || theGridY < 0 || theGridY >= MAX_GRID_SIZE_Y)
		return;

	if (mApp->IsWallnutBowlingLevel() && !mCutScene->IsInShovelTutorial())
		return;

	Plant* aPlant = nullptr;
	while (IteratePlants(aPlant))
	{
		SeedType aSeedType = aPlant->mSeedType;
		if (aSeedType == SeedType::SEED_IMITATER && aPlant->mImitaterType != SeedType::SEED_NONE)
		{
			aSeedType = aPlant->mImitaterType;
		}

		// 检测植物是否位于目标格子内
		if (aPlant->mRow != theGridY)
		{
			continue;
		}
		if (aSeedType == SeedType::SEED_COBCANNON && !RunPlantTraits::CompactCob(mApp))
		{
			if (aPlant->mPlantCol < theGridX - 1 || aPlant->mPlantCol > theGridX)
			{
				continue;
			}
		}
		else
		{
			if (aPlant->mPlantCol != theGridX)
			{
				continue;
			}
		}
		if (aPlant->NotOnGround() || RunPlantTraits::RollingBowling(mApp, aSeedType))
		{
			continue;
		}

		// 将植物写入 thePlantOnLawn 的记录
		if (Plant::IsFlying(aPlant->mSeedType))
		{
			TOD_ASSERT(RunStacking::Enabled(mApp) || !thePlantOnLawn->mFlyingPlant);
			if (!thePlantOnLawn->mFlyingPlant || aPlant->mRenderOrder >= thePlantOnLawn->mFlyingPlant->mRenderOrder) thePlantOnLawn->mFlyingPlant = aPlant;
		}
		else if (aSeedType == SeedType::SEED_FLOWERPOT || (aSeedType == SeedType::SEED_LILYPAD && mApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN))
		{
			// Two distinct support plants share a tile; rendering order also identifies the exposed one.
			Plant*& aSupport = aSeedType == SeedType::SEED_LILYPAD ?
				thePlantOnLawn->mLilypadPlant : thePlantOnLawn->mFlowerPotPlant;
			TOD_ASSERT(RunStacking::Enabled(mApp) || !aSupport);
			if (!aSupport || aPlant->mRenderOrder >= aSupport->mRenderOrder) aSupport = aPlant;
			if (!thePlantOnLawn->mUnderPlant || aPlant->mRenderOrder > thePlantOnLawn->mUnderPlant->mRenderOrder)
				thePlantOnLawn->mUnderPlant = aPlant;
		}
		else if (aSeedType == SeedType::SEED_PUMPKINSHELL)
		{
			TOD_ASSERT(RunStacking::Enabled(mApp) || !thePlantOnLawn->mPumpkinPlant);
			if (!thePlantOnLawn->mPumpkinPlant || aPlant->mRenderOrder >= thePlantOnLawn->mPumpkinPlant->mRenderOrder) thePlantOnLawn->mPumpkinPlant = aPlant;
		}
		else
		{
			TOD_ASSERT(RunStacking::Enabled(mApp) || !thePlantOnLawn->mNormalPlant);
			if (!thePlantOnLawn->mNormalPlant || aPlant->mRenderOrder >= thePlantOnLawn->mNormalPlant->mRenderOrder) thePlantOnLawn->mNormalPlant = aPlant;
		}
	}
}

Plant* Board::GetTopPlantAt(int theGridX, int theGridY, PlantPriority thePriority)
{
	if (theGridX < 0 || theGridX >= MAX_GRID_SIZE_X || theGridY < 0 || theGridY >= MAX_GRID_SIZE_Y)
		return nullptr;

	if (mApp->IsWallnutBowlingLevel() && !mCutScene->IsInShovelTutorial())
		return nullptr;

	PlantsOnLawn aPlantOnLawn;
	GetPlantsOnLawn(theGridX, theGridY, &aPlantOnLawn);

    if (RunStacking::Enabled(mApp) && (thePriority==TOPPLANT_EATING_ORDER || thePriority==TOPPLANT_DIGGING_ORDER || thePriority==TOPPLANT_BUNGEE_ORDER || thePriority==TOPPLANT_CATAPULT_ORDER || thePriority==TOPPLANT_ANY || thePriority==TOPPLANT_ZEN_TOOL_ORDER))
        return RunStacking::Top(this,theGridX,theGridY);

	switch (thePriority)
	{
	case PlantPriority::TOPPLANT_EATING_ORDER:
		if (aPlantOnLawn.mPumpkinPlant)							return aPlantOnLawn.mPumpkinPlant;
		else if (aPlantOnLawn.mNormalPlant)						return aPlantOnLawn.mNormalPlant;
		else													return aPlantOnLawn.mUnderPlant;
	case PlantPriority::TOPPLANT_DIGGING_ORDER:
		if (aPlantOnLawn.mNormalPlant)							return aPlantOnLawn.mNormalPlant;
		else													return aPlantOnLawn.mUnderPlant;
	case PlantPriority::TOPPLANT_BUNGEE_ORDER:
	case PlantPriority::TOPPLANT_CATAPULT_ORDER:
	case PlantPriority::TOPPLANT_ANY:
		if (aPlantOnLawn.mFlyingPlant)							return aPlantOnLawn.mFlyingPlant;
		else if (aPlantOnLawn.mNormalPlant)						return aPlantOnLawn.mNormalPlant;
		else if (aPlantOnLawn.mPumpkinPlant)					return aPlantOnLawn.mPumpkinPlant;
		else													return aPlantOnLawn.mUnderPlant;
	case PlantPriority::TOPPLANT_ZEN_TOOL_ORDER:
		if (aPlantOnLawn.mFlyingPlant)							return aPlantOnLawn.mFlyingPlant;
		else if (aPlantOnLawn.mPumpkinPlant)					return aPlantOnLawn.mPumpkinPlant;
		else if (aPlantOnLawn.mNormalPlant)						return aPlantOnLawn.mNormalPlant;
		else													return aPlantOnLawn.mUnderPlant;
	case PlantPriority::TOPPLANT_ONLY_NORMAL_POSITION:			return aPlantOnLawn.mNormalPlant;
	case PlantPriority::TOPPLANT_ONLY_FLYING:					return aPlantOnLawn.mFlyingPlant;
	case PlantPriority::TOPPLANT_ONLY_PUMPKIN:					return aPlantOnLawn.mPumpkinPlant;
	case PlantPriority::TOPPLANT_ONLY_UNDER_PLANT:				return aPlantOnLawn.mUnderPlant;
	default:													TOD_ASSERT();
	}
	unreachable();
}

//0x40D3A0
int Board::CountSunFlowers()
{
	int aCount = 0;
	Plant* aPlant = nullptr;
	while (IteratePlants(aPlant))
	{
		if (aPlant->MakesSun())
		{
			aCount++;
		}
	}
	return aCount;
}

//0x40D3F0
int Board::CountPlantByType(SeedType theSeedType)
{
	int aCount = 0;
	Plant* aPlant = nullptr;
	while (IteratePlants(aPlant))
	{
		if (aPlant->mSeedType == theSeedType)
		{
			aCount++;
		}
	}
	return aCount;
}

//0x40D430
int Board::CountEmptyPotsOrLilies(SeedType theSeedType)
{
	int aCount = 0;
	Plant* aPlant = nullptr;
	while (IteratePlants(aPlant))
	{
		if (aPlant->mSeedType == theSeedType && !GetTopPlantAt(aPlant->mPlantCol, aPlant->mRow, PlantPriority::TOPPLANT_ONLY_NORMAL_POSITION))
		{
			aCount++;
		}
	}
	return aCount;
}

//0x40D4F0
bool Board::IsValidCobCannonSpotHelper(int theGridX, int theGridY)
{
	PlantsOnLawn aPlantOnLawn;
	GetPlantsOnLawn(theGridX, theGridY, &aPlantOnLawn);
	if (aPlantOnLawn.mPumpkinPlant)
		return false;

	if (aPlantOnLawn.mNormalPlant && aPlantOnLawn.mNormalPlant->mSeedType == SeedType::SEED_KERNELPULT)
		return true;

	return mApp->mEasyPlantingCheat && CanPlantAt(theGridX, theGridY, SeedType::SEED_KERNELPULT) == PlantingReason::PLANTING_OK;
}

//0x40D550
bool Board::IsValidCobCannonSpot(int theGridX, int theGridY)
{
    if (RunPlantTraits::CompactCob(mApp)) return IsValidCobCannonSpotHelper(theGridX, theGridY);
	if (!IsValidCobCannonSpotHelper(theGridX, theGridY) || !IsValidCobCannonSpotHelper(theGridX + 1, theGridY))
		return false;

	return !GetFlowerPotAt(theGridX, theGridY) == !GetFlowerPotAt(theGridX + 1, theGridY);
}

//0x40D5C0
bool Board::HasValidCobCannonSpot()
{
	Plant* aPlant = nullptr;
	while (IteratePlants(aPlant))
	{
		if (aPlant->mSeedType == SeedType::SEED_KERNELPULT && IsValidCobCannonSpot(aPlant->mPlantCol, aPlant->mRow))
		{
			return true;
		}
	}
	return false;
}

//0x40D620
Projectile* Board::AddProjectile(int theX, int theY, int theRenderOrder, int theRow, ProjectileType theProjectileType)
{
	Projectile* aProjectile = mProjectiles.DataArrayTryAlloc();
	if (aProjectile == nullptr)
	{
		// Log at most once per 500 game ticks; never write beyond the pool.
		static int aLastRejectedTick = -500;
		if (mMainCounter < aLastRejectedTick || mMainCounter - aLastRejectedTick >= 500)
		{
			TodLog("[capacity] projectile allocation refused: %u/%u", mProjectiles.mSize, mProjectiles.mMaxSize);
			aLastRejectedTick = mMainCounter;
		}
		return nullptr;
	}
	aProjectile->ProjectileInitialize(theX, theY, theRenderOrder, theRow, theProjectileType);
	return aProjectile;
}

//0x40D660
bool Board::CanZombieSpawnOnLevel(ZombieType theZombieType, int theLevel)
{
	// @pvz-online: 闯关的准入只看名单（RunZombieRoster，按关序号逐格加码，含屋顶剔除）：
	// 不看原版 startingLevel / allowedLevels 表，雪人也不放——名单之外一律免谈。
	// 行/场硬约束（水路只收会水的、雪橇要有冰道、0 行禁巨人）在名单之外照旧自动生效。
	if (gLawnApp->IsRunMode())
	{
		// @pvz-online: 植物僵尸开关（2026-10-09，MOD_BUILD 35 高级选项）：随 RunState 走，
		// 房主设、全员对齐（AlignRunToHost 无条件覆盖）——各客户端建场时在这里读到同值。
		RunState* aRunState = gLawnApp->GetRunState();
		bool aZombotany = aRunState != nullptr && aRunState->PlantZombiesEnabled();
        if (theLevel == 50 && aRunState && aRunState->IsBossFinale())
            return RunZombieAllowedInFinale(theZombieType, aZombotany);
        // Death Surprise unlocks natural Jacks in every run scene; row/budget gates stay below.
        if (theZombieType == ZombieType::ZOMBIE_JACK_IN_THE_BOX && aRunState != nullptr &&
            aRunState->ZombieBuffCount(RunSpeciesRules::JACK_DEATH) > 0) return true;
		// @pvz-online: 无尽名单快速解锁（2026-10-10 用户定案"快点解锁"）。无尽锁死一个场景、
		// 原型按 关序号%5 轮转，若按引擎关号查名单，永远只有本场景 5 格。改查"虚拟关号"：
		// 先吃满本场景 5 格，此后每 2 关多解锁一格，到雾场景末格封顶（索引 19，2026-10-12 起；
		// 后续场景的巨人/水怪/投石车等按序渗入）。推导只用 RunState 同步字段
		//（mEndlessScene/mLevelIndex），六席各端逐位一致、无随机。波表与种子仍按原型关
		//（GetLevel 不动），名单只管"允许谁"。
		if (aRunState != nullptr && aRunState->IsEndless())
		{
			int aVirtualIndex = aRunState->mEndlessScene * RunState::RUN_LEVELS_PER_SCENE
				+ (RunState::RUN_LEVELS_PER_SCENE - 1) + aRunState->mLevelIndex / 2;
			// @pvz-online: 封顶 = 屋顶前最后一格（雾 sub5，索引 19；2026-10-12 用户拍板）。
			// 格 20-24 是屋顶场景的剔除名单（无潜水/海豚/冰车/雪橇），无尽单行道穿过它会让
			// 非屋顶卡"越打越丢怪"（雾卡第 3 关起丢 4 种、泳池第 13 关起、夜 23/昼 33）。
			// 封在 19：五卡只增不减；屋顶卡实际种类逐位不变——那 4 种本来就由下面的场景闸
			// 拦下（格 19 经闸 = 现屋顶名单 21 种）。
			const int aEndlessRosterCap = RunState::RUN_LEVEL_COUNT - RunState::RUN_LEVELS_PER_SCENE - 1;
			if (aVirtualIndex > aEndlessRosterCap) aVirtualIndex = aEndlessRosterCap;
			// 场景不相容类型拦在闸外（名单 v2 的"有意剔除"口径照旧）：
			// 水生三样只在有水场景（泳池/雾）放行——无水草坪没有行可落；
			// 冰车/雪橇屋顶不放（RUN_ZOMBIE_ROOF 同口径，2026-10-03 名单 v2 定案）——
			// 2026-10-12 起这行也是屋顶卡唯一的剔除机制（虚拟格封顶 19，不再经过屋顶名单）。
			if (theZombieType == ZombieType::ZOMBIE_DUCKY_TUBE || theZombieType == ZombieType::ZOMBIE_SNORKEL
				|| theZombieType == ZombieType::ZOMBIE_DOLPHIN_RIDER)
			{
				if (aRunState->mEndlessScene != 2 && aRunState->mEndlessScene != 3) return false;
			}
			else if (theZombieType == ZombieType::ZOMBIE_ZAMBONI || theZombieType == ZombieType::ZOMBIE_BOBSLED)
			{
				if (aRunState->mEndlessScene == 4) return false;
			}
			return RunZombieAllowedOnLevel(theZombieType, aVirtualIndex, aZombotany);
		}
		return RunZombieAllowedOnLevel(theZombieType, RunLevelIndexForEngineLevel(theLevel), aZombotany);
	}

	const ZombieDefinition& aZombieDef = GetZombieDefinition(theZombieType);
	if (theZombieType == ZombieType::ZOMBIE_YETI)
	{
		return gLawnApp->CanSpawnYetis();
	}

	if (theLevel < aZombieDef.mStartingLevel || aZombieDef.mPickWeight == 0)
	{
		return false;
	}

	TOD_ASSERT(gZombieAllowedLevels[theZombieType].mZombieType == theZombieType);
	return gZombieAllowedLevels[theZombieType].mAllowedOnLevel[ClampInt(theLevel - 1, 0, 49)];
}

//0x40D6F0
ZombieType Board::GetIntroducedZombieType()
{
	if (!mApp->IsAdventureMode() || mLevel == 1)
	{
		return ZombieType::ZOMBIE_INVALID;
	}

	for (ZombieType aZombieType = ZombieType::ZOMBIE_NORMAL; aZombieType < ZombieType::NUM_ZOMBIE_TYPES; aZombieType = (ZombieType)((int)aZombieType + 1))
	{
		const ZombieDefinition& aZombieDef = GetZombieDefinition(aZombieType);
		if ((aZombieType != ZombieType::ZOMBIE_YETI || mApp->CanSpawnYetis()) && aZombieDef.mStartingLevel == mLevel)
		{
			return aZombieType;
		}
	}
	return ZombieType::ZOMBIE_INVALID;
}

//0x40D770
ZombieType Board::PickGraveRisingZombieType()
{
	TodWeightedArray aZombieWeightArray[(int)ZombieType::NUM_ZOMBIE_TYPES];
	int aCount = 2;
	aZombieWeightArray[0].mItem = ZombieType::ZOMBIE_NORMAL;
	aZombieWeightArray[0].mWeight = GetZombieDefinition(ZombieType::ZOMBIE_NORMAL).mPickWeight;
	aZombieWeightArray[1].mItem = ZombieType::ZOMBIE_TRAFFIC_CONE;
	aZombieWeightArray[1].mWeight = GetZombieDefinition(ZombieType::ZOMBIE_TRAFFIC_CONE).mPickWeight;
	if (!StageHasGraveStones())
	{
		aZombieWeightArray[2].mItem = ZombieType::ZOMBIE_PAIL;
		aZombieWeightArray[2].mWeight = GetZombieDefinition(ZombieType::ZOMBIE_PAIL).mPickWeight;
		aCount++;
	}

	for (int i = 0; i < aCount; i++)
	{
		ZombieType aZombieType = (ZombieType)aZombieWeightArray[i].mItem;
		const ZombieDefinition& aZombieDef = GetZombieDefinition(aZombieType);
		if ((mApp->IsFirstTimeAdventureMode() && mLevel < aZombieDef.mStartingLevel) || (!mZombieAllowed[aZombieType] && aZombieType != ZombieType::ZOMBIE_NORMAL))
		{
			aZombieWeightArray[i].mWeight = 0;
		}
	}

	return (ZombieType)TodPickFromWeightedArray(aZombieWeightArray, aCount);
}

//0x40D8A0
ZombieType Board::PickZombieType(int theZombiePoints, int theWaveIndex, ZombiePicker* theZombiePicker)
{
	int aPickCount = 0;
	TodWeightedArray aZombieWeightArray[ZombieType::NUM_ZOMBIE_TYPES];
	for (int aZombieType = ZombieType::ZOMBIE_NORMAL; aZombieType < ZombieType::NUM_ZOMBIE_TYPES; aZombieType++)
	{
		if (!mZombieAllowed[aZombieType])
			continue;

		const ZombieDefinition& aZombieDef = GetZombieDefinition((ZombieType)aZombieType);

		// ================================================================================================
		// ▲ 将不符合出怪限制或超出剩余点数的僵尸类型排除
		// ================================================================================================
		GameMode aGameMode = mApp->mGameMode;
		// 蹦极僵尸在无尽模式中仅在旗帜波出现
		if (aZombieType == ZombieType::ZOMBIE_BUNGEE && mApp->IsSurvivalEndless(aGameMode))
		{
			if (!IsFlagWave(theWaveIndex))
			{
				continue;
			}
		}
		// @pvz-online: 闯关的出类闸（M4-a，用户定案"再激进一档"）：不走"最早出现波数"，
		// 只看点数买不买得起——"这一关有没有它"已在名单（CanZombieSpawnOnLevel）答过。
		// 巨人系价值压到 4（RunZombieValue），另吃每波合计上限：不设闸的话点数富余的波
		// 会一路连抽巨人，一波能到五六只。
		else if (mApp->IsRunMode())
		{
			if (theZombiePoints < RunZombieValue((ZombieType)aZombieType))
			{
				continue;
			}
			if ((aZombieType == ZombieType::ZOMBIE_GARGANTUAR || aZombieType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR) &&
				theZombiePicker->mZombieTypeCount[(int)ZombieType::ZOMBIE_GARGANTUAR] + theZombiePicker->mZombieTypeCount[(int)ZombieType::ZOMBIE_REDEYE_GARGANTUAR] >= RunState::RUN_GARGANTUAR_CAP)
			{
				continue;
			}
			// @pvz-online: 舞王每波至多 1 只（47，2026-10-14 实机报障「一进来满屏舞王卡死」）：
			// 舞王 value=5 落在强怪池，权重平铺 1000 后与其他强怪同权——快速第 4 关（舞王
			// 首关）点数富余时一波连抽五六只，每只落地又翻 1+4 伴舞 + 追光特效，人数直接
			// 爆表掉帧。伴舞不走抽取通道、不占 cap，与巨人同闸写法、跨波不限。
			if (aZombieType == ZombieType::ZOMBIE_DANCER &&
				theZombiePicker->mZombieTypeCount[(int)ZombieType::ZOMBIE_DANCER] >= 1)
			{
				continue;
			}
		}
		// 僵尸最早出现的波数的限制（出怪限制）
		else if (aGameMode != GameMode::GAMEMODE_CHALLENGE_POGO_PARTY && aGameMode != GameMode::GAMEMODE_CHALLENGE_BOBSLED_BONANZA && aGameMode != GameMode::GAMEMODE_CHALLENGE_AIR_RAID)
		{
			int aFirstAllowedWave = aZombieDef.mFirstAllowedWave;
			// 无尽模式中，僵尸最早可出现的波数逐渐前移
			if (mApp->IsSurvivalEndless(aGameMode))
			{
				int aFlags = GetSurvivalFlagsCompleted();
				int aAllowedWave = aFirstAllowedWave - TodAnimateCurve(18, 50, aFlags, 0, 15, TodCurves::CURVE_LINEAR);
				aFirstAllowedWave = std::max(aAllowedWave, 1);
			}
			if (theWaveIndex + 1 < aFirstAllowedWave || theZombiePoints < aZombieDef.mZombieValue)
			{
				continue;
			}
		}

		// ================================================================================================
		// ▲ 生存模式中，根据当前旗帜数等重新计算僵尸的权重
		// ================================================================================================
		int aPickWeight = aZombieDef.mPickWeight;
		if (mApp->IsSurvivalMode())
		{
			int aFlags = GetSurvivalFlagsCompleted();
			// 伽刚特尔和雪橇车僵尸的每波出怪上限
			if (aZombieType == ZombieType::ZOMBIE_GARGANTUAR || aZombieType == ZombieType::ZOMBIE_ZAMBONI)
			{
				if (theZombiePicker->mZombieTypeCount[aZombieType] >= TodAnimateCurve(10, 50, aFlags, 2, 50, TodCurves::CURVE_LINEAR))
				{
					continue;
				}
			}
			// 红眼的旗帜波出怪上限和非旗帜波出怪总和上限
			else if (aZombieType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR)
			{
				if (IsFlagWave(theWaveIndex))
				{
					if (theZombiePicker->mZombieTypeCount[aZombieType] >= TodAnimateCurve(14, 100, aFlags, 1, 50, TodCurves::CURVE_LINEAR))
					{
						continue;
					}
				}
				else
				{
					if (theZombiePicker->mAllWavesZombieTypeCount[aZombieType] >= TodAnimateCurve(10, 110, aFlags, 1, 50, TodCurves::CURVE_LINEAR))
					{
						continue;
					}
					aPickWeight = 1000;
				}
			}
			// 普通僵尸和路障僵尸的权重衰减
			else if (aZombieType == ZombieType::ZOMBIE_NORMAL)
			{
				aPickWeight = TodAnimateCurve(10, 50, aFlags, aPickWeight, aPickWeight / 10, TodCurves::CURVE_LINEAR);
			}
			else if (aZombieType == ZombieType::ZOMBIE_TRAFFIC_CONE)
			{
				aPickWeight = TodAnimateCurve(10, 50, aFlags, aPickWeight, aPickWeight / 4, TodCurves::CURVE_LINEAR);
			}
		}
		// @pvz-online: 闯关的权重走平铺表（RunZombieRoster.cpp，2026-10-03 用户定案"丰富僵尸种类"）：
		// 原版权重里普僵/路障各 4000，抽出来半个战场就这两样；平铺后红眼与普通巨人同档
		// 也自动成立（旧的特判一并撤掉）。
		else if (mApp->IsRunMode())
		{
			aPickWeight = RunZombieWeight((ZombieType)aZombieType);
            int theme=mApp->GetRunState()->EndlessTheme();
            ZombieType t=(ZombieType)aZombieType;
            bool favored=(theme==1 && (t==ZombieType::ZOMBIE_PAIL || t==ZombieType::ZOMBIE_DOOR || t==ZombieType::ZOMBIE_FOOTBALL)) ||
                (theme==2 && (t==ZombieType::ZOMBIE_POLEVAULTER || t==ZombieType::ZOMBIE_FOOTBALL || t==ZombieType::ZOMBIE_DOLPHIN_RIDER)) ||
                (theme==3 && (t==ZombieType::ZOMBIE_BALLOON || t==ZombieType::ZOMBIE_BUNGEE)) ||
                (theme==4 && (t==ZombieType::ZOMBIE_DUCKY_TUBE || t==ZombieType::ZOMBIE_SNORKEL || t==ZombieType::ZOMBIE_DOLPHIN_RIDER));
            if(favored)aPickWeight*=IsFlagWave(theWaveIndex) && mApp->GetRunState()->IsEndlessBossLevel()?2:3;
			// @pvz-online: 场景 1-2 气球/蹦极再降半档（2026-10-16 用户令）：气球平铺档本就
			// 是 1/4（250，批六），一二场景再折半 = 125；蹦极平铺档折半 = 500。场景 3 起恢复
			// 原档。GetSceneIndex 无尽档 = 锁定场景，锁一二场景的卡同口径。
			if ((aZombieType == ZombieType::ZOMBIE_BALLOON || aZombieType == ZombieType::ZOMBIE_BUNGEE)
				&& mApp->GetRunState() != nullptr && mApp->GetRunState()->GetSceneIndex() <= 1)
			{
				aPickWeight /= 2;
			}
		}
		// Only multiply legal, budgeted balloon candidates; never add wave entries.
        if (mApp->IsRunMode() && aZombieType==ZombieType::ZOMBIE_BALLOON) {
            auto* run=mApp->GetRunState();
            if(run) aPickWeight=RunSpeciesRules::ScalePositive(aPickWeight,
                RunSpeciesRules::LinearPermille(RunSpeciesRules::ARMORED_BALLOON,
                    run->ZombieBuffCount(RunSpeciesRules::ARMORED_BALLOON)));
        }
        if (mApp->IsRunMode() && aZombieType == ZombieType::ZOMBIE_POGO &&
            mApp->GetRunState()->ZombieBuffCount(RunSpeciesRules::POGO_ASSAULT) > 0)
            aPickWeight = RunSpeciesRules::ScalePositive(aPickWeight, 5000);
        // Fixed unlock multiplier, never multiply again for additional speed stacks.
        if (mApp->IsRunMode() && aZombieType == ZombieType::ZOMBIE_JACK_IN_THE_BOX) {
            auto* run = mApp->GetRunState();
            if (run && run->ZombieBuffCount(RunSpeciesRules::JACK_DEATH) > 0)
                aPickWeight = RunSpeciesRules::ScalePositive(aPickWeight, 3000);
        }
        aZombieWeightArray[aPickCount].mItem = aZombieType;
		aZombieWeightArray[aPickCount].mWeight = aPickWeight;
		aPickCount++;
	}

	// @pvz-online: 闯关"点数多就出强僵尸"（M4-a 定案）：单波剩余点数 >= RUN_HEAVY_POINTS 时，
	// 把价值不足 RUN_HEAVY_VALUE 的普通僵尸权重清零，只从强僵尸里抽——多出来的点数变成
	// 更强的个体而不是人海。名单里没有强僵尸（或强僵尸全抽不起）时保持原样，绝不空抽。
	if (mApp->IsRunMode() && theZombiePoints >= RunState::RUN_HEAVY_POINTS)
	{
		int aHeavyWeight = 0;
		for (int i = 0; i < aPickCount; i++)
		{
			if (GetZombieDefinition((ZombieType)aZombieWeightArray[i].mItem).mZombieValue >= RunState::RUN_HEAVY_VALUE)
				aHeavyWeight += aZombieWeightArray[i].mWeight;
		}
		if (aHeavyWeight > 0)
		{
			for (int i = 0; i < aPickCount; i++)
			{
				if (GetZombieDefinition((ZombieType)aZombieWeightArray[i].mItem).mZombieValue < RunState::RUN_HEAVY_VALUE)
					aZombieWeightArray[i].mWeight = 0;
			}
		}
	}

	// 加权随机地取得一种可能的僵尸类型并返回
	return (ZombieType)TodPickFromWeightedArray(aZombieWeightArray, aPickCount);
}

bool Board::IsZombieTypePoolOnly(ZombieType theZombieType)
{
	return (theZombieType == ZombieType::ZOMBIE_SNORKEL || theZombieType == ZombieType::ZOMBIE_DOLPHIN_RIDER);
}

//0x40DB20
bool Board::RowCanHaveZombieType(int theRow, ZombieType theZombieType)
{
	if (!RowCanHaveZombies(theRow))
	{
		return false;
	}

	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_RESODDED && mPlantRow[theRow] == PlantRowType::PLANTROW_DIRT && mCurrentWave < 5)
	{
		return false;  // 无草皮之地关卡，无草皮的行在前 5 波不刷出僵尸
	}
	if (mPlantRow[theRow] == PlantRowType::PLANTROW_POOL && !Zombie::ZombieTypeCanGoInPool(theZombieType))
	{
		return false;  // 水路不会刷出不能进入泳池的僵尸
	}
	if (mPlantRow[theRow] == PlantRowType::PLANTROW_HIGH_GROUND && !Zombie::ZombieTypeCanGoOnHighGround(theZombieType))
	{
		return false;  // 高地不会刷出不能走上高地的僵尸
	}

	int aCurrentWave = mCurrentWave;
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND)
	{
		aCurrentWave += mChallenge->mSurvivalStage * GetNumWavesPerSurvivalStage();
	}
	// 非水路不能刷出水路僵尸；前 5 小波，水面仅刷出潜水僵尸或海豚骑士僵尸
	if (mPlantRow[theRow] == PlantRowType::PLANTROW_POOL)
	{
		if (aCurrentWave < 5 && !IsZombieTypePoolOnly(theZombieType))
		{
			return false;
		}
	}
	else if (IsZombieTypePoolOnly(theZombieType))
	{
		return false;
	}
	// 雪橇僵尸小队仅能在有冰道的行刷出
	if (theZombieType == ZOMBIE_BOBSLED && !mIceTimer[theRow])
	{
		return false;
	}
	// “自古一路无巨人”（生存模式除外）
	if (theRow == 0 && !mApp->IsSurvivalMode())
	{
		if (theZombieType == ZombieType::ZOMBIE_GARGANTUAR || theZombieType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR)
		{
			return false;
		}
	}
	// 非舞王僵尸或当前为泳池关卡，则可以刷出该僵尸
	if (theZombieType != ZombieType::ZOMBIE_DANCER || StageHasPool())
	{
		return true;
	}
	// 舞王僵尸在非泳池关卡中，为保证能召唤伴舞僵尸，仅在中间三行刷出
	return RowCanHaveZombies(theRow - 1) && RowCanHaveZombies(theRow + 1);
}

//0x40DC50
int Board::PickRowForNewZombie(ZombieType theZombieType)
{
	// ====================================================================================================
	// ▲ 当存在正在寻找目标僵尸的钉耙，且僵尸可以出现在钉耙所在行时，优先出现在钉耙所在行
	// ====================================================================================================
	GridItem* aRake = GetRake();
	if (aRake && aRake->mGridItemState == GridItemState::GRIDITEM_STATE_RAKE_ATTRACTING && RowCanHaveZombieType(aRake->mGridY, theZombieType))
	{
		aRake->mGridItemState = GridItemState::GRIDITEM_STATE_RAKE_WAITING;
		TodUpdateSmoothArrayPick(mRowPickingArray, MAX_GRID_SIZE_Y, aRake->mGridY);
		return aRake->mGridY;
	}

	// ====================================================================================================
	// ▲ 遍历每一行，将所有能允许该僵尸出现的行及其对应权重写入挑选数组中
	// ====================================================================================================
	for (int aRow = 0; aRow < MAX_GRID_SIZE_Y; aRow++)
	{
		// 如果本行不能出现目标僵尸，则将本行权重置零，并继续下一行
		if (!RowCanHaveZombieType(aRow, theZombieType))
		{
			mRowPickingArray[aRow].mWeight = 0;
		}
		// 保护传送门关卡中，每行的出怪概率受传送门位置影响
		else if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_PORTAL_COMBAT)
		{
			mRowPickingArray[aRow].mWeight = mChallenge->PortalCombatRowSpawnWeight(aRow);
		}
		// 隐形食脑者关卡中，前 3 波第六路不出怪
		else if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_INVISIGHOUL && mCurrentWave <= 3 && aRow == 5)
		{
			mRowPickingArray[aRow].mWeight = 0;
		}
		// 丢车保护
		else
		{
			int aWavesMowered = mCurrentWave - mWaveRowGotLawnMowered[aRow];
			if (mApp->IsContinuousChallenge() && mCurrentWave == mNumWaves - 1)
			{
				aWavesMowered = 100;
			}

			if (aWavesMowered <= 1)
			{
				mRowPickingArray[aRow].mWeight = 0.01f;
			}
			else if (aWavesMowered <= 2)
			{
				mRowPickingArray[aRow].mWeight = 0.5f;
			}
			else
			{
				mRowPickingArray[aRow].mWeight = 1.0f;
			}
		}
	}
	return TodPickFromSmoothArray(mRowPickingArray, MAX_GRID_SIZE_Y);
}

//0x40DD90
bool Board::CanAddBobSled()
{
	for (int aRow = 0; aRow < MAX_GRID_SIZE_Y; aRow++)
	{
		if (mIceTimer[aRow] > 0 && mIceMinX[aRow] < 700)
		{
			return true;
		}
	}
	return false;
}

//0x40DDC0
// GOTY @Patoke: 0x410700
Zombie* Board::AddZombieInRow(ZombieType theZombieType, int theRow, int theFromWave)
{
    if (!CanAllocateZombieAnimations(theZombieType,theFromWave)) return nullptr;
	// Reserve the whole sled team before constructing its leader; keep the original spare slot.
	const bool copy = RunSpeciesRules::currentSpawnKind == RunSpeciesRules::SpawnKind::CHOMPER_COPY;
    const unsigned int aRequired = !copy && theZombieType == ZombieType::ZOMBIE_BOBSLED &&
		theFromWave != Zombie::ZOMBIE_WAVE_CUTSCENE && theFromWave != Zombie::ZOMBIE_WAVE_UI ? 4U : 1U;
	if (mZombies.mSize >= mZombies.mMaxSize || aRequired >= mZombies.mMaxSize - mZombies.mSize)
	{
		TodLog("[capacity] zombie spawn rejected type %d wave %d: %u/%u, need %u plus reserve", (int)theZombieType, theFromWave, mZombies.mSize, mZombies.mMaxSize, aRequired);
		return nullptr;
	}

	// @Patoke: implemented
	if (theZombieType == ZombieType::ZOMBIE_YETI) {
		if (mApp->IsAdventureMode() && mLevel == 40 && theFromWave >= 0)
			ReportAchievement::GiveAchievement(mApp, Zombologist, true);
	}

	bool aVariant = !Rand(5);
	Zombie* aZombie = mZombies.DataArrayAlloc();
	aZombie->ZombieInitialize(theRow, theZombieType, aVariant, nullptr, theFromWave);
	if (!copy && theZombieType == ZombieType::ZOMBIE_BOBSLED && aZombie->IsOnBoard())
	{
		for (int _i = 0; _i < 3; _i++)
		{
			mZombies.DataArrayAlloc()->ZombieInitialize(theRow, ZombieType::ZOMBIE_BOBSLED, false, aZombie, theFromWave);
		}
	}
	return aZombie;
}

Zombie* Board::AddZombie(ZombieType theZombieType, int theFromWave)
{
	if (!CanAllocateZombieAnimations(theZombieType,theFromWave)) return nullptr;
	return AddZombieInRow(theZombieType, PickRowForNewZombie(theZombieType), theFromWave); 
}

//0x40DEA0
void Board::RemoveAllZombies()
{
    RunSpeciesRuntime::Reset(this);
	Zombie* aZombie = nullptr;
	while (IterateZombies(aZombie))
	{
		if (!aZombie->IsDeadOrDying())
		{
			aZombie->DieNoLoot();
		}
	}
}

//0x40DF00
void Board::RemoveZombiesForRepick()
{
	Zombie* aZombie = nullptr;
	while (IterateZombies(aZombie))
	{
		if (!aZombie->IsDeadOrDying() && aZombie->mMindControlled && aZombie->mPosX > 720)
		{
			aZombie->DieNoLoot();
		}
	}
}

//0x40DF70
void Board::RemoveCutsceneZombies()
{
	Zombie* aZombie = nullptr;
	while (IterateZombies(aZombie))
	{
		if (aZombie->mFromWave == Zombie::ZOMBIE_WAVE_CUTSCENE)
		{
			aZombie->DieNoLoot();
		}
	}
}

//0x40DFC0
bool Board::IsIceAt(int theGridX, int theGridY)
{
	TOD_ASSERT(theGridY >= 0 && theGridY < MAX_GRID_SIZE_Y);
	if (mIceTimer[theGridY] == 0 || mIceMinX[theGridY] > 750)
		return false;

	return theGridX >= PixelToGridXKeepOnBoard(mIceMinX[theGridY] + 12, 0);
}

//0x40E020
PlantingReason Board::CanPlantAt(int theGridX, int theGridY, SeedType theSeedType)
{
	// 目标位置不在场地内，则返回“不能种在那里”
	if (theGridX < 0 || theGridX >= MAX_GRID_SIZE_X || theGridY < 0 || theGridY >= MAX_GRID_SIZE_Y)
	{
		return PlantingReason::PLANTING_NOT_HERE;
	}

    if (!RunPlantTraits::ExplosiveSeaShroomBowling(mApp, theSeedType) && RunStacking::Enabled(mApp) && RunStacking::Full(this,theGridX,theGridY,theSeedType)) return PLANTING_NOT_HERE;

	// 从关卡玩法上，判断能否种植
	PlantingReason aReason = mChallenge->CanPlantAt(theGridX, theGridY, theSeedType);
	if (aReason != PlantingReason::PLANTING_OK || Challenge::IsZombieSeedType(theSeedType))
	{
		return aReason;
	}

    if (mApp->mGameMode != GAMEMODE_CHALLENGE_ZEN_GARDEN &&
        (RunPlantTraits::AllBowling(mApp, theSeedType) || RunPlantTraits::ExplosiveSeaShroomBowling(mApp, theSeedType) ||
         (StageHasRoof() && RunPlantTraits::RollingBowling(mApp, theSeedType))))
    {
        const auto square = mGridSquareType[theGridX][theGridY];
        if (square == GRIDSQUARE_NONE || square == GRIDSQUARE_DIRT ||
            GetGraveStoneAt(theGridX, theGridY) || GetScaryPotAt(theGridX, theGridY) || IsIceAt(theGridX, theGridY))
            return PLANTING_NOT_HERE;
        return GetCraterAt(theGridX, theGridY) ? PLANTING_NOT_ON_CRATER : PLANTING_OK;
    }

	PlantsOnLawn aPlantOnLawn;
	GetPlantsOnLawn(theGridX, theGridY, &aPlantOnLawn);
    if (RunStacking::Enabled(mApp)) {
        if (theSeedType!=SEED_INSTANT_COFFEE) aPlantOnLawn.mNormalPlant=nullptr;
        aPlantOnLawn.mPumpkinPlant=nullptr;aPlantOnLawn.mFlyingPlant=nullptr;
        if(theSeedType==SEED_LILYPAD){aPlantOnLawn.mLilypadPlant=nullptr;aPlantOnLawn.mUnderPlant=aPlantOnLawn.mFlowerPotPlant;}
        if(theSeedType==SEED_FLOWERPOT){aPlantOnLawn.mFlowerPotPlant=nullptr;aPlantOnLawn.mUnderPlant=aPlantOnLawn.mLilypadPlant;}
    }

	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
	{
		if (aPlantOnLawn.mUnderPlant || aPlantOnLawn.mPumpkinPlant || aPlantOnLawn.mFlyingPlant || aPlantOnLawn.mNormalPlant)
		{
			return PlantingReason::PLANTING_NOT_HERE;
		}
		if (mApp->mZenGarden->mGardenType == GARDEN_AQUARIUM && !Plant::IsAquatic(theSeedType))
		{
			return PlantingReason::PLANTING_NOT_ON_WATER;
		}

		return PlantingReason::PLANTING_OK;
	}

	// 墓碑吞噬者只能种植在墓碑上
	bool aHasGrave = GetGraveStoneAt(theGridX, theGridY);
	if (theSeedType == SeedType::SEED_GRAVEBUSTER)
	{
		if (aPlantOnLawn.mNormalPlant)
		{
			return PlantingReason::PLANTING_NOT_HERE;
		}

		return aHasGrave ? PlantingReason::PLANTING_OK : PlantingReason::PLANTING_ONLY_ON_GRAVES;
	}
	if (theSeedType == SeedType::SEED_INSTANT_COFFEE)
	{
		if (aPlantOnLawn.mFlyingPlant)
		{
			return PlantingReason::PLANTING_NOT_HERE;
		}

		// @pvz-online: 闯关里蘑菇全醒，没有"睡着的植物"可浇——咖啡豆改行产阳光
		// （见 Plant::DoSpecial），种植条件因此放宽成"下面任意一株普通植物"
		if (mApp->IsRunMode())
		{
			if (!aPlantOnLawn.mNormalPlant ||
				aPlantOnLawn.mNormalPlant->mOnBungeeState == PlantOnBungeeState::GETTING_GRABBED_BY_BUNGEE)
			{
				return PlantingReason::PLANTING_NOT_HERE;
			}

			return PlantingReason::PLANTING_OK;
		}

		if (!aPlantOnLawn.mNormalPlant || !aPlantOnLawn.mNormalPlant->mIsAsleep || aPlantOnLawn.mNormalPlant->mWakeUpCounter > 0 ||
			aPlantOnLawn.mNormalPlant->mOnBungeeState == PlantOnBungeeState::GETTING_GRABBED_BY_BUNGEE)
		{
			return PlantingReason::PLANTING_NEEDS_SLEEPING;
		}

		return PlantingReason::PLANTING_OK;
	}
	// 非墓碑吞噬者且非飞行植物，则不能种在墓碑上
	if (aHasGrave)
	{
		return Plant::IsFlying(theSeedType) ? PlantingReason::PLANTING_OK : PlantingReason::PLANTING_NOT_ON_GRAVE;
	}
	
	Plant* aUnderPlant = aPlantOnLawn.mUnderPlant;
	const bool aHasLilypad = aPlantOnLawn.mLilypadPlant &&
		aPlantOnLawn.mLilypadPlant->mSeedType == SeedType::SEED_LILYPAD &&
		aPlantOnLawn.mLilypadPlant->mOnBungeeState != PlantOnBungeeState::GETTING_GRABBED_BY_BUNGEE;
	const bool aHasFlowerPot = aPlantOnLawn.mFlowerPotPlant &&
		aPlantOnLawn.mFlowerPotPlant->mSeedType == SeedType::SEED_FLOWERPOT &&
		aPlantOnLawn.mFlowerPotPlant->mOnBungeeState != PlantOnBungeeState::GETTING_GRABBED_BY_BUNGEE;
	// 部分情况下的格子中不能种植植物
	if (GetCraterAt(theGridX, theGridY))
	{
		return PlantingReason::PLANTING_NOT_ON_CRATER;
	}
	if (GetScaryPotAt(theGridX, theGridY) || IsIceAt(theGridX, theGridY))
	{
		return PlantingReason::PLANTING_NOT_HERE;
	}
	GridSquareType aGridSquare = mGridSquareType[theGridX][theGridY];
	if (aGridSquare == GridSquareType::GRIDSQUARE_DIRT || aGridSquare == GridSquareType::GRIDSQUARE_NONE)
	{
		return PlantingReason::PLANTING_NOT_HERE;
	}
	// 水生植物只能种在水上
	Plant* aNormalPlant = aPlantOnLawn.mNormalPlant;
	if (theSeedType == SeedType::SEED_LILYPAD || theSeedType == SeedType::SEED_TANGLEKELP || theSeedType == SeedType::SEED_SEASHROOM)
	{
        // Kelp needs its own trait on every non-water tile, including stacked supports.
        if (theSeedType == SEED_TANGLEKELP && !IsPoolSquare(theGridX, theGridY))
        {
            if (mApp->RunExtraBuffCount(RUN_BUFF2_KELP_SPIKES) == 0)
                return PlantingReason::PLANTING_ONLY_IN_POOL;
            if (aUnderPlant && !(StageHasRoof() && aHasFlowerPot))
                return PlantingReason::PLANTING_NEEDS_GROUND;
            return aNormalPlant ? PlantingReason::PLANTING_NOT_HERE : PlantingReason::PLANTING_OK;
        }
		// A pot supports a lily on land/roofs; a lily supports a pot on water.
		const bool aStackedAquatic = aHasFlowerPot && aHasLilypad;
		if (!IsPoolSquare(theGridX, theGridY) && (!mApp->IsRunMode() || StageHasRoof()) &&
			!(theSeedType == SeedType::SEED_LILYPAD ? aHasFlowerPot : aStackedAquatic))
		{
			return PlantingReason::PLANTING_ONLY_IN_POOL;
		}

		if (theSeedType == SeedType::SEED_LILYPAD)
		{
			return (aNormalPlant || aPlantOnLawn.mLilypadPlant || (aUnderPlant && !aHasFlowerPot) ||
				(aUnderPlant && aPlantOnLawn.mPumpkinPlant)) ? PlantingReason::PLANTING_NOT_HERE : PlantingReason::PLANTING_OK;
		}
		return (aNormalPlant || (aUnderPlant && !aStackedAquatic)) ? PlantingReason::PLANTING_NOT_HERE : PlantingReason::PLANTING_OK;
	}
	if (Plant::IsFlying(theSeedType))
	{
		return aPlantOnLawn.mFlyingPlant ? PlantingReason::PLANTING_NOT_HERE : PlantingReason::PLANTING_OK;
	}
	// Roof tiles support mines and spikes directly; pots remain optional on roofs.
	const bool aBareRoofPlant = StageHasRoof() && (theSeedType == SeedType::SEED_POTATOMINE ||
		theSeedType == SeedType::SEED_SPIKEWEED || theSeedType == SeedType::SEED_SPIKEROCK);
	// 地刺/地刺王不能种在水面或非屋顶的底座上。
	if (theSeedType == SeedType::SEED_SPIKEWEED || theSeedType == SeedType::SEED_SPIKEROCK)
	{
		if (aGridSquare == GridSquareType::GRIDSQUARE_POOL || (aUnderPlant && !(aBareRoofPlant && aHasFlowerPot)))
		{
			return PlantingReason::PLANTING_NEEDS_GROUND;
		}
	}
	// 非水生植物不能种在水面上（南瓜头可以种在香蒲上）
	Plant* aPumpkinPlant = aPlantOnLawn.mPumpkinPlant;
	if (aGridSquare == GridSquareType::GRIDSQUARE_POOL && !aHasLilypad && theSeedType != SeedType::SEED_CATTAIL)
	{
		if (!aNormalPlant || aNormalPlant->mSeedType != SeedType::SEED_CATTAIL || theSeedType != SeedType::SEED_PUMPKINSHELL)
		{
			return PlantingReason::PLANTING_NOT_ON_WATER;
		}
	}
	// 花盆的种植条件
	if (theSeedType == SeedType::SEED_FLOWERPOT)
	{
		return (aNormalPlant || aPlantOnLawn.mFlowerPotPlant || aPumpkinPlant || (aUnderPlant && !aHasLilypad)) ? PlantingReason::PLANTING_NOT_HERE : PlantingReason::PLANTING_OK;
	}
	// 屋顶种植需要花盆
	// Flower pots are balls under All Bowling, so roof-compatible ash plants can use bare tiles.
	const bool aBowlingRoof = mApp->mGameMode == GAMEMODE_ADVENTURE &&
		mApp->RunExtraBuffCount(RUN_BUFF2_ALL_BOWLING) > 0;
	if (StageHasRoof() && !aHasFlowerPot && !aBareRoofPlant && !aBowlingRoof)
	{
		return PlantingReason::PLANTING_NEEDS_POT;
	}
	// 南瓜头的种植条件
	// @pvz-online: 坚果包扎术作为商店永久购买的特例，也适用于本机闯关/无尽。
	bool aAidPurchased = (mApp->IsRunMode() || !mApp->IsOnlineGame()) &&
		mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_FIRSTAID] > 0;
	if (theSeedType == SeedType::SEED_PUMPKINSHELL)
	{
		// 不可种植在玉米加农炮上
		if (aNormalPlant && aNormalPlant->mSeedType == SeedType::SEED_COBCANNON)
		{
			return PlantingReason::PLANTING_NOT_HERE;
		}
		// 无南瓜头时，可以种植南瓜头
		if (!aPumpkinPlant)
		{
			return PlantingReason::PLANTING_OK;
		}
		// 南瓜头的坚果包扎术
		if (aAidPurchased && aPumpkinPlant->mPlantHealth < aPumpkinPlant->mPlantMaxHealth * 2 / 3 &&
			aPumpkinPlant->mSeedType == SeedType::SEED_PUMPKINSHELL && aPumpkinPlant->mOnBungeeState != PlantOnBungeeState::GETTING_GRABBED_BY_BUNGEE)
		{
			return PlantingReason::PLANTING_OK;
		}

		return PlantingReason::PLANTING_NOT_HERE;
	}
	// 土豆地雷只能种在陆地上
	if (aHasLilypad && theSeedType == SeedType::SEED_POTATOMINE)
	{
		return PlantingReason::PLANTING_ONLY_ON_GROUND;
	}

	if (aUnderPlant)
	{
		// 香蒲对底端植物的紫卡升级
		if (theSeedType == SeedType::SEED_CATTAIL)
		{
			if (aNormalPlant)
			{
				return PlantingReason::PLANTING_NOT_HERE;
			}
			if (aHasLilypad && aPlantOnLawn.mLilypadPlant->IsUpgradableTo(theSeedType))
			{
				return PlantingReason::PLANTING_OK;
			}
			// @pvz-online: 闯关里紫卡直接种（不用底座）——香蒲不再要求"先有睡莲才能升"
			if (Plant::IsUpgrade(theSeedType) && !mApp->IsRunMode())
			{
				return PlantingReason::PLANTING_NEEDS_UPGRADE;
			}
		}
		else
		{
			// 模仿中的模仿者不可作为花盆或睡莲
			if (aUnderPlant->mSeedType == SeedType::SEED_IMITATER)
			{
				return PlantingReason::PLANTING_NOT_HERE;
			}
		}
	}

	// 一般紫卡植物的更迭判断
	if (aNormalPlant)
	{
		// 紫卡植物的升级
		if (aNormalPlant->IsUpgradableTo(theSeedType) && aNormalPlant->mOnBungeeState != PlantOnBungeeState::GETTING_GRABBED_BY_BUNGEE)
		{
			return PlantingReason::PLANTING_OK;
		}
		// @pvz-online: 闯关里紫卡就是普通植物（直接种），落在地块已占的位置按"占位"处理
		if (Plant::IsUpgrade(theSeedType) && !mApp->IsRunMode())
		{
			return PlantingReason::PLANTING_NEEDS_UPGRADE;
		}

		// 坚果包扎术
		if (((theSeedType == SeedType::SEED_WALLNUT || theSeedType == SeedType::SEED_TALLNUT) && aAidPurchased) ||
			(theSeedType == SeedType::SEED_WALLNUT && mApp->RunExtraBuffCount(RUN_BUFF2_WALLNUT_AID) > 0))
		{
			if (aNormalPlant->mPlantHealth < (mApp->RunExtraBuffCount(RUN_BUFF2_WALLNUT_AID) > 0 &&
				theSeedType == SeedType::SEED_WALLNUT ? aNormalPlant->mPlantMaxHealth : aNormalPlant->mPlantMaxHealth * 2 / 3) &&
				aNormalPlant->mSeedType == theSeedType && aNormalPlant->mOnBungeeState != PlantOnBungeeState::GETTING_GRABBED_BY_BUNGEE)
			{
				return PlantingReason::PLANTING_OK;
			}
		}

		return PlantingReason::PLANTING_NOT_HERE;
	}

	// 免费种植模式下紫卡的额外判断（闯关里紫卡直接种、不吃这条）
	if (!mApp->mEasyPlantingCheat && Plant::IsUpgrade(theSeedType) && !mApp->IsRunMode())
	{
		return PlantingReason::PLANTING_NEEDS_UPGRADE;
	}
	// @pvz-online: 闯关里加农炮同样直接种（用户 2026-10-03 定案）——不必先凑两个玉米投手；
	// 它占锚点格 + 右邻格（占位见 GetPlantsOnLawn），所以右邻格也得留出地方：越界或已有
	// 普通/南瓜头/飞行植物都算种不下，免得两株叠在同一格（非闯关照旧要合法炮弹位）。
	if (theSeedType == SeedType::SEED_COBCANNON && !RunPlantTraits::CompactCob(mApp) && !IsValidCobCannonSpot(theGridX, theGridY))
	{
		if (!mApp->IsRunMode())
		{
			return PlantingReason::PLANTING_NEEDS_UPGRADE;
		}
		PlantsOnLawn aRightLawn;
		GetPlantsOnLawn(theGridX + 1, theGridY, &aRightLawn);
        if(RunStacking::Enabled(mApp)){aRightLawn.mNormalPlant=nullptr;aRightLawn.mPumpkinPlant=nullptr;aRightLawn.mFlyingPlant=nullptr;}
		if (theGridX + 1 >= MAX_GRID_SIZE_X ||
			aRightLawn.mNormalPlant || aRightLawn.mPumpkinPlant || aRightLawn.mFlyingPlant)
		{
			return PlantingReason::PLANTING_NOT_HERE;
		}
	}
	// @pvz-online: 香蒲同理（用户 2026-10-03 定案）——闯关里草坪也能直接种；非闯关照旧只限泳池
	else if (theSeedType == SeedType::SEED_CATTAIL && aGridSquare != GridSquareType::GRIDSQUARE_POOL && !mApp->IsRunMode())
	{
		return PlantingReason::PLANTING_NOT_HERE;
	}

	// @pvz-online: 批 18 玉米投手「Artillery」——种下即变玉米加农炮（1 层）。加农炮占锚点格 +
	// 右邻格（占位见 GetPlantsOnLawn）：右邻格越界或已有普通/南瓜头/飞行植物都算放不下，拦在
	// 这里——校验在扣费之前，所以是"提示种不下、不扣阳光"（用户拍板 ④）。mEasyPlantingCheat
	// 短路一是照抄上面紫卡的老规矩，二是断递归——cheat 开时 IsValidCobCannonSpotHelper 会递归
	// 调回 CanPlantAt(KERNELPULT)。
	if (theSeedType == SeedType::SEED_KERNELPULT && mApp->IsRunMode() &&
		mApp->RunPlantUpgradeCount(SeedType::SEED_KERNELPULT) > 0 &&
		!(RunPlantTraits::CompactCob(mApp) || mApp->mEasyPlantingCheat || IsValidCobCannonSpot(theGridX, theGridY)))
	{
		PlantsOnLawn aRightLawn;
		GetPlantsOnLawn(theGridX + 1, theGridY, &aRightLawn);
        if(RunStacking::Enabled(mApp)){aRightLawn.mNormalPlant=nullptr;aRightLawn.mPumpkinPlant=nullptr;aRightLawn.mFlyingPlant=nullptr;}
		if (theGridX + 1 >= MAX_GRID_SIZE_X ||
			aRightLawn.mNormalPlant || aRightLawn.mPumpkinPlant || aRightLawn.mFlyingPlant)
		{
			return PlantingReason::PLANTING_NOT_HERE;
		}
	}

	return PlantingReason::PLANTING_OK;
}

//0x40E520
void Board::UpdateCursor()
{
	int aMouseX = mApp->mWidgetManager->mLastMouseX - mX;
	int aMouseY = mApp->mWidgetManager->mLastMouseY - mY;
	bool aShowFinger = false;
	bool aShowDrag = false;
	bool aHideCursor = false;

	if (mApp->mSeedChooserScreen && mApp->mSeedChooserScreen->Contains(aMouseX + mX, aMouseY + mY))
		return;

	if (mApp->GetDialogCount() > 0)
		return;

	if (mPaused || mBoardFadeOutCounter >= 0 || mTimeStopCounter > 0 || mApp->mGameScene == GameScenes::SCENE_ZOMBIES_WON)
	{
		mApp->SetCursor(Sexy::CURSOR_POINTER);
		return;
	}

	HitResult aHitResult;
	MouseHitTest(aMouseX, aMouseY, &aHitResult);
	switch (aHitResult.mObjectType)
	{
	case GameObjectType::OBJECT_TYPE_MENU_BUTTON:
	case GameObjectType::OBJECT_TYPE_STORE_BUTTON:
	case GameObjectType::OBJECT_TYPE_SHOVEL:
	case GameObjectType::OBJECT_TYPE_WATERING_CAN:
	case GameObjectType::OBJECT_TYPE_FERTILIZER:
	case GameObjectType::OBJECT_TYPE_BUG_SPRAY:
	case GameObjectType::OBJECT_TYPE_PHONOGRAPH:
	case GameObjectType::OBJECT_TYPE_CHOCOLATE:
	case GameObjectType::OBJECT_TYPE_GLOVE:
	case GameObjectType::OBJECT_TYPE_MONEY_SIGN:
	case GameObjectType::OBJECT_TYPE_NEXT_GARDEN:
	case GameObjectType::OBJECT_TYPE_WHEELBARROW:
	case GameObjectType::OBJECT_TYPE_SLOT_MACHINE_HANDLE:
	case GameObjectType::OBJECT_TYPE_TREE_FOOD:
	case GameObjectType::OBJECT_TYPE_STINKY:
	case GameObjectType::OBJECT_TYPE_TREE_OF_WISDOM:
	case GameObjectType::OBJECT_TYPE_COIN:
	case GameObjectType::OBJECT_TYPE_PROJECTILE:
		aShowFinger = true;
		break;

	case GameObjectType::OBJECT_TYPE_SEEDPACKET:
		aShowFinger = ((SeedPacket*)aHitResult.mObject)->CanPickUp();
		break;

	case GameObjectType::OBJECT_TYPE_SCARY_POT:
		if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_NORMAL)
		{
			aShowFinger = true;
		}
		else if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_HAMMER)
		{
			aHideCursor = true;
		}
		break;

	case GameObjectType::OBJECT_TYPE_PLANT:
		if ((mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED_TWIST) && !HasLevelAwardDropped())
		{
			aShowFinger = true;
		}
		if (((Plant*)aHitResult.mObject)->mState == PlantState::STATE_COBCANNON_READY)
		{
			aShowFinger = true;
		}
		break;

	default:
		if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_HAMMER)
		{
			aHideCursor = true;
		}
		break;
	}

	if (mChallenge->mBeghouledMouseCapture || aShowDrag)
	{
		mApp->SetCursor(Sexy::CURSOR_DRAGGING);
	}
	else if (aShowFinger)
	{
		mApp->SetCursor(Sexy::CURSOR_HAND);
	}
	else if (aHideCursor)
	{
		mApp->SetCursor(Sexy::CURSOR_NONE);
	}
	else
	{
		mApp->SetCursor(Sexy::CURSOR_POINTER);
	}
}

//0x40E760
void Board::MouseMove(int x, int y)
{
    if(mApp->TeamProgressionInputBlocked())return;
	Widget::MouseMove(x, y);
	mChallenge->MouseMove(x, y);
}

//0x40E760
void Board::MouseDrag(int x, int y)
{
    if(mApp->TeamProgressionInputBlocked())return;
    if(mCoopTouchCaptured||CoopHud::Watching(this))return;
	Widget::MouseDrag(x, y);
	mChallenge->MouseMove(x, y);
	// @pvz-online: 滑动收阳光（2026-10-10 用户定案"全局生效"）。MouseDrag = 左键按住移动
	// （框架单独路由，无需自己记按下态）。滑过阳光直接收，口径与 MouseDown 的金币分支一致
	//（IsSun 闸三种阳光，Collect 自带收集态防重）。开关=本机注册表缓存（mSlideCollect），
	// 高级选项面板改，不进联机载荷。
	if (mApp->mSlideCollect)
	{
		HitResult aHitResult;
		if (MouseHitTest(x, y, &aHitResult) && aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_COIN)
		{
			Coin* aCoin = (Coin*)aHitResult.mObject;
			if (aCoin->mBoard && aCoin->IsSun() && !aCoin->mIsBeingCollected)
			{
				aCoin->Collect();
				UpdateCursor();
			}
		}
	}
}

//0x40E780
Zombie* Board::ZombieHitTest(int theMouseX, int theMouseY)
{
	Zombie* aZombie = nullptr;
	Zombie* aRecord = nullptr;
	while (IterateZombies(aZombie))
	{
		// 排除已死亡的僵尸
		if (aZombie->mDead || aZombie->IsDeadOrDying())
			continue;

		// 排除关卡引入阶段及选卡界面的植物僵尸
		if (mApp->mGameScene == GameScenes::SCENE_LEVEL_INTRO && Zombie::IsZombotany(aZombie->mZombieType))
			continue;

		// 范围判定
		if (aZombie->GetZombieRect().Contains(theMouseX, theMouseY))
		{
			if (aRecord == nullptr || aZombie->mY > aRecord->mY)
			{
				aRecord = aZombie;
			}
		}
	}

	return aRecord;
}

//0x40E880
bool Board::IsPlantInGoldWateringCanRange(int theMouseX, int theMouseY, Plant* thePlant)
{
	/*
	Rect aRect = Rect(theMouseX - 70, theMouseY - 80, 160, 160);
	if (GetTopPlantAt(thePlant->mPlantCol, thePlant->mRow, PlantPriority::TOPPLANT_ZEN_TOOL_ORDER) == thePlant)
	{
		return aRect.Contains(thePlant->mX + 40, thePlant->mY + 40);
	}
	return false;
	*/

	int aMinX = theMouseX - 70;
	int aMaxX = theMouseX + 90;
	int aMinY = theMouseY - 80;
	int aMaxY = theMouseY + 80;

	if (GetTopPlantAt(thePlant->mPlantCol, thePlant->mRow, PlantPriority::TOPPLANT_ZEN_TOOL_ORDER) == thePlant)
	{
		return thePlant->mX + 40 >= aMinX && thePlant->mX + 40 < aMaxX && thePlant->mY + 40 >= aMinY && thePlant->mY + 40 < aMaxY;
	}
	return false;
}

//0x40E940
void Board::HighlightPlantsForMouse(int theMouseX, int theMouseY)
{
	if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_WATERING_CAN && mApp->mPlayerInfo->mPurchases[(int)StoreItem::STORE_ITEM_GOLD_WATERINGCAN])
	{
		Plant* aPlant = nullptr;
		while (IteratePlants(aPlant))
		{
			if (IsPlantInGoldWateringCanRange(theMouseX, theMouseY, aPlant))
			{
				aPlant->mHighlighted = true;
				Plant* aFlowerPot = GetTopPlantAt(aPlant->mPlantCol, aPlant->mRow, PlantPriority::TOPPLANT_ONLY_UNDER_PLANT);
				if (aFlowerPot)
				{
					aFlowerPot->mHighlighted = true;
				}
			}
		}
	}
	else
	{
		Plant* aPlant = ToolHitTest(theMouseX, theMouseY);
		if (aPlant)
		{
			aPlant->mHighlighted = true;
			if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
			{
				Plant* aFlowerPot = GetTopPlantAt(aPlant->mPlantCol, aPlant->mRow, PlantPriority::TOPPLANT_ONLY_UNDER_PLANT);
				if (aFlowerPot)
				{
					aFlowerPot->mHighlighted = true;
				}
			}
		}
	}
}

//0x40EAB0
void Board::UpdateMousePosition()
{
	UpdateCursor();
	UpdateToolTip();
	Plant* aPlant = nullptr;
	while (IteratePlants(aPlant))
	{
		aPlant->mHighlighted = false;
	}

	SeedType aCursorSeedType = GetSeedTypeInCursor();
	int aMouseX = mApp->mWidgetManager->mLastMouseX - mX;
	int aMouseY = mApp->mWidgetManager->mLastMouseY - mY;

	// 破罐者关卡中，检测并高亮鼠标悬浮的罐子
	if (mApp->IsScaryPotterLevel())
	{
		GridItem* aGridItem = nullptr;
		while (IterateGridItems(aGridItem))
		{
			if (aGridItem->mGridItemType == GridItemType::GRIDITEM_SCARY_POT)
			{
				aGridItem->mHighlighted = false;
			}
		}

		HitResult aHitResult;
		MouseHitTest(aMouseX, aMouseY, &aHitResult);
		if (aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_SCARY_POT)
		{
			GridItem* aScaryPot = (GridItem*)aHitResult.mObject;
			aScaryPot->mHighlighted = true;
			return;
		}
	}

	// 禅境花园，设定蜗牛的高亮与否
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
	{
		GridItem* aStinky = mApp->mZenGarden->GetStinky();
		if (aStinky)
		{
			HitResult aHitResult;
			MouseHitTest(aMouseX, aMouseY, &aHitResult);
			aStinky->mHighlighted = aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_STINKY;
		}
	}

	// 手持铲子或花园工具时，令作用的植物高亮
	if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_SHOVEL || 
		mCursorObject->mCursorType == CursorType::CURSOR_TYPE_WATERING_CAN || 
		mCursorObject->mCursorType == CursorType::CURSOR_TYPE_FERTILIZER ||
		mCursorObject->mCursorType == CursorType::CURSOR_TYPE_BUG_SPRAY || 
		mCursorObject->mCursorType == CursorType::CURSOR_TYPE_PHONOGRAPH || 
		mCursorObject->mCursorType == CursorType::CURSOR_TYPE_CHOCOLATE ||
		mCursorObject->mCursorType == CursorType::CURSOR_TYPE_GLOVE || 
		mCursorObject->mCursorType == CursorType::CURSOR_TYPE_MONEY_SIGN ||
		(mCursorObject->mCursorType == CursorType::CURSOR_TYPE_WHEEELBARROW && !mApp->mZenGarden->GetPottedPlantInWheelbarrow()))
	{
		HighlightPlantsForMouse(aMouseX, aMouseY);
		return;
	}

	// 咖啡豆及坚果包扎术
	if (aCursorSeedType == SeedType::SEED_INSTANT_COFFEE)
	{
		int aGridX = PlantingPixelToGridX(mApp->mWidgetManager->mLastMouseX, mApp->mWidgetManager->mLastMouseY, aCursorSeedType);
		int aGridY = PlantingPixelToGridY(mApp->mWidgetManager->mLastMouseX, mApp->mWidgetManager->mLastMouseY, aCursorSeedType);

		Plant* aPlant = GetTopPlantAt(aGridX, aGridY, PlantPriority::TOPPLANT_ONLY_NORMAL_POSITION);
		// @pvz-online: 闯关里咖啡豆可以落在任意植物上（蘑菇全醒），悬停高亮跟着放宽
		if (aPlant && (mApp->IsRunMode() || aPlant->mIsAsleep) && CanPlantAt(aGridX, aGridY, SeedType::SEED_INSTANT_COFFEE) == PlantingReason::PLANTING_OK)
		{
			aPlant->mHighlighted = true;
		}
	}
	else if (aCursorSeedType == SeedType::SEED_WALLNUT || aCursorSeedType == SeedType::SEED_TALLNUT)
	{
		int aGridX = PlantingPixelToGridX(mApp->mWidgetManager->mLastMouseX, mApp->mWidgetManager->mLastMouseY, aCursorSeedType);
		int aGridY = PlantingPixelToGridY(mApp->mWidgetManager->mLastMouseX, mApp->mWidgetManager->mLastMouseY, aCursorSeedType);

		Plant* aPlant = GetTopPlantAt(aGridX, aGridY, PlantPriority::TOPPLANT_ONLY_PUMPKIN);
		if (aPlant && aPlant->mSeedType == aCursorSeedType && CanPlantAt(aGridX, aGridY, aCursorSeedType) == PlantingReason::PLANTING_OK)
		{
			aPlant->mHighlighted = true;
		}
	}
	else if (aCursorSeedType == SeedType::SEED_PUMPKINSHELL)
	{
		int aGridX = PlantingPixelToGridX(mApp->mWidgetManager->mLastMouseX, mApp->mWidgetManager->mLastMouseY, aCursorSeedType);
		int aGridY = PlantingPixelToGridY(mApp->mWidgetManager->mLastMouseX, mApp->mWidgetManager->mLastMouseY, aCursorSeedType);

		Plant* aPlant = GetTopPlantAt(aGridX, aGridY, PlantPriority::TOPPLANT_ONLY_NORMAL_POSITION);
		if (aPlant && aPlant->mSeedType == SeedType::SEED_PUMPKINSHELL && CanPlantAt(aGridX, aGridY, SeedType::SEED_PUMPKINSHELL) == PlantingReason::PLANTING_OK)
		{
			aPlant->mHighlighted = true;
		}
	}
}

//0x40EF00
void Board::UpdateToolTip()
{
	if (!mApp->mWidgetManager->mMouseIn || !mApp->mActive || mTimeStopCounter > 0 || mApp->GetDialogCount() > 0 || mApp->mGameScene == GameScenes::SCENE_ZOMBIES_WON)
	{
		mToolTip->mVisible = false;
		return;
	}

	int aMouseX = mWidgetManager->mLastMouseX - mX;
	int aMouseY = mWidgetManager->mLastMouseY - mY;

	if (mApp->mGameScene == GameScenes::SCENE_LEVEL_INTRO)
	{
		if (!mCutScene->mSeedChoosing)
		{
			mToolTip->mVisible = false;
			return;
		}

		if (mSeedBank->ContainsPoint(mWidgetManager->mLastMouseX, mWidgetManager->mLastMouseY) ||
			mApp->mSeedChooserScreen->mAlmanacButton->IsMouseOver() ||
			mApp->mSeedChooserScreen->mStoreButton->IsMouseOver() ||
			mApp->mSeedChooserScreen->mImitaterButton->IsMouseOver())
		{
			mToolTip->mVisible = false;
			return;
		}

		Zombie* aZombie = ZombieHitTest(aMouseX, aMouseY);
		if (aZombie == nullptr || aZombie->mFromWave != Zombie::ZOMBIE_WAVE_CUTSCENE)
		{
			mToolTip->mVisible = false;
			return;
		}

		SexyString aZombieName = StrFormat(_S("[%s]"), GetZombieDefinition(aZombie->mZombieType).mZombieName);
		mToolTip->SetTitle(aZombieName);
		if (mApp->CanShowAlmanac() && aZombie->mZombieType != ZombieType::ZOMBIE_GARGANTUAR)
		{
			mToolTip->SetLabel(_S("[CLICK_TO_VIEW]"));
		}
		else
		{
			mToolTip->SetLabel(_S(""));
		}
		mToolTip->SetWarningText(_S(""));

		Rect aRect = aZombie->GetZombieRect();
		mToolTip->mX = aRect.mWidth / 2 + aRect.mX + 5;
		mToolTip->mY = aRect.mHeight + aRect.mY - 10;
		if (aZombie->mZombieType == ZombieType::ZOMBIE_BUNGEE)
		{
			mToolTip->mY = aZombie->mY;
		}

		mToolTip->mVisible = true;
		mToolTip->mCenter = true;

		mToolTip->mMinLeft = IMAGE_SEEDCHOOSER_BACKGROUND->GetWidth();
		if (mApp->mSeedChooserScreen->mAlmanacButton->mBtnNoDraw && mApp->mSeedChooserScreen->mStoreButton->mBtnNoDraw)
		{
			mToolTip->mMaxBottom = 600;
		}
		else
		{
			mToolTip->mMaxBottom = 570;
		}
		if (!mApp->mSeedChooserScreen->mImitaterButton->mBtnNoDraw)
		{
			mToolTip->CalculateSize();
			if (mX + mToolTip->mX - mToolTip->mWidth / 2 < 524)
			{
				mToolTip->mMaxBottom = 503;
			}
		}

		return;
	}

	if (!CanInteractWithBoardButtons())
	{
		mToolTip->mVisible = false;
		return;
	}

	mToolTip->mMinLeft = 0;
	mToolTip->mMaxBottom = BOARD_HEIGHT;
	mToolTip->SetTitle(_S(""));
	mToolTip->SetLabel(_S(""));
	mToolTip->SetWarningText(_S(""));
	mToolTip->mCenter = false;
	if (mChallenge->UpdateToolTip(aMouseX, aMouseY))
	{
		return;
	}

	HitResult aHitResult;
	MouseHitTest(aMouseX, aMouseY, &aHitResult);

	if (aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_SHOVEL)
	{
		mToolTip->SetLabel(_S("[SHOVEL_TOOLTIP]"));
		Rect aShovelButtonRect = GetShovelButtonRect();
		mToolTip->mX = aShovelButtonRect.mX + 35;
		mToolTip->mY = aShovelButtonRect.mY + 72;
		mToolTip->mCenter = true;
		mToolTip->mVisible = true;
		return;
	}

	if (aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_NEXT_GARDEN)
	{
		mToolTip->SetLabel(_S("[NEXT_GARDEN_TOOLTIP]"));
		Rect aButtonRect = GetShovelButtonRect();
		mToolTip->mX = 599;
		mToolTip->mY = aButtonRect.mY + 52;
		mToolTip->mCenter = true;
		mToolTip->mVisible = true;
		return;
	}

	if (aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_WATERING_CAN ||
		aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_FERTILIZER ||
		aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_BUG_SPRAY ||
		aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_PHONOGRAPH ||
		aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_CHOCOLATE ||
		aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_GLOVE ||
		aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_MONEY_SIGN ||
		aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_WHEELBARROW ||
		aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_TREE_FOOD)
	{
		if (aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_WATERING_CAN)
		{
			mToolTip->SetLabel(_S("[WATERING_CAN_TOOLTIP]"));
		}
		else if (aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_FERTILIZER)
		{
			mToolTip->SetLabel(_S("[FERTILIZER_TOOLTIP]"));
		}
		else if (aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_BUG_SPRAY)
		{
			mToolTip->SetLabel(_S("[BUG_SPRAY_TOOLTIP]"));
		}
		else if (aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_PHONOGRAPH)
		{
			mToolTip->SetLabel(_S("[PHONOGRAPH_TOOLTIP]"));
		}
		else if (aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_CHOCOLATE)
		{
			mToolTip->SetLabel(_S("[CHOCOLATE_TOOLTIP]"));
		}
		else if (aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_GLOVE)
		{
			mToolTip->SetLabel(_S("[GLOVE_TOOLTIP]"));
		}
		else if (aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_MONEY_SIGN)
		{
			mToolTip->SetLabel(_S("[MONEY_SIGN_TOOLTIP]"));
		}
		else if (aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_WHEELBARROW)
		{
			mToolTip->SetLabel(_S("[WHEELBARROW_TOOLTIP]"));
		}
		else if (aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_TREE_FOOD)
		{
			mToolTip->SetLabel(_S("[TREE_FERTILIZER_TOOLTIP]"));
		}

		Rect aButtonRect = GetShovelButtonRect();
		GetZenButtonRect(aHitResult.mObjectType, aButtonRect);
		this->mToolTip->mX = aButtonRect.mX + 35;
		this->mToolTip->mY = aButtonRect.mY + 72;
		this->mToolTip->mCenter = true;
		this->mToolTip->mVisible = true;
		return;
	}

	if (aHitResult.mObjectType != GameObjectType::OBJECT_TYPE_SEEDPACKET)
	{
		mToolTip->mVisible = false;
		return;
	}

	SeedPacket* aSeedPacket = (SeedPacket*)aHitResult.mObject;
	SeedType aUseSeedType = aSeedPacket->mPacketType;
	if (aSeedPacket->mPacketType == SeedType::SEED_IMITATER && aSeedPacket->mImitaterType != SeedType::SEED_NONE)
	{
		aUseSeedType = aSeedPacket->mImitaterType;
	}

	if (gLawnApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED || gLawnApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED_TWIST)
	{
		if (aUseSeedType == SeedType::SEED_REPEATER)
		{
			mToolTip->SetLabel(_S("[BEGHOULED_REPEATER_UPGRADE_TOOLTIP]"));
		}
		else if (aUseSeedType == SeedType::SEED_FUMESHROOM)
		{
			mToolTip->SetLabel(_S("[BEGHOULED_FUMESHROOM_UPGRADE_TOOLTIP]"));
		}
		else if (aUseSeedType == SeedType::SEED_TALLNUT)
		{
			mToolTip->SetLabel(_S("[BEGHOULED_TALLNUT_UPGRADE_TOOLTIP]"));
		}
		else if (aUseSeedType == SeedType::SEED_BEGHOULED_BUTTON_SHUFFLE)
		{
			mToolTip->SetLabel(_S("[BEGHOULED_SHUFFLE_TOOLTIP]"));
		}
		else if (aUseSeedType == SeedType::SEED_BEGHOULED_BUTTON_CRATER)
		{
			mToolTip->SetLabel(_S("[BEGHOULED_CRATER_TOOLTIP]"));
		}
	}
	else if (aUseSeedType == SeedType::SEED_SLOT_MACHINE_SUN)
	{
		mToolTip->SetLabel(_S("[SLOT_MACHINE_SUN_TOOLTIP]"));
	}
	else if (aUseSeedType == SeedType::SEED_SLOT_MACHINE_DIAMOND)
	{
		mToolTip->SetLabel(_S("[SLOT_MACHINE_DIAMOND_TOOLTIP]"));
	}
	else if (aUseSeedType == SeedType::SEED_ZOMBIQUARIUM_SNORKLE)
	{
		mToolTip->SetLabel(_S("[ZOMBIQUARIUM_SNORKLE_TOOLTIP]"));
	}
	else if (aUseSeedType == SeedType::SEED_ZOMBIQUARIUM_TROPHY)
	{
		mToolTip->SetLabel(_S("[ZOMBIQUARIUM_TROPHY_TOOLTIP]"));
	}
	else if (aUseSeedType == SeedType::SEED_ZOMBIE_NORMAL)
	{
		mToolTip->SetLabel(_S("[ZOMBIE]"));
	}
	else if (aUseSeedType == SeedType::SEED_ZOMBIE_TRAFFIC_CONE)
	{
		mToolTip->SetLabel(_S("[CONEHEAD_ZOMBIE]"));
	}
	else if (aUseSeedType == SeedType::SEED_ZOMBIE_POLEVAULTER)
	{
		mToolTip->SetLabel(_S("[POLE_VAULTING_ZOMBIE]"));
	}
	else if (aUseSeedType == SeedType::SEED_ZOMBIE_PAIL)
	{
		mToolTip->SetLabel(_S("[BUCKETHEAD_ZOMBIE]"));
	}
	else if (aUseSeedType == SeedType::SEED_ZOMBIE_LADDER)
	{
		mToolTip->SetLabel(_S("[LADDER_ZOMBIE]"));
	}
	else if (aUseSeedType == SeedType::SEED_ZOMBIE_DIGGER)
	{
		mToolTip->SetLabel(_S("[DIGGER_ZOMBIE]"));
	}
	else if (aUseSeedType == SeedType::SEED_ZOMBIE_BUNGEE)
	{
		mToolTip->SetLabel(_S("[BUNGEE_ZOMBIE]"));
	}
	else if (aUseSeedType == SeedType::SEED_ZOMBIE_FOOTBALL)
	{
		mToolTip->SetLabel(_S("[FOOTBALL_ZOMBIE]"));
	}
	else if (aUseSeedType == SeedType::SEED_ZOMBIE_BALLOON)
	{
		mToolTip->SetLabel(_S("[BALLOON_ZOMBIE]"));
	}
	else if (aUseSeedType == SeedType::SEED_ZOMBIE_SCREEN_DOOR)
	{
		mToolTip->SetLabel(_S("[SCREEN_DOOR_ZOMBIE]"));
	}
	else if (aUseSeedType == SeedType::SEED_ZOMBONI)
	{
		mToolTip->SetLabel(_S("[ZOMBONI]"));
	}
	else if (aUseSeedType == SeedType::SEED_ZOMBIE_POGO)
	{
		mToolTip->SetLabel(_S("[POGO_ZOMBIE]"));
	}
	else if (aUseSeedType == SeedType::SEED_ZOMBIE_DANCER)
	{
		mToolTip->SetLabel(_S("[DANCING_ZOMBIE]"));
	}
	else if (aUseSeedType == SeedType::SEED_ZOMBIE_GARGANTUAR)
	{
		mToolTip->SetLabel(_S("[GARGANTUAR]"));
	}
	else if (aUseSeedType == SeedType::SEED_ZOMBIE_IMP)
	{
		mToolTip->SetLabel(_S("[IMP]"));
	}
	else
	{
		// @Patoke: wrong function call
		mToolTip->SetLabel(Plant::GetNameString(aUseSeedType));
	}

    RunImitation::Scope copy(mApp->GetRunState(), aSeedPacket->mImitaterType, aSeedPacket->mRunImitationForm);
	int aPlantCost = GetCurrentPlantCost(aSeedPacket->mPacketType, aSeedPacket->mImitaterType);
	if (mApp->mEasyPlantingCheat)
	{
		mToolTip->SetWarningText(_S("FREE_PLANTING_CHEAT"));
	}
	else if (!aSeedPacket->mActive && (gLawnApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED || gLawnApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED_TWIST))
	{
		if (aSeedPacket->mPacketType == SeedType::SEED_BEGHOULED_BUTTON_CRATER)
		{
			mToolTip->SetWarningText(_S("[BEGHOULED_NO_CRATERS]"));
		}
		else
		{
			mToolTip->SetWarningText(_S("[BEGHOULED_SEED_ALREADY_PURCHASED]"));
		}
	}
	else if (!aSeedPacket->mActive)
	{
		mToolTip->SetWarningText(_S("[WAITING_FOR_SEED]"));
	}
	else if (!CanTakeSunMoney(aPlantCost) && !HasConveyorBeltSeedBank() && !mApp->IsSlotMachineLevel())
	{
		mToolTip->SetWarningText(_S("[NOT_ENOUGH_SUN]"));
	}
	else if (aUseSeedType == SeedType::SEED_GATLINGPEA)
	{
		if (!PlantingRequirementsMet(aUseSeedType))
		{
			mToolTip->SetWarningText(_S("[REQUIRES_REPEATER]"));
		}
	}
	else if (aUseSeedType == SeedType::SEED_WINTERMELON)
	{
		if (!PlantingRequirementsMet(aUseSeedType))
		{
			mToolTip->SetWarningText(_S("[REQUIRES_MELONPULT]"));
		}
	}
	else if (aUseSeedType == SeedType::SEED_TWINSUNFLOWER)
	{
		if (!PlantingRequirementsMet(aUseSeedType))
		{
			mToolTip->SetWarningText(_S("[REQUIRES_SUNFLOWER]"));
		}
	}
	else if (aUseSeedType == SeedType::SEED_SPIKEROCK)
	{
		if (!PlantingRequirementsMet(aUseSeedType))
		{
			mToolTip->SetWarningText(_S("[REQUIRES_SPIKEWEED]"));
		}
	}
	else if (aUseSeedType == SeedType::SEED_COBCANNON)
	{
		if (!PlantingRequirementsMet(aUseSeedType))
		{
			mToolTip->SetWarningText(_S("[REQUIRES_KERNELPULTS]"));
		}
	}
	else if (aUseSeedType == SeedType::SEED_GOLD_MAGNET)
	{
		if (!PlantingRequirementsMet(aUseSeedType))
		{
			mToolTip->SetWarningText(_S("[REQUIRES_MAGNETSHROOM]"));
		}
	}
	else if (aUseSeedType == SeedType::SEED_GLOOMSHROOM)
	{
		if (!PlantingRequirementsMet(aUseSeedType))
		{
			mToolTip->SetWarningText(_S("[REQUIRES_FUMESHROOM]"));
		}
	}
	else if (aUseSeedType == SeedType::SEED_CATTAIL)
	{
		if (!PlantingRequirementsMet(aUseSeedType))
		{
			mToolTip->SetWarningText(_S("[REQUIRES_LILY_PAD]"));
		}
	}

	mToolTip->mX = (SEED_PACKET_WIDTH - mToolTip->mWidth) / 2 + mSeedBank->mX + aSeedPacket->mOffsetX + aSeedPacket->mX;
	mToolTip->mY = mSeedBank->mY + aSeedPacket->mY + 70;
	mToolTip->mVisible = true;
}

//0x40FC70
void Board::MouseDownCobcannonFire(int x, int y, int theClickCount)
{
    if(mApp->TeamProgressionInputBlocked())return;
	if (theClickCount >= 0 && y >= 80)
	{
		if (mCobCannonCursorDelayCounter > 0 && Distance2D(x, y, mCobCannonMouseX, mCobCannonMouseY) < 100.0f)
		{
			return;  // 误点检测：点击加农炮后的 30cs 内，点击的位置和准心位置之间的距离小于 100 时，将被判定为误点
		}

		if (mCursorObject->mCursorType != CursorType::CURSOR_TYPE_PLANT_FROM_DUPLICATOR)
		{
			Plant* aCobcannon = mPlants.DataArrayTryToGet(mCursorObject->mCobCannonPlantID);
			if (aCobcannon)
			{
				aCobcannon->CobCannonFire(x, y);
			}
		}
	}
	ClearCursor();
}

//0x40FD30
// GOTY @Patoke: 0x4126F0
// Mirror adds a new plant; an upgrade/repair being legal is not an empty slot.
// Resolve Imitater before checking terrain and preserve the independent support/cover layers.
static bool MirrorCellIsEmpty(Board* board, int col, int row, SeedType seed)
{
    if (board->CanPlantAt(col, row, seed) != PlantingReason::PLANTING_OK) return false;
    PlantsOnLawn plants;
    board->GetPlantsOnLawn(col, row, &plants);
    if (seed == SeedType::SEED_LILYPAD) return !plants.mLilypadPlant;
    if (seed == SeedType::SEED_FLOWERPOT) return !plants.mFlowerPotPlant;
    if (seed == SeedType::SEED_PUMPKINSHELL) return !plants.mPumpkinPlant;
    if (Plant::IsFlying(seed)) return !plants.mFlyingPlant;
    if (plants.mNormalPlant) return false;
    if (seed == SeedType::SEED_COBCANNON && !RunPlantTraits::CompactCob(board->mApp))
    {
        PlantsOnLawn right;
        board->GetPlantsOnLawn(col + 1, row, &right);
        if (col + 1 >= MAX_GRID_SIZE_X || right.mNormalPlant || right.mPumpkinPlant || right.mFlyingPlant) return false;
    }
    return true;
}

void Board::MouseDownWithPlant(int x, int y, int theClickCount)
{
    if(mApp->TeamProgressionInputBlocked())return;
	// 右击鼠标：放下卡牌
	if (theClickCount < 0)
	{
		RefreshSeedPacketFromCursor();
		mApp->PlayFoley(FoleyType::FOLEY_DROP);
		return;
	}

	// 我是僵尸模式中，交由 Challenge 处理
	if (mApp->IsIZombieLevel())
	{
		mChallenge->IZombieMouseDownWithZombie(x, y, theClickCount);
		return;
	}

    const int imitaterSlot = mCursorObject->mSeedBankIndex;
    const bool selectedImitater = mCursorObject->mCursorType == CURSOR_TYPE_PLANT_FROM_BANK &&
        mCursorObject->mType == SEED_IMITATER && imitaterSlot >= 0 && imitaterSlot < mSeedBank->mNumPackets;
    RunImitation::Scope copy(mApp->GetRunState(), mCursorObject->mImitaterType,
        selectedImitater ? mSeedBank->mSeedPackets[imitaterSlot].mRunImitationForm : 0);
	SeedType aPlantingSeedType = GetSeedTypeInCursor();
	int aGridX = PlantingPixelToGridX(x, y, aPlantingSeedType);
	int aGridY = PlantingPixelToGridY(x, y, aPlantingSeedType);

	// 不在场地内的点击：放下卡牌
	if (aGridX < 0 || aGridX >= MAX_GRID_SIZE_X || aGridY < 0 || aGridY > MAX_GRID_SIZE_Y)
	{
		RefreshSeedPacketFromCursor();
		mApp->PlayFoley(FoleyType::FOLEY_DROP);
		return;
	}

	PlantingReason aReason = CanPlantAt(aGridX, aGridY, aPlantingSeedType);
	if (aReason != PlantingReason::PLANTING_OK)
	{
		// 根据不同的种植原因播放相应的提示字幕
		if (aReason == PlantingReason::PLANTING_ONLY_ON_GRAVES)
		{
			DisplayAdvice(_S("[ADVICE_GRAVEBUSTERS_ON_GRAVES]"), MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANT_GRAVEBUSTERS_ON_GRAVES);
		}
		else if (aPlantingSeedType == SeedType::SEED_LILYPAD)
		{
			if (aReason == PlantingReason::PLANTING_ONLY_IN_POOL)
			{
				DisplayAdvice(_S("[ADVICE_LILYPAD_ON_WATER]"), MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANT_LILYPAD_ON_WATER);
			}
		}
		else if (aPlantingSeedType == SeedType::SEED_TANGLEKELP)
		{
			if (aReason == PlantingReason::PLANTING_ONLY_IN_POOL)
			{
				if (mApp->IsRunMode()) DisplayAdvice(ModText::Tr("需要旱地缠刺词条才能在陆地种海草", "Dryland Thorns is required to plant Kelp on land"), MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANT_TANGLEKELP_ON_WATER);
				else DisplayAdvice(_S("[ADVICE_TANGLEKELP_ON_WATER]"), MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANT_TANGLEKELP_ON_WATER);
			}
		}
		else if (aPlantingSeedType == SeedType::SEED_SEASHROOM)
		{
			if (aReason == PlantingReason::PLANTING_ONLY_IN_POOL)
			{
				DisplayAdvice(_S("[ADVICE_SEASHROOM_ON_WATER]"), MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANT_SEASHROOM_ON_WATER);
			}
		}
		else if (aReason == PlantingReason::PLANTING_ONLY_ON_GROUND)
		{
			DisplayAdvice(_S("[ADVICE_POTATO_MINE_ON_LILY]"), MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANT_POTATOE_MINE_ON_LILY);
		}
		else if (aReason == PlantingReason::PLANTING_NOT_PASSED_LINE)
		{
			DisplayAdvice(_S("[ADVICE_NOT_PASSED_LINE]"), MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANT_NOT_PASSED_LINE);
		}
		else if (aReason == PlantingReason::PLANTING_NEEDS_UPGRADE)
		{
			switch (aPlantingSeedType)
			{
			case SeedType::SEED_GATLINGPEA:
				DisplayAdvice(_S("[ADVICE_ONLY_ON_REPEATERS]"), MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANT_ONLY_ON_REPEATERS);
				break;

			case SeedType::SEED_TWINSUNFLOWER:
				DisplayAdvice(_S("[ADVICE_ONLY_ON_SUNFLOWER]"), MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANT_ONLY_ON_SUNFLOWER);
				break;

			case SeedType::SEED_GLOOMSHROOM:
				DisplayAdvice(_S("[ADVICE_ONLY_ON_FUMESHROOM]"), MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANT_ONLY_ON_FUMESHROOM);
				break;

			case SeedType::SEED_CATTAIL:
				DisplayAdvice(_S("[ADVICE_ONLY_ON_LILYPAD]"), MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANT_ONLY_ON_LILYPAD);
				break;

			case SeedType::SEED_WINTERMELON:
				DisplayAdvice(_S("[ADVICE_ONLY_ON_MELONPULT]"), MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANT_ONLY_ON_MELONPULT);
				break;

			case SeedType::SEED_GOLD_MAGNET:
				DisplayAdvice(_S("[ADVICE_ONLY_ON_MAGNETSHROOM]"), MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANT_ONLY_ON_MAGNETSHROOM);
				break;

			case SeedType::SEED_SPIKEROCK:
				DisplayAdvice(_S("[ADVICE_ONLY_ON_SPIKEWEED]"), MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANT_ONLY_ON_SPIKEWEED);
				break;

			case SeedType::SEED_COBCANNON:
				DisplayAdvice(_S("[ADVICE_ONLY_ON_KERNELPULT]"), MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANT_ONLY_ON_KERNELPULT);
				break;
			default:
				break;
			}
		}
		else if (aReason == PlantingReason::PLANTING_NOT_ON_ART)
		{
			SexyString aSeedName = Plant::GetNameString(mChallenge->GetArtChallengeSeed(aGridX, aGridY), SeedType::SEED_NONE);
			SexyString aMessage = TodReplaceString(_S("ADVICE_WRONG_ART_TYPE"), _S("{SEED}"), aSeedName);
			DisplayAdvice(aMessage, MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANT_WRONG_ART_TYPE);
		}
		else if (aReason == PlantingReason::PLANTING_NEEDS_POT)
		{
			if (mApp->IsFirstTimeAdventureMode() && mLevel == 41)
			{
				DisplayAdvice(_S("[ADVICE_PLANT_NEED_POT1]"), MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANT_NEED_POT);
			}
			else
			{
				DisplayAdvice(_S("[ADVICE_PLANT_NEED_POT2]"), MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANT_NEED_POT);
			}
		}
		else if (aReason == PlantingReason::PLANTING_NOT_ON_GRAVE)
		{
			DisplayAdvice(_S("[ADVICE_PLANT_NOT_ON_GRAVE]"), MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANT_NOT_ON_GRAVE);
		}
		else if (aReason == PlantingReason::PLANTING_NOT_ON_CRATER)
		{
			if (IsPoolSquare(aGridX, aGridY))
			{
				DisplayAdvice(_S("[ADVICE_CANT_PLANT_THERE]"), MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_CANT_PLANT_THERE);
			}
			else
			{
				DisplayAdvice(_S("[ADVICE_PLANT_NOT_ON_CRATER]"), MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANT_NOT_ON_CRATER);
			}
		}
		else if (aReason == PlantingReason::PLANTING_NOT_ON_WATER)
		{
			if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN && mApp->mZenGarden->mGardenType == GardenType::GARDEN_AQUARIUM)
			{
				DisplayAdvice(_S("[ZEN_ONLY_AQUATIC_PLANTS]"), MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_NONE);
			}
			else if (aPlantingSeedType == SeedType::SEED_POTATOMINE)
			{
				DisplayAdvice(_S("[ADVICE_POTATO_MINE_ON_LILY]"), MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANT_POTATOE_MINE_ON_LILY);
			}
			else
			{
				DisplayAdvice(_S("[ADVICE_PLANT_NOT_ON_WATER]"), MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANT_NOT_ON_WATER);
			}
		}
		else if (aReason == PlantingReason::PLANTING_NEEDS_GROUND)
		{
			DisplayAdvice(_S("[ADVICE_PLANTING_NEEDS_GROUND]"), MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANTING_NEEDS_GROUND);
		}
		else if (aReason == PlantingReason::PLANTING_NEEDS_SLEEPING)
		{
			DisplayAdvice(_S("[ADVICE_PLANTING_NEED_SLEEPING]"), MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_PLANTING_NEED_SLEEPING);
		}
		else if (aReason == PlantingReason::PLANTING_NOT_HERE &&
			aPlantingSeedType == SeedType::SEED_KERNELPULT && mApp->IsRunMode() &&
			mApp->RunPlantUpgradeCount(SeedType::SEED_KERNELPULT) > 0)
		{
			// @pvz-online: 批 18 玉米投手「Artillery」——通用 NOT_HERE 原本静默（沿用原版习惯），
			// 但这条路径用户要求"提示种不下"（拍板 ④），补上标准「不能种在这里」提示。
			DisplayAdvice(_S("[ADVICE_CANT_PLANT_THERE]"), MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_CANT_PLANT_THERE);
		}

		// 特定情况下，放下原有手持的植物
		if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_PLANT_FROM_GLOVE || mApp->IsWhackAZombieLevel())
		{
			RefreshSeedPacketFromCursor();
			mApp->PlayFoley(FoleyType::FOLEY_DROP);
		}
		// 不可种植的情况至此结束，直接跳转至返回
		return;
	}
	
	/* 以下为植物类型可以种植的情况 */
	// 清除种植相关的提示字幕
	ClearAdvice(AdviceType::ADVICE_PLANTING_NEED_SLEEPING);
	ClearAdvice(AdviceType::ADVICE_CANT_PLANT_THERE);
	ClearAdvice(AdviceType::ADVICE_PLANTING_NEEDS_GROUND);
	ClearAdvice(AdviceType::ADVICE_PLANT_NOT_ON_WATER);
	ClearAdvice(AdviceType::ADVICE_PLANT_NOT_ON_CRATER);
	ClearAdvice(AdviceType::ADVICE_PLANT_NOT_ON_GRAVE);
	ClearAdvice(AdviceType::ADVICE_PLANT_NEED_POT);
	ClearAdvice(AdviceType::ADVICE_PLANT_WRONG_ART_TYPE);
	ClearAdvice(AdviceType::ADVICE_PLANT_ONLY_ON_LILYPAD);
	ClearAdvice(AdviceType::ADVICE_PLANT_ONLY_ON_MAGNETSHROOM);
	ClearAdvice(AdviceType::ADVICE_PLANT_ONLY_ON_FUMESHROOM);
	ClearAdvice(AdviceType::ADVICE_PLANT_ONLY_ON_KERNELPULT);
	ClearAdvice(AdviceType::ADVICE_PLANT_ONLY_ON_SUNFLOWER);
	ClearAdvice(AdviceType::ADVICE_PLANT_ONLY_ON_SPIKEWEED);
	ClearAdvice(AdviceType::ADVICE_PLANT_ONLY_ON_MELONPULT);
	ClearAdvice(AdviceType::ADVICE_PLANT_ONLY_ON_REPEATERS);
	ClearAdvice(AdviceType::ADVICE_PLANT_NOT_PASSED_LINE);
	ClearAdvice(AdviceType::ADVICE_PLANT_GRAVEBUSTERS_ON_GRAVES);
	ClearAdvice(AdviceType::ADVICE_PLANT_LILYPAD_ON_WATER);
	ClearAdvice(AdviceType::ADVICE_PLANT_TANGLEKELP_ON_WATER);
	ClearAdvice(AdviceType::ADVICE_PLANT_SEASHROOM_ON_WATER);
	ClearAdvice(AdviceType::ADVICE_PLANT_POTATOE_MINE_ON_LILY);
	ClearAdvice(AdviceType::ADVICE_SURVIVE_FLAGS);

    const bool createsPlant = mCursorObject->mCursorType == CursorType::CURSOR_TYPE_PLANT_FROM_BANK ||
        mCursorObject->mCursorType == CursorType::CURSOR_TYPE_PLANT_FROM_USABLE_COIN;
    const bool imitaterFromBank = mCursorObject->mCursorType == CURSOR_TYPE_PLANT_FROM_BANK &&
        mCursorObject->mType == SEED_IMITATER;
    const bool imitaterColumn = imitaterFromBank && mApp->RunExtraBuffCount(RUN_BUFF2_IMITATER_COLUMN) > 0;
    bool imitaterRows[MAX_GRID_SIZE_Y] = {};
    int mirrorRow = -1;
    if (createsPlant)
    {
        SeedType admissionSeed = mCursorObject->mType;
        if (admissionSeed == SEED_IMITATER && RunPlantTraits::ImitatedBowling(mApp, mCursorObject->mImitaterType))
            admissionSeed = mCursorObject->mImitaterType;
        if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_PLANT_FROM_BANK &&
            aPlantingSeedType == SeedType::SEED_KERNELPULT && mApp->IsRunMode() &&
            mApp->RunPlantUpgradeCount(SeedType::SEED_KERNELPULT) > 0) admissionSeed = SeedType::SEED_COBCANNON;
        unsigned int plantCount = 1;
        if (imitaterColumn || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_COLUMN)
        {
            for (int row = 0; row < MAX_GRID_SIZE_Y; ++row)
            {
                if (row == aGridY || CanPlantAt(aGridX, row, aPlantingSeedType) != PlantingReason::PLANTING_OK)
                    continue;
                imitaterRows[row] = imitaterColumn;
                ++plantCount;
            }
        }
        else if (mApp->RunMirrorStacks() > 0)
        {
            const SeedType mirrorSeed = admissionSeed == SeedType::SEED_IMITATER ? mCursorObject->mImitaterType : admissionSeed;
            if (MirrorCellIsEmpty(this, aGridX, aGridY + 1, mirrorSeed)) mirrorRow = aGridY + 1;
            else if (MirrorCellIsEmpty(this, aGridX, aGridY - 1, mirrorSeed)) mirrorRow = aGridY - 1;
            if (mirrorRow >= 0) ++plantCount;
        }
        if (!PreparePlantAnimations(admissionSeed, plantCount))
        {
            DisplayAdvice(_S("\u8bf7\u7a0d\u7b49\u7247\u523b\uff0c\u518d\u6b21\u79cd\u690d\u3002"), MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_NONE);
            return;
        }
    }


	// 无免费种植、非传送带关卡的卡槽植物，判断阳光是否充足：充足则扣除阳光，不足则退出
	if (!mApp->mEasyPlantingCheat && mCursorObject->mCursorType == CursorType::CURSOR_TYPE_PLANT_FROM_BANK && !HasConveyorBeltSeedBank())
	{
        const int cost = imitaterFromBank && (imitaterColumn || mApp->RunExtraBuffCount(RUN_BUFF2_IMITATER_FREE) > 0) ?
            GetCurrentPlantCost(SEED_IMITATER, mCursorObject->mImitaterType) :
            GetCurrentPlantCost(aPlantingSeedType, SEED_NONE);
		if (!TakeSunMoney(cost))
		{
			return;
		}
	}

	bool aKernelToCob = false;
	// @pvz-online: 批 18 玉米投手「Artillery」替换点——扣费之后（按玉米投手 100 扣）把种植类型
	// 整换成加农炮：后面的升级杀锚点、杀右邻格、落地 AddPlant 全按加农炮走，等同闯关里已有的
	// 直接种加农炮路径。只换卡槽种植——手套搬运也读游标类型，不能把搬玉米变成种加农炮。
	if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_PLANT_FROM_BANK &&
		aPlantingSeedType == SeedType::SEED_KERNELPULT && mApp->IsRunMode() &&
		mApp->RunPlantUpgradeCount(SeedType::SEED_KERNELPULT) > 0)
	{
		aPlantingSeedType = SeedType::SEED_COBCANNON;
		aKernelToCob = true;
	}
	
	// 升级种植或坚果包扎术等情况时，先将原植物销毁
    // Use the same replacement and support rules for every additional plant in an Imitater column.
    auto prepareTile = [&](int row, bool& aIsAwake, int& aWakeUpCounter)
    {
        PlantsOnLawn aPlantOnLawn;
        GetPlantsOnLawn(aGridX, row, &aPlantOnLawn);
        Plant* aNormalPlant = aPlantOnLawn.mNormalPlant;
        Plant* aPumpkinPlant = aPlantOnLawn.mPumpkinPlant;
        if (!RunPlantTraits::ExplosiveSeaShroomBowling(mApp, aPlantingSeedType) &&
            !RunPlantTraits::RollingBowling(mApp, aPlantingSeedType) && !RunStacking::Enabled(mApp))
        {
            if (aNormalPlant && aNormalPlant->IsUpgradableTo(aPlantingSeedType))
            {
                if (aPlantingSeedType == SeedType::SEED_GLOOMSHROOM)
                {
                    aIsAwake = !aNormalPlant->mIsAsleep;
                    aWakeUpCounter = aNormalPlant->mWakeUpCounter;
                }
                aNormalPlant->Die();
            }
            if ((aPlantingSeedType == SeedType::SEED_WALLNUT || aPlantingSeedType == SeedType::SEED_TALLNUT) && aNormalPlant)
            {
                if (aNormalPlant->mSeedType == aPlantingSeedType)
                {
                    aNormalPlant->Die();
                }
            }
            if (aPlantingSeedType == SeedType::SEED_PUMPKINSHELL && aPumpkinPlant)
            {
                if (aPumpkinPlant->mSeedType == SeedType::SEED_PUMPKINSHELL)
                {
                    aPumpkinPlant->Die();
                }
            }
            if (aPlantingSeedType == SeedType::SEED_COBCANNON && !RunPlantTraits::CompactCob(mApp))
            {
                Plant* aRightPlant = GetTopPlantAt(aGridX + 1, row, PlantPriority::TOPPLANT_ONLY_NORMAL_POSITION);
                if (aRightPlant)
                {
                    aRightPlant->Die();
                }
            }
            if (aPlantingSeedType == SeedType::SEED_CATTAIL)
            {
                if (aPlantOnLawn.mLilypadPlant)
                {
                    aPlantOnLawn.mLilypadPlant->Die();
                }
                if (aNormalPlant)
                {
                    aNormalPlant->Die();
                }
            }
        }
    };
    bool aIsAwake = false;
    int aWakeUpCounter = 0;
    prepareTile(aGridY, aIsAwake, aWakeUpCounter);

	if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_PLANT_FROM_GLOVE)
	{
		mApp->mZenGarden->MovePlant(mPlants.DataArrayTryToGet(mCursorObject->mGlovePlantID), aGridX, aGridY);
	}
	else if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_PLANT_FROM_WHEEL_BARROW)
	{
		mApp->mZenGarden->MouseDownWithFullWheelBarrow(x, y);
	}
	else if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_PLANT_FROM_USABLE_COIN)
	{
		if(TeamPlay::UseSupportCard(mApp,uint32_t(mCursorObject->mCoinID),aGridY,aGridX))return;
		AddPlant(aGridX, aGridY, mCursorObject->mType, mCursorObject->mImitaterType);
		Coin* aCoin = mCoins.DataArrayTryToGet(mCursorObject->mCoinID);
		mCursorObject->mCoinID = CoinID::COINID_NULL;
		aCoin->Die();
	}
	else if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_PLANT_FROM_BANK)
	{
		SeedType aSpawnType = mCursorObject->mType;
		SeedType aSpawnImitater = mCursorObject->mImitaterType;
		// @pvz-online: 批 18 玉米投手「Artillery」——换过加农炮时游标仍指着玉米（模仿者是
		// SEED_IMITATER），落地显式改种加农炮本体；模仿游标也种本体——没有加农炮的模仿版。
		if (aKernelToCob)
		{
			aSpawnType = SeedType::SEED_COBCANNON;
			aSpawnImitater = SeedType::SEED_NONE;
		}
		Plant* aPlant = AddPlant(aGridX, aGridY, aSpawnType, aSpawnImitater);
        if(aPlant&&mApp->GetRunState())TeamPlay::NoteSharedPlant(mApp,int(mCursorObject->mType==SEED_IMITATER&&!mApp->GetRunState()->mTeam.shared.Has(SEED_IMITATER)?mCursorObject->mImitaterType:mCursorObject->mType));
		if (aPlant && aIsAwake)
		{
			aPlant->SetSleeping(false);
		}
		else if (aPlant)
		{
			aPlant->mWakeUpCounter = aWakeUpCounter;
		}

        if (aPlant && imitaterColumn)
        {
            for (int row = 0; row < MAX_GRID_SIZE_Y; ++row)
            {
                if (!imitaterRows[row]) continue;
                bool awake = false;
                int wakeUpCounter = 0;
                prepareTile(row, awake, wakeUpCounter);
                if (Plant* extra = AddPlant(aGridX, row, aSpawnType, aSpawnImitater))
                {
                    if (awake) extra->SetSleeping(false);
                    else extra->mWakeUpCounter = wakeUpCounter;
                }
            }
        }

		mSeedBank->mSeedPackets[mCursorObject->mSeedBankIndex].WasPlanted();

		// @pvz-online: 批 A「排山倒海」（2026-10-09）——种下后在上下相邻空格免费补种同款，
		// 只落 1 株：先试下格、被占/不可种再试上格，都不行就算了。免阳光、不刷 CD、
		// 不递归（本分支只由玩家点击进）。aSpawnType 用换装后的（Artillery 情境复制株
		// 也是加农炮）；睡眠态随主株。
        if (mirrorRow >= 0 && MirrorCellIsEmpty(this, aGridX, mirrorRow, aPlantingSeedType))
        {
            if (Plant* mirror = AddPlant(aGridX, mirrorRow, aSpawnType, aSpawnImitater))
            {
                if (aIsAwake) mirror->SetSleeping(false);
                else mirror->mWakeUpCounter = aWakeUpCounter;
            }
        }
	}
	else
	{
		TOD_ASSERT();
	}
	
	// 柱子关卡中，一列种植
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_COLUMN)
	{
		for (int aRow = 0; aRow < MAX_GRID_SIZE_Y; aRow++)
		{
			if (aRow == aGridY || CanPlantAt(aGridX, aRow, aPlantingSeedType) != PlantingReason::PLANTING_OK)
				continue;

			if (aPlantingSeedType == SeedType::SEED_WALLNUT || aPlantingSeedType == SeedType::SEED_TALLNUT)
			{
				Plant* aNormalPlant = GetTopPlantAt(aGridX, aRow, PlantPriority::TOPPLANT_ONLY_NORMAL_POSITION);
				if (aNormalPlant && aNormalPlant->mSeedType == aPlantingSeedType)
				{
					aNormalPlant->Die();
				}
			}
			if (aPlantingSeedType == SeedType::SEED_PUMPKINSHELL)
			{
				Plant* aPumpkinPlant = GetTopPlantAt(aGridX, aRow, PlantPriority::TOPPLANT_ONLY_PUMPKIN);
				if (aPumpkinPlant && aPumpkinPlant->mSeedType == SeedType::SEED_PUMPKINSHELL)
				{
					aPumpkinPlant->Die();
				}
			}
			AddPlant(aGridX, aRow, mCursorObject->mType, mCursorObject->mImitaterType);
			// @pvz-online: 「Nut Bowling」词条：种坚果出保龄球滚动音效（同保龄球关尾段口径）
			if ((mCursorObject->mType == SeedType::SEED_WALLNUT || mCursorObject->mImitaterType == SeedType::SEED_WALLNUT) &&
				mApp->RunExtraBuffCount(RUN_BUFF2_NUT_BOWLING) > 0)
			{
				mApp->PlaySample(Sexy::SOUND_BOWLING);
			}
		}
	}

	// 设置教程状态相关
	if (mTutorialState == TutorialState::TUTORIAL_LEVEL_1_PLANT_PEASHOOTER)
	{
		SetTutorialState(mPlants.mSize >= 2 ? TutorialState::TUTORIAL_LEVEL_1_COMPLETED : TutorialState::TUTORIAL_LEVEL_1_REFRESH_PEASHOOTER);
	}
	else if (mTutorialState == TutorialState::TUTORIAL_LEVEL_2_PLANT_SUNFLOWER)
	{
		int aSunFlowersCount = CountSunFlowers();
		if (aPlantingSeedType == SeedType::SEED_SUNFLOWER && aSunFlowersCount == 2)
		{
			DisplayAdvice(_S("[ADVICE_MORE_SUNFLOWERS]"), MessageStyle::MESSAGE_STYLE_TUTORIAL_LEVEL2, AdviceType::ADVICE_NONE);
			if (!mSeedBank->mSeedPackets[1].CanPickUp())
			{
				SetTutorialState(TutorialState::TUTORIAL_LEVEL_2_REFRESH_SUNFLOWER);
			}
			else
			{
				SetTutorialState(TutorialState::TUTORIAL_LEVEL_2_PICK_UP_SUNFLOWER);
			}
		}
		else if (aSunFlowersCount >= 3)
		{
			SetTutorialState(TutorialState::TUTORIAL_LEVEL_2_COMPLETED);
		}
		else if (!mSeedBank->mSeedPackets[1].CanPickUp())
		{
			SetTutorialState(TutorialState::TUTORIAL_LEVEL_2_REFRESH_SUNFLOWER);
		}
		else
		{
			SetTutorialState(TutorialState::TUTORIAL_LEVEL_2_PICK_UP_SUNFLOWER);
		}
	}
	else if (mTutorialState == TutorialState::TUTORIAL_MORESUN_PLANT_SUNFLOWER)
	{
		if (CountSunFlowers() >= 3)
		{
			SetTutorialState(TutorialState::TUTORIAL_MORESUN_COMPLETED);
			DisplayAdvice(_S("[ADVICE_PLANT_SUNFLOWER5]"), MessageStyle::MESSAGE_STYLE_TUTORIAL_LATER, AdviceType::ADVICE_PLANT_SUNFLOWER5);
			mTutorialTimer = -1;
		}
		else if (!mSeedBank->mSeedPackets[1].CanPickUp())
		{
			SetTutorialState(TutorialState::TUTORIAL_MORESUN_REFRESH_SUNFLOWER);
		}
		else
		{
			SetTutorialState(TutorialState::TUTORIAL_MORESUN_PICK_UP_SUNFLOWER);
		}
	}

	// 保龄球关卡，播放保龄球滚动的音效
	if (mApp->IsWallnutBowlingLevel())
	{
		mApp->PlaySample(Sexy::SOUND_BOWLING);
	}

	// 重置鼠标
	ClearCursor();
}

//0x410F70
Plant* Board::ToolHitTestHelper(HitResult* theHitResult)
{
	theHitResult->mObjectType = GameObjectType::OBJECT_TYPE_PLANT;
	Plant* aPlant = (Plant*)theHitResult->mObject;
	return (aPlant->mSeedType != SeedType::SEED_GRAVEBUSTER || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN) ? aPlant : nullptr;
}

Plant* Board::ToolHitTest(int theX, int theY)
{
	HitResult aHitResult;
	MouseHitTest(theX, theY, &aHitResult);
	if (aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_PLANT)
	{
		return ToolHitTestHelper(&aHitResult);
	}
	return nullptr;
}

//0x410FA0
void Board::TutorialArrowShow(int theX, int theY)
{
	TutorialArrowRemove();
	TodParticleSystem* aParticle = mApp->AddTodParticle(theX, theY, MakeRenderOrder(RenderLayer::RENDER_LAYER_TOP, 0, 0), ParticleEffect::PARTICLE_SEED_PACKET_PICK);
	mTutorialParticleID = mApp->ParticleGetID(aParticle);
}

//0x411020
void Board::TutorialArrowRemove()
{
	mApp->RemoveParticle(mTutorialParticleID);
	mTutorialParticleID = ParticleSystemID::PARTICLESYSTEMID_NULL;
}

//0x411060
void Board::MouseDownWithTool(int x, int y, int theClickCount, CursorType theCursorType)
{
    if(mApp->TeamProgressionInputBlocked())return;
	if (theClickCount < 0)
	{
		ClearCursor();
		mApp->PlayFoley(FoleyType::FOLEY_DROP);
		return;
	}

	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
	{
		mApp->mZenGarden->MouseDownWithTool(x, y, theCursorType);
		return;
	}
	if (mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM)
	{
		mChallenge->TreeOfWisdomTool(x, y);
		return;
	}

	Plant* aPlant = ToolHitTest(x, y);
    if(aPlant && RunStacking::Enabled(mApp)) aPlant=RunStacking::Top(this,aPlant->mPlantCol,aPlant->mRow);
	if (aPlant == nullptr)
	{
		mApp->PlayFoley(FoleyType::FOLEY_DROP);
	}
	else if (theCursorType == CursorType::CURSOR_TYPE_SHOVEL)
	{
		mApp->PlayFoley(FoleyType::FOLEY_USE_SHOVEL);
		mPlantsShoveled++;
		aPlant->Die();

		if (!RunStacking::Enabled(mApp) && aPlant->mSeedType == SeedType::SEED_CATTAIL && GetTopPlantAt(aPlant->mPlantCol, aPlant->mRow, PlantPriority::TOPPLANT_ONLY_PUMPKIN))
		{
			NewPlant(aPlant->mPlantCol, aPlant->mRow, SeedType::SEED_LILYPAD, SeedType::SEED_NONE);
		}
		if (mTutorialState == TutorialState::TUTORIAL_SHOVEL_DIG || mTutorialState == TutorialState::TUTORIAL_SHOVEL_KEEP_DIGGING)
		{
			SetTutorialState(CountPlantByType(SeedType::SEED_PEASHOOTER) == 0 ? TutorialState::TUTORIAL_SHOVEL_COMPLETED : TutorialState::TUTORIAL_SHOVEL_KEEP_DIGGING);
		}
	}

	ClearCursor();
}

//0x411280
Plant* Board::SpecialPlantHitTest(int x, int y)
{
	Plant* aPlant = nullptr;
	while (IteratePlants(aPlant))
	{
		if (aPlant->mSeedType == SeedType::SEED_PUMPKINSHELL)
		{
			float aMinDist = GetTopPlantAt(aPlant->mPlantCol, aPlant->mRow, PlantPriority::TOPPLANT_ONLY_NORMAL_POSITION) ? 25 : 0;
			float aDistance = Distance2D(x, y, aPlant->mX + 40, aPlant->mY + 40);
			if (aDistance >= aMinDist && aDistance <= 50 && y > aPlant->mY + 25)
			{
				return aPlant;
			}
		}
		else if (Plant::IsFlying(aPlant->mSeedType))
		{
			if (Distance2D(x, y, aPlant->mX + 40, aPlant->mY) < 15)
			{
				return aPlant;
			}
		}
	}
	return nullptr;
}

//0x411470
bool Board::MouseHitTestPlant(int x, int y, HitResult* theHitResult)
{
    if (mCursorObject->mCursorType == CURSOR_TYPE_NORMAL && mApp->mGameScene == SCENE_PLAYING &&
        !mPaused && !mApp->mRunIntroHeld && (mApp->RunExtraBuffCount(RUN_BUFF2_SUNSHROOM_TAP) ||
            mApp->RunExtraBuffCount(RUN_BUFF2_IMITATER_ALL)))
    {
        Plant* plant = GetTopPlantAt(PixelToGridX(x, y), PixelToGridY(x, y), TOPPLANT_ONLY_NORMAL_POSITION);
        if (plant && plant->mSeedType == SEED_SUNSHROOM && plant->IsInPlay() && !plant->mSquished)
        {
            RunImitation::Scope copy(mApp->GetRunState(), SEED_SUNSHROOM, plant->mRunImitationForm);
            if (mApp->RunExtraBuffCount(RUN_BUFF2_SUNSHROOM_TAP))
            {
                theHitResult->mObject = plant;
                theHitResult->mObjectType = OBJECT_TYPE_PLANT;
                return true;
            }
        }
    }
	if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_COBCANNON_TARGET || mCursorObject->mCursorType == CursorType::CURSOR_TYPE_HAMMER)
		return false;

	Plant* aPlant;
	aPlant = SpecialPlantHitTest(x, y);
	if (aPlant)
	{
		theHitResult->mObject = aPlant;
		theHitResult->mObjectType = GameObjectType::OBJECT_TYPE_PLANT;
		return true;
	}

	int aGridX = PixelToGridX(x, y);
	int aGridY = PixelToGridY(x, y);
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
	{
		aPlant = GetTopPlantAt(aGridX, aGridY, PlantPriority::TOPPLANT_ZEN_TOOL_ORDER);
		if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_WATERING_CAN && (!aPlant || !mApp->mZenGarden->PlantCanBeWatered(aPlant)))
		{
			Plant* aTopPlant = GetTopPlantAt(PixelToGridX(x - 30, y - 20), PixelToGridY(x - 30, y - 20), PlantPriority::TOPPLANT_ZEN_TOOL_ORDER);
			if (aTopPlant && mApp->mZenGarden->PlantCanBeWatered(aTopPlant))
			{
				aPlant = aTopPlant;
			}
		}
	}
	else
	{
		aPlant = GetTopPlantAt(aGridX, aGridY, PlantPriority::TOPPLANT_DIGGING_ORDER);
		if (aPlant && (aPlant->mSeedType == SeedType::SEED_LILYPAD || aPlant->mSeedType == SeedType::SEED_FLOWERPOT))
		{
			if (GetTopPlantAt(aGridX, aGridY, PlantPriority::TOPPLANT_ONLY_PUMPKIN))
			{
				return false;
			}
		}
	}

	// 植物不存在，或者手持巧克力但植物不需要巧克力时，返回“否”
	if (aPlant == nullptr)
	{
		return false;
	}
	if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_CHOCOLATE && !mApp->mZenGarden->PlantCanHaveChocolate(aPlant))
	{
		theHitResult->mObject = nullptr;
		theHitResult->mObjectType = GameObjectType::OBJECT_TYPE_NONE;
		return false;
	}

	theHitResult->mObject = aPlant;
	theHitResult->mObjectType = GameObjectType::OBJECT_TYPE_PLANT;
	return true;
}

//0x411730
bool Board::MouseHitTest(int x, int y, HitResult* theHitResult)
{
	if (mBoardFadeOutCounter >= 0 || IsScaryPotterDaveTalking())
	{
		theHitResult->mObject = nullptr;
		theHitResult->mObjectType = GameObjectType::OBJECT_TYPE_NONE;
		return false;
	}

	if (mMenuButton->IsMouseOver() && CanInteractWithBoardButtons())
	{
		theHitResult->mObjectType = GameObjectType::OBJECT_TYPE_MENU_BUTTON;
		return true;
	}
	else if (mStoreButton && mStoreButton->IsMouseOver() && CanInteractWithBoardButtons())
	{
		theHitResult->mObjectType = GameObjectType::OBJECT_TYPE_STORE_BUTTON;
		return true;
	}

	Rect aShovelButtonRect = GetShovelButtonRect();
	if (mSeedBank->MouseHitTest(x, y, theHitResult))
	{
		if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_NORMAL || 
			mCursorObject->mCursorType == CursorType::CURSOR_TYPE_COBCANNON_TARGET || 
			mCursorObject->mCursorType == CursorType::CURSOR_TYPE_HAMMER)
			return true;
	}
	if (mShowShovel && aShovelButtonRect.Contains(x, y) && CanInteractWithBoardButtons())
	{
		theHitResult->mObjectType = GameObjectType::OBJECT_TYPE_SHOVEL;
		return true;
	}

	if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_NORMAL || mCursorObject->mCursorType == CursorType::CURSOR_TYPE_HAMMER)
	{
		Coin* aCoin = nullptr;
		Coin* aTopCoin = nullptr;
		while (IterateCoins(aCoin))
		{
			HitResult aHitResultCoin;
			if (aCoin->MouseHitTest(x, y, &aHitResultCoin))
			{
				aCoin = (Coin*)aHitResultCoin.mObject;
				if (aTopCoin == nullptr || aCoin->mRenderOrder >= aTopCoin->mRenderOrder)
				{
					theHitResult->mObjectType = aHitResultCoin.mObjectType;
					theHitResult->mObject = aCoin;
					aTopCoin = aCoin;
				}
			}
		}
		if (aTopCoin)
		{
			return true;
		}
	}

	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
	{
		bool canClick = false;
		if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_CHOCOLATE && !mApp->mZenGarden->IsStinkyHighOnChocolate())
		{
			canClick = true;
		}
		else if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_NORMAL && mApp->mZenGarden->IsStinkySleeping())
		{
			canClick = true;
		}

		GridItem* aStinky = mApp->mZenGarden->GetStinky();
		if (canClick && aStinky)
		{
			Rect aStinkyRect(aStinky->mPosX - 6, aStinky->mPosY - 10, 84, 90);
			if (aStinkyRect.Contains(x, y))
			{
				theHitResult->mObjectType = GameObjectType::OBJECT_TYPE_STINKY;
				return true;
			}
		}
	}
	if (mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM)
	{
		if (mCursorObject->mCursorType == CursorType::CURSOR_TYPE_TREE_FOOD && mChallenge->TreeOfWisdomHitTest(x, y, theHitResult))
		{
			return true;
		}
	}
	if ((mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN || mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM) && CanInteractWithBoardButtons())
	{
		for (int i = (int)GameObjectType::OBJECT_TYPE_WATERING_CAN; i <= (int)GameObjectType::OBJECT_TYPE_NEXT_GARDEN; i++)
		{
			GameObjectType aTool = (GameObjectType)i;
			if (CanUseGameObject(aTool) && (aTool != GameObjectType::OBJECT_TYPE_TREE_FOOD || mChallenge->TreeOfWisdomCanFeed()))
			{
				Rect aButtonRect = GetShovelButtonRect();
				if (aTool == GameObjectType::OBJECT_TYPE_NEXT_GARDEN)
				{
					aButtonRect.mX = 564;
				}
				else
				{
					GetZenButtonRect(aTool, aButtonRect);
				}

				if (aButtonRect.Contains(x, y))
				{
					theHitResult->mObjectType = (GameObjectType)aTool;
					return true;
				}
			}
		}
	}

	if (MouseHitTestPlant(x, y, theHitResult))
		return true;

	if (mApp->IsScaryPotterLevel() && 
		mCursorObject->mCursorType == CursorType::CURSOR_TYPE_NORMAL &&
		mChallenge->mChallengeState != ChallengeState::STATECHALLENGE_SCARY_POTTER_MALLETING && 
		mApp->mGameScene == GameScenes::SCENE_PLAYING &&
		mApp->GetDialog(Dialogs::DIALOG_GAME_OVER) == nullptr && 
		mApp->GetDialog(Dialogs::DIALOG_CONTINUE) == nullptr)
	{
		GridItem* aScaryPot = GetGridItemAt(GridItemType::GRIDITEM_SCARY_POT, PixelToGridX(x, y), PixelToGridY(x, y));
		if (aScaryPot)
		{
			theHitResult->mObject = aScaryPot;
			theHitResult->mObjectType = GameObjectType::OBJECT_TYPE_SCARY_POT;
			return true;
		}
	}

	if (mApp->IsSlotMachineLevel())
	{
		Rect aSlotMachineHandleRect = mChallenge->SlotMachineGetHandleRect();
		if (aSlotMachineHandleRect.Contains(x, y) && mChallenge->mChallengeState == ChallengeState::STATECHALLENGE_NORMAL && !HasLevelAwardDropped())
		{
			theHitResult->mObjectType = GameObjectType::OBJECT_TYPE_SLOT_MACHINE_HANDLE;
			return true;
		}
	}

	theHitResult->mObject = nullptr;
	theHitResult->mObjectType = GameObjectType::OBJECT_TYPE_NONE;
	return false;
}

//0x411C10
void Board::PickUpTool(GameObjectType theObjectType)
{
	if (mPaused || (mApp->mGameScene != GameScenes::SCENE_PLAYING && !mCutScene->IsInShovelTutorial()))
		return;

	switch (theObjectType)
	{
	case GameObjectType::OBJECT_TYPE_SHOVEL:
		if (mTutorialState == TutorialState::TUTORIAL_SHOVEL_PICKUP)
		{
			SetTutorialState(TutorialState::TUTORIAL_SHOVEL_DIG);
		}
		mCursorObject->mCursorType = CursorType::CURSOR_TYPE_SHOVEL;
		mApp->PlayFoley(FoleyType::FOLEY_SHOVEL);
		break;

	case GameObjectType::OBJECT_TYPE_WATERING_CAN:
		if (mTutorialState == TutorialState::TUTORIAL_ZEN_GARDEN_PICKUP_WATER)
		{
			mTutorialState = TutorialState::TUTORIAL_ZEN_GARDEN_WATER_PLANT;
			DisplayAdvice(_S("[ADVICE_ZEN_GARDEN_WATER_PLANT]"), MessageStyle::MESSAGE_STYLE_ZEN_GARDEN_LONG, AdviceType::ADVICE_NONE);
			TutorialArrowRemove();
		}
		mCursorObject->mCursorType = CursorType::CURSOR_TYPE_WATERING_CAN;
		mApp->PlayFoley(FoleyType::FOLEY_DROP);
		break;

	case GameObjectType::OBJECT_TYPE_FERTILIZER:
		if (mApp->mPlayerInfo->mPurchases[(int)StoreItem::STORE_ITEM_FERTILIZER] > PURCHASE_COUNT_OFFSET)
		{
			mCursorObject->mCursorType = CursorType::CURSOR_TYPE_FERTILIZER;
		}
		else
		{
			mApp->PlaySample(Sexy::SOUND_BUZZER);
		}
		break;

	case GameObjectType::OBJECT_TYPE_BUG_SPRAY:
		if (mApp->mPlayerInfo->mPurchases[(int)StoreItem::STORE_ITEM_BUG_SPRAY] > PURCHASE_COUNT_OFFSET)
		{
			mCursorObject->mCursorType = CursorType::CURSOR_TYPE_BUG_SPRAY;
		}
		else
		{
			mApp->PlaySample(Sexy::SOUND_BUZZER);
		}
		break;

	case GameObjectType::OBJECT_TYPE_PHONOGRAPH:
		mCursorObject->mCursorType = CursorType::CURSOR_TYPE_PHONOGRAPH;
		mApp->PlayFoley(FoleyType::FOLEY_DROP);
		break;

	case GameObjectType::OBJECT_TYPE_CHOCOLATE:
		if (mApp->mPlayerInfo->mPurchases[(int)StoreItem::STORE_ITEM_CHOCOLATE] > PURCHASE_COUNT_OFFSET)
		{
			mCursorObject->mCursorType = CursorType::CURSOR_TYPE_CHOCOLATE;
		}
		else
		{
			mApp->PlaySample(Sexy::SOUND_BUZZER);
		}
		break;

	case GameObjectType::OBJECT_TYPE_GLOVE:
		mCursorObject->mCursorType = CursorType::CURSOR_TYPE_GLOVE;
		mApp->PlayFoley(FoleyType::FOLEY_DROP);
		break;

	case GameObjectType::OBJECT_TYPE_MONEY_SIGN:
		mCursorObject->mCursorType = CursorType::CURSOR_TYPE_MONEY_SIGN;
		mApp->PlayFoley(FoleyType::FOLEY_DROP);
		break;

	case GameObjectType::OBJECT_TYPE_WHEELBARROW:
		mCursorObject->mCursorType = CursorType::CURSOR_TYPE_WHEEELBARROW;
		mApp->PlayFoley(FoleyType::FOLEY_DROP);
		break;

	case GameObjectType::OBJECT_TYPE_TREE_FOOD:
		if (mChallenge->TreeOfWisdomCanFeed())
		{
			if (mApp->mPlayerInfo->mPurchases[(int)StoreItem::STORE_ITEM_TREE_FOOD] > PURCHASE_COUNT_OFFSET)
			{
				mCursorObject->mCursorType = CursorType::CURSOR_TYPE_TREE_FOOD;
			}
			else
			{
				mApp->PlaySample(Sexy::SOUND_BUZZER);
			}
		}
		break;

	default:
		TOD_ASSERT();
		break;
	}

	mCursorObject->mType = SeedType::SEED_NONE;
}

//0x411F20
void Board::MouseDown(int x, int y, int theClickCount)
{
    if(mApp->TeamProgressionInputBlocked())return;
    if (mApp->mOnlineSession && mApp->mOnlineSession->RelayBattleHeld()) { CoopMouseDown(x,y,theClickCount); return; }
    if(AdmissionBoard::MouseDown(this,x,y,theClickCount))return;
    if (NextWaveControl::MouseDown(this, x, y, theClickCount)) return;
    if (DamageStatsView::MouseDown(this, x, y, theClickCount)) return;
    if(CoopMouseDown(x,y,theClickCount))return;
	Widget::MouseDown(x, y, theClickCount);
	mIgnoreMouseUp = !CanInteractWithBoardButtons();
	if (mTimeStopCounter > 0)
		return;

	HitResult aHitResult;
	MouseHitTest(x, y, &aHitResult);
    if (mDeferredPlantSetup.IsWaiting() && aHitResult.mObjectType != GameObjectType::OBJECT_TYPE_MENU_BUTTON) return;
	if (mChallenge->MouseDown(x, y, theClickCount, &aHitResult))
		return;

	if (mMenuButton->IsMouseOver() && CanInteractWithBoardButtons() && theClickCount > 0)
	{
		mApp->PlaySample(Sexy::SOUND_GRAVEBUTTON);
	}
	else if (mStoreButton && mStoreButton->IsMouseOver() && CanInteractWithBoardButtons() && theClickCount > 0)
	{
		if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN || mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM)
		{
			mApp->PlaySample(Sexy::SOUND_TAP);
		}
		else if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND || mApp->mGameMode == GameMode::GAMEMODE_UPSELL)
		{
			mApp->PlaySample(Sexy::SOUND_GRAVEBUTTON);
		}
	}

	if (mApp->mGameScene == GameScenes::SCENE_LEVEL_INTRO && mApp->mSeedChooserScreen)
	{
		mApp->mSeedChooserScreen->CancelLawnView();
	}
	if (mApp->mGameScene == GameScenes::SCENE_ZOMBIES_WON)
	{
		mCutScene->ZombieWonClick();
		return;
	}
	if (mApp->mGameScene == GameScenes::SCENE_LEVEL_INTRO)
	{
		mCutScene->MouseDown(x, y);
	}
	
	if (mApp->mTodCheatKeys && !mApp->IsScaryPotterLevel() && mNextSurvivalStageCounter > 0)
	{
		mNextSurvivalStageCounter = 2;
		for (int i = 0; i < MAX_GRID_SIZE_Y; i++)
		{
			if (mIceTimer[i] > 2)
			{
				mIceTimer[i] = 2;
			}
		}
	}

	CursorType aCursor = mCursorObject->mCursorType;
	if (aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_NONE)
	{
		if (aCursor == CURSOR_TYPE_COBCANNON_TARGET)
		{
			MouseDownCobcannonFire(x, y, theClickCount);
			UpdateCursor();
			return;
		}
	}
	else if (aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_COIN && theClickCount >= 0)
	{
		Coin* aCoin = (Coin*)aHitResult.mObject;
		if (aCoin->mBoard)
		{
			aCoin->MouseDown(x, y, theClickCount);
		}
		UpdateCursor();
		return;
	}

	if (aCursor == CursorType::CURSOR_TYPE_SHOVEL ||
		aCursor == CursorType::CURSOR_TYPE_WATERING_CAN ||
		aCursor == CursorType::CURSOR_TYPE_FERTILIZER ||
		aCursor == CursorType::CURSOR_TYPE_BUG_SPRAY ||
		aCursor == CursorType::CURSOR_TYPE_PHONOGRAPH ||
		aCursor == CursorType::CURSOR_TYPE_CHOCOLATE ||
		aCursor == CursorType::CURSOR_TYPE_GLOVE ||
		aCursor == CursorType::CURSOR_TYPE_MONEY_SIGN ||
		aCursor == CursorType::CURSOR_TYPE_WHEEELBARROW ||
		aCursor == CursorType::CURSOR_TYPE_TREE_FOOD)
	{
		MouseDownWithTool(x, y, theClickCount, aCursor);
	}
	else if (IsPlantInCursor())
	{
		MouseDownWithPlant(x, y, theClickCount);
	}
	else if (aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_SEEDPACKET)
	{
		if (!mPaused)
		{
			((SeedPacket*)aHitResult.mObject)->MouseDown(x, y, theClickCount);
		}
	}
	else if (aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_NEXT_GARDEN)
	{
		if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
		{
			mApp->mZenGarden->GotoNextGarden();
		}
		else if (mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM)
		{
			mChallenge->TreeOfWisdomNextGarden();
		}
		mApp->PlaySample(Sexy::SOUND_TAP);
	}
	else if (aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_SHOVEL ||
		aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_WATERING_CAN ||
		aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_FERTILIZER ||
		aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_BUG_SPRAY ||
		aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_PHONOGRAPH ||
		aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_CHOCOLATE ||
		aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_GLOVE ||
		aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_MONEY_SIGN ||
		aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_WHEELBARROW ||
		aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_TREE_FOOD)
	{
		PickUpTool(aHitResult.mObjectType);
	}
	else if (aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_PLANT)
	{
		((Plant*)aHitResult.mObject)->MouseDown(x, y, theClickCount);
	}

	UpdateCursor();
}

//0x412330
void Board::ClearCursor()
{
    if (mApp && mApp->mEffectSystem && mApp->mEffectSystem->mReanimationHolder)
        mApp->mEffectSystem->mReanimationHolder->mPlantReservation = 4;
	if (mAdvice->mDuration > 0)
	{
		if (mHelpIndex == AdviceType::ADVICE_PLANT_GRAVEBUSTERS_ON_GRAVES ||
			mHelpIndex == AdviceType::ADVICE_PLANT_LILYPAD_ON_WATER ||
			mHelpIndex == AdviceType::ADVICE_PLANT_TANGLEKELP_ON_WATER ||
			mHelpIndex == AdviceType::ADVICE_PLANT_SEASHROOM_ON_WATER ||
			mHelpIndex == AdviceType::ADVICE_PLANT_POTATOE_MINE_ON_LILY ||
			mHelpIndex == AdviceType::ADVICE_PLANT_WRONG_ART_TYPE ||
			mHelpIndex == AdviceType::ADVICE_PLANT_NEED_POT ||
			mHelpIndex == AdviceType::ADVICE_PLANT_NOT_PASSED_LINE ||
			mHelpIndex == AdviceType::ADVICE_PLANT_ONLY_ON_REPEATERS ||
			mHelpIndex == AdviceType::ADVICE_PLANT_ONLY_ON_MELONPULT ||
			mHelpIndex == AdviceType::ADVICE_PLANT_ONLY_ON_SUNFLOWER ||
			mHelpIndex == AdviceType::ADVICE_PLANT_ONLY_ON_SPIKEWEED ||
			mHelpIndex == AdviceType::ADVICE_PLANT_ONLY_ON_KERNELPULT)
		{
			ClearAdvice(mHelpIndex);
		}
	}

	mCursorObject->mType = SeedType::SEED_NONE;
	mCursorObject->mCursorType = CursorType::CURSOR_TYPE_NORMAL;
	mCursorObject->mSeedBankIndex = -1;
	mCursorObject->mCoinID = CoinID::COINID_NULL;
	mCursorObject->mDuplicatorPlantID = PlantID::PLANTID_NULL;
	mCursorObject->mCobCannonPlantID = PlantID::PLANTID_NULL;
	mCursorObject->mGlovePlantID = PlantID::PLANTID_NULL;
	mApp->SetCursor(CURSOR_POINTER);
	mChallenge->ClearCursor();

	if (mTutorialState == TutorialState::TUTORIAL_LEVEL_1_PLANT_PEASHOOTER)
	{
		SetTutorialState(TutorialState::TUTORIAL_LEVEL_1_PICK_UP_PEASHOOTER);
	}
	else if (mTutorialState == TutorialState::TUTORIAL_LEVEL_2_PLANT_SUNFLOWER || mTutorialState == TutorialState::TUTORIAL_LEVEL_2_REFRESH_SUNFLOWER)
	{
		if (!mSeedBank->mSeedPackets[1].CanPickUp())
		{
			SetTutorialState(TutorialState::TUTORIAL_LEVEL_2_REFRESH_SUNFLOWER);
		}
		else
		{
			SetTutorialState(TutorialState::TUTORIAL_LEVEL_2_PICK_UP_SUNFLOWER);
		}
	}
	else if (mTutorialState == TutorialState::TUTORIAL_MORESUN_PLANT_SUNFLOWER || mTutorialState == TutorialState::TUTORIAL_MORESUN_REFRESH_SUNFLOWER)
	{
		if (!mSeedBank->mSeedPackets[1].CanPickUp())
		{
			SetTutorialState(TutorialState::TUTORIAL_MORESUN_REFRESH_SUNFLOWER);
		}
		else
		{
			SetTutorialState(TutorialState::TUTORIAL_MORESUN_PICK_UP_SUNFLOWER);
		}
	}
	else if (mTutorialState == TutorialState::TUTORIAL_SHOVEL_DIG)
	{
		SetTutorialState(TutorialState::TUTORIAL_SHOVEL_PICKUP);
	}
}

//0x412490
bool Board::CanInteractWithBoardButtons()
{
    if(mApp->TeamProgressionInputBlocked())return false;
	if (mPaused || mApp->GetDialogCount() > 0)
		return false;

	if (mCursorObject->mCursorType != CursorType::CURSOR_TYPE_NORMAL && 
		mCursorObject->mCursorType != CursorType::CURSOR_TYPE_HAMMER &&
		mCursorObject->mCursorType != CursorType::CURSOR_TYPE_COBCANNON_TARGET)
		return false;

	if (mChallenge->mChallengeState == ChallengeState::STATECHALLENGE_ZEN_FADING)
		return false;

	return mApp->mGameMode == GameMode::GAMEMODE_UPSELL || mApp->mCrazyDaveState == CrazyDaveState::CRAZY_DAVE_OFF;
}

//0x412540
void Board::MouseUp(int x, int y, int theClickCount)
{
    if(mApp->TeamProgressionInputBlocked())return;
    if (mApp->mOnlineSession && mApp->mOnlineSession->RelayBattleHeld()) { CoopMouseUp(x,y,theClickCount); return; }
    if(AdmissionBoard::MouseUp(this,x,y,theClickCount))return;
    if (NextWaveControl::MouseUp(this, x, y, theClickCount)) return;
    if (DamageStatsView::MouseUp(this, x, y, theClickCount)) return;
    if(CoopMouseUp(x,y,theClickCount))return;
	Widget::MouseUp(x, y, theClickCount);
	if (mIgnoreMouseUp)
	{
		mIgnoreMouseUp = false;
		return;
	}

    if (mDeferredPlantSetup.IsWaiting() && !mMenuButton->IsMouseOver()) return;
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED && mChallenge->MouseUp(x, y) && theClickCount > 0)
		return;

	if (CanInteractWithBoardButtons() && theClickCount > 0)
	{
		if (mMenuButton->IsMouseOver() && !mApp->GetDialog(Dialogs::DIALOG_GAME_OVER) && !mApp->GetDialog(Dialogs::DIALOG_LEVEL_COMPLETE))
		{
			mMenuButton->mIsOver = false;
			mMenuButton->mIsDown = false;
			UpdateCursor();
			ClearCursor();
			if (mTutorialState == TutorialState::TUTORIAL_ZEN_GARDEN_COMPLETED)
			{
				mApp->FinishZenGardenToturial();
			}
			else if (mApp->mGameMode != GAMEMODE_CHALLENGE_ZEN_GARDEN && mApp->mGameMode != GAMEMODE_TREE_OF_WISDOM && mApp->mGameMode != GAMEMODE_UPSELL)
			{
				mApp->PlaySample(Sexy::SOUND_PAUSE);
				mApp->DoNewOptions(false);
			}
			else
			{
				mApp->mBoardResult = BoardResult::BOARDRESULT_QUIT;
				mApp->DoBackToMain();
			}
		}
		else if(mStoreButton && mStoreButton->IsMouseOver())
		{
			if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
			{
				ClearAdviceImmediately();
				mApp->mZenGarden->OpenStore();
			}
			else if (mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM)
			{
				mChallenge->TreeOfWisdomOpenStore();
			}
			else if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND)
			{
				mChallenge->mChallengeState = ChallengeState::STATECHALLENGE_LAST_STAND_ONSLAUGHT;
				mStoreButton->mBtnNoDraw = true;
				mStoreButton->mDisabled = true;
				mZombieCountDown = 10;
				mZombieCountDownStart = 10;
			}
			else if (mApp->mGameMode == GameMode::GAMEMODE_UPSELL)
			{
				if (mApp->mDRM)
				{
					mApp->mDRM->BuyGame();
				}
				mApp->DoBackToMain();
			}
		}
	}
}

void Board::ShowCoinBank(int theDuration)
{
	mCoinBankFadeCount = theDuration;
}

//0x4127A0
void Board::Pause(bool thePause)
{
    if(thePause) { NextWaveControl::Update(this);NextWaveControl::Suspend(this); }
	if (mPaused == thePause)
		return;

	mPaused = thePause;
	if (thePause && mApp->mPlayerInfo->mCoins > 0)
	{
		ShowCoinBank();
	}

	if (!thePause || mApp->mGameScene != GameScenes::SCENE_LEVEL_INTRO)
	{
		mApp->mSoundSystem->GamePause(thePause);
		mApp->mMusic->GameMusicPause(thePause);
	}
}

//0x412850
int Board::GetGraveStonesCount()
{
	int aCount = 0;

	GridItem* aGridItem = nullptr;
	while (IterateGridItems(aGridItem))
	{
		if (aGridItem->mGridItemType == GridItemType::GRIDITEM_GRAVESTONE)
		{
			aCount++;
		}
	}

	return aCount;
}

//0x412890
void Board::PickSpecialGraveStone()
{
	GridItem* aGridItem = nullptr;
	GridItem* aPicks[MAX_GRAVE_STONES];
	int aPickCount = 0;
	while (IterateGridItems(aGridItem))
	{
		if (aGridItem->mGridItemType == GridItemType::GRIDITEM_GRAVESTONE)
		{
			TOD_ASSERT(aPickCount < MAX_GRAVE_STONES);
			aPicks[aPickCount] = aGridItem;
			aPickCount++;
		}
	}

	if (aPickCount > 0)
	{
		((GridItem*)TodPickFromArray((intptr_t*)aPicks, aPickCount))->mGridItemState = GridItemState::GRIDITEM_STATE_GRAVESTONE_SPECIAL;
	}
}

//0x4128F0
void Board::SpawnZombiesFromPool()
{
	if (mIceTrapCounter > 0)
		return;
	
	int aCount, aZombiePoints;
	if (mLevel == 21 || mLevel == 22 || mLevel == 31 || mLevel == 32)
	{
		aCount = 2;
		aZombiePoints = 3;
	}
	else if (mLevel == 23 || mLevel == 24 || mLevel == 25 || mLevel == 33 || mLevel == 34 || mLevel == 35)
	{
		aCount = 3;
		aZombiePoints = 5;
	}
	else
	{
		aCount = 3;
		aZombiePoints = 7;
	}
	
	int aGridArrayCount = 0;
	TodWeightedGridArray aGridArray[MAX_POOL_GRID_SIZE];
	for (int aGridX = 5; aGridX < MAX_GRID_SIZE_X; aGridX++)
	{
		for (int aGridY = 2; aGridY <= 3; aGridY++)
		{
			aGridArray[aGridArrayCount].mX = aGridX;
			aGridArray[aGridArrayCount].mY = aGridY;
			aGridArray[aGridArrayCount].mWeight = 10000;
			aGridArrayCount++;
			TOD_ASSERT(aGridArrayCount <= MAX_POOL_GRID_SIZE);
		}
	}

	if (aGridArrayCount < 0)
	{
		aGridArrayCount = 0;
	}
	for (int i = 0; i < aCount; i++)
	{
		TodWeightedGridArray* aGrid = TodPickFromWeightedGridArray(aGridArray, aGridArrayCount);
		aGrid->mWeight = 0;

		ZombieType aZombieType = PickGraveRisingZombieType();
		mDeferredZombieSpawns.pending.push_back({static_cast<int32_t>(aZombieType), aGrid->mX, aGrid->mY, mCurrentWave, 0});

		aZombiePoints -= GetZombieDefinition(aZombieType).mZombieValue;
		if (aZombiePoints < 1)
		{
			aZombiePoints = 1;
		}
	}
}

//0x412A90
void Board::SetupBungeeDrop(BungeeDropGrid* theBungeeDropGrid)
{
	theBungeeDropGrid->mGridArrayCount = 0;
	for (int aGridX = 4; aGridX < MAX_GRID_SIZE_X; aGridX++)
	{
		for (int aGridY = 0; aGridY <= 4; aGridY++)
		{
			int aCount = theBungeeDropGrid->mGridArrayCount;
			theBungeeDropGrid->mGridArray[aCount].mX = aGridX;
			theBungeeDropGrid->mGridArray[aCount].mY = aGridY;
			theBungeeDropGrid->mGridArray[aCount].mWeight = 10000;
			theBungeeDropGrid->mGridArrayCount++;
			TOD_ASSERT((size_t)theBungeeDropGrid->mGridArrayCount <= LENGTH(theBungeeDropGrid->mGridArray));
		}
	}
}

//0x412B60
bool Board::BungeeDropZombie(BungeeDropGrid* theBungeeDropGrid, ZombieType theZombieType)
{
	// A carrier and its payload must both fit before either is spawned.
	const unsigned int aRequired = theZombieType == ZombieType::ZOMBIE_BOBSLED ? 5U : 2U;
	if (mZombies.mSize >= mZombies.mMaxSize || aRequired >= mZombies.mMaxSize - mZombies.mSize)
		return false;

    if (!mApp->mEffectSystem->mReanimationHolder->mReanimations.DataArrayCanAllocate(
        AnimationAdmission::ZombieGroup(theZombieType,mCurrentWave)+AnimationAdmission::ZombieOne(ZombieType::ZOMBIE_BUNGEE) + mApp->mEffectSystem->mReanimationHolder->mPlantReservation)) return false;

	TodWeightedGridArray* aGrid = TodPickFromWeightedGridArray(theBungeeDropGrid->mGridArray, theBungeeDropGrid->mGridArrayCount);
	aGrid->mWeight = 1;

	Zombie* aBungeeZombie = AddZombie(ZombieType::ZOMBIE_BUNGEE, mCurrentWave);
	if (aBungeeZombie == nullptr) return false;
	Zombie* aZombie = AddZombie(theZombieType, mCurrentWave);
	if (aZombie == nullptr)
	{
		aBungeeZombie->DieNoLoot();
		return false;
	}

	aBungeeZombie->BungeeDropZombie(aZombie, aGrid->mX, aGrid->mY);
    return true;
}

//0x412C30
void Board::SpawnZombiesFromSky()
{
	if (mIceTrapCounter > 0)
		return;

	int aCount, aZombiePoints;
	if (mLevel == 41 || mLevel == 42)
	{
		aCount = 2;
		aZombiePoints = 3;
	}
	else if (mLevel == 43 || mLevel == 44 || mLevel == 45)
	{
		aCount = 3;
		aZombiePoints = 5;
	}
	else
	{
		aCount = 3;
		aZombiePoints = 7;
	}
	
	BungeeDropGrid aBungeeDropGrid;
	SetupBungeeDrop(&aBungeeDropGrid);
	if (aCount > aBungeeDropGrid.mGridArrayCount)
	{
		aCount = aBungeeDropGrid.mGridArrayCount;
	}

	if (aBungeeDropGrid.mGridArrayCount == 0 || aCount <= 0)
		return;

	for (int i = 0; i < aCount; i++)
	{
		ZombieType aZombieType = PickGraveRisingZombieType();
		auto* target = TodPickFromWeightedGridArray(aBungeeDropGrid.mGridArray, aBungeeDropGrid.mGridArrayCount);
		target->mWeight = 1;
		mDeferredZombieSpawns.pending.push_back({static_cast<int32_t>(aZombieType), target->mX, target->mY, mCurrentWave, 1});
		aZombiePoints -= GetZombieDefinition(aZombieType).mZombieValue;
		if (aZombiePoints < 1)
		{
			aZombiePoints = 1;
		}
	}
}

//0x412CE0
void Board::DrainDeferredZombieSpawns()
{
    auto& state = mDeferredZombieSpawns;
    while (state.HasPending())
    {
        const auto& ticket = state.pending[state.next];
        const auto type = static_cast<ZombieType>(ticket.type);
        Zombie* zombie = nullptr;
        if (ticket.kind == 1)
        {
            // Bungee carrier plus payload, and one unused zombie slot kept by AddZombie.
            auto& holder = mApp->mEffectSystem->mReanimationHolder;
            if (!mZombies.DataArrayCanAllocate(3) ||
                !holder->mReanimations.DataArrayCanAllocate(2 + holder->mPlantReservation)) break;
            Zombie* carrier = AddZombie(ZombieType::ZOMBIE_BUNGEE, ticket.wave);
            if (!carrier) break;
            zombie = AddZombie(type, ticket.wave);
            if (!zombie) { carrier->DieNoLoot(); break; }
            carrier->BungeeDropZombie(zombie, ticket.x, ticket.y);
        }
        else
        {
            zombie = ticket.kind == 0 ? AddZombieInRow(type, ticket.y, ticket.wave) : AddZombie(type, ticket.wave);
            if (!zombie) break;
            zombie->RiseFromGrave(ticket.x, ticket.y);
        }
        ++state.next;
    }
    if (state.HasPending()) mRiseFromGraveCounter = 1;
    else { state.Clear(); mRiseFromGraveCounter = 0; }
}

void Board::SpawnZombiesFromGraves()
{
    if (mDeferredZombieSpawns.HasPending()) { DrainDeferredZombieSpawns(); return; }
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_WAR_AND_PEAS || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_WAR_AND_PEAS_2)
		return;

	if (StageHasRoof())
	{
		SpawnZombiesFromSky();
	}
	else if (StageHasPool())
	{
		SpawnZombiesFromPool();
		DrainDeferredZombieSpawns();
		return;
	}
	
//	int aZombiePoints = GetGraveStonesCount();
	GridItem* aGridItem = nullptr;
	while (IterateGridItems(aGridItem))
	{
		if (aGridItem->mGridItemType != GridItemType::GRIDITEM_GRAVESTONE || aGridItem->mGridItemCounter < 100)
		{
			continue;
		}
		if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_GRAVE_DANGER && Rand(mNumWaves) > mCurrentWave)
		{
			continue;
		}
		
		ZombieType aZombieType = PickGraveRisingZombieType();
		mDeferredZombieSpawns.pending.push_back({static_cast<int32_t>(aZombieType), aGridItem->mGridX, aGridItem->mGridY, mCurrentWave, 2});

		/*
		aZombiePoints -= GetZombieDefinition(aZombieType).mZombieValue;
		if (aZombieType < 1)
		{
			aZombiePoints = 1;
		}
		*/
	}

    DrainDeferredZombieSpawns();
}

//0x412E30
int64_t Board::TotalZombiesHealthInWave(int theWaveIndex)
{
	int64_t aTotalHealth = 0;
	Zombie* aZombie = nullptr;
	while (IterateZombies(aZombie))
	{
		if (aZombie->mFromWave == theWaveIndex && !aZombie->mMindControlled && !aZombie->IsDeadOrDying() &&
			aZombie->mZombieType != ZombieType::ZOMBIE_BUNGEE && aZombie->mRelatedZombieID == ZombieID::ZOMBIEID_NULL)
		{
			// Keep body/helmet/flying at full weight and shield at 20%, truncating
            // once per zombie. Widen before addition; never round the running sum to float.
            const int64_t aWholeHealth = static_cast<int64_t>(aZombie->mBodyHealth) +
                aZombie->mHelmHealth + aZombie->mFlyingHealth;
            aTotalHealth += (aWholeHealth * 5 + aZombie->mShieldHealth) / 5;
		}
	}
	return aTotalHealth;
}

//0x412EE0
namespace {
bool BasicRunBossAlive(Board& board)
{
    Zombie* zombie = nullptr;
    while (board.IterateZombies(zombie))
        if (zombie->mZombieType == ZOMBIE_NORMAL && board.IsRunBossZombie(zombie) &&
            !zombie->mMindControlled && !zombie->IsDeadOrDying()) return true;
    return false;
}

bool IsBasicBossMinion(ZombieType type)
{
    return type == ZOMBIE_NORMAL || type == ZOMBIE_TRAFFIC_CONE || type == ZOMBIE_PAIL;
}

void SetBasicBossMinionSpeed(Zombie& zombie)
{
    zombie.mBossMode = Zombie::BASIC_BOSS_MINION_MARKER;
    zombie.mVelX *= 2.0f;
    zombie.UpdateAnimSpeed();
}
}

void Board::SpawnZombieWave()
{
    if(mWaveSpawnRetry.wave!=mCurrentWave) {
        if (IsFlagWave(mCurrentWave) && !SpawnRunBoss()) return;
        const bool basicBossWave = mApp->IsRunMode() && BasicRunBossAlive(*this);
        if (!basicBossWave) mChallenge->SpawnZombieWave();
        mWaveSpawnRetry = {mCurrentWave, 0, basicBossWave ? WaveSpawnRetryState::BASIC_BOSS_WAVE : 0};
    }
	const bool basicBossWave = mWaveSpawnRetry.part == WaveSpawnRetryState::BASIC_BOSS_WAVE;
	if (mApp->IsBungeeBlitzLevel() && !basicBossWave)
	{
		BungeeDropGrid aBungeeDropGrid;
		SetupBungeeDrop(&aBungeeDropGrid);
		for (int& i = mWaveSpawnRetry.index; i < MAX_ZOMBIES_IN_WAVE; i++)
		{
			ZombieType aZombieType = mZombiesInWave[mCurrentWave][i];
			if (aZombieType == ZombieType::ZOMBIE_INVALID)
				break;

			if (aZombieType == ZombieType::ZOMBIE_BUNGEE || aZombieType == ZombieType::ZOMBIE_ZAMBONI)
			{
				if (!AddZombie(aZombieType, mCurrentWave)) return;
			}
			else
			{
				if (!BungeeDropZombie(&aBungeeDropGrid, aZombieType)) return;
			}
		}
	}
	else
	{
		TOD_ASSERT(mCurrentWave >= 0 && mCurrentWave < MAX_ZOMBIE_WAVES && mCurrentWave < mNumWaves);
		for (int& i = mWaveSpawnRetry.index; i < MAX_ZOMBIES_IN_WAVE; i++)
		{
			ZombieType aZombieType = mZombiesInWave[mCurrentWave][i];
			if (aZombieType == ZombieType::ZOMBIE_INVALID)
				break;

            if (basicBossWave)
            {
                constexpr ZombieType basicTypes[] = {ZOMBIE_NORMAL, ZOMBIE_TRAFFIC_CONE, ZOMBIE_PAIL};
                if (!IsBasicBossMinion(aZombieType)) aZombieType = basicTypes[i % 3];
                int row = PickRowForNewZombie(aZombieType);
                if (mPlantRow[row] == PlantRowType::PLANTROW_POOL)
                {
                    do { row = (row + 1) % MAX_GRID_SIZE_Y; }
                    while (!RowCanHaveZombies(row) || mPlantRow[row] == PlantRowType::PLANTROW_POOL);
                }
                auto* minion = AddZombieInRow(aZombieType, row, mCurrentWave);
                if (!minion) return;
                minion->mBodyMaxHealth = minion->mBodyHealth = RunMath::ScaleHealth(minion->mBodyHealth, 8, 1);
                minion->mHelmMaxHealth = minion->mHelmHealth = RunMath::ScaleHealth(minion->mHelmHealth, 8, 1);
                SetBasicBossMinionSpeed(*minion);
                continue;
            }

			if (aZombieType == ZombieType::ZOMBIE_BOBSLED && (mWaveSpawnRetry.part>0 || !CanAddBobSled()))
			{
				for (int& part = mWaveSpawnRetry.part; part < MAX_ZOMBIE_FOLLOWERS; part++)
				{
					if (!AddZombie(ZombieType::ZOMBIE_NORMAL, mCurrentWave)) return;  // 生成 4 只普通僵尸以代替雪橇僵尸小队
				}
				mWaveSpawnRetry.part=0;
			}
			else
			{
				if (!AddZombie(aZombieType, mCurrentWave)) return;
			}
		}
	}

	if (!basicBossWave && mCurrentWave == mNumWaves - 1 && !mApp->IsContinuousChallenge())
	{
		mRiseFromGraveCounter = 210;
	}
	if (IsFlagWave(mCurrentWave))
	{
		mFlagRaiseCounter = FLAG_RAISE_TIME;
		// @pvz-online: 关底巨型 boss 随旗波出场（MOD_BUILD 39 批，2026-10-11 用户定案
		// 「出在第一旗=第一次大波」）；只在末关/场景 3 末关（档 2，2026-10-16 用户令）的
		// 第一次旗波真正刷出，其余旗波/关卡由 SpawnRunBoss 内部自判早退（含
		// mRunBossZombieID 只刷一次守卫）。
	}
	mWaveSpawnRetry={};
	mCurrentWave++;
	mTotalSpawnedWaves++;
}

//0x4130D0
void Board::UpdateGameObjects()
{
	Plant* aPlant = nullptr;
	while (IteratePlants(aPlant))
	{
		aPlant->Update();
	}

	{
		FrostArmorBatch::Scope aFrostPass(this);
		Zombie* aZombie = nullptr;
		while (IterateZombies(aZombie))
		{
			aZombie->Update();
			aFrostPass.AfterUpdate(aZombie);
		}
	}

	Projectile* aProjectile = nullptr;
	while (IterateProjectiles(aProjectile))
	{
		aProjectile->Update();
	}

	Coin* aCoin = nullptr;
	while (IterateCoins(aCoin))
	{
		aCoin->Update();
	}

	LawnMower* aLawnMower = nullptr;
	while (IterateLawnMowers(aLawnMower))
	{
		aLawnMower->Update();
	}

	mCursorPreview->Update();
	mCursorObject->Update();

	for (int i = 0; i < mSeedBank->mNumPackets; i++)
	{
		mSeedBank->mSeedPackets[i].Update();
	}
    RunSpeciesRuntime::Drain(this);
}

//0x413220
void Board::StopAllZombieSounds()
{
	Zombie* aZombie = nullptr;
	while (IterateZombies(aZombie))
	{
		aZombie->StopZombieSound();
	}
}

//0x413260
// GOTY @Patoke: 0x415BD0
int Board::GetSurvivalFlagsCompleted()
{
	int aWavesPerFlag = GetNumWavesPerFlag();
	int aFlagsCompleted = mChallenge->mSurvivalStage * GetNumWavesPerSurvivalStage() / aWavesPerFlag;
	int aCurrentWave = mCurrentWave;
	if (IsFlagWave(aCurrentWave - 1) && mBoardFadeOutCounter < 0 && !mNextSurvivalStageCounter)
	{
		aCurrentWave -= 1;
	}
	return aCurrentWave / aWavesPerFlag + aFlagsCompleted;
}

//0x413320
void Board::SurvivalSaveScore()
{
	if (!mApp->IsSurvivalMode())
		return;

	int aFlagsCompleted = GetSurvivalFlagsCompleted();
	int& aFlagsRecord = mApp->mPlayerInfo->mChallengeRecords[mApp->GetCurrentChallengeIndex()];
	if (aFlagsCompleted > aFlagsRecord)
	{
		aFlagsRecord = aFlagsCompleted;
		mApp->WriteCurrentUserConfig();
	}
}

//0x413390
void Board::PuzzleSaveStreak()
{
	if (!mApp->IsEndlessIZombie(mApp->mGameMode) && !mApp->IsEndlessScaryPotter(mApp->mGameMode))
		return;

	int aStreak = mChallenge->mSurvivalStage + 1;
	int& aRecord = mApp->mPlayerInfo->mChallengeRecords[mApp->GetCurrentChallengeIndex()];
	if (aStreak > aRecord)
	{
		aRecord = aStreak;
		mApp->WriteCurrentUserConfig();
	}
}

// @pvz-online: 关底巨型 boss（MOD_BUILD 38，2026-10-10 用户定案；MOD_BUILD 39 批改版，
// 2026-10-11 用户定案）——闯关最后一关的**第一次大波（旗波）**时在第一席棋盘刷一只
// 巨型 boss：红眼巨人、橄榄球、冰车随机出一只，慢慢走过全场当关底。2026-10-16 用户令
// 升级高级选项三档（mBossFlag 0/1/2）：0 关、1 仅末关、2 末关+场景 3 末关（完整第 15/
// 普通第 6 关；2026-10-20 起快速第 3 关）——两处同一套血量/体尺口径，各关只刷一次。可调值都在这一处：
//   体尺 2.0（视觉×2；碰撞矩形不随之放大，同原版迷你僵尸口径——小僵尸也没缩矩形）；
//   血量 = 原血量 × 一号位乘数 × 关卡基数 × 各类型因子，其中关卡基数（难度千分比）在
//   ZombieInitialize 的闯关插桩段已经乘过，这里只补一号位乘数与类型因子；橄榄球连头盔
//   同乘（mHelmHealth/mHelmMaxHealth 一起，头盔血线三档判定跟着走）；
//   免疫口径（2026-10-17：三种关底 boss 免硬控，软控时间减半）的判定全走
//   IsRunBossZombie（按本 ID 认人）；免疫点收口在 CanBeChilled/CanBeFrozen
//   （三种 boss 均受减速，不受冰冻/黄油/定身——见该两函数）/ApplyButter/
//   StartMindControlled/AnimateChewSound（魅惑菇副效果）/SwitchLanes/
//   BlowAwayFliers（狂风，Plant.cpp）/磁力菇扫描（Plant.cpp）/SquishAllInSquare
//   （地刺王一击清掉）；砸击破耐砸在 UpdateZombieGargantuar；橄榄球 boss 破阵=
//   「极速啃食」在 Zombie::EatPlant（每口 200）。
// 随机出一只 = 本 ID 只认一只（双 ID 不必）；每关只刷一次（mRunBossZombieID 在
// InitLevel 重置）；mFromWave=旗波号（该波成员：入场 +40px、该波不提前加速）。
// 漏怪按普通传递口径接力（末席漏它照旧全队败）；海草抓不到它——生成行恒为非水行。
static const float	kRunBossScale = 2.0f;
static int RunBossHpPermille(ZombieType type)
{
	if (type == ZombieType::ZOMBIE_REDEYE_GARGANTUAR || type == ZombieType::ZOMBIE_NORMAL) return 2000;
	if (type == ZombieType::ZOMBIE_FOOTBALL) return 4500;
	if (type == ZombieType::ZOMBIE_ZAMBONI) return 7500;
	return 1000;
}

bool Board::SpawnRunBoss()
{
	RunState* aRun = mApp->GetRunState();
	if (aRun == nullptr || IsRunBossFinale()) return true;
	int aBossTier = aRun->IsEndless() ? (aRun->IsEndlessBossLevel()?1:0) : aRun->GiantBossTier();	// 消费端钳（2026-10-16 起三档）
	if (aBossTier <= 0) return true;
	if (aRun->IsEndless() && !aRun->IsEndlessBossLevel()) return true;		// 无尽档没有关底
	// 末关（档 1/2 都出）或场景 3 末关（仅档 2；2026-10-20 起快速第 3 关同样出场）。
	bool aFinalLevel = aRun->GetPlayingLevelIndex() + 1 >= RunState::LevelCountForMode(aRun->mMode);
	bool aScene3Final = aBossTier >= 2
		&& aRun->GetPlayingLevelIndex() + 1 == RunState::LevelsPerScene(aRun->mMode) * 3;
	if (!aFinalLevel && !aScene3Final && !aRun->IsEndlessBossLevel()) return true;
	if (mRunBossZombieID != ZombieID::ZOMBIEID_NULL) return true;	// 一关一只（旗波钩子每旗都会来问）
	// 仅一号位：联机恒出在 1 号位玩家的棋盘（2026-10-12 用户令由「房主棋盘」改为
	// 「一号位棋盘」——换位后房主可能不在 1 号位，boss 固定跟席位 1 走，不跟房主；
	// 单机恒有）。1 号位空席（人离房释放了）时本关不刷。
	if (mApp->IsOnlineGame() && mApp->mOnlineSession->GetLocalSeat() != NetProto::SEAT_HOST) return true;

    if(!mZombies.DataArrayCanAllocate(2) || !CanAllocateZombieAnimations(ZombieType::ZOMBIE_NORMAL,mCurrentWave)) return false;
	int aRows[MAX_GRID_SIZE_Y];
	int aRowCount = 0;
	for (int i = 0; i < MAX_GRID_SIZE_Y; i++)
	{
		if (RowCanHaveZombies(i) && mPlantRow[i] != PlantRowType::PLANTROW_POOL)
		{
			aRows[aRowCount++] = i;
		}
	}
	if (aRowCount == 0) return true;

	static const ZombieType bossTypes[] = {
		ZombieType::ZOMBIE_REDEYE_GARGANTUAR, ZombieType::ZOMBIE_FOOTBALL, ZombieType::ZOMBIE_NORMAL, ZombieType::ZOMBIE_ZAMBONI
	};
	MTRand bossRandom((unsigned)aRun->GetLevelSeed()^0x424f5353u);
    int typeIndex=aRun->IsNewEndless()?(int)bossRandom.Next((unsigned long)(StageHasRoof()?3:4)):Rand(4);
    int rowIndex=aRun->IsNewEndless()?(int)bossRandom.Next((unsigned long)aRowCount):Rand(aRowCount);
    ZombieType aBossType = bossTypes[typeIndex];
    Zombie* aBoss = [&]() { RunSpeciesRules::SpawnScope context(aBossType == ZOMBIE_NORMAL ? RunSpeciesRules::SpawnKind::BASIC_RUN_BOSS : RunSpeciesRules::SpawnKind::RUN_BOSS); return AddZombieInRow(aBossType, aRows[rowIndex], mCurrentWave); }();
	if (aBoss == nullptr) return false;

	aBoss->mScaleZombie = kRunBossScale;
	aBoss->mBossMode = Zombie::RUN_BOSS_MARKER;
	int aMult = mApp->OnlineSeatMultiplier() * RunBossHpPermille(aBossType);
	aBoss->mBodyHealth = RunMath::ScaleHealth(aBoss->mBodyHealth, aMult, 1000);
	aBoss->mBodyMaxHealth = aBoss->mBodyHealth;
	if (aBossType == ZombieType::ZOMBIE_FOOTBALL || aBossType == ZombieType::ZOMBIE_NORMAL)
	{
		aBoss->mHelmHealth = RunMath::ScaleHealth(aBoss->mHelmHealth, mApp->OnlineSeatMultiplier() * RunBossHpPermille(ZOMBIE_FOOTBALL), 1000);
		aBoss->mHelmMaxHealth = aBoss->mHelmHealth;
	}
	aBoss->UpdateAnimSpeed();
	mRunBossZombieID = ZombieGetID(aBoss);
    return true;
}

bool Board::IsRunBossZombie(Zombie* theZombie)
{
	// @pvz-online: a board can receive more than one boss; a single spawn ID cannot identify all of them.
	return theZombie != nullptr &&
		((theZombie->mBossMode == Zombie::RUN_BOSS_MARKER &&
		  (theZombie->mZombieType == ZombieType::ZOMBIE_NORMAL || theZombie->mZombieType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR || theZombie->mZombieType == ZombieType::ZOMBIE_FOOTBALL ||
		   theZombie->mZombieType == ZombieType::ZOMBIE_ZAMBONI)) ||
		 (mRunBossZombieID != ZombieID::ZOMBIEID_NULL && mRunBossZombieID == ZombieGetID(theZombie)));
}

// @pvz-online: 发阳光（MOD_BUILD 38，2026-10-10 用户定案）——点自己的阳光银行，把一档
// 阳光定向发给环上下一个上座席位的队友（**环绕**：末席发首位；漏怪链不环绕是"末席即
// 败"的规则下限，发阳光人人都能发）。档位/税/冷却常量在文件顶部。
// 单机/单人房点不出；钱不够或冷却中点击穿透（不吞，银行本来无点击行为）。
bool Board::TrySendSunGift(uint8_t theTargetSeat)
{
    if (!mApp->IsOnlineGame() || !mApp->IsRunMode() || !mApp->mOnlineSession) return false;
    // @pvz-online: a successful relay write is not a delivery receipt; share the idempotent gift path.
    if (!mApp->mCoopPlay) mApp->mCoopPlay=std::make_unique<CoopPlay>(mApp);
    const bool sent=mApp->mCoopPlay->GiveSun(theTargetSeat);
    PushCustomBanner(mApp->mCoopPlay->notice.c_str());
    return sent;
}

// @pvz-online: G 键交互（2026-10-10 用户改版）：按一下 G 进选择态，1-6 直选队友席位
// 定向发一档阳光；G/ESC 或 5 秒无操作退出。选择态吞掉 1-6（含血量键 1/2——观察态同款
// 优先级，见 KeyDown 挂钩顺序），其余键不吞。
bool Board::HandleSunGiftKey(KeyCode theKey)
{
	// 观看中不发阳光（2026-10-25 排查）：选择态面板被观看层盖住，看不见的点击会白扣阳光
	if (mWatchKeyHeld) return false;
	if (!mApp->IsOnlineGame() || !mApp->IsRunMode()) return false;
	if (mApp->mOnlineSession == nullptr) return false;
	bool aSelecting = mSunGiftSelectFrames > 0;

	if (theKey == 'G')
	{
		if (aSelecting)
		{
			mSunGiftSelectFrames = 0;
			PushCustomBanner(ModText::Tr("已取消发阳光", "Sun gift cancelled"));
			return true;
		}
		mSunGiftSelectFrames = kSunGiftSelectFrames;
		PushCustomBanner(ModText::Tr("发阳光：按 1-6 选队友（100，到账 90）", "Sun gift: press 1-6 to pick a teammate"));
		return true;
	}

	if (!aSelecting) return false;
	if (theKey == KEYCODE_ESCAPE)
	{
		mSunGiftSelectFrames = 0;
		return true;
	}
	if (theKey >= '1' && theKey <= '6')
	{
		uint8_t aSeat = (uint8_t)(theKey - '0');
		if (aSeat == mApp->mOnlineSession->GetLocalSeat())
		{
			PushCustomBanner(ModText::Tr("请选择其他队友", "Choose another teammate"));
			return true;
		}
		if (!mApp->mOnlineSession->IsSeatOccupied(aSeat))
		{
			PushCustomBanner(ModText::Tr("换一位在线队友", "Choose an online teammate"));
			return true;
		}
		TrySendSunGift(aSeat);
		mSunGiftSelectFrames = 0;	// 成败都退出选择态（冷却/钱不足的横幅已给原因）
		return true;
	}
	return false;	// 其他键不吞、选择态继续（超时自动退）
}

void Board::GiveSunGift(int theAmount, uint8_t theFromSeat)
{
	mSunMoney = int(std::clamp<int64_t>(int64_t(mSunMoney)+theAmount,0,mApp->IsRunMode()?INT_MAX:9990));
    if(theAmount>0 && mApp->mCoopPlay)mApp->mCoopPlay->SunReceived();
	// @pvz-online: 收方横幅带发送者名字（2026-10-13 用户令「显示 XXX 送你阳光」）；
	// 席位名口径同聊天/掉线横幅，空名兜底 P<席位>。
	std::string aNameUtf8;
	if (mApp->mOnlineSession != nullptr) aNameUtf8 = mApp->mOnlineSession->GetSeatName(theFromSeat);
	if (aNameUtf8.empty()) aNameUtf8 = "P" + std::to_string((unsigned)theFromSeat);
	PushCustomBanner((aNameUtf8 + ModText::Tr("送你阳光", " sent you sun")).c_str());
	// 天降演出：三枚面额币从天上落到场上（50+25+15 的视觉示意，落地自动飞向计数器）。
	// mVisualOnly 让它们收集时不二次入账、也不算进「在途阳光」种植预算——金额以横幅为准。
	int aBaseX = RandRangeInt(100, 529);
	Coin* aCoin = AddCoin(aBaseX, 60, CoinType::COIN_LARGESUN, CoinMotion::COIN_MOTION_FROM_SKY);
	if (aCoin != nullptr) aCoin->mVisualOnly = true;
	aCoin = AddCoin(aBaseX + 45, 60, CoinType::COIN_SUN, CoinMotion::COIN_MOTION_FROM_SKY);
	if (aCoin != nullptr) aCoin->mVisualOnly = true;
	aCoin = AddCoin(aBaseX + 90, 60, CoinType::COIN_SMALLSUN, CoinMotion::COIN_MOTION_FROM_SKY);
	if (aCoin != nullptr) aCoin->mVisualOnly = true;
}

// @pvz-online: 漏怪传递——僵尸走到房子前，联机局里这只怪不算"漏"，交给队友棋盘继续走。
// 传成了它就从这边消失（DieNoLoot，同 IZombie 漏怪的先例），返回 true 让调用处别判负；
// 单机、队友掉线、末席（没有下一席位）这几种情况都返回 false，调用处照原样判负。
bool Board::TryRelayEscapedZombie(Zombie* theZombie)
{
	if (!mApp->IsOnlineGame()) return false;

	NetProto::MsgEscapedZombie aMsg;
	aMsg.mRow = (uint8_t)theZombie->mRow;
	aMsg.mZombieType = (uint16_t)theZombie->mZombieType;
	aMsg.mFlags = IsRunBossZombie(theZombie) ? NetProto::ESCAPED_FLAG_RUN_BOSS :
        theZombie->mBossMode == Zombie::BASIC_BOSS_MINION_MARKER ? NetProto::ESCAPED_FLAG_BASIC_BOSS_MINION : 0;
	aMsg.mBodyHealth = theZombie->mBodyHealth;
	aMsg.mHelmHealth = theZombie->mHelmHealth;
	aMsg.mShieldHealth = theZombie->mShieldHealth;
	aMsg.mFlyingHealth = theZombie->mFlyingHealth;
	aMsg.mBodyMaxHealth = theZombie->mBodyMaxHealth;
	aMsg.mHelmMaxHealth = theZombie->mHelmMaxHealth;
	aMsg.mShieldMaxHealth = theZombie->mShieldMaxHealth;
	aMsg.mFlyingMaxHealth = theZombie->mFlyingMaxHealth;
    RunSpeciesRuntime::ExportRelay(theZombie,aMsg);

	// 发不出去（末席没有下一席位，或者队友刚好断了、socket 坏了）就当没传成：
	// 宁可这边判负，也不能让这只怪凭空消失——那等于把惩罚取消了。
	if (!mApp->mOnlineSession->SendEscapedZombie(aMsg)) return false;

	theZombie->DieNoLoot();
	return true;
}

// @pvz-online: 末位推车的"整局一次性"记账：车被消耗（触发或被压）时 LawnMower 调进来，
// 记进 RunState、随检查点持久，用过的行跨关不再补。只有联机闯关的末位棋盘上有车；
// 联机原版战役的车是每关重置的（不记账），单机压根没车。
void Board::NoteMowerConsumed(int theRow)
{
	if (!mApp->IsOnlineGame() || !mApp->IsRunMode()) return;

	mApp->GetRunState()->mMowerUsedRows |= (1u << theRow);
	TodLog("[run] the mower on row %d is spent - no more this run", theRow);
}

// @pvz-online: 漏怪传递的接收侧。位置、速度、外观都按本机规则重新生成（同类型的怪从右侧
// 正常走进来），只覆写四个当前血量——那是这只怪身上唯一由对面玩家打出来的东西。
// 血量上限、入场动画这些不用传：本机重新初始化时就按类型定好了。
Zombie* Board::AddRelayedZombie(int theRow, ZombieType theZombieType, int theBodyHealth, int theHelmHealth, int theShieldHealth, int theFlyingHealth,
    uint8_t theFlags, int theBodyMaxHealth, int theHelmMaxHealth, int theShieldMaxHealth, int theFlyingMaxHealth, int theSrcSeat)
{
	// 行号和类型是网络来的（对面包长已经校验过，但内容没有）：行号越界会直接写穿
	// mPlantRow / mGridSquareType，类型越界会在初始化里撞到没有分支的 switch。
	if (theRow < 0 || theRow >= MAX_GRID_SIZE_Y) return nullptr;
	if (theZombieType < 0 || theZombieType >= ZombieType::NUM_ZOMBIE_TYPES) return nullptr;
	// 已经没血的怪就是已经死了的怪，别把尸体摆上来（摆上来 UpdatePlaying 的血量断言也会炸）。
	if (theBodyHealth <= 0) return nullptr;
	if (theFlags & ~NetProto::ESCAPED_ZOMBIE_FLAGS) return nullptr;
	const bool aRunBoss = (theFlags & NetProto::ESCAPED_FLAG_RUN_BOSS) != 0;
	const bool basicMinion = (theFlags & NetProto::ESCAPED_FLAG_BASIC_BOSS_MINION) != 0;
    if (basicMinion && (aRunBoss || !IsBasicBossMinion(theZombieType))) return nullptr;
    if (aRunBoss && theZombieType != ZombieType::ZOMBIE_NORMAL && theZombieType != ZombieType::ZOMBIE_REDEYE_GARGANTUAR && theZombieType != ZombieType::ZOMBIE_FOOTBALL &&
		theZombieType != ZombieType::ZOMBIE_ZAMBONI) return nullptr;

	Zombie* aZombie = [&]() { RunSpeciesRules::SpawnScope context(aRunBoss && theZombieType == ZOMBIE_NORMAL ? RunSpeciesRules::SpawnKind::BASIC_RUN_BOSS : RunSpeciesRules::SpawnKind::RELAY); return AddZombieInRow(theZombieType, theRow, mCurrentWave); }();
	if (aZombie == nullptr) return nullptr;		// 场上满了（AddZombieInRow 里那声 "Too many zombies!!"）

	MarkRelayedZombie(aZombie);
    if (basicMinion) SetBasicBossMinionSpeed(*aZombie);
	NoteRelayedZombie(theSrcSeat, theRow);	// 来源横幅记账（同源同行短窗合并，见 RelayBatchNotice）
	aZombie->mBodyHealth = theBodyHealth;
	aZombie->mHelmHealth = theHelmHealth;
	aZombie->mShieldHealth = theShieldHealth;
	aZombie->mFlyingHealth = theFlyingHealth;
	// @pvz-online: do not infer source maximum HP from the receiving seat's freshly initialized zombie.
	aZombie->mBodyMaxHealth = std::max(theBodyHealth, theBodyMaxHealth > 0 ? theBodyMaxHealth : aZombie->mBodyMaxHealth);
	if (theHelmMaxHealth > 0) aZombie->mHelmMaxHealth = std::max(theHelmHealth, theHelmMaxHealth);
	if (theShieldMaxHealth > 0) aZombie->mShieldMaxHealth = std::max(theShieldHealth, theShieldMaxHealth);
	if (theFlyingMaxHealth > 0) aZombie->mFlyingMaxHealth = std::max(theFlyingHealth, theFlyingMaxHealth);
	if (aRunBoss)
	{
		aZombie->mBossMode = Zombie::RUN_BOSS_MARKER;
		aZombie->mScaleZombie = kRunBossScale;
		aZombie->UpdateAnimSpeed();
	}

	// 对面丢掉的那部分要跟着丢：本机是刚初始化的新怪，帽子/铁门/报纸都还在身上。
	// 走游戏自己的掉装备函数、带上"不留尸体"标志——状态对了，粒子音效那些不重放。
	// （只剩多少血那种"半残"不用管：伤害值已经覆写，下一击时游戏自己会接上。）
	const unsigned int aQuietFlags = 1 << (int)DamageFlags::DAMAGE_DOESNT_LEAVE_BODY;
	if (aZombie->mHelmHealth == 0) aZombie->DropHelm(aQuietFlags);
	if (aZombie->mShieldHealth == 0) aZombie->DropShield(aQuietFlags);

    aZombie->RefreshPlantHat();
	return aZombie;
}

//0x413400
void Board::ZombiesWon(Zombie* theZombie, bool theFromPeer)
{
    // A speculative observer lawn has no authority to end the real match.
    if(ObserverIsolation::Active()){if(theZombie)theZombie->DieNoLoot();return;}

	if (mApp->mGameScene == GameScenes::SCENE_ZOMBIES_WON)
		return;

	// @pvz-online: theFromPeer = 队友那边先丢的草坪，这条是"照着演一遍"的命令。下面两件事
	// 都要绕开：不许把 GAME_OVER 再回发一遍（回声），也不用问"手上还有没有队友可传"——
	// 全队败是既成事实，两台机器演的是同一件事（见 LawnApp::UpdateOnlineEnd）。
	if (!theFromPeer)
	{
		// @pvz-online: 联机局里的漏怪一律先走传递（见 Zombie::CheckForBoardEdge），
		// 传不成才落到这儿——那只有末席。万一别处绕过传递直接调进来，手上还有队友可传
		// 也不能认输：认了就是把队友也一起判了。
		if (mApp->IsOnlineGame() && mApp->mOnlineSession->GetRelayTargetSeat() != NetProto::SEAT_UNSET)
			return;

		// @pvz-online: 闯关（R4）输一关记一笔失败（进检查点，首版只存不用）。
		// mBoardResult 已经是 LOST 说明这一败记过账了，不再重复。
		if (mApp->IsRunMode() && mApp->mBoardResult != BoardResult::BOARDRESULT_LOST)
		{
			mApp->RunNoteFailure();
		}

		// @pvz-online: 到了这儿就是全队败——最后一名席位漏怪，没有下一家可传。输的不是
		// "谁漏谁出局"，是所有人，所以先把话告诉队友（他们收到也跟着把这一局演完，
		// 演完只有主机点得动重开，见 LawnApp::RetryOnlineLevel），本机再照原版把"房子被吃"演完。
		// mBoardResult 已经输了就不用再报一遍。
		if (mApp->IsOnlineGame() && mApp->mBoardResult != BoardResult::BOARDRESULT_LOST)
		{
			mApp->mOnlineSession->SendGameOver(NetProto::GAMEOVER_ZOMBIES_WON);
		}
	}

	ClearAdvice(AdviceType::ADVICE_NONE);
	mApp->mBoardResult = BoardResult::BOARDRESULT_LOST;

	Zombie* aZombie = nullptr;
	while (IterateZombies(aZombie))
	{
		if (aZombie == theZombie)
			continue;

		if (aZombie->GetZombieRect().mX < -50 || 
			aZombie->mZombiePhase == ZombiePhase::PHASE_RISING_FROM_GRAVE || 
			aZombie->mZombiePhase == ZombiePhase::PHASE_DANCER_RISING)
		{
			if ((aZombie->mZombieType == ZombieType::ZOMBIE_GARGANTUAR || aZombie->mZombieType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR) && 
				aZombie->IsDeadOrDying() && aZombie->mPosX < 140)
			{
				aZombie->DieNoLoot();
			}
		}
	}
	SurvivalSaveScore();

	SexyString aGameOverMsg;
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZOMBIQUARIUM)
	{
		aGameOverMsg = _S("[ZOMBIQUARIUM_DEATH_MESSAGE]");
	}
	else if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND)
	{
		SexyString aFlagStr = mApp->Pluralize(GetSurvivalFlagsCompleted(), _S("[ONE_FLAG]"), _S("[COUNT_FLAGS]"));
		aGameOverMsg = TodReplaceString(_S("[LAST_STAND_DEATH_MESSAGE]"), _S("{FLAGS}"), aFlagStr);
	}
	else if (mApp->IsEndlessIZombie(mApp->mGameMode) || mApp->IsEndlessScaryPotter(mApp->mGameMode))
	{
		aGameOverMsg = TodReplaceNumberString(_S("[ENDLESS_PUZZLE_DEATH_MESSAGE]"), _S("{STREAK}"), mChallenge->mSurvivalStage);
	}
	else if (mApp->IsIZombieLevel())
	{
		aGameOverMsg = _S("[I_ZOMBIE_DEATH_MESSAGE]");
	}
	else
	{
		mApp->mGameScene = GameScenes::SCENE_ZOMBIES_WON;
		if (theZombie)  // 原版此处没有对 theZombie 进行空指针判断，但加上判断后便允许绕过僵尸而直接调用游戏失败
		{
			theZombie->WalkIntoHouse();
		}

		ClearAdvice(AdviceType::ADVICE_NONE);
		mCutScene->StartZombiesWon();
		FreezeEffectsForCutscene(true);
		TutorialArrowRemove();
		UpdateCursor();
		return;
	}

	GameOverDialog* aGameOverDialog = new GameOverDialog(aGameOverMsg, true);
	mApp->AddDialog(Dialogs::DIALOG_GAME_OVER, aGameOverDialog);

	mApp->mMusic->StopAllMusic();
	StopAllZombieSounds();
	mApp->PlaySample(Sexy::SOUND_LOSEMUSIC);

	ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_ZOMBIES_WON, true);
	Reanimation* aReanim = mApp->AddReanimation(-BOARD_OFFSET, 0, MakeRenderOrder(RenderLayer::RENDER_LAYER_SCREEN_FADE, 0, 0), ReanimationType::REANIM_ZOMBIES_WON);
	if (aReanim)
	{
    	aReanim->mLoopType = ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD;
    	aReanim->GetTrackInstanceByName("fullscreen")->mTrackColor = Color::Black;
    	aReanim->SetFramesForLayer("anim_screen");
	}
}

//0x4138D0
bool Board::IsFinalScaryPotterStage()
{
	if (!mApp->IsScaryPotterLevel())
		return false;

	if (mApp->IsAdventureMode())
	{
		return mChallenge->mSurvivalStage == 2;
	}
	
	return !mApp->IsEndlessScaryPotter(mApp->mGameMode);
}

//0x413920
bool Board::IsFinalSurvivalStage()
{
	if (!mApp->IsSurvivalMode())
		return false;

	int aFlags = GetNumWavesPerSurvivalStage() * (mChallenge->mSurvivalStage + 1) / GetNumWavesPerFlag();
	if (mApp->IsSurvivalNormal(mApp->mGameMode))
	{
		return aFlags >= 5;
	}
	if (mApp->IsSurvivalHard(mApp->mGameMode))
	{
		return aFlags >= 10;
	}

	return false;
}

bool Board::IsLastStandFinalStage()
{
	return mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND && mChallenge->mSurvivalStage == LAST_STAND_FLAGS - 1;
}

//0x4139E0
bool Board::IsSurvivalStageWithRepick()
{
	return mApp->IsSurvivalMode() && !IsFinalSurvivalStage();
}

//0x413A10
bool Board::IsLastStandStageWithRepick()
{
	return mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND && !IsLastStandFinalStage();
}

//0x413A40
bool Board::HasLevelAwardDropped()
{
	return mLevelAwardSpawned || mNextSurvivalStageCounter > 0 || mBoardFadeOutCounter >= 0;
}

// @pvz-online: 联机里"本席位清完、全队还没清完"的等待窗（2026-10-03 用户定案）。
// 清空 ≠ 本关结束：这个窗口里草坪要保持完全正常运转——天上照落阳光、产阳光植物照产、
// 队友漏过来的怪照常打（掉头照走、会呻吟、掉币），直到所有席位都完成才由
// LawnApp::UpdateOnlineEnd 统一收摊。实现 = 几处把 mLevelAwardSpawned 当"本关已结束"
// 的消费点在 HasLevelAwardDropped() 上再叠一句「且不在等待窗」：UpdateSunSpawning、
// Plant::UpdateProductionPlant、Zombie 三处（掉头即死/呻吟/掉币）。
// mLevelAwardSpawned 本身照旧置位——它是"我清完了"的上报口径（SendLevelDone 取它），
// 别动；刷怪门（UpdateZombieSpawning）也刻意不叠：等队友的窗口里波次逻辑不许复活。
// 多席位局不用特判：IsPeerLevelDone() 本身就是"其他上座席位全报清完"。
bool Board::OnlineWaitingForTeam()
{
	return mApp->IsOnlineGame() && mLevelAwardSpawned
		&& mApp->mOnlineSession != nullptr && mApp->mOnlineSession->HasOtherSeats()
		&& !mApp->mOnlineSession->IsPeerLevelDone();
}

//0x413A70
void Board::UpdateSunSpawning()
{
	if ((StageIsNight() && !mApp->RunSkySunAtNight()) ||
		(HasLevelAwardDropped() && !OnlineWaitingForTeam()) ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_RAINING_SEEDS || 
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ICE || 
		mApp->mGameMode == GameMode::GAMEMODE_UPSELL ||
		mApp->mGameMode == GameMode::GAMEMODE_INTRO || 
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZOMBIQUARIUM || 
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN ||
		mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM || 
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND || 
		mApp->IsIZombieLevel() ||
		mApp->IsScaryPotterLevel() || 
		mApp->IsSquirrelLevel() || 
		HasConveyorBeltSeedBank() || 
		mTutorialState == TutorialState::TUTORIAL_SLOT_MACHINE_PULL)
		return;

	if (mTutorialState == TutorialState::TUTORIAL_LEVEL_1_PICK_UP_PEASHOOTER || mTutorialState == TutorialState::TUTORIAL_LEVEL_1_PLANT_PEASHOOTER)
	{
		if (mPlants.mSize == 0)
		{
			return;
		}
	}

	// @pvz-online: 夜晚先建草坪后拿「天降」时计时仍为0；旧档也可能已减成负数。
	// 非正值都视为到期，避免0减成-1后永远错过掉落，并让旧档自动恢复。
	if (mSunCountDown > 0)
		mSunCountDown--;
	if (mSunCountDown > 0)
		return;

	mNumSunsFallen++;
	// @pvz-online: 「天降」间隔减半；旧档多层仍只生效一次，保留原来的掉落速率。
	mSunCountDown = (int)((std::min(SUN_COUNTDOWN_MAX, SUN_COUNTDOWN + mNumSunsFallen * 10) + Rand(SUN_COUNTDOWN_RANGE)) * mApp->RunSkySunIntervalMul() + 0.5f);
	CoinType aSunType = mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_SUNNY_DAY ? CoinType::COIN_LARGESUN : CoinType::COIN_SUN;
	AddCoin(RandRangeInt(100, 649), 60, aSunType, CoinMotion::COIN_MOTION_FROM_SKY);
}

//0x413C00
void Board::NextWaveComing()
{
	if (mCurrentWave + 1 == mNumWaves)
	{
		if (!IsSurvivalStageWithRepick() && mApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_LAST_STAND && !mApp->IsContinuousChallenge())
		{
			mApp->AddReanimation(0, 30, MakeRenderOrder(RenderLayer::RENDER_LAYER_ABOVE_UI, 0, 0), ReanimationType::REANIM_FINAL_WAVE);
			mFinalWaveSoundCounter = 60;
		}
	}

	if (mCurrentWave == 0)
	{
		mApp->PlaySample(Sexy::SOUND_AWOOGA);
	}
	else if ((mApp->IsWhackAZombieLevel() && mCurrentWave == mNumWaves - 1) || IsFlagWave(mCurrentWave))
	{
		mApp->PlaySample(Sexy::SOUND_SIREN);
	}
}

//0x413D00
bool Board::IsRunBossFinale() const
{
    const auto* run = mApp->GetRunState();
    return mApp->IsRunMode() && mLevel == 50 && run && run->IsBossFinale();
}

bool Board::RunBossSummonsAtCapacity()
{
    if (!IsRunBossFinale() || mNumWaves <= 0) return false;
    int planned = 0;
    for (auto type : mZombiesInWave[mFinaleWave]) {
        if (type == ZOMBIE_INVALID) break;
        if (type != ZOMBIE_FLAG && type != ZOMBIE_BUNGEE) ++planned;
    }

    const int limit = std::max(6, planned * 2);
    if (mZombies.mSize < limit) return false;
    int active = 0;
    Zombie* zombie = nullptr;
    while (IterateZombies(zombie)) {
        if (zombie->mZombieType != ZOMBIE_BOSS &&
            !zombie->IsDeadOrDying() && !zombie->mMindControlled && ++active >= limit)
            return true;
    }
    return false;
}

void Board::DiscardRunBossSummonBatch()
{
    mFinaleSummonCredit = 0;
    mFinaleSummonTicks = 0;
}

void Board::QueueRunBossSummons(ZombieType type)
{
    if (!IsRunBossFinale()) return;
    // The original summon counts toward the same budget.
    mFinaleSummonTicks = mFinaleTicks;
    mFinaleSummonCredit = std::max<int64_t>(0, mFinaleSummonCredit - static_cast<int64_t>(std::max(1, GetZombieDefinition(type).mZombieValue)) *
        std::max(400, 2800 * RunState::TempoPermilleFor(mApp->GetRunState()->mTempo) / 1000) * 100);
}

void Board::UpdateRunBossFinale()
{
    if (mApp->mGameScene != SCENE_PLAYING || mApp->mRunIntroHeld || HasLevelAwardDropped() ||
        mApp->mBoardResult == BOARDRESULT_LOST) return;
    const auto* run = mApp->GetRunState();
    auto* session = mApp->mOnlineSession;
    if (session && !session->IsActive()) session = nullptr;
    if (session) {
        if (!session->IsConnected() || session->InWatchRoom()) return;
        session->TickBossFinale();
    }
    auto* boss = GetBossZombie();
    if (!mFinaleSpawned && !boss) {
        const int maximum = session ? session->FinaleMaximum() : run->FinaleHealth();
        if (!maximum || !CanAllocateZombieAnimations(ZOMBIE_BOSS, 0)) return;
        boss = AddZombieInRow(ZOMBIE_BOSS, 2, 0);
        if (!boss) return;
        boss->mBodyHealth = boss->mBodyMaxHealth = maximum;
    }
    bool victory = false;
    if (boss) {
        mFinaleSpawned = true;
        if (session && session->FinaleMaximum()) {
            boss->mBodyMaxHealth = session->FinaleMaximum();
            const int remaining = std::max(1, static_cast<int>(session->FinaleRemaining()));
            if (boss->mBodyHealth > remaining)
                boss->TakeBodyDamageImpl(boss->mBodyHealth - remaining, 1u << DAMAGE_DOESNT_CAUSE_FLASH, true);
            victory = session->FinaleRemaining() == 0;
        } else if (!session) {
            const int maximum = run->FinaleHealth();
            if (boss->mBodyHealth > 1 && boss->mBodyMaxHealth > 0 && boss->mBodyMaxHealth != maximum) {
                boss->mBodyHealth = static_cast<int>(static_cast<int64_t>(boss->mBodyHealth) * maximum / boss->mBodyMaxHealth);
                boss->mBodyMaxHealth = maximum;
            }
            victory = boss->mBodyHealth == 1;
        }
        if (victory && !boss->IsDeadOrDying())
            boss->PlayDeathAnim(0U);
    } else if (mFinaleSpawned && (!session || (session->FinaleMaximum() && session->FinaleRemaining() == 0))) {
        mLevelAwardSpawned = true;
        mApp->mBoardResult = BOARDRESULT_WON;
        FadeOutLevel();
        return;
    }
    if (!boss || victory || boss->IsDeadOrDying() || mNumWaves <= 0) return;

    ++mFinaleTicks;
    if (RunBossSummonsAtCapacity()) {
        DiscardRunBossSummonBatch();
        return;
    }
    // Use the previous level's generated wave density, with no second seat multiplier.
    const int tempo = std::max(400, 2800 * RunState::TempoPermilleFor(run->mTempo) / 1000);
    int pressure = 0;
    for (int i = 0; i < MAX_ZOMBIES_IN_WAVE && mZombiesInWave[mFinaleWave][i] != ZOMBIE_INVALID; ++i)
        pressure += std::max(1, GetZombieDefinition(mZombiesInWave[mFinaleWave][i]).mZombieValue);
    const int intensity = boss->mBodyHealth > boss->mBodyMaxHealth / 2 ? 60 : 80;
    mFinaleSummonCredit = std::min(mFinaleSummonCredit + pressure * intensity, static_cast<int64_t>(pressure) * tempo * 100);
    if (mFinaleSummonDelay > 0) --mFinaleSummonDelay;
    if (!mFinaleSummonTicks || mFinaleTicks - mFinaleSummonTicks > 500 || mFinaleSummonDelay > 0)
        return;
    if (mFinaleWaveSlot >= MAX_ZOMBIES_IN_WAVE || mZombiesInWave[mFinaleWave][mFinaleWaveSlot] == ZOMBIE_INVALID) {
        mFinaleWave = (mFinaleWave + 1) % mNumWaves;
        mFinaleWaveSlot = 0;
    }
    auto type = mZombiesInWave[mFinaleWave][mFinaleWaveSlot];
    if (type == ZOMBIE_INVALID || type == ZOMBIE_FLAG || type == ZOMBIE_BUNGEE) {
        ++mFinaleWaveSlot;
        return;
    }
    const int64_t cost = static_cast<int64_t>(std::max(1, GetZombieDefinition(type).mZombieValue)) * tempo * 100;
    if (mFinaleSummonCredit < cost || RunBossSummonsAtCapacity() ||
        !CanAllocateZombieAnimations(type, 0)) return;
    if (AddZombieInRow(type, PickRowForNewZombie(type), 0)) {
        mFinaleSummonCredit -= cost;
        ++mFinaleWaveSlot;
        mFinaleSummonDelay = 25;
    }
}

void Board::UpdateZombieSpawning()
{
    if (IsRunBossFinale()) {
        UpdateRunBossFinale();
        return;
    }
	if (mApp->mGameMode == GameMode::GAMEMODE_UPSELL || mApp->mGameMode == GameMode::GAMEMODE_INTRO)
		return;

	if (mFinalWaveSoundCounter > 0)
	{
		mFinalWaveSoundCounter--;
		if (mFinalWaveSoundCounter == 0)
		{
			mApp->PlaySample(Sexy::SOUND_FINALWAVE);
		}
	}

	if (mTutorialState == TutorialState::TUTORIAL_LEVEL_1_PICK_UP_PEASHOOTER || 
		mTutorialState == TutorialState::TUTORIAL_LEVEL_1_PLANT_PEASHOOTER ||
		mTutorialState == TutorialState::TUTORIAL_LEVEL_1_REFRESH_PEASHOOTER || 
		mTutorialState == TutorialState::TUTORIAL_SLOT_MACHINE_PULL)
		return;

	if (HasLevelAwardDropped())
		return;

	if (mRiseFromGraveCounter > 0)
	{
		mRiseFromGraveCounter--;
		if (mRiseFromGraveCounter == 0)
		{
			SpawnZombiesFromGraves();
		}
	}

	// A manual request enters the same wave spawn and post-spawn bookkeeping as the timer.
    if (NextWaveControl::TakeRequest(this))
    {
        if(IsFlagWave(mCurrentWave) && mApp->mMusic)mApp->mMusic->StartBurst();
        mHugeWaveCountDown=0;
        ClearAdvice(AdviceType::ADVICE_HUGE_WAVE);
        NextWaveComing();
        mZombieCountDown=1;
    }

    if (mHugeWaveCountDown > 0)
	{
		mHugeWaveCountDown--;
		if (mHugeWaveCountDown == 0)
		{
			ClearAdvice(AdviceType::ADVICE_HUGE_WAVE);
			NextWaveComing();
			mZombieCountDown = 1;
		}
		else
		{
			if (mHugeWaveCountDown == 725)
			{
				mApp->PlaySample(Sexy::SOUND_HUGE_WAVE);
			}
			else
			{
				if (mApp->mMusic->mCurMusicTune == MusicTune::MUSIC_TUNE_DAY_GRASSWALK || 
					mApp->mMusic->mCurMusicTune == MusicTune::MUSIC_TUNE_POOL_WATERYGRAVES || 
					mApp->mMusic->mCurMusicTune == MusicTune::MUSIC_TUNE_FOG_RIGORMORMIST ||
					mApp->mMusic->mCurMusicTune == MusicTune::MUSIC_TUNE_ROOF_GRAZETHEROOF)
				{
					if (mHugeWaveCountDown == 400)
					{
						mApp->mMusic->StartBurst();
					}
				}
				else if (mApp->mMusic->mCurMusicTune == MusicTune::MUSIC_TUNE_NIGHT_MOONGRAINS)
				{
					if (mHugeWaveCountDown == 700)
					{
						mApp->mMusic->StartBurst();
					}
				}
				return;
			}
		}
	}

	if (mChallenge->UpdateZombieSpawning())
		return;

	if (mCurrentWave == mNumWaves)
	{
		if (IsFinalSurvivalStage())
		{
			return;
		}
		if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND)
		{
			return;
		}
		if (!mApp->IsSurvivalMode() && !mApp->IsContinuousChallenge())
		{
			return;
		}
	}

	mZombieCountDown--;
	if (mCurrentWave == mNumWaves && mApp->IsSurvivalMode())
	{
		if (mZombieCountDown == 0)
		{
			FadeOutLevel();
		}
		return;
	}

	if (mZombieCountDown > 200 && mZombieCountDownStart - mZombieCountDown > 400 && TotalZombiesHealthInWave(mCurrentWave - 1) <= mWaveHealth.next)
	{
		mZombieCountDown = 200;
	}
	if (mZombieCountDown == 5)
	{
		if (IsFlagWave(mCurrentWave))
		{
			ClearAdviceImmediately();
			DisplayAdviceAgain(_S("[ADVICE_HUGE_WAVE]"), MessageStyle::MESSAGE_STYLE_HUGE_WAVE, AdviceType::ADVICE_HUGE_WAVE);
			mHugeWaveCountDown = 750;
			return;
		}
		NextWaveComing();
	}
	if (mZombieCountDown == 0)
	{
        const int aWaveBefore=mCurrentWave;
        SpawnZombieWave();
        if(mCurrentWave==aWaveBefore) {mZombieCountDown=1;return;}
		mWaveHealth.start = TotalZombiesHealthInWave(mCurrentWave - 1);

		if (mCurrentWave == mNumWaves && mApp->IsSurvivalMode())
		{
			mWaveHealth.next = 0;
			mZombieCountDown = ZOMBIE_COUNTDOWN_BEFORE_REPICK + 1;
		}
		else if (IsFlagWave(mCurrentWave) && (mApp->IsWallnutBowlingLevel() || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND))
		{
			mWaveHealth.next = 0;
			mZombieCountDown = ZOMBIE_COUNTDOWN_BEFORE_FLAG;
		}
		else
		{
			mWaveHealth.next = static_cast<int64_t>(static_cast<double>(RandRangeFloat(0.5f, 0.65f)) * mWaveHealth.start);
			if (mApp->IsLittleTroubleLevel() || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_COLUMN || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND)
			{
				mZombieCountDown = 750;
			}
			else
			{
				mZombieCountDown = ZOMBIE_COUNTDOWN + Rand(ZOMBIE_COUNTDOWN_RANGE);
				// @pvz-online: 高级选项·节奏档（批 C，MOD_BUILD 35）：乘在默认波间隔上
				// （快 ×0.6 / 慢 ×1.6），下限 400 帧——别让快档把波距压没了。只在闯关局
				// 生效；抢跑/旗前的特殊倒计时（上面各分支）不参与缩放，闯关局走不到。
				if (mApp->IsRunMode() && mApp->GetRunState() != nullptr)
				{
					mZombieCountDown = mZombieCountDown * RunState::TempoPermilleFor(mApp->GetRunState()->mTempo) / 1000;
					if (mZombieCountDown < 400) mZombieCountDown = 400;
				}
			}
		}
		SyncLegacyWaveHealth();
		mZombieCountDownStart = mZombieCountDown;
	}
}

//0x414100
void Board::UpdateIce()
{
	for (int aRow = 0; aRow < MAX_GRID_SIZE_Y; aRow++)
	{
		if (mIceTimer[aRow])
		{
			mIceTimer[aRow]--;
			TodParticleSystem* aParticleIce = mApp->ParticleTryToGet(mIceParticleID[aRow]);
			if (mIceTimer[aRow] == 0)
			{
				mIceMinX[aRow] = BOARD_ICE_START;
				if (aParticleIce)
				{
					aParticleIce->ParticleSystemDie();
				}
			}
			else
			{
				float aPosX = mIceMinX[aRow];
				float aPosY = GridToPixelY(8, aRow);
				if (aParticleIce)
				{
					aParticleIce->SystemMove(aPosX, aPosY);
				}
				else
				{
					int aRenderPosition = MakeRenderOrder(RenderLayer::RENDER_LAYER_GROUND, aRow, 3);
					aParticleIce = mApp->AddTodParticle(aPosX, aPosY, aRenderPosition, ParticleEffect::PARTICLE_ICE_SPARKLE);
					mIceParticleID[aRow] = mApp->ParticleGetID(aParticleIce);
				}
			}

			int anAlpha = ClampInt(mIceTimer[aRow] / 10, 0, 255);
			// Missing sparkles must not stop the ice gameplay timer or crash on expiry.
			if (aParticleIce) aParticleIce->OverrideColor(nullptr, Color(255, 255, 255, anAlpha));
		}
	}
}

//0x414270
void Board::UpdateProgressMeter()
{
	if (mApp->IsFinalBossLevel() || IsRunBossFinale())
	{
		Zombie* aBoss = GetBossZombie();
		if (aBoss && !aBoss->IsDeadOrDying())
		{
			mProgressMeterWidth = aBoss->mBodyMaxHealth > 0
				? static_cast<int>(static_cast<int64_t>(150) * (aBoss->mBodyMaxHealth - aBoss->mBodyHealth) / aBoss->mBodyMaxHealth) : 0;
		}
		else
		{
			mProgressMeterWidth = 150;
		}
	}
	else if (mCurrentWave != 0)
	{
		// 更新旗帜升起倒计时
		if (mFlagRaiseCounter > 0)
			mFlagRaiseCounter--;

		int aTotalWidth = 150;  // 可用于平均分配给每一小波的进度条总长度
		int aNumWavesPerFlag = GetNumWavesPerFlag();  // 本关卡中每相邻两个旗帜波之前的小波数量
		bool aHasFlags = ProgressMeterHasFlags();  // 进度条标注旗帜时，旗帜波占用更长的进度条
		if (aHasFlags)
		{
			aTotalWidth -= 12 * mNumWaves / aNumWavesPerFlag;  // 从每个旗帜波分割出 12 单位的长度
		}

		int aWaveLength = aTotalWidth / (mNumWaves - 1);  // 每一小波占用的进度条长度
		int aCurrentWaveLength = (mCurrentWave - 1) * aTotalWidth / (mNumWaves - 1);  // 当前波开始时的进度条长度
		int aNextWaveLength = mCurrentWave * aTotalWidth / (mNumWaves - 1);  // 下一波开始时的进度条长度
		if (aHasFlags)
		{
			int anExtraLength = mCurrentWave / aNumWavesPerFlag * 12;  // 归还已刷新的旗帜波分割的长度
			aCurrentWaveLength += anExtraLength;
			aNextWaveLength += anExtraLength;
		}

		// 根据倒计时初步计算当前波已经过的比例
		float aFraction = (mZombieCountDownStart - mZombieCountDown) / (float)mZombieCountDownStart;
		if (mWaveHealth.next != -1)
		{
			// 取得本波僵尸的当前血量
			int64_t aHealthCurrent = TotalZombiesHealthInWave(mCurrentWave - 1);
			// 取得（本波开始时的僵尸总血量 - 下一波刷新时的僵尸总血量），即：本波刷新需要对僵尸造成的伤害
			int64_t aDamageTarget = mWaveHealth.start - mWaveHealth.next;  //开始时的血量 - 刷新时的血量
			if (aDamageTarget < 1)
			{
				aDamageTarget = 1;  // 需要的伤害至少为 1
			}
			// 再次以刷新血量计算一次当前波已经过的比例
			// 血量比例 = [目标伤害 - (当前血量 - 刷新血量)] / 目标伤害 = (目标伤害 - 仍需造成的伤害) / 目标伤害 = 当前伤害 / 目标伤害
			float aHealthFraction = (aDamageTarget - aHealthCurrent + mWaveHealth.next) / (float)aDamageTarget;
			// 最终比例取上述二者的较大值
			aFraction = std::max(aHealthFraction, aFraction);
		}

		// 计算当前应当的进度条长度，并将长度的范围限定在 [1, 150] 之间
		int aLength = ClampInt(aCurrentWaveLength + FloatRoundToInt((aNextWaveLength - aCurrentWaveLength) * aFraction), 1, 150);
		// 取得当前实际与理论的进度条长度之差
		int aDelta = aLength - mProgressMeterWidth;
		// 当差值不超过一波的长度时，每 20cs 调整一次长度；否则，每 5cs 调整一次长度
		if ((aDelta > aWaveLength && (mMainCounter % 5 == 0)) || (aDelta > 0 && (mMainCounter % 20 == 0)))
		{
			mProgressMeterWidth++;
		}
	}
}

//0x4144E0
void Board::UpdateTutorial()
{
	if (mTutorialTimer > 0)
		mTutorialTimer--;

	if (mTutorialState == TutorialState::TUTORIAL_LEVEL_1_PICK_UP_PEASHOOTER && mTutorialTimer == 0)
	{
		DisplayAdvice(_S("[ADVICE_CLICK_PEASHOOTER]"), MessageStyle::MESSAGE_STYLE_TUTORIAL_LEVEL1_STAY, AdviceType::ADVICE_NONE);
		TutorialArrowShow(mSeedBank->mX + mSeedBank->mSeedPackets[1].mX, mSeedBank->mY + mSeedBank->mSeedPackets[1].mY);
		mTutorialTimer = -1;
	}
	else if (mTutorialState == TutorialState::TUTORIAL_LEVEL_2_PICK_UP_SUNFLOWER || 
		mTutorialState == TutorialState::TUTORIAL_LEVEL_2_PLANT_SUNFLOWER ||
		mTutorialState == TutorialState::TUTORIAL_LEVEL_2_REFRESH_SUNFLOWER)
	{
		if (mTutorialTimer == 0)
		{
			DisplayAdvice(_S("[ADVICE_PLANT_SUNFLOWER2]"), MessageStyle::MESSAGE_STYLE_TUTORIAL_LEVEL2, AdviceType::ADVICE_NONE);
			mTutorialTimer = -1;
		}
		else if (mZombieCountDown == 750 && mCurrentWave == 0)
		{
			DisplayAdvice(_S("[ADVICE_PLANT_SUNFLOWER3]"), MessageStyle::MESSAGE_STYLE_TUTORIAL_LEVEL2, AdviceType::ADVICE_NONE);
		}
	}
	else if (mTutorialState == TutorialState::TUTORIAL_MORESUN_PICK_UP_SUNFLOWER || 
		mTutorialState == TutorialState::TUTORIAL_MORESUN_PLANT_SUNFLOWER ||
		mTutorialState == TutorialState::TUTORIAL_MORESUN_REFRESH_SUNFLOWER)
	{
		if (mTutorialTimer == 0)
		{
			DisplayAdvice(_S("[ADVICE_PLANT_SUNFLOWER5]"), MessageStyle::MESSAGE_STYLE_TUTORIAL_LATER, AdviceType::ADVICE_PLANT_SUNFLOWER5);
			mTutorialTimer = -1;
		}
	}

	// 冒险模式初期关卡，检测到向日葵数量小于 3 时，进入“更多向日葵”的教程
	if (mApp->IsFirstTimeAdventureMode() && mLevel >= 3 && mLevel != 5 && mLevel <= 7 && mTutorialState == TutorialState::TUTORIAL_OFF &&
		mCurrentWave >= 5 && !gShownMoreSunTutorial && mSeedBank->mSeedPackets[1].CanPickUp() && CountPlantByType(SeedType::SEED_SUNFLOWER) < 3)
	{
		TOD_ASSERT(!ChooseSeedsOnCurrentLevel());
		DisplayAdvice(_S("[ADVICE_PLANT_SUNFLOWER4]"), MessageStyle::MESSAGE_STYLE_TUTORIAL_LATER_STAY, AdviceType::ADVICE_NONE);
		gShownMoreSunTutorial = true;
		SetTutorialState(TutorialState::TUTORIAL_MORESUN_PICK_UP_SUNFLOWER);
		mTutorialTimer = 500;
	}
}

//0x414CB0
void Board::SetTutorialState(TutorialState theTutorialState)
{
	switch (theTutorialState)
	{
	case TutorialState::TUTORIAL_LEVEL_1_PICK_UP_PEASHOOTER:
		if (mPlants.mSize == 0)
		{
			float aPosX = mSeedBank->mX + mSeedBank->mSeedPackets[0].mX;
			float aPosY = mSeedBank->mY + mSeedBank->mSeedPackets[0].mY;
			TutorialArrowShow(aPosX, aPosY);
			DisplayAdvice(_S("[ADVICE_CLICK_SEED_PACKET]"), MessageStyle::MESSAGE_STYLE_TUTORIAL_LEVEL1_STAY, AdviceType::ADVICE_NONE);
		}
		else
		{
			DisplayAdvice(_S("[ADVICE_ENOUGH_SUN]"), MessageStyle::MESSAGE_STYLE_TUTORIAL_LEVEL1_STAY, AdviceType::ADVICE_NONE);
			mTutorialTimer = 400;
		}
		break;

	case TutorialState::TUTORIAL_LEVEL_1_PLANT_PEASHOOTER:
		mTutorialTimer = -1;
		TutorialArrowRemove();
		if (mPlants.mSize == 0)
		{
			DisplayAdvice(_S("[ADVICE_CLICK_ON_GRASS]"), MessageStyle::MESSAGE_STYLE_TUTORIAL_LEVEL1_STAY, AdviceType::ADVICE_NONE);
		}
		else
		{
			ClearAdvice(AdviceType::ADVICE_NONE);
		}
		break;

	case TutorialState::TUTORIAL_LEVEL_1_REFRESH_PEASHOOTER:
		DisplayAdvice(_S("[ADVICE_PLANTED_PEASHOOTER]"), MessageStyle::MESSAGE_STYLE_TUTORIAL_LEVEL1_STAY, AdviceType::ADVICE_NONE);
		mSunCountDown = 400;
		break;

	case TutorialState::TUTORIAL_LEVEL_1_COMPLETED:
		DisplayAdvice(_S("[ADVICE_ZOMBIE_ONSLAUGHT]"), MessageStyle::MESSAGE_STYLE_TUTORIAL_LEVEL1, AdviceType::ADVICE_NONE);
		mZombieCountDown = 99;
		mZombieCountDownStart = mZombieCountDown;
		break;

	case TutorialState::TUTORIAL_LEVEL_2_PICK_UP_SUNFLOWER:
	case TutorialState::TUTORIAL_MORESUN_PICK_UP_SUNFLOWER:
		TutorialArrowShow(mSeedBank->mX + mSeedBank->mSeedPackets[1].mX, mSeedBank->mX + mSeedBank->mSeedPackets[1].mX);
		break;

	case TutorialState::TUTORIAL_LEVEL_2_PLANT_SUNFLOWER:
	case TutorialState::TUTORIAL_LEVEL_2_REFRESH_SUNFLOWER:
	case TutorialState::TUTORIAL_MORESUN_PLANT_SUNFLOWER:
	case TutorialState::TUTORIAL_MORESUN_REFRESH_SUNFLOWER:
		TutorialArrowRemove();
		break;

	case TutorialState::TUTORIAL_LEVEL_2_COMPLETED:
		if (mCurrentWave == 0)
		{
			mZombieCountDown = 999;
			mZombieCountDownStart = mZombieCountDown;
		}
		break;

	case TutorialState::TUTORIAL_SLOT_MACHINE_PULL:
		DisplayAdvice(_S("[ADVICE_SLOT_MACHINE_PULL]"), MessageStyle::MESSAGE_STYLE_SLOT_MACHINE, AdviceType::ADVICE_SLOT_MACHINE_PULL);
		break;

	case TutorialState::TUTORIAL_SLOT_MACHINE_COMPLETED:
		ClearAdvice(AdviceType::ADVICE_SLOT_MACHINE_PULL);
		break;

	case TutorialState::TUTORIAL_SHOVEL_PICKUP:
	{
		DisplayAdvice(_S("[ADVICE_CLICK_SHOVEL]"), MessageStyle::MESSAGE_STYLE_HINT_STAY, AdviceType::ADVICE_NONE);
		Rect aShovelButtonRect = GetShovelButtonRect();
		int aPosX = aShovelButtonRect.mX + aShovelButtonRect.mWidth / 2 - 25;
		int aPosY = aShovelButtonRect.mY + aShovelButtonRect.mHeight - 65;
		TutorialArrowShow(aPosX, aPosY);
		break;
	}

	case TutorialState::TUTORIAL_SHOVEL_DIG:
		DisplayAdvice(_S("[ADVICE_CLICK_PLANT]"), MessageStyle::MESSAGE_STYLE_HINT_STAY, AdviceType::ADVICE_NONE);
		TutorialArrowRemove();
		break;

	case TutorialState::TUTORIAL_SHOVEL_KEEP_DIGGING:
		DisplayAdvice(_S("[ADVICE_KEEP_DIGGING]"), MessageStyle::MESSAGE_STYLE_HINT_STAY, AdviceType::ADVICE_NONE);
		break;

	case TutorialState::TUTORIAL_SHOVEL_COMPLETED:
		ClearAdvice(AdviceType::ADVICE_NONE);
		mCutScene->mCutsceneTime = 1500;
		mCutScene->mCrazyDaveDialogStart = 2410;
		break;

	default:
		break;
	}

	mTutorialState = theTutorialState;
}

// @pvz-online: [attachhold] 诊断——attachment 分配当时判定是谁的字段（僵尸/子弹/金币/reanim 轨道），
// 记下持有者的池 ID 与类型。之后若它成了孤儿，就能分辨持有者是「已释放」「已死仍在池」还是「活着但字段
// 指向了别的 attachment」。只读字段，不改任何游戏状态。
static Board* gAttachDiagBoard = nullptr;

template <typename T>
static bool ResolveAttachHolderInPool(DataArray<T>& thePool, uintptr_t theAddress, size_t theFieldOffset, unsigned int& theHolderId, T*& theHolder)
{
	typedef typename DataArray<T>::DataArrayItem Item;
	const uintptr_t aBegin = (uintptr_t)thePool.mBlock;
	const uintptr_t aEnd = aBegin + sizeof(Item) * thePool.mMaxSize;
	if (thePool.mBlock == nullptr || theAddress < aBegin || theAddress >= aEnd) return false;
	Item* aItem = (Item*)(aBegin + (theAddress - aBegin) / sizeof(Item) * sizeof(Item));
	if ((uintptr_t)&aItem->mItem + theFieldOffset != theAddress) return false;  // 落在池里但不是 mAttachmentID 字段
	theHolderId = aItem->mID;
	theHolder = &aItem->mItem;
	return true;
}

static void ResolveAttachHolder(uintptr_t theAddress, AttachOriginDiag& theOrigin)
{
	Board* aBoard = gAttachDiagBoard;
	if (aBoard == nullptr || gLawnApp == nullptr || gLawnApp->mBoard != aBoard) return;
	Zombie* aZombie = nullptr;
	if (ResolveAttachHolderInPool(aBoard->mZombies, theAddress, offsetof(Zombie, mAttachmentID), theOrigin.mHolderId, aZombie))
	{
		theOrigin.mHolderKind = ATTACH_HOLDER_ZOMBIE;
		theOrigin.mHolderSubtype = (int)aZombie->mZombieType;
		return;
	}
	Projectile* aProjectile = nullptr;
	if (ResolveAttachHolderInPool(aBoard->mProjectiles, theAddress, offsetof(Projectile, mAttachmentID), theOrigin.mHolderId, aProjectile))
	{
		theOrigin.mHolderKind = ATTACH_HOLDER_PROJECTILE;
		theOrigin.mHolderSubtype = (int)aProjectile->mProjectileType;
		return;
	}
	Coin* aCoin = nullptr;
	if (ResolveAttachHolderInPool(aBoard->mCoins, theAddress, offsetof(Coin, mAttachmentID), theOrigin.mHolderId, aCoin))
	{
		theOrigin.mHolderKind = ATTACH_HOLDER_COIN;
		theOrigin.mHolderSubtype = (int)aCoin->mType;
		return;
	}
	auto& aReanimPool = aBoard->mApp->mEffectSystem->mReanimationHolder->mReanimations;
	Reanimation* aReanim = nullptr;
	while (aReanimPool.IterateNext(aReanim))
	{
		if (aReanim->mTrackInstances == nullptr || aReanim->mDefinition == nullptr) continue;
		const uintptr_t aBegin = (uintptr_t)aReanim->mTrackInstances;
		const uintptr_t aEnd = aBegin + sizeof(ReanimatorTrackInstance) * aReanim->mDefinition->mTracks.count;
		if (theAddress < aBegin || theAddress >= aEnd) continue;
		theOrigin.mHolderKind = ATTACH_HOLDER_REANIM_TRACK;
		theOrigin.mHolderId = aReanimPool.DataArrayGetID(aReanim);
		theOrigin.mHolderSubtype = (int)aReanim->mReanimationType;
		return;
	}
}

// 孤儿的持有者现状：freed = 持有者已从池释放；dead = 已死仍在池；replaced = 还活着但字段已指向别处
// （或已清零）；reused 不会出现——池 ID 带代数键，换了对象 ID 就对不上，记为 freed。
template <typename T>
static const char* AttachHolderState(DataArray<T>& thePool, unsigned int theHolderId)
{
	T* aHolder = thePool.DataArrayTryToGet(theHolderId);
	if (aHolder == nullptr) return "freed";
	return aHolder->mDead ? "dead" : "replaced";
}

//0x415920
void Board::UpdateGame()
{
    if (mApp->mOnlineSession && mApp->mOnlineSession->RelayBattleHeld()) return;
	UpdateGameObjects();
	if (StageHasFog() && mFogBlownCountDown > 0)
	{
		float aMaxFogOffset = 1065.0f - LeftFogColumn() * 80.0f;
		if (mApp->mGameScene == GameScenes::SCENE_LEVEL_INTRO)
		{
			mFogOffset = TodAnimateCurveFloat(200, 0, mFogBlownCountDown, aMaxFogOffset, 0, TodCurves::CURVE_EASE_OUT);
		}
		else if (mFogBlownCountDown < 2000)
		{
			mFogOffset = TodAnimateCurveFloat(2000, 0, mFogBlownCountDown, aMaxFogOffset, 0, TodCurves::CURVE_EASE_OUT);
		}
		else if (mFogOffset < aMaxFogOffset)
		{
			mFogOffset = TodAnimateCurveFloat(-5, aMaxFogOffset, mFogOffset * 1.1f, 0, aMaxFogOffset, TodCurves::CURVE_LINEAR);
		}
	}

	if (mApp->mGameScene != GameScenes::SCENE_PLAYING && !mCutScene->ShouldRunUpsellBoard())
		return;

	mMainCounter++;
	// Periodic high-load evidence survives a later crash without logging every spawn/frame.
	if (mMainCounter % 500 == 0 &&
		(mZombies.mSize >= mZombies.mMaxSize / 2 || mProjectiles.mSize >= mProjectiles.mMaxSize / 2 ||
		 mCoins.mSize >= mCoins.mMaxSize / 2 ||
		 mApp->mEffectSystem->mReanimationHolder->mReanimations.mSize >= 768 ||
		 mApp->mEffectSystem->mAttachmentHolder->mAttachments.mSize >= 768))
	{
		const auto& aReanims = mApp->mEffectSystem->mReanimationHolder->mReanimations;
		const auto& aAttachments = mApp->mEffectSystem->mAttachmentHolder->mAttachments;
		TodLog("[capacity] wave %d frame %d zombies %u/%u plants %u/%u projectiles %u/%u coins %u/%u reanims %u/%u attachments %u/%u",
			mCurrentWave, mMainCounter, mZombies.mSize, mZombies.mMaxSize, mPlants.mSize, mPlants.mMaxSize,
			mProjectiles.mSize, mProjectiles.mMaxSize, mCoins.mSize, mCoins.mMaxSize,
			aReanims.mSize, aReanims.mMaxSize, aAttachments.mSize, aAttachments.mMaxSize);
	}

	// @pvz-online: R2 诊断——reanim 池的类型分布。默认关闭，PVZ_REANIM_STATS=1 时每 500 帧输出一次。
	// 只遍历池读取字段，不创建/销毁任何对象、不触碰游戏状态与随机数。
	{
		static const bool aReanimStatsOn = []() {
			const char* aValue = getenv("PVZ_REANIM_STATS");
			return aValue != nullptr && aValue[0] == '1';
		}();
		if (aReanimStatsOn && mMainCounter % 500 == 0)
		{
			auto& aPool = mApp->mEffectSystem->mReanimationHolder->mReanimations;
			int aTypeCounts[160] = { 0 };
			int aAttachCount = 0, aDeadCount = 0, aUnknownType = 0;
			unsigned int aTotal = 0;
			Reanimation* aPoolReanim = nullptr;
			while (aPool.IterateNext(aPoolReanim))
			{
				if (aPoolReanim == nullptr) continue;
				++aTotal;
				if (aPoolReanim->mDead) ++aDeadCount;
				if (aPoolReanim->mIsAttachment) ++aAttachCount;
				const unsigned int aType = (unsigned int)aPoolReanim->mReanimationType;
				if (aType < 160) ++aTypeCounts[aType];
				else ++aUnknownType;
			}
			// 取前 8 名（插入排序，n=160，成本可忽略且只在开关打开时执行）
			int aTopType[8] = { -1, -1, -1, -1, -1, -1, -1, -1 };
			int aTopCount[8] = { 0 };
			for (int aType = 0; aType < 160; ++aType)
			{
				if (aTypeCounts[aType] == 0) continue;
				for (int aSlot = 0; aSlot < 8; ++aSlot)
				{
					if (aTypeCounts[aType] > aTopCount[aSlot])
					{
						for (int aMove = 7; aMove > aSlot; --aMove)
						{
							aTopType[aMove] = aTopType[aMove - 1];
							aTopCount[aMove] = aTopCount[aMove - 1];
						}
						aTopType[aSlot] = aType;
						aTopCount[aSlot] = aTypeCounts[aType];
						break;
					}
				}
			}
			std::string aTopText;
			for (int aSlot = 0; aSlot < 8 && aTopType[aSlot] >= 0; ++aSlot)
				aTopText += StrFormat(" t%d:%d", aTopType[aSlot], aTopCount[aSlot]);
			TodLog("[reanimstats] frame %d total %u/%u attach %d dead %d unknown %d | top%s",
				mMainCounter, aTotal, aPool.mMaxSize, aAttachCount, aDeadCount, aUnknownType, aTopText.c_str());

			// @pvz-online: 本区间内的创建次数（读完清零）。用于区分「加载存档时一次性创建」
			// 与「运行中持续创建」——只看池内容快照无法区分这两者。
			unsigned int aAllocCounts[160] = { 0 };
			ReanimTakeAllocCounts(aAllocCounts, 160);
			unsigned int aAllocTotal = 0;
			for (int aType = 0; aType < 160; ++aType) aAllocTotal += aAllocCounts[aType];
			int aAllocTopType[6] = { -1, -1, -1, -1, -1, -1 };
			unsigned int aAllocTopCount[6] = { 0 };
			for (int aType = 0; aType < 160; ++aType)
			{
				if (aAllocCounts[aType] == 0) continue;
				for (int aSlot = 0; aSlot < 6; ++aSlot)
				{
					if (aAllocCounts[aType] > aAllocTopCount[aSlot])
					{
						for (int aMove = 5; aMove > aSlot; --aMove)
						{
							aAllocTopType[aMove] = aAllocTopType[aMove - 1];
							aAllocTopCount[aMove] = aAllocTopCount[aMove - 1];
						}
						aAllocTopType[aSlot] = aType;
						aAllocTopCount[aSlot] = aAllocCounts[aType];
						break;
					}
				}
			}
			std::string aAllocText;
			for (int aSlot = 0; aSlot < 6 && aAllocTopType[aSlot] >= 0; ++aSlot)
				aAllocText += StrFormat(" t%d:%u", aAllocTopType[aSlot], aAllocTopCount[aSlot]);
			TodLog("[reanimalloc] frame %d created %u | top%s",
				mMainCounter, aAllocTotal, aAllocText.c_str());
		}
	}

	// @pvz-online: S2 诊断——Attachment 池构成。实测 attachments 全程 4096/4096 顶满，
	// 但只有几十个 reanim 带 mIsAttachment，怀疑池里大量对象是死的或空的却未回收。
	// 只遍历读取字段，不创建/销毁、不碰随机数。默认关闭（PVZ_REANIM_STATS=1）。
	{
		static const bool aAttachStatsOn = []() {
			const char* aValue = getenv("PVZ_REANIM_STATS");
			return aValue != nullptr && aValue[0] == '1';
		}();
		if (aAttachStatsOn && mMainCounter % 500 == 0)
		{
			auto& aAttachPool = mApp->mEffectSystem->mAttachmentHolder->mAttachments;
			unsigned int aAttachTotal = 0, aAttachDead = 0, aAttachEmpty = 0, aAttachUsed = 0;
			unsigned int aEffectHist[17] = { 0 };
			unsigned int aEffSum = 0;
			Attachment* aAtt = nullptr;
			while (aAttachPool.IterateNext(aAtt))
			{
				if (aAtt == nullptr) continue;
				++aAttachTotal;
				if (aAtt->mDead) ++aAttachDead;
				const int aNumEffects = aAtt->mNumEffects;
				if (aNumEffects <= 0) ++aAttachEmpty;
				else { ++aAttachUsed; aEffSum += (unsigned int)aNumEffects; }
				if (aNumEffects >= 0 && aNumEffects <= 16) ++aEffectHist[aNumEffects];
			}
			TodLog("[attachstats] frame %d total %u/%u dead %u empty %u used %u effSum %u | n0=%u n1=%u n2=%u n3+%u max16=%u",
				mMainCounter, aAttachTotal, aAttachPool.mMaxSize, aAttachDead, aAttachEmpty,
				aAttachUsed, aEffSum, aEffectHist[0], aEffectHist[1], aEffectHist[2],
				aEffectHist[3] + aEffectHist[4] + aEffectHist[5] + aEffectHist[6] + aEffectHist[7] +
				aEffectHist[8] + aEffectHist[9] + aEffectHist[10] + aEffectHist[11] + aEffectHist[12] +
				aEffectHist[13] + aEffectHist[14] + aEffectHist[15], aEffectHist[16]);

			// @pvz-online: S2 补充——宿主分布。收集四类持有者（僵尸/子弹/金币/reanim 轨道）
			// 与 attachment 之间 EFFECT_ATTACHMENT 嵌套里的 AttachmentID，逐个对照池中存活对象。
			// 只一层判定：被孤儿 reanim/attachment 持有的仍记为 held。
			std::unordered_set<unsigned int> aByOwner, aByReanim, aByAttach;
			Zombie* aHoldZombie = nullptr;
			while (IterateZombies(aHoldZombie))
				if (aHoldZombie->mAttachmentID) aByOwner.insert((unsigned int)aHoldZombie->mAttachmentID);
			Projectile* aHoldProjectile = nullptr;
			while (IterateProjectiles(aHoldProjectile))
				if (aHoldProjectile->mAttachmentID) aByOwner.insert((unsigned int)aHoldProjectile->mAttachmentID);
			Coin* aHoldCoin = nullptr;
			while (IterateCoins(aHoldCoin))
				if (aHoldCoin->mAttachmentID) aByOwner.insert((unsigned int)aHoldCoin->mAttachmentID);
			Reanimation* aHoldReanim = nullptr;
			while (mApp->mEffectSystem->mReanimationHolder->mReanimations.IterateNext(aHoldReanim))
			{
				if (aHoldReanim->mDead || aHoldReanim->mTrackInstances == nullptr || aHoldReanim->mDefinition == nullptr) continue;
				for (int aTrack = 0; aTrack < aHoldReanim->mDefinition->mTracks.count; ++aTrack)
					if (aHoldReanim->mTrackInstances[aTrack].mAttachmentID)
						aByReanim.insert((unsigned int)aHoldReanim->mTrackInstances[aTrack].mAttachmentID);
			}
			aAtt = nullptr;
			while (aAttachPool.IterateNext(aAtt))
			{
				if (aAtt->mDead) continue;
				for (int i = 0; i < aAtt->mNumEffects && i < MAX_EFFECTS_PER_ATTACHMENT; ++i)
					if (aAtt->mEffectArray[i].mEffectType == EFFECT_ATTACHMENT)
						aByAttach.insert(aAtt->mEffectArray[i].mEffectID);
			}

			unsigned int aHeldOwner = 0, aHeldReanim = 0, aHeldAttach = 0, aOrphan = 0;
			unsigned int aOrphanByEffect[4] = { 0 };  // 孤儿首个效果的类型：粒子/轨迹/reanim/attachment
			unsigned int aOrphanParticle[256] = { 0 };
			std::map<std::string, unsigned int> aOrphanOrigins;
			auto& aParticlePool = mApp->mEffectSystem->mParticleHolder->mParticleSystems;
			aAtt = nullptr;
			while (aAttachPool.IterateNext(aAtt))
			{
				if (aAtt->mDead) continue;
				const unsigned int aId = aAttachPool.DataArrayGetID(aAtt);
				if (aByOwner.count(aId)) { ++aHeldOwner; continue; }
				if (aByReanim.count(aId)) { ++aHeldReanim; continue; }
				if (aByAttach.count(aId)) { ++aHeldAttach; continue; }
				++aOrphan;
				{
					// 出生记录反查：持有者种类+类型+现状+首效果，如 "Z23:freed:p45"
					const AttachOriginDiag* aOrigin = AttachOriginLookup(aId);
					std::string aKey;
					if (aOrigin == nullptr) aKey = "norecord";
					else
					{
						const char* aEff = aOrigin->mEffectType == EFFECT_PARTICLE ? "p" : aOrigin->mEffectType == EFFECT_TRAIL ? "t" : aOrigin->mEffectType == EFFECT_REANIM ? "r" : "a";
						switch (aOrigin->mHolderKind)
						{
						case ATTACH_HOLDER_ZOMBIE:     aKey = StrFormat("Z%d:%s", aOrigin->mHolderSubtype, AttachHolderState(mZombies, aOrigin->mHolderId)); break;
						case ATTACH_HOLDER_PROJECTILE: aKey = StrFormat("P%d:%s", aOrigin->mHolderSubtype, AttachHolderState(mProjectiles, aOrigin->mHolderId)); break;
						case ATTACH_HOLDER_COIN:       aKey = StrFormat("C%d:%s", aOrigin->mHolderSubtype, AttachHolderState(mCoins, aOrigin->mHolderId)); break;
						case ATTACH_HOLDER_REANIM_TRACK:
						{
							Reanimation* aHolderReanim = mApp->mEffectSystem->mReanimationHolder->mReanimations.DataArrayTryToGet(aOrigin->mHolderId);
							aKey = StrFormat("R%d:%s", aOrigin->mHolderSubtype, aHolderReanim == nullptr ? "freed" : aHolderReanim->mDead ? "dead" : "replaced");
							break;
						}
						default: aKey = "unknown"; break;
						}
						aKey += StrFormat(":%s%d", aEff, aOrigin->mEffectSubtype);
					}
					++aOrphanOrigins[aKey];
				}
				if (aAtt->mNumEffects <= 0) continue;
				const AttachEffect& aFirst = aAtt->mEffectArray[0];
				if ((unsigned int)aFirst.mEffectType < 4) ++aOrphanByEffect[aFirst.mEffectType];
				if (aFirst.mEffectType == EFFECT_PARTICLE)
				{
					TodParticleSystem* aSystem = aParticlePool.DataArrayTryToGet(aFirst.mEffectID);
					if (aSystem != nullptr && (unsigned int)aSystem->mEffectType < 256) ++aOrphanParticle[aSystem->mEffectType];
				}
			}
			std::string aOrphanTop;
			for (int aSlot = 0; aSlot < 5; ++aSlot)
			{
				int aBest = -1;
				for (int aType = 0; aType < 256; ++aType)
					if (aOrphanParticle[aType] > 0 && (aBest < 0 || aOrphanParticle[aType] > aOrphanParticle[aBest])) aBest = aType;
				if (aBest < 0) break;
				aOrphanTop += StrFormat(" p%d:%u", aBest, aOrphanParticle[aBest]);
				aOrphanParticle[aBest] = 0;
			}
			TodLog("[attachhold] frame %d alive %u | owner %u reanim %u attach %u orphan %u | orphan first particle %u trail %u reanim %u attach %u | top%s",
				mMainCounter, aAttachTotal - aAttachDead, aHeldOwner, aHeldReanim, aHeldAttach, aOrphan,
				aOrphanByEffect[EFFECT_PARTICLE], aOrphanByEffect[EFFECT_TRAIL], aOrphanByEffect[EFFECT_REANIM],
				aOrphanByEffect[EFFECT_ATTACHMENT], aOrphanTop.c_str());

			// 孤儿出生记录：按数量取前 8
			std::vector<std::pair<unsigned int, std::string>> aOriginRank;
			for (auto& aEntry : aOrphanOrigins) aOriginRank.push_back({ aEntry.second, aEntry.first });
			std::sort(aOriginRank.begin(), aOriginRank.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
			std::string aOriginText;
			for (size_t i = 0; i < aOriginRank.size() && i < 8; ++i)
				aOriginText += StrFormat(" %s=%u", aOriginRank[i].second.c_str(), aOriginRank[i].first);
			TodLog("[attachorigin] frame %d orphan %u |%s", mMainCounter, aOrphan, aOriginText.c_str());
			AttachOriginPrune();
		}
		if (aAttachStatsOn)
		{
			gAttachDiagBoard = this;
			AttachOriginSetResolver(ResolveAttachHolder);
		}
	}
	UpdateSunSpawning();
	UpdateZombieSpawning();
	UpdateIce();
	if (mIceTrapCounter > 0)
	{
		mIceTrapCounter--;
		if (mIceTrapCounter == 0)
		{
			TodParticleSystem* aPoolSparklyParticle = mApp->ParticleTryToGet(mPoolSparklyParticleID);
			if (aPoolSparklyParticle)
			{
				aPoolSparklyParticle->mDontUpdate = false;
			}
		}
	}

	if (mFogBlownCountDown > 0)
	{
		mFogBlownCountDown--;
	}

	if (mMainCounter == 1 && mApp->IsFirstTimeAdventureMode())
	{
		if (mLevel == 1)
		{
			SetTutorialState(TutorialState::TUTORIAL_LEVEL_1_PICK_UP_PEASHOOTER);
		}
		else if (mLevel == 2)
		{
			SetTutorialState(TutorialState::TUTORIAL_LEVEL_2_PICK_UP_SUNFLOWER);
			DisplayAdvice(_S("[ADVICE_PLANT_SUNFLOWER1]"), MessageStyle::MESSAGE_STYLE_TUTORIAL_LEVEL2, AdviceType::ADVICE_NONE);
			mTutorialTimer = 500;
		}
	}

	UpdateProgressMeter();
}

//0x415D40
void Board::Update()
{
    if (mApp->mOnlineSession && mApp->mOnlineSession->RelayBattleHeld()) {
        Widget::Update();MarkDirty();UpdateQuickChat();UpdateBoardWatch();return;
    }
    if(AdmissionBoard::Update(this))return;
    NextWaveControl::Update(this);
	TodHesitationBracket aHesitation("Board::Update");

	Widget::Update();
	MarkDirty();

    if (mDeferredPlantSetup.IsWaiting())
    {
        if (!mPaused) { mApp->mEffectSystem->Update(); CompleteDeferredPlantSetup(); }
        UpdateMousePosition(); UpdateQuickChat(); UpdateBoardWatch();
        mMenuButton->Update(); mAdvice->Update();
        return;
    }

	mCutScene->Update();
	UpdateMousePosition();
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
	{
		mApp->mZenGarden->ZenGardenUpdate();
	}
	if (IsScaryPotterDaveTalking())
	{
		mApp->UpdateCrazyDave();
	}

	// @pvz-online: 快捷聊天（收横幅/超时/强制收起）。放在 mPaused 早退之前：
	// 暂停中也要能收面板；收包不受暂停影响（队友的喊话不因我暂停就丢）
	UpdateQuickChat();

	// @pvz-online: 观战（队友场地查看）——被看端推快照 / 观看端收快照与结束原因。
	// 同样在 mPaused 早退之前：被看方暂停时也要推（快照带 PAUSED 位），
	// 不然观看端 3 秒收不到快照会判超时收场。
	UpdateBoardWatch();

	if (mPaused)
	{
		mChallenge->Update();
		mCursorPreview->mVisible = false;
		mCursorObject->mVisible = false;
		return;
	}

	bool aDisabled = !CanInteractWithBoardButtons() || mIgnoreMouseUp;
	if (!mMenuButton->mBtnNoDraw)
	{
		mMenuButton->mDisabled = aDisabled;
	}
	mMenuButton->Update();
	if (mStoreButton)
	{
		mStoreButton->mDisabled = aDisabled;
		mStoreButton->Update();
	}

	mApp->mEffectSystem->Update();
	mAdvice->Update();
	UpdateTutorial();

	if (mCobCannonCursorDelayCounter > 0)
	{
		mCobCannonCursorDelayCounter--;
	}
	if (mOutOfMoneyCounter > 0)
	{
		mOutOfMoneyCounter--;
	}
	if (mShakeCounter > 0)
	{
		mShakeCounter--;
		if (mShakeCounter == 0)
		{
			mX = 0;
			mY = 0;
		}
		else
		{
			if (!Rand(3))
			{
				mShakeAmountX = -mShakeAmountX;
			}
			mX = TodAnimateCurve(12, 0, mShakeCounter, 0, mShakeAmountX, TodCurves::CURVE_BOUNCE);
			mY = TodAnimateCurve(12, 0, mShakeCounter, 0, mShakeAmountY, TodCurves::CURVE_BOUNCE);
		}
	}
	if (mCoinBankFadeCount > 0 && mApp->GetDialog(Dialogs::DIALOG_PURCHASE_PACKET_SLOT) == nullptr)
	{
		mCoinBankFadeCount--;
	}
	UpdateLayers();

	if (mTimeStopCounter > 0)
		return;

	mEffectCounter++;
	if (StageHasPool() && !mIceTrapCounter && mApp->mGameScene != GameScenes::SCENE_ZOMBIES_WON && !mCutScene->IsSurvivalRepick())
	{
		mApp->mPoolEffect->mPoolCounter++;
	}
	if (mBackground == BackgroundType::BACKGROUND_3_POOL && mPoolSparklyParticleID == ParticleSystemID::PARTICLESYSTEMID_NULL && mDrawCount > 0)
	{
		int aRenderPosition = MakeRenderOrder(RenderLayer::RENDER_LAYER_GROUND, 2, 0);
		TodParticleSystem* aPoolParticle = mApp->AddTodParticle(450, 295, aRenderPosition, ParticleEffect::PARTICLE_POOL_SPARKLY);
		mPoolSparklyParticleID = mApp->ParticleGetID(aPoolParticle);
	}

	UpdateGridItems();
	UpdateFwoosh();
	UpdateGame();
	UpdateFog();
	mChallenge->Update();
	UpdateLevelEndSequence();
	mPrevMouseX = mApp->mWidgetManager->mLastMouseX;
	mPrevMouseY = mApp->mWidgetManager->mLastMouseY;
}

//0x416080
// GOTY @Patoke: 0x418940
void Board::UpdateLayers()
{
	if (mWidgetManager)
	{
		mWidgetManager->MarkAllDirty();

		for (DialogList::iterator anIter = mApp->mDialogList.begin(); anIter != mApp->mDialogList.end(); ++anIter)
		{
			Dialog* aDialog = *anIter;
			mWidgetManager->BringToFront(aDialog);
			aDialog->MarkDirty();
		}
	}
}

//0x416110
bool Board::RowCanHaveZombies(int theRow)
{
	if (theRow < 0 || theRow >= MAX_GRID_SIZE_Y)
		return false;

	return (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_RESODDED && theRow <= 4) || mPlantRow[theRow] != PlantRowType::PLANTROW_DIRT;
}

int Board::GetIceZPos(int theRow)
{
	return MakeRenderOrder(RenderLayer::RENDER_LAYER_GROUND, theRow, 2);
}

//0x416140
void Board::DrawIce(Graphics* g, int theGridY)
{
	int aPosY = GridToPixelY(8, theGridY) + 20;
	int aHeight = Sexy::IMAGE_ICE->GetHeight();
	int aWidth = Sexy::IMAGE_ICE->GetWidth();
	int anAlpha = ClampInt(255 * mIceTimer[theGridY] / 10, 0, 255);
	if (anAlpha < 255)
	{
		g->SetColorizeImages(true);
		g->SetColor(Color(255, 255, 255, anAlpha));
	}

	int aBeginningX = mIceMinX[theGridY] + 13, aDeltaX;
	for (int aPosX = aBeginningX; aPosX < BOARD_WIDTH; aPosX += aDeltaX)
	{
		if (aPosX == aBeginningX)
		{
			aDeltaX = (BOARD_WIDTH - aBeginningX) % aWidth;
			if (!aDeltaX) aDeltaX = aWidth;
		}
		else aDeltaX = aWidth;
		Rect aRepeatSrcRect(aWidth - aDeltaX, 0, aDeltaX, aHeight);
		Rect aRepeatDstRect(aPosX, aPosY, aDeltaX, aHeight);
		g->DrawImage(Sexy::IMAGE_ICE, aRepeatDstRect, aRepeatSrcRect);
	}
	g->DrawImage(Sexy::IMAGE_ICE_CAP, mIceMinX[theGridY], aPosY);
	g->SetColorizeImages(false);
}

//0x416290
void Board::DrawBackdrop(Graphics* g)
{
	Image* aBgImage = nullptr;
	switch (mBackground)
	{
	case BackgroundType::BACKGROUND_1_DAY:				aBgImage = Sexy::IMAGE_BACKGROUND1;						break;
	case BackgroundType::BACKGROUND_2_NIGHT:			aBgImage = Sexy::IMAGE_BACKGROUND2;						break;
	case BackgroundType::BACKGROUND_3_POOL:				aBgImage = Sexy::IMAGE_BACKGROUND3;						break;
	case BackgroundType::BACKGROUND_4_FOG:				aBgImage = Sexy::IMAGE_BACKGROUND4;						break;
	case BackgroundType::BACKGROUND_5_ROOF:				aBgImage = Sexy::IMAGE_BACKGROUND5;						break;
	case BackgroundType::BACKGROUND_6_BOSS:				aBgImage = Sexy::IMAGE_BACKGROUND6BOSS;					break;
	case BackgroundType::BACKGROUND_MUSHROOM_GARDEN:	aBgImage = Sexy::IMAGE_BACKGROUND_MUSHROOMGARDEN;		break;
	case BackgroundType::BACKGROUND_GREENHOUSE:			aBgImage = Sexy::IMAGE_BACKGROUND_GREENHOUSE;			break;
	case BackgroundType::BACKGROUND_ZOMBIQUARIUM:		aBgImage = Sexy::IMAGE_AQUARIUM1;						break;
	case BackgroundType::BACKGROUND_TREEOFWISDOM:		aBgImage = nullptr;										break;
	default:											TOD_ASSERT();											break;
	}

	if (mLevel == 1 && mApp->IsFirstTimeAdventureMode())
	{
		g->DrawImage(Sexy::IMAGE_BACKGROUND1UNSODDED, -BOARD_OFFSET, 0);
		int aWidth = TodAnimateCurve(0, 1000, mSodPosition, 0, Sexy::IMAGE_SOD1ROW->GetWidth(), TodCurves::CURVE_LINEAR);
		Rect aSrcRect(0, 0, aWidth, Sexy::IMAGE_SOD1ROW->GetHeight());
		g->DrawImage(Sexy::IMAGE_SOD1ROW, 239 - BOARD_OFFSET, 265, aSrcRect);
	}
	else if (((mLevel == 2 || mLevel == 3) && mApp->IsFirstTimeAdventureMode()) || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_RESODDED)
	{
		g->DrawImage(Sexy::IMAGE_BACKGROUND1UNSODDED, -BOARD_OFFSET, 0);
		g->DrawImage(Sexy::IMAGE_SOD1ROW, 239 - BOARD_OFFSET, 265);
		int aWidth = TodAnimateCurve(0, 1000, mSodPosition, 0, Sexy::IMAGE_SOD3ROW->GetWidth(), TodCurves::CURVE_LINEAR);
		Rect aSrcRect(0, 0, aWidth, Sexy::IMAGE_SOD3ROW->GetHeight());
		g->DrawImage(Sexy::IMAGE_SOD3ROW, 235 - BOARD_OFFSET, 149, aSrcRect);
	}
	else if (mLevel == 4 && mApp->IsFirstTimeAdventureMode())
	{
		g->DrawImage(Sexy::IMAGE_BACKGROUND1UNSODDED, -BOARD_OFFSET, 0);
		g->DrawImage(Sexy::IMAGE_SOD3ROW, 235 - BOARD_OFFSET, 149);
		int aWidth = TodAnimateCurve(0, 1000, mSodPosition, 0, 773, TodCurves::CURVE_LINEAR);
		Rect aSrcRect(232, 0, aWidth, Sexy::IMAGE_BACKGROUND1->GetHeight());
		g->DrawImage(Sexy::IMAGE_BACKGROUND1, 232 - BOARD_OFFSET, 0, aSrcRect);
	}
	else if (aBgImage)
	{
		if (aBgImage == Sexy::IMAGE_BACKGROUND_MUSHROOMGARDEN || aBgImage == Sexy::IMAGE_BACKGROUND_GREENHOUSE || aBgImage == Sexy::IMAGE_AQUARIUM1)
		{
			g->DrawImage(aBgImage, 0, 0);
		}
		else
		{
			g->DrawImage(aBgImage, -BOARD_OFFSET, 0);
		}
	}

	if (mApp->mGameScene == GameScenes::SCENE_ZOMBIES_WON)
	{
		DrawHouseDoorBottom(g);
	}
	if (StageHasPool())
	{
		mApp->mPoolEffect->PoolEffectDraw(g, StageIsNight());
	}
	if (mTutorialState == TutorialState::TUTORIAL_LEVEL_1_PLANT_PEASHOOTER)
	{
		Graphics aClipG(*g);
		aClipG.SetColorizeImages(true);
		aClipG.SetColor(GetFlashingColor(mMainCounter, 75));
		aClipG.DrawImage(Sexy::IMAGE_SOD1ROW, 239 - BOARD_OFFSET, 265);
		aClipG.SetColorizeImages(false);
	}
	mChallenge->DrawBackdrop(g);
	if (mApp->mGameScene == GameScenes::SCENE_LEVEL_INTRO && StageHasGraveStones())
	{
		g->DrawImage(Sexy::IMAGE_NIGHT_GRAVE_GRAPHIC, 1092, 40);
	}
}

//0x416690
bool RenderItemSortFunc(const RenderItem& theItem1, const RenderItem& theItem2)
{
	if (theItem1.mZPos == theItem2.mZPos)
	{
		return theItem1.mGameObject < theItem2.mGameObject;
	}

	return theItem1.mZPos < theItem2.mZPos;
}

//0x4166C0
void Board::AddBossRenderItem(RenderItem* theRenderList, int& theCurRenderItem, Zombie* theBossZombie)
{
	TOD_ASSERT(theCurRenderItem >= 0);
	int aBackLegRow = 1;
	int aFrontLegRow = 3;
	int aBackArmRow = 4;
	if (theBossZombie->IsDeadOrDying())
	{
		aBackArmRow = 1;
	}
	else if (theBossZombie->mZombiePhase == ZombiePhase::PHASE_BOSS_STOMPING)
	{
		Reanimation* aBossReanim = mApp->ReanimationTryToGet(theBossZombie->mBodyReanimID);
		if (aBossReanim->mAnimTime > 0.25f && aBossReanim->mAnimTime < 0.75f)
		{
			if (theBossZombie->mTargetRow == 1)
			{
				aBackLegRow = 2;
			}
			else if (theBossZombie->mTargetRow == 3)
			{
				aFrontLegRow = 4;
			}
		}
	}

	RenderItem* aItem = &theRenderList[theCurRenderItem];
	aItem->mRenderObjectType = RenderObjectType::RENDER_ITEM_BOSS_PART;
	aItem->mZPos = MakeRenderOrder(RenderLayer::RENDER_LAYER_BOSS, aBackLegRow, 2);
	aItem->mBossPart = BossPart::BOSS_PART_BACK_LEG;
	theCurRenderItem++;
	aItem = &theRenderList[theCurRenderItem];
	aItem->mRenderObjectType = RenderObjectType::RENDER_ITEM_BOSS_PART;
	aItem->mZPos = MakeRenderOrder(RenderLayer::RENDER_LAYER_BOSS, aFrontLegRow, 2);
	aItem->mBossPart = BossPart::BOSS_PART_FRONT_LEG;
	theCurRenderItem++;
	aItem = &theRenderList[theCurRenderItem];
	aItem->mRenderObjectType = RenderObjectType::RENDER_ITEM_BOSS_PART;
	aItem->mZPos = MakeRenderOrder(RenderLayer::RENDER_LAYER_BOSS, 4, 2);
	aItem->mBossPart = BossPart::BOSS_PART_MAIN;
	theCurRenderItem++;
	aItem = &theRenderList[theCurRenderItem];
	aItem->mRenderObjectType = RenderObjectType::RENDER_ITEM_BOSS_PART;
	aItem->mZPos = MakeRenderOrder(RenderLayer::RENDER_LAYER_BOSS, aBackArmRow, 3);
	aItem->mBossPart = BossPart::BOSS_PART_BACK_ARM;
	theCurRenderItem++;

	Reanimation* aBallReanim = mApp->ReanimationTryToGet(theBossZombie->mBossFireBallReanimID);
	if (aBallReanim)
	{
		RenderItem* aItem = &theRenderList[theCurRenderItem];
		aItem->mRenderObjectType = RenderObjectType::RENDER_ITEM_BOSS_PART;
		aItem->mZPos = aBallReanim->mRenderOrder;
		aItem->mBossPart = BossPart::BOSS_PART_FIREBALL;
		theCurRenderItem++;
	}
}

/*
[[maybe_unused]]
static inline void AddGameObjectRenderItem(RenderItem* theRenderList, int& theCurRenderItem, RenderObjectType theRenderObjectType, GameObject* theGameObject)
{
	TOD_ASSERT(theCurRenderItem >= 0);
	RenderItem& aRenderItem = theRenderList[theCurRenderItem];
	aRenderItem.mRenderObjectType = theRenderObjectType;
	aRenderItem.mZPos = theGameObject->mRenderOrder;
	aRenderItem.mGameObject = theGameObject;
	theCurRenderItem++;
}
*/

static inline void AddGameObjectRenderItemCursorPreview(RenderItem* theRenderList, int& theCurRenderItem, RenderObjectType theRenderObjectType, GameObject* theGameObject)
{
	TOD_ASSERT(theCurRenderItem >= 0);
	RenderItem& aRenderItem = theRenderList[theCurRenderItem];
	aRenderItem.mRenderObjectType = theRenderObjectType;
	aRenderItem.mZPos = theGameObject->mRenderOrder;
	aRenderItem.mGameObject = theGameObject;
	aRenderItem.mCursorPreview = (CursorPreview*)theGameObject;

	theCurRenderItem++;
}

static inline void AddGameObjectRenderItemPlant(RenderItem* theRenderList, int& theCurRenderItem, RenderObjectType theRenderObjectType, GameObject* theGameObject)
{
	TOD_ASSERT(theCurRenderItem >= 0);
	RenderItem& aRenderItem = theRenderList[theCurRenderItem];
	aRenderItem.mRenderObjectType = theRenderObjectType;
	aRenderItem.mZPos = theGameObject->mRenderOrder;
	aRenderItem.mGameObject = theGameObject;
	aRenderItem.mPlant = (Plant*)theGameObject;

	theCurRenderItem++;
}

static inline void AddGameObjectRenderItemZombie(RenderItem* theRenderList, int& theCurRenderItem, RenderObjectType theRenderObjectType, GameObject* theGameObject)
{
	TOD_ASSERT(theCurRenderItem >= 0);
	RenderItem& aRenderItem = theRenderList[theCurRenderItem];
	aRenderItem.mRenderObjectType = theRenderObjectType;
	aRenderItem.mZPos = theGameObject->mRenderOrder;
	aRenderItem.mGameObject = theGameObject;
	aRenderItem.mZombie = (Zombie*)theGameObject;
	theCurRenderItem++;
}

static inline void AddGameObjectRenderItemProjectile(RenderItem* theRenderList, int& theCurRenderItem, RenderObjectType theRenderObjectType, GameObject* theGameObject)
{
	TOD_ASSERT(theCurRenderItem >= 0);
	RenderItem& aRenderItem = theRenderList[theCurRenderItem];
	aRenderItem.mRenderObjectType = theRenderObjectType;
	aRenderItem.mZPos = theGameObject->mRenderOrder;
	aRenderItem.mGameObject = theGameObject;
	aRenderItem.mProjectile = (Projectile*)theGameObject;
	theCurRenderItem++;
}

static inline void AddGameObjectRenderItemCoin(RenderItem* theRenderList, int& theCurRenderItem, RenderObjectType theRenderObjectType, GameObject* theGameObject)
{
	TOD_ASSERT(theCurRenderItem >= 0);
	RenderItem& aRenderItem = theRenderList[theCurRenderItem];
	aRenderItem.mRenderObjectType = theRenderObjectType;
	aRenderItem.mZPos = theGameObject->mRenderOrder;
	aRenderItem.mGameObject = theGameObject;
	aRenderItem.mCoin = (Coin*)theGameObject;
	theCurRenderItem++;
}

static inline void AddUIRenderItem(RenderItem* theRenderList, int& theCurRenderItem, RenderObjectType theRenderObjectType, int thePosZ)
{
	TOD_ASSERT(theCurRenderItem >= 0);
	RenderItem& aRenderItem = theRenderList[theCurRenderItem];
	aRenderItem.mRenderObjectType = theRenderObjectType;
	aRenderItem.mZPos = thePosZ;
	aRenderItem.mGameObject = nullptr;
	theCurRenderItem++;
}

//0x416880
// @pvz-online: 实体血量数字显示（用户需求 2026-10-04：数字、原值不换算；
// 1 键切僵尸、2 键切植物，仅本机显示、不进联机协议；进程内保持，跨关卡不重置）
static bool gShowZombieHealthNumbers = true;
static bool gShowPlantHealthNumbers = true;
bool Board::PlantHealthVisible() const { return gShowPlantHealthNumbers; }
bool Board::ZombieHealthVisible() const { return gShowZombieHealthNumbers; }
void Board::SetPlantHealthVisible(bool visible) { gShowPlantHealthNumbers = visible; }
void Board::SetZombieHealthVisible(bool visible) { gShowZombieHealthNumbers = visible; }

// @pvz-online: 单个血量数字：像素字体白字黑描边，居中画在实体矩形上方（DrawString 的 y 是基线）。
// theLine = 自下往上第几行（0 = 紧贴矩形上沿，往上每行步进 16px；僵尸的防具数字叠行用）
static void DrawHealthNumberOverRect(Graphics* g, int theHealth, const Rect& theRect, int theLine = 0)
{
	SexyString aText = StrFormat(_S("%d"), theHealth);
	int aTextX = theRect.mX + theRect.mWidth / 2 - Sexy::FONT_CONTINUUMBOLD14->StringWidth(aText) / 2;
	int aTextY = theRect.mY - 4 - theLine * 16;
	g->SetFont(Sexy::FONT_CONTINUUMBOLD14);
	g->SetColor(Color::Black);
	g->DrawString(aText, aTextX - 1, aTextY);
	g->DrawString(aText, aTextX + 1, aTextY);
	g->DrawString(aText, aTextX, aTextY - 1);
	g->DrawString(aText, aTextX, aTextY + 1);
	g->SetColor(Color(255, 255, 255));
	g->DrawString(aText, aTextX, aTextY);
}

int Board::GetRenderListCapacity() const
{
	// Per-object upper bounds include Boss parts, shadows, overlays and standalone effects.
	return 3 * mPlants.mSize + mCoins.mSize + 5 * mZombies.mSize + 2 * mProjectiles.mSize +
		mLawnMowers.mSize + mApp->mEffectSystem->mParticleHolder->mParticleSystems.mSize +
		mApp->mEffectSystem->mReanimationHolder->mReanimations.mSize + 2 * mGridItems.mSize +
		MAX_GRID_SIZE_Y + 16;
}

int Board::BuildRenderList(RenderItem* theRenderList, int theCapacity)
{
	// Reject undersized buffers before any append; fixed 2048-entry lists cannot hold dense waves.
	if (theRenderList == nullptr || theCapacity < GetRenderListCapacity()) return -1;
	// Clear the entire union, including the upper pointer bits on 64-bit Android.
	std::fill_n(theRenderList, GetRenderListCapacity(), RenderItem{});

	TodHesitationTrace("creating render list");

	RenderItem* aRenderList = theRenderList;
	int aRenderItemCount = 0;

	{
		Plant* aPlant = nullptr;
		while (IteratePlants(aPlant))
		{
			if (aPlant->mOnBungeeState == PlantOnBungeeState::NOT_ON_BUNGEE)
			{
				AddGameObjectRenderItemPlant(aRenderList, aRenderItemCount, RenderObjectType::RENDER_ITEM_PLANT, aPlant);

				if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN && aPlant->mPottedPlantIndex != -1)
				{
					RenderItem& aRenderItem = aRenderList[aRenderItemCount];
					aRenderItem.mRenderObjectType = RenderObjectType::RENDER_ITEM_PLANT_OVERLAY;
					aRenderItem.mZPos = MakeRenderOrder(RenderLayer::RENDER_LAYER_PARTICLE, 0, mY);
					aRenderItem.mPlant = aPlant;
					aRenderItemCount++;
				}

				if ((aPlant->mSeedType == SeedType::SEED_MAGNETSHROOM || aPlant->mSeedType == SeedType::SEED_GOLD_MAGNET) && aPlant->DrawMagnetItemsOnTop())
				{
					RenderItem& aRenderItem = aRenderList[aRenderItemCount];
					aRenderItem.mRenderObjectType = RenderObjectType::RENDER_ITEM_PLANT_MAGNET_ITEMS;
					aRenderItem.mZPos = MakeRenderOrder(RenderLayer::RENDER_LAYER_TOP, 0, -1);
					aRenderItem.mPlant = aPlant;
					aRenderItemCount++;
				}
			}
		}
	}
	{
		Coin* aCoin = nullptr;
		while (IterateCoins(aCoin))
		{
			AddGameObjectRenderItemCoin(aRenderList, aRenderItemCount, RenderObjectType::RENDER_ITEM_COIN, aCoin);
		}
	}
	{
		Zombie* aZombie = nullptr;
		while (IterateZombies(aZombie))
		{
			if (aZombie->mZombieType == ZombieType::ZOMBIE_BOSS)
			{
				AddBossRenderItem(aRenderList, aRenderItemCount, aZombie);
			}
			else
			{
				AddGameObjectRenderItemZombie(aRenderList, aRenderItemCount, RenderObjectType::RENDER_ITEM_ZOMBIE, aZombie);

				if (aZombie->HasShadow())
				{
					RenderItem& aRenderItem = aRenderList[aRenderItemCount];
					aRenderItem.mRenderObjectType = RenderObjectType::RENDER_ITEM_ZOMBIE_SHADOW;
					aRenderItem.mZPos = MakeRenderOrder(RenderLayer::RENDER_LAYER_GROUND, aZombie->mRow, 3);
					aRenderItem.mZombie = aZombie;
					aRenderItemCount++;
				}

				if (aZombie->mZombieType == ZombieType::ZOMBIE_BUNGEE)
				{
					RenderItem& aRenderItem = aRenderList[aRenderItemCount];
					aRenderItem.mRenderObjectType = RenderObjectType::RENDER_ITEM_ZOMBIE_BUNGEE_TARGET;
					aRenderItem.mZPos = MakeRenderOrder(RenderLayer::RENDER_LAYER_PROJECTILE, aZombie->mRow, 1);
					aRenderItem.mZombie = aZombie;
					aRenderItemCount++;
				}
			}
		}
	}
	{
		Projectile* aProjectile = nullptr;
		while (IterateProjectiles(aProjectile))
		{
			AddGameObjectRenderItemProjectile(aRenderList, aRenderItemCount, RenderObjectType::RENDER_ITEM_PROJECTILE, aProjectile);

			RenderItem& aRenderItem = aRenderList[aRenderItemCount];
			aRenderItem.mRenderObjectType = RenderObjectType::RENDER_ITEM_PROJECTILE_SHADOW;
			aRenderItem.mZPos = MakeRenderOrder(RenderLayer::RENDER_LAYER_GROUND, aProjectile->mRow, 3);
			aRenderItem.mProjectile = aProjectile;
			aRenderItemCount++;
		}
	}
	{
		LawnMower* aLawnMower = nullptr;
		while (IterateLawnMowers(aLawnMower))
		{
			RenderItem& aRenderItem = aRenderList[aRenderItemCount];
			aRenderItem.mRenderObjectType = RenderObjectType::RENDER_ITEM_MOWER;
			aRenderItem.mZPos = aLawnMower->mRenderOrder;
			aRenderItem.mMower = aLawnMower;
			aRenderItemCount++;
		}
	}
	{
		TodParticleSystem* aParticle = nullptr;
		while (IterateParticles(aParticle))
		{
			if (!aParticle->mIsAttachment)
			{
				RenderItem& aRenderItem = aRenderList[aRenderItemCount];
				aRenderItem.mRenderObjectType = RenderObjectType::RENDER_ITEM_PARTICLE;
				aRenderItem.mZPos = aParticle->mRenderOrder;
				aRenderItem.mParticleSytem = aParticle;
				aRenderItemCount++;
			}
		}
	}
	{
		Reanimation* aReanimation = nullptr;
		while (IterateReanimations(aReanimation))
		{
			if (!aReanimation->mIsAttachment)
			{
				RenderItem& aRenderItem = aRenderList[aRenderItemCount];
				aRenderItem.mRenderObjectType = RenderObjectType::RENDER_ITEM_REANIMATION;
				aRenderItem.mZPos = aReanimation->mRenderOrder;
				aRenderItem.mReanimation = aReanimation;
				aRenderItemCount++;
			}
		}
	}
	{
		GridItem* aGridItem = nullptr;
		while (IterateGridItems(aGridItem))
		{
			RenderItem& aRenderItem = aRenderList[aRenderItemCount];
			aRenderItem.mRenderObjectType = RenderObjectType::RENDER_ITEM_GRID_ITEM;
			aRenderItem.mZPos = aGridItem->mRenderOrder;
			aRenderItem.mGridItem = aGridItem;
			aRenderItemCount++;

			if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN && aGridItem->mGridItemType == GridItemType::GRIDITEM_STINKY)
			{
				RenderItem& aRenderItem = aRenderList[aRenderItemCount];
				aRenderItem.mRenderObjectType = RenderObjectType::RENDER_ITEM_GRID_ITEM_OVERLAY;
				aRenderItem.mZPos = MakeRenderOrder(RenderLayer::RENDER_LAYER_PARTICLE, 0, aGridItem->mPosY - 30.0f);
				aRenderItem.mGridItem = aGridItem;
				aRenderItemCount++;
			}
		}
	}
	for (int i = 0; i < MAX_GRID_SIZE_Y; i++)
	{
		if (mIceTimer[i])
		{
			RenderItem& aRenderItem = aRenderList[aRenderItemCount];
			aRenderItem.mRenderObjectType = RenderObjectType::RENDER_ITEM_ICE;
			aRenderItem.mBoardGridY = i;
			aRenderItem.mZPos = GetIceZPos(i);
			aRenderItemCount++;
		}
	}
	{
		int aZPos;
		if (mTimeStopCounter > 0)
		{
			aZPos = MakeRenderOrder(RenderLayer::RENDER_LAYER_ABOVE_UI, 0, 0);
		}
		else if (mApp->mGameScene == GameScenes::SCENE_PLAYING || mApp->mGameScene == GameScenes::SCENE_ZOMBIES_WON)
		{
			aZPos = MakeRenderOrder(RenderLayer::RENDER_LAYER_UI_BOTTOM, 0, 1);
		}
		else if (mCutScene->IsAfterSeedChooser() || mCutScene->IsInShovelTutorial() || mHelpIndex == AdviceType::ADVICE_CLICK_TO_CONTINUE)
		{
			aZPos = MakeRenderOrder(RenderLayer::RENDER_LAYER_UI_BOTTOM, 0, 1);
		}
		else
		{
			aZPos = MakeRenderOrder(RenderLayer::RENDER_LAYER_ABOVE_UI, 0, 0);
		}

		AddUIRenderItem(aRenderList, aRenderItemCount, RenderObjectType::RENDER_ITEM_BACKDROP, MakeRenderOrder(RenderLayer::RENDER_LAYER_UI_BOTTOM, 0, 0));
		AddUIRenderItem(aRenderList, aRenderItemCount, RenderObjectType::RENDER_ITEM_BOTTOM_UI, aZPos);
		AddUIRenderItem(aRenderList, aRenderItemCount, RenderObjectType::RENDER_ITEM_COIN_BANK, MakeRenderOrder(RenderLayer::RENDER_LAYER_COIN_BANK, 0, 0));
		AddUIRenderItem(aRenderList, aRenderItemCount, RenderObjectType::RENDER_ITEM_TOP_UI, MakeRenderOrder(RenderLayer::RENDER_LAYER_UI_TOP, 0, 0));
		AddUIRenderItem(aRenderList, aRenderItemCount, RenderObjectType::RENDER_ITEM_SCREEN_FADE, MakeRenderOrder(RenderLayer::RENDER_LAYER_SCREEN_FADE, 0, 0));
	}
	if (mApp->mGameScene == GameScenes::SCENE_ZOMBIES_WON)
	{
		int aZPos;
		if (StageHasRoof())
		{
			aZPos = MakeRenderOrder(RenderLayer::RENDER_LAYER_GRAVE_STONE, 0, 4);
		}
		else
		{
			aZPos = MakeRenderOrder(RenderLayer::RENDER_LAYER_GRAVE_STONE, 3, 2);
		}
		AddUIRenderItem(aRenderList, aRenderItemCount, RenderObjectType::RENDER_ITEM_DOOR_MASK, aZPos);
	}
	if (StageHasFog())
	{
		AddUIRenderItem(aRenderList, aRenderItemCount, RenderObjectType::RENDER_ITEM_FOG, MakeRenderOrder(RenderLayer::RENDER_LAYER_FOG, 0, 0));
	}
	if (mApp->IsStormyNightLevel() || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_RAINING_SEEDS)
	{
		AddUIRenderItem(aRenderList, aRenderItemCount, RenderObjectType::RENDER_ITEM_STORM, MakeRenderOrder(RenderLayer::RENDER_LAYER_FOG, 0, 3));
	}
	AddGameObjectRenderItemCursorPreview(aRenderList, aRenderItemCount, RenderObjectType::RENDER_ITEM_CURSOR_PREVIEW, mCursorPreview);

	return aRenderItemCount;
}

void Board::DrawGameObjects(Graphics* g)
{
	const int aCapacity = GetRenderListCapacity();
	// Local ownership also keeps nested resource-loading draws from invalidating this list.
	std::unique_ptr<RenderItem[]> aStorage(new RenderItem[aCapacity]);
	RenderItem* aRenderList = aStorage.get();
	const int aRenderItemCount = BuildRenderList(aRenderList, aCapacity);
	if (aRenderItemCount < 0) return;

	TodHesitationTrace("start sort");
	std::sort(aRenderList, aRenderList + aRenderItemCount, RenderItemSortFunc);

	TodHesitationTrace("end sort, start draw");
	auto drawWorldLabels = [&]() {
	// @pvz-online: 血量数字叠加层（画在全部渲染项之后，独立两个开关）
	if (gShowZombieHealthNumbers)
	{
		Zombie* aZombie = nullptr;
		while (IterateZombies(aZombie))
		{
			if (!aZombie->IsDeadOrDying())
			{
				// @pvz-online: 主体数字在底行；防具（头盔/盾牌/气球，>0 才算）自下往上依次叠行
				// （2026-10-04 用户指令：防具也显示血量）
				Rect aZombieRect = aZombie->GetZombieRect();
				int aLine = 0;
				DrawHealthNumberOverRect(g, aZombie->mBodyHealth, aZombieRect, aLine++);
				if (aZombie->mHelmHealth > 0)
					DrawHealthNumberOverRect(g, aZombie->mHelmHealth, aZombieRect, aLine++);
				if (aZombie->mShieldHealth > 0)
					DrawHealthNumberOverRect(g, aZombie->mShieldHealth, aZombieRect, aLine++);
				if (aZombie->mFlyingHealth > 0)
					DrawHealthNumberOverRect(g, aZombie->mFlyingHealth, aZombieRect, aLine++);
			}
		}
	}
	if (gShowPlantHealthNumbers)
	{
		Plant* aPlant = nullptr;
		while (IteratePlants(aPlant))
		{
			if (!aPlant->mDead)
			{
				DrawHealthNumberOverRect(g, aPlant->mPlantHealth, aPlant->GetPlantRect(), RunStacking::HealthLine(this,aPlant));
			}
		}
	}

	DrawRelayedZombieMarkers(g);
	};
	for (int i = 0; i < aRenderItemCount; i++)
	{
		RenderItem& aRenderItem = aRenderList[i];
        Observer::CaptureRenderItem(g, this, aRenderItem);
		switch (aRenderItem.mRenderObjectType)
		{
		case RenderObjectType::RENDER_ITEM_PLANT:
		{
			Plant* aPlant = aRenderItem.mPlant;
			if (aPlant->BeginDraw(g))
			{
				aPlant->Draw(g);
				aPlant->EndDraw(g);
			}
			break;
		}

		case RenderObjectType::RENDER_ITEM_PLANT_OVERLAY:
		{
			Plant* aPlant = aRenderItem.mPlant;
			if (aPlant->BeginDraw(g))
			{
				mApp->mZenGarden->DrawPlantOverlay(g, aPlant);
				aPlant->EndDraw(g);
			}
			break;
		}

		case RenderObjectType::RENDER_ITEM_PLANT_MAGNET_ITEMS:
		{
			Plant* aPlant = aRenderItem.mPlant;
			if (aPlant->BeginDraw(g))
			{
				aPlant->DrawMagnetItems(g);
				aPlant->EndDraw(g);
			}
			break;
		}

		case RenderObjectType::RENDER_ITEM_MOWER:
		{
			LawnMower* aLawnMower = aRenderItem.mMower;
			aLawnMower->Draw(g);
			break;
		}

		case RenderObjectType::RENDER_ITEM_ZOMBIE:
		{
			Zombie* aZombie = aRenderItem.mZombie;
			if (aZombie->BeginDraw(g))
			{
				aZombie->Draw(g);
				aZombie->EndDraw(g);
			}
			break;
		}

		case RenderObjectType::RENDER_ITEM_ZOMBIE_SHADOW:
		{
			Zombie* aZombie = aRenderItem.mZombie;
			if (aZombie->BeginDraw(g))
			{
				aZombie->DrawShadow(g);
				aZombie->EndDraw(g);
			}
			break;
		}

		case RenderObjectType::RENDER_ITEM_ZOMBIE_BUNGEE_TARGET:
		{
			Zombie* aZombie = aRenderItem.mZombie;
			aZombie->DrawBungeeTarget(g);
			break;
		}

		case RenderObjectType::RENDER_ITEM_BOSS_PART:
		{
			Zombie* aBossZombie = GetBossZombie();
			if (aBossZombie && aBossZombie->BeginDraw(g))
			{
				aBossZombie->DrawBossPart(g, aRenderItem.mBossPart);
				aBossZombie->EndDraw(g);
			}
			break;
		}

		case RenderObjectType::RENDER_ITEM_COIN:
		{
			Coin* aCoin = aRenderItem.mCoin;
			if (aCoin->BeginDraw(g))
			{
				aCoin->Draw(g);
				aCoin->EndDraw(g);
			}
			break;
		}

		case RenderObjectType::RENDER_ITEM_PROJECTILE:
		{
			Projectile* aProjectile = aRenderItem.mProjectile;
			if (aProjectile->BeginDraw(g))
			{
				aProjectile->Draw(g);
				aProjectile->EndDraw(g);
			}
			break;
		}

		case RenderObjectType::RENDER_ITEM_PROJECTILE_SHADOW:
		{
			Projectile* aProjectile = aRenderItem.mProjectile;
			if (aProjectile->BeginDraw(g))
			{
				aProjectile->DrawShadow(g);
				aProjectile->EndDraw(g);
			}
			break;
		}

		case RenderObjectType::RENDER_ITEM_CURSOR_PREVIEW:
		{
			CursorPreview* aCursorPreview = aRenderItem.mCursorPreview;
			if (aCursorPreview->BeginDraw(g))
			{
				aCursorPreview->Draw(g);
				aCursorPreview->EndDraw(g);
			}
			break;
		}
		
		case RenderObjectType::RENDER_ITEM_GRID_ITEM:
		{
			GridItem* aGridItem = aRenderItem.mGridItem;
			aGridItem->DrawGridItem(g);
			break;
		}

		case RenderObjectType::RENDER_ITEM_GRID_ITEM_OVERLAY:
		{
			GridItem* aGridItem = aRenderItem.mGridItem;
			aGridItem->DrawGridItemOverlay(g);
			break;
		}

		case RenderObjectType::RENDER_ITEM_ICE:
			DrawIce(g, aRenderItem.mBoardGridY);
			break;

		case RenderObjectType::RENDER_ITEM_PARTICLE:
		{
			TodParticleSystem* aParticle = aRenderItem.mParticleSytem;
			aParticle->Draw(g);
			break;
		}

		case RenderObjectType::RENDER_ITEM_REANIMATION:
		{
			Reanimation* aReanimation = aRenderItem.mReanimation;
			aReanimation->Draw(g);
			break;
		}

		case RenderObjectType::RENDER_ITEM_COIN_BANK:
			DrawUICoinBank(g);
			break;

		case RenderObjectType::RENDER_ITEM_BACKDROP:
			DrawBackdrop(g);
			break;

		case RenderObjectType::RENDER_ITEM_DOOR_MASK:
			DrawHouseDoorTop(g);
			break;

		case RenderObjectType::RENDER_ITEM_BOTTOM_UI:
			DrawUIBottom(g);
			break;
		
		case RenderObjectType::RENDER_ITEM_TOP_UI:
			drawWorldLabels(); // World labels remain below controls and screen fades.
			DrawUITop(g);
			break;
			
		case RenderObjectType::RENDER_ITEM_FOG:
			DrawFog(g);
			break;

		case RenderObjectType::RENDER_ITEM_STORM:
			mChallenge->DrawWeather(g);
			break;
		
		case RenderObjectType::RENDER_ITEM_SCREEN_FADE:
			DrawFadeOut(g);
			break;

		default:
			TOD_ASSERT();
			break;
		}
	}


	TodHesitationTrace("end draw");
}

//0x4173C0
bool Board::HasProgressMeter()
{
    if (IsRunBossFinale()) return true;
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED || 
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED_TWIST || 
		mApp->IsFinalBossLevel() || 
		mApp->IsSlotMachineLevel() || 
		mApp->IsSquirrelLevel() || 
		mApp->IsIZombieLevel())
		return true;

	if (mProgressMeterWidth == 0)
		return false;

	if (mApp->IsContinuousChallenge() || 
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN || 
		mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM || 
		mApp->IsScaryPotterLevel())
		return false;

	return true;
}

//0x417450
bool Board::ProgressMeterHasFlags()
{
	if (mApp->IsFirstTimeAdventureMode() && mLevel == 1)
		return false;

	if (mApp->IsWhackAZombieLevel() ||
		mApp->IsFinalBossLevel() ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED_TWIST ||
		mApp->IsSlotMachineLevel() ||
		mApp->IsSquirrelLevel() ||
		mApp->IsIZombieLevel())
		return false;

	return true;
}

//0x417500
// GOTY @Patoke: 0x419E30
void Board::DrawProgressMeter(Graphics* g)
{
    if (IsRunBossFinale()) {
        auto* boss = GetBossZombie();
        const int maximum = boss ? boss->mBodyMaxHealth : 0;
        const int remaining = boss && !boss->IsDeadOrDying() ? boss->mBodyHealth : 0;
        g->DrawImageCel(Sexy::IMAGE_FLAGMETER, 600, 575, 0);
        g->SetColor(Color(80, 175, 65));
        if (maximum > 0)
            g->FillRect(608, 580, static_cast<int>(143LL * remaining / maximum), 12);
        const auto label = std::to_string(remaining) + "/" + std::to_string(maximum);
        TodDrawString(g, label, 679, 590, Sexy::FONT_DWARVENTODCRAFT12, Color(255,255,255),
            DrawStringJustification::DS_ALIGN_CENTER);
        return;
    }
	if (!HasProgressMeter())
		return;

	// ====================================================================================================
	// ▲ 绘制进度条进度部分的贴图
	// ====================================================================================================
	g->DrawImageCel(Sexy::IMAGE_FLAGMETER, 600, 575, 0);
	int aCelWidth = Sexy::IMAGE_FLAGMETER->GetCelWidth();
	int aCelHeight = Sexy::IMAGE_FLAGMETER->GetCelHeight();
	int aClipWidth = TodAnimateCurve(0, PROGRESS_METER_COUNTER, mProgressMeterWidth, 0, 143, TodCurves::CURVE_LINEAR);
	Rect aSrcRect(aCelWidth - aClipWidth - 7, aCelHeight, aClipWidth, aCelHeight);
	Rect aDstRect(aCelWidth - aClipWidth + 593, 575, aClipWidth, aCelHeight);
	g->DrawImage(Sexy::IMAGE_FLAGMETER, aDstRect, aSrcRect);
	
	// ====================================================================================================
	// ▲ 根据不同关卡，绘制进度条上的文字或旗帜
	// ====================================================================================================
	int aPosX = aCelWidth / 2 + 600;
	Color aColor(224, 187, 98);
	// @Patoke: updated these
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED_TWIST)
	{
		SexyString aMatchStr = StrFormat(_S("%d/%d %s"), mChallenge->mChallengeScore, 75, TodStringTranslate(_S("[MATCHES]")).c_str());
		TodDrawString(g, aMatchStr, aPosX, 589, Sexy::FONT_DWARVENTODCRAFT12, aColor, DrawStringJustification::DS_ALIGN_CENTER);
	}
	else if (mApp->IsSquirrelLevel())
	{
		SexyString aMatchStr = StrFormat(_S("%d/%d %s"), mChallenge->mChallengeScore, 7, TodStringTranslate(_S("[SQUIRRELS]")).c_str());
		TodDrawString(g, aMatchStr, aPosX, 589, Sexy::FONT_DWARVENTODCRAFT12, aColor, DrawStringJustification::DS_ALIGN_CENTER);
	}
	else if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_SLOT_MACHINE)
	{
		int aSunMoney = ClampInt(mSunMoney, 0, 2000);
		SexyString aMatchStr = StrFormat(_S("%d/%d %s"), aSunMoney, 2000, TodStringTranslate(_S("[SUN]")).c_str());
		TodDrawString(g, aMatchStr, aPosX, 589, Sexy::FONT_DWARVENTODCRAFT12, aColor, DrawStringJustification::DS_ALIGN_CENTER);
	}
	else if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZOMBIQUARIUM)
	{
		int aSunMoney = ClampInt(mSunMoney, 0, 1000);
		SexyString aMatchStr = StrFormat(_S("%d/%d %s"), aSunMoney, 1000, TodStringTranslate(_S("[SUN]")).c_str());
		TodDrawString(g, aMatchStr, aPosX, 589, Sexy::FONT_DWARVENTODCRAFT12, aColor, DrawStringJustification::DS_ALIGN_CENTER);
	}
	else if (mApp->IsIZombieLevel())
	{
		SexyString aMatchStr = StrFormat(_S("%d/%d %s"), mChallenge->mChallengeScore, 5, TodStringTranslate(_S("[BRAINS]")).c_str());
		TodDrawString(g, aMatchStr, aPosX, 589, Sexy::FONT_DWARVENTODCRAFT12, aColor, DrawStringJustification::DS_ALIGN_CENTER);
	}
	else if (ProgressMeterHasFlags())
	{
		int aNumWavesPerFlag = GetNumWavesPerFlag();
		int aNumFlagWaves = mNumWaves / aNumWavesPerFlag;
		int aFlagsPosEnd = 590 + aCelWidth;  // 旗帜区域的右界横坐标
		for (int aFlagWave = 1; aFlagWave <= aNumFlagWaves; aFlagWave++)
		{
			// 取得旗帜升起时的高度偏移
			int aHeight = 0;
			int aTotalWavesAtFlag = aFlagWave * aNumWavesPerFlag;
			if (aTotalWavesAtFlag < mCurrentWave)
			{
				aHeight = 14;
			}
			else if (aTotalWavesAtFlag == mCurrentWave)
			{
				aHeight = TodAnimateCurve(100, 0, mFlagRaiseCounter, 0, 14, TodCurves::CURVE_LINEAR);
			}
			// 计算旗帜的横坐标
			int aPosX = TodAnimateCurve(0, mNumWaves, aTotalWavesAtFlag, aFlagsPosEnd, 606, TodCurves::CURVE_LINEAR);
			// 绘制旗杆
			g->DrawImageCel(Sexy::IMAGE_FLAGMETERPARTS, aPosX, 571, 1, 0);
			// 绘制旗帜
			g->DrawImageCel(Sexy::IMAGE_FLAGMETERPARTS, aPosX, 572 - aHeight, 2, 0);
		}
	}

	// ====================================================================================================
	// ▲ 绘制进度条的额外部分
	// ====================================================================================================
	// 绘制“关卡进程”的小牌子
	g->DrawImage(Sexy::IMAGE_FLAGMETERLEVELPROGRESS, 638, 589);
	// 判断是否需要绘制进度条当前位置处的小僵尸头，不需要则直接返回
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED || 
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED_TWIST ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZOMBIQUARIUM || 
		mApp->IsSquirrelLevel() || 
		mApp->IsSlotMachineLevel() ||
		mApp->IsIZombieLevel() || 
		mApp->IsFinalBossLevel())
		return;
	// 绘制僵尸头
	int aHeadProgress = TodAnimateCurve(0, 150, mProgressMeterWidth, 0, 135, CURVE_LINEAR);
	g->DrawImageCel(Sexy::IMAGE_FLAGMETERPARTS, aCelWidth - aHeadProgress + 580, 572, 0, 0);
}

//0x417C80
void Board::DrawHouseDoorBottom(Graphics* g)
{
	switch (mBackground)
	{
	case BackgroundType::BACKGROUND_1_DAY:		g->DrawImage(Sexy::IMAGE_BACKGROUND1_GAMEOVER_INTERIOR_OVERLAY, -126, 225);		break;
	case BackgroundType::BACKGROUND_2_NIGHT:	g->DrawImage(Sexy::IMAGE_BACKGROUND2_GAMEOVER_INTERIOR_OVERLAY, -125, 196);		break;
	case BackgroundType::BACKGROUND_3_POOL:		g->DrawImage(Sexy::IMAGE_BACKGROUND3_GAMEOVER_INTERIOR_OVERLAY, -171, 241);		break;
	case BackgroundType::BACKGROUND_4_FOG:		g->DrawImage(Sexy::IMAGE_BACKGROUND4_GAMEOVER_INTERIOR_OVERLAY, -172, 246);		break;
	default:																													break;
	}
}

//0x417CF0
void Board::DrawHouseDoorTop(Graphics* g)
{
	switch (mBackground)
	{
	case BackgroundType::BACKGROUND_1_DAY:		g->DrawImage(Sexy::IMAGE_BACKGROUND1_GAMEOVER_MASK, -130, 202);		break;
	case BackgroundType::BACKGROUND_2_NIGHT:	g->DrawImage(Sexy::IMAGE_BACKGROUND2_GAMEOVER_MASK, -128, 207);		break;
	case BackgroundType::BACKGROUND_3_POOL:		g->DrawImage(Sexy::IMAGE_BACKGROUND3_GAMEOVER_MASK, -172, 234);		break;
	case BackgroundType::BACKGROUND_4_FOG:		g->DrawImage(Sexy::IMAGE_BACKGROUND4_GAMEOVER_MASK, -173, 133);		break;
	case BackgroundType::BACKGROUND_5_ROOF:		g->DrawImage(Sexy::IMAGE_BACKGROUND5_GAMEOVER_MASK, -220, 81);		break;
	case BackgroundType::BACKGROUND_6_BOSS:		g->DrawImage(Sexy::IMAGE_BACKGROUND6_GAMEOVER_MASK, -220, 81);		break;
	default:																										break;
	}
}

//0x417DA0
// GOTY @Patoke: 0x41A700
void Board::DrawLevel(Graphics* g)
{
    if (IsRunBossFinale()) {
        const auto label = std::string(ModText::Tr("终章 第 ", "Finale Level ")) + std::to_string(mApp->GetRunState()->GetPlayingLevelIndex() + 1) + ModText::Tr(" 关", "");
        const auto text = ModText::WideFromUtf8(label.c_str());
        auto* font = ModText::GetFont(14, false);
        ModText::DrawTextWide(g, font, 593 - ModText::TextWidth(font, text), 595 - ModText::Ascent(font),
            text, Color(224,187,98), g->mClipRect);
        return;
    }
	// @pvz-online: 无尽档显示当前关卡数（2026-10-12 用户令）：原行画 "LEVEL 3-1"（引擎原型
	// 关号——无尽锁场景后只在 5 个原型里循环，看不出打到第几关）。显示「无尽 第 n 关」
	//（n = 闯关关序号，1 起；补发追赶期间 = 目标关，同 GetPlayingLevelIndex 口径）。
	// 中文档宽字符直绘、英文档回落位图（同 AwardScreen / DrawWatchNotice 的中英分派口径）。
	// 其余模式一字不动。
	RunState* aRunState = mApp->GetRunState();
	if (aRunState != nullptr && aRunState->IsEndless())
	{
		int aShownLevel = aRunState->GetPlayingLevelIndex() + 1;
		int aPosX = HasProgressMeter() ? 593 : 780;
		int aPosY = 595;
		if (ModText::IsChinese())
		{
			char aBuffer[64];
			snprintf(aBuffer, sizeof(aBuffer), "无尽 第 %d 关", aShownLevel);
			std::wstring aText = ModText::WideFromUtf8(aBuffer);
			ModText::Font* aFont = ModText::GetFont(16, false);
			int aTextW = ModText::TextWidth(aFont, aText);
			ModText::DrawTextWide(g, aFont, aPosX - aTextW, aPosY - ModText::Ascent(aFont),
				aText, Color(224, 187, 98), g->mClipRect);
		}
		else
		{
			TodDrawString(g, StrFormat("Endless Level %d", aShownLevel), aPosX, aPosY,
				Sexy::FONT_HOUSEOFTERROR16, Color(224, 187, 98), DrawStringJustification::DS_ALIGN_RIGHT);
		}
		return;
	}

	// ====================================================================================================
	// ▲ 获取完整的关卡名称的字符串
	// ====================================================================================================
	SexyString aLevelStr;
	if (mApp->IsAdventureMode())
	{
		aLevelStr = TodStringTranslate(_S("[LEVEL]")) + _S(" ") + mApp->GetStageString(mLevel);
	}
	else
	{
		aLevelStr = mApp->GetCurrentChallengeDef().mChallengeName;
		if (mApp->IsSurvivalMode() || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND)
		{
			int aFlags = GetSurvivalFlagsCompleted();
			if (aFlags > 0)
			{
				SexyString aFlagStr = mApp->Pluralize(aFlags, _S("[ONE_FLAG]"), _S("[COUNT_FLAGS]"));
				SexyString aCompletedStr = TodReplaceString(_S("[FLAGS_COMPLETED]"), _S("{FLAGS}"), aFlagStr);
				aLevelStr = StrFormat(_S("%s - %s"), TodStringTranslate(aLevelStr).c_str(), aCompletedStr.c_str());
			}
		}
		else if (mApp->IsEndlessIZombie(mApp->mGameMode) || mApp->IsEndlessScaryPotter(mApp->mGameMode))
		{
			int aStreak = mChallenge->mSurvivalStage;
			if (mNextSurvivalStageCounter > 0)
			{
				aStreak++;
			}
			if (aStreak > 0)
			{
				SexyString aStreakStr = TodReplaceNumberString(_S("[ENDLESS_STREAK]"), _S("{STREAK}"), aStreak);
				aLevelStr = StrFormat(_S("%s - %s"), TodStringTranslate(aLevelStr).c_str(), aStreakStr.c_str());
			}
		}
	}
	
	// ====================================================================================================
	// ▲ 正式开始绘制关卡名称字符串
	// ====================================================================================================
	int aPosX = 780;
	int aPosY = 595;
	if (HasProgressMeter())
	{
		aPosX = 593;
	}
	if (mChallenge->mChallengeState == ChallengeState::STATECHALLENGE_ZEN_FADING)
	{
		aPosY += TodAnimateCurve(50, 0, mChallenge->mChallengeStateCounter, 0, 50, TodCurves::CURVE_EASE_IN_OUT);
	}
	TodDrawString(g, aLevelStr, aPosX, aPosY, Sexy::FONT_HOUSEOFTERROR16, Color(224, 187, 98), DrawStringJustification::DS_ALIGN_RIGHT);
}

//0x4182D0
void Board::DrawZenWheelBarrowButton(Graphics* g, int theOffsetY)
{
	Rect aButtonRect = GetShovelButtonRect();
	GetZenButtonRect(GameObjectType::OBJECT_TYPE_WHEELBARROW, aButtonRect);
	PottedPlant* aPlant = mApp->mZenGarden->GetPottedPlantInWheelbarrow();
	if (aPlant && mCursorObject->mCursorType != CursorType::CURSOR_TYPE_PLANT_FROM_WHEEL_BARROW)
	{
		if (mChallenge->mChallengeState == ChallengeState::STATECHALLENGE_ZEN_FADING)
		{
			g->DrawImage(Sexy::IMAGE_ZEN_WHEELBARROW, aButtonRect.mX - 7, aButtonRect.mY + theOffsetY - 3);
		}
		else
		{
			g->DrawImage(Sexy::IMAGE_ZEN_WHEELBARROW, aButtonRect.mX - 7, aButtonRect.mY + theOffsetY + 4);
		}

		if (aPlant->mPlantAge == PottedPlantAge::PLANTAGE_SMALL)
		{
			mApp->mZenGarden->DrawPottedPlant(g, aButtonRect.mX + 23, aButtonRect.mY + theOffsetY - 8, aPlant, 0.6f, true);
		}
		else if (aPlant->mPlantAge == PottedPlantAge::PLANTAGE_MEDIUM)
		{
			mApp->mZenGarden->DrawPottedPlant(g, aButtonRect.mX + 28, aButtonRect.mY + theOffsetY + 2, aPlant, 0.5f, true);
		}
		else
		{
			mApp->mZenGarden->DrawPottedPlant(g, aButtonRect.mX + 34, aButtonRect.mY + theOffsetY + 12, aPlant, 0.4f, true);
		}
	}
	else
	{
		g->DrawImage(Sexy::IMAGE_ZEN_WHEELBARROW, aButtonRect.mX - 7, aButtonRect.mY + theOffsetY - 3);
	}
}

//0x418500
void Board::DrawZenButtons(Graphics* g)
{
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
		mApp->mZenGarden->DrawGardenPages(g);
	int aOffsetY = 0;
	if (mChallenge->mChallengeState == ChallengeState::STATECHALLENGE_ZEN_FADING)
	{
		aOffsetY = TodAnimateCurve(50, 0, mChallenge->mChallengeStateCounter, 0, -72, TodCurves::CURVE_EASE_IN_OUT);
	}

	for (GameObjectType aTool = GameObjectType::OBJECT_TYPE_WATERING_CAN; aTool <= GameObjectType::OBJECT_TYPE_NEXT_GARDEN; aTool = (GameObjectType)(aTool + 1))
	{
		if (!CanUseGameObject(aTool))
			continue;

		Rect aButtonRect = GetShovelButtonRect();
		if (aTool == GameObjectType::OBJECT_TYPE_NEXT_GARDEN)
		{
			aButtonRect.mX = 564;
			if (!mMenuButton->mBtnNoDraw)
			{
				g->DrawImage(Sexy::IMAGE_ZEN_NEXTGARDEN, aButtonRect.mX + 2, aButtonRect.mY + aOffsetY);
			}
		}
		else
		{
			GetZenButtonRect(aTool, aButtonRect);
			g->DrawImage(Sexy::IMAGE_SHOVELBANK, aButtonRect.mX, aButtonRect.mY + aOffsetY);
			if ((int)mCursorObject->mCursorType == (int)CursorType::CURSOR_TYPE_WATERING_CAN + (int)aTool - 6)
			{
				continue;  // 如果工具正在被手持，则跳过绘制
			}

			if (aTool == GameObjectType::OBJECT_TYPE_WATERING_CAN)
			{
				if (mApp->mPlayerInfo->mPurchases[(int)StoreItem::STORE_ITEM_GOLD_WATERINGCAN])
				{
					g->DrawImage(Sexy::IMAGE_WATERINGCANGOLD, aButtonRect.mX - 2, aButtonRect.mY + aOffsetY - 6);
				}
				else
				{
					g->DrawImage(Sexy::IMAGE_WATERINGCAN, aButtonRect.mX - 2, aButtonRect.mY + aOffsetY - 6);
				}
			}
			else if (aTool == GameObjectType::OBJECT_TYPE_FERTILIZER)
			{
				int aCharges = mApp->mPlayerInfo->mPurchases[(int)StoreItem::STORE_ITEM_FERTILIZER] - PURCHASE_COUNT_OFFSET;
				if (aCharges == 0)
				{
					g->SetColorizeImages(true);
					g->SetColor(Color(96, 96, 96));
				}
				else if (mTutorialState == TutorialState::TUTORIAL_ZEN_GARDEN_FERTILIZE_PLANTS)
				{
					g->SetColorizeImages(true);
					g->SetColor(GetFlashingColor(mMainCounter, 75));
				}
				g->DrawImage(Sexy::IMAGE_FERTILIZER, aButtonRect.mX - 6, aButtonRect.mY + aOffsetY - 7);
				g->SetColorizeImages(false);

				SexyString aChargeString = StrFormat(_S("x%d"), aCharges);
				TodDrawString(g, aChargeString, aButtonRect.mX + 64, aButtonRect.mY + aOffsetY + 65, Sexy::FONT_HOUSEOFTERROR16, Color::White, DS_ALIGN_RIGHT);
			}
			else if (aTool == GameObjectType::OBJECT_TYPE_BUG_SPRAY)
			{
				int aCharges = mApp->mPlayerInfo->mPurchases[(int)StoreItem::STORE_ITEM_BUG_SPRAY] - PURCHASE_COUNT_OFFSET;
				if (aCharges == 0)
				{
					g->SetColorizeImages(true);
					g->SetColor(Color(128, 128, 128));
				}
				g->DrawImage(Sexy::IMAGE_REANIM_ZENGARDEN_BUGSPRAY_BOTTLE, aButtonRect.mX, aButtonRect.mY + aOffsetY - 1);
				g->SetColorizeImages(false);

				SexyString aChargeString = StrFormat(_S("x%d"), aCharges);
				TodDrawString(g, aChargeString, aButtonRect.mX + 64, aButtonRect.mY + aOffsetY + 65, Sexy::FONT_HOUSEOFTERROR16, Color::White, DS_ALIGN_RIGHT);
			}
			else if (aTool == GameObjectType::OBJECT_TYPE_PHONOGRAPH)
			{
				g->DrawImage(Sexy::IMAGE_PHONOGRAPH, aButtonRect.mX + 2, aButtonRect.mY + aOffsetY + 2);
			}
			else if (aTool == GameObjectType::OBJECT_TYPE_CHOCOLATE)
			{
				int aCharges = mApp->mPlayerInfo->mPurchases[(int)StoreItem::STORE_ITEM_CHOCOLATE] - PURCHASE_COUNT_OFFSET;
				if (aCharges == 0)
				{
					g->SetColorizeImages(true);
					g->SetColor(Color(128, 128, 128));
				}
				g->DrawImage(Sexy::IMAGE_CHOCOLATE, aButtonRect.mX + 6, aButtonRect.mY + aOffsetY + 4);
				g->SetColorizeImages(false);

				SexyString aChargeString = StrFormat(_S("x%d"), aCharges);
				TodDrawString(g, aChargeString, aButtonRect.mX + 64, aButtonRect.mY + aOffsetY + 65, Sexy::FONT_HOUSEOFTERROR16, Color::White, DS_ALIGN_RIGHT);
			}
			else if (aTool == GameObjectType::OBJECT_TYPE_GLOVE)
			{
				if (mCursorObject->mCursorType != CursorType::CURSOR_TYPE_PLANT_FROM_GLOVE && 
					mCursorObject->mCursorType != CursorType::CURSOR_TYPE_PLANT_FROM_WHEEL_BARROW)
				{
					g->DrawImage(Sexy::IMAGE_ZEN_GARDENGLOVE, aButtonRect.mX - 6, aButtonRect.mY + aOffsetY - 4);
				}
			}
			else if (aTool == GameObjectType::OBJECT_TYPE_MONEY_SIGN)
			{
				g->DrawImage(Sexy::IMAGE_ZEN_MONEYSIGN, aButtonRect.mX - 5, aButtonRect.mY + aOffsetY - 4);
			}
			else if (aTool == GameObjectType::OBJECT_TYPE_WHEELBARROW)
			{
				DrawZenWheelBarrowButton(g, aOffsetY);
			}
			else if (aTool == GameObjectType::OBJECT_TYPE_TREE_FOOD)
			{
				int aCharges = mApp->mPlayerInfo->mPurchases[(int)StoreItem::STORE_ITEM_TREE_FOOD] - PURCHASE_COUNT_OFFSET;
				if (aCharges <= 0)
				{
					g->SetColorizeImages(true);
					g->SetColor(Color(128, 128, 128));
					aCharges = 0;
				}
				if (!mChallenge->TreeOfWisdomCanFeed())
				{
					g->SetColorizeImages(true);
					g->SetColor(Color(128, 128, 128));
				}
				g->DrawImage(Sexy::IMAGE_TREEFOOD, aButtonRect.mX - 6, aButtonRect.mY + aOffsetY - 7);
				g->SetColorizeImages(false);

				SexyString aChargeString = StrFormat(_S("x%d"), aCharges);
				TodDrawString(g, aChargeString, aButtonRect.mX + 64, aButtonRect.mY + aOffsetY + 65, Sexy::FONT_HOUSEOFTERROR16, Color::White, DS_ALIGN_RIGHT);
			}
		}
	}
}

//0x418B70
void Board::DrawShovel(Graphics* g)
{
	if (mApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN && mApp->mGameMode != GameMode::GAMEMODE_TREE_OF_WISDOM)
	{
		if (mShowShovel)
		{
			Rect aShovelRect = GetShovelButtonRect();
			g->DrawImage(Sexy::IMAGE_SHOVELBANK,aShovelRect,Rect(0,0,Sexy::IMAGE_SHOVELBANK->mWidth,Sexy::IMAGE_SHOVELBANK->mHeight));

			if (mCursorObject->mCursorType != CursorType::CURSOR_TYPE_SHOVEL)
			{
				if (mChallenge->mChallengeState == (ChallengeState)15)
				{
					g->SetColorizeImages(true);
					g->SetColor(GetFlashingColor(mMainCounter, 75));
				}
				if(aShovelRect.mWidth==48) {
                    auto* image=Sexy::IMAGE_SHOVEL;float scale=std::min(48.0f/image->mWidth,70.0f/image->mHeight);
                    int width=(int)(image->mWidth*scale),height=(int)(image->mHeight*scale);
                    g->DrawImage(image,Rect(aShovelRect.mX+(48-width)/2,aShovelRect.mY+4,width,height),Rect(0,0,image->mWidth,image->mHeight));
                } else g->DrawImage(Sexy::IMAGE_SHOVEL,aShovelRect.mX-7,aShovelRect.mY-3);
				g->SetColorizeImages(false);
			}
			DrawKeyboardHint(g, -1, aShovelRect.mX + 5, aShovelRect.mY + 14);
		}
	}

	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN || mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM)
	{
		DrawZenButtons(g);
	}
}

//0x418C70
void Board::DrawDebugText(Graphics* g)
{
	SexyString aText;

	switch (mDebugTextMode)
	{
	case DebugTextMode::DEBUG_TEXT_NONE:
		break;

	case DebugTextMode::DEBUG_TEXT_ZOMBIE_SPAWN:
	{
		int aTime = mZombieCountDownStart - mZombieCountDown;
		float aCountDownFraction = (float)aTime / (float)mZombieCountDownStart;

		aText += StrFormat(_S("ZOMBIE SPAWNING DEBUG\n"));
		aText += StrFormat(_S("CurrentWave: %d of %d\n"), mCurrentWave, mNumWaves);
		aText += StrFormat(_S("TimeSinseLastSpawn: %d %s\n"), aTime, aTime > 400 ? _S("") : _S("(too soon)"));
		aText += StrFormat(_S("ZombieCountDown: %d/%d (%.0f%%)\n"), mZombieCountDown, mZombieCountDownStart, aCountDownFraction);

		if (mWaveHealth.next != -1)
		{
			int64_t aTotalHealth = TotalZombiesHealthInWave(mCurrentWave - 1);
			int64_t aHealthRange = std::max<int64_t>(mWaveHealth.start - mWaveHealth.next, 1);
			float aHealthFraction = (float)(mWaveHealth.next - aTotalHealth + aHealthRange) / (float)aHealthRange;
			aText += StrFormat(_S("ZombieHealth: CurZombieHealth %lld trigger %lld (%.0f%%)\n"), static_cast<long long>(aTotalHealth), static_cast<long long>(mWaveHealth.next), aHealthFraction * 100);
		}
		else
		{
			aText += StrFormat(_S("ZombieHealth: before first wave\n"));
		}

		if (mHugeWaveCountDown > 0)
		{
			aText += StrFormat(_S("HugeWaveCountDown: %d\n"), mHugeWaveCountDown);
		}

		Zombie* aBossZombie = GetBossZombie();
		if (aBossZombie)
		{
			aText += StrFormat(_S("\nSpawn: %d\n"), aBossZombie->mSummonCounter);
			aText += StrFormat(_S("Stomp: %d\n"), aBossZombie->mBossStompCounter);
			aText += StrFormat(_S("Bungee: %d\n"), aBossZombie->mBossBungeeCounter);
			aText += StrFormat(_S("Head: %d\n"), aBossZombie->mBossHeadCounter);
			aText += StrFormat(_S("Health: %d of %d\n"), aBossZombie->mBodyHealth, aBossZombie->mBodyMaxHealth);
		}

		break;
	}

	case DebugTextMode::DEBUG_TEXT_MUSIC:
	{
		aText += StrFormat(_S("MUSIC DEBUG\n"));
		aText += StrFormat(_S("CurrentWave: %d of %d\n"), mCurrentWave, mNumWaves);

		if (mApp->mMusic->mCurMusicFileMain == MusicFile::MUSIC_FILE_NONE)
		{
			aText += StrFormat(_S("No music"));
		}
		else
		{
			aText += StrFormat(_S("Music Burst: "));

			if (mApp->mMusic->mMusicBurstState == MusicBurstState::MUSIC_BURST_OFF)
			{
				aText += StrFormat(_S("Off"));
			}
			else if (mApp->mMusic->mMusicBurstState == MusicBurstState::MUSIC_BURST_STARTING)
			{
				aText += StrFormat(_S("Starting %d/%d"), mApp->mMusic->mBurstStateCounter, 400);
			}
			else if (mApp->mMusic->mMusicBurstState == MusicBurstState::MUSIC_BURST_ON)
			{
				aText += StrFormat(_S("On at least until %d/%d"), mApp->mMusic->mBurstStateCounter, 800);
			}
			else if (mApp->mMusic->mMusicBurstState == MusicBurstState::MUSIC_BURST_FINISHING)
			{
				aText += StrFormat(_S("Finishing %d/%d"), mApp->mMusic->mBurstStateCounter, 400);
			}

			if (mApp->mMusic->mMusicDrumsState == MusicDrumsState::MUSIC_DRUMS_OFF)
			{
				aText += StrFormat(_S(", Drums off"));
			}
			else if (mApp->mMusic->mMusicDrumsState == MusicDrumsState::MUSIC_DRUMS_ON_QUEUED)
			{
				aText += StrFormat(_S(", Drums queued on"));
			}
			else if (mApp->mMusic->mMusicDrumsState == MusicDrumsState::MUSIC_DRUMS_ON)
			{
				aText += StrFormat(_S(", Drums on"));
			}
			else if (mApp->mMusic->mMusicDrumsState == MusicDrumsState::MUSIC_DRUMS_OFF_QUEUED)
			{
				aText += StrFormat(_S(", Drums queued off"));
			}
			else if (mApp->mMusic->mMusicDrumsState == MusicDrumsState::MUSIC_DRUMS_FADING)
			{
				aText += StrFormat(_S(", Drums fading off %d/%d"), mApp->mMusic->mDrumsStateCounter, 50);
			}
			aText += StrFormat(_S("\n"));

			int aPackedOrderMain = mApp->mMusic->GetMusicOrder(mApp->mMusic->mCurMusicFileMain);
			int aCurrentOrder = LOWORD(aPackedOrderMain);
			aText += StrFormat(_S("Music order %02d row %02d\n"), LOWORD(aPackedOrderMain), HIWORD(aPackedOrderMain) / 4);
			if (mApp->mMusic->mCurMusicTune == MusicTune::MUSIC_TUNE_DAY_GRASSWALK ||
				mApp->mMusic->mCurMusicTune == MusicTune::MUSIC_TUNE_POOL_WATERYGRAVES ||
				mApp->mMusic->mCurMusicTune == MusicTune::MUSIC_TUNE_FOG_RIGORMORMIST ||
				mApp->mMusic->mCurMusicTune == MusicTune::MUSIC_TUNE_ROOF_GRAZETHEROOF)
			{
				int aPackedOrderHihats = mApp->mMusic->GetMusicOrder(mApp->mMusic->mCurMusicFileHihats);
				int aPackedOrderDrums = mApp->mMusic->GetMusicOrder(mApp->mMusic->mCurMusicFileDrums);
				if (aCurrentOrder == LOWORD(aPackedOrderHihats) && aCurrentOrder == LOWORD(aPackedOrderDrums))
				{
					int aDiffHihats = HIWORD(aPackedOrderHihats) - HIWORD(aPackedOrderMain);
					int aDiffDrums = HIWORD(aPackedOrderDrums) - HIWORD(aPackedOrderMain);
					if (abs(aDiffHihats) > 1 || abs(aDiffDrums) > 1)
					{
						aText += StrFormat(_S("Music unsynced hihats %d drums %d\n"), aDiffHihats, aDiffDrums);
					}
				}

				HMUSIC aMusicHandle1 = mApp->mMusic->GetBassMusicHandle(mApp->mMusic->mCurMusicFileMain);
				HMUSIC aMusicHandle2 = mApp->mMusic->GetBassMusicHandle(mApp->mMusic->mCurMusicFileHihats);
				HMUSIC aMusicHandle3 = mApp->mMusic->GetBassMusicHandle(mApp->mMusic->mCurMusicFileDrums);
				float bpm1;
				float bpm2;
				float bpm3;
				gBass->BASS_ChannelGetAttribute(aMusicHandle1, BASS_ATTRIB_MUSIC_BPM, &bpm1);
				gBass->BASS_ChannelGetAttribute(aMusicHandle2, BASS_ATTRIB_MUSIC_BPM, &bpm2);
				gBass->BASS_ChannelGetAttribute(aMusicHandle3, BASS_ATTRIB_MUSIC_BPM, &bpm3);
				aText += StrFormat(_S("bpm1 %f bmp2 %f bpm3 %f\n"), bpm1, bpm2, bpm3);
			}
			else if (mApp->mMusic->mCurMusicTune == MusicTune::MUSIC_TUNE_NIGHT_MOONGRAINS)
			{
				int aPackedOrderDrums = mApp->mMusic->GetMusicOrder(mApp->mMusic->mCurMusicFileDrums);
				aText += StrFormat(_S("Drum order %02d row %02d\n"), LOWORD(aPackedOrderDrums), HIWORD(aPackedOrderDrums) / 4);
				int aDiffDrums = HIWORD(aPackedOrderDrums) - HIWORD(aPackedOrderMain);
				if (abs(aDiffDrums) > 0 && abs(aDiffDrums) <= 128)
				{
					aText += StrFormat(_S("Drums unsynced %d"), aDiffDrums);
				}
			}
		}

		break;
	}

	case DebugTextMode::DEBUG_TEXT_MEMORY:
		aText += StrFormat(_S("MEMORY DEBUG\n"));
		aText += StrFormat(_S("attachments %d\n"), mApp->mEffectSystem->mAttachmentHolder->mAttachments.mSize);
		aText += StrFormat(_S("emitters %d\n"), mApp->mEffectSystem->mParticleHolder->mEmitters.mSize);
		aText += StrFormat(_S("particles %d\n"), mApp->mEffectSystem->mParticleHolder->mParticles.mSize);
		aText += StrFormat(_S("particle systems %d\n"), mApp->mEffectSystem->mParticleHolder->mParticleSystems.mSize);
		aText += StrFormat(_S("trails %d\n"), mApp->mEffectSystem->mTrailHolder->mTrails.mSize);
		aText += StrFormat(_S("reanimation %d\n"), mApp->mEffectSystem->mReanimationHolder->mReanimations.mSize);
		aText += StrFormat(_S("zombies %d\n"), mZombies.mSize);
		aText += StrFormat(_S("plants %d\n"), mPlants.mSize);
		aText += StrFormat(_S("projectiles %d\n"), mProjectiles.mSize);
		aText += StrFormat(_S("coins %d\n"), mCoins.mSize);
		aText += StrFormat(_S("lawn mowers %d\n"), mLawnMowers.mSize);
		aText += StrFormat(_S("grid items %d\n"), mGridItems.mSize);
		break;

	case DebugTextMode::DEBUG_TEXT_COLLISION:
		aText += StrFormat(_S("COLLISION DEBUG\n"));
		break;

	default:
		TOD_ASSERT();
		break;
	}

	g->SetFont(mDebugFont);
	g->SetColor(Color::Black);
	g->DrawStringWordWrapped(aText, 10, 89);
	g->DrawStringWordWrapped(aText, 11, 91);
	g->DrawStringWordWrapped(aText, 9, 90);
	g->DrawStringWordWrapped(aText, 11, 90);
	g->SetColor(Color(255, 255, 255));
	g->DrawStringWordWrapped(aText, 10, 90);
}

//0x419AE0
void Board::DrawDebugObjectRects(Graphics* g)
{
	if (mDebugTextMode != DebugTextMode::DEBUG_TEXT_COLLISION)
		return;

	{
		Plant* aPlant = nullptr;
		while (IteratePlants(aPlant))
		{
			Rect aRect = aPlant->GetPlantRect();
			g->SetColor(Color(0, 255, 0));
			g->DrawRect(aRect);

			Rect aAttackRect = aPlant->GetPlantAttackRect(PlantWeapon::WEAPON_PRIMARY);
			if (aAttackRect.mWidth < BOARD_WIDTH)
			{
				g->SetColor(Color(255, 0, 0));
				g->DrawRect(aAttackRect);
			}

			Rect aSecondaryRect = aPlant->GetPlantAttackRect(PlantWeapon::WEAPON_SECONDARY);
			if (aSecondaryRect.mWidth < BOARD_WIDTH)
			{
				g->SetColor(Color(255, 0, 128));
				g->DrawRect(aSecondaryRect);
			}
		}
	}
	{
		Zombie* aZombie = nullptr;
		while (IterateZombies(aZombie))
		{
			if (!aZombie->IsDeadOrDying())
			{
				Rect aRect = aZombie->GetZombieRect();
				g->SetColor(Color(0, 255, 0));
				g->DrawRect(aRect);

				Rect aAttackRect = aZombie->GetZombieAttackRect();
				g->SetColor(Color(255, 0, 0));
				g->DrawRect(aAttackRect);
			}
		}
	}
	{
		LawnMower* aLawnMower = nullptr;
		while (IterateLawnMowers(aLawnMower))
		{
			Rect aAttackRect = aLawnMower->GetLawnMowerAttackRect();
			g->SetColor(Color(255, 0, 0));
			g->DrawRect(aAttackRect);
		}
	}
	{
		Projectile* aProjectile = nullptr;
		while (IterateProjectiles(aProjectile))
		{
			g->SetColor(Color(255, 0, 0));
			Rect aDamageRect = aProjectile->GetProjectileRect();
			g->DrawRect(aDamageRect);
		}
	}
}

//0x419EB0
void Board::DrawFadeOut(Graphics* g)
{
	if (mBoardFadeOutCounter < 0 || IsSurvivalStageWithRepick())
		return;

	int anAlpha = TodAnimateCurve(200, 0, mBoardFadeOutCounter, 0, 255, TodCurves::CURVE_LINEAR);
	if (mLevel == 9 || mLevel == 19 || mLevel == 29 || mLevel == 39 || mLevel == 49)
	{
		g->SetColor(Color(0, 0, 0, anAlpha));
	}
	else
	{
		g->SetColor(Color(255, 255, 255, anAlpha));
	}
	g->FillRect(0, 0, mWidth, mHeight);
}

//0x419F60
void Board::DrawTopRightUI(Graphics* g)
{
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
	{
		if (mChallenge->mChallengeState == STATECHALLENGE_ZEN_FADING)
		{
			mMenuButton->mY = TodAnimateCurve(50, 0, mChallenge->mChallengeStateCounter, -10, -50, TodCurves::CURVE_EASE_IN_OUT);
			mStoreButton->mX = TodAnimateCurve(50, 0, mChallenge->mChallengeStateCounter, 678, 800, TodCurves::CURVE_EASE_IN_OUT);
		}
		else
		{
			mMenuButton->mY = -10;
			mStoreButton->mX = 678;
		}
	}

	if (mTutorialState == TutorialState::TUTORIAL_ZEN_GARDEN_COMPLETED)
	{
		g->SetColorizeImages(true);
		g->SetColor(GetFlashingColor(mMainCounter, 75));
	}
	mMenuButton->Draw(g);
	g->SetColorizeImages(false);

	if (mStoreButton && mApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_LAST_STAND)
	{
		if (mTutorialState == TutorialState::TUTORIAL_ZEN_GARDEN_VISIT_STORE)
		{
			g->SetColorizeImages(true);
			g->SetColor(GetFlashingColor(mMainCounter, 75));
		}
		mStoreButton->Draw(g);
		g->SetColorizeImages(false);
	}
}

//0x41A0A0
// Giant Tall-nuts in row one can extend into both controls, even before launch.
static bool DrawRunControlsOnTop(LawnApp* app)
{
    return app->IsRunMode() && app->mGameScene == GameScenes::SCENE_PLAYING;
}

void Board::DrawUIBottom(Graphics* g)
{
	if (mBackground == BackgroundType::BACKGROUND_ZOMBIQUARIUM)
	{
		int aWaveTime = abs(mMainCounter / 8 % 22 - 11);
		g->SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
		g->DrawImageCel(Sexy::IMAGE_WAVESIDE, 0, 40, aWaveTime);
		g->DrawImageCel(Sexy::IMAGE_WAVECENTER, 160, 40, aWaveTime);
		g->DrawImageCel(Sexy::IMAGE_WAVECENTER, 320, 40, aWaveTime);
		g->DrawImageCel(Sexy::IMAGE_WAVECENTER, 480, 40, aWaveTime);
		TodDrawImageCelScaled(g, Sexy::IMAGE_WAVESIDE, 800, 40, 0, aWaveTime, -1.0f, 1.0f);
		g->SetDrawMode(Graphics::DRAWMODE_NORMAL);
	}

	if (mBackground == BackgroundType::BACKGROUND_GREENHOUSE || mBackground == BackgroundType::BACKGROUND_ZOMBIQUARIUM)
	{
		g->SetDrawMode(Graphics::DRAWMODE_ADDITIVE);
		g->DrawImage(
			IMAGE_BACKGROUND_GREENHOUSE_OVERLAY, 
			Rect(0, 0, BOARD_WIDTH, BOARD_HEIGHT), 
			Rect(0, 0, IMAGE_BACKGROUND_GREENHOUSE_OVERLAY->mWidth, IMAGE_BACKGROUND_GREENHOUSE_OVERLAY->mHeight)
		);
		g->SetDrawMode(Graphics::DRAWMODE_NORMAL);
	}

	if (mApp->mGameScene != GameScenes::SCENE_ZOMBIES_WON)
	{
		// During play, card controls belong above actors; intro and time-stop
		// retain their original choreography and above-UI ordering.
		if (mApp->mGameScene != GameScenes::SCENE_PLAYING || mTimeStopCounter > 0)
		{
		if (mSeedBank->BeginDraw(g))
		{
			mSeedBank->Draw(g);
			mSeedBank->EndDraw(g);
		}
		}

		if (mAdvice->mMessageStyle == MessageStyle::MESSAGE_STYLE_SLOT_MACHINE)
		{
			mAdvice->Draw(g);
		}
	}

    if (!DrawRunControlsOnTop(mApp))
    {
        DrawShovel(g);
        if (!StageHasFog()) DrawTopRightUI(g);
    }
}

//0x41A2A0
void Board::DrawUICoinBank(Graphics* g)
{
	if (mApp->mGameScene != GameScenes::SCENE_PLAYING && mApp->mCrazyDaveState == CrazyDaveState::CRAZY_DAVE_OFF)
		return;

	if (mCoinBankFadeCount <= 0)
		return;

	int aPosX = 57;
	int aPosY = 599 - Sexy::IMAGE_COINBANK->GetHeight();
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN || mApp->mCrazyDaveState != CrazyDaveState::CRAZY_DAVE_OFF)
	{
		aPosX = 450 - mX;
	}

	g->SetColorizeImages(true);
	int anAlpha = ClampInt(255 * mCoinBankFadeCount / 15, 0, 255);
	g->SetColor(Color(255, 255, 255, anAlpha));
	g->DrawImage(Sexy::IMAGE_COINBANK, aPosX, aPosY);

	g->SetColor(Color(180, 255, 90, anAlpha));
	g->SetFont(Sexy::FONT_CONTINUUMBOLD14);
	SexyString aCoinLabel = mApp->GetMoneyString(mApp->mPlayerInfo->mCoins);
	g->DrawString(aCoinLabel, aPosX + 116 - Sexy::FONT_CONTINUUMBOLD14->StringWidth(aCoinLabel), aPosY + 24);
	g->SetColorizeImages(false);
}

//0x41A430
void Board::ClearFogAroundPlant(Plant* thePlant, int theSize)
{
	//int aFogFadeOutSpeed = mFogBlownCountDown >= 2000 ? 40 : mFogBlownCountDown > 0 ? 2 : 6;
	int aFogFadeOutSpeed = 6;
	if (mFogBlownCountDown > 0 && mFogBlownCountDown < 2000)
	{
		aFogFadeOutSpeed = 2;
	}
	else if (mFogBlownCountDown > 0)
	{
		aFogFadeOutSpeed = 40;
	}

	int aLeft = LeftFogColumn();
	int aFogOffsetX = (mFogOffset + 50) / 100;
	int aStartX = thePlant->mPlantCol - theSize - aFogOffsetX;
	int aEndX = thePlant->mPlantCol + theSize - aFogOffsetX;
	aStartX = std::max(aStartX, aLeft);
	aEndX = std::min(aEndX, MAX_GRID_SIZE_X - 1);

	int aStartY = thePlant->mRow - theSize;
	int aEndY = thePlant->mRow + theSize;
	aStartY = std::max(aStartY, 0);
	aEndY = std::min(aEndY, MAX_GRID_SIZE_Y);

	for (int x = aStartX; x <= aEndX; x++)
	{
		for (int y = aStartY; y <= aEndY; y++)
		{
			int aDistX = abs(x + aFogOffsetX - thePlant->mPlantCol);
			int aDistY = abs(y - thePlant->mRow);
			// @pvz-online: 单株升级「Lantern Light」（路灯花，批 14）：theSize = 4 + 层数——
			// 原版形状（横 3 格、纵 2 格、切角线 5）按 8-邻居膨胀每层一圈 = 三常量 +1/+1/+2。
			if (theSize >= 4)
			{
				int aExtra = theSize - 4;
				if (aDistX > 3 + aExtra || aDistY > 2 + aExtra)
				{
					continue;
				}
				if (aDistX + aDistY > 5 + 2 * aExtra)
				{
					continue;
				}
			}
			else if (aDistX + aDistY > theSize)
			{
				continue;
			}

			mGridCelFog[x][y] = std::max(mGridCelFog[x][y] - aFogFadeOutSpeed, 0);
		}
	}
}

//0x41A5D0
void Board::UpdateFog()
{
	if (!StageHasFog())
		return;

	//int aFogFadeInSpeed = mFogBlownCountDown >= 2000 ? 20 : mFogBlownCountDown > 0 ? 1 : 3;
	int aFogFadeInSpeed = 3;
	if (mFogBlownCountDown > 0 && mFogBlownCountDown < 2000)
	{
		aFogFadeInSpeed = 1;
	}
	else if (mFogBlownCountDown > 0)
	{
		aFogFadeInSpeed = 20;
	}

	int aLeft = LeftFogColumn();
	for (int x = aLeft; x < MAX_GRID_SIZE_X; x++)
	{
		for (int y = 0; y < MAX_GRID_SIZE_Y + 1; y++)
		{
			int aFogMax = x == aLeft ? 200 : 255;
			mGridCelFog[x][y] = std::min(mGridCelFog[x][y] + aFogFadeInSpeed, aFogMax);
		}
	}

	Plant* aPlant = nullptr;
	while (IteratePlants(aPlant))
	{
		if (aPlant->NotOnGround())
			continue;

		if (aPlant->mSeedType == SeedType::SEED_PLANTERN)
		{
			// @pvz-online: 单株升级「Lantern Light」（路灯花，批 14）：迷雾关照亮范围每层
			// +1 格——半径 4 起、最大 6；形状逐层膨胀在 ClearFogAroundPlant 内。
			RunImitation::Scope copy(mApp->GetRunState(), SEED_PLANTERN, aPlant->mRunImitationForm);
			ClearFogAroundPlant(aPlant, 4 + mApp->RunPlantUpgradeCount(SeedType::SEED_PLANTERN));
		}
		else if (aPlant->mSeedType == SeedType::SEED_TORCHWOOD)
		{
			ClearFogAroundPlant(aPlant, 1);
		}
	}
}

//0x41A730
void Board::DrawFog(Graphics* g)
{
	Image* aImageFog = mApp->Is3DAccelerated() ? Sexy::IMAGE_FOG : Sexy::IMAGE_FOG_SOFTWARE;
	for (int x = 0; x < MAX_GRID_SIZE_X; x++)
	{
		for (int y = 0; y < MAX_GRID_SIZE_Y + 1; y++)
		{
			int aFadeAmount = mGridCelFog[x][y];
			if (aFadeAmount == 0)
				continue;

			// 取得格子内的雾的形状（第 6 行的雾的形状采用与第 0 行相同）
			// { sub eax,edx } 向前 [y / 6] 列，但 y 超出上限 y - 5 行，故相当于列不变，行 = y % 6；
			int aCelLook = mGridCelLook[x][y % MAX_GRID_SIZE_Y];
			int aCelCol = aCelLook % 8;
			// 本格浓雾横坐标 = 列 * 80 + 浓雾偏移 - 15，纵坐标 = 行 * 85 + 20
			float aPosX = x * 80 + mFogOffset - 15;
			float aPosY = y * 85 + 20;
			// 开始计算周期变化的颜色，aTime 为根据主计时计算的时间
			float aTime = mMainCounter * PI * 2;
			// 与行、列有关的初始相位
			float aPhaseX = 6 * PI * x / MAX_GRID_SIZE_X;
			float aPhaseY = 6 * PI * y / (MAX_GRID_SIZE_Y + 1);
			// 根据初相和时间计算当前相位
			float aMotion = 13 + 4 * sin(aTime / 900 + aPhaseY) + 8 * sin(aTime / 500 + aPhaseX);

			int aColorVariant = 255 - aCelLook * 1.5 - aMotion * 1.5;
			int aLightnessVariant = 255 - aCelLook - aMotion;
			if (!mApp->Is3DAccelerated())
			{
				aPosX += 10;
				aPosY += 3;
				aCelCol = aCelLook % Sexy::IMAGE_FOG_SOFTWARE->mNumCols;
				aColorVariant = 255;
				aLightnessVariant = 255;
			}

			g->SetColorizeImages(true);
			g->SetColor(Color(aColorVariant, aColorVariant, aLightnessVariant, aFadeAmount));
			g->DrawImageCel(aImageFog, aPosX, aPosY, aCelCol, 0);

			if (x == MAX_GRID_SIZE_X - 1)
			{
				g->DrawImageCel(aImageFog, aPosX + 80, aPosY, aCelCol, 0);
			}
			g->SetColorizeImages(false);
		}
	}
}

//0x41AA00
bool Board::IsScaryPotterDaveTalking()
{
	return mApp->IsScaryPotterLevel() && mNextSurvivalStageCounter > 0 && mApp->mCrazyDaveState != CrazyDaveState::CRAZY_DAVE_OFF;
}

//0x41AA40
void Board::DrawUITop(Graphics* g)
{
	// First-row giants and other tall actors must stay behind the seed bank.
	if (mApp->mGameScene == GameScenes::SCENE_PLAYING && mTimeStopCounter == 0 && mSeedBank->BeginDraw(g))
	{
		mSeedBank->Draw(g);
		mSeedBank->EndDraw(g);
	}

    const bool runControls = DrawRunControlsOnTop(mApp);
    if (runControls) DrawShovel(g);
    if (runControls || StageHasFog()) DrawTopRightUI(g);

	if (mTimeStopCounter > 0)
	{
		g->SetColor(Color(200, 200, 200, 210));
		g->FillRect(0, 0, BOARD_WIDTH, BOARD_HEIGHT);
	}

	if (mApp->mGameScene == GameScenes::SCENE_PLAYING || mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM)
	{
		DrawProgressMeter(g);
		DrawLevel(g);
	}
	if (mStoreButton && mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND)
	{
		mStoreButton->Draw(g);
	}

	if ((mApp->mGameMode == GameMode::GAMEMODE_UPSELL || mApp->mGameMode == GameMode::GAMEMODE_INTRO) && mCutScene->mUpsellHideBoard)
	{
		g->SetColor(Color(0, 0, 0));
		g->FillRect(0, 0, BOARD_WIDTH, BOARD_HEIGHT);
	}

	if (mApp->mGameMode == GameMode::GAMEMODE_UPSELL)
	{
		mCutScene->DrawUpsell(g);
	}
	if (mApp->mGameMode == GameMode::GAMEMODE_INTRO)
	{
		mCutScene->DrawIntro(g);
	}

	if (mApp->mGameScene == GameScenes::SCENE_LEVEL_INTRO || 
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN ||
		mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM || 
		IsScaryPotterDaveTalking())
	{
		Graphics aScreenSpace(*g);
		aScreenSpace.mTransX -= mX;
		aScreenSpace.mTransY -= mY;
		mApp->DrawCrazyDave(&aScreenSpace);
	}

	if (mAdvice->mMessageStyle != MessageStyle::MESSAGE_STYLE_SLOT_MACHINE)
	{
		mAdvice->Draw(g);
	}

	// @pvz-online: 快捷聊天面板与横幅（非模态，压在 advice 之上、鼠标光标之下）
    DrawCoopUI(g);

	// @pvz-online: 观战结束提示（超时/对方离开）——结束后残留 ~2 秒，观看中不画
	if (mWatchNoticeTimer > 0)
	{
		DrawWatchNotice(g);
	}

	if (mTimeStopCounter == 0 && mCursorObject->BeginDraw(g))
	{
		mCursorObject->Draw(g);
		mCursorObject->EndDraw(g);
	}

	mToolTip->Draw(g);
	DrawDebugText(g);
	DrawDebugObjectRects(g);
}

//0x41ACF0
// Full observation owns the lawn surface; local child buttons must not
// repaint over the remote picture. Keep the normal modal and clipping rules.
void Board::DrawAll(Sexy::ModalFlags* flags,Sexy::Graphics* g){
 if(mApp->mOnlineSession&&mApp->mOnlineSession->IsWatchingV2()&&IsWatchingView()){
  if(mPriority>mWidgetManager->mMinDeferredOverlayPriority)mWidgetManager->FlushDeferredOverlayWidgets(mPriority);
  Sexy::AutoModalFlags scoped(flags,mWidgetFlagsMod);
  Sexy::Graphics clipped(*g);
  if(mClip&&(flags->GetFlags()&Sexy::WIDGETFLAGS_CLIP))clipped.ClipRect(0,0,mWidth,mHeight);
  if(flags->GetFlags()&Sexy::WIDGETFLAGS_DRAW)Draw(&clipped);
  return;
 }
 Sexy::Widget::DrawAll(flags,g);
}

void Board::Draw(Graphics* g)
{
	if (mApp->GetDialog(Dialogs::DIALOG_STORE) || mApp->GetDialog(Dialogs::DIALOG_ALMANAC))
		return;

	// @pvz-online: 观战批③——观看态整窗画队友场地（全屏切入；自己的模拟照跑，只是画面让位）。
	// 判定与进入口径一致（局内 + V 按着 + 订阅在）；结束观看立刻回到自家画面。
	if (IsWatchingView())
	{
		DrawBoardWatch(g);
        CoopHud::WatchControls(g,this);
		return;
	}

	g->SetLinearBlend(true);

	if (mDrawCount && mCutScene->mPreloaded)
	{
		int aTickCount = GetTickCount();
		int aIntervalDraws = mDrawCount - mIntervalDrawCountStart;
		int aInterval = aTickCount - mIntervalDrawTime;
		if (aInterval > 10000)
		{
			float aIntervalFPS = (aIntervalDraws * 1000 + 500) / aInterval;
			if (mMinFPS > aIntervalFPS)
			{
				mMinFPS = aIntervalFPS;
			}
			mIntervalDrawCountStart = mDrawCount;
			mIntervalDrawTime = aTickCount;
		}
	}
	else
	{
		ResetFPSStats();
	}

	mDrawCount++;
	DrawGameObjects(g);
}

//0x41AE60
// GOTY @Patoke: 0x41D910
void Board::SetMustacheMode(bool theEnableMustache)
{
	mApp->PlayFoley(FoleyType::FOLEY_POLEVAULT);
	mMustacheMode = theEnableMustache;
	mApp->mMustacheMode = theEnableMustache;

	Zombie* aZombie = nullptr;
	while (IterateZombies(aZombie))
	{
		aZombie->EnableMustache(theEnableMustache);
	}
}

//0x41AF00
void Board::SetFutureMode(bool theEnableFuture)
{
	mApp->PlaySample(Sexy::SOUND_BOING);
	mFutureMode = theEnableFuture;
	mApp->mFutureMode = theEnableFuture;

	Zombie* aZombie = nullptr;
	while (IterateZombies(aZombie))
	{
		aZombie->EnableFuture(theEnableFuture);
	}
}

//0x41AF60
void Board::SetPinataMode(bool theEnablePinata)
{
	mApp->PlayFoley(FoleyType::FOLEY_JUICY);
	mPinataMode = theEnablePinata;
	mApp->mPinataMode = theEnablePinata;
}

//0x41AFD0
void Board::SetDanceMode(bool theEnableDance)
{
	mApp->PlayFoley(FoleyType::FOLEY_DANCER);
	mDanceMode = theEnableDance;
	mApp->mDanceMode = theEnableDance;

	Zombie* aZombie = nullptr;
	while (IterateZombies(aZombie))
	{
		if (!aZombie->mDead)
		{
			aZombie->EnableDance();
		}
	}
}

//0x41B0D0
void Board::SetSuperMowerMode(bool theEnableSuperMower)
{
	mApp->PlayFoley(FoleyType::FOLEY_ZAMBONI);
	mSuperMowerMode = theEnableSuperMower;
	mApp->mSuperMowerMode = theEnableSuperMower;

	LawnMower* aLawnMower = nullptr;
	while (IterateLawnMowers(aLawnMower))
	{
		aLawnMower->EnableSuperMower(theEnableSuperMower);
	}
}

void Board::SetDaisyMode(bool theEnableDaisy)
{
	mApp->PlaySample(SOUND_LOADINGBAR_FLOWER);
	mDaisyMode = theEnableDaisy;
	mApp->mDaisyMode = theEnableDaisy;
}

void Board::SetSukhbirMode(bool theEnableSukhbir)
{
	mApp->PlaySample(Sexy::SOUND_SUKHBIR);
	mSukhbirMode = theEnableSukhbir;
	mApp->mSukhbirMode = theEnableSukhbir;
}

//0x41B1D0
void Board::DoTypingCheck(KeyCode theKey)
{
	if (mApp->mKonamiCheck->Check(theKey))
	{
		mApp->PlayFoley(FoleyType::FOLEY_DROP);
		return;
	}
	if (mApp->mMustacheCheck->Check(theKey) || mApp->mMoustacheCheck->Check(theKey))
	{
		SetMustacheMode(!mMustacheMode);
		ReportAchievement::GiveAchievement(mApp, MustacheMode, false); // @Patoke: add achievement
		return;
	}
	if (mApp->mSuperMowerCheck->Check(theKey) || mApp->mSuperMowerCheck2->Check(theKey))
	{
		SetSuperMowerMode(!mSuperMowerMode);
		return;
	}
	if (mApp->mFutureCheck->Check(theKey))
	{
		SetFutureMode(!mFutureMode);
		return;
	}
	if (mApp->mPinataCheck->Check(theKey))
	{
		if (mApp->CanDoPinataMode())
		{
			SetPinataMode(!mPinataMode);
			return;
		}
		else
		{
			if (mApp->mGameScene == GameScenes::SCENE_PLAYING)
			{
				DisplayAdvice(_S("[CANT_USE_CODE]"), MessageStyle::MESSAGE_STYLE_BIG_MIDDLE_FAST, AdviceType::ADVICE_NONE);
			}
			mApp->PlaySample(Sexy::SOUND_BUZZER);
			return;
		}
	}
	if (mApp->mDanceCheck->Check(theKey))
	{
		if (mApp->CanDoDanceMode())
		{
			SetDanceMode(!mDanceMode);
			return;
		}
		else
		{
			if (mApp->mGameScene == GameScenes::SCENE_PLAYING)
			{
				DisplayAdvice(_S("[CANT_USE_CODE]"), MessageStyle::MESSAGE_STYLE_BIG_MIDDLE_FAST, AdviceType::ADVICE_NONE);
			}
			mApp->PlaySample(Sexy::SOUND_BUZZER);
			return;
		}
	}
	if (mApp->mDaisyCheck->Check(theKey))
	{
		if (mApp->CanDoDaisyMode())
		{
			SetDaisyMode(!mDaisyMode);
			return;
		}
		else
		{
			if (mApp->mGameScene == GameScenes::SCENE_PLAYING)
			{
				DisplayAdvice(_S("[CANT_USE_CODE]"), MessageStyle::MESSAGE_STYLE_BIG_MIDDLE_FAST, AdviceType::ADVICE_NONE);
			}
			mApp->PlaySample(Sexy::SOUND_BUZZER);
			return;
		}
	}
	if (mApp->mSukhbirCheck->Check(theKey))
	{
		SetSukhbirMode(!mSukhbirMode);
		return;
	}
}

// ====================================================================================================
// @pvz-online: 局内快捷聊天（T 短语 / E 表情面板 + 横幅）。编号查 QuickChat.h，
// 线路只传编号；面板非模态——模态框会暂停棋盘并清焦点，这里零焦点改动。
// ====================================================================================================

bool Board::QuickChatAvailable()
{
    if (mApp->IsLocalOnlyMode(mApp->mGameMode) || mApp->AdmissionBuilding()) return false;
	// 观看队友场地时不开面板：观看层盖住全屏，面板看不见却还在吞键（T/E 会被这里先接走）
	return !mWatchKeyHeld && mApp->IsOnlineGame() && mApp->mOnlineSession != nullptr &&
		mApp->mOnlineSession->IsConnected() &&
		mApp->mGameScene == GameScenes::SCENE_PLAYING;
}

void Board::CloseQuickChatPanel()
{
	mChatPanelOpen = false;
	mChatPanelTimer = 0;
	// 关面板也吃一次冷却：Esc 关掉后同一下按键的自动重复不许立刻又把面板弹回去
	mChatInputCooldown = QUICK_CHAT_KEY_COOLDOWN;
}

bool Board::HandleQuickChatKey(KeyCode theKey)
{
	if (mChatPanelOpen)
	{
		// 面板开着：所有键一律吞掉（不落到 ESC 取消光标 / SPACE 暂停那条链），冷却中不产生动作
		if (mChatInputCooldown > 0) return true;
		if(theKey=='G'&&mApp->IsRunMode()){CloseQuickChatPanel();HandleSunGiftKey(theKey);return true;}
        mChatPanelTimer = QUICK_CHAT_PANEL_TIMEOUT;		// 任意键都算"有人操作"，重置超时

		if (theKey == KeyCode::KEYCODE_ESCAPE)
		{
			CloseQuickChatPanel();
			return true;
		}
		if (theKey == 'T')
		{
			if (mChatEmotePage)
			{
				mChatEmotePage = false;
				mChatInputCooldown = QUICK_CHAT_KEY_COOLDOWN;
			}
			else
			{
				CloseQuickChatPanel();		// 已在短语页，再按 T = 关
			}
			return true;
		}
		if (theKey == 'E')
		{
			if (!mChatEmotePage)
			{
				mChatEmotePage = true;
				mChatInputCooldown = QUICK_CHAT_KEY_COOLDOWN;
			}
			else
			{
				CloseQuickChatPanel();		// 已在表情页，再按 E = 关
			}
			return true;
		}
		if (theKey >= '1' && theKey <= '9')
		{
			// 按当前页选发：短语页 1-9 发 1..9，表情页 1-8 发 10..17（MOD_BUILD 51 短语加到 9 条）。
			// 该页没有的号吞掉但不关面板（表情页只有 8 株，'9' 不动作）
			int anIndex = theKey - '1';
			int aCount = mChatEmotePage ? QuickChat::EMOTE_COUNT : QuickChat::PHRASE_COUNT;
			if (anIndex < aCount)
			{
				uint8_t anId = (uint8_t)(anIndex + 1 + (mChatEmotePage ? QuickChat::PHRASE_COUNT : 0));
				CloseQuickChatPanel();
				if (mApp->SendCoopQuickChat(anId))
				{
					PushQuickChatBanner(mApp->mOnlineSession->GetLocalSeat(), anId);	// 本地回显（我：…）
				}
				// 发送失败（掉线）就什么都不显示——掉线提示走既有路径
			}
			return true;
		}
		return true;
	}

	// 面板关着：只认 T / E，其余原样放回（RETURN/SPACE/ESC 那条链不受影响）
	if (theKey != 'T' && theKey != 'E') return false;
	if (mChatInputCooldown > 0) return true;	// 冷却中吞掉，防自动重复把面板弹回去
	if (!QuickChatAvailable()) return false;	// 单机 / 过场 / 选卡：不响应（焦点本就不在棋盘）
	mSunGiftSelectFrames=0;
    mChatPanelOpen = true;
	mChatEmotePage = (theKey == 'E');
	mChatPanelTimer = QUICK_CHAT_PANEL_TIMEOUT;
	mChatInputCooldown = QUICK_CHAT_KEY_COOLDOWN;
	return true;
}

void Board::PushQuickChatBanner(uint8_t theSeat, uint8_t theId)
{
	// 横幅窗口 3 条，满了丢最旧保最新（与会话层收包队列同一条策略）
	if (mChatBannerCount >= QUICK_CHAT_BANNER_MAX)
	{
		for (int i = 1; i < mChatBannerCount; i++) mChatBanners[i - 1] = mChatBanners[i];
		mChatBannerCount--;
	}
	mChatBanners[mChatBannerCount].mSeat = theSeat;
	mChatBanners[mChatBannerCount].mId = theId;
	mChatBanners[mChatBannerCount].mFrames = QUICK_CHAT_BANNER_FRAMES;
	mChatBanners[mChatBannerCount].mCustom[0] = 0;
	mChatBannerCount++;
}

// @pvz-online: 接力怪入场来源批（2026-10-15）：只记账，横幅在窗口到期时统一推——
// 同源同行的一群漏怪（点数富余一波能传十几只）合并成一条「来源 + 行 + 数量」，
// 逐只推横幅会连顶三条还互相冲掉。席位名口径同聊天横幅（空名兜底 P+席位）。
void Board::NoteRelayedZombie(int theSrcSeat, int theRow)
{
	if (theSrcSeat <= 0 || theSrcSeat > NetProto::MAX_PLAYERS) return;
	if (theRow < 0 || theRow >= MAX_GRID_SIZE_Y) return;

	for (int i = 0; i < mRelayBatchCount; i++)
	{
		if (mRelayBatches[i].mSrcSeat == theSrcSeat && mRelayBatches[i].mRow == theRow)
		{
			mRelayBatches[i].mCount++;
			mRelayBatches[i].mFrames = RELAY_BATCH_FRAMES;	// 窗内续批：窗口重算，连传也连并
			return;
		}
	}
	if (mRelayBatchCount >= RELAY_BATCH_MAX)
	{
		for (int i = 1; i < mRelayBatchCount; i++) mRelayBatches[i - 1] = mRelayBatches[i];	// 满了丢最旧
		mRelayBatchCount--;
	}
	mRelayBatches[mRelayBatchCount].mSrcSeat = theSrcSeat;
	mRelayBatches[mRelayBatchCount].mRow = theRow;
	mRelayBatches[mRelayBatchCount].mCount = 1;
	mRelayBatches[mRelayBatchCount].mFrames = RELAY_BATCH_FRAMES;
	mRelayBatchCount++;
}

void Board::UpdateRelayBatches()
{
	for (int i = 0; i < mRelayBatchCount; i++) mRelayBatches[i].mFrames--;
	int aWrite = 0;
	for (int i = 0; i < mRelayBatchCount; i++)
	{
		if (mRelayBatches[i].mFrames > 0)
		{
			if (aWrite != i) mRelayBatches[aWrite] = mRelayBatches[i];
			aWrite++;
			continue;
		}
		// 到期：推一条合并横幅。行号按人类的 1..5 报（棋盘内部 0 起算）
		std::string aNameUtf8;
		if (mApp->mOnlineSession != nullptr) aNameUtf8 = mApp->mOnlineSession->GetSeatName((uint8_t)mRelayBatches[i].mSrcSeat);
		if (aNameUtf8.empty()) aNameUtf8 = "P" + std::to_string((unsigned)mRelayBatches[i].mSrcSeat);
		char aBuf[128];
		snprintf(aBuf, sizeof(aBuf),
			ModText::Tr("%s 的僵尸从第 %d 行过来 x%d", "%s's zombies came on row %d x%d"),
			aNameUtf8.c_str(), mRelayBatches[i].mRow + 1, mRelayBatches[i].mCount);
		PushCustomBanner(aBuf);
	}
	mRelayBatchCount = aWrite;
}

// @pvz-online: 本机系统提示横幅（id 0）：不拼席位名前缀、不走协议——发阳光的
// 「已发/阳光不足/没有队友」等即时反馈直接给一条文字。
void Board::PushCustomBanner(const char* theTextUtf8)
{
	if (mChatBannerCount >= QUICK_CHAT_BANNER_MAX)
	{
		for (int i = 1; i < mChatBannerCount; i++) mChatBanners[i - 1] = mChatBanners[i];
		mChatBannerCount--;
	}
	mChatBanners[mChatBannerCount].mSeat = 0;
	mChatBanners[mChatBannerCount].mId = 0;
	mChatBanners[mChatBannerCount].mFrames = QUICK_CHAT_BANNER_FRAMES;
	snprintf(mChatBanners[mChatBannerCount].mCustom, sizeof(mChatBanners[mChatBannerCount].mCustom),
		"%s", theTextUtf8 ? theTextUtf8 : "");
	mChatBannerCount++;
}

void Board::UpdateQuickChat()
{
	// 接力来源批先走：横幅设施停用（掉线收摊等）时到期的批也不许攒着跨局面
	UpdateRelayBatches();

	// 发阳光选择态倒计时：超时自动退出（等待必须有出路）
	if (mSunGiftSelectFrames > 0) mSunGiftSelectFrames--;

	// 先收：队友的喊话不因我按了暂停就丢——横幅会冻着，继续了再轮播
	if (mApp->mOnlineSession != nullptr)
	{
		NetProto::MsgQuickChat aMsg;
		while (mApp->mOnlineSession->TakePendingQuickChat(aMsg))
		{
			PushQuickChatBanner(aMsg.mSrcSeat, aMsg.mId);
		}
	}

	if (!QuickChatAvailable())
	{
        if(!CoopHud::Watching(this)&&!CoopHud::HeldControlsAvailable(this)){mCoopTouchCaptured=false;mCoopTouchAction=-1;mCoopTouchPeerLow=mCoopTouchPeerHigh=0;}

		// 掉线/收摊/不在局里：横幅与冷却一并清掉，别让上一局的话漂进新局面
		//（会话层收包队列由 DiscardLevelPackets/会话复位负责）
		if (mChatPanelOpen) CloseQuickChatPanel();
		mChatBannerCount = 0;
		mChatInputCooldown = 0;
		return;
	}

	if (mChatInputCooldown > 0) mChatInputCooldown--;
	if (mSunGiftCooldownFrames > 0) mSunGiftCooldownFrames--;	// @pvz-online: 发阳光冷却（MOD_BUILD 38）

    if((mPaused&&!CoopHud::HeldControlsAvailable(this))||!mApp->mActive||mApp->mMinimized) {
        CloseQuickChatPanel();mSunGiftSelectFrames=0;mCoopTouchCaptured=false;mCoopTouchAction=-1;mCoopTouchPeerLow=mCoopTouchPeerHigh=0;
    }
	if (mChatPanelOpen)
	{
		if (mPaused)
		{
			CloseQuickChatPanel();		// 暂停菜单要弹出来了，面板压在底下没意义
		}
		else
		{
			mChatPanelTimer--;
			if (mChatPanelTimer <= 0) CloseQuickChatPanel();	// ≈10 秒无操作自动关（退路之一）
		}
	}

	// 横幅各自计时（2026-10-11 起三条同屏）：全体一起走，到期的原位摘除、保持顺序；
	// 暂停时冻着不推进
	if (!mPaused && mChatBannerCount > 0)
	{
		for (int i = 0; i < mChatBannerCount; i++) mChatBanners[i].mFrames--;
		int aWrite = 0;
		for (int i = 0; i < mChatBannerCount; i++)
		{
			if (mChatBanners[i].mFrames > 0)
			{
				if (aWrite != i) mChatBanners[aWrite] = mChatBanners[i];
				aWrite++;
			}
		}
		mChatBannerCount = aWrite;
	}
}

void Board::DrawQuickChat(Graphics* g){DrawCoopUI(g);}

int Board::CoopHit(int x,int y){return CoopHud::Hit(this,x,y);}
bool Board::CoopMouseDown(int x,int y,int clicks) {
    if((!QuickChatAvailable()&&!CoopHud::Watching(this)&&!CoopHud::HeldControlsAvailable(this))||(mPaused&&!CoopHud::HeldControlsAvailable(this))||!mApp->mActive||mApp->mMinimized||clicks<=0)return false;
    int hit=CoopHit(x,y);if(hit<0)return false;
    // Keep a late release out of lawn input even if focus loss clears HUD capture first.
    mIgnoreMouseUp=true;
    mCoopTouchCaptured=true;mCoopTouchAction=hit;mCoopTouchPeerLow=mCoopTouchPeerHigh=0;
    if((hit>=101&&hit<=106)||(hit>=301&&hit<=306)||(hit>=401&&hit<=406)) {
        auto* s=RoomPresentation::Session(mApp);int seat=hit-(hit>=401?400:hit>=301?300:100);auto token=s->mCoopPeers[seat];mCoopTouchPeerLow=(uint32_t)token;mCoopTouchPeerHigh=(uint32_t)(token>>32);
    }
#ifdef __ANDROID__
    mTouchSeedDrag=false;mTouchSeedDragMoved=false;
#endif
    return true;
}
bool Board::CoopMouseUp(int x,int y,int clicks) {
    if(!mCoopTouchCaptured)return false;
    int action=mCoopTouchAction;uint64_t peer=((uint64_t)mCoopTouchPeerHigh<<32)|mCoopTouchPeerLow;
    mCoopTouchCaptured=false;mCoopTouchAction=-1;mCoopTouchPeerLow=mCoopTouchPeerHigh=0;
    if(clicks<=0||(mPaused&&!CoopHud::HeldControlsAvailable(this))||!mApp->mActive||mApp->mMinimized||(!QuickChatAvailable()&&!CoopHud::Watching(this)&&!CoopHud::HeldControlsAvailable(this))||CoopHit(x,y)!=action)return true;
    if((action>=101&&action<=106)||(action>=301&&action<=306)||(action>=401&&action<=406)) {
        auto* s=RoomPresentation::Session(mApp);int seat=action-(action>=401?400:action>=301?300:100);
        if(!peer||s->mCoopPeers[seat]!=peer)return true;
    }
    CoopAction(action);return true;
}
void Board::CoopAction(int action){CoopHud::Action(this,action);}
void Board::DrawCoopUI(Graphics* g){NextWaveControl::Draw(this,g);AdmissionBoard::Draw(this,g);DamageStatsView::Draw(this,g);CoopHud::Draw(this,g);}

// @pvz-online: 画一条横幅（名字解析 / 黑底盒 / 白字黑描边 / 表情卡图），返回行高
//（表情 44 / 文本 26）。三条同屏批（2026-10-11）从 DrawQuickChat 里抽出来。
int Board::DrawQuickChatBannerRow(Graphics* g, ModText::Font* theFont, int theAscent,
	const QuickChatBanner& theBanner, int theTopY)
{
	uint8_t anId = theBanner.mId;
	bool anIsEmote = QuickChat::IsEmoteId(anId);
	bool anIsCustom = (anId == 0);	// 本机系统提示：mCustom 直显，不拼席位名

	// 发送者名字：本机 = "我"；名字为空退回 P+席位号
	std::string aNameUtf8;
	if (anIsCustom)
	{
		// 系统提示没有"谁说的"
	}
	else if (mApp->mOnlineSession != nullptr && theBanner.mSeat == mApp->mOnlineSession->GetLocalSeat())
	{
		aNameUtf8 = ModText::Tr("我", "Me");
	}
	else if (mApp->mOnlineSession != nullptr && mApp->mOnlineSession->IsSeatOccupied(theBanner.mSeat))
	{
		aNameUtf8 = mApp->mOnlineSession->GetSeatName(theBanner.mSeat);
	}
	if (!anIsCustom && aNameUtf8.empty())
	{
		aNameUtf8 = "P" + std::to_string((unsigned)theBanner.mSeat);
	}

	std::string aTextUtf8;
	if (anIsCustom)
	{
		aTextUtf8 = theBanner.mCustom;
	}
	else
	{
		aTextUtf8 = aNameUtf8 + ModText::Tr("：", ": ");
		if (!anIsEmote)
		{
			aTextUtf8 += ModText::Tr(QuickChat::PHRASES[anId - 1], QuickChat::PHRASES_EN[anId - 1]);
		}
	}
	std::wstring aText = ModText::WideFromUtf8(aTextUtf8.c_str());

	// 单行：横向按各自内容宽度居中（三行宽度互不牵连）；表情多一块卡图的空间
	int aBannerH = anIsEmote ? 44 : 26;
	int aTextW = ModText::TextWidth(theFont, aText);
	int aBoxW = aTextW + 24 + (anIsEmote ? 30 : 0);
	int aBoxX = (BOARD_WIDTH - aBoxW) / 2;

	g->SetColor(Color(0, 0, 0, 150));
	g->FillRect(aBoxX, theTopY, aBoxW, aBannerH);

	int aTextX = aBoxX + 12;
	int aTextY = theTopY + (anIsEmote ? 24 : 5) - theAscent;
	// 白字黑描边：四角偏移各画一遍黑、再画白——横幅底下就是草坪，不描边看不清
	ModText::DrawTextWide(g, theFont, aTextX + 1, aTextY + 1, aText, Color(0, 0, 0, 255), g->mClipRect);
	ModText::DrawTextWide(g, theFont, aTextX - 1, aTextY + 1, aText, Color(0, 0, 0, 255), g->mClipRect);
	ModText::DrawTextWide(g, theFont, aTextX + 1, aTextY - 1, aText, Color(0, 0, 0, 255), g->mClipRect);
	ModText::DrawTextWide(g, theFont, aTextX - 1, aTextY - 1, aText, Color(0, 0, 0, 255), g->mClipRect);
	ModText::DrawTextWide(g, theFont, aTextX, aTextY, aText, Color(255, 255, 255, 255), g->mClipRect);

	if (anIsEmote)
	{
		SeedType aSeed = QuickChat::EMOTE_SEEDS[anId - 1 - QuickChat::PHRASE_COUNT];
		QuickChatDrawEmote(g, (float)(aBoxX + aTextW + 18), (float)(theTopY + 6), aSeed, 0.5f);
	}
	return aBannerH;
}

// ====================================================================================================
// @pvz-online: 观战（队友场地查看）——棋盘侧的数据管道。被看端每 ~15Hz 把自家战场打包成
// 一份快照（线格式见 NetProtocol.h 的 SNAPSHOT_* 注释），逐观众单播；观看端把最新一份
// 搬进 mRemoteSnapshot、结束原因搬进 mWatchEndSeen。画面与提示在观看 UI 里画（批③），
// 这里只搬数据、不建任何实体。快照是大件：多观众各发一份单播，绝不扇出。
// ====================================================================================================

// 打包一份战场定格，返回写出的字节数（0 = 缓冲区装不下——正常不会发生，上限 1087B）。
// 超编裁剪：僵尸留最靠左（最接近防线）的 120 只，裁掉最靠右（还没进场、威胁最小）的；
// 植物按遍历序收满 60 株为止。裁过就置 TRUNCATED 位（观看端不提示，只是知悉）。
int Board::BuildBoardSnapshot(uint8_t* theBuffer, int theCapacity)
{
	const int aMaxSize = NetProto::SNAPSHOT_HEADER_SIZE
		+ NetProto::SNAPSHOT_ZOMBIE_MAX * NetProto::SNAPSHOT_ZOMBIE_SIZE
		+ NetProto::SNAPSHOT_PLANT_MAX * NetProto::SNAPSHOT_PLANT_SIZE;
	if (theCapacity < aMaxSize) return 0;

	bool aTruncated = false;

	Zombie* aZombiePicks[NetProto::SNAPSHOT_ZOMBIE_MAX];
	int aZombieCount = 0;
	Zombie* aZombie = nullptr;
	while (IterateZombies(aZombie))
	{
		if (aZombie->mDead) continue;
		if (aZombieCount < NetProto::SNAPSHOT_ZOMBIE_MAX)
		{
			aZombiePicks[aZombieCount++] = aZombie;
			continue;
		}
		aTruncated = true;
		int aWorst = 0;
		for (int i = 1; i < NetProto::SNAPSHOT_ZOMBIE_MAX; i++)
		{
			if (aZombiePicks[i]->mX > aZombiePicks[aWorst]->mX) aWorst = i;
		}
		if (aZombie->mX < aZombiePicks[aWorst]->mX) aZombiePicks[aWorst] = aZombie;
	}

	Plant* aPlantPicks[NetProto::SNAPSHOT_PLANT_MAX];
	int aPlantCount = 0;
	Plant* aPlant = nullptr;
	while (IteratePlants(aPlant))
	{
		if (aPlant->mDead) continue;
		if (aPlantCount >= NetProto::SNAPSHOT_PLANT_MAX)
		{
			aTruncated = true;
			break;
		}
		aPlantPicks[aPlantCount++] = aPlant;
	}

	// 推车位图：bit r = 第 r 行的兜底还在（待命或正滚入；冲出去过/被压扁就是没了）
	uint8_t aMowers = 0;
	LawnMower* aMower = nullptr;
	while (IterateLawnMowers(aMower))
	{
		if (aMower->mMowerState == LawnMowerState::MOWER_READY
			|| aMower->mMowerState == LawnMowerState::MOWER_ROLLING_IN)
		{
			aMowers |= (uint8_t)(1 << aMower->mRow);
		}
	}

	int anAt = 0;
	theBuffer[anAt++] = (uint8_t)((mPaused ? NetProto::SNAPSHOT_FLAG_PAUSED : 0)
		| (mLevelAwardSpawned ? NetProto::SNAPSHOT_FLAG_COMPLETE : 0)
		| (aTruncated ? NetProto::SNAPSHOT_FLAG_TRUNCATED : 0));
	theBuffer[anAt++] = (uint8_t)aZombieCount;
	theBuffer[anAt++] = (uint8_t)aPlantCount;
	theBuffer[anAt++] = aMowers;
	theBuffer[anAt++] = (uint8_t)mCurrentWave;
	theBuffer[anAt++] = (uint8_t)mNumWaves;
	theBuffer[anAt++] = (uint8_t)(StageHas6Rows() ? 6 : 5);

	for (int i = 0; i < aZombieCount; i++)
	{
		Zombie* aOne = aZombiePicks[i];
		int aX = aOne->mX + 512;	// 线上是 x+512（棋盘坐标可为负——入场口在屏外）
		if (aX < 0) aX = 0;
		if (aX > 0xFFFF) aX = 0xFFFF;
		// hp 按体血算（协议口径）；头盔/护盾/气球只传"在不在"，具体甲种观看端不画
		int aHP = aOne->mBodyMaxHealth > 0 ? RunMath::ScaleHealth(aOne->mBodyHealth, 100, aOne->mBodyMaxHealth) : 100;
		if (aHP < 0) aHP = 0;
		if (aHP > 100) aHP = 100;
		uint8_t aFlags = 0;
		if (aOne->mHelmType != HelmType::HELMTYPE_NONE) aFlags |= NetProto::SNAPSHOT_ZFLAG_HELMET;
		if (aOne->mShieldType != ShieldType::SHIELDTYPE_NONE) aFlags |= NetProto::SNAPSHOT_ZFLAG_SHIELD;
		if (PlantZombies::Armor(aOne->mZombieType)) {
            if(aOne->HasPlantHat())aFlags|=NetProto::SNAPSHOT_ZFLAG_PLANT_HAT;
        } else if (aOne->mFlyingHealth > 0 && aOne->mFlyingMaxHealth > 0) aFlags |= NetProto::SNAPSHOT_ZFLAG_FLYING;
		if (IsRelayedZombie(aOne)) aFlags |= NetProto::SNAPSHOT_ZFLAG_RELAYED;	// 观战侧同款小箭头

		uint16_t aType = (uint16_t)aOne->mZombieType;
		theBuffer[anAt++] = (uint8_t)(aType & 0xFF);
		theBuffer[anAt++] = (uint8_t)(aType >> 8);
		theBuffer[anAt++] = (uint8_t)aOne->mRow;
		theBuffer[anAt++] = (uint8_t)(aX & 0xFF);
		theBuffer[anAt++] = (uint8_t)(aX >> 8);
		theBuffer[anAt++] = (uint8_t)aHP;
		theBuffer[anAt++] = aFlags;
	}

	for (int i = 0; i < aPlantCount; i++)
	{
		Plant* aOne = aPlantPicks[i];
		int aHP = aOne->mPlantMaxHealth > 0 ? aOne->mPlantHealth * 100 / aOne->mPlantMaxHealth : 100;
		if (aHP < 0) aHP = 0;
		if (aHP > 100) aHP = 100;
		theBuffer[anAt++] = (uint8_t)aOne->mSeedType;
		theBuffer[anAt++] = (uint8_t)aOne->mRow;
		theBuffer[anAt++] = (uint8_t)aOne->mPlantCol;
		theBuffer[anAt++] = (uint8_t)aHP;
	}

	return anAt;
}

void Board::UpdateBoardWatch()
{
    if(mApp->IsOnlineGame()&&mApp->mOnlineSession&&mApp->mOnlineSession->IsConnected()) {
        if(!mObserverView)mObserverView=std::make_unique<Observer::BoardView>(mApp);
        mObserverView->Update(this,
mApp->mOnlineSession);
    }else mObserverView.reset();

    if(mCoopWatchLatched&&(!mApp->mActive||mApp->mMinimized||CoopHud::PauseStopsWatch(this)))CoopHud::StopWatch(this);
	NetSession* aSession = mApp->mOnlineSession;
	if (!mApp->IsOnlineGame() || aSession == nullptr || !aSession->IsConnected())
	{
		// 不在联机局/断线了：观看侧暂存与发送节拍整个清掉，别把上一局的定格漂进新局面
		mWatchSnapshotTicker = 0;
		mHasRemoteSnapshot = false;
		mWatchEndSeen = NetSession::WatchEnd::NONE;
		mWatchNoticeTimer = 0;
		mWatchKeyHeld = false;
		mWatchRearmBlocked = false;
		mWatchKeyHandled = false;
		mCoopWatchLatched = false;
		return;
	}

	// 观看端：最新一份快照搬进暂存（只有最新有意义——过期的战场定格没有展示价值）
	NetSession::ViewSnapshot aSnapshot;
	if (aSession->TakeViewSnapshot(aSnapshot))
	{
		mRemoteSnapshot = aSnapshot;
		mHasRemoteSnapshot = true;
	}
	// 结束原因：只有"对面没响应/对面走了"值得给一句提示；自己松手/安静退场不打扰。
	// 展示完（~2 秒）清回 NONE，避免下一局误弹。
	NetSession::WatchEnd anEnd = aSession->TakeWatchEnded();
	if(mCoopWatchLatched && aSession->SharedRoom() && anEnd!=NetSession::WatchEnd::NONE && anEnd!=NetSession::WatchEnd::USER) {
		for(int i=1;i<NetProto::MAX_PLAYERS;++i) {
			const auto seat=uint8_t((mWatchLastSeat+NetProto::MAX_PLAYERS-1+i)%NetProto::MAX_PLAYERS+1);
			if(aSession->WatchSourceReady(seat) && aSession->BeginWatch(seat)) {
				mWatchLastSeat=seat;
				PushCustomBanner(ModText::Tr("正在加载下一位队友…","Loading the next teammate…"));
				return;
			}
		}
		PushCustomBanner(ModText::Tr("观战结束，队友画面不可用。","Watch ended. The teammate's lawn is unavailable."));
	}
	if (anEnd != NetSession::WatchEnd::NONE)
	{
		// 切换式观看（2026-10-25）：看外收场不再有「松手清账」那一步——任何收场原因
		// （超时/目标离开/静默 STOP/换流重看失败）都在这儿就地清账，不然 mWatchKeyHeld
		// 挂着，数字键（选卡/直选席位）会被观看钩子吞掉或劫持，T/E、G 也被隐形挡掉。
		mWatchKeyHeld = false;
		mCoopWatchLatched = false;
	}
	if (anEnd == NetSession::WatchEnd::TIMEOUT || anEnd == NetSession::WatchEnd::TARGET_LEFT)
	{
		mWatchEndSeen = anEnd;
		mWatchNoticeTimer = 0;
	}
	if (mWatchNoticeTimer > 0)
	{
		mWatchNoticeTimer--;
		if (mWatchNoticeTimer == 0) mWatchEndSeen = NetSession::WatchEnd::NONE;
	}

	// 失焦/KeyUp 丢失兜底：本机键状态已经不认为 V 按着了 → 按松手收场（还在看就发 END，
	// 对面立刻停推）。正常松手路径在 Board::KeyUp；这里兜住窗口失焦（ClearKeysDown 会
	// 清 mKeyDown）、场景切换把 KeyUp 收给别的 widget 等情形。幂等：没按/没看只清标志。
	if (mWatchKeyHeld && !mCoopWatchLatched && !mWidgetManager->mKeyDown['V'])
	{
		mWatchKeyHeld = false;
		if (aSession->IsWatching()) aSession->EndWatch(true);
	}
	if (mWatchRearmBlocked && !mWidgetManager->mKeyDown['V']) mWatchRearmBlocked = false;
	if (mWatchKeyHandled && !mWidgetManager->mKeyDown['V']) mWatchKeyHandled = false;	// 失焦丢 KeyUp 兜底

	// 被看端：没人看零开销；有人看每 7 帧（≈15Hz）打包一份、逐观众单播。
	// 观众走光重置节拍——下一个观众一来立刻拿到第一份，不用等满一拍。
	if (!aSession->HasBoardWatchers())
	{
		mWatchSnapshotTicker = 0;
		return;
	}
	if (mWatchSnapshotTicker > 0)
	{
		mWatchSnapshotTicker--;
		return;
	}
	mWatchSnapshotTicker = 7;

	uint8_t aBuffer[NetProto::SNAPSHOT_MAX_PARTS * NetProto::SNAPSHOT_PART_PAYLOAD];
	int aSize = BuildBoardSnapshot(aBuffer, (int)sizeof(aBuffer));
	if (aSize <= 0) return;

	uint8_t aSeats[NetProto::MAX_PLAYERS];
	int aSeatCount = aSession->GetBoardWatcherSeats(aSeats, NetProto::MAX_PLAYERS);
	for (int i = 0; i < aSeatCount; i++)
	{
		aSession->SendBoardSnapshot(aSeats[i], aBuffer, aSize);
	}
}

// ====================================================================================================
// @pvz-online: 观战批③——观看 UI。口径（2026-10-05 与用户敲定；2026-10-25 按用户定案
// 把「按住 V」改成「按 V 切换」）：
//   · 按 V 进入队友场地全屏观看（自己的模拟照跑不暂停）；再看一下 V 切到下一位队友
//     （按席位号循环）；Esc 退回；
//   · 观看中 1-6 直选席位（观看态优先拦截，1/2 不切血量显示）、R 重看当前对象；观看中
//     其余键吞掉（防止空格弹暂停菜单盖住观看层）；
//   · 自动重复的 V 只算一下（mWatchKeyHandled 压住，KeyUp/失焦轮询清回）；
//   · 结束原因 TIMEOUT/TARGET_LEFT 在收场后提示 ~2 秒（DrawWatchNotice）。
// 绘制全部只读 mRemoteSnapshot（纯展示数据），不建/不碰任何实体；坐标与棋盘同系。

bool Board::IsWatchingView()
{
	NetSession* aSession = mApp->mOnlineSession;
	return mWatchKeyHeld
		&& mApp->mGameScene == GameScenes::SCENE_PLAYING
		&& aSession != nullptr && aSession->IsWatching() && mObserverView && mObserverView->CanDraw(aSession);
}

// 挑默认观看席位：上次看的还在 → 接着看；否则按席位号最小的"非自己上座者"。
// 返回 SEAT_UNSET = 没别人可看（单人房）。
uint8_t Board::PickDefaultWatchSeat()
{
	NetSession* aSession = mApp->mOnlineSession;
	if (aSession == nullptr || !aSession->IsConnected()) return NetProto::SEAT_UNSET;
	if (mWatchLastSeat != NetProto::SEAT_UNSET && mWatchLastSeat != aSession->GetLocalSeat()
		&& aSession->CanWatchSeat(mWatchLastSeat))
	{
		return mWatchLastSeat;
	}
	for (uint8_t aSeat = 1; aSeat <= NetProto::MAX_PLAYERS; aSeat++)
	{
		if (aSession->CanWatchSeat(aSeat)) return aSeat;
	}
	return NetProto::SEAT_UNSET;
}

// 下一个可看席位：从 theAfter 的下一位起按席位号循环，跳过空席。
// 返回 SEAT_UNSET = 没别人可看。
static uint8_t NextWatchSeat(const NetSession* theSession, uint8_t theAfter)
{
	if (theAfter == NetProto::SEAT_UNSET) return NetProto::SEAT_UNSET;
	for (int aStep = 1; aStep <= NetProto::MAX_PLAYERS; aStep++)
	{
		uint8_t aSeat = (uint8_t)((theAfter + aStep - 1) % NetProto::MAX_PLAYERS + 1);
		if (theSession->CanWatchSeat(aSeat)) return aSeat;
	}
	return NetProto::SEAT_UNSET;
}

// KeyDown 钩子。返回 true = 这个键被观看功能吃掉（不落给血量键/暂停/ESC 链）。
bool Board::HandleBoardWatchKey(KeyCode theKey)
{
	NetSession* aSession = mApp->mOnlineSession;

	if (theKey == 'V')
	{
		// ESC 退场后压到真松手；按住期间的自动重复一次只算一下
		if (mWatchRearmBlocked || mWatchKeyHandled) return true;
		if (mApp->mGameScene != GameScenes::SCENE_PLAYING || !mApp->IsOnlineGame()
			|| aSession == nullptr || !aSession->IsConnected())
		{
			return false;	// 单机/不在局内：V 没有含义，落回原链
		}
		if (mWatchKeyHeld && aSession->IsWatching())
		{
			// 已在观看：V 切换到下一位队友（按席位号循环）；带冷却时提示稍等
			mWatchKeyHandled = true;
			uint8_t aSeat = NextWatchSeat(aSession, mWatchLastSeat);
			if (aSeat != NetProto::SEAT_UNSET && aSession->BeginWatch(aSeat)) mWatchLastSeat = aSeat;
			
			return true;
		}
		uint8_t aSeat = PickDefaultWatchSeat();
		if (aSeat == NetProto::SEAT_UNSET || !aSession->BeginWatch(aSeat))
		{
			return false;	// 没有可看的队友：不吞，V 当没按过
		}
		mWatchKeyHeld = true;
		mCoopWatchLatched = true;	// 切换式观看：松开 V 不退场，Esc/暂停才退
		mWatchKeyHandled = true;
		mWatchLastSeat = aSeat;
		return true;
	}

	if (!mWatchKeyHeld) return false;
    if(!IsWatchingView()&&theKey!=KeyCode::KEYCODE_ESCAPE&&theKey!='R'&&!(theKey>='1'&&theKey<='0'+NetProto::MAX_PLAYERS))return false;

	// 以下都在"V 还按着"期间（含被超时/离开收场后还没松手的尾巴）
	if (theKey == KeyCode::KEYCODE_ESCAPE)
	{
		if (aSession != nullptr && aSession->IsWatching()) aSession->EndWatch(true);
		mCoopWatchLatched=false;
		mWatchKeyHeld = false;		// 与松手同语义：要再看得松手重按
		mWatchRearmBlocked = true;	// 压住 V 自动重复，等真松手（KeyUp/轮询兜底）再解锁
		return true;
	}
    if(theKey=='R'&&aSession&&aSession->IsWatching()){aSession->BeginWatch(aSession->GetWatchTargetSeat());return true;}
	if (theKey >= '1' && theKey <= '0' + NetProto::MAX_PLAYERS)
	{
		// 已实际收场（如静默 STOP 刚进包、旗子还差一帧才清）：不吞选卡键，落回原链
		if (aSession == nullptr || !aSession->IsWatching()) return false;
		uint8_t aSeat = (uint8_t)(theKey - '0');
		if (aSession->CanWatchSeat(aSeat))
		{
			if (aSession->BeginWatch(aSeat)) mWatchLastSeat = aSeat;
		}
		return true;	// 观看态优先拦截 1/2：这里不落血量显示键
	}
	return IsWatchingView();	// 观看中别的键也吞（空格/回车不落暂停链）；没看上就照旧
}

// 观看层的血条小助手：黑底一圈 + 按血量变色（>60 绿 / >30 黄 / 其余红）
static void WatchDrawHealthBar(Graphics* g, int theX, int theY, int theW, int theH, int theHP)
{
	g->SetColor(Color(0, 0, 0, 170));
	g->FillRect(theX - 1, theY - 1, theW + 2, theH + 2);
	g->SetColor(theHP > 60 ? Color(70, 200, 70, 230) : (theHP > 30 ? Color(230, 200, 60, 230) : Color(220, 70, 60, 230)));
	g->FillRect(theX, theY, theW * theHP / 100, theH);
}

// 中央大字条（暂停/清完标记用）
static void WatchDrawCenterTag(Graphics* g, const char* theText, const Color& theColor)
{
	ModText::Font* aBigFont = ModText::GetFont(24, true);
	std::wstring aText = ModText::WideFromUtf8(theText);
	int aTextW = ModText::TextWidth(aBigFont, aText);
	int aBoxX = (BOARD_WIDTH - aTextW) / 2 - 16;
	g->SetColor(Color(0, 0, 0, 170));
	g->FillRect(aBoxX, 276, aTextW + 32, 44);
	ModText::DrawTextWide(g, aBigFont, aBoxX + 16, 282, aText, theColor, g->mClipRect);
}

void Board::DrawBoardWatch(Graphics* g)
{
    if(mObserverView)mObserverView->Draw(g,mApp->mOnlineSession);
}
void Board::DrawWatchNotice(Graphics*) {}

// @pvz-online: these keys address bank slots, not plant IDs; special tools retain their original inputs.
bool Board::HasPlantKeyboardControls()
{
	return (mApp->IsAdventureMode() || mApp->IsSurvivalMode()) &&
		!HasConveyorBeltSeedBank() && !mApp->IsSlotMachineLevel() && mSeedBank->mNumPackets > 0;
}

bool Board::HandlePlantKeyboardKey(KeyCode theKey)
{
	if ((theKey < '0' || theKey > '9') && theKey != 'Q') return false;
	if (!HasPlantKeyboardControls()) return false;

	// @pvz-online: CanInteractWithBoardButtons excludes held cards; switching needs the same scene gates separately.
	if (mApp->mGameScene != GameScenes::SCENE_PLAYING || mPaused || !mApp->mActive || mApp->mMinimized ||
		mApp->GetDialogCount() > 0 || mBoardFadeOutCounter >= 0 || mTimeStopCounter > 0 ||
		mApp->mCrazyDaveState != CrazyDaveState::CRAZY_DAVE_OFF ||
		mWidgetManager->mDownButtons != 0 || mWidgetManager->mActualDownButtons != 0 ||
		mWidgetManager->mKeyDown[KEYCODE_CONTROL] || mWidgetManager->mKeyDown[KEYCODE_MENU]) return true;
	CursorType aCursor = mCursorObject->mCursorType;
	if (aCursor != CursorType::CURSOR_TYPE_NORMAL && aCursor != CursorType::CURSOR_TYPE_PLANT_FROM_BANK &&
		aCursor != CursorType::CURSOR_TYPE_SHOVEL) return true;

	if (theKey == 'Q')
	{
		if (!mShowShovel || aCursor == CursorType::CURSOR_TYPE_SHOVEL) return true;
		if (aCursor != CursorType::CURSOR_TYPE_NORMAL) RefreshSeedPacketFromCursor();
		PickUpTool(GameObjectType::OBJECT_TYPE_SHOVEL);
	}
	else
	{
		int aSlot = theKey == '0' ? 9 : theKey - '1';
		if (aSlot >= mSeedBank->mNumPackets) return true;
		if (aCursor == CursorType::CURSOR_TYPE_PLANT_FROM_BANK && mCursorObject->mSeedBankIndex == aSlot) return true;
		SeedPacket& aPacket = mSeedBank->mSeedPackets[aSlot];
		if (!aPacket.CanPickUp())
		{
			// @pvz-online: the existing rejection path keeps the held card and its real cooldown intact.
			aPacket.MouseDown(0, 0, 1);
			return true;
		}
		if (aCursor != CursorType::CURSOR_TYPE_NORMAL) RefreshSeedPacketFromCursor();
		aPacket.MouseDown(0, 0, 1);
	}
	UpdateCursor();
	return true;
}

void Board::DrawKeyboardHint(Graphics* g, int theSlot, int theX, int theY)
{
	if (!HasPlantKeyboardControls() || mApp->mGameScene != GameScenes::SCENE_PLAYING || theSlot >= 10) return;
	// @pvz-online: game font in the card's top margin leaves cost and plant art readable.
	SexyChar aKey = (SexyChar)(theSlot < 0 ? 'Q' : (theSlot == 9 ? '0' : '1' + theSlot));
	SexyString aLabel(1, aKey);
	Graphics aHint(*g);
	aHint.SetFont(Sexy::FONT_CONTINUUMBOLD14);
	aHint.SetColor(Color(35, 30, 20));
	aHint.DrawString(aLabel, theX + 1, theY + 1);
	aHint.SetColor(Color(255, 255, 190));
	aHint.DrawString(aLabel, theX, theY);
}

//0x41B820
void Board::KeyDown(KeyCode theKey)
{
    if(theKey==KEYCODE_ESCAPE && CoopHud::Watching(this) && CoopHud::CloseWatchPicker(this))return;
    if(mApp->TeamProgressionInputBlocked())return;
    if (mApp->mOnlineSession && mApp->mOnlineSession->RelayBattleHeld()) {
        if(CoopHud::WaitingObserver(this)) {
            if(theKey>=KEYCODE_NUMPAD0&&theKey<=KEYCODE_NUMPAD9)theKey=static_cast<KeyCode>('0'+theKey-KEYCODE_NUMPAD0);
            if(HandleBoardWatchKey(theKey))return;
        }
        if(theKey==KEYCODE_ESCAPE)CoopHud::Action(this,12);
        return;
    }
    if(NextWaveControl::KeyDown(this,theKey))return;
    // @pvz-online: KeyCode is a VK, not a character: lowercase 't' is F5 and 'b' is NUMPAD2.
    // Win32 and SDL both normalize physical letter keys to uppercase; KeyChar handles text separately.
    if((theKey=='B') && mApp->IsOnlineGame()){CloseQuickChatPanel();mSunGiftSelectFrames=0;mApp->ShowCoopPlay();return;}
	// @pvz-online: normalize keypad digits before contextual panels consume their seat/item keys.
	if (theKey >= KEYCODE_NUMPAD0 && theKey <= KEYCODE_NUMPAD9)
		theKey = (KeyCode)('0' + theKey - KEYCODE_NUMPAD0);
	if (mWidgetManager->mIsKeyRepeat && ((theKey >= '0' && theKey <= '9') || theKey == 'Q' ||
		theKey == 'H' || theKey == 'J')) return;
	DoTypingCheck(theKey);

	// @pvz-online: 联机局内 T/E 唤出快捷聊天；面板开着时吞掉一切键（含 ESC/SPACE）
	if (HandleQuickChatKey(theKey)) return;

	// @pvz-online: 发阳光——G 进选择态、选择态中 1-6 直选队友席位（选择态优先拿 1-6，
	// 含选卡键 1/2；5 秒无操作自动退）
	if (HandleSunGiftKey(theKey)) return;

	// @pvz-online: 观战——V 切换观看/换人、Esc 退出，观看中 1-6 直选席位、一切键拦截
	// （必须排在选卡键之前：观看态优先拿数字当切人键）
	if (HandleBoardWatchKey(theKey)) return;
	if (HandlePlantKeyboardKey(theKey)) return;

	// @pvz-online: free the number row for plants; H/J health toggles remain a purely local display option.
	if ((theKey == 'H' || theKey == 'J') && mApp->mGameScene == GameScenes::SCENE_PLAYING &&
        mApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN &&
        mApp->mGameMode != GameMode::GAMEMODE_TREE_OF_WISDOM)
	{
		if (theKey == 'H')
		{
			gShowZombieHealthNumbers = !gShowZombieHealthNumbers;
		}
		else
		{
			gShowPlantHealthNumbers = !gShowPlantHealthNumbers;
		}
		return;
	}

	if (mApp->mGameScene == GameScenes::SCENE_LEVEL_INTRO && 
		mApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN && 
		mApp->mGameMode != GameMode::GAMEMODE_TREE_OF_WISDOM)
	{
		mCutScene->KeyDown(theKey);
	}
	else if (theKey == KeyCode::KEYCODE_RETURN || theKey == KeyCode::KEYCODE_SPACE)
	{
		if (IsScaryPotterDaveTalking() && mApp->mCrazyDaveMessageIndex != -1)
		{
			mChallenge->AdvanceCrazyDaveDialog();
		}
		else if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN || mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM)
		{
			mApp->mZenGarden->AdvanceCrazyDaveDialog();
		}
		else if (theKey == KeyCode::KEYCODE_SPACE && mApp->CanPauseNow())
		{
			mApp->PlaySample(Sexy::SOUND_PAUSE);
			mApp->DoPauseDialog();
		}
	}
	else if (theKey == KeyCode::KEYCODE_ESCAPE)
	{
		if (mCursorObject->mCursorType != CursorType::CURSOR_TYPE_NORMAL)
		{
			RefreshSeedPacketFromCursor();
		}
		else if (CanInteractWithBoardButtons() && mApp->mGameScene != GameScenes::SCENE_ZOMBIES_WON)
		{
			mApp->DoNewOptions(false);
		}
	}
}

// @pvz-online: 观战——松开 V 收场（主动发 END，对面立刻停推、不用等 6 秒保活超时）。
// 失焦时收不到 KeyUp，由 UpdateBoardWatch 的 mKeyDown 轮询兜底。
void Board::KeyUp(KeyCode theKey)
{
    if(mApp->TeamProgressionInputBlocked())return;
    NextWaveControl::KeyUp(this,theKey);
	if ((theKey == 'V') && (mWatchKeyHeld || mWatchRearmBlocked || mWatchKeyHandled))
	{
		// 切换式观看（2026-10-25 用户定案）：松开 V 不再退场——退场只认 Esc/暂停/按钮。
		// 这里只收"这一次按下"的账：自动重复的压制与 ESC 的重进闸一起放开。
		mWatchKeyHandled = false;
		mWatchRearmBlocked = false;
	}
}

static void TodCrash()
{
	TOD_ASSERT(false, "Crash%s", "!!!!");
}

//0x41B950（原版中废弃）
void Board::KeyChar(SexyChar theChar)
{
    if(mApp->TeamProgressionInputBlocked())return;
    if(mApp->IsRunMode() && (theChar=='n' || theChar=='N'))return;
    // @pvz-online: H/J are display keys, including with -tod; do not also spawn debug zombies.
    if ((theChar == _S('h') || theChar == _S('H') || theChar == _S('j') || theChar == _S('J')) &&
        mApp->mGameScene == GameScenes::SCENE_PLAYING &&
        mApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN &&
        mApp->mGameMode != GameMode::GAMEMODE_TREE_OF_WISDOM) return;
	// @pvz-online: WM_CHAR follows WM_KEYDOWN; selecting 6/7/8/Q must never also execute a debug cheat.
	if (HasPlantKeyboardControls() && ((theChar >= _S('0') && theChar <= _S('9')) ||
		theChar == _S('q') || theChar == _S('Q'))) return;
	if (!mApp->mDebugKeysEnabled)
		return;

	TodTraceAndLog("Board cheat key '%c'", theChar);

	// 验收跳板 A（2026-10-14 用户拍板 A+B，docs/03 §5.97）：'v' 开一张僵尸强化票。先走
	// 真入口 TryOpenZombieVote（关卡/档位条件全在），条件没到（比如这一关的票已经在开）
	// 就强开一张——只给验收看框和结算，不参与正式逻辑。注意合成按键到不了 KeyChar
	//（§5.95 教训：PostMessage 的 WM_KEYDOWN/WM_CHAR 都进不了焦点路由），钩子只对
	// 真人按键有效，自动化冒烟别依赖它。
	if ((theChar == _S('v') || theChar == _S('V')) && mApp->mRunState != nullptr)
	{
		if (!mApp->TryOpenZombieVote())
		{
			unsigned char aCand[RunState::RUN_ZOMBIE_VOTE_CHOICES];
			int aLevel = mApp->mRunState->GetPlayingLevelIndex();
			mApp->mRunState->RollZombieVoteChoices(aLevel, aCand);
			mApp->ZombieVoteOpenLocal(aLevel, aCand);
		}
		return;
	}

	// 验收跳板 A：'M' 钱包 +10000 币（AddCoins 自带 99999999 封顶）——重摇阶梯验收
	//（$100/$1,000/$10,000，§5.95）要真钱包；主菜单 'u'（+50000 连带全解锁+删冒险档）
	// 之外给个局内一口价的口，不碰其他进度。三选一屏开着时键盘焦点在弹窗上、这钩子
	// 收不到——先加钱再进屏（顺序见 §5.97）。
	// 47 修（2026-10-14 实机报障「按 M 无反应」）：log.txt 实锤到达的是小写 'm'
	//（键盘无 Shift），钩子只认大写才落空——大小写都收。门禁加 mRunState：钩子只在
	// 闯关局有效，禅境花园的 'm'（天降金盏花）原功能不让路。
	if (mApp->mRunState != nullptr && (theChar == _S('m') || theChar == _S('M')) && mApp->mPlayerInfo != nullptr)
	{
		mApp->mPlayerInfo->AddCoins(10000);
		TodTraceAndLog("[board] acceptance hook: +10000 coins (wallet %d)", mApp->mPlayerInfo->mCoins);
		ShowCoinBank();
		return;
	}

	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
	{
		if (theChar == _S('m'))
		{
			if (!mApp->mZenGarden->IsZenGardenFull(true))
			{
				PottedPlant aPottedPlant;
				aPottedPlant.InitializePottedPlant(SeedType::SEED_MARIGOLD);
				aPottedPlant.mDrawVariation = (DrawVariation)RandRangeInt((int)DrawVariation::VARIATION_MARIGOLD_WHITE, (int)DrawVariation::VARIATION_MARIGOLD_LIGHT_GREEN);
				mApp->mZenGarden->AddPottedPlant(&aPottedPlant);
			}
			return;
		}
		
		if (theChar == _S('+'))
		{
			if (!mApp->mZenGarden->IsZenGardenFull(true))
			{
				PottedPlant aPottedPlant;
				aPottedPlant.InitializePottedPlant(mApp->mZenGarden->PickRandomSeedType());
				mApp->mZenGarden->AddPottedPlant(&aPottedPlant);
			}
			return;
		}
		
		if (theChar == _S('a'))
		{
			if (!mApp->mZenGarden->IsZenGardenFull(true))
			{
				PottedPlant aPottedPlant;
				aPottedPlant.InitializePottedPlant(mApp->mZenGarden->PickRandomSeedType());
				aPottedPlant.mPlantAge = PottedPlantAge::PLANTAGE_FULL;
				mApp->mZenGarden->AddPottedPlant(&aPottedPlant);
			}
			return;
		}
		
		if (theChar == _S('f'))
		{
			Plant* aPlant = nullptr;
			while (IteratePlants(aPlant))
			{
				if (GetZenToolAt(aPlant->mPlantCol, aPlant->mRow) == nullptr && aPlant->mPottedPlantIndex >= 0)
				{
					PottedPlant* aPottedPlant = mApp->mZenGarden->PottedPlantFromIndex(aPlant->mPottedPlantIndex);
					PottedPlantNeed aNeed = mApp->mZenGarden->GetPlantsNeed(aPottedPlant);
					if (aNeed == PottedPlantNeed::PLANTNEED_WATER)
					{
						aPlant->mHighlighted = true;
						mApp->mZenGarden->MouseDownWithFeedingTool(aPlant->mX, aPlant->mY, CursorType::CURSOR_TYPE_WATERING_CAN);
						return;
					}
					else if (aNeed == PottedPlantNeed::PLANTNEED_FERTILIZER)
					{
						aPlant->mHighlighted = true;
						if (mApp->mPlayerInfo->mPurchases[(int)StoreItem::STORE_ITEM_FERTILIZER] <= PURCHASE_COUNT_OFFSET)
						{
							mApp->mPlayerInfo->mPurchases[(int)StoreItem::STORE_ITEM_FERTILIZER] = PURCHASE_COUNT_OFFSET + 1;
						}
						mApp->mZenGarden->MouseDownWithFeedingTool(aPlant->mX, aPlant->mY, CursorType::CURSOR_TYPE_FERTILIZER);
						return;
					}
					else if (aNeed == PottedPlantNeed::PLANTNEED_BUGSPRAY)
					{
						aPlant->mHighlighted = true;
						if (mApp->mPlayerInfo->mPurchases[(int)StoreItem::STORE_ITEM_BUG_SPRAY] <= PURCHASE_COUNT_OFFSET)
						{
							mApp->mPlayerInfo->mPurchases[(int)StoreItem::STORE_ITEM_BUG_SPRAY] = PURCHASE_COUNT_OFFSET + 1;
						}
						mApp->mZenGarden->MouseDownWithFeedingTool(aPlant->mX, aPlant->mY, CursorType::CURSOR_TYPE_BUG_SPRAY);
						return;
					}
					else if (aNeed == PottedPlantNeed::PLANTNEED_PHONOGRAPH)
					{
						aPlant->mHighlighted = true;
						mApp->mZenGarden->MouseDownWithFeedingTool(aPlant->mX, aPlant->mY, CursorType::CURSOR_TYPE_PHONOGRAPH);
						return;
					}
				}
			}
			return;
		}

		if (theChar == _S('r'))
		{
			Plant* aPlant = nullptr;
			while (IteratePlants(aPlant))
			{
				if (aPlant->mPottedPlantIndex >= 0)
				{
					TOD_ASSERT(aPlant->mPottedPlantIndex < mApp->mPlayerInfo->mNumPottedPlants);
					PottedPlant* aPottedPlant = &mApp->mPlayerInfo->mPottedPlant[aPlant->mPottedPlantIndex];
					mApp->mZenGarden->ResetPlantTimers(aPottedPlant);
				}
			}
			return;
		}

		if (theChar == _S('s'))
		{
			if (mApp->mZenGarden->IsStinkySleeping())
			{
				mApp->mZenGarden->WakeStinky();
			}
			else
			{
				mApp->mZenGarden->ResetStinkyTimers();
			}
			return;
		}

		if (theChar == _S('c'))
		{
			if (mApp->mPlayerInfo->mPurchases[(int)StoreItem::STORE_ITEM_CHOCOLATE] < PURCHASE_COUNT_OFFSET)
			{
				mApp->mPlayerInfo->mPurchases[(int)StoreItem::STORE_ITEM_CHOCOLATE] = PURCHASE_COUNT_OFFSET + 1;
			}
			else
			{
				mApp->mPlayerInfo->mPurchases[(int)StoreItem::STORE_ITEM_CHOCOLATE]++;
			}
			return;
		}

		if (theChar == _S(']'))
		{
			PottedPlant* aPottedPlant = mApp->mZenGarden->GetPottedPlantInWheelbarrow();
			if (aPottedPlant)
			{
				aPottedPlant->mSeedType = (SeedType)((int)aPottedPlant->mSeedType + 1);
				if (aPottedPlant->mSeedType == SeedType::SEED_GATLINGPEA)
				{
					aPottedPlant->mSeedType = SeedType::SEED_PEASHOOTER;
				}
				if (aPottedPlant->mSeedType == SeedType::SEED_FLOWERPOT)
				{
					aPottedPlant->mSeedType = SeedType::SEED_KERNELPULT;
				}
			}
			return;
		}
	}

	if (mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM)
	{
		if (theChar == _S('f'))
		{
			if (mApp->mPlayerInfo->mPurchases[(int)StoreItem::STORE_ITEM_TREE_FOOD] <= PURCHASE_COUNT_OFFSET)
			{
				mApp->mPlayerInfo->mPurchases[(int)StoreItem::STORE_ITEM_TREE_FOOD] = PURCHASE_COUNT_OFFSET + 1;
			}
			mChallenge->TreeOfWisdomFertilize();
		}
		else if (theChar == _S('g'))
		{
			mChallenge->TreeOfWisdomGrow();
		}
		else if (theChar == _S('b'))
		{
			mChallenge->mChallengeStateCounter = 1;
		}
		else if (theChar == _S('0'))
		{
			mApp->mPlayerInfo->mChallengeRecords[mApp->GetCurrentChallengeIndex()] = 0;
			mChallenge->TreeOfWisdomGrow();
		}
		else if (theChar == _S('1'))
		{
			mApp->mPlayerInfo->mChallengeRecords[mApp->GetCurrentChallengeIndex()] = 9;
			mChallenge->TreeOfWisdomGrow();
		}
		else if (theChar == _S('2'))
		{
			mApp->mPlayerInfo->mChallengeRecords[mApp->GetCurrentChallengeIndex()] = 19;
			mChallenge->TreeOfWisdomGrow();
		}
		else if (theChar == _S('3'))
		{
			mApp->mPlayerInfo->mChallengeRecords[mApp->GetCurrentChallengeIndex()] = 29;
			mChallenge->TreeOfWisdomGrow();
		}
		else if (theChar == _S('4'))
		{
			mApp->mPlayerInfo->mChallengeRecords[mApp->GetCurrentChallengeIndex()] = 39;
			mChallenge->TreeOfWisdomGrow();
		}
		else if (theChar == _S('5'))
		{
			mApp->mPlayerInfo->mChallengeRecords[mApp->GetCurrentChallengeIndex()] = 49;
			mChallenge->TreeOfWisdomGrow();
		}
		else if (theChar == _S('6'))
		{
			mApp->mPlayerInfo->mChallengeRecords[mApp->GetCurrentChallengeIndex()] = 98;
			mChallenge->TreeOfWisdomGrow();
		}
		else if (theChar == _S('7'))
		{
			mApp->mPlayerInfo->mChallengeRecords[mApp->GetCurrentChallengeIndex()] = 498;
			mChallenge->TreeOfWisdomGrow();
		}
		else if (theChar == _S('8'))
		{
			mApp->mPlayerInfo->mChallengeRecords[mApp->GetCurrentChallengeIndex()] = 998;
			mChallenge->TreeOfWisdomGrow();
		}

		return;
	}

	if (theChar == _S('<'))
	{
		mApp->DoNewOptions(false);
	}
	else if (theChar == _S('l'))
	{
		mApp->DoCheatDialog();
	}
	else if (theChar == _S('#'))
	{
		if (mApp->IsSurvivalMode())
		{
			if (mApp->mGameScene == GameScenes::SCENE_LEVEL_INTRO)
			{
				return;
			}

			mCurrentWave = mNumWaves;
			mChallenge->mSurvivalStage += 5;
			RemoveAllZombies();
			FadeOutLevel();
		}
	}
	else if (theChar == _S('!'))
	{
		mApp->mBoardResult = BoardResult::BOARDRESULT_CHEAT;
		if (IsLastStandStageWithRepick())
		{
			if (mNextSurvivalStageCounter == 0)
			{
				mCurrentWave = mNumWaves;
				RemoveAllZombies();
				FadeOutLevel();
			}
		}
		else if ((mApp->IsScaryPotterLevel() && !IsFinalScaryPotterStage()) || mApp->IsEndlessIZombie(mApp->mGameMode))
		{
			if (mNextSurvivalStageCounter == 0)
			{
				RemoveAllZombies();
				FadeOutLevel();
			}
		}
		else if (mApp->IsSurvivalMode())
		{
			if (mApp->mGameScene == GameScenes::SCENE_LEVEL_INTRO)
			{
				return;
			}

			mCurrentWave = mNumWaves;
			//if (!IsSurvivalStageWithRepick())
			//{
				RemoveAllZombies();
			//}
			FadeOutLevel();
		}
		else
		{
			RemoveAllZombies();
			FadeOutLevel();
			mBoardFadeOutCounter = 200;
		}
	}
	else if (theChar == _S('+'))
	{
		mApp->mBoardResult = BoardResult::BOARDRESULT_CHEAT;
		if (IsLastStandStageWithRepick())
		{
			if (mNextSurvivalStageCounter == 0)
			{
				mCurrentWave = mNumWaves;
				RemoveAllZombies();
				FadeOutLevel();
			}
		}
		else if ((mApp->IsScaryPotterLevel() && !IsFinalScaryPotterStage()) || mApp->IsEndlessIZombie(mApp->mGameMode))
		{
			if (mNextSurvivalStageCounter == 0)
			{
				RemoveAllZombies();
				FadeOutLevel();
			}
		}
		else if (mApp->IsSurvivalEndless(mApp->mGameMode))
		{
			if (mApp->mGameScene == GameScenes::SCENE_LEVEL_INTRO)
			{
				return;
			}

			mCurrentWave = mNumWaves;
			RemoveAllZombies();
			FadeOutLevel();
		}
		else if (mApp->IsSurvivalMode())
		{
			mChallenge->mSurvivalStage = 5;
			RemoveAllZombies();
			FadeOutLevel();
			mBoardFadeOutCounter = 200;
		}
		else
		{
			RemoveAllZombies();
			FadeOutLevel();
			mBoardFadeOutCounter = 200;
		}
	}
	else if (theChar == _S('8'))
	{
		mApp->mEasyPlantingCheat = !mApp->mEasyPlantingCheat;
	}
	else if (theChar == _S('7'))
	{
		mApp->ToggleSlowMo();
	}
	else if (theChar == _S('6'))
	{
		mApp->ToggleFastMo();
	}
	else if (theChar == _S('z'))
	{
		mDebugTextMode = (DebugTextMode)((int)mDebugTextMode + 1);
		if (mDebugTextMode > DebugTextMode::DEBUG_TEXT_COLLISION)
		{
			mDebugTextMode = DebugTextMode::DEBUG_TEXT_NONE;
		}
	}

	if (mApp->mGameScene != GameScenes::SCENE_PLAYING)
	{
		return;
	}

	Zombie* aBossZombie = GetBossZombie();
	if (aBossZombie && !aBossZombie->IsDeadOrDying())
	{
		if (theChar == _S('b'))
		{
			aBossZombie->mBossBungeeCounter = 0;
			return;
		}
		if (theChar == _S('u'))
		{
			aBossZombie->mSummonCounter = 0;
			return;
		}
		if (theChar == _S('s'))
		{
			aBossZombie->mBossStompCounter = 0;
			return;
		}
		if (theChar == _S('r'))
		{
			aBossZombie->BossRVAttack();
			return;
		}
		if (theChar == _S('h'))
		{
			aBossZombie->mBossHeadCounter = 0;
			return;
		}
		if (theChar == _S('d'))
		{
			aBossZombie->TakeDamage(10000, 0U);
			return;
		}
	}

	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_WAR_AND_PEAS || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_WAR_AND_PEAS_2)
	{
		if (theChar == _S('w'))
		{
			AddZombie(ZombieType::ZOMBIE_WALLNUT_HEAD, Zombie::ZOMBIE_WAVE_DEBUG);
			return;
		}
		if (theChar == _S('t'))
		{
			AddZombie(ZombieType::ZOMBIE_TALLNUT_HEAD, Zombie::ZOMBIE_WAVE_DEBUG);
			return;
		}
		if (theChar == _S('j'))
		{
			AddZombie(ZombieType::ZOMBIE_JALAPENO_HEAD, Zombie::ZOMBIE_WAVE_DEBUG);
			return;
		}
		if (theChar == _S('g'))
		{
			AddZombie(ZombieType::ZOMBIE_GATLING_HEAD, Zombie::ZOMBIE_WAVE_DEBUG);
			return;
		}
		if (theChar == _S('s'))
		{
			AddZombie(ZombieType::ZOMBIE_SQUASH_HEAD, Zombie::ZOMBIE_WAVE_DEBUG);
			return;
		}
	}

	if (theChar == _S('q'))
	{
		if (mApp->IsSurvivalEndless(mApp->mGameMode))
		{
			mApp->mEasyPlantingCheat = true;
			for (int y = 0; y < MAX_GRID_SIZE_X; y++)
			{
				for (int x = 0; x < MAX_GRID_SIZE_Y; x++)
				{
					if (CanPlantAt(x, y, SeedType::SEED_LILYPAD) == PlantingReason::PLANTING_OK)
					{
						AddPlant(x, y, SeedType::SEED_LILYPAD, SeedType::SEED_NONE);
					}
					if (CanPlantAt(x, y, SeedType::SEED_PUMPKINSHELL) == PlantingReason::PLANTING_OK)
					{
						if (x <= 6 || IsPoolSquare(x, y))
						{
							AddPlant(x, y, SeedType::SEED_PUMPKINSHELL, SeedType::SEED_NONE);
						}
					}
					if (CanPlantAt(x, y, SeedType::SEED_GATLINGPEA) == PlantingReason::PLANTING_OK)
					{
						if (x < 5)
						{
							AddPlant(x, y, SeedType::SEED_GATLINGPEA, SeedType::SEED_NONE);
						}
						else if (x == 5)
						{
							AddPlant(x, y, SeedType::SEED_TORCHWOOD, SeedType::SEED_NONE);
						}
						else if (x == 6)
						{
							AddPlant(x, y, SeedType::SEED_SPLITPEA, SeedType::SEED_NONE);
						}
						else if (y == 2 || y == 3)
						{
							AddPlant(x, y, SeedType::SEED_GLOOMSHROOM, SeedType::SEED_NONE);
							if (CanPlantAt(x, y, SeedType::SEED_INSTANT_COFFEE) == PlantingReason::PLANTING_OK)
							{
								AddPlant(x, y, SeedType::SEED_INSTANT_COFFEE, SeedType::SEED_NONE);
							}
						}
					}
				}
			}
		}
		else if (mApp->IsIZombieLevel())
		{
			mApp->mEasyPlantingCheat = true;
			for (int i = 0; i < 5; i++)
			{
				mChallenge->IZombiePlaceZombie(ZombieType::ZOMBIE_FOOTBALL, 6, i);
			}
		}
		else
		{
			mApp->mEasyPlantingCheat = true;
			for (int y = 0; y < MAX_GRID_SIZE_Y; ++y)
			{
				for (int x = 0; x < MAX_GRID_SIZE_X; ++x)
				{
					if (StageHasRoof() && CanPlantAt(x, y, SeedType::SEED_FLOWERPOT) == PlantingReason::PLANTING_OK)
					{
						AddPlant(x, y, SeedType::SEED_FLOWERPOT, SeedType::SEED_NONE);
					}
					if (CanPlantAt(x, y, SeedType::SEED_LILYPAD) == PlantingReason::PLANTING_OK)
					{
						AddPlant(x, y, SeedType::SEED_LILYPAD, SeedType::SEED_NONE);
					}
					if (CanPlantAt(x, y, SeedType::SEED_THREEPEATER) == PlantingReason::PLANTING_OK)
					{
						AddPlant(x, y, SeedType::SEED_THREEPEATER, SeedType::SEED_NONE);
					}
				}
			}

			if (!mChallenge->UpdateZombieSpawning())
			{
				int aWavesRemaining = std::min(mNumWaves - mCurrentWave, 20);
				while (aWavesRemaining)
				{
					SpawnZombieWave();
					aWavesRemaining--;
				}
			}

			if (mApp->IsScaryPotterLevel())
			{
				GridItem* aGridItem = nullptr;
				while (IterateGridItems(aGridItem))
				{
					if (aGridItem->mGridItemType == GridItemType::GRIDITEM_SCARY_POT)
					{
						mChallenge->ScaryPotterOpenPot(aGridItem);
					}
				}
			}
		}

		return;
	}

	if (theChar == _S('O'))
	{
		mApp->mEasyPlantingCheat = true;
		for (int y = 0; y < MAX_GRID_SIZE_Y; y++)
		{
			for (int x = 0; x < 3; x++)
			{
				if (CanPlantAt(x, y, SeedType::SEED_FLOWERPOT) == PlantingReason::PLANTING_OK)
				{
					AddPlant(x, y, SeedType::SEED_FLOWERPOT, SeedType::SEED_NONE);
				}
			}
		}
		return;
	}

	if (theChar == _S('?') || theChar == _S('/'))
	{
		if (mHugeWaveCountDown > 0)
		{
			mHugeWaveCountDown = 1;
		}
		else
		{
			mZombieCountDown = 6;
		}
		return;
	}

	if (theChar == _S('b'))
	{
		AddZombie(ZombieType::ZOMBIE_BUNGEE, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	if (theChar == _S('o'))
	{
		AddZombie(ZombieType::ZOMBIE_FOOTBALL, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	if (theChar == _S('s'))
	{
		AddZombie(ZombieType::ZOMBIE_DOOR, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	if (theChar == _S('L'))
	{
		AddZombie(ZombieType::ZOMBIE_LADDER, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	if (theChar == _S('y'))
	{
		AddZombie(ZombieType::ZOMBIE_YETI, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	if (theChar == _S('a'))
	{
		AddZombie(ZombieType::ZOMBIE_FLAG, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	if (theChar == _S('w'))
	{
		AddZombie(ZombieType::ZOMBIE_NEWSPAPER, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	if (theChar == _S('F'))
	{
		AddZombie(ZombieType::ZOMBIE_BALLOON, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	if (theChar == _S('n'))
	{
		if (StageHasPool())
		{
			AddZombie(ZombieType::ZOMBIE_SNORKEL, Zombie::ZOMBIE_WAVE_DEBUG);
		}
	}
	if (theChar == _S('c'))
	{
		AddZombie(ZombieType::ZOMBIE_TRAFFIC_CONE, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	if (theChar == _S('m'))
	{
		AddZombie(ZombieType::ZOMBIE_DANCER, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	if (theChar == _S('h'))
	{
		AddZombie(ZombieType::ZOMBIE_PAIL, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	//if (theChar == _S('H')
	//{
	//	AddZombie(ZombieType::ZOMBIE_PAIL, Zombie::ZOMBIE_WAVE_DEBUG);
	//	AddZombie(ZombieType::ZOMBIE_PAIL, Zombie::ZOMBIE_WAVE_DEBUG);
	//	AddZombie(ZombieType::ZOMBIE_PAIL, Zombie::ZOMBIE_WAVE_DEBUG);
	//	AddZombie(ZombieType::ZOMBIE_PAIL, Zombie::ZOMBIE_WAVE_DEBUG);
	//	AddZombie(ZombieType::ZOMBIE_PAIL, Zombie::ZOMBIE_WAVE_DEBUG);
	//	return;
	//}
	if (theChar == _S('D'))
	{
		AddZombie(ZombieType::ZOMBIE_DIGGER, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	if (theChar == _S('p'))
	{
		AddZombie(ZombieType::ZOMBIE_POLEVAULTER, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	if (theChar == _S('P'))
	{
		AddZombie(ZombieType::ZOMBIE_POGO, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	if (theChar == _S('R'))
	{
		if (StageHasPool())
		{
			AddZombie(ZombieType::ZOMBIE_DOLPHIN_RIDER, Zombie::ZOMBIE_WAVE_DEBUG);
		}
		return;
	}
	else if(theChar == _S('j'))
	{
		AddZombie(ZombieType::ZOMBIE_JACK_IN_THE_BOX, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	if (theChar == _S('g'))
	{
		AddZombie(ZombieType::ZOMBIE_GARGANTUAR, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	if (theChar == _S('G'))
	{
		AddZombie(ZombieType::ZOMBIE_REDEYE_GARGANTUAR, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	if (theChar == _S('i'))
	{
		AddZombie(ZombieType::ZOMBIE_ZAMBONI, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	if (theChar == _S('C'))
	{
		AddZombie(ZombieType::ZOMBIE_CATAPULT, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	if (theChar == _S('1'))
	{
		Plant* aPlant = GetTopPlantAt(0, 0, PlantPriority::TOPPLANT_ANY);
		if (aPlant)
		{
			aPlant->Die();
			mChallenge->ZombieAtePlant(aPlant);
			return;
		}
	}
	if (theChar == _S('B'))
	{
		mFogBlownCountDown = 2200;
		return;
	}
	if (theChar == _S('t'))
	{
		if (!CanAddBobSled())
		{
			int aRow = Rand(5);
			int aPos = 400;
			if (StageHasPool())
			{
				aRow = Rand(2);
			}
			else if (StageHasRoof())
			{
				aPos = 500;
			}
			mIceTimer[aRow] = 3000;
			mIceMinX[aRow] = aPos;
		}

		AddZombie(ZombieType::ZOMBIE_BOBSLED, Zombie::ZOMBIE_WAVE_DEBUG);
		return;
	}
	if (theChar == _S('r'))
	{
		SpawnZombiesFromGraves();
		return;
	}
	if (theChar == _S('0'))
	{
		AddSunMoney(100);
		mApp->PlaySample(SOUND_BUTTONCLICK);
		return;
	}
	if (theChar == _S('9'))
	{
		AddSunMoney(999999);
		mApp->PlaySample(SOUND_BUTTONCLICK);
		return;
	}
	if (theChar == _S('$'))
	{
		mApp->mPlayerInfo->AddCoins(100);
		mApp->PlaySample(SOUND_BUTTONCLICK);
		ShowCoinBank();
		return;
	}
	if (theChar == _S('-'))
	{
		mSunMoney -= 100;
		if (mSunMoney < 0)
		{
			mSunMoney = 0;
		}
		return;
	}
	if (theChar == _S('%'))
	{
		mApp->SwitchScreenMode(mApp->mIsWindowed, !mApp->Is3DAccelerated(), false);
	}
	if (theChar == _S('M'))
	{
		mApp->mMusic->mBurstOverride -= 2 - (mApp->mMusic->mBurstOverride != 1);
		return;
	}

	if (theChar == _S('\3') && mApp->mCtrlDown && mApp->mTodCheatKeys)
	{
		TodCrash();

		if (mHugeWaveCountDown > 0)
		{
			mHugeWaveCountDown = 1;
		}
		else
		{
			mZombieCountDown = 6;
		}
	}
}

//0x41B960
// GOTY @Patoke: 0x41E6E0
void Board::AddSunMoney(int theAmount)
{
    mSunMoney=int(std::clamp<int64_t>(int64_t(mSunMoney)+theAmount,0,mApp->IsRunMode()?INT_MAX:9990));
	if (mSunMoney >= 8000)
	{
		if (mApp->mPlayerInfo && !mApp->mPlayerInfo->mEarnedAchievements[SunnyDays])
		{
			ReportAchievement::GiveAchievement(mApp, SunnyDays, true);
		}
	}
}

//0x41B980
int Board::CountSunBeingCollected()
{
	int aCount = 0;
	Coin* aCoin = nullptr;
	while (IterateCoins(aCoin))
	{
		// mVisualOnly（发阳光的天降演出）不进账，也不能算进种植预算
		if (aCoin->mIsBeingCollected && aCoin->IsSun() && !aCoin->mVisualOnly)
		{
			aCount += aCoin->GetSunValue();
		}
	}
	return aCount;
}

//0x41B9F0
int Board::CountCoinsBeingCollected()
{
	int aCount = 0;
	Coin* aCoin = nullptr;
	while (IterateCoins(aCoin))
	{
		if (aCoin->mIsBeingCollected && aCoin->IsMoney())
		{
			aCount += aCoin->GetCoinValue(aCoin->mType);
		}
	}
	return aCount;
}

//0x41BA60
bool Board::TakeSunMoney(int theAmount)
{
    if(mApp->AdmissionBuilding()) {
        auto& state=mApp->GetRunState()->mAdmission;
        if(theAmount<0 || theAmount>state.budget)return false;
        state.budget-=theAmount;mApp->mAdmissionDirty=true;return true;
    }
	if (CanTakeSunMoney(theAmount))
	{
		mSunMoney -= theAmount;
        TeamPlay::SpendRestrictedSun(mApp,theAmount);
		return true;
	}

	mApp->PlaySample(Sexy::SOUND_BUZZER);
	mOutOfMoneyCounter = 70;
	return false;
}

//0x41BAB0
bool Board::CanTakeSunMoney(int theAmount)
{
    if(mApp->AdmissionBuilding())return theAmount>=0 && theAmount<=mApp->GetRunState()->mAdmission.budget;
	return theAmount>=0 && int64_t(theAmount) <= int64_t(mSunMoney) + CountSunBeingCollected();
}

//0x41BAD0
void Board::ProcessDeleteQueue()
{
	{
		Plant* aPlant = nullptr;
		while (mPlants.IterateNext(aPlant))
		{
			if (aPlant->mDead)
			{
				mPlants.DataArrayFree(aPlant);
			}
		}
	}
	{
		Zombie* aZombie = nullptr;
		while (mZombies.IterateNext(aZombie))
		{
			if (aZombie->mDead)
			{
				mZombies.DataArrayFree(aZombie);
			}
		}
	}
	{
		Projectile* aProjectile = nullptr;
		while (mProjectiles.IterateNext(aProjectile))
		{
			if (aProjectile->mDead)
			{
				mProjectiles.DataArrayFree(aProjectile);
			}
		}
	}
	{
		Coin* aCoin = nullptr;
		while (mCoins.IterateNext(aCoin))
		{
			if (aCoin->mDead)
			{
				mCoins.DataArrayFree(aCoin);
			}
		}
	}
	{
		LawnMower* aLawnMower = nullptr;
		while (mLawnMowers.IterateNext(aLawnMower))
		{
			if (aLawnMower->mDead)
			{
				mLawnMowers.DataArrayFree(aLawnMower);
			}
		}
	}
	{
		GridItem* aGridItem = nullptr;
		while (mGridItems.IterateNext(aGridItem))
		{
			if (aGridItem->mDead)
			{
				mGridItems.DataArrayFree(aGridItem);
			}
		}
	}
}

//0x41BE50
// GOTY @Patoke: 0x41EC10
bool Board::HasConveyorBeltSeedBank()
{
	return
		mApp->IsFinalBossLevel() || 
		mApp->IsMiniBossLevel() || 
		mApp->IsShovelLevel() || 
		mApp->IsWallnutBowlingLevel() ||
		mApp->IsLittleTroubleLevel() || 
		mApp->IsStormyNightLevel() || 
		mApp->IsBungeeBlitzLevel() || 
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_PORTAL_COMBAT || 
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_COLUMN || 
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_INVISIGHOUL;
}

//0x41BEE0
int Board::GetNumSeedsInBank()
{
	// @pvz-online: 闯关：卡槽数就是卡池（上限 10 格 = RUN_SEED_SLOTS），原版那套"随档案进度膨胀"的算法
	// 一概不算——闯关的卡池由这一局的三选一决定，和本机解锁到哪儿无关。
	if (mApp->IsRunMode())
	{
		int aCount = (int)mApp->GetRunState()->GetUsablePool().size();
		return aCount > RunState::RUN_SEED_SLOTS ? RunState::RUN_SEED_SLOTS : aCount;
	}

	if (mApp->IsScaryPotterLevel())
	{
		return 1;
	}
	if (mApp->IsWhackAZombieLevel())
	{
		return 3;
	}
	if (mApp->IsChallengeWithoutSeedBank())
	{
		return 0;
	}
	if (HasConveyorBeltSeedBank())
	{
		return 10;
	}
	if (mApp->IsSlotMachineLevel())
	{
		return 3;
	}
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ICE)
	{
		return 6;
	}
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED || mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED_TWIST)
	{
		return 0;
	}
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZOMBIQUARIUM)
	{
		return 2;
	}
	if (mApp->mGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_1 || mApp->mGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_2 ||
		mApp->mGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_3 || mApp->mGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_4)
	{
		return 3;
	}
	if (mApp->mGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_5 || mApp->mGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_6 ||
		mApp->mGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_7)
	{
		return 4;
	}
	if (mApp->mGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_8)
	{
		return 6;
	}
	if (mApp->mGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_9)
	{
		return 8;
	}
	if (mApp->mGameMode == GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_ENDLESS)
	{
		return 9;
	}

	int aNumSeeds = mApp->mPlayerInfo->mPurchases[(int)StoreItem::STORE_ITEM_PACKET_UPGRADE] + 6;
	int aSeedsAvailable = mApp->GetSeedsAvailable();
	return std::min(aNumSeeds, aSeedsAvailable);
}

//0x41C010
bool Board::StageIsNight()
{
	return 
		mBackground == BackgroundType::BACKGROUND_2_NIGHT || 
		mBackground == BackgroundType::BACKGROUND_4_FOG || 
		mBackground == BackgroundType::BACKGROUND_6_BOSS ||
		mBackground == BackgroundType::BACKGROUND_MUSHROOM_GARDEN || 
		mBackground == BackgroundType::BACKGROUND_ZOMBIQUARIUM;
}

//0x41C040
bool Board::StageHasGraveStones()
{
	if (mApp->IsWallnutBowlingLevel() ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_POGO_PARTY ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED_TWIST ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_PORTAL_COMBAT ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND ||
		mApp->IsIZombieLevel() ||
		mApp->IsScaryPotterLevel())
		return false;

	return mBackground == BackgroundType::BACKGROUND_2_NIGHT;
}

//0x41C0B0
bool Board::StageHasRoof()
{
	return (mBackground == BackgroundType::BACKGROUND_5_ROOF || mBackground == BackgroundType::BACKGROUND_6_BOSS);
}

//0x41C0D0
bool Board::StageHasPool()
{
	return (mBackground == BackgroundType::BACKGROUND_3_POOL || mBackground == BackgroundType::BACKGROUND_4_FOG);
}

bool Board::StageHas6Rows()
{
	return (mBackground == BackgroundType::BACKGROUND_3_POOL || mBackground == BackgroundType::BACKGROUND_4_FOG);
}

//0x41C0F0
bool Board::StageHasZombieWalkInFromRight()
{
	if (mApp->IsWhackAZombieLevel() ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ICE ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN ||
		mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM ||
		mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZOMBIQUARIUM ||
		mApp->IsFinalBossLevel() ||
		mApp->IsIZombieLevel() ||
		mApp->IsSquirrelLevel() ||
		mApp->IsScaryPotterLevel())
		return false;

	return true;
}

//0x41C170
bool Board::StageHasFog()
{
	return !mApp->IsStormyNightLevel() && mApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_INVISIGHOUL && mBackground == BackgroundType::BACKGROUND_4_FOG;
}

// GOTY @Patoke: inlined 0x41E669
bool Board::StageIsDayWithoutPool() {
	return mBackground == BackgroundType::BACKGROUND_1_DAY;
}

// GOTY @Patoke: inlined 0x41E5E6
bool Board::StageIsDayWithPool() {
	return mBackground == BackgroundType::BACKGROUND_3_POOL;
}

//0x41C1C0
int Board::LeftFogColumn()
{
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_AIR_RAID)		return 6;
	if (!mApp->IsAdventureMode())										return 5;
	if (mLevel == 31)													return 6;
	if (mLevel >= 32 && mLevel <= 36)									return 5;
	if (mLevel >= 37 && mLevel <= 40)									return 4;
	TOD_ASSERT();

	unreachable();
}

//0x41C210
int Board::GetSeedPacketPositionX(int theIndex)
{
	if (mApp->IsSlotMachineLevel())			return theIndex * 59 + 247;
	if (HasConveyorBeltSeedBank())			return theIndex * 50 + 91;
	
	if (mSeedBank->mNumPackets <= 7)		return theIndex * 59 + 85;
	else if (mSeedBank->mNumPackets == 8)	return theIndex * 54 + 81;
	else if (mSeedBank->mNumPackets == 9)	return theIndex * 52 + 80;
	else									return theIndex * 51 + 79;
}

//0x41C290
int Board::GetSeedBankExtraWidth()
{
	int aNumPackets = mSeedBank->mNumPackets;
	return aNumPackets <= 6 ? 0 : aNumPackets == 7 ? 60 : aNumPackets == 8 ? 76 : aNumPackets == 9 ? 112 : 153;
}

void Board::OffsetYForPlanting(int& theY, SeedType theSeedType)
{
	if (Plant::IsFlying(theSeedType) || theSeedType == SeedType::SEED_GRAVEBUSTER)
	{
		theY += 15;
	}
	if (theSeedType == SeedType::SEED_SPIKEWEED || theSeedType == SeedType::SEED_SPIKEROCK)
	{
		theY -= 15;
	}
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN && mBackground == BackgroundType::BACKGROUND_GREENHOUSE)
	{
		theY -= 25;
	}
}

//0x41C2D0
int Board::PlantingPixelToGridX(int theX, int theY, SeedType theSeedType)
{
	OffsetYForPlanting(theY, theSeedType);
	return PixelToGridX(theX, theY);
}

//0x41C320
int Board::PlantingPixelToGridY(int theX, int theY, SeedType theSeedType)
{
	OffsetYForPlanting(theY, theSeedType);

	int aGridY = PixelToGridY(theX, theY);
	if (theSeedType == SeedType::SEED_INSTANT_COFFEE)
	{
		int aGridX = PixelToGridX(theX, theY);
		
		// @pvz-online: 闯关里咖啡豆认任意植物（蘑菇全醒），吸附跟着放宽（原来只吸睡着的）
		Plant* aPlant = GetTopPlantAt(aGridX, aGridY, PlantPriority::TOPPLANT_ONLY_NORMAL_POSITION);
		if (aPlant && (mApp->IsRunMode() || aPlant->mIsAsleep))
		{
			return aGridY;
		}

		int aGridYDown = PixelToGridY(theX, theY + 30);
		if (aGridYDown != aGridY)
		{
			Plant* aPlantDown = GetTopPlantAt(aGridX, aGridYDown, PlantPriority::TOPPLANT_ONLY_NORMAL_POSITION);
			if (aPlantDown && (mApp->IsRunMode() || aPlantDown->mIsAsleep))
			{
				return aGridYDown;
			}
		}

		int aGridYUp = PixelToGridY(theX, theY - 50);
		if (aGridYUp != aGridY)
		{
			Plant* aPlantUp = GetTopPlantAt(aGridX, aGridYUp, PlantPriority::TOPPLANT_ONLY_NORMAL_POSITION);
			if (aPlantUp && (mApp->IsRunMode() || aPlantUp->mIsAsleep))
			{
				return aGridYUp;
			}
		}
	}
	return aGridY;
}

//0x41C4C0
int Board::PixelToGridX(int theX, int theY)
{
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
	{
		if (mBackground == BackgroundType::BACKGROUND_GREENHOUSE || 
			mBackground == BackgroundType::BACKGROUND_MUSHROOM_GARDEN || 
			mBackground == BackgroundType::BACKGROUND_ZOMBIQUARIUM)
		{
			return mApp->mZenGarden->PixelToGridX(theX, theY);
		}
	}

	if (theX < LAWN_XMIN)
		return -1;

	return ClampInt((theX - LAWN_XMIN) / 80, 0, MAX_GRID_SIZE_X - 1);
}

//0x41C530
int Board::PixelToGridXKeepOnBoard(int theX, int theY)
{
	int aGridX = PixelToGridX(theX, theY);
	return std::max(aGridX, 0);
}

//0x41C550
int Board::PixelToGridY(int theX, int theY)
{
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
	{
		if (mBackground == BackgroundType::BACKGROUND_GREENHOUSE ||
			mBackground == BackgroundType::BACKGROUND_MUSHROOM_GARDEN || 
			mBackground == BackgroundType::BACKGROUND_ZOMBIQUARIUM)
		{
			return mApp->mZenGarden->PixelToGridY(theX, theY);
		}
	}

	int aGridX = PixelToGridX(theX, theY);
	if (aGridX == -1 || theY < LAWN_YMIN)
		return -1;

	if (StageHasRoof())
	{
		if (aGridX < 5)
		{
			theY -= (4 - aGridX) * 20;
		}
		return ClampInt((theY - LAWN_YMIN) / 85, 0, MAX_GRID_SIZE_Y - 2);
	}
	else if (StageHasPool())
	{
		return ClampInt((theY - LAWN_YMIN) / 85, 0, MAX_GRID_SIZE_Y - 1);
	}
	else
	{
		return ClampInt((theY - LAWN_YMIN) / 100, 0, MAX_GRID_SIZE_Y - 2);
	}
}

//0x41C650
int Board::PixelToGridYKeepOnBoard(int theX, int theY)
{
	int aGridY = PixelToGridY(std::max(theX, 80), theY);
	return std::max(aGridY, 0);
}

//0x41C680
int Board::GridToPixelX(int theGridX, int theGridY)
{
	TOD_ASSERT(theGridX >= 0 && theGridX < MAX_GRID_SIZE_X);
	TOD_ASSERT(theGridY >= 0 && theGridY < MAX_GRID_SIZE_Y);
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
	{
		if (mBackground == BackgroundType::BACKGROUND_GREENHOUSE ||
			mBackground == BackgroundType::BACKGROUND_MUSHROOM_GARDEN || 
			mBackground == BackgroundType::BACKGROUND_ZOMBIQUARIUM)
		{
			return mApp->mZenGarden->GridToPixelX(theGridX, theGridY);
		}
	}

	return theGridX * 80 + LAWN_XMIN;
}

//0x41C6C0
float Board::GetPosYBasedOnRow(float thePosX, int theRow)
{
	if (StageHasRoof())
	{
		float aSlopeOffset = 0.0f;
		if (thePosX < 440.0f)
		{
			aSlopeOffset = (440.0f - thePosX) * 0.25f;
		}

		return GridToPixelY(8, theRow) + aSlopeOffset;
	}
	
	return GridToPixelY(0, theRow);
}

//0x41C740
int Board::GridToPixelY(int theGridX, int theGridY)
{
	TOD_ASSERT(theGridX >= 0 && theGridX < MAX_GRID_SIZE_X);
	TOD_ASSERT(theGridY >= 0 && theGridY < MAX_GRID_SIZE_Y);
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
	{
		if (mBackground == BackgroundType::BACKGROUND_GREENHOUSE ||
			mBackground == BackgroundType::BACKGROUND_MUSHROOM_GARDEN ||
			mBackground == BackgroundType::BACKGROUND_ZOMBIQUARIUM)
		{
			return mApp->mZenGarden->GridToPixelY(theGridX, theGridY);
		}
	}

	int aY;
	if (StageHasRoof())
	{
		int aSlopeOffset;
		if (theGridX < 5)
		{
			aSlopeOffset = (5 - theGridX) * 20;
		}
		else
		{
			aSlopeOffset = 0;
		}
		aY = theGridY * 85 + aSlopeOffset + LAWN_YMIN - 10;
	}
	else if (StageHasPool())
	{
		aY = theGridY * 85 + LAWN_YMIN;
	}
	else
	{
		aY = theGridY * 100 + LAWN_YMIN;
	}

	if (theGridX != -1 && mGridSquareType[theGridX][theGridY] == GridSquareType::GRIDSQUARE_HIGH_GROUND)
	{
		aY -= HIGH_GROUND_HEIGHT;
	}

	return aY;
}

ZombieID Board::ZombieGetID(Zombie* theZombie)
{
	return (ZombieID)mZombies.DataArrayGetID(theZombie);
}

Zombie* Board::ZombieGet(ZombieID theZombieID)
{
	return mZombies.DataArrayGet((unsigned int)theZombieID);
}

//0x41C7F0
Zombie* Board::ZombieTryToGet(ZombieID theZombieID)
{
	return mZombies.DataArrayTryToGet((unsigned int)theZombieID);
}

//0x41C820
int GetRectOverlap(const Rect& rect1, const Rect& rect2)
{
	int xmax, rmin, rmax;

	if (rect1.mX < rect2.mX)
	{
		rmin = rect1.mX + rect1.mWidth;
		rmax = rect2.mX + rect2.mWidth;
		xmax = rect2.mX;
	}
	else
	{
		rmin = rect2.mX + rect2.mWidth;
		rmax = rect1.mX + rect1.mWidth;
		xmax = rect1.mX;
	}

	if (rmin > xmax && rmin > rmax)
	{
		rmin = rmax;
	}

	return rmin - xmax;
}

//0x41C850
bool GetCircleRectOverlap(int theCircleX, int theCircleY, int theRadius, const Rect& theRect)
{
	int dx = 0;  // 圆心与矩形较近一条纵边的横向距离
	int dy = 0;  // 圆心与矩形较近一条横边的纵向距离
	bool xOut = false;  // 圆心横坐标是否不在矩形范围内
	bool yOut = false;  // 圆心纵坐标是否不在矩形范围内

	if (theCircleX < theRect.mX)
	{
		xOut = true;
		dx = theRect.mX - theCircleX;
	}
	else if (theCircleX > theRect.mX + theRect.mWidth)
	{
		xOut = true;
		dx = theCircleX - theRect.mX - theRect.mWidth;
	}
	if (theCircleY < theRect.mY)
	{
		yOut = true;
		dy = theRect.mY - theCircleY;
	}
	else if (theCircleY > theRect.mY + theRect.mHeight)
	{
		yOut = true;
		dy = theCircleY - theRect.mY - theRect.mHeight;
	}

	if (!xOut && !yOut)  // 如果圆心在矩形内
	{
		return true;
	}
	else if (xOut && yOut)
	{
		return static_cast<double>(dx) * dx + static_cast<double>(dy) * dy <= static_cast<double>(theRadius) * theRadius;
	}
	else if (xOut)
	{
		return dx <= theRadius;
	}
	else
	{
		return dy <= theRadius;
	}
}

//0x41C8F0
// GOTY @Patoke: 0x41F6B0
bool Board::IterateZombies(Zombie*& theZombie)
{
	while (mZombies.IterateNext(theZombie))
	{
		if (!theZombie->mDead)
		{
			return true;
		}
	}

	theZombie = (Zombie*)-1;
	return false;
}

//0x41C950
bool Board::IteratePlants(Plant*& thePlant)
{
	while (mPlants.IterateNext(thePlant))
	{
		if (!thePlant->mDead)
		{
			return true;
		}
	}

	thePlant = (Plant*)-1;
	return false;
}

//0x41C9B0
bool Board::IterateProjectiles(Projectile*& theProjectile)
{
	while (mProjectiles.IterateNext(theProjectile))
	{
		if (!theProjectile->mDead)
		{
			return true;
		}
	}

	theProjectile = (Projectile*)-1;
	return false;
}

//0x41CA10
bool Board::IterateCoins(Coin*& theCoin) 
{
	while (mCoins.IterateNext(theCoin))
	{
		if (!theCoin->mDead)
		{
			return true;
		}
	}

	theCoin = (Coin*)-1;
	return false;
}

//0x41CA70
bool Board::IterateLawnMowers(LawnMower*& theLawnMower)
{
	while (mLawnMowers.IterateNext(theLawnMower))
	{
		if (!theLawnMower->mDead)
		{
			return true;
		}
	}

	theLawnMower = (LawnMower*)-1;
	return false;
}

//0x41CAD0
bool Board::IterateGridItems(GridItem*& theGridItem)
{
	while (mGridItems.IterateNext(theGridItem))
	{
		if (!theGridItem->mDead)
		{
			return true;
		}
	}

	theGridItem = (GridItem*)-1;
	return false;
}

//0x41CB30
bool Board::IterateParticles(TodParticleSystem*& theParticle)
{
	while (mApp->mEffectSystem->mParticleHolder->mParticleSystems.IterateNext(theParticle))
	{
		if (!theParticle->mDead)
		{
			return true;
		}
	}

	theParticle = (TodParticleSystem*)-1;
	return false;
}

bool Board::IterateReanimations(Reanimation*& theReanimation)
{
	while (mApp->mEffectSystem->mReanimationHolder->mReanimations.IterateNext(theReanimation))
	{
		if (!theReanimation->mDead)
		{
			return true;
		}
	}

	theReanimation = (Reanimation*)-1;
	return false;
}

//0x41CBF0
void Board::KillAllPlantsInRadius(int theX, int theY, int theRadius)
{
	Plant* aPlant = nullptr;
	while (IteratePlants(aPlant))
	{
		if (GetCircleRectOverlap(theX, theY, theRadius, aPlant->GetPlantRect()))
		{
			mPlantsEaten++;
			aPlant->Die();
		}
	}
}

//0x41CC60
unsigned int Board::SeedNotRecommendedForLevel(SeedType theSeedType)
{
	unsigned int aNotRec = 0;
	// @pvz-online: 闯关里蘑菇全醒、咖啡豆改产阳光——"时机不对"的两条灰罩都不再成立
	if (Plant::IsNocturnal(theSeedType) && !StageIsNight() && !mApp->IsRunMode())
	{
		SetBit(aNotRec, NotRecommend::NOT_RECOMMENDED_NOCTURNAL, true);
	}
	if (theSeedType == SeedType::SEED_INSTANT_COFFEE && StageIsNight() && !mApp->IsRunMode())
	{
		SetBit(aNotRec, NotRecommend::NOT_RECOMMENDED_AT_NIGHT, true);
	}
	if (theSeedType == SeedType::SEED_GRAVEBUSTER && !StageHasGraveStones())
	{
		SetBit(aNotRec, NotRecommend::NOT_RECOMMENDED_NEEDS_GRAVES, true);
	}
	if (theSeedType == SeedType::SEED_PLANTERN && !StageHasFog())
	{
		SetBit(aNotRec, NotRecommend::NOT_RECOMMENDED_NEEDS_FOG, true);
	}
	if (theSeedType == SeedType::SEED_FLOWERPOT && !StageHasRoof())
	{
		SetBit(aNotRec, NotRecommend::NOT_RECOMMENDED_NEEDS_ROOF, true);
	}
	// @pvz-online: 闯关里水生四样（睡莲/缠绕海草/水兵菇/香蒲）都能种草坪，"需要泳池"的
	// 灰罩不再成立（与 CanPlantAt 同一定案）。
	if (!StageHasPool() && Plant::IsAquatic(theSeedType) && !mApp->IsRunMode())
	{
		SetBit(aNotRec, NotRecommend::NOT_RECOMMENDED_NEEDS_POOL, true);
	}
	return aNotRec;
}

//0x41CD70
int Board::CountCoinByType(CoinType theCoinType)
{
	int aCount = 0;

	Coin* aCoin = nullptr;
	while (IterateCoins(aCoin))
	{
		if (aCoin->mType == theCoinType)
		{
			aCount++;
		}
	}

	return aCount;
}

int Board::GetGraveStoneCount()
{
	int aCount = 0;

	GridItem* aGridItem = nullptr;
	while (IterateGridItems(aGridItem))
	{
		if (aGridItem->mGridItemType == GridItemType::GRIDITEM_GRAVESTONE)
		{
			aCount++;
		}
	}

	return aCount;
}

//0x41CDB0
void Board::DropLootPiece(int thePosX, int thePosY, int theDropFactor)
{
	if (mApp->IsFirstTimeAdventureMode())
	{
		if (mLevel == 22 && mCurrentWave > 5 && !mApp->mPlayerInfo->mHasUnlockedMinigames && CountCoinByType(CoinType::COIN_PRESENT_MINIGAMES) == 0)
		{
			mApp->PlayFoley(FoleyType::FOLEY_ART_CHALLENGE);
			AddCoin(thePosX, thePosY, CoinType::COIN_PRESENT_MINIGAMES, CoinMotion::COIN_MOTION_COIN);
			return;
		}
		if (mLevel == 36 && mCurrentWave > 5 && !mApp->mPlayerInfo->mHasUnlockedPuzzleMode && CountCoinByType(CoinType::COIN_PRESENT_PUZZLE_MODE) == 0)
		{
			mApp->PlayFoley(FoleyType::FOLEY_ART_CHALLENGE);
			AddCoin(thePosX, thePosY, CoinType::COIN_PRESENT_PUZZLE_MODE, CoinMotion::COIN_MOTION_COIN);
			return;
		}
	}

	int aDropHit = Rand(30000);
	if (mApp->IsFirstTimeAdventureMode() && mLevel == 11 && !mDroppedFirstCoin && mCurrentWave > 5)
	{
		aDropHit = 1000;
	}
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_COLUMN)
	{
		aDropHit *= 5;
	}

	if (mApp->IsWhackAZombieLevel())
	{
		int aSunChanceMin = 2500;
		int aSunChanceMax = mSunMoney > 500 ? 2800 : mSunMoney > 350 ? 3100 : mSunMoney > 200 ? 3700 : 5000;
		if (aDropHit >= aSunChanceMin * theDropFactor && aDropHit <= aSunChanceMax * theDropFactor)
		{
			mApp->PlayFoley(FoleyType::FOLEY_SPAWN_SUN);
			AddCoin(thePosX - 20, thePosY, CoinType::COIN_SUN, CoinMotion::COIN_MOTION_COIN);
			AddCoin(thePosX - 40, thePosY, CoinType::COIN_SUN, CoinMotion::COIN_MOTION_COIN);
			AddCoin(thePosX - 60, thePosY, CoinType::COIN_SUN, CoinMotion::COIN_MOTION_COIN);
			return;
		}
	}

	if (mTotalSpawnedWaves > 70)
		return;

	int aPottedPlantChance;
	if (!mApp->mZenGarden->CanDropPottedPlantLoot())
	{
		aPottedPlantChance = 0;
	}
	else if (mApp->IsAdventureMode() && !mApp->IsFirstTimeAdventureMode())
	{
		aPottedPlantChance = 24;
	}
	else
	{
		aPottedPlantChance = mApp->IsSurvivalEndless(mApp->mGameMode) ? 3 : 12;
	}

	int aChocolateChance = aPottedPlantChance;
	if (mApp->mZenGarden->CanDropChocolate())
	{
		if (mApp->IsAdventureMode() && !mApp->IsFirstTimeAdventureMode())
		{
			aChocolateChance = aPottedPlantChance + 72;
		}
		else
		{
			aChocolateChance = aPottedPlantChance + (mApp->IsSurvivalEndless(mApp->mGameMode) ? 9 : 36);
		}
	}

	int aDiamondChance = aChocolateChance + 14;
	int aGoldChance = aChocolateChance + 250;
	int aSilverChance = aChocolateChance + 2500;

	CoinType aCoinType;
	if (aDropHit < aPottedPlantChance * theDropFactor)
	{
		aCoinType = CoinType::COIN_PRESENT_PLANT;
	}
	else if (aDropHit < aChocolateChance * theDropFactor)
	{
		aCoinType = CoinType::COIN_CHOCOLATE;
	}
	else if (aDropHit < aDiamondChance * theDropFactor)
	{
		// @pvz-online: 卡槽升级买的"掉金币升钻石"不进联机/闯关局（§5.9），一律按未购买掉金币。
		aCoinType = (mApp->IsOnlineGame() || mApp->IsRunMode() ||
			mApp->mPlayerInfo->mPurchases[StoreItem::STORE_ITEM_PACKET_UPGRADE] < 1) ? CoinType::COIN_GOLD : CoinType::COIN_DIAMOND;
	}
	else if (aDropHit < aGoldChance * theDropFactor)
	{
		aCoinType = CoinType::COIN_GOLD;
	}
	else if (aDropHit < aSilverChance * theDropFactor)
	{
		aCoinType = CoinType::COIN_SILVER;
	}
	else return;

	if (mApp->IsWallnutBowlingLevel() && Coin::IsMoney(aCoinType))
		return;

	if (mApp->IsFirstTimeAdventureMode() && mLevel == 11)
	{
		int aMoney = Coin::GetCoinValue(CoinType::COIN_GOLD) * mLawnMowers.mSize;
		int aCost = StoreScreen::GetItemCost(StoreItem::STORE_ITEM_PACKET_UPGRADE);
		aMoney += mApp->mPlayerInfo->mCoins + CountCoinsBeingCollected();
		if (Coin::GetCoinValue(aCoinType) + aMoney >= aCost)
		{
			return;
		}
	}

	mApp->PlayFoley(FoleyType::FOLEY_SPAWN_SUN);
	AddCoin(thePosX - 40, thePosY, aCoinType, CoinMotion::COIN_MOTION_COIN);
	mDroppedFirstCoin = true;
}

//0x41D2C0
bool Board::CanDropLoot()
{
	return !mCutScene->ShouldRunUpsellBoard() && (!mApp->IsFirstTimeAdventureMode() || mLevel >= 11);
}

//0x41D320
bool Board::BungeeIsTargetingCell(int theGridX, int theGridY)
{
	Zombie* aZombie = nullptr;
	while (IterateZombies(aZombie))
	{
		if (!aZombie->IsDeadOrDying() && aZombie->mZombieType == ZombieType::ZOMBIE_BUNGEE && aZombie->mRow == theGridY && aZombie->mTargetCol == theGridX)
		{
			return true;
		}
	}
	return false;
}

//0x41D390
Zombie* Board::GetBossZombie()
{
	Zombie* aZombie = nullptr;
	while (IterateZombies(aZombie))
	{
		if (aZombie->mZombieType == ZombieType::ZOMBIE_BOSS)
		{
			return aZombie;
		}
	}
	return nullptr;
}

//0x41D3D0
Plant* Board::FindUmbrellaPlant(int theGridX, int theGridY)
{
	Plant* aPlant = nullptr;
	while (IteratePlants(aPlant))
	{
		if (aPlant->mSeedType == SeedType::SEED_UMBRELLA && !aPlant->NotOnGround() && GridInRange(theGridX, theGridY, aPlant->mPlantCol, aPlant->mRow, 1, 1))
		{
			return aPlant;
		}
	}
	return nullptr;
}

//0x41D450
void Board::DoFwoosh(int theRow)
{
	int aRenderOrder = MakeRenderOrder(RenderLayer::RENDER_LAYER_PARTICLE, theRow, 1);
	for (int i = 0; i < 12; i++)
	{
		Reanimation* aOriReanim = mApp->ReanimationTryToGet(mFwooshID[theRow][i]);
		if (aOriReanim)
		{
			aOriReanim->ReanimationDie();
		}

		float aPosX = 750.0f * i / 11.0f + 10.0f;
		float aPosY = GetPosYBasedOnRow(aPosX + 10.0f, theRow) - 10.0f;
		Reanimation* aFwoosh = mApp->AddReanimation(aPosX, aPosY, aRenderOrder, ReanimationType::REANIM_JALAPENO_FIRE);
		if (!aFwoosh)
		{
			mFwooshID[theRow][i] = ReanimationID::REANIMATIONID_NULL;
			continue;
		}
		aFwoosh->SetFramesForLayer("anim_flame");
		aFwoosh->mLoopType = ReanimLoopType::REANIM_LOOP_FULL_LAST_FRAME;
		aFwoosh->mAnimRate *= RandRangeFloat(0.7f, 1.3f);

		float aScale = RandRangeFloat(0.9f, 1.1f);
		float aFlip = Rand(2) ? 1.0f : -1.0f;
		aFwoosh->OverrideScale(aScale * aFlip, 1);

		mFwooshID[theRow][i] = mApp->ReanimationGetID(aFwoosh);
	}
	mFwooshCountDown = 100;
}

//0x41D630
void Board::UpdateFwoosh()
{
	if (mFwooshCountDown == 0)
		return;

	int aFwooshRemaining = TodAnimateCurve(50, 0, --mFwooshCountDown, 12, 0, TodCurves::CURVE_LINEAR);
	for (int aRow = 0; aRow < MAX_GRID_SIZE_Y; aRow++)
	{
		for (int i = 0; i < 12 - aFwooshRemaining; i++)
		{
			Reanimation* aFwoosh = mApp->ReanimationTryToGet(mFwooshID[aRow][i]);
			if (aFwoosh)
			{
				aFwoosh->SetFramesForLayer("anim_done");
				aFwoosh->mAnimRate = 15;
				aFwoosh->mLoopType = ReanimLoopType::REANIM_PLAY_ONCE_FULL_LAST_FRAME;
			}
			mFwooshID[aRow][i] = ReanimationID::REANIMATIONID_NULL;
		}
	}
}

//0x41D730
void Board::UpdateGridItems()
{
	const bool advanceGraves = mEnableGraveStones || (mApp->IsRunMode() && mApp->mGameScene == GameScenes::SCENE_PLAYING);
	GridItem* aGridItem = nullptr;
	while (IterateGridItems(aGridItem))
	{
		if (advanceGraves && aGridItem->mGridItemType == GridItemType::GRIDITEM_GRAVESTONE && aGridItem->mGridItemCounter < 100)
		{
			aGridItem->mGridItemCounter++;
		}

		if (aGridItem->mGridItemType == GridItemType::GRIDITEM_CRATER && mApp->mGameScene == GameScenes::SCENE_PLAYING)
		{
			if (aGridItem->mGridItemCounter > 0)
			{
				aGridItem->mGridItemCounter--;
			}
			if (aGridItem->mGridItemCounter == 0)
			{
				aGridItem->GridItemDie();
			}
		}
		aGridItem->Update();
	}
}

//0x41D7D0
bool Board::PlantingRequirementsMet(SeedType theSeedType)
{
	// @pvz-online: 闯关里紫卡全是"直接种"（R6 定案，见 CanPlantAt）——卡槽的"需要底座"
	// 门槛（拿不起来、点响蜂鸣、画灰）都不再适用，这里一处放行。
	if (mApp->IsRunMode()) return true;

	switch (theSeedType)
	{
	case SeedType::SEED_GATLINGPEA:			return CountPlantByType(SeedType::SEED_REPEATER);
	case SeedType::SEED_TWINSUNFLOWER:		return CountPlantByType(SeedType::SEED_SUNFLOWER);
	case SeedType::SEED_GLOOMSHROOM:		return CountPlantByType(SeedType::SEED_FUMESHROOM);
	case SeedType::SEED_CATTAIL:			return CountEmptyPotsOrLilies(SeedType::SEED_LILYPAD);
	case SeedType::SEED_WINTERMELON:		return CountPlantByType(SeedType::SEED_MELONPULT);
	case SeedType::SEED_GOLD_MAGNET:		return CountPlantByType(SeedType::SEED_MAGNETSHROOM);
	case SeedType::SEED_SPIKEROCK:			return CountPlantByType(SeedType::SEED_SPIKEWEED);
	case SeedType::SEED_COBCANNON:			return HasValidCobCannonSpot();
	default:								return true;
	}
}

//0x41D8A0
// GOTY @Patoke: 0x420670
int Board::KillAllZombiesInRadius(int theRow, int theX, int theY, int theRadius, int theRowRange, bool theBurn, int theDamageRangeFlags, int theDirectDamage, bool theExpandRadius)
{
	Zombie* aZombie = nullptr;
	int aKilledZombies = 0; // @Patoke: implemented this
	while (IterateZombies(aZombie))
	{
		if (aZombie->EffectedByDamage(theDamageRangeFlags))
		{
			Rect aZombieRect = aZombie->GetZombieRect();
			int aRowDist = aZombie->mRow - theRow;
			if (aZombie->mZombieType == ZombieType::ZOMBIE_BOSS)
			{
				aRowDist = 0;
			}

			if ((theExpandRadius || (aRowDist <= theRowRange && aRowDist >= -theRowRange)) && GetCircleRectOverlap(theX, theY, theRadius, aZombieRect))
			{
				if (theBurn)
				{
					// @pvz-online: theDirectDamage 透传给 ApplyBurn（0 = 默认）；毁灭菇单株升级
					//「Annihilation」的 6000 直伤覆写走这条（批八b；2026-10-09 夜 50000→6000）。
					aZombie->ApplyBurn(theDirectDamage);
				}
				else
				{
					// @pvz-online: 闯关 buff「爆破」：爆炸直伤 ×(1+60%/层)。走 theBurn=false
					// 这条的只有土豆雷；燃烧那条（樱桃/辣椒/末日菇）在 Zombie::ApplyBurn 里加。
					// 单株升级「宽装药」只加半径（见 Plant::DoSpecial 土豆雷支），这里不再乘单株。
					int aBlastBase = theDirectDamage > 0 ? theDirectDamage : 1800;
					aZombie->TakeDamage((int)(aBlastBase * mApp->RunBuffMul(RUN_BUFF_BLAST) + 0.5f), 18U);
				}

				aKilledZombies++;
			}
		}
	}

	int aGridX = PixelToGridXKeepOnBoard(theX, theY);
	int aGridY = PixelToGridYKeepOnBoard(theX, theY);
	GridItem* aGridItem = nullptr;
	while (IterateGridItems(aGridItem))
	{
		if (aGridItem->mGridItemType == GridItemType::GRIDITEM_LADDER)
		{
			Rect aLadderRect(GridToPixelX(aGridItem->mGridX, aGridItem->mGridY),
				GridToPixelY(aGridItem->mGridX, aGridItem->mGridY), 80, 80);
			if (theExpandRadius ? GetCircleRectOverlap(theX, theY, theRadius, aLadderRect) :
				GridInRange(aGridItem->mGridX, aGridItem->mGridY, aGridX, aGridY, theRowRange, theRowRange))
			{
				aGridItem->GridItemDie();
			}
		}
	}

	return aKilledZombies;
}

//0x41DA10
int Board::GetNumWavesPerSurvivalStage()
{
	if (mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_LAST_STAND || mApp->IsSurvivalNormal(mApp->mGameMode))
	{
		return 10;
	}
	else if (mApp->IsSurvivalHard(mApp->mGameMode) || mApp->IsSurvivalEndless(mApp->mGameMode))
	{
		return 20;
	}

	TOD_ASSERT();

	unreachable();
}

//0x41DA50
void Board::RemoveParticleByType(ParticleEffect theEffectType)
{
	TodParticleSystem* aParticle = nullptr;
	while (IterateParticles(aParticle))
	{
		if (aParticle->mEffectType == theEffectType)
		{
			aParticle->ParticleSystemDie();
		}
	}
}

//0x41DA90
bool Board::PlantUsesAcceleratedPricing(SeedType theSeedType)
{
	return Plant::IsUpgrade(theSeedType) && mApp->IsSurvivalEndless(mApp->mGameMode);
}

//0x41DAE0
int Board::GetCurrentPlantCost(SeedType theSeedType, SeedType theImitaterType)
{
	int aCost = Plant::GetCost(theSeedType, theImitaterType);
	if (PlantUsesAcceleratedPricing(theSeedType))
	{
		aCost += CountPlantByType(theSeedType) * 50;
	}
    if (theSeedType == SEED_IMITATER && theImitaterType != SEED_NONE)
    {
        if (mApp->RunExtraBuffCount(RUN_BUFF2_IMITATER_COLUMN) > 0) return aCost * 2;
        if (mApp->RunExtraBuffCount(RUN_BUFF2_IMITATER_FREE) > 0) return 0;
    }
	return aCost;
}

//0x41DB40
bool Board::CanUseGameObject(GameObjectType theGameObject)
{
	if (mApp->mGameMode == GameMode::GAMEMODE_TREE_OF_WISDOM)
	{
		return (theGameObject == GameObjectType::OBJECT_TYPE_TREE_FOOD) || (theGameObject == GameObjectType::OBJECT_TYPE_NEXT_GARDEN);
	}
	if (mApp->mGameMode != GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
	{
		return false;
	}

	if (theGameObject == GameObjectType::OBJECT_TYPE_WATERING_CAN)
	{
		return true;
	}
	if (theGameObject == GameObjectType::OBJECT_TYPE_NEXT_GARDEN)
	{
		return 
			mApp->mPlayerInfo->mPurchases[(int)StoreItem::STORE_ITEM_MUSHROOM_GARDEN] || 
			mApp->mPlayerInfo->mPurchases[(int)StoreItem::STORE_ITEM_AQUARIUM_GARDEN] ||
			mApp->mPlayerInfo->mPurchases[(int)StoreItem::STORE_ITEM_TREE_OF_WISDOM];
	}
	if (theGameObject == GameObjectType::OBJECT_TYPE_FERTILIZER)
	{
		return mApp->mPlayerInfo->mPurchases[(int)StoreItem::STORE_ITEM_FERTILIZER] > 0;
	}
	if (theGameObject == GameObjectType::OBJECT_TYPE_BUG_SPRAY)
	{
		return mApp->mPlayerInfo->mPurchases[(int)StoreItem::STORE_ITEM_BUG_SPRAY] > 0;
	}
	if (theGameObject == GameObjectType::OBJECT_TYPE_PHONOGRAPH)
	{
		return  mApp->mPlayerInfo->mPurchases[(int)StoreItem::STORE_ITEM_PHONOGRAPH] > 0;
	}
	if (theGameObject == GameObjectType::OBJECT_TYPE_CHOCOLATE)
	{
		return mApp->mPlayerInfo->mPurchases[(int)StoreItem::STORE_ITEM_CHOCOLATE] > 0;
	}
	if (theGameObject == GameObjectType::OBJECT_TYPE_WHEELBARROW)
	{
		return mApp->mPlayerInfo->mPurchases[(int)StoreItem::STORE_ITEM_WHEEL_BARROW] > 0;
	}
	if (theGameObject == GameObjectType::OBJECT_TYPE_GLOVE)
	{
		return mApp->mPlayerInfo->mPurchases[(int)StoreItem::STORE_ITEM_GARDENING_GLOVE] > 0;
	}
	if (theGameObject == GameObjectType::OBJECT_TYPE_MONEY_SIGN)
	{
		return mApp->CanShowZenGarden(); // @pvz-online: selling is part of the garden economy.
	}
	if (theGameObject == GameObjectType::OBJECT_TYPE_TREE_FOOD)
	{
		return false;
	}
	
	TOD_ASSERT();

	unreachable();
}

void Board::ShakeBoard(int theShakeAmountX, int theShakeAmountY)
{
	mShakeCounter = 12;
	mShakeAmountX = theShakeAmountX;
	mShakeAmountY = theShakeAmountY;
}

LawnMower* Board::FindLawnMowerInRow(int theRow)
{
	LawnMower* aLawnMower = nullptr;
	while (IterateLawnMowers(aLawnMower))
	{
		if (aLawnMower->mRow == theRow)
		{
			return aLawnMower;
		}
	}
	return nullptr;
}

Zombie* Board::GetWinningZombie()
{
	Zombie* aZombie = nullptr;
	while (IterateZombies(aZombie))
	{
		if (aZombie->mFromWave == Zombie::ZOMBIE_WAVE_WINNER)
		{
			return aZombie;
		}
	}
	return nullptr;
}

int Board::CountZombieByType(ZombieType theZombieType)
{
	int aCount = 0;

	Zombie* aZombie = nullptr;
	while (IterateZombies(aZombie))
	{
		if (aZombie->mZombieType == theZombieType)
		{
			aCount++;
		}
	}

	return aCount;
}

int Board::NumberZombiesInWave(int theWaveIndex)
{
	TOD_ASSERT(theWaveIndex >= 0 && theWaveIndex < MAX_ZOMBIE_WAVES && theWaveIndex < mNumWaves);

	for (int i = 0; i < MAX_ZOMBIES_IN_WAVE; i++)
	{
		if (mZombiesInWave[theWaveIndex][i] == ZombieType::ZOMBIE_INVALID)
		{
			return i;
		}
	}

	TOD_ASSERT();
	return 0;
}

bool Board::IsZombieTypeSpawnedOnly(ZombieType theZombieType)
{
	// @pvz-online: 桶钢门/路障报纸/桶报纸/铁门植物头五种只走闯关名单投放——生存模式的随机给怪池不能抽到它们。
	return PlantZombies::Family(theZombieType)>=0 || (theZombieType == ZombieType::ZOMBIE_BACKUP_DANCER || theZombieType == ZombieType::ZOMBIE_BOBSLED || theZombieType == ZombieType::ZOMBIE_IMP || theZombieType == ZombieType::ZOMBIE_PAIL_DOOR || theZombieType == ZombieType::ZOMBIE_CONE_NEWSPAPER || theZombieType == ZombieType::ZOMBIE_PAIL_NEWSPAPER ||
		theZombieType == ZombieType::ZOMBIE_PEA_HEAD_DOOR || theZombieType == ZombieType::ZOMBIE_WALLNUT_HEAD_DOOR || theZombieType == ZombieType::ZOMBIE_JALAPENO_HEAD_DOOR || theZombieType == ZombieType::ZOMBIE_GATLING_HEAD_DOOR || theZombieType == ZombieType::ZOMBIE_SQUASH_HEAD_DOOR);
}

bool Board::CheckForPostGameAchievements()
{
	bool aUnlockedNewChallenge = false;

	// @Patoke: implemented
	if (!mApp->IsAdventureMode() && !mApp->IsSurvivalMode() && !mApp->IsPuzzleMode())
	{
		int aMinigameIndex = mApp->mGameMode - GameMode::GAMEMODE_CHALLENGE_WAR_AND_PEAS;
		if (!mApp->mPlayerInfo->mMiniGamesCompleted[aMinigameIndex])
		{
			mApp->mPlayerInfo->mMiniGamesCompleted[aMinigameIndex] = true;
		}

		bool aHasCompletedAllMinigames = true;
		for (int i = 0; i < 20; i++)
		{
			if (!mApp->mPlayerInfo->mMiniGamesCompleted[i])
			{
				aHasCompletedAllMinigames = false;
				break;
			}
		}

		if (aHasCompletedAllMinigames)
		{
			if (ReportAchievement::GiveAchievement(mApp, BeyondTheGrave, false))
			{
				aUnlockedNewChallenge = true;
			}
		}
	}

	if (mApp->IsWhackAZombieLevel() || mApp->IsScaryPotterLevel() || mApp->IsWallnutBowlingLevel())
	{
		return aUnlockedNewChallenge;
	}

	if (!mApp->IsAdventureMode() && !mApp->IsSurvivalMode() && !mApp->IsPuzzleMode())
	{
		return aUnlockedNewChallenge;
	}
	else if (mLevel == FINAL_LEVEL)
	{
		if (ReportAchievement::GiveAchievement(mApp, HomeSecurity, false))
		{
			aUnlockedNewChallenge = true;
		}
	}

	if (StageIsDayWithPool() && !mPeaShooterUsed)
	{
		if (ReportAchievement::GiveAchievement(mApp, DontPea, false))
		{
			aUnlockedNewChallenge = true;
		}
	}
	if (StageHasRoof() && !HasConveyorBeltSeedBank() && !mCatapultPlantsUsed)
	{
		if (ReportAchievement::GiveAchievement(mApp, Grounded, false))
		{
			aUnlockedNewChallenge = true;
		}
	}
	if (StageIsNight() && !mMushroomsUsed)
	{
		if (ReportAchievement::GiveAchievement(mApp, NoFungusAmongUs, false))
		{
			aUnlockedNewChallenge = true;
		}
	}
	if (StageIsDayWithoutPool() && mMushroomAndCoffeeBeansOnly)
	{
		if (ReportAchievement::GiveAchievement(mApp, GoodMorning, false))
		{
			aUnlockedNewChallenge = true;
		}
	}

	return aUnlockedNewChallenge;
}

// @pvz-online: pooled IDs include generations; stale marks cannot attach to reused slots.
void Board::MarkRelayedZombie(Zombie* zombie)
{
    if (!zombie) return;
    for (auto it=mRelayedZombieIds.begin(); it!=mRelayedZombieIds.end(); )
        if (!mZombies.DataArrayTryToGet(*it)) it=mRelayedZombieIds.erase(it); else ++it;
    mRelayedZombieIds.insert((unsigned int)mZombies.DataArrayGetID(zombie));
}
bool Board::IsRelayedZombie(Zombie* zombie)
{
    return zombie && mRelayedZombieIds.count((unsigned int)mZombies.DataArrayGetID(zombie)) != 0;
}

// @pvz-online: markers belong to the final overlay, not behind the zombie's reanimation.
// Use its live body rectangle so jumping, balloon and giant units keep the marker attached.
void Board::DrawRelayedZombieMarkers(Graphics* g)
{
    Graphics marker(*g);
    Zombie* zombie = nullptr;
    while (IterateZombies(zombie))
    {
        if (!zombie->mVisible || zombie->mDead || zombie->IsDeadOrDying() ||
            zombie->mZombieHeight == ZombieHeight::HEIGHT_GETTING_BUNGEE_DROPPED ||
            !IsRelayedZombie(zombie)) continue;
        Rect body = zombie->GetZombieRect();
        int x = body.mX + body.mWidth / 2 - 9;
        int y = body.mY - 24;
        // Keep the relay badge beside the complete health-number column.
        if (ZombieHealthVisible()) {
            x = body.mX - 22;
            if (x < 0) x = body.mX + body.mWidth + 4;
        }
        if (x + 18 <= 0 || x >= BOARD_WIDTH || y + 18 <= 0 || y >= BOARD_HEIGHT) continue;
        marker.SetColor(Color(35, 30, 20, 230)); marker.FillRect(x, y, 18, 18);
        marker.SetColor(Color(255, 215, 70));
        marker.FillRect(x + 7, y + 2, 4, 8);
        marker.FillRect(x + 3, y + 8, 12, 3);
        marker.FillRect(x + 5, y + 11, 8, 3);
        marker.FillRect(x + 7, y + 14, 4, 2);
    }
}

// Legacy fields retain their old offsets and width for raw saves and old portable tags.
// New saves also persist the exact prefix fields in optional compatible data.
void Board::SyncLegacyWaveHealth()
{
    mZombieHealthWaveStart = static_cast<int>(std::min<int64_t>(mWaveHealth.start, INT_MAX));
    mZombieHealthToNextWave = static_cast<int>(std::min<int64_t>(mWaveHealth.next, INT_MAX));
}

void Board::RestoreLegacyWaveHealth()
{
    mWaveHealth.start = mZombieHealthWaveStart;
    mWaveHealth.next = mZombieHealthToNextWave;
}

bool Board::CanAllocateZombieAnimations(ZombieType type,int wave)
{
    if(PlantZombies::Armor(type) && (!mApp || !mApp->mEffectSystem ||
        !mApp->mEffectSystem->mAttachmentHolder ||
        !mApp->mEffectSystem->mAttachmentHolder->mAttachments.DataArrayCanAllocate(2))) return false;
    return mApp && mApp->mEffectSystem && mApp->mEffectSystem->mReanimationHolder &&
        mApp->mEffectSystem->mReanimationHolder->mReanimations.DataArrayCanAllocate(
            AnimationAdmission::ZombieGroup(type,wave) + mApp->mEffectSystem->mReanimationHolder->mPlantReservation);
}

// Planned cells remain authoritative while only missing actors are admitted.
bool Board::DrainDeferredPlantSetup()
{
    auto& state = mDeferredPlantSetup;
    while (state.HasPending())
    {
        const auto& item = state.pending[state.next];
        Plant* plant = state.kind == DeferredPlantSetup::SHOVEL ?
            AddPlant(item.x, item.y, static_cast<SeedType>(item.seed), SeedType::SEED_NONE) :
            NewPlant(item.x, item.y, static_cast<SeedType>(item.seed), SeedType::SEED_NONE);
        if (!plant) return false;
        if (state.kind == DeferredPlantSetup::I_ZOMBIE) mChallenge->IZombieSetupPlant(plant);
        else if (state.kind == DeferredPlantSetup::BEGHOULED) plant->mY = item.extra;
        else if (state.kind == DeferredPlantSetup::POTTER_COLUMN && item.seed == SeedType::SEED_POTATOMINE)
            plant->mStateCountdown = 10;
        ++state.next;
    }
    return true;
}

bool Board::CompleteDeferredPlantSetup()
{
    auto& state = mDeferredPlantSetup;
    if (state.flags & DeferredPlantSetup::INIT)
    {
        if (!mChallenge->CompleteInitPlants()) return false;
        state.flags &= ~DeferredPlantSetup::INIT;
    }
    if (state.flags & DeferredPlantSetup::NEXT_I_ZOMBIE)
    {
        if (!mChallenge->IZombieInitLevel()) return false;
        state.flags &= ~DeferredPlantSetup::NEXT_I_ZOMBIE;
    }
    if (state.flags & DeferredPlantSetup::START) StartLevel();
    if (state.flags) return false;
    if (state.HasPending())
    {
        if (state.kind == DeferredPlantSetup::SHOVEL) mChallenge->ShovelAddWallnuts();
        else DrainDeferredPlantSetup();
    }
    return !state.IsWaiting();
}
