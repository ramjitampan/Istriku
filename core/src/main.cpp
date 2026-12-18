#include "yuki.hpp"
#include <fstream>
#include <poll.h>
#include <iostream>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

namespace {
void stop(int) { stopping=1; }
void cancel(int) { cancelled=1; }
bool valid(const string& id) {
    return !id.empty() && id.size()<=48 &&
        id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==string::npos;
}
void serve(int fd,Memory& db,const Json& cfg) {
    auto emit=[fd](Json j) {
        string data=j.dump(-1,' ',false,Json::error_handler_t::replace)+"\n";
        for (size_t i=0;i<data.size();) {
            auto n=write(fd,data.data()+i,data.size()-i);
            if (n<=0) throw std::runtime_error("Koneksi terputus");
            i+=n;
        }
    };
    int source=fd==STDOUT_FILENO?STDIN_FILENO:fd;
    string session="utama",buffer;
    std::map<string,Behavior> states;
    bool eof=false;
    auto pump=[&](int timeout) {
        pollfd p{source,POLLIN,0};
        if (eof || poll(&p,1,timeout)<=0) return;
        char chunk[2048];
        auto n=read(source,chunk,sizeof chunk);
        if (n<=0) { eof=true; return; }
        buffer.append(chunk,n);
        require(buffer.size()<=32768,"Input terlalu panjang");
    };
    auto next=[&](int seconds) {
        auto end=std::min(deadline,Clock::now()+std::chrono::seconds(seconds));
        while (!stopping && !cancelled) {
            auto pos=buffer.find('\n');
            if (pos!=string::npos) {
                string line=buffer.substr(0,pos);
                buffer.erase(0,pos+1);
                require(line.size()<=16384 && line.find('\0')==string::npos,"Input tidak valid");
                return line;
            }
            if (eof) break;
            auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(end-Clock::now()).count();
            if (ms<=0) break;
            pump(int(ms));
        }
        return string{};
    };
    auto confirm=[&](Json event) {
        emit(event);
        return next(cfg.at("agent").at("confirm_seconds").get<int>())=="/ya";
    };
    struct Clear { ~Clear(){check_input={};} } clear;
    check_input=[&]() noexcept {
        try {
            if (buffer.find('\n')==string::npos) pump(0);
            if (buffer.starts_with("/batal\n")) { buffer.erase(0,7); cancelled=1; }
            if (eof && fd!=STDOUT_FILENO) {
                pollfd peer{fd,0,0};
                if (poll(&peer,1,0)>0 && (peer.revents&POLLHUP)) cancelled=1;
            }
        } catch (...) { cancelled=1; }
        return bool(cancelled);
    };
    while (!stopping) {
        cancelled=0;
        auto input=next(86400);
        if (input.empty()) {
            if (eof) return;
            continue;
        }
        try {
            if (input=="/keluar") return;
            else if (input=="/sesi") emit({{"sessions",db.sessions()},{"active",session}});
            else if (input.starts_with("/sesi ") && valid(input.substr(6))) {
                session=input.substr(6);
                emit({{"active",session},{"history",db.history(session)}});
            } else if (input=="/riwayat") emit({{"history",db.history(session)}});
            else if (input=="/memori") emit({{"facts",db.facts()}});
            else if (input=="/sumber") emit({{"sources",db.sources(session)}});
            else if (input.starts_with("/ingat ")) {
                auto pos=input.find(' ',7);
                auto key=input.substr(7,pos-7);
                if (pos==string::npos || !valid(key) || pos+1==input.size() || input.size()-pos>257)
                    throw std::runtime_error("/ingat kunci nilai (maksimum 256 byte)");
                auto value=input.substr(pos+1);
                emit({{"event","activity"},{"activity","awaiting_confirmation"}});
                bool approved=confirm({{"event","confirm"},{"tool","ingat"},{"key",key},{"value",value},{"accept","/ya"}});
                if (approved) db.remember(key,value);
                emit({{"event","tool"},{"saved",approved}});
                emit({{"event","activity"},{"activity","idle"}});
            } else if (input.front()=='/')
                throw std::runtime_error("Input tidak valid");
            else {
                if (!states.contains(session) && states.size()>=32) states.erase(states.begin());
                auto& state=states.try_emplace(session,cfg).first->second;
                turn(db,cfg,session,input,state,emit,confirm);
            }
        } catch (const Json::exception&) {
            emit({{"event","activity"},{"activity","error"}});
            emit({{"event","error"},{"message","Format pesan atau parameter JSON tidak valid"}});
            emit({{"event","activity"},{"activity","idle"}});
        } catch (const std::exception& e) {
            std::cerr<<"Permintaan gagal\n";
            emit({{"event","activity"},{"activity","error"}});
            emit({{"event","error"},{"message",e.what()}});
            emit({{"event","activity"},{"activity","idle"}});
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
        int fd=accept4(sock,nullptr,nullptr,SOCK_CLOEXEC);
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
    sa.sa_handler=cancel;
    sigaction(SIGUSR1,&sa,nullptr);
    signal(SIGPIPE,SIG_IGN);
    std::ifstream file(argc>1 ? argv[1] : "config/config.json");
    auto cfg=Json::parse(file);
    int ctx=cfg.at("num_ctx"), port=cfg.at("port");
    if (ctx<2048 || ctx>16384 || port<1 || port>65535 ||
        !cfg.at("think").is_boolean() || !cfg.at("keep_alive").is_string() ||
        cfg.at("system").get<string>().empty() || cfg.at("model").get<string>().empty())
        throw std::runtime_error("Konfigurasi tidak valid");
    if (!cfg.contains("num_predict")) cfg["num_predict"]=ctx/2;
    if (!cfg.contains("agent")) cfg["agent"]={{"max_calls",3},{"timeout_seconds",240},{"confirm_seconds",90}};
    if (!cfg.contains("permissions")) cfg["permissions"]=Json::object();
    auto bounded=[](const Json& v,int min,int max) { require(v.is_number_integer() && v>=min && v<=max,"Batas konfigurasi tidak valid"); };
    bounded(cfg["num_predict"],32,ctx-1024);
    bounded(cfg["agent"]["max_calls"],1,4);
    bounded(cfg["agent"]["timeout_seconds"],5,600);
    bounded(cfg["agent"]["confirm_seconds"],1,300);
    Behavior initial(cfg);
    Memory db(cfg.at("database").get<string>());
    if (argc==3 && string(argv[2])=="--stdio") serve(STDOUT_FILENO,db,cfg);
    else if (argc<=2) server(db,cfg);
    else throw std::runtime_error("yukihana [config.json [--stdio]]");
    return 0;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
