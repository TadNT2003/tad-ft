#include "tad/math_utils.h"
#include <iostream>

int main() {
    int a; int b;
    std::cin >> a;
    std::cin >> b;

    std::cout << tad::gcd(a, b);
    return 0;
}