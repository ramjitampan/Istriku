#include <iostream>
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
    size_t reasoningBytes=0;
    bool bounded=false,limited=false,continuation=false;
    string reasoning;
    Json stats;
    bool planning;
    string pending;
    void publish(string part,bool flush=false) {
        pending+=part;
        // Native reasoning arrives separately. Fail closed on inline control markup,
        // even if the opening tag is split over NDJSON records.
        auto normalized=lower(pending);
        size_t keep=0;
        for (string tag:{"<think","<tool_call","<tool_response"}) {
            require(normalized.find(tag)==string::npos,"Markup internal dalam jawaban");
            if (!flush) for (size_t i=1;i<tag.size();++i)
                if (normalized.ends_with(tag.substr(0,i))) keep=std::max(keep,i);
        }
        if (pending.size()>keep) emit({{"event","delta"},{"text",pending.substr(0,pending.size()-keep)}});
        pending.erase(0,pending.size()-keep);
    }
    Json calls=Json::array();
    explicit Stream(Emit send,bool plan):emit(std::move(send)),planning(plan) {}

    void accumulate(const Json& chunk) {
        require(planning && chunk.is_array(),"Tool tidak ditawarkan");
        for (auto& item:chunk) {
            auto& f=item.at("function");
            size_t index=f.value("index",item.value("index",calls.size()));
            require(index<=calls.size() && index<4,"Indeks tool tidak valid");
            if (index==calls.size()) calls.push_back({{"function",Json::object()}});
            auto& call=calls[index]["function"];
            if (f.contains("name")) {
                require(!call.contains("name") || call["name"]==f["name"],"Nama tool berubah");
                call["name"]=f["name"];
            }
            if (!f.contains("arguments")) continue;
            auto& dst=call["arguments"];
            auto& src=f["arguments"];
            if (dst.is_null()) dst=src;
            else if (src.is_string() && dst.is_string()) dst.get_ref<string&>()+=src.get<string>();
            else {
                require(src.is_object() && dst.is_object(),"Fragmen tidak valid");
                for (auto& [k,v]:src.items()) {
                    require(!dst.contains(k),"Parameter duplikat");
                    dst[k]=v;
                }
            }
            require(calls.dump().size()<=8192,"Panggilan terlalu besar");
        }
    }

    void parse(const string& line) {
        if (line.empty() || line=="\r") return;
        auto obj = Json::parse(line);
        if (obj.contains("error")) throw std::runtime_error("Ollama menolak permintaan, periksa model dan konfigurasi");
        if (done) throw std::runtime_error("Data setelah akhir stream");
        auto& msg = obj.at("message");
        if (bounded) {
            reasoning+=msg.value("thinking",string{});
            require(reasoning.size()<=8192,"Penalaran melebihi batas");
        }
        reasoningBytes+=msg.value("thinking",string{}).size()+msg.value("reasoning",string{}).size();
        if (msg.contains("tool_calls")) accumulate(msg.at("tool_calls"));
        if (!thinking && (!msg.value("thinking","").empty() || !msg.value("reasoning","").empty())) {
            thinking=true;
            emit({{"event","thinking"}});
        }
        string part = msg.value("content","");
        if (!part.empty()) {
            answer += part;
            if (answer.size()>32768) throw std::runtime_error("Respons terlalu besar");
            if (!planning && !continuation) publish(part);
        }
        if (obj.value("done",false) && !stats.empty()) {
            for (auto key:{"done_reason","prompt_eval_count","eval_count","eval_duration","prompt_eval_duration"})
                if (obj.contains(key)) stats[key]=obj.at(key);
            stats["reasoning_bytes"]=reasoningBytes;
            stats["answer_bytes"]=answer.size();
            stats["calls"]=calls.size();
            std::cerr<<stats.dump()<<"\n";
        }
        if (obj.value("done_reason","")=="length") {
            require(bounded && !reasoning.empty() && calls.empty(),"Batas token tercapai");
            limited=true;
        }
        done = obj.at("done").get<bool>();
    }
    static size_t write(char* p,size_t size,size_t n,void* data) noexcept {
        auto& s = *static_cast<Stream*>(data);
        try {
            s.bytes += size*n;
            if (s.bytes > 4194304) throw std::runtime_error("Batas stream terlampaui");
            s.buf.append(p,size*n);
            require(s.buf.size()<=131072,"Baris NDJSON terlalu besar");
            size_t pos;
            while ((pos=s.buf.find('\n'))!=string::npos) {
                s.parse(s.buf.substr(0,pos));
                s.buf.erase(0,pos+1);
            }
            return size*n;
        } catch (...) { s.failure=std::current_exception(); return 0; }
    }
};
int progress(void*,curl_off_t,curl_off_t,curl_off_t,curl_off_t) { return interrupted(); }
}

