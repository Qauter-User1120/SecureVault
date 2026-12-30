#pragma once
#include <cstdint>
#include <functional>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace sv {
namespace fs = std::filesystem;

enum class Errc {
    locked, auth_failed, damaged, not_found, conflict, invalid_input,
    io, busy, unsupported, crypto, cancelled
};

class Error final : public std::runtime_error {
public:
    Error(Errc code, const std::string& message)
        : std::runtime_error(message), code_(code) {}
    Errc code() const noexcept { return code_; }
private:
    Errc code_;
};

struct Entry {
    std::string id;            // 16 个随机字节编码为 32 位小写十六进制
    std::string name_utf8;     // 单个文件名，禁止目录分隔符
    std::uint64_t size = 0;
    std::string folder{}; // UTF-8 虚拟目录，使用 / 分隔
};

// 密码为借用的 UTF-8 字节序列，调用方在调用后清理缓冲区。
// 所有失败通过 Error 返回。实现放在 src/vault.cpp，禁止缓存密码。
class Vault final {
public:
    Vault();                    // 必须确保 sodium_init 成功，初始为锁定状态
    ~Vault() noexcept;
    Vault(const Vault&) = delete;
    Vault& operator=(const Vault&) = delete;

    void create(const fs::path& new_directory, std::string_view password);
    void unlock(const fs::path& directory, std::string_view password);
    void lock() noexcept;
    bool is_unlocked() const noexcept;

    std::vector<Entry> list() const;
    using Progress = std::function<void(std::uint64_t,std::uint64_t)>;
    Progress progress;
    std::vector<Entry> scan(std::vector<std::string>& issues, bool verify=false) const;
    Entry import_file(const fs::path& source);
    Entry import_into(const fs::path& source, const std::string& folder);
    void import_many(const std::vector<fs::path>& sources, const std::string& folder, size_t& completed);
    void relocate(const std::string& id, const std::string& relative);
    void change_password(std::string_view current, std::string_view replacement);
    void backup(const fs::path& destination) const;
    void export_file(std::string_view id, const fs::path& destination) const;
    // 未确认时返回 false，确认并成功删除返回 true，实际错误抛异常。
    bool erase(std::string_view id, bool confirmed);
private:
    Entry write_object(const fs::path& path,const std::string& folder);
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace sv
