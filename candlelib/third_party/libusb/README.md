# Vendored libusb (Windows only)

Windows builds of candlelib link this prebuilt libusb **statically**
(`LIBUSB_WINDOWS_STATIC` in `candlelib/CMakeLists.txt`). Linux and macOS use
the system libusb found by `cmake/modules/Findlibusb.cmake` and ignore this
directory.

## Layout

    inc/libusb-1.0/libusb.h    header, as shipped upstream
    lib/windows/libusb-1.0.a   static library for x86_64-w64-mingw32

Only the static library is kept. The upstream archive also ships
`libusb-1.0.dll` and the import library `libusb-1.0.dll.a`; neither is used,
because no CANdle-SDK installer packages DLLs. They were tracked unused for a
long time, so do not copy them back in.

## Licensing

libusb is LGPL-2.1-or-later and is linked statically. `THIRD_PARTY_NOTICES.txt`
covers this by keeping the unmodified library here and publishing the full
CANdle-SDK source, so a user can rebuild and relink against their own libusb.
Keeping this `.a` is what makes that possible; do not remove it.

`lib/windows/` is force-tracked via a negation in the repo `.gitignore`,
because `*.a` is ignored globally.
