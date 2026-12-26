// SPDX-License-Identifier: GPL-3.0-only
// Build-time only. The two complete, unmodified OTFs form one checksummed frame.
#include "FontIds.h"
#include "../third_party/zstd/zstd.h"
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <vector>

namespace {
void Append(std::vector<char>& raw, const char* path, size_t expected) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file || file.tellg() != static_cast<std::streamoff>(expected))
        throw std::runtime_error(path);
    const auto pos = raw.size();
    raw.resize(pos + expected);
    file.seekg(0);
    if (!file.read(raw.data() + pos, expected) || std::memcmp(raw.data() + pos, "OTTO", 4))
        throw std::runtime_error(path);
}
void Checked(size_t result) {
    if (ZSTD_isError(result)) throw std::runtime_error(ZSTD_getErrorName(result));
}
}

int wmain(int argc, wchar_t** argv) try {
    if (argc != 2) return 2;
    std::vector<char> raw;
    raw.reserve(WORLDDIFF_REGULAR_BYTES + WORLDDIFF_BOLD_BYTES);
    Append(raw, "third_party/noto/NotoSansSC-Regular.otf", WORLDDIFF_REGULAR_BYTES);
    Append(raw, "third_party/noto/NotoSansSC-Bold.otf", WORLDDIFF_BOLD_BYTES);
    std::unique_ptr<ZSTD_CCtx, decltype(&ZSTD_freeCCtx)> ctx(ZSTD_createCCtx(), ZSTD_freeCCtx);
    if (!ctx) throw std::bad_alloc();
    Checked(ZSTD_CCtx_setParameter(ctx.get(), ZSTD_c_compressionLevel, 19));
    Checked(ZSTD_CCtx_setParameter(ctx.get(), ZSTD_c_checksumFlag, 1));
    std::vector<char> packed(ZSTD_compressBound(raw.size()));
    const size_t n = ZSTD_compress2(ctx.get(), packed.data(), packed.size(), raw.data(), raw.size());
    Checked(n);
    std::vector<char> check(raw.size());
    if (ZSTD_decompress(check.data(), check.size(), packed.data(), n) != raw.size() || check != raw)
        throw std::runtime_error("font round trip");
    std::ofstream output(std::filesystem::path(argv[1]), std::ios::binary);
    output.write(packed.data(), n);
    output.close();
    if (!output) throw std::runtime_error("writing font resource");
    std::printf("Noto Sans SC: verified %zu -> %zu bytes\n", raw.size(), n);
    return 0;
} catch (const std::exception& e) {
    std::fprintf(stderr, "Font packing failed: %s\n", e.what());
    return 1;
}
