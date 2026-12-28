#pragma once

#include <algorithm>
#include <array>
#include <cmath>

// How long each spoke of the skill web is drawn. std only, so it can be tested outside the game.
namespace atlas::skillscale {
    constexpr float kMinLength = 0.03f; // a 0 value still gets a tiny spike so the shape never collapses
    constexpr float kExponent = 0.75f;  // lifts the weaker skills a little

    // Fractions of the outer ring, relative to the player's own strongest axis (which always reaches the ring), so
    // the unit of `values` does not matter. 0 or less = kMinLength.
    template <size_t N>
    std::array<float, N> lengths(std::array<float, N> const& values) {
        float top = 0.f;
        for (float v : values) top = std::max(top, v);
        std::array<float, N> out{};
        for (size_t i = 0; i < N; i++) {
            out[i] = values[i] > 0.f && top > 0.f
                ? std::max(kMinLength, std::pow(std::min(1.f, values[i] / top), kExponent))
                : kMinLength;
        }
        return out;
    }
}
