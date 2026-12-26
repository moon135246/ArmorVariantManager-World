// SPDX-License-Identifier: GPL-3.0-only
// No window. Exercise real ImGui atlases, concurrent readers, and the GDI face.
#include "../src/EmbeddedFonts.h"
#include <array>
#include <barrier>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <thread>
#include <vector>
namespace {
using namespace worlddiff::fonts;
using Clock = std::chrono::steady_clock;
void Check(bool ok, const char* text) { if (!ok) throw std::runtime_error(text); }

void Original(Resource resource, const char* name) {
    std::ifstream input(name, std::ios::binary | std::ios::ate);
    Check(input && resource.data && input.tellg() == resource.size, "font size");
    std::vector<char> source(resource.size);
    input.seekg(0);
    Check(bool(input.read(source.data(), source.size())) &&
          !std::memcmp(resource.data, source.data(), source.size()), "OTF contents");
}

void Native(Resource regular) {
    DWORD count = 0;
    HANDLE installed = AddFontMemResourceEx(regular.data, regular.size, nullptr, &count);
    Check(installed && count, "register GDI font");
    HDC dc = CreateCompatibleDC(nullptr);
    HFONT font = CreateFontW(-22, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH, Family);
    Check(dc && font, "GDI memory context");
    auto old = SelectObject(dc, font);
    wchar_t face[LF_FACESIZE]{};
    const bool selected = GetTextFaceW(dc, LF_FACESIZE, face) && !wcscmp(face, Family);
    SelectObject(dc, old);
    DeleteObject(font);
    DeleteDC(dc);
    Check(RemoveFontMemResourceEx(installed) && selected, "native editor face");
}

double Panel(bool forceEmbedded) {
    auto* ctx = ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    auto& atlas = *io.Fonts;
    const auto start = Clock::now();
    const auto choice = LoadPanelFonts(atlas, atlas.GetGlyphRangesChineseSimplifiedCommon(),
                                       forceEmbedded ? std::filesystem::path{} : WindowsFontDirectory());
    Check(choice != Unavailable && (!forceEmbedded || choice == Embedded), "font selection");
    unsigned char* pixels{}; int w{}, h{};
    atlas.GetTexDataAsRGBA32(&pixels, &w, &h);
    const double ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    Check(pixels && w && h && atlas.Fonts.Size >= 1, "atlas");
    if (choice == Embedded) Check(atlas.Fonts.Size == 2, "both weights");
    for (auto* font : atlas.Fonts)
        for (wchar_t c : std::wstring_view(L"AVM World 2.1.2 差分管理器 世界 形态键 网格溶解"))
            Check(font->IsGlyphInFont(c), "Chinese or English glyph");
    std::printf("panel choice=%s faces=%d atlas=%dx%d ms=%.3f\n",
                choice == Embedded ? "Noto" : "YaHei", atlas.Fonts.Size, w, h, ms);
    ImGui::DestroyContext(ctx);
    return ms;
}
}

int main() try {
    Panel(false);
    constexpr size_t readers = 8;
    std::barrier gate(readers);
    std::array<std::thread, readers> threads;
    std::array<Resource, readers> results{};
    for (size_t i = 0; i < readers; ++i) threads[i] = std::thread([&, i] {
        gate.arrive_and_wait();
        results[i] = Read(i % 2 ? WORLDDIFF_FONT_BOLD : WORLDDIFF_FONT_REGULAR);
    });
    for (auto& t : threads) t.join();
    for (size_t i = 0; i < readers; ++i)
        Check(results[i].data == results[i % 2].data, "shared buffer");
    Original(results[0], "third_party/noto/NotoSansSC-Regular.otf");
    Original(results[1], "third_party/noto/NotoSansSC-Bold.otf");
    Check(!Read(999).data, "unknown resource");
    Native(results[0]);
    Panel(true);
    Panel(true);
    Check(Read(WORLDDIFF_FONT_REGULAR).data == results[0].data &&
          Read(WORLDDIFF_FONT_BOLD).data == results[1].data, "survives atlas recreation");
    const auto module = reinterpret_cast<HMODULE>(&__ImageBase);
    const auto entry = FindResourceW(module, MAKEINTRESOURCEW(WORLDDIFF_FONT_PAIR), MAKEINTRESOURCEW(10));
    Check(entry != nullptr, "packed resource");
    const size_t size = SizeofResource(module, entry);
    auto data = static_cast<const unsigned char*>(LockResource(LoadResource(module, entry)));
    Check(data && size > 32 && size < PairBytes, "packed size");
    std::vector<unsigned char> corrupt(data, data + size);
    corrupt.back() ^= 1;
    Check(!Decode(nullptr, 0) && !Decode(data, 8) && !Decode(data, size - 1) &&
          !Decode(corrupt.data(), size), "invalid and truncated frames");
    std::printf("PASS both OTFs byte-exact, 8 readers, normal and embedded, 2 weights, GDI, bad frames. %zu -> %zu\n",
                PairBytes, size);
    return 0;
} catch (const std::exception& e) {
    std::fprintf(stderr, "FAIL %s\n", e.what());
    return 1;
}
