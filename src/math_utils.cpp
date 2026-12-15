#include "tad/math_utils.h"
#include <cmath>

int tad::gcd(int a, int b) {
    a = std::abs(a); b = std::abs(b);
    while (b != 0) {
        const int temp = b;
        b = a % b;
        a = temp;
    }
    return a;
}