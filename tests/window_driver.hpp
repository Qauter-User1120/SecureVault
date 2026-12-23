#pragma once
#include "../src/internal.hpp"
#include <iostream>
namespace {
using namespace sv;
void check(bool ok, const char* why) {
    if (!ok) throw std::runtime_error(why);
}
struct Child {
    PROCESS_INFORMATION proc{};
    ~Child() {
        if (proc.hProcess) {
            if (WaitForSingleObject(proc.hProcess,500)!=WAIT_OBJECT_0)
                TerminateProcess(proc.hProcess,1);
            CloseHandle(proc.hProcess);
            CloseHandle(proc.hThread);
        }
    }
};
// 只操作当前测试子进程中标题匹配的窗口。系统文件夹选择器需要交互桌面。
struct Dialog {
    DWORD pid;

    const wchar_t* title;

    HWND window = nullptr;
    HWND edit = nullptr;
    static BOOL CALLBACK find(HWND w, LPARAM data) {
        auto& d = *reinterpret_cast<Dialog*>(data);
        DWORD process = 0;
        GetWindowThreadProcessId(w,&process);
        if (process!=d.pid || !IsWindowVisible(w)) return TRUE;

        wchar_t title[128]{};
        GetWindowTextW(w,title,128);
        if (wcscmp(title,d.title)!=0) return TRUE;
        d.window = w;
        return FALSE;
    }
    static BOOL CALLBACK find_edit(HWND w, LPARAM data) {
        wchar_t cls[64]{}, parent[64]{};
        GetClassNameW(w,cls,64);
        GetClassNameW(GetParent(w),parent,64);
        // 文件夹窗口使用独立的 edt1 编辑框，文件窗口使用组合框中的编辑框。
        bool folderEdit = !wcscmp(parent,L"#32770") && GetDlgCtrlID(w)==0x480;
        if (wcscmp(cls,L"Edit") || (!folderEdit && wcscmp(parent,L"ComboBox")) || !IsWindowVisible(w))
            return TRUE;
        reinterpret_cast<Dialog*>(data)->edit = w;
        return FALSE;
    }
    void wait() {
        static int step = 0;
        std::cerr << "Dialog " << ++step << '\n';
        window = edit = nullptr;
        for (int i=0; i<300; ++i) {

            EnumWindows(find,reinterpret_cast<LPARAM>(this));
            if (window) EnumChildWindows(window,find_edit,reinterpret_cast<LPARAM>(this));
            if (window && edit && GetDlgItem(window,IDOK)) return;
            Sleep(40);
        }
        throw std::runtime_error(window ? "filename edit missing" : "file dialog missing");
    }
    std::wstring filename() const {
        wchar_t buf[1024]{};
        SendMessageW(edit,WM_GETTEXT,1024,reinterpret_cast<LPARAM>(buf));
        return buf;
    }
    void close(const fs::path& file = {}) const {
        if (!file.empty()) {
            SendMessageW(edit,WM_SETTEXT,0,reinterpret_cast<LPARAM>(file.c_str()));
            check(filename()==file.native(),"dialog path input");
        }
        auto button = GetDlgItem(window,file.empty() ? IDCANCEL : IDOK);
        check(button && PostMessageW(button,BM_CLICK,0,0),"dialog button");
        for (int i=0; i<250 && IsWindow(window); ++i) Sleep(20);
        check(!IsWindow(window),"dialog did not close");
    }
};
}

