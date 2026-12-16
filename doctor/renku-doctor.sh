#!/bin/sh
# renku-doctor.sh -- health check of a RenkuOS/Haiku installation's
# packages, for the failures that have actually stopped a machine booting.
#
#   sh renku-doctor.sh [--quick] [--repos] [--net] [--fix [--yes]]
#
#   --quick   skip the dependency check (the slow part: it reads every
#             active package; about a minute on an Atom)
#   --repos   also run verify-repo.sh (repository signatures) if it sits
#             next to this script; implies --net
#   --net     also ping the default gateway and resolve a name (one packet
#             each); without it nothing is sent over the network
#   --fix     after the checks, offer to MOVE (never delete) two kinds of
#             findings into ~/renku-doctor-backup/<YYYYMMDD-HHMMSS>/, under
#             their full paths, with a restore.sh there that moves them back:
#               - non-packaged files older than the packaged file they shadow
#                 (in ~/config/non-packaged and /boot/system/non-packaged);
#               - leftover packages/administrative/transaction-* entries,
#                 only while no pkgman, HaikuDepot or SoftwareUpdater runs and
#                 only when the entry is older than the volume's newest
#                 state_* directory or an hour old.
#             Crash reports (*.report) on the Desktop go to
#             ~/config/settings/renku-doctor/crash-reports/<YYYY-MM-DD>/,
#             with a restore.sh there too.
#             Asks y/N for each one; nothing else is ever moved. A stuck
#             Debugger is never stopped: --fix prints the kill command.
#   --yes     with --fix: move every one without asking. Without a terminal
#             and without --yes, --fix moves nothing.
#
# Without --fix it changes nothing, except its own note of when it first saw
# each Debugger and crashed team (~/config/settings/renku-doctor/debugger-seen)
# and, in ~/config/cache/renku-doctor/, its digest of each repository's
# package list and the vendors of installed packages it read. Each finding
# is printed as OK, WARN or FAIL, with what to do about it. Exit status (of
# the checks, before any move): 0 all OK, 1 warnings only, 2 any FAIL.
#
# Paths listed in ~/config/settings/renku-doctor/keep (one per line, "#"
# comments, "~/" allowed) are intentional: a shadow or leftover there is
# reported as INFO and never offered for moving.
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
#   - the boot loader package, free space, and this boot's own verdict;
#   - installed packages `pkgman update` never upgrades: a repository has a
#     newer version from another vendor (older RenkuOS builds were made as
#     "rainygirl" or "Haiku Project", the repository's are "RENKU"), and
#     libsolv does not change vendors on an update -- pkgman says "Nothing to
#     do". Same version, other vendor: nothing to do, not reported;
#   - crashed teams debug_server holds waiting for an answer (its alert can
#     hide behind a full-screen app), a Debugger left running for more than
#     RENKU_DOCTOR_DEBUGGER_MINUTES (default 10) between two runs, and crash
#     reports piling up on the Desktop;
#   - a load average in the millions (the kernel's count wrapped below zero,
#     on single-core machines) and a clock that runs far too slow (timed
#     against a short shell loop, and without --quick against `sleep 2`);
#   - USB devices no driver takes (hubs skipped; HID, storage, audio,
#     Bluetooth and the like by their class, vendor drivers by the
#     vendor:product they list; a webcam, which usb_webcam.media_addon takes
#     only when the camera is opened, is INFO). A "usb:<vid>:<pid>" line in
#     the keep list (below) marks one as known to be unused;
#   - Wi-Fi, on machines that have it: the wireless driver and which copy
#     of it loads, the *_wifi_firmwares packages the haiku package requires
#     (one left unactivated on 2026-12-15 raised the problem window), this
#     boot's joins from the syslog -- a driver whose net80211 keeps scanning
#     while it authenticates logs scan_done lines between the attempt and the
#     deauth, and its joins fail -- and the current network, route and DNS.
#
# RENKU_DOCTOR_PS_FIXTURES names a directory whose files ps and
# ps-debug_server hold the output of `ps` and `ps -a debug_server`;
# RENKU_DOCTOR_NOW (seconds since 1970) and RENKU_DOCTOR_UPTIME (a line like
# uptime's, load average included) stand in for the clock (tests).
# RENKU_DOCTOR_CPUS stands in for the number of CPUs, RENKU_DOCTOR_USB_FIXTURES
# for a directory whose file listusb-v holds `listusb -v` output, and
# RENKU_DOCTOR_CLOCK_FIXTURES for a file of `date +%s%N` readings, one used
# per reading (tests). RENKU_DOCTOR_REPO_FIXTURES names a directory of
# `package_repo list -v` and `package list -i` outputs used instead of the
# repository caches and installed files (tests; see step 5b).
#
# Only the shell and Haiku's `package`/`listimage`/`df` are required (--fix
# also uses mkdir, mv, date and ps; the Wi-Fi part ifconfig, route and
# listdev, and grep when there is one; the system part uptime, sysinfo, date,
# sleep and listusb, and grep -P for the USB id lookup; the vendor check
# package_repo and grep, and awk when there is one); minimal images have
# no sed, awk or curl.

QUICK=no; REPOS=no; NET=no; FIX=no; YES=no
for a in "$@"; do
	case "$a" in
		--quick) QUICK=yes ;;
		--repos) REPOS=yes; NET=yes ;;
		--net) NET=yes ;;
		--fix) FIX=yes ;;
		--yes) YES=yes ;;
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
if [ "$YES" = yes ] && [ "$FIX" = no ]; then
	echo "--yes only goes with --fix"; exit 64
fi

warns=0; fails=0
ok()   { printf 'OK    %s\n' "$*"; }
warn() { printf 'WARN  %s\n' "$*"; warns=$((warns + 1)); }
fail() { printf 'FAIL  %s\n' "$*"; fails=$((fails + 1)); }
info() { printf 'INFO  %s\n' "$*"; }
hint() { printf '      -> %s\n' "$*"; }

T=/tmp/renku-doctor.$$
mkdir -p "$T" || exit 3
trap 'rm -rf "$T"' EXIT

# RENKU_DOCTOR_SYSTEM and RENKU_DOCTOR_HOME stand in for /boot/system and
# /boot/home, and RENKU_DOCTOR_VOLUMES points the package checks at other
# directories laid out like a volume (packages/, packages/administrative/):
# all three for testing. RENKU_DOCTOR_SYSLOG_DIR stands in for /var/log, and
# RENKU_DOCTOR_NET_FIXTURES names a directory whose files ifconfig, listdev,
# route and scan hold the output of `ifconfig`, `listdev`, `route list` and
# `ifconfig <device> list`, used instead of running them. --net resolves
# RENKU_DOCTOR_NET_HOST (default haiku-os.org).
SYSLOG_DIR=${RENKU_DOCTOR_SYSLOG_DIR:-/var/log}
NETFIX=${RENKU_DOCTOR_NET_FIXTURES:-}
SYSTEM=${RENKU_DOCTOR_SYSTEM:-/boot/system}
HOME_DIR=${RENKU_DOCTOR_HOME:-/boot/home}
HOME_CONFIG=$HOME_DIR/config
VOLUMES=${RENKU_DOCTOR_VOLUMES:-"$SYSTEM $HOME_CONFIG"}
KEEP=$HOME_CONFIG/settings/renku-doctor/keep
NL='
'

# The keep list, one path per line between newlines, "~/" expanded.
KEEPLIST=$NL
if [ -f "$KEEP" ]; then
	while read -r l || [ -n "$l" ]; do
		case "$l" in ''|'#'*) continue ;; '~/'*) l="$HOME_DIR/${l#\~/}" ;; esac
		while case "$l" in */) true ;; *) false ;; esac; do l=${l%/}; done
		KEEPLIST="$KEEPLIST$l$NL"
	done < "$KEEP"
fi
kept() { case "$KEEPLIST" in *"$NL$1$NL"*) return 0 ;; esac; return 1; }

# --fix candidates, "kind<TAB>path" lines
: > "$T/fix"
candidate() { printf '%s\t%s\n' "$1" "$2" >> "$T/fix"; }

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

# Output of a network command, or of its stand-in file under
# RENKU_DOCTOR_NET_FIXTURES. Fails when neither is there.
net_out() {	# fixture-name command [args]
	nm=$1; shift
	if [ -n "$NETFIX" ]; then
		[ -f "$NETFIX/$nm" ] || return 1
		while IFS= read -r l || [ -n "$l" ]; do printf '%s\n' "$l"; done < "$NETFIX/$nm"
	else
		command -v "$1" > /dev/null 2>&1 || return 1
		"$@" 2>/dev/null
	fi
}

# The lines of syslog.1 then syslog that the boot verdict and the Wi-Fi
# section look at, each as "<line number>:<text>", into $T/syslog. With grep
# and tail, only from this boot's first line ("smp: using ACPI"); the shell
# loop it falls back to reads everything and takes seconds on an Atom.
SYSLOG_PAT='smp: using ACPI|Welcome to syslog|InitialVerify\(\)|-> AUTH \(arg|AUTH -> [A-Z]+ \(arg|ASSOC -> RUN \(arg|notify_scan_done|Last message repeated|station deauth|: link up|Received DHCP_ACK|loaded driver .*/dev/net/'
last_boot_line() {	# file: number of its last "smp: using ACPI" line, if any
	lb=
	grep -a -n "smp: using ACPI" "$1" > "$T/smp" 2>/dev/null
	while IFS=: read -r k _; do lb=$k; done < "$T/smp"
	printf '%s' "$lb"
}
syslog_lines() {
	: > "$T/syslog"
	if command -v grep > /dev/null 2>&1 && command -v tail > /dev/null 2>&1; then
		from=
		[ -r "$SYSLOG_DIR/syslog" ] && from=$(last_boot_line "$SYSLOG_DIR/syslog")
		for log in "$SYSLOG_DIR/syslog.1" "$SYSLOG_DIR/syslog"; do
			[ -r "$log" ] || continue
			if [ "$log" = "$SYSLOG_DIR/syslog" ]; then
				start=${from:-1}
			elif [ -n "$from" ]; then
				continue	# this boot began in syslog
			else
				start=$(last_boot_line "$log"); start=${start:-1}
			fi
			tail -n +"$start" "$log" | grep -a -n -E "$SYSLOG_PAT" >> "$T/syslog"
		done
		return
	fi
	for log in "$SYSLOG_DIR/syslog.1" "$SYSLOG_DIR/syslog"; do
		[ -r "$log" ] || continue
		n=0
		while IFS= read -r l; do
			n=$((n + 1))
			case "$l" in
				*"smp: using ACPI"*|*"Welcome to syslog"*|*"InitialVerify()"*|*"-> AUTH (arg"*|\
				*"AUTH -> "*" (arg"*|*"ASSOC -> RUN (arg"*|*notify_scan_done*|\
				*"Last message repeated"*|*"station deauth"*|*": link up"*|\
				*"Received DHCP_ACK"*|*"loaded driver "*/dev/net/*)
					printf '%s:%s\n' "$n" "$l" ;;
			esac
		done < "$log" >> "$T/syslog"
	done
}

# ---------------------------------------------------------------------------
echo "renku-doctor: $(uname -n), $(uname -r) $(uname -v | { read -r a _; echo "$a"; })"

# Network devices, for the Wi-Fi section (step 8); looked at first because
# step 3 leaves the Wi-Fi firmware requirements to it. $T/wifi gets one line
# per wireless interface: device<TAB>address<TAB>SSID<TAB>BSSID<TAB>auth.
NETDEVS=; : > "$T/wifi"
ifc_flush() {
	[ -n "$dev" ] || return 0
	case "$dev" in /dev/net/*wifi*/*|/dev/net/broadcom43xx*/*|/dev/net/marvell88w83*/*) wl=yes ;; esac
	NETDEVS="$NETDEVS ${dev#/dev/net/}"
	[ "$wl" = yes ] && printf '%s\t%s\t%s\t%s\t%s\n' "$dev" "$addr" "$ssid" "$bssid" "$auth" >> "$T/wifi"
	dev=
}
if net_out ifconfig ifconfig > "$T/ifconfig"; then
	dev=
	while IFS= read -r l; do
		case "$l" in
			'') ;;
			[!\ \	]*)
				ifc_flush
				dev=${l%%	*}; wl=no; addr=; ssid=; bssid=; auth=
				case "$dev" in /dev/net/*) ;; *) dev= ;; esac ;;
			*"Media type: 802.11"*) wl=yes ;;
			*"Network: "*)
				wl=yes; v=${l#*Network: }
				ssid=${v%%, Address: *}; r=${v#*, Address: }
				bssid=${r%%,*}; auth=${r#"$bssid"}; auth=${auth#, } ;;
			*"inet addr: "*) v=${l#*inet addr: }; addr=${v%%,*}; [ "$addr" = -- ] && addr= ;;
		esac
	done < "$T/ifconfig"
	ifc_flush
fi
# Without a wireless interface, wireless hardware listdev knows of ("device
# Network controller ..." then "  device 002a: AR928X Wireless Network
# Adapter"): a card no driver took.
WLHW=
if [ ! -s "$T/wifi" ] && net_out listdev listdev > "$T/listdev"; then
	innet=no
	while IFS= read -r l; do
		case "$l" in
			"device Network controller"*) innet=yes ;;
			"device "*) innet=no ;;
			*"device "*": "*)
				if [ "$innet" = yes ]; then
					case "$l" in *[Ww]ireless*|*WLAN*|*Wi-Fi*|*WiFi*|*802.11*)
						WLHW=${l#*: } ;;
					esac
				fi ;;
		esac
	done < "$T/listdev"
fi
WIFI=no
{ [ -s "$T/wifi" ] || [ -n "$WLHW" ]; } && WIFI=yes

# 1. activated files present, readable, and the reverse. Each package is read
# once here; what it provides and requires is collected for step 3. Lists are
# matched as space-delimited strings: a line-by-line loop per lookup took
# minutes on an Atom.
PROVIDED=" "; BROKEN=" "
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
			broken=$((broken + 1)); BROKEN="$BROKEN$f "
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
# A transaction-* entry is pkgman's (or HaikuDepot's) download area while a
# change is being made; package_daemon removes it when the change is done.
# --fix offers to move one only when it is plainly abandoned: no package tool
# is running, and it did not change since the volume's last completed change
# (its newest state_* directory) or within the last hour.

# Prints why a leftover may still be in use or must not be moved; nothing
# when --fix may offer it.
tx_reason() {	# entry volume
	tools=
	# Haiku's ps lists every team; elsewhere (tests) ps -A does. Haiku's
	# would take -A for a team name and list nothing.
	case "$(uname -s)" in Haiku) psall=ps ;; *) psall="ps -A" ;; esac
	if $psall > "$T/ps" 2>/dev/null; then
		while IFS= read -r l; do
			case "$l" in
				*pkgman*) tools="${tools}pkgman " ;;
				*HaikuDepot*) tools="${tools}HaikuDepot " ;;
				*SoftwareUpdater*) tools="${tools}SoftwareUpdater " ;;
			esac
		done < "$T/ps"
	else
		tools="(ps failed) "
	fi
	# a reference file an hour old: GNU touch, else BSD
	: > "$T/hourago"
	touch -d '1 hour ago' "$T/hourago" 2>/dev/null \
		|| touch -A -010000 "$T/hourago" 2>/dev/null || rm -f "$T/hourago"
	if [ -n "$tools" ]; then
		printf 'running now: %s' "$tools"; return
	fi
	for n in "$1" "$1"/*; do
		case "${n##*/}" in haiku-*|haiku_x86-*|haiku_loader*)
			printf 'holds a system package (%s); move it by hand if you are sure' "${n##*/}"; return ;;
		esac
	done
	state=
	for s in "$2"/packages/administrative/state_*; do
		[ -d "$s" ] || continue
		if [ -z "$state" ] || [ "$s" -nt "$state" ]; then state=$s; fi
	done
	[ -n "$state" ] && ! newer_any "$1" "$state" && return
	[ -f "$T/hourago" ] && ! newer_any "$1" "$T/hourago" && return
	printf 'changed within the last hour, after the last completed change: it may be in use'
}
newer_any() {	# path reference
	[ "$1" -nt "$2" ] && return 0
	[ -d "$1" ] || return 1
	for n in "$1"/*; do [ "$n" -nt "$2" ] && return 0; done
	return 1
}

for vol in $VOLUMES; do
	for d in "$vol"/packages/administrative/transaction-*; do
		[ -e "$d" ] || [ -L "$d" ] || continue
		if kept "$d"; then
			info "leftover transaction entry kept (listed in $KEEP): $d"
			continue
		fi
		if [ -d "$d" ]; then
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
		else
			warn "leftover transaction file: $d"
		fi
		hint "an interrupted install; nothing uses it. Move it out of administrative/ once the system is healthy (renku-doctor --fix)"
		if [ "$FIX" = yes ]; then
			why=$(tx_reason "$d" "$vol")
			if [ -z "$why" ]; then
				candidate transaction "$d"
			else
				hint "--fix will not offer it: $why"
			fi
		fi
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
		# the Wi-Fi section reports these
		[ "$WIFI" = yes ] && case "$need" in *_wifi_firmwares) true ;; *) false ;; esac && continue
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
for np in "$SYSTEM/non-packaged" "$HOME_CONFIG/non-packaged"; do
	for sub in add-ons/kernel/drivers/bin add-ons/media add-ons/input_server/devices \
		add-ons/input_server/filters add-ons/input_server/methods add-ons/Translators \
		add-ons/accelerants servers lib bin; do
		[ -d "$np/$sub" ] || continue
		for f in "$np/$sub"/*; do
			[ -f "$f" ] || continue
			pkgd="$SYSTEM/$sub/${f##*/}"
			[ -e "$pkgd" ] || continue
			if kept "$f"; then
				info "non-packaged file overrides $pkgd, kept on purpose (listed in $KEEP): $f"
			elif [ "$pkgd" -nt "$f" ]; then
				warn "older non-packaged file shadows a newer packaged one: $f"
				hint "packaged copy $pkgd is newer; move $f away (renku-doctor --fix) unless it carries a fix the package lacks -- then add its path to $KEEP"
				candidate shadow "$f"
			else
				warn "non-packaged file overrides a packaged one: $f"
				hint "intended for a test? remove it once the fix ships in a package, or add its path to $KEEP"
			fi
		done
	done
