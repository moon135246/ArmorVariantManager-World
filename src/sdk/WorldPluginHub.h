#pragma once
/* World Plugin Hub v1 • Windows x64 • C ABI. All strings are UTF-16 except id. */
#include <windows.h>
#include <stdint.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { WPH_ABI_V1 = 1 };
typedef uint64_t WphHandle;
typedef int32_t WphResult;
enum {
    WPH_OK = 0, WPH_NOT_READY = 1, WPH_INVALID = 2,
    WPH_DUPLICATE_ID = 3, WPH_NOT_FOUND = 4, WPH_BUSY = 5, WPH_ERROR = 6
};

/* Supply exactly one callback. Both run on the Hub UI thread, outside DllMain.
   create_page returns a new direct WS_CHILD of parent on the calling thread.
   The Hub sizes, shows and destroys it. Window resources belong to the plugin.
   open_window returns TRUE once the plugin accepts the request to show its UI. */
typedef HWND (WINAPI *WphCreatePage)(HWND parent, void *context);
typedef BOOL (WINAPI *WphOpenWindow)(HWND game, void *context);

typedef struct WphPluginV1 {
    uint32_t size;
    const char *id;              /* 1..96 characters: a-z 0-9 . _ - */
    const wchar_t *name;         /* 1..128 UTF-16 code units */
    const wchar_t *version;      /* optional, up to 48 code units */
    const wchar_t *description;  /* optional, up to 256 code units */
    void *context;
    WphCreatePage create_page;
    WphOpenWindow open_window;
} WphPluginV1;

typedef struct WphApiV1 {
    uint32_t size;
    uint32_t abi;
    WphResult (WINAPI *register_plugin)(const WphPluginV1 *plugin, WphHandle *handle);
    WphResult (WINAPI *unregister_plugin)(WphHandle handle);
} WphApiV1;

typedef const WphApiV1 *(WINAPI *WphGetApi)(uint32_t abi);

/* Optional dependency. Call again from a worker/tick if the loader is still
   starting. register_plugin may return WPH_NOT_READY until the UI is ready. */
static inline const WphApiV1 *WphFindApiV1(void) {
    HMODULE module = GetModuleHandleW(L"WorldPluginHub.dll");
    if (!module) return NULL;
    FARPROC symbol = GetProcAddress(module, "WorldPluginHub_GetApi");
    if (!symbol) return NULL;
    WphGetApi get_api;
    memcpy(&get_api, &symbol, sizeof(get_api));
    const WphApiV1 *api = get_api(WPH_ABI_V1);
    return api && api->abi == WPH_ABI_V1 && api->size >= sizeof(*api) ? api : NULL;
}

#ifdef __cplusplus
}
#endif
