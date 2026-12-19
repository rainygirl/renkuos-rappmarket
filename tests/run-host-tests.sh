#!/bin/sh
# Builds tests/safeops_test.cpp with the host compiler and runs it against
# files downloaded from one live repository (default arm64):
#
#   tests/run-host-tests.sh [arm64|x86_64|x86_gcc2]
#
# Needs curl and an openssl that does Ed25519 (OpenSSL 3 or later).
#
# First, offline: tests/doctor_test.cpp (DoctorReport.h, the System check
# window's reading of renku-doctor's output) against tests/fixtures/doctor/,
# tests/bundles_test.cpp (Bundles.h, how the app resolves bundles.txt) and
# tests/install_bundles_test.sh (install.sh's --bundle, with a stand-in
# pkgman) and tests/diskusage_test.cpp (DiskUsage.h, the Disk usage
# window's paths, sizes and rules, on a scratch tree).
set -e
REPO="${1:-arm64}"
HERE="$(cd "$(dirname "$0")/.." && pwd)"
BASE="https://pkgman.rainygirl.com/$REPO"
W="$(mktemp -d "${TMPDIR:-/tmp}/rappmarket-test.XXXXXX")"
trap 'rm -rf "$W"' EXIT

c++ -std=c++98 -Wall -Wextra -o "$W/doctor_test" "$HERE/tests/doctor_test.cpp"
"$W/doctor_test" "$HERE/tests/fixtures/doctor"

c++ -std=c++98 -Wall -Wextra -o "$W/bundles_test" "$HERE/tests/bundles_test.cpp"
"$W/bundles_test" "$HERE/bundles.txt"
sh "$HERE/tests/install_bundles_test.sh"

c++ -std=c++98 -Wall -Wextra -o "$W/diskusage_test" "$HERE/tests/diskusage_test.cpp"
mkdir "$W/diskusage"
"$W/diskusage_test" "$W/diskusage"

mkdir "$W/files"
curl -fsS -o "$W/files/SHA256SUMS" "$BASE/SHA256SUMS"
curl -fsS -o "$W/files/SHA256SUMS.sig" "$BASE/SHA256SUMS.sig"
curl -fsS -o "$W/files/repo" "$BASE/repo"
# The smallest package the list names.
PKG=$(grep ' packages/' "$W/files/SHA256SUMS" | awk '{print $2}' | sort -u | while read -r p; do
	printf '%s %s\n' "$(curl -fsSI "$BASE/$p" | tr -d '\r' \
		| awk 'tolower($1) == "content-length:" {print $2}')" "$p"
done | sort -n | head -1 | cut -d' ' -f2)
curl -fsS -o "$W/files/package.hpkg" "$BASE/$PKG"
echo "$PKG" > "$W/files/package-path"
# A changelog the list names, if it names any (R AppMarket shows only those).
CL=$(awk '$2 ~ /^changelogs\// {print $2; exit}' "$W/files/SHA256SUMS")
if [ -n "$CL" ]; then
	curl -fsS -o "$W/files/changelog.txt" "$BASE/$CL"
	echo "$CL" > "$W/files/changelog-path"
fi
echo "repository $BASE, package $PKG${CL:+, changelog $CL}"

c++ -std=c++98 -Wall -Wextra -o "$W/safeops_test" "$HERE/tests/safeops_test.cpp"
"$W/safeops_test" "$W/files" "$BASE"
