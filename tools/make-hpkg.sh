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
# arm64 packages are zlib-compressed: the arm64 kernel once had trouble
# with zstd heaps. The others keep the tool's default (zstd).
COMPRESSION=
[ "$PKGARCH" = arm64 ] && COMPRESSION="-z zlib"
docker exec "$CONTAINER" sh -c \
	"cd '$REMOTE/root' && '$PACKAGE_TOOL' create -q $COMPRESSION '../$FILE'"
docker cp "$CONTAINER:$REMOTE/$FILE" "$HERE/dist/$FILE"
echo "$HERE/dist/$FILE"
