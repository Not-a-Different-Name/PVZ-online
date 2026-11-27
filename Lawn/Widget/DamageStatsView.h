#pragma once
#include "OnlineUiDraw.h"
#include "CoopHud.h"
#include "RunInfoView.h"
#include "../System/DamageStats.h"
#include "../System/PlayerInfo.h"
#include <algorithm>
#include <chrono>

namespace DamageStatsView
{
using namespace Sexy;

// Left margin below the team entry, outside all plantable columns.
inline Rect BuffEntry() { return Rect(0, 154, 40, 44); }
inline RunInfoView& BuffView()
{
    // No board/run pointers are retained. Opening always resets this local-only view.
    static RunInfoView view;
    return view;
}

inline Rect StatsEntry() { return Rect(184, 568, 54, 26); }
inline Rect MetricEntry(int index) { return Rect(242 + 84 * index, 568, 82, 26); }
inline Rect Panel() { return Rect(88, 120, 624, 400); }
inline Rect Back() { return Rect(604, 132, 90, 34); }
inline Rect Settings() { return Rect(504, 132, 90, 34); }
inline Rect ScopeChoice(int choice) { return Rect(110 + 94 * choice, 178, 86, 28); }
inline Rect Previous() { return Rect(108, 470, 116, 34); }
inline Rect Next() { return Rect(576, 470, 116, 34); }
inline Rect SettingChoice(int row, int choice) { return Rect(352 + choice * 140, 214 + row * 70, 128, 38); }

inline bool Available(Board* board)
{
    auto* app = board->mApp;
    return app->IsRunMode() && !app->AdmissionBuilding() && app->mDamageStats.mActive && app->mGameScene == SCENE_PLAYING &&
        !board->mPaused && !CoopHud::Watching(board) &&
        (CoopHud::RunInfoOpen(board) || (!board->mChatPanelOpen && board->mSunGiftSelectFrames <= 0));
}

inline std::string ShortNumber(uint64_t value)
{
    if (value < 10000) return std::to_string(value);
    const uint64_t divisor = value >= 1000000000000000000ULL ? 1000000000000000000ULL :
        value >= 1000000000000000ULL ? 1000000000000000ULL : value >= 1000000000000ULL ? 1000000000000ULL :
        value >= 1000000000ULL ? 1000000000ULL : value >= 1000000ULL ? 1000000ULL : 1000ULL;
    const char* suffix = divisor == 1000000000000000000ULL ? "E" : divisor == 1000000000000000ULL ? "P" :
        divisor == 1000000000000ULL ? "T" : divisor == 1000000000ULL ? "B" : divisor == 1000000ULL ? "M" : "K";
    return std::to_string(value / divisor) + "." + std::to_string((value % divisor) / (divisor / 10)) + suffix;
}

inline std::vector<DamageStats::Row> Rows(Board* board)
{
    auto& stats = board->mApp->mDamageStats;
    auto* session = RoomPresentation::Session(board->mApp);
    std::vector<DamageStats::Row> rows;
    if (session && board->mApp->IsOnlineGame())
    {
        for (uint8_t seat = 1; seat <= NetProto::MAX_PLAYERS; ++seat)
        {
            if (!session->IsSeatOccupied(seat)) continue;
            const uint64_t token = seat == session->GetLocalSeat() ? stats.mLocalPlayer : session->mCoopPeers[seat];
            DamageStats::Row entry;
            for (const auto& row : stats.mRows) if (token && row.mPlayer == token) entry = row;
            entry.mPlayer = token; entry.mSeat = seat; entry.mName = session->GetSeatName(seat);
            rows.push_back(entry);
        }
        for (const auto& row : stats.mRows)
        {
            const bool current = std::any_of(rows.begin(), rows.end(), [&row](const DamageStats::Row& entry) { return entry.mPlayer == row.mPlayer; });
            if (!current) rows.push_back(row);
        }
    }
    else rows = stats.mRows;
    return rows;
}

inline int Hit(Board* board, int x, int y)
{
    if (!Available(board)) return -1;
    auto& stats = board->mApp->mDamageStats;
    if (CoopHud::RunInfoOpen(board))
    {
        const int action = BuffView().Hit(x - 20, y - 20, board->mApp->GetRunState(), true, board->mApp->IsOnlineGame(), true, board->mApp->TeamProgressionAvailable());
        // The whole overlay consumes input, including gaps and the lawn behind it.
        return std::max(0, action);
    }
    if (BuffEntry().Contains(x, y)) return 5;
    if (StatsEntry().Contains(x, y) || (stats.ShowTotal() && MetricEntry(0).Contains(x,y)) ||
        (stats.ShowBoss() && MetricEntry(1).Contains(x,y)) || MetricEntry(2).Contains(x,y)) return 1;
    if (!stats.mOpen) return -1;
    if (Back().Contains(x, y)) return 4;
    if (stats.mOpen == 1 && Settings().Contains(x,y)) return 3;
    if (stats.mOpen == 1)
        for (int choice = 0; choice < 2; ++choice)
            if (ScopeChoice(choice).Contains(x,y)) return 10 + choice;
    if (stats.mOpen == 3)
    {
        for (int row = 0; row < 3; ++row)
            for (int choice = 0; choice < 2; ++choice)
                if (SettingChoice(row, choice).Contains(x, y)) return 10 + row * 2 + choice;
    }
    else
    {
        if (Previous().Contains(x, y)) return 20;
        if (Next().Contains(x, y)) return 21;
    }
    return Panel().Contains(x, y) ? 0 : -1;
}

inline void Action(Board* board, int action)
{
    auto& stats = board->mApp->mDamageStats;
    if (CoopHud::RunInfoOpen(board))
    {
        if(action==550&&board->mApp->TeamProgressionAvailable())
        {
            stats.mOpen=0;
            board->mApp->ShowTeamProgression(TeamProgressionView::Page::TEAM_EFFECTS);
            return;
        }
        if (action == 100) stats.mOpen = 0;
        else if (action >= 560 && action <= 562) {
            auto& view = BuffView();
            auto* run = board->mApp->GetRunState();
            const int id = view.SelectedRemoval(run);
            if (action == 560 && id >= 0) {
                view.confirmRemoveId = id;
                view.removalSaveFailed = false;
            } else if (action == 561 && id >= 0 && view.confirmRemoveId == id && board->mApp->mPlayerInfo) {
                view.removalSaveFailed = !run->RemovePlantBuff(id, board->mApp->mPlayerInfo->mId);
                if (!view.removalSaveFailed) {
                    view.confirmRemoveId = -1;
                    view.Flip(0, run);
                }
            } else if (action == 562) {
                view.confirmRemoveId = -1;
                view.removalSaveFailed = false;
            }
        } else BuffView().Act(action, board->mApp->GetRunState());
        return;
    }
    if (action == 5)
    {
        BuffView() = RunInfoView();
        BuffView().tab = 2;
        board->RefreshSeedPacketFromCursor();
        board->ClearCursor();
        stats.mOpen = CoopHud::RUN_INFO_PANEL;
        return;
    }
    if (action == 1 || action == 3)
    {
        stats.mOpen = stats.mOpen == action ? 0 : action;
        stats.mPage = 0;
        return;
    }
    if (action == 4) { stats.mOpen = stats.mOpen == 3 ? 1 : 0; return; }
    if (action >= 10 && action <= 15)
    {
        const int row = (action - 10) / 2, choice = (action - 10) % 2;
        const int mask = 1 << row;
        const int setting = (stats.mSetting & ~mask) | (choice ? mask : 0);
        stats.mSettingsError = !stats.SaveSettings(setting);
        return;
    }
    if (action == 20 || action == 21)
    {
        const int pages = std::max(1, static_cast<int>((Rows(board).size() + 5) / 6));
        stats.mPage = (stats.mPage + pages + (action == 20 ? -1 : 1)) % pages;
    }
}

inline bool MouseDown(Board* board, int x, int y, int clicks)
{
    auto* app = board->mApp;
    if (!app->mActive || app->mMinimized) return false;
    if (clicks <= 0) return CoopHud::RunInfoOpen(board) && Available(board);
    const int action = Hit(board, x, y);
    if (action < 0) return false;
    auto& stats = app->mDamageStats;
    stats.mCaptured = true; stats.mPressed = action;
    board->mIgnoreMouseUp = true;
#ifdef __ANDROID__
    board->mTouchSeedDrag = false; board->mTouchSeedDragMoved = false;
#endif
    return true;
}

inline bool MouseUp(Board* board, int x, int y, int clicks)
{
    auto& stats = board->mApp->mDamageStats;
    if (!stats.mCaptured) return CoopHud::RunInfoOpen(board) && Available(board);
    const int action = stats.mPressed;
    stats.mCaptured = false; stats.mPressed = -1;
    board->mIgnoreMouseUp = false;
    if (clicks > 0 && board->mApp->mActive && !board->mApp->mMinimized && Hit(board, x, y) == action)
    {
        if (action > 0) board->mApp->PlaySample(SOUND_GRAVEBUTTON);
        Action(board, action);
    }
    return true;
}

inline void Button(Board* board, Graphics* graphics, Rect rectangle, const char* text, int action, bool selected = false)
{
    const auto& stats = board->mApp->mDamageStats;
    SeatUi::Button(graphics, rectangle, text, true, selected || (stats.mCaptured && stats.mPressed == action));
}

inline void Draw(Board* board, Graphics* graphics)
{
    if (!Available(board)) return;
    auto& stats = board->mApp->mDamageStats;
    if (CoopHud::RunInfoOpen(board))
    {
        Graphics panel(*graphics);
        panel.mTransX += 20 * panel.mScaleX;
        panel.mTransY += 20 * panel.mScaleY;
        BuffView().Draw(&panel, board->mApp->GetRunState(), true, board->mApp->IsOnlineGame(),
            false, false, false, "", stats.mCaptured ? stats.mPressed : -1, true, board->mApp->TeamProgressionAvailable());
        return;
    }
    CoopHud::SmallButton(graphics, BuffEntry(), ModText::Tr("增益", "Buff"), true, stats.mCaptured && stats.mPressed == 5);
    const auto* local = stats.Local();
    DamageStatsWire::Counters counters;
    if (local) counters = stats.WholeRun() ? local->mRunDamage : local->mLevelDamage;
    Button(board, graphics, StatsEntry(), ModText::Tr("统计", "Stats"), 1, stats.mOpen == 1);
    const char* metrics[] = {ModText::Tr("伤害", "DMG"), "BOSS", ModText::Tr("支援", "Aid")};
    const uint64_t localValues[] = {counters.mAll, counters.mBoss, counters.mSupportSun};
    for (int index = 0; index < 3; ++index) {
        if ((index == 0 && !stats.ShowTotal()) || (index == 1 && !stats.ShowBoss())) continue;
        const auto rect = MetricEntry(index);
        Button(board, graphics, rect, "", 1, stats.mOpen == 1);
        SeatUi::Text(graphics, std::string(metrics[index]) + " " + ShortNumber(localValues[index]),
            rect.mX + 3, rect.mY + 18, rect.mWidth - 6, 13, Color(245, 230, 165), true);
    }
    if (!stats.mOpen) return;
    SeatUi::Panel(graphics, Panel());
    const char* title = stats.mOpen == 3 ? ModText::Tr("统计显示设置", "Statistics settings") :
        ModText::Tr("队伍统计", "Team statistics");
    SeatUi::Text(graphics, title, 110, 161, 350, 24, Color(245, 230, 165));
    Button(board, graphics, Back(), ModText::Tr("返回", "Back"), 4);
    if (stats.mOpen == 3)
    {
        const char* captions[] = {ModText::Tr("统计范围", "Scope"), ModText::Tr("总伤害快捷显示", "Total HUD display"), ModText::Tr("BOSS伤害快捷显示", "Boss HUD display")};
        for (int row = 0; row < 3; ++row)
        {
            SeatUi::Text(graphics, captions[row], 110, 241 + row * 70, 230, 20, Color(230, 225, 205));
            for (int choice = 0; choice < 2; ++choice)
            {
                const char* label = row == 0 ? (choice ? ModText::Tr("本轮", "Run") : ModText::Tr("本关", "Level")) :
                    (choice ? ModText::Tr("开启", "On") : ModText::Tr("关闭", "Off"));
                Button(board, graphics, SettingChoice(row, choice), label, 10 + row * 2 + choice,
                    ((stats.mSetting >> row) & 1) == choice);
            }
        }
        SeatUi::Paragraph(graphics, stats.mSettingsError ? ModText::Tr("设置未保存，请检查可用存储后重试。", "Settings were not saved. Check storage and retry.") :
            ModText::Tr("仅修改本机显示；总统计包含BOSS伤害。\n关闭快捷显示或切换范围不会清空计数。", "Local display only; total includes boss damage.\nSwitches and scope changes do not clear damage."),
            Rect(174, 426, 448, 70), 18, Color(215, 210, 190));
        return;
    }
    const auto rows = Rows(board);
    const int pages = std::max(1, static_cast<int>((rows.size() + 5) / 6));
    stats.mPage = std::min(stats.mPage, pages - 1);
    Button(board, graphics, Settings(), ModText::Tr("设置", "Settings"), 3);
    Button(board, graphics, ScopeChoice(0), ModText::Tr("本关", "Level"), 10, !stats.WholeRun());
    Button(board, graphics, ScopeChoice(1), ModText::Tr("本局", "Run"), 11, stats.WholeRun());
    const int columns[] = {303, 434, 565};
    const char* headings[] = {ModText::Tr("总伤害", "Total damage"),
        ModText::Tr("BOSS 伤害", "Boss damage"), ModText::Tr("支援阳光", "Aid sun")};
    SeatUi::Strip(graphics, Rect(106, 214, 588, 31));
    SeatUi::Text(graphics, ModText::Tr("玩家", "Player"), 118, 236, 180, 17, Color(245, 230, 165));
    for (int i = 0; i < 3; ++i)
        SeatUi::Text(graphics, headings[i], columns[i], 236, 122, 17, Color(245, 230, 165), true);
    auto* session = RoomPresentation::Session(board->mApp);
    const uint64_t now = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
    for (int index = 0; index < 6; ++index)
    {
        const size_t position = static_cast<size_t>(stats.mPage * 6 + index);
        if (position >= rows.size()) break;
        const auto& row = rows[position];
        const bool own = stats.IsLocal(row.mPlayer);
        const bool online = session && board->mApp->IsOnlineGame();
        const bool current = own || (online && row.mPlayer && session->FindCoopSeat(row.mPlayer) != 0);
        const bool offline = online && (!current || session->IsSeatOffline(row.mSeat));
        std::string name = row.mName.empty() ? "P" + std::to_string(row.mSeat) : row.mName;
        if (own) name += ModText::Tr("（你）", " (you)");
        else if (offline) name += ModText::Tr("（离线）", " (offline)");
        else if (!row.mUpdated || now - row.mUpdated > 3000) name += ModText::Tr("（未同步）", " (stale)");
        if (row.mPartial) name += "*";
        const auto& damage = stats.WholeRun() ? row.mRunDamage : row.mLevelDamage;
        const uint64_t values[] = {damage.mAll, damage.mBoss, damage.mSupportSun};
        const int baseline = 267 + index * 32;
        SeatUi::Text(graphics, name, 118, baseline, 181, 17, Color(235, 230, 205));
        for (int column = 0; column < 3; ++column) {
            const auto number = !own && !row.mSequence && !values[column] ? std::string("--") : std::to_string(values[column]);
            int fontSize = 17;
            while (fontSize > 10 && SeatUi::Width(number,fontSize) > 122) --fontSize;
            SeatUi::Text(graphics, number, columns[column], baseline, 122, fontSize,
                column == 2 ? Color(245, 218, 116) : Color(175, 245, 120), true);
        }
    }
    SeatUi::Text(graphics, ModText::Tr("* 历史不完整。支援阳光仅计已送达的支援卡。", "* Partial history. Aid sun counts delivered cards."), 110, 457, 582, 16, Color(205, 200, 180));
    Button(board, graphics, Previous(), ModText::Tr("上一页", "Previous"), 20);
    Button(board, graphics, Next(), ModText::Tr("下一页", "Next"), 21);
    SeatUi::Text(graphics, std::to_string(stats.mPage + 1) + " / " + std::to_string(pages), 300, 494, 200, 18, Color(235, 225, 190), true);
}
}
