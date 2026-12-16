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
#   sh install.sh --bundle ID          install a recommended set from
#                                      bundles.txt (korean, developers,
#                                      everything); repeatable
#   sh install.sh --list-bundles       list the sets and what each holds here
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
BUNDLES=
LIST_BUNDLES=
BUNDLES_URL="https://raw.githubusercontent.com/rainygirl/renkuos-rappmarket/main/bundles.txt"
CR=$(printf '\r')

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
  sh install.sh --bundle ID          install a recommended set (korean,
                                     developers, everything); repeatable
  sh install.sh --list-bundles       list the sets and what each holds here
EOF
}

while [ $# -gt 0 ]; do
	case "$1" in
		--repo-only) REPO_ONLY=1; shift ;;
		--with-system) WITH_SYSTEM=1; shift ;;
		--with-webpositive) WITH_WEBPOSITIVE=1; shift ;;
		--url) [ $# -ge 2 ] || die "--url needs an address"; BASE="${2%/}"; shift 2 ;;
		--url=*) BASE="${1#--url=}"; BASE="${BASE%/}"; shift ;;
		--bundle) [ $# -ge 2 ] || die "--bundle needs a name"; BUNDLES="$BUNDLES $2"; shift 2 ;;
		--bundle=*) BUNDLES="$BUNDLES ${1#--bundle=}"; shift ;;
		--list-bundles) LIST_BUNDLES=1; shift ;;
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

[ -n "$PACKAGES$BUNDLES$LIST_BUNDLES" ] || PACKAGES=rappmarket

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

# --- downloads ----------------------------------------------------------------
# curl when the image has it, else openssl (HTTPS only): HTTP/1.0, so the
# body is never chunked, and the headers are skipped up to the blank line.
http_get() {
	if command -v curl >/dev/null 2>&1; then
		curl -fsSL "$1" < /dev/null
		return
	fi
	case "$1" in
		https://*) ;;
		*) warn "no curl to fetch $1"; return 1 ;;
	esac
	rest="${1#https://}"; host="${rest%%/*}"; path="/${rest#*/}"
	[ "$rest" = "$host" ] && path=/
	printf 'GET %s HTTP/1.0\r\nHost: %s\r\nConnection: close\r\n\r\n' "$path" "$host" \
		| openssl s_client -quiet -connect "$host:443" -servername "$host" 2>/dev/null \
		| {
			IFS= read -r status || exit 1
			case "$status" in
				*" 200 "*|*" 200$CR") ;;
				*) exit 1 ;;
			esac
			while IFS= read -r line; do
				line="${line%"$CR"}"
				[ -z "$line" ] && break
			done
			cat
		}
}

# --- bundles --------------------------------------------------------------------
# bundles.txt (see the file): this checkout's copy when the script is run
# from one, else GitHub's, else the one R AppMarket installed. Each package
# is resolved against this architecture's packages.txt. A line it has none
# of is satisfied by a package already installed, else installed by name
# from whichever configured repository has it (BUNDLE_ANY), except for the
# bundle's renku-only names; what no repository has is reported at the end.
BUNDLES_TEXT=
BUNDLE_PKGS=
BUNDLE_REPOS=
# Lines to look for elsewhere: "|"-separated, each its candidates in order.
BUNDLE_ANY=
BUNDLE_HAVE=
MAIN_LIST=
WP_LIST=

load_bundles() {
	[ -n "$BUNDLES_TEXT" ] && return 0
	here="${0%/*}"
	if [ "$here" != "$0" ] && [ -f "$here/bundles.txt" ]; then
		BUNDLES_TEXT=$(cat "$here/bundles.txt")
	else
		BUNDLES_TEXT=$(http_get "$BUNDLES_URL" 2>/dev/null || :)
	fi
	case "$BUNDLES_TEXT" in
		*"bundle "*) ;;
		*)
			if [ -f /boot/system/data/rappmarket/bundles.txt ]; then
				BUNDLES_TEXT=$(cat /boot/system/data/rappmarket/bundles.txt)
			fi ;;
	esac
	case "$BUNDLES_TEXT" in
		*"bundle "*) ;;
		*) die "could not read bundles.txt" ;;
	esac
}

# packages.txt of $BASE/<repo>, on one line, space-separated and -padded
repo_list() {
	list=" "
	while IFS= read -r line; do
		line="${line%"$CR"}"
		[ -n "$line" ] && list="$list$line "
	done <<EOT
$(http_get "$BASE/$1/packages.txt" 2>/dev/null || :)
EOT
	printf '%s' "$list"
}

# The names $1 may have here: on x86_gcc2 <name>_x86 before <name>.
candidates() {
	if [ "$ARCH" = x86_gcc2 ]; then
		case "$1" in *_x86) printf '%s' "$1" ;; *) printf '%s %s' "${1}_x86" "$1" ;; esac
	else
		printf '%s' "$1"
	fi
}

