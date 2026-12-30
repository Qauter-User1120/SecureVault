#pragma once
#include <windows.h>
#include <filesystem>
#include <optional>
#include <vector>

namespace sv {
std::vector<std::filesystem::path> select_many(HWND owner);
std::optional<std::filesystem::path> pick_directory(HWND owner,const wchar_t* title);
// 无建议文件名时选择源文件，否则显示“另存为”。取消返回空值。
std::optional<std::filesystem::path> select_file(const std::filesystem::path& suggested, HWND owner=nullptr);
// 新建时选择父目录，打开时选择包含 vault.meta 的目录。
std::optional<std::filesystem::path> select_folder(bool create, HWND owner=nullptr);
}
