#include "yuki.hpp"
#include <fstream>
#include <iostream>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

namespace {
void stop(int) { stopping=1; }
bool valid(const string& id) {
    return !id.empty() && id.size()<=48 &&
        id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==string::npos;
}
void serve(int fd,Memory& db,const Json& cfg) {
    auto emit=[fd](Json j) {
        string data=j.dump()+"\n";
        for (size_t i=0;i<data.size();) {
            auto n=write(fd,data.data()+i,data.size()-i);
            if (n<=0) throw std::runtime_error("Koneksi terputus");
            i+=n;
        }
    };
    string session="utama", pending, key, line;
    char buf[2048];
    while (!stopping) {
        auto n=read(fd==STDOUT_FILENO ? STDIN_FILENO : fd,buf,sizeof buf);
        if (n<=0) return;
        for (int i=0;i<n && !stopping;++i) {
            if (buf[i]!='\n') {
                if (line.size()>=16384) throw std::runtime_error("Baris terlalu panjang");
                line+=buf[i];
                continue;
            }
            string input=std::exchange(line,{});
            if (input.find('\0')!=string::npos) throw std::runtime_error("Byte NUL");
            if (input.empty()) continue;
            try {
                if (!pending.empty()) {
                    auto value=std::exchange(pending,{});
                    if (input=="/ya") db.remember(key,value);
                    emit({{"event","tool"},{"saved",input=="/ya"}});
                } else if (input=="/keluar") return;
                else if (input=="/sesi") emit({{"sessions",db.sessions()},{"active",session}});
                else if (input.starts_with("/sesi ") && valid(input.substr(6))) {
                    session=input.substr(6);
                    emit({{"active",session},{"history",db.history(session)}});
                } else if (input=="/riwayat") emit({{"history",db.history(session)}});
                else if (input=="/memori") emit({{"facts",db.facts()}});
                else if (input.starts_with("/ingat ")) {
                    auto pos=input.find(' ',7);
                    key=input.substr(7,pos-7);
                    if (pos==string::npos || !valid(key) || pos+1==input.size() || input.size()-pos>257)
                        throw std::runtime_error("/ingat kunci nilai (maksimum 256 byte)");
                    pending=input.substr(pos+1);
                    emit({{"event","confirm"},{"tool","ingat"},{"key",key},{"value",pending},{"accept","/ya"}});
                } else if (input.front()=='/')
                    throw std::runtime_error("Input tidak valid");
                else {
                    auto answer=request(cfg,db.prompt(cfg,session,input),emit);
                    db.save(session,input,answer);
                    emit({{"event","done"}});
                }
            } catch (const std::exception& e) {
                std::cerr<<"Permintaan gagal\n";
                emit({{"event","error"},{"message",e.what()}});
            }
        }
    }
}
void server(Memory& db,const Json& cfg) {
    sockaddr_un addr{};
    addr.sun_family=AF_UNIX;
    string name="yukihana-"+std::to_string(getuid());
    name.copy(addr.sun_path+1,name.size());
    int sock=socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0);
    if (sock<0 || bind(sock,reinterpret_cast<sockaddr*>(&addr),
        offsetof(sockaddr_un,sun_path)+1+name.size()) || listen(sock,4))
        throw std::runtime_error("Socket tidak tersedia");
    std::cerr<<"@"<<name<<" siap\n";
    while (!stopping) {
        int fd=accept(sock,nullptr,nullptr);
        if (fd<0) {
            if (errno==EINTR) continue;
            throw std::runtime_error("accept gagal");
        }
        ucred peer{};
        socklen_t len=sizeof peer;
        timeval timeout{5,0};
        setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&timeout,sizeof timeout);
        if (!getsockopt(fd,SOL_SOCKET,SO_PEERCRED,&peer,&len) && peer.uid==getuid()) {
            try { serve(fd,db,cfg); }
            catch (...) { std::cerr<<"Klien terputus\n"; }
        }
        close(fd);
    }
    close(sock);
}
}
int main(int argc,char** argv) try {
    umask(0077);
    struct sigaction sa{};
    sa.sa_handler=stop;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT,&sa,nullptr);
    sigaction(SIGTERM,&sa,nullptr);
    signal(SIGPIPE,SIG_IGN);
    std::ifstream file(argc>1 ? argv[1] : "config/config.json");
    auto cfg=Json::parse(file);
    int ctx=cfg.at("num_ctx"), port=cfg.at("port");
    if (ctx<2048 || ctx>16384 || port<1 || port>65535 ||
        !cfg.at("think").is_boolean() || !cfg.at("keep_alive").is_string() ||
        cfg.at("system").get<string>().empty() || cfg.at("model").get<string>().empty())
        throw std::runtime_error("Konfigurasi tidak valid");
    if (cfg.at("model").get<string>().starts_with("qwen3:") && !cfg.at("think").get<bool>())
        throw std::runtime_error("Template qwen3 lokal memerlukan think=true");
    Memory db(cfg.at("database").get<string>());
    if (argc==3 && string(argv[2])=="--stdio") serve(STDOUT_FILENO,db,cfg);
    else if (argc<=2) server(db,cfg);
    else throw std::runtime_error("yukihana [config.json [--stdio]]");
    return 0;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
