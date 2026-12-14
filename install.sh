#!/bin/sh
#
# Adds the pkgman.rainygirl.com repository for this machine and installs
# packages from it. With no package named, installs R AppMarket, which can
# install everything else from a window.
#
#   sh install.sh                      install R AppMarket
#   sh install.sh rtiler rmemo ...     install these packages instead
#   sh install.sh --repo-only          only register the repository
#   sh install.sh --with-system        arm64: also add arm64-system (the
#                                      patched haiku package R Chromium needs
#                                      on images without its fixes; reboot after)
#   sh install.sh --with-webpositive   also add <arch>-webpositive (HaikuWebKit,
#                                      OpenSSL, CA certificates)
#   sh install.sh --url BASE           use another repository host
#
# On 32-bit x86 (x86_gcc2 hybrid) most packages carry an _x86 suffix
# (rappmarket_x86); a name without it is tried with it first.
#
# Only tools present on the minimum image are used: no grep, sed, curl, wget
# or python3. openssl is the one network client every image has.
set -e

BASE="${RENKU_REPO_BASE:-https://pkgman.rainygirl.com}"
REPO_ONLY=
WITH_SYSTEM=
WITH_WEBPOSITIVE=
PACKAGES=

info() { printf '\033[1;34m==>\033[0m %s\n' "$*"; }
warn() { printf '\033[1;33m[!]\033[0m %s\n' "$*" >&2; }
die()  { printf '\033[1;31m[x]\033[0m %s\n' "$*" >&2; exit 1; }

usage() {
	cat <<'EOF'
Adds the pkgman.rainygirl.com repository for this machine and installs
packages from it (R AppMarket when none is named).

  sh install.sh                      install R AppMarket
  sh install.sh rtiler rmemo ...     install these packages instead
  sh install.sh --repo-only          only register the repository
  sh install.sh --with-system        arm64: also add arm64-system (reboot after)
  sh install.sh --with-webpositive   also add <arch>-webpositive
  sh install.sh --url BASE           use another repository host
EOF
}

while [ $# -gt 0 ]; do
	case "$1" in
		--repo-only) REPO_ONLY=1; shift ;;
		--with-system) WITH_SYSTEM=1; shift ;;
		--with-webpositive) WITH_WEBPOSITIVE=1; shift ;;
		--url) [ $# -ge 2 ] || die "--url needs an address"; BASE="${2%/}"; shift 2 ;;
		--url=*) BASE="${1#--url=}"; BASE="${BASE%/}"; shift ;;
		-h|--help) usage; exit 0 ;;
		-*) die "unknown option: $1 (try --help)" ;;
		*) PACKAGES="$PACKAGES $1"; shift ;;
	esac
done

command -v pkgman >/dev/null 2>&1 || die "pkgman not found - run this on RenkuOS or Haiku."

# --- architecture -------------------------------------------------------------
# getarch names the primary architecture (x86_gcc2 on the 32-bit hybrid);
# uname -m only says BePC there.
ARCH=$(getarch 2>/dev/null || :)
if [ -z "$ARCH" ]; then
	case "$(uname -m)" in
		BePC) ARCH=x86_gcc2 ;;
		*) ARCH=$(uname -m) ;;
	esac
fi
case "$ARCH" in
	arm64|aarch64) ARCH=arm64 ;;
	x86_64|x86_gcc2) ;;
	*) die "no repository for this architecture: $ARCH" ;;
esac
info "architecture: $ARCH"
[ -n "$WITH_SYSTEM" ] && [ "$ARCH" != arm64 ] && die "--with-system is for arm64 only"

[ -n "$PACKAGES" ] || PACKAGES=rappmarket

# --- clock --------------------------------------------------------------------
# Some images (the QEMU arm64 ones) boot at 1970-01-01, when every HTTPS
# certificate is "not yet valid". Take the time from the server's Date header;
# -quiet keeps openssl going despite the failed certificate check.
http_head_date() {
	rest="${1#*://}"; host="${rest%%/*}"
	printf 'GET / HTTP/1.0\r\nHost: %s\r\nConnection: close\r\n\r\n' "$host" \
		| openssl s_client -quiet -connect "$host:443" -servername "$host" 2>/dev/null \
		| tr -d '\r' | while IFS= read -r line; do
			case "$line" in
				[Dd]ate:*) printf '%s\n' "${line#*: }"; break ;;
				"") break ;;
			esac
		done
}

