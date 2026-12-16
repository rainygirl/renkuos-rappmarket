#!/bin/sh
# Host-side test of install.sh's bundles (--list-bundles, --bundle) with a
# stand-in pkgman and getarch and made-up package lists served from a local
# folder (file://): this checkout's bundles.txt, resolved for arm64 and
# x86_gcc2.
#
#   tests/install_bundles_test.sh
set -e
HERE="$(cd "$(dirname "$0")/.." && pwd)"
W="$(mktemp -d "${TMPDIR:-/tmp}/rappmarket-install-test.XXXXXX")"
trap 'rm -rf "$W"' EXIT
FAILURES=0

check() {
	if [ "$1" = 0 ]; then
		printf 'ok    %s\n' "$2"
	else
		printf 'FAIL  %s\n' "$2"
		FAILURES=$((FAILURES + 1))
	fi
}
has() { case " $1 " in *" $2 "*) return 0 ;; esac; return 1; }

mkdir -p "$W/bin" "$W/repo/arm64" "$W/repo/x86_gcc2"
# pkgman: logs every call; installs what $W/available names (one per line)
# and, as pkgman does, finds no match for anything else; refuses (a solver
# problem, as a vendor change is) what $W/refused names.
cat > "$W/bin/pkgman" <<EOF
#!/bin/sh
echo "pkgman \$*" >> "$W/log"
[ "\$1" = install ] || exit 0
for a in "\$@"; do
	case "\$a" in install|-y) continue ;; esac
	while read -r n; do
		[ "\$n" = "\$a" ] && { echo "Encountered problems:"; exit 1; }
	done < "$W/refused"
	while read -r n; do [ "\$n" = "\$a" ] && continue 2; done < "$W/available"
	echo "*** Failed to find a match for \"\$a\": Name not found"
	exit 1
done
exit 0
EOF
: > "$W/refused"
printf '#!/bin/sh\necho "$FAKE_ARCH"\n' > "$W/bin/getarch"
chmod +x "$W/bin/pkgman" "$W/bin/getarch"
cp "$HERE/install.sh" "$HERE/bundles.txt" "$W/"
set +e

printf '%s\n' git github_cli lazygit fzf golang_bin rust_bin nodejs_bin hugo caddy \
	htop fastfetch > "$W/repo/arm64/packages.txt"
printf '%s\n' git_x86 gohugo_x86 htop htop_x86 > "$W/repo/x86_gcc2/packages.txt"

# run <arch> <install.sh arguments>
run() {
	arch="$1"; shift
	: > "$W/log"
	PATH="$W/bin:$PATH" FAKE_ARCH="$arch" RENKU_REPO_BASE="file://$W/repo" \
		sh "$W/install.sh" "$@" 2>&1 | tr -d '\033' | sed 's/\[[0-9;]*m//g'
}

out=$(run arm64 --list-bundles | awk '/^developers:/')
ours=$(printf '%s' "$out" | sed -e 's/^developers://' -e 's/ (.*//')
others=$(printf '%s' "$out" | sed -n 's/.*(other repositories: \(.*\))$/\1/p')
echo "arm64 developers:$ours / elsewhere: $others"
has "$ours" hugo && ! has "$ours" gohugo; check $? "arm64: hugo is ours"
has "$others" python3.14 && has "$others" curl && has "$others" wget
check $? "arm64: python3.14, curl, wget looked for in other repositories"

out=$(run x86_gcc2 --list-bundles | awk '/^developers:/')
ours=$(printf '%s' "$out" | sed -e 's/^developers://' -e 's/ (.*//')
others=$(printf '%s' "$out" | sed -n 's/.*(other repositories: \(.*\))$/\1/p')
echo "x86_gcc2 developers:$ours / elsewhere: $others"
has "$ours" gohugo_x86; check $? "x86_gcc2: gohugo resolves to gohugo_x86"
! has "$ours $others" hugo_x86 && ! has "$ours $others" hugo
check $? "x86_gcc2: HaikuPorts' hugo never considered"

printf '%s\n' git_x86 htop htop_x86 > "$W/repo/x86_gcc2/packages.txt"
out=$(run x86_gcc2 --list-bundles | awk '/^developers:/')
echo "x86_gcc2 without gohugo_x86: $out"
case "$out" in *hugo*) r=1 ;; *) r=0 ;; esac
check $r "x86_gcc2: no Go Hugo of ours, no hugo from elsewhere (renku-only)"

# --bundle: ours in one transaction, then the others one at a time; what
# no repository has is reported.
printf '%s\n' git github_cli lazygit fzf golang_bin rust_bin nodejs_bin hugo caddy \
	htop fastfetch curl wget python3.14 > "$W/available"
run arm64 --bundle developers > "$W/out" || :
grep -q '^pkgman install -y python3.14$' "$W/log"; check $? "arm64: pkgman install -y python3.14"
grep -q '^pkgman install -y git .*hugo' "$W/log"; check $? "arm64: ours in one transaction"
! grep -q 'could not install' "$W/out"; check $? "arm64: everything installed"

grep -v python3.14 "$W/available" > "$W/available.new" && mv "$W/available.new" "$W/available"
run arm64 --bundle developers > "$W/out" || :
grep -q 'no configured repository has: python3.14' "$W/out" \
	&& ! grep -q 'could not install' "$W/out"
check $? "arm64: python3.14 nowhere: reported and left out, not a failure"

echo python3.14 > "$W/refused"
run arm64 --bundle developers > "$W/out" || :
grep -q 'could not install: python3.14' "$W/out"
check $? "arm64: python3.14 found but refused by the solver: a failure"
: > "$W/refused"

printf '%s\n' git_x86 gohugo_x86 htop_x86 curl_x86 hugo_x86 > "$W/available"
printf '%s\n' git_x86 gohugo_x86 htop htop_x86 > "$W/repo/x86_gcc2/packages.txt"
run x86_gcc2 --bundle developers > "$W/out" || :
grep -q 'gohugo_x86' "$W/log" && ! grep -q ' hugo_x86' "$W/log"
check $? "x86_gcc2: gohugo_x86 installed, hugo_x86 never asked for"
grep -q '^pkgman install -y curl_x86$' "$W/log"; check $? "x86_gcc2: curl_x86 from another repository"

[ "$FAILURES" = 0 ] && echo "install.sh bundles: all passed" || echo "install.sh bundles: FAILED"
[ "$FAILURES" = 0 ]
