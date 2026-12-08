#include "features/preview/model.h"

#include "core/log.h"

#include <windows.h>
#include <wincodec.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace vsp::preview {

extern const unsigned char g_asset[];
extern const std::size_t g_asset_size;

namespace {

struct cursor {
    const unsigned char* data;
    std::size_t size;
    std::size_t offset = 0;
    bool bad = false;

    template <typename T>
    bool read(T& value) {
        if (bad || offset + sizeof(T) > size) {
            bad = true;
            return false;
        }
        std::memcpy(&value, data + offset, sizeof(T));
        offset += sizeof(T);
        return true;
    }

    const unsigned char* take(std::size_t count) {
        if (bad || offset + count > size) {
            bad = true;
            return nullptr;
        }
        const unsigned char* result = data + offset;
        offset += count;
        return result;
    }
};

bool decode_png(const unsigned char* data, std::size_t size, scene::image& out) {
    if (!data || !size) return false;

    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    IWICImagingFactory* factory = nullptr;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&factory))) ||
        !factory)
        return false;

    bool ok = false;
    IWICStream* stream = nullptr;
    IWICBitmapDecoder* decoder = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    IWICFormatConverter* converter = nullptr;

    if (SUCCEEDED(factory->CreateStream(&stream)) && stream &&
        SUCCEEDED(stream->InitializeFromMemory(const_cast<BYTE*>(data), static_cast<DWORD>(size))) &&
        SUCCEEDED(factory->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnDemand,
                                                   &decoder)) &&
        decoder && SUCCEEDED(decoder->GetFrame(0, &frame)) && frame &&
        SUCCEEDED(factory->CreateFormatConverter(&converter)) && converter &&
        SUCCEEDED(converter->Initialize(frame, GUID_WICPixelFormat32bppRGBA,
                                        WICBitmapDitherTypeNone, nullptr, 0.0,
                                        WICBitmapPaletteTypeCustom))) {
        UINT width = 0;
        UINT height = 0;
        if (SUCCEEDED(frame->GetSize(&width, &height)) && width && height && width <= 4096 &&
            height <= 4096) {
            out.width = static_cast<int>(width);
            out.height = static_cast<int>(height);
            out.pixels.resize(static_cast<std::size_t>(width) * height);
            const UINT stride = width * 4u;
            const UINT bytes = stride * height;
            if (SUCCEEDED(converter->CopyPixels(nullptr, stride, bytes,
                                                reinterpret_cast<BYTE*>(out.pixels.data())))) {
                ok = true;
            }
        }
    }

    if (converter) converter->Release();
    if (frame) frame->Release();
    if (decoder) decoder->Release();
    if (stream) stream->Release();
    factory->Release();
    return ok;
}

inline std::uint32_t pack(std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a) {
    return static_cast<std::uint32_t>(r) | (static_cast<std::uint32_t>(g) << 8) |
           (static_cast<std::uint32_t>(b) << 16) | (static_cast<std::uint32_t>(a) << 24);
}

inline std::uint8_t clamp_byte(float value) {
    if (value <= 0.f) return 0;
    if (value >= 255.f) return 255;
    return static_cast<std::uint8_t>(value);
}

struct projected {
    float x, y, z;
};

void sample(const scene::image& image, float u, float v, float* rgb) {
    if (image.width <= 0 || image.height <= 0 || image.pixels.empty()) {
        rgb[0] = rgb[1] = rgb[2] = 1.f;
        return;
    }

    u -= std::floor(u);
    v -= std::floor(v);

    const float fx = u * static_cast<float>(image.width) - 0.5f;
    const float fy = v * static_cast<float>(image.height) - 0.5f;
    const int x0 = static_cast<int>(std::floor(fx));
    const int y0 = static_cast<int>(std::floor(fy));
    const float tx = fx - static_cast<float>(x0);
    const float ty = fy - static_cast<float>(y0);

    const int width = image.width;
    const int height = image.height;
    const auto texel = [&](int x, int y) -> const std::uint32_t& {
        x %= width;
        if (x < 0) x += width;
        y %= height;
        if (y < 0) y += height;
        return image.pixels[static_cast<std::size_t>(y) * width + x];
    };

    const std::uint32_t c00 = texel(x0, y0);
    const std::uint32_t c10 = texel(x0 + 1, y0);
    const std::uint32_t c01 = texel(x0, y0 + 1);
    const std::uint32_t c11 = texel(x0 + 1, y0 + 1);

    for (int channel = 0; channel < 3; ++channel) {
        const int shift = channel * 8;
        const float v00 = static_cast<float>((c00 >> shift) & 0xFF);
        const float v10 = static_cast<float>((c10 >> shift) & 0xFF);
        const float v01 = static_cast<float>((c01 >> shift) & 0xFF);
        const float v11 = static_cast<float>((c11 >> shift) & 0xFF);
        const float top = v00 + (v10 - v00) * tx;
        const float bottom = v01 + (v11 - v01) * tx;
        rgb[channel] = (top + (bottom - top) * ty) / 255.f;
    }
}

}