is_installed() {
	for f in /boot/system/packages/"$1"-*; do
		[ -e "$f" ] && return 0
	done
	return 1
}

# Picks the first of the alternatives ($@) the repository has, on x86_gcc2
# <name>_x86 before <name>, and adds it to BUNDLE_PKGS. When it has none,
# the line goes to $pending, for elsewhere_package.
pick_package() {
	for alt in "$@"; do
		name="${alt%@*}"; family=
		[ "$name" != "$alt" ] && family="${alt#*@}"
		if [ -z "$family" ]; then
			list="$MAIN_LIST"
		else
			[ "$family" = webpositive ] || continue
			[ -n "$WP_LIST" ] || WP_LIST=$(repo_list "$ARCH-webpositive")
			list="$WP_LIST"
		fi
		for c in $(candidates "$name"); do
			case "$list" in
				*" $c "*)
					case " $BUNDLE_PKGS " in *" $c "*) ;; *) BUNDLE_PKGS="$BUNDLE_PKGS $c" ;; esac
					if [ -n "$family" ]; then
						case " $BUNDLE_REPOS " in
							*" $family "*) ;;
							*) BUNDLE_REPOS="$BUNDLE_REPOS $family" ;;
						esac
					fi
					return 0 ;;
			esac
		done
	done
	pending="$pending|$*"
	return 0
}

# A line ($@) the repository has none of: its plain names, not renku-only
# ($renku_only), installed (BUNDLE_HAVE) or else to look for in every
# configured repository (BUNDLE_ANY).
elsewhere_package() {
	cands=
	for alt in "$@"; do
		case "$alt" in *@*) continue ;; esac
		case "$renku_only" in *" $alt "*) continue ;; esac
		for c in $(candidates "$alt"); do
			case " $cands " in *" $c "*) ;; *) cands="$cands $c" ;; esac
		done
	done
	cands="${cands# }"
	[ -n "$cands" ] || return 0
	for c in $cands; do
		if is_installed "$c"; then
			case " $BUNDLE_HAVE " in *" $c "*) ;; *) BUNDLE_HAVE="$BUNDLE_HAVE $c" ;; esac
			return 0
		fi
	done
	case "|$BUNDLE_ANY|" in *"|$cands|"*) ;; *) BUNDLE_ANY="$BUNDLE_ANY|$cands" ;; esac
}

# Adds bundle $1's packages to BUNDLE_PKGS (and the repositories they need
# to BUNDLE_REPOS). False when there is no such bundle.
resolve_bundle() {
	want="$1"; cur=; found=; all=; except=" "; renku_only=" "; pending=
	[ -n "$MAIN_LIST" ] || MAIN_LIST=$(repo_list "$ARCH")
	while IFS= read -r line; do
		set -f
		# shellcheck disable=SC2086
		set -- $line
		set +f
		[ $# -gt 0 ] || continue
		case "$1" in
			\#*) continue ;;
			bundle) cur="$2"; [ "$cur" = "$want" ] && found=1; continue ;;
		esac
		[ "$cur" = "$want" ] || continue
		case "$1" in
			package) shift; pick_package "$@" ;;
			all) all=1 ;;
			except) shift; except="$except$* " ;;
			renku-only) shift; renku_only="$renku_only$* " ;;
		esac
	done <<EOT
$BUNDLES_TEXT
EOT
	[ -n "$found" ] || return 1
	rest="$pending"
	while [ -n "$rest" ]; do
		rest="${rest#|}"
		line="${rest%%|*}"
		case "$rest" in *"|"*) rest="${rest#*|}"; rest="|$rest" ;; *) rest= ;; esac
		set -f
		# shellcheck disable=SC2086
		set -- $line
		set +f
		elsewhere_package "$@"
	done
	if [ -n "$all" ]; then
		for p in $MAIN_LIST; do
			base="${p%_x86}"
			case "$except" in *" $p "*|*" $base "*) continue ;; esac
			# x86_gcc2 lists some apps twice (gcc2 and _x86 builds)
			if [ "$ARCH" = x86_gcc2 ] && [ "$base" = "$p" ]; then
				case "$MAIN_LIST" in *" ${p}_x86 "*) continue ;; esac
			fi
			case " $BUNDLE_PKGS " in *" $p "*) ;; *) BUNDLE_PKGS="$BUNDLE_PKGS $p" ;; esac
		done
	fi
	return 0
}

if [ -n "$LIST_BUNDLES" ]; then
	load_bundles
	ids=
	while IFS= read -r line; do
		case "$line" in "bundle "*) ids="$ids ${line#bundle }" ;; esac
	done <<EOT
