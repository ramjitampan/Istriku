#include "yuki.hpp"
#include <sstream>

const std::vector<Tool>& registry() {
    static const std::vector<Tool> tools={
        {"calculator","Hitung ekspresi + - * / dan kurung","expression","hitung|kalkul|+|*|dibagi|kali |minus|persen| - | / ","local"},
        {"datetime","Tanggal dan jam lokal","", "jam|waktu|tanggal|hari ini|hari apa|sekarang","local"},
        {"system_info","OS, CPU, RAM, uptime nyata","", "sistem|system| ram|cpu|uptime|komputer|linux|kernel","local"},
        {"web_search","Cari informasi publik via Tavily","query","cari|internet|berita|terkini|saat ini|update terbaru|terakhir|fakta terbaru|terbaru|verifikasi|web|harga|sumber|cek fakta|search|online","network"},
        {"web_fetch","Ambil teks URL HTTPS publik","url","https://|halaman|tautan|link|web_fetch","network"},
        {"memory_search","Cari fakta tersimpan","query","ingat|memori|fakta|preferensi|kesukaan|hobiku","local"},
        {"memory_read","Baca fakta berdasarkan kunci","key","ingat|memori|fakta|memory_read","local"},
        {"memory_write","Usulkan fakta baru, pref_ untuk preferensi","key value","ingat|simpan|catat|namaku|favoritku|memory_write","confirm"},
        {"memory_update","Ubah fakta yang ada","key value","ubah|perbarui|koreksi|update","confirm"},
        {"memory_delete","Lupakan fakta dan revisinya","key","hapus|lupa|delete","confirm"},
        {"list_directory","Daftar direktori relatif, gunakan . untuk root","path","daftar|folder|directory|direktori|isi |list|berkas","read"},
        {"read_file","Baca file teks relatif","path","baca|lihat|isi |read_file|tampilkan","read"},
        {"create_file","Buat file baru relatif","path content","buat|tulis|simpan|create_file","create"},
        {"edit_file","Ganti seluruh isi file teks","path content","edit|ubah|ganti|timpa","confirm"},
        {"create_directory","Buat direktori relatif","path","buat|mkdir|create_directory","create"},
        {"rename_file","Ganti nama file tanpa menimpa","path destination","ganti nama|rename","confirm"},
        {"move_file","Pindah file tanpa menimpa","path destination","pindah|move","confirm"},
        {"delete_file","Hapus satu file","path","hapus|delete|buang","confirm"},
        {"application_launch","Buka aplikasi melalui alias terdaftar","app","buka|jalankan|launch|nyalakan","launch"},
        {"terminal_open","Buka terminal tanpa perintah","","terminal","launch"},
        {"command_execute","Jalankan program diagnostik date, uptime, uname, df atau whoami dengan argv","executable args","perintah|command|jalankan|eksekusi|uname|whoami|uptime|df -","command"}
    };
    return tools;
}
Json Tool::schema() const {
    Json props=Json::object(), required=Json::array();
    std::istringstream list(fields);
    for (string k;list>>k;) {
        props[k]={{"type","string"}};
        if (k=="args") props[k]={{"type","array"},{"items",{{"type","string"}}}};
        required.push_back(k);
    }
    Json parameters={{"type","object"},{"properties",props},{"required",required},{"additionalProperties",false}};
    return {{"type","function"},{"function",{{"name",name},{"description",description},{"parameters",parameters}}}};
}
void Tool::validate(const Json& args) const {
    auto props=schema()["function"]["parameters"]["properties"];
    require(args.is_object() && props.size()==args.size(),"Parameter tidak sesuai");
    for (auto& [k,v]:args.items()) {
        require(props.contains(k),"Parameter tidak dikenal");
        if (k=="args") {
            require(v.is_array() && v.size()<=4,"argv tidak valid");
            for (auto& arg:v) require(arg.is_string() && arg.get<string>().size()<=48 &&
                arg.get<string>().find('\0')==string::npos,"Argumen tidak valid");
            continue;
        }
        require(v.is_string(),"Parameter harus teks");
        auto s=v.get<string>();
        size_t limit=k=="content"?4096:k=="url"?512:k=="key"?48:256;
        require((!s.empty() || k=="content") && s.size()<=limit && s.find('\0')==string::npos,
                "Ukuran parameter tidak valid");
        if (k!="content") for (unsigned char c:s) require(c>=32 && c!=127,"Karakter kontrol");
        if (k=="key") for (unsigned char c:s) require(std::isalnum(c)||c=='_'||c=='-',"Kunci tidak valid");
    }
}
Json selectTools(const string& input) {
    auto s=lower(input);
    Json offered=Json::array();
    for (auto& t:registry())
        if (containsAny(s,t.cues) || s.find(t.name)!=string::npos ||
            (t.name=="system_info" && s.starts_with("ram ") ))
            offered.push_back(t.schema());
    return offered;
}
bool automatic(const Tool& t,const Json& a,const Json& p) {
    if (t.policy=="local") return true;
    if (t.policy=="read") return p.value("auto_read",false);
    if (t.policy=="create") return p.value("auto_create",false);
    if (t.policy=="launch" || t.policy=="command") {
        auto list=p.value(t.policy=="launch"?"auto_launch":"auto_commands",Json::array());
        Json key=t.policy=="command"?a:Json(a.value("app","terminal"));
        return std::find(list.begin(),list.end(),key)!=list.end();
    }
    return false;
}
