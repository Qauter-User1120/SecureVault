#pragma once
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <string>
#include <cmath>

namespace ui {
using std::wstring;
using namespace Gdiplus;
constexpr DWORD navy=0x102441, ink=0x142B48, muted=0x5A7088, teal=0x007B73,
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
        DrawTextW(dc,s.c_str(),-1,&r,align|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS);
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
        if (!radius) {g.FillRectangle(&b,p(x),p(y),p(w),p(h));return;}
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
    void brand() const {
        box(32,23,36,36,10,mint);
        icon(L"\uE72E",38,29,20,navy);
        text(L"SecureVault",79,18,230,46,23,white,true);
    }
    void artwork() const {
        {
            Graphics g(dc);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.ScaleTransform(float(scale),float(scale));
            LinearGradientBrush bg(Point(0,0),Point(350,600),color(0x0C1C39),color(0x104858));
            g.FillRectangle(&bg,0,0,350,600);
            Pen ring(Color(45,100,235,212),1.2f);
            for (int r : {120,144,168}) g.DrawEllipse(&ring,175-r,262-r,2*r,2*r);
            SolidBrush dot(color(mint));
            for (auto point : {Point(53,168),Point(290,105),Point(311,334),Point(46,382)}) {
                int x=point.X,y=point.Y;
                g.FillEllipse(&dot,x-3,y-3,6,6);
            }
        }
        brand();
        // 保险箱插画：箱体、铰链与带刻度的机械转盘。
        box(87,186,188,180,26,0x09243A);
        box(80,173,190,178,26,0x279E9C);
        box(80,166,190,178,26,0x81EADC);
        box(93,179,164,152,18,0x10465C);
        box(98,184,154,142,16,0x176173);
        for (int y : {205,278}) box(86,y,15,29,5,0xD5FFF9);
        {
            Graphics g(dc);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.ScaleTransform(float(scale),float(scale));
            g.TranslateTransform(175,255);
            SolidBrush face(color(navy)),knob(color(mint)),core(color(0x15827F));
            g.FillEllipse(&face,-54,-54,108,108);
            Pen tick(color(0xA6FFF0),2.0f);
            for(int i=0;i<32;++i) {
                g.DrawLine(&tick,0,-46,0,i%4? -41:-36);
                g.RotateTransform(11.25f);
            }
            g.FillEllipse(&knob,-30,-30,60,60);
            g.FillEllipse(&core,-20,-20,40,40);
            Pen notch(color(white),4.0f);
            g.DrawLine(&notch,7,-7,17,-17);
        }
        text(L"你的私人文件保险箱",12,430,326,45,25,white,true,DT_CENTER);
        text(L"文件名与内容一同加密",12,479,326,32,15,0xAFDAD9,false,DT_CENTER);
        text(L"本地存储    ·    离线可用",10,544,330,28,13,mint,false,DT_CENTER);
    }
};
}