# "Wed, 16 Sep 2026 09:10:42 GMT" -> date -u 091609102026.42
set_clock() {
	[ $# -ge 5 ] || return 1
	case "$3" in
		Jan) m=01 ;; Feb) m=02 ;; Mar) m=03 ;; Apr) m=04 ;; May) m=05 ;; Jun) m=06 ;;
		Jul) m=07 ;; Aug) m=08 ;; Sep) m=09 ;; Oct) m=10 ;; Nov) m=11 ;; Dec) m=12 ;;
		*) return 1 ;;
	esac
	d="$2"; [ ${#d} -eq 1 ] && d="0$d"
	hh="${5%%:*}"; rest="${5#*:}"; mi="${rest%%:*}"; ss="${rest#*:}"
	date -u "$m$d$hh$mi$4.$ss" >/dev/null
}

if [ "$(date -u +%Y)" -lt 2020 ]; then
	warn "system clock says $(date -u +%Y); setting it from $BASE"
	# shellcheck disable=SC2046
	if set_clock $(http_head_date "$BASE"); then
		info "clock set to $(date -u)"
	else
		warn "could not set the clock; do it by hand: date -u MMDDhhmmYYYY"
	fi
fi

# --- repositories -------------------------------------------------------------
# A repository already registered (over HTTPS or HTTP) is left alone. pkgman
# asks "overwrite?" when an entry with that name exists and re-asks forever
# on EOF, so it is fed "yes". Images whose network kit was built without TLS
# fail every HTTPS repository with "Operation not supported"; the repositories
# are served over plain HTTP too, and packages are checksummed against the
# index.
# Every pkgman call reads /dev/null: under "curl ... | sh" stdin is the rest
# of this script.
REPOS=$(pkgman list-repos < /dev/null 2>/dev/null || :)

add_repo() {
	url="$1"; tail="${url#*://}"
	case "$REPOS" in
		*"$tail"*) info "already registered: $tail"; return 0 ;;
	esac
	info "registering $url"
	yes | pkgman add-repo "$url" < /dev/null && return 0
	case "$url" in
		https://*)
			warn "HTTPS failed; retrying over HTTP"
			yes | pkgman add-repo "http://$tail" ;;
		*) return 1 ;;
	esac
}

add_repo "$BASE/$ARCH" || die "could not add $BASE/$ARCH"
if [ -n "$WITH_SYSTEM" ]; then
	add_repo "$BASE/arm64-system" || die "could not add $BASE/arm64-system"
fi
if [ -n "$WITH_WEBPOSITIVE" ]; then
	add_repo "$BASE/$ARCH-webpositive" || die "could not add $BASE/$ARCH-webpositive"
fi
pkgman refresh < /dev/null || warn "pkgman refresh reported an error; continuing"

[ -n "$REPO_ONLY" ] && { info "repository registered."; exit 0; }

# --- packages -----------------------------------------------------------------
installed=
failed=
for p in $PACKAGES; do
	if [ "$ARCH" = x86_gcc2 ]; then
		case "$p" in
			*_x86) try="$p" ;;
			*) try="${p}_x86 $p" ;;
		esac
	else
		try="$p"
	fi
	ok=
	for name in $try; do
		info "installing $name"
		if pkgman install -y "$name" < /dev/null; then
			ok=1; installed="$installed $name"; break
		fi
	done
	[ -n "$ok" ] || failed="$failed $p"
done

[ -n "$installed" ] && info "installed:$installed"
if [ -n "$failed" ]; then
	die "could not install:$failed (check the name with: pkgman search <name>)"
fi
if [ -n "$WITH_SYSTEM" ]; then
	warn "if the haiku system package was replaced, reboot before using the new apps."
fi