done
# Blocked entries ("Package haiku { BlockedEntries { add-ons/media/x } }"):
# each hides a packaged file, usually so that a non-packaged copy is the only
# one loaded -- once that copy is gone, nothing provides the file at all.
if [ -f "$SYSTEM/settings/packages" ]; then
	pkg=; inblk=no; nblk=0
	while IFS= read -r l || [ -n "$l" ]; do
		l=${l#"${l%%[! 	]*}"}; l=${l%"${l##*[! 	]}"}
		case "$l" in
			"Package "*) pkg=${l#Package }; pkg=${pkg%%[ 	{]*} ;;
			BlockedEntries*) inblk=yes ;;
			'}'*) inblk=no ;;
			''|'#'*) ;;
			*)
				[ "$inblk" = yes ] || continue
				e=${l#\"}; e=${e%\"}
				nblk=$((nblk + 1))
				rep=
				for np in "$HOME_CONFIG/non-packaged" "$SYSTEM/non-packaged"; do
					[ -e "$np/$e" ] && { rep="$np/$e"; break; }
				done
				if [ -n "$rep" ]; then
					warn "package ${pkg:-?} entry $e is blocked in $SYSTEM/settings/packages; $rep is used instead"
					hint "a blocklist hides a path, not a version: it also hides a fixed copy the package ships later. Once the package has the fix, remove the entry (as root, then reboot)"
				else
					warn "package ${pkg:-?} entry $e is blocked in $SYSTEM/settings/packages and no non-packaged copy replaces it: nothing provides it now"
					hint "remove the entry from $SYSTEM/settings/packages and reboot to get the packaged one back"
				fi ;;
		esac
	done < "$SYSTEM/settings/packages"
	if [ $nblk -eq 0 ]; then
		info "$SYSTEM/settings/packages exists but blocks no entry"
	fi
fi

# 5. boot loader (BIOS machines boot the haiku_loader package's file)
active_files "$SYSTEM" > "$T/active"
loaders=0
while IFS= read -r f; do
	case "$f" in haiku_loader*) loaders=$((loaders + 1)); lf=$f ;; esac
done < "$T/active"
case $loaders in
	1) ok "boot loader package active: $lf" ;;
	0) if [ -d "$SYSTEM/packages" ]; then
		warn "no haiku_loader package is activated (fine on EFI-only installs)"
	   fi ;;
	*) fail "$loaders haiku_loader packages are activated; keep exactly one" ;;
esac
have_haiku=no
while IFS= read -r f; do case "$f" in haiku-*|haiku_x86-*) have_haiku=yes ;; esac; done < "$T/active"
[ "$have_haiku" = yes ] && ok "system package activated" || fail "no haiku system package in the activated list"

# 5b. packages `pkgman update` never upgrades: the repository's newer version
# comes from another vendor. libsolv does not change a package's vendor on an
# update, so pkgman says "Nothing to do" while e.g. rdepartures_x86 1.0.0-12
# (vendor "rainygirl") sits under 1.1.0-1 (vendor "RENKU") in the repository
# (2026-12-16; older RenkuOS builds said "rainygirl" or "Haiku Project").
# Installing the repository's file itself replaces it.
# The repository caches are read with `package_repo list -v` (no network);
# HaikuPorts' takes seconds on an Atom, so each one's name/version/vendor
# list is kept in $RIDX_DIR until the cache changes. Only installed packages
# a repository has a newer version of are read with `package list -i`, for
# their vendor, kept in $IVCACHE for the next run (60 on the VAIO P; that
# took 8 seconds). Uses bash's ${var//...} (Haiku's sh is bash).
# RENKU_DOCTOR_REPO_FIXTURES names a directory standing in for both (tests):
# files repo-<repository> hold `package_repo list -v` output, files
# info-<package file name> `package list -i` output.
REPOFIX=${RENKU_DOCTOR_REPO_FIXTURES:-}
REPODIR=$SYSTEM/cache/package-repositories
RIDX_DIR=$HOME_CONFIG/cache/renku-doctor/repositories
IVCACHE=$HOME_CONFIG/cache/renku-doctor/installed-vendors
[ -n "$REPOFIX" ] && IVCACHE=
TAB='	'

