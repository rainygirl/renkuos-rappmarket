#!/bin/sh
# Builds tests/safeops_test.cpp with the host compiler and runs it against
# files downloaded from one live repository (default arm64):
#
#   tests/run-host-tests.sh [arm64|x86_64|x86_gcc2]
#
# Needs curl and an openssl that does Ed25519 (OpenSSL 3 or later).
set -e
REPO="${1:-arm64}"
HERE="$(cd "$(dirname "$0")/.." && pwd)"
BASE="https://pkgman.rainygirl.com/$REPO"
W="$(mktemp -d "${TMPDIR:-/tmp}/rappmarket-test.XXXXXX")"
trap 'rm -rf "$W"' EXIT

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
