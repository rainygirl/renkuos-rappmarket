#!/bin/sh
# renku-sysupdate -- replace the system packages (haiku, haiku_x86, ...) with
# rebuilt files of the SAME name, version and architecture, the careful way,
# with a boot state to go back to.
#
#   renku-sysupdate [--dry-run] stage <dir-or-url>
#   renku-sysupdate [--dry-run] apply [<staging dir>]
#   renku-sysupdate verify [<staging dir>]
#   renku-sysupdate status
#
#   stage    copies the *.hpkg files named in <dir-or-url>/SHA256SUMS and that
#            file itself into ~/sysupdate-<YYYYMMDD-HHMMSS>/, checks every
#            sum, and checks each package against the installed one (see
#            below). With --dry-run it checks <dir> in place and copies
#            nothing (a URL is still downloaded, into the staging folder).
#   apply    checks the newest (or the named) staging folder again, then
#              1. stops package_daemon (launch_roster stop) and waits until
#                 launch_roster says running = false and no
#                 servers/package_daemon team is left;
#              2. makes packages/administrative/state_<YYYY-MM-DD_HH:MM:SS>/
#                 with the current activated-packages and the OLD package
#                 files, and checks each copy's sha256 against the live file;
#              3. copies each new file to packages/.<installed name>.new,
#                 checks its sha256, moves it over the installed file (same
#                 name), and syncs.
#            It never reboots: reboot yourself afterwards, then run verify.
#            With --dry-run it checks everything and prints the steps only.
#   verify   after the reboot: the installed files are the staged ones, the
#            files the system runs (kernel, runtime_loader, libroot, libbe,
#            ...) are byte-identical to those in the staged packages, and
#            package_daemon logged 'volume at "/boot/system" is consistent'
#            at this boot.
#   status   staging folders, the last apply, the newest boot states and
#            whether package_daemon runs.
#
# The checks (stage and apply), any failure refuses the update:
#   - every staged file's sha256 equals SHA256SUMS;
#   - each package parses; its name, version and architecture make the name
#     of a file that is installed AND listed in activated-packages, and the
#     installed file says the same name, version and architecture inside;
#   - its requirements are the installed one's, or more of them that the
#     active packages (and the other staged ones) satisfy -- by name, and by
#     version where a requirement has one;
#   - it provides at least every name the installed one provides;
#   - no transaction-* entry is pending and no pkgman, HaikuDepot or
#     SoftwareUpdater runs (apply);
#   - the boot volume has room for the state copies and the new files.
# A staged file identical to the installed one is reported and skipped.
#
# To go back: at boot hold Shift (or Space) for the boot menu, choose
# "Select boot volume/state", the boot volume, and the state_* folder that
# apply printed. Nothing is ever deleted: the old files stay in that state
# folder, and the staging folder stays in your home.
#
# Needs only the shell, Haiku's package, launch_roster, ps, df, sync and
# coreutils (sha256sum, cp, mv, date, mkdir, expr); curl for a URL.
#
#   RENKU_SYSUPDATE_SYSTEM, RENKU_SYSUPDATE_HOME, RENKU_SYSUPDATE_SYSLOG_DIR
#   stand in for /boot/system, /boot/home and /var/log (tests).

SYSTEM=${RENKU_SYSUPDATE_SYSTEM:-/boot/system}
HOME_DIR=${RENKU_SYSUPDATE_HOME:-/boot/home}
SYSLOG_DIR=${RENKU_SYSUPDATE_SYSLOG_DIR:-/var/log}
PKGDIR=$SYSTEM/packages
ADMIN=$PKGDIR/administrative
ACTIVATED=$ADMIN/activated-packages
SETTINGS=$HOME_DIR/config/settings/renku-sysupdate
DAEMON=x-vnd.Haiku-package_daemon
# what verify compares, where the package has them
VERIFY_ENTRIES="kernel_x86 kernel_x86_64 kernel_arm64 kernel_riscv64 runtime_loader
lib/libroot.so lib/libbe.so lib/libnetwork.so lib/libpackage.so lib/libmedia.so
lib/x86/libroot.so lib/x86/libbe.so lib/x86/libnetwork.so lib/x86/libpackage.so
add-ons/kernel/file_systems/packagefs add-ons/kernel/file_systems/bfs
servers/app_server servers/registrar servers/launch_daemon servers/package_daemon"

DRY=no
CMD=
ARG=
for a in "$@"; do
	case "$a" in
		--dry-run|-n) DRY=yes ;;
		-h|--help) CMD=help ;;
		stage|apply|verify|status) [ -z "$CMD" ] && CMD=$a || { echo "one command at a time"; exit 64; } ;;
		-*) echo "unknown option: $a"; exit 64 ;;
		*) [ -z "$ARG" ] && ARG=$a || { echo "too many arguments: $a"; exit 64; } ;;
	esac