# Haiku's version order (BPackageVersion): the version by natural order
# (digit runs compared as numbers), a ~pre-release before the release, then
# the revision: vcmp sets VC to -1, 0 or 1, as ncmp (natural order alone)
# sets NC.
ncmp() {	# a b
	na=$1; nb=$2
	while :; do
		if [ -z "$na" ] || [ -z "$nb" ]; then
			if [ -n "$na" ]; then NC=1; elif [ -n "$nb" ]; then NC=-1; else NC=0; fi
			return
		fi
		case "$na" in [0-9]*) ca=${na%%[!0-9]*} ;; *) ca=${na%%[0-9]*} ;; esac
		case "$nb" in [0-9]*) cb=${nb%%[!0-9]*} ;; *) cb=${nb%%[0-9]*} ;; esac
		na=${na#"$ca"}; nb=${nb#"$cb"}
		case "$ca$cb" in
			*[!0-9]*) ;;
			*)	while case "$ca" in 0?*) true ;; *) false ;; esac; do ca=${ca#0}; done
				while case "$cb" in 0?*) true ;; *) false ;; esac; do cb=${cb#0}; done
				if [ ${#ca} -ne ${#cb} ]; then
					[ ${#ca} -lt ${#cb} ] && NC=-1 || NC=1
					return
				fi ;;
		esac
		[ "$ca" = "$cb" ] && continue
		[ "$ca" \< "$cb" ] && NC=-1 || NC=1
		return
	done
}
vcmp() {	# version-revision version-revision; sets VC
	va=$1; vb=$2; ra=0; rb=0
	case "$va" in *-*) ra=${va##*-}; va=${va%-*} ;; esac
	case "$vb" in *-*) rb=${vb##*-}; vb=${vb%-*} ;; esac
	pa=; pb=
	case "$va" in *~*) pa=${va#*~}; va=${va%%~*} ;; esac
	case "$vb" in *~*) pb=${vb#*~}; vb=${vb%%~*} ;; esac
	ncmp "$va" "$vb"; VC=$NC
	[ $VC -ne 0 ] && return
	if [ -n "$pa" ] && [ -z "$pb" ]; then VC=-1; return; fi
	if [ -z "$pa" ] && [ -n "$pb" ]; then VC=1; return; fi
	ncmp "$pa" "$pb"; VC=$NC
	[ $VC -ne 0 ] && return
	ncmp "$ra" "$rb"; VC=$NC
}

# " name<TAB>version<TAB>arch<TAB>vendor<TAB>repository" for each package in
# a repository's name/version/architecture/vendor lines (stdin); a record
# starts at its name line.
repo_index() {	# repository
	if command -v awk > /dev/null 2>&1; then	# the same, faster
		awk -v repo="$1" 'function out() {
				if (n != "" && v != "") printf " %s\t%s\t%s\t%s\t%s\n", n, v, a, d, repo
			}
			/^\tname: / { out(); n = substr($0, 8); v = a = d = ""; next }
			/^\tversion: / { if (v == "") v = substr($0, 11); next }
			/^\tarchitecture: / { if (a == "") a = substr($0, 16); next }
			/^\tvendor: / { if (d == "") d = substr($0, 10); next }
			END { out() }'
		return
	fi
	rn=; rv=; ra=; rvd=
	while IFS= read -r l; do
		case "$l" in
			"${TAB}name: "*)
				[ -n "$rn" ] && [ -n "$rv" ] && printf ' %s\t%s\t%s\t%s\t%s\n' "$rn" "$rv" "$ra" "$rvd" "$1"
				rn=${l#*: }; rv=; ra=; rvd= ;;
			"${TAB}version: "*) [ -z "$rv" ] && rv=${l#*: } ;;
			"${TAB}architecture: "*) [ -z "$ra" ] && ra=${l#*: } ;;
			"${TAB}vendor: "*) [ -z "$rvd" ] && rvd=${l#*: } ;;
		esac
	done
	[ -n "$rn" ] && [ -n "$rv" ] && printf ' %s\t%s\t%s\t%s\t%s\n' "$rn" "$rv" "$ra" "$rvd" "$1"
}
# the lines of `package_repo list -v` kept (in this order in each record)
RIDX_PAT="^${TAB}(name|vendor|architecture|version): "

# Name, version and vendor of an installed package file: PI_NAME, PI_VER,
# PI_VENDOR. Fails when it does not parse.
pkg_ident() {	# path
	if [ -n "$REPOFIX" ]; then
		[ -f "$REPOFIX/info-${1##*/}" ] || return 1
		while IFS= read -r l || [ -n "$l" ]; do printf '%s\n' "$l"; done < "$REPOFIX/info-${1##*/}"
	else
		package list -i "$1" 2>/dev/null || return 1
	fi > "$T/ident"
	PI_NAME=; PI_VER=; PI_VENDOR=
	while IFS= read -r l; do
		l=${l#"${l%%[! 	]*}"}
		case "$l" in
			"name: "*) [ -z "$PI_NAME" ] && PI_NAME=${l#name: } ;;
			"version: "*) [ -z "$PI_VER" ] && PI_VER=${l#version: } ;;
			"vendor: "*) [ -z "$PI_VENDOR" ] && PI_VENDOR=${l#vendor: } ;;
		esac
	done < "$T/ident"
	[ -n "$PI_NAME" ] && [ -n "$PI_VER" ]
}

if ! command -v grep > /dev/null 2>&1; then
	echo "SKIP  packages held back by a vendor change (needs grep)"
elif [ -z "$REPOFIX" ] && ! command -v package_repo > /dev/null 2>&1; then
	:	# not Haiku
else
	# installed packages, by their file names (name-version-revision-arch.hpkg):
	# IV_<key> the version and IP_<key> the path of each (key: the name with
	# "_" for characters other than letters, digits and "_"), $T/iname the
	# repositories' name line of each, $T/isame a repository entry of the
	# installed version
	exec 4> "$T/iname" 5> "$T/isame"
	for vol in $VOLUMES; do
		[ -d "$vol/packages" ] || continue
		active_files "$vol" > "$T/active"
		while IFS= read -r f; do
			[ -f "$vol/packages/$f" ] || continue
			b=${f%.hpkg}
			case "$b" in
				*-*-*-*) r=${b%-*}; rev=${r##*-}; r=${r%-*}; v=${r##*-}; n=${r%-*}
					case "$n" in *-*) n= ;; esac
					v="$v-$rev" ;;
				*) n= ;;
			esac
			if [ -z "$n" ]; then	# an unusual file name: ask the file
				pkg_ident "$vol/packages/$f" || continue
				n=$PI_NAME; v=$PI_VER
			fi
			k=${n//[!A-Za-z0-9_]/_}
			eval "IV_$k=\$v; IP_$k=\$vol/packages/\$f"
			printf '\tname: %s\n' "$n" >&4
			printf ' %s\t%s\t\n' "$n" "$v" >&5
		done < "$T/active"
	done
	exec 4>&- 5>&-
	# Each repository's records of installed names: its name, vendor,
	# architecture and version lines are kept (the cache), then grep picks
	# each installed name's line and the three after it.
	: > "$T/ridx"; nrepo=0
	if [ -n "$REPOFIX" ]; then
		for r in "$REPOFIX"/repo-*; do
			[ -f "$r" ] || continue
			nrepo=$((nrepo + 1))
			grep -a -E "$RIDX_PAT" "$r" | grep -a -x -F -A 3 -f "$T/iname" \
				| repo_index "${r##*/repo-}" >> "$T/ridx"
		done
	else
		mkdir -p "$RIDX_DIR" 2>/dev/null || { RIDX_DIR=$T/ridxc; IVCACHE=; }
		mkdir -p "$RIDX_DIR"
		for r in "$REPODIR"/*; do
			[ -f "$r" ] || continue
			nrepo=$((nrepo + 1))
			c="$RIDX_DIR/${r##*/}"
			if [ ! -f "$c" ] || [ "$r" -nt "$c" ]; then
				package_repo list -v "$r" 2>/dev/null | grep -a -E "$RIDX_PAT" > "$c.new"
				if [ -s "$c.new" ]; then mv -f "$c.new" "$c"; else rm -f "$c.new"; fi
			fi
			[ -f "$c" ] && grep -a -x -F -A 3 -f "$T/iname" "$c" \
				| repo_index "${r##*/}" >> "$T/ridx"
		done
	fi
	# repository entries of installed names in another version than installed,
	# the newer ones kept per name: NW_<key> "version<TAB>arch<TAB>vendor<TAB>
	# repository" lines (a pass over a file per name took seconds on an Atom)
	grep -v -F -f "$T/isame" "$T/ridx" > "$T/rhits"
	CANDS=
	while IFS="$TAB" read -r hn hv ha hvd hr; do
		hn=${hn# }; k=${hn//[!A-Za-z0-9_]/_}
		eval "iv=\${IV_$k-}"
		[ -n "$iv" ] || continue
		vcmp "$hv" "$iv"
		[ $VC -gt 0 ] || continue
		eval "nw=\${NW_$k-}"
		[ -n "$nw" ] || CANDS="$CANDS $hn"
		eval "NW_$k=\$nw\$hv\$TAB\$ha\$TAB\$hvd\$TAB\$hr\$NL"
	done < "$T/rhits"
	# The vendor of each of those installed files: from $IVCACHE ("name<TAB>
	# path<TAB>version<TAB>vendor", rewritten with this run's), else read.
	if [ -n "$IVCACHE" ] && [ -f "$IVCACHE" ]; then
		while IFS="$TAB" read -r n ip iv ivd; do
			k=${n//[!A-Za-z0-9_]/_}
			eval "p=\${IP_$k-}"
			[ -n "$p" ] && [ "$p" = "$ip" ] && eval "IVD_$k=\$ivd; IVV_$k=\$iv; IVK_$k=yes"
		done < "$IVCACHE"
	fi
	stuck=0; : > "$T/ivc"
	for n in $CANDS; do
		k=${n//[!A-Za-z0-9_]/_}
		eval "p=\$IP_$k; iv=\$IV_$k; nw=\$NW_$k; known=\${IVK_$k-}"
		if [ "$known" = yes ]; then
			eval "PI_VENDOR=\$IVD_$k; PI_VER=\$IVV_$k"
		else
			pkg_ident "$p" || continue
		fi
		printf '%s\t%s\t%s\t%s\n' "$n" "$p" "$PI_VER" "$PI_VENDOR" >> "$T/ivc"
		same=no; best=
		while IFS="$TAB" read -r hv ha hvd hr; do
			[ -n "$hv" ] || continue
			if [ "$PI_VER" != "$iv" ]; then	# newer than the file name said
				vcmp "$hv" "$PI_VER"
				[ $VC -gt 0 ] || continue
			fi
			[ "$hvd" = "$PI_VENDOR" ] && { same=yes; break; }
			if [ -z "$best" ]; then
				best=$hv; bha=$ha; bvd=$hvd; brepo=$hr
			else
				vcmp "$hv" "$best"
				[ $VC -gt 0 ] && { best=$hv; bha=$ha; bvd=$hvd; brepo=$hr; }
			fi
		done <<EOF
$nw
EOF
		# a newer version from its own vendor: a plain update, pkgman does it
		[ "$same" = yes ] && continue
		[ -n "$best" ] || continue
		stuck=$((stuck + 1))
		warn "pkgman update never upgrades $n $PI_VER (vendor \"$PI_VENDOR\"): $brepo has $best from vendor \"$bvd\", and updates do not change vendors"
		hint "update it in R AppMarket if it lists it (its Update button installs the repository's signed file), or download $n-$best-${bha:-any}.hpkg from $brepo and run: pkgman install <that file>"
	done
	[ -n "$IVCACHE" ] && cp "$T/ivc" "$IVCACHE" 2>/dev/null
	[ $stuck -eq 0 ] && ok "no installed package is held back by a vendor change ($nrepo repositories)"
fi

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
syslog_lines
if [ -r "$SYSLOG_DIR/syslog" ]; then
	verdict=
	while IFS= read -r l; do
		case "$l" in
			*"smp: using ACPI"*|*"Welcome to syslog"*) verdict= ;;
			*'InitialVerify(): volume at "/boot/system" is consistent'*) verdict=consistent ;;
			*'InitialVerify(): volume at "/boot/system" has problems'*) verdict=problems ;;
		esac
	done < "$T/syslog"
	case "$verdict" in
		consistent) ok "package_daemon found /boot/system consistent at this boot" ;;
		problems) fail "package_daemon found problems in /boot/system at this boot"
			hint "if a \"package problems\" window is open, answer Cancel; see the unmet requirements above" ;;
		*) echo "INFO  no package_daemon verdict for this boot in the syslog" ;;
	esac
fi

# 7b. crashed teams, Debugger, crash reports
# debug_server keeps a crashed team alive, its threads stopped, until its
# alert is answered, with a "team <id> handler" thread for each; a Debugger
# window left open holds its team the same way. Neither goes away by itself,
# and the alert can sit behind a full-screen app. ps tells no start time, so
# the first sighting of each is remembered in $DBG_SEEN (forgotten once the
# team is gone or the machine rebooted).
DBG_SEEN=$HOME_CONFIG/settings/renku-doctor/debugger-seen
DBG_MIN=${RENKU_DOCTOR_DEBUGGER_MINUTES:-10}
CRASHDIR=$HOME_CONFIG/settings/renku-doctor/crash-reports
# ps, or its stand-in file under RENKU_DOCTOR_PS_FIXTURES (ps, ps-debug_server)
ps_out() {	# fixture-name [ps args]
	nm=$1; shift
	if [ -n "${RENKU_DOCTOR_PS_FIXTURES:-}" ]; then
		[ -f "$RENKU_DOCTOR_PS_FIXTURES/$nm" ] || return 1
		while IFS= read -r l || [ -n "$l" ]; do printf '%s\n' "$l"; done < "$RENKU_DOCTOR_PS_FIXTURES/$nm"
	else
		ps "$@" 2>/dev/null
	fi
}
# "<path, may have blanks>   <id> <threads> <gid> <uid>" -> PT_NAME, PT_ID
parse_team() {
	l=$1; l=${l%"${l##*[! ]}"}
	for _ in 1 2 3; do l=${l%[ ]*}; l=${l%"${l##*[! ]}"}; done
	PT_ID=${l##*[ ]}; l=${l%[ ]*}; PT_NAME=${l%"${l##*[! ]}"}
	case "$PT_ID" in ''|*[!0-9]*) return 1 ;; esac
	return 0
}
# seconds since boot from uptime ("up 2 days,  3:04," "up 0:13," "up 5 min,")
uptime_s() {
	if [ -n "${RENKU_DOCTOR_UPTIME:-}" ]; then u=$RENKU_DOCTOR_UPTIME
	else u=$(uptime 2>/dev/null) || return 1; fi
	u=${u#*up }; u=${u%%user*}; u=${u%,*}
	us=0; prev=0
	for w in $u; do
		w=${w%,}
		case "$w" in
			day|days) us=$((us + prev * 86400)) ;;
			min|mins) us=$((us + prev * 60)) ;;
			sec|secs) us=$((us + prev)) ;;
			*:*) h=${w%%:*}; m=${w#*:}; m=${m#0}; us=$((us + h * 3600 + ${m:-0} * 60)) ;;
		esac
		case "$w" in *[!0-9]*) ;; *) prev=$w ;; esac
	done
	printf '%s' "$us"
}
now=${RENKU_DOCTOR_NOW:-$(date +%s 2>/dev/null)}
case "$now" in ''|*[!0-9]*) now= ;; esac
boot=
[ -n "$now" ] && up=$(uptime_s) && [ -n "$up" ] && boot=$((now - up - 120))

