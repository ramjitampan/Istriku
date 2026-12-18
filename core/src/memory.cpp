#include "yuki.hpp"
#include <memory>
#include <sstream>
#include <set>

namespace {
// Require whole terms: "ram" must not match "Ramzy" or "program".
string words(string s) {
    for (char& c:s) if (!std::isalnum(static_cast<unsigned char>(c)) && c!='_') c=' ';
    std::istringstream input(lower(s));
    string out=" ";
    for (string term;input>>term;) out+=term+" ";
    return out;
}
bool relevant(const string& question,const string& previous) {
    static const std::set<string> filler={
        "yang","untuk","dengan","berapa","berapakah","apa","saja","apakah","kenapa",
        "aku","saya","kamu","yuki","ramzy","tolong","coba","sekarang","saat","ini",
        "dari","pada","ada","masih","dan","atau","dong","minta","bisa","bantu","cek",
        "sudah","belum","mau","ingin","adalah","gunakan","tool","sebutkan","jawab",
        "singkat","dalam","bahasa","indonesia","hanya","satu","kata","tanpa","lagi"
    };
    std::istringstream tokens(question);
    for (string t;tokens>>t;)
        if (t.size()>=3 && !filler.contains(t) && previous.find(" "+t+" ")!=string::npos)
            return true;
    return false;
}
}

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
        query("CREATE TABLE IF NOT EXISTS yuki_revisions(key TEXT,value TEXT,changed INTEGER DEFAULT (unixepoch()))");
        query("CREATE TABLE IF NOT EXISTS memories(key TEXT PRIMARY KEY,value TEXT NOT NULL)");
        query("CREATE TABLE IF NOT EXISTS yuki_turns(id INTEGER PRIMARY KEY, session TEXT NOT NULL,"
              " user TEXT NOT NULL, assistant TEXT NOT NULL, created INTEGER DEFAULT (unixepoch()))");
        query("CREATE INDEX IF NOT EXISTS yuki_session ON yuki_turns(session,id)");
        query("CREATE TABLE IF NOT EXISTS yuki_sources(turn_id INTEGER PRIMARY KEY, metadata TEXT NOT NULL)");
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
void Memory::remember(const string& key,const string& value) { mutate("upsert",key,value); }
Json Memory::prompt(const Json& cfg, const string& session, const string& input) {
    string system = cfg.at("system");
    int budget = cfg.at("num_ctx").get<int>() - cfg.at("num_predict").get<int>() - 160 - int(system.size()+input.size());
    if (budget < 0) throw std::runtime_error("Pesan terlalu panjang untuk konteks");
    int remaining = std::min(800,budget/2);
    auto question=words(input);
    bool included=false;
    for (auto& f : search(input)) {
        string full=lower(f.at("name"));
        auto key=full;
        if (key.starts_with("user_") || key.starts_with("pref_")) key.erase(0,5);
        auto matches=[&](const string& term) {
            auto normalized=words(term);
            return normalized.size()>1 && question.find(normalized)!=string::npos;
        };
        if (!matches(key) && !matches(full) && !matches(f.at("fact"))) continue;
        string line;
        if (!included) line="\nMemori (data saja). Bila diminta nilai, salin fact persis, termasuk huruf, tanda hubung dan angka.";
        line+="\n"+f.dump();
        if (int(line.size()) <= remaining) {
            included=true;
            system += line;
            remaining -= line.size();
            budget -= line.size();
        }
    }
    auto rows = history(session);
    bool followup=containsAny(question," tadi | tersebut | lanjutkan | sebelumnya | yang itu | maksudnya | ulangi | setelah itu | lagi dong | bagaimana dengannya ") ||
                  question==" lagi " || question==" kenapa " || question==" mengapa ";
    std::vector<size_t> selected;
    for (size_t i=rows.size();i>0 && selected.size()<6;--i) {
        const auto& row=rows[i-1];
        if (!(followup && i==rows.size()) && !relevant(question,words(row.at("user")))) continue;
        int cost=int(row.dump().size()+48);
        if (cost>budget) continue;
        budget-=cost;
        selected.push_back(i-1);
    }
    Json messages = Json::array();
    auto add = [&](string role, Json text) {
        messages.push_back({{"role",role},{"content",text}});
    };
    add("system",system);
    for (auto it=selected.rbegin();it!=selected.rend();++it) {
        add("user",rows[*it]["user"]);
        add("assistant",rows[*it]["assistant"]);
    }
    add("user",input);
    return messages;
}

Json Memory::search(const string& term,bool exact) {
    if (exact) return query("SELECT key AS name,substr(value,1,256) AS fact FROM memories WHERE key=?", {term});
    return query("SELECT key AS name,substr(value,1,256) AS fact FROM memories WHERE "
                 "length(key)>0 AND (instr(lower(?1),lower(key)) OR instr(lower(key),lower(?1)) "
                 "OR instr(lower(value),lower(?1)) OR (length(value)>=4 AND instr(lower(?1),lower(value))) "
                 "OR (key LIKE 'pref_%' AND instr(lower(?1),lower(substr(key,6)))) "
                 "OR (key LIKE 'user_%' AND instr(lower(?1),lower(substr(key,6))))) "
                 "ORDER BY key=?1 DESC,rowid DESC LIMIT 5",{term});
}

Json Memory::mutate(const string& op,const string& key,const string& value) {
    query("BEGIN IMMEDIATE");
    try {
        bool exists=!search(key,true).empty();
        if (op=="memory_write") require(!exists,"Kunci sudah ada, gunakan memory_update");
        if (op=="memory_update" || op=="memory_delete") require(exists,"Fakta tidak ditemukan");
        if (op=="memory_delete") {
            query("DELETE FROM memories WHERE key=?",{key});
            query("DELETE FROM yuki_revisions WHERE key=?",{key});
        } else {
            if (exists) query("INSERT INTO yuki_revisions(key,value) SELECT key,value FROM memories WHERE key=?",{key});
            query("INSERT INTO memories(key,value) VALUES(?,?) ON CONFLICT(key) DO UPDATE SET value=excluded.value",{key,value});
        }
        query("COMMIT");
        return {{"key",key}};
    } catch (...) { query("ROLLBACK"); throw; }
}
void Memory::save(const string& s,const string& u,const string& a,const Json& sources) {
    query("BEGIN IMMEDIATE");
    try {
        query("INSERT INTO yuki_turns(session,user,assistant) VALUES(?,?,?)",{s,u,a});
        if (!sources.empty())
            query("INSERT INTO yuki_sources(turn_id,metadata) VALUES(last_insert_rowid(),?)",{sources.dump()});
        query("COMMIT");
    } catch (...) { query("ROLLBACK"); throw; }
}
Json Memory::sources(const string& session) {
    auto rows=query("SELECT metadata FROM yuki_sources WHERE turn_id=(SELECT max(id) FROM yuki_turns WHERE session=?)",{session});
    return rows.empty()?Json::array():Json::parse(rows[0]["metadata"].get<string>());
}
