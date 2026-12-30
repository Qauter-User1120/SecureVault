#include "internal.hpp"
#include <cstring>

namespace sv::detail {
// 显式按小端写入，磁盘格式不依赖编译器的结构体对齐。
void put(Byte* p, Size n, int count) {
    for (int i=0; i<count; ++i) {
        p[i] = static_cast<Byte>(n);
        n >>= 8;
    }
}
Size get(const Byte* p, int count) {
    Size n = 0;
    while (count) n = (n << 8) | p[--count];
    return n;
}
void prefix(Byte* p, const char* magic, bool create) {
    if (create) {
        memcpy(p,magic,4);
        put(p+4,version,2);
    } else {
        require(memcmp(p,magic,4)==0, Errc::damaged,"文件标识损坏");
        require(get(p+4,2)==version, Errc::unsupported,"不支持此版本");
    }
}
std::string hex(const Byte* id) {
    char buf[33];
    sodium_bin2hex(buf,sizeof buf,id,id_bytes);
    return buf;
}
bool valid_id(std::string_view id) {
    return id.size()==32 && id.find_first_not_of("0123456789abcdef")==id.npos;
}
bool same(const std::wstring& a, const std::wstring& b) {
    int result = CompareStringOrdinal(a.c_str(),-1,b.c_str(),-1,TRUE);
    require(result!=0,Errc::io,"无法比较名称");
    return result==CSTR_EQUAL;
}
void safe_name(const std::wstring& name, Errc code) {
    const char* msg = "文件名非法或使用了设备名";
    require(!name.empty() && name.back()!=L'.' && name.back()!=L' ' &&
        name.find_first_of(L"<>:\"/\\|?*")==name.npos &&
        std::none_of(name.begin(),name.end(),[](wchar_t c){return c<32;}),code,msg);
    auto stem = name.substr(0,name.find(L'.'));
    while (!stem.empty() && stem.back()==L' ') stem.pop_back();
    for (auto device : {L"CON",L"AUX",L"NUL",L"PRN",L"CONIN$",L"CONOUT$"})
        require(!same(stem,device),code,msg);
    if (stem.size()==4 && (same(stem.substr(0,3),L"COM") || same(stem.substr(0,3),L"LPT")))
        require(std::wstring(L"0123456789¹²³").find(stem.back())==name.npos,code,msg);
}
void encode(Info& data, const Entry& e) {
    auto name=e.folder.empty()?e.name_utf8:e.folder+"/"+e.name_utf8;
    const auto n = name.size();
    require(n && n<=max_name,Errc::invalid_input,"文件名长度超出范围");
    data.fill(0);
    put(data.data(),e.size,8);
    put(data.data()+8,n,2);
    memcpy(data.data()+10,name.data(),n);
}
Entry split_name(const std::string& name, Errc code) {
    require(!name.empty() && name.size()<=max_name &&
            MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name.data(),int(name.size()),nullptr,0)>0,
            code,"目录或名称无效");
    size_t begin=0;
    for (;;) {
        auto end=name.find('/',begin);
        auto part=name.substr(begin,end-begin);
        auto w=fs::u8path(part).wstring();
        safe_name(w,code);
        require(w.size()<=255,code,"名称过长");
        if (end==name.npos) return {"",part,0,begin?name.substr(0,begin-1):""};
        begin=end+1;
    }
}
Entry decode(const Info& data, const std::string& id, bool nested) {
    auto n = get(data.data()+8,2);
    require(n && n<=max_name && std::all_of(data.begin()+10+n,data.end(),
        [](Byte b){return b==0;}),Errc::damaged,"名称长度或填充损坏");
    std::string name(reinterpret_cast<const char*>(data.data()+10),n);
    require(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name.data(),static_cast<int>(n),
        nullptr,0)>0,Errc::damaged,"名称编码损坏");
    require(nested==(name.find('/')!=name.npos),Errc::damaged,"对象目录格式不匹配");
    auto entry=split_name(name,Errc::damaged);
    entry.id=id;
    entry.size=get(data.data(),8);
    return entry;
}
}
