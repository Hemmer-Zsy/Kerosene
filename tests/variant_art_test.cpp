// Build with src/ttpf.cpp. Optionally pass the path to the main UI texture store.
#include "../src/variant_art.h"
#include "../src/standout_catalog.inc"
#include "../src/ttpf.h"
#include <cassert>
#include <cstdio>
#include <map>
#include <set>

namespace catalog {
#include "../src/weapons_catalog.inc"
#include "../src/items_catalog.inc"
}
using namespace picture_keys;

template<size_t N>
static void verify(const char* name, const Binding (&rows)[N], std::set<uint64_t>& keys, bool grouped = false) {
    std::map<std::pair<int,int>,int> dimensions;
    uint64_t last = 0;
    for (const auto& b : rows) {
        assert(b.row && b.texture && (grouped ? b.row >= last : b.row > last));
        if (!grouped) assert(lookup(rows, b.row) == b.texture);
        last = b.row;
        keys.insert(b.texture);
        if (!ttpf::isOpen()) continue;
        std::string why;
        ttpf::Picture pic;
        if (!ttpf::decode(b.texture, &pic, 1, &why)) {
            std::fprintf(stderr, "%s %016llX: %s\n", name, (unsigned long long)b.texture, why.c_str());
            std::abort();
        }
        assert(pic.width > 0 && pic.height > 0 && pic.bgra.size() == size_t(pic.width) * pic.height);
        assert(std::any_of(pic.bgra.begin(), pic.bgra.end(), [](uint32_t px) { return (px >> 24) != 0; }));
        ++dimensions[{pic.width, pic.height}];
    }
    std::printf("%s %zu", name, N);
    for (const auto& d : dimensions) std::printf(" %dx%d=%d", d.first.first, d.first.second, d.second);
    std::puts("");
}

int main(int argc, char** argv) {
    if (argc > 1) {
        const std::string path = argv[1];
        std::string why;
        if (!ttpf::open(std::wstring(path.begin(), path.end()), &why)) {
            std::fprintf(stderr, "%s\n", why.c_str());
            return 1;
        }
    }
    std::set<uint64_t> keys;
    std::set<std::pair<uint64_t,std::string>> vehicleIds;
    Binding vehicleArt[kStandoutVehicleCount];
    int count = 0;
    for (const auto& theme : kStandoutCollections) {
        assert(theme.first == count && theme.count > 0);
        count += theme.count;
    }
    assert(count == kStandoutVehicleCount);
    for (int i = 0; i < count; ++i) {
        const auto& row = kStandoutVehicles[i];
        assert(vehicleIds.emplace(row.baseKey,row.setup).second);
        vehicleArt[i] = {row.baseKey,row.texture};
    }
    std::sort(std::begin(vehicleArt),std::end(vehicleArt),[](Binding a,Binding b){return a.row < b.row;});
    verify("vehicles", vehicleArt, keys, true);
    verify("weapons", weaponArt, keys);
    verify("variants", variantArt, keys);
    verify("items", collectibleArt, keys);
    verify("tools", toolArt, keys);
    assert(keys.size() == 999);
    assert(std::size(toolArt) == 9);
    for (const auto& v : catalog::kVariants) assert(lookup(variantArt, v.mod));
    std::set<uint32_t> items, weapons;
    for (const auto& i : catalog::kItems) items.insert(i.hash);
    for (const auto& w : catalog::kCatalog) weapons.insert(w.hash);
    for (const auto& b : collectibleArt) assert(items.count(uint32_t(b.row)));
    for (const auto& b : toolArt) assert(items.count(uint32_t(b.row)));
    for (const auto& b : weaponArt) assert(weapons.count(uint32_t(b.row)));
    std::printf("PASS %zu distinct keys\n", keys.size());
}