done
if [ -z "$CMD" ] || [ "$CMD" = help ]; then
	while IFS= read -r l; do
		case "$l" in '#!'*) continue ;; '#'*) printf '%s\n' "${l#\#}" ;; *) break ;; esac
	done < "$0"
	[ "$CMD" = help ] && exit 0 || exit 64
fi

problems=0
say()  { printf '%s\n' "$*"; }
ok()   { printf 'OK    %s\n' "$*"; }
info() { printf 'INFO  %s\n' "$*"; }
bad()  { printf 'FAIL  %s\n' "$*"; problems=$((problems + 1)); }
die()  { printf 'FAIL  %s\n' "$*"; printf 'renku-sysupdate: stopped, nothing more was done\n'; exit 2; }
run()  {	# a step that changes something; printed only with --dry-run
	if [ "$DRY" = yes ]; then say "would: $*"; return 0; fi
	"$@"
}

T=$(mktemp -d "${TMPDIR:-/tmp}/renku-sysupdate.XXXXXX" 2>/dev/null) || T=/tmp/renku-sysupdate.$$
mkdir -p "$T" || exit 3
trap 'rm -rf "$T"' EXIT		# only our own temporary folder

sha() {		# file -> its sha256
	if command -v sha256sum > /dev/null 2>&1; then
		set -- $(sha256sum "$1" < /dev/null 2>/dev/null)
	else
		set -- $(shasum -a 256 "$1" 2>/dev/null)
	fi
	printf '%s' "${1:-none}"
}

# ---------------------------------------------------------------------------
# package metadata

# Writes name/version/arch to $T/N, $T/V, $T/A and the provides and requires
# lines (as `package list -i` prints them, blanks trimmed) to $T/<tag>.prov and
# $T/<tag>.req. Fails when the file does not parse.
read_pkg() {	# file tag
	package list -i "$1" < /dev/null > "$T/raw" 2> "$T/err" || return 1
	: > "$T/$2.prov"; : > "$T/$2.req"
	n=; v=; a=
	while IFS= read -r l; do
		l=${l#"${l%%[! 	]*}"}
		case "$l" in
			"name: "*) [ -z "$n" ] && n=${l#name: } ;;
			"version: "*) [ -z "$v" ] && v=${l#version: } ;;
			"architecture: "*) [ -z "$a" ] && a=${l#architecture: } ;;
			"provides: "*) printf '%s\n' "${l#provides: }" >> "$T/$2.prov" ;;
			"requires: "*) printf '%s\n' "${l#requires: }" >> "$T/$2.req" ;;
		esac
	done < "$T/raw"
	[ -n "$n" ] && [ -n "$v" ] && [ -n "$a" ] || return 1
	printf '%s' "$n" > "$T/$2.N"; printf '%s' "$v" > "$T/$2.V"; printf '%s' "$a" > "$T/$2.A"
}
get() { cat "$T/$1"; }

