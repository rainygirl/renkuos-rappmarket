#!/bin/sh
# renku-doctor-boot -- the once-per-login package health check.
#
# Started by the launch_daemon at each login (data/user_launch/renku-doctor,
# installed with R AppMarket). It waits a minute so it does not slow the
# desktop's start, runs `renku-doctor --quick` at the lowest priority, keeps
# the report in ~/config/settings/renku-doctor/last.txt and, only when the
# report has a FAIL, shows a notification; clicking it opens Terminal running
# the full renku-doctor.
#
# To turn it off: echo off > ~/config/settings/renku-doctor/boot_check
#
#   RENKU_DOCTOR_BOOT_DELAY   seconds to wait first (default 60)

PATH=$PATH:/bin:/boot/system/bin
SETTINGS=${RENKU_DOCTOR_HOME:-/boot/home}/config/settings/renku-doctor

if [ -f "$SETTINGS/boot_check" ]; then
	v=
	read -r v < "$SETTINGS/boot_check"
	case "$v" in off|OFF|Off|no|0) exit 0 ;; esac
fi

case "$0" in */*) here=${0%/*} ;; *) here=. ;; esac
doctor="$here/../../bin/renku-doctor"	# data/rappmarket -> bin
[ -f "$doctor" ] || doctor=$(command -v renku-doctor) || exit 0

sleep "${RENKU_DOCTOR_BOOT_DELAY:-60}"

mkdir -p "$SETTINGS" || exit 0
{
	echo "# renku-doctor --quick, run at login on $(date 2>/dev/null)"
	if command -v nice > /dev/null 2>&1; then
		nice -n 19 sh "$doctor" --quick < /dev/null 2>&1
	else
		sh "$doctor" --quick < /dev/null 2>&1
	fi
	echo "# exit status $?"
} > "$SETTINGS/last.txt.new"
mv -f "$SETTINGS/last.txt.new" "$SETTINGS/last.txt"

fails=0
while IFS= read -r l; do
	case "$l" in "FAIL  "*) fails=$((fails + 1)) ;; esac
done < "$SETTINGS/last.txt"
[ $fails -gt 0 ] || exit 0

[ $fails -eq 1 ] && what="1 problem" || what="$fails problems"
notify --type error --group "R AppMarket" --title "Package health check" \
	--messageID renku-doctor-boot \
	--onClickApp application/x-vnd.Haiku-Terminal \
	--onClickArgv -t --onClickArgv "renku-doctor" \
	--onClickArgv /bin/sh --onClickArgv -c \
	--onClickArgv "sh '$doctor'; echo; echo 'This report: renku-doctor in Terminal. At login: $SETTINGS/last.txt'; printf 'Press Enter to close. '; read x" \
	"renku-doctor found $what with the installed packages. Click to see them, or run renku-doctor in Terminal." \
	> /dev/null 2>&1
exit 0
