#pragma once
#include <nlohmann/json.hpp>
#include <sqlite3.h>
#include <csignal>
#include <functional>
using Json = nlohmann::json;
using std::string;
using Emit = std::function<void(Json)>;
inline volatile sig_atomic_t stopping = 0;

class Memory {
    sqlite3* db{};
    Json query(const char*, std::initializer_list<string> args = {});
public:
    explicit Memory(const string&);
    ~Memory() { sqlite3_close(db); }
    Memory(const Memory&) = delete;
    Memory& operator=(const Memory&) = delete;
    Json history(const string&);
    Json sessions();
    Json facts();
    Json search(const string&,bool exact=false);
    Json mutate(const string&,const string&,const string&);
    void remember(const string&, const string&);
    void save(const string&, const string&, const string&, const Json&);
    Json sources(const string&);
    Json prompt(const Json&, const string&, const string&);
};

#include <chrono>
#include <map>
using Clock = std::chrono::steady_clock;
inline volatile sig_atomic_t cancelled = 0;
inline Clock::time_point deadline = Clock::time_point::max();
inline std::function<bool()> check_input;
inline bool interrupted() {
    return stopping || cancelled || Clock::now()>=deadline || (check_input && check_input());
}
inline void require(bool ok,const string& why) {
    if (!ok) throw std::runtime_error(why);
}
inline string clip(string s,size_t n) {
    if (s.size()<=n) return s;
    while (n && (s[n]&0xc0)==0x80) --n;
    return s.substr(0,n);
}
string lower(string);
bool containsAny(const string&,const string&);
struct Behavior {
    Json values;
    string mood="neutral";
    explicit Behavior(const Json&);
    void update(const string&);
    void action(bool);
    string personality(const Json&) const;
};
struct Reply { string text; Json calls=Json::array(); };
Reply request(const Json&,const Json&,const Json&,const Emit&);
struct Tool {
    string name, description, fields, cues, policy;
    Json schema() const;
    void validate(const Json&) const;
};
const std::vector<Tool>& registry();
Json selectTools(const string&);
Json filesystemTool(const string&,const Json&,const Json&);
Json linuxTool(const string&,const Json&,const Json&);
bool automatic(const Tool&,const Json&,const Json&);
struct Page { string mime, body; };
using Transport=std::function<Page(const string&,const string&,const string&)>;
Page download(const string&,const string&,const string&);
Json knowledge(const string&,const Json&,const Transport& = download);
using Confirm=std::function<bool(Json)>;
void turn(Memory&,const Json&,const string&,const string&,Behavior&,const Emit&,const Confirm&);
bool publicIp(uint32_t);
