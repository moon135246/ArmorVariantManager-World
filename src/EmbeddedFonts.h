#pragma once
#include <windows.h>
#include <initializer_list>
#include <filesystem>
#include "imgui.h"
#include "FontIds.h"
#include "../third_party/zstd/zstd.h"
#include <cstring>
#include <memory>
#include <new>

extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace worlddiff::fonts {
inline constexpr wchar_t Family[] = L"Noto Sans SC";

struct Resource {
    void* data;
    DWORD size;
};

inline constexpr size_t PairBytes = WORLDDIFF_REGULAR_BYTES + WORLDDIFF_BOLD_BYTES;
using Buffer = std::unique_ptr<unsigned char[]>;

inline Buffer Decode(const void* data, size_t size) noexcept {
    if (!data || !size || ZSTD_getFrameContentSize(data, size) != PairBytes) return {};
    Buffer bytes(new (std::nothrow) unsigned char[PairBytes]);
    if (!bytes || ZSTD_decompress(bytes.get(), PairBytes, data, size) != PairBytes) return {};
    if (std::memcmp(bytes.get(), "OTTO", 4) ||
        std::memcmp(bytes.get() + WORLDDIFF_REGULAR_BYTES, "OTTO", 4)) return {};
    return bytes;
}

inline Resource Read(int id) noexcept {
    if (id != WORLDDIFF_FONT_REGULAR && id != WORLDDIFF_FONT_BOLD) return {};
    // ImGui keeps the supplied data for later glyph requests. One lazy,
    // thread-safe allocation covers both atlases and the native editor.
    static const Buffer pair = []() noexcept -> Buffer {
        HMODULE module = reinterpret_cast<HMODULE>(&__ImageBase);
        HRSRC entry = FindResourceW(module, MAKEINTRESOURCEW(WORLDDIFF_FONT_PAIR), MAKEINTRESOURCEW(10));
        if (!entry) return {};
        HGLOBAL loaded = LoadResource(module, entry);
        return loaded ? Decode(LockResource(loaded), SizeofResource(module, entry)) : Buffer{};
    }();
    if (!pair) return {};
    if (id == WORLDDIFF_FONT_REGULAR) return {pair.get(), WORLDDIFF_REGULAR_BYTES};
    return {pair.get() + WORLDDIFF_REGULAR_BYTES, WORLDDIFF_BOLD_BYTES};
}

inline std::filesystem::path WindowsFontDirectory() {
    wchar_t path[MAX_PATH]{};
    const UINT length = GetWindowsDirectoryW(path, MAX_PATH);
    if (!length || length >= MAX_PATH) return {};
    return std::filesystem::path(path) / L"Fonts";
}

enum FontChoice { Unavailable, Embedded, YaHei };

inline FontChoice LoadPanelFonts(ImFontAtlas& atlas, const ImWchar* ranges = nullptr,
                                 const std::filesystem::path& directory = WindowsFontDirectory()) {
    if (!directory.empty()) {
        ImFontConfig config;
        config.Flags |= ImFontFlags_NoLoadError;
        auto addFile = [&](const wchar_t* name) {
            const auto path = (directory / name).u8string();
            return atlas.AddFontFromFileTTF(reinterpret_cast<const char*>(path.c_str()), 22.0f, &config, ranges);
        };
        if (addFile(L"msyh.ttc")) {
            // Version 1.2.5 used the regular face for headings when bold was unavailable.
            addFile(L"msyhbd.ttc");
            return YaHei;
        }
    }
    for (int id : {WORLDDIFF_FONT_REGULAR, WORLDDIFF_FONT_BOLD}) {
        Resource resource = Read(id);
        if (!resource.data || !resource.size) return Unavailable;
        ImFontConfig config;
        config.FontDataOwnedByAtlas = false; // The shared decoded buffer outlives the atlas.
        if (!atlas.AddFontFromMemoryTTF(resource.data, static_cast<int>(resource.size),
                                        22.0f, &config, ranges)) return Unavailable;
    }
    return Embedded;
}
}
