#include "yuki.hpp"
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <set>
#include <sstream>
#include <charconv>

namespace {
// A receipt is derived exclusively from a completed tool. Never re-run a
// mutation to recover its result if the model fails to summarise it.
string receipt(const string& name,const Json& a,const Json& data) {
    if (name=="system_info") {
        string ram=data.contains("available_mib") ?
            "RAM yang tersedia "+data.at("available_mib").dump()+" MiB dari total " :
            "Aku cuma bisa membaca total RAM, yaitu ";
        return ram+data.at("ram_mib").dump()+" MiB.";
    }
    if (name=="calculator") {
        char buf[64];
        auto [end,err]=std::to_chars(buf,buf+sizeof buf,data.at("value").get<double>());
        if (err==std::errc{}) return "Hasilnya "+string(buf,end)+".";
    }
    if (name=="application_launch" || name=="terminal_open") {
        string app=a.value("app","terminal");
        if (app=="zed") app="Zed";
        return "Sudah kuminta sistem membuka "+app+" buat kamu.";
    }
    if (name=="create_file") return "Sudah kutulis buat kamu di "+data.at("path").get<string>()+".";
    if (name=="create_directory") return "Sudah kubuat folder "+a.at("path").get<string>()+".";
    if (name=="edit_file") return "Sudah kuperbarui "+a.at("path").get<string>()+".";
    if (name=="delete_file") return "Sudah kuhapus "+a.at("path").get<string>()+".";
    if (name=="move_file" || name=="rename_file")
        return "File "+a.at("path").get<string>()+" sekarang ada di "+a.at("destination").get<string>()+".";
    if (name=="memory_write" || name=="memory_update") return "Sudah kucatat, "+a.at("key").get<string>()+".";
    if (name=="memory_delete") return "Sudah kuhapus ingatan "+a.at("key").get<string>()+".";
    if (name=="command_execute") return "Perintah "+a.at("executable").get<string>()+" selesai dengan kode keluar 0.";
    return {};
}

string normalized(string text) {
    for (char& c:text) if (!std::isalnum(static_cast<unsigned char>(c)) && c!='_') c=' ';
    std::istringstream in(lower(text));
    string result=" ";
    for (string word;in>>word;) result+=word+" ";
    return result;
}

bool needsExplanation(const string& text) {
    return containsAny(text," lalu | kemudian | dan | serta | setelah | sebelum | terus | sekalian |"
        " jelaskan| analisis| analisa| banding| cukup| kenapa | mengapa | bagaimana | rekomendasi|"
        " saran | apakah | hitung| periksa | verifikasi | tampilkan | bacakan | ringkas| evaluasi|"
        " persen| rasio | gigabyte | gib | gb ");
}

bool sufficient(const string& input,const string& name,const Json& args) {
    string text=normalized(input);
    if (name=="calculator") {
        auto pos=input.find_first_of("0123456789(-");
        if (pos==string::npos || containsAny(text," jelaskan| banding| lalu | kemudian | dan | kenapa | mengapa ")) return false;
        string rest=input.substr(pos),expr=args.at("expression");
        std::erase(rest,' ');
        std::erase(expr,' ');
        if (rest.ends_with('?')) rest.pop_back();
        return rest==expr;
    }
    if (needsExplanation(text)) return false;
    if (name=="system_info")
        return containsAny(text," ram | ramku | memori ") &&
               !containsAny(text," cpu | kernel | uptime | swap | disk | prosesor | terpakai | digunakan | pemakaian | penggunaan | vram ");
    return name!="command_execute";
}

// Select a single explicit alias, never a guessed alternative from the model.
string launchTarget(const string& input,const Json& policy) {
    string words=normalized(input);
    if (!containsAny(words," buka | bukakan | bukain | jalankan | launch | nyalakan | application_launch | terminal_open ")) return {};
    string target;
    if (policy.contains("applications")) {
        for (auto& [alias,path]:policy.at("applications").items()) {
            if (words.find(normalized(alias))==string::npos) continue;
            require(target.empty(),"Sebutkan satu aplikasi saja supaya aku tidak salah buka.");
            target=alias;
        }
    }
    return target;
}
void audit(const Json& cfg,const string& name,const string& status) {
    const auto path=cfg.at("database").get<string>()+".agent.log";
    int fd=open(path.c_str(),O_WRONLY|O_APPEND|O_CREAT|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK,0600);
    if (fd<0) return;
    struct stat st{};
    if (!fstat(fd,&st) && S_ISREG(st.st_mode) && st.st_nlink==1 && st.st_uid==getuid()) {
        string line=std::to_string(time(nullptr))+" "+name+" "+status+"\n";
        if (st.st_size<65536 || !ftruncate(fd,0)) (void)write(fd,line.data(),line.size());
    }
    close(fd);
}
Json execute(Memory& db,const Tool& t,const Json& args,const Json& policy) {
    auto& n=t.name;
    if (n=="memory_search") return db.search(args.at("query"));
    if (n=="memory_read") return db.search(args.at("key"),true);
    if (n.starts_with("memory_")) return db.mutate(n,args.at("key"),args.value("value",""));
    if (n=="system_info" || t.policy=="launch" || t.policy=="command") return linuxTool(n,args,policy);
    if (n=="calculator" || n=="datetime" || t.policy=="network") return knowledge(n,args);
    return filesystemTool(n,args,policy);
}
struct Reset {
    ~Reset() { deadline=Clock::time_point::max(); cancelled=0; }
};
}
void turn(Memory& db,const Json& cfg,const string& session,const string& input,
          Behavior& behavior,const Emit& emit,const Confirm& confirm) {
    Reset reset;
    auto options=cfg.at("agent");
    auto& policy=cfg.at("permissions");
    deadline=Clock::now()+std::chrono::seconds(options.at("timeout_seconds").get<int>());
    auto activity=[&](string s){ emit({{"event","activity"},{"activity",s}}); };
    Json sources=Json::array();
    auto finish=[&](const string& answer) {
        db.save(session,input,answer,sources);
        emit({{"event","done"}});
        activity("idle");
    };
    behavior.update(input);
    emit({{"event","emotion"},{"emotion",behavior.mood},{"state",behavior.values}});
    auto local=cfg;
    local["system"]=behavior.personality(cfg);
    auto messages=db.prompt(local,session,input);
    auto offered=selectTools(input);
    if (offered.empty() && containsAny(lower(input),"yang tadi|lanjutkan|sekali lagi|ulang lagi")) {
        auto history=db.history(session);
        if (!history.empty()) {
            auto previous=selectTools(history.back()["user"]);
            for (auto& schema:previous) {
                string name=schema["function"]["name"];
                if (name=="calculator" || name=="datetime" || name=="system_info" || name=="web_search" ||
                    name=="web_fetch" || name=="memory_search" || name=="memory_read") offered.push_back(schema);
            }
        }
    }
    const auto target=launchTarget(input,policy);
    const auto words=normalized(input);
    bool explicitApp=containsAny(words," buka aplikasi | bukakan aplikasi | jalankan aplikasi | buka app ");
    if (explicitApp && target.empty())
        throw std::runtime_error("Aku belum mengenali aplikasi itu. Tidak ada yang dibuka.");
    for (auto it=offered.begin();it!=offered.end();) {
        auto& schema=*it;
        auto& fn=schema["function"];
        if ((fn["name"]=="terminal_open" && target!="terminal") ||
            (fn["name"]=="application_launch" && target.empty()) ||
            (!target.empty() && fn["name"]=="command_execute")) {
            it=offered.erase(it);
            continue;
        }
        if (fn["name"]=="application_launch") {
            fn["parameters"]["properties"]["app"]["enum"]=Json::array({target});
        }
        ++it;
    }
    local["short_chat"]=false;
    if (offered.empty() && !cfg.at("think").get<bool>() && cfg.at("model")=="qwen3:4b" &&
        input.size()<180 && !needsExplanation(words) &&
        !containsAny(words," kode | program | debug | masalah | solusi | rencana | teknis | pelajari | bandingkan | alasan | bantu ") &&
        containsAny(words," gabut | bosan | ngobrol | kangen | ngapain | santai | apa kabar | lagi apa | bercanda | gombal ")) {
        local["think"]=true;
        local["short_chat"]=true;
        messages[0]["content"].get_ref<string&>()+=
            "\nFokus pada maksud dan batasan pesan terakhir. Utamakan empati dan akurasi. "
            "Kamu hanya berkirim teks, tidak bisa melihat atau mengetahui lokasi pengguna. "
            "Jawab singkat dengan aku-kamu, tanpa narasi fisik atau pengalaman rekaan.";
    }
    // The installed Qwen template needs native reasoning for reliable tool calls.
    if (!offered.empty() && cfg.at("model").get<string>().starts_with("qwen3:")) local["think"]=true;
    std::set<string> seen;
    int remaining=options.at("max_calls");
    string completed;
    auto respond=[&](const string& answer) {
        activity("speaking");
        emit({{"event","delta"},{"text",answer}});
        finish(answer);
    };
    auto fallback=[&]() {
        if (completed.empty() || stopping || cancelled) return false;
        respond(completed+" Penjelasan lanjutannya belum bisa kuselesaikan.");
        return true;
    };
    for (;;) {
        if (interrupted()) {
            if (fallback()) return;
            throw std::runtime_error("Dibatalkan atau waktu habis");
        }
        activity("thinking");
        bool speaking=false;
        // Reserve room for the system message, selected schemas and tool responses.
        int context=cfg.at("num_ctx");
        auto estimate=[&] { return int((messages.dump().size()+offered.dump().size())/2)+192; };
        while (estimate()+cfg.at("num_predict").get<int>()>context && messages.size()>3 &&
               messages[2].value("role","")=="assistant" && !messages[2].contains("tool_calls"))
            messages.erase(messages.begin()+1,messages.begin()+3);
        int available=context-estimate();
        if (available<128 && fallback()) return;
        require(available>=128,"Konteks alat terlalu besar");
        local["num_predict"]=std::min(available,cfg.at("num_predict").get<int>());
        string draft;
        Reply reply;
        try {
          reply=request(local,messages,offered,[&](Json event) {
            if ((!offered.empty() || !completed.empty()) && event["event"]=="delta") {
                draft+=event.at("text").get<string>();
                return;
            }
            if (!speaking && event["event"]=="delta") { activity("speaking"); speaking=true; }
            emit(event);
          });
        } catch (const std::exception&) {
            if (fallback()) return;
            throw;
        }
        if (reply.calls.empty()) {
            require(!interrupted(),"Dibatalkan atau waktu habis");
            if (!draft.empty()) {
                if (seen.empty()) {
                    auto text=lower(draft);
                    bool action=containsAny(text,"dibuat|tersimpan|disimpan|dihapus|dipindah|dibuka|dijalankan|kuingat|kucatat|berhasil|sudah aku|sudah ku|telah ku|sudah saya|udah aku|sukses");
                    require(!action || !containsAny(lower(input),"file|berkas|folder|ingat|simpan|hapus|buka|jalankan|buat|ubah|pindah"),
                            "Model tidak memanggil alat. Tidak ada tindakan yang dijalankan.");
                }
                activity("speaking");
                emit({{"event","delta"},{"text",draft}});
            }
            finish(reply.text);
            return;
        }
        require(reply.calls.size()<=size_t(remaining),"Batas panggilan alat");
        std::vector<const Tool*> batch;
        // Check the entire batch before the first side effect.
        for (auto& call:reply.calls) {
            auto& f=call.at("function");
            string name=f.at("name");
            auto it=std::find_if(registry().begin(),registry().end(),[&](auto& t){return t.name==name;});
            require(it!=registry().end() && std::any_of(offered.begin(),offered.end(),
                [&](auto& schema){return schema["function"]["name"]==name;}),"Tool tidak ditawarkan");
            it->validate(f.at("arguments"));
            if (it->policy=="launch") {
                auto app=f.at("arguments").value("app","terminal");
                require(!target.empty() && lower(app)==lower(target),
                        "Nama aplikasi tidak cocok dengan permintaanmu. Tidak ada yang dibuka.");
                if (name=="application_launch") f["arguments"]["app"]=target;
            }
            // terminal_open and application_launch("terminal") have the same effect.
            string id=it->policy=="launch" ? "launch:"+target : f.dump();
            require(seen.insert(id).second,"Panggilan berulang dihentikan");
            batch.push_back(&*it);
        }
        messages.push_back({{"role","assistant"},{"content",""},{"tool_calls",reply.calls}});
        for (auto& sent:messages.back()["tool_calls"]) {
            auto& args=sent["function"]["arguments"];
            if (args.contains("content")) args["content"]="[isi tidak diulang]";
        }
        size_t index=0;
        bool finalOnly=false;
        for (auto t:batch) {
            --remaining;
            auto& a=reply.calls[index++]["function"]["arguments"];
            auto& n=t->name;
            require(!interrupted(),"Dibatalkan atau waktu habis");
            if (n=="application_launch") require(policy.contains("applications") &&
                policy["applications"].contains(a.at("app").get<string>()),"Alias aplikasi tidak diizinkan");
            if (n=="web_search" && (!getenv("TAVILY_API_KEY") || !*getenv("TAVILY_API_KEY"))) {
                emit({{"event","tool"},{"tool",n},{"ok",false}});
                audit(cfg,n,"unavailable");
                throw std::runtime_error("TAVILY_API_KEY belum tersedia");
            }
            bool needs=!automatic(*t,a,policy);
            if (needs) {
                activity("awaiting_confirmation");
                if (!confirm({{"event","confirm"},{"tool",n},{"arguments",a},{"accept","/ya"}})) {
                    audit(cfg,n,"denied");
                    emit({{"event","tool"},{"tool",n},{"ok",false},{"status","denied"}});
                    throw std::runtime_error("Tindakan dibatalkan");
                }
            }
            require(!interrupted(),"Dibatalkan atau waktu habis");
            activity(t->policy=="network"?"searching":"executing");
            Json data;
            try {
                data=execute(db,*t,a,policy);
            } catch (const std::exception& e) {
                behavior.action(false);
                audit(cfg,n,"failed");
                emit({{"event","tool"},{"tool",n},{"ok",false}});
                throw std::runtime_error(n+": "+e.what());
            }
            behavior.action(true);
            audit(cfg,n,needs?"approved_ok":"auto_ok");
            emit({{"event","tool"},{"tool",n},{"ok",true}});
            auto answer=receipt(n,a,data);
            if (!answer.empty()) {
                if (!completed.empty()) completed+=" ";
                completed+=answer;
                if (seen.size()==1 && batch.size()==1 && sufficient(input,n,a)) {
                    require(!interrupted(),"Dibatalkan atau waktu habis");
                    respond(answer);
                    return;
                }
            }
            if (data.contains("sources")) {
                for (auto& s:data["sources"]) {
                    sources.push_back({{"url",s["url"]},{"title",s["title"]}});
                    emit({{"event","source"},{"url",s["url"]},{"title",s["title"]}});
                }
            }
            auto text=data.dump(-1,' ',false,Json::error_handler_t::replace);
            Json result={{"ok",true},{"data",text.size()>1400?Json(clip(text,1400)):data},{"truncated",text.size()>1400}};
            messages.push_back({{"role","tool"},{"tool_name",n},
                {"content",result.dump(-1,' ',false,Json::error_handler_t::replace)}});
            // Untrusted content cannot authorize another action.
            finalOnly |= t->policy=="network" || t->policy=="read" || n.starts_with("memory_") ||
                         t->policy=="command" || t->policy=="launch" || t->policy=="confirm" || t->policy=="create";
        }
        if (finalOnly || !remaining) offered=Json::array();
    }
}
