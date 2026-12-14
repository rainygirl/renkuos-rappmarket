#!/bin/sh
# renku-doctor.sh -- read-only health check of a RenkuOS/Haiku installation's
# packages, for the failures that have actually stopped a machine booting.
#
#   sh renku-doctor.sh [--quick] [--repos]
#
#   --quick   skip the dependency check (the slow part: it reads every
#             active package; about a minute on an Atom)
#   --repos   also run verify-repo.sh (repository signatures) if it sits
#             next to this script
#
# It changes nothing. Each finding is printed as OK, WARN or FAIL, with what
# to do about it. Exit status: 0 all OK, 1 warnings only, 2 any FAIL.
#
# What it looks for, and why:
#   - an activated package whose file is missing: the boot loader then cannot
#     mount the system ("Boot volume is not valid");
#   - package files that do not parse (a half-finished download);
#   - requirements no active package provides: package_daemon then reports
#     the volume inconsistent at every boot and offers to "allow
#     deinstallation" of everything that depends on the missing piece -- on
#     2026-12-14 accepting that deactivated 80 packages, `haiku` included;
#   - leftover administrative/transaction-* directories;
#   - files in non-packaged that shadow an older-or-newer packaged copy of
#     the same path -- a test driver left there keeps running after the
#     package that fixed it is installed;
#   - the boot loader package, free space, and this boot's own verdict.
#
# Only the shell and Haiku's `package`/`listimage`/`df` are required; minimal
# images have no sed, awk or curl.

QUICK=no; REPOS=no
for a in "$@"; do
	case "$a" in
		--quick) QUICK=yes ;;
		--repos) REPOS=yes ;;
		-h|--help) sed_free_help=1 ;;
		*) echo "unknown option: $a"; exit 64 ;;
	esac
done
if [ -n "${sed_free_help:-}" ]; then
	while IFS= read -r l; do
		case "$l" in '#!'*) continue ;; '#'*) printf '%s\n' "${l#\#}" ;; *) break ;; esac
	done < "$0"
	exit 0
fi

warns=0; fails=0
ok()   { printf 'OK    %s\n' "$*"; }
warn() { printf 'WARN  %s\n' "$*"; warns=$((warns + 1)); }
fail() { printf 'FAIL  %s\n' "$*"; fails=$((fails + 1)); }
hint() { printf '      -> %s\n' "$*"; }

T=/tmp/renku-doctor.$$
mkdir -p "$T" || exit 3
trap 'rm -rf "$T"' EXIT

HOME_CONFIG=/boot/home/config
# RENKU_DOCTOR_VOLUMES points the package checks at other directories laid out
# like a volume (packages/, packages/administrative/), for testing.
VOLUMES=${RENKU_DOCTOR_VOLUMES:-"/boot/system $HOME_CONFIG"}

# ---------------------------------------------------------------------------
# helpers

# Writes "name", "provides" and "requires" entries of one package file to
# $T/info as "N <name>", "P <name>", "R <name>" lines (versions dropped).
# Returns non-zero when the file does not parse.
read_info() {
	package list -i "$1" > "$T/raw" 2>"$T/err" || return 1
	: > "$T/info"
	while IFS= read -r l; do
		l=${l#"${l%%[! 	]*}"}		# trim leading blanks
		case "$l" in
			"name: "*)     v=${l#name: };     printf 'N %s\n' "$v" ;;
			"provides: "*) v=${l#provides: }; printf 'P %s\n' "${v%%[ <>=]*}" ;;
			"requires: "*) v=${l#requires: }; printf 'R %s\n' "${v%%[ <>=]*}" ;;
		esac
	done < "$T/raw" > "$T/info"
	return 0
}

# Names of the packages a volume activates: its activated-packages list, or
# (no list) every file in packages/.
active_files() {	# volume
	list="$1/packages/administrative/activated-packages"
	if [ -f "$list" ]; then
		while IFS= read -r f || [ -n "$f" ]; do
			[ -n "$f" ] && printf '%s\n' "$f"
		done < "$list"
	else
		for p in "$1"/packages/*.hpkg; do
			[ -e "$p" ] && printf '%s\n' "${p##*/}"
		done
	fi
}

