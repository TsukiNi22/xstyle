#!/usr/bin/env bash
#
# Edition:
##  24/12/2026 by Tsukini
#
# File Name:
##  bundle_windows.sh
#
# File Description:
##  Cross compile xstyle.exe (MinGW-w64), pack it with every dll it needs (stripped) and their licences:
##  dist/xstyle-windows-x64.zip, and with --installer the setup: dist/xstyle-windows-x64-setup.exe (NSIS, LZMA)
#
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SYSROOT="${MINGW_SYSROOT:-/usr/x86_64-w64-mingw32/sys-root/mingw}"
BUILD="$ROOT/build-windows"
DIST="$ROOT/dist/xstyle-windows-x64"
ZIP="$ROOT/dist/xstyle-windows-x64.zip"
SETUP="$ROOT/dist/xstyle-windows-x64-setup.exe"
OBJDUMP="${OBJDUMP:-x86_64-w64-mingw32-objdump}"
STRIP="${STRIP:-x86_64-w64-mingw32-strip}"
MAKENSIS="${MAKENSIS:-makensis}" # (mingw32-nsis)
BUILD_EXE=1
INSTALLER=0

usage() {
    echo "Usage: scripts/bundle_windows.sh [--no-build] [--installer]"
    echo "  --no-build   pack the xstyle.exe already built at the root (the CI builds it with the packages)"
    echo "  --installer  also build the setup (NSIS: mingw32-nsis, MAKENSIS=<command> for another makensis)"
    exit 1
}

die() { echo "bundle_windows: $*" >&2; exit 1; }

for arg in "$@"; do
    case "$arg" in
        --no-build) BUILD_EXE=0 ;;
        --installer) INSTALLER=1 ;;
        -h|--help) usage ;;
        *) echo "Error: unknown argument '$arg'" >&2; usage ;;
    esac
done

[[ -d "$SYSROOT/bin" ]] || die "MinGW sysroot not found ($SYSROOT)"
for tool in "$OBJDUMP" "$STRIP" zip rpm; do
    command -v "$tool" > /dev/null || die "$tool missing"
done
if [[ "$INSTALLER" -eq 1 ]]; then
    command -v "${MAKENSIS%% *}" > /dev/null || die "makensis missing (sudo dnf install mingw32-nsis)"
fi

# Build
if [[ "$BUILD_EXE" -eq 1 ]]; then
    cmake -S "$ROOT" -B "$BUILD" -DCMAKE_TOOLCHAIN_FILE="$ROOT/cmake/toolchain/mingw-w64.cmake" -DCMAKE_BUILD_TYPE=Optimized
    cmake --build "$BUILD" --parallel "${JOBS:-2}"
fi
[[ -f "$ROOT/xstyle.exe" ]] || die "xstyle.exe not built"

# The exe, then every dll it imports (recursively): a dll out of the sysroot is one of Windows
rm -rf "$DIST"
mkdir -p "$DIST/licenses"
cp "$ROOT/xstyle.exe" "$ROOT/LICENSE" "$DIST/"
queue=("$DIST/xstyle.exe")
declare -A packages=()
while [[ ${#queue[@]} -gt 0 ]]; do
    file="${queue[0]}"
    queue=("${queue[@]:1}")
    while read -r dll; do
        [[ -n "$dll" && -f "$SYSROOT/bin/$dll" && ! -f "$DIST/$dll" ]] || continue
        cp "$SYSROOT/bin/$dll" "$DIST/"
        queue+=("$DIST/$dll")
        package="$(rpm -qf --qf '%{NAME}' "$SYSROOT/bin/$dll")" || die "no package owns $dll: licence unknown"
        packages[$package]=1
    done < <("$OBJDUMP" -p "$file" | sed -n 's/^\s*DLL Name: //p')
done

# Licences of the shipped dlls: the packages owning them, their licence texts when they have them
for package in "${!packages[@]}"; do
    rpm -q --qf '%{NAME} %{VERSION}: %{LICENSE} (%{URL})\n' "$package" >> "$DIST/licenses/THIRD_PARTY.txt"
    # A MinGW package without a licence file (openssl, zlib): the text of the native one is the same
    for owner in "$package" "${package#mingw64-}-libs" "${package#mingw64-}"; do
        texts="$(rpm -qL "$owner" 2> /dev/null)" && [[ -n "$texts" ]] && break
    done
    while IFS= read -r text; do
        [[ -f "$text" ]] && mkdir -p "$DIST/licenses/$package" && cp "$text" "$DIST/licenses/$package/"
    done <<< "$texts"
done
[[ ! -f "$DIST/licenses/THIRD_PARTY.txt" ]] || sort -o "$DIST/licenses/THIRD_PARTY.txt" "$DIST/licenses/THIRD_PARTY.txt"

# No debug symbols in what is shipped
find "$DIST" \( -name "*.dll" -o -name "*.exe" \) -exec "$STRIP" --strip-unneeded {} +

(cd "$ROOT/dist" && rm -f "$ZIP" && zip -qr "$ZIP" xstyle-windows-x64)
echo "bundle_windows: $ZIP ($(du -h "$ZIP" | cut -f1))"

if [[ "$INSTALLER" -eq 1 ]]; then
    VERSION="$(sed -n 's/^project(${TARGET} VERSION \([0-9.]*\) .*/\1/p' "$ROOT/CMakeLists.txt")"
    [[ -n "$VERSION" ]] || die "version not found in CMakeLists.txt"
    # What the uninstaller removes: the files of the bundle, then their folders (deepest first, only when empty)
    FILES="$ROOT/dist/xstyle-windows-x64-uninstall.nsh"
    {
        find "$DIST" -type f -printf '%P\n' | sed 's/\$/$$/g; s|/|\\|g; s/.*/Delete "$INSTDIR\\&"/'
        find "$DIST" -mindepth 1 -depth -type d -printf '%P\n' | sed 's/\$/$$/g; s|/|\\|g; s/.*/RMDir "$INSTDIR\\&"/'
    } > "$FILES"
    # shellcheck disable=SC2086 # MAKENSIS may be a command with its arguments (a wrapper)
    $MAKENSIS -V2 -DVERSION="$VERSION" -DSOURCE="$DIST" -DFILES="$FILES" -DOUTFILE="$SETUP" "$ROOT/packaging/windows/xstyle.nsi"
    echo "bundle_windows: $SETUP ($(du -h "$SETUP" | cut -f1))"
fi
