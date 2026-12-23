#include "internal.hpp"

namespace sv::detail {
namespace {
// 只诊断当前进程的完整性级别，不修改文件 ACL，也不尝试提升权限。
bool low_integrity() {
    Handle token;
    HANDLE raw = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&raw)) return false;
    token.h = raw;
    alignas(TOKEN_MANDATORY_LABEL) Byte data[sizeof(TOKEN_MANDATORY_LABEL)+SECURITY_MAX_SID_SIZE]{};
    DWORD used = 0;
    if (!GetTokenInformation(raw,TokenIntegrityLevel,data,sizeof(data),&used)) return false;
    auto sid = reinterpret_cast<TOKEN_MANDATORY_LABEL*>(data)->Label.Sid;
    if (!IsValidSid(sid)) return false;
    auto count = *GetSidSubAuthorityCount(sid);
    return count && *GetSidSubAuthority(sid,count-1)<SECURITY_MANDATORY_MEDIUM_RID;
}
[[noreturn]] void failure(DWORD code, bool exclusive=false) {
    if (code==ERROR_FILE_EXISTS || code==ERROR_ALREADY_EXISTS)
        throw Error(Errc::conflict,"目标已存在，不会覆盖");
    if (code==ERROR_FILE_NOT_FOUND || code==ERROR_PATH_NOT_FOUND)
        throw Error(Errc::not_found,"文件或目录不存在");
    if (code==ERROR_SHARING_VIOLATION && exclusive)
        throw Error(Errc::busy,"保险箱正在使用");
    if (code==ERROR_ACCESS_DENIED) {
        if (low_integrity())
            throw Error(Errc::io,"程序处于低完整性环境，请从桌面快捷方式启动已安装版。");
        throw Error(Errc::io,"Windows 拒绝访问（错误 5），请检查所选目录的读写权限。");
    }
    throw Error(Errc::io,"磁盘操作失败，Windows 错误 "+std::to_string(code));
}
DWORD attributes(const fs::path& p) {
    auto a = GetFileAttributesW(p.c_str());
    if (a==INVALID_FILE_ATTRIBUTES) {
        auto err = GetLastError();
        if (err==ERROR_FILE_NOT_FOUND || err==ERROR_PATH_NOT_FOUND) return a;
        failure(err);
    }
    require(!(a & (FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DEVICE)),
        Errc::invalid_input,"禁止设备、符号链接和目录联接");
    return a;
}
// 通过目录句柄取得规范长路径，避免用 8.3 短名称绕过目录检查。
std::wstring final_path(const fs::path& p) {
    Handle dir;
    dir.h = CreateFileW(p.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE,
        nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS,nullptr);
    if (dir.h==INVALID_HANDLE_VALUE) failure(GetLastError());
    std::wstring buf(32768,L'\0');
    auto n = GetFinalPathNameByHandleW(dir.h,buf.data(),static_cast<DWORD>(buf.size()),VOLUME_NAME_GUID);
    require(n && n<buf.size(),Errc::io,"无法解析目标目录");
    buf.resize(n);
    return buf;
}
}
fs::path checked(const fs::path& path) {
    require(!path.empty() && !path.filename().empty() && path.native().find(L'\0')==std::wstring::npos &&
        (!path.has_root_name() || path.is_absolute()),Errc::invalid_input,"路径为空或格式不合法");
    for (auto& part : path.relative_path()) {
        if (part!=L".") safe_name(part.native(),Errc::invalid_input);
    }
    std::error_code ec;
    auto abs = fs::absolute(path,ec);
    require(!ec && abs.root_name().native().size()==2 && abs.native()[1]==L':' &&
        GetDriveTypeW(abs.root_path().c_str())!=DRIVE_REMOTE,Errc::invalid_input,"请输入本地路径");
    auto current = abs.root_path();
    for (auto& part : abs.relative_path()) {
        safe_name(part.native(),Errc::invalid_input);
        current /= part;
        auto a = attributes(current);
        if (current!=abs && a!=INVALID_FILE_ATTRIBUTES)
            require(a & FILE_ATTRIBUTE_DIRECTORY,Errc::io,"父路径不是目录");
    }
    return abs;
}
void check_target(const fs::path& root, const fs::path& path) {
    auto base = final_path(root) + L"\\";
    auto parent = final_path(path.parent_path()) + L"\\";
    require(!same(base,parent.substr(0,base.size())),Errc::invalid_input,"禁止在保险箱内导出明文");
    require(attributes(path)==INVALID_FILE_ATTRIBUTES,Errc::conflict,"目标已存在，不会覆盖");
}
void mkdir_new(const fs::path& p) {
    if (!CreateDirectoryW(p.c_str(),nullptr)) failure(GetLastError());
}
void cleanup(const fs::path& p, bool directory) {
    if (!(directory ? RemoveDirectoryW(p.c_str()) : DeleteFileW(p.c_str())))
        throw Error(Errc::io,"清理失败，可能残留数据，请检查 "+p.u8string());
}
void publish(const fs::path& tmp, const fs::path& target) {
    // 不能依赖事前存在性检查。发布瞬间仍由系统禁止替换目标。
    if (!MoveFileExW(tmp.c_str(),target.c_str(),0)) failure(GetLastError());
}
Handle::~Handle() {
    if (h!=INVALID_HANDLE_VALUE) CloseHandle(h);
}
void Handle::open(const fs::path& p, bool create, bool exclusive, bool deleting) {
    checked(p);
    auto access = GENERIC_READ | (create ? GENERIC_WRITE : 0) | (deleting ? DELETE : 0);
    h = CreateFileW(p.c_str(),access,create || exclusive ? 0 : FILE_SHARE_READ,nullptr,
        create ? CREATE_NEW : OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if (h==INVALID_HANDLE_VALUE) failure(GetLastError(),exclusive);
    BY_HANDLE_FILE_INFORMATION info{};
    require(GetFileType(h)==FILE_TYPE_DISK && GetFileInformationByHandle(h,&info) &&
        !(info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)),
        Errc::invalid_input,"只能使用普通文件");
}
void Handle::close() {
    auto old = h;
    h = INVALID_HANDLE_VALUE;
    if (!CloseHandle(old)) failure(GetLastError());
}
Size Handle::size() const {
    LARGE_INTEGER n{};
    if (!GetFileSizeEx(h,&n)) failure(GetLastError());
    return static_cast<Size>(n.QuadPart);
}
void Handle::read(Byte* p, size_t n) {
    DWORD got;
    if (!ReadFile(h,p,static_cast<DWORD>(n),&got,nullptr)) failure(GetLastError());
    require(got==n,Errc::damaged,"文件截断或长度改变");
}
void Handle::eof() {
    Byte b;
    DWORD got;
    if (!ReadFile(h,&b,1,&got,nullptr)) failure(GetLastError());
    require(!got,Errc::damaged,"文件存在额外数据");
}
void Handle::write(const Byte* p, size_t n) {
    DWORD done;
    if (!WriteFile(h,p,static_cast<DWORD>(n),&done,nullptr)) failure(GetLastError());
    require(done==n,Errc::io,"写入不完整，请检查磁盘容量");
}
void Handle::flush() {
    if (!FlushFileBuffers(h)) failure(GetLastError());
}
}

