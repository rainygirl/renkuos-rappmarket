// Host-side test of DiskUsage.h: the known-paths table and its lookup, the
// package name and protection rules, measuring and clearing a scratch tree
// (symlinks are not followed), "last used", sizes, sorting and volumes.
//
//   diskusage_test <scratch-dir>
#include "../DiskUsage.h"

#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <string>

using namespace diskusage;

static int sFailures = 0;

static void
Check(bool condition, const std::string& what)
{
	printf("%s  %s\n", condition ? "ok  " : "FAIL", what.c_str());
	if (!condition)
		sFailures++;
}

static void
WriteBytes(const std::string& path, size_t count)
{
	FILE* file = fopen(path.c_str(), "wb");
	for (size_t i = 0; file != NULL && i < count; i++)
		fputc('x', file);
	if (file != NULL)
		fclose(file);
}

static bool
Exists(const std::string& path)
{
	struct stat st;
	return lstat(path.c_str(), &st) == 0;
}


static void
TestTable()
{
	for (size_t i = 0; i < kKnownAppCount; i++) {
		const KnownApp& app = kKnownApps[i];
		std::vector<std::string> names, settings, cache;
		SplitOn(app.packages, ' ', &names);
		SplitOn(app.settings, '|', &settings);
		SplitOn(app.cache, '|', &cache);
		std::string label = std::string("table: ") + app.packages;
		Check(!names.empty(), label + " has a package name");
		Check(!settings.empty() || !cache.empty(), label + " has a path");
		for (size_t j = 0; j < settings.size(); j++)
			Check(IsSafeDataPath(settings[j]), label + ": safe " + settings[j]);
		for (size_t j = 0; j < cache.size(); j++) {
			Check(IsSafeDataPath(cache[j]), label + ": safe " + cache[j]);
			// A cache is never also listed as settings.
			for (size_t k = 0; k < settings.size(); k++)
				Check(cache[j] != settings[k], label + ": cache not settings " + cache[j]);
		}
		for (size_t j = 0; j < names.size(); j++) {
			Check(ProtectionOf(names[j]) != kProtectedSystem,
				label + ": not a system package " + names[j]);
			// Each name in one entry only.
			for (size_t k = i + 1; k < kKnownAppCount; k++)
				Check(!NameListHas(kKnownApps[k].packages, names[j]),
					label + ": only once " + names[j]);
		}
	}
	// No whole folder the user keeps other things in.
	for (size_t i = 0; i < kKnownAppCount; i++) {
		std::vector<std::string> settings;
		SplitOn(kKnownApps[i].settings, '|', &settings);
		for (size_t j = 0; j < settings.size(); j++) {
			Check(settings[j] != "settings/koreanime/"
				&& settings[j] != "settings/roneseg/"
				&& settings[j].find("app_server") == std::string::npos
				&& settings[j] != "settings/system/"
				&& settings[j] != "settings/deskbar/",
				std::string("no shared folder: ") + settings[j]);
		}
	}
}


static void
TestLookUp()
{
	AppPaths paths;
	Check(LookUp("rmemo", &paths) && paths.known, "rmemo is known");
	Check(paths.settings.size() == 1 && paths.settings[0] == "settings/RMemo/",
		"rmemo: its settings folder");
	Check(paths.cache.empty(), "rmemo: no cache");
	Check(paths.signatures.size() == 2 && paths.signatures[0] == "application/x-vnd.RMemo",
		"rmemo: both signatures");

	Check(LookUp("rmemo_x86", &paths) && paths.settings.size() == 1,
		"rmemo_x86 takes rmemo's entry");
	Check(LookUp("rweather_x86", &paths) && paths.cache.size() == 1
		&& paths.cache[0] == "settings/RWeather_cache", "rweather_x86: its cache file");

	Check(LookUp("rchromium_x86", &paths), "rchromium_x86 is known");
	bool fontCache = false, profileCache = false, contentShell = false;
	for (size_t i = 0; i < paths.cache.size(); i++) {
		fontCache |= paths.cache[i] == "cache/rchromium-fontconfig/";
		profileCache |= paths.cache[i] == "settings/RChromium/Cache/";
	}
	for (size_t i = 0; i < paths.settings.size(); i++)
		contentShell |= paths.settings[i] == "settings/content_shell/";
	Check(fontCache && profileCache, "rchromium_x86: its own entry (RChromium/ profile)");
	Check(!contentShell, "rchromium_x86: no content_shell");

	Check(LookUp("rchromium", &paths), "rchromium is known");
	bool codeCache = false;
	for (size_t i = 0; i < paths.cache.size(); i++) {
		codeCache |= paths.cache[i] == "settings/content_shell/Code Cache/";
		Check(IsInside(paths.cache[i], "settings/content_shell/"),
			"rchromium cache in its profile: " + paths.cache[i]);
	}
	Check(codeCache, "rchromium: Code Cache");
	bool cookies = false;
	for (size_t i = 0; i < paths.cache.size(); i++)
		cookies |= paths.cache[i].find("Network") != std::string::npos
			|| paths.cache[i].find("Local Storage") != std::string::npos;
	Check(!cookies, "rchromium: cookies and local storage are not cache");

	Check(!LookUp("gcc", &paths) && !paths.known && paths.settings.empty(),
		"gcc: nothing guessed");
	Check(!LookUp("x86", &paths), "\"x86\" is no _x86 name");
	Check(!LookUp("", &paths), "empty name");
	Check(LookUp("rappmarket_x86", &paths) && !paths.cache.empty()
		&& paths.cache[0] == "cache/renku-doctor/", "rappmarket_x86: renku-doctor's cache");
}