# kind<TAB>id<TAB>name for each crashed team and each Debugger
: > "$T/dbg"
if ps_out ps > "$T/teams"; then
	while IFS= read -r l; do
		parse_team "$l" || continue
		case "$PT_NAME" in */Debugger|Debugger) printf 'D\t%s\t%s\n' "$PT_ID" "$PT_NAME" >> "$T/dbg" ;; esac
	done < "$T/teams"
	ps_out ps-debug_server -a debug_server > "$T/dsthreads"
	while IFS= read -r l; do
		case "$l" in "team "[0-9]*" handler"*)
			id=${l#team }; id=${id%% *}
			nm=unknown
			while IFS= read -r t; do
				parse_team "$t" && [ "$PT_ID" = "$id" ] && nm=$PT_NAME
			done < "$T/teams"
			printf 'H\t%s\t%s\n' "$id" "$nm" >> "$T/dbg" ;;
		esac
	done < "$T/dsthreads"
	# first sightings: kept for teams still there, from this boot
	: > "$T/seen"
	while IFS='	' read -r k id nm; do
		first=
		if [ -f "$DBG_SEEN" ]; then
			while read -r sk sid sfirst; do
				[ "$sk $sid" = "$k $id" ] || continue
				[ -n "$boot" ] && [ "$sfirst" -lt "$boot" ] 2>/dev/null && continue
				first=$sfirst
			done < "$DBG_SEEN"
		fi
		[ -n "$first" ] || first=$now
		printf '%s %s %s\n' "$k" "$id" "$first" >> "$T/seen"
		age=
		[ -n "$now" ] && [ -n "$first" ] && age=$(((now - first) / 60))
		if [ -z "$age" ] || [ "$first" = "$now" ]; then
			since="first seen now; run renku-doctor again later to tell whether it is stuck"
		else
			since="seen for at least $age min"
		fi
		case "$k" in
			H)
				if [ -n "$age" ] && [ "$first" != "$now" ] && [ "$age" -ge "$DBG_MIN" ]; then
					warn "team $id ($nm) crashed and is held by debug_server, waiting for an answer ($since)"
				else
					info "team $id ($nm) crashed and is held by debug_server, waiting for an answer ($since)"
				fi
				hint "its alert may be behind a full-screen app: answer it there (Save report / Terminate). To end it from Terminal: kill $id -- renku-doctor never does this itself" ;;
			D)
				if [ -n "$age" ] && [ "$first" != "$now" ] && [ "$age" -ge "$DBG_MIN" ]; then
					warn "Debugger (team $id) has been running for $age min or more: stuck, or a window nobody uses?"
					hint "if nobody is debugging with it: kill $id (and kill -9 $id if it stays) -- renku-doctor never does this itself"
					[ "$FIX" = yes ] && printf 'debugger\t%s\n' "$id" >> "$T/fixnote"
				else
					info "Debugger runs (team $id; $since)"
				fi ;;
		esac
	done < "$T/dbg"
	if [ -s "$T/seen" ] || [ -f "$DBG_SEEN" ]; then
		mkdir -p "${DBG_SEEN%/*}" 2>/dev/null && cp "$T/seen" "$DBG_SEEN" 2>/dev/null
	fi
	[ -s "$T/dbg" ] || ok "no crashed team waiting in debug_server, no Debugger running"
fi

# crash reports debug_server and Debugger save on the Desktop
nrep=0; replist=
for f in "$HOME_DIR"/Desktop/*.report; do
	[ -f "$f" ] || continue
	kept "$f" && continue
	nrep=$((nrep + 1))
	[ $nrep -le 5 ] && replist="$replist ${f##*/};"
	candidate report "$f"
done
if [ $nrep -gt 0 ]; then
	[ $nrep -gt 5 ] && replist="$replist ..."
	if [ $nrep -ge 3 ]; then
		warn "$nrep crash reports on the Desktop:${replist%;}"
	else
		info "$nrep crash report(s) on the Desktop:${replist%;}"
	fi
	hint "read what crashed, then renku-doctor --fix moves them (not deletes) to $CRASHDIR/<date>/"
fi

# 7c. load average and clock
# Number of CPUs, from sysinfo's "2 Intel Atom(TM) Z520, revision ..." line.
ncpu=${RENKU_DOCTOR_CPUS:-}
if [ -z "$ncpu" ] && command -v sysinfo > /dev/null 2>&1; then
	sysinfo -cpu 2>/dev/null > "$T/cpu"
	while read -r k _; do
		case "$k" in ''|*[!0-9]*) ;; *) ncpu=$k ;; esac
		break
	done < "$T/cpu"
