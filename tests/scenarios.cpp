// 集成测试独立于正式菜单。脚本为每次执行创建临时目录并通过标准输入发送合成口令。
#include "sv/vault.hpp"
#include "sv/format.hpp"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <iterator>
#include <utility>

namespace {
namespace fs = std::filesystem;
using sv::Vault;
using sv::Entry;
using sv::Errc;
using Bytes = std::vector<unsigned char>;
const fs::path box = "my_vault", input = "input", output = "export";

void check(bool ok, const char* why) {
    if (!ok) throw std::runtime_error(why);
}

template <typename F>
void rejects(Errc expected, F&& operation) {
    try {
        operation();
    } catch (const sv::Error& e) {
        if (e.code() == expected) return;
        std::cerr << "Unexpected error code " << static_cast<int>(e.code()) << '\n';
        throw;
    }
    throw std::runtime_error("Expected failure, but operation succeeded");
}

Bytes read(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    check(in.is_open(), "Could not open test file");
    Bytes bytes(std::istreambuf_iterator<char>(in), {});
    check(!in.bad(), "Test file read failed");
    return bytes;
}

void write(const fs::path& p, const Bytes& bytes) {
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    check(out.is_open(), "Could not write fixture");
    if (!bytes.empty())
        out.write(reinterpret_cast<const char*>(bytes.data()),
                  static_cast<std::streamsize>(bytes.size()));
    out.close();
    check(out.good(), "Fixture close failed");
}

Entry by_name(const Vault& v, const std::string& name) {
    for (const auto& e : v.list()) if (e.name_utf8 == name) return e;
    throw std::runtime_error("Entry was not listed");
}

fs::path object(const fs::path& root, const Entry& entry) {
    check(entry.id.size() == 32 &&
          entry.id.find_first_not_of("0123456789abcdef") == std::string::npos,
          "Unexpected file ID");
    return root / "objects" / (entry.id + ".svf");
}

void locked_checks(Vault& v, const std::string& id) {
    check(!v.is_unlocked(), "Expected a locked session");
    rejects(Errc::locked, [&] { v.list(); });
    rejects(Errc::locked, [&] { v.import_file(input / "note.txt"); });
    rejects(Errc::locked, [&] { v.export_file(id, output / "unauthorized"); });
    rejects(Errc::locked, [&] { v.erase(id, true); });
    check(!fs::exists(output / "unauthorized"), "Locked export created a file");
}

void seed(Vault& v, const std::string& pass) {
    check(!fs::exists(box), "Expected a fresh sandbox");
    v.create(box, pass);
    check(v.is_unlocked() && v.list().empty(), "New vault invalid");
    check(fs::file_size(box / "vault.meta") == sv::v1::meta_bytes, "Invalid vault header");
    v.lock();
    rejects(Errc::auth_failed, [&] { v.unlock(box, pass + "X"); });
    check(!v.is_unlocked(), "Wrong password unlocked an empty vault");
    v.unlock(box, pass);
    Vault second;
    rejects(Errc::busy, [&] { second.unlock(box, pass); });
    check(!second.is_unlocked(), "Concurrent session obtained access");
    for (const auto* name : {"note.txt", "photo.png"}) {
        const auto path = input / name;
        const auto before = read(path);
        const auto e = v.import_file(path);
        check(e.name_utf8 == name && e.size == before.size(), "Invalid metadata");
        check(before == read(path), "Import modified the original");
        const auto cipher = read(object(box, e));
        check(sv::v1::wire_size(e.size) == cipher.size(), "Invalid object layout");
        check(std::search(cipher.begin(), cipher.end(), before.begin(), before.end()) ==
              cipher.end(), "Entire file is visible in cleartext");
        const std::string basename(name);
        check(std::search(cipher.begin(), cipher.end(), basename.begin(), basename.end()) ==
              cipher.end(), "Filename is visible in cleartext");
    }
    check(v.list().size() == 2, "Import count");
    // 在仍然解锁时正常退出进程，下一阶段必须重新解锁。
}

void wrong(Vault& v, const std::string& pass) {
    const auto id = fs::directory_iterator(box / "objects")->path().stem().string();
    rejects(Errc::auth_failed, [&] { v.unlock(box, pass + "X"); });
    locked_checks(v, id);
    check(fs::is_empty(output), "Wrong password left output");
}

void restore(Vault& v, const std::string& pass) {
    v.unlock(box, pass);
    check(v.list().size() == 2, "Files missing after restart");
    for (const auto* name : {"note.txt", "photo.png"}) {
        const auto e = by_name(v, name);
        const auto original = read(input / name);
        check(e.size == original.size(), "Listed size changed");
        v.export_file(e.id, output / name);
        check(read(output / name) == original, "Byte mismatch after export");
        std::cout << "Byte comparison OK: " << name << " (" << e.size << " bytes)\n";
    }
    const auto note = by_name(v, "note.txt");
    v.lock();
    locked_checks(v, note.id);
    v.unlock(box, pass);
    check(by_name(v, "note.txt").id == note.id, "ID changed across unlock");
}

void damage(Vault& v, const std::string& pass) {
    v.unlock(box, pass);
    const auto note = by_name(v, "note.txt");
    v.lock();
    const auto meta = read(box / "vault.meta");
    for (const std::string kind : {"wrap", "tag", "kdf", "short-meta", "version"}) {
        const fs::path copy = "copy-" + kind;
        check(!fs::exists(copy), "Test copy already exists");
        fs::copy(box, copy, fs::copy_options::recursive);
        auto bytes = meta;
        if (kind == "wrap") bytes.at(sv::v1::meta_prefix) ^= 1;
        if (kind == "tag") bytes.back() ^= 1;
        if (kind == "version") bytes.at(4) = 2;
        if (kind == "kdf") bytes.at(34) ^= 1; // memlimit 的最低字节
        if (kind == "short-meta") bytes.pop_back();
        write(copy / "vault.meta", bytes);
        const auto expected = (kind == "wrap" || kind == "tag") ? Errc::auth_failed :
                              (kind == "kdf" || kind == "version") ? Errc::unsupported : Errc::damaged;
        rejects(expected, [&] { v.unlock(copy, pass); });
        check(!v.is_unlocked(), "Invalid vault metadata accepted");
        check(read(box / "vault.meta") == meta, "Changed the original metadata");
        std::cout << "Header rejected: " << kind << '\n';
    }
    const auto original = read(object(box, note));
    check(original.size() > sv::v1::data_offset, "Empty demo sample");
    for (const std::string kind : {"flip", "cut", "no-final", "extra", "info"}) {
        const fs::path copy = "copy-" + kind;
        check(!fs::exists(copy), "Test copy already exists");
        fs::copy(box, copy, fs::copy_options::recursive);
        auto bytes = original;
        if (kind == "flip") bytes.at(sv::v1::data_offset) ^= 1;
        if (kind == "cut") bytes.pop_back();
        if (kind == "no-final") bytes.resize(bytes.size() - sv::v1::overhead);
        if (kind == "extra") bytes.push_back(42);
        if (kind == "info") bytes.at(sv::v1::object_prefix) ^= 1;
        write(object(copy, note), bytes);
        const auto dst = copy.string() + "-export";
        check(fs::create_directory(dst), "New export dir expected");
        v.unlock(copy, pass);
        rejects(Errc::damaged, [&] { v.export_file(note.id, fs::path(dst) / "note.txt"); });
        if (kind == "info") {
            rejects(Errc::damaged, [&] { v.list(); });
            rejects(Errc::damaged, [&] { v.import_file(input / "note.txt"); });
        }
        check(fs::is_empty(dst), "Corruption left final or temporary output");
        v.lock();
        check(read(object(box, note)) == original, "Original vault changed");
        std::cout << "Corrupted copy rejected: " << kind << '\n';
    }
}

void extra(Vault& v, const std::string& pass) {
    v.unlock(box, pass);
    const auto note = by_name(v, "note.txt");
    const auto saved = read(object(box, note));
    check(fs::create_directory("other"), "Fresh alternate input dir expected");
    write("other/note.txt", {0, 1, 255});
    rejects(Errc::conflict, [&] { v.import_file("other/note.txt"); });
    check(saved == read(object(box, note)) && v.list().size() == 2, "Conflict mutated vault");
    rejects(Errc::conflict, [&] { v.export_file(note.id, "other/note.txt"); });
    check(read("other/note.txt") == Bytes{0, 1, 255}, "Overwrote existing destination");
    rejects(Errc::not_found, [&] { v.import_file(input / "missing.dat"); });
    rejects(Errc::io, [&] { v.export_file(note.id, "other/note.txt/impossible.dat"); });
    check(read("other/note.txt") == Bytes{0, 1, 255}, "Bad output changed data");
    rejects(Errc::invalid_input, [&] { v.export_file("../vault.meta", "other/bad"); });
    check(!fs::exists("other/bad"), "Invalid ID wrote output");
    rejects(Errc::invalid_input, [&] { v.export_file(note.id, box / "clear.txt"); });
    check(!fs::exists(box / "clear.txt"), "Plaintext inside vault");
    for (std::size_t n : {0u, 1u, 65535u, 65536u, 65537u, 131072u, 131073u}) {
        Bytes data(n);
        for (std::size_t i = 0; i < n; ++i) data[i] = static_cast<unsigned char>(i % 256);
        const auto name = std::string(u8"测试 数据 ") + std::to_string(n) + ".bin";
        const auto path = fs::u8path(name);
        write(input / path, data);
        const auto entry = v.import_file(input / path);
        check(entry.size == n && entry.name_utf8 == name, "UTF-8 name or size mismatch");
        check(fs::file_size(object(box, entry)) == sv::v1::wire_size(n), "Wire size mismatch");
        v.export_file(entry.id, output / path);
        check(read(output / path) == data && read(input / path) == data, "Binary mismatch");
        check(v.erase(entry.id, true), "Cleanup deletion failed");
    }
    check(!v.erase(note.id, false) && v.list().size() == 2, "Cancelled deletion mutated vault");
    check(v.erase(note.id, true) && v.list().size() == 1, "Confirmed deletion failed");
    check(!fs::exists(object(box, note)), "Deleted object remains");
    check(read(input / "note.txt") == read(output / "note.txt"), "Deletion changed original");
}

void reopen(Vault& v, const std::string& pass) {
    v.unlock(box, pass);
    check(v.list().size() == 1, "Deletion did not persist");
    const auto photo = by_name(v, "photo.png");
    v.export_file(photo.id, output / "second.png");
    check(read(output / "second.png") == read(input / "photo.png"), "Survivor changed");
}
} // namespace

int main(int argc, char** argv) {
    try {
        check(argc == 2 && fs::is_regular_file(".sv-test-workspace"),
              "Use tests/Run-Demo.ps1 in a fresh workspace");
        std::string pass;
        check(static_cast<bool>(std::getline(std::cin, pass)) && pass.size() == 32,
              "Synthetic test input required");
        const std::string mode = argv[1];
        Vault vault;
        check(!vault.is_unlocked(), "Fresh process started unlocked");
        if (mode == "seed") seed(vault, pass);
        else if (mode == "wrong") wrong(vault, pass);
        else if (mode == "restore") restore(vault, pass);
        else if (mode == "damage") damage(vault, pass);
        else if (mode == "extra") extra(vault, pass);
        else if (mode == "reopen") reopen(vault, pass);
        else throw std::runtime_error("Unknown test phase");
        std::cout << "PASS: " << mode << '\n';
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL: " << e.what() << '\n';
        return 1;
    }
}