static void
TestSafePaths()
{
	Check(IsSafeDataPath("settings/RMemo/"), "settings/RMemo/");
	Check(IsSafeDataPath("cache/RInstallWizard/"), "cache/RInstallWizard/");
	Check(IsSafeDataPath("settings/content_shell/Code Cache/"), "a space is fine");
	Check(!IsSafeDataPath("settings/"), "not settings/ itself");
	Check(!IsSafeDataPath("settings"), "not settings itself");
	Check(!IsSafeDataPath("cache//x"), "no empty component");
	Check(!IsSafeDataPath("cache/../settings"), "no ..");
	Check(!IsSafeDataPath("cache/./x/.."), "no . or ..");
	Check(!IsSafeDataPath("/boot/home/config/settings/x"), "relative only");
	Check(!IsSafeDataPath("packages/rmemo.hpkg"), "only settings/ and cache/");
	Check(!IsSafeDataPath("non-packaged/bin/x"), "not non-packaged");
	Check(!IsSafeDataPath(""), "not empty");

	Check(ResolveDataPath("/boot/home/config", "settings/RMemo/")
		== "/boot/home/config/settings/RMemo", "resolve a folder");
	Check(ResolveDataPath("/boot/home/config/", "settings/RWeather")
		== "/boot/home/config/settings/RWeather", "resolve a file");

	Check(FindKnownApp("rmemo") >= 0 && FindKnownApp("rmemo_x86") == FindKnownApp("rmemo"),
		"find: rmemo_x86 is rmemo's entry");
	Check(FindKnownApp("rchromium_x86") != FindKnownApp("rchromium"),
		"find: rchromium_x86 has its own");
	Check(FindKnownApp("nothing") == -1 && FindKnownApp("_x86") == -1, "find: unknown");
	Check(Overlaps("settings/RChromium/", "settings/RChromium/Cache/")
		&& Overlaps("settings/RChromium/Cache/", "settings/RChromium")
		&& !Overlaps("settings/RChromium/", "settings/rchromium/"),
		"overlaps (BFS is case-sensitive)");

	std::vector<PathSize> settings(2), cache(2);
	settings[0].relative = "settings/content_shell/"; settings[0].stats.bytes = 1000;
	settings[0].stats.newest = 50;
	settings[1].relative = "settings/RChromium/"; settings[1].stats.bytes = 10;
	cache[0].relative = "settings/content_shell/Cache/"; cache[0].stats.bytes = 700;
	cache[0].stats.newest = 90;
	cache[1].relative = "cache/fonts/"; cache[1].stats.bytes = 5;
	long long settingsBytes, cacheBytes, newest;
	SumData(settings, cache, &settingsBytes, &cacheBytes, &newest);
	Check(settingsBytes == 310 && cacheBytes == 705 && newest == 90,
		"sum: a profile's cache counted as cache only");

	Check(IsInside("settings/a/Cache/", "settings/a/"), "inside");
	Check(IsInside("settings/a", "settings/a/"), "the same folder");
	Check(!IsInside("settings/ab/Cache", "settings/a"), "a prefix is not inside");
	Check(!IsInside("settings/a", ""), "nothing is inside nothing");
}


