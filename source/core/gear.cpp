#include "core/gear.h"

namespace core {
namespace rpg {

namespace {

const WeaponDef kBareHands = {kItemNone, "Bare Hands", 1, 0.40f, 0.9f, 1, School::None};

const WeaponDef kWeapons[] = {
    // Existing tools double as weapons (today's attackSwing rule).
    {kItemAxe, "Axe", 2, 0.40f, 0.9f, 1, School::None},
    {kItemPickaxe, "Pickaxe", 2, 0.40f, 0.9f, 1, School::None},
    // The ladder: wood -> stone -> copper -> gold -> gem.
    {kRpgWoodSword, "Wood Sword", 2, 0.38f, 0.9f, 1, School::None},
    {kRpgStoneSword, "Stone Sword", 3, 0.42f, 0.9f, 8, School::None},
    {kRpgCopperSword, "Copper Sword", 4, 0.38f, 1.0f, 20, School::None},
    {kRpgGoldSword, "Gold Sword", 5, 0.34f, 1.0f, 40, School::None},
    {kRpgEmeraldBlade, "Emerald Blade", 7, 0.30f, 1.2f, 60, School::Bloom},
    {kRpgDiamondBlade, "Diamond Blade", 7, 0.30f, 1.2f, 60, School::Frost},
    {kRpgRubyBlade, "Ruby Blade", 7, 0.30f, 1.2f, 60, School::Ember},
    {kRpgAmethystBlade, "Amethyst Blade", 7, 0.30f, 1.2f, 60, School::Hollow},
};

const ArmourDef kArmour[] = {
    // Wool: weak plate, warm - the Snowlands kit.
    {kRpgWoolHood, "Wool Hood", ArmourSlot::Helm, 1, 0.15f, 1},
    {kRpgWoolCoat, "Wool Coat", ArmourSlot::Body, 2, 0.30f, 1},
    {kRpgWoolBoots, "Wool Boots", ArmourSlot::Boots, 1, 0.15f, 1},
    // Copper.
    {kRpgCopperHelm, "Copper Helm", ArmourSlot::Helm, 2, 0.05f, 15},
    {kRpgCopperMail, "Copper Mail", ArmourSlot::Body, 3, 0.10f, 15},
    {kRpgCopperBoots, "Copper Boots", ArmourSlot::Boots, 2, 0.05f, 15},
    // Gold.
    {kRpgGoldHelm, "Gold Helm", ArmourSlot::Helm, 3, 0.05f, 35},
    {kRpgGoldPlate, "Gold Plate", ArmourSlot::Body, 4, 0.10f, 35},
    {kRpgGoldBoots, "Gold Boots", ArmourSlot::Boots, 3, 0.05f, 35},
    // Crystal (gem tier).
    {kRpgCrystalHelm, "Crystal Helm", ArmourSlot::Helm, 4, 0.10f, 55},
    {kRpgCrystalPlate, "Crystal Plate", ArmourSlot::Body, 6, 0.15f, 55},
    {kRpgCrystalBoots, "Crystal Boots", ArmourSlot::Boots, 4, 0.10f, 55},
};

const BossDef kBosses[kBossCount] = {
    {"Thornmother", School::Bloom, School::Ember, Climate::Meadow, 60, 2, 0, 15, 300,
     kRpgHeartShardBloom, kRpgGlyphSeedFirst + kSpellVerdantBurst},
    {"Rimefang", School::Frost, School::Ember, Climate::Snow, 90, 3, 2, 30, 450,
     kRpgHeartShardFrost, kRpgGlyphSeedFirst + kSpellBlizzard},
    {"Cinderhorn", School::Ember, School::Frost, Climate::Pine, 120, 3, 3, 45, 600,
     kRpgHeartShardEmber, kRpgGlyphSeedFirst + kSpellPhoenixAsh},
    {"The Hollow King", School::Hollow, School::Bloom, Climate::Fall, 160, 4, 4, 60, 800,
     kRpgHeartShardHollow, kRpgGlyphSeedFirst + kSpellMirrorBind},
    {"Heartwood Warden", School::None, School::None, Climate::Meadow, 4 * kWardenPhaseHp, 4,
     0, 75, 2000, kItemNone, kItemNone},
};

} // namespace

const WeaponDef& weaponDef(ItemId item) {
    for (const WeaponDef& w : kWeapons)
        if (w.item == item) return w;
    return kBareHands;
}

bool isWeapon(ItemId item) {
    for (const WeaponDef& w : kWeapons)
        if (w.item == item) return true;
    return false;
}

bool canWield(ItemId item, int combatLevel) { return combatLevel >= weaponDef(item).combatReq; }

const ArmourDef* armourDef(ItemId item) {
    for (const ArmourDef& a : kArmour)
        if (a.item == item) return &a;
    return nullptr;
}

ItemId equip(Loadout& l, ItemId item, int combatLevel) {
    const ArmourDef* a = armourDef(item);
    if (!a || combatLevel < a->combatReq) return item;
    ItemId& slot = l.slot[static_cast<int>(a->slot)];
    ItemId old = slot;
    slot = item;
    return old;
}

int totalDefense(const Loadout& l, bool ironskin) {
    int d = 0;
    for (ItemId it : l.slot)
        if (const ArmourDef* a = armourDef(it)) d += a->defense;
    if (ironskin) d += kIronskinDefense;
    return d;
}

float totalInsulation(const Loadout& l) {
    float f = 0.0f;
    for (ItemId it : l.slot)
        if (const ArmourDef* a = armourDef(it)) f += a->insulation;
    return f > kInsulationCap ? kInsulationCap : f;
}

int damageTaken(int raw, int defense) {
    if (raw <= 0) return 0;
    if (defense < 0) defense = 0;
    int den = kDamageDefenseScale + defense;
    int dmg = (raw * kDamageDefenseScale * 2 + den) / (2 * den); // round to nearest
    return dmg < 1 ? 1 : dmg;
}

const BossDef& bossDef(Boss b) { return kBosses[static_cast<int>(b)]; }

int damageToBoss(Boss b, int raw, School hitSchool) {
    if (raw <= 0) return 0;
    const BossDef& d = bossDef(b);
    int dmg = raw - d.defense;
    if (dmg < 1) dmg = 1;
    if (hitSchool != School::None) {
        if (hitSchool == d.weakness) dmg *= kWeaknessMul;
        else if (hitSchool == d.school) dmg /= 2;
    }
    return dmg < 1 ? 1 : dmg;
}

int wardenPhase(int hpRemaining) {
    int lost = 4 * kWardenPhaseHp - hpRemaining;
    if (lost < 0) lost = 0;
    int p = lost / kWardenPhaseHp;
    return p > 3 ? 3 : p;
}

School wardenPhaseSchool(int phase) { return static_cast<School>(phase < 0 ? 0 : (phase > 3 ? 3 : phase)); }

int damageToWarden(int hpRemaining, int raw, School hitSchool) {
    if (raw <= 0 || hpRemaining <= 0) return 0;
    int phase = wardenPhase(hpRemaining);
    if (hitSchool != wardenPhaseSchool(phase)) return 0;
    // A phase's last hit can't spill into the next one: each school must
    // land on its own.
    int floorHp = (3 - phase) * kWardenPhaseHp;
    int room = hpRemaining - floorHp;
    return raw < room ? raw : room;
}

} // namespace rpg
} // namespace core
