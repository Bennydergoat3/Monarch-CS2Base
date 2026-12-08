#include "core/config.h"

#include "core/log.h"
#include "features/combat/combat.h"
#include "features/hud/hud.h"
#include "features/misc/sounds.h"
#include "features/misc/movement.h"
#include "features/misc/viewmodel.h"
#include "features/skins/skins.h"
#include "features/visuals/grenades.h"
#include "features/visuals/visuals.h"

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cstring>

namespace vsp::config {
namespace {

constexpr std::uint32_t k_magic = 0x46434E4D;
constexpr std::uint32_t k_version = 30;
constexpr int k_max_name = 40;

struct snapshot {
    std::uint32_t magic = k_magic;
    std::uint32_t version = k_version;
    std::uint32_t size = 0;

    visuals::settings visuals{};
    skins::settings skins{};
    viewmodel::settings viewmodel{};
    combat::settings combat{};
    hud::settings hud{};
    sounds::settings sounds{};
    grenades::settings grenades{};
    movement::settings movement{};
};

std::wstring g_dir;
bool g_dir_ready = false;

void build_dir() {
    if (g_dir_ready) return;
    g_dir_ready = true;

    std::wstring base = log::file_path();
    const std::size_t slash = base.find_last_of(L"\\/");
    if (slash != std::wstring::npos) base.erase(slash);
    if (base.empty()) {
        wchar_t buffer[MAX_PATH]{};
        if (GetModuleFileNameW(nullptr, buffer, MAX_PATH)) {
            base = buffer;
            const std::size_t cut = base.find_last_of(L"\\/");
            if (cut != std::wstring::npos) base.erase(cut);
        }
    }
    g_dir = base + L"\\configs";
    CreateDirectoryW(g_dir.c_str(), nullptr);
}

std::wstring widen(const std::string& text) {
    if (text.empty()) return std::wstring();
    const int size = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
    if (size <= 1) return std::wstring();
    std::wstring out(static_cast<std::size_t>(size - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, out.data(), size);
    return out;
}

std::string narrow(const std::wstring& text) {
    if (text.empty()) return std::string();
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (size <= 1) return std::string();
    std::string out(static_cast<std::size_t>(size - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, out.data(), size, nullptr, nullptr);
    return out;
}

bool valid_name(const std::string& name) {
    if (name.empty() || static_cast<int>(name.size()) > k_max_name) return false;
    for (const char c : name) {
        if (static_cast<unsigned char>(c) < 0x20) return false;
        if (std::strchr("\\/:*?\"<>|", c)) return false;
    }
    return name != "." && name != "..";
}

std::wstring config_path(const std::string& name) {
    build_dir();
    return g_dir + L"\\" + widen(name) + L".cfg";
}

std::wstring autoload_path() {
    build_dir();
    return g_dir + L"\\autoload.txt";
}

bool write_file(const std::wstring& path, const void* data, std::size_t size) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;

    DWORD written = 0;
    const bool ok = WriteFile(file, data, static_cast<DWORD>(size), &written, nullptr) != 0 &&
                    written == size;
    CloseHandle(file);
    return ok;
}

bool read_file(const std::wstring& path, std::vector<std::uint8_t>& data) {
    data.clear();
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;

    LARGE_INTEGER length{};
    if (!GetFileSizeEx(file, &length) || length.QuadPart <= 0 || length.QuadPart > 1024 * 1024) {
        CloseHandle(file);
        return false;
    }
    data.resize(static_cast<std::size_t>(length.QuadPart));

    DWORD got = 0;
    const bool ok = ReadFile(file, data.data(), static_cast<DWORD>(data.size()), &got, nullptr) != 0 &&
                    got == data.size();
    CloseHandle(file);
    return ok;
}

snapshot capture() {
    snapshot s;
    s.size = sizeof(snapshot);
    s.visuals = visuals::cfg();
    s.skins = skins::cfg();
    s.viewmodel = viewmodel::cfg();
    s.combat = combat::cfg();
    s.hud = hud::cfg();
    s.sounds = sounds::cfg();
    s.grenades = grenades::cfg();
    s.movement = movement::cfg();
    return s;
}

void apply(const snapshot& s) {
    visuals::cfg() = s.visuals;
    skins::cfg() = s.skins;
    viewmodel::cfg() = s.viewmodel;
    combat::cfg() = s.combat;
    hud::cfg() = s.hud;
    sounds::cfg() = s.sounds;
    grenades::cfg() = s.grenades;
    movement::cfg() = s.movement;
}

}

const std::wstring& directory() {
    build_dir();
    return g_dir;
}

std::vector<std::string> list() {
    build_dir();
    std::vector<std::string> names;

    WIN32_FIND_DATAW entry{};
    const std::wstring mask = g_dir + L"\\*.cfg";
    HANDLE find = FindFirstFileW(mask.c_str(), &entry);
    if (find == INVALID_HANDLE_VALUE) return names;

    do {
        if (entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        std::wstring file = entry.cFileName;
        const std::size_t dot = file.find_last_of(L'.');
        if (dot != std::wstring::npos) file.erase(dot);
        if (file.empty()) continue;
        names.push_back(narrow(file));
    } while (FindNextFileW(find, &entry));
    FindClose(find);

    std::sort(names.begin(), names.end());
    return names;
}

bool save(const std::string& name) {
    if (!valid_name(name)) return false;
    const snapshot s = capture();
    const bool ok = write_file(config_path(name), &s, sizeof(s));
    log::write("config: save \"%s\" %s", name.c_str(), ok ? "ok" : "failed");
    return ok;
}

bool load(const std::string& name) {
    if (!valid_name(name)) return false;

    std::vector<std::uint8_t> data;
    if (!read_file(config_path(name), data)) {
        log::write("config: load \"%s\" missing", name.c_str());
        return false;
    }
    if (data.size() != sizeof(snapshot)) {
        log::write("config: load \"%s\" size mismatch (%zu vs %zu)", name.c_str(), data.size(),
                   sizeof(snapshot));
        return false;
    }

    snapshot s;
    std::memcpy(&s, data.data(), sizeof(s));
    if (s.magic != k_magic || s.version != k_version || s.size != sizeof(snapshot)) {
        log::write("config: load \"%s\" is from another build (magic/version)", name.c_str());
        return false;
    }

    apply(s);
    log::write("config: load \"%s\" ok", name.c_str());
    return true;
}

bool erase(const std::string& name) {
    if (!valid_name(name)) return false;
    const bool ok = DeleteFileW(config_path(name).c_str()) != 0;
    if (ok && autoload() == name) set_autoload(std::string());
    log::write("config: delete \"%s\" %s", name.c_str(), ok ? "ok" : "failed");
    return ok;
}

bool rename(const std::string& from, const std::string& to) {
    if (!valid_name(from) || !valid_name(to) || from == to) return false;

    const std::wstring target = config_path(to);
    if (GetFileAttributesW(target.c_str()) != INVALID_FILE_ATTRIBUTES) return false;

    const bool ok = MoveFileW(config_path(from).c_str(), target.c_str()) != 0;
    if (ok && autoload() == from) set_autoload(to);
    log::write("config: rename \"%s\" -> \"%s\" %s", from.c_str(), to.c_str(), ok ? "ok" : "failed");
    return ok;
}

std::string autoload() {
    std::vector<std::uint8_t> data;
    if (!read_file(autoload_path(), data)) return std::string();

    std::string name(data.begin(), data.end());
    while (!name.empty() && (name.back() == '\n' || name.back() == '\r' || name.back() == ' '))
        name.pop_back();
    return valid_name(name) ? name : std::string();
}

bool set_autoload(const std::string& name) {
    if (name.empty()) {
        DeleteFileW(autoload_path().c_str());
        return true;
    }
    if (!valid_name(name)) return false;
    return write_file(autoload_path(), name.data(), name.size());
}

void load_autoload() {
    const std::string name = autoload();
    if (name.empty()) {
        log::write("config: no autoload set");
        return;
    }
    if (!load(name)) log::write("config: autoload \"%s\" failed", name.c_str());
}

}
