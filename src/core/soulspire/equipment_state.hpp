#pragma once

#include "ranged_slots.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace vanacore::soulspire {

struct EquippedSlotSnapshot {
    bool equipped = false;
    std::uint8_t equip_slot = 0;
    std::uint8_t bag = 0;
    std::uint8_t inv_slot = 0;
    std::uint16_t item_id = 0;
    std::uint32_t quantity = 0;
    std::uint8_t status = 0;
};

struct OwnedScrollSnapshot {
    std::uint8_t bag = 0;
    std::uint8_t inv_slot = 0;
    std::uint16_t item_id = 0;
    std::uint32_t quantity = 0;
    std::uint8_t status = 0;
    bool bound = false;
    const char* element = "";
    const char* name = "";
    bool support = false;
};

struct RangedEquipmentSnapshot {
    bool active = false;
    std::uint8_t job = 0;
    std::uint8_t branch = 0;
    std::uint8_t effective_level = 0;
    EquippedSlotSnapshot main;
    EquippedSlotSnapshot sub;
    EquippedSlotSnapshot ranged;
    EquippedSlotSnapshot ammo;
    const char* focus_kind = "";
    const char* scroll_element = "";
    const char* scroll_name = "";
    bool scroll_support = false;
    bool scroll_bound = false;
    std::vector<OwnedScrollSnapshot> owned_scrolls;
    bool main_chakram = false;
    bool sub_chakram = false;
    bool legacy_ranged_chakram = false;
};

// Server-confirmed inventory and equipment shadow populated strictly from incoming
// 0x01E / 0x01F / 0x020 inventory packets and 0x050 equipment packets.
// Tracks exact (bag, inv_slot) bindings without mutating or reinterpreting game structs.
class EquipmentTracker {
public:
    static constexpr std::size_t kMaxBags = 18;
    static constexpr std::size_t kMaxSlots = 81; // 1..80 usable; 0 reserved
    static constexpr std::size_t kEquipSlots = 16;
    static constexpr std::uint8_t kStatusEquipped = 5;

    void clear() noexcept
    {
        for (auto& bag : bags_)
            bag.fill({});
        equipped_.fill({});
        observed_equipment_ = false;
    }

    void clear_equipment() noexcept
    {
        for (const auto& binding : equipped_)
            if (binding.equipped)
                bags_[binding.bag][binding.inv_slot].status = 0;
        equipped_.fill({});
        observed_equipment_ = true;
    }

    bool has_observed_equipment() const noexcept
    {
        return observed_equipment_;
    }

    void on_item_count(std::uint8_t bag, std::uint8_t slot, std::uint32_t quantity, std::uint8_t status) noexcept
    {
        if (bag >= kMaxBags || slot == 0u || slot >= kMaxSlots)
            return;
        auto& entry = bags_[bag][slot];
        entry.quantity = quantity;
        entry.status = status;
        if (quantity == 0u) {
            entry = {};
            unbind_location(bag, slot);
        }
    }

    void on_item_assign(std::uint8_t bag, std::uint8_t slot, std::uint16_t item_id,
                        std::uint32_t quantity, std::uint8_t status) noexcept
    {
        if (bag >= kMaxBags || slot == 0u || slot >= kMaxSlots)
            return;
        auto& entry = bags_[bag][slot];
        const std::uint16_t prev_id = entry.item_id;
        const std::uint8_t prev_status = entry.status;
        if (item_id == 0u || quantity == 0u) {
            entry = {};
            unbind_location(bag, slot);
            return;
        }
        entry.item_id = item_id;
        entry.quantity = quantity;
        entry.status = status;
        if ((prev_id != 0u && prev_id != item_id) || (prev_status == kStatusEquipped && status == 0u)) {
            unbind_location(bag, slot);
        }
    }

    void on_equip_slot(std::uint8_t equip_slot, std::uint8_t bag, std::uint8_t inv_slot) noexcept
    {
        if (equip_slot >= kEquipSlots)
            return;
        observed_equipment_ = true;
        if (inv_slot == 0u) {
            const auto& old = equipped_[equip_slot];
            if (old.equipped)
                bags_[old.bag][old.inv_slot].status = 0;
            equipped_[equip_slot] = {};
            return;
        }
        if (bag >= kMaxBags || inv_slot >= kMaxSlots)
            return;
        // An item at one exact (bag, inv_slot) cannot simultaneously occupy two equipment slots.
        for (std::size_t s = 0; s < kEquipSlots; ++s) {
            if (s != equip_slot && equipped_[s].equipped &&
                equipped_[s].bag == bag && equipped_[s].inv_slot == inv_slot) {
                equipped_[s] = {};
            }
        }
        equipped_[equip_slot] = {true, bag, inv_slot};
        if (bags_[bag][inv_slot].item_id != 0u) {
            bags_[bag][inv_slot].status = kStatusEquipped;
        }
    }

