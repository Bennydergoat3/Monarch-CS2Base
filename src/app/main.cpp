#include "core/config.h"
#include "core/log.h"
#include "features/misc/camera.h"
#include "features/misc/movement.h"
#include "features/misc/removals.h"
#include "features/misc/scene.h"
#include "features/misc/skybox.h"
#include "features/misc/tracer.h"
#include "features/misc/viewmodel.h"
#include "features/misc/worldcolor.h"
#include "features/visuals/chams.h"
#include "overlay/hook.h"

#include <windows.h>

namespace {

LONG CALLBACK crash_log(EXCEPTION_POINTERS* info) {
    if (!info || !info->ExceptionRecord) return EXCEPTION_CONTINUE_SEARCH;
    const EXCEPTION_RECORD* record = info->ExceptionRecord;

    switch (record->ExceptionCode) {
    case EXCEPTION_ACCESS_VIOLATION:
    case EXCEPTION_ILLEGAL_INSTRUCTION:
    case EXCEPTION_PRIV_INSTRUCTION:
    case EXCEPTION_INT_DIVIDE_BY_ZERO:
    case EXCEPTION_STACK_OVERFLOW:
    case 0xC0000374u:
    case 0xC0000409u:
        break;
    default:
        return EXCEPTION_CONTINUE_SEARCH;
    }

    const void* at = record->ExceptionAddress;
    HMODULE owner = nullptr;
    char name[MAX_PATH]{};
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                               GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           static_cast<LPCSTR>(at), &owner) &&
        owner)
        GetModuleFileNameA(owner, name, sizeof(name));

    vsp::log::write("[crash] code=%08lX at=%p module=%s base=%p", record->ExceptionCode, at,
                    name[0] ? name : "?", reinterpret_cast<void*>(owner));
    if (record->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && record->NumberParameters >= 2) {
        const ULONG_PTR kind = record->ExceptionInformation[0];
        vsp::log::write("[crash] %s %p", kind == 8 ? "execute" : (kind ? "write" : "read"),
                        reinterpret_cast<void*>(record->ExceptionInformation[1]));
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

DWORD WINAPI boot(void*) {
    vsp::log::write("boot: thread started");
    int attempts = 0;
    while (!vsp::internal::install()) {
        ++attempts;
        vsp::log::write("boot: install attempt %d failed, retrying", attempts);
        Sleep(500);
    }
    vsp::log::write("boot: hook installed after %d attempt(s)", attempts + 1);

    for (int i = 0; i < 20 && !vsp::misc::install_camera(); ++i) Sleep(250);

    for (int i = 0; i < 20 && !vsp::chams::install(); ++i) Sleep(250);

    for (int i = 0; i < 20 && !vsp::misc::install_legs_removal(); ++i) Sleep(250);
    for (int i = 0; i < 20 && !vsp::misc::install_scope_removal(); ++i) Sleep(250);
    for (int i = 0; i < 20 && !vsp::misc::install_crosshair_removal(); ++i) Sleep(250);

    for (int i = 0; i < 20 && !vsp::misc::install_skybox(); ++i) Sleep(250);
    for (int i = 0; i < 20 && !vsp::misc::install_world_color(); ++i) Sleep(250);
    for (int i = 0; i < 20 && !vsp::misc::install_scene(); ++i) Sleep(250);
    for (int i = 0; i < 20 && !vsp::viewmodel::install_viewbob(); ++i) Sleep(250);
    for (int i = 0; i < 20 && !vsp::movement::install(); ++i) Sleep(250);

    if (!vsp::tracer::install())
        vsp::log::write("boot: bullet tracer not installed (see tracer: lines)");

    vsp::config::load_autoload();
    return 0;
}

}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;

    vsp::log::set_module(module);
    AddVectoredExceptionHandler(1, crash_log);
    vsp::log::write("attach: module=%p path=%ls", module, vsp::log::file_path());
    vsp::log::write("attach: pid=%lu thread=%lu", GetCurrentProcessId(), GetCurrentThreadId());

    HANDLE thread = CreateThread(nullptr, 0, boot, nullptr, 0, nullptr);
    if (!thread) {
        vsp::log::write("attach: CreateThread failed: %s", vsp::log::error(GetLastError()));
        return TRUE;
    }
    vsp::log::write("attach: boot thread=%p", thread);
    CloseHandle(thread);
    return TRUE;
}
