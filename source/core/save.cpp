#include "core/save.h"

#include <cstring>

namespace core {

namespace {

constexpr char kMagic[4] = {'M', 'Y', 'F', 'M'};
// v17: same layout as v16, but the RPG items moved up four numbers to make
// room for the Candy Cane..Fine Rod range (see ByteReader::item).
// v16: the survival RPG - five new skills, HP, Fullness/Warmth/buffs,
// armour, magic, the spirit village, Sap Taps, mine satchels (one block at
// the end of the stream), plus glyph-soil bits in each tile's tilled byte.
// v15: any number of clones (a count, then each clone).
// v14: the clone's work spot (home) and last-worked time, for catch-up.
// v13: Mycology (10th skill) - mushroom foraging split out of Foraging.
// Old saves keep their Foraging XP whole; Mycology starts undiscovered.
// v12: Athletics + Swimming (skills 8-9) and the stamina pool.
// v11: the tool bar - tools move out of the general inventory grid into
// their own fixed ToolBelt slots (see inventory.h). v10: the Clone Mirror.
// v9: building-interior registry. v8: the Building skill (7th skill slot).
// v7 added the bed-sleep clock offset. Backward compatible down to v6:
// older saves load with the missing fields zeroed/empty instead of being
// treated as "not found" - worlds are big enough now that wiping them
// over an added field would be rude.
constexpr uint8_t kVersion = 17;
constexpr uint8_t kMinVersion = 6;

class ByteWriter {
public:
    void u8(uint8_t v) { bytes_.push_back(v); }

    void u32(uint32_t v) {
        for (int i = 0; i < 4; i++) bytes_.push_back(static_cast<uint8_t>(v >> (i * 8)));
    }

    void i32(int32_t v) { u32(static_cast<uint32_t>(v)); }
    void u16(uint16_t v) {
        u8(static_cast<uint8_t>(v & 0xFF));
        u8(static_cast<uint8_t>(v >> 8));
    }
    void u64(uint64_t v) { i64(static_cast<int64_t>(v)); }

    void i64(int64_t v) {
        u32(static_cast<uint32_t>(static_cast<uint64_t>(v) & 0xFFFFFFFFu));
        u32(static_cast<uint32_t>(static_cast<uint64_t>(v) >> 32));
    }

    void f32(float v) {
        uint32_t bits;
        std::memcpy(&bits, &v, sizeof(bits));
        u32(bits);
    }

    void raw(const char* data, size_t n) {
        for (size_t i = 0; i < n; i++) bytes_.push_back(static_cast<uint8_t>(data[i]));
    }

    std::vector<uint8_t> take() { return std::move(bytes_); }

private:
    std::vector<uint8_t> bytes_;
};

// v16 numbered the RPG items from here, for as many as there are now.
constexpr uint32_t kV16RpgFirst = kItemCandyCane;
constexpr uint32_t kV16RpgShift = kItemRpgFirst - kItemCandyCane;
constexpr uint32_t kV16RpgCount = 82;
static_assert(kV16RpgShift == 4, "the v16 shift is fixed: add new items after the RPG range");

class ByteReader {
public:
    explicit ByteReader(const std::vector<uint8_t>& bytes) : bytes_(bytes) {}

    void setVersion(uint8_t version) { version_ = version; }

    // Every stored item number goes through here, so old numbering is
    // translated in one place.
    ItemId item() {
        uint32_t id = u32();
        if (version_ == 16 && id >= kV16RpgFirst && id < kV16RpgFirst + kV16RpgCount) id += kV16RpgShift;
        return static_cast<ItemId>(id);
    }

    bool ok() const { return ok_; }

    uint8_t u8() {
        if (pos_ + 1 > bytes_.size()) {
            ok_ = false;
            return 0;
        }
        return bytes_[pos_++];
    }

    uint32_t u32() {
        if (pos_ + 4 > bytes_.size()) {
            ok_ = false;
            return 0;
        }
        uint32_t v = 0;
        for (int i = 0; i < 4; i++) v |= static_cast<uint32_t>(bytes_[pos_++]) << (i * 8);
        return v;
    }

    int32_t i32() { return static_cast<int32_t>(u32()); }
    uint16_t u16() {
        uint16_t lo = u8();
        return static_cast<uint16_t>(lo | (u8() << 8));
    }
    uint64_t u64() { return static_cast<uint64_t>(i64()); }

