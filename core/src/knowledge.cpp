#include "yuki.hpp"
#include <cmath>
#include <ctime>
#include <sstream>
#include <iomanip>

namespace {
struct Calculator {
    string s;
    size_t pos=0;
    bool take(char c) {
        while (pos<s.size() && s[pos]==' ') ++pos;
        if (pos<s.size() && s[pos]==c) { ++pos; return true; }
        return false;
    }
    double atom() {
        if (take('-')) return -atom();
        if (take('(')) {
            double x=sum();
            require(take(')'),"Kurung tidak lengkap");
            return x;
        }
        char* end;
        auto start=s.c_str()+pos;
        double x=strtod(start,&end);
        require(end!=start,"Ekspresi tidak valid");
        pos+=end-start;
        return x;
    }
    double product() {
        double x=atom();
        while (true) {
            if (take('*')) x*=atom();
            else if (take('/')) x/=atom();
            else return x;
        }
    }
    double sum() {
        double x=product();
        while (true) {
            if (take('+')) x+=product();
            else if (take('-')) x-=product();
            else return x;
        }
    }
};
string clean(const string& html) {
    string text,skip;
    for (size_t i=0;i<html.size() && text.size()<2048;) {
        if (html[i]!='<') {
            unsigned char c=html[i++];
            if (skip.empty()) {
                if (!std::isspace(c)) text+=c;
                else if (!text.empty() && text.back()!=' ') text+=' ';
            }
            continue;
        }
        auto end=html.find('>',i);
        if (end==string::npos) break;
        auto tag=lower(html.substr(i+1,end-i-1));
        i=end+1;
        string name=tag.substr(0,tag.find_first_of(" \r\n\t"));
        if (!skip.empty()) {
            if (name=="/"+skip) skip.clear();
            continue;
        }
        if (name=="script" || name=="style" || name=="nav" || name=="aside" || name=="footer" ||
            name=="header" || name=="form" || name=="svg" || name=="noscript" || name=="iframe" ||
            (name=="div" && containsAny(tag,"advert|sponsor|cookie|banner|sidebar|class=\"ad"))) skip=name;
        if (!text.empty() && text.back()!=' ') text+=' ';
    }
    return clip(text,900);
}
void validateUrl(const string& url) {
    require(url.starts_with("https://") && url.size()<=512 && url.find_first_of("\r\n\t \\")==string::npos,
            "Hanya HTTPS publik");
    auto host=lower(url.substr(8,url.find_first_of("/?#",8)-8));
    require(host.find('.')!=string::npos && host.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789.-")==string::npos &&
        !host.ends_with(".local") && !host.ends_with(".localhost") && !host.ends_with(".internal") &&
        std::isalpha(static_cast<unsigned char>(host.back())),"Host tidak valid");
}
}
Json knowledge(const string& name,const Json& a,const Transport& transport) {
    if (name=="calculator") {
        Calculator calc{a.at("expression")};
        auto x=calc.sum();
        require(calc.pos==calc.s.size() && std::isfinite(x),"Ekspresi tidak valid");
        return {{"value",x}};
    }
    if (name=="datetime") {
        auto now=time(nullptr);
        std::tm tm{};
        localtime_r(&now,&tm);
        std::ostringstream os;
        os<<std::put_time(&tm,"%Y-%m-%dT%H:%M:%S%z");
        return {{"local",os.str()}};
    }
    Json sources=Json::array();
    if (name=="web_search") {
        auto key=getenv("TAVILY_API_KEY");
        require(key && *key && !strpbrk(key,"\r\n"),"TAVILY_API_KEY belum tersedia");
        Json post={{"query",a.at("query")},{"max_results",3},{"search_depth","basic"}};
        auto page=transport("https://api.tavily.com/search",post.dump(),key);
        require(page.mime=="application/json","Format pencarian tidak valid");
        auto results=Json::parse(page.body).at("results");
        require(results.is_array(),"Format hasil tidak valid");
        for (auto& r:results) {
            string url=r.value("url","");
            try { validateUrl(url); } catch (...) { continue; }
            sources.push_back({{"title",clip(r.value("title",""),100)},{"url",url},
                               {"text",clip(clean(r.value("content","")),240)}});
            if (sources.size()==3) break;
        }
    } else {
        string url=a.at("url");
        validateUrl(url);
        auto page=transport(url,"","");
        require(page.mime=="text/plain" || page.mime=="text/html","Tipe halaman ditolak");
        string title=url;
        if (page.mime=="text/html") {
            auto html=lower(page.body);
            auto pos=html.find("<title>");
            if (pos!=string::npos) title=clip(clean(page.body.substr(pos+7,html.find("</title>",pos)-pos-7)),100);
        }
        string text=page.mime=="text/html"?clean(page.body):clip(page.body,900);
        require(!text.empty(),"Halaman kosong");
        sources.push_back({{"title",title},{"url",url},{"text",text}});
    }
    return {{"sources",sources}};
}
