#include "tad/math_utils.h"
#include <gtest/gtest.h>

TEST(Gcd, CoprimeNumbers) { 
    EXPECT_EQ(tad::gcd(7, 5), 1);
    EXPECT_EQ(tad::gcd(463, 654), 1);
    EXPECT_EQ(tad::gcd(28, 27), 1);
}

TEST(Gcd, OneDividesTheOther) { 
    EXPECT_EQ(tad::gcd(14, 7), 7);
    EXPECT_EQ(tad::gcd(5, 25), 5);
    EXPECT_EQ(tad::gcd(120, 120), 120);
}

TEST(Gcd, ZeroArguments) { 
    EXPECT_EQ(tad::gcd(7, 0), 7);
    EXPECT_EQ(tad::gcd(0, 0), 0);
    EXPECT_EQ(tad::gcd(0, 27), 27);
}

TEST(Gcd, NegativeArguments) { 
    EXPECT_EQ(tad::gcd(4, -6), 2);
    EXPECT_EQ(tad::gcd(-7, -8), 1);
    EXPECT_EQ(tad::gcd(0, -47), 47);
    EXPECT_EQ(tad::gcd(-28, -49), 7);
}

TEST(Gcd, SwapArguments) { 
    EXPECT_EQ(tad::gcd(12, 27), tad::gcd(27, 12));
}
