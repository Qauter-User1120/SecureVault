#include "sv/vault.hpp"
#include <windows.h>
#include <iostream>

void menu(sv::Vault& vault);

int main() {
    auto old = GetConsoleOutputCP();
    if (old) SetConsoleOutputCP(CP_UTF8);
    int result = 0;
    try {
        sv::Vault vault;
        menu(vault);
    } catch (const std::exception& e) {
        std::cerr << "程序已停止：" << e.what() << '\n';
        result = 1;
    }
    if (old) SetConsoleOutputCP(old);
    return result;
}
