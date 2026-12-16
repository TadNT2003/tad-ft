#include "tad/math_utils.h"
#include <iostream>

int main() {
    int a = 0; 
    int b = 0;
    if (!(std::cin >> a >> b)) {
        std::cerr << "input: 2 integers\n";
        return 1;
    }

    std::cout << tad::gcd(a, b);
    return 0;
}