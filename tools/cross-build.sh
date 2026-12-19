#!/bin/sh
# Cross-compiles R AppMarket for Haiku and leaves dist/<arch>/RAppMarket,
# resources attached (BEOS:TYPE/BEOS:ICON via rc+xres). Nothing has to run
# on Haiku itself. Every build uses a RenkuOS build tree inside a local
# Docker container:
#
#   tools/cross-build.sh arm64     gcc 13, the arm64 tree (haiku-builder)
#   tools/cross-build.sh x86_64    gcc 13, an x86_64 sysroot (haiku-chromium)
#   tools/cross-build.sh x86       the x86_gcc2 hybrid's modern x86 compiler
#                                  (gcc 13, secondary architecture; this is
#                                  what the rappmarket_x86 package ships)
#   tools/cross-build.sh gcc2      the same hybrid's primary gcc 2.95 -- a
#                                  check that the source still builds as
#                                  C++98 (dist/gcc2/RAppMarket, not packaged)
#
# Resources are attached with the arm64 tree's host-native rc/xres, which
# handle a Haiku ELF of any architecture.
#
#   ARM64_CONTAINER   default haiku-builder
#   ARM64_GENERATED   default /root/renku-arm64-work/generated.arm64
#   X64_CONTAINER     default haiku-chromium
#   X64_SYSROOT       default /root/sysroot-x64
#   X64_CXX           default /root/gen-x64/cross-tools-x86_64/bin/x86_64-unknown-haiku-g++
#   X86_CONTAINER     default vaio-p-builder
#   X86_GENERATED     default /vaio-p/work/generated.x86_gcc2h
#   X86_SOURCE        default /vaio-p/work/renku (Haiku source tree, gcc2 only)
#
# main.cpp never includes <ObjectList.h> (see its PtrList note) and calls
# BRepositoryCache::GetPackageInfos through dlsym, so one binary runs
# against both the Haiku nightly libpackage RenkuOS ships and R1 Beta 4's.
set -e

ARCH="$1"
HERE="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$HERE/dist/$ARCH"
mkdir -p "$OUT"
rm -f "$OUT/RAppMarket"

ARM64_CONTAINER="${ARM64_CONTAINER:-haiku-builder}"
ARM64_GENERATED="${ARM64_GENERATED:-/root/renku-arm64-work/generated.arm64}"
X64_CONTAINER="${X64_CONTAINER:-haiku-chromium}"
X64_SYSROOT="${X64_SYSROOT:-/root/sysroot-x64}"
X64_CXX="${X64_CXX:-/root/gen-x64/cross-tools-x86_64/bin/x86_64-unknown-haiku-g++}"
X86_CONTAINER="${X86_CONTAINER:-vaio-p-builder}"
X86_GENERATED="${X86_GENERATED:-/vaio-p/work/generated.x86_gcc2h}"
X86_SOURCE="${X86_SOURCE:-/vaio-p/work/renku}"

CXXFLAGS="-O2 -Wall -Wextra -Wno-multichar -Wno-unused-parameter"
SOURCES="main.cpp Bundles.h SafeOps.h Strings.h DoctorReport.h DiskUsage.h"

require_container() {
	docker exec "$1" true 2>/dev/null \
		|| { echo "container '$1' is not running" >&2; exit 1; }
}

# Attaches BEOS:TYPE/BEOS:ICON to $OUT/RAppMarket.
attach_resources() {
	require_container "$ARM64_CONTAINER"
	( cd "$HERE" && tar --no-xattrs -cf - RAppMarket.rdef -C "$OUT" RAppMarket ) \
		| docker exec -i "$ARM64_CONTAINER" sh -c "
			set -e
			W=/tmp/rappmarket-res-\$\$; mkdir -p \$W && cd \$W && tar xf -
			T=$ARM64_GENERATED/objects/linux/arm64/release/tools
			RC=\$T/rc/rc; [ -x \$RC ] || RC=\$T/rc
			export LD_LIBRARY_PATH=$ARM64_GENERATED/objects/linux/lib
			\$RC -o app.rsrc RAppMarket.rdef >&2
			\$T/xres -o RAppMarket app.rsrc >&2
			tar cf - RAppMarket; cd /; rm -rf \$W" \
		| tar xf - -C "$OUT"
	chmod +x "$OUT/RAppMarket"
}

