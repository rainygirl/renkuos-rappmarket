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
#             Asks y/N for each one; nothing else is ever moved.
#   --yes     with --fix: move every one without asking. Without a terminal
#             and without --yes, --fix moves nothing.
#
# Without --fix it changes nothing. Each finding is printed as OK, WARN or
# FAIL, with what to do about it. Exit status (of the checks, before any
# move): 0 all OK, 1 warnings only, 2 any FAIL.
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
#   - Wi-Fi, on machines that have it: the wireless driver and which copy
#     of it loads, the *_wifi_firmwares packages the haiku package requires
#     (one left unactivated on 2026-12-15 raised the problem window), this
#     boot's joins from the syslog -- a driver whose net80211 keeps scanning
#     while it authenticates logs scan_done lines between the attempt and the
#     deauth, and its joins fail -- and the current network, route and DNS.
#
# Only the shell and Haiku's `package`/`listimage`/`df` are required (--fix
# also uses mkdir, mv, date and ps; the Wi-Fi part ifconfig, route and
# listdev, and grep when there is one); minimal images have no sed, awk or
# curl.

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
if [ -f "$SYSTEM/settings/packages" ]; then
	warn "package entries are blocked in $SYSTEM/settings/packages"
	hint "a blocklist hides a path, not a version: it also hides a fixed copy shipped later"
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
echo "--fix: $n item(s) can be moved (not deleted) to $BACKUP"

moved=0; skipped=0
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
			*) printf 'Move the leftover transaction entry %s? [y/N] ' "$path" ;;
		esac
		ans=
		read -r ans || ans=
		case "$ans" in y|Y|yes|YES|Yes) ;; *) skipped=$((skipped + 1)); continue ;; esac
	fi
	dest="$BACKUP$path"
	if [ ! -d "$BACKUP" ]; then
		mkdir -p "$BACKUP" || { echo "--fix: cannot create $BACKUP"; break; }
		{
			echo '#!/bin/sh'
			echo "# Written by renku-doctor --fix: moves what it moved here back."
			echo '#   sh restore.sh'
			echo 'case "$0" in */*) here=${0%/*} ;; *) here=. ;; esac'
			echo 'r() {'
			echo '	if [ -e "$2" ] || [ -L "$2" ]; then echo "exists, left alone: $2"; return 1; fi'
			echo '	mkdir -p "${2%/*}" && mv "$here/$1" "$2" && echo "restored: $2"'
			echo '}'
		} > "$BACKUP/restore.sh"
		chmod 755 "$BACKUP/restore.sh" 2>/dev/null
	fi
	if mkdir -p "${dest%/*}" && mv "$path" "$dest"; then
		printf 'r %s %s\n' "$(quote "${path#/}")" "$(quote "$path")" >> "$BACKUP/restore.sh"
		echo "      moved: $path"
		moved=$((moved + 1))
	else
		echo "      could not move: $path"
		skipped=$((skipped + 1))
	fi
done
exec 3<&-

if [ $moved -gt 0 ]; then
	echo "--fix: moved $moved, left $skipped; to undo: sh $BACKUP/restore.sh"
else
	echo "--fix: nothing moved"
fi
exit $status