static void
TestPackages()
{
	Check(PackageNameOf("rmemo-1.2-1-x86_64.hpkg") == "rmemo", "file name");
	Check(PackageNameOf("/boot/system/packages/rmemo_x86-1.2-1-x86_gcc2.hpkg")
		== "rmemo_x86", "path");
	Check(PackageNameOf("haiku.hpkg") == "haiku", "haiku.hpkg");
	Check(PackageNameOf("haiku_loader.hpkg") == "haiku_loader", "haiku_loader.hpkg");
	Check(PackageNameOf("rweather-1.0.3-2") == "rweather", "SYS:PACKAGE value");
	Check(PackageNameOf("rweather") == "rweather", "a bare name");

	Check(ProtectionOf("haiku") == kProtectedSystem, "haiku protected");
	Check(ProtectionOf("haiku_x86") == kProtectedSystem, "haiku_x86 protected");
	Check(ProtectionOf("haiku_loader") == kProtectedSystem, "haiku_loader protected");
	Check(ProtectionOf("haiku_devel") == kProtectedSystem, "haiku_devel protected");
	Check(ProtectionOf("haiku_x86_devel") == kProtectedSystem, "haiku_x86_devel protected");
	Check(ProtectionOf("haiku_extras") == kProtectedSystem, "haiku_extras protected");
	Check(ProtectionOf("rappmarket") == kProtectedSelf, "rappmarket is the app itself");
	Check(ProtectionOf("rappmarket_x86") == kProtectedSelf, "rappmarket_x86 too");
	Check(ProtectionOf("haikuwebkit") == kRemovable, "haikuwebkit: pkgman's plan decides");
	Check(ProtectionOf("rmemo") == kRemovable, "rmemo removable");
	Check(ProtectionOf("haikuporter") == kRemovable, "haikuporter removable");

	Check(DisplayName(0, false) == "rappmarket", "display name, primary");
	Check(DisplayName(0, true) == "rappmarket_x86", "display name, x86");
}


static void
TestTree(const std::string& scratch)
{
	std::string root = scratch + "/config";
	std::string outside = scratch + "/outside";
	mkdir(root.c_str(), 0755);
	mkdir((root + "/cache").c_str(), 0755);
	mkdir(outside.c_str(), 0755);
	WriteBytes(outside + "/big", 100000);

	std::string app = root + "/cache/App";
	mkdir(app.c_str(), 0755);
	mkdir((app + "/sub").c_str(), 0755);
	mkdir((app + "/sub/deeper").c_str(), 0755);
	WriteBytes(app + "/a", 1000);
	WriteBytes(app + "/sub/b", 2000);
	WriteBytes(app + "/sub/deeper/c", 3000);
	std::string link = app + "/link-to-outside";
	symlink((outside).c_str(), link.c_str());
	std::string linkFile = app + "/link-to-big";
	symlink((outside + "/big").c_str(), linkFile.c_str());
	struct stat linkStat, link2Stat;
	lstat(link.c_str(), &linkStat);
	lstat(linkFile.c_str(), &link2Stat);

	TreeStats stats = Measure(app);
	long long expected = 6000 + (long long)linkStat.st_size + (long long)link2Stat.st_size;
	Check(stats.exists, "measure: exists");
	Check(stats.bytes == expected, "measure: files and links themselves, not their targets");
	Check(stats.files == 5, "measure: 3 files, 2 links");
	Check(stats.newest > 0, "measure: newest change");

	TreeStats file = Measure(app + "/a");
	Check(file.exists && file.bytes == 1000 && file.files == 1, "measure a file");
	TreeStats none = Measure(app + "/missing");
	Check(!none.exists && none.bytes == 0, "measure: missing");

	RemoveResult removed = Remove(app, true);
	Check(removed.failed.empty(), "clear: no failures");
	Check(Exists(app), "clear: the folder stays");
	Check(!Exists(app + "/a") && !Exists(app + "/sub") && !Exists(link),
		"clear: its contents are gone");
	Check(Exists(outside + "/big"), "clear: a link's target is untouched");
	Check(Measure(app).bytes == 0, "clear: nothing left");

	std::string single = root + "/cache/single";
	WriteBytes(single, 10);
	removed = Remove(single, true);
	Check(!Exists(single) && removed.removed == 1, "clear a file");

	std::string whole = root + "/cache/Whole";
	mkdir(whole.c_str(), 0755);
	WriteBytes(whole + "/x", 5);
	removed = Remove(whole, false);
	Check(!Exists(whole) && removed.removed == 2, "remove a folder itself");

	removed = Remove(root + "/cache/missing", true);
	Check(removed.removed == 0 && removed.failed.empty(), "remove: missing is nothing");
}


