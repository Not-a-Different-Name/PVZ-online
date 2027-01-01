#include "ReleaseLinks.h"
#include "RelayCatalog.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <thread>
#ifdef _WIN32
#include <windows.h>
#endif

namespace ReleaseLinks {
namespace {
#include "ReleaseBootstrap.inc"
using RelayNodes::Endpoint;
uint64_t Now() { return static_cast<uint64_t>(std::time(nullptr)); }
uint64_t Number(const uint8_t* p, size_t n) {
    uint64_t v=0;
    for(size_t i=0;i<n;++i) v |= uint64_t(p[i]) << (8*i);
    return v;
}
bool Token(const std::string& s) {
    for(unsigned char c:s)
        if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'))return false;
    return true;
}
bool Allowed(const std::string& url) {
    for(const char* prefix:{"https://pan.quark.cn/s/","https://pan.baidu.com/s/","https://www.123pan.com/s/"}) {
        size_t n=std::strlen(prefix);
        if(url.size()>n && url.compare(0,n,prefix)==0 && Token(url.substr(n)))return true;
    }
    return false;
}

struct Source {
    NetLink link;
    Bytes bytes;
    int next=0, total=0;
    bool sent=false, done=false;
    void Receive(const NetLink::Packet& packet, std::vector<Bytes>& out) {
        const uint8_t* p=packet.mData;
        done=true;
        if(packet.mSize<12 || Number(p,2)!=0xf031 || Number(p+2,2)!=size_t(packet.mSize-4) ||
           Number(p+4,2)!=1 || Number(p+6,2)!=size_t(next))return;
        const int count=int(Number(p+8,2)), n=int(Number(p+10,2));
        if(count<1 || count>18 || (total && count!=total) || n<=0 || n>240 ||
           n!=packet.mSize-12 || bytes.size()+n>Limit)return;
        total=count;
        bytes.insert(bytes.end(),p+12,p+12+n);
        if(++next==total)out.push_back(std::move(bytes));
        else done=false;
    }
};

// Only socket work lives here. The worker never accesses the active game, widgets or profiles.
std::vector<Bytes> Fetch(std::vector<Endpoint> endpoints) {
    std::vector<Bytes> result;
    std::array<Source,2> sources;
    const auto until=Clock::now()+std::chrono::milliseconds(2600);
    const size_t n=(std::min)(sources.size(),endpoints.size());
    for(size_t i=0;i<n;++i)
        sources[i].done=!sources[i].link.Connect(endpoints[i].host.c_str(),endpoints[i].port);
    while(Clock::now()<until) {
        bool pending=false;
        for(size_t i=0;i<n;++i) {
            auto& s=sources[i];
            if(s.done)continue;
            if(!s.sent && s.link.IsConnected()) {
                const uint8_t frame[]={0x30,0xf0,2,0,1,0};
                if(!s.link.Send(frame,sizeof(frame)))s.done=true;
                s.sent=true;
            }
            NetLink::Packet packet;
            while(!s.done && s.link.Poll(packet))s.Receive(packet,result);
            if(s.link.GetState()==NetLink::State::FAILED)s.done=true;
            pending |= !s.done;
        }
        if(!pending)break;
        std::this_thread::sleep_for(std::chrono::milliseconds(12));
    }
    return result;
}
}

bool Manifest::Valid() const {return revision && expires>Now();}
bool Decode(const Bytes& b,Manifest& out) {
    if(b.size()<93 || b.size()>Limit || std::memcmp(b.data(),"PVZLINK1",8) ||
       !RelayNodes::VerifySignedBlob(b,releaseKey))return false;
    const size_t end=b.size()-64;
    Manifest m;
    m.revision=Number(b.data()+8,8);
    m.expires=Number(b.data()+16,8);
    m.build=uint32_t(Number(b.data()+24,4));
    if(!m.revision || !m.expires || m.expires>INT64_MAX)return false;
    size_t at=28;
    auto text=[&](std::string& dst,size_t limit,bool optional=false){
        if(at+2>end)return false;
        size_t n=size_t(Number(b.data()+at,2));at+=2;
        if(n>limit || (!optional && n==0) || at+n>end)return false;
        dst.assign(reinterpret_cast<const char*>(b.data()+at),n);at+=n;
        for(unsigned char c:dst)if(c<32 || c==127)return false;
        return true;
    };
    if(!text(m.version,48) || !text(m.notes,320,true) || at>=end)return false;
    int count=b[at++], platforms[2]={};
    if(count<2 || count>6)return false;
    for(int i=0;i<count;++i) {
        if(at>=end || b[at]>1)return false;
        Mirror x;
        x.android=b[at++]!=0;
        if(++platforms[int(x.android)]>3 || !text(x.filename,128) || !text(x.url,256) ||
           !Allowed(x.url) || !text(x.code,32,true) || !Token(x.code))return false;
        for(const auto& other:m.mirrors)if(other.url==x.url)return false;
        m.mirrors.push_back(std::move(x));
    }
    if(at!=end || !platforms[0] || !platforms[1])return false;
    m.signedBytes=b;
    out=std::move(m);
    return true;
}

void Manager::Setup(std::string path,std::vector<Endpoint> sources) {
    if(Configured())return;
    endpoints=std::move(sources);
    cache=std::move(path);
    Decode(Bytes(std::begin(initialRelease),std::end(initialRelease)),data);
    if(cache.empty())return;
    std::ifstream in(std::filesystem::u8path(cache),std::ios::binary);
    if(!in)return;
    Bytes bytes(Limit+17);
    in.read(reinterpret_cast<char*>(bytes.data()),bytes.size());
    bytes.resize(size_t(in.gcount()));
    Manifest saved;
    if(bytes.size()<=16 || !Decode(Bytes(bytes.begin()+16,bytes.end()),saved) ||
       saved.revision<data.revision || (saved.revision==data.revision && saved.signedBytes!=data.signedBytes))return;
    checked=Number(bytes.data(),8);
    seen=(std::min)(Number(bytes.data()+8,8),saved.revision);
    data=std::move(saved);
    status=Status::Cached;
}

void Manager::Save() {
    if(cache.empty())return;
    writeFailed=true;
    auto temp=std::filesystem::u8path(cache+".tmp"), path=std::filesystem::u8path(cache);
    {
        std::ofstream out(temp,std::ios::binary|std::ios::trunc);
        for(uint64_t n:{checked,seen})for(int i=0;i<8;++i)out.put(char(n>>(8*i)));
        out.write(reinterpret_cast<const char*>(data.signedBytes.data()),data.signedBytes.size());
        out.close();if(!out)return;
    }
#ifdef _WIN32
    writeFailed=!MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
#else
    std::error_code ec;
    std::filesystem::rename(temp,path,ec);
    writeFailed=bool(ec);
#endif
}

bool Manager::HasNews() const {
    return data.Valid() && data.revision>seen &&
        (data.build ? data.build>NetProto::MOD_BUILD : data.revision>1);
}
void Manager::MarkRead() {
    if(data.Valid() && seen<data.revision) {seen=data.revision;Save();}
}
bool Manager::Refresh() {
    if(Pending() || !Configured())return false;
    next=Clock::now()+std::chrono::minutes(5);
    try {
        task=std::async(std::launch::async,Fetch,endpoints);
        status=Status::Checking;
        return true;
    } catch(...) {status=Status::Offline;return false;}
}
void Manager::Tick(bool automatic) {
    if(!Pending()){
        if(automatic && Clock::now()>=next)Refresh();
        return;
    }
    if(task.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
    std::vector<Bytes> replies;
    try {replies=task.get();} catch(...) {status=Status::Offline;return;}
    status=replies.empty()?Status::Offline:Status::Rejected;
    Manifest best;
    bool conflict=false;
    for(const auto& reply:replies) {
        Manifest m;
        if(!Decode(reply,m) || !m.Valid() || m.revision<data.revision ||
           (m.revision==data.revision && m.signedBytes!=data.signedBytes))continue;
        if(m.revision>best.revision) {best=std::move(m);conflict=false;}
        else if(m.revision==best.revision && best.signedBytes!=m.signedBytes)conflict=true;
    }
    if(!best.revision || conflict)return;
    data=std::move(best);checked=Now();status=Status::Current;Save();
}
Manager& Current() {static Manager value;return value;}
}
