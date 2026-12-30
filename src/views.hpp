// Window 的视图。位置均以 96 DPI 逻辑像素表示。
    static constexpr const wchar_t* kinds[6]={L"全部文件",L"图片",L"文档",L"影音",L"压缩包",L"其他"};
    static constexpr const wchar_t* symbols[6]={L"\uE8B7",L"\uEB9F",L"\uE8A5",L"\uE714",L"\uF012",L"\uE7C3"};
    void field(Canvas c,LPCWSTR title,int y,int width,int id,LPCWSTR glyph) {
        c.text(title,512,y-28,430,24,14,ink,true);
        c.box(511,y,width,48,10,white,GetFocus()==ctl(id)?teal:line);
        if(id==Browse)c.folder(524,y+16,21);else c.icon(glyph,524,y+13,17,muted);
    }
    void welcome(Canvas c) {
        c.artwork();
        c.box(508,75,442,48,12,dark?paper:0xE6ECF3);
        c.text(creating?L"创建你的保险箱":L"欢迎回来",511,creating?131:168,436,43,28,ink,true);
        if(!creating) c.text(L"选择保险箱所在的文件夹，输入主密码。",512,213,438,26,15,muted);
        int y=creating?207:279;
        field(c,creating?L"存放位置":L"保险箱文件夹",y,312,Browse,L"\uE8B7");
        c.text(folder.empty()?L"尚未选择文件夹":folder.wstring(),551,y,255,48,14,
               folder.empty()?muted:ink,false,DT_PATH_ELLIPSIS);
        if(creating) {
            field(c,L"保险箱名称",292,436,Name,L"\uE70F");
            field(c,L"确认主密码",462,436,Repeat,L"\uE72E");
        }
        field(c,L"主密码",creating?377:384,436,Password,L"\uE72E");
        if (!failed && read_text(ctl(Status)).empty())
            c.text(creating?L"请妥善保存主密码，遗忘后无法恢复。":L"首次使用？选择上方的「新建保险箱」。",
                   509,creating?591:542,440,28,14,muted,false,DT_CENTER);
    }
    void library(Canvas c) {
        c.box(0,0,222,H,0,navy);
        c.brand(24,28);
        c.box(24,88,174,1,0,0x294159);
        c.text(L"文件分类",31,98,155,28,13,0x9FB8CD,true);
        c.box(24,423,174,1,0,0x294159);
        c.text(root.filename().wstring(),254,20,430,44,27,ink,true);
        c.text(number(entries.size())+L" 个文件    ·    "+readable(totalBytes),255,64,390,24,14,muted);
        c.box(690,38,98,32,15,subtle);
        c.icon(L"\uE785",702,44,15,teal);
        c.text(L"已解锁",727,38,56,32,13,teal,true);
        c.box(254,111,320,44,10,white,GetFocus()==ctl(Search)?teal:line);
        c.icon(L"\uE721",266,123,16,muted);
        c.box(254,176,754,444,14,white,line);
        int selected=int(SendMessageW(ctl(Files),LB_GETSELCOUNT,0,0));
        auto summary=selected>0?L"已选择 "+number(selected)+L" 项":
            wstring(kinds[category])+L"   "+number(visible.size());
        c.text(summary,275,184,220,44,17,selected>0?teal:ink,true);
        if (!visible.empty()) c.text(L"双击查看详情",506,184,160,44,13,muted,false,DT_RIGHT);
        c.box(255,236,752,39,0,paper);
        c.text(L"文件名",278,236,255,39,13,muted,true);
        c.text(L"所在目录",607,236,174,39,13,muted,true);
        c.text(L"大小",838,236,128,39,13,muted,true,DT_RIGHT);
        if(visible.empty()) {
            bool empty=entries.empty() && !category && directory.empty() && !GetWindowTextLengthW(ctl(Search));
            c.box(591,345,80,80,24,subtle);
            if(empty)c.folder(608,365,46);
            else c.icon(L"\uE721",611,365,36,teal);
            c.text(empty?L"这里还没有文件":L"没有匹配的文件",266,443,730,36,20,ink,true,DT_CENTER);
            c.text(empty?L"拖入文件或点击「导入文件」，原件会保留在原处。":
                   L"试试其他关键词，或切换目录和文件分类。",266,486,730,28,14,muted,false,DT_CENTER);
        }
        c.icon(failed?L"\uE7BA":busy?L"\uE895":L"\uE946",253,636,15,failed?danger:muted);
        if (busy && canStop) c.text(number(percent.load())+L"%",852,627,64,38,14,teal,true,DT_CENTER);
    }
    void paint(Canvas c) {
        c.box(0,0,W,H,0,surface);
        if(unlocked) library(c); else welcome(c);
    }
    void draw_row(Canvas c,const DRAWITEMSTRUCT& d,int w,int h) {
        if (d.itemID>=visible.size()) return;
        auto& e=entries[visible[d.itemID]];
        int y=int(std::lround(d.rcItem.top/scale));
        auto name=wide(e.name_utf8);
        int type=category_of(name);
        bool selected=d.itemState&ODS_SELECTED;
        constexpr DWORD fg[]={0,0x9956D7,0x397CDE,0xDC5974,0xCA7C17,0x54728D};
        constexpr DWORD bg[]={0,0xF3EBFF,0xE9F2FF,0xFFECF0,0xFFF2D9,0xECF1F6};
        c.box(0,y,w,h,0,selected?subtle:white);
        if(selected)c.box(0,y+4,3,h-8,0,teal);
        c.box(21,y+10,36,36,10,selected?teal:bg[type]);
        c.icon(selected?L"\uE73E":symbols[type],28,y+17,18,selected?(dark?navy:0xFFFFFF):fg[type]);
        // 截断长文件名时为扩展名留出位置。双击仍可查看完整名称。
        auto suffix=fs::path(name).extension().wstring();
        auto rowFont=font(15,scale,true);
        auto old=SelectObject(c.dc,rowFont);
        SIZE full{},tail{};
        GetTextExtentPoint32W(c.dc,name.c_str(),int(name.size()),&full);
        GetTextExtentPoint32W(c.dc,suffix.c_str(),int(suffix.size()),&tail);
        SelectObject(c.dc,old);
        DeleteObject(rowFont);
        if(full.cx>p(268) && tail.cx>0 && tail.cx<p(90)) {
            int split=268-int(std::ceil(tail.cx/scale))-2;
            c.text(name.substr(0,name.size()-suffix.size()),70,y,split,h,15,ink,true);
            c.text(suffix,70+split,y,268-split,h,15,ink,true);
        } else c.text(name,70,y,268,h,15,ink,true);
        c.text(e.folder.empty()?L"根目录":wide(e.folder),352,y,204,h,14,muted,false,DT_PATH_ELLIPSIS);
        int edge=std::min(711,w-12);
        c.text(readable(e.size),571,y,edge-571,h,14,ink,false,DT_RIGHT);
        c.box(19,y+h-1,w-40,1,0,paper);
        if (d.itemState&ODS_FOCUS) {
            c.box(6,y+1,w-12,1,0,teal);
            c.box(6,y+h-2,w-12,1,0,teal);
        }
    }
    void draw(DRAWITEMSTRUCT& d) {
        Canvas c{d.hDC,scale};
        int w=int(std::lround((d.rcItem.right-d.rcItem.left)/scale));
        int h=int(std::lround((d.rcItem.bottom-d.rcItem.top)/scale));
        int id=d.CtlID;
        if (id==Files) {draw_row(c,d,w,h);return;}
        bool tab=id==OpenTab || id==NewTab;
        bool nav=id==Category || (id>=Images && id<=Other);
        bool side=nav || id==Lock || id==Tools || id==Verify || id==Backup;
        int index=id==Category?0:id-Images+1;
        bool active=(tab && (creating==(id==NewTab))) || (nav && category==index);
        bool primary=id==Submit || id==Import;
        bool disabled=d.itemState&ODS_DISABLED;
        bool hover=GetPropW(d.hwndItem,L"hover")!=nullptr;
        bool down=d.itemState&ODS_SELECTED;
        bool table=id==Remove || id==Export || id==Rename;
        DWORD base=side?navy:tab?(dark?paper:0xE6ECF3):table?white:surface;
        DWORD bg=side?(active?0x185057:id==Lock?0x213C54:navy):primary?0x007B72:tab&&!active?base:white;
        DWORD fg=side?(active?mint:0xE0EAF4):primary?0xFFFFFF:id==Remove?danger:tab&&!active?muted:active||id==Browse?teal:ink;
        DWORD border=primary||side||(tab&&!active)?0:line;
        if(hover || down) {
            bg=side?(down?0x1B4955:0x25445A):primary?(down?0x00534F:0x006B65):
               id==Remove?(dark?0x522B3A:0xFFF1F2):subtle;
        }
        if(disabled) {
            fg=side?0x8398AC:dark?0x8092AA:0x8494A7;
            bg=side?navy:paper;
        }
        if(d.itemState&ODS_FOCUS) border=side||primary?mint:teal;
        c.box(0,0,w,h,0,base);
        c.box(0,0,w,h,10,bg,border);
        auto label=read_text(d.hwndItem);
        if (id==Theme) {c.icon(dark?L"\uE706":L"\uE708",11,11,18,ink);return;}
        LPCWSTR glyph=nav?symbols[index]:id==Verify?L"\uEA18":id==Backup?L"\uE896":id==Tools?L"\uE713":
            id==Lock?L"\uE72E":id==Import?L"\uE710":id==Export?L"\uE896":id==Remove?L"\uE74D":
            id==Refresh?L"\uE72C":id==Rename?L"\uE70F":id==Paths?L"\uE8B7":id==Submit?L"\uE785":nullptr;
        if (side) {
            if(id==Category) c.folder(13,14,21);
            else c.icon(glyph,13,(h-21)/2,17,fg);
            c.text(id==Category?kinds[0]:label,47,0,116,h,15,fg,active);
            if(nav)c.text(number(totals[index]),134,0,40,h,13,active?mint:0xA4BECF,false,DT_RIGHT);
            if(id==Tools)c.icon(L"\uE76C",154,12,13,fg);
        } else if (id==Paths || id==Sort) {
            if(glyph)c.folder(12,15,20);
            c.text(label,glyph?40:17,0,w-(glyph?72:47),h,14,fg,false,DT_PATH_ELLIPSIS);
            c.icon(L"\uE70D",w-28,14,12,muted);
        } else {
            int size=primary?16:14;
            if(glyph)c.icon(glyph,(w-int(label.size())*size-28)/2,(h-20)/2,16,fg);
            c.text(label,glyph?24:0,0,w-(glyph?24:0),h,size,fg,primary||active,DT_CENTER);
        }
    }
