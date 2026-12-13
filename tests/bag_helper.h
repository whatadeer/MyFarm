#pragma once

#include <initializer_list>

#include "core/inventory.h"

// Builds an Inventory holding the given stacks (tests only).
inline core::Inventory bagOf(std::initializer_list<core::ItemStack> stacks) {
    core::Inventory inv;
    for (const core::ItemStack& s : stacks) inv.add(s.item, s.count);
    return inv;
}
