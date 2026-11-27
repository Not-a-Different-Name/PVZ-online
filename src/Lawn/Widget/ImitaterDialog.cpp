#include "graphics/Font.h"
#include "../../Resources.h"
#include "../ModText.h"
#include "../Run/RunImitation.h"
/*
 * Copyright (C) 2026 Zhou Qiankang <wszqkzqk@qq.com>
 *
 * SPDX-License-Identifier: LGPL-3.0-or-later
 *
 * This file is part of PvZ-Portable.
 *
 * PvZ-Portable is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * PvZ-Portable is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with PvZ-Portable. If not, see <https://www.gnu.org/licenses/>.
 */

#include "../Plant.h"
#include "GameButton.h"
#include "../SeedPacket.h"
#include "../../LawnApp.h"
#include "ImitaterDialog.h"
#include "SeedChooserScreen.h"
#include "../ToolTipWidget.h"
#include "../../GameConstants.h"
#include "widget/WidgetManager.h"

constexpr const int IMITATER_DIALOG_WIDTH = 500;
constexpr const int IMITATER_DIALOG_HEIGHT = 600;

ImitaterDialog::ImitaterDialog() :
	LawnDialog(gLawnApp, Dialogs::DIALOG_IMITATER, true, "[CHOOSE_SEED_TO_COPY]", "", "[DIALOG_BUTTON_OK]", Dialog::BUTTONS_YES_NO)
{
	CalcSize(IMITATER_DIALOG_WIDTH - mWidth, IMITATER_DIALOG_HEIGHT - mHeight);
	mToolTip = std::make_unique<ToolTipWidget>();
	mClip = false;
	mToolTipSeed = SeedType::SEED_NONE;
	mLawnYesButton->mBtnNoDraw = true;
	mLawnYesButton->mMouseVisible = false;
	mLawnNoButton->mBtnNoDraw = true;
	mLawnNoButton->mMouseVisible = false;
}

ImitaterDialog::~ImitaterDialog() = default;

SeedType ImitaterDialog::SeedHitTest(int x, int y)
{
	for (SeedType aSeedType = (SeedType)0; aSeedType < SeedType::SEED_GATLINGPEA; aSeedType = (SeedType)(aSeedType + 1))
	{
		if (mApp->HasSeedType(aSeedType))
		{
			int aSeedX, aSeedY;
			GetSeedPosition(aSeedType, aSeedX, aSeedY);
			if (Rect(aSeedX, aSeedY, SEED_PACKET_WIDTH, SEED_PACKET_HEIGHT).Contains(x, y))
			{
				return aSeedType;
			}
		}
	}
	return SeedType::SEED_NONE;
}

void ImitaterDialog::UpdateCursor()
{
	SeedType aSeedType = SeedHitTest(mApp->mWidgetManager->mLastMouseX - mX, mApp->mWidgetManager->mLastMouseY - mY);
	if (aSeedType != SeedType::SEED_NONE && !mApp->mSeedChooserScreen->SeedNotAllowedToPick(aSeedType))
	{
		mApp->SetCursor(CURSOR_HAND);
	}
	else
	{
		mApp->SetCursor(CURSOR_POINTER);
	}
}

void ImitaterDialog::Update()
{
	LawnDialog::Update();
    if (mPendingImitation != SEED_NONE)
    {
        mApp->SetCursor(CURSOR_HAND);
        return;
    }
	ShowToolTip();
	UpdateCursor();
}

void ImitaterDialog::GetSeedPosition(int theIndex, int& x, int& y)
{
	x = (theIndex % 8) * (SEED_PACKET_WIDTH + 1) + mWidth / 2 - 210;
	y = (theIndex / 8) * (SEED_PACKET_HEIGHT + 1) + 112;
}

static const char* ImitationFormName(SeedType target, bool alternate)
{
    switch (target)
    {
    case SEED_SNOWPEA: return alternate ? ModText::Tr("冰瓜化", "Winter melon shots") : ModText::Tr("寒冰贯通", "Piercing snow peas");
    case SEED_WALLNUT: return alternate ? ModText::Tr("保龄球", "Bowling") : ModText::Tr("坚守", "Defensive wall");
    case SEED_KERNELPULT: return alternate ? ModText::Tr("加农炮", "Artillery") : ModText::Tr("黄油投手", "Butter lobber");
    case SEED_STARFRUIT: return alternate ? ModText::Tr("穿透星", "Piercing stars") : ModText::Tr("追踪星", "Homing stars");
    case SEED_SUNSHROOM: return alternate ? ModText::Tr("催长", "Boosted growth") : ModText::Tr("掌中阳光", "Tap for sun");
    case SEED_CABBAGEPULT: return alternate ? ModText::Tr("保龄球", "Bowling") : ModText::Tr("重投", "Heavy toss");
    default: return "";
    }
}

static Rect ImitationChoiceBox(int width, bool alternate)
{
    return Rect(width / 2 - 184 + (alternate ? 188 : 0), 166, 180, 90);
}

void ImitaterDialog::Draw(Graphics* g)
{
	LawnDialog::Draw(g);
    if (mPendingImitation != SEED_NONE)
    {
        mToolTip->mVisible = false;
        for (bool alternate : {false, true})
        {
            const Rect box = ImitationChoiceBox(mWidth, alternate);
            g->SetColor(Color(38, 48, 51));
            g->FillRect(box);
            g->SetColor(Color(175, 158, 105));
            g->DrawRect(box);
            RunImitation::Scope copy(mApp->GetRunState(), mPendingImitation,
                alternate ? RunImitation::Alternate : RunImitation::Primary);
            DrawSeedPacket(g, box.mX + (box.mWidth - SEED_PACKET_WIDTH) / 2,
                box.mY - 8, SEED_IMITATER, mPendingImitation, 0, 255, true, false);
            const char* label = ImitationFormName(mPendingImitation, alternate);
            auto* font = ModText::FontFor(Sexy::FONT_CONTINUUMBOLD14, 18);
            g->SetFont(font);
            g->SetColor(Color(246, 231, 185));
            g->DrawString(label, box.mX + (box.mWidth - font->StringWidth(label)) / 2, box.mY + 76);
        }
        return;
    }
	g->SetLinearBlend(true);
	for (SeedType aSeedType = (SeedType)0; aSeedType < SeedType::SEED_GATLINGPEA; aSeedType = (SeedType)(aSeedType + 1))
	{
		if (mApp->HasSeedType(aSeedType))
		{
			int aSeedX, aSeedY;
			GetSeedPosition(aSeedType, aSeedX, aSeedY);
			bool aGrayed = mApp->mSeedChooserScreen->SeedNotAllowedToPick(aSeedType) || mApp->mSeedChooserScreen->SeedNotRecommendedToPick(aSeedType);
            RunImitation::Scope copy(mApp->GetRunState(), aSeedType,
                mApp->RunExtraBuffCount(RUN_BUFF2_IMITATER_ALL) > 0 ? RunImitation::Primary : 0);
			DrawSeedPacket(g, aSeedX, aSeedY, SeedType::SEED_IMITATER, aSeedType, 0, aGrayed ? 115 : 255, true, false);
		}
	}
	mToolTip->Draw(g);
}

void ImitaterDialog::ShowToolTip()
{
	if (!mApp->mWidgetManager->mMouseIn || !mApp->mActive)
	{
		RemoveToolTip();
		return;
	}

	SeedType aSeedType = SeedHitTest(mApp->mWidgetManager->mLastMouseX - mX, mApp->mWidgetManager->mLastMouseY - mY);
	if (aSeedType == SeedType::SEED_NONE)
	{
		RemoveToolTip();
	}
	else if (aSeedType != mToolTipSeed)
	{
		RemoveToolTip();
		uint aRecFlags = mApp->mSeedChooserScreen->SeedNotRecommendedToPick(aSeedType);
		if (mApp->mSeedChooserScreen->SeedNotAllowedToPick(aSeedType))
		{
			mToolTip->SetWarningText("[NOT_ALLOWED_ON_THIS_LEVEL]");
		}
		else if (aRecFlags)
		{
			if (TestBit(aRecFlags, NotRecommend::NOT_RECOMMENDED_NOCTURNAL))
			{
				mToolTip->SetWarningText("[NOCTURNAL_WARNING]");
			}
			else
			{
				mToolTip->SetWarningText("[NOT_RECOMMENDED_FOR_LEVEL]");
			}
		}
		else
		{
			mToolTip->SetWarningText("");
		}
		mToolTip->SetTitle(Plant::GetNameString(SeedType::SEED_IMITATER, aSeedType));
		mToolTip->SetLabel(Plant::GetToolTip(aSeedType));

		int aSeedX, aSeedY;
		GetSeedPosition(aSeedType, aSeedX, aSeedY);
		mToolTip->mX = (SEED_PACKET_WIDTH - mToolTip->mWidth) / 2 + aSeedX;
		mToolTip->mY = SEED_PACKET_HEIGHT + aSeedY;
		mToolTip->mVisible = true;
		mToolTipSeed = aSeedType;
	}
}

void ImitaterDialog::RemoveToolTip()
{
	mToolTip->mVisible = false;
	mToolTipSeed = SeedType::SEED_NONE;
}

void ImitaterDialog::ChooseImitation(SeedType target, unsigned char form)
{
    auto* aSeedChooser = mApp->mSeedChooserScreen.get();
    if (!aSeedChooser || aSeedChooser->SeedNotAllowedToPick(target))
        return;
    ChosenSeed& aImitater = aSeedChooser->mChosenSeeds[SeedType::SEED_IMITATER];
    aImitater.mSeedState = ChosenSeedState::SEED_IN_CHOOSER;
    aImitater.mImitaterType = target;
    aImitater.mRunImitationForm = form;
    aImitater.mX = aSeedChooser->mImitaterButton->mX;
    aImitater.mY = aSeedChooser->mImitaterButton->mY;
    aSeedChooser->ClickedSeedInChooser(aImitater);
    aSeedChooser->UpdateImitaterButton();
    mApp->KillDialog(mId);
}

void ImitaterDialog::MouseDown(int x, int y, int theClickCount)
{
    if (mPendingImitation != SEED_NONE)
    {
        for (bool alternate : {false, true})
            if (ImitationChoiceBox(mWidth, alternate).Contains(x, y))
            {
                ChooseImitation(mPendingImitation, alternate ? RunImitation::Alternate : RunImitation::Primary);
                return;
            }
        mPendingImitation = SEED_NONE;
        return;
    }

    const SeedType target = SeedHitTest(x, y);
    if (target == SEED_NONE)
    {
        Widget::MouseDown(x, y, theClickCount);
        return;
    }
    if (!mApp->mSeedChooserScreen || mApp->mSeedChooserScreen->SeedNotAllowedToPick(target))
        return;

    const bool full = mApp->RunExtraBuffCount(RUN_BUFF2_IMITATER_ALL) > 0;
    if (full && RunImitation::HasForms(target))
    {
        mPendingImitation = target;
        return;
    }
    ChooseImitation(target, full ? RunImitation::Primary : 0);
}
