#include "sv/vault.hpp"
#include <fstream>
#include <iostream>
#include <chrono>
using namespace sv;
void expect(bool ok) { if (!ok) throw std::runtime_error("v2 assertion failed"); }
template<class F> void rejects(F f,Errc code) {
    try { f(); } catch(const Error& e) { if (e.code()==code) return; throw; }
    throw std::runtime_error("unexpected success");
}
int main() try {
    auto dir=fs::temp_directory_path()/("sv2-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    expect(fs::create_directory(dir));
    auto source=dir/"sample.bin";
    std::string bytes(131073,'x');
    std::ofstream(source,std::ios::binary)<<bytes;
    Vault v;
    auto box=dir/"vault";
    v.create(box,"synthetic-one");
    size_t completed=0;
    auto second=dir/"extra.txt";
    std::ofstream(second)<<"text";
    rejects([&]{v.import_many({source,source},"",completed);},Errc::conflict);
    expect(!completed && v.list().empty());
    v.import_many({source,second},"batch",completed);
    expect(completed==2);
    for (auto& item:v.list()) v.erase(item.id,true);
    auto a=v.import_file(source);
    auto b=v.import_into(source,u8"资料/项目");
    rejects([&]{v.relocate(a.id,"../invalid");},Errc::invalid_input);
    rejects([&]{v.relocate(b.id,"sample.bin");},Errc::conflict);
    v.progress=[](auto n,auto){if(n)throw Error(Errc::cancelled,"cancel");};
    rejects([&]{v.export_file(a.id,dir/"cancel");},Errc::cancelled);
    rejects([&]{v.relocate(a.id,"new");},Errc::cancelled);
    rejects([&]{v.import_into(source,"test");},Errc::cancelled);
    rejects([&]{v.backup(dir/"cancelled-backup");},Errc::cancelled);
    expect(!fs::exists(dir/"cancelled-backup"));
    for (auto& path:fs::directory_iterator(dir))
        if (path.path().extension()==".partial") expect(!fs::exists(path.path()/"vault.meta"));
    expect(!fs::exists(dir/"cancel") && v.list().size()==2);
    v.progress={};
    v.relocate(b.id,u8"资料/项目/新.bin");
    rejects([&]{v.change_password("wrong","synthetic-two");},Errc::auth_failed);
    v.change_password("synthetic-one","synthetic-two");
    expect(!v.is_unlocked());
    rejects([&]{v.unlock(box,"synthetic-one");},Errc::auth_failed);
    v.unlock(box,"synthetic-two");
    v.backup(dir/"snapshot");
    rejects([&]{v.backup(dir/"snapshot");},Errc::conflict);
    v.unlock(dir/"snapshot","synthetic-two");
    v.backup(dir/"restored");
    v.unlock(dir/"restored","synthetic-two");
    std::vector<std::string> issues;
    auto all=v.scan(issues,true);
    expect(issues.empty() && all.size()==2);
    auto& e=all[0].id==b.id?all[0]:all[1];
    expect(e.folder==u8"资料/项目" && e.name_utf8==u8"新.bin");
    v.export_file(b.id,dir/"out");
    std::string result;
    std::ifstream(dir/"out",std::ios::binary)>>result;
    expect(result==bytes);
    v.lock();
    auto damaged=dir/"restored"/"objects";
    // 先单独验证等长损坏，再加上中断残留。
    std::fstream f(damaged/(b.id+".svf"),std::ios::in|std::ios::out|std::ios::binary);
    f.seekg(-1,std::ios::end);
    auto byte=f.get();
    f.seekp(-1,std::ios::end);
    f.put(char(byte^1));
    f.close();
    v.unlock(dir/"restored","synthetic-two");
    rejects([&]{v.backup(dir/"bad-backup");},Errc::damaged);
    rejects([&]{v.relocate(b.id,"broken.bin");},Errc::damaged);
    expect(!fs::exists(dir/"bad-backup"));
    expect(v.scan(issues,true).size()==1 && issues.size()==1);
    std::ofstream(damaged/"unfinished.tmp")<<"test";
    expect(v.scan(issues,true).size()==1 && issues.size()==2);
    v.export_file(a.id,dir/"healthy");
    rejects([&]{v.export_file(b.id,dir/"broken");},Errc::damaged);
    expect(!fs::exists(dir/"broken"));
    std::cout<<"v2 passed\n";
} catch(const std::exception& e) {std::cerr<<e.what();return 1;}
