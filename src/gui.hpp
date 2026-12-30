#pragma once
#include <windows.h>

// 固定控件编号供窗口消息路由和界面回归测试使用。
namespace ui {
enum Control {
    OpenTab=101, NewTab, Browse, Name, Password, Repeat, Submit,
    Import, Export, Remove, Lock, Refresh, Files, Search, Status, Tools, Paths, Sort, Category, Cancel, Meter, Images, Documents, Media, Archives, Other, Verify, Backup, Theme, Rename
};
int run(HINSTANCE instance, LPCWSTR settings=nullptr);
}