fi
case "$ncpu" in ''|*[!0-9]*|0) ncpu=1 ;; esac
# uptime's "load average: 0.77, 0.59, 0.37". A kernel whose scheduler counts
# a thread out twice on a single-core machine wraps its unsigned count below
# zero: the averages then read in the millions. Real load stays far below
# 64 per CPU even under a parallel build.
if [ -n "${RENKU_DOCTOR_UPTIME:-}" ]; then ut=$RENKU_DOCTOR_UPTIME
else ut=$(uptime 2>/dev/null) || ut=; fi
case "$ut" in
	*"load average"*)
		la=${ut#*load average*: }; la=${la%%"$NL"*}
		limit=$((ncpu * 64)); [ $limit -lt 256 ] && limit=256
		huge=no; shown=
		for v in $la; do
			v=${v%,}; whole=${v%%.*}
			case "$whole" in ''|*[!0-9]*) continue ;; esac
			shown="$shown $v"
			# more digits than the shell's arithmetic may take: huge anyway
			if [ ${#whole} -gt 9 ] || [ "$whole" -gt "$limit" ]; then huge=yes; fi
		done
		if [ "$huge" = yes ]; then
			warn "load average$shown on $ncpu CPU(s): impossible, the kernel's load average wrapped around"
			hint "a known kernel bug (the scheduler's thread count goes below zero, mostly on single-core machines; its idle-CPU count is off too): update the system packages (SoftwareUpdater, or pkgman update) to a build with the fix"
		elif [ -n "$shown" ]; then
			ok "load average$shown ($ncpu CPU(s))"
		fi ;;
esac

# The clock user programs read (system_time(): date, sleep, timeouts),
# against work it cannot speed up: 500 rounds of a shell loop and starting
# `date` take a millisecond or more on any machine (0.2 s on an Atom), so a clock that barely moves meanwhile
# runs far too slow (an x86 TSC below 1 GHz once ran system_time_nsecs 65536
# times too slow). Only then is `sleep` safe to time: without --quick,
# `sleep 2` must take about 2 seconds of the same clock.
clk_us() {	# microseconds from date +%s%N; fails without %N
	if [ -n "${RENKU_DOCTOR_CLOCK_FIXTURES:-}" ]; then
		cf=$RENKU_DOCTOR_CLOCK_FIXTURES; c=; rest=
		[ -f "$cf" ] || return 1
		{ read -r c; while IFS= read -r l; do rest="$rest$l$NL"; done; } < "$cf"
		printf '%s' "$rest" > "$cf"
	else
		c=$(date +%s%N 2>/dev/null)
	fi
	case "$c" in ''|*[!0-9]*) return 1 ;; esac
	[ ${#c} -gt 12 ] || return 1
	printf '%s' "${c%???}"
}
if c0=$(clk_us); then
	i=0
	while [ $i -lt 500 ]; do i=$((i + 1)); done
	c1=$(clk_us) || c1=$c0
	work=$((c1 - c0))
	if [ $work -lt 100 ]; then
		warn "the system clock moved ${work} us while this script ran 500 rounds of a loop and started date (a millisecond or more on any machine): it runs far too slow"
		hint "timeouts, animations and sleep stretch by the same factor; a kernel/libroot that converts the CPU's time stamp counter wrongly does this (on x86 below 1 GHz). Update the system packages; sysinfo -cpu shows the frequency the kernel measured"
	elif [ "$QUICK" = yes ]; then
		ok "the system clock advances (500 loop rounds: $((work / 1000)) ms; sleep not timed: --quick)"
	else
		s0=$(clk_us); sleep 2; s1=$(clk_us) || s1=$s0
		slept=$((s1 - s0))
		ms=$((slept / 1000))
		if [ $slept -lt 1500000 ]; then
			warn "sleep 2 took ${ms} ms by the system clock: timers run ahead of the clock"
			hint "the kernel's timers and system_time() disagree; update the system packages"
		elif [ $slept -gt 10000000 ]; then
			warn "sleep 2 took ${ms} ms by the system clock: timers run behind the clock (or the machine is very busy)"
			hint "run renku-doctor again when the machine is idle; if it stays, the kernel's timers and system_time() disagree"
		else
			ok "the system clock advances (500 loop rounds: $((work / 1000)) ms; sleep 2: $ms ms)"
		fi
	fi
fi

# 7d. USB devices no driver takes
# listusb -v names every device and its interfaces' classes, but not which
# driver (if any) took it: that is worked out here. A device is taken when
#   - one of its interfaces has a class a driver here serves: HID (usb_hid),
#     mass storage (usb_disk), audio/MIDI (usb_audio, usb_midi), CDC serial
#     (usb_serial), Bluetooth (h2generic), RNDIS (usb_rndis), printers (the
#     print server's "USB Port" transport);
#   - or a USB driver here names its vendor:product (vendor drivers such as
#     asix88xxx list them; looked up with grep in the driver files).
# Video (UVC webcams) is taken by usb_webcam.media_addon only when the media
# server opens the camera: INFO. Devices an app drives itself through usb_raw
# (054c:0279, the One-Seg tuner R One-Seg uses): INFO. Hubs are skipped. "usb:<vid>:<pid>" lines in
# the keep list mark a device as known to be unused: INFO.
# RENKU_DOCTOR_USB_FIXTURES names a directory whose file listusb-v holds the
# output of `listusb -v` (tests).
USBFIX=${RENKU_DOCTOR_USB_FIXTURES:-}
usb_out() {
	if [ -n "$USBFIX" ]; then
		[ -f "$USBFIX/listusb-v" ] || return 1
		while IFS= read -r l || [ -n "$l" ]; do printf '%s\n' "$l"; done < "$USBFIX/listusb-v"
	else
		command -v listusb > /dev/null 2>&1 || return 1
		listusb -v 2>/dev/null
	fi
}
# the first of these that exists: a driver or add-on, packaged or not
have_addon() {	# path under add-ons/
	for b in "$SYSTEM" "$SYSTEM/non-packaged" "$HOME_CONFIG/non-packaged"; do
		[ -e "$b/add-ons/$1" ] && return 0
	done
	return 1
}
# USB drivers (files naming the USB bus manager), once, for the id lookup
USBDRV=; USBDRV_DONE=no; GREP_P=no
usb_drivers() {
	[ "$USBDRV_DONE" = yes ] && return
	USBDRV_DONE=yes
	command -v grep > /dev/null 2>&1 || return
	printf 'ab\n' | LC_ALL=C grep -q -a -P '\x61\x62' 2>/dev/null && GREP_P=yes
	: > "$T/usbdrv"
	for b in "$SYSTEM" "$SYSTEM/non-packaged" "$HOME_CONFIG/non-packaged"; do
		for f in "$b"/add-ons/kernel/drivers/bin/*; do
			[ -f "$f" ] || continue
			LC_ALL=C grep -q -a "bus_managers/usb" "$f" 2>/dev/null && printf '%s\n' "$f" >> "$T/usbdrv"
		done
	done
}
# Prints the name of a USB driver whose file holds vid then pid as two
# little-endian 16-bit words (how driver tables keep them); fails when none
# does or the lookup cannot be made (then $USBLOOKUP is "no").
usb_id_driver() {	# vid pid, 4 hex digits each
	usb_drivers
	USBLOOKUP=no
	if [ "$GREP_P" != yes ]; then USBWHY="no grep -P here"; return 1; fi
	if [ ! -s "$T/usbdrv" ]; then USBWHY="no USB driver found in add-ons/kernel/drivers/bin"; return 1; fi
	pat="\\x${1#??}\\x${1%??}\\x${2#??}\\x${2%??}"
	# grep reads lines: an id with a newline byte cannot be found
	case "$pat" in *'\x0a'*) USBWHY="its id holds a newline byte"; return 1 ;; esac
	USBLOOKUP=yes
	while IFS= read -r f; do
		if LC_ALL=C grep -q -a -P "$pat" "$f" 2>/dev/null; then printf '%s' "${f##*/}"; return 0; fi
	done < "$T/usbdrv"
	return 1
}
# One interface's class/subclass/protocol (two hex digits each, lower case):
# sets UK to ok (a driver here serves it), video, missing (a class RenkuOS
# serves but the driver is not installed), other or neutral (part of a
# device that another interface defines: CDC data, DFU, diagnostics), and
# UH to the driver's name.
usb_class() {	# cc ss pp
	UH=; UK=other
	case "$1" in
		03) UH=usb_hid; have_addon kernel/drivers/bin/usb_hid && UK=ok || UK=missing ;;
		08) UH=usb_disk; have_addon kernel/drivers/disk/usb_disk && UK=ok || UK=missing ;;
		01) case "$2" in 03) UH=usb_midi ;; *) UH=usb_audio ;; esac
			have_addon "kernel/drivers/bin/$UH" && UK=ok || UK=missing ;;
		02) case "$2" in 02) UH=usb_serial; have_addon kernel/drivers/bin/usb_serial && UK=ok || UK=missing ;; esac ;;
		07) UH='the "USB Port" print transport'; have_addon "Print/transport/USB Port" && UK=ok || UK=missing ;;
		0e) UH=usb_webcam.media_addon; have_addon media/usb_webcam.media_addon && UK=video || UK=missing ;;
		e0) case "$2/$3" in
				01/01) UH=h2generic; have_addon kernel/drivers/bin/h2generic && UK=ok || UK=missing ;;
				01/03) UH=usb_rndis; have_addon kernel/drivers/bin/usb_rndis && UK=ok || UK=missing ;;
			esac ;;
		ef) case "$2/$3" in
				04/01) UH=usb_rndis; have_addon kernel/drivers/bin/usb_rndis && UK=ok || UK=missing ;;
				*) UK=neutral ;;
			esac ;;
		0a|fe|dc) UK=neutral ;;
	esac
}
# hex digits after "0x" (listusb prints them in lower case), as many as $2
# (default 2)
hexf() {	# text width
	h=${1#*0x}; h=${h%%[!0-9a-f]*}
	w=${2:-2}
	while [ ${#h} -lt "$w" ]; do h=0$h; done
	printf '%s' "$h"
}
if usb_out > "$T/usb"; then
	# One line per device in $T/usbdev:
	#   path<TAB>vid<TAB>pid<TAB>device class<TAB>names<TAB>cc/ss/pp ...
	: > "$T/usbdev"
	udev=
	usb_flush() {
		[ -n "$udev" ] && printf '%s\t%s\t%s\t%s\t%s\t%s\n' "$udev" "$uvid" "$upid" "$ucls" "$unames" "$uifs" >> "$T/usbdev"
		udev=
	}
	ustate=; mfr=; prod=; vname=
	while IFS= read -r l; do
		t=${l#"${l%%[! ]*}"}
		case "$t" in
			"[Device "*)
				usb_flush
				udev=${t#\[Device }; udev=${udev%]}
				uvid=; upid=; ucls=; unames=; uifs=; ustate=dev; mfr=; prod=; vname= ;;
			"[Interface "*) ustate=if ;;
			"[Configuration "*|"[Alternate "*|"[Endpoint "*|"[Descriptor "*) [ "$ustate" = if ] || ustate=skip ;;
			"Class ."*)
				case "$ustate" in
					dev) ucls=$(hexf "$t") ;;
					if) ic=$(hexf "$t"); ustate=ifsub ;;
				esac ;;
			"Subclass ."*) [ "$ustate" = ifsub ] && { is=$(hexf "$t"); ustate=ifproto; } ;;
			"Protocol ."*) [ "$ustate" = ifproto ] && { uifs="$uifs $ic/$is/$(hexf "$t")"; ustate=skip; } ;;
			"Vendor ID ."*)
				uvid=$(hexf "$t" 4)
				case "$t" in *"("*")"*) vname=${t#*\(}; vname=${vname%)} ;; esac ;;
			"Product ID ."*) upid=$(hexf "$t" 4) ;;
			"Manufacturer String ."*) mfr=${t#*\"}; mfr=${mfr%\"} ;;
			"Product String ."*)
				prod=${t#*\"}; prod=${prod%\"}
				[ -n "$mfr" ] || mfr=$vname
				unames="$mfr${prod:+ $prod}" ;;
		esac
	done < "$T/usb"
	usb_flush
	nusb=0; nquiet=0
	while IFS='	' read -r path vid pid cls names ifs; do
		[ "$cls" = 09 ] && continue	# hubs, the root hubs too
		case "$path" in */hub) continue ;; esac
		nusb=$((nusb + 1))
		[ -n "$ifs" ] || ifs=" $cls/00/00"
		taken=; video=; need=; other=no
		for x in $ifs; do
			a=${x%%/*}; c=${x#*/}; b=${c%%/*}; c=${c#*/}
			usb_class "$a" "$b" "$c"
			case "$UK" in
				ok) taken=$UH ;;
				video) video=$UH ;;
				missing) case ", $need, " in *", $UH, "*) ;; *) need="$need${need:+, }$UH" ;; esac ;;
				other) other=yes ;;
			esac
		done
		[ -n "$taken" ] && continue
		id="$vid:$pid"; what="USB device $id${names:+ \"$names\"} ($path)"
		if usb_id_driver "$vid" "$pid" > "$T/drv"; then
			continue	# a vendor driver names it
		fi
		nquiet=$((nquiet + 1))
		# Devices an app drives itself through usb_raw, with no driver.
		rawapp=
		case "$id" in
			054c:0279) rawapp="R One-Seg (the VAIO P's One-Seg TV tuner, Sony CXD9192)" ;;
		esac
		if [ -n "$rawapp" ]; then
			info "$what: no driver takes it; $rawapp uses it directly through usb_raw"
		elif [ -n "$video" ]; then
			info "$what: a video device; $video takes it when the media server opens the camera (Cortex, CodyCam)"
		elif kept "usb:$id"; then
			info "$what: no driver takes it, known to be unused (usb:$id listed in $KEEP)"
		elif [ -n "$need" ]; then
			warn "$what: no driver takes it: $need is not installed"
			hint "install the package that has $need, or check the syslog for its driver failing to load"
		elif [ "$USBLOOKUP" = no ]; then
			info "$what: no class driver takes it, and its vendor:product could not be looked up ($USBWHY)"
		else
			warn "$what: no driver takes it (class ${ifs# })"
			hint "RenkuOS has no driver for it: it stays unused. If that is fine, add the line usb:$id to $KEEP"
		fi
	done < "$T/usbdev"
	if [ $nusb -eq 0 ]; then
		info "no USB device besides the hubs"
	elif [ $nquiet -eq 0 ]; then
		ok "$nusb USB device(s), each taken by a driver"
	fi
