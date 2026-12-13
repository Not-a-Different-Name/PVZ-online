#pragma once
#include "OnlineUiDraw.h"
#include "../Run/RunState.h"
#include "../Online/Matchmaking.h"
#include "PlayerRoomText.h"
#include "NameplateDraw.h"
#include "NameplatePresentation.h"
#include "../Online/RoomPresentation.h"
#include <algorithm>

namespace OnlineRoomLayout {
using namespace Sexy;
enum Page { CHOOSE, LOCAL, SERVER };
inline Rect LocalPage(int page){return Rect(40,page==CHOOSE?254:88,328,54);}
inline Rect ServerPage(int page){return Rect(392,page==CHOOSE?254:88,328,54);}
inline Rect Match(int page){return Rect(40,page==CHOOSE?104:154,680,74);}
inline Rect MatchRules(){return Rect(480,440,232,32);}
inline bool OffersMatch(int page){return page==CHOOSE||page==SERVER;}
inline void DrawArtworkLine(Graphics* g,const std::string& label,ImageFont* font,
    int x,int y,int width,int fallbackSize,Color artworkColor,Color fallbackColor,bool centered) {
    struct Run { std::string text; bool artwork; int width=0; };
    std::vector<Run> runs;
    size_t offset=0;
    while(offset<label.size()) {
        const size_t start=offset;
#ifdef __ANDROID__
        char32_t codepoint;
        if(!UTF8DecodeNext(label,offset,codepoint))break;
        const bool artwork=!font->NeedsCjkFallback(std::string_view(label).substr(start,offset-start));
#else
        int next=static_cast<int>(offset);
        const auto codepoint=UTF8NextChar(label,next);
        offset=next;
        const bool artwork=codepoint<128||font->CharWidth(codepoint)>0;
#endif
        if(runs.empty()||runs.back().artwork!=artwork)runs.push_back({{},artwork});
        runs.back().text.append(label,start,offset-start);
    }
    int total=0;
    for(auto& run:runs) {
        run.width=run.artwork?font->StringWidth(run.text):SeatUi::Width(run.text,fallbackSize);
        total+=run.width;
    }
    Graphics text(*g);
    text.ClipRect(x,y-30,width,38);
    text.SetFont(font);
    text.SetColor(artworkColor);
    int left=centered?x+std::max(0,(width-total)/2):x;
    for(const auto& run:runs) {
        if(run.artwork)text.DrawString(run.text,left,y);
        else SeatUi::Text(&text,run.text,left,y,std::max(run.width,1),fallbackSize,fallbackColor);
        left+=run.width;
    }
}
inline void DrawHeading(Graphics* g,const char* label,int x,int y,int width,bool centered=false) {
    const Color textColor(224,187,98);
    DrawArtworkLine(g,label,static_cast<ImageFont*>(FONT_DWARVENTODCRAFT24),
        x,y,width,22,textColor,textColor,centered);
}
inline void DrawRoomButton(Graphics* g,Rect bounds,const char* label,bool enabled,bool down=false) {
#ifdef __ANDROID__
    auto* font=static_cast<ImageFont*>(down?FONT_DWARVENTODCRAFT18BRIGHTGREENINSET:FONT_DWARVENTODCRAFT18GREENINSET);
    if(font->NeedsCjkFallback(label)) {
        SeatUi::Button(g,bounds,"",enabled,down);
        const Color disabled(145,145,145);
        DrawArtworkLine(g,label,font,bounds.mX+10,bounds.mY+(bounds.mHeight+font->GetAscent())/2-3,
            bounds.mWidth-20,14,enabled?Color::White:disabled,enabled?Color(55,220,25):disabled,true);
        return;
    }
#endif
    SeatUi::Button(g,bounds,label,enabled,down);
}
inline void DrawRoomStrip(Graphics* g,Rect bounds,bool selected=false) {
    Graphics strip(*g);
    auto* image=IMAGE_DIALOG_CENTERMIDDLE;
    strip.SetColorizeImages(false);
    strip.DrawImage(image,bounds,Rect(0,0,image->mWidth,image->mHeight));
    strip.SetColor(selected?Color(163,175,203):Color(94,100,128));
    strip.DrawRect(bounds.mX,bounds.mY,bounds.mWidth-1,bounds.mHeight-1);
}
inline void DrawRoomField(Graphics* g,Rect bounds,bool focused) {
    Graphics field(*g);
    bounds.Inflate(7,4);
    field.SetColor(Color(24,26,38));
    field.FillRect(bounds);
    field.SetColor(focused?Color(163,175,203):Color(94,100,128));
    field.DrawRect(bounds.mX,bounds.mY,bounds.mWidth-1,bounds.mHeight-1);
}
inline Rect Solo(){return Rect(48,250,664,50);}
inline Rect Server(){return Rect(148,284,292,36);}
inline Rect Code(){return Rect(200,276,340,44);}
inline Rect Paste(){return Rect(560,276,152,46);}
inline Rect CopyCode(){return Rect(264,194,148,44);}
inline Rect CopyInvite(){return Rect(424,194,176,44);}
inline Rect Share(){return Rect(612,194,100,44);}
inline Rect Address(){return Rect(148,350,564,36);}
inline Rect PrivateCode(){return Rect(148,400,180,36);}
inline Rect Create(){return Rect(48,340,320,46);}
inline Rect Join(){return Rect(392,340,320,46);}
inline Rect DirectHost(){return Rect(344,394,176,46);}
inline Rect DirectJoin(){return Rect(536,394,176,46);}
inline Rect Seats(){return Rect(40,480,160,46);}
inline Rect Disconnect(){return Rect(216,480,160,46);}
inline Rect Close(){return Rect(392,480,152,46);}
inline Rect Start(){return Rect(560,480,160,46);}
inline Rect MemberBox(int i){return Rect(40+(i%2)*352,250+(i/2)*57,328,53);}
inline RoomPresentation::SeatOrder DisplayMemberOrder(const NetSession& session) {
    auto order = RoomPresentation::RelayOrder(session);
    auto next = std::find(order.begin(), order.end(), 0);
    auto append = [&](uint8_t seat) {
        if (std::find(order.begin(), next, seat) == next) *next++ = seat;
    };
    for (uint8_t seat = 1; seat <= NetProto::MAX_PLAYERS; ++seat) {
        const bool occupied = session.SharedRoom() ? session.RoomMembers()[seat].identity != 0 : session.IsSeatOccupied(seat);
        if (occupied) append(seat);
    }
    for (uint8_t seat = 1; seat <= NetProto::MAX_PLAYERS; ++seat) append(seat);
    return order;
}
struct Selection {
    uint8_t pressed=0;
    uint32_t identity=0, pressedIdentity=0;
    uint8_t Selected(const NetSession* session) const {
        if(!session || !session->SharedRoom())return 0;
        if (identity) {
            for (uint8_t candidate = 1; candidate <= NetProto::MAX_PLAYERS; ++candidate)
                if (session->RoomMembers()[candidate].identity == identity) return candidate;
        }
        return session->GetLocalSeat();
    }
    static uint8_t Hit(const NetSession* session,int x,int y) {
        if(!session || !session->SharedRoom())return 0;
        const auto order=DisplayMemberOrder(*session);
        for(int i=0;i<NetProto::MAX_PLAYERS;++i)
            if(MemberBox(i).Contains(x,y) && session->RoomMembers()[order[i]].identity)return order[i];
        return 0;
    }
    void Down(const NetSession* session,int x,int y,int clicks) {
        pressed=clicks>0?Hit(session,x,y):0;
        pressedIdentity=pressed?session->RoomMembers()[pressed].identity:0;
    }
    void Up(const NetSession* session,int x,int y,int clicks) {
        if(clicks>0 && pressed && Hit(session,x,y)==pressed && session->RoomMembers()[pressed].identity==pressedIdentity) {
            identity=pressedIdentity;
        }
        pressed=0;
    }
    bool Enabled(const NetSession* session) const {
        const auto target=Selected(session);
        if(!target)return false;
        if(target==session->GetLocalSeat())return !session->IsHostSeat();
        return session->CanWatchSeat(target);
    }
    const char* Label(const NetSession* session) const {
        const auto target=Selected(session);
        if(!target || target!=session->GetLocalSeat())return ModText::Tr("观战","Watch");
        if(session->IsHostSeat())return ModText::Tr("房主参战","Host plays");
        if(session->RoomMembers()[target].Pending())return ModText::Tr("取消切换","Cancel switch");
        return session->InWatchRoom()?ModText::Tr("转为参战","Join combat"):ModText::Tr("转为观众","Become viewer");
    }
};
inline bool HasLostBoard(const LawnApp* app) {
    return app && app->mBoard && (app->mBoardResult==BoardResult::BOARDRESULT_LOST ||
        app->mGameScene==GameScenes::SCENE_ZOMBIES_WON);
}
inline bool CanStart(LawnApp* app) {
    auto* session=RoomPresentation::Session(app);
    return session && session->CanHostStart() && (app->IsOnlineStartLobby() || HasLostBoard(app)) && !app->mOnlineWaitingStartAck;
}
inline bool NeedsPlayers(const NetSession* session) {
    return session && session->IsRelay() && session->IsActive() && !session->CanHostStart() && session->GetConnectedPlayerCount(true)<2;
}
inline void Draw(Graphics* g,LawnApp* app,const std::string& detail,const std::string& localIp,int page=CHOOSE,uint8_t selected=0) {
    SeatUi::Panel(g,Rect(0,0,760,560));
    auto* s=RoomPresentation::Session(app);const bool active=RoomPresentation::Active(s);
    DrawHeading(g,active?(s->IsPrivateRoom()?ModText::Tr("局域网／自建房间","LAN / private room"):s->WatchRoomPrivate()?ModText::Tr("私密房间","Private room"):s->IsRelay()?ModText::Tr("在线房间","Online room"):ModText::Tr("局域网房间","LAN room")):
        ModText::Tr("选择游戏方式","Choose how to play"),40,64,488);
    if(!active) {
        if(page==CHOOSE) {
            SeatUi::Text(g,ModText::Tr("自动寻找队友，凑齐两人就能开局","Find teammates automatically. Start with 2 or more."),40,211,680,19,Color(225,225,205),true);
        } else if(page==SERVER) {
            SeatUi::Text(g,ModText::Tr("和朋友玩可创建房间，或用房间码和邀请加入","Create a room for friends, or join with a code or invite."),48,258,664,18,Color(210,220,195));
            SeatUi::Text(g,ModText::Tr("房间码","Code"),48,310,136,20,Color(220,225,210));
        } else if(page==LOCAL) {
            DrawRoomStrip(g,Rect(40,156,680,70));
            SeatUi::Paragraph(g,ModText::Tr("自己玩点「单人游戏」。和朋友玩可开房，或粘贴局域网邀请。",
                "Choose Play solo, or host a room for friends on your network."),
                Rect(56,166,648,52),19,Color(235,230,210));
            SeatUi::Text(g,ModText::Tr("局域网／自建 · 最多六人","LAN / private - up to six players"),48,332,664,20,Color(245,230,165));
            SeatUi::Text(g,ModText::Tr("地址:端口","Host:port"),48,378,96,18,Color(220,225,210));
            SeatUi::Text(g,ModText::Tr("房间码","Code"),48,425,88,18,Color(220,225,210));
            SeatUi::Text(g,ModText::Tr("本机地址：","Local IP: ")+localIp,48,448,420,15,Color(190,210,225));
        }
        if(!detail.empty() && s && s->GetState()!=NetSession::State::OFF)
            SeatUi::Text(g,detail,48,465,664,15,Color(255,175,120));
        return;
    }
    DrawRoomStrip(g,Rect(40,92,680,84));
    const auto view=PlayerRoomText::Capture(app,CanStart(app),NeedsPlayers(s));
    SeatUi::Text(g,PlayerRoomText::Title(view),56,121,412,23,view.mismatch?Color(255,175,120):Color(245,230,165));
    if (view.connected && !view.mismatch) {
        const char* finale = app->mBoard && app->mRunState ?
            (app->mRunState->IsEndless() ? ModText::Tr("无尽模式","Endless mode") :
                (app->mRunState->mBossFlag & RunState::BOSS_FINALE) ? ModText::Tr("僵王终章 · 开启","Zomboss finale · On") : ModText::Tr("僵王终章 · 关闭","Zomboss finale · Off")) :
            !s->SupportsBossFinale() ? ModText::Tr("僵王终章 · 此连接不可用","Zomboss finale · Unavailable") :
            s->mMatchMode >= 0 ? ModText::Tr("僵王终章 · 固定开启","Zomboss finale · Fixed on") :
            ModText::Tr("僵王终章 · 开局设置","Zomboss finale · Run settings");
        SeatUi::Text(g,finale,410,121,294,16,Color(190,215,225),true);
    }
    if(view.mismatch)SeatUi::Text(g,ModText::Tr("本机 MOD","Your build: MOD")+std::to_string(NetProto::MOD_BUILD),488,121,216,14,Color(255,175,120));
    std::string hint=PlayerRoomText::Hint(view,detail);
    if(s->mMatchMode>=0 && s->mMatching) {
        const auto elapsed=std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now()-s->mMatchWaitingSince).count();
        hint=std::string(ModText::Tr("匹配中 · ","Matching / "))+Matchmaking::ModeName(s->mMatchMode)+" / "+std::to_string(elapsed)+ModText::Tr(" 秒 · 2人起由房主开始","s / Host starts with 2+");
    } else if(s->mMatchMode>=0 && !s->mDirectoryStarted)hint=std::string(Matchmaking::ModeName(s->mMatchMode))+ModText::Tr(" · 固定规则 · 首波30秒"," / Fixed rules / First wave 30s");
    if (view.connected && !view.mismatch) {
        const auto operation = RoomPresentation::SwapStatus(*s);
        if (!operation.empty()) hint = operation;
    }
    SeatUi::Paragraph(g,hint,Rect(56,130,648,42),17,view.mismatch?Color(255,175,120):Color(210,220,225));
    if(active) {
        DrawRoomStrip(g,Rect(40,188,680,54));
        std::string caption=s->GetRoomCode();
        if(caption.empty())caption=s->IsRelay()?ModText::Tr("等待房号","Preparing room"):ModText::Tr("局域网","LAN");
        const auto members=s->SharedRoom()?std::count_if(s->RoomMemberOrder().begin(),s->RoomMemberOrder().end(),[](auto seat){return seat!=0;}):s->GetOccupiedSeatCount();
        if(members)caption+="  |  "+std::to_string(members)+"/6";
        SeatUi::Text(g,caption,54,222,190,20,Color(245,230,165));
        const auto order=DisplayMemberOrder(*s);
        const auto relay=RoomPresentation::RelayOrder(*s);
        for(int i=0;i<NetProto::MAX_PLAYERS;++i) {
            const int seat=order[i];const Rect box=MemberBox(i);
            const int rank=RoomPresentation::RelayRank(relay,seat);
            if (s->SharedRoom() || rank) {
                DrawRoomStrip(g,box,seat==selected);
                const auto& member=s->RoomMembers()[seat];
                const bool occupied=s->SharedRoom()?member.identity!=0:s->IsSeatOccupied(seat);
                const auto name=occupied?(s->SharedRoom()?member.name:s->GetSeatName(seat)):ModText::Tr("空席位","Open seat");
                const auto badge=rank?std::to_string(rank):"—";
                Graphics rankBadge(*g);
                rankBadge.SetColor(rank?Color(68,78,58):Color(43,49,60));
                rankBadge.FillRect(box.mX+8,box.mY+8,34,40);
                SeatUi::Text(g,badge,box.mX+8,box.mY+35,34,19,rank?Color(245,230,165):Color(165,175,185),true);
                const int nameplate = occupied ? NameplatePresentation::ForSeat(app,static_cast<uint8_t>(seat)) : 0;
                if (nameplate) NameplateDraw::Draw(g,Rect(box.mX+45,box.mY+1,174,28),nameplate,name);
                else SeatUi::Text(g,SeatUi::Fit(name,168,20),box.mX+52,box.mY+23,168,20,Color(245,230,165));
                if(occupied) {
                    std::string identity;
                    if(seat==s->GetLocalSeat())identity=ModText::Tr("你","You");
                    if(seat==s->GetHostSeat()) {
                        if(!identity.empty())identity+=" · ";
                        identity+=ModText::Tr("房主","Host");
                    }
                    const auto off=s->SharedRoom()?member.Offline():s->IsSeatOffline(seat);
                    const auto spectator=s->SharedRoom()&&member.Spectator();
                    const auto pending=s->SharedRoom()&&member.Pending();
                    std::string tag=off?ModText::Tr("离线 · 席位保留","Offline · seat held"):
                        pending?ModText::Tr("等待切换身份","Role switch pending"):
                        spectator?ModText::Tr("观众","Viewer"):
                        s->IsWaitingForNextRound(seat)?ModText::Tr("等待下一关","Waiting for next stage"):
                        rank?(rank<static_cast<int>(relay.size())&&relay[rank] ?
                            ModText::Tr("漏怪 → P","Leaks → P")+std::to_string(relay[rank]) :
                            rank==1?ModText::Tr("参战","Combat"):ModText::Tr("末位 · 接力终点","Last in relay")):
                        ModText::Tr("参战席","Combat seat");
                    SeatUi::Text(g,"P"+std::to_string(seat)+(identity.empty()?"":" · "+identity),
                        box.mX+224,box.mY+23,98,15,Color(170,225,255));
                    const auto build = s->SharedRoom()?member.build:RoomPresentation::SeatBuild(s,seat);
                    const auto version = PlayerRoomText::VersionBadge(build);
                    SeatUi::Text(g,tag,box.mX+52,box.mY+47,version.empty()?268:158,17,off?Color(255,175,120):Color(190,215,225));
                    if (!version.empty()) SeatUi::Text(g,version,box.mX+214,box.mY+47,110,14,Color(255,175,120));
                }
                continue;
            }
            DrawRoomStrip(g,box);bool occupied=s->IsSeatOccupied((uint8_t)seat);
            const int nameplate=NameplatePresentation::ForSeat(app,static_cast<uint8_t>(seat));
            if(occupied && nameplate)NameplateDraw::Draw(g,Rect(box.mX+4,box.mY+1,320,28),nameplate,RoomPresentation::SeatName(s,seat));
            else SeatUi::Text(g,RoomPresentation::SeatName(s,seat),box.mX+10,box.mY+23,308,20,
                occupied?Color(245,230,165):Color(170,170,165));
            if(occupied)SeatUi::Text(g,RoomPresentation::SeatProgress(app,seat),
                box.mX+10,box.mY+47,occupied?176:308,18,s->IsSeatOffline((uint8_t)seat)?Color(255,175,120):Color(190,215,225));
            if(occupied){const auto build=RoomPresentation::SeatBuild(s,seat);const auto badge=PlayerRoomText::VersionBadge(build);if(!badge.empty())SeatUi::Text(g,badge,box.mX+196,box.mY+47,122,14,build?Color(255,175,120):Color(145,160,165));}
        }
        SeatUi::Text(g,RoomPresentation::Order(s),40,435,680,17,Color(215,225,195));
    }
}
}