    EquippedSlotSnapshot slot_snapshot(std::uint8_t equip_slot) const noexcept
    {
        EquippedSlotSnapshot out{};
        out.equip_slot = equip_slot;
        if (equip_slot >= kEquipSlots)
            return out;
        const auto& b = equipped_[equip_slot];
        if (!b.equipped || b.bag >= kMaxBags || b.inv_slot == 0u || b.inv_slot >= kMaxSlots)
            return out;
        out.equipped = true;
        out.bag = b.bag;
        out.inv_slot = b.inv_slot;
        const auto& item = bags_[b.bag][b.inv_slot];
        out.item_id = item.item_id;
        out.quantity = item.quantity;
        out.status = item.status;
        return out;
    }

    // Used while drawing individual Equipment rows. Avoid building the full
    // inventory snapshot (and allocating a vector) for each visible scroll.
    bool available_scroll(std::uint8_t slot, std::uint16_t item) const noexcept
    {
        return available_scroll_spec(slot, item) != nullptr;
    }

    RangedEquipmentSnapshot ranged_snapshot(bool enabled, bool soul_known, std::uint8_t job,
                                            std::uint8_t branch, std::uint8_t effective_level) const
    {
        RangedEquipmentSnapshot out{};
        out.job = job;
        out.branch = branch;
        out.effective_level = effective_level;
        out.main = slot_snapshot(0);
        out.sub = slot_snapshot(1);
        out.ranged = slot_snapshot(2);
        out.ammo = slot_snapshot(3);
        out.active = enabled && soul_known && ranged_slots::is_ranged_rework_soul(job, branch, effective_level);
        if (!out.active)
            return out;

        if (ranged_slots::is_spellfletcher(job, branch, effective_level)) {
            if (out.sub.equipped)
                out.focus_kind = ranged_slots::spellfletcher_focus_kind(out.sub.item_id);
            for (std::uint8_t slot = 1u; slot < kMaxSlots; ++slot) {
                const auto& entry = bags_[0][slot];
                const auto* scroll = available_scroll_spec(slot, entry.item_id);
                if (!scroll)
                    continue;
                const bool bound = out.ranged.equipped && out.ranged.bag == 0 && out.ranged.inv_slot == slot;
                if (bound) {
                    out.scroll_element = scroll->element;
                    out.scroll_name = scroll->name;
                    out.scroll_support = scroll->support;
                    out.scroll_bound = true;
                }
                out.owned_scrolls.push_back({0u, slot, entry.item_id, entry.quantity, entry.status, bound,
                                             scroll->element, scroll->name, scroll->support});
            }
        } else if (ranged_slots::is_bladewheel(job, branch, effective_level)) {
            out.main_chakram = out.main.equipped && ranged_slots::is_bladewheel_chakram(out.main.item_id);
            out.sub_chakram = out.sub.equipped && ranged_slots::is_bladewheel_chakram(out.sub.item_id);
            out.legacy_ranged_chakram = out.ranged.equipped && ranged_slots::is_bladewheel_chakram(out.ranged.item_id);
        }
        return out;
    }

private:
    const ranged_slots::ScrollSpec* available_scroll_spec(std::uint8_t slot, std::uint16_t item) const noexcept
    {
        if (!slot || slot >= kMaxSlots)
            return nullptr;
        const auto& entry = bags_[0][slot];
        const auto& ranged = equipped_[2];
        const bool bound = ranged.equipped && ranged.bag == 0 && ranged.inv_slot == slot;
        if (entry.item_id != item || entry.quantity != 1 || (entry.status && !bound))
            return nullptr;
        return ranged_slots::spellfletcher_scroll(item);
    }

    struct InventorySlotEntry {
        std::uint16_t item_id = 0;
        std::uint32_t quantity = 0;
        std::uint8_t status = 0;
    };

    struct EquippedBinding {
        bool equipped = false;
        std::uint8_t bag = 0;
        std::uint8_t inv_slot = 0;
    };

    void unbind_location(std::uint8_t bag, std::uint8_t inv_slot) noexcept
    {
        for (auto& e : equipped_) {
            if (e.equipped && e.bag == bag && e.inv_slot == inv_slot)
                e = {};
        }
    }

    std::array<std::array<InventorySlotEntry, kMaxSlots>, kMaxBags> bags_{};
    std::array<EquippedBinding, kEquipSlots> equipped_{};
    bool observed_equipment_ = false;
};

} // namespace vanacore::soulspire