fi

# 8. Wi-Fi (only on machines with wireless hardware or a wireless interface)
# Adds a count of $2 to the "reason:count" list in $1.
tally() {	# list key
	tl=; found=no
	for e in $1; do
		if [ "${e%%:*}" = "$2" ]; then e="$2:$((${e#*:} + 1))"; found=yes; fi
		tl="$tl$e "
	done
	[ $found = yes ] || tl="$tl$2:1 "
	printf '%s' "$tl"
}
if [ "$WIFI" = yes ]; then
	echo "--- Wi-Fi"
	WLDEVS=
	while IFS='	' read -r d _; do WLDEVS="$WLDEVS $d"; done < "$T/wifi"
	info "network devices:${NETDEVS:- none}"

	# the driver, and which copy of it loads
	if [ -z "$WLDEVS" ]; then
		warn "wireless hardware but no wireless network device: $WLHW"
		hint "no driver took it; check listdev and the syslog for its driver (a non-packaged driver may also have failed to load)"
	fi
	# One pass over this boot's syslog lines: the first "loaded driver
	# .../dev/net/<name>" per name, and the joins (reported further down).
	LOADED=$NL
	att=0; run=0; up=0; ack=0; sd=0; inauth=no; reasons=; prevsd=no; prevn=-1
	while IFS= read -r l; do
		n=${l%%:*}; t=${l#*:}
		case "$t" in
			*"smp: using ACPI"*)
				LOADED=$NL
				att=0; run=0; up=0; ack=0; sd=0; inauth=no; reasons= ;;
			*"Last message repeated "*)
				if [ "$prevsd" = yes ] && [ "$n" = $((prevn + 1)) ]; then
					c=${t#*repeated }; c=${c%% *}
					case "$c" in ''|*[!0-9]*) ;; *) sd=$((sd + c)) ;; esac
				fi ;;
			*notify_scan_done*)
				[ "$inauth" = yes ] && { sd=$((sd + 1)); prevsd=yes; prevn=$n; continue; } ;;
			*"-> AUTH (arg"*) att=$((att + 1)); inauth=yes ;;
			*"AUTH -> "*" (arg"*) inauth=no ;;
			*"ASSOC -> RUN (arg"*) run=$((run + 1)) ;;
			*"station deauth"*"reason: "*)
				r=${t#*reason: }; r=${r%% *}
				reasons=$(tally "$reasons" "$r") ;;
			*"/dev/net/"*": link up"*|*"/dev/net/"*": Received DHCP_ACK"*)
				x=${t#*/dev/net/}; x=/dev/net/${x%%:*}
				case " $WLDEVS " in *" $x "*)
					case "$t" in *"link up"*) up=$((up + 1)) ;; *) ack=$((ack + 1)) ;; esac ;;
				esac ;;
			*"loaded driver "*/dev/net/*)
				p=${t#*loaded driver }; nm=${p##*/}
				case "$LOADED" in *"$NL$nm "*) ;; *) LOADED="$LOADED$nm $p$NL" ;; esac ;;
		esac
		prevsd=no
	done < "$T/syslog"
	seen=" "
	for d in $WLDEVS; do
		drv=${d#/dev/net/}; drv=${drv%%/*}
		case "$seen" in *" $drv "*) continue ;; esac
		seen="$seen$drv "
		from=; r=${LOADED#*"$NL$drv "}
		[ "$r" = "$LOADED" ] || from=${r%%"$NL"*}
		npf=
		for np in "$HOME_CONFIG/non-packaged" "$SYSTEM/non-packaged"; do
			[ -f "$np/add-ons/kernel/drivers/bin/$drv" ] && { npf="$np/add-ons/kernel/drivers/bin/$drv"; break; }
		done
		case "$from" in
			*/non-packaged/*) where="the non-packaged copy" ;;
			'') if [ -n "$npf" ]; then where="probably the non-packaged copy (not in this boot's syslog)"
				else where="the packaged copy"; fi ;;
			*) where="the packaged copy" ;;
		esac
		if [ -n "$npf" ] && kept "$npf"; then
			info "wireless driver $drv ($d): loads $where, kept on purpose (listed in $KEEP): $npf"
		elif [ -n "$npf" ]; then
			if [ -e "$SYSTEM/add-ons/kernel/drivers/bin/$drv" ]; then
				info "wireless driver $drv ($d): loads $where; $npf shadows the packaged one (see above)"
			else
				info "wireless driver $drv ($d): loads $where, $npf (no packaged copy)"
			fi
		else
			ok "wireless driver $drv ($d): loads $where"
		fi
	done

	# firmware packages the haiku package requires
	: > "$T/fw"
	active_files "$SYSTEM" > "$T/active"
	# Picked out in one loop: ${list#*pattern} on the whole active list takes
	# bash a quarter of a second each on an Atom.
	FWACTIVE=; HAIKUPKG=
	while IFS= read -r f; do
		case "$f" in
			*_wifi_firmwares-*) FWACTIVE="$FWACTIVE $f" ;;
			haiku-*) HAIKUPKG="$HAIKUPKG $f" ;;
		esac
	done < "$T/active"
	if [ "$QUICK" = yes ]; then
		for f in $HAIKUPKG; do
			case "$f" in haiku-*)
				read_info "$SYSTEM/packages/$f" || continue
				while read -r k v; do
					[ "$k" = R ] && case "$v" in *_wifi_firmwares) printf '%s\n' "$v" ;; esac
				done < "$T/info" >> "$T/fw" ;;
			esac
		done
	else
		while read -r need who; do
			case "$who" in haiku-*) case "$need" in *_wifi_firmwares) printf '%s\n' "$need" ;; esac ;; esac
		done < "$T/required" > "$T/fw"
	fi
	fwok=
	while IFS= read -r fw; do
		af=
		for f in $FWACTIVE; do case "$f" in "$fw"-*) af=$f ;; esac; done
		if [ -z "$af" ]; then
			fail "Wi-Fi firmware package required by haiku is not activated: $fw"
			cand=
			for p in "$SYSTEM"/packages/"$fw"-*.hpkg "$SYSTEM"/packages/administrative/transaction-*/"$fw"-*.hpkg; do
				[ -e "$p" ] && cand="$cand $p"
			done
			if [ -n "$cand" ]; then
				hint "copies on disk:$cand -- a leftover transaction copy may be cut short (see above); while it is missing package_daemon shows a problem window at each boot: answer Cancel, never \"allow deinstallation\""
			else
				hint "install $fw from the repository (pkgman install $fw); until then package_daemon shows a problem window at each boot: answer Cancel"
			fi
		elif [ ! -f "$SYSTEM/packages/$af" ]; then
			info "Wi-Fi firmware package $af is activated but missing (see above)"	# a FAIL in step 1
		elif [ "$QUICK" = no ]; then
			case "$BROKEN" in
				*" $af "*) info "Wi-Fi firmware package $af does not parse (see above)" ;;
				*) fwok="$fwok $fw" ;;
			esac
		elif package list -i "$SYSTEM/packages/$af" > /dev/null 2> "$T/err"; then
			fwok="$fwok $fw"	# --quick parsed nothing else; these are small
		else
			fail "Wi-Fi firmware package does not parse: $af ($(cat "$T/err"))"
			hint "re-download it; a matching good copy may be in a state_* directory"
		fi
	done < "$T/fw"
	[ -n "$fwok" ] && ok "Wi-Fi firmware packages required by haiku, activated and readable:$fwok"

	# this boot's joins, from the syslog
	if [ -s "$T/syslog" ]; then
		rs=
		for e in $reasons; do rs="$rs, reason ${e%%:*} x${e#*:}"; done
		[ -n "$rs" ] && rs="; deauth${rs#,}"
		summary="$att join attempt(s), $run associated, link up $up time(s), $ack DHCP lease(s)$rs"
		if [ $att -eq 0 ]; then
			info "this boot: no join attempt in the syslog"
		elif [ $run -eq 0 ]; then
			warn "this boot: no join succeeded: $summary"
		elif [ $ack -eq 0 ]; then
			warn "this boot: joined but got no DHCP lease: $summary"
		else
			ok "this boot: $summary"
		fi
		if [ $sd -gt 0 ]; then
			warn "this boot: $sd scan_done line(s) while authenticating"
			hint "net80211 kept scanning during AUTH, so the join times out and deauths (reason 3); the driver lacks the scan-cancel fix -- use a driver build that has it"
		fi
	fi

	# now: network, signal, route, DNS
	while IFS='	' read -r d addr ssid bssid auth; do
		if [ -n "$ssid" ]; then
			sig=
			if net_out scan ifconfig "$d" list > "$T/scan"; then
				while IFS= read -r l; do
					case "$l" in *" $bssid "*)
						r=${l#*" $bssid "}; r=${r#"${r%%[! ]*}"}; sig=${r%% *} ;;
					esac
				done < "$T/scan"
			fi
			ok "$d: on \"$ssid\" ($bssid${auth:+, $auth}${sig:+, signal $sig}), address ${addr:-none}"
			[ -n "$addr" ] || hint "associated but no address: DHCP did not answer"
		else
			info "$d: not on a network now"
		fi
	done < "$T/wifi"
	gw=; gwif=
	if net_out route route list > "$T/route"; then
		while read -r dst mask g flags ifc; do
			case "$dst $mask $flags" in "0.0.0.0 0.0.0.0 "*D*) gw=$g; gwif=$ifc ;; esac
		done < "$T/route"
	fi
	if [ -n "$gw" ]; then
		ok "default route via $gw ($gwif)"
	else
		info "no default route"
	fi
	dns=
	if [ -f "$SYSTEM/settings/network/resolv.conf" ]; then
		while read -r k v _; do [ "$k" = nameserver ] && dns="$dns $v"; done < "$SYSTEM/settings/network/resolv.conf"
	fi
	[ -n "$dns" ] && info "DNS servers:$dns" || info "no DNS server in $SYSTEM/settings/network/resolv.conf"
	if [ "$NET" = yes ] && [ -n "$gw" ] && command -v ping > /dev/null 2>&1; then
		if ping -c 1 -t 2 "$gw" > /dev/null 2>&1; then
			ok "--net: the default gateway $gw answers"
		else
			warn "--net: the default gateway $gw does not answer a ping"
			hint "some routers ignore pings; if pages do not load either, rejoin the network"
		fi
		host=${RENKU_DOCTOR_NET_HOST:-haiku-os.org}
		# ping exits 68 when the name does not resolve; no reply is fine here
		ping -c 1 -t 2 "$host" > "$T/ping" 2>&1; rc=$?
		while IFS= read -r l; do
			case "$l" in *"cannot resolve"*|*"nknown host"*) rc=68 ;; esac
		done < "$T/ping"
		if [ "$rc" = 68 ]; then
			warn "--net: cannot resolve $host"
			hint "DNS does not answer; check the DNS servers above"
		else
			ok "--net: $host resolves (DNS works)"
		fi
	elif [ "$NET" = no ]; then
		echo "SKIP  gateway and DNS reachability (add --net)"
	elif [ -z "$gw" ]; then
		echo "SKIP  --net: no default route to try"
	fi
