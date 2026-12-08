#pragma once

#include "imgui.h"

#include <cstdint>
#include <cstring>

namespace vsp::visuals {

struct vec3 {
    float x, y, z;
};

struct matrix {
    float m[16];
};

enum bone : int {
    bone_pelvis = 1,
    bone_spine1 = 3,
    bone_spine2 = 4,
    bone_neck = 6,
    bone_head = 7,
    bone_lupperarm = 9,
    bone_lforearm = 10,
    bone_lhand = 11,
    bone_rupperarm = 13,
    bone_rforearm = 14,
    bone_rhand = 15,
    bone_lthigh = 17,
    bone_lcalf = 18,
    bone_lfoot = 19,
    bone_rthigh = 20,
    bone_rcalf = 21,
    bone_rfoot = 22,
    bone_count = 23,
};

struct player {
    int index = 0;
    std::uintptr_t pawn = 0;
    std::uintptr_t controller = 0;
    std::uintptr_t system = 0;
    std::uintptr_t moneyservices = 0;
    std::uintptr_t weaponservices = 0;
    char name[64]{};
    bool hasname = false;
    int health = 0;
    int armor = 0;
    int team = 0;
    vec3 origin{};
    vec3 bone[bone_count]{};
    bool hasbones = false;
    ImVec2 feet{};
    ImVec2 top{};
    float width = 0.0f;
    float height = 0.0f;
    bool onscreen = false;
    std::uint64_t steamid = 0;

    bool preview = false;
    matrix view{};
};

struct world {
    std::uintptr_t client = 0;
    std::uintptr_t system = 0;
    matrix view{};
};

struct flags {
    bool money = true;
    bool c4 = true;
    bool c4holder = true;
    bool scoped = true;
    bool flashed = true;
    bool helmet = true;
    bool kit = true;
    bool defusing = false;
};

struct cham_layer {
    bool enabled = false;
    ImU32 color = IM_COL32(173, 192, 255, 150);
    int material = 0;
    float opacity = 100.0f;
    float glow = 0.0f;
};

struct item_box {
    bool enabled = false;
    ImU32 color = IM_COL32(173, 192, 255, 200);
};

struct world_item {
    std::uintptr_t entity = 0;
    int kind = 0;
    int def = 0;
    vec3 origin{};

    vec3 mins{};
    vec3 maxs{};
    vec3 angles{};
    bool hull = false;
};

struct cham_target {

    cham_target() { primary.enabled = true; }

    bool enabled = false;

    bool glow = true;

    bool health_color = false;
    cham_layer primary;
    cham_layer secondary;
    cham_layer overlay;
};

struct camera_settings {
    bool thirdperson = false;

    int key = 0;
    int mode = 0;
    float distance = 120.0f;
    bool change_fov = false;
    float fov = 90.0f;
    bool change_aspect = false;
    float aspect_ratio = 1.333f;
    bool remove_recoil = false;
};

struct viewmodel_settings {
    bool adjust = false;
    float offset_x = 0.0f;
    float offset_y = 0.0f;
    float offset_z = 0.0f;
    float fov = 68.0f;
};

struct world_settings {
    bool skybox = false;
    int skybox_material = 0;
    ImU32 skybox_color = IM_COL32(255, 255, 255, 255);
    bool world_color = false;
    ImU32 world_tint = IM_COL32(255, 255, 255, 255);
    float world_tint_strength = 1.0f;
    float world_brightness = 1.0f;
    bool world_props = false;
    ImU32 world_props_tint = IM_COL32(173, 192, 255, 255);
    bool world_texture = false;
    int world_texture_material = 2;
    ImU32 world_texture_tint = IM_COL32(200, 210, 255, 255);
    bool ambient_color = false;
    ImU32 ambient_tint = IM_COL32(173, 192, 255, 255);
    bool sun_color = false;
    ImU32 sun_tint = IM_COL32(255, 236, 210, 255);

    bool nightmode = false;
    float nightmode_exposure = 1.0f;
    ImU32 nightmode_color = IM_COL32(28, 36, 64, 255);
    bool fullbright = false;
    ImU32 fullbright_color = IM_COL32(255, 255, 255, 255);
    float fullbright_intensity = 1.0f;

