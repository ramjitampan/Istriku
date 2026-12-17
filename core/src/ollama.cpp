#include "yuki.hpp"
#include <curl/curl.h>
#include <memory>

namespace {
struct Stream {
    Emit emit;
    string buf, answer;
    bool done = false, thinking = false;
    std::exception_ptr failure;
    size_t bytes = 0;

    void parse(const string& line) {
        if (line.empty() || line=="\r") return;
        auto obj = Json::parse(line);
        if (obj.contains("error")) throw std::runtime_error(obj.at("error").get<string>());
        if (done) throw std::runtime_error("Data setelah akhir stream");
        auto& msg = obj.at("message");
        if (!thinking && (!msg.value("thinking","").empty() || !msg.value("reasoning","").empty())) {
            thinking=true;
            emit({{"event","thinking"}});
        }
        string part = msg.value("content","");
        if (!part.empty()) {
            answer += part;
            if (answer.size()>32768) throw std::runtime_error("Respons terlalu besar");
            emit({{"event","delta"},{"text",part}});
        }
        if (obj.value("done_reason","")=="length") throw std::runtime_error("Batas token tercapai");
        done = obj.at("done").get<bool>();
    }
    static size_t write(char* p,size_t size,size_t n,void* data) noexcept {
        auto& s = *static_cast<Stream*>(data);
        try {
            s.bytes += size*n;
            if (s.bytes > 4194304) throw std::runtime_error("Batas stream terlampaui");
            s.buf.append(p,size*n);
            size_t pos;
            while ((pos=s.buf.find('\n'))!=string::npos) {
                s.parse(s.buf.substr(0,pos));
                s.buf.erase(0,pos+1);
            }
            return size*n;
        } catch (...) { s.failure=std::current_exception(); return 0; }
    }
};
int progress(void*,curl_off_t,curl_off_t,curl_off_t,curl_off_t) { return stopping; }
}

string request(const Json& cfg,const Json& messages,const Emit& emit) {
    Json body={{"model",cfg.at("model")},{"messages",messages},{"stream",true},
               {"think",cfg.at("think")},{"keep_alive",cfg.at("keep_alive")},
               {"options",{{"num_ctx",cfg.at("num_ctx")},{"num_predict",cfg.at("num_ctx").get<int>()/2},{"seed",42}}}};
    string payload=body.dump();
    string url="http://127.0.0.1:"+std::to_string(cfg.at("port").get<int>())+"/api/chat";
    std::unique_ptr<CURL,decltype(&curl_easy_cleanup)> handle(curl_easy_init(),curl_easy_cleanup);
    std::unique_ptr<curl_slist,decltype(&curl_slist_free_all)> headers(
        curl_slist_append(nullptr,"Content-Type: application/json"),curl_slist_free_all);
    auto h=handle.get();
    if (!h || !headers) throw std::bad_alloc();
    Stream stream{emit,{},{},false,false,{}};
    curl_easy_setopt(h,CURLOPT_URL,url.c_str());
    curl_easy_setopt(h,CURLOPT_PROXY,"");
    curl_easy_setopt(h,CURLOPT_HTTPHEADER,headers.get());
    curl_easy_setopt(h,CURLOPT_POSTFIELDS,payload.c_str());
    curl_easy_setopt(h,CURLOPT_CONNECTTIMEOUT,3L);
    curl_easy_setopt(h,CURLOPT_TIMEOUT,180L);
    curl_easy_setopt(h,CURLOPT_NOPROGRESS,0L);
    curl_easy_setopt(h,CURLOPT_XFERINFOFUNCTION,progress);
    curl_easy_setopt(h,CURLOPT_WRITEFUNCTION,Stream::write);
    curl_easy_setopt(h,CURLOPT_WRITEDATA,&stream);
    auto rc=curl_easy_perform(h);
    long status=0;
    curl_easy_getinfo(h,CURLINFO_RESPONSE_CODE,&status);
    if (stream.failure) std::rethrow_exception(stream.failure);
    if (rc!=CURLE_OK) throw std::runtime_error(string("Ollama: ")+curl_easy_strerror(rc));
    if (status!=200) throw std::runtime_error("Ollama HTTP "+std::to_string(status));
    if (!stream.buf.empty()) stream.parse(stream.buf);
    if (!stream.done || stream.answer.empty()) throw std::runtime_error("Respons Ollama tidak lengkap");
    return stream.answer;
}
