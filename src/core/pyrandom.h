// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
//
// Python's random.Random (Mersenne Twister, same seeding and the same helper methods), so the
// patterns WebMaker 98 draws from seeded randomness come out exactly as in the 1.x versions.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace wm {

class PyRandom {
public:
    explicit PyRandom(unsigned long long seed);
    uint32_t genrand();
    double random();                          // [0, 1)
    uint32_t getrandbits(int k);              // k <= 32
    long long randbelow(long long n);
    long long randrange(long long stop) { return randbelow(stop); }
    long long randrange(long long start, long long stop) { return start + randbelow(stop - start); }
    long long randint(long long a, long long b) { return randrange(a, b + 1); }
    double uniform(double a, double b) { return a + (b - a) * random(); }
    template <class T>
    const T& choice(const std::vector<T>& v) { return v[(size_t)randbelow((long long)v.size())]; }

private:
    uint32_t mt_[624];
    int mti_ = 625;
    void initGenrand(uint32_t s);
    void initByArray(const std::vector<uint32_t>& key);
};

}  // namespace wm
