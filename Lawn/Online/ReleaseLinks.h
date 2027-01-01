#pragma once
#include "RelayNodeTypes.h"
#include <chrono>
#include <future>
#include <string>
#include <vector>

namespace ReleaseLinks {
using Bytes = std::vector<uint8_t>;
using Clock = std::chrono::steady_clock;
constexpr size_t Limit = 4096;
constexpr char GitHub[] = "https://github.com/Not-a-Different-Name/PVZ-online/releases/latest";
struct Mirror {
    bool android = false;
    std::string filename, url, code;
};
struct Manifest {
    uint64_t revision = 0, expires = 0;
    uint32_t build = 0;
    std::string version, notes;
    std::vector<Mirror> mirrors;
    Bytes signedBytes;
    bool Valid() const;
};

bool Decode(const Bytes&, Manifest&);
enum class Status { Bundled, Cached, Checking, Current, Offline, Rejected };
class Manager {
public:
    Manifest data;
    Status status = Status::Bundled;
    uint64_t checked = 0, seen = 0;
    bool writeFailed = false;
    void Setup(std::string path, std::vector<RelayNodes::Endpoint> sources);
    void Tick(bool automatic);
    bool Refresh();
    bool Pending() const {return task.valid();}
    bool Configured() const {return !endpoints.empty();}
    bool HasNews() const;
    void MarkRead();
private:
    void Save();
    std::string cache;
    std::vector<RelayNodes::Endpoint> endpoints;
    std::future<std::vector<Bytes>> task;
    Clock::time_point next{};
};
Manager& Current();
}
