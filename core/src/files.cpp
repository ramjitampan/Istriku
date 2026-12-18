#include "yuki.hpp"
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <filesystem>
#include <memory>

namespace {
struct Fd {
    int n;
    explicit Fd(int fd):n(fd) { require(n>=0,"Tidak dapat membuka file atau direktori"); }
    Fd(const Fd&)=delete;
    ~Fd(){ close(n); }
};
void safeName(const string& s) {
    require(!s.empty() && s.front()!='.' && !containsAny(lower(s),
        "secret|credential|password|token|private|id_rsa|id_ed|cookie|session|.pem|.key|.db|.sqlite|.env|ssh|browser|keyring|firefox|chrom|shadow|apikey|api_key"),
        "Nama atau lokasi dilindungi");
    for (unsigned char c:s) require(c>=32 && c!=127,"Nama tidak valid");
}
// Resolve every component against a pinned directory, never follow links.
struct Target {
    Fd parent;
    string base;
    Target(int root,const string& path):parent(dup(root)) {
        require(!path.empty() && path.front()!='/',"Gunakan path relatif");
        size_t start=0,end;
        while ((end=path.find('/',start))!=string::npos) {
            auto part=path.substr(start,end-start);
            safeName(part);
            Fd next(openat(parent.n,part.c_str(),O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC));
            std::swap(next.n,parent.n);
            start=end+1;
        }
        base=path.substr(start);
        safeName(base);
    }
    int openFile(int flags) const {
        return openat(parent.n,base.c_str(),flags|O_NONBLOCK|O_CLOEXEC|O_NOFOLLOW,0600);
    }
};
void writeAll(int fd,const string& data) {
    for (size_t i=0;i<data.size();) {
        auto n=write(fd,data.data()+i,data.size()-i);
        require(n>0,"Penulisan gagal");
        i+=n;
    }
    require(fsync(fd)==0,"Sinkronisasi gagal");
}
}
Json filesystemTool(const string& name,const Json& a,const Json& policy) {
    namespace fs=std::filesystem;
    fs::path root=fs::absolute(policy.at("workspace").get<string>()).lexically_normal();
    if (policy.at("workspace")=="workspace" && (name=="create_file" || name=="create_directory"))
        require(mkdir(root.c_str(),0700)==0 || errno==EEXIST,"Workspace tidak dapat dibuat");
    require(root!="/" && fs::canonical(root)==root,"Workspace tidak valid atau symlink");
    Fd dir(open(root.c_str(),O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW));
    string path=a.at("path");
    if (name=="list_directory") {
        int fd=path=="."?dup(dir.n):Target(dir.n,path).openFile(O_DIRECTORY);
        require(fd>=0,"Direktori tidak tersedia");
        std::unique_ptr<DIR,int(*)(DIR*)> d(fdopendir(fd),closedir);
        if (!d) { close(fd); throw std::runtime_error("Direktori gagal dibaca"); }
        Json entries=Json::array();
        for (int i=0;i<256 && entries.size()<32;i++) {
            auto e=readdir(d.get());
            if (!e) break;
            try { safeName(e->d_name); } catch (...) { continue; }
            if (e->d_type==DT_REG || e->d_type==DT_DIR) entries.push_back(e->d_name);
        }
        return {{"entries",entries}};
    }
    Target t(dir.n,path);
    int p=t.parent.n;
    auto b=t.base.c_str();
    if (name=="create_directory") require(mkdirat(p,b,0700)==0,"Gagal membuat direktori");
    else if (name=="create_file") {
        Fd f(t.openFile(O_WRONLY|O_CREAT|O_EXCL));
        try { writeAll(f.n,a.at("content")); }
        catch (...) { unlinkat(p,b,0); throw; }
    } else {
        struct stat st{};
        require(fstatat(p,b,&st,AT_SYMLINK_NOFOLLOW)==0 && S_ISREG(st.st_mode) &&
                st.st_nlink==1 && st.st_uid==getuid(),"File tidak aman atau tidak ditemukan");
        if (name=="read_file") {
            Fd f(t.openFile(O_RDONLY));
            require(fstat(f.n,&st)==0 && S_ISREG(st.st_mode) && st.st_nlink==1 && st.st_uid==getuid(),"File berubah");
            char buf[1025];
            auto n=read(f.n,buf,sizeof buf);
            require(n>=0,"Gagal membaca file");
            string data(buf,n);
            require(data.find('\0')==string::npos && !containsAny(lower(data),
                "private key|api_key|password=|bearer |tvly-|access_token"),"Konten dilindungi");
            return {{"text",clip(data,1024)},{"partial",st.st_size>1024}};
        } else if (name=="delete_file") require(unlinkat(p,b,0)==0,"Penghapusan gagal");
        else if (name=="edit_file") {
            string tmp=".yuki-"+std::to_string(getpid());
            Fd f(openat(p,tmp.c_str(),O_CREAT|O_EXCL|O_WRONLY|O_CLOEXEC,0600));
            try {
                writeAll(f.n,a.at("content"));
                require(renameat(p,tmp.c_str(),p,b)==0,"Penggantian gagal");
            } catch (...) { unlinkat(p,tmp.c_str(),0); throw; }
        } else {
            require(name=="move_file" || name=="rename_file","Operasi tidak dikenal");
            Target dest(dir.n,a.at("destination"));
            require(renameat2(p,b,dest.parent.n,dest.base.c_str(),RENAME_NOREPLACE)==0,"Tujuan sudah ada atau pemindahan gagal");
        }
    }
    return {{"path",path}};
}
