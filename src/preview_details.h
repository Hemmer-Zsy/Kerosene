#pragma once
#include <cstdint>
#include <string>
#include <vector>

// Read-only view of the same catalog entries used in the menu. No external text pack.
namespace preview_details {
struct Details {
    std::string title, facts, description, supplement;
    bool collectible = false;
    std::vector<std::string> ratings;
    bool empty() const { return facts.empty() && description.empty() && supplement.empty() && ratings.empty(); }
};
}
namespace items { void describePicture(uint32_t hash, preview_details::Details& details); }
namespace weapons { void describePicture(uint32_t hash, bool variant, preview_details::Details& details); }
namespace wmods { void pictureRatings(uint32_t hash, preview_details::Details& details); }
