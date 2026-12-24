#!/bin/sh
# Makes the package from what tools/cross-build.sh left in dist/<arch>/:
#
#   tools/make-hpkg.sh arm64|x86_64|x86 [version]
#
#   arm64, x86_64   rappmarket-<version>-<arch>.hpkg
#   x86             rappmarket_x86-<version>-x86_gcc2.hpkg: the gcc2
#                   hybrid's secondary-architecture (x86) build
#
# The version defaults to package/VERSION. The package is put together here
# and handed to the Linux build of RenkuOS's `package` tool in a container
# (it makes packages for every architecture). Writes dist/<name>.hpkg.
#
#   CONTAINER      default haiku-builder
#   PACKAGE_TOOL   default: the arm64 build tree's
set -e

ARCH="$1"
HERE="$(cd "$(dirname "$0")/.." && pwd)"
VERSION="${2:-$(cat "$HERE/package/VERSION")}"
CONTAINER="${CONTAINER:-haiku-builder}"
PACKAGE_TOOL="${PACKAGE_TOOL:-/root/renku-arm64-work/generated.arm64/objects/linux/arm64/release/tools/package/package}"

case "$ARCH" in
	arm64|x86_64) NAME=rappmarket; PKGARCH="$ARCH"; REQUIRES=haiku ;;
	x86) NAME=rappmarket_x86; PKGARCH=x86_gcc2; REQUIRES=haiku_x86 ;;
	*) echo "usage: $0 arm64|x86_64|x86 [version]" >&2; exit 1 ;;
esac
case "$VERSION" in
	*-*) ;;
	*) echo "$0: the version needs a revision, as in 1.1.0-1" >&2; exit 1 ;;
esac

BINARY="$HERE/dist/$ARCH/RAppMarket"
[ -f "$BINARY" ] || { echo "$0: no $BINARY -- run tools/cross-build.sh $ARCH first" >&2; exit 1; }

FILE="$NAME-$VERSION-$PKGARCH.hpkg"
STAGE="$(mktemp -d "${TMPDIR:-/tmp}/rappmarket-hpkg.XXXXXX")"
REMOTE="/tmp/rappmarket-hpkg.$$"
trap 'rm -rf "$STAGE"; docker exec "$CONTAINER" rm -rf "$REMOTE" 2> /dev/null' EXIT

D="$STAGE/root"
mkdir -p "$D/apps" "$D/bin" "$D/data/deskbar/menu/Applications" "$D/data/rappmarket" \
	"$D/data/user_launch" "$D/documentation/packages/$NAME"
cp "$BINARY" "$D/apps/R AppMarket"
ln -s "../../../../apps/R AppMarket" "$D/data/deskbar/menu/Applications/R AppMarket"
cp "$HERE/bundles.txt" "$D/data/rappmarket/bundles.txt"
# Command-line companions: the package health check and the signature check
cp "$HERE/doctor/renku-doctor.sh" "$D/bin/renku-doctor"
cp "$HERE/doctor/verify-repo.sh" "$D/bin/verify-repo"
# ...and the careful replacement of rebuilt system packages, with a boot state
cp "$HERE/doctor/renku-sysupdate.sh" "$D/bin/renku-sysupdate"
# ...and its once-per-login run: the launch_daemon reads data/user_launch/ of
# the system packages at each login
cp "$HERE/doctor/renku-doctor-boot.sh" "$D/data/rappmarket/renku-doctor-boot"
cp "$HERE/doctor/renku-doctor.launch" "$D/data/user_launch/renku-doctor"
cp "$HERE"/LICENSE "$HERE"/README*.md "$D/documentation/packages/$NAME/"
find "$D" -type d -exec chmod 755 {} +
find "$D" -type f -exec chmod 644 {} +
chmod 755 "$D/apps/R AppMarket" "$D/bin/renku-doctor" "$D/bin/verify-repo" "$D/bin/renku-sysupdate" \
	"$D/data/rappmarket/renku-doctor-boot"

