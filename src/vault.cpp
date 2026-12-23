#include "internal.hpp"

namespace sv {
using namespace detail;

// 整个会话由一个 unique_ptr 管理。只有认证完成才把候选会话交给 Vault。
struct Vault::Impl {
    fs::path root, objects;
    Handle meta;
    Header header{};
    Key key;
    explicit Impl(const fs::path& path, std::string_view pass)
        : root(checked(path)), objects(root/"objects") {
        require(!pass.empty(),Errc::invalid_input,"主密码不能为空");
    }
    Entry inspect(std::string id, const fs::path* target=nullptr, bool remove=false) const {
        require(valid_id(id),Errc::invalid_input,"无效文件 ID");
        Handle file;
        file.open(objects/(id+".svf"),false,false,remove);
        Stream stream(file,header,key,id,false);
        Secret<Info> info;
        stream.frame(file,info.value.data(),info_plain,false);
        auto e = decode(info.value,id);
        require(wire_size(e.size)==file.size(),Errc::damaged,"对象长度损坏");
        if (target) {
            output(*target,[&](Handle& out) {
                stream.body(file,out,e.size,false);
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
Entry Vault::import_file(const fs::path& source) {
    require(is_unlocked(),Errc::locked,"请先解锁");
    auto path = checked(source);
    Handle input;
    input.open(path);
    for (const auto& e : list())
        require(!same(fs::u8path(e.name_utf8).native(),path.filename().native()),
                Errc::conflict,"同名文件已存在");
    Id raw;
    randombytes_buf(raw.data(),raw.size());
    Entry e{hex(raw.data()),path.filename().u8string(),input.size()};
    auto total = wire_size(e.size);
    require(total.has_value(),Errc::invalid_input,"文件过大");
    Secret<Info> info;
    encode(info.value,e);
    output(impl_->objects/(e.id+".svf"),[&](Handle& out) {
        Stream stream(out,impl_->header,impl_->key,e.id,true,raw);
        stream.frame(out,info.value.data(),info_plain,true);
        stream.body(input,out,e.size,true);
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
    impl_->inspect(std::string(id),&target);
}
bool Vault::erase(std::string_view id, bool confirmed) {
    require(is_unlocked(),Errc::locked,"请先解锁");
    impl_->inspect(std::string(id),nullptr,confirmed);
    return confirmed;
}
}
