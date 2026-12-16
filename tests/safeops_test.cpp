// Host-side test of SafeOps.h (no Haiku needed): tests/run-host-tests.sh
// builds and runs it with the live repository files it downloads.
//
//   safeops_test <dir> <base URL>
//       <dir> holds SHA256SUMS, SHA256SUMS.sig, repo and one package file,
//       package.hpkg, listed as packages/<name> in a file "package-path",
//       and, when the list names a changelog, changelog.txt, listed as the
//       path in "changelog-path";
//       <base URL> is the repository they came from
#include "../SafeOps.h"

#include <cstdio>
#include <cstring>

using namespace safeops;

static int sFailures = 0;

static void
Check(bool condition, const char* what)
{
	printf("%s  %s\n", condition ? "ok  " : "FAIL", what);
	if (!condition)
		sFailures++;
}


// Enough of BPackageVersion::Compare for the test: numbers compared as
// numbers, everything else as text.
static int
CompareVersions(const std::string& a, const std::string& b)
{
	size_t i = 0, j = 0;
	while (i < a.size() && j < b.size()) {
		if (isdigit((unsigned char)a[i]) && isdigit((unsigned char)b[j])) {
			long x = strtol(a.c_str() + i, NULL, 10);
			long y = strtol(b.c_str() + j, NULL, 10);
			if (x != y)
				return x < y ? -1 : 1;
			while (i < a.size() && isdigit((unsigned char)a[i]))
				i++;
			while (j < b.size() && isdigit((unsigned char)b[j]))
				j++;
		} else {
			if (a[i] != b[j])
				return a[i] < b[j] ? -1 : 1;
			i++;
			j++;
		}
	}
	return (int)(a.size() - i) - (int)(b.size() - j);
}


static void
TestSignature(const std::string& dir)
{
	std::string work = MakeTempDir();
	SignedSums sums;
	std::string sumsPath = dir + "/SHA256SUMS", sigPath = dir + "/SHA256SUMS.sig";

	Check(VerifySumsFiles(sumsPath, sigPath, kSigningKeyPEM, work, &sums)
		== kSignatureOK, "live SHA256SUMS: signature verifies");
	Check(sums.count("repo") >= 1 && sums.count("repo.info") >= 1,
		"live SHA256SUMS lists repo and repo.info");

	// One changed hash in the list.
	std::string text;
	ReadFile(sumsPath, &text);
	std::string tampered(text);
	tampered[0] = tampered[0] == '0' ? '1' : '0';
	WriteFile(work + "/tampered-sums", tampered);
	Check(VerifySumsFiles(work + "/tampered-sums", sigPath, kSigningKeyPEM, work, &sums)
		== kSignatureBad && sums.empty(), "tampered SHA256SUMS: rejected");

	// An extra line appended to the list.
	WriteFile(work + "/appended-sums", text
		+ "0000000000000000000000000000000000000000000000000000000000000000  "
		  "packages/evil-1.0-1-any.hpkg\n");
	Check(VerifySumsFiles(work + "/appended-sums", sigPath, kSigningKeyPEM, work, &sums)
		== kSignatureBad, "SHA256SUMS with an added line: rejected");

	// A changed signature.
	std::string sig;
	ReadFile(sigPath, &sig);
	sig[5] = sig[5] == 'A' ? 'B' : 'A';
	WriteFile(work + "/bad.sig", sig);
	Check(VerifySumsFiles(sumsPath, work + "/bad.sig", kSigningKeyPEM, work, &sums)
		== kSignatureBad, "changed signature: rejected");

	// The right files, another key.
	std::string otherKey = Run("openssl genpkey -algorithm ed25519 2>/dev/null"
		" | openssl pkey -pubout 2>/dev/null");
	Check(otherKey.find("BEGIN PUBLIC KEY") != std::string::npos
		&& VerifySumsFiles(sumsPath, sigPath, otherKey, work, &sums) == kSignatureBad,
		"another public key: rejected");

	// Not base64 at all.
	WriteFile(work + "/garbage.sig", "!!!! not base64 !!!!\n");
	Check(VerifySumsFiles(sumsPath, work + "/garbage.sig", kSigningKeyPEM, work, &sums)
		!= kSignatureOK, "garbage signature: rejected");

	// The embedded key is the published one.
	WriteFile(work + "/key.pem", kSigningKeyPEM);
	std::string fingerprint = Run("openssl pkey -pubin -in " + Quote(work + "/key.pem")
		+ " -outform DER | openssl dgst -sha256 -r");
	Check(fingerprint.find(
			"1d8a1481ca875e514d02c9ee36f1e95c3dadaa82e7505eef8aaae8208ce2b323") == 0,
		"embedded key fingerprint 1d8a1481...b323");

	// Both trusted keys: the live list verifies with the first.
	int usedKey = -2;
	Check(VerifySumsWithKeys(sumsPath, sigPath, kTrustedKeys, kTrustedKeyCount, work,
			&sums, &usedKey) == kSignatureOK && usedKey == 0 && !sums.empty(),
		"live SHA256SUMS: verifies with the trusted keys, the first one");

	WriteFile(work + "/backup.pem", kBackupSigningKeyPEM);
	fingerprint = Run("openssl pkey -pubin -in " + Quote(work + "/backup.pem")
		+ " -outform DER | openssl dgst -sha256 -r");
	Check(fingerprint.find(
			"6067a46eeae3cbeaed0d7dabbe75e1da342870f3f795d98b7f8c62fe76523c7a") == 0,
		"backup key fingerprint 6067a46e...3c7a");

	RemoveTree(work);
}


