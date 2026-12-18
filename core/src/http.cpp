#include "yuki.hpp"
#include <curl/curl.h>
#include <arpa/inet.h>
#include <memory>

// Check the actual socket address, including after DNS resolution. No proxy or redirects.
bool publicIp(uint32_t ip) {
    unsigned first=ip>>24, second=(ip>>16)&255;
    return first && first!=10 && first!=127 && first<224 &&
        !(first==100 && second>=64 && second<=127) &&
        !(first==169 && second==254) && !(first==172 && second>=16 && second<=31) &&
        !(first==192 && (second==168 || second==0 || second==88)) &&
        !(first==198 && (second==18 || second==19 || second==51)) &&
        !(first==203 && second==0);
}
namespace {
curl_socket_t openPublic(void*,curlsocktype purpose,struct curl_sockaddr* addr) {
    if (purpose!=CURLSOCKTYPE_IPCXN || addr->family!=AF_INET) return CURL_SOCKET_BAD;
    auto ip=reinterpret_cast<sockaddr_in*>(&addr->addr);
    if (!publicIp(ntohl(ip->sin_addr.s_addr))) return CURL_SOCKET_BAD;
    return socket(addr->family,addr->socktype|SOCK_CLOEXEC,addr->protocol);
}
size_t collect(char* data,size_t size,size_t count,void* ctx) noexcept {
    auto& out=*static_cast<string*>(ctx);
    if (out.size()+size*count>262144) return 0;
    try { out.append(data,size*count); return size*count; } catch (...) { return 0; }
}
int progress(void*,curl_off_t,curl_off_t,curl_off_t,curl_off_t) { return interrupted(); }
}
Page download(const string& url,const string& post,const string& key) {
    std::unique_ptr<CURL,decltype(&curl_easy_cleanup)> handle(curl_easy_init(),curl_easy_cleanup);
    auto h=handle.get();
    require(h,"HTTP tidak tersedia");
    Page page;
    curl_easy_setopt(h,CURLOPT_URL,url.c_str());
    curl_easy_setopt(h,CURLOPT_PROTOCOLS_STR,"https");
    curl_easy_setopt(h,CURLOPT_PROXY,"");
    curl_easy_setopt(h,CURLOPT_IPRESOLVE,CURL_IPRESOLVE_V4);
    curl_easy_setopt(h,CURLOPT_OPENSOCKETFUNCTION,openPublic);
    curl_easy_setopt(h,CURLOPT_CONNECTTIMEOUT,4L);
    curl_easy_setopt(h,CURLOPT_TIMEOUT,12L);
    curl_easy_setopt(h,CURLOPT_NOPROGRESS,0L);
    curl_easy_setopt(h,CURLOPT_XFERINFOFUNCTION,progress);
    curl_easy_setopt(h,CURLOPT_WRITEFUNCTION,collect);
    curl_easy_setopt(h,CURLOPT_WRITEDATA,&page.body);
    std::unique_ptr<curl_slist,decltype(&curl_slist_free_all)> headers(nullptr,curl_slist_free_all);
    if (!post.empty()) {
        auto list=curl_slist_append(nullptr,"Content-Type: application/json");
        require(list,"Header gagal");
        headers.reset(list);
        require(curl_slist_append(list,("Authorization: Bearer "+key).c_str()),"Header gagal");
        curl_easy_setopt(h,CURLOPT_HTTPHEADER,list);
        curl_easy_setopt(h,CURLOPT_POSTFIELDS,post.c_str());
    }
    require(curl_easy_perform(h)==CURLE_OK,"Jaringan gagal, alamat diblokir atau unduhan terlalu besar");
    long status=0;
    char* type=nullptr;
    curl_easy_getinfo(h,CURLINFO_RESPONSE_CODE,&status);
    curl_easy_getinfo(h,CURLINFO_CONTENT_TYPE,&type);
    require(status==200 && type,"HTTP gagal atau redirect ditolak");
    page.mime=lower(type);
    page.mime=page.mime.substr(0,page.mime.find(';'));
    return page;
}
