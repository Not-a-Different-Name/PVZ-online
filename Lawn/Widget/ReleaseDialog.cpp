#include "ReleaseDialog.h"
#include "../../LawnApp.h"
#include "../../SexyAppFramework/Common.h"
#include "GameSelector.h"
#include "LawnDialog.h"
#include "OnlineUiDraw.h"
#include "../Online/ReleaseLinks.h"
#include "../Online/RoomClipboard.h"
#include <ctime>
#include <string>

namespace ReleaseUi {
using namespace Sexy;
using namespace ReleaseLinks;
using ModText::Tr;
namespace {
void Init() {
    if(Current().Configured())return;
    std::vector<RelayNodes::Endpoint> endpoints;
    for(const auto& node:RelayNodes::Defaults())endpoints.push_back(node.endpoint);
    const auto folder=Sexy::GetAppDataFolder()+"userdata";
    Sexy::MkDir(folder);
    Current().Setup(folder+"/release-links.cache",std::move(endpoints));
}

class Entry : public Widget {
    GameSelector* menu;
    LawnApp* app;
    bool down=false;
    bool Ready() const {
        return menu->mSelectorState==SelectorAnimState::SELECTOR_IDLE && !menu->mStartingGame && !menu->mSlideCounter;
    }
public:
    Entry(GameSelector* owner,LawnApp* game):menu(owner),app(game) {
        Resize(30,330,112,55);
        mHasAlpha=true;mMouseVisible=false;
    }
    void Update() override {
        Widget::Update();
        mMouseVisible=Ready();
        if(!mMouseVisible){down=false;return;}
        Init();
        Current().Tick(!app->GetDialogCount()&&!app->mBoard&&!app->IsOnlineGame());
        MarkDirty();
    }
    void Draw(Graphics* g) override {
        if(!Ready())return;
        SeatUi::Button(g,Rect(0,0,mWidth,mHeight),Tr("游戏更新","Updates"),true,down,mIsOver);
        if(Current().HasNews()) {
            Graphics dot(*g);
            const int rows[]={3,5,6,7,7,8,8,8,8,8,7,7,6,5,3};
            for(int i=0;i<15;++i) {
                int width=rows[i];
                dot.SetColor(Color(255,225,148));
                dot.FillRect(mWidth-14-width,4+i,width*2,1);
                if(i>0 && i<14) {
                    dot.SetColor(Color(206,46,33));
                    dot.FillRect(mWidth-13-width,4+i,width*2-2,1);
                }
            }
            dot.SetColor(Color(255,240,177));dot.FillRect(mWidth-17,7,3,3);
        }
    }
    void MouseDown(int,int,int clicks) override {down=Ready() && clicks>0;MarkDirty();}
    void MouseUp(int x,int y,int clicks) override {
        bool open=down && clicks>0 && Ready() && Rect(0,0,mWidth,mHeight).Contains(x,y);
        down=false;MarkDirty();
        if(open)Open(app);
    }
    void LostFocus() override {down=false;Widget::LostFocus();}
};

std::string LocalTime(uint64_t checked) {
    if(!checked)return {};
    std::time_t value=std::time_t(checked);
    std::tm tm{};
#ifdef _WIN32
    if(localtime_s(&tm,&value))return {};
#else
    if(!localtime_r(&value,&tm))return {};
#endif
    char text[40]={};
    std::strftime(text,sizeof(text),"%Y-%m-%d %H:%M",&tm);
    return text;
}
const char* Provider(const Mirror& item) {
    if(item.url.find("https://pan.quark.cn/")==0)return Tr("夸克网盘","Quark");
    if(item.url.find("https://pan.baidu.com/")==0)return Tr("百度网盘","Baidu");
    return Tr("123 云盘","123 Cloud");
}

class Downloads : public LawnDialog {
    enum Action { Back, Reload, Backup, PC, Android, Visit, CopyLink, CopyCode, Switch, Count };
    LawnApp* app;
#ifdef __ANDROID__
    bool android=true;
#else
    bool android=false;
#endif
    int choice=0,down=-1;
    uint64_t showing=0;
    RoomClipboard::Job clipboard;
    std::string notice;
    bool copyingCode=false;
    const Mirror* Item(int index) const {
        for(const auto& m:Current().data.mirrors)if(m.android==android && index--==0)return &m;
        return nullptr;
    }
    Rect Box(int action) const {
        const auto* m=Item(choice);
        const bool code=m&&!m->code.empty();
        switch(action){
        case Back: return Rect(56,502,156,52);
        case Reload: return Rect(224,502,212,52);
        case Backup: return Rect(448,502,296,52);
        case PC: return Rect(56,114,338,54);
        case Android: return Rect(406,114,338,54);
        case Visit: return Rect(72,351,code?244:324,54);
        case CopyLink: return Rect(code?326:406,351,code?190:322,54);
        case CopyCode: return Rect(526,351,202,54);
        case Switch: return Rect(568,278,160,53);
        default: return Rect(0,0,0,0);
        }
    }
    bool Enabled(int action) const {
        const auto& c=Current();
        if(action==Reload)return !c.Pending();
        if(action<Visit)return true;
        const auto* m=Item(choice);
        if(!m || !c.data.Valid())return false;
        if(action==Switch)return Item(1)!=nullptr;
        if(action==CopyCode&&m->code.empty())return false;
        return action==Visit || clipboard.state!=RoomClipboard::State::Pending;
    }
    int Hit(int x,int y) const {
        for(int i=0;i<Count;++i)if(Enabled(i)&&Box(i).Contains(x,y))return i;
        return -1;
    }
    void Browse(const std::string& url) {
#ifdef __ANDROID__
        bool opened=SDL_OpenURL(url.c_str())==0;
#else
        bool opened=app->OpenURL(url,false);
#endif
        if(!opened)notice=url==GitHub?url:Tr("浏览器未打开，请点击复制链接。","Browser unavailable. Use Copy link.");
    }
    void ActionUp(int action) {
        if(action==Back){app->KillDialog(DIALOG_RELEASE_LINKS);return;}
        notice.clear();
        if(action==Reload){Current().Refresh();return;}
        if(action==Backup){Browse(GitHub);return;}
        if(action==PC || action==Android){android=action==Android;choice=0;return;}
        if(action==Switch){choice=Item(choice+1)?choice+1:0;return;}
        const auto* m=Item(choice);
        if(!m || !Current().data.Valid())return;
        if(action==Visit){Browse(m->url);return;}
        copyingCode=action==CopyCode;
        clipboard.Start(RoomClipboard::Kind::Copy,copyingCode?m->code:m->url);
    }
    void Sync() {
        auto& c=Current();
        if(showing!=c.data.revision) {
            choice=0;down=-1;notice.clear();
            showing=c.data.revision;
            c.MarkRead();
        }
    }
public:
    explicit Downloads(LawnApp* a):LawnDialog(a,DIALOG_RELEASE_LINKS,true,"","","",Dialog::BUTTONS_NONE),app(a) {
        Resize(0,0,800,600);
        Init();Sync();Current().Refresh();
    }
    void Update() override {
        LawnDialog::Update();
        Current().Tick(false);Sync();clipboard.Poll();
        if(clipboard.state==RoomClipboard::State::Success || clipboard.state==RoomClipboard::State::Failed) {
            notice=clipboard.state==RoomClipboard::State::Failed?Tr("复制失败，请重试","Copy failed. Please retry."):
                copyingCode?Tr("提取码已复制","Code copied"):Tr("链接已复制","Link copied");
            clipboard.Cancel();
        }
        MarkDirty();
    }
    void Draw(Graphics* g) override {
        const auto& c=Current();
        const Color gold(250,220,139), pale(239,238,221), muted(193,193,198), green(160,228,113), warning(255,183,115);
        SeatUi::Panel(g,Rect(0,0,800,600));
        SeatUi::Text(g,Tr("游戏更新","Game updates"),56,81,390,30,gold);
        SeatUi::Text(g,std::string(Tr("当前客户端  MOD","Installed  MOD"))+std::to_string(NetProto::MOD_BUILD),498,78,246,18,muted,true);
        auto button=[&](int id,const char* label,bool selected=false){
            SeatUi::Button(g,Box(id),label,Enabled(id),id==down,selected);
        };
        button(PC,Tr("电脑版  PC","Windows PC"),!android);
        button(Android,Tr("安卓版  Android","Android"),android);
        auto active=Box(android?Android:PC);
        g->SetColor(gold);g->FillRect(active.mX+12,active.mY+active.mHeight,active.mWidth-24,3);
        const auto* m=Item(choice);
        bool valid=c.data.Valid()&&m;
        SeatUi::Text(g,valid?c.data.version:Tr("网盘信息已过期","Download list expired"),58,210,680,24,valid?green:warning);
        SeatUi::Paragraph(g,valid?c.data.notes:Tr("请重新获取链接，或使用下方 GitHub 备用下载。","Refresh the list or use the GitHub backup below."),Rect(58,220,684,48),17,pale);
        SeatUi::Strip(g,Rect(56,268,688,152));
        if(valid) {
            const int width=Item(1)?475:650;
            SeatUi::Text(g,m->filename,73,299,width,21,pale);
            const auto host=m->url.substr(8,m->url.find('/',8)-8);
            std::string source=std::string(Provider(*m))+"   "+host;
            if(!m->code.empty())source+=std::string(Tr("    提取码  ","    Code  "))+m->code;
            SeatUi::Text(g,source,73,330,width,17,gold);
            if(Item(1))button(Switch,Tr("切换网盘","Next mirror"));
            button(Visit,Tr("打开网盘","Open download"),true);
            button(CopyLink,Tr("复制链接","Copy link"));
            if(!m->code.empty())button(CopyCode,Tr("复制提取码","Copy code"));
        } else {
            SeatUi::Text(g,Tr("暂无有效网盘链接","No verified link available"),76,351,646,22,muted,true);
        }
        std::string status;
        if(c.Pending())status=Tr("正在查询两台服务器…","Checking both servers...");
        else if(!valid)status=Tr("请重新获取有效清单","Refresh to get a valid list");
        else if(c.status==Status::Current)status=Tr("已获取最新下载信息","Download list refreshed");
        else if(c.status==Status::Rejected)status=Tr("清单校验失败，请重试","Invalid list. Retry.");
        else status=Tr("暂时无法连接，请重试","Offline. Please retry.");
        if(!notice.empty())status=notice;
        SeatUi::Text(g,status,57,452,685,18,!notice.empty()||(valid&&c.status==Status::Current)?green:warning,true);
        std::string info=c.checked?std::string(Tr("上次验证  ","Last verified  "))+LocalTime(c.checked):Tr("使用客户端内置清单","Using the built-in list");
        if(c.writeFailed)info+=Tr("  ·  缓存写入失败","  ·  Cache not saved");
        SeatUi::Text(g,info,56,480,688,16,muted,true);
        button(Back,Tr("返回","Back"));button(Reload,Tr("重新获取","Refresh"));button(Backup,Tr("GitHub 备用下载","GitHub backup"));
    }
    void MouseDown(int x,int y,int clicks) override {down=clicks>0?Hit(x,y):-1;MarkDirty();}
    void MouseUp(int x,int y,int clicks) override {
        int action=down;down=-1;MarkDirty();
        if(action>=0 && clicks>0 && showing==Current().data.revision && Hit(x,y)==action)ActionUp(action);
    }
    void LostFocus() override {down=-1;LawnDialog::LostFocus();}
    void KeyDown(KeyCode key) override {if(key==KEYCODE_ESCAPE)app->KillDialog(DIALOG_RELEASE_LINKS);}
};
}

void AddMenuButton(GameSelector* menu,LawnApp* app) {menu->AddWidget(new Entry(menu,app));}
void Open(LawnApp* app) {
    if(!app->GetDialog(DIALOG_RELEASE_LINKS))app->AddDialog(DIALOG_RELEASE_LINKS,new Downloads(app));
}
}
