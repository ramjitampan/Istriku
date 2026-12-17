#include "yuki.hpp"
#include <memory>

Json Memory::query(const char* sql, std::initializer_list<string> args) {
    sqlite3_stmt* raw{};
    auto check = [&](int rc) {
        if (rc != SQLITE_OK) throw std::runtime_error(sqlite3_errmsg(db));
    };
    check(sqlite3_prepare_v2(db, sql, -1, &raw, nullptr));
    std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> stmt(raw, sqlite3_finalize);
    int i = 0;
    for (auto& s : args)
        check(sqlite3_bind_text(raw, ++i, s.data(), s.size(), SQLITE_TRANSIENT));
    Json rows = Json::array();
    int rc;
    while ((rc = sqlite3_step(raw)) == SQLITE_ROW) {
        Json row;
        for (int c = 0; c < sqlite3_column_count(raw); ++c) {
            auto p = sqlite3_column_text(raw, c);
            row[sqlite3_column_name(raw,c)] = p ? reinterpret_cast<const char*>(p) : "";
        }
        rows.push_back(std::move(row));
    }
    if (rc != SQLITE_DONE) check(rc);
    return rows;
}

Memory::Memory(const string& path) {
    try {
        if (sqlite3_open(path.c_str(), &db) != SQLITE_OK)
            throw std::runtime_error("Gagal membuka database");
        sqlite3_busy_timeout(db, 1500);
        query("CREATE TABLE IF NOT EXISTS memories(key TEXT PRIMARY KEY,value TEXT NOT NULL)");
        query("CREATE TABLE IF NOT EXISTS yuki_turns(id INTEGER PRIMARY KEY, session TEXT NOT NULL,"
              " user TEXT NOT NULL, assistant TEXT NOT NULL, created INTEGER DEFAULT (unixepoch()))");
        query("CREATE INDEX IF NOT EXISTS yuki_session ON yuki_turns(session,id)");
    } catch (...) { sqlite3_close(db); throw; }
}
Json Memory::history(const string& s) {
    return query("SELECT user,assistant FROM (SELECT * FROM yuki_turns WHERE session=? "
                 "ORDER BY id DESC LIMIT 12) ORDER BY id", {s});
}
Json Memory::sessions() {
    return query("SELECT session FROM yuki_turns GROUP BY session ORDER BY max(id) DESC LIMIT 100");
}
Json Memory::facts() {
    return query("SELECT substr(key,1,64) AS name,substr(value,1,256) AS fact FROM memories "
                 "ORDER BY rowid DESC LIMIT 32");
}
void Memory::remember(const string& key, const string& value) {
    query("INSERT INTO memories(key,value) VALUES(?,?) ON CONFLICT(key) DO UPDATE SET value=excluded.value",
          {key,value});
}
void Memory::save(const string& s, const string& u, const string& a) {
    query("INSERT INTO yuki_turns(session,user,assistant) VALUES(?,?,?)",{s,u,a});
}
Json Memory::prompt(const Json& cfg, const string& session, const string& input) {
    string system = cfg.at("system");
    int budget = cfg.at("num_ctx").get<int>() / 2 - 160 - int(system.size()+input.size());
    if (budget < 0) throw std::runtime_error("Pesan terlalu panjang untuk konteks");
    int remaining = std::min(800,budget/2);
    for (auto& f : facts()) {
        string line = "\nData: " + f.dump();
        if (int(line.size()) <= remaining) {
            system += line;
            remaining -= line.size();
            budget -= line.size();
        }
    }
    auto rows = history(session);
    size_t start = rows.size();
    while (start && rows.size()-start < 6) {
        budget -= int(rows[start-1].dump().size()+48);
        if (budget < 0) break;
        --start;
    }
    Json messages = Json::array();
    auto add = [&](string role, Json text) {
        messages.push_back({{"role",role},{"content",text}});
    };
    add("system",system);
    for (; start < rows.size(); ++start) {
        add("user",rows[start]["user"]);
        add("assistant",rows[start]["assistant"]);
    }
    add("user",input);
    return messages;
}
