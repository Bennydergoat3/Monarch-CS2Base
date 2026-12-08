#include "features/visuals/visuals.h"

#include "overlay/scale.h"
#include "overlay/device.h"

#include <d3d11.h>
#include <windows.h>
#include <wininet.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "menu/resources/stb_image.h"

#pragma comment(lib, "wininet.lib")

namespace vsp::visuals {
namespace {

constexpr std::size_t k_cache_limit = 64;
constexpr std::size_t k_download_limit = 4u * 1024u * 1024u;
constexpr unsigned long long k_retry_ms = 60000ull;
constexpr DWORD k_timeout_ms = 5000;

enum avatar_state : int {
    state_queued = 1,
    state_ready = 2,
    state_failed = 3,
};

struct avatar_entry {
    int state = state_queued;
    ImTextureID texture = 0;
    unsigned long long stamp = 0;
};

std::mutex g_avatar_lock;
std::unordered_map<std::uint64_t, avatar_entry> g_avatars;
std::vector<std::uint64_t> g_queue;
std::thread g_avatar_thread;
std::atomic<bool> g_avatar_started{ false };

bool download(const char* url, std::string& out) {
    if (!url || !*url) return false;

    HINTERNET session = InternetOpenA("Monarch", INTERNET_OPEN_TYPE_PRECONFIG, nullptr, nullptr, 0);
    if (!session) return false;

    DWORD timeout = k_timeout_ms;
    InternetSetOptionA(session, INTERNET_OPTION_CONNECT_TIMEOUT, &timeout, sizeof(timeout));
    InternetSetOptionA(session, INTERNET_OPTION_RECEIVE_TIMEOUT, &timeout, sizeof(timeout));
    InternetSetOptionA(session, INTERNET_OPTION_SEND_TIMEOUT, &timeout, sizeof(timeout));

    bool ok = false;
    HINTERNET handle = InternetOpenUrlA(session, url, nullptr, 0,
                                        INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE, 0);
    if (handle) {
        char buffer[8192]{};
        DWORD read = 0;
        while (InternetReadFile(handle, buffer, sizeof(buffer), &read) && read > 0) {
            out.append(buffer, read);
            if (out.size() > k_download_limit) break;
        }
        ok = !out.empty();
        InternetCloseHandle(handle);
    }
    InternetCloseHandle(session);
    return ok;
}

ImTextureID upload(const unsigned char* data, int length) {
    if (!render::g_d3d.device || !data || length <= 0) return 0;

    int width = 0, height = 0, channels = 0;
    unsigned char* pixels = stbi_load_from_memory(data, length, &width, &height, &channels, 4);
    if (!pixels) return 0;

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = static_cast<UINT>(width);
    desc.Height = static_cast<UINT>(height);
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA source{};
    source.pSysMem = pixels;
    source.SysMemPitch = static_cast<UINT>(width * 4);

    ID3D11Texture2D* texture = nullptr;
    if (FAILED(render::g_d3d.device->CreateTexture2D(&desc, &source, &texture))) {
        stbi_image_free(pixels);
        return 0;
    }

    D3D11_SHADER_RESOURCE_VIEW_DESC view{};
    view.Format = desc.Format;
    view.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    view.Texture2D.MipLevels = 1;

    ID3D11ShaderResourceView* srv = nullptr;
    render::g_d3d.device->CreateShaderResourceView(texture, &view, &srv);
    texture->Release();
    stbi_image_free(pixels);
    return (ImTextureID)(std::intptr_t)srv;
}

void release_texture(ImTextureID texture) {
    if (!texture) return;
    reinterpret_cast<ID3D11ShaderResourceView*>(texture)->Release();
}

void finish(std::uint64_t steamid, int state, ImTextureID texture) {
    std::lock_guard<std::mutex> lock(g_avatar_lock);
    auto found = g_avatars.find(steamid);
    if (found == g_avatars.end()) {

        release_texture(texture);
        return;
    }
    found->second.state = state;
    found->second.texture = texture;
}

bool avatar_url(const std::string& xml, std::string& out) {
    static const char open_tag[] = "<avatarFull><![CDATA[";
    static const char close_tag[] = "]]></avatarFull>";
    const std::size_t begin = xml.find(open_tag);
    if (begin == std::string::npos) return false;
    const std::size_t start = begin + std::strlen(open_tag);
    const std::size_t end = xml.find(close_tag, start);
    if (end == std::string::npos || end <= start) return false;
    out = xml.substr(start, end - start);
    return out.rfind("https://", 0) == 0 || out.rfind("http://", 0) == 0;
}

void resolve(std::uint64_t steamid) {
    char profile[128]{};
    std::snprintf(profile, sizeof(profile),
                  "https://steamcommunity.com/profiles/%llu/?xml=1",
                  static_cast<unsigned long long>(steamid));

    std::string xml;
    if (!download(profile, xml)) {
        finish(steamid, state_failed, 0);
        return;
    }

    std::string url;
    if (!avatar_url(xml, url)) {
        finish(steamid, state_failed, 0);
        return;
    }

    std::string png;
    if (!download(url.c_str(), png)) {
        finish(steamid, state_failed, 0);
        return;
    }

    const ImTextureID texture = upload(reinterpret_cast<const unsigned char*>(png.data()),
                                       static_cast<int>(png.size()));
    finish(steamid, texture ? state_ready : state_failed, texture);
}

void worker() {
    for (;;) {
        std::uint64_t steamid = 0;
        {
            std::lock_guard<std::mutex> lock(g_avatar_lock);
            if (!g_queue.empty()) {
                steamid = g_queue.back();
                g_queue.pop_back();
            }
        }
        if (!steamid) {
            Sleep(50);
            continue;
        }
        resolve(steamid);
    }
}

}

void avatar_request(std::uint64_t steamid) {
    if (!steamid) return;

    {
        std::lock_guard<std::mutex> lock(g_avatar_lock);
        const unsigned long long now = GetTickCount64();
        auto found = g_avatars.find(steamid);
        if (found != g_avatars.end()) {
            if (found->second.state == state_failed && now - found->second.stamp > k_retry_ms) {

                found->second.state = state_queued;
                found->second.stamp = now;
                if (g_queue.size() < k_cache_limit) g_queue.push_back(steamid);
            } else {
                found->second.stamp = now;
            }
            return;
        }

        if (g_avatars.size() >= k_cache_limit) {
            auto oldest = g_avatars.begin();
            for (auto it = g_avatars.begin(); it != g_avatars.end(); ++it) {
                if (it->second.stamp < oldest->second.stamp) oldest = it;
            }

            if (oldest->second.texture)
                reinterpret_cast<ID3D11ShaderResourceView*>(oldest->second.texture)->Release();
            g_avatars.erase(oldest);
        }

        g_avatars[steamid] = avatar_entry{};
        g_avatars[steamid].stamp = now;
        if (g_queue.size() < k_cache_limit) g_queue.push_back(steamid);
    }

    if (g_avatar_started.exchange(true)) return;
    try {
        g_avatar_thread = std::thread(worker);
        g_avatar_thread.detach();
    } catch (...) {
        g_avatar_started = false;
    }
}

ImTextureID avatar_texture(std::uint64_t steamid) {
    if (!steamid) return 0;
    std::lock_guard<std::mutex> lock(g_avatar_lock);
    auto found = g_avatars.find(steamid);
    if (found == g_avatars.end() || found->second.state != state_ready) return 0;
    return found->second.texture;
}

void draw_avatar(const player& p, ImDrawList* target) {
    ImDrawList* dl = target ? target : ImGui::GetBackgroundDrawList();
    const ImTextureID texture = avatar_texture(p.steamid);

    const ImVec2 min = box_min(p);
    const ImVec2 max = box_max(p);
    float size = (max.y - min.y) * 0.22f;
    if (size < scale::px(10.0f)) size = scale::px(10.0f);
    if (size > scale::px(96.0f)) size = scale::px(96.0f);

    const settings& cfg_ref = cfg();
    float offset = scale::px(3.0f);

    if (cfg_ref.health && cfg_ref.health_side == esp_side_left)
        offset += scale::px(cfg_ref.health_thickness) + scale::px(2.0f);
    const ImVec2 corner(min.x - size - offset, min.y);
    const ImVec2 end_corner(corner.x + size, corner.y + size);
    if (!texture) {

        dl->AddRectFilled(corner, end_corner, IM_COL32(18, 20, 26, 190));
        dl->AddRect(corner, end_corner, IM_COL32(70, 76, 92, 200));
        return;
    }
    dl->AddRectFilled(corner, end_corner, IM_COL32(0, 0, 0, 160));
    dl->AddImage(texture, corner, end_corner);
}

}
