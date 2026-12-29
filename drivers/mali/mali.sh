#!/bin/sh
# builds PanVK, Mesa's Vulkan driver for Mali, for HarmonyOS: output build/vulkan.mali.so
# Mesa's own PanVK talks to the kernel driver of mainline Linux, which phones do not have. The one of phones is Arm's (/dev/mali0, "kbase").
# The backend for it, and the newest Malis (Immortalis-G925, Mali-G2-Ultra of XRING O3), are github.com/freefrank/mali-g2-panvk:
# a Mesa tree with both added, fetched at the commit named here (Mesa's own does not know Mali-G2-Ultra yet). Its driver/ is the tree.
# What HarmonyOS needs is added from ../mesa/mesa.patch, its six parts that every driver here needs, and from mali.patch.
#   sh drivers/mali/mali.sh       on Linux only: a part of the driver is OpenCL, compiled by tools that are built first for the computer
# Needed: what ../mesa/mesa.sh needs, git, pkg-config, and for these tools LLVM, clang, libclc, SPIRV-Tools and the SPIR-V translator with their headers (.github/actions/parts/action.yml)
set -e; cd "$(dirname "$0")"; H=$PWD; R=$(cd "$H/../.." && pwd); cd "$R"; . tools/env.sh; S=$(cd "$SYSROOT" && pwd); mkdir -p build/mali; W=$R/build/mali
PANVK=https://github.com/freefrank/mali-g2-panvk.git; PANVK_SHA=87f90f3fdebd8888fcdb86a539f75b158f80eca1; DRM=libdrm-2.4.125
OC=$(dirname "$LLD")/rust-objcopy; mkdir -p "$W/bin" "$W/lib"; ln -sf "$LLD" "$W/bin/ld.lld"; cp drivers/mesa/gnuar "$W/bin/"; chmod 755 "$W/bin/gnuar"
get() { for i in 1 2 3; do git -C "$1" fetch -q --depth 1 $4 "$2" "$3" && return; sleep 15; done; return 1; }
export GIT_AUTHOR_NAME=msh GIT_AUTHOR_EMAIL=msh@localhost GIT_COMMITTER_NAME=msh GIT_COMMITTER_EMAIL=msh@localhost
if [ ! -d "$W/mesa" ]; then rm -rf "$W/mesa.new"; git init -q "$W/mesa.new"; get "$W/mesa.new" $PANVK $PANVK_SHA; git -C "$W/mesa.new" checkout -q $PANVK_SHA
  # its driver/ is the Mesa tree; the rest of that repository (Android, desktop Linux) is not used here
  # of the patch for Turnip and zink, what every driver needs here
  awk '/^diff /{ on=0; next } /^--- /{ on=$2 ~ /^a\/(meson\.build|src\/compiler\/spirv\/spirv_to_nir\.c|src\/util\/(compress|disk_cache_os|log)\.c|src\/vulkan\/runtime\/vk_device\.c)$/ } on' drivers/mesa/mesa.patch > "$W/common.patch"; [ "$(grep -c '^--- ' "$W/common.patch")" = 6 ] || { echo "mesa.patch no longer has the six parts that the Mali driver needs too"; exit 1; }; patch -s -p1 -d "$W/mesa.new/driver" < "$W/common.patch"
  [ ! -f "$H/mali.patch" ] || patch -s -p1 -d "$W/mesa.new/driver" < "$H/mali.patch"
  # its include/vulkan keeps Mesa's copy of the Khronos headers, without vulkan_ohos.h, which vulkan.h includes when VK_USE_PLATFORM_OHOS is set; the sysroot's Vulkan headers have it
  [ -f "$W/mesa.new/driver/include/vulkan/vulkan_ohos.h" ] || cp "$S/vulkan/vulkan/vulkan_ohos.h" "$W/mesa.new/driver/include/vulkan/"
  mv "$W/mesa.new/driver" "$W/mesa"; rm -rf "$W/mesa.new"; fi
