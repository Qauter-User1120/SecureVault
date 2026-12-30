#pragma once
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <string>
#include <cmath>

namespace ui {
using std::wstring;
using namespace Gdiplus;
inline DWORD surface=0xF3F6FA,subtle=0xE4F6F2,danger=0xBF3846;
inline DWORD navy=0x10263C, ink=0x142B48, muted=0x5A7088, teal=0x007B73,
                white=0xFFFFFF, mint=0x64EBD4, paper=0xF3F7FB, line=0xD9E3EC;
inline COLORREF rgb(DWORD c) { return RGB(c>>16,(c>>8)&255,c&255); }
inline Color color(DWORD c) { return Color(0xff000000u|c); }
inline int px(double n,double scale) { return int(std::lround(n*scale)); }
inline HFONT font(int size,double scale,bool bold=false,bool symbol=false) {
    return CreateFontW(-px(size,scale),0,0,0,bold?FW_BOLD:FW_NORMAL,0,0,0,DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,
        symbol?L"Segoe MDL2 Assets":L"Microsoft YaHei UI");
}

// 统一用逻辑像素排版。背景、图标通过 GDI+ 绘制，文本使用系统字体。
struct Canvas {
    HDC dc;
    double scale;
    int p(double n) const { return px(n,scale); }
    void text(const wstring& s,int x,int y,int w,int h,int size,DWORD c,
              bool bold=false,UINT align=DT_LEFT,bool symbol=false) const {
        auto f=font(size,scale,bold,symbol);
        auto old=SelectObject(dc,f);
        SetBkMode(dc,TRANSPARENT);
        SetTextColor(dc,rgb(c));
        RECT r{p(x),p(y),p(x+w),p(y+h)};
        DrawTextW(dc,s.c_str(),-1,&r,align|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX|((align&DT_PATH_ELLIPSIS)?0:DT_END_ELLIPSIS));
        SelectObject(dc,old);
        DeleteObject(f);
    }
    void icon(const wstring& s,int x,int y,int size,DWORD c) const {
        text(s,x,y,size+4,size+4,size,c,false,DT_CENTER,true);
    }
    void folder(int x,int y,int width) const {
        Graphics g(dc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.TranslateTransform(float(p(x)),float(p(y)));
        float ratio=float(width*scale/64);
        g.ScaleTransform(ratio,ratio);
        SolidBrush tab(color(0x158D88)),front(color(0x8CE6D7));
        Point back[]={{2,3},{25,3},{32,10},{59,10},{59,48},{2,48}};
        Point face[]={{2,48},{9,17},{64,17},{57,48}};
        g.FillPolygon(&tab,back,6);
        g.FillPolygon(&front,face,4);
    }
    void box(int x,int y,int w,int h,int radius,DWORD fill,DWORD edge=0) const {
        Graphics g(dc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        SolidBrush b(color(fill));
        if (!radius) {
            g.SetSmoothingMode(SmoothingModeNone);
            g.FillRectangle(&b,p(x),p(y),p(w),p(h));
            return;
        }
        GraphicsPath path;
        int d=p(radius*2), l=p(x)+1,t=p(y)+1,r=p(x+w)-d-1,a=p(y+h)-d-1;
        path.AddArc(l,t,d,d,180,90);
        path.AddArc(r,t,d,d,270,90);
        path.AddArc(r,a,d,d,0,90);
        path.AddArc(l,a,d,d,90,90);
        path.CloseFigure();
        g.FillPath(&b,&path);
        if (edge) {Pen pen(color(edge));g.DrawPath(&pen,&path);}
    }
    void brand(int x=24,int y=25) const {
        box(x,y,36,36,11,mint);
        icon(L"\uE72E",x+6,y+6,20,navy);
        text(L"SecureVault",x+46,y-3,144,42,21,0xFFFFFF,true);
    }
    void artwork() const {
        {
            Graphics g(dc);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.ScaleTransform(float(scale),float(scale));
            LinearGradientBrush bg(Point(-1,-1),Point(431,681),color(0x0B1D36),color(0x12475A));
            g.FillRectangle(&bg,0,0,430,680);
            g.SetClip(Rect(0,0,430,680));
            for(int i=0;i<65;++i) {
                SolidBrush glow(Color(4,35,202,183));
                g.FillEllipse(&glow,5+i*2,88+i*2,420-i*4,420-i*4);
            }
            Pen orbit(Color(52,141,232,223),1.0f);
            for(int r:{145,179,210})g.DrawEllipse(&orbit,215-r,295-r,2*r,2*r);
            Pen grid(Color(22,164,230,225),1);
            for(int i=-8;i<9;++i){
                g.DrawLine(&grid,i*60,432,i*60+400,600);
                g.DrawLine(&grid,i*60,432,i*60-400,600);
            }
            SolidBrush stars(color(0x93EBDB));
            for(auto pt:{Point(55,214),Point(334,165),Point(383,356),Point(84,389),Point(162,125),Point(305,432)}){
                g.FillEllipse(&stars,pt.X-3,pt.Y-3,6,6);
            }
            g.FillEllipse(&stars,312,99,4,4);
            for(int i=0;i<16;++i){
                SolidBrush shadow(Color(7,1,20,43));
                g.FillEllipse(&shadow,72+i*3,401+i,286-i*6,49-i*2);
            }
        }
        brand(34,32);
        // 箱体使用分层倒角、铰链和独立的机械刻度。
        for(int i=19;i>=0;--i)
            box(98+i,188-i,216,214,31,i>1?0x259F9F:0xC8FFF5);
        box(98,188,216,214,31,0x84E4D6,0xEAFFF8);
        box(110,200,192,190,22,0x083349);
        box(115,205,182,180,18,0x22677A,0x4FA8AE);
        box(123,213,166,164,14,0x174D65,0x36798A);
        for(int y:{228,337}) {
            box(102,y+3,22,32,6,0x0C485D);
            box(101,y,22,31,6,0xC2F4EA);
            box(104,y+4,16,4,1,0xF0FFFE);
        }
        {
            Graphics g(dc);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.ScaleTransform(float(scale),float(scale));
            g.TranslateTransform(206,295);
            SolidBrush back(color(0x09283E)),rim(color(0x92EFDB)),inner(color(0x143952));
            g.FillEllipse(&back,-62,-57,124,124);
            g.FillEllipse(&rim,-61,-61,122,122);
            g.FillEllipse(&inner,-57,-57,114,114);
            Pen tick(color(0xC4FFF2),2.0f);
            for(int i=0;i<40;++i) {
                g.DrawLine(&tick,0,-51,0,i%5?-46:-40);
                g.RotateTransform(9.0f);
            }
            g.FillEllipse(&back,-34,-30,68,68);
            LinearGradientBrush face(Point(-20,-30),Point(25,34),color(0xD4FFF1),color(0x41CCBE));
            g.FillEllipse(&face,-34,-34,68,68);
            g.FillEllipse(&inner,-23,-23,46,46);
            Pen notch(color(0xFFFFFF),4.0f);
            g.DrawLine(&notch,7,-7,20,-20);
            for(int x:{-68,68})for(int y:{-67,67})g.FillEllipse(&rim,x-3,y-3,6,6);
        }
        box(51,321,58,58,15,0x17475D,0x4C9399);
        icon(L"\uE8A5",64,334,27,0xB6FDF1);
        box(314,200,60,60,16,0x16435A,0x4D968F);
        icon(L"\uEA18",328,214,28,mint);
        text(L"文件留在本地，访问由你掌控",15,501,400,44,24,0xFFFFFF,true,DT_CENTER);
        text(L"文件名和内容都会加密保存",15,550,400,28,15,0xBCDBE0,false,DT_CENTER);
        icon(L"\uE72E",137,613,15,mint);
        text(L"离线可用   ·   本地存储",164,608,215,28,13,mint);
    }
};
}
