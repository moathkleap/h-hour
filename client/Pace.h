// Keeps the game fluent on a weak graphics chip: when pictures take too long, the world is drawn with fewer pixels and
// stretched. Buttons and letters stay as sharp as the screen.
#pragma once
#include <algorithm>
#include <array>
#include <cstddef>

class Pace {
public:
    // How long the last picture took, in seconds. True when `share` has changed.
    bool step(float seconds) {
        if (seconds > 0.25f) return false;  // loading, or the app was away
        sum_ += seconds;
        if (++count_ < kPictures) return false;
        const float now = sum_ / static_cast<float>(count_);
        sum_ = 0;
        count_ = 0;
        if (settling_) { settling_ = false; return false; }  // the first pictures after a change
        if (trying_) {
            trying_ = false;
            if (now > before_ * 0.93f) {  // fewer pixels did not help, so something else takes the time
                --level_;
                limit_ = before_ * 1.35f;
                return changed();
            }
        }
        if (now < kSlow || now < limit_ || level_ + 1 >= kShares.size()) return false;
        before_ = now;
        trying_ = true;
        ++level_;
        return changed();
    }
    float share() const { return kShares[level_]; }  // of the screen's width and height

private:
    bool changed() { settling_ = true; return true; }
    static constexpr int kPictures = 60;
    static constexpr float kSlow = 0.028f;
    static constexpr std::array<float, 4> kShares{1.0f, 0.8f, 0.65f, 0.5f};
    size_t level_ = 0;
    int count_ = 0;
    float sum_ = 0, before_ = 0, limit_ = 0;
    bool settling_ = true, trying_ = false;
};
