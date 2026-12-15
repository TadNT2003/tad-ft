#include <iostream>

int main() {
#ifdef __clang__
    std::cout << "clang " << __clang_major__ << '\n';
#endif
    std::cout << "_MSC_VER " << _MSC_VER << '\n';
    std::cout << "_MSVC_LANG " << _MSVC_LANG << '\n';   // expect 201703 for C++17
}