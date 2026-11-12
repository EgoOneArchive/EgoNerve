#pragma once
#include <array>
#include <vector>

namespace nerve::natural {
struct Library {
    // Original-band and progressively low-passed levels for pitched playback.
    std::array<std::array<std::vector<float>,6>,2> samples;
    std::array<std::array<float,128>,2> envelope{};
    std::array<double,2> referenceHz{263.671875,445.3125};
    Library();
    float read(int source,double position,double step) const;
};
const Library& library();
}