# "lib:libz>=1.3.2" / "haiku = r1~beta6-1 (compatible >= r1~alpha1)" ->
# R_NAME, R_OP, R_VER (op and version empty when there are none).
split_res() {
	_s=$1
	R_NAME=${_s%%[ <>=!]*}
	_r=${_s#"$R_NAME"}; _r=${_r#"${_r%%[! ]*}"}
	_r=${_r%%(*}; _r=${_r%"${_r##*[! ]}"}
	R_OP=; R_VER=
	case "$_r" in
		'>='*|'<='*|'!='*|'=='*) R_OP=${_r%"${_r#??}"}; R_VER=${_r#??} ;;
		'>'*|'<'*|'='*) R_OP=${_r%"${_r#?}"}; R_VER=${_r#?} ;;
	esac
	R_VER=${R_VER#"${R_VER%%[! ]*}"}
}

# Natural comparison of two version strings, the way Haiku's
# BPackageVersion orders them closely enough for a requirement check: digit
# runs compare as numbers, anything else as text, and a "~pre-release" is
# lower than none. Prints -1, 0 or 1.
natcmp() {
	x=$1; y=$2
	while [ -n "$x" ] || [ -n "$y" ]; do
		[ -z "$x" ] && { printf -- -1; return; }
		[ -z "$y" ] && { printf 1; return; }
		case "$x" in [0-9]*) xs=${x%%[!0-9]*} ;; *) xs=${x%%[0-9]*} ;; esac
		case "$y" in [0-9]*) ys=${y%%[!0-9]*} ;; *) ys=${y%%[0-9]*} ;; esac
		x=${x#"$xs"}; y=${y#"$ys"}
		case "$xs" in
			[0-9]*)
				case "$ys" in
					[0-9]*)
						while [ "${xs#0}" != "$xs" ] && [ ${#xs} -gt 1 ]; do xs=${xs#0}; done
						while [ "${ys#0}" != "$ys" ] && [ ${#ys} -gt 1 ]; do ys=${ys#0}; done
						if [ ${#xs} -ne ${#ys} ]; then
							[ ${#xs} -lt ${#ys} ] && printf -- -1 || printf 1; return
						fi ;;
					*) printf 1; return ;;	# a number sorts after text
				esac ;;
			*) case "$ys" in [0-9]*) printf -- -1; return ;; esac ;;
		esac
		[ "$xs" = "$ys" ] && continue
		if [ "$(expr "x$xs" \< "x$ys")" = 1 ]; then printf -- -1; else printf 1; fi
		return
	done
	printf 0
}
vercmp() {	# a b -> -1/0/1, with "~" pre-releases and "-revision" handled
	am=${1%%~*}; bm=${2%%~*}
	ap=; bp=
	case "$1" in *~*) ap=${1#*~} ;; esac
	case "$2" in *~*) bp=${2#*~} ;; esac
	# the revision only counts when both have one
	ar=; br=
	case "${ap:-$am}" in *-*) ar=${1##*-} ;; esac
	case "${bp:-$bm}" in *-*) br=${2##*-} ;; esac
	if [ -z "$ar" ] || [ -z "$br" ]; then
		[ -n "$ar" ] && { if [ -n "$ap" ]; then ap=${ap%-*}; else am=${am%-*}; fi; }
		[ -n "$br" ] && { if [ -n "$bp" ]; then bp=${bp%-*}; else bm=${bm%-*}; fi; }
		ar=; br=
	else
		if [ -n "$ap" ]; then ap=${ap%-*}; else am=${am%-*}; fi
		if [ -n "$bp" ]; then bp=${bp%-*}; else bm=${bm%-*}; fi
	fi
	c=$(natcmp "$am" "$bm"); [ "$c" != 0 ] && { printf '%s' "$c"; return; }
	if [ -n "$ap" ] && [ -z "$bp" ]; then printf -- -1; return; fi
	if [ -z "$ap" ] && [ -n "$bp" ]; then printf 1; return; fi
	c=$(natcmp "$ap" "$bp"); [ "$c" != 0 ] && { printf '%s' "$c"; return; }
	natcmp "$ar" "$br"
}

# Is the requirement (a requires: line) met by $T/provided ("<name> <version>"
# lines, version "-" when there is none)?
satisfied() {
	split_res "$1"; rn=$R_NAME; rop=$R_OP; rv=$R_VER
	while read -r pn pv; do
		[ "$pn" = "$rn" ] || continue
		[ -z "$rop" ] && return 0
		[ "$pv" = - ] && continue
		c=$(vercmp "$pv" "$rv")
		case "$rop$c" in
			'>=0'|'>=1'|'>1'|'<=0'|'<=-1'|'<-1'|'=0'|'==0'|'!=1'|'!=-1') return 0 ;;
		esac
	done < "$T/provided"
	return 1
}

# The activated packages, one file name a line: the activated-packages list,
# or -- on a volume no transaction has changed yet, which has none -- every
# package file in packages/, as the boot loader then activates them all.
activated_list() {
	if [ -f "$ACTIVATED" ]; then
		while IFS= read -r f || [ -n "$f" ]; do [ -n "$f" ] && printf '%s\n' "$f"; done < "$ACTIVATED"
	else
		for p in "$PKGDIR"/*.hpkg; do [ -f "$p" ] && printf '%s\n' "${p##*/}"; done
	fi
}
is_activated() { # file name
	activated_list > "$T/activated"
	grep_line "$1" "$T/activated"
}

# Free MiB on the volume holding $1, from Haiku's df ("Free Blocks: 1.2 GiB").
free_mib() {
	df "$1" > "$T/df" 2>/dev/null || return 1
	while read -r k1 k2 v u _; do
		[ "$k1 $k2" = "Free Blocks:" ] || continue
		i=${v%%.*}
		case "$u" in
			KiB) printf '%s' $((i / 1024)) ;;
			MiB) printf '%s' "$i" ;;
			GiB) printf '%s' $((i * 1024)) ;;
			TiB) printf '%s' $((i * 1048576)) ;;
			*) printf 0 ;;
		esac
		return 0
	done < "$T/df"
	return 1
}
size_mib() { # file -> size in MiB, rounded up
	set -- $(ls -ln "$1" 2>/dev/null)
	printf '%s' $((($5 + 1048575) / 1048576))
}

# ---------------------------------------------------------------------------
# the plan: check every staged package; writes $T/plan lines
#   <staged file><TAB><installed name><TAB><new sha><TAB><old sha>
check_stage() {	# dir
	D=$1
	: > "$T/plan"
	[ -f "$D/SHA256SUMS" ] || die "$D has no SHA256SUMS"
	[ -d "$ADMIN" ] || die "no $ADMIN: is $SYSTEM a package volume?"
	[ -f "$ACTIVATED" ] || info "no activated-packages list yet: every package in $PKGDIR counts as activated"

	# 1. the sums
	n=0
	: > "$T/files"
	while read -r sum name rest; do
		case "$sum" in ''|'#'*) continue ;; esac
		name=${name#\*}
		case "$name" in */*|.*|'') bad "SHA256SUMS: unusable file name \"$name\""; continue ;; esac
		case "$name" in *.hpkg) ;; *) continue ;; esac
		n=$((n + 1))
		if [ ! -f "$D/$name" ]; then bad "$name is listed in SHA256SUMS but missing"; continue; fi
		got=$(sha "$D/$name")
		if [ "$got" = "$sum" ]; then
			ok "sha256 $name"
			printf '%s %s\n' "$name" "$sum" >> "$T/files"
		else
			bad "sha256 of $name is $got, SHA256SUMS says $sum"
		fi
	done < "$D/SHA256SUMS"
	[ $n -gt 0 ] || die "SHA256SUMS in $D lists no .hpkg file"
	[ $problems -eq 0 ] || die "$problems file(s) do not match their sums"

	# what the active packages provide, the ones to be replaced excepted
	: > "$T/targets"
	while read -r name sum; do
		read_pkg "$D/$name" new || die "$name does not parse: $(cat "$T/err")"
		printf '%s-%s-%s.hpkg\n' "$(get new.N)" "$(get new.V)" "$(get new.A)" >> "$T/targets"
	done < "$T/files"
	: > "$T/provided"
	activated_list > "$T/activated"
	while IFS= read -r f || [ -n "$f" ]; do
		[ -n "$f" ] || continue
		skip=no
		while IFS= read -r t; do [ "$t" = "$f" ] && skip=yes; done < "$T/targets"
		[ $skip = yes ] && continue
		[ -f "$PKGDIR/$f" ] || { bad "activated package missing: $PKGDIR/$f (fix that first: renku-doctor)"; continue; }
		read_pkg "$PKGDIR/$f" act || { bad "activated package does not parse: $f"; continue; }
		printf '%s %s\n' "$(get act.N)" "$(get act.V)" >> "$T/provided"
		while IFS= read -r p; do
			split_res "$p"; printf '%s %s\n' "$R_NAME" "${R_VER:--}" >> "$T/provided"
		done < "$T/act.prov"
	done < "$T/activated"
	while read -r name sum; do
		read_pkg "$D/$name" new || continue
		printf '%s %s\n' "$(get new.N)" "$(get new.V)" >> "$T/provided"
		while IFS= read -r p; do
			split_res "$p"; printf '%s %s\n' "$R_NAME" "${R_VER:--}" >> "$T/provided"
		done < "$T/new.prov"
	done < "$T/files"

	# 2. each package against the installed one
	need=0
	while read -r name sum; do
		read_pkg "$D/$name" new || { bad "$name does not parse: $(cat "$T/err")"; continue; }
		N=$(get new.N); V=$(get new.V); A=$(get new.A)
		target="$N-$V-$A.hpkg"
		say "--- $name: $N $V $A -> $target"
		if [ ! -f "$PKGDIR/$target" ]; then
			bad "$target is not installed in $PKGDIR (only a rebuild of the same name, version and architecture is accepted)"
			continue
		fi
		is_activated "$target" || { bad "$target is in $PKGDIR but not in activated-packages"; continue; }
		read_pkg "$PKGDIR/$target" old || { bad "the installed $target does not parse: $(cat "$T/err")"; continue; }
		if [ "$(get old.N)" != "$N" ] || [ "$(get old.V)" != "$V" ] || [ "$(get old.A)" != "$A" ]; then
			bad "the installed $target says $(get old.N) $(get old.V) $(get old.A) inside"
			continue
		fi
		oldsum=$(sha "$PKGDIR/$target")
		if [ "$oldsum" = "$sum" ]; then
			info "$target is already this file (sha256 $sum): skipped"
			continue
		fi
		# requirements: identical, or more that are satisfied
		added=0; unmet=0
		while IFS= read -r r; do
			grep_line "$r" "$T/old.req" && continue
			added=$((added + 1))
			if satisfied "$r"; then
				info "new requirement, satisfied by the active packages: $r"
			else
				bad "new requirement nothing active satisfies: $r"; unmet=$((unmet + 1))
			fi
		done < "$T/new.req"
		removed=0
		while IFS= read -r r; do
			grep_line "$r" "$T/new.req" || removed=$((removed + 1))
		done < "$T/old.req"
		if [ $added -eq 0 ] && [ $removed -eq 0 ]; then
			ok "requirements identical ($(count "$T/new.req"))"
		elif [ $unmet -eq 0 ]; then
			ok "requirements: $added new, all satisfied; $removed dropped"
		fi
		# provides: nothing the installed one provides may go missing
		: > "$T/newnames"
		while IFS= read -r p; do split_res "$p"; printf '%s\n' "$R_NAME" >> "$T/newnames"; done < "$T/new.prov"
		lost=0
		while IFS= read -r p; do
			split_res "$p"
			grep_line "$R_NAME" "$T/newnames" || { bad "no longer provides $R_NAME"; lost=$((lost + 1)); }
		done < "$T/old.prov"
		[ $lost -eq 0 ] && ok "provides everything the installed one does ($(count "$T/old.prov") entries)"
		s1=$(size_mib "$D/$name"); s2=$(size_mib "$PKGDIR/$target")
		need=$((need + s1 + s2))
		printf '%s\t%s\t%s\t%s\n' "$name" "$target" "$sum" "$oldsum" >> "$T/plan"
	done < "$T/files"

	# 3. room for the state copies and the new files
	if [ -s "$T/plan" ]; then
		need=$((need + 16))
		if fm=$(free_mib "$PKGDIR"); then
			if [ "$fm" -lt "$need" ]; then
				bad "only $fm MiB free on the boot volume; the update needs about $need MiB"
			else
				ok "free space: $fm MiB, needs about $need MiB"
			fi
		else
			info "could not read the free space (df); about $need MiB are needed"
		fi
	fi
	[ $problems -eq 0 ] || die "$problems problem(s): the update is refused"
}
grep_line() {	# line file: is it there, exactly?
	while IFS= read -r gl || [ -n "$gl" ]; do [ "$gl" = "$1" ] && return 0; done < "$2"
	return 1
}
count() { c=0; while IFS= read -r _; do c=$((c + 1)); done < "$1"; printf '%s' "$c"; }

# ---------------------------------------------------------------------------
# package_daemon

daemon_running() {	# 0 when launch_roster says running or its team is there
	r=unknown
	if launch_roster info "$DAEMON" < /dev/null > "$T/li" 2>&1; then
		while IFS= read -r l; do
			case "$l" in
				*"running = bool(true)"*) r=yes ;;
				*"running = bool(false)"*) r=no ;;
			esac
		done < "$T/li"
	fi
	team=no
	ps > "$T/ps" 2>/dev/null
	while IFS= read -r l; do
		case "$l" in *servers/package_daemon*) team=yes ;; esac
	done < "$T/ps"
	DAEMON_STATE="launch_roster running=$r, team present=$team"
	[ "$r" = no ] && [ "$team" = no ] && return 1
	return 0
}
other_tools() {
	tools=
	ps > "$T/ps" 2>/dev/null
	while IFS= read -r l; do
		case "$l" in
			*/pkgman*|pkgman*) tools="${tools}pkgman " ;;
			*HaikuDepot*) tools="${tools}HaikuDepot " ;;
			*SoftwareUpdater*) tools="${tools}SoftwareUpdater " ;;
		esac
	done < "$T/ps"
	printf '%s' "$tools"
}