case "$ARCH" in
arm64)
	require_container "$ARM64_CONTAINER"
	G="$ARM64_GENERATED"
	P="$G/objects/haiku/arm64/packaging/packages_build/minimum"
	( cd "$HERE" && tar --no-xattrs -cf - $SOURCES ) \
		| docker exec -i "$ARM64_CONTAINER" sh -c "
			set -e
			W=/tmp/rappmarket-cross-\$\$
			mkdir -p \$W/sysroot/boot/system && cd \$W && tar xf -
			ln -sfn $P/hpkg_-haiku_devel.hpkg/contents/develop \$W/sysroot/boot/system/develop
			SYSLIBS=\$(ls -d $G/build_packages/gcc_syslibs-*-arm64/lib | head -1)
			CXX=\"$G/cross-tools-arm64/bin/aarch64-unknown-haiku-g++ --sysroot=\$W/sysroot\"
			\$CXX -c main.cpp $CXXFLAGS -o main.o >&2
			\$CXX -o RAppMarket main.o -Xlinker -soname=_APP_ \
				-L$P/hpkg_-haiku.hpkg/contents/lib -L\$SYSLIBS -lbe -lpackage -ltranslation -lstdc++ >&2
			tar cf - RAppMarket; cd /; rm -rf \$W" \
		| tar xf - -C "$OUT"
	;;
x86_64)
	require_container "$X64_CONTAINER"
	( cd "$HERE" && tar --no-xattrs -cf - $SOURCES ) \
		| docker exec -i "$X64_CONTAINER" sh -c "
			set -e
			W=/tmp/rappmarket-cross-\$\$; mkdir -p \$W && cd \$W && tar xf -
			CXX=\"$X64_CXX --sysroot=$X64_SYSROOT\"
			\$CXX -c main.cpp $CXXFLAGS -o main.o >&2
			\$CXX -o RAppMarket main.o -Xlinker -soname=_APP_ \
				-L$X64_SYSROOT/boot/system/develop/lib -L$X64_SYSROOT/boot/system/lib \
				-lbe -lpackage -ltranslation -lstdc++ >&2
			tar cf - RAppMarket; cd /; rm -rf \$W" \
		| tar xf - -C "$OUT"
	;;
