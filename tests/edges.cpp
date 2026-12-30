#include "../src/internal.hpp"
#include <fstream>
#include <iostream>
using namespace sv;
using namespace sv::detail;

void check(bool ok) {
    if (!ok) throw std::runtime_error("edge check failed");
}
template<class F> void rejects(Errc c, F action) {
    try { action(); }
    catch (const Error& e) {
        if (e.code()==c) return;
        throw;
    }
    throw std::runtime_error("expected rejection");
}
int wmain(int argc,wchar_t** argv) try {
    Vault v;
    if (argc==2 && std::wstring(argv[1])==L"--interrupt") {
        output("unfinished.bin",[](Handle& out){
            Byte b=42;
            out.write(&b,1);
            out.flush();
            // 直接结束测试子进程，跳过正常的异常清理和析构。
            ExitProcess(73);
        });
        return 2;
    }
    auto exe=fs::absolute(argv[0]);
    Id random;
    randombytes_buf(random.data(),random.size());
    auto root = fs::absolute("edges-"+hex(random.data()));
    check(fs::create_directory(root));
    fs::current_path(root);
    check(fs::create_directory("interrupted"));
    STARTUPINFOW startup{};
    startup.cb=sizeof(startup);
    PROCESS_INFORMATION child{};
    std::wstring args=L"sv_edges --interrupt";
    check(CreateProcessW(exe.c_str(),args.data(),nullptr,nullptr,FALSE,0,nullptr,
                         L"interrupted",&startup,&child)!=0);
    CloseHandle(child.hThread);
    DWORD code=0;
    check(WaitForSingleObject(child.hProcess,10000)==WAIT_OBJECT_0);
    check(GetExitCodeProcess(child.hProcess,&code)!=0 && code==73);
    CloseHandle(child.hProcess);
    if (!fs::is_empty("interrupted")) throw std::runtime_error("interrupted output left temporary data");
    std::cout<<"PASS: abrupt exit during output left no file\n";
    randombytes_buf(random.data(),random.size());
    auto pass = hex(random.data());
    rejects(Errc::invalid_input,[&]{v.create("empty","");});
    check(!fs::exists("empty"));
    v.create("box",pass);
    Vault second;
    rejects(Errc::conflict,[&]{second.create("box",pass);});
    check(fs::create_directory("out"));
    std::ofstream("a.txt")<<"original";
    std::ofstream("out/A.TXT")<<"other";
    auto entry = v.import_file("a.txt");
    rejects(Errc::conflict,[&]{v.import_file("out/A.TXT");});
    for (auto bad : {"NUL.txt","com1","a:ads","out/../a","box/objects/plain","out/aux .txt","out/trailing.","out/trailing "})
        rejects(Errc::invalid_input,[&]{v.export_file(entry.id,bad);});
    rejects(Errc::invalid_input,[&]{v.erase("../a",true);});
    check(v.list().size()==1);
    // 用目录联接指向独立测试目录，禁止经过联接访问。
    check(fs::create_directory("link-target"));
    check(std::system("mklink /J link link-target >nul")==0);
    rejects(Errc::invalid_input,[&]{v.export_file(entry.id,"link/plain");});
    check(fs::is_empty("link-target"));
    std::cout<<"PASS: case, device, ADS, traversal, junction, ID\n";

    Info data{};
    encode(data,entry);
    put(data.data()+8,1015,2);
    rejects(Errc::damaged,[&]{decode(data,entry.id);});
    encode(data,entry);
    data.back()=1;
    rejects(Errc::damaged,[&]{decode(data,entry.id);});
    encode(data,entry);
    data[10]=255;
    rejects(Errc::damaged,[&]{decode(data,entry.id);});
    std::cout<<"PASS: malformed name length, padding and UTF-8\n";

    check(fs::create_directory("stage"));
    const Byte b=42;
    // 在真实临时文件写入后注入错误，再模拟另一个写入者抢先创建目标。
    rejects(Errc::io,[&]{
        output("stage/new",[&](Handle& file){
            file.write(&b,1);
            check(file.size()==1);
            // 将同一临时文件的句柄降为只读，下一次 WriteFile 必须失败。
            HANDLE limited;
            check(DuplicateHandle(GetCurrentProcess(),file.h,GetCurrentProcess(),&limited,
                GENERIC_READ,FALSE,0)!=0);
            file.close();
            file.h=limited;
            file.write(&b,1);
        });
    });
    check(fs::is_empty("stage"));
    rejects(Errc::conflict,[&]{
        output("stage/new",[&](Handle& file){
            file.write(&b,1);
            std::ofstream("stage/new")<<"winner";
        });
    });
    std::string winner;
    std::ifstream("stage/new")>>winner;
    check(winner=="winner" && std::distance(fs::directory_iterator("stage"),fs::directory_iterator{})==1);
    std::cout<<"PASS: injected partial write and real publish conflict\n";
    // 只读目标也不能被替换。
    check(SetFileAttributesW(L"stage/new",FILE_ATTRIBUTE_READONLY)!=0);
    rejects(Errc::conflict,[&]{v.export_file(entry.id,"stage/new");});
    check(SetFileAttributesW(L"stage/new",FILE_ATTRIBUTE_NORMAL)!=0);
    v.lock();
    fs::copy("box","copy",fs::copy_options::recursive);
    auto obj = fs::path("copy/objects")/(entry.id+".svf");
    std::fstream f(obj,std::ios::binary|std::ios::in|std::ios::out);
    f.seekg(-1,std::ios::end);
    auto byte=f.get();
    f.seekp(-1,std::ios::end);
    f.put(static_cast<char>(byte^1));
    f.close();
    check(f.good());
    v.unlock("copy",pass);
    check(v.list().size()==1);
    check(fs::create_directory("result"));
    rejects(Errc::damaged,[&]{v.export_file(entry.id,"result/plain");});
    check(fs::is_empty("result"));
    std::cout<<"PASS: final authentication after plaintext writes\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
