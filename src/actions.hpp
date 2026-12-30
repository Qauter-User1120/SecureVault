// Window 的菜单与批量操作。所有文件操作沿用同一个串行工作线程。
    void show_issues() {
        wstring report;
        for (auto& s:issues) {
            if (report.size()>1500) { report+=L"\n…";break; }
            report+=wide(s)+L"\n";
        }
        Notice{L"最近一次检查",report.empty()?L"未发现异常":L"以下项目需要检查",
               report.empty()?L"可运行完整性检查，逐个验证文件内容。":report,false}.show(win);
    }
    void import_batch(std::vector<fs::path> paths) {
        if (paths.empty()) return;
        const auto count=paths.size();
        start(L"正在加密并导入…",L"已导入 "+number(count)+L" 个文件",true,
            [this,paths=std::move(paths),where=directory]{
                vault.import_many(paths,where,completedCount);
            },true);
    }
    void choose_path(const std::string& path) {
        directory=path;
        SetWindowTextW(ctl(Paths),path.empty()?L"全部目录":wide(path).c_str());
        filter();
    }
    struct MenuItem {
        wstring label;
        int shortcut;
        bool selected;
        int slot;
        bool enabled;
    };
    std::vector<MenuItem> menuItems;
    bool draw_menu(DRAWITEMSTRUCT& d) {
        if (!d.itemData || d.itemData>menuItems.size()) return false;
        auto& item=menuItems[d.itemData-1];
        auto rect=d.rcItem;
        auto state=SaveDC(d.hDC);
        SetViewportOrgEx(d.hDC,rect.left,rect.top,nullptr);
        int w=int(std::lround((rect.right-rect.left)/scale));
        Canvas c{d.hDC,scale};
        bool focus=d.itemState&ODS_SELECTED, disabled=d.itemState&ODS_DISABLED;
        c.box(0,0,w,34,0,white);
        if(focus && !disabled)c.box(3,0,w-6,34,7,subtle);
        if(item.selected)c.icon(L"\uE73E",9,8,14,teal);
        c.text(item.label,34,0,w-77,34,14,disabled?muted:item.selected?teal:ink,item.selected);
        if(item.shortcut<26)c.text(wstring(1,wchar_t(L'A'+item.shortcut)),w-34,0,24,34,12,muted,false,DT_CENTER);
        RestoreDC(d.hDC,state);
        return true;
    }
    LRESULT menu_key(WPARAM wp,HMENU menuHandle) {
        wchar_t key=LOWORD(wp);
        if(key>=L'a' && key<=L'z') key-=32;
        if(menuHandle && inMenu)
            for(auto& item:menuItems) {
                if(item.enabled && item.shortcut<26 && key==L'A'+item.shortcut)
                    return MAKELRESULT(item.slot,MNC_EXECUTE);
            }
        return MAKELRESULT(0,MNC_IGNORE);
    }
    void menu(int id,int direct=0) {
        HMENU m=CreatePopupMenu();
        if (!m) return;
        menuItems.clear();
        MENUINFO info{};
        info.cbSize=sizeof(info);
        info.fMask=MIM_BACKGROUND;
        info.hbrBack=background;
        SetMenuInfo(m,&info);
        int shortcut=0;
        auto item=[&](UINT code,const wstring& label,bool checked=false,bool allowed=true){
            auto pos=GetMenuItemCount(m);
            menuItems.push_back({label,shortcut++,checked,pos,allowed});
            wstring name;
            for(auto ch:label) {if(ch==L'&') name+=ch; name+=ch;}
            if(shortcut<=26) name+=wstring(L"  (&")+wchar_t(L'A'+shortcut-1)+L")";
            MENUITEMINFOW entry{};
            entry.cbSize=sizeof(entry);
            entry.fMask=MIIM_ID|MIIM_DATA|MIIM_FTYPE|MIIM_STATE|MIIM_STRING;
            entry.fType=MFT_OWNERDRAW;
            entry.fState=allowed?MFS_ENABLED:MFS_DISABLED;
            entry.dwTypeData=name.data();
            entry.wID=code;
            entry.dwItemData=menuItems.size();
            InsertMenuItemW(m,pos,TRUE,&entry);
        };
        auto divider=[&]{AppendMenuW(m,MF_SEPARATOR,0,nullptr);};
        std::set<std::string> dirs;
        auto chosen=selection();
        const wchar_t* sorts[]={L"名称 ↑",L"名称 ↓",L"大小 ↑",L"大小 ↓"};

        if (id==Sort) for(int i=0;i<4;++i) item(10+i,sorts[i],order==i);

        if (id==Paths) {
            item(30,L"全部目录（导入至根目录）",directory.empty());
            item(31,L"新建或进入目录…");
            divider();
            for(auto& e:entries) {
                auto path=e.folder;
                while (!path.empty()) {
                    dirs.insert(path);
                    auto pos=path.rfind('/');
                    if(pos==path.npos) break;
                    path.resize(pos);
                }
            }
            UINT n=100;
            for(auto& path:dirs) item(n++,wide(path),path==directory);
        }
        if (id==Tools && !direct) {
            item(1,L"重命名或移动…      F2",false,chosen.size()==1);
            item(2,L"完整性检查");
            item(3,L"查看异常详情");
            divider();
            item(4,L"创建加密备份…");
            item(5,L"从当前备份恢复到新目录…");
            item(6,L"修改主密码…");
            divider();
            item(7,L"深色模式",dark);
            for (DWORD i:{0,1,5,10,30})
                item(40+i,i?L"闲置 "+number(i)+L" 分钟后锁定":L"关闭自动锁定",idle==i);
        }
        RECT r{};
        GetWindowRect(ctl(id),&r);
        inMenu=true;
        auto command=direct?direct:TrackPopupMenu(m,TPM_RETURNCMD|(id==Tools?TPM_BOTTOMALIGN:0),id==Tools?r.right:r.left,r.bottom,0,win,nullptr);
        inMenu=false;
        DestroyMenu(m);
        menuItems.clear();
        activity();
        if(!command) return;
        if(command>=100) {
            choose_path(*std::next(dirs.begin(),command-100));
        } else if(command>=40) {
            save_pref(L"Idle",command-40);
            idle=command-40;
            status(L"已保存自动锁定设置。");
        } else if(command==30) choose_path({});
        else if(command==31) {
            Prompt p{L"输入目录，如 资料/项目（导入文件后保留）",directory.empty()?L"":wide(directory)+L"/"};
            if (p.ask(win)) {
                auto path=fs::path(p.value).u8string();
                split_name(path+"/file",Errc::invalid_input);
                choose_path(path);
                status(L"导入到 "+p.value+L"  ·  空目录仅在本次选择期间保留。");
            }
        } else if(command>=10) {
            order=command-10;
            SetWindowTextW(ctl(Sort),sorts[order]);
            filter();
        } else if(command==7) {
            save_pref(L"Dark",!dark);
            dark=!dark;
            theme();
            status(dark?L"已切换到深色模式。":L"已切换到浅色模式。");
        } else if(command==6) {
            Prompt p;
            if(p.ask(win,true)) start(L"正在更新主密码…",L"已修改主密码并锁定，请使用新密码打开。",false,
                [this,p]{vault.change_password(p.current->view(),p.next->view());});
        } else if(command==4 || command==5) {
            auto parent=pick_directory(win,command==4?L"选择备份存放位置":L"将当前保险箱恢复到新位置");
            if (!parent) return;
            Prompt p{L"新保险箱目录名",root.filename().wstring()+(command==4?L"-备份":L"-恢复")};
            if (!p.ask(win)) return;
            safe_name(p.value,Errc::invalid_input);
            auto target=*parent/p.value;
            start(L"正在复制并验证密文…",L"已验证新副本，可锁定后打开 "+target.wstring(),false,
                  [this,target]{vault.backup(target);},true);
        } else if(command==3) show_issues();
        else if(command==2)
            start(L"正在逐文件验证正文…",L"所有现有对象均已通过完整性检查。",true,[]{},true,true);
        else if(command==1 && chosen.size()==1) {
            auto e=chosen.front();
            Prompt p{L"重命名或移动，如 资料/项目/笔记.txt",
                     wide(e.folder.empty()?e.name_utf8:e.folder+"/"+e.name_utf8)};
            if(p.ask(win)) {
                auto path=fs::path(p.value).u8string();
                split_name(path,Errc::invalid_input);
                start(L"正在验证并更新文件…",L"已更新名称或目录。",true,
                      [this,e,path]{vault.relocate(e.id,path);},true);
            }
        }
    }
    void drop(HDROP files) {
        struct Guard { HDROP h; ~Guard(){DragFinish(h);} } guard{files};
        if(!unlocked || busy || inMenu || !IsWindowEnabled(win)) return;
        std::vector<fs::path> paths;
        UINT count=DragQueryFileW(files,0xffffffff,nullptr,0);
        for(UINT i=0;i<count;++i) {
            auto n=DragQueryFileW(files,i,nullptr,0);
            wstring path(n+1,0);
            path.resize(DragQueryFileW(files,i,path.data(),n+1));
            paths.emplace_back(path);
        }
        import_batch(std::move(paths));
    }
