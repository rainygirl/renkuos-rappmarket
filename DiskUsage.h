// The Disk usage window's logic: which settings and cache paths belong to
// which package, how big a package and its data are, which packages may be
// offered for removal, how a cache is emptied and how "last used" is told.
//
// Only paths in kKnownApps are ever counted, cleared or deleted: each is one
// the app's own source writes (see the evidence noted on each entry), under
// the user's config folder (~/config). Nothing is guessed from a package's
// name. A path is a "cache" only if that app re-creates it by itself
// (downloaded or derived data); everything else of an app is "settings".
//
// Plain C++98, std::string and POSIX only, no Haiku API, like SafeOps.h: it
// builds with gcc2 and on a development host, where tests/diskusage_test.cpp
// runs it.
#ifndef RAPPMARKET_DISKUSAGE_H
#define RAPPMARKET_DISKUSAGE_H

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

#include <dirent.h>
#include <strings.h>
#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>

namespace diskusage {

// --- what belongs to which app ----------------------------------------------

// One app: the package names it comes as (space-separated; a "<name>_x86"
// not listed is the same app too, see LookUp), its signatures
// (space-separated; for "is it running?" and the recent apps list; empty
// for command-line tools) and its
// paths relative to ~/config, '|'-separated. A path ending in '/' is a
// folder the app owns as a whole; otherwise a file.
struct KnownApp {
	const char* packages;
	const char* signatures;
	const char* settings;
	const char* cache;
};

static const KnownApp kKnownApps[] = {
	// R AppMarket: main.cpp (RAppMarket_* in B_USER_SETTINGS_DIRECTORY),
	// doctor/renku-doctor.sh, doctor/renku-sysupdate.sh.
	{ "rappmarket rappmarket_x86", "application/x-vnd.RENKU-AppMarket",
	  "settings/RAppMarket_repos|settings/RAppMarket_notices|settings/RAppMarket_history"
	  "|settings/RAppMarket_bundles.txt|settings/renku-doctor/|settings/renku-sysupdate/",
	  "cache/renku-doctor/" },
	// R InstallWizard: src/Settings.cpp, src/Jobs.cpp (downloads).
	{ "rinstallwizard rinstallwizard_x86", "application/x-vnd.rainygirl-RInstallWizard",
	  "settings/RInstallWizard", "cache/RInstallWizard/" },
	// R Battery: rbattery.cpp (settings, health history).
	{ "rbattery", "application/x-vnd.rain-rbattery",
	  "settings/rbattery_settings|settings/rbattery_health", "" },
	// R Weather: rweather.cpp; RWeather_cache is the last good forecast.
	{ "rweather", "application/x-vnd.rainygirl-RWeather",
	  "settings/RWeather|settings/RWeather_alerts", "settings/RWeather_cache" },
	// R Memo: RMemoCommon.h (the notes and the tray item's setting).
	{ "rmemo", "application/x-vnd.RMemo application/x-vnd.RMemo-Tray",
	  "settings/RMemo/", "" },
	// R Markdown: RMarkdown.cpp.
	{ "rmarkdown", "application/x-vnd.RMarkdown", "settings/RMarkdown/", "" },
	// R Departures: src/App.cpp.
	{ "rdepartures", "application/x-vnd.rainygirl-RDepartures",
	  "settings/RDepartures_settings|settings/RDepartures_dimming", "" },
	// R WorldRadio: src/Favorites.cpp.
	{ "rworldradio", "application/x-vnd.RWorldRadio-Radio", "settings/RWorldRadio/", "" },
	// koreanime: KoreanInputMethod.cpp. Not the whole folder: its
	// disabled/ holds other input methods the package moved aside.
	{ "koreanime", "application/x-vnd.rainygirl-koreanime-setup",
	  "settings/koreanime/settings|settings/koreanime/hanja_choices", "" },
	// R SMB: src/volume/Settings.h, Manager.cpp, Watch.cpp; RSMB_servers is
	// the discovery list (src/Discovery.cpp).
	{ "rsmb", "application/x-vnd.R-SMB",
	  "settings/RSMB_volume.conf|settings/RSMB-mount.log|settings/RSMB-watch.log",
	  "settings/RSMB_servers" },
	// R Tailscale: packaging/tailscaled-service, gui/src/LocalApi.cpp (the
	// daemon's state, the node key included).
	{ "renkuos_rtailscale",
	  "application/x-vnd.rainygirl-RTailscale application/x-vnd.rainygirl-RTailscaleTray",
	  "settings/tailscale/", "" },
	// R OneSeg: src/DiagnosticWindow.cpp. Not the folder: the user's
	// firmware files go there.
	{ "roneseg", "application/x-vnd.ROneSeg", "settings/roneseg/diagnosis.txt", "" },
	// R Retina: resize/rretina_resize.cpp (not app_server's ui_scale, a
	// system setting).
	{ "rretina", "application/x-vnd.rretina", "settings/rretina_resize", "" },
	// R Chromium (arm64, x86_64): the profile is config/settings/content_shell
	// (port/port-content-shell-build.py), bookmarks and history in RChromium/,
	// the launcher's in rchromium/; the caches are those clean-profile.sh
	// removes.
	{ "rchromium", "application/x-vnd.rainygirl-RChromium application/x-vnd.rchromium-native",
	  "settings/content_shell/|settings/RChromium/|settings/rchromium/",
	  "settings/content_shell/Cache/|settings/content_shell/Code Cache/|settings/content_shell/GPUCache/|settings/content_shell/GrShaderCache/|settings/content_shell/ShaderCache/|settings/content_shell/DawnCache/|settings/content_shell/DawnGraphiteCache/|settings/content_shell/DawnWebGPUCache/|settings/content_shell/GraphiteDawnCache/" },
	// R Chromium on x86_gcc2: the profile is RChromium/ (packaging/
	// rchromium.sh --data-path); fontconfig's cache (assets/rchromium-fonts.conf).
	{ "rchromium_x86", "application/x-vnd.rainygirl-RChromium application/x-vnd.rchromium-native",
	  "settings/RChromium/|settings/rchromium/",
	  "settings/RChromium/Cache/|settings/RChromium/Code Cache/|settings/RChromium/GPUCache/|settings/RChromium/GrShaderCache/|settings/RChromium/ShaderCache/|settings/RChromium/DawnCache/|settings/RChromium/DawnGraphiteCache/|settings/RChromium/DawnWebGPUCache/|settings/RChromium/GraphiteDawnCache/|cache/rchromium-fontconfig/" }
};

static const size_t kKnownAppCount = sizeof(kKnownApps) / sizeof(kKnownApps[0]);


struct AppPaths {
	bool known;
	std::vector<std::string> signatures;
	std::vector<std::string> settings;	// relative to ~/config
	std::vector<std::string> cache;
	AppPaths() : known(false) {}
};


inline void
SplitOn(const std::string& text, char separator, std::vector<std::string>* parts)
{
	std::string part;
	for (size_t i = 0; i <= text.size(); i++) {
		if (i == text.size() || text[i] == separator) {
			if (!part.empty())
				parts->push_back(part);
			part.erase();
		} else
			part += text[i];
	}
}


// Whether `relative` (a kKnownApps path, relative to ~/config) may be
// measured, cleared or deleted: under settings/ or cache/, at least one
// level below them, no "." or ".." or empty component, no leading slash.
// A trailing '/' (a whole folder) is allowed.
inline bool
IsSafeDataPath(const std::string& relative)
{
	if (relative.empty() || relative[0] == '/')
		return false;
	std::string path(relative);
	if (path[path.size() - 1] == '/')
		path.erase(path.size() - 1);
	if (path.empty())
		return false;
	std::vector<std::string> components;
	size_t start = 0;
	while (true) {
		size_t slash = path.find('/', start);
		std::string component = path.substr(start,
			slash == std::string::npos ? std::string::npos : slash - start);
		if (component.empty() || component == "." || component == "..")
			return false;
		components.push_back(component);
		if (slash == std::string::npos)
			break;
		start = slash + 1;
	}
	if (components.size() < 2)
		return false;
	return components[0] == "settings" || components[0] == "cache";
}


inline bool
NameListHas(const char* list, const std::string& name)
{
	std::vector<std::string> names;
	SplitOn(list, ' ', &names);
	return std::find(names.begin(), names.end(), name) != names.end();
}


// The kKnownApps entry of `package`, -1 when there is none. A "<name>_x86"
// package (the gcc2 hybrid's secondary-architecture build of the same app)
// takes <name>'s entry when it has none of its own.
inline int
FindKnownApp(const std::string& package)
{
	if (package.empty())
		return -1;
	for (size_t i = 0; i < kKnownAppCount; i++) {
		if (NameListHas(kKnownApps[i].packages, package))
			return (int)i;
	}
	if (package.size() > 4 && package.compare(package.size() - 4, 4, "_x86") == 0) {
		std::string base = package.substr(0, package.size() - 4);
		for (size_t i = 0; i < kKnownAppCount; i++) {
			if (NameListHas(kKnownApps[i].packages, base))
				return (int)i;
		}
	}
	return -1;
}


// The known paths of kKnownApps[index]. Unsafe paths (IsSafeDataPath) are
// left out.
inline void
PathsOf(size_t index, AppPaths* paths)
{
	*paths = AppPaths();
	if (index >= kKnownAppCount)
		return;
	const KnownApp* found = &kKnownApps[index];
	paths->known = true;
	SplitOn(found->signatures, ' ', &paths->signatures);
	std::vector<std::string> list;
	SplitOn(found->settings, '|', &list);
	for (size_t i = 0; i < list.size(); i++) {
		if (IsSafeDataPath(list[i]))
			paths->settings.push_back(list[i]);
	}
	list.clear();
	SplitOn(found->cache, '|', &list);
	for (size_t i = 0; i < list.size(); i++) {
		if (IsSafeDataPath(list[i]))
			paths->cache.push_back(list[i]);
	}
}


// The known paths of `package` (FindKnownApp); false when it has none.
inline bool
LookUp(const std::string& package, AppPaths* paths)
{
	int index = FindKnownApp(package);
	*paths = AppPaths();
	if (index < 0)
		return false;
	PathsOf((size_t)index, paths);
	return true;
}


// The first package name of kKnownApps[index] that suits this machine: the
// "_x86" one on a gcc2 hybrid's secondary architecture (secondaryX86),
// else the first without "_x86". For a row of data left behind by an app
// that is no longer installed.
inline std::string
DisplayName(size_t index, bool secondaryX86)
{
	std::vector<std::string> names;
	SplitOn(kKnownApps[index].packages, ' ', &names);
	if (names.empty())
		return std::string();
	for (size_t i = 0; i < names.size(); i++) {
		bool x86 = names[i].size() > 4
			&& names[i].compare(names[i].size() - 4, 4, "_x86") == 0;
		if (x86 == secondaryX86)
			return names[i];
	}
	return names[0];
}


// Whether `path` is `folder` or lies inside it (both relative to ~/config,
// a trailing '/' or not): a cache folder inside a settings folder (a
// browser profile's Cache/) is counted as cache, not twice.
inline bool
IsInside(const std::string& path, const std::string& folder)
{
	std::string a(path), b(folder);
	if (!a.empty() && a[a.size() - 1] == '/')
		a.erase(a.size() - 1);
	if (!b.empty() && b[b.size() - 1] == '/')
		b.erase(b.size() - 1);
	if (b.empty())
		return false;
	return a == b || (a.size() > b.size() && a.compare(0, b.size(), b) == 0
		&& a[b.size()] == '/');
}


// ~/config + "/" + relative, without its trailing '/'.
inline std::string
ResolveDataPath(const std::string& configDir, const std::string& relative)
{
	std::string path(configDir);
	if (path.empty() || path[path.size() - 1] != '/')
		path += '/';
	path += relative;
	if (path.size() > 1 && path[path.size() - 1] == '/')
		path.erase(path.size() - 1);
	return path;
}


// --- packages -----------------------------------------------------------------

// The package name in a package file name ("rmemo-1.2-1-x86_64.hpkg", or a
// path to one) or in a versioned name as packagefs gives it in an installed
// file's SYS:PACKAGE attribute ("rmemo-1.2-1"): what comes before the first
// '-' (package names have none). "haiku.hpkg" is "haiku".
inline std::string
PackageNameOf(const std::string& fileOrVersionedName)
{
	std::string name(fileOrVersionedName);
	size_t slash = name.rfind('/');
	if (slash != std::string::npos)
		name.erase(0, slash + 1);
	if (name.size() > 5 && name.compare(name.size() - 5, 5, ".hpkg") == 0)
		name.erase(name.size() - 5);
	size_t dash = name.find('-');
	if (dash != std::string::npos)
		name.erase(dash);
	return name;
}


enum Protection {
	kRemovable = 0,
	kProtectedSystem,	// haiku, haiku_x86, haiku_loader, haiku_devel, ...
	kProtectedSelf,		// R AppMarket's own package
	kProtectedNeededBySystem	// something the system packages require
};

// Never offered for removal: the system packages -- "haiku" and every
// "haiku_<something>" (haiku_x86, haiku_loader, haiku_devel,
// haiku_x86_devel, haiku_extras, haiku_userguide, ...) -- and R AppMarket
// itself. pkgman's plan is checked before any removal as well (SafeOps.h
// refuses a plan that touches a system package or removes more than asked).
inline Protection
ProtectionOf(const std::string& package)
{
	if (package == "haiku" || package.compare(0, 6, "haiku_") == 0)
		return kProtectedSystem;
	if (package == "rappmarket" || package == "rappmarket_x86")
		return kProtectedSelf;
	return kRemovable;
}


// --- what the installed packages need --------------------------------------

// The resolvables a package provides and requires, by name (versions are
// left out), as BPackageInfo::GetConfigString writes them:
//
//   provides	{
//   	rmemo = 1.1.0
//   	app:R_Memo = 1.1.0
//   }
//   requires	{
//   	haiku >= r1~beta5_hrev57937
//   	lib:libstdc++
//   }
struct PackageDeps {
	std::string name;
	std::vector<std::string> provides;
	std::vector<std::string> requirements;
};

inline std::string
TrimBlanks(const std::string& text)
{
	size_t start = 0, end = text.size();
	while (start < end && (text[start] == ' ' || text[start] == '\t' || text[start] == '\r'))
		start++;
	while (end > start && (text[end - 1] == ' ' || text[end - 1] == '\t'
			|| text[end - 1] == '\r'))
		end--;
	return text.substr(start, end - start);
}

// The first word of a list element: its name, without quotes.
inline std::string
ResolvableName(const std::string& element)
{
	std::string text = TrimBlanks(element);
	std::string name;
	if (!text.empty() && (text[0] == '"' || text[0] == '\'')) {
		char quote = text[0];
		size_t end = text.find(quote, 1);
		return text.substr(1, end == std::string::npos ? std::string::npos : end - 1);
	}
	for (size_t i = 0; i < text.size(); i++) {
		char c = text[i];
		if (c == ' ' || c == '\t' || c == '=' || c == '<' || c == '>' || c == '!')
			break;
		name += c;
	}
	return name;
}

inline void
ParsePackageInfoDeps(const std::string& text, PackageDeps* deps)
{
	std::vector<std::string>* section = NULL;
	size_t start = 0;
	while (start <= text.size()) {
		size_t end = text.find('\n', start);
		if (end == std::string::npos)
			end = text.size();
		std::string line = TrimBlanks(text.substr(start, end - start));
		start = end + 1;
		if (section != NULL) {
			if (line == "}") {
				section = NULL;
				continue;
			}
			std::string name = ResolvableName(line);
			if (!name.empty())
				section->push_back(name);
			continue;
		}
		std::vector<std::string>* target = NULL;
		std::string rest;
		if (line.compare(0, 8, "provides") == 0) {
			target = &deps->provides;
			rest = TrimBlanks(line.substr(8));
		} else if (line.compare(0, 8, "requires") == 0) {
			target = &deps->requirements;
			rest = TrimBlanks(line.substr(8));
		} else if (line.compare(0, 4, "name") == 0 && deps->name.empty()) {
			rest = TrimBlanks(line.substr(4));
			if (!rest.empty() && rest != "{")
				deps->name = ResolvableName(rest);
			continue;
		} else
			continue;
		if (rest == "{")
			section = target;
		else if (!rest.empty() && rest[0] == '{') {
			// "{ a b }" on one line.
			std::string inner = rest.substr(1);
			size_t close = inner.find('}');
			bool closed = close != std::string::npos;
			if (closed)
				inner.erase(close);
			std::string name = ResolvableName(inner);
			if (!name.empty())
				target->push_back(name);
			if (!closed)
				section = target;
		} else if (!rest.empty()) {
			std::string name = ResolvableName(rest);
			if (!name.empty())
				target->push_back(name);
		}
	}
}


// For each package: whether the system packages (ProtectionOf ==
// kProtectedSystem) need it, directly or through others -- any package
// that provides something they require counts, even where another one
// provides it as well; and which other packages need it as the only one
// that provides what they require (uninstalling it would take them along,
// which the plan check refuses). Every package provides its own name.
inline void
AnalyzeDeps(const std::vector<PackageDeps>& packages, std::vector<bool>* systemNeeded,
	std::vector<std::vector<std::string> >* neededBy)
{
	size_t count = packages.size();
	systemNeeded->assign(count, false);
	neededBy->assign(count, std::vector<std::string>());

	// resolvable name -> the packages providing it
	std::vector<std::pair<std::string, size_t> > providers;
	for (size_t i = 0; i < count; i++) {
		providers.push_back(std::make_pair(packages[i].name, i));
		for (size_t p = 0; p < packages[i].provides.size(); p++)
			providers.push_back(std::make_pair(packages[i].provides[p], i));
	}
	std::sort(providers.begin(), providers.end());

	std::vector<size_t> queue;
	for (size_t i = 0; i < count; i++) {
		if (ProtectionOf(packages[i].name) == kProtectedSystem) {
			(*systemNeeded)[i] = true;
			queue.push_back(i);
		}
	}

	for (size_t q = 0; q < queue.size(); q++) {
		const PackageDeps& package = packages[queue[q]];
		for (size_t r = 0; r < package.requirements.size(); r++) {
			std::vector<std::pair<std::string, size_t> >::const_iterator it
				= std::lower_bound(providers.begin(), providers.end(),
					std::make_pair(package.requirements[r], (size_t)0));
			for (; it != providers.end() && it->first == package.requirements[r]; ++it) {
				if (!(*systemNeeded)[it->second]) {
					(*systemNeeded)[it->second] = true;
					queue.push_back(it->second);
				}
			}
		}
	}

	for (size_t i = 0; i < count; i++) {
		for (size_t r = 0; r < packages[i].requirements.size(); r++) {
			const std::string& wanted = packages[i].requirements[r];
			std::vector<std::pair<std::string, size_t> >::const_iterator it
				= std::lower_bound(providers.begin(), providers.end(),
					std::make_pair(wanted, (size_t)0));
			// Sorted by index within a name: the same package twice in a
			// row is one provider.
			size_t only = count;
			int providerCount = 0;
			bool selfProvides = false;
			for (; it != providers.end() && it->first == wanted; ++it) {
				if (it->second == i)
					selfProvides = true;
				else if (it->second != only) {
					providerCount++;
					only = it->second;
				}
			}
			if (selfProvides || providerCount != 1)
				continue;
			std::vector<std::string>& list = (*neededBy)[only];
			if (std::find(list.begin(), list.end(), packages[i].name) == list.end())
				list.push_back(packages[i].name);
		}
	}
	for (size_t i = 0; i < count; i++)
		std::sort((*neededBy)[i].begin(), (*neededBy)[i].end());
}


// --- sizes ------------------------------------------------------------------

struct TreeStats {
	bool exists;
	long long bytes;	// sum of st_size of every file and symlink
	long files;
	long long newest;	// newest mtime of any entry, 0 when none
	TreeStats() : exists(false), bytes(0), files(0), newest(0) {}
};


inline void
MeasureInto(const std::string& path, dev_t device, int depth, TreeStats* stats)
{
	struct stat st;
	if (lstat(path.c_str(), &st) != 0)
		return;
	if ((long long)st.st_mtime > stats->newest)
		stats->newest = (long long)st.st_mtime;
	if (!S_ISDIR(st.st_mode)) {
		stats->bytes += (long long)st.st_size;
		stats->files++;
		return;
	}
	// Not into another volume mounted below, nor deeper than any app goes.
	if (st.st_dev != device || depth > 64)
		return;
	DIR* dir = opendir(path.c_str());
	if (dir == NULL)
		return;
	std::vector<std::string> children;
	struct dirent* entry;
	while ((entry = readdir(dir)) != NULL) {
		if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
			continue;
		children.push_back(entry->d_name);
	}
	closedir(dir);
	for (size_t i = 0; i < children.size(); i++)
		MeasureInto(path + "/" + children[i], device, depth + 1, stats);
}


// The size of a file, or of everything in a folder; symlinks are counted as
// themselves, never followed.
inline TreeStats
Measure(const std::string& path)
{
	TreeStats stats;
	struct stat st;
	if (lstat(path.c_str(), &st) != 0)
		return stats;
	stats.exists = true;
	MeasureInto(path, st.st_dev, 0, &stats);
	return stats;
}


struct RemoveResult {
	long removed;
	std::vector<std::string> failed;
	RemoveResult() : removed(0) {}
};


inline void
RemoveInto(const std::string& path, dev_t device, int depth, RemoveResult* result)
{
	struct stat st;
	if (lstat(path.c_str(), &st) != 0)
		return;
	if (S_ISDIR(st.st_mode)) {
		if (st.st_dev != device || depth > 64) {
			result->failed.push_back(path);
			return;
		}
		DIR* dir = opendir(path.c_str());
		if (dir != NULL) {
			std::vector<std::string> children;
			struct dirent* entry;
			while ((entry = readdir(dir)) != NULL) {
				if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
					continue;
				children.push_back(entry->d_name);
			}
			closedir(dir);
			for (size_t i = 0; i < children.size(); i++)
				RemoveInto(path + "/" + children[i], device, depth + 1, result);
		}
		if (rmdir(path.c_str()) == 0)
			result->removed++;
		else
			result->failed.push_back(path);
		return;
	}
	if (unlink(path.c_str()) == 0)
		result->removed++;
	else
		result->failed.push_back(path);
}


// Removes a file, or everything inside a folder -- keepFolder: the folder
// itself stays, empty (a cache folder the app may expect to be there).
// Symlinks are removed as themselves, never followed; nothing on another
// volume is touched. Only for paths from LookUp, resolved with
// ResolveDataPath.
inline RemoveResult
Remove(const std::string& path, bool keepFolder)
{
	RemoveResult result;
	struct stat st;
	if (lstat(path.c_str(), &st) != 0)
		return result;
	if (!S_ISDIR(st.st_mode) || !keepFolder) {
		RemoveInto(path, st.st_dev, 0, &result);
		return result;
	}
	DIR* dir = opendir(path.c_str());
	if (dir == NULL) {
		result.failed.push_back(path);
		return result;
	}
	std::vector<std::string> children;
	struct dirent* entry;
	while ((entry = readdir(dir)) != NULL) {
		if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
			continue;
		children.push_back(entry->d_name);
	}
	closedir(dir);
	for (size_t i = 0; i < children.size(); i++)
		RemoveInto(path + "/" + children[i], st.st_dev, 1, &result);
	return result;
}


// One known path, measured.
struct PathSize {
	std::string relative;
	TreeStats stats;
};

// The settings and cache totals of one app, and the newest change in
// either. A cache folder inside a settings folder (a browser profile's
// Cache/) counts as cache only, not twice.
inline void
SumData(const std::vector<PathSize>& settings, const std::vector<PathSize>& cache,
	long long* settingsBytes, long long* cacheBytes, long long* newest)
{
	*settingsBytes = 0;
	*cacheBytes = 0;
	*newest = 0;
	for (size_t i = 0; i < settings.size(); i++) {
		*settingsBytes += settings[i].stats.bytes;
		if (settings[i].stats.newest > *newest)
			*newest = settings[i].stats.newest;
	}
	for (size_t i = 0; i < cache.size(); i++) {
		*cacheBytes += cache[i].stats.bytes;
		if (cache[i].stats.newest > *newest)
			*newest = cache[i].stats.newest;
		for (size_t j = 0; j < settings.size(); j++) {
			if (IsInside(cache[i].relative, settings[j].relative)) {
				*settingsBytes -= cache[i].stats.bytes;
				break;
			}
		}
	}
	if (*settingsBytes < 0)
		*settingsBytes = 0;
}


// Whether two known paths share anything: one is, or holds, the other.
inline bool
Overlaps(const std::string& a, const std::string& b)
{
	return IsInside(a, b) || IsInside(b, a);
}


// --- last used ----------------------------------------------------------------

enum UsedSource {
	kUsedUnknown = 0,
	kUsedRecentApps,	// in the registrar's recent apps list (rank, no time)
	kUsedDataTime,		// newest change in its settings or cache
	kUsedPackageTime	// the package file's date: installed or updated
};

struct LastUsed {
	UsedSource source;
	int rank;			// kUsedRecentApps: 1 is the app launched last
	long long time;		// kUsedDataTime/kUsedPackageTime; with
						// kUsedRecentApps the data time, if any
	LastUsed() : source(kUsedUnknown), rank(0), time(0) {}
};

// The recent apps list keeps an order but no times, so a rank wins and the
// data's newest change comes with it; without one, the newest change in
// its settings or cache (apps write their settings as they quit); without
// those, the package file's own date.
inline LastUsed
ChooseLastUsed(int recentRank, long long dataTime, long long packageTime)
{
	LastUsed used;
	if (recentRank > 0) {
		used.source = kUsedRecentApps;
		used.rank = recentRank;
		used.time = dataTime;
	} else if (dataTime > 0) {
		used.source = kUsedDataTime;
		used.time = dataTime;
	} else if (packageTime > 0) {
		used.source = kUsedPackageTime;
		used.time = packageTime;
	}
	return used;
}


// The rank of `signature` among the "RecentApp <signature>" lines of the
// registrar's settings file (~/config/settings/system/registrar/
// RosterSettings, newest first), 1-based; 0 when it is not there. Matched
// without regard to case, as the registrar does. The window asks the
// registrar itself (BRoster::GetRecentApps) and reads the file only when
// that gives nothing.
inline int
RecentRankInSettings(const std::string& settings, const std::string& signature)
{
	if (signature.empty())
		return 0;
	int rank = 0;
	size_t start = 0;
	while (start < settings.size()) {
		size_t end = settings.find('\n', start);
		if (end == std::string::npos)
			end = settings.size();
		std::string line = settings.substr(start, end - start);
		start = end + 1;
		size_t i = 0;
		while (i < line.size() && (line[i] == ' ' || line[i] == '\t'))
			i++;
		if (line.compare(i, 10, "RecentApp ") != 0)
			continue;
		std::string value = line.substr(i + 10);
		while (!value.empty() && (value[value.size() - 1] == ' '
				|| value[value.size() - 1] == '\t' || value[value.size() - 1] == '\r'))
			value.erase(value.size() - 1);
		while (!value.empty() && value[0] == ' ')
			value.erase(0, 1);
		rank++;
		if (value.size() == signature.size()
				&& strncasecmp(value.c_str(), signature.c_str(), value.size()) == 0)
			return rank;
	}
	return 0;
}


// --- rows ---------------------------------------------------------------------

struct Row {
	std::string name;
	std::string version;
	std::string file;		// the package file, empty for data left behind
	bool home;				// in ~/config/packages (pkgman -H)
	bool installed;
	Protection protection;
	long long packageBytes;
	long long packageTime;
	long long settingsBytes;
	long long cacheBytes;
	long long dataTime;
	int recentRank;
	// Installed packages that need this one as the only provider of
	// something they require (AnalyzeDeps), ", "-separated.
	std::string neededBy;
	Row()
		: home(false), installed(true), protection(kRemovable), packageBytes(0),
		  packageTime(0), settingsBytes(0), cacheBytes(0), dataTime(0),
		  recentRank(0) {}
	long long Total() const { return packageBytes + settingsBytes + cacheBytes; }
};


struct BySize {
	bool operator()(const Row& a, const Row& b) const
	{
		if (a.Total() != b.Total())
			return a.Total() > b.Total();
		return a.name < b.name;
	}
};

// Biggest first (package, settings and cache together); same size: by name.
inline void
SortRows(std::vector<Row>* rows)
{
	std::stable_sort(rows->begin(), rows->end(), BySize());
}


// "0 B", "512 B", "1.5 KiB", "12.3 MiB", "2.0 GiB": powers of 1024, one
// decimal from KiB on.
inline std::string
FormatSize(long long bytes)
{
	char buffer[64];
	if (bytes < 0)
		bytes = 0;
	if (bytes < 1024) {
		snprintf(buffer, sizeof(buffer), "%d B", (int)bytes);
		return buffer;
	}
	static const char* const kUnits[] = { "KiB", "MiB", "GiB", "TiB" };
	double value = (double)bytes / 1024.0;
	int unit = 0;
	// 1023.96 KiB would print as "1024.0 KiB": move up a unit first.
	while (value >= 1023.95 && unit < 3) {
		value /= 1024.0;
		unit++;
	}
	snprintf(buffer, sizeof(buffer), "%.1f %s", value, kUnits[unit]);
	return buffer;
}


// "2026-12-18", local time; empty for 0.
inline std::string
FormatDate(long long time)
{
	if (time <= 0)
		return std::string();
	time_t t = (time_t)time;
	struct tm local;
	if (localtime_r(&t, &local) == NULL)
		return std::string();
	char buffer[32];
	strftime(buffer, sizeof(buffer), "%Y-%m-%d", &local);
	return buffer;
}


// --- volumes ------------------------------------------------------------------

// Whether a mounted volume belongs in the free space line: a local,
// persistent file system with room in it -- not packagefs (the installed
// packages' view of the volume they live on), devfs, rootfs and the like,
// and not a network volume. Those have no size of their own: R SMB's says
// no blocks since 0.7.1 but said UINT32_MAX blocks (16 TiB) before, and
// other userlandfs (FUSE) volumes report whatever their statfs does. So a
// volume is left out when it is marked shared (B_FS_IS_SHARED), is a
// network file system, or is a userlandfs volume without a disk device.
inline bool
ShowVolume(const std::string& fsName, const std::string& deviceName,
	bool persistent, bool shared, long long capacity)
{
	if (!persistent || shared || capacity <= 0)
		return false;
	static const char* const kSkipped[] = {
		"packagefs", "devfs", "rootfs", "bindfs", "pipefs",
		"nfs", "nfs4", "cifs", "smb", "smbfs", "rsmb", "fuse", "sshfs"
	};
	for (size_t i = 0; i < sizeof(kSkipped) / sizeof(kSkipped[0]); i++) {
		if (fsName == kSkipped[i])
			return false;
	}
	if (fsName == "userlandfs" && deviceName.substr(0, 5) != "/dev/")
		return false;
	return true;
}

} // namespace diskusage

#endif // RAPPMARKET_DISKUSAGE_H
