# Vendored GLFW (Windows only)

Windows builds of mdgui link this prebuilt GLFW **statically**, the same way
candlelib links the prebuilt libusb in `candlelib/third_party/libusb`.
Linux and macOS use the system GLFW instead and ignore this directory.

Vendoring it keeps the Windows cross-build offline and reproducible: the
version is pinned by the files here rather than by a download step in CI.

## Layout

    inc/GLFW/glfw3.h          headers, as shipped upstream
    inc/GLFW/glfw3native.h
    lib/windows/libglfw3.a    static library for x86_64-w64-mingw32

Only the static library is kept. The upstream archive also ships `glfw3.dll`
and the import library `libglfw3dll.a` for dynamic linking; neither is used,
because the Windows installer packages no DLLs, so mdgui must be self
contained.

## Updating

1. Download `glfw-<version>.bin.WIN64.zip` from
   https://github.com/glfw/glfw/releases
2. Copy `include/GLFW/*.h` into `inc/GLFW/`
3. Copy `lib-mingw-w64/libglfw3.a` into `lib/windows/` (nothing else from that folder)
4. Update the version below and the GLFW entry in `../../../THIRD_PARTY_NOTICES.txt`

`lib/windows/` is force-tracked via a negation in the repo `.gitignore`,
because `*.a` is ignored globally.

## Current version

GLFW 3.4 (Zlib license, see THIRD_PARTY_NOTICES.txt)
