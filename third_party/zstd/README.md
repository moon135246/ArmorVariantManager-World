# Zstandard 1.5.7

WorldDiff uses the BSD license in `LICENSE`. The original single-file build template and source are from [Zstandard v1.5.7](https://github.com/facebook/zstd/tree/v1.5.7/build/single_file_libs). The release ZIP used here has SHA-256 `7897bc5d620580d9b7cd3539c44b59d78f3657d33663fe97a145e07b4ebd69a4`.

The plugin links the decompression code statically. The build-time packer uses the encoder. No third-party runtime DLL or network access is needed to build or use WorldDiff.

To regenerate the vendored files, copy `LICENSE`, `lib/zstd.h` and `lib/zstd_errors.h` from that archive. In `build/single_file_libs`, copy `zstd-in.c` to `fonts-in.c`, omitting the line `#define ZSTD_MULTITHREAD` and the four lines beginning with `#include "dictBuilder/`. The build uses one compression thread and no dictionary training. Generate `zstd.c` with the upstream tool.

```text
python combine.py -r ../../lib -x legacy/zstd_legacy.h -o zstd.c fonts-in.c
```

These files use LF in Git. Remove the final empty line from the generated C file. Keep the upstream copyright and license text intact.
