// Host-side test of DoctorReport.h against renku-doctor's real output, kept
// in tests/fixtures/doctor/ (host names, network names and addresses
// replaced; the sandbox-* runs used RENKU_DOCTOR_HOME/RENKU_DOCTOR_SYSTEM on
// a scratch tree, their paths rewritten to /boot/home and /boot/system):
//
//   vaio-full.txt, vaio-quick.txt   renku-doctor and renku-doctor --quick on
//                                   a VAIO P (x86_gcc2)
//   sandbox-check.txt               --quick: two older non-packaged files, a
//                                   leftover transaction, three crash reports
//   sandbox-kept.txt                the same with one file and the
//                                   transaction in the keep list
//   sandbox-fix.txt                 --quick --fix --yes: everything moved
//   sandbox-fix-partial.txt         --fix --yes with a fresh transaction
//   sandbox-fix-notty.txt           --fix without a terminal or --yes
//   sandbox-vendor.txt              --quick with RENKU_DOCTOR_REPO_FIXTURES:
//                                   three packages pkgman update never
//                                   upgrades (newer version, other vendor)
//
//   doctor_test <fixtures dir>
#include "../DoctorReport.h"

#include <cstdio>
#include <cstring>

using namespace doctor;

static int sFailures = 0;

static void
Check(bool condition, const char* what)
{
	printf("%s  %s\n", condition ? "ok  " : "FAIL", what);
	if (!condition)
		sFailures++;
}


static std::string sDir;

static bool
Load(const char* name, Report* report)
{
	std::string path = sDir + "/" + name;
	FILE* file = fopen(path.c_str(), "rb");
	if (file == NULL) {
		printf("FAIL  cannot read %s\n", path.c_str());
		sFailures++;
		return false;
	}
	std::string text;
	char buffer[4096];
	size_t n;
	while ((n = fread(buffer, 1, sizeof(buffer), file)) > 0)
		text.append(buffer, n);
	fclose(file);
	// Line by line, as the window gets it.
	size_t start = 0;
	while (start < text.size()) {
		size_t end = text.find('\n', start);
		if (end == std::string::npos)
			end = text.size();
		ParseLine(text.substr(start, end - start), report);
		start = end + 1;
	}
	return true;
}


static const Item*
Find(const Report& report, const char* fragment)
{
	for (size_t i = 0; i < report.items.size(); i++) {
		if (report.items[i].text.find(fragment) != std::string::npos)
			return &report.items[i];
	}
	return NULL;
}


static void
TestVaio()
{
	Report full;
	if (!Load("vaio-full.txt", &full))
		return;
	Check(full.header == "renku, R1~beta6+development hrev60072+1468+dirty", "vaio: header");
	Check(full.finished && full.fails == 0 && full.warns == 1, "vaio: summary 0 FAIL, 1 WARN");
	Check(CountSeverity(full, kWarn) == full.warns, "vaio: WARN lines match the summary");
	Check(CountSeverity(full, kFail) == 0, "vaio: no FAIL");
	Check(CountSeverity(full, kOK) == 14, "vaio: 14 OK");
	Check(CountSeverity(full, kInfo) == 5, "vaio: 5 INFO");
	Check(CountSeverity(full, kSkip) == 1, "vaio: 1 SKIP");
	Check(full.other.empty(), "vaio: every line understood");
	const Item* usb = Find(full, "USB device 054c:0279");
	Check(usb != NULL && usb->severity == kWarn, "vaio: the USB warning");
	Check(usb != NULL && usb->keepKey == "usb:054c:0279", "vaio: USB keep key usb:054c:0279");
	Check(usb != NULL && usb->fix == kFixNone, "vaio: --fix does not move a USB device");
	Check(usb != NULL && usb->hints.size() == 1
		&& usb->hints[0].find("add the line usb:054c:0279") != std::string::npos,
		"vaio: the USB warning's hint");
	const Item* webcam = Find(full, "05ca:18b2");
	Check(webcam != NULL && webcam->severity == kInfo && webcam->keepKey.empty(),
		"vaio: an INFO line gets no keep key");
	const Item* kept = Find(full, "kept on purpose");
	Check(kept != NULL && kept->keepKey.empty() && kept->section.empty(),
		"vaio: a kept file is INFO, nothing to add");
	const Item* dns = Find(full, "DNS servers");
	Check(dns != NULL && dns->section == "Wi-Fi", "vaio: Wi-Fi section");
	const Item* skip = Find(full, "gateway and DNS reachability");
	Check(skip != NULL && skip->severity == kSkip, "vaio: SKIP line");
	std::vector<size_t> fix;
	FixCandidates(full, &fix);
	Check(fix.empty(), "vaio: nothing for --fix");
	Check(!full.fix.ran, "vaio: no --fix section");

	Report quick;
	if (!Load("vaio-quick.txt", &quick))
		return;
	Check(quick.finished && quick.fails == 0 && quick.warns == 1, "vaio quick: summary");
	const Item* dep = Find(quick, "dependency check (--quick)");
	Check(dep != NULL && dep->severity == kSkip, "vaio quick: dependency check skipped");
	Check(quick.other.empty(), "vaio quick: every line understood");
}


static void
TestSandboxCheck()
{
	Report r;
	if (!Load("sandbox-check.txt", &r))
		return;
	Check(r.finished && r.fails == 1 && r.warns == 5, "sandbox: summary 1 FAIL, 5 WARN");
	Check(CountSeverity(r, kWarn) == 5 && CountSeverity(r, kFail) == 1,
		"sandbox: counts match the summary");
	Check(r.other.empty(), "sandbox: every line understood");

	const Item* tx = Find(r, "leftover transaction file, incomplete");
	Check(tx != NULL && tx->fix == kFixTransaction, "sandbox: transaction is a --fix candidate");
	Check(tx != NULL && tx->keepKey == "/boot/system/packages/administrative/transaction-77",
		"sandbox: transaction keep key is the entry, not its file");
	Check(tx != NULL && tx->fixWhat == tx->keepKey, "sandbox: transaction entry moved whole");

	const Item* shadow = Find(r, "non-packaged/lib/libfoo.so");
	Check(shadow != NULL && shadow->fix == kFixShadow
		&& shadow->keepKey == "/boot/home/config/non-packaged/lib/libfoo.so"
		&& shadow->fixWhat == shadow->keepKey, "sandbox: shadowing file");
	Check(shadow != NULL && shadow->hints.size() == 1, "sandbox: shadow hint");

	const Item* reports = Find(r, "crash reports on the Desktop");
	Check(reports != NULL && reports->fix == kFixReports && reports->keepKey.empty(),
		"sandbox: crash reports moved, not kept");
	Check(reports != NULL && reports->fixWhat == "Terminal-9-debug.report; "
		"Tracker-1234-debug-01-12-2026.report; WebPositive-55-debug.report",
		"sandbox: crash report names");

	const Item* loader = Find(r, "no haiku_loader package");
	Check(loader != NULL && loader->keepKey.empty() && loader->fix == kFixNone,
		"sandbox: other warnings: no keep key, no fix");

	std::vector<size_t> fix;
	FixCandidates(r, &fix);
	Check(fix.size() == 4, "sandbox: 4 --fix candidates (tx, 2 files, reports)");
}


static void
TestSandboxKept()
{
	Report r;
	if (!Load("sandbox-kept.txt", &r))
		return;
	Check(r.finished && r.fails == 1 && r.warns == 3, "kept: summary 1 FAIL, 3 WARN");
	const Item* tx = Find(r, "leftover transaction entry kept");
	Check(tx != NULL && tx->severity == kInfo && tx->fix == kFixNone,
		"kept: listed transaction is INFO, not offered");
	const Item* shadow = Find(r, "kept on purpose");
	Check(shadow != NULL && shadow->severity == kInfo && shadow->fix == kFixNone,
		"kept: listed file is INFO, not offered");
	std::vector<size_t> fix;
	FixCandidates(r, &fix);
	Check(fix.size() == 2, "kept: 2 --fix candidates left");
}


static void
TestSandboxFix()
{
	Report r;
	if (!Load("sandbox-fix.txt", &r))
		return;
	Check(r.finished && r.fails == 1 && r.warns == 5, "fix: the checks before the moves");
	Check(r.fix.ran && !r.fix.nothingToMove && !r.fix.noTerminal, "fix: ran");
	Check(r.fix.offered == 6 && r.fix.moved == 6 && r.fix.left == 0, "fix: 6 offered, 6 moved");
	Check(r.fix.backupDir == "/boot/home/renku-doctor-backup/20261215-193432",
		"fix: backup folder");
	Check(r.fix.reportsDir == "/boot/home/config/settings/renku-doctor/crash-reports/2026-12-15",
		"fix: crash reports folder");
	Check(r.fix.movedPaths.size() == 6
		&& r.fix.movedPaths[0] == "/boot/system/packages/administrative/transaction-77",
		"fix: moved paths");
	Check(r.fix.undo.size() == 2
		&& r.fix.undo[0] == "/boot/home/renku-doctor-backup/20261215-193432/restore.sh"
		&& r.fix.undo[1] == "/boot/home/config/settings/renku-doctor/crash-reports/2026-12-15/restore.sh",
		"fix: two restore.sh");
	Check(r.fix.notMoved.empty() && r.fix.notes.empty() && r.other.empty(),
		"fix: every line understood");

	Report partial;
	if (!Load("sandbox-fix-partial.txt", &partial))
		return;
	const Item* tx = Find(partial, "leftover transaction file");
	Check(tx != NULL && tx->fixRefused && tx->hints.size() == 2,
		"fix partial: a fresh transaction is not offered");
	std::vector<size_t> fix;
	FixCandidates(partial, &fix);
	Check(fix.size() == 1 && partial.items[fix[0]].fix == kFixShadow,
		"fix partial: only the older file is a candidate");
	Check(partial.fix.offered == 1 && partial.fix.moved == 1 && partial.fix.undo.size() == 1,
		"fix partial: 1 moved, 1 restore.sh");

	Report notty;
	if (!Load("sandbox-fix-notty.txt", &notty))
		return;
	Check(notty.fix.ran && notty.fix.noTerminal && notty.fix.offered == 6
		&& notty.fix.moved == 0, "fix without --yes: nothing moved");
	Check(notty.fix.notes.size() == 1
		&& notty.fix.notes[0].find("add --yes") != std::string::npos,
		"fix without --yes: its hint");
}


static void
TestSandboxVendor()
{
	Report r;
	if (!Load("sandbox-vendor.txt", &r))
		return;
	Check(r.finished && r.fails == 0 && r.warns == 3, "vendor: summary 0 FAIL, 3 WARN");
	Check(CountSeverity(r, kWarn) == 3, "vendor: three WARN lines");
	Check(r.other.empty(), "vendor: every line understood");
	const Item* stuck = Find(r, "pkgman update never upgrades rdepartures_x86 1.0.0-12");
	Check(stuck != NULL && stuck->severity == kWarn, "vendor: the held-back package");
	Check(stuck != NULL && stuck->keepKey.empty() && stuck->fix == kFixNone,
		"vendor: no keep key, nothing for --fix");
	Check(stuck != NULL && stuck->hints.size() == 1
		&& stuck->hints[0].find("update it in R AppMarket") != std::string::npos
		&& stuck->hints[0].find("rdepartures_x86-1.1.0-1-x86_gcc2.hpkg") != std::string::npos,
		"vendor: its hint names R AppMarket and the file");
	Check(Find(r, "rpainter_x86") == NULL, "vendor: same version, other vendor: not reported");
	std::vector<size_t> fix;
	FixCandidates(r, &fix);
	Check(fix.empty(), "vendor: nothing for --fix");
}