// A list signed with a throwaway key: accepted when that key is one of the
// keys given (in second place, as the backup is), refused with the real
// trusted keys.
static void
TestBackupKey()
{
	std::string work = MakeTempDir();
	std::string secret = work + "/throwaway.pem";
	Run("openssl genpkey -algorithm ed25519 -out " + Quote(secret) + " 2>/dev/null");
	std::string publicKey = Run("openssl pkey -in " + Quote(secret)
		+ " -pubout 2>/dev/null");
	std::string sumsPath = work + "/SHA256SUMS", sigPath = work + "/SHA256SUMS.sig";
	WriteFile(sumsPath,
		"1111111111111111111111111111111111111111111111111111111111111111  repo\n"
		"2222222222222222222222222222222222222222222222222222222222222222  repo.info\n");
	int status;
	Run("openssl pkeyutl -sign -rawin -inkey " + Quote(secret) + " -in "
		+ Quote(sumsPath) + " 2>/dev/null | openssl base64 -A > " + Quote(sigPath)
		+ " 2>/dev/null", &status);
	std::string sig;
	ReadFile(sigPath, &sig);
	Check(publicKey.find("BEGIN PUBLIC KEY") != std::string::npos && Trim(sig).size() > 80,
		"throwaway key made, test list signed");

	SignedSums sums;
	int usedKey = -2;
	const char* withThrowaway[] = { kSigningKeyPEM, publicKey.c_str() };
	Check(VerifySumsWithKeys(sumsPath, sigPath, withThrowaway, 2, work, &sums, &usedKey)
			== kSignatureOK && usedKey == 1 && sums.count("repo") == 1,
		"list signed by the second key: verifies, second key reported");

	const char* throwawayFirst[] = { publicKey.c_str(), kBackupSigningKeyPEM };
	Check(VerifySumsWithKeys(sumsPath, sigPath, throwawayFirst, 2, work, &sums, &usedKey)
			== kSignatureOK && usedKey == 0,
		"list signed by the first key: first key reported");

	Check(VerifySumsWithKeys(sumsPath, sigPath, kTrustedKeys, kTrustedKeyCount, work,
			&sums, &usedKey) == kSignatureBad && usedKey == -1 && sums.empty(),
		"list signed by an unknown key: refused by the trusted keys");

	std::string text;
	ReadFile(sumsPath, &text);
	text[0] = '3';
	WriteFile(sumsPath, text);
	Check(VerifySumsWithKeys(sumsPath, sigPath, withThrowaway, 2, work, &sums, &usedKey)
			== kSignatureBad && usedKey == -1,
		"changed list, second key: refused");

	RemoveTree(work);
}


static void
TestFiles(const std::string& dir)
{
	std::string work = MakeTempDir();
	SignedSums sums;
	VerifySumsFiles(dir + "/SHA256SUMS", dir + "/SHA256SUMS.sig", kSigningKeyPEM,
		work, &sums);

	// The repository index, as pkgman would have cached it.
	std::string repoHash = FileSha256(dir + "/repo");
	Check(SumsAllow(sums, "repo", repoHash), "downloaded repo index: in the signed list");
	std::string index;
	ReadFile(dir + "/repo", &index);
	WriteFile(work + "/repo", index + "x");
	Check(!SumsAllow(sums, "repo", FileSha256(work + "/repo")),
		"tampered repo index: rejected");
	Check(!SumsAllow(sums, "repo", FileSha256(work + "/missing")),
		"missing repo index: rejected");
	Check(!SumsAllow(sums, "repo.info", repoHash), "repo's hash does not pass as repo.info");

	// A package file (the app's own download fallback).
	std::string packagePath;
	ReadFile(dir + "/package-path", &packagePath);
	packagePath = Trim(packagePath);
	std::string packageHash = FileSha256(dir + "/package.hpkg");
	Check(SumsAllow(sums, packagePath, packageHash),
		("package " + packagePath + ": in the signed list").c_str());
	std::string package;
	ReadFile(dir + "/package.hpkg", &package);
	package[package.size() / 2] ^= 0x01;
	WriteFile(work + "/package.hpkg", package);
	Check(!SumsAllow(sums, packagePath, FileSha256(work + "/package.hpkg")),
		"package with one flipped bit: rejected");
	Check(!SumsAllow(sums, "packages/other-1.0-1-any.hpkg", packageHash),
		"right hash under another name: rejected");

	RemoveTree(work);
}


