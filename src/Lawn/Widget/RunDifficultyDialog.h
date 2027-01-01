#pragma once

#include "../../LawnApp.h"
#include "../Online/NetSession.h"
#include "../Run/RunState.h"
#include "../System/PlayerInfo.h"
#include "LawnDialog.h"
#include "OnlineUiDraw.h"
#include "RunPresetText.h"

class RunDifficultyDialog : public LawnDialog
{
    int mPressed = -1;
    bool mSaveFailed = false;

    static const char* Label(int tier) { return RunPresetText::Name(tier); }
    static Rect ChoiceRect(int tier) { return Rect(24 + (tier - 1) * 134, 170, 126, 46); }

    void Choose(int diff)
    {
        if (!CanChoose(mApp)) return;
        RunState* run = mApp->GetRunState();
        const auto previous = run->CurrentOptions();
        const int oldDiff = run->mDiff;
        const auto oldRules = run->mRules;
        if (diff != oldRules.tier) run->ApplyPreset(diff);
        run->mNextDifficultyPending = false;
        if (!run->Save(mApp->mPlayerInfo->mId))
        {
            run->mDiff = oldDiff;
            run->mRules = oldRules;
            run->mScale = previous.scale;
            run->mTempo = previous.tempo;
            run->mZombotany = previous.plants;
            run->mLadder = previous.ladder;
            run->mZombieBuffMode = previous.boosts;
            run->mSpeedTier = previous.speed;
            run->mFirstWave = previous.first;
            if (run->IsNewEndless()) run->mEndlessOptions = (run->mEndlessOptions & ~3) | previous.boss;
            else if (!run->IsEndless()) run->mBossFlag = (run->mBossFlag & RunState::BOSS_FINALE) | previous.boss;
            run->mNextDifficultyPending = true;
            mSaveFailed = true;
            MarkDirty();
            return;
        }
        mApp->KillDialog(Dialogs::DIALOG_RUN_DIFFICULTY);
    }

public:
    explicit RunDifficultyDialog(LawnApp* app)
        : LawnDialog(app, Dialogs::DIALOG_RUN_DIFFICULTY, true, "", "", "", Dialog::BUTTONS_NONE)
    {
        LawnApp::CenterDialog(this, 710, 245);
    }

    static bool CanChoose(LawnApp* app)
    {
        const RunState* run = app->GetRunState();
        const auto& session = app->mOnlineSession;
        return run && run->mNextDifficultyPending && !run->IsComplete() &&
            !app->mOnlineWaitingStartAck && !app->mOnlineRunStartHeld &&
            (!session || !session->IsActive() ||
                (session->GetRole() == NetSession::Role::HOST && !session->InWatchRoom() &&
                 !session->IsReconnecting() && session->mMatchMode < 0));
    }

    static bool Hold(LawnApp* app)
    {
        if (!CanChoose(app)) return false;
        if (!app->GetDialog(Dialogs::DIALOG_RUN_DIFFICULTY))
            app->AddDialog(Dialogs::DIALOG_RUN_DIFFICULTY, new RunDifficultyDialog(app));
        return true;
    }

    void Update() override
    {
        LawnDialog::Update();
        if (!CanChoose(mApp))
            mApp->KillDialog(Dialogs::DIALOG_RUN_DIFFICULTY);
    }

    void Draw(Graphics* g) override
    {
        const RunState* run = mApp->GetRunState();
        if (!run) return;
        SeatUi::Panel(g, Rect(0, 0, mWidth, mHeight));
        const auto heading = ModText::Tr("第 ", "Level ") + std::to_string(run->mLevelIndex + 1) +
            ModText::Tr(" 关难度", " difficulty");
        SeatUi::Text(g, heading, 24, 47, 662, 28, Color(245, 230, 165), true);
        const bool previewing = RunRules::Valid(mPressed) && mPressed != run->mRules.tier;
        const auto current = std::string(previewing ? ModText::Tr("切换至  ", "Switch to  ") : ModText::Tr("当前难度  ", "Current  ")) + (previewing ? Label(mPressed) : run->mRules.tier ? Label(run->mRules.tier) : ModText::Tr("旧版设置","Legacy")) +
            (run->mRules.overrides ? ModText::Tr(" · 保留自定义项"," / Custom options kept") : "") +
            (run->RandomBuffs() ? ModText::Tr(" · 随机模式"," / Random mode") : "");
        SeatUi::Text(g, current, 24, 85, 662, 20, Color(225, 225, 210), true);
        if (mSaveFailed)
            SeatUi::Text(g, ModText::Tr("保存失败，请检查存储空间后重试。", "Save failed. Check storage and retry."),
                24, 119, 662, 17, Color(255, 180, 135), true);
        else {
            const int preview = RunRules::Valid(mPressed) ? mPressed : run->mRules.tier;
            if (preview) {
                auto values = RunRules::Defaults(preview, run->IsEndless());
                values.Keep(run->CurrentOptions(), run->mRules.overrides);
                const auto summary = std::string(ModText::Tr("首波 ","First wave ")) +
                    std::to_string(values.first == 1 ? 18 : values.first == 2 ? 60 : 30) +
                    ModText::Tr(" 秒 · 每阶段强化 ","s / Boosts per stage ") + std::to_string(values.boosts) +
                    ModText::Tr(" · 移速成长 "," / Speed ") + (values.speed == 1 ? "+3%" : values.speed == 2 ? "+5%" : "0%");
                SeatUi::Text(g, summary, 24, 120, 662, 17, Color(231,213,168), true);
            } else SeatUi::Button(g, Rect(223,112,264,42), ModText::Tr("沿用旧版设置","Keep legacy settings"),true,mPressed==0,false);
        }
        for (int diff = RunRules::CASUAL; diff <= RunRules::NIGHTMARE; ++diff)
            SeatUi::Button(g, ChoiceRect(diff), Label(diff), true, diff == mPressed, diff == run->mRules.tier);
    }

    void MouseDown(int x, int y, int clicks) override
    {
        mPressed = -1;
        const auto* run = mApp->GetRunState();
        if (run && !run->mRules.tier && !mSaveFailed && clicks > 0 && clicks != 3 && Rect(223,112,264,42).Contains(x,y))
            mPressed = 0;
        if (clicks > 0 && clicks != 3)
            for (int diff = RunRules::CASUAL; diff <= RunRules::NIGHTMARE; ++diff)
                if (ChoiceRect(diff).Contains(x, y)) mPressed = diff;
        MarkDirty();
    }

    void MouseUp(int x, int y, int clicks) override
    {
        const int pressed = mPressed;
        mPressed = -1;
        MarkDirty();
        if (clicks != 3 && pressed == 0 && Rect(223,112,264,42).Contains(x,y)) Choose(0);
        else if (clicks != 3 && pressed > 0 && ChoiceRect(pressed).Contains(x, y))
            Choose(pressed);
    }

    void KeyDown(KeyCode key) override
    {
        if (key == KEYCODE_ESCAPE || key == KEYCODE_RETURN)
            if (const RunState* run = mApp->GetRunState()) Choose(run->mRules.tier);
    }
};
