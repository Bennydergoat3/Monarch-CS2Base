#include "features/visuals/chams.h"

#include "core/addresses.h"
#include "core/detour.h"
#include "core/log.h"
#include "core/pattern.h"
#include "features/visuals/materials.h"
#include "features/visuals/visuals.h"
#include "sdk/offsets.h"
#include "sdk/schema.h"

#include <windows.h>

namespace vsp::chams {

namespace {

using generate_fn = void(__fastcall*)(std::uintptr_t, std::uintptr_t, std::uintptr_t,
                                      std::uintptr_t);

generate_fn g_original = nullptr;
bool g_installed = false;
bool g_attempted = false;

std::uintptr_t g_system = 0;
std::uintptr_t g_local = 0;
std::uintptr_t g_weapon = 0;
std::uintptr_t g_arms = 0;
std::uintptr_t g_enemies[64]{};
int g_enemycount = 0;
std::uintptr_t g_allies[64]{};
int g_allycount = 0;

constexpr std::size_t k_primitive_size = 0x70;
constexpr std::size_t k_material_offset = 0x20;
constexpr std::size_t k_material_copy_offset = 0x28;
constexpr std::size_t k_color_offset = 0x50;

struct primitive_buffer {
    std::uintptr_t fixed_data;
    std::int32_t fixed_capacity;
    std::int32_t fixed_count;
    std::int32_t overflow_count;
    std::uint32_t reserved;
    std::uintptr_t overflow_data;
    std::int32_t overflow_capacity;
    std::uint32_t allocation_flags;
};

int total_count(const primitive_buffer& buffer) {
    if (buffer.fixed_count < 0 || buffer.overflow_count < 0) return -1;
    if (buffer.fixed_count > buffer.fixed_capacity) return -1;
    if (buffer.overflow_count > buffer.overflow_capacity) return -1;
    if (buffer.fixed_count && !buffer.fixed_data) return -1;
    if (buffer.overflow_count && !buffer.overflow_data) return -1;
    const int total = buffer.fixed_count + buffer.overflow_count;
    if (total > (1 << 20)) return -1;
    return total;
}

std::uintptr_t primitive_at(const primitive_buffer& buffer, int index) {
    if (index < 0) return 0;
    if (index < buffer.fixed_count) {
        return buffer.fixed_data + static_cast<std::size_t>(index) * k_primitive_size;
    }
    return buffer.overflow_data +
           static_cast<std::size_t>(index - buffer.fixed_count) * k_primitive_size;
}

void replace_primitive(std::uintptr_t primitive, std::uintptr_t material, ImU32 color) {
    if (!primitive || !material) return;
    visuals::write_bytes(primitive + k_material_offset, &material, sizeof(material));
    visuals::write_bytes(primitive + k_material_copy_offset, &material, sizeof(material));

    const auto packed = static_cast<std::uint32_t>(color);
    visuals::write_bytes(primitive + k_color_offset, &packed, sizeof(packed));
}

bool contains(const std::uintptr_t* list, int count, std::uintptr_t value) {
    for (int i = 0; i < count; ++i) {
        if (list[i] == value) return true;
    }
    return false;
}

void apply_layer(std::uintptr_t self, std::uintptr_t scene, std::uintptr_t view,
                 std::uintptr_t buffer_address, const visuals::cham_layer& layer,
                 bool overlay) {

    const int style = materials::with_through_walls(layer.material,
                                                    visuals::cfg().cham_through_walls);
    const std::uintptr_t material = materials::find(style);
    if (!material) return;

    primitive_buffer before{};
    if (!visuals::safe_copy(&before, buffer_address, sizeof(before))) return;
    const int prev = total_count(before);
    if (prev < 0) return;

    g_original(self, scene, view, buffer_address);

    primitive_buffer after{};
    if (!visuals::safe_copy(&after, buffer_address, sizeof(after))) return;
    const int now = total_count(after);
    if (now <= prev) return;

    for (int i = prev; i < now; ++i) {
        const std::uintptr_t primitive = primitive_at(after, i);
        replace_primitive(primitive, material, layer.color);
        if (!overlay) continue;

        const std::uint16_t flags = visuals::rd<std::uint16_t>(primitive + 0x62);
        const std::uint16_t next = static_cast<std::uint16_t>(flags | 0x8);
        visuals::write_bytes(primitive + 0x62, &next, sizeof(next));

        const std::int32_t order = visuals::rd<std::int32_t>(primitive + 0x58);
        if (order < 0x7FFFFFFF) {
            const std::int32_t bumped = order + 1;
            visuals::write_bytes(primitive + 0x58, &bumped, sizeof(bumped));
        }
    }
}

void apply_target(std::uintptr_t self, std::uintptr_t scene, std::uintptr_t view,
                  std::uintptr_t buffer, const visuals::cham_target& target) {
    if (!target.enabled) return;

    if (target.secondary.enabled) apply_layer(self, scene, view, buffer, target.secondary, false);
    if (target.primary.enabled) apply_layer(self, scene, view, buffer, target.primary, false);
    if (target.overlay.enabled) apply_layer(self, scene, view, buffer, target.overlay, true);
}

struct death_highlight {
    std::uintptr_t pawn = 0;
    std::uint32_t color = 0;
    unsigned long long until = 0;
};

constexpr int k_max_death_highlights = 4;
death_highlight g_death_highlights[k_max_death_highlights]{};

const visuals::cham_target* death_target_for(std::uintptr_t owner) {
    if (!owner) return nullptr;

    const unsigned long long now = GetTickCount64();

    for (int i = 0; i < k_max_death_highlights; ++i) {
        death_highlight& entry = g_death_highlights[i];
        if (entry.pawn != owner) continue;
        if (now > entry.until) {
            entry.pawn = 0;
            continue;
        }

        if (!materials::find(materials::flat)) return nullptr;

        static thread_local visuals::cham_target built{};
        built = visuals::cham_target{};
        built.enabled = true;

        built.primary.enabled = true;
        built.primary.material = materials::flat;
        built.primary.color = entry.color;
        built.primary.opacity = 100.0f;

        if (materials::find(materials::glow)) {
            built.overlay.enabled = true;
            built.overlay.material = materials::glow;
            built.overlay.color = entry.color;
            built.overlay.opacity = 100.0f;
        }

        return &built;
    }

    return nullptr;
}

const visuals::cham_target* item_target_for(std::uintptr_t owner) {
    const visuals::scene_state& st = visuals::state();
    if (!st.item_count) return nullptr;

    for (int i = 0; i < st.item_count; ++i) {
        if (st.items[i].entity != owner) continue;

        const visuals::settings& s = visuals::cfg();
        const visuals::cham_layer& layer = st.items[i].kind == 0   ? s.cham_c4
                                           : st.items[i].kind == 1 ? s.cham_weapon_drop
                                                                   : s.cham_grenade;
        if (!layer.enabled) return nullptr;

        static thread_local visuals::cham_target built{};
        built = visuals::cham_target{};
        built.enabled = true;
        built.primary = layer;
        return &built;
    }
    return nullptr;
}

const visuals::cham_target* target_for(std::uintptr_t owner) {
    if (!owner) return nullptr;

    const std::uintptr_t direct = owner;

    if (owner != g_local && owner != g_weapon && owner != g_arms &&
        !contains(g_enemies, g_enemycount, owner) && !contains(g_allies, g_allycount, owner)) {
        const std::uint32_t parent_handle = visuals::rd<std::uint32_t>(owner + off::entity::ownerentity);
        if (parent_handle) {
            const std::uintptr_t parent = visuals::entity_from_handle(g_system, parent_handle);
            if (parent && parent != owner) owner = parent;
        }
    }
    if (const visuals::cham_target* death = death_target_for(owner)) return death;
    if (const visuals::cham_target* item = item_target_for(owner)) return item;

    const visuals::settings& s = visuals::cfg();

    if (owner == g_local && direct != g_local) {
        if (s.cham_weapon.enabled) return &s.cham_weapon;
        if (s.cham_arms.enabled) return &s.cham_arms;
        return nullptr;
    }
    if (owner == g_local) return &s.cham_local;
    if (owner == g_weapon) return &s.cham_weapon;
    if (owner == g_arms) return &s.cham_arms;

    const auto ragdoll = [&](const visuals::cham_target& live) -> const visuals::cham_target& {
        if (!s.cham_ragdoll.enabled) return live;
        const int health = visuals::rd<int>(owner + off::entity::health);
        const std::uint8_t life = visuals::rd<std::uint8_t>(owner + off::entity::lifestate);
        if (health <= 0 || life != 0) return s.cham_ragdoll;
        return live;
    };

    if (contains(g_enemies, g_enemycount, owner)) return &ragdoll(s.cham_enemy);
    if (contains(g_allies, g_allycount, owner)) return &ragdoll(s.cham_ally);
    return nullptr;
}

void __fastcall hook(std::uintptr_t self, std::uintptr_t scene, std::uintptr_t view,
                     std::uintptr_t buffer) {
    if (!g_original) return;

    if (!scene || !buffer || !g_system) {
        g_original(self, scene, view, buffer);
        return;
    }

    const std::uint32_t handle = visuals::rd<std::uint32_t>(scene + 0xC0);
    if (!handle) {
        g_original(self, scene, view, buffer);
        return;
    }

    const std::uintptr_t owner = visuals::entity_from_handle(g_system, handle);

    if (owner && owner == g_arms && visuals::cfg().world.remove_sleeves) return;

    const visuals::cham_target* target = target_for(owner);

    static int probe = 0;
    if (probe < 12) {
        ++probe;
        log::write("chams: scene=%p handle=%u owner=%p local=%p weapon=%p arms=%p match=%d",
                   reinterpret_cast<void*>(scene), handle, reinterpret_cast<void*>(owner),
                   reinterpret_cast<void*>(g_local), reinterpret_cast<void*>(g_weapon),
                   reinterpret_cast<void*>(g_arms), target ? 1 : 0);
    }
    if (!target || !target->enabled) {
        g_original(self, scene, view, buffer);
        return;
    }

    visuals::cham_target health_target{};
    if (target->health_color && owner) {
        health_target = *target;
        const int health = visuals::rd<int>(owner + off::entity::health);
        const ImU32 color = health_colour(health);
        health_target.primary.color = color;
        health_target.secondary.color = color;
        health_target.overlay.color = color;
        target = &health_target;
    }

    apply_target(self, scene, view, buffer, *target);

    if (!target->secondary.enabled && !target->primary.enabled && !target->overlay.enabled) {
        g_original(self, scene, view, buffer);
    }
}

}

std::uint32_t health_colour( int health )
{
    return health > 66   ? IM_COL32( 88, 220, 120, 255 )
           : health > 33 ? IM_COL32( 240, 205, 80, 255 )
                         : IM_COL32( 232, 74, 74, 255 );
}

void set_death_highlight(std::uintptr_t pawn, std::uint32_t color, float seconds) {
    if (!pawn || seconds <= 0.0f) return;

    const unsigned long long until =
        GetTickCount64() + static_cast<unsigned long long>(seconds * 1000.0f);

    log::write("deatheffect: shader highlight pawn=%p for %.2fs",
               reinterpret_cast<void*>(pawn), seconds);

    for (auto& entry : g_death_highlights) {
        if (entry.pawn == pawn) {
            entry.color = color;
            entry.until = until;
            return;
        }
    }

    int slot = -1;
    for (int i = 0; i < k_max_death_highlights; ++i) {
        if (!g_death_highlights[i].pawn) {
            slot = i;
            break;
        }
    }

    if (slot < 0) {
        slot = 0;
        for (int i = 1; i < k_max_death_highlights; ++i) {
            if (g_death_highlights[i].until < g_death_highlights[slot].until) slot = i;
        }
    }

    g_death_highlights[slot] = death_highlight{ pawn, color, until };
}

void update_targets() {
    const visuals::scene_state& st = visuals::state();
    g_system = st.system;
    g_local = st.local;
    g_enemycount = 0;
    g_allycount = 0;
    g_weapon = 0;
    g_arms = 0;

    if (!st.system || !st.local) return;

    for (int i = 0; i < st.count; ++i) {
        const visuals::player& p = st.players[i];
        if (!p.pawn || p.pawn == st.local) {
            if (p.pawn == st.local) g_weapon = visuals::active_weapon(p);
            continue;
        }
        if (p.team == st.localteam) {
            if (g_allycount < 64) g_allies[g_allycount++] = p.pawn;
        } else {
            if (g_enemycount < 64) g_enemies[g_enemycount++] = p.pawn;
        }
    }

    if (!g_weapon) {
        const std::uintptr_t services =
            visuals::rd<std::uintptr_t>(st.local + off::pawn::weaponservices);
        if (services) {
            const std::uint32_t handle =
                visuals::rd<std::uint32_t>(services + off::weaponservices::activeweapon);
            if (handle) g_weapon = visuals::entity_from_handle(st.system, handle);
        }
    }

    std::uint32_t arms = visuals::rd<std::uint32_t>(st.local + sch::pawn::hudmodelarms);
    if (!arms && g_weapon) arms = visuals::rd<std::uint32_t>(g_weapon + sch::pawn::hudmodelarms);
    g_arms = arms ? visuals::entity_from_handle(st.system, arms) : 0;
}

bool install() {
    if (g_installed) return true;
    if (g_attempted) return false;
    if (!pattern::module_base("scenesystem.dll")) return false;
    g_attempted = true;

    if (!materials::init()) {
        log::write("chams: materials unavailable, staying with glow chams only");
        return false;
    }

    const std::uintptr_t target = pattern::find("scenesystem.dll", addr::generateprimitives);
    if (!target) {
        log::write("chams: GeneratePrimitives signature not found");
        return false;
    }

    void* original = nullptr;
    if (!detour::install(reinterpret_cast<void*>(target), reinterpret_cast<void*>(&hook),
                         &original)) {
        log::write("chams: GeneratePrimitives detour refused");
        return false;
    }

    g_original = reinterpret_cast<generate_fn>(original);
    g_installed = true;
    log::write("chams: GeneratePrimitives hooked at %p", reinterpret_cast<void*>(target));
    return true;
}

}
