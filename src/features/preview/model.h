#pragma once

#include <cstdint>
#include <vector>

namespace vsp::preview {

struct scene {
    struct triangle {
        std::uint16_t pos[3];
        std::uint16_t uv[3];
        std::int8_t normal[3][3];
        std::uint8_t material;
    };

    struct material {
        int image = -1;
        std::uint8_t r = 200, g = 200, b = 200, a = 255;
    };

    struct image {
        int width = 0;
        int height = 0;
        std::vector<std::uint32_t> pixels;
    };

    struct bone {
        int id = 0;
        float position[3]{};
    };

    struct frame {
        float min_x = 0.f, min_y = 0.f, max_x = 0.f, max_y = 0.f;
        float bone_x[24]{};
        float bone_y[24]{};
        bool bone_valid[24]{};
    };

    std::vector<float> positions;
    std::vector<float> uvs;
    std::vector<triangle> triangles;
    std::vector<material> materials;
    std::vector<image> images;
    std::vector<bone> bones;

    float center[3]{};
    float radius = 1.f;
    bool ready = false;
};

struct cham_style {
    bool enabled = false;
    bool lit = false;
    std::uint32_t colour = 0x96FFC0ADu;
    bool halo = false;
    std::uint32_t halo_colour = 0x96FFC0ADu;
};

bool load(scene& out);

void render(const scene& source, float yaw, int width, int height,
            std::vector<std::uint32_t>& out, scene::frame* frame_out = nullptr,
            const cham_style* style = nullptr);

}