Reply request(const Json& cfg,const Json& messages,const Json& tools,const Emit& emit) {
    constexpr int firstPass=256;
    int budget=cfg.at("num_predict");
    const bool chat=!messages.empty() && tools.empty() && cfg.value("short_chat",false) && cfg.at("model")=="qwen3:4b";
    const bool bounded=chat && messages.back().at("role")=="user" && budget>=firstPass+256;
    Json body={{"model",cfg.at("model")},{"messages",messages},{"stream",true},
               {"think",cfg.at("think")},{"keep_alive",cfg.at("keep_alive")},
               {"options",{{"num_ctx",cfg.at("num_ctx")},{"num_predict",cfg.at("num_predict")},{"seed",42}}}};
    if (chat) body["options"]["temperature"]=0.45;
    if (bounded) body["options"]["num_predict"]=firstPass;
    if (!tools.empty()) body["tools"]=tools;
    if (cfg.at("model").get<string>().starts_with("qwen3:") && !cfg.at("think").get<bool>()) {
        body["think"]=true; // parser tetap aktif untuk template lokal
        for (auto it=body["messages"].rbegin();it!=body["messages"].rend();++it) {
            if (it->at("role")=="user") {
                (*it)["content"].get_ref<string&>()+="\n/no_think";
                break;
            }
        }
    }
    string payload=body.dump();
    require(payload.size()<=32768,"Payload Ollama terlalu besar");
    string url="http://127.0.0.1:"+std::to_string(cfg.at("port").get<int>())+"/api/chat";
    std::unique_ptr<CURL,decltype(&curl_easy_cleanup)> handle(curl_easy_init(),curl_easy_cleanup);
    std::unique_ptr<curl_slist,decltype(&curl_slist_free_all)> headers(
        curl_slist_append(nullptr,"Content-Type: application/json"),curl_slist_free_all);
    auto h=handle.get();
    if (!h || !headers) throw std::bad_alloc();
    Stream stream(emit,!tools.empty());
    stream.bounded=bounded;
    stream.continuation=chat && messages.back().at("role")=="assistant";
    if (std::getenv("YUKI_INFERENCE_STATS")) {
        stream.stats={{"num_predict",body["options"]["num_predict"]},{"num_ctx",cfg.at("num_ctx")},
            {"think",body["think"]},{"payload_bytes",payload.size()},{"schemas",tools.size()},
            {"roles",Json::array()},{"tool_bytes",0}};
        for (auto& m:messages) {
            stream.stats["roles"].push_back(m.at("role"));
            if (m.at("role")=="tool") stream.stats["tool_bytes"].get_ref<Json::number_integer_t&>()+=m.at("content").get_ref<const string&>().size();
        }
    }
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
    require(!interrupted(),"Dibatalkan atau waktu habis");
    if (stream.failure) std::rethrow_exception(stream.failure);
    if (rc!=CURLE_OK) throw std::runtime_error(string("Ollama: ")+curl_easy_strerror(rc));
    if (status!=200) throw std::runtime_error("Ollama HTTP "+std::to_string(status));
    if (!stream.buf.empty()) stream.parse(stream.buf);
    if (stream.done && stream.limited) {
        // Close only this turn's real reasoning using Qwen's local template.
        // No tool is offered, no second continuation and no hidden text in history.
        Json next=cfg,context=messages;
        next["num_predict"]=budget-firstPass;
        context.push_back({{"role","assistant"},{"thinking",std::move(stream.reasoning)},
                           {"content",stream.answer.empty()?"\n\n":stream.answer}});
        stream.publish("",true);
        auto tail=request(next,context,tools,emit);
        tail.text=stream.answer+tail.text;
        return tail;
    }
    require(stream.done && (!stream.answer.empty() || !stream.calls.empty()),"Respons Ollama tidak lengkap");
    for (auto& call:stream.calls) {
        auto& args=call.at("function").at("arguments");
        if (args.is_string()) args=Json::parse(args.get<string>());
    }
    if (stream.continuation) {
        // Some templates can return a second reasoning block as plain content.
        // Never stream the unverified prefix, even across NDJSON boundaries.
        auto end=stream.answer.rfind("</think>");
        if (end!=string::npos) stream.answer.erase(0,end+8);
        require(stream.answer.find_first_not_of(" \t\r\n")!=string::npos,"Jawaban akhir kosong");
        stream.publish(stream.answer,true);
    } else if (tools.empty()) stream.publish("",true);
    else if (stream.calls.empty()) {
        require(!containsAny(lower(stream.answer),"<tool_call|<think|\"arguments\"|\"tool_calls\""),
                "Panggilan alat tidak terstruktur");
        stream.publish(stream.answer,true);
    }
    return {std::move(stream.answer),std::move(stream.calls)};
}
