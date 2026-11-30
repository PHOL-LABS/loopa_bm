// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
namespace loopa {
// A complete quadrature cycle gives one detent. Bounce reverses the partial
// count; an impossible two-bit transition discards the partial cycle.
class QuadratureDecoder {
public:
    void reset(unsigned bits) { previous=bits&3; partial=0; }
    int update(unsigned bits) {
        static constexpr int8_t delta[16]={0,-1,1,0,1,0,0,-1,-1,0,0,1,0,1,-1,0};
        bits &= 3;
        if ((previous^bits)==3) partial=0;
        else partial+=delta[previous*4+bits];
        previous=bits;
        if (partial>=4) { partial=0; return 1; }
        if (partial<=-4) { partial=0; return -1; }
        return 0;
    }
private:
    unsigned previous=3;
    int partial=0;
};
}