static void
TestSumsParsing()
{
	SignedSums sums;
	std::string a(64, 'a'), b(64, 'B');
	ParseSha256Sums(a + "  repo\n" + b + " *packages/x-1-1-any.hpkg\r\n"
		"junk line\n" + a + "  packages/x-1-1-any.hpkg\n", &sums);
	Check(sums.size() == 3, "SHA256SUMS: three usable lines");
	Check(SumsAllow(sums, "packages/x-1-1-any.hpkg", std::string(64, 'b'))
		&& SumsAllow(sums, "packages/x-1-1-any.hpkg", a),
		"SHA256SUMS: two hashes for one path, both accepted, case-insensitively");
	Check(!SumsAllow(sums, "packages/x-1-1-any.hpkg", ""), "empty hash: rejected");
	Check(!ParseSha256Sums("<html>404</html>\n", &sums), "an HTML page is no list");
}


static void
TestRepoURL()
{
	Check(SignedRepoURL("https://pkgman.rainygirl.com/arm64")
		== "https://pkgman.rainygirl.com/arm64", "repo URL as is");
	Check(SignedRepoURL("http://PKGMAN.rainygirl.com/x86_gcc2/")
		== "https://pkgman.rainygirl.com/x86_gcc2", "repo URL: https, no trailing slash");
	Check(SignedRepoURL("https://pkgman.rainygirl.com.evil.example/arm64").empty(),
		"look-alike host: not ours");
	Check(SignedRepoURL("https://eu.hpkg.haiku-os.org/haiku/master/x86_64/current").empty(),
		"another repository: not ours");
	Check(SignedRepoURL("https://pkgman.rainygirl.com/").empty(), "no repository path");
}


static void
TestRepoTrust()
{
	Check(RepoTrust("https://pkgman.rainygirl.com/x86_64") == kRepoTrusted,
		"our repository: trusted");
	Check(RepoTrust("http://pkgman.rainygirl.com/x86_64") == kRepoPlainHttp,
		"our repository over http: signed, but http");
	Check(RepoTrust("http://fatelk.com/repo_64") == (kRepoUnsigned | kRepoPlainHttp),
		"http and unsigned");
	Check(RepoTrust("HTTP://fatelk.com/repo_64") == (kRepoUnsigned | kRepoPlainHttp),
		"HTTP in capitals");
	Check(RepoTrust("https://kiri.sen-labs.org/x86_64") == kRepoUnsigned,
		"https, unsigned");
	Check(SameRepoURL("http://Fatelk.com/repo_64/", "HTTP://fatelk.com/repo_64"),
		"same repository: case of the host, trailing slash");
	Check(!SameRepoURL("http://fatelk.com/Repo_64", "http://fatelk.com/repo_64"),
		"path case matters");
	Check(!SameRepoURL("https://fatelk.com/repo_64", "http://fatelk.com/repo_64"),
		"scheme matters");
}


