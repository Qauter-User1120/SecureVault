#pragma once
#include "sv/vault.hpp"
#include "sv/format.hpp"
#include <windows.h>
#include <sodium.h>
#include <array>
#include <algorithm>

namespace sv::detail {
using namespace v1;
using Byte = unsigned char;
using Size = std::uint64_t;
using Header = std::array<Byte, meta_bytes>;
using Info = std::array<Byte, info_plain>;
using Id = std::array<Byte, id_bytes>;

inline void require(bool ok, Errc code, const std::string& reason) {
    if (!ok) throw Error(code, reason);
}
// 即使中途抛出异常，离开作用域时也擦除固定长度缓冲区。
template<class T> struct Secret {
    T value{};
    Secret() = default;
    Secret(const Secret&) = delete;
    Secret& operator=(const Secret&) = delete;
    ~Secret() { sodium_memzero(&value, sizeof(value)); }
};
using Key = Secret<std::array<Byte,32>>;
void put(Byte* p, Size n, int count);
Size get(const Byte* p, int count);
void prefix(Byte* p, const char* magic, bool create);
std::string hex(const Byte* id);
bool valid_id(std::string_view id);
void safe_name(const std::wstring& name, Errc code);
bool same(const std::wstring& a, const std::wstring& b);
void encode(Info& data, const Entry& entry);
Entry decode(const Info& data, const std::string& id);
void envelope(Header& h, Key& key, std::string_view password, bool create);

struct Handle {
    HANDLE h = INVALID_HANDLE_VALUE;
    Handle() = default;
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    ~Handle();
    void open(const fs::path& p, bool create = false, bool exclusive = false, bool deleting = false);
    void close();
    Size size() const;
    void read(Byte* p, size_t n);
    void eof();
    void write(const Byte* p, size_t n);
    void flush();
};
fs::path checked(const fs::path& path);
void check_target(const fs::path& root, const fs::path& path);
void mkdir_new(const fs::path& path);
void cleanup(const fs::path& path, bool directory);
void publish(const fs::path& tmp, const fs::path& target);
template<class Writer>
void output(const fs::path& target, Writer writer) {
    Id id;
    randombytes_buf(id.data(), id.size());
    auto tmp = target.parent_path() / (hex(id.data()) + ".tmp");
    Handle file;
    try {
        file.open(tmp, true);
    } catch (...) {
        // 只有已取得新句柄时才拥有临时文件，重名失败不能删除别人的文件。
        if (file.h != INVALID_HANDLE_VALUE) {
            file.close();
            cleanup(tmp,false);
        }
        throw;
    }
    try {
        writer(file);
        file.flush();
        file.close();
        publish(tmp, target);
    } catch (...) {
        if (file.h != INVALID_HANDLE_VALUE) {
            try { file.close(); } catch (...) { cleanup(tmp,false); throw; }
        }
        cleanup(tmp,false);
        throw;
    }
}

struct Stream {
    Secret<crypto_secretstream_xchacha20poly1305_state> state;
    std::array<Byte,id_bytes + object_prefix> ad{};
    std::array<Byte,chunk + overhead> cipher{};
    Stream(Handle& file, const Header& h, const Key& key, const std::string& id, bool writing, const Id& raw = {});
    void frame(Handle& file, Byte* data, size_t n, bool writing);
    void body(Handle& input, Handle& out, Size left, bool writing);
};
}

