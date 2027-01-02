#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <span>
#include <vector>

namespace akira::play {

class RepeatDetector {
public:
    enum class Picture : std::uint8_t {
        fresh,
        repeated,
    };

    static constexpr std::size_t window = 60;

    [[nodiscard]] auto sees(std::span<const std::uint8_t> samples) -> Picture;
    auto halved() const -> bool { return half; }

private:
    static constexpr double identical = 0.05;
    static constexpr double mostRepeated = 3.0;
    static constexpr double shareOfMovement = 0.3;
    static constexpr std::size_t fewestFresh = 24;
    static constexpr std::size_t mostFresh = 33;
    static constexpr std::size_t strayPairs = 2;
    static constexpr std::size_t pairsAtFullRate = 20;
    static constexpr int longestSkip = 2;
    static constexpr int copiesBeforeCatchingUp = 6;

    auto difference(std::span<const std::uint8_t> samples) const -> double;
    void judge();
    auto redundant(bool repeated) -> bool;

    std::vector<std::uint8_t> previous;
    double movement = 0.0;
    bool lastRepeated = false;
    std::deque<bool> recent;
    bool half = false;
    bool lastKept = false;
    bool skippedFresh = false;
    int skipped = 0;
    int copiesShown = 0;
};

}