static void
TestDeps()
{
	// As BPackageInfo::GetConfigString writes it.
	std::string text =
		"name\trmemo\n"
		"version\t1.1.0-1\n"
		"summary\t\"Notes\"\n"
		"provides\t{\n"
		"\trmemo = 1.1.0-1\n"
		"\tapp:R_Memo = 1.1.0\n"
		"}\n"
		"requires\t{\n"
		"\thaiku >= r1~beta5_hrev57937_1 base\n"
		"\tlib:libstdc++\n"
		"\t\"lib:libweird name\"\n"
		"}\n"
		"replaces\t{\n"
		"\toldmemo\n"
		"}\n";
	PackageDeps deps;
	ParsePackageInfoDeps(text, &deps);
	Check(deps.name == "rmemo", "deps: name");
	Check(deps.provides.size() == 2 && deps.provides[1] == "app:R_Memo", "deps: provides");
	Check(deps.requirements.size() == 3 && deps.requirements[0] == "haiku"
		&& deps.requirements[1] == "lib:libstdc++" && deps.requirements[2] == "lib:libweird name",
		"deps: requires, versions and quotes dropped");

	PackageDeps oneLine;
	ParsePackageInfoDeps("name foo\nrequires { bar }\nprovides cmd:foo\n", &oneLine);
	Check(oneLine.name == "foo" && oneLine.requirements.size() == 1
		&& oneLine.requirements[0] == "bar" && oneLine.provides.size() == 1,
		"deps: one-line lists");

	std::vector<PackageDeps> packages(7);
	packages[0].name = "haiku";
	packages[0].requirements.push_back("lib:libz");
	packages[0].requirements.push_back("cmd:bash");
	packages[1].name = "zlib";
	packages[1].provides.push_back("lib:libz");
	packages[2].name = "bash";
	packages[2].provides.push_back("cmd:bash");
	packages[2].requirements.push_back("lib:libncurses");
	packages[3].name = "ncurses6";
	packages[3].provides.push_back("lib:libncurses");
	packages[4].name = "rmemo";
	packages[4].requirements.push_back("haiku");
	packages[4].requirements.push_back("lib:libicu");
	packages[5].name = "icu74";
	packages[5].provides.push_back("lib:libicu");
	packages[6].name = "icu74_alt";	// a second provider of lib:libicu
	packages[6].provides.push_back("lib:libicu");
	std::vector<bool> system;
	std::vector<std::vector<std::string> > neededBy;
	AnalyzeDeps(packages, &system, &neededBy);
	Check(system[0] && system[1] && system[2], "system: haiku and what it requires");
	Check(system[3], "system: through bash, ncurses6 too");
	Check(!system[4] && !system[5] && !system[6], "system: not the apps");
	Check(neededBy[3].size() == 1 && neededBy[3][0] == "bash", "needed by: ncurses6 by bash");
	Check(neededBy[0].size() == 1 && neededBy[0][0] == "rmemo", "needed by: haiku by rmemo");
	Check(neededBy[5].empty() && neededBy[6].empty(),
		"needed by: two providers, neither blocks");
	Check(neededBy[4].empty(), "needed by: nothing needs rmemo");
}


static void
TestLastUsed()
{
	LastUsed used = ChooseLastUsed(3, 1000, 500);
	Check(used.source == kUsedRecentApps && used.rank == 3 && used.time == 1000,
		"recent apps first, with the data time");
	used = ChooseLastUsed(0, 1000, 500);
	Check(used.source == kUsedDataTime && used.time == 1000, "then the data time");
	used = ChooseLastUsed(0, 0, 500);
	Check(used.source == kUsedPackageTime && used.time == 500, "then the package file");
	used = ChooseLastUsed(0, 0, 0);
	Check(used.source == kUsedUnknown, "else unknown");

	std::string settings =
		"# Recent documents\n"
		"RecentDocument \"/boot/home/a.txt\" \"application/x-vnd.Haiku-StyledEdit\" 0\n"
		"\n"
		"# Recent applications\n"
		"RecentApp application/x-vnd.Haiku-Terminal\n"
		"RecentApp application/x-vnd.RMemo\r\n"
		"\tRecentApp application/x-vnd.rainygirl-RWeather  \n";
	Check(RecentRankInSettings(settings, "application/x-vnd.Haiku-Terminal") == 1,
		"roster settings: rank 1");
	Check(RecentRankInSettings(settings, "application/x-vnd.rmemo") == 2,
		"roster settings: any case, CR stripped");
	Check(RecentRankInSettings(settings, "application/x-vnd.rainygirl-RWeather") == 3,
		"roster settings: indented, trailing blanks");
	Check(RecentRankInSettings(settings, "application/x-vnd.Haiku-StyledEdit") == 0,
		"roster settings: documents are not apps");
	Check(RecentRankInSettings(settings, "") == 0, "roster settings: no signature");
}


