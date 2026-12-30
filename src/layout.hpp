#pragma once
#include <windows.h>
#include <algorithm>
#include <cmath>

namespace ui {
constexpr int W=1040,H=680;
constexpr DWORD mainStyle=WS_OVERLAPPED|WS_SYSMENU|WS_CAPTION|WS_MINIMIZEBOX|WS_CLIPCHILDREN;
struct Display {
    RECT work;
    UINT dpi;
    double factor() const {return dpi/96.0;}
};
inline Display display_at(HMONITOR monitor,UINT dpi) {
    MONITORINFO info{};
    info.cbSize=sizeof(info);
    if(!GetMonitorInfoW(monitor,&info))
        SystemParametersInfoW(SPI_GETWORKAREA,0,&info.rcWork,0);
    return {info.rcWork,dpi?dpi:96};
}
struct Layout {
    double scale;
    int width,height;
};
// 使用标题栏和边框的实际尺寸，给任务栏和工作区边缘留出空间。
inline Layout fit(Display screen,double width,double height,DWORD style,DWORD ex=0) {
    RECT border{};
    if(!AdjustWindowRectExForDpi(&border,style,FALSE,ex,screen.dpi))
        AdjustWindowRectEx(&border,style,FALSE,ex);
    int bx=border.right-border.left,by=border.bottom-border.top;
    auto& r=screen.work;
    double scale=std::min({screen.factor(),std::max(1L,r.right-r.left-bx-16)/width,
                           std::max(1L,r.bottom-r.top-by-16)/height});
    return {scale,int(std::lround(width*scale))+bx,int(std::lround(height*scale))+by};
}
inline POINT centered(Display screen,Layout size) {
    return {screen.work.left+(screen.work.right-screen.work.left-size.width)/2,
            screen.work.top+(screen.work.bottom-screen.work.top-size.height)/2};
}
}