static void
TestPlan()
{
	std::vector<std::string> offending;
	std::vector<std::string> requested;
	Plan plan;

	// Written as PackageManager::_PrintResult prints it.
	std::string install =
		"100% repochange-100 [1.2 KiB]\n"
		"The following changes will be made:\n"
		"  in system:\n"
		"    install package rpainter-1.2.0-1 from repository RENKU Apps\n"
		"    install package libfoo-2.0-3 from repository RENKU Apps\n"
		"    upgrade package curl-8.20.0-1 to 8.22.0-2 from repository RENKU Apps\n"
		"Continue? [yes/no] (yes) : ";
	ParsePkgmanPlan(install, &plan);
	Check(plan.found && plan.changes.size() == 3, "install plan: three changes");
	Check(plan.changes[2].action == "upgrade" && plan.changes[2].name == "curl"
		&& plan.changes[2].version == "8.20.0-1"
		&& plan.changes[2].newVersion == "8.22.0-2", "install plan: upgrade parsed");
	requested.push_back("rpainter");
	FindUnsafeChanges(plan, requested, false, CompareVersions, &offending);
	Check(offending.empty(), "install with new and upgraded dependencies: allowed");

	// What happened today: an update that would deactivate the system.
	std::string incident =
		"The following changes will be made:\n"
		"  in system:\n"
		"    upgrade package rchromium-1.0-1 to 1.1-1 from repository RENKU Apps\n"
		"    uninstall package haiku-r1~beta5_hrev58000-1\n"
		"    uninstall package mesa-22.0.5-6\n"
		"    uninstall package ffmpeg6-6.1.1-3\n"
		"Continue? [yes/no] (yes) : \n";
	ParsePkgmanPlan(incident, &plan);
	requested.clear();
	requested.push_back("rchromium");
	offending.clear();
	FindUnsafeChanges(plan, requested, false, CompareVersions, &offending);
	Check(offending.size() == 3 && offending[0] == "uninstall package haiku-r1~beta5_hrev58000-1",
		"update that removes haiku and others: refused, all three listed");

	// Upgrading the system package as a dependency.
	ParsePkgmanPlan("The following changes will be made:\n  in system:\n"
		"    install package rust_bin-1.80-1 from repository RENKU System\n"
		"    upgrade package haiku-r1~beta5_hrev58000-1 to r1~beta5_hrev57000-1"
		" from repository RENKU System\n"
		"    install package haiku_loader-r1-1 from repository X\n", &plan);
	requested.clear();
	requested.push_back("rust_bin");
	offending.clear();
	FindUnsafeChanges(plan, requested, false, CompareVersions, &offending);
	Check(offending.size() == 2, "plan touching haiku and haiku_loader: refused");

	// Revert: the asked-for package goes down, nothing else does.
	ParsePkgmanPlan("The following changes will be made:\n  in system:\n"
		"    upgrade package rpainter-1.3.0-1 to 1.2.0-1 from local file\n"
		"Continue? [yes/no] (yes) : ", &plan);
	requested.clear();
	requested.push_back("rpainter");
	offending.clear();
	FindUnsafeChanges(plan, requested, false, CompareVersions, &offending);
	Check(plan.changes.size() == 1 && offending.empty(), "revert of the asked package: allowed");

	// ... but a dependency going down with it is not.
	ParsePkgmanPlan("The following changes will be made:\n  in system:\n"
		"    upgrade package rpainter-1.3.0-1 to 1.2.0-1 from local file\n"
		"    upgrade package libpng16-1.6.40-1 to 1.6.30-1 from repository Haiku\n", &plan);
	offending.clear();
	FindUnsafeChanges(plan, requested, false, CompareVersions, &offending);
	Check(offending.size() == 1, "dependency downgraded along with a revert: refused");

	// Reinstall lines (newer pkgman) are not removals.
	ParsePkgmanPlan("The following changes will be made:\n  in system:\n"
		"    reinstall package curl-8.22.0-2 from repository RENKU Apps\n", &plan);
	offending.clear();
	FindUnsafeChanges(plan, requested, false, CompareVersions, &offending);
	Check(plan.changes.size() == 1 && offending.empty(), "reinstall: allowed");

	// Uninstall: its own packages are fine, dependents are listed.
	ParsePkgmanPlan("The following changes will be made:\n  in system:\n"
		"    uninstall package rpainter-1.3.0-1\n"
		"    uninstall package rpainter_plugins-1.0-1\n", &plan);
	offending.clear();
	FindUnsafeChanges(plan, requested, true, CompareVersions, &offending);
	Check(offending.size() == 1 && offending[0] == "uninstall package rpainter_plugins-1.0-1",
		"uninstall that would also remove a dependent: that one listed");

	ParsePkgmanPlan("Nothing to do.\n", &plan);
	Check(!plan.found && plan.nothingToDo && plan.changes.empty(), "\"Nothing to do.\"");

	ParsePkgmanPlan("Encountered problems:\nproblem 1: nothing provides lib>=2\n"
		"  solution 1:\n    - do not install \"install package foo\"\n", &plan);
	Check(!plan.found && plan.changes.empty(),
		"problems: no plan (and the solution text is not read as a change)");
}


static void
TestCurlExit()
{
	Check(ClassifyCurlExit(0) == kFetchOK, "curl 0: fine");
	Check(ClassifyCurlExit(127) == kFetchNoCurl, "exit 127: no curl");
	Check(ClassifyCurlExit(126) == kFetchNoCurl, "exit 126: curl cannot run");
	Check(ClassifyCurlExit(6) == kFetchDNS, "curl 6: DNS");
	Check(ClassifyCurlExit(7) == kFetchNetwork, "curl 7: no connection");
	Check(ClassifyCurlExit(28) == kFetchNetwork, "curl 28: timeout");
	Check(ClassifyCurlExit(35) == kFetchTLS && ClassifyCurlExit(51) == kFetchTLS
		&& ClassifyCurlExit(58) == kFetchTLS && ClassifyCurlExit(60) == kFetchTLS
		&& ClassifyCurlExit(77) == kFetchTLS, "curl 35/51/58/60/77: TLS");
	Check(ClassifyCurlExit(22) == kFetchHTTP, "curl 22: HTTP error");
	Check(ClassifyCurlFailure(56, "404") == kFetchHTTP
		&& ClassifyCurlFailure(56, "000") == kFetchNetwork
		&& ClassifyCurlFailure(22, "") == kFetchHTTP
		&& ClassifyCurlFailure(6, "") == kFetchDNS,
		"curl 56 with a 404 answer: HTTP; without one: network");
	Check(ClassifyCurlExit(3) == kFetchOther && ClassifyCurlExit(-1) == kFetchOther,
		"curl 3 / killed: other");

	// What the shell really reports.
	int status;
	Run("no-such-command-rappmarket -fsS https://example.invalid/ 2>/dev/null", &status);
	Check(ClassifyCurlExit(status) == kFetchNoCurl, "a command not in PATH: no curl");
	Check(HaveCommand("sh") && !HaveCommand("no-such-command-rappmarket"),
		"HaveCommand");
	Run("curl -fsS -m 30 https://no-such-host.invalid/packages.txt >/dev/null 2>&1",
		&status);
	Check(ClassifyCurlExit(status) == kFetchDNS, "unknown host name: DNS");
}


