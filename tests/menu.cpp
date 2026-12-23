// 在独立隐藏控制台驱动真实程序，直接查询回显模式。只发送随机合成口令。
#include "../src/internal.hpp"
#include <fstream>
#include <shlobj.h>
#include <iostream>
using namespace sv;
using namespace sv::detail;

#include "window_driver.hpp"
namespace {
Handle input, screen;
std::wstring contents() {
    CONSOLE_SCREEN_BUFFER_INFO info{};
    check(GetConsoleScreenBufferInfo(screen.h,&info)!=0,"screen info");
    auto width = info.dwSize.X;
    std::wstring data(width*(info.dwCursorPosition.Y+1),L' ');
    DWORD n;
    check(ReadConsoleOutputCharacterW(screen.h,data.data(),static_cast<DWORD>(data.size()),
          {0,0},&n)!=0,"screen read");
    return data;
}
void wait_echo(bool echo) {
    for (int i=0;i<250;++i) {
        DWORD mode;
        check(GetConsoleMode(input.h,&mode)!=0,"console mode");
        if (!!(mode & ENABLE_ECHO_INPUT)==echo) return;
        Sleep(20);
    }
    throw std::runtime_error("echo mode timeout");
}
void send(std::wstring line) {
    line += L'\r';
    for (auto c : line) {
        INPUT_RECORD key{};
        key.EventType = KEY_EVENT;
        auto& k = key.Event.KeyEvent;
        k.bKeyDown = TRUE;
        k.wRepeatCount = 1;
        k.uChar.UnicodeChar = c;
        if (c==L'\r') k.wVirtualKeyCode = VK_RETURN;
        DWORD n;
        check(WriteConsoleInputW(input.h,&key,1,&n) && n==1,"console input");
    }
}
void until(const std::wstring& marker, size_t start=0) {
    for (int i=0;i<300;++i) {
        if (contents().find(marker,start)!=std::wstring::npos) return;
        Sleep(20);
    }
    throw std::runtime_error("menu text timeout");
}

}
int wmain(int argc,wchar_t** argv) try {
    check(argc==2 && sodium_init()>=0,"startup");
    Id id;
    randombytes_buf(id.data(),id.size());
    auto dir = fs::absolute("menu-"+hex(id.data()));
    check(fs::create_directory(dir),"fresh menu directory");
    auto source = dir/L"新建 文本文档.txt";
    std::ofstream(source)<<"menu";
    randombytes_buf(id.data(),id.size());
    auto pass = L" "+fs::path(hex(id.data())).wstring()+L" ";

    Child child;
    STARTUPINFOW startup{};
    startup.cb=sizeof startup;

    startup.dwFlags=STARTF_USESHOWWINDOW;
    startup.wShowWindow=SW_HIDE;
    check(CreateProcessW(argv[1],nullptr,nullptr,nullptr,FALSE,CREATE_NEW_CONSOLE,
          nullptr,dir.c_str(),&startup,&child.proc)!=0,"launch");
    FreeConsole();
    for (int i=0;i<100 && !AttachConsole(child.proc.dwProcessId);++i) Sleep(20);
    input.h=CreateFileW(L"CONIN$",GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,
        nullptr,OPEN_EXISTING,0,nullptr);
    screen.h=CreateFileW(L"CONOUT$",GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,
        nullptr,OPEN_EXISTING,0,nullptr);
    until(L"已锁定");
    Dialog create{child.proc.dwProcessId,L"选择新保险箱的存放位置"};
    Dialog unlock{child.proc.dwProcessId,L"打开已有保险箱"};
    const auto box = dir/L"课程 保险箱";
    send(L"x"); send(L"1");
    create.wait();

    create.close(dir);
    until(L"新保险箱名称");
    send(L"\"a.txt\" \"b.txt\"");
    until(L"一次只输入一个路径");
    send(L"新建 文本文档.txt");
    until(L"此名称已存在");
    send(L"\"课程 保险箱\"");
    wait_echo(false);
    send(pass);
    until(L"再次输入");
    wait_echo(false);
    send(pass);
    until(L"已解锁");
    check(fs::is_regular_file(box/"vault.meta"),"vault not created in chosen folder");
    wait_echo(true);
    Dialog open{child.proc.dwProcessId,L"选择要导入的文件"};
    Dialog save{child.proc.dwProcessId,L"导出明文文件"};
    send(L"2");
    open.wait();

    open.close();
    until(L"已取消");
    check(fs::is_empty(box/"objects"),"cancelled import");
    send(L"2");
    open.wait();
    open.close(source);
    until(L"导入成功");
    auto firstCancel = contents().rfind(L"已取消");
    send(L"4"); send(L"99"); send(L"4"); send(L"1"); send(L"");
    until(L"已取消",firstCancel+1);
    check(!fs::is_empty(box/"objects"),"default cancellation");
    send(L"5"); send(L"2");
    unlock.wait();
    unlock.close(box);
    wait_echo(false);
    send(pass+L"x");
    until(L"主密码错误");
    wait_echo(true);
    send(L"2");
    unlock.wait();
    unlock.close(box);
    wait_echo(false);
    send(pass);
    check(fs::create_directory(dir/L"保存 目录"),"export folder");
    auto destination = dir/L"保存 目录"/L"恢复 文件.txt";
    send(L"3"); send(L"1");
    save.wait();
    check(save.filename()==source.filename().native(),"suggested original filename");
    auto previousCancel = contents().rfind(L"已取消");
    save.close();
    until(L"已取消",previousCancel+1);
    check(fs::is_empty(destination.parent_path()),"cancelled export");
    auto existing = destination.parent_path()/L"已存在.txt";
    std::ofstream(existing)<<"original";
    send(L"3"); send(L"1");
    save.wait();
    save.close(existing);
    until(L"目标已存在，不会覆盖");
    std::string original;
    std::ifstream(existing) >> original;
    check(original=="original" && fs::file_size(existing)==8,"existing target modified");
    send(L"3"); send(L"1");
    save.wait();
    save.close(destination);
    until(L"导出成功");
    auto text = contents();
    check(text.find(pass.substr(1,32))==text.npos && text.find(L"序号无效")!=text.npos &&
        text.find(L"菜单选项无效")!=text.npos,"echo or invalid input");
    send(L"4"); send(L"1"); send(L"y");
    until(L"已删除");
    send(L"5"); send(L"1");
    create.wait();
    auto cancel = contents().rfind(L"已取消");
    create.close();
    until(L"已取消",cancel+1);
    send(L"2");
    unlock.wait();
    cancel = contents().rfind(L"已取消");
    unlock.close();
    until(L"已取消",cancel+1);
    send(L"0");
    check(WaitForSingleObject(child.proc.hProcess,5000)==WAIT_OBJECT_0,"exit");
    std::string restored;
    std::ifstream(destination) >> restored;
    check(fs::is_empty(box/"objects") && fs::file_size(destination)==4 &&
          restored=="menu" && fs::file_size(source)==4,"menu result");
    std::cout<<"PASS: folder selection, console echo, quoted names, open/save dialogs, cancel, no overwrite, lock, retry, export and delete\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr<<"Menu failure: "<<e.what()<<'\n';
    return 1;
}