$BUNDLES_TEXT
EOT
	for id in $ids; do
		BUNDLE_PKGS=; BUNDLE_REPOS=; BUNDLE_ANY=; BUNDLE_HAVE=
		resolve_bundle "$id"
		any=
		[ -n "$BUNDLE_ANY" ] && any=$(printf '%s\n' "$BUNDLE_ANY" | tr '|' '\n' \
			| while read -r c rest; do [ -n "$c" ] && printf ' %s' "$c"; done)
		printf '%s:%s%s%s\n' "$id" "${BUNDLE_PKGS:- (nothing for $ARCH)}" \
			"${BUNDLE_HAVE:+ (installed:$BUNDLE_HAVE)}" "${any:+ (other repositories:$any)}"
	done
	exit 0
fi

if [ -n "$BUNDLES" ]; then
	load_bundles
	for b in $BUNDLES; do
		resolve_bundle "$b" || die "no bundle named $b (try --list-bundles)"
	done
	[ -n "$BUNDLE_PKGS$BUNDLE_ANY$BUNDLE_HAVE" ] || die "nothing in$BUNDLES for $ARCH"
	info "bundle$BUNDLES:$BUNDLE_PKGS"
	[ -n "$BUNDLE_HAVE" ] && info "already installed:$BUNDLE_HAVE"
	case " $BUNDLE_REPOS " in *" webpositive "*) WITH_WEBPOSITIVE=1 ;; esac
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
# rust_bin needs binutils, which only arm64-system has; that repository is
# registered just for the install, as R AppMarket does (its haiku package
# is not one to keep following).
TEMP_SYSTEM_REPO=
if [ "$ARCH" = arm64 ] && [ -z "$WITH_SYSTEM" ]; then
	case " $BUNDLE_PKGS $PACKAGES " in
		*" rust_bin "*)
			case "$REPOS" in
				*"/arm64-system"*) ;;
				*) add_repo "$BASE/arm64-system" && TEMP_SYSTEM_REPO=1 ;;
			esac ;;
	esac
fi
drop_temp_repo() {
	[ -n "$TEMP_SYSTEM_REPO" ] || return 0
	info "removing the RENKU System repository again"
	yes | pkgman drop-repo "RENKU System" < /dev/null >/dev/null 2>&1 || :
	TEMP_SYSTEM_REPO=
}

pkgman refresh < /dev/null || warn "pkgman refresh reported an error; continuing"

[ -n "$REPO_ONLY" ] && { info "repository registered."; exit 0; }

# --- packages -----------------------------------------------------------------
installed=
failed=

# A bundle goes in as one transaction; if the solver refuses that, one at a
# time, so one broken package does not keep the rest out.
if [ -n "$BUNDLE_PKGS" ]; then
	info "installing$BUNDLE_PKGS"
	# shellcheck disable=SC2086
	if pkgman install -y $BUNDLE_PKGS < /dev/null; then
		installed="$installed$BUNDLE_PKGS"
	else
		warn "installing them together failed; trying one at a time"
		for name in $BUNDLE_PKGS; do
			if pkgman install -y "$name" < /dev/null; then
				installed="$installed $name"
			else
				failed="$failed $name"
			fi
		done
	fi
fi
# A bundle's packages from any repository: one at a time, the first of each
# line's candidates any repository has; a line none has is only noted, as a
# package our repository lacks always was. pkgman -y confirms the changes
# but solves no problems, so a vendor change still stops it (a failure).
unavailable=
rest="$BUNDLE_ANY"
while [ -n "$rest" ]; do
	rest="${rest#|}"
	line="${rest%%|*}"
	case "$rest" in *"|"*) rest="${rest#*|}"; rest="|$rest" ;; *) rest= ;; esac
	ok=; nomatch=1
	for name in $line; do
		info "installing $name (from any repository)"
		out=$(pkgman install -y "$name" < /dev/null 2>&1) && ok=1
		[ -n "$out" ] && printf '%s\n' "$out"
		[ -n "$ok" ] && { installed="$installed $name"; break; }
		case "$out" in
			*"Failed to find a match"*) ;;
			*) nomatch= ;;
		esac
	done
	[ -n "$ok" ] && continue
	if [ -n "$nomatch" ]; then
		unavailable="$unavailable ${line%% *}"
	else
		failed="$failed ${line%% *}"
	fi
done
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

drop_temp_repo
[ -n "$installed" ] && info "installed:$installed"
[ -n "$unavailable" ] && warn "no configured repository has:$unavailable (left out)"
if [ -n "$failed" ]; then
	die "could not install:$failed (check the name with: pkgman search <name>)"
fi
if [ -n "$WITH_SYSTEM" ]; then
	warn "if the haiku system package was replaced, reboot before using the new apps."
fi