quiet() { L=$W/$1.log; shift; "$@" > "$L" 2>&1 || { grep -E 'error|ERROR|FAILED|undefined' "$L" | head -40; tail -25 "$L"; exit 1; }; }
NONE="-Dbuildtype=release -Dplatforms= -Dgallium-drivers= -Dvulkan-drivers=panfrost -Dopengl=false -Dgles1=disabled -Dgles2=disabled -Degl=disabled -Dglx=disabled -Dgbm=disabled -Dzstd=disabled"
# the compilers for the driver's own shaders, for the computer
if [ ! -x "$W/host/src/panfrost/clc/panfrost_compile" ]; then rm -rf "$W/host"; quiet host-setup meson setup "$W/host" "$W/mesa" $NONE -Dllvm=enabled -Dmesa-clc=enabled -Dinstall-mesa-clc=true -Dprecomp-compiler=enabled -Dinstall-precomp-compiler=true; quiet host ninja -C "$W/host" src/compiler/clc/mesa_clc src/compiler/spirv/vtn_bindgen2 src/panfrost/clc/panfrost_compile; fi
for x in src/compiler/clc/mesa_clc src/compiler/spirv/vtn_bindgen2 src/panfrost/clc/panfrost_compile; do ln -sf "$W/host/$x" "$W/bin/"; done
PKG=pkg-config; PKGDIR=$W/drm/lib/pkgconfig; . "$R/drivers/mesa/cross.sh"
clang -target aarch64-linux-musl -O2 -fPIC -ffreestanding -c "$H/libc.c" -o "$W/lib/libc_more.o"; "$W/bin/gnuar" csr "$W/lib/libcxxshim.a" "$W/lib/cxx.o" "$W/lib/libc_more.o"
# libdrm: Mesa's common parts want its declarations; nothing of it is used with Arm's driver
if [ ! -f "$PKGDIR/libdrm.pc" ]; then rm -rf "$W/libdrm" "$W/drmout"; git clone -q --depth 1 -b $DRM https://gitlab.freedesktop.org/mesa/libdrm.git "$W/libdrm"
  quiet drm-setup meson setup "$W/drmout" "$W/libdrm" --cross-file "$W/cross.ini" --prefix="$W/drm" --libdir=lib -Dbuildtype=release -Ddefault_library=static -Dintel=disabled -Dradeon=disabled -Damdgpu=disabled -Dnouveau=disabled -Dvmwgfx=disabled -Domap=disabled -Dexynos=disabled -Dfreedreno=disabled -Dtegra=disabled -Dvc4=disabled -Detnaviv=disabled -Dcairo-tests=disabled -Dman-pages=disabled -Dvalgrind=disabled -Dtests=false -Dudev=false; quiet drm ninja -C "$W/drmout" install; fi
export PATH="$W/bin:$PATH"
# the driver's own shaders are compiled here by the host tools, with the defaults of that tree, which its build.sh keeps as the driver was measured with
export PAN_G2_ISEL2="${PAN_G2_ISEL2:-0}" PAN_G2_LATENCY="${PAN_G2_LATENCY:-96}" PAN_G2_BDA_PUSH="${PAN_G2_BDA_PUSH:-197}" PAN_G2_IDVS_MERGE="${PAN_G2_IDVS_MERGE:-0}" PAN_G2_REASSOC="${PAN_G2_REASSOC:-0}" PAN_G2_PREAMBLE="${PAN_G2_PREAMBLE:-0}" PAN_G2_UNROLL="${PAN_G2_UNROLL:-0}" PAN_G2_FAU_SLOTS="${PAN_G2_FAU_SLOTS:-64}"
# kbase is no longer a choice of this tree: its backend is always built
[ -f "$W/out/build.ninja" ] || quiet setup meson setup "$W/out" "$W/mesa" --cross-file "$W/cross.ini" --wrap-mode=nodownload $NONE -Db_ndebug=true -Dpanvk-g2-lsfg=false -Dmesa-clc=system -Dprecomp-compiler=system -Dllvm=disabled -Dshader-cache=enabled -Dshader-cache-max-size=256M -Dzlib=disabled -Dexpat=disabled -Dxmlconfig=disabled -Dlibunwind=disabled -Dvalgrind=disabled -Dbuild-tests=false -Dvideo-codecs= -Dtools= -Dvulkan-icd-dir=x
quiet link ninja -C "$W/out" src/panfrost/vulkan/libvulkan_panfrost.so
DYLD_LIBRARY_PATH=${OC%/lib/rustlib*}/lib LD_LIBRARY_PATH=${OC%/lib/rustlib*}/lib "$OC" --strip-unneeded "$W/out/src/panfrost/vulkan/libvulkan_panfrost.so" "$R/build/vulkan.mali.so"; ls -la "$R/build/vulkan.mali.so"
# msh: debug aid, unstripped driver kept for symbolizing crashes (uploaded as artifact mali-debug)
cp "$W/out/src/panfrost/vulkan/libvulkan_panfrost.so" "$R/build/vulkan.mali.debug.so"
# musl's library, which it was linked against, has these and HarmonyOS' has not: with one of them missing the driver is not loaded at all, and HarmonyOS' renderer ends at its first picture
N=$(ls /usr/bin/llvm-nm /usr/lib/llvm-*/bin/llvm-nm 2>/dev/null | head -1); if "$N" -D --undefined-only "$R/build/vulkan.mali.so" | grep -E ' pthread_(cancel|setcancel)'; then echo "HarmonyOS' C library does not have these"; rm "$R/build/vulkan.mali.so"; exit 1; fi
