# Shared tools

## candlesdk-win-driver.exe

WinUSB driver installer for CANdle, shipped inside both Windows installers.
The candletool and mdgui packages each install it to `bin/`; mdgui's NSIS
script also runs it on install (see `candlegui/cmake/CPackConfig.cmake`).

It lives here because both packages need the same binary. It used to be
committed twice, once under `candletool/tools/` and once under
`candlegui/tools/`, which meant every update added two 6.7 MB blobs to history.
Reference it as `${CMAKE_CURRENT_SOURCE_DIR}/../tools/candlesdk-win-driver.exe`
rather than copying it again.

`*.exe` is ignored globally, so this file is tracked via the
`!candlesdk-win-driver.exe` negation in the repo `.gitignore`.