# Newest state_* directory of a volume holding a file of this name.
state_with() {	# volume file
	best=
	for d in "$1"/packages/administrative/state_*; do
		[ -f "$d/$2" ] && best=$d
	done
	printf '%s' "$best"
}

# ---------------------------------------------------------------------------
echo "renku-doctor: $(uname -n), $(uname -r) $(uname -v | { read -r a _; echo "$a"; })"

# 1. activated files present, readable, and the reverse. Each package is read
# once here; what it provides and requires is collected for step 3. Lists are
# matched as space-delimited strings: a line-by-line loop per lookup took
# minutes on an Atom.
PROVIDED=" "
: > "$T/required"
for vol in $VOLUMES; do
	[ -d "$vol/packages" ] || continue
	active_files "$vol" > "$T/active"
	ACTIVE=" "
	while IFS= read -r f; do ACTIVE="$ACTIVE$f "; done < "$T/active"
	n=0; missing=0; broken=0
	while IFS= read -r f; do
		n=$((n + 1))
		if [ ! -f "$vol/packages/$f" ]; then
			missing=$((missing + 1))
			fail "$vol: activated package missing: $f"
			s=$(state_with "$vol" "$f")
			if [ -n "$s" ]; then
				hint "a copy is in $s -- copy it back to $vol/packages/"
			else
				hint "no copy in the state directories; restore the file or remove its line from activated-packages (from a live USB if this is the boot volume)"
			fi
		elif [ "$QUICK" = yes ]; then
			:	# presence only
		elif ! read_info "$vol/packages/$f"; then
			broken=$((broken + 1))
			fail "$vol: package does not parse: $f ($(cat "$T/err"))"
			hint "re-download it; a matching good copy may be in a state_* directory"
		else
			while read -r k v; do
				case "$k" in
					N|P) PROVIDED="$PROVIDED$v " ;;
					R)   printf '%s %s\n' "$v" "$f" >> "$T/required" ;;
				esac
			done < "$T/info"
		fi
	done < "$T/active"
	if [ $missing -eq 0 ] && [ $broken -eq 0 ]; then
		[ "$QUICK" = yes ] && ok "$vol: $n activated packages present (not parsed: --quick)" \
			|| ok "$vol: $n activated packages present and readable"
	fi

	for p in "$vol"/packages/*.hpkg; do
		[ -e "$p" ] || continue
		case "$ACTIVE" in *" ${p##*/} "*) false ;; *) true ;; esac && {
			warn "$vol: in packages/ but not activated: ${p##*/}"
			hint "package_daemon activates it once nothing blocks it (a problem window waiting for an answer blocks everything)"
		}
	done
done

# 2. leftover transactions
for vol in $VOLUMES; do
	for d in "$vol"/packages/administrative/transaction-*; do
		[ -d "$d" ] || continue
		files=0
		for p in "$d"/*; do
			[ -e "$p" ] || continue
			files=$((files + 1))
			if package list -i "$p" >/dev/null 2>"$T/err"; then
				warn "leftover transaction file: $p"
			else
				warn "leftover transaction file, incomplete: $p ($(cat "$T/err"))"
			fi
		done
		[ $files -eq 0 ] && warn "empty leftover transaction directory: $d"
		hint "an interrupted install; nothing uses it. Move it out of administrative/ once the system is healthy"
	done
done

# 3. dependencies of the system volume
if [ "$QUICK" = yes ]; then
	echo "SKIP  dependency check (--quick)"
else
	unmet=0; checked=0
	while read -r need who; do
		checked=$((checked + 1))
		case "$PROVIDED" in *" $need "*) continue ;; esac
		unmet=$((unmet + 1))
		fail "unmet requirement: $who needs $need"
	done < "$T/required"
	if [ $unmet -eq 0 ]; then
		ok "$checked requirements of the active packages are all provided (names; versions not compared)"
	else
		hint "install the package providing it from its repository file; do NOT accept a problem window's \"allow deinstallation\" solutions"
	fi
fi

# 4. non-packaged files shadowing packaged ones
for np in /boot/system/non-packaged "$HOME_CONFIG/non-packaged"; do
	for sub in add-ons/kernel/drivers/bin add-ons/media add-ons/input_server/devices \
		add-ons/input_server/filters add-ons/input_server/methods add-ons/Translators \
		add-ons/accelerants servers lib bin; do
		[ -d "$np/$sub" ] || continue
		for f in "$np/$sub"/*; do
			[ -f "$f" ] || continue
			pkgd="/boot/system/$sub/${f##*/}"
			[ -e "$pkgd" ] || continue
			if [ "$pkgd" -nt "$f" ]; then
				warn "older non-packaged file shadows a newer packaged one: $f"
				hint "packaged copy $pkgd is newer; move $f away unless it carries a fix the package lacks"
			else
				warn "non-packaged file overrides a packaged one: $f"
				hint "intended for a test? remove it once the fix ships in a package"
			fi
		done
	done