static void
TestLines()
{
	Report r;
	ParseLine("unknown option: --bogus", &r);
	Check(r.items.empty() && r.other.size() == 1 && !r.finished, "an error line is kept as other");
	ParseLine("      -> stray hint", &r);
	Check(r.other.size() == 2, "a hint before any finding is kept as other");
	ParseLine("WARN  USB device 1234:abcd (/dev/bus/usb/0/1): no driver takes it: usb_disk is not installed", &r);
	Check(r.items.size() == 1 && r.items[0].keepKey == "usb:1234:abcd",
		"USB keep key, no vendor name");
	ParseLine("WARN  leftover transaction file: /boot/system/packages/administrative/transaction-5", &r);
	Check(r.items[1].keepKey == "/boot/system/packages/administrative/transaction-5"
		&& r.items[1].fix == kFixTransaction, "a transaction entry that is a file");
	ParseLine("WARN  non-packaged file overrides a packaged one: /boot/home/config/non-packaged/bin/x", &r);
	Check(r.items[2].keepKey == "/boot/home/config/non-packaged/bin/x"
		&& r.items[2].fix == kFixNone, "a newer non-packaged file: keep, not moved");
	ParseLine("INFO  1 crash report(s) on the Desktop: a.report\r", &r);
	Check(r.items[3].fix == kFixReports && r.items[3].fixWhat == "a.report", "one crash report, CR dropped");
	ParseLine("--- 3 FAIL, 1 WARN", &r);
	Check(r.finished && r.fails == 3 && r.warns == 1, "summary line");
}


static void
TestKeepList()
{
	const std::string home = "/boot/home";
	std::string keep = "# patched driver\n~/config/non-packaged/bin/x\n"
		"  /boot/system/packages/administrative/transaction-9/  \nusb:054c:0279";
	Check(KeepListHas(keep, "/boot/home/config/non-packaged/bin/x", home), "keep: ~/ expanded");
	Check(KeepListHas(keep, "/boot/system/packages/administrative/transaction-9", home),
		"keep: blanks and trailing slash dropped");
	Check(KeepListHas(keep, "usb:054c:0279", home), "keep: last line without a newline");
	Check(!KeepListHas(keep, "# patched driver", home), "keep: comments are not entries");
	Check(!KeepListHas(keep, "usb:054c:027", home), "keep: whole lines only");

	Check(KeepListAddition(keep, "usb:054c:0279", home, "x").empty(), "keep: already listed");
	Check(KeepListAddition(keep, "usb:1234:abcd", home, "added by R AppMarket")
		== "\n# added by R AppMarket\nusb:1234:abcd\n", "keep: newline first when missing");
	Check(KeepListAddition("", "usb:1:2", home, "") == "usb:1:2\n", "keep: empty file, no comment");
	Check(KeepListAddition("a\n", "b", home, "c\nd") == "b\n", "keep: a comment with a newline is dropped");
	Check(KeepListAddition("", "", home, "").empty(), "keep: empty key refused");
	Check(KeepListAddition("", "#x", home, "").empty(), "keep: comment key refused");
	Check(KeepListAddition("", "a\nb", home, "").empty(), "keep: key with a newline refused");
	Check(KeepListAddition("", " a", home, "").empty(), "keep: key with blanks refused");
}


int
main(int argc, char** argv)
{
	if (argc != 2) {
		fprintf(stderr, "usage: %s <fixtures dir>\n", argv[0]);
		return 2;
	}
	sDir = argv[1];
	TestVaio();
	TestSandboxCheck();
	TestSandboxKept();
	TestSandboxFix();
	TestSandboxVendor();
	TestLines();
	TestKeepList();
	printf("%s: %d failure(s)\n", sFailures == 0 ? "PASS" : "FAIL", sFailures);
	return sFailures == 0 ? 0 : 1;
}