fi

# 9. repositories (optional)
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
status=0
[ $warns -gt 0 ] && status=1
[ $fails -gt 0 ] && status=2
[ "$FIX" = yes ] || exit $status

# ---------------------------------------------------------------------------
# --fix: move what was offered into a dated backup folder

# The last guard before a move: only these places, never a package file.
movable() {	# kind path
	case "$2" in /*) ;; *) return 1 ;; esac
	case "$2" in */../*|*/./*|*/..|*/.) return 1 ;; esac
	[ -e "$2" ] || [ -L "$2" ] || return 1
	kept "$2" && return 1
	case "$1" in
		shadow)
			case "$2" in
				"$SYSTEM/non-packaged/"*|"$HOME_CONFIG/non-packaged/"*) ;;
				*) return 1 ;;
			esac
			[ -f "$2" ] || return 1
			case "${2##*/}" in *.hpkg) return 1 ;; esac ;;
		report)
			case "$2" in "$HOME_DIR/Desktop/"*.report) ;; *) return 1 ;; esac
			case "${2#"$HOME_DIR/Desktop/"}" in */*) return 1 ;; esac
			[ -f "$2" ] || return 1 ;;
		transaction)
			for v in $VOLUMES; do
				case "$2" in "$v/packages/administrative/transaction-"*)
					rest=${2#"$v/packages/administrative/transaction-"}
					case "$rest" in */*) return 1 ;; esac
					return 0 ;;
				esac
			done
			return 1 ;;
		*) return 1 ;;
	esac
	return 0
}

# Single-quotes a string for the shell, with no sed.
quote() {
	q=; r=$1
	while :; do
		case "$r" in
			*"'"*) q="$q${r%%"'"*}'\''"; r=${r#*"'"} ;;
			*) q="$q$r"; break ;;
		esac
	done
	printf "'%s'" "$q"
}

n=0
while IFS= read -r l; do n=$((n + 1)); done < "$T/fix"
echo
if [ -s "$T/fixnote" ]; then
	while IFS='	' read -r k id; do
		echo "--fix: Debugger (team $id) is left running: it may hold work. To stop it yourself: kill $id"
	done < "$T/fixnote"
fi
if [ $n -eq 0 ]; then
	echo "--fix: nothing to move"
	exit $status
fi
if [ "$YES" = no ] && [ ! -t 0 ]; then
	echo "--fix: $n item(s) could be moved, but there is no terminal to ask on and no --yes: nothing moved"
	hint "run renku-doctor --fix in Terminal, or add --yes to move them all"
	exit $status
fi

stamp=$(date +%Y%m%d-%H%M%S 2>/dev/null) || stamp=
[ -n "$stamp" ] || stamp=backup-$$
BACKUP="$HOME_DIR/renku-doctor-backup/$stamp"
[ -e "$BACKUP" ] && BACKUP="$BACKUP-$$"
day=$(date +%Y-%m-%d 2>/dev/null) || day=
REPORTS="$CRASHDIR/${day:-$stamp}"
echo "--fix: $n item(s) can be moved (not deleted): files to $BACKUP, crash reports to $REPORTS"

# A restore.sh in a folder things are moved into, that moves them back.
ensure_restore() {	# folder
	[ -f "$1/restore.sh" ] && return 0
	mkdir -p "$1" || return 1
	{
		echo '#!/bin/sh'
		echo "# Written by renku-doctor --fix: moves what it moved here back."
		echo '#   sh restore.sh'
		echo 'case "$0" in */*) here=${0%/*} ;; *) here=. ;; esac'
		echo 'r() {'
		echo '	if [ -e "$2" ] || [ -L "$2" ]; then echo "exists, left alone: $2"; return 1; fi'
		echo '	mkdir -p "${2%/*}" && mv "$here/$1" "$2" && echo "restored: $2"'
		echo '}'
	} > "$1/restore.sh"
	chmod 755 "$1/restore.sh" 2>/dev/null
	return 0
}

moved=0; skipped=0; undo=
# the answers come from stdin, so the list is read from another descriptor
exec 3< "$T/fix"
while IFS='	' read -r kind path <&3; do
	if ! movable "$kind" "$path"; then
		echo "      not moved (gone, or outside what --fix may touch): $path"
		skipped=$((skipped + 1)); continue
	fi
	if [ "$kind" = transaction ]; then
		why=
		for v in $VOLUMES; do
			case "$path" in "$v/"*) why=$(tx_reason "$path" "$v") ;; esac
		done
		if [ -n "$why" ]; then
			echo "      not moved now: $path ($why)"
			skipped=$((skipped + 1)); continue
		fi
	fi
	if [ "$YES" = no ]; then
		case "$kind" in
			shadow) printf 'Move the older non-packaged file %s? [y/N] ' "$path" ;;
			report) printf 'Move the crash report %s? [y/N] ' "$path" ;;
			*) printf 'Move the leftover transaction entry %s? [y/N] ' "$path" ;;
		esac
		ans=
		read -r ans || ans=
		case "$ans" in y|Y|yes|YES|Yes) ;; *) skipped=$((skipped + 1)); continue ;; esac
	fi
	if [ "$kind" = report ]; then
		base=$REPORTS; rel=${path##*/}
		[ -e "$base/$rel" ] && rel="$rel.$$"
	else
		base=$BACKUP; rel=${path#/}
	fi
	dest="$base/$rel"
	ensure_restore "$base" || { echo "--fix: cannot create $base"; break; }
	if mkdir -p "${dest%/*}" && mv "$path" "$dest"; then
		printf 'r %s %s\n' "$(quote "$rel")" "$(quote "$path")" >> "$base/restore.sh"
		echo "      moved: $path"
		moved=$((moved + 1))
		case " $undo " in *" $base/restore.sh "*) ;; *) undo="$undo $base/restore.sh" ;; esac
	else
		echo "      could not move: $path"
		skipped=$((skipped + 1))
	fi
done
exec 3<&-

if [ $moved -gt 0 ]; then
	echo "--fix: moved $moved, left $skipped; to undo:"
	for u in $undo; do echo "      sh $u"; done
else
	echo "--fix: nothing moved"
fi
exit $status