bool load(scene& out) {
    if (out.ready) return true;
    if (!g_asset_size) return false;

    cursor in{ g_asset, g_asset_size };

    char magic[4]{};
    const unsigned char* header = in.take(4);
    if (!header) return false;
    std::memcpy(magic, header, 4);
    if (std::memcmp(magic, "VSPA", 4) != 0) {
        log::write("preview: asset header is not VSPA");
        return false;
    }

    std::uint32_t version = 0;
    in.read(version);
    if (version != 2) {
        log::write("preview: asset version %u unsupported", version);
        return false;
    }

    std::uint32_t image_count = 0;
    in.read(image_count);
    if (image_count > 16) return false;

    for (std::uint32_t i = 0; i < image_count && !in.bad; ++i) {
        std::uint32_t bytes = 0;
        in.read(bytes);
        const unsigned char* blob = in.take(bytes);
        scene::image image;
        if (blob && decode_png(blob, bytes, image))
            out.images.push_back(std::move(image));
        else
            out.images.emplace_back();
    }

    std::uint32_t position_count = 0;
    in.read(position_count);
    if (in.bad || position_count > 200000) return false;
    out.positions.resize(static_cast<std::size_t>(position_count) * 3);
    if (!out.positions.empty()) {
        const unsigned char* block = in.take(out.positions.size() * sizeof(float));
        if (!block) return false;
        std::memcpy(out.positions.data(), block, out.positions.size() * sizeof(float));
    }

    std::uint32_t uv_count = 0;
    in.read(uv_count);
    if (in.bad || uv_count > 200000) return false;
    out.uvs.resize(static_cast<std::size_t>(uv_count) * 2);
    for (std::uint32_t i = 0; i < uv_count && !in.bad; ++i) {
        std::int32_t u = 0;
        std::int32_t v = 0;
        in.read(u);
        in.read(v);
        out.uvs[static_cast<std::size_t>(i) * 2] = static_cast<float>(u) / 65536.f;
        out.uvs[static_cast<std::size_t>(i) * 2 + 1] = static_cast<float>(v) / 65536.f;
    }

    std::uint32_t normal_count = 0;
    in.read(normal_count);
    if (in.bad || normal_count > 400000) return false;
    std::vector<std::int8_t> normals(static_cast<std::size_t>(normal_count) * 3);
    for (std::uint32_t i = 0; i < normal_count && !in.bad; ++i) {
        std::int8_t xyz[3]{};
        std::uint8_t pad = 0;
        const unsigned char* block = in.take(3);
        if (!block) return false;
        std::memcpy(xyz, block, 3);
        in.read(pad);
        normals[static_cast<std::size_t>(i) * 3] = xyz[0];
        normals[static_cast<std::size_t>(i) * 3 + 1] = xyz[1];
        normals[static_cast<std::size_t>(i) * 3 + 2] = xyz[2];
    }

    std::uint32_t triangle_count = 0;
    in.read(triangle_count);
    if (in.bad || triangle_count > 200000) return false;
    out.triangles.resize(triangle_count);
    for (std::uint32_t i = 0; i < triangle_count && !in.bad; ++i) {
        scene::triangle& tri = out.triangles[i];
        std::uint8_t material = 0;
        in.read(material);
        tri.material = material;
        for (int corner = 0; corner < 3; ++corner) {
            in.read(tri.pos[corner]);
            in.read(tri.uv[corner]);
            const int normal_index = static_cast<int>(i) * 3 + corner;
            if (static_cast<std::size_t>(normal_index) * 3 + 2 < normals.size()) {
                tri.normal[corner][0] = normals[static_cast<std::size_t>(normal_index) * 3];
                tri.normal[corner][1] = normals[static_cast<std::size_t>(normal_index) * 3 + 1];
                tri.normal[corner][2] = normals[static_cast<std::size_t>(normal_index) * 3 + 2];
            }
        }
    }

    std::uint32_t material_count = 0;
    in.read(material_count);
    if (in.bad || material_count > 64) return false;
    out.materials.resize(material_count);
    for (std::uint32_t i = 0; i < material_count && !in.bad; ++i) {
        std::int16_t image = -1;
        std::int16_t unused = 0;
        std::uint8_t r = 200, g = 200, b = 200, a = 255;
        in.read(image);
        in.read(unused);
        in.read(r);
        in.read(g);
        in.read(b);
        in.read(a);
        out.materials[i].image = image;
        out.materials[i].r = r;
        out.materials[i].g = g;
        out.materials[i].b = b;
        out.materials[i].a = a;
    }

    std::uint32_t bone_count = 0;
    in.read(bone_count);
    if (in.bad || bone_count > 64) return false;
    out.bones.resize(bone_count);
    for (std::uint32_t i = 0; i < bone_count && !in.bad; ++i) {
        std::uint8_t id = 0;
        in.read(id);
        in.read(out.bones[i].position[0]);
        in.read(out.bones[i].position[1]);
        in.read(out.bones[i].position[2]);
        out.bones[i].id = id;
    }

    if (in.bad) {
        log::write("preview: asset data is truncated");
        out = scene{};
        return false;
    }

    float minv[3] = { std::numeric_limits<float>::max(), std::numeric_limits<float>::max(),
                      std::numeric_limits<float>::max() };
    float maxv[3] = { -std::numeric_limits<float>::max(), -std::numeric_limits<float>::max(),
                      -std::numeric_limits<float>::max() };
    for (std::size_t i = 0; i + 2 < out.positions.size(); i += 3) {
        for (int axis = 0; axis < 3; ++axis) {
            minv[axis] = std::min(minv[axis], out.positions[i + axis]);
            maxv[axis] = std::max(maxv[axis], out.positions[i + axis]);
        }
    }
    for (int axis = 0; axis < 3; ++axis) out.center[axis] = (minv[axis] + maxv[axis]) * 0.5f;
    out.radius = 0.5f * std::sqrt((maxv[0] - minv[0]) * (maxv[0] - minv[0]) +
                                  (maxv[1] - minv[1]) * (maxv[1] - minv[1]) +
                                  (maxv[2] - minv[2]) * (maxv[2] - minv[2]));
    if (!(out.radius > 0.01f)) out.radius = 1.f;

    out.ready = true;
    log::write("preview: model ready (%u triangles, %u materials, %u textures, %u bones)",
               triangle_count, material_count, image_count, bone_count);
    return true;
}

