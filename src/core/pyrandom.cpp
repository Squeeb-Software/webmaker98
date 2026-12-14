// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Libre Life
// A port of CPython's Modules/_randommodule.c and the parts of Lib/random.py that WebMaker uses.
#include "pyrandom.h"

namespace wm {

static const int N = 624, M = 397;
static const uint32_t MATRIX_A = 0x9908b0dfU, UPPER_MASK = 0x80000000U, LOWER_MASK = 0x7fffffffU;

void PyRandom::initGenrand(uint32_t s) {
    mt_[0] = s;
    for (mti_ = 1; mti_ < N; mti_++)
        mt_[mti_] = (1812433253U * (mt_[mti_ - 1] ^ (mt_[mti_ - 1] >> 30)) + (uint32_t)mti_);
}

void PyRandom::initByArray(const std::vector<uint32_t>& key) {
    initGenrand(19650218U);
    size_t i = 1, j = 0, k = (size_t)N > key.size() ? (size_t)N : key.size();
    for (; k; k--) {
        mt_[i] = (mt_[i] ^ ((mt_[i - 1] ^ (mt_[i - 1] >> 30)) * 1664525U)) + key[j] + (uint32_t)j;
        i++;
        j++;
        if (i >= (size_t)N) {
            mt_[0] = mt_[N - 1];
            i = 1;
        }
        if (j >= key.size()) j = 0;
    }
    for (k = N - 1; k; k--) {
        mt_[i] = (mt_[i] ^ ((mt_[i - 1] ^ (mt_[i - 1] >> 30)) * 1566083941U)) - (uint32_t)i;
        i++;
        if (i >= (size_t)N) {
            mt_[0] = mt_[N - 1];
            i = 1;
        }
    }
    mt_[0] = 0x80000000U;
}

PyRandom::PyRandom(unsigned long long seed) {
    std::vector<uint32_t> key;
    if (seed == 0) key.push_back(0);
    while (seed) {
        key.push_back((uint32_t)(seed & 0xffffffffU));
        seed >>= 32;
    }
    initByArray(key);
}

uint32_t PyRandom::genrand() {
    static const uint32_t mag01[2] = {0x0U, MATRIX_A};
    uint32_t y;
    if (mti_ >= N) {
        int kk;
        for (kk = 0; kk < N - M; kk++) {
            y = (mt_[kk] & UPPER_MASK) | (mt_[kk + 1] & LOWER_MASK);
            mt_[kk] = mt_[kk + M] ^ (y >> 1) ^ mag01[y & 0x1U];
        }
        for (; kk < N - 1; kk++) {
            y = (mt_[kk] & UPPER_MASK) | (mt_[kk + 1] & LOWER_MASK);
            mt_[kk] = mt_[kk + (M - N)] ^ (y >> 1) ^ mag01[y & 0x1U];
        }
        y = (mt_[N - 1] & UPPER_MASK) | (mt_[0] & LOWER_MASK);
        mt_[N - 1] = mt_[M - 1] ^ (y >> 1) ^ mag01[y & 0x1U];
        mti_ = 0;
    }
    y = mt_[mti_++];
    y ^= (y >> 11);
    y ^= (y << 7) & 0x9d2c5680U;
    y ^= (y << 15) & 0xefc60000U;
    y ^= (y >> 18);
    return y;
}

double PyRandom::random() {
    uint32_t a = genrand() >> 5, b = genrand() >> 6;
    return (a * 67108864.0 + b) * (1.0 / 9007199254740992.0);
}

uint32_t PyRandom::getrandbits(int k) {
    if (k <= 0) return 0;
    return genrand() >> (32 - k);
}

long long PyRandom::randbelow(long long n) {
    if (n <= 0) return 0;
    int k = 0;
    for (unsigned long long v = (unsigned long long)n; v; v >>= 1) k++;
    if (k > 32) {  // not needed by WebMaker, but keep it correct-ish
        unsigned long long r;
        do {
            r = ((unsigned long long)genrand() << 32 | genrand()) >> (64 - k);
        } while ((long long)r >= n);
        return (long long)r;
    }
    long long r = getrandbits(k);
    while (r >= n) r = getrandbits(k);
    return r;
}

}  // namespace wm
