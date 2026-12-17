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
    void remember(const string&, const string&);
    void save(const string&, const string&, const string&);
    Json prompt(const Json&, const string&, const string&);
};
string request(const Json&, const Json&, const Emit&);