# ---------------------------------------------------------------------------
# time since boot, for verify: "up 2 days,  3:04," "up 0:13," "up 5 min,"

uptime_seconds() {
	u=$(uptime 2>/dev/null) || return 1
	u=${u#*up }; u=${u%%user*}; u=${u%,*}
	s=0; prev=
	for w in $(printf '%s' "$u" | tr ',' ' '); do
		case "$w" in
			day|days) s=$((s + prev * 86400)) ;;
			min|mins) s=$((s + prev * 60)) ;;
			sec|secs) s=$((s + prev)) ;;
			*:*) h=${w%%:*}; m=${w#*:}; m=${m#0}; s=$((s + h * 3600 + ${m:-0} * 60)) ;;
		esac
		prev=$w
	done
	printf '%s' "$s"
}

newest_stage() {
	best=
	for d in "$HOME_DIR"/sysupdate-*; do
		[ -f "$d/SHA256SUMS" ] && best=$d
	done
	printf '%s' "$best"
}

# ---------------------------------------------------------------------------
cmd_stage() {
	[ -n "$ARG" ] || die "stage needs a folder or URL holding SHA256SUMS and the .hpkg files"
	stamp=$(date +%Y%m%d-%H%M%S)
	DEST="$HOME_DIR/sysupdate-$stamp"
	case "$ARG" in
		http://*|https://*)
			command -v curl > /dev/null 2>&1 || die "no curl to download $ARG"
			url=${ARG%/}
			mkdir -p "$DEST" || die "cannot create $DEST"
			say "downloading $url/SHA256SUMS"
			curl -fsSL -o "$DEST/SHA256SUMS" "$url/SHA256SUMS" || die "could not download $url/SHA256SUMS"
			while read -r sum name rest; do
				name=${name#\*}
				case "$name" in */*|.*|'') die "SHA256SUMS: unusable file name \"$name\"" ;; *.hpkg) ;; *) continue ;; esac
				say "downloading $url/$name"
				curl -fL --retry 3 -o "$DEST/$name" "$url/$name" || die "could not download $url/$name"
			done < "$DEST/SHA256SUMS"
			SRC=$DEST ;;
		*)
			[ -d "$ARG" ] || die "$ARG is not a folder"
			[ -f "$ARG/SHA256SUMS" ] || die "$ARG has no SHA256SUMS"
			SRC=$ARG ;;
	esac
	if [ "$DRY" = yes ]; then
		say "--dry-run: checking $SRC in place"
		check_stage "$SRC"
	else
		if [ "$SRC" != "$DEST" ]; then
			mkdir -p "$DEST" || die "cannot create $DEST"
			cp "$SRC/SHA256SUMS" "$DEST/" || die "copy failed: SHA256SUMS"
			while read -r sum name rest; do
				name=${name#\*}
				case "$name" in */*|.*|'') continue ;; *.hpkg) ;; *) continue ;; esac
				say "copying $name"
				cp "$SRC/$name" "$DEST/$name" || die "copy failed: $name"
			done < "$SRC/SHA256SUMS"
			sync
		fi
		check_stage "$DEST"
	fi
	say
	if [ -s "$T/plan" ]; then
		while IFS='	' read -r f t s o; do say "will replace $t ($o) with $f ($s)"; done < "$T/plan"
		[ "$DRY" = yes ] || say "staged in $DEST; next: renku-sysupdate apply"
	else
		say "nothing to update: every staged package is already installed"
	fi
}