done
if [ -f /boot/system/settings/packages ]; then
	warn "package entries are blocked in /boot/system/settings/packages"
	hint "a blocklist hides a path, not a version: it also hides a fixed copy shipped later"
fi

# 5. boot loader (BIOS machines boot the haiku_loader package's file)
active_files /boot/system > "$T/active"
loaders=0
while IFS= read -r f; do
	case "$f" in haiku_loader*) loaders=$((loaders + 1)); lf=$f ;; esac
done < "$T/active"
case $loaders in
	1) ok "boot loader package active: $lf" ;;
	0) if [ -d /boot/system/packages ]; then
		warn "no haiku_loader package is activated (fine on EFI-only installs)"
	   fi ;;
	*) fail "$loaders haiku_loader packages are activated; keep exactly one" ;;
esac
have_haiku=no
while IFS= read -r f; do case "$f" in haiku-*|haiku_x86-*) have_haiku=yes ;; esac; done < "$T/active"
[ "$have_haiku" = yes ] && ok "system package activated" || fail "no haiku system package in the activated list"

# 6. free space
# `df /boot` prints one field per line: "  Free Blocks:  176.8 GiB (... blocks)"
free=; unit=
df /boot 2>/dev/null > "$T/df"
while read -r k1 k2 v u rest; do
	[ "$k1 $k2" = "Free Blocks:" ] && { free=$v; unit=$u; }
done < "$T/df"
if [ -n "$free" ]; then
	case "$unit" in
		GiB|TiB) case "$free" in 0.*) low=yes ;; *) low=no ;; esac ;;
		*) low=yes ;;
	esac
	if [ "$low" = yes ]; then
		warn "little free space on /boot: $free $unit"
		hint "a full disk leaves half-written package downloads behind"
	else
		ok "free space on /boot: $free $unit"
	fi
fi

# 7. this boot's own verdict from package_daemon
if [ -r /var/log/syslog ]; then
	verdict=
	for log in /var/log/syslog.1 /var/log/syslog; do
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
		consistent) ok "package_daemon found /boot/system consistent at this boot" ;;
		problems) fail "package_daemon found problems in /boot/system at this boot"
			hint "if a \"package problems\" window is open, answer Cancel; see the unmet requirements above" ;;
		*) echo "INFO  no package_daemon verdict for this boot in the syslog" ;;
	esac
fi

# 8. repositories (optional)
if [ "$REPOS" = yes ]; then
	case "$0" in */*) here=${0%/*} ;; *) here=. ;; esac
	vr="$here/verify-repo.sh"
	[ -f "$vr" ] || vr="$here/verify-repo"	# as installed by R AppMarket
	if [ -f "$vr" ]; then
		echo "--- verify-repo.sh"
		sh "$vr" --quiet || fails=$((fails + 1))
	else
		echo "SKIP  --repos: verify-repo.sh not found next to this script"
	fi
fi

echo "--- $fails FAIL, $warns WARN"
[ $fails -gt 0 ] && exit 2
[ $warns -gt 0 ] && exit 1
exit 0
