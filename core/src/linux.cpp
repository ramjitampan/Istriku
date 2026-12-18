#include "yuki.hpp"
#include <fcntl.h>
#include <poll.h>
#include <sys/sysinfo.h>
#include <fstream>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <unistd.h>
#include <filesystem>
#include <pwd.h>
#include <sys/stat.h>

namespace {
Json run(string exe,std::vector<string> args,bool launch) {
    require(!interrupted(),"Dibatalkan");
    std::vector<char*> argv{exe.data()};
    for (auto& arg:args) argv.push_back(arg.data());
    argv.push_back(nullptr);
    int pipefd[2];
    require(pipe2(pipefd,O_CLOEXEC)==0,"Pipe gagal");
    auto pid=fork();
    if (!pid) {
        close(pipefd[0]);
        setsid();
        if (launch) {
            auto child=fork();
            if (child>0) _exit(0);
            if (child<0) _exit(125);
        }
        int nil=open("/dev/null",O_RDWR);
        dup2(nil,0);
        dup2(launch?nil:pipefd[1],1);
        dup2(nil,2);
        close_range(3,~0U,CLOSE_RANGE_CLOEXEC);
        unsetenv("TAVILY_API_KEY");
        execv(exe.c_str(),argv.data());
        if (launch) (void)write(pipefd[1],"!",1);
        _exit(127);
    }
    close(pipefd[1]);
    if (pid<0) { close(pipefd[0]); throw std::runtime_error("Fork gagal"); }
    string data;
    auto end=Clock::now()+std::chrono::seconds(5);
    bool complete=false;
    pollfd p{pipefd[0],POLLIN,0};
    while (!interrupted() && Clock::now()<end && data.size()<=4096) {
        int rc=poll(&p,1,150);
        if (!rc || (rc<0 && errno==EINTR)) continue;
        if (rc<0) break;
        char buf[512];
        auto n=read(p.fd,buf,sizeof buf);
        if (!n) { complete=true; break; }
        if (n<0) break;
        data.append(buf,n);
    }
    close(p.fd);
    if (!complete) { kill(-pid,SIGKILL); kill(pid,SIGKILL); }
    int status=0;
    pid_t waited;
    do { waited=waitpid(pid,&status,0); } while (waited<0 && errno==EINTR);
    require(complete && waited==pid && WIFEXITED(status) && !WEXITSTATUS(status) &&
            (!launch || data.empty()),"Proses gagal, dibatalkan atau melewati batas");
    if (launch) return {{"started",true}};
    return {{"stdout",clip(data,1024)},{"exit",0}};
}
}
Json linuxTool(const string& name,const Json& a,const Json& p) {
    if (name=="system_info") {
        struct utsname os{};
        struct sysinfo info{};
        require(uname(&os)==0 && sysinfo(&info)==0,"Informasi sistem tidak tersedia");
        Json result={{"os",os.sysname},{"kernel",os.release},{"arch",os.machine},
                {"cpu_online",sysconf(_SC_NPROCESSORS_ONLN)},{"uptime_s",info.uptime},
                {"ram_mib",info.totalram*info.mem_unit/1048576}};
        // MemAvailable includes reclaimable memory, unlike sysinfo.freeram.
        std::ifstream mem("/proc/meminfo");
        string key, unit;
        unsigned long long kib;
        while (mem>>key>>kib>>unit) {
            if (key=="MemAvailable:" && unit=="kB") {
                result["available_mib"]=kib/1024;
                break;
            }
        }
        return result;
    }
    if (name=="command_execute") {
        string exe=a.at("executable");
        auto args=a.at("args").get<std::vector<string>>();
        if (exe.starts_with("/usr/bin/")) exe.erase(0,9);
        static const std::map<string,std::vector<string>> allowed={
            {"uname",{"-a","-r","-m","-s"}},{"date",{"-u","-I"}},{"uptime",{"-p"}},
            {"df",{"-h","-H"}},{"whoami",{}},{"nproc",{}},{"free",{"-m","-h"}}};
        require(allowed.contains(exe),"Program di luar daftar diagnostik");
        const auto& flags=allowed.at(exe);
        for (auto& arg:args) require(std::find(flags.begin(),flags.end(),arg)!=flags.end(),"Argumen ditolak");
        return run("/usr/bin/"+exe,args,false);
    }
    string app=a.value("app","terminal");
    require(p.contains("applications") && p["applications"].contains(app),"Aplikasi tidak terdaftar");
    string path=p["applications"][app];
    // This install lives outside /usr/bin. Never resolve model input via PATH
    // or accept an arbitrary executable under the user's home.
    if (app=="zed" && path=="~/.local/zed.app/bin/zed") {
        auto user=getpwuid(getuid());
        require(user,"Profil pengguna tidak tersedia");
        path=string(user->pw_dir)+path.substr(1);
        struct stat st{};
        require(std::filesystem::canonical(path)==path && !stat(path.c_str(),&st) &&
                S_ISREG(st.st_mode) && st.st_uid==getuid() && !(st.st_mode&0022) &&
                access(path.c_str(),X_OK)==0,"Instalasi Zed tidak valid");
        return run(path,{},true);
    }
    auto real=std::filesystem::canonical(path).string();
    require(path.starts_with("/usr/bin/") && real.starts_with("/usr/bin/") &&
            !containsAny(real,"sudo|pkexec|systemctl|/su"),"Aplikasi tidak diizinkan");
    return run(path,{},true);
}
