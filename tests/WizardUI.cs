using System;
using System.Text;
using System.Collections.Generic;
using System.Runtime.InteropServices;
public static class WizardUI {
    public delegate bool EnumProc(IntPtr w,IntPtr p);
    [DllImport("user32")] static extern bool EnumWindows(EnumProc f,IntPtr p);
    [DllImport("user32")] static extern bool EnumChildWindows(IntPtr h,EnumProc f,IntPtr p);
    [DllImport("user32")] static extern bool IsWindowVisible(IntPtr w);
    [DllImport("user32")] public static extern bool IsWindowEnabled(IntPtr w);
    [DllImport("user32")] public static extern uint GetWindowThreadProcessId(IntPtr h,out uint pid);
    [DllImport("user32",CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr h,StringBuilder b,int n);
    [DllImport("user32",CharSet=CharSet.Unicode)] static extern IntPtr SendMessageTimeout(IntPtr h,int m,IntPtr wp,StringBuilder buf,int flags,int ms,out IntPtr result);
    [DllImport("user32")] public static extern bool PostMessage(IntPtr h,int m,int wp,int lp);
    [DllImport("user32")] public static extern bool PrintWindow(IntPtr h,IntPtr dc,int flags);
    [DllImport("user32")] public static extern bool GetWindowRect(IntPtr h,out Box r);
    [DllImport("user32")] public static extern uint GetDpiForWindow(IntPtr h);
    [DllImport("user32")] public static extern IntPtr SetThreadDpiAwarenessContext(IntPtr ctx);
    public struct Box { public int Left,Top,Right,Bottom; }
    [DllImport("user32",CharSet=CharSet.Unicode)] public static extern IntPtr SendMessage(IntPtr h,int m,IntPtr wp,string s);
    public static string Class(IntPtr h) {var b=new StringBuilder(128);GetClassName(h,b,128);return b.ToString();}
    public static string Text(IntPtr h) {var b=new StringBuilder(4096);IntPtr v;SendMessageTimeout(h,13,(IntPtr)b.Capacity,b,2,500,out v);return b.ToString();}
    [DllImport("user32")] static extern bool ShowWindowAsync(IntPtr w,int cmd);
    public static IntPtr CustomForm(uint proc) {
        IntPtr root=IntPtr.Zero;
        EnumWindows((w,p)=>{uint id;GetWindowThreadProcessId(w,out id);
            if(id==proc && Class(w).StartsWith("WindowsForms10.Window") && Text(w).Contains("自定义安装")){
                if(!IsWindowVisible(w)) ShowWindowAsync(w,4);
                else root=w;
            }
            return true;},IntPtr.Zero);
        return root;
    }
    public static IntPtr Find(uint proc,string cls) {
        IntPtr root=IntPtr.Zero;
        EnumWindows((w,p)=>{uint id;GetWindowThreadProcessId(w,out id);
            if(id==proc && IsWindowVisible(w) && Class(w)==cls) root=w;return true;},IntPtr.Zero);
        return root;
    }
    public static IntPtr[] Children(IntPtr root) {
        var a=new List<IntPtr>();
        EnumChildWindows(root,(w,p)=>{if(IsWindowVisible(w)) a.Add(w);return true;},IntPtr.Zero);
        return a.ToArray();
    }
}