void render(const scene& source, float yaw, int width, int height,
            std::vector<std::uint32_t>& out, scene::frame* frame_out,
            const cham_style* style) {
    if (!source.ready || width <= 0 || height <= 0) return;

    constexpr int supersample = 2;
    const int wide = width * supersample;
    const int tall = height * supersample;

    std::vector<std::uint32_t> colour(static_cast<std::size_t>(wide) * tall, 0u);
    std::vector<float> depth(static_cast<std::size_t>(wide) * tall, -1.0f);

    const float aspect = static_cast<float>(wide) / static_cast<float>(tall);
    constexpr float vfov = 25.f * 3.14159265358979323846f / 180.f;
    const float tan_v = std::tan(vfov * 0.5f);
    const float tan_h = tan_v * aspect;

    float minv[3] = { std::numeric_limits<float>::max(), std::numeric_limits<float>::max(),
                      std::numeric_limits<float>::max() };
    float maxv[3] = { -std::numeric_limits<float>::max(), -std::numeric_limits<float>::max(),
                      -std::numeric_limits<float>::max() };
    for (std::size_t i = 0; i + 2 < source.positions.size(); i += 3) {
        for (int axis = 0; axis < 3; ++axis) {
            minv[axis] = std::min(minv[axis], source.positions[i + axis]);
            maxv[axis] = std::max(maxv[axis], source.positions[i + axis]);
        }
    }
    const float half_w = (maxv[0] - minv[0]) * 0.5f;
    const float half_h = (maxv[1] - minv[1]) * 0.5f;

    const float distance =
        std::max(half_h / tan_v, half_w / tan_h) * 1.40f + (maxv[2] - minv[2]) * 0.5f;

    const float cos_yaw = std::cos(yaw);
    const float sin_yaw = std::sin(yaw);

    const float lx = 0.34f, ly = 0.52f, lz = 0.78f;

    const bool cham = style && style->enabled;
    const bool cham_lit = cham && style->lit;

    const float half_wide = static_cast<float>(wide) * 0.5f;
    const float half_tall = static_cast<float>(tall) * 0.5f;

    if (frame_out) *frame_out = scene::frame{};
    float bounds_min_x = std::numeric_limits<float>::max();
    float bounds_min_y = std::numeric_limits<float>::max();
    float bounds_max_x = -std::numeric_limits<float>::max();
    float bounds_max_y = -std::numeric_limits<float>::max();

    const auto project = [&](float px, float py, float pz, float& sx, float& sy, float& iz) {
        const float x = px - source.center[0];
        const float y = py - source.center[1];
        const float z = pz - source.center[2];
        const float rx = x * cos_yaw + z * sin_yaw;
        const float rz = z * cos_yaw - x * sin_yaw;
        const float zc = distance - rz;
        if (zc < 1.f) return false;
        sx = half_wide + (rx / (zc * tan_h)) * half_wide;
        sy = half_tall - (y / (zc * tan_v)) * half_tall;
        iz = 1.f / zc;
        return true;
    };

    for (std::size_t i = 0; i + 2 < source.positions.size(); i += 3) {
        float sx = 0.f, sy = 0.f, iz = 0.f;
        if (!project(source.positions[i], source.positions[i + 1], source.positions[i + 2], sx, sy,
                     iz))
            continue;
        bounds_min_x = std::min(bounds_min_x, sx);
        bounds_min_y = std::min(bounds_min_y, sy);
        bounds_max_x = std::max(bounds_max_x, sx);
        bounds_max_y = std::max(bounds_max_y, sy);
    }
    if (frame_out) {
        const float scale = 1.f / static_cast<float>(supersample);
        frame_out->min_x = bounds_min_x * scale;
        frame_out->min_y = bounds_min_y * scale;
        frame_out->max_x = bounds_max_x * scale;
        frame_out->max_y = bounds_max_y * scale;
        for (const scene::bone& joint : source.bones) {
            if (joint.id < 0 || joint.id >= 24) continue;
            float sx = 0.f, sy = 0.f, iz = 0.f;
            if (!project(joint.position[0], joint.position[1], joint.position[2], sx, sy, iz))
                continue;
            frame_out->bone_x[joint.id] = sx * scale;
            frame_out->bone_y[joint.id] = sy * scale;
            frame_out->bone_valid[joint.id] = true;
        }
    }

    for (const scene::triangle& tri : source.triangles) {
        projected p[3];
        float scene_normal[3][3];
        float uv[3][2];
        bool clipped = false;

        for (int corner = 0; corner < 3; ++corner) {
            const float px = source.positions[static_cast<std::size_t>(tri.pos[corner]) * 3];
            const float py = source.positions[static_cast<std::size_t>(tri.pos[corner]) * 3 + 1];
            const float pz = source.positions[static_cast<std::size_t>(tri.pos[corner]) * 3 + 2];

            const float x = px - source.center[0];
            const float y = py - source.center[1];
            const float z = pz - source.center[2];

            const float rx = x * cos_yaw + z * sin_yaw;
            const float rz = z * cos_yaw - x * sin_yaw;

            const float zc = distance - rz;
            if (zc < 1.f) {
                clipped = true;
                break;
            }

            p[corner].x = half_wide + (rx / (zc * tan_h)) * half_wide;
            p[corner].y = half_tall - (y / (zc * tan_v)) * half_tall;
            p[corner].z = 1.f / zc;

            uv[corner][0] = source.uvs[static_cast<std::size_t>(tri.uv[corner]) * 2];
            uv[corner][1] = source.uvs[static_cast<std::size_t>(tri.uv[corner]) * 2 + 1];

            if (!cham || cham_lit) {
                const float nx = static_cast<float>(tri.normal[corner][0]) / 127.f;
                const float ny = static_cast<float>(tri.normal[corner][1]) / 127.f;
                const float nz = static_cast<float>(tri.normal[corner][2]) / 127.f;
                scene_normal[corner][0] = nx * cos_yaw + nz * sin_yaw;
                scene_normal[corner][1] = ny;
                scene_normal[corner][2] = nz * cos_yaw - nx * sin_yaw;
            }
        }

        if (clipped) continue;

        const float area = (p[1].x - p[0].x) * (p[2].y - p[0].y) -
                           (p[1].y - p[0].y) * (p[2].x - p[0].x);
        if (std::abs(area) < 0.0001f) continue;

        int min_x = static_cast<int>(std::floor(std::min({ p[0].x, p[1].x, p[2].x })));
        int max_x = static_cast<int>(std::ceil(std::max({ p[0].x, p[1].x, p[2].x })));
        int min_y = static_cast<int>(std::floor(std::min({ p[0].y, p[1].y, p[2].y })));
        int max_y = static_cast<int>(std::ceil(std::max({ p[0].y, p[1].y, p[2].y })));
        min_x = std::max(min_x, 0);
        min_y = std::max(min_y, 0);
        max_x = std::min(max_x, wide - 1);
        max_y = std::min(max_y, tall - 1);
        if (min_x > max_x || min_y > max_y) continue;

        const float sign = area < 0.f ? -1.f : 1.f;
        const float inv_area = 1.f / (area * sign);

        const scene::material& material =
            tri.material < source.materials.size() ? source.materials[tri.material]
                                                   : scene::material{};
        const scene::image* texture = nullptr;
        if (material.image >= 0 &&
            static_cast<std::size_t>(material.image) < source.images.size())
            texture = &source.images[material.image];

        for (int y = min_y; y <= max_y; ++y) {
            for (int x = min_x; x <= max_x; ++x) {
                const float px = static_cast<float>(x) + 0.5f;
                const float py = static_cast<float>(y) + 0.5f;

                float w0 = (p[1].x - px) * (p[2].y - py) - (p[1].y - py) * (p[2].x - px);
                float w1 = (p[2].x - px) * (p[0].y - py) - (p[2].y - py) * (p[0].x - px);
                float w2 = (p[0].x - px) * (p[1].y - py) - (p[0].y - py) * (p[1].x - px);
                w0 *= sign;
                w1 *= sign;
                w2 *= sign;
                if (w0 < 0.f || w1 < 0.f || w2 < 0.f) continue;

                const float b0 = w0 * inv_area;
                const float b1 = w1 * inv_area;
                const float b2 = w2 * inv_area;
                const float iz = b0 * p[0].z + b1 * p[1].z + b2 * p[2].z;

                const std::size_t index = static_cast<std::size_t>(y) * wide + x;
                if (iz <= depth[index]) continue;
                depth[index] = iz;

                float rgb[3];
                if (cham) {
                    rgb[0] = 1.f;
                    rgb[1] = 1.f;
                    rgb[2] = 1.f;
                } else if (texture) {
                    const float u = b0 * uv[0][0] + b1 * uv[1][0] + b2 * uv[2][0];
                    const float v = 1.f - (b0 * uv[0][1] + b1 * uv[1][1] + b2 * uv[2][1]);
                    sample(*texture, u, v, rgb);
                } else {
                    rgb[0] = static_cast<float>(material.r) / 255.f;
                    rgb[1] = static_cast<float>(material.g) / 255.f;
                    rgb[2] = static_cast<float>(material.b) / 255.f;
                }

                float light = 1.f;
                if (!cham || cham_lit) {
                    float nx = b0 * scene_normal[0][0] + b1 * scene_normal[1][0] + b2 * scene_normal[2][0];
                    float ny = b0 * scene_normal[0][1] + b1 * scene_normal[1][1] + b2 * scene_normal[2][1];
                    float nz = b0 * scene_normal[0][2] + b1 * scene_normal[1][2] + b2 * scene_normal[2][2];
                    const float length = std::sqrt(nx * nx + ny * ny + nz * nz);
                    if (length > 0.0001f) {
                        nx /= length;
                        ny /= length;
                        nz /= length;
                    }

                    const float diffuse = std::abs(nx * lx + ny * ly + nz * lz);
                    light = 0.58f + 0.52f * std::min(1.f, std::max(0.f, diffuse));
                }
                colour[index] = pack(clamp_byte(rgb[0] * light * 255.f),
                                     clamp_byte(rgb[1] * light * 255.f),
                                     clamp_byte(rgb[2] * light * 255.f), 255);
            }
        }
    }

    out.assign(static_cast<std::size_t>(width) * height, 0u);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            int r = 0, g = 0, b = 0, covered = 0;
            for (int sy = 0; sy < supersample; ++sy) {
                for (int sx = 0; sx < supersample; ++sx) {
                    const int px = x * supersample + sx;
                    const int py = y * supersample + sy;
                    const std::uint32_t value = colour[static_cast<std::size_t>(py) * wide + px];
                    if (!(value & 0xFF000000u)) continue;
                    r += value & 0xFF;
                    g += (value >> 8) & 0xFF;
                    b += (value >> 16) & 0xFF;
                    ++covered;
                }
            }
            if (!covered) continue;
            const int alpha = covered * 255 / (supersample * supersample);
            out[static_cast<std::size_t>(y) * width + x] =
                pack(clamp_byte(static_cast<float>(r) / covered),
                     clamp_byte(static_cast<float>(g) / covered),
                     clamp_byte(static_cast<float>(b) / covered),
                     static_cast<std::uint8_t>(alpha));
        }
    }
}

}
