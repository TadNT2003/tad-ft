#pragma once

namespace tad {
    // Returns the greatest common divisor of |a| and |b| (always >= 0)
    // gcd(0, 0) == 0
    // Precondition: neither argument is INT_MIN.
    int gcd(int a, int b);
}