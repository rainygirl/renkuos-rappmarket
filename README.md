# R AppMarket

**English** · [한국어](README.ko.md) · [日本語](README.ja.md) · [Italiano](README.it.md) · [Français](README.fr.md) · [Español](README.es.md)

R AppMarket lets you browse and install every app in each repository it knows about, from a window, instead of typing `pkgman` commands in Terminal.

![R AppMarket](screenshot.png)

## Updates

Installed packages that have a newer version in a repository are marked **update**, with both versions under the name. **Show: Updates** lists only those; a row's **Update** button updates that package, **Update all** updates every one of them in one `pkgman update`. The list is checked against the repositories (`pkgman refresh`) when R AppMarket starts, and again with **Repos > Check for Updates**. When the repository publishes a changelog for the package (see [Repository format](#repository-format)), the description lists what is new since the installed version.

After an update or a revert, R AppMarket points the package's Desktop icons at where the app now is: an icon links to the app's path, and an update can move the app or leave Tracker showing the old link as broken. Each icon keeps its name and its place on the Desktop.

## Safety

- **Signed repository.** Before it installs or updates anything, R AppMarket downloads `SHA256SUMS` and `SHA256SUMS.sig` from each pkgman.rainygirl.com repository, checks the Ed25519 signature with the key built into the app, and makes sure the package index pkgman will use is the signed one (pkgman checks every package it downloads against that index). A package file R AppMarket downloads itself is checked against the list directly. If anything does not match, nothing is installed. The result shows at the bottom of the window. The key's SHA-256 fingerprint (of its DER form) is

  `1d8a1481ca875e514d02c9ee36f1e95c3dadaa82e7505eef8aaae8208ce2b323`

  The app also accepts a second key, a backup used only if the first is retired:

  `6067a46eeae3cbeaed0d7dabbe75e1da342870f3f795d98b7f8c62fe76523c7a`

  To check a machine by hand, download [verify-repo.sh](https://pkgman.rainygirl.com/verify-repo.sh) and run `sh verify-repo.sh`; it prints the same fingerprint.
- **Other repositories.** Repositories other than pkgman.rainygirl.com are not signed with the app's key, and some are reached over plain http. The built-in ones are listed at the bottom of the **Repos** menu and can be turned on and off there. fatelk.com (http, unsigned) is off unless it was already registered with pkgman. Turning a repository off also removes it from pkgman; packages installed from it stay installed.
- **Safe changes.** Every change is first asked of pkgman without carrying it out. If pkgman would also remove packages you did not ask to remove, downgrade others, or touch the system package (`haiku`, `haiku_loader`, `haiku_x86`), R AppMarket stops and lists those changes.
- **Revert.** Haiku keeps the packages each change replaced (in `/boot/system/packages/administrative/state_*`). When it kept an older version of an installed package, select the package and click **Revert to &lt;version&gt;**.
- **History.** **File > History** lists every install, update, uninstall and revert R AppMarket ran, newest first (kept in `~/config/settings/RAppMarket_history`, the latest 1000). For an entry, **Revert to before this** installs again the version the package had before that change, when the system kept its file; otherwise the button is greyed out.
- **Health check.** The package also installs `renku-doctor`, a check of the installed packages for what has stopped machines booting (a missing activated package, unmet requirements, leftover transactions, old drivers left in `non-packaged`). It runs quietly a minute after each login and shows a notification only when something is wrong; the last report is in `~/config/settings/renku-doctor/last.txt`, and `echo off > ~/config/settings/renku-doctor/boot_check` turns it off. `renku-doctor --fix` offers to move (never delete) old non-packaged files and leftover transactions into `~/renku-doctor-backup/`, with a `restore.sh` that puts them back; paths listed in `~/config/settings/renku-doctor/keep` are left alone. It also warns about an impossible load average (a kernel bug on single-core machines), a system clock running far too slow, and USB devices no driver takes (a webcam is only noted; `usb:<vid>:<pid>` in the keep file silences one).
- **System check.** **File > System check...** runs `renku-doctor` in a window, in the background, and lists what it finds by severity (problems, warnings, notes, skipped, passed), each with the doctor's hint; **Quick** skips the slow dependency check. **Clean up...** first lists what `renku-doctor --fix` would move (older non-packaged files, leftover transactions, crash reports on the Desktop), then moves them, never deletes, and says where they went and which `restore.sh` puts them back. **Ignore...** adds a warning the keep list supports (a non-packaged file, a leftover transaction, `usb:<vid>:<pid>`) to `~/config/settings/renku-doctor/keep`, after asking.
- **Disk usage.** **File > Disk usage...** lists every installed package, biggest first, with its package file, the settings and cache it keeps under `~/config` and when it was last used, and the free space on each local volume (network volumes such as R SMB have no size of their own and are left out). Only settings and cache paths that app's own code is known to write are counted (R AppMarket and the RENKU apps; nothing is guessed from a name); data an uninstalled app left behind gets a row of its own. "Last used" says where it comes from: the place in the system's recent applications list (an order, no time), else the last change to its settings or cache, else the package file's date. **Clear cache...** empties only the cache paths; **Delete settings...** is a separate button with its own warning, and refuses while the app runs. **Uninstall...** asks first and goes through the same pkgman job and plan check as the main window. System packages (`haiku`, `haiku_x86`, `haiku_*`) and R AppMarket itself are never offered for removal.

## Bundles

The **Bundles** menu installs a recommended set of packages in one go: **Korean users** (Korean input method, Korean fonts, R Chromium), **Developers** (git, GitHub CLI, lazygit, fzf, Go, Rust, Node.js, Python and more) and **Everything** (every app and tool except hardware drivers). The sets are defined in [bundles.txt](bundles.txt); each package is checked against your architecture's repository; one it does not have counts if already installed, or comes from another repository pkgman has configured, and is skipped only when none has it. Sets of your own can go in `~/config/settings/RAppMarket_bundles.txt`, in the same format.

## Install

Available for **arm64**, **x86_64**, and 32-bit **x86** (gcc2 hybrid).

1. Open **Terminal**: click the feather menu at the top right of the screen, then **Applications > Terminal**.
2. Add the repository for your architecture, then install (not sure which? `ls /system/packages/haiku-*.hpkg` tells you):

   On **arm64** or **x86_64**:

   ```sh
   pkgman add-repo https://pkgman.rainygirl.com/arm64    # or .../x86_64
   pkgman refresh
   pkgman install rappmarket
   ```

   On 32-bit **x86** (x86_gcc2 hybrid), the package is named `rappmarket_x86`:

   ```sh
   pkgman add-repo https://pkgman.rainygirl.com/x86_gcc2
   pkgman refresh
   pkgman install rappmarket_x86
   ```

3. If Terminal asks a question, type **y** and press **Enter**.
4. When it finishes, an **R AppMarket** icon appears on the Desktop. Double-click it to browse and install apps.

## Install with one command

`install.sh` works out the architecture, registers the right repository (setting the clock first if it is wrong, and falling back to HTTP on images without TLS) and installs R AppMarket. On Terminal:

```sh
curl -fsSL https://raw.githubusercontent.com/rainygirl/renkuos-rappmarket/main/install.sh | sh
```

Name packages to install those instead, on any architecture (`_x86` names are tried first on 32-bit x86):

```sh
curl -fsSL https://raw.githubusercontent.com/rainygirl/renkuos-rappmarket/main/install.sh | sh -s -- rtiler rmemo
```

Or a bundle (`--list-bundles` shows what each one holds on this machine):

```sh
curl -fsSL https://raw.githubusercontent.com/rainygirl/renkuos-rappmarket/main/install.sh | sh -s -- --bundle korean
```

Without curl (the minimum images have none), fetch it with openssl:

```sh
printf 'GET /rainygirl/renkuos-rappmarket/main/install.sh HTTP/1.0\r\nHost: raw.githubusercontent.com\r\n\r\n' | openssl s_client -quiet -connect raw.githubusercontent.com:443 -servername raw.githubusercontent.com 2>/dev/null > /tmp/i.raw
{ while IFS= read -r l; do [ "$l" = $'\r' ] && break; done; cat; } < /tmp/i.raw > /tmp/install.sh
sh /tmp/install.sh
```

`sh install.sh --help` lists the options (`--with-webpositive`, `--with-system` for arm64, `--repo-only`, `--bundle`, `--list-bundles`).

## Repository format

R AppMarket lists every repository's `packages.txt` (one package name per line) and reads the rest from what pkgman downloads (`repo`, `repo.info`, `packages/`). Next to them a repository can offer, for each package, two optional files; a missing one just means there is nothing to show:

- `changelogs/<package>.txt`: plain UTF-8 text in blocks, each starting with a line `== <version>-<revision>` followed by what changed in that version. When an installed package has an update, the blocks newer than the installed version (up to the repository's) appear under its description. A translation can sit next to it as `changelogs/<package>.<lang>.txt` (`ko`, `ja`, `it`, `fr` or `es`), used instead in that language. Since 1.2.4 a changelog is shown only when the repository's signed `SHA256SUMS` lists it (as `changelogs/<package>.txt` or `changelogs/<package>.<lang>.txt`) with the sha256 of the file served; a missing, unlisted or different file shows nothing.

  ```
  == 1.2.0-1
  - History window
  - What's new, for updates

  == 1.1.0-1
  - Signed repository
  ```

- `screenshots/<package>.png`: shown, scaled down, in the panel left of the description; a click opens it in full.

That panel also shows the package's icon, its homepage (the first URL in its package info; a click opens it in the browser), and its installed and download sizes.

`notice.txt` (since 1.2.6): a short message from the repository, at most 4 KiB of plain UTF-8 text, shown once in an alert after the list is refreshed (again only when its text changes). `notice.<lang>.txt` is used instead in that language. Like a changelog it is shown only when the signed `SHA256SUMS` lists it (as `notice.txt` or `notice.<lang>.txt`) with the sha256 of the file served; anything else shows nothing.

## License

MIT.

## AI disclosure

Parts of R AppMarket were developed with the assistance of AI coding tools
(Anthropic's Claude). All code has been reviewed and tested by the author.
