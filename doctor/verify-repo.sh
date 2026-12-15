#!/bin/sh
# verify-repo.sh -- check, on RenkuOS/Haiku, that what pkgman got from
# pkgman.rainygirl.com is what its maintainer signed.
#
#   sh verify-repo.sh [--quiet]
#
# Download it with a browser (or curl, where there is one) from
# https://pkgman.rainygirl.com/verify-repo.sh.
#
# For every repository of this site that pkgman knows (settings in
# /boot/system/settings/package-repositories), it downloads SHA256SUMS and
# SHA256SUMS.sig, checks the Ed25519 signature with one of the two public
# keys written below (the signing key, or the backup key that takes over if
# the first is ever lost or retired; it says which one verified), then
# compares with that list:
#   - the repository index pkgman cached (after `pkgman refresh`),
#   - every installed package (/boot/system/packages, ~/config/packages)
#     that came from it.
# Only openssl and the shell are used: every image has them.
#
# The keys' SHA-256 fingerprints (of their DER form) are also published in
# the R AppMarket README on GitHub; compare them with what this prints.
SITE=https://pkgman.rainygirl.com
# signing key, fingerprint 1d8a1481ca875e51...
PUBKEY='-----BEGIN PUBLIC KEY-----
MCowBQYDK2VwAyEADZT5/zWLDTgN26iS2NQxrKFwPfXLCtfKf3vCwnbKFis=
-----END PUBLIC KEY-----'
# backup key, fingerprint 6067a46eeae3cbea...
PUBKEY_BACKUP='-----BEGIN PUBLIC KEY-----
MCowBQYDK2VwAyEAcI/psrO8bDFOZ+Q3eXLRfKY9HA6wqcC3i4uoCo1mPFc=
-----END PUBLIC KEY-----'
QUIET=no
[ "${1:-}" = "--quiet" ] && QUIET=yes

say() { [ "$QUIET" = yes ] || printf '%s\n' "$*"; }
fails=0
bad() { printf 'FAIL  %s\n' "$*"; fails=$((fails + 1)); }

command -v openssl >/dev/null 2>&1 || { echo "openssl not found"; exit 2; }
T=$(mktemp -d /tmp/verify-repo.XXXXXX 2>/dev/null || { mkdir -p /tmp/verify-repo.$$ && echo /tmp/verify-repo.$$; })
trap 'rm -rf "$T"' EXIT
printf '%s\n' "$PUBKEY" > "$T/pub.pem"
printf '%s\n' "$PUBKEY_BACKUP" > "$T/pub-backup.pem"
fpr() { openssl pkey -pubin -in "$1" -outform DER | openssl dgst -sha256 -r | { read -r h _; echo "$h"; }; }
say "signing key: $(fpr "$T/pub.pem")"
say "backup key:  $(fpr "$T/pub-backup.pem")"

# GET over openssl (no curl on minimal images); body only, 200 or nothing
get() {	# url out-file
	rest=${1#https://}; host=${rest%%/*}; path=/${rest#*/}
	printf 'GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: verify-repo\r\nConnection: close\r\n\r\n' "$path" "$host" \
		| openssl s_client -quiet -connect "$host:443" -servername "$host" 2>/dev/null > "$T/resp"
	status=; body=no
	: > "$2"
	while IFS= read -r line || [ -n "$line" ]; do
		line=${line%"$(printf '\r')"}
		if [ "$body" = yes ]; then printf '%s\n' "$line" >> "$2"
		elif [ -z "$status" ]; then status=$line
		elif [ -z "$line" ]; then body=yes
		fi
	done < "$T/resp"
	case "$status" in *" 200 "*|*" 200") return 0 ;; esac
	return 1
}

sha() { openssl dgst -sha256 -r "$1" | { read -r h _; echo "$h"; }; }

found=0
for cfg in /boot/system/settings/package-repositories/*; do
	[ -f "$cfg" ] || continue
	url=
	while IFS= read -r line; do
		case "$line" in baseurl=*) url=${line#baseurl=} ;; esac
	done < "$cfg"
	case "$url" in "$SITE"/*) ;; *) continue ;; esac
	found=$((found + 1))
	name=${cfg##*/}; repo=${url##*/}
	say "== $name ($repo)"
	if ! get "$url/SHA256SUMS" "$T/sums" || ! get "$url/SHA256SUMS.sig" "$T/sig.b64"; then
		bad "$repo: cannot download SHA256SUMS / SHA256SUMS.sig"; continue
	fi
	openssl base64 -d -A -in "$T/sig.b64" -out "$T/sig.bin" 2>/dev/null
	if openssl pkeyutl -verify -pubin -inkey "$T/pub.pem" -rawin -in "$T/sums" -sigfile "$T/sig.bin" >/dev/null 2>&1; then
		say "ok    signature (signing key)"
	elif openssl pkeyutl -verify -pubin -inkey "$T/pub-backup.pem" -rawin -in "$T/sums" -sigfile "$T/sig.bin" >/dev/null 2>&1; then
		say "ok    signature (backup key)"
	else
		bad "$repo: SHA256SUMS is NOT signed by either key above"; continue
	fi
	# A package path may be listed more than once (an earlier published
	# copy of the same name): an installed file passes if it matches any.
	good=" "; seen=" "; n=0
	while read -r h path; do
		case "$path" in
		repo)
			c="/boot/system/cache/package-repositories/$name"
			if [ -f "$c" ]; then
				if [ "$(sha "$c")" = "$h" ]; then say "ok    index pkgman uses"
				else bad "$repo: cached index differs (run 'pkgman refresh' and check again)"; fi
			fi ;;
		packages/*)
			f=${path#packages/}
			for dir in /boot/system/packages /boot/home/config/packages; do
				[ -f "$dir/$f" ] || continue
				case "$seen" in *" $dir/$f "*) ;; *) seen="$seen$dir/$f "; n=$((n + 1)) ;; esac
				[ "$(sha "$dir/$f")" = "$h" ] && good="$good$dir/$f "
			done ;;
		esac
	done < "$T/sums"
	for p in $seen; do
		case "$good" in
		*" $p "*) say "ok    ${p##*/}" ;;
		*) bad "$repo: installed $p is not in the signed list" ;;
		esac
	done
	say "      $n installed package(s) from $repo checked"
done

[ "$found" -gt 0 ] || { echo "no repository of $SITE is configured"; exit 2; }
if [ "$fails" -eq 0 ]; then echo "== PASS"; exit 0; fi
echo "== FAIL ($fails)"; exit 1