x86)
	require_container "$X86_CONTAINER"
	G="$X86_GENERATED"
	P="$G/objects/haiku/x86_gcc2/packaging/packages_build/regular"
	( cd "$HERE" && tar --no-xattrs -cf - $SOURCES ) \
		| docker exec -i "$X86_CONTAINER" sh -c "
			set -e
			W=/tmp/rappmarket-cross-\$\$; mkdir -p \$W && cd \$W && tar xf -
			TOOLS=\$(ls -d $G/objects/linux/*/release/tools | head -1)
			# package extract runs with a private copy of its libraries
			# whose attribute emulation is an empty directory of this run
			# (as in make-hpkg.sh): the build tree's attribute database is
			# neither read nor changed.
			mkdir -p lib && cp $G/objects/linux/lib/*.so lib/
			old=\$(grep -ao '/[[:alnum:]/._-]*/attributes' lib/libroot_build.so | head -1)
			new=\$W/a; while [ \${#new} -lt \${#old} ]; do new=\${new}a; done
			[ -n \"\$old\" ] && [ \${#new} -eq \${#old} ] || { echo \"cannot redirect \$old\" >&2; exit 1; }
			OLD=\$old NEW=\$new perl -0777 -pi -e 's/\\Q\$ENV{OLD}\\E\\0/\$ENV{NEW}\\0/' lib/libroot_build.so
			grep -q \"\$new\" lib/libroot_build.so && mkdir \"\$new\"
			export LD_LIBRARY_PATH=\$W/lib
			mkdir -p syslibs
			for p in gcc_x86_syslibs_devel gcc_x86_syslibs; do
				\$TOOLS/package/package extract -C syslibs \$(ls $G/download/\$p-*.hpkg | head -1) >&2
			done
			S=\$W/sysroot/boot/system
			mkdir -p \$S/develop/lib
			ln -sfn $P/hpkg_-haiku_devel.hpkg/contents/develop/headers \$S/develop/headers
			cp -a $P/hpkg_-haiku_x86_devel.hpkg/contents/develop/lib/x86 \$S/develop/lib/
			ln -sfn $P/hpkg_-haiku_x86.hpkg/contents/lib \$S/lib
			X86DEV=$P/hpkg_-haiku_x86_devel.hpkg/contents/develop
			CXX=\"$G/cross-tools-x86/bin/i586-pc-haiku-g++ --sysroot=\$S/../..\"
			\$CXX -c main.cpp $CXXFLAGS -I\$X86DEV/headers -o main.o >&2
			\$CXX -o RAppMarket main.o -Xlinker -soname=_APP_ \
				-B\$S/develop/lib/x86/ -L\$S/develop/lib/x86 \
				-L\$W/syslibs/develop/lib/x86 -L\$W/syslibs/lib/x86 \
				-lbe -lpackage -ltranslation -lstdc++ -lgcc_s >&2
			tar cf - RAppMarket; cd /; rm -rf \$W" \
		| tar xf - -C "$OUT"
	;;
gcc2)
	# Flags as jam uses them for the hybrid's own gcc2 apps.
	require_container "$X86_CONTAINER"
	G="$X86_GENERATED"
	H="$X86_SOURCE"
	( cd "$HERE" && tar --no-xattrs -cf - $SOURCES ) \
		| docker exec -i "$X86_CONTAINER" sh -c "
			set -e
			W=/tmp/rappmarket-cross-\$\$; mkdir -p \$W && cd \$W && tar xf -
			CROSS=$G/cross-tools-x86_gcc2
			GCCLIB=\$(ls -d \$CROSS/lib/gcc-lib/i586-pc-haiku/2.95.3-*)
			O=$G/objects/haiku/x86_gcc2/release
			SYSLIBS=\$(ls -d $G/build_packages/gcc_syslibs_devel-*/develop/lib | head -1)
			INC=\"-I$H/headers/cpp -I$H/headers/glibc -I$H/headers/posix
				-I$H/headers/build/gcc-2.95.3 -I$H/headers -I$H/headers/os
				-I$H/headers/config\"
			for d in app interface kernel locale package storage support translation; do
				INC=\"\$INC -I$H/headers/os/\$d\"
			done
			\$CROSS/bin/i586-pc-haiku-g++ -c main.cpp -O2 -Wall -Wno-multichar \
				-march=pentium -nostdinc -DARCH_x86 \$INC -o main.o >&2
			\$CROSS/bin/i586-pc-haiku-g++ -nostdlib -Xlinker --no-undefined \
				-Xlinker -soname=_APP_ -o RAppMarket \
				\$O/system/glue/arch/x86/crti.o \$GCCLIB/crtbegin.o \
				\$O/system/glue/start_dyn.o \$O/system/glue/init_term_dyn.o \
				main.o \$O/kits/libbe.so \$O/kits/package/libpackage.so \$O/kits/translation/libtranslation.so \
				\$O/system/libroot/libroot.so $G/objects/haiku/x86_gcc2/packaging/packages_build/regular/hpkg_-haiku.hpkg/contents/lib/libstdc++.r4.so \
				\$SYSLIBS/libgcc.a \$GCCLIB/crtend.o \$O/system/glue/arch/x86/crtn.o >&2
			tar cf - RAppMarket; cd /; rm -rf \$W" \
		| tar xf - -C "$OUT"
	;;
*)
	echo "usage: $0 arm64|x86_64|x86|gcc2" >&2
	exit 1
	;;
esac

attach_resources
file "$OUT/RAppMarket"
