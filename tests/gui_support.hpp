#pragma once
#include "window_driver.hpp"
#include "../src/gui.hpp"
#include <fstream>
#include <objidl.h>
#include <gdiplus.h>
using namespace ui;
using namespace sv::detail;
namespace {
template<class Test> void wait_for(Test test,const char* msg) {
    for (int i=0;i<300;++i) {
        if(test()) return;
        Sleep(40);
    }
    throw std::runtime_error(msg);
}
HWND find_window(DWORD pid,const wchar_t* title) {
    Dialog d{pid,title};
    wait_for([&]{EnumWindows(Dialog::find,reinterpret_cast<LPARAM>(&d));return d.window!=nullptr;},"window timeout");
    return d.window;
}
// 仅截取本测试创建的应用窗口。调用点均无密码输入。
void capture(HWND window,const fs::path& file) {
    Sleep(180);
    RECT r{};
    GetClientRect(window,&r);
    HDC dc=GetDC(window);
    HDC memory=CreateCompatibleDC(dc);
    auto bmp=CreateCompatibleBitmap(dc,r.right,r.bottom);
    auto prev=SelectObject(memory,bmp);
    PrintWindow(window,memory,PW_CLIENTONLY|2);
    SelectObject(memory,prev);
    CLSID png{0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0,0,0xf8,0x1e,0xf3,0x2e}};
    Gdiplus::Bitmap(bmp,nullptr).Save(file.c_str(),&png);
    DeleteObject(bmp);
    DeleteDC(memory);
    ReleaseDC(window,dc);
}
}
