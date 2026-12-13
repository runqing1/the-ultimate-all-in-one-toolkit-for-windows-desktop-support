#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"
BUILD_DIR="$ROOT/build"
DIST_DIR="$ROOT/dist"
CC="${CC:-i686-w64-mingw32-gcc}"
WINDRES="${WINDRES:-i686-w64-mingw32-windres}"
NATIVE_CC="${NATIVE_CC:-cc}"
STRIP="${STRIP:-i686-w64-mingw32-strip}"

mkdir -p "$BUILD_DIR" "$DIST_DIR"

"$NATIVE_CC" -std=c99 -O2 -Wall -Wextra -Werror -Isrc \
    tests/test_policy.c src/repair_policy.c \
    -o "$BUILD_DIR/test_policy"
"$BUILD_DIR/test_policy"

"$NATIVE_CC" -std=c99 -O2 -Wall -Wextra -Werror -Isrc \
    tests/test_device_policy.c src/device_policy.c \
    -o "$BUILD_DIR/test_device_policy"
"$BUILD_DIR/test_device_policy"

"$NATIVE_CC" -std=c99 -O2 -Wall -Wextra -Werror -Isrc \
    tests/test_net_policy.c src/net_policy.c \
    -o "$BUILD_DIR/test_net_policy"
"$BUILD_DIR/test_net_policy"

"$NATIVE_CC" -std=c99 -O2 -Wall -Wextra -Werror -Isrc \
    tests/test_projector_policy.c src/projector_policy.c \
    -o "$BUILD_DIR/test_projector_policy"
"$BUILD_DIR/test_projector_policy"

"$WINDRES" -I"$ROOT/src" "$ROOT/src/app.rc" -O coff \
    -o "$BUILD_DIR/app.res"

"$CC" -std=c99 -O2 -Wall -Wextra -Werror -municode -DUNICODE -D_UNICODE \
    -DWINVER=0x0601 -D_WIN32_WINNT=0x0601 \
    -Isrc \
    src/main.c src/repair.c src/repair_log.c src/repair_services.c \
    src/repair_print.c src/repair_policy.c src/device_policy.c \
    src/net_policy.c src/network.c src/network_repair.c src/network_ui.c \
    src/projector_policy.c src/projector_config.c src/projector_display.c \
    src/projector_ddc.c src/projector_pjlink.c src/projector_report.c \
    src/projector_testpattern.c src/projector_ui.c \
    src/toolbox_home.c \
    "$BUILD_DIR/app.res" \
    -o "$DIST_DIR/ITDesktopToolbox.exe" \
    -static -static-libgcc \
    -Wl,--nxcompat -Wl,--dynamicbase -Wl,--subsystem,windows \
    -ladvapi32 -lshell32 -luser32 -lgdi32 -lcomctl32 \
    -lcomdlg32 -lwinspool -lnetapi32 -lole32 -lsetupapi -lwtsapi32 \
    -lws2_32 -liphlpapi -lwinhttp -ldnsapi -ldxva2

"$STRIP" "$DIST_DIR/ITDesktopToolbox.exe"
(
    cd "$DIST_DIR"
    sha256sum ITDesktopToolbox.exe > ITDesktopToolbox.exe.sha256
)
cp "$ROOT/network-targets.ini" "$DIST_DIR/network-targets.ini"
cp "$ROOT/projector-targets.ini" "$DIST_DIR/projector-targets.ini"
ls -lh "$DIST_DIR/ITDesktopToolbox.exe"
cat "$DIST_DIR/ITDesktopToolbox.exe.sha256"