    bool wall_color = false;
    ImU32 wall_color_value = IM_COL32(255, 255, 255, 255);

    bool frost = false;
    float frost_intensity = 1.0f;

    float bloom = -1.0f;
    bool dof = false;
    float dof_near = 0.0f;
    float dof_far = 0.0f;
    bool gamma = false;
    float gamma_amount = 1.0f;
    bool remove_3d_skybox = false;
    bool remove_flash = false;
    bool remove_legs = false;
    bool remove_smoke = false;
    bool remove_scope = false;
    bool remove_bullet_holes = false;
    bool remove_blood = false;
    bool remove_sleeves = false;
    bool remove_crosshair = false;
};

struct effects_settings {
    bool hitmarker = false;
    ImU32 hitmarker_color = IM_COL32(255, 255, 255, 255);
    bool impacts = false;
    ImU32 impact_color = IM_COL32(173, 192, 255, 255);
    float impact_duration = 1.0f;

    bool tracers = false;
    ImU32 tracer_color = IM_COL32(192, 203, 229, 200);
    float tracer_duration = 2.0f;
    float tracer_thickness = 1.5f;
    bool tracer_bloom = true;
    int tracer_max = 40;
    bool tracer_cubes = true;
    bool tracer_line = true;
    float tracer_cube_half = 1.25f;
    ImU32 tracer_cube_edge = IM_COL32(192, 203, 229, 230);
    float tracer_cube_face_alpha = 38.f;
    float tracer_fade_near = 45.f;
    float tracer_fade_far = 160.f;
    bool death_effect = false;
    ImU32 death_color = IM_COL32(255, 255, 255, 255);
    float death_duration = 1.6f;
    float death_scale = 1.0f;
};

struct hat_settings {
    bool enabled = false;
    int type = 0;
    ImU32 color = IM_COL32(255, 171, 234, 160);
    ImU32 secondary = IM_COL32(173, 192, 255, 160);
};

struct trail_settings {
    bool enabled = false;
    ImU32 color = IM_COL32(255, 171, 234, 220);
    float duration = 2.0f;
};

struct settings {
    bool box = true;
    bool skeleton = false;
    bool health = true;
    bool armor = true;
    bool name = true;
    bool flags = true;
    bool teamcheck = true;
    bool sound = true;
    bool spectators = true;
    bool defusing = true;
    bool planting = true;
    bool reloading = true;
    int boxstyle = 0;
    struct flags flag;

    ImU32 colorbox = IM_COL32(240, 240, 240, 255);
    ImU32 colorskeleton = IM_COL32(240, 240, 240, 255);
    ImU32 colorhealth = IM_COL32(226, 46, 46, 255);
    ImU32 colorhealth2 = IM_COL32(120, 24, 24, 255);
    ImU32 colorarmor = IM_COL32(240, 240, 240, 255);
    ImU32 colorarmor2 = IM_COL32(120, 24, 24, 255);
    ImU32 colorname = IM_COL32(240, 240, 240, 255);
    ImU32 colorflags = IM_COL32(240, 240, 240, 255);
    ImU32 colorindicators = IM_COL32(240, 240, 240, 255);
    ImU32 colorspectator = IM_COL32(226, 46, 46, 255);

    float box_thickness = 1.0f;
    bool box_outline = true;
    bool skeleton_joints = false;
    float skeleton_thickness = 1.0f;
    bool health_gradient = false;
    float health_thickness = 3.0f;
    bool health_text = false;

    bool health_smooth = false;
    bool armor_gradient = false;
    float armor_thickness = 3.0f;
    bool armor_text = false;
    bool armor_smooth = false;

    bool items_c4 = false;
    bool items_weapons = false;
    bool items_grenades = false;
    cham_layer cham_c4{};
    cham_layer cham_weapon_drop{};
    cham_layer cham_grenade{};

    item_box box_c4{};
    item_box box_weapon{};
    item_box box_grenade{};

    bool item_names = false;

    int health_side = 0;
    int armor_side = 1;
    int name_side = 2;
    int name_lane = 1;
    int flag_side[8] = { 0, 0, 0, 1, 1, 1, 0, 3 };
    int flag_lane[8] = { 0, 0, 0, 0, 0, 0, 0, 1 };
    int indicator_side[3] = { 3, 3, 3 };
    int indicator_lane[3] = { 1, 2, 0 };