    int64_t i64() {
        uint32_t lo = u32();
        uint32_t hi = u32();
        return static_cast<int64_t>((static_cast<uint64_t>(hi) << 32) | lo);
    }

    float f32() {
        uint32_t bits = u32();
        float v;
        std::memcpy(&v, &bits, sizeof(v));
        return v;
    }

private:
    const std::vector<uint8_t>& bytes_;
    size_t pos_ = 0;
    uint8_t version_ = kVersion;
    bool ok_ = true;
};

void writeTile(ByteWriter& w, const Tile& t) {
    w.u8(static_cast<uint8_t>(t.terrain));
    // v16 packs enchanted/quickened into the tilled byte. Older saves only
    // ever wrote 0/1 here, so the bit reads work for every version.
    w.u8(static_cast<uint8_t>((t.tilled ? 1 : 0) | (t.enchanted ? 2 : 0) | (t.quickened ? 4 : 0)));
    w.u8(t.hasCrop ? 1 : 0);
    w.u8(t.watered ? 1 : 0);
    w.u8(t.cropSpeciesId);
    w.i64(t.timestamp);
    w.u8(static_cast<uint8_t>(t.decoration));
    w.u8(t.decoTier);
    w.u8(t.depleted ? 1 : 0);
    w.u8(static_cast<uint8_t>(t.placed));
}

void readTile(ByteReader& r, Tile* t) {
    t->terrain = static_cast<Terrain>(r.u8());
    uint8_t soil = r.u8();
    t->tilled = (soil & 1) != 0;
    t->enchanted = (soil & 2) != 0;
    t->quickened = (soil & 4) != 0;
    t->hasCrop = r.u8() != 0;
    t->watered = r.u8() != 0;
    t->cropSpeciesId = r.u8();
    t->timestamp = r.i64();
    t->decoration = static_cast<Decoration>(r.u8());
    t->decoTier = r.u8();
    t->depleted = r.u8() != 0;
    t->placed = static_cast<Placed>(r.u8());
}

void writeInventory(ByteWriter& w, const Inventory& inv) {
    for (int i = 0; i < Inventory::slotCount(); i++) {
        const ItemStack& s = inv.slot(i);
        w.u32(s.item);
        w.u32(s.count);
    }
}

void readInventory(ByteReader& r, Inventory* inv) {
    for (int i = 0; i < Inventory::slotCount(); i++) {
        ItemId item = r.item();
        uint16_t count = static_cast<uint16_t>(r.u32());
        inv->setSlot(i, item, count);
    }
}

void writeToolBelt(ByteWriter& w, const ToolBelt& belt) {
    for (int i = 0; i < ToolBelt::slotCount(); i++) {
        const ItemStack& s = belt.slot(i);
        w.u32(s.item);
        w.u32(s.count);
    }
}

void readToolBelt(ByteReader& r, ToolBelt* belt) {
    for (int i = 0; i < ToolBelt::slotCount(); i++) {
        ItemId item = r.item();
        uint16_t count = static_cast<uint16_t>(r.u32());
        belt->setSlot(i, item, count);
    }
}

// Pre-v11 saves kept tools sitting in the general inventory grid. Pull any
// out into their new dedicated slots so old saves don't just lose them.
void migrateToolsFromGrid(Inventory* inv, ToolBelt* belt) {
    for (int i = 0; i < Inventory::slotCount(); i++) {
        const ItemStack& s = inv->slot(i);
        if (s.item != kItemNone && isToolItem(s.item)) {
            belt->add(s.item);
            inv->setSlot(i, kItemNone, 0);
        }
    }
}

// --- v16: the survival RPG, one block at the end of the stream -------------
void writeRpg(ByteWriter& w, const GameState& s) {
    for (int i = kSkillCountV13; i < kSkillCount; i++) w.u32(s.skillXp[i]);
    w.u8(s.hp);
    const rpg::SurvivalState& v = s.survival;
    for (float f : {v.fullness, v.warmth, v.starveT, v.freezeT, v.regenT, v.warmedSec,
                    v.chillWardSec, v.staminaTonicSec, v.ironskinSec, v.swiftSec,
                    v.nightWardSec, v.preserveSec, v.wetSec})
        w.f32(f);
    w.u16(v.preservePct);
    w.u8(v.returnCharm ? 1 : 0);
    w.u8(v.phoenixPct);
    for (ItemId a : s.armour.slot) w.u32(a);
    const rpg::MagicState& m = s.magic;
    w.f32(m.sap);
    w.u8(m.schoolsUnlocked);
    w.u8(m.bossesDefeated);
    for (uint8_t h : m.harvests) w.u8(h);
    w.u8(m.sapBonusUses);
    for (int64_t t : m.bossLastKill) w.i64(t);
    w.u8(m.heartAwakened ? 1 : 0);
    w.i32(m.stokeCharges);
    const rpg::VillageState& vil = s.village;
    for (uint8_t l : vil.lessonsTaught) w.u8(l);
    w.u64(vil.taughtRecipes);
    w.u8(vil.blueprints);
    w.u32(static_cast<uint32_t>(vil.spirits.size()));
    for (const rpg::Spirit& sp : vil.spirits) {
        w.u8(static_cast<uint8_t>(sp.kind));
        w.u32(sp.seed);
        w.u8(sp.trust);
        w.i64(sp.nextRequestAt);
        w.i32(sp.homeX);
        w.i32(sp.homeY);
    }
    w.u32(static_cast<uint32_t>(s.sapTaps.size()));
    for (const SapTapData& t : s.sapTaps) {
        w.i32(t.x);
        w.i32(t.y);
        w.i64(t.lastCollectedAt);
    }
    w.u32(static_cast<uint32_t>(s.mineSatchels.size()));
    for (const MineSatchel& sa : s.mineSatchels) {
        w.u16(sa.floor);
        w.u8(sa.x);
        w.u8(sa.y);
        writeInventory(w, sa.items);
    }
}

bool readRpg(ByteReader& r, GameState* s) {
    for (int i = kSkillCountV13; i < kSkillCount; i++) s->skillXp[i] = r.u32();
    s->hp = r.u8();
    rpg::SurvivalState& v = s->survival;
    for (float* f : {&v.fullness, &v.warmth, &v.starveT, &v.freezeT, &v.regenT, &v.warmedSec,
                     &v.chillWardSec, &v.staminaTonicSec, &v.ironskinSec, &v.swiftSec,
                     &v.nightWardSec, &v.preserveSec, &v.wetSec})
        *f = r.f32();
    v.preservePct = r.u16();
    v.returnCharm = r.u8() != 0;
    v.phoenixPct = r.u8();
    for (ItemId& a : s->armour.slot) a = r.item();
    rpg::MagicState& m = s->magic;
    m.sap = r.f32();
    m.schoolsUnlocked = r.u8();
    m.bossesDefeated = r.u8();
    for (uint8_t& h : m.harvests) h = r.u8();
    m.sapBonusUses = r.u8();
    for (int64_t& t : m.bossLastKill) t = r.i64();
    m.heartAwakened = r.u8() != 0;
    m.stokeCharges = static_cast<int16_t>(r.i32());
    rpg::VillageState& vil = s->village;
    for (uint8_t& l : vil.lessonsTaught) l = r.u8();
    vil.taughtRecipes = r.u64();
    vil.blueprints = r.u8();
    uint32_t spirits = r.u32();
    if (!r.ok() || spirits > 10000) return false;
    for (uint32_t i = 0; i < spirits; i++) {
        rpg::Spirit sp;
        sp.kind = static_cast<rpg::SpiritKind>(r.u8());
        sp.seed = r.u32();
        sp.trust = r.u8();
        sp.nextRequestAt = r.i64();
        sp.homeX = r.i32();
        sp.homeY = r.i32();
        if (!r.ok()) return false;
        vil.spirits.push_back(sp);
    }
    uint32_t taps = r.u32();
    if (!r.ok()) return false;
    for (uint32_t i = 0; i < taps; i++) {
        SapTapData t;
        t.x = r.i32();
        t.y = r.i32();
        t.lastCollectedAt = r.i64();
        if (!r.ok()) return false;
        s->sapTaps.push_back(t);
    }
    uint32_t satchels = r.u32();
    if (!r.ok()) return false;
    for (uint32_t i = 0; i < satchels; i++) {
        MineSatchel sa;
        sa.floor = r.u16();
        sa.x = r.u8();
        sa.y = r.u8();
        readInventory(r, &sa.items);
        if (!r.ok()) return false;
        s->mineSatchels.push_back(sa);
    }
    return r.ok();
}

} // namespace

std::vector<uint8_t> serializeSave(const GameState& state) {
    ByteWriter w;
    w.raw(kMagic, 4);
    w.u8(kVersion);

    w.u32(state.worldSeed);
    w.f32(state.playerPos.x);
    w.f32(state.playerPos.y);
    w.u8(static_cast<uint8_t>(state.facing));

    w.u8(state.home.set ? 1 : 0);
    w.i32(state.home.x);
    w.i32(state.home.y);
    w.u8(state.hasLastFieldPos ? 1 : 0);
    w.f32(state.lastFieldPos.x);
    w.f32(state.lastFieldPos.y);
    w.i64(state.clockOffset); // v7+

    for (int i = 0; i < kSkillCountV13; i++) w.u32(state.skillXp[i]);
    w.f32(state.stamina); // v12+

    writeInventory(w, state.inventory);
    writeToolBelt(w, state.toolBelt); // v11+

    w.u32(static_cast<uint32_t>(state.animals.size()));
    for (const TamedAnimal& a : state.animals) {
        w.u8(static_cast<uint8_t>(a.species));
        w.u8(a.variant);
        w.i32(a.homeX);
        w.i32(a.homeY);
        w.i64(a.tamedAt);
        w.i64(a.lastCollectedAt);
    }

    w.u32(static_cast<uint32_t>(state.chests.size()));
    for (const ChestData& c : state.chests) {
        w.i32(c.x);
        w.i32(c.y);
        writeInventory(w, c.items);
    }

    w.u32(static_cast<uint32_t>(state.hives.size()));
    for (const HiveData& hv : state.hives) {
        w.i32(hv.x);
        w.i32(hv.y);
        w.i64(hv.lastCollectedAt);
    }

    w.u32(static_cast<uint32_t>(state.groundItems.size()));
    for (const GroundItem& g : state.groundItems) {
        w.i32(g.x);
        w.i32(g.y);
        w.u32(g.item);
        w.u32(g.count);
    }

    w.u32(static_cast<uint32_t>(state.interiors.size())); // v9+
    for (const InteriorData& in : state.interiors) {
        w.i32(in.bx);
        w.i32(in.by);
        w.u8(in.kind);
        w.u8(in.wl);
        w.u8(in.wr);
        w.u8(in.h);
    }

    w.u32(static_cast<uint32_t>(state.clones.size())); // v15+ (v10-14: one u8 flag)
    for (const CloneData& cl : state.clones) {
        w.f32(cl.pos.x);
        w.f32(cl.pos.y);
        w.u8(cl.task);
        w.f32(cl.home.x);
        w.f32(cl.home.y);
        w.i64(cl.lastTick);
    }

    std::vector<const Chunk*> dirty = state.world.dirtyChunks();
    w.u32(static_cast<uint32_t>(dirty.size()));
    for (const Chunk* chunk : dirty) {
        w.i32(chunk->coord.cx);
        w.i32(chunk->coord.cy);
        for (const Tile& t : chunk->tiles) writeTile(w, t);
    }

    writeRpg(w, state); // v16+

    return w.take();
}

bool deserializeSave(const std::vector<uint8_t>& bytes, GameState* outState) {
    ByteReader r(bytes);

    char magic[4];
    for (char& c : magic) c = static_cast<char>(r.u8());
    uint8_t version = r.u8();
    if (!r.ok()) return false;
    if (std::memcmp(magic, kMagic, 4) != 0) return false;
    if (version < kMinVersion || version > kVersion) return false;
    r.setVersion(version);

    uint32_t seed = r.u32();
    GameState state(seed);

    state.playerPos.x = r.f32();
    state.playerPos.y = r.f32();
    state.facing = static_cast<Facing>(r.u8());

    state.home.set = r.u8() != 0;
    state.home.x = r.i32();
    state.home.y = r.i32();
    state.hasLastFieldPos = r.u8() != 0;
    state.lastFieldPos.x = r.f32();
    state.lastFieldPos.y = r.f32();
    state.clockOffset = version >= 7 ? r.i64() : 0;

    // Skill-slot count per era: v13 added Mycology (10), v12 added
    // Athletics/Swimming (9), v8 added Building (7), v6-v7 the original six.
    int skillsInFile = version >= 13 ? kSkillCountV13
                       : version >= 12 ? 9
                       : version >= 8  ? 7
                                       : 6;
    for (int i = 0; i < skillsInFile; i++) state.skillXp[i] = r.u32();
    state.stamina = version >= 12 ? r.f32() : kStaminaBase;

    readInventory(r, &state.inventory);
    if (version >= 11) {
        readToolBelt(r, &state.toolBelt);
    } else {
        migrateToolsFromGrid(&state.inventory, &state.toolBelt);
    }

    uint32_t animalCount = r.u32();
    if (!r.ok()) return false;
    for (uint32_t i = 0; i < animalCount; i++) {
        TamedAnimal a;
        a.species = static_cast<AnimalSpecies>(r.u8());
        a.variant = r.u8();
        a.homeX = r.i32();
        a.homeY = r.i32();
        a.tamedAt = r.i64();
        a.lastCollectedAt = r.i64();
        if (!r.ok()) return false;
        state.animals.push_back(a);
    }

    uint32_t chestCount = r.u32();
    if (!r.ok()) return false;
    for (uint32_t i = 0; i < chestCount; i++) {
        ChestData c;
        c.x = r.i32();
        c.y = r.i32();
        readInventory(r, &c.items);
        if (!r.ok()) return false;
        state.chests.push_back(c);
    }

    uint32_t hiveCount = r.u32();
    if (!r.ok()) return false;
    for (uint32_t i = 0; i < hiveCount; i++) {
        HiveData hv;
        hv.x = r.i32();
        hv.y = r.i32();
        hv.lastCollectedAt = r.i64();
        if (!r.ok()) return false;
        state.hives.push_back(hv);
    }

    uint32_t groundCount = r.u32();
    if (!r.ok()) return false;
    for (uint32_t i = 0; i < groundCount; i++) {
        GroundItem g;
        g.x = r.i32();
        g.y = r.i32();
        g.item = r.item();
        g.count = static_cast<uint16_t>(r.u32());
        if (!r.ok()) return false;
        state.groundItems.push_back(g);
    }

    if (version >= 9) {
        uint32_t interiorCount = r.u32();
        if (!r.ok()) return false;
        for (uint32_t i = 0; i < interiorCount; i++) {
            InteriorData in;
            in.bx = r.i32();
            in.by = r.i32();
            in.kind = r.u8();
            in.wl = r.u8();
            in.wr = r.u8();
            in.h = r.u8();
            if (!r.ok()) return false;
            state.interiors.push_back(in);
        }
    }

    state.clones.clear();
    if (version >= 15) {
        uint32_t n = r.u32();
        if (!r.ok() || n > 0xFFFF) return false;
        for (uint32_t i = 0; i < n; i++) {
            CloneData cl;
            cl.pos.x = r.f32();
            cl.pos.y = r.f32();
            cl.task = r.u8();
            cl.home.x = r.f32();
            cl.home.y = r.f32();
            cl.lastTick = r.i64();
            if (!r.ok()) return false;
            state.clones.push_back(cl);
        }
    } else if (version >= 10) {
        // One optional clone: an exists flag, then its fields either way.
        CloneData cl;
        bool exists = r.u8() != 0;
        cl.pos.x = r.f32();
        cl.pos.y = r.f32();
        cl.task = r.u8();
        if (version >= 14) {
            cl.home.x = r.f32();
            cl.home.y = r.f32();
            cl.lastTick = r.i64();
        } else {
            cl.home = cl.pos;
            cl.lastTick = 0;
        }
        if (!r.ok()) return false;
        if (exists) state.clones.push_back(cl);
    }

    uint32_t chunkCount = r.u32();
    if (!r.ok()) return false;

    for (uint32_t c = 0; c < chunkCount; c++) {
        Chunk chunk;
        chunk.coord.cx = r.i32();
        chunk.coord.cy = r.i32();
        for (Tile& t : chunk.tiles) readTile(r, &t);
        if (!r.ok()) return false;
        state.world.setChunk(chunk);
    }

    if (version >= 16 && !readRpg(r, &state)) return false;

    *outState = std::move(state);
    return true;
}

} // namespace core
