#include "sv/format.hpp"
#include <iostream>

int main() {
    using namespace sv::v1;
    static_assert(meta_prefix == 82 && meta_bytes == 130);
    static_assert(object_prefix == 46 && data_offset == 1087);
    static_assert(max_name == 1014 && chunk == 65536);
    static_assert(block_count(0) == 0 && block_count(1) == 1);
    static_assert(block_count(chunk) == 1 && block_count(chunk + 1) == 2);
    static_assert(wire_size(0).value() == 1104);
    static_assert(wire_size(1).value() == 1122);
    static_assert(wire_size(chunk).value() == 66657);
    static_assert(wire_size(chunk + 1).value() == 66675);
    static_assert(!wire_size(UINT64_MAX).has_value());
    // 独立逐块计数，避免测试直接复用被测公式。
    for (auto n : {0ull, 1ull, 65535ull, 65536ull, 65537ull, 131072ull,
                   131073ull, 4000001ull, 4294967297ull}) {
        auto left = n;
        std::uint64_t expected = 46 + 1041 + 17;
        while (left) {
            const auto part = left > 65536 ? 65536 : left;
            expected += part + 17;
            left -= part;
        }
        if (wire_size(n) != expected) {
            std::cerr << "Incorrect format size for " << n << '\n';
            return 1;
        }
    }
    std::cout << "PASS: v1 layout and integer boundaries only. No crypto tested.\n";
}
