#pragma once
/* Optional extension shared by native and Web v1 registrations. */
#include "WorldPluginHub.h"
#ifdef __cplusplus
extern "C" {
#endif

enum { WPH_LANGUAGE_ABI_V1=1, WPH_LANG_NONE=0, WPH_LANG_ZH=1, WPH_LANG_EN=2 };

/* Hub UI thread, once during bind and again on each change. context is the
   original registration context. page is the currently mounted native child
   for this handle, or NULL. Never retain it. Do not wait or unregister here. */
typedef void (WINAPI *WphLanguageChanged)(WphHandle handle, uint32_t language, HWND page, void *context);

typedef struct WphLocalizationV1 {
    uint32_t size;
    uint32_t abi;
    /* Optional, copied UTF-16. NULL or empty uses the registration's own text.
       Same limits as registration (128 name / 256 description). */
    const wchar_t *name_zh;
    const wchar_t *name_en;
    const wchar_t *description_zh;
    const wchar_t *description_en;
    WphLanguageChanged on_change; /* optional */
} WphLocalizationV1;

typedef struct WphLanguageApiV1 {
    uint32_t size;
    uint32_t abi;
    uint32_t (WINAPI *get_language)(void); /* any thread, NONE before startup */
    /* Only bind your own live registration. NULL clears a binding.
       Successful unregister drops the binding. No global setter. */
    WphResult (WINAPI *bind)(WphHandle handle, const WphLocalizationV1 *localization);
} WphLanguageApiV1;

typedef const WphLanguageApiV1 *(WINAPI *WphGetLanguageApi)(uint32_t abi);
static inline const WphLanguageApiV1 *WphFindLanguageApiV1(void) {
    HMODULE module=GetModuleHandleW(L"WorldPluginHub.dll");
    if (!module) return NULL;
    FARPROC symbol=GetProcAddress(module,"WorldPluginHub_GetLanguageApi");
    if (!symbol) return NULL;
    WphGetLanguageApi get;
    memcpy(&get,&symbol,sizeof(get));
    const WphLanguageApiV1 *api=get(WPH_LANGUAGE_ABI_V1);
    return api && api->abi==WPH_LANGUAGE_ABI_V1 && api->size>=sizeof(*api)
        && api->get_language && api->bind ? api : NULL;
}
#ifdef __cplusplus
}
#endif