cmd_apply() {
	D=${ARG:-$(newest_stage)}
	[ -n "$D" ] || die "nothing staged: run renku-sysupdate stage <dir-or-url> first"
	say "staging folder: $D"
	[ -f "$D/applied" ] && die "$D was applied already ($(cat "$D/applied" | head -1)); stage again for another update"
	check_stage "$D"
	[ -s "$T/plan" ] || { say "nothing to update: every staged package is already installed"; exit 0; }

	for d in "$ADMIN"/transaction-*; do
		[ -e "$d" ] && die "a package transaction is pending: $d (let it finish, or see renku-doctor)"
	done
	tools=$(other_tools)
	[ -z "$tools" ] || die "running now: $tools-- close it first"
	if daemon_running; then :; else
		info "package_daemon is not running ($DAEMON_STATE)"
	fi

	stamp=$(date +%Y-%m-%d_%H:%M:%S)
	STATE="$ADMIN/state_$stamp"
	[ -e "$STATE" ] && die "$STATE exists already"

	if [ "$DRY" = yes ]; then
		say
		say "--dry-run: the steps apply would take"
		say "would: launch_roster stop $DAEMON, then wait for running = false and no servers/package_daemon team"
		say "would: mkdir $STATE"
		if [ -f "$ACTIVATED" ]; then
			say "would: cp $ACTIVATED $STATE/activated-packages"
		else
			say "would: write $STATE/activated-packages, listing every package in $PKGDIR"
		fi
		while IFS='	' read -r f t s o; do
			say "would: cp $PKGDIR/$t $STATE/$t   (check sha256 $o)"
		done < "$T/plan"
		while IFS='	' read -r f t s o; do
			say "would: cp $D/$f $PKGDIR/.$t.new   (check sha256 $s)"
		done < "$T/plan"
		while IFS='	' read -r f t s o; do
			say "would: mv -f $PKGDIR/.$t.new $PKGDIR/$t"
		done < "$T/plan"
		say "would: sync, and leave package_daemon stopped until you reboot"
		exit 0
	fi

	# 1. package_daemon
	say "stopping package_daemon"
	launch_roster stop "$DAEMON" > /dev/null 2>&1
	i=0
	while daemon_running; do
		i=$((i + 1))
		[ $i -gt 30 ] && die "package_daemon did not stop within 30 s ($DAEMON_STATE)"
		sleep 1
	done
	ok "package_daemon stopped ($DAEMON_STATE)"
	restart_daemon() {
		say "starting package_daemon again; nothing was replaced"
		launch_roster start "$DAEMON" > /dev/null 2>&1
	}

	# 2. the boot state to go back to
	mkdir "$STATE" || { restart_daemon; die "cannot create $STATE"; }
	if [ -f "$ACTIVATED" ]; then
		cp "$ACTIVATED" "$STATE/activated-packages" \
			&& [ "$(sha "$STATE/activated-packages")" = "$(sha "$ACTIVATED")" ] \
			|| { restart_daemon; die "could not copy activated-packages into $STATE"; }
	else
		activated_list > "$STATE/activated-packages" \
			|| { restart_daemon; die "could not write activated-packages into $STATE"; }
		info "no activated-packages list on the volume: wrote one into the state with every package in $PKGDIR"
	fi
	while IFS='	' read -r f t s o; do
		cp -p "$PKGDIR/$t" "$STATE/$t" 2>/dev/null || cp "$PKGDIR/$t" "$STATE/$t" \
			|| { restart_daemon; die "could not copy $t into $STATE"; }
		got=$(sha "$STATE/$t")
		[ "$got" = "$o" ] || { restart_daemon; die "the copy of $t in $STATE has sha256 $got, the live file $o"; }
		ok "saved $t in $STATE (sha256 $o)"
	done < "$T/plan"
	sync

	# 3. the new files, beside the old ones first, then over them
	while IFS='	' read -r f t s o; do
		cp "$D/$f" "$PKGDIR/.$t.new" || { restart_daemon; die "could not copy $f to $PKGDIR/.$t.new (left there; not used)"; }
		got=$(sha "$PKGDIR/.$t.new")
		[ "$got" = "$s" ] || { restart_daemon; die "$PKGDIR/.$t.new has sha256 $got, expected $s (left there; not used)"; }
	done < "$T/plan"
	sync
	replaced=0
	{
		printf 'applied %s\n' "$(date +%s)"
		printf 'state %s\n' "$STATE"
		printf 'staging %s\n' "$D"
	} > "$T/record"
	while IFS='	' read -r f t s o; do
		if mv -f "$PKGDIR/.$t.new" "$PKGDIR/$t"; then
			replaced=$((replaced + 1))
			printf 'file %s %s %s %s\n' "$t" "$s" "$o" "$f" >> "$T/record"
			ok "replaced $t (sha256 $s)"
		else
			say "FAIL  could not move $PKGDIR/.$t.new over $t"
			if [ $replaced -eq 0 ]; then restart_daemon; die "nothing was replaced"; fi
			say "      $replaced file(s) were replaced already: do NOT start package_daemon or pkgman;"
			say "      reboot and choose the boot state $STATE (see below) to get the old set back"
			break
		fi
	done < "$T/plan"
	sync
	cp "$T/record" "$D/applied"
	mkdir -p "$SETTINGS" && cp "$T/record" "$SETTINGS/last-apply"
	sync
	say
	say "Done. package_daemon stays stopped: do not use pkgman or HaikuDepot now."
	say "Reboot, then run: renku-sysupdate verify"
	say "To go back to the old packages: at boot hold Shift for the boot menu,"
	say "  Select boot volume/state -> this volume -> ${STATE##*/}"
	say "The old files are in $STATE; nothing was deleted."
}

