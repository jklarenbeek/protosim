#!/usr/bin/env bash
# Host tools: Emscripten 7.0.5, Meson 1.9.1, Ninja, pkg-config, curl and GNU tar.
# Keep the port cache distinct from native include and library search paths.
set -euo pipefail
d=${WORKBENCH_DEPS:-build/workbench}
mkdir -p "$d"
d=$(realpath "$d")
cd "$d"
fetch() {
  local archive=$1 url=$2 sha=$3 folder=$4
  if [[ ! -f $archive ]]; then
    curl -fsSL --retry 3 "$url" -o "$archive.part"
    mv "$archive.part" "$archive"
  fi
  echo "$sha  $archive" | sha256sum --check
  if [[ ! -d $folder ]]; then tar -xf "$archive"; fi
}
fetch cairo-1.18.4.tar.xz https://cairographics.org/releases/cairo-1.18.4.tar.xz \
  445ed8208a6e4823de1226a74ca319d3600e83f6369f99b14265006599c32ccb cairo-1.18.4
fetch pixman-0.44.2.tar.gz https://cairographics.org/releases/pixman-0.44.2.tar.gz \
  6349061ce1a338ab6952b92194d1b0377472244208d47ff25bef86fc71973466 pixman-0.44.2
fetch fonts.tar.bz2 https://github.com/dejavu-fonts/dejavu-fonts/releases/download/version_2_37/dejavu-fonts-ttf-2.37.tar.bz2 \
  fa9ca4d13871dd122f61258a80d01751d603b4d3ee14095d65453b4e846e17d7 dejavu-fonts-ttf-2.37
embuilder build sdl3 freetype
prefix="$d/install"
mkdir -p "$prefix"
sysroot=$(emcc --print-file-name=libc.a |sed 's,/lib/wasm32-emscripten/libc.a,,')
test -e "$sysroot/lib/pkgconfig/freetype2.pc"
cat > wasm.ini <<CROSS
[binaries]
c = 'emcc'
ar = 'emar'
strip = 'emstrip'
pkg-config = 'pkg-config'
[host_machine]
system = 'emscripten'
cpu_family = 'wasm32'
cpu = 'wasm32'
endian = 'little'
[properties]
needs_exe_wrapper = true
pkg_config_libdir = ['$prefix/lib/pkgconfig', '$sysroot/lib/pkgconfig']
[built-in options]
c_args = ['-Oz','-Wno-unused-command-line-argument']
c_link_args = ['-Oz']
CROSS
export PKG_CONFIG_PATH="" PKG_CONFIG_LIBDIR="$prefix/lib/pkgconfig:$sysroot/lib/pkgconfig"
common=(--cross-file=wasm.ini --prefix="$prefix" --libdir=lib --default-library=static --buildtype=minsize --wrap-mode=nofallback -Dauto_features=disabled)
build() {
  local dest=$1 src=$2
  shift 2
  if [[ ! -f $dest/build.ninja ]]; then meson setup "$dest" "$src" "${common[@]}" "$@"; fi
  ninja -C "$dest" -j"${EMCC_CORES:-4}" install
}
build pix-build pixman-0.44.2
build cairo-build cairo-1.18.4 -Dfreetype=enabled -Dpng=disabled
