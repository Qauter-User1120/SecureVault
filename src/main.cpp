#include "gui.hpp"
#include <objidl.h>
#include <gdiplus.h>
#include <commctrl.h>
#include <exception>
#pragma comment(linker,"/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

// Windows 子系统入口，正式程序不创建控制台。
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR,int) {
    SetProcessDPIAware();
    INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_STANDARD_CLASSES|ICC_PROGRESS_CLASS};
    InitCommonControlsEx(&controls);
    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token{};
    if (Gdiplus::GdiplusStartup(&token,&input,nullptr)!=Gdiplus::Ok) {
        MessageBoxW(nullptr,L"图形组件启动失败。",L"SecureVault",MB_ICONERROR);
        return 1;
    }
    int result=1;
    try { result=ui::run(instance); }
    catch (const std::exception&) {
        MessageBoxW(nullptr,L"启动失败，请检查运行库与可用内存。",L"SecureVault",MB_ICONERROR);
    }
    Gdiplus::GdiplusShutdown(token);
    return result;
}
