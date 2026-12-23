#include "internal.hpp"
#include "file_dialog.hpp"
#include <iostream>
#include <charconv>

namespace {
using namespace sv;
using namespace sv::detail;
struct End {};
struct Cancel {};
struct Echo {
    HANDLE handle;
    DWORD mode;
    bool hidden;
    Echo(HANDLE h,DWORD m,bool hide) : handle(h), mode(m), hidden(hide) {
        if (hidden) require(SetConsoleMode(h, m & ~ENABLE_ECHO_INPUT)!=0,
                            Errc::io,"无法隐藏密码，已取消输入");
    }
    ~Echo() {
        if (hidden) {
            SetConsoleMode(handle,mode);
            std::cout << '\n';
        }
    }
};
// 固定缓冲区避免密码随字符串扩容被复制，保留开头和末尾的空格。
struct Line {
    Secret<std::array<char,16384>> bytes;
    std::string_view text;
    explicit Line(const char* prompt, bool hidden=false) {
        auto h = GetStdHandle(STD_INPUT_HANDLE);
        DWORD mode = 0;
        bool console = GetConsoleMode(h,&mode)!=0;
        Echo guard(h,mode,console && hidden);
        std::cout << prompt << std::flush;
        auto& b = bytes.value;
        size_t n = 0;
        if (console) {
            Secret<std::array<wchar_t,4096>> wide;
            DWORD count;
            if (!ReadConsoleW(h,wide.value.data(),4096,&count,nullptr) || !count) throw End{};
            if (wide.value[count-1]!=L'\n') throw End{};
            while (count && (wide.value[count-1]==L'\n' || wide.value[count-1]==L'\r')) --count;
            if (count) {
                int len = WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wide.value.data(),
                    static_cast<int>(count),b.data(),static_cast<int>(b.size()),nullptr,nullptr);
                require(len>0,Errc::invalid_input,"无效字符");
                n = len;
            }
        } else {
            // 重定向的标准输入按 UTF-8 读取。口令不经命令行或日志。
            while (true) {
                DWORD count;
                if (n==b.size() || !ReadFile(h,&b[n],1,&count,nullptr) || !count) throw End{};
                if (b[n]=='\n') break;
                ++n;
            }
            if (n && b[n-1]=='\r') --n;
        }
        text = {b.data(),n};
    }
};
fs::path path(const char* prompt) {
    Line line(prompt);
    auto text = line.text;
    auto first = text.find_first_not_of(" \t");
    if (first == text.npos) throw Cancel{};
    auto last = text.find_last_not_of(" \t");
    auto pasted = text.substr(first,last-first+1);
    // “复制为路径”会带一对双引号。只移除外层包装，保留文件名中的空格。
    if (pasted.size() >= 2 && pasted.front() == '"' && pasted.back() == '"') {
        text = pasted.substr(1,pasted.size()-2);
    } else if (pasted.size() >= 6 && pasted.substr(0,3) == u8"“" &&
               pasted.substr(pasted.size()-3) == u8"”") {
        // 中文双引号各占三个 UTF-8 字节。
        text = pasted.substr(3,pasted.size()-6);
    }
    if (text.empty()) throw Cancel{};
    require(text.find('"') == text.npos, Errc::invalid_input,
            "请一次只输入一个路径，双引号须成对包在路径外");
    return fs::u8path(text.begin(),text.end());
}
fs::path file_path(const Entry* entry = nullptr) {
    DWORD mode;
    // 正常交互使用系统窗口；标准输入重定向时保留逐行路径，方便批量脚本。
    if (GetConsoleMode(GetStdHandle(STD_INPUT_HANDLE),&mode)) {
        std::cout << (entry ? "请选择保存位置，导出文件为明文，不会覆盖已有文件。\n"
                            : "请在弹出的窗口中选择要导入的文件。\n") << std::flush;
        try {
            auto selected = select_file(entry ? fs::u8path(entry->name_utf8) : fs::path{});
            if (!selected) throw Cancel{};
            return *selected;
        } catch (const Error& e) {
            std::cout << e.what() << "，可改用手动输入。\n";
        }
    }
    return path(entry ? "完整导出路径（回车取消）> " : "源文件路径（回车取消）> ");
}
fs::path vault_directory(bool create) {
    DWORD mode;
    if (!GetConsoleMode(GetStdHandle(STD_INPUT_HANDLE),&mode))
        return path("保险箱目录（回车取消）> ");
    std::cout << (create ? "请选择存放位置，程序会在其中新建保险箱文件夹。\n"
                         : "请选择包含 vault.meta 的保险箱文件夹。\n") << std::flush;
    std::optional<fs::path> folder;
    try {
        folder = select_folder(create);
    } catch (const Error& e) {
        std::cout << e.what() << "，可改用手动输入。\n";
        return path("保险箱完整目录（回车取消）> ");
    }
    if (!folder) throw Cancel{};
    if (!create) return *folder;
    // 仅接受单个目录名，避免用户输入绝对路径后替换已选位置。
    while (true) {
        try {
            auto name = path("新保险箱名称（只填名称，回车取消）> ");
            safe_name(name.native(),Errc::invalid_input);
            auto target = *folder / name;
            std::error_code ec;
            if (!fs::exists(target,ec)) return target;
            std::cout << "此名称已存在，请换一个名称。\n";
        } catch (const Error& e) {
            std::cout << e.what() << '\n';
        }
    }
}
void enter(Vault& vault, bool create) {
    auto dir = vault_directory(create);
    std::cout << "保险箱目录：" << dir.u8string() << '\n';
    Line pass("主密码（回车取消）> ",true);
    if (pass.text.empty()) throw Cancel{};
    if (create) {
        Line repeat("再次输入主密码 > ",true);
        require(pass.text==repeat.text,Errc::invalid_input,"两次密码不一致");
        vault.create(dir,pass.text);
    } else vault.unlock(dir,pass.text);
    std::cout << "已解锁\n";
}
void choose(Vault& vault, std::string_view command) {
    const auto items = vault.list();
    if (items.empty()) {
        std::cout << "保险箱为空\n";
        return;
    }
    for (size_t i=0; i<items.size(); ++i)
        std::cout << i+1 << "  " << items[i].name_utf8 << "  " << items[i].size << " 字节\n";
    if (command=="1") return;
    Line line("选择序号（回车取消）> ");
    if (line.text.empty()) throw Cancel{};
    size_t index = 0;
    auto end = line.text.data()+line.text.size();
    auto result = std::from_chars(line.text.data(),end,index);
    require(result.ec==std::errc{} && result.ptr==end && index && index<=items.size(),
            Errc::invalid_input,"序号无效");
    // 按刚才显示的快照取 ID，避免重复枚举导致序号变化。
    auto& e = items[index-1];
    if (command=="3") {
        const auto destination = file_path(&e);
        vault.export_file(e.id,destination);
        std::cout << "导出成功，明文已保存到 " << destination.u8string() << '\n';
    } else {
        std::cout << "删除 " << e.name_utf8 << "（" << e.size << " 字节）？";
        Line confirm("输入 y 确认，默认取消 > ");
        bool yes = confirm.text=="y" || confirm.text=="Y";
        std::cout << (vault.erase(e.id,yes) ? "已删除\n" : "已取消\n");
    }
}
}
void menu(sv::Vault& vault) {
    while (true) {
        try {
            Line cmd(vault.is_unlocked() ?
                "\n1 列表  2 导入  3 导出  4 删除  5 锁定  0 退出\n> " :
                "\nSecureVault 已锁定 | 1 新建  2 打开  0 退出\n> ");
            auto c = cmd.text;
            if (c=="0") return;
            if (!vault.is_unlocked() && (c=="1" || c=="2")) enter(vault,c=="1");
            else if (vault.is_unlocked() && c=="5") vault.lock();
            else if (vault.is_unlocked() && c=="2") {
                auto e = vault.import_file(file_path());
                std::cout << "导入成功，对象 " << e.id << ".svf\n";
            } else if (vault.is_unlocked() && (c=="1" || c=="3" || c=="4")) choose(vault,c);
            else if (vault.is_unlocked())
                std::cout << "菜单选项无效。导入文件请先输入 2 并回车，再选择文件。\n";
            else std::cout << "菜单选项无效\n";
        } catch (End&) { return; }
          catch (Cancel&) { std::cout << "已取消\n"; }
          catch (const Error& e) { std::cout << "操作失败：" << e.what() << '\n'; }
          catch (const std::bad_alloc&) { std::cout << "内存不足\n"; }
          catch (const std::exception&) { std::cout << "操作失败，请检查路径或输入编码\n"; }
    }
}
