#include "yuki.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <unistd.h>

template<typename F> void rejects(F f) {
    try { f(); } catch (const std::exception&) { return; }
    throw std::runtime_error("Expected rejection");
}
int main() try {
    Json cfg={{"system","Yukihana"},{"profile",{{"nama","Ramzy"}}}};
    Behavior b(cfg);
    b.update("Aku kangen");
    require(b.mood=="affectionate" && b.personality(cfg).find("Ramzy")!=string::npos,"persona");
    b.update("debug error");
    require(b.mood=="serious","mood");
    for (int i=0;i<200;i++) b.action(false);
    require(b.values["energy"]==0 && b.values["irritation"]==100,"clamp");
    cfg["behavior"]={{"energy",-1}};
    rejects([&]{Behavior invalid(cfg);});
    require(registry().size()==21,"tool count");
    for (auto& t:registry()) {
        require(t.schema()["function"]["name"]==t.name,"schema");
        rejects([&]{t.validate({{"wrong","x"}});});
        if (t.policy=="confirm" || t.policy=="network")
            require(!automatic(t,Json::object(),Json::object()),"permission");
    }
    require(knowledge("calculator",{{"expression","2*(3+4)"}})["value"]==14,"math");
    rejects([]{knowledge("calculator",{{"expression","1/0"}});});
    auto info=linuxTool("system_info",{},{});
    require(info.at("ram_mib")>0 && info.at("available_mib")>=0 &&
            info.at("available_mib")<=info.at("ram_mib"),"available RAM");
    Json cmd={{"executable","uname"},{"args",Json::array({"-s"})}};
    require(linuxTool("command_execute",cmd,{})["stdout"]=="Linux\n","uname");
    cmd["executable"]="sudo";
    rejects([&]{linuxTool("command_execute",cmd,{});});
    char temp[]="/tmp/yuki-test-XXXXXX";
    require(mkdtemp(temp),"mkdtemp");
    Json policy={{"workspace",temp}};
    auto fs=[&](string op,Json a){return filesystemTool(op,a,policy);};
    Json f={{"path","a.txt"},{"content","tes"}};
    fs("create_file",f);
    rejects([&]{fs("create_file",f);});
    require(fs("read_file",f)["text"]=="tes","read");
    fs("edit_file",{{"path","a.txt"},{"content","updated"}});
    fs("create_directory",{{"path","sub"}});
    fs("rename_file",{{"path","a.txt"},{"destination","b.txt"}});
    fs("move_file",{{"path","b.txt"},{"destination","sub/c.txt"}});
    require(fs("read_file",{{"path","sub/c.txt"}})["text"]=="updated","edit");
    std::filesystem::create_directory_symlink("/tmp",string(temp)+"/link");
    for (string p:{"../bad","/etc/passwd","link/x","a/.ssh/id_rsa","token.txt",".env"})
        rejects([&]{fs("create_file",{{"path",p},{"content","x"}});});
    string path=string(temp)+"/test.db";
    {
        Memory db(path);
        db.save("web","q","a",Json::array({{{"title","T"},{"url","https://example.org"}}}));
        db.remember("pref_kopi","pahit");
        db.remember("kode","SAKURA-7291");
        db.save("chat","Sebutkan kode pengujian dalam bahasa Indonesia","SAKURA-7291",Json::array());
        db.remember("kota","Bogor");
        db.mutate("memory_update","kota","Solo");
        rejects([&]{db.mutate("memory_write","kota","Jakarta");});
    }
    {
        Memory db(path);
        require(db.sources("web")[0]["title"]=="T","source restart");
        Json promptCfg={{"system","Yuki"},{"num_ctx",4096},{"num_predict",2048}};
        for (string text:{"Berapa RAM yang tersedia sekarang?","Hitung 137 * 29","Sebutkan nama kamu dalam bahasa Indonesia"}) {
            auto prompt=db.prompt(promptCfg,"chat",text);
            require(prompt.size()==2 && prompt.dump().find("SAKURA")==string::npos,"unrelated history");
        }
        require(db.prompt(promptCfg,"chat","Ulangi kata tadi.").size()==4,"follow-up history");
        require(db.prompt(promptCfg,"lain","Apa kode milikku?")[0]["content"].get<string>().find("SAKURA")!=string::npos,"fact recall");
        require(db.search("apa kopi favoritku?").size()==1 && db.search("halo").empty(),"relevance");
        require(db.search("kota",true)[0]["fact"]=="Solo","restart");
        db.mutate("memory_delete","kota","");
        require(db.search("kota",true).empty(),"delete");
    }
    std::filesystem::remove_all(temp);
    unsetenv("TAVILY_API_KEY");
    int requests=0;
    Transport mock=[&](const string& url,const string& post,const string& key)->Page {
        ++requests;
        if (post.empty()) return {"text/html","<title>Judul</title><nav>menu</nav><script>bad</script><p>teks</p>"};
        require(url=="https://api.tavily.com/search" && key=="test" && Json::parse(post).size()==3,"privacy");
        return {"application/json",R"({"results":[{"title":"Contoh","url":"https://example.org","content":"data"}]})"};
    };
    Json query={{"query","berita"}};
    rejects([&]{knowledge("web_search",query,mock);});
    require(!requests,"missing key");
    setenv("TAVILY_API_KEY","test",1);
    require(knowledge("web_search",query,mock)["sources"][0]["title"]=="Contoh","search");
    auto page=knowledge("web_fetch",{{"url","https://example.org"}},mock);
    require(page["sources"][0]["text"]=="Judul teks ","html");
    for (string url:{"file:///etc/passwd","https://localhost","https://127.0.0.1/","https://user@host.com/"})
        rejects([&]{knowledge("web_fetch",{{"url",url}},mock);});
    require(!publicIp(0x7f000001) && !publicIp(0x0a000001) && !publicIp(0xc0a80101) &&
            !publicIp(0xa9fea9fe) && publicIp(0x08080808),"private IP");
    return 0;
} catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