static void
TestPlanRun()
{
	Plan plan;
	ParsePkgmanPlan("The following changes will be made:\n  in system:\n"
		"    install package rtiler-1.0-1 from repository R\n"
		"Continue? [yes/no] (yes) : \n", &plan);
	Check(plan.asked && ClassifyPlanRun(plan, 1) == kPlanListed,
		"plan answered \"n\" (exit 1): listed");

	// pkgman aborted (bash: 128 + SIGABRT) before it printed anything.
	ParsePkgmanPlan("", &plan);
	Check(ClassifyPlanRun(plan, 134) == kPlanCrashed, "Abort, no output: crashed");
	Check(ClassifyPlanRun(plan, -1) == kPlanCrashed, "shell killed: crashed");
	ParsePkgmanPlan("100% repository done\n", &plan);
	Check(ClassifyPlanRun(plan, 134) == kPlanCrashed, "Abort after progress: crashed");

	// Killed halfway through the list: not trusted.
	ParsePkgmanPlan("The following changes will be made:\n  in system:\n"
		"    install package rtiler-1.0-1 from repository R\n", &plan);
	Check(plan.found && !plan.asked && ClassifyPlanRun(plan, 139) == kPlanCrashed,
		"list cut short by a signal: crashed");

	ParsePkgmanPlan("Nothing to do.\n", &plan);
	Check(ClassifyPlanRun(plan, 0) == kPlanNothingToDo, "nothing to do");
	ParsePkgmanPlan("Encountered problems:\nproblem 1: nothing provides lib>=2\n", &plan);
	Check(ClassifyPlanRun(plan, 1) == kPlanNone, "problems, exit 1: no plan");
	ParsePkgmanPlan("", &plan);
	Check(ClassifyPlanRun(plan, 1) == kPlanNone, "no output, exit 1: no plan");
}


static void
TestAlreadyCurrent()
{
	NameVersionMap installed, available;
	installed["koreanime"] = "1.2.0-1";
	available["koreanime"] = "1.1.1-1";
	installed["rtiler"] = "1.0-1";
	available["rtiler"] = "1.0-1";
	installed["rmemo"] = "1.0-1";
	available["rmemo"] = "1.1-1";
	available["rsmb"] = "2.0-1";       // not installed
	installed["localonly"] = "3.0-1";  // not in the repository

	std::vector<std::string> requested;
	requested.push_back("koreanime");
	requested.push_back("rtiler");
	requested.push_back("rmemo");
	requested.push_back("rsmb");
	requested.push_back("localonly");
	std::vector<CurrentPackage> current;
	std::vector<std::string> remaining;
	FindAlreadyCurrent(requested, installed, available, CompareVersions,
		&current, &remaining);
	Check(current.size() == 2 && current[0].name == "koreanime"
		&& current[0].installed == "1.2.0-1" && current[0].available == "1.1.1-1"
		&& current[1].name == "rtiler",
		"installed newer than / same as the repository: taken out");
	Check(remaining.size() == 3 && remaining[0] == "rmemo" && remaining[1] == "rsmb"
		&& remaining[2] == "localonly",
		"older, not installed, or not in the repository: left to pkgman");
	Check(CompareVersions("1.10.0-1", "1.9.9-1") > 0, "1.10.0 is newer than 1.9.9");
}


static void
TestFetch(const std::string& baseURL)
{
	SignedSums sums;
	Check(FetchSignedSums(baseURL, &sums) == kSignatureOK && sums.count("repo") >= 1,
		"FetchSignedSums on the live repository");
	int curlStatus = -2;
	Check(FetchSignedSums(baseURL + "/no-such-dir", &sums, &curlStatus)
			== kSignatureDownloadFailed && MayBeHttpError(curlStatus)
			&& ClassifyCurlFailure(curlStatus, "404") == kFetchHTTP,
		"FetchSignedSums where there is no list: download failure, HTTP error");
}


static void
TestHistory()
{
	HistoryEntry entry;
	entry.time = 1765000000;
	entry.action = "update";
	entry.name = "rtiler";
	entry.from = "1.0.0-1";
	entry.to = "1.1.0-2";
	entry.result = "ok";
	std::string line = FormatHistoryLine(entry);
	Check(line == "1765000000\tupdate\trtiler\t1.0.0-1\t1.1.0-2\tok\n",
		"history line: written as tab-separated fields");

	HistoryEntry read;
	Check(ParseHistoryLine(line.substr(0, line.size() - 1), &read)
			&& read.time == 1765000000 && read.action == "update" && read.name == "rtiler"
			&& read.from == "1.0.0-1" && read.to == "1.1.0-2" && read.result == "ok",
		"history line: read back");

	HistoryEntry install;
	install.time = 5;
	install.action = "install";
	install.name = "odd\tname";
	install.to = "2-1";
	install.result = "failed";
	std::string installLine = FormatHistoryLine(install);
	Check(ParseHistoryLine(installLine.substr(0, installLine.size() - 1), &read)
			&& read.from.empty() && read.to == "2-1" && read.name == "odd name",
		"history line: empty from-version kept, tab in a field replaced");

	Check(!ParseHistoryLine("garbage", &read) && !ParseHistoryLine("", &read)
			&& !ParseHistoryLine("x1\tinstall\tp\t\t1-1\tok", &read)
			&& !ParseHistoryLine("1\tinstall\t\t\t1-1\tok", &read),
		"history line: malformed lines refused");

	std::vector<HistoryEntry> entries;
	ParseHistory("1\tinstall\ta\t\t1-1\tok\njunk\n2\tupdate\ta\t1-1\t2-1\tok\n", &entries);
	Check(entries.size() == 2 && entries[0].time == 2 && entries[1].time == 1,
		"history file: newest first, junk skipped");

	Check(CapHistory("a\nb\nc\nd\n", 2) == "c\nd\n" && CapHistory("a\nb\n", 2) == "a\nb\n",
		"history: capped to the newest lines");

	std::string work = MakeTempDir();
	std::string path = work + "/history";
	std::vector<HistoryEntry> batch;
	for (int i = 0; i < 7; i++) {
		HistoryEntry e(entry);
		e.time = 100 + i;
		batch.push_back(e);
	}
	bool ok = AppendHistory(path, batch, 5);
	std::vector<HistoryEntry> back;
	std::string text;
	ReadFile(path, &text);
	ParseHistory(text, &back);
	Check(ok && back.size() == 5 && back[0].time == 106 && back[4].time == 102,
		"AppendHistory: appends, then keeps the newest 5");
	std::vector<HistoryEntry> one(1, entry);
	one[0].time = 200;
	AppendHistory(path, one, 5);
	back.clear();
	ReadFile(path, &text);
	ParseHistory(text, &back);
	Check(back.size() == 5 && back[0].time == 200 && back[4].time == 103,
		"AppendHistory: one more, the oldest drops off");
	Check(!AppendHistory(work + "/no/such/dir/history", one), "AppendHistory: unwritable path");
	RemoveTree(work);
}


static void
TestChangelog()
{
	std::string text =
		"\xef\xbb\xbf" "Preamble, ignored\n"
		"== 1.2.0-1\n"
		"\n"
		"- History window\n"
		"- Changelogs\n"
		"\n"
		"== 1.1.0-1\r\n"
		"- Signed repository\r\n"
		"== 1.0.0-3\n"
		"- First\n"
		"==\n"
		"== 1.10.0-1\n"
		"- Future\n";
	std::vector<ChangelogEntry> entries;
	ParseChangelog(text, &entries);
	Check(entries.size() == 4 && entries[0].version == "1.2.0-1"
			&& entries[0].text == "- History window\n- Changelogs"
			&& entries[1].version == "1.1.0-1" && entries[1].text == "- Signed repository"
			&& entries[2].text == "- First\n==",
		"changelog: blocks, BOM and preamble dropped, CRLF and blank edges trimmed");

	std::vector<ChangelogEntry> newer;
	ChangelogSince(entries, "1.0.0-3", "1.2.0-1", CompareVersions, &newer);
	Check(newer.size() == 2 && newer[0].version == "1.2.0-1"
			&& newer[1].version == "1.1.0-1",
		"changelog: newer than installed, up to the latest, newest first");

	newer.clear();
	ChangelogSince(entries, "1.1.0-1", "", CompareVersions, &newer);
	Check(newer.size() == 2 && newer[0].version == "1.10.0-1"
			&& newer[1].version == "1.2.0-1",
		"changelog: no latest given, every newer entry");

	newer.clear();
	ChangelogSince(entries, "1.10.0-1", "1.10.0-1", CompareVersions, &newer);
	Check(newer.empty(), "changelog: nothing newer");

	entries.clear();
	ParseChangelog("", &entries);
	Check(entries.empty(), "changelog: empty file");
}


static void
TestSignedChangelog(const std::string& dir)
{
	Check(ChangelogListedPath("rappmarket", "") == "changelogs/rappmarket.txt"
			&& ChangelogListedPath("rappmarket_x86", "ko") == "changelogs/rappmarket_x86.ko.txt"
			&& ChangelogListedPath("lib+c-1.0", "es") == "changelogs/lib+c-1.0.es.txt",
		"signed changelog: listed path for a package, with and without a language");
	Check(ChangelogListedPath("", "").empty() && ChangelogListedPath("../repo", "").empty()
			&& ChangelogListedPath("a/b", "").empty() && ChangelogListedPath(".hidden", "").empty()
			&& ChangelogListedPath("a b", "").empty() && ChangelogListedPath("ok", "KO").empty()
			&& ChangelogListedPath("ok", "k").empty() && ChangelogListedPath("ok", "ko/x").empty(),
		"signed changelog: no path for names or languages that are not plain");

	std::string work = MakeTempDir();
	std::string file = work + "/downloaded";
	std::string body = "== 1.2.4-1\n- Signed changelogs\n\n== 1.2.3-1\n- Before\n";
	WriteFile(file, body);
	std::string hash = FileSha256(file);
	SignedSums sums;
	sums.insert(std::make_pair(std::string("changelogs/rappmarket.txt"),
		std::string("0000000000000000000000000000000000000000000000000000000000000000")));
	sums.insert(std::make_pair(std::string("changelogs/rappmarket.txt"), hash));
	std::string text = "left over";
	Check(VerifiedChangelog(sums, "changelogs/rappmarket.txt", file, &text) && text == body,
		"signed changelog: listed with its sha256 (among others): shown");
	Check(!VerifiedChangelog(sums, "changelogs/rappmarket.ko.txt", file, &text) && text.empty(),
		"signed changelog: the file under another name is not shown");
	Check(!VerifiedChangelog(sums, "", file, &text) && text.empty(),
		"signed changelog: no listed path, nothing shown");
	WriteFile(file, body + "- slipped in\n");
	Check(!VerifiedChangelog(sums, "changelogs/rappmarket.txt", file, &text) && text.empty(),
		"signed changelog: a changed file is not shown");
	Check(!VerifiedChangelog(sums, "changelogs/rappmarket.txt", work + "/missing", &text)
			&& text.empty(),
		"signed changelog: a missing file is nothing to show, not an error");
	WriteFile(file, "");
	sums.insert(std::make_pair(std::string("changelogs/empty.txt"), FileSha256(file)));
	Check(!VerifiedChangelog(sums, "changelogs/empty.txt", file, &text),
		"signed changelog: an empty file shows nothing");
	std::string big(kMaxChangelogSize + 1, 'x');
	WriteFile(file, big);
	sums.insert(std::make_pair(std::string("changelogs/big.txt"), FileSha256(file)));
	Check(!VerifiedChangelog(sums, "changelogs/big.txt", file, &text),
		"signed changelog: over 1 MiB is not shown even when listed");
	RemoveTree(work);

	// a changelog the live list names, when it names one
	std::string listed;
	if (!ReadFile(dir + "/changelog-path", &listed) || Trim(listed).empty()) {
		printf("skip  signed changelog: the live list names no changelog yet\n");
		return;
	}
	listed = Trim(listed);
	SignedSums live;
	std::string liveWork = MakeTempDir();
	VerifySumsFiles(dir + "/SHA256SUMS", dir + "/SHA256SUMS.sig", kSigningKeyPEM, liveWork,
		&live);
	Check(VerifiedChangelog(live, listed, dir + "/changelog.txt", &text) && !text.empty(),
		"signed changelog: the live repository's listed changelog verifies");
	Check(!VerifiedChangelog(live, listed + ".other", dir + "/changelog.txt", &text),
		"signed changelog: ...and not under another name");
	RemoveTree(liveWork);
}