cmd_verify() {
	if [ -n "$ARG" ]; then R="$ARG/applied"; else R="$SETTINGS/last-apply"; fi
	[ -f "$R" ] || die "no record of an apply ($R)"
	applied=; STATE=; D=
	while read -r k a b c d; do
		case "$k" in applied) applied=$a ;; state) STATE=$a ;; staging) D=$a ;; esac
	done < "$R"
	say "last apply: $(date -d "@$applied" 2>/dev/null || echo "$applied"), state $STATE, staging $D"

	# rebooted since?
	if up=$(uptime_seconds) && [ -n "$up" ] && [ -n "$applied" ]; then
		now=$(date +%s); boot=$((now - up))
		if [ "$boot" -gt "$applied" ]; then
			ok "booted after the apply (up ${up}s)"
		else
			bad "not rebooted since the apply (up ${up}s): reboot first"
		fi
	else
		info "could not tell when this boot started (uptime)"
	fi

	# the files are the staged ones, activated, and the system runs their contents
	while read -r k t s o f; do
		[ "$k" = file ] || continue
		got=$(sha "$PKGDIR/$t")
		[ "$got" = "$s" ] && ok "$t is the staged file (sha256 $s)" || bad "$t has sha256 $got, the staged file $s"
		is_activated "$t" && ok "$t is in activated-packages" || bad "$t is not in activated-packages"
		[ -f "$STATE/$t" ] && [ "$(sha "$STATE/$t")" = "$o" ] \
			&& ok "the old $t is in ${STATE##*/} (sha256 $o)" \
			|| bad "the old $t is missing or changed in $STATE"
		X="$T/x"; mkdir -p "$X"
		checked=0
		for e in $VERIFY_ENTRIES; do
			rm -rf "$X"; mkdir -p "$X"	# our own temporary folder
			package extract -C "$X" "$PKGDIR/$t" "$e" < /dev/null > /dev/null 2>&1 || continue
			[ -f "$X/$e" ] || continue
			checked=$((checked + 1))
			a=$(sha "$X/$e"); b=$(sha "$SYSTEM/$e")
			[ "$a" = "$b" ] && ok "  $SYSTEM/$e matches the package" \
				|| bad "  $SYSTEM/$e (sha256 $b) differs from the package's ($a)"
		done
		[ $checked -gt 0 ] || info "  none of the usual system files are in $t; contents not compared"
	done < "$R"
	if command -v listimage > /dev/null 2>&1; then
		listimage 1 < /dev/null > "$T/li" 2>/dev/null
		while read -r id a b c d p; do
			case "$p" in */kernel_*) info "running kernel image: $p"; break ;; esac
		done < "$T/li"
	fi

	# package_daemon's verdict at this boot
	verdict=
	for log in "$SYSLOG_DIR/syslog.1" "$SYSLOG_DIR/syslog"; do
		[ -r "$log" ] || continue
		while IFS= read -r l; do
			case "$l" in
				*"smp: using ACPI"*|*"Welcome to syslog"*) verdict= ;;
				*'InitialVerify(): volume at "/boot/system" is consistent'*) verdict=consistent ;;
				*'InitialVerify(): volume at "/boot/system" has problems'*) verdict=problems ;;
			esac
		done < "$log"
	done
	case "$verdict" in
		consistent) ok 'package_daemon: volume at "/boot/system" is consistent (this boot)' ;;
		problems) bad 'package_daemon: volume at "/boot/system" has problems (this boot) -- answer Cancel in its window, never "allow deinstallation"' ;;
		*) bad "no package_daemon verdict for this boot in $SYSLOG_DIR/syslog" ;;
	esac
	daemon_running && ok "package_daemon runs" || bad "package_daemon does not run ($DAEMON_STATE)"
	say
	if [ $problems -eq 0 ]; then
		say "verified. The old packages stay in $STATE (boot menu: Select boot volume/state)."
		exit 0
	fi
	say "$problems problem(s). To go back: boot menu -> Select boot volume/state -> ${STATE##*/}"
	exit 2
}