static void
TestFormatAndSort()
{
	Check(FormatSize(0) == "0 B", "0 B");
	Check(FormatSize(1023) == "1023 B", "1023 B");
	Check(FormatSize(1024) == "1.0 KiB", "1.0 KiB");
	Check(FormatSize(1536) == "1.5 KiB", "1.5 KiB");
	Check(FormatSize(1048575) == "1.0 MiB", "just under 1 MiB rounds up a unit");
	Check(FormatSize(150LL * 1024 * 1024) == "150.0 MiB", "150.0 MiB");
	Check(FormatSize(5LL * 1024 * 1024 * 1024) == "5.0 GiB", "5.0 GiB");
	Check(FormatSize(-5) == "0 B", "negative");
	Check(FormatDate(0).empty(), "no date for 0");
	Check(FormatDate(1766000000).size() == 10, "a date");

	std::vector<Row> rows(4);
	rows[0].name = "small"; rows[0].packageBytes = 10;
	rows[1].name = "data"; rows[1].packageBytes = 10; rows[1].cacheBytes = 500;
	rows[2].name = "big"; rows[2].packageBytes = 400;
	rows[3].name = "abig"; rows[3].packageBytes = 300; rows[3].settingsBytes = 100;
	SortRows(&rows);
	Check(rows[0].name == "data", "sort: package and data together");
	Check(rows[1].name == "abig" && rows[2].name == "big", "sort: same size by name");
	Check(rows[3].name == "small", "sort: smallest last");
	Check(rows[0].Total() == 510, "row total");

	const long long k16TiB = 4294967295LL * 4096;
	Check(ShowVolume("bfs", "/dev/disk/scsi/0/0/0/0", true, false, 1000), "bfs shown");
	Check(!ShowVolume("packagefs", "", true, false, 1000), "packagefs not");
	Check(!ShowVolume("devfs", "", true, false, 1000), "devfs not");
	Check(!ShowVolume("bfs", "/dev/disk/x", false, false, 1000), "non-persistent not");
	Check(!ShowVolume("iso9660", "/dev/disk/atapi/0/0/raw", true, false, 0), "no capacity, not");
	// R SMB up to 0.7.0: shared, userlandfs, no device, UINT32_MAX blocks.
	Check(!ShowVolume("userlandfs", "", true, true, k16TiB), "R SMB 0.7.0 not");
	// R SMB 0.7.1: no blocks.
	Check(!ShowVolume("userlandfs", "", true, true, 0), "R SMB 0.7.1 not");
	Check(!ShowVolume("bfs", "/dev/disk/x", true, true, 1000), "shared not");
	Check(!ShowVolume("userlandfs", "", true, false, k16TiB), "FUSE without a device not");
	Check(!ShowVolume("nfs4", "server:/export", true, false, 1000), "nfs4 not");
	Check(ShowVolume("userlandfs", "/dev/disk/usb/0/0/0", true, false, 1000), "FUSE on a disk shown");
	Check(ShowVolume("fat", "/dev/disk/usb/0/0/raw", true, false, 1000), "fat shown");
}


int
main(int argc, char** argv)
{
	if (argc < 2) {
		fprintf(stderr, "usage: %s <scratch-dir>\n", argv[0]);
		return 2;
	}
	TestTable();
	TestLookUp();
	TestSafePaths();
	TestPackages();
	TestTree(argv[1]);
	TestDeps();
	TestLastUsed();
	TestFormatAndSort();
	printf("%s: %d failure(s)\n", sFailures == 0 ? "PASS" : "FAIL", sFailures);
	return sFailures == 0 ? 0 : 1;
}