// The repository notice: offline, with made-up lists and one signed with a
// throwaway key, so that the whole chain (signature, listed name, sha256,
// size, text) is covered without a notice on the live repository.
static void
TestNotice()
{
	Check(NoticeListedPath("") == "notice.txt" && NoticeListedPath("ko") == "notice.ko.txt"
			&& NoticeListedPath("fil") == "notice.fil.txt",
		"notice: listed path with and without a language");
	Check(NoticeListedPath("k").empty() && NoticeListedPath("KO").empty()
			&& NoticeListedPath("ko/x").empty() && NoticeListedPath("../a").empty()
			&& NoticeListedPath("abcd").empty(),
		"notice: no path for a language code that is not plain");

	Check(IsValidUtf8("plain") && IsValidUtf8("\xed\x95\x9c\xea\xb8\x80")
			&& IsValidUtf8("\xf0\x9f\x94\x91 key"),
		"notice: UTF-8 (ASCII, Korean, a 4-byte character) accepted");
	Check(!IsValidUtf8("\xc0\xaf") && !IsValidUtf8("\xed\xa0\x80")
			&& !IsValidUtf8("abc\xe2\x82") && !IsValidUtf8("\xff")
			&& !IsValidUtf8("\xf4\x90\x80\x80") && !IsValidUtf8("\xe0\x80\xaf"),
		"notice: overlong, surrogate, truncated, invalid and too-high UTF-8 refused");

	std::string work = MakeTempDir();
	std::string file = work + "/notice";
	std::string body = "\xef\xbb\xbfUpdate R AppMarket before 2027-01-31.\r\n"
		"\xec\x97\x85\xeb\x8d\xb0\xec\x9d\xb4\xed\x8a\xb8\x20\xed\x95\x98\xec\x84\xb8\xec\x9a\x94\x2e\r\n"
		"bell\x07here\n\n";
	WriteFile(file, body);
	std::string hash = FileSha256(file);
	SignedSums sums;
	sums.insert(std::make_pair(std::string("notice.txt"), hash));
	std::string text = "left over", id;
	Check(VerifiedNotice(sums, "notice.txt", file, &text, &id)
			&& text == "Update R AppMarket before 2027-01-31.\n"
				"\xec\x97\x85\xeb\x8d\xb0\xec\x9d\xb4\xed\x8a\xb8\x20\xed\x95\x98\xec\x84\xb8\xec\x9a\x94\x2e\n"
				"bell here"
			&& id == hash,
		"notice: listed: shown without BOM, CRs and control characters; id is its sha256");
	Check(!VerifiedNotice(sums, "notice.ko.txt", file, &text, &id) && text.empty() && id.empty(),
		"notice: the file under another name is not shown");
	Check(!VerifiedNotice(sums, "", file, &text), "notice: no listed path, nothing shown");
	WriteFile(file, body + "slipped in\n");
	Check(!VerifiedNotice(sums, "notice.txt", file, &text) && text.empty(),
		"notice: a changed file is not shown");
	Check(!VerifiedNotice(sums, "notice.txt", work + "/missing", &text),
		"notice: a missing file is nothing to show");
	std::string big(kMaxNoticeSize + 1, 'x');
	WriteFile(file, big);
	sums.insert(std::make_pair(std::string("notice.txt"), FileSha256(file)));
	Check(!VerifiedNotice(sums, "notice.txt", file, &text),
		"notice: over 4 KiB is not shown even when listed");
	WriteFile(file, std::string(kMaxNoticeSize, 'y'));
	sums.insert(std::make_pair(std::string("notice.txt"), FileSha256(file)));
	Check(VerifiedNotice(sums, "notice.txt", file, &text) && text.size() == kMaxNoticeSize,
		"notice: exactly 4 KiB is shown");
	WriteFile(file, "bad \xff byte");
	sums.insert(std::make_pair(std::string("notice.txt"), FileSha256(file)));
	Check(!VerifiedNotice(sums, "notice.txt", file, &text),
		"notice: not UTF-8: not shown even when listed");
	WriteFile(file, " \r\n\t\n");
	sums.insert(std::make_pair(std::string("notice.txt"), FileSha256(file)));
	Check(!VerifiedNotice(sums, "notice.txt", file, &text),
		"notice: only white space: nothing shown");

	// signed with a throwaway key: verifies only with that key
	std::string secret = work + "/throwaway.pem";
	Run("openssl genpkey -algorithm ed25519 -out " + Quote(secret) + " 2>/dev/null");
	std::string publicKey = Run("openssl pkey -in " + Quote(secret) + " -pubout 2>/dev/null");
	WriteFile(file, "Repository notice\n");
	std::string sumsPath = work + "/SHA256SUMS", sigPath = work + "/SHA256SUMS.sig";
	WriteFile(sumsPath, FileSha256(file) + "  notice.txt\n"
		"1111111111111111111111111111111111111111111111111111111111111111  repo\n");
	Run("openssl pkeyutl -sign -rawin -inkey " + Quote(secret) + " -in " + Quote(sumsPath)
		+ " 2>/dev/null | openssl base64 -A > " + Quote(sigPath) + " 2>/dev/null");
	SignedSums signedSums;
	const char* keys[] = { publicKey.c_str() };
	Check(VerifySumsWithKeys(sumsPath, sigPath, keys, 1, work, &signedSums) == kSignatureOK
			&& VerifiedNotice(signedSums, NoticeListedPath(""), file, &text)
			&& text == "Repository notice",
		"notice: in a signed list: verifies and is shown");
	Check(VerifySumsWithKeys(sumsPath, sigPath, kTrustedKeys, kTrustedKeyCount, work,
			&signedSums) == kSignatureBad && !VerifiedNotice(signedSums, "notice.txt", file, &text),
		"notice: list signed by an unknown key: refused, notice not shown");
	RemoveTree(work);
}


int
main(int argc, char** argv)
{
	if (argc != 3) {
		fprintf(stderr, "usage: %s <dir with the downloaded files> <base URL>\n",
			argv[0]);
		return 2;
	}
	TestFetch(argv[2]);
	TestSumsParsing();
	TestRepoURL();
	TestRepoTrust();
	TestPlan();
	TestPlanRun();
	TestCurlExit();
	TestAlreadyCurrent();
	TestHistory();
	TestChangelog();
	TestSignedChangelog(argv[1]);
	TestNotice();
	TestSignature(argv[1]);
	TestBackupKey();
	TestFiles(argv[1]);
	printf(sFailures == 0 ? "== PASS\n" : "== FAIL (%d)\n", sFailures);
	return sFailures == 0 ? 0 : 1;
}