cmd_status() {
	say "staging folders:"
	found=no
	for d in "$HOME_DIR"/sysupdate-*; do
		[ -d "$d" ] || continue
		found=yes
		st="not applied"
		if [ -f "$d/applied" ]; then
			while read -r k a; do [ "$k" = state ] && st="applied, boot state ${a##*/}"; done < "$d/applied"
		fi
		say "  $d ($st)"
	done
	[ $found = yes ] || say "  none"
	if [ -f "$SETTINGS/last-apply" ]; then
		say "last apply:"
		while read -r k a b c d; do
			case "$k" in
				applied) say "  at $(date -d "@$a" 2>/dev/null || echo "$a")" ;;
				state) say "  boot state to go back to: $a" ;;
				file) say "  replaced $a (new sha256 $b, now $( [ "$(sha "$PKGDIR/$a")" = "$b" ] && echo same || echo DIFFERENT))" ;;
			esac
		done < "$SETTINGS/last-apply"
	fi
	say "newest boot states:"
	ls -d "$ADMIN"/state_* 2>/dev/null | tail -n 5 | while IFS= read -r s; do say "  ${s##*/}"; done
	daemon_running && say "package_daemon: running ($DAEMON_STATE)" || say "package_daemon: NOT running ($DAEMON_STATE)"
}

case "$CMD" in
	stage) cmd_stage ;;
	apply) cmd_apply ;;
	verify) cmd_verify ;;
	status) cmd_status ;;
esac