sed -e "s/@NAME@/$NAME/g" -e "s/@VERSION@/$VERSION/" \
	-e "s/@PROVIDES_VERSION@/${VERSION%-*}/g" -e "s/@ARCH@/$PKGARCH/" \
	-e "s/@REQUIRES@/$REQUIRES/" "$HERE/package/PackageInfo.in" > "$D/.PackageInfo"

docker exec "$CONTAINER" mkdir -p "$REMOTE/root"
COPYFILE_DISABLE=1 tar --no-xattrs --no-mac-metadata -cf - -C "$D" . \
	| docker exec -i "$CONTAINER" tar xf - --no-same-owner -C "$REMOTE/root"
# The Linux build of `package` reads file attributes from its build tree's
# attribute emulation, <generated>/attributes/<inode>/, which keeps the
# attributes of deleted files: a staged file that gets a reused inode would
# carry another file's BEOS:TYPE, signature, version or icon into the
# package (1.2.6-1 had a Be-symlink type on README files, an ELF type on
# bundles.txt and a localized name on data/deskbar). So the tool runs with a
# private copy of its libraries whose emulation uses an empty directory of
# this run: only the program's attributes, given below, go into the
# package, and the shared database is neither read nor changed. The path in the library is replaced by one of the same length.
LIBDIR="$(dirname "$PACKAGE_TOOL")/../../../../lib"
docker exec -i "$CONTAINER" sh -s "$LIBDIR" "$REMOTE" <<'EOS'
set -e
mkdir -p "$2/lib" && cp "$1"/*.so "$2/lib/"
old=$(grep -ao '/[[:alnum:]/._-]*/attributes' "$2/lib/libroot_build.so" | head -1)
new="$2/a"; while [ ${#new} -lt ${#old} ]; do new="${new}a"; done
[ -n "$old" ] && [ ${#new} -eq ${#old} ] || { echo "cannot redirect $old" >&2; exit 1; }
OLD=$old NEW=$new perl -0777 -pi -e 's/\Q$ENV{OLD}\E\0/$ENV{NEW}\0/' "$2/lib/libroot_build.so"
grep -q "$new" "$2/lib/libroot_build.so" && mkdir "$new"
EOS
# arm64 packages are zlib-compressed: the arm64 kernel once had trouble
# with zstd heaps. The others keep the tool's default (zstd).
COMPRESSION=
[ "$PKGARCH" = arm64 ] && COMPRESSION="-z zlib"
docker exec "$CONTAINER" sh -c "
	set -e
	export LD_LIBRARY_PATH='$REMOTE/lib'
	T=\$(dirname '$PACKAGE_TOOL')/..
	cd '$REMOTE/root'
	# What mimeset does on RenkuOS: the program's resources as attributes,
	# and BEOS:TYPE. Without BEOS:TYPE Tracker and Deskbar show the generic
	# program icon (1.2.7-1 and earlier).
	\$T/resattr/resattr -O -o 'apps/R AppMarket' 'apps/R AppMarket'
	\$T/settype -t application/x-vnd.Be-elfexecutable 'apps/R AppMarket'
	'$PACKAGE_TOOL' create -q $COMPRESSION '../$FILE'
	others=\$('$PACKAGE_TOOL' list -a '../$FILE' | grep -B1 '^ *<' | grep -v '^ *<' | grep -v '^--' | grep -v '^  R AppMarket  *[0-9]' || true)
	if [ -n \"\$others\" ]; then
		echo 'files other than the program have attributes:' >&2
		echo \"\$others\" >&2; exit 1
	fi
	'$PACKAGE_TOOL' list -a '../$FILE' | grep -q 'BEOS:TYPE' \
		|| { echo 'the program has no BEOS:TYPE' >&2; exit 1; }"
docker cp "$CONTAINER:$REMOTE/$FILE" "$HERE/dist/$FILE"
echo "$HERE/dist/$FILE"
