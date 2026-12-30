#include "internal.hpp"
#include <set>

namespace sv {
using namespace detail;

// 整个会话由一个 unique_ptr 管理。只有认证完成才把候选会话交给 Vault。
struct Vault::Impl {
    fs::path root, objects;
    Handle meta;
    Header header{};
    Key key;
    explicit Impl(const fs::path& path):root(checked(path)),objects(root/"objects") {}
    Impl(const fs::path& path, std::string_view pass):Impl(path) {
        require(!pass.empty(),Errc::invalid_input,"主密码不能为空");
    }
    Entry inspect(std::string id, const fs::path* target=nullptr, bool remove=false, const Progress& cb={}, bool verify=false) const {
        require(valid_id(id),Errc::invalid_input,"无效文件 ID");
        Handle file;
        file.open(objects/(id+".svf"),false,false,remove);
        Stream stream(file,header,key,id,false);
        Secret<Info> info;
        stream.frame(file,info.value.data(),info_plain,false);
        auto e = decode(info.value,id,stream.nested);
        require(wire_size(e.size)==file.size(),Errc::damaged,"对象长度损坏");
        if (verify) stream.body(file,file,e.size,false,cb,true);
        if (target) {
            output(*target,[&](Handle& out) {
                stream.body(file,out,e.size,false,cb);
                file.close();
            });
        }
        if (remove) {
            // 对已经验证过的同一个句柄标记删除，避免按路径再次选取对象。
            FILE_DISPOSITION_INFO disposition{TRUE};
            require(SetFileInformationByHandle(file.h,FileDispositionInfo,&disposition,
                sizeof disposition)!=0,Errc::io,"删除失败，请检查权限");
            file.close();
        }
        return e;
    }
};

Vault::Vault() {
    require(sodium_init()>=0,Errc::crypto,"libsodium 初始化失败");
}
Vault::~Vault() noexcept = default;
void Vault::lock() noexcept { impl_.reset(); }
bool Vault::is_unlocked() const noexcept { return !!impl_; }

void Vault::create(const fs::path& path, std::string_view pass) {
    lock();
    auto s = std::make_unique<Impl>(path,pass);
    auto meta = s->root/"vault.meta";
    envelope(s->header,s->key,pass,true);
    mkdir_new(s->root);
    bool made = false;
    try {
        mkdir_new(s->objects);
        made = true;
        s->meta.open(meta,true,true);
        s->meta.write(s->header.data(),meta_bytes);
        s->meta.flush();
    } catch (...) {
        if (s->meta.h!=INVALID_HANDLE_VALUE) {
            s->meta.close();
            cleanup(meta,false);
        }
        if (made) cleanup(s->objects,true);
        cleanup(s->root,true);
        throw;
    }
    impl_ = std::move(s);
}
void Vault::unlock(const fs::path& path, std::string_view pass) {
    lock();
    auto s = std::make_unique<Impl>(path,pass);
    s->meta.open(s->root/"vault.meta",false,true);
    require(s->meta.size()==meta_bytes,Errc::damaged,"保险箱头长度错误");
    s->meta.read(s->header.data(),meta_bytes);
    s->meta.eof();
    envelope(s->header,s->key,pass,false);
    std::error_code ec;
    require(fs::is_directory(checked(s->objects),ec),Errc::damaged,"对象目录丢失或不可访问");
    impl_ = std::move(s);
}
std::vector<Entry> Vault::list() const try {
    require(is_unlocked(),Errc::locked,"请先解锁");
    std::vector<Entry> entries;
    for (const auto& item : fs::directory_iterator(checked(impl_->objects))) {
        auto id = item.path().stem().u8string();
        require(item.path().extension()==L".svf" && valid_id(id),Errc::damaged,"存在异常对象名称");
        entries.push_back(impl_->inspect(id));
    }
    return entries;
} catch (const fs::filesystem_error&) {
    throw Error(Errc::io,"无法读取对象目录");
}
Entry Vault::import_file(const fs::path& source) { return import_into(source,{}); }
Entry Vault::import_into(const fs::path& source,const std::string& folder) {
    require(is_unlocked(),Errc::locked,"请先解锁");
    auto path = checked(source);
    if (!folder.empty()) split_name(folder+"/"+path.filename().u8string(),Errc::invalid_input);
    for (const auto& e : list())
        require(!same(fs::u8path(e.folder).wstring(),fs::u8path(folder).wstring()) ||
                !same(fs::u8path(e.name_utf8).native(),path.filename().native()),
                Errc::conflict,"同名文件已存在");
    return write_object(path,folder);
}
void Vault::import_many(const std::vector<fs::path>& sources,const std::string& folder,size_t& completed) {
    completed=0;
    // 批量导入只扫描一次元数据。先检查整批名称，重名时不写入任何对象。
    auto less=[](const std::wstring& a,const std::wstring& b) {
        return CompareStringOrdinal(a.c_str(),-1,b.c_str(),-1,TRUE)==CSTR_LESS_THAN;
    };
    std::set<std::wstring,decltype(less)> names(less);
    for(auto& e:list())
        if(same(fs::u8path(e.folder).wstring(),fs::u8path(folder).wstring()))
            names.insert(fs::u8path(e.name_utf8).wstring());
    std::vector<fs::path> paths;
    for(auto& source:sources) {
        auto path=checked(source);
        if (!folder.empty()) split_name(folder+"/"+path.filename().u8string(),Errc::invalid_input);
        require(names.insert(path.filename().wstring()).second,Errc::conflict,"同名文件已存在");
        paths.push_back(path);
    }
    for(auto& path:paths) {
        write_object(path,folder);
        ++completed;
    }
}
Entry Vault::write_object(const fs::path& path,const std::string& folder) {
    Handle input;
    input.open(path);
    Id raw;
    randombytes_buf(raw.data(),raw.size());
    Entry e{hex(raw.data()),path.filename().u8string(),input.size(),folder};
    auto total = wire_size(e.size);
    require(total.has_value(),Errc::invalid_input,"文件过大");
    Secret<Info> info;
    encode(info.value,e);
    output(impl_->objects/(e.id+".svf"),[&](Handle& out) {
        Stream stream(out,impl_->header,impl_->key,e.id,true,raw,!folder.empty());
        stream.frame(out,info.value.data(),info_plain,true);
        stream.body(input,out,e.size,true,progress);
        require(input.size()==e.size && out.size()==*total,Errc::io,"源文件或输出长度发生变化");
        input.close();
    });
    return e;
}
void Vault::export_file(std::string_view id, const fs::path& destination) const {
    require(is_unlocked(),Errc::locked,"请先解锁");
    require(valid_id(id),Errc::invalid_input,"无效文件 ID");
    auto target = checked(destination);
    check_target(impl_->root,target);
    impl_->inspect(std::string(id),&target,false,progress);
}
// 诊断与严格列表分离。异常对象保留在原地，用户仍可导出健康文件。
std::vector<Entry> Vault::scan(std::vector<std::string>& issues,bool verify) const try {
    require(is_unlocked(),Errc::locked,"请先解锁");
    issues.clear();
    std::vector<Entry> found;
    for (auto& item:fs::directory_iterator(checked(impl_->objects))) {
        try {
            auto id=item.path().stem().u8string();
            require(item.path().extension()==L".svf" && valid_id(id),Errc::damaged,"异常对象或未完成写入");
            found.push_back(impl_->inspect(id,nullptr,false,progress,verify));
        } catch (const Error& e) {
            if (e.code()==Errc::cancelled) throw;
            issues.push_back(item.path().filename().u8string()+"  "+e.what());
        }
    }
    for (auto& item:fs::directory_iterator(impl_->root))
        if (item.path().extension()==L".tmp")
            issues.push_back(item.path().filename().u8string()+"  根目录残留临时文件");
    return found;
} catch (const fs::filesystem_error&) { throw Error(Errc::io,"无法扫描目录"); }

void Vault::relocate(const std::string& id,const std::string& relative) {
    require(is_unlocked(),Errc::locked,"请先解锁");
    require(valid_id(id),Errc::invalid_input,"无效 ID");
    auto next=split_name(relative,Errc::invalid_input);
    for (auto& e:list())
        require(e.id==id || !same(fs::u8path(e.folder).wstring(),fs::u8path(next.folder).wstring()) ||
                !same(fs::u8path(e.name_utf8).wstring(),fs::u8path(next.name_utf8).wstring()),
                Errc::conflict,"同名文件已存在");
    auto path=impl_->objects/(id+".svf");
    Handle input;
    input.open(path);
    Stream old(input,impl_->header,impl_->key,id,false);
    Secret<Info> data;
    old.frame(input,data.value.data(),info_plain,false);
    next.size=decode(data.value,id,old.nested).size;
    require(wire_size(next.size)==input.size(),Errc::damaged,"对象长度损坏");
    encode(data.value,next);
    Id raw{};
    require(sodium_hex2bin(raw.data(),raw.size(),id.data(),id.size(),nullptr,nullptr,nullptr)==0,
            Errc::invalid_input,"无效 ID");
    // 重写认证流，不在磁盘暂存明文。终止帧认证通过后才替换旧对象。
    output(path,[&](Handle& out){
        Stream fresh(out,impl_->header,impl_->key,id,true,raw,!next.folder.empty());
        fresh.frame(out,data.value.data(),info_plain,true);
        old.body(input,out,next.size,false,progress,false,&fresh);
        input.close();
    },true);
}

void Vault::change_password(std::string_view current,std::string_view replacement) {
    require(is_unlocked(),Errc::locked,"请先解锁");
    require(!current.empty() && !replacement.empty(),Errc::invalid_input,"主密码不能为空");
    Header next=impl_->header;
    Key original;
    envelope(next,original,current,false);
    envelope(next,original,replacement,true,true);
    Key check;
    envelope(next,check,replacement,false);
    require(sodium_memcmp(check.value.data(),impl_->key.value.data(),32)==0,Errc::crypto,"密钥复核失败");
    auto path=impl_->root/"vault.meta";
    try {
        output(path,[&](Handle& out){
            out.write(next.data(),next.size());
            out.flush();
            impl_->meta.close();
        },true);
    } catch (...) {
        if (impl_->meta.h==INVALID_HANDLE_VALUE) lock();
        throw;
    }
    lock(); // 改密后必须重新认证
}

void Vault::backup(const fs::path& destination) const try {
    require(is_unlocked(),Errc::locked,"请先解锁");
    auto target=checked(destination);
    check_target(impl_->root,target);
    auto all=list();
    Id id{};
    randombytes_buf(id.data(),id.size());
    auto staging=target.parent_path()/(hex(id.data())+".partial");
    mkdir_new(staging);
    // 只复制密文，检查副本的每一帧后才发布目录。失败的 partial 目录不自动删除。
    Impl copy(staging);
    copy.header=impl_->header;
    copy.key.value=impl_->key.value;
    mkdir_new(copy.objects);
    for (auto& e:all) {
        auto name=e.id+".svf";
        Handle in;
        in.open(impl_->objects/name);
        output(copy.objects/name,[&](Handle& out){
            std::array<Byte,chunk> buf{};
            auto total=in.size();
            for (Size done=0;done<total;) {
                auto n=std::min<Size>(total-done,chunk);
                in.read(buf.data(),n);
                out.write(buf.data(),n);
                done+=n;
                if (progress) progress(done,total);
            }
        });
        copy.inspect(e.id,nullptr,false,progress,true);
    }
    // 只有所有对象都完整才写入保险箱头，避免取消后留下可打开的半份备份。
    output(staging/"vault.meta",[&](Handle& out){out.write(copy.header.data(),meta_bytes);});
    publish(staging,target);
} catch (const fs::filesystem_error&) { throw Error(Errc::io,"备份失败"); }

bool Vault::erase(std::string_view id, bool confirmed) {
    require(is_unlocked(),Errc::locked,"请先解锁");
    impl_->inspect(std::string(id),nullptr,confirmed);
    return confirmed;
}
}
