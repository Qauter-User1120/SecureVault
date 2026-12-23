#pragma once
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>

namespace sv::v1 {
// 格式 v1 的字节常量。实现加密层时须用 static_assert 对照 libsodium 常量。
inline constexpr char vault_magic[] = "SVM1";
inline constexpr char object_magic[] = "SVO1";
inline constexpr std::uint16_t version = 1;
inline constexpr std::uint32_t argon2id13_id = 1; // 本格式的编号，须显式映射至库常量
inline constexpr std::uint64_t ops = 3;
inline constexpr std::uint64_t memory_bytes = 64ull * 1024 * 1024;
inline constexpr std::size_t id_bytes = 16;
inline constexpr std::size_t meta_prefix = 4 + 2 + id_bytes + 4 + 8 + 8 + 16 + 24;
inline constexpr std::size_t meta_bytes = meta_prefix + 32 + 16;
inline constexpr std::size_t object_prefix = 4 + 2 + id_bytes + 24;
inline constexpr std::size_t overhead = 17;
inline constexpr std::size_t info_plain = 1024;
inline constexpr std::size_t max_name = info_plain - 8 - 2;
inline constexpr std::size_t data_offset = object_prefix + info_plain + overhead;
inline constexpr std::size_t chunk = 64 * 1024;

constexpr std::uint64_t block_count(std::uint64_t n) noexcept {
    return n / chunk + (n % chunk != 0 ? 1u : 0u);
}

// 元数据帧、零或多个正文帧和一个空的 FINAL 帧。先检查加法溢出。
constexpr std::optional<std::uint64_t> wire_size(std::uint64_t n) noexcept {
    constexpr auto max = std::numeric_limits<std::uint64_t>::max();
    const auto extra = data_offset + overhead + block_count(n) * overhead;
    if (n > max - extra) return std::nullopt;
    return n + extra;
}
} // namespace sv::v1
