#pragma once

#include <algorithm>
#include <cstdint>
#include <iterator>

namespace flintlock {
// COR-eligible Marksmanship items with gun subskill 1 in the server item tables.
// Keep the native gun/ammo split so bolts and crossbows cannot enter these menus.
inline int source_slot(std::uint16_t item, std::uint32_t destination) noexcept
{
    static constexpr std::uint16_t guns[] = {
        17210, 17222, 17250, 17257, 17258, 17259, 17260, 17261, 17262, 17263, 17271, 17272,
        17273, 17274, 17275, 18146, 18687, 18702, 18703, 18704, 18705, 18706, 18710, 18711,
        18715, 18716, 18720, 18737, 18937, 18938, 18939, 18940, 18987, 19007, 19076, 19096,
        19191, 19192, 19206, 19207, 19217, 19218, 19221, 19224, 19225, 19226, 19227, 19234,
        19235, 19267, 19268, 19392, 19393, 19394, 19395, 19396, 19410, 19469, 19530, 19531,
        19532, 19533, 19547, 19608, 19609, 19610, 19611, 19628, 19645, 19706, 19707, 19708,
        19709, 19726, 19731, 19732, 19735, 19736, 19740, 19743, 19744, 19818, 19835, 19866,
        19944, 19945, 19946, 19947, 19964, 21262, 21263, 21264, 21265, 21268, 21269, 21272,
        21273, 21274, 21275, 21276, 21278, 21279, 21280, 21281, 21282, 21283, 21284, 21285,
        21286, 21287, 21288, 21289, 21290, 21291, 21292, 21293, 21294, 21476, 21482, 21483,
        21484, 21485, 22134, 22135, 22136, 22141, 22142, 22143, 22153, 22154,
    };
    static constexpr std::uint16_t bullets[] = {
        17312, 17340, 17343, 18235, 18723, 19180, 19199, 19228, 19229, 19802, 21296, 21325,
        21326, 21328, 21330, 21331, 21333, 21334, 21335, 21336, 21339,
    };
    if (destination <= 1 && std::binary_search(std::begin(guns), std::end(guns), item))
        return 2;
    if (destination == 2 && std::binary_search(std::begin(bullets), std::end(bullets), item))
        return 3;
    return -1;
}
} // namespace flintlock
