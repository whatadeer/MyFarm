// Host-native tests for core/gear: weapon/armour tables, damage formulas,
// bosses and the Heartwood Warden's phases (rpg.md phase 4).
#include "core/gear.h"

#include <cmath>

#include "minitest.h"

using namespace core::rpg;

static void test_weapon_ladder_climbs() {
    const core::ItemId ladder[] = {kRpgWoodSword, kRpgStoneSword, kRpgCopperSword,
                                   kRpgGoldSword, kRpgRubyBlade};
    for (int i = 1; i < 5; i++) {
        CHECK(weaponDef(ladder[i]).damage > weaponDef(ladder[i - 1]).damage);
        CHECK(weaponDef(ladder[i]).combatReq > weaponDef(ladder[i - 1]).combatReq);
    }
    CHECK(weaponDef(kRpgWoodSword).combatReq == 1);
    // Today's attackSwing rule survives: axe/pickaxe 2, anything else 1.
    CHECK(weaponDef(core::kItemAxe).damage == 2);
    CHECK(weaponDef(core::kItemPickaxe).damage == 2);
    CHECK(weaponDef(core::kItemBerries).damage == 1);
    CHECK(weaponDef(core::kItemNone).damage == 1);
    CHECK(!isWeapon(core::kItemNone) && isWeapon(kRpgGoldSword));
}

static void test_gem_blades_carry_their_school() {
    CHECK(weaponDef(kRpgEmeraldBlade).school == School::Bloom);
    CHECK(weaponDef(kRpgDiamondBlade).school == School::Frost);
    CHECK(weaponDef(kRpgRubyBlade).school == School::Ember);
    CHECK(weaponDef(kRpgAmethystBlade).school == School::Hollow);
    CHECK(weaponDef(kRpgGoldSword).school == School::None);
}

static void test_wield_gates() {
    CHECK(canWield(kRpgWoodSword, 1));
    CHECK(!canWield(kRpgStoneSword, 7));
    CHECK(canWield(kRpgStoneSword, 8));
    CHECK(!canWield(kRpgAmethystBlade, 59));
    CHECK(canWield(kRpgAmethystBlade, 60));
}

static void test_equip_slots() {
    Loadout l;
    CHECK(equip(l, kRpgWoolHood, 1) == core::kItemNone);
    CHECK(equip(l, kRpgWoolCoat, 1) == core::kItemNone);
    CHECK(equip(l, kRpgWoolBoots, 1) == core::kItemNone);
    CHECK(totalDefense(l, false) == 4);
    CHECK(std::fabs(totalInsulation(l) - 0.6f) < 0.001f);
    // Too low for copper: refused, handed back.
    CHECK(equip(l, kRpgCopperMail, 14) == kRpgCopperMail);
    CHECK(l.slot[1] == kRpgWoolCoat);
    // Swap: the coat comes back.
    CHECK(equip(l, kRpgCopperMail, 15) == kRpgWoolCoat);
    CHECK(totalDefense(l, false) == 1 + 3 + 1);
    CHECK(totalDefense(l, true) == 5 + kIronskinDefense);
    // Not armour.
    CHECK(equip(l, core::kItemWood, 99) == core::kItemWood);
    Loadout crystal;
    equip(crystal, kRpgCrystalHelm, 99);
    equip(crystal, kRpgCrystalPlate, 99);
    equip(crystal, kRpgCrystalBoots, 99);
    CHECK(totalDefense(crystal, false) == 14);
}

static void test_damage_taken() {
    CHECK(damageTaken(2, 0) == 2);
    CHECK(damageTaken(1, 14) == 1); // never below 1
    CHECK(damageTaken(4, 10) == 2);
    CHECK(damageTaken(4, 14) == 2); // 1.67 rounds to 2
    CHECK(damageTaken(4, 30) == 1);
    CHECK(damageTaken(0, 0) == 0);
}

static void test_boss_damage() {
    // Plain steel: flat defense.
    CHECK(damageToBoss(Boss::Rimefang, 4, School::None) == 2);
    CHECK(damageToBoss(Boss::Rimefang, 1, School::None) == 1);
    // Weakness doubles.
    CHECK(damageToBoss(Boss::Rimefang, 7, School::Ember) == 10);
    // Own school halves.
    CHECK(damageToBoss(Boss::Rimefang, 7, School::Frost) == 2);
    CHECK(damageToBoss(Boss::Thornmother, 1, School::Bloom) == 1);
    // Each biome boss drops its own shard and its school's capstone glyph.
    CHECK(bossDef(Boss::Thornmother).shard == kRpgHeartShardBloom);
    CHECK(bossDef(Boss::HollowKing).glyphSeed == glyphSeedFor(kSpellMirrorBind));
    CHECK(bossDef(Boss::Cinderhorn).glyphSeed == glyphSeedFor(kSpellPhoenixAsh));
    for (int i = 1; i < 4; i++)
        CHECK(bossDef(static_cast<Boss>(i)).hp > bossDef(static_cast<Boss>(i - 1)).hp);
}

static void test_warden_phases() {
    int hp = bossDef(Boss::HeartwoodWarden).hp;
    CHECK(hp == 240);
    CHECK(wardenPhase(hp) == 0);
    CHECK(wardenPhaseSchool(0) == School::Bloom);
    // Wrong school / plain steel does nothing.
    CHECK(damageToWarden(hp, 10, School::None) == 0);
    CHECK(damageToWarden(hp, 10, School::Frost) == 0);
    CHECK(damageToWarden(hp, 10, School::Bloom) == 10);
    // A big hit can't spill into the next phase.
    CHECK(damageToWarden(190, 50, School::Bloom) == 10);
    CHECK(wardenPhase(180) == 1);
    CHECK(damageToWarden(180, 5, School::Frost) == 5);
    CHECK(wardenPhase(60) == 3);
    CHECK(wardenPhaseSchool(3) == School::Hollow);
    CHECK(damageToWarden(10, 50, School::Hollow) == 10);
    CHECK(damageToWarden(0, 50, School::Hollow) == 0);
}

int main() {
    printf("test_gear:\n");
    RUN(test_weapon_ladder_climbs);
    RUN(test_gem_blades_carry_their_school);
    RUN(test_wield_gates);
    RUN(test_equip_slots);
    RUN(test_damage_taken);
    RUN(test_boss_damage);
    RUN(test_warden_phases);
    printf("%d checks, %d failures\n", mt_checks, mt_failures);
    return mt_failures ? 1 : 0;
}