    int text_font = 0;
    float text_size = 10.0f;
    bool text_outline = false;

    bool avatar = false;
    bool head_circle = false;
    ImU32 head_circle_color = IM_COL32(240, 240, 240, 200);
    float head_circle_thickness = 1.0f;

    cham_target cham_local{};
    cham_target cham_enemy{};
    cham_target cham_ally{};
    cham_target cham_ragdoll{};
    cham_target cham_weapon{};
    cham_target cham_arms{};

    bool cham_through_walls = true;
    camera_settings camera{};
    viewmodel_settings viewmodel{};
    world_settings world{};
    effects_settings effects{};
    hat_settings hat{};
    trail_settings trail{};
};

struct scene_state {
    player players[64]{};
    int count = 0;
    world_item items[192]{};
    int item_count = 0;
    std::uintptr_t local = 0;
    std::uintptr_t client = 0;
    std::uintptr_t system = 0;
    int localteam = 0;
    matrix view{};
};

const scene_state& state();

bool write_bytes(std::uintptr_t address, const void* source, std::size_t size);

settings& cfg();

void render();

bool safe_copy(void* destination, std::uintptr_t source, std::size_t size);

template <typename T>
T rd(std::uintptr_t address) {
    T value{};
    safe_copy(&value, address, sizeof(T));
    return value;
}

std::uintptr_t entity_at(std::uintptr_t system, int index);
std::uintptr_t entity_from_handle(std::uintptr_t system, std::uint32_t handle);
std::uintptr_t active_weapon(const player& p);

std::uint16_t item_definition(std::uintptr_t entity);

bool world_to_screen(const matrix& view, const vec3& point, ImVec2& out);
void text(ImDrawList* dl, ImVec2 pos, ImU32 color, const char* value);

ImFont* esp_font();
ImVec2 text_size(const char* value);
float text_height();

struct cached_info {
    std::uintptr_t pawn = 0;
    std::uintptr_t observerservices = 0;
    const char* name = nullptr;
};

cached_info cached_at(int index);

inline ImVec2 box_min(const player& p) {
    return ImVec2(p.feet.x - p.width * 0.5f, p.top.y);
}

inline ImVec2 box_max(const player& p) {
    return ImVec2(p.feet.x + p.width * 0.5f, p.feet.y);
}

enum : int { esp_side_left = 0, esp_side_right = 1, esp_side_top = 2, esp_side_bottom = 3 };

enum : int { esp_order_name = 0, esp_order_flags = 1, esp_order_indicators = 9 };

struct esp_bar_geometry {
    ImVec2 min{};
    ImVec2 max{};
    int side = esp_side_left;
};

struct esp_flags_layout {
    ImVec4 rect[8]{};
    bool shown[8]{};
};

struct esp_indicators_layout {
    ImVec4 rect[3]{};
    bool shown[3]{};
};

float esp_bar_extent(const player& p, int side);

esp_bar_geometry esp_bar_rect(const player& p, int side, float thickness, float push);

ImVec4 esp_text_slot(const player& p, int order, int side, int lane, float width,
                     float height);

void draw_box(const player& p, ImDrawList* target = nullptr);

void draw_head_circle(const player& p, ImDrawList* target = nullptr);

void draw_avatar(const player& p, ImDrawList* target = nullptr);

void avatar_request(std::uint64_t steamid);
void draw_skeleton(const player& p, ImDrawList* target = nullptr);
void draw_skeleton_screen(const ImVec2* points, const bool* valid,
                          ImDrawList* target = nullptr);

ImVec4 draw_health(const player& p, ImDrawList* target = nullptr);

float smooth_bar_fraction(std::uintptr_t subject, float target, bool smooth);
ImVec4 draw_armor(const player& p, ImDrawList* target = nullptr);
ImVec4 draw_name(const player& p, ImDrawList* target = nullptr);

void esp_reset_text_slots();

void esp_set_text_scale(float value);
float esp_text_scale();

void esp_set_preview(bool value);
esp_flags_layout draw_flags(const player& p, ImDrawList* target = nullptr);
esp_indicators_layout draw_indicators(const player& p, ImDrawList* target = nullptr);
void draw_spectators(const world& w);
void sound_tick(const player& p);

}
