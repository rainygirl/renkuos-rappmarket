// R AppMarket -- a thin browser/installer GUI for a set of Haiku package
// repositories, filtered to whichever ones support the architecture this
// binary was actually built for (see kRepos/CurrentArch below). It does
// not reimplement dependency resolution or download/verification: it lists
// what each matching repo's packages.txt advertises and shells out to the
// already-trusted `pkgman` and `curl` for everything that touches the
// network or the package database, the same tools a user would run by
// hand in Terminal. Before pkgman installs anything it checks the signature
// of pkgman.rainygirl.com's repositories (see SafeOps.h).
#include <Alert.h>
#include <AppFileInfo.h>
#include <Application.h>
#include <Autolock.h>
#include <Bitmap.h>
#include <Button.h>
#include <CheckBox.h>
#include <Directory.h>
#include <GroupView.h>
#include <IconUtils.h>
#include <Entry.h>
#include <File.h>
#include <Invoker.h>
#include <FindDirectory.h>
#include <LayoutBuilder.h>
#include <LayoutUtils.h>
#include <ListItem.h>
#include <ListView.h>
#include <Locker.h>
#include <MenuBar.h>
#include <MenuField.h>
#include <MenuItem.h>
#include <Message.h>
#include <Messenger.h>
#include <MimeType.h>
#include <Node.h>
#include <NodeInfo.h>
#include <Path.h>
#include <PopUpMenu.h>
#include <Roster.h>
#include <ScrollView.h>
#include <String.h>
#include <SymLink.h>
#include <StringView.h>
#include <TextControl.h>
#include <TextView.h>
#include <TranslationUtils.h>
#include <View.h>
#include <Window.h>

#include <OS.h>
#include <fs_info.h>
#include <fs_attr.h>
#include <StringList.h>
#include <package/PackageInfo.h>
#include <package/PackageInfoSet.h>
#include <package/PackageRoster.h>
#include <package/PackageVersion.h>
#include <package/RepositoryCache.h>

#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

using BPackageKit::BPackageInfo;
using BPackageKit::BPackageInfoSet;
using BPackageKit::BPackageRoster;
using BPackageKit::BPackageVersion;
using BPackageKit::BRepositoryCache;

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <stdlib.h>
#include <cstring>
#include <ctime>
#include <map>
#include <new>
#include <set>
#include <vector>

#include "Bundles.h"
#include "DiskUsage.h"
#include "DoctorReport.h"
#include "SafeOps.h"
#include "Strings.h"
using namespace rappmarket;

// Stands in for BObjectList<T, Owning> -- RENKU arm64 is built against a
// Haiku nightly new enough that BObjectList takes ownership as a second
// template argument, while the official R1 Beta 4 headers the x86_64/x86
// cross-builds use still take it as a runtime constructor bool instead (an
// upstream Haiku API change this app predates on those architectures).
// Rather than special-case two incompatible BObjectList signatures, this
// covers the handful of operations the file actually needs (add, index,
// count, remove-without-deleting, clear, sort) over a plain std::vector, and
// compiles identically everywhere.
template<class T, bool Owning = false>
class PtrList {
public:
	PtrList(int32 reserve = 8) { fItems.reserve(reserve); }
	~PtrList() { MakeEmpty(); }

	int32 CountItems() const { return (int32)fItems.size(); }
	T* ItemAt(int32 i) const { return fItems[i]; }
	void AddItem(T* item) { fItems.push_back(item); }

	// Always just detaches, whether or not this list owns its items -- the
	// same as BObjectList's own RemoveItemAt, so a caller that wants the
	// detached item deleted (or kept) does that itself either way.
	T* RemoveItemAt(int32 i)
	{
		T* item = fItems[i];
		fItems.erase(fItems.begin() + i);
		return item;
	}

	void MakeEmpty()
	{
		if (Owning) {
			for (size_t i = 0; i < fItems.size(); i++)
				delete fItems[i];
		}
		fItems.clear();
	}

	void SortItems(int (*compare)(const T*, const T*))
	{
		std::sort(fItems.begin(), fItems.end(), Less(compare));
	}

private:
	// A functor, not a lambda: the file stays C++98 so gcc2 builds it too.
	struct Less {
		Less(int (*compare)(const T*, const T*)) : fCompare(compare) {}
		bool operator()(T* a, T* b) const { return fCompare(a, b) < 0; }
		int (*fCompare)(const T*, const T*);
	};

	std::vector<T*> fItems;
};

static const char* kPackagesDir = "/boot/system/packages";

// Every repo R AppMarket knows about by default, each tagged with the one
// architecture it actually ships packages for. Haiku package repositories
// are architecture-specific (a pkgman repo URL serves one arch's hpkgs,
// never a mix), so there is no per-package arch field to filter on --
// filtering happens per-repo, against whatever architecture this binary
// was itself built for (CurrentArch below). A repo whose arch doesn't
// match is skipped entirely: never listed, never added via `pkgman
// add-repo`, never fetched.
//
// No separate display-name field: the repo's own hostname (see
// HostFromURL below) is what's shown, so the displayed tag can never
// drift from the URL that's actually being queried.
//
// `onByDefault` false: the repo is listed (under Repos, with its warning
// badge) but not used until the user turns it on, which asks first (see
// RepoWarning). Someone who already has it registered with pkgman -- an
// earlier version of this app turned every repo on -- keeps it on (see
// AppMarketWindow::_IsRepoOn).
struct RepoDef {
	const char* url;
	const char* arch; // "arm64", "x86_64", or "x86"
	bool onByDefault;
};

static const RepoDef kRepos[] = {
	{ "https://pkgman.rainygirl.com/arm64", "arm64", true },
	{ "https://pkgman.rainygirl.com/x86_64", "x86_64", true },
	{ "https://pkgman.rainygirl.com/x86_gcc2", "x86", true },
	{ "https://spritzdepot.desktoponfire.com/repo/x86_64/current", "x86_64", true },
	{ "https://kiri.sen-labs.org/x86_64", "x86_64", true },
	{ "https://software.besly.de/repo64", "x86_64", true },
	// Plain http and unsigned: off unless the user turns it on.
	{ "http://fatelk.com/repo_64", "x86_64", false },
};
static const int32 kRepoCount = sizeof(kRepos) / sizeof(kRepos[0]);

// Whether `url` is one of the compiled-in repos above -- used to keep a
// user from "adding" a repo that's already built in (a harmless no-op,
// but silently doing nothing is less confusing than silently adding a
// duplicate), and to keep the Remove Repo menu limited to repos the user
// actually added themselves (see _RebuildRemoveRepoMenu): a built-in
// repo was never meant to be removable at runtime.
static bool
IsBuiltinRepoURL(const BString& url)
{
	for (int32 i = 0; i < kRepoCount; i++) {
		if (url.ICompare(kRepos[i].url) == 0)
			return true;
	}
	return false;
}

// Just the host part of a repo URL ("pkgman.rainygirl.com" out of
// "https://pkgman.rainygirl.com/arm64") -- what gets shown as the Repo
// column/filter tag.
static BString
HostFromURL(const char* url)
{
	const char* host = strstr(url, "://");
	host = host != NULL ? host + 3 : url;
	const char* end = host;
	while (*end != '\0' && *end != '/' && *end != ':')
		end++;
	return BString(host, (int32)(end - host));
}

// The warning badge text for a repo R AppMarket cannot vouch for (see
// safeops::RepoTrust): "unsigned · http", "unsigned" or "http"; empty for
// a repo whose signature it checks.
// Off for now: no unsigned/http badges and no "use it anyway?" question.
// Turning it on brings both back (RepoWarning, _ConfirmUntrustedRepo).
static const bool kShowRepoWarnings = false;

static BString
RepoWarning(const char* url)
{
	if (!kShowRepoWarnings)
		return BString();
	int trust = safeops::RepoTrust(url);
	BString text;
	if ((trust & safeops::kRepoUnsigned) != 0)
		text << T(kRepoBadgeUnsigned);
	if ((trust & safeops::kRepoPlainHttp) != 0) {
		if (text.Length() > 0)
			text << " \xc2\xb7 ";
		text << "http";
	}
	return text;
}

// Haiku has no fat/universal binaries -- a given build of this app only
// ever runs on the architecture it was compiled for -- so the running
// architecture is known at compile time, not something to detect at
// runtime via uname(). Only the arm64 side of this is actually verified
// (see AGENTS.md); the x86_64/x86 branches exist so a future x86 build of
// this same source shows only repos that can actually serve it.
static const char*
CurrentArch()
{
#if defined(__aarch64__)
	return "arm64";
#elif defined(__x86_64__)
	return "x86_64";
#elif defined(__i386__)
	return "x86";
#else
#error "R AppMarket: unrecognized target architecture"
#endif
}

// The architecture suffix of this build's .hpkg filenames. Same as
// CurrentArch() except on x86, which runs on a gcc2 hybrid whose repos
// name every package (secondary-arch _x86 ones included) "-x86_gcc2.hpkg".
static const char*
PackageArch()
{
	return strcmp(CurrentArch(), "x86") == 0 ? "x86_gcc2" : CurrentArch();
}

static const uint32 kMsgRefreshDone = 'RFsh';
static const uint32 kMsgOpDone = 'ROpD';
static const uint32 kMsgAction = 'RAct';
static const uint32 kMsgSelectionChanged = 'RSel';
static const uint32 kMsgFilterChanged = 'RFlt';
static const uint32 kMsgSortChanged = 'RSrt';
static const uint32 kMsgSearchChanged = 'RSch';
static const uint32 kMsgIconDone = 'RIcn';
static const uint32 kMsgShowAddRepo = 'RAdS';
static const uint32 kMsgAddRepo = 'RAdd';
static const uint32 kMsgRemoveRepo = 'RRmv';
static const uint32 kMsgToggleRepo = 'RTgl';
static const uint32 kMsgToggleRepoConfirm = 'RTgC';
static const uint32 kMsgAddRepoTrusted = 'RAdT';
static const uint32 kMsgInstallLog = 'RInL';
static const uint32 kMsgStatusDone = 'RStD';
static const uint32 kMsgUpdateAll = 'RUpA';
static const uint32 kMsgCheckUpdates = 'RChk';
static const uint32 kMsgBundle = 'RBnd';
static const uint32 kMsgBundleConfirm = 'RBnC';
static const uint32 kMsgRevert = 'RRvt';
static const uint32 kMsgRevertConfirm = 'RRvC';
static const uint32 kMsgShowHistory = 'RHis';
static const uint32 kMsgHistoryChanged = 'RHCh';
static const uint32 kMsgHistoryLoad = 'RHLd';
static const uint32 kMsgHistorySelect = 'RHSl';
static const uint32 kMsgHistoryRevert = 'RHRv';
static const uint32 kMsgHistoryRevertConfirm = 'RHRC';
static const uint32 kMsgChangelogDone = 'RClD';
static const uint32 kMsgScreenshotDone = 'RScD';
static const uint32 kMsgShowDoctor = 'RDoc';
static const uint32 kMsgDoctorRun = 'RDRn';
static const uint32 kMsgDoctorLine = 'RDLn';
static const uint32 kMsgDoctorDone = 'RDDn';
static const uint32 kMsgDoctorSelect = 'RDSl';
static const uint32 kMsgDoctorFix = 'RDFx';
static const uint32 kMsgDoctorFixConfirm = 'RDFC';
static const uint32 kMsgDoctorIgnore = 'RDIg';
static const uint32 kMsgDoctorIgnoreConfirm = 'RDIC';
static const uint32 kMsgDoctorActivate = 'RDAc';

// What a pkgman job does (InstallJob::kind, PackageItem's busy state).
// kJobRevert installs an older package file the system kept (see
// FindOlderPackages).
enum JobKind { kJobInstall, kJobUninstall, kJobUpdate, kJobRevert };

// The Show: filter.
enum ShowMode { kShowAllPackages, kShowInstalledPackages, kShowUpdatablePackages };

// Above this, the icon prefetch skips downloading a package's .hpkg at
// all -- the point is a quick icon, not a way to pre-fetch large
// packages. Checked via a HEAD request before the real download.
static const off_t kMaxIconFetchSize = 10 * 1024 * 1024;

// Every package's icon is fetched in the background right after a
// refresh (see _QueueIconFetches), not just the selected one -- but all
// 28-ish of them at once reproduced the exact pile-up that used to
// starve a single selected fetch (see the old debounce this replaced).
// Capping how many of the real .hpkg downloads run concurrently keeps
// the rest queued instead of all competing at once.
static const int32 kMaxConcurrentIconFetches = 3;

// Upper bound on how many rows _RebuildVisibleList() ever hands to
// fListView at once -- see its own comment for why.
static const int32 kMaxVisiblePackages = 200;

enum SortMode { kSortByPackage, kSortByRepoName };

// Runs a shell command and returns its stdout, trimmed of a trailing
// newline. Used only for the fixed, non-user-controlled commands below --
// never with package names or other external input interpolated unquoted.
static BString
RunCaptured(const char* command)
{
	BString result;
	FILE* pipe = popen(command, "r");
	if (pipe == NULL)
		return result;
	char buf[4096];
	size_t n;
	while ((n = fread(buf, 1, sizeof(buf), pipe)) > 0)
		result.Append(buf, (int32)n);
	pclose(pipe);
	return result;
}

// For the shell, in single quotes.
static BString
ShellQuote(const BString& text)
{
	BString quoted(text);
	quoted.ReplaceAll("'", "'\\''");
	quoted.Prepend("'");
	quoted.Append("'");
	return quoted;
}


// Why a `curl -f` of `url` failed, in words (a kCause* string), from its
// exit status as safeops::Run reports it. For an HTTP error the server is
// asked once more, for the status code.
static BString
DescribeCurlFailure(int status, const BString& url)
{
	std::string code;
	if (safeops::MayBeHttpError(status)) {
		std::string cmd("curl -sS -o /dev/null -w '%{http_code}' ");
		cmd += safeops::Quote(url.String());
		cmd += " < /dev/null 2>/dev/null";
		code = safeops::Trim(safeops::Run(cmd));
	}
	BString number;
	number << status;
	switch (safeops::ClassifyCurlFailure(status, code)) {
		case safeops::kFetchNoCurl:
			return T(kCauseNoCurl);
		case safeops::kFetchDNS:
			return T(kCauseDNS);
		case safeops::kFetchTLS:
			return T(kCauseTLS);
		case safeops::kFetchNetwork:
			return T(kCauseNetwork);
		case safeops::kFetchHTTP:
			return TF(kCauseHTTP, atoi(code.c_str()) > 0 ? code.c_str() : "?");
		default:
			return TF(kCauseOther, number.String());
	}
}

static bool
IsPackageInstalled(const BString& name)
{
	BDirectory dir(kPackagesDir);
	if (dir.InitCheck() != B_OK)
		return false;

	BString prefix(name);
	prefix << "-";

	BEntry entry;
	char entryName[B_FILE_NAME_LENGTH];
	dir.Rewind();
	while (dir.GetNextEntry(&entry) == B_OK) {
		if (entry.GetName(entryName) != B_OK)
			continue;
		if (strncmp(entryName, prefix.String(), prefix.Length()) == 0)
			return true;
	}
	return false;
}

// `pkgman add-repo` on a URL it already has registered asks an interactive
// "overwrite? [yes/no]" question instead of just succeeding -- with no tty
// attached (this runs via popen()), that prompt reads EOF forever and the
// process never exits, hanging this whole refresh. `pkgman list-repos`
// prints each repo's base-url, so checking that first avoids ever calling
// add-repo on a URL it already knows about.
static bool
IsRepoKnown(const char* url)
{
	BString listing = RunCaptured("pkgman list-repos 2>/dev/null");
	return listing.FindFirst(url) >= 0;
}

// The UI scale (Appearance's font size, which follows the display's pixel
// density on a HiDPI screen): 1 at the standard 12 pt plain font, 2 at 24 pt.
// Every size in pixels below is multiplied by it, or a Retina display draws
// text twice as large in a window, columns and icons sized for 1x, and the
// list and the description panel clip.
static float
UIScale()
{
	return std::max(1.0f, be_plain_font->Size() / 12.0f);
}


// Scaled pixels.
static float
Px(float pixels)
{
	return roundf(pixels * UIScale());
}


static rgb_color
MakeColor(uint8 red, uint8 green, uint8 blue)
{
	rgb_color color;
	color.red = red;
	color.green = green;
	color.blue = blue;
	color.alpha = 255;
	return color;
}


// The red warning pill RepoWarning's text is drawn in (package rows, the
// repo filter, the Repos menu), in `font` scaled down a little. Measured
// with WarningBadgeWidth first, so what is drawn beside it can make room.
static void
WarningBadgeFont(const BFont& font, BFont* badgeFont)
{
	*badgeFont = font;
	badgeFont->SetSize(font.Size() * 0.8f);
}

static float
WarningBadgeWidth(const BFont& font, const BString& text)
{
	if (text.Length() == 0)
		return 0.0f;
	BFont badgeFont;
	WarningBadgeFont(font, &badgeFont);
	return ceilf(badgeFont.StringWidth(text.String())) + Px(12);
}

// Draws the pill with its left edge at `left`, centered on `centerY`;
// leaves the view's font and colors as they were.
static void
DrawWarningBadge(BView* view, const BFont& font, const BString& text, float left,
	float centerY)
{
	if (text.Length() == 0)
		return;
	BFont oldFont;
	view->GetFont(&oldFont);
	rgb_color oldHigh = view->HighColor();
	rgb_color oldLow = view->LowColor();

	BFont badgeFont;
	WarningBadgeFont(font, &badgeFont);
	font_height fh;
	badgeFont.GetHeight(&fh);
	float height = ceilf(fh.ascent + fh.descent) + Px(4);
	BRect rect(left, centerY - height / 2.0f, left + WarningBadgeWidth(font, text),
		centerY + height / 2.0f);
	rgb_color fill = MakeColor(198, 40, 40);
	view->SetHighColor(fill);
	view->FillRoundRect(rect, height / 2.0f, height / 2.0f);
	view->SetFont(&badgeFont);
	view->SetHighColor(MakeColor(255, 255, 255));
	view->SetLowColor(fill);
	view->DrawString(text.String(), BPoint(rect.left + Px(6),
		rect.top + (height - (fh.ascent + fh.descent)) / 2.0f + fh.ascent));

	view->SetFont(&oldFont);
	view->SetHighColor(oldHigh);
	view->SetLowColor(oldLow);
}

// A menu item for a repo: its host, then RepoWarning's pill when it has
// one. Label() stays the bare host, which is what the repo filter matches
// rows against.
class RepoMenuItem : public BMenuItem {
public:
	RepoMenuItem(const char* host, const char* url, BMessage* message)
		:
		BMenuItem(host, message),
		fWarning(RepoWarning(url))
	{
	}

protected:
	void GetContentSize(float* width, float* height)
	{
		BMenuItem::GetContentSize(width, height);
		if (fWarning.Length() > 0 && Menu() != NULL) {
			BFont font;
			Menu()->GetFont(&font);
			*width += Px(8) + WarningBadgeWidth(font, fWarning);
		}
	}

	void DrawContent()
	{
		BMenuItem::DrawContent();
		BMenu* menu = Menu();
		if (fWarning.Length() == 0 || menu == NULL)
			return;
		BFont font;
		menu->GetFont(&font);
		font_height fh;
		font.GetHeight(&fh);
		BPoint where = ContentLocation();
		float left = where.x + font.StringWidth(Label()) + Px(8);
		DrawWarningBadge(menu, font, fWarning, left,
			where.y + (fh.ascent + fh.descent) / 2.0f);
	}

private:
	BString fWarning;
};

// How wide the "Repo" column is drawn. Package names never overlap it,
// regardless of how the BListView itself is resized -- this is a fixed
// two-column layout, not something that reflows.
#define kRepoColumnWidth Px(280.0f)

// The actual resolution a package's icon is fetched at (see
// IconThreadFunc) -- shared between the detail panel's own preview and
// each row's smaller copy of the same bitmap. A row never draws its icon
// larger than this: scaling a 48x48 bitmap down to a small row icon
// looks fine, scaling it up past its native resolution would just blur.
#define kIconPreviewSize Px(48.0f)

static BBitmap* GenericPackageIcon();

// A two-line row's height depends on the view's actual font -- there's
// no single fixed pixel count that works both at a normal desktop font
// size and at the much larger font this port's own HiDPI test guest
// turned out to be running (24pt, not whatever ordinary desktop size was
// assumed here first): a hardcoded height clipped the second line
// (shortdesc) off the bottom of every row, under a font that size, with
// nothing visibly wrong except the description simply never appearing.
// Computed once here from font_height so Update() (which sets the row's
// actual height) and DrawItem() (which lays out both lines inside it)
// never disagree about how tall a row needs to be.
static float
ComputeRowHeight(const font_height& fh)
{
	float nameLine = ceilf(fh.ascent + fh.descent + fh.leading);
	float descLine = ceilf((fh.ascent + fh.descent) * 0.85f);
	return 10.0f + nameLine + 3.0f + descLine;
}

// A two-line row: an icon, the package name (plus an "(installed)"
// suffix) on the first line, and a truncated one-line blurb (see
// PackageItem::fShortDesc) on the second -- plus the repo name in its
// own column, vertically centered against the full two-line height, with
// a vertical rule between them. BStringItem can't do any of this -- it
// is exactly one string -- so this draws itself directly instead of just
// holding display text.
//
// An earlier version had no per-row icon at all: a prior placeholder
// drew this app's own icon on every row, which just read as "the same
// fake icon repeated 28 times" -- worse than none. Real per-package
// icons only became practical once they were fetched proactively for
// the whole list right after a refresh (_QueueIconFetches) instead of
// one at a time, lazily, per selection. A package with no icon of its
// own (a library, a command-line tool) shows the system's package icon
// (GenericPackageIcon) rather than a gap: that one says "a package", not
// "this app".
class PackageItem : public BListItem {
public:
	PackageItem(const BString& name, const BString& repo,
		const BString& repoUrl, bool installed, const BString& shortDesc,
		const BString& fullDesc)
		:
		BListItem(),
		fName(name),
		fRepo(repo),
		fRepoUrl(repoUrl),
		fRepoWarning(RepoWarning(repoUrl.String())),
		fShortDesc(shortDesc),
		fFullDesc(fullDesc),
		fRevertHome(false),
		fDownloadSize(-1),
		fInstalled(installed),
		fIcon(NULL),
		fBusy(false),
		fBusyKind(kJobInstall),
		fButtonRect(),
		fUpdateRect(),
		fHovered(false)
	{
	}

	~PackageItem()
	{
		delete fIcon;
	}

	const BString& PackageName() const { return fName; }
	const BString& Repo() const { return fRepo; }
	const BString& RepoUrl() const { return fRepoUrl; }
	const BString& ShortDescription() const { return fShortDesc; }
	const BString& FullDescription() const { return fFullDesc; }
	bool Installed() const { return fInstalled; }
	void SetInstalled(bool installed) { fInstalled = installed; }

	// Set from the package kit (see StatusThreadFunc): the installed version
	// and, when a repo has a newer one, that version (empty otherwise).
	const BString& InstalledVersion() const { return fInstalledVersion; }
	const BString& LatestVersion() const { return fLatestVersion; }
	void SetVersions(const BString& installed, const BString& latest)
	{
		fInstalledVersion = installed;
		fLatestVersion = latest;
	}
	bool HasUpdate() const { return fInstalled && fLatestVersion.Length() > 0; }

	// The first URL of the package's info (its homepage), and the size of its
	// file in the repository (-1 while unknown; see IconThreadFunc).
	const BString& Homepage() const { return fHomepage; }
	void SetHomepage(const BString& url) { fHomepage = url; }
	off_t DownloadSize() const { return fDownloadSize; }
	void SetDownloadSize(off_t size) { fDownloadSize = size; }

	// An older version the system kept (see FindOlderPackages): its file,
	// its version, the version installed now, and whether the package is
	// the user's. Empty path: nothing to revert to.
	const BString& RevertPath() const { return fRevertPath; }
	const BString& RevertVersion() const { return fRevertVersion; }
	const BString& RevertFrom() const { return fRevertFrom; }
	bool RevertHome() const { return fRevertHome; }
	void SetRevert(const BString& path, const BString& version, const BString& from,
		bool home)
	{
		fRevertPath = path;
		fRevertVersion = version;
		fRevertFrom = from;
		fRevertHome = home;
	}

	// Owns whatever bitmap it's handed (deletes the previous one first).
	BBitmap* Icon() const { return fIcon; }
	void SetIcon(BBitmap* icon)
	{
		delete fIcon;
		fIcon = icon;
	}

	// Set while this row's own install/uninstall job is in flight (see
	// AppMarketWindow::_StartJob/_HandleOpDone) -- shows a "..."
	// label on this row's button instead of Install/Uninstall and makes it
	// unclickable. sButtonsEnabled is separate and global: pkgman isn't
	// safe to run twice concurrently against the same package database,
	// so every row's button is disabled while *any* row has a job running,
	// not just the one that started it.
	bool IsBusy() const { return fBusy; }
	void SetBusy(bool busy, JobKind kind)
	{
		fBusy = busy;
		fBusyKind = kind;
	}
	bool IsButtonClickable() const { return sButtonsEnabled && !fBusy; }

	// Whether the pointer is currently over this row's button -- see
	// PackageListView::MouseMoved, the only thing that sets this.
	bool IsHovered() const { return fHovered; }
	void SetHovered(bool hovered) { fHovered = hovered; }

	// Recomputed on every DrawItem() -- a row has to have been drawn at
	// least once (true by the time a user could have clicked it) for this
	// to be meaningful. Lets PackageListView::MouseDown hit-test the exact
	// same rect DrawItem just painted, without duplicating its font-metric
	// math.
	BRect ButtonRect() const { return fButtonRect; }
	// The Update button left of it; invalid when there is no update.
	BRect UpdateButtonRect() const { return fUpdateRect; }

	static bool sButtonsEnabled;

	void Update(BView* owner, const BFont* font)
	{
		BListItem::Update(owner, font);
		font_height fh;
		font->GetHeight(&fh);
		SetHeight(ComputeRowHeight(fh));
	}

	void DrawItem(BView* owner, BRect frame, bool complete)
	{
		rgb_color background = IsSelected()
			? ui_color(B_LIST_SELECTED_BACKGROUND_COLOR)
			: ui_color(B_LIST_BACKGROUND_COLOR);
		owner->SetLowColor(background);
		owner->SetHighColor(background);
		owner->FillRect(frame);

		rgb_color textColor = IsSelected()
			? ui_color(B_LIST_SELECTED_ITEM_TEXT_COLOR)
			: ui_color(B_LIST_ITEM_TEXT_COLOR);

		BFont font;
		owner->GetFont(&font);
		font_height fh;
		font.GetHeight(&fh);

		// Shared by the repo column and the description line below the
		// name -- both are secondary text, drawn smaller than the name.
		BFont smallFont(font);
		smallFont.SetSize(font.Size() * 0.85f);
		font_height sfh;
		smallFont.GetHeight(&sfh);

		// The name is the one thing on a row meant to stand out, so it's
		// drawn bold; everything else (repo, description) stays regular
		// weight at or below the base size.
		BFont boldFont(font);
		boldFont.SetFace(B_BOLD_FACE);
		font_height bdfh;
		boldFont.GetHeight(&bdfh);

		// Repo column, vertically centered against the full (two-line)
		// row height -- truncated with an ellipsis rather than widening
		// the column to fit, since the tag is now a full hostname (see
		// HostFromURL) and an unusually long one should clip instead of
		// pushing into the package column.
		owner->SetFont(&smallFont);
		owner->SetHighColor(textColor);
		owner->SetLowColor(background);
		// A repo R AppMarket cannot vouch for gets its warning pill under
		// the host (see RepoWarning), the two centered together.
		BString repoText(fRepo);
		owner->TruncateString(&repoText, B_TRUNCATE_END,
			kRepoColumnWidth - Px(8));
		float repoTextHeight = sfh.ascent + sfh.descent;
		float blockHeight = repoTextHeight;
		if (fRepoWarning.Length() > 0)
			blockHeight += Px(4) + repoTextHeight;
		float repoBaseline = frame.top
			+ (frame.Height() - blockHeight) / 2.0f + sfh.ascent;
		owner->DrawString(repoText.String(), BPoint(frame.left + Px(6), repoBaseline));
		if (fRepoWarning.Length() > 0) {
			DrawWarningBadge(owner, smallFont, fRepoWarning, frame.left + Px(6),
				repoBaseline + sfh.descent + Px(4) + repoTextHeight / 2.0f);
		}
		owner->SetFont(&font);

		rgb_color ruleColor = tint_color(background, B_DARKEN_1_TINT);
		owner->SetHighColor(ruleColor);
		owner->StrokeLine(
			BPoint(frame.left + kRepoColumnWidth, frame.top),
			BPoint(frame.left + kRepoColumnWidth, frame.bottom));

		// Capped at the icon's own native resolution (kIconPreviewSize) --
		// past that it would just be upscaled and blurry, not sharper.
		float iconSize = frame.Height() - Px(8);
		if (iconSize > kIconPreviewSize)
			iconSize = kIconPreviewSize;

		float iconX = frame.left + kRepoColumnWidth + Px(8);
		BBitmap* icon = fIcon != NULL ? fIcon : GenericPackageIcon();
		if (icon != NULL) {
			float iconY = frame.top + (frame.Height() - iconSize) / 2.0f;
			owner->SetDrawingMode(B_OP_ALPHA);
			owner->DrawBitmap(icon, icon->Bounds(), BRect(iconX, iconY,
				iconX + iconSize - 1, iconY + iconSize - 1));
			owner->SetDrawingMode(B_OP_COPY);
		}

		// The Install/Uninstall button sits on the right edge of the row --
		// measured here, before maxTextWidth below, so the name/description
		// text truncates to leave room for it instead of running underneath.
		// Sized from the longer of "Install"/"Uninstall" (not whichever one
		// this row happens to need right now) so the button's width -- and
		// therefore how much text space is reserved for it -- never changes
		// between an install and its own eventual uninstall; drawn in the
		// same smallFont as the repo/description text for consistency.
		BString installLabel(T(kInstall));
		BString uninstallLabel(T(kUninstall));
		BString updateLabel(T(kUpdate));
		owner->SetFont(&smallFont);
		float buttonTextWidth = std::max(owner->StringWidth(installLabel.String()),
			owner->StringWidth(uninstallLabel.String()));
		buttonTextWidth = std::max(buttonTextWidth,
			owner->StringWidth(updateLabel.String()));
		owner->SetFont(&font);

		float buttonHeight = ceilf(sfh.ascent + sfh.descent) + Px(10);
		float buttonWidth = buttonTextWidth + Px(32);
		if (buttonWidth < Px(70))
			buttonWidth = Px(70);

		float buttonRight = frame.right - Px(10);
		float buttonTop = frame.top + (frame.Height() - buttonHeight) / 2.0f;
		fButtonRect = BRect(buttonRight - buttonWidth, buttonTop, buttonRight,
			buttonTop + buttonHeight);

		// An installed package with a newer version in a repo gets a second,
		// orange Update button to the left of Uninstall.
		bool hasUpdate = HasUpdate();
		float buttonsWidth = buttonWidth;
		if (hasUpdate) {
			fUpdateRect = fButtonRect;
			fUpdateRect.OffsetBy(-(buttonWidth + Px(8)), 0);
			buttonsWidth += buttonWidth + Px(8);
		} else
			fUpdateRect = BRect();

		float textX = iconX + kIconPreviewSize + Px(8);
		float maxTextWidth = frame.right - textX - Px(6) - (buttonsWidth + Px(14));

		// The "installed" badge is a small rounded pill drawn after the
		// name, not appended as "(installed)" text -- measured first (in
		// its own smaller font) so the name can be truncated to leave
		// room for it rather than the two overlapping.
		BString badgeLabel;
		float badgeWidth = 0.0f, badgeHeight = 0.0f;
		BFont badgeFont(font);
		font_height bfh;
		if (fInstalled) {
			badgeFont.SetSize(font.Size() * 0.7f);
			badgeFont.GetHeight(&bfh);
			badgeLabel = T(hasUpdate ? kUpdateBadge : kInstalled);
			owner->SetFont(&badgeFont);
			badgeWidth = owner->StringWidth(badgeLabel.String()) + 16.0f;
			badgeHeight = ceilf(bfh.ascent + bfh.descent) + 8.0f;
			owner->SetFont(&font);
		}

		owner->SetFont(&boldFont);
		owner->SetHighColor(textColor);
		owner->SetLowColor(background);
		BString nameText(fName);
		owner->TruncateString(&nameText, B_TRUNCATE_END,
			maxTextWidth - (fInstalled ? badgeWidth + 8.0f : 0.0f));
		float nameBaseline = frame.top + 5.0f + bdfh.ascent;
		owner->DrawString(nameText.String(), BPoint(textX, nameBaseline));
		owner->SetFont(&font);

		if (fInstalled) {
			rgb_color badgeBackground = hasUpdate
				? MakeColor(245, 124, 0) : MakeColor(76, 175, 80);
			rgb_color badgeTextColor = MakeColor(255, 255, 255);

			float nameLineCenter = frame.top + 5.0f + (bdfh.ascent + bdfh.descent) / 2.0f;
			float badgeLeft = textX + boldFont.StringWidth(nameText.String()) + 8.0f;
			float badgeTop = nameLineCenter - badgeHeight / 2.0f;
			BRect badgeRect(badgeLeft, badgeTop,
				badgeLeft + badgeWidth, badgeTop + badgeHeight);

			owner->SetHighColor(badgeBackground);
			owner->FillRoundRect(badgeRect, badgeHeight / 2.0f, badgeHeight / 2.0f);

			owner->SetFont(&badgeFont);
			owner->SetHighColor(badgeTextColor);
			owner->SetLowColor(badgeBackground);
			float badgeBaseline = badgeTop
				+ (badgeHeight - (bfh.ascent + bfh.descent)) / 2.0f + bfh.ascent;
			owner->DrawString(badgeLabel.String(), BPoint(badgeLeft + 8.0f, badgeBaseline));
			owner->SetFont(&font);
			owner->SetLowColor(background);
		}

		// With an update, the second line starts "1.0.0-4 -> 1.0.0-9 . ".
		BString secondLine(fShortDesc);
		if (hasUpdate) {
			BString versions(fInstalledVersion);
			versions << " \xe2\x86\x92 " << fLatestVersion;
			if (secondLine.Length() > 0)
				versions << "  \xc2\xb7  " << secondLine;
			secondLine = versions;
		}
		if (secondLine.Length() > 0) {
			owner->SetFont(&smallFont);

			// A muted version of the text color, blended toward the
			// background rather than just darkened, so it stays legible
			// whether the row is selected or not.
			rgb_color descColor;
			descColor.red = (uint8)((textColor.red + background.red) / 2);
			descColor.green = (uint8)((textColor.green + background.green) / 2);
			descColor.blue = (uint8)((textColor.blue + background.blue) / 2);
			descColor.alpha = 255;
			owner->SetHighColor(descColor);
			owner->SetLowColor(background);

			BString descText(secondLine);
			owner->TruncateString(&descText, B_TRUNCATE_END, maxTextWidth);
			float descBaseline = nameBaseline + bdfh.descent + 3.0f + sfh.ascent;
			owner->DrawString(descText.String(), BPoint(textX, descBaseline));

			owner->SetFont(&font);
		}

		// The button itself, in the slot reserved for it above. Red for
		// Uninstall, blue for Install, matching no particular Haiku
		// convention -- there isn't one for this -- just picked to read as
		// "stop"/"go" at a glance. Greyed out and unclickable (see
		// IsButtonClickable) either for this one specific row, while its
		// own job is running (shows "Installing..."/"Removing..." instead
		// of its usual label), or for every row at once while some other
		// row's job is running -- pkgman isn't safe to invoke twice
		// concurrently against the same package database.
		BString buttonLabel = fInstalled ? uninstallLabel : installLabel;
		if (fBusy && fBusyKind == kJobInstall)
			buttonLabel = T(kInstallingShort);
		else if (fBusy && fBusyKind == kJobUninstall)
			buttonLabel = T(kRemovingShort);
		else if (fBusy && fBusyKind == kJobRevert)
			buttonLabel = T(kRevertingShort);

		bool clickable = sButtonsEnabled && !fBusy;
		if (hasUpdate) {
			_DrawButton(owner, fUpdateRect,
				fBusy && fBusyKind == kJobUpdate ? T(kUpdatingShort) : T(kUpdate),
				clickable ? MakeColor(245, 124, 0) : tint_color(background, B_DARKEN_2_TINT),
				clickable ? MakeColor(255, 255, 255) : tint_color(background, B_DARKEN_4_TINT),
				smallFont, sfh);
			owner->SetFont(&font);
			owner->SetLowColor(background);
		}

		owner->SetFont(&smallFont);
		float buttonLabelWidth = owner->StringWidth(buttonLabel.String());

		rgb_color buttonFill, buttonTextColor;
		if (!clickable) {
			buttonFill = tint_color(background, B_DARKEN_2_TINT);
			buttonTextColor = tint_color(background, B_DARKEN_4_TINT);
		} else if (fInstalled) {
			// Uninstall stays a neutral grey until the pointer is actually
			// over it (see PackageListView::MouseMoved) -- red only shows
			// up right as the user is about to click the destructive
			// action, not just because the row happens to be installed.
			buttonFill = fHovered ? MakeColor(198, 40, 40) : MakeColor(158, 158, 158);
			buttonTextColor = MakeColor(255, 255, 255);
		} else {
			buttonFill = MakeColor(33, 150, 243);
			buttonTextColor = MakeColor(255, 255, 255);
		}

		owner->SetHighColor(buttonFill);
		owner->FillRoundRect(fButtonRect, 4.0f, 4.0f);

		owner->SetHighColor(buttonTextColor);
		owner->SetLowColor(buttonFill);
		float buttonBaseline = fButtonRect.top
			+ (fButtonRect.Height() - (sfh.ascent + sfh.descent)) / 2.0f + sfh.ascent;
		float buttonTextX = fButtonRect.left
			+ (fButtonRect.Width() - buttonLabelWidth) / 2.0f;
		owner->DrawString(buttonLabel.String(), BPoint(buttonTextX, buttonBaseline));
		owner->SetFont(&font);
		owner->SetLowColor(background);
	}

private:
	void _DrawButton(BView* owner, BRect rect, const char* label,
		rgb_color fill, rgb_color textColor, const BFont& font,
		const font_height& fh)
	{
		owner->SetHighColor(fill);
		owner->FillRoundRect(rect, 4.0f, 4.0f);
		owner->SetFont(&font);
		owner->SetHighColor(textColor);
		owner->SetLowColor(fill);
		float baseline = rect.top
			+ (rect.Height() - (fh.ascent + fh.descent)) / 2.0f + fh.ascent;
		float x = rect.left + (rect.Width() - owner->StringWidth(label)) / 2.0f;
		owner->DrawString(label, BPoint(x, baseline));
	}

	BString fName;
	BString fRepo;
	BString fRepoUrl;
	BString fRepoWarning;
	BString fShortDesc;
	BString fFullDesc;
	BString fInstalledVersion;
	BString fLatestVersion;
	BString fRevertPath;
	BString fRevertVersion;
	BString fRevertFrom;
	bool fRevertHome;
	BString fHomepage;
	off_t fDownloadSize;
	bool fInstalled;
	BBitmap* fIcon;
	bool fBusy;
	JobKind fBusyKind;
	BRect fButtonRect;
	BRect fUpdateRect;
	bool fHovered;
};

bool PackageItem::sButtonsEnabled = true;

// A plain BListView has no way to put a real, separately-clickable child
// control inside each row -- BListItem only draws, it isn't a view -- so
// the per-row Install/Uninstall button (see PackageItem::DrawItem) is hit-
// tested here by hand: a click lands on the button instead of the normal
// select-this-row behavior only when it falls inside the rect DrawItem
// itself just painted. Posting straight to Window() rather than going
// through a stored BMessenger keeps this in step with how AddRepoWindow's
// own buttons already talk back to the main window, elsewhere in this file.
class PackageListView : public BListView {
public:
	PackageListView(const char* name)
		:
		BListView(name, B_SINGLE_SELECTION_LIST),
		fHoverIndex(-1)
	{
		// Every row's own drawing (text truncation, the button's position)
		// depends on the row's actual width, not just its height -- but a
		// plain BView, on a resize, only asks Draw() to repaint the newly
		// exposed strip, not the rows that were already visible. Widening
		// the window left every already-drawn row showing its old,
		// narrower-frame content underneath the new blank strip rather
		// than redrawing to match (looked like the list tearing itself
		// apart, not an app_server/graphics-driver bug). This flag makes
		// a resize invalidate the whole view instead of just the delta.
		SetFlags(Flags() | B_FULL_UPDATE_ON_RESIZE);
	}

	void MouseDown(BPoint where)
	{
		int32 index = IndexOf(where);
		PackageItem* item = index >= 0 ? (PackageItem*)ItemAt(index) : NULL;
		if (item != NULL && item->IsButtonClickable()) {
			bool onUpdate = item->UpdateButtonRect().IsValid()
				&& item->UpdateButtonRect().Contains(where);
			if (onUpdate || item->ButtonRect().Contains(where)) {
				if (CurrentSelection() != index)
					Select(index);
				BMessage action(kMsgAction);
				action.AddInt32("index", index);
				action.AddBool("update", onUpdate);
				Window()->PostMessage(&action);
				return;
			}
		}
		BListView::MouseDown(where);
	}

	// Hovering the Uninstall button is the only thing that turns it red
	// (see PackageItem::DrawItem) -- everywhere else it's a neutral grey,
	// so the destructive color only shows up right as the user is about
	// to click it. Tracked per-row on PackageItem itself (not here)
	// since DrawItem is what actually reads it.
	void MouseMoved(BPoint where, uint32 code, const BMessage* dragMessage)
	{
		int32 index = code != B_EXITED_VIEW ? IndexOf(where) : -1;
		PackageItem* item = index >= 0 ? (PackageItem*)ItemAt(index) : NULL;
		bool hovered = item != NULL && item->ButtonRect().Contains(where);

		if (index != fHoverIndex) {
			if (fHoverIndex >= 0) {
				PackageItem* prev = (PackageItem*)ItemAt(fHoverIndex);
				if (prev != NULL && prev->IsHovered()) {
					prev->SetHovered(false);
					InvalidateItem(fHoverIndex);
				}
			}
			fHoverIndex = index;
		}
		if (item != NULL && item->IsHovered() != hovered) {
			item->SetHovered(hovered);
			InvalidateItem(index);
		}

		BListView::MouseMoved(where, code, dragMessage);
	}

private:
	int32 fHoverIndex;
};

struct InstallJob {
	BMessenger target;
	JobKind kind;
	// One pkgman transaction for all of them.
	BStringList names;
	// kJobUpdate: for each name, the version to reach and the repo the app
	// listed it from.
	BStringList versions;
	BStringList repoUrls;
	// Repositories to register first (a bundle's @webpositive packages).
	BStringList addRepos;
	// kJobRevert: the older package file to install (versions holds its
	// version), and whether the package is the user's (pkgman -H).
	BString revertPath;
	bool home;

	InstallJob() : kind(kJobInstall), home(false) {}
};

// Repos the user has added beyond the built-in kRepos table (see
// AddRepoWindow/kMsgAddRepo) are persisted here as a flattened BMessage
// of "url" strings, one per custom repo -- kRepos itself is a compiled-in
// const array and was never meant to be edited at runtime, so user
// additions live entirely in this separate file instead. There is
// deliberately no equivalent "removed" list: a built-in repo can't be
// removed at all (see _RebuildRemoveRepoMenu), only custom ones can.
static BString
CustomReposSettingsPath()
{
	BPath path;
	if (find_directory(B_USER_SETTINGS_DIRECTORY, &path) != B_OK)
		return BString();
	path.Append("RAppMarket_repos");
	return BString(path.Path());
}

// The user's on/off choice for a built-in repo (see RepoDef::onByDefault),
// by its kRepos URL. Kept in the same file, as "on"/"off" URL strings.
typedef std::map<BString, bool> RepoChoiceMap;

static void
LoadCustomRepos(PtrList<BString, true>* repos, RepoChoiceMap* choices)
{
	BString path = CustomReposSettingsPath();
	if (path.Length() == 0)
		return;

	BFile file(path.String(), B_READ_ONLY);
	if (file.InitCheck() != B_OK)
		return;

	BMessage stored;
	if (stored.Unflatten(&file) != B_OK)
		return;

	BString url;
	for (int32 i = 0; stored.FindString("url", i, &url) == B_OK; i++)
		repos->AddItem(new BString(url));
	for (int32 i = 0; stored.FindString("on", i, &url) == B_OK; i++)
		(*choices)[url] = true;
	for (int32 i = 0; stored.FindString("off", i, &url) == B_OK; i++)
		(*choices)[url] = false;
}

static void
SaveCustomRepos(const PtrList<BString, true>& repos, const RepoChoiceMap& choices)
{
	BString path = CustomReposSettingsPath();
	if (path.Length() == 0)
		return;

	BMessage stored;
	for (int32 i = 0; i < repos.CountItems(); i++)
		stored.AddString("url", *repos.ItemAt(i));
	for (RepoChoiceMap::const_iterator it = choices.begin(); it != choices.end(); ++it)
		stored.AddString(it->second ? "on" : "off", it->first);

	BFile file(path.String(), B_WRITE_ONLY | B_CREATE_FILE | B_ERASE_FILE);
	if (file.InitCheck() == B_OK)
		stored.Flatten(&file);
}

struct RefreshJob {
	BMessenger target;
	// Owned by the job; deleted by RefreshThreadFunc once it's done with
	// it. Built by _Refresh() from kRepos (filtered to the current arch)
	// plus whatever custom repos the user has added, so the thread itself
	// never has to know about either source.
	PtrList<BString, true>* repoUrls;
	// Repos the user has just turned off: dropped from pkgman first, so
	// an install no longer pulls anything from them either.
	BStringList dropUrls;
};

// Builds the same two texts FetchPackageInfo pulls out of `pkgman info`:
// the one-line blurb a row shows under its name, and the full
// "<name>: <summary>\n\n<description>" the detail panel shows.
static void
SetPackageTexts(const BString& name, const BString& summary,
	const BString& description, BString* shortDesc, BString* fullDesc)
{
	*shortDesc = summary;
	shortDesc->Trim();
	*fullDesc = name;
	*fullDesc << ": " << summary << "\n\n" << description;
	fullDesc->Trim();
}

// `pkgman info` reads straight out of the local repo index this app
// already fetched via add-repo/refresh -- no network round-trip -- but each
// call loads every configured repo (HaikuPorts included) into the solver
// first, about 10 s per call on a 1.33 GHz Atom. Only the fallback now; see
// LoadRepoPackageTexts.
static void
FetchPackageInfo(const BString& name, BString* shortDesc, BString* fullDesc)
{
	BString cmd("pkgman info '");
	BString escaped(name);
	escaped.ReplaceAll("'", "'\\''");
	cmd << escaped << "' 2>/dev/null";

	BString output = RunCaptured(cmd.String());

	// pkgman prints its repository refresh on stdout first ("100%
	// repochecksum-1 [65 bytes]", "Activating repository cache ...", in
	// the user's language), so the first line is not necessarily the
	// package's. Its own text starts at the line "<name>: <summary>".
	BString prefix(name);
	prefix << ":";
	int32 start = 0;
	int32 found = -1;
	while (start < output.Length()) {
		int32 nl = output.FindFirst('\n', start);
		int32 end = nl >= 0 ? nl : output.Length();
		BString line(output.String() + start, end - start);
		line.Trim();
		if (line.IFindFirst(prefix) == 0) {
			found = start;
			break;
		}
		start = end + 1;
	}
	if (found < 0) {
		// no such line: nothing that could be shown as a description
		shortDesc->Truncate(0);
		fullDesc->Truncate(0);
		return;
	}
	output.Remove(0, found);
	output.Trim();
	*fullDesc = output;

	int32 nl = output.FindFirst('\n');
	BString firstLine = nl >= 0 ? BString(output.String(), nl) : output;
	firstLine.Trim();

	// pkgman always prefixes the short line with "<name>: " -- redundant
	// once it's sitting right under the name itself on the row above it.
	firstLine.Remove(0, prefix.Length());
	firstLine.Trim();
	*shortDesc = firstLine;
}

struct PackageTexts {
	BString summary;
	BString description;
	BString homepage;
};
typedef std::map<BString, PackageTexts> PackageTextMap;

// BRepositoryCache::GetPackageInfos(callback, context), the Haiku nightly
// API RENKU ships. The R1 Beta 4 headers the x86_64/x86 cross-builds use
// have an iterator API in its place instead (and that libpackage has no
// GetPackageInfos), so it is looked up at runtime rather than called by
// name: one binary then works against either libpackage.
typedef bool (*PackageInfoCallback)(void* context, const BPackageInfo& info);
typedef status_t (*GetPackageInfosFunc)(const BRepositoryCache* cache,
	PackageInfoCallback callback, void* context);
#if __GNUC__ < 3
static const char* kGetPackageInfosSymbol
	= "GetPackageInfos__CQ211BPackageKit16BRepositoryCache"
	  "PFPvRCQ211BPackageKit12BPackageInfo_bPv";
#else
static const char* kGetPackageInfosSymbol
	= "_ZNK11BPackageKit16BRepositoryCache15GetPackageInfosEPFbPvRKNS_"
	  "12BPackageInfoEES1_";
#endif

static bool
CollectPackageTexts(void* context, const BPackageInfo& info)
{
	PackageTextMap* texts = (PackageTextMap*)context;
	// First repo to list a name wins, the same as pkgman's own lookup order.
	if (texts->find(info.Name()) == texts->end()) {
		PackageTexts& entry = (*texts)[info.Name()];
		entry.summary = info.Summary();
		entry.description = info.Description();
		if (!info.URLList().IsEmpty())
			entry.homepage = info.URLList().StringAt(0);
	}
	return true;
}

// Hands every package of every configured repo's local cache to
// `callback`, in-process. False when this libpackage lacks GetPackageInfos
// (R1 Beta 4).
static bool
ForEachRepositoryPackage(PackageInfoCallback callback, void* context)
{
	GetPackageInfosFunc getPackageInfos
		= (GetPackageInfosFunc)dlsym(RTLD_DEFAULT, kGetPackageInfosSymbol);
	if (getPackageInfos == NULL)
		return false;

	BPackageRoster roster;
	BStringList names;
	if (roster.GetRepositoryNames(names) != B_OK)
		return false;

	for (int32 i = 0; i < names.CountStrings(); i++) {
		// BRepositoryCache is laid out by whichever headers this was built
		// against, which need not match the running libpackage -- so give
		// its constructor more room than either version needs.
		union {
			char bytes[4096];
			double alignDouble;
			void* alignPointer;
		} storage;
		BRepositoryCache* cache = new(storage.bytes) BRepositoryCache;
		if (roster.GetRepositoryCache(names.StringAt(i), cache) == B_OK)
			getPackageInfos(cache, callback, context);
		cache->~BRepositoryCache();
	}
	return true;
}


// Reads every package's texts from the repo caches once instead of one
// `pkgman info` per package. False on R1 Beta 4; the caller then falls back
// to pkgman info.
static bool
LoadRepoPackageTexts(PackageTextMap* texts)
{
	return ForEachRepositoryPackage(CollectPackageTexts, texts);
}


// --- versions -----------------------------------------------------------
//
// Which installed packages have a newer version: the installed ones are
// what the package kit reports active in the system location, the newest
// of each name is taken from the repo caches (after a `pkgman refresh`),
// and both are compared by BPackageVersion::Compare, the same rules
// pkgman's solver uses (major.minor.micro~prerelease-revision).

typedef std::map<BString, BPackageVersion> VersionMap;

static bool
CollectInstalledVersions(VersionMap* installed, bool home = false)
{
	BPackageRoster roster;
	BPackageInfoSet infos;
	if (roster.GetActivePackages(home
				? BPackageKit::B_PACKAGE_INSTALLATION_LOCATION_HOME
				: BPackageKit::B_PACKAGE_INSTALLATION_LOCATION_SYSTEM,
			infos) != B_OK)
		return false;
	BPackageInfoSet::Iterator it = infos.GetIterator();
	while (it.HasNext()) {
		const BPackageInfo* info = it.Next();
		if (info != NULL)
			(*installed)[info->Name()] = info->Version();
	}
	return true;
}


static bool
CollectLatestVersion(void* context, const BPackageInfo& info)
{
	VersionMap* latest = (VersionMap*)context;
	VersionMap::iterator found = latest->find(info.Name());
	if (found == latest->end())
		(*latest)[info.Name()] = info.Version();
	else if (info.Version().Compare(found->second) > 0)
		found->second = info.Version();
	return true;
}


static void
SkipJsonSpace(const char*& p)
{
	while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r' || *p == ',')
		p++;
}


// Reads a JSON string at p (no escapes in what it is used for: package
// names and versions). False when p is not at one.
static bool
ReadJsonString(const char*& p, BString* value)
{
	SkipJsonSpace(p);
	if (*p != '"')
		return false;
	const char* start = ++p;
	while (*p != '\0' && *p != '"')
		p++;
	if (*p != '"')
		return false;
	value->SetTo(start, (int32)(p - start));
	p++;
	return true;
}


// Without GetPackageInfos (R1 Beta 4) the repo caches cannot be read here;
// the newest versions of this architecture's pkgman.rainygirl.com packages
// then come from the site's versions.json instead:
// {"<repo>": {"<package>": {"version": "1.1.1-1", "date": "..."}}}.
static void
LoadLatestFromVersionsJson(VersionMap* latest)
{
	BString json = RunCaptured(
		"curl -fsS https://pkgman.rainygirl.com/versions.json 2>/dev/null");
	BString key("\"");
	key << PackageArch() << "\"";
	int32 at = json.FindFirst(key);
	if (at < 0)
		return;
	const char* p = json.String() + at + key.Length();
	SkipJsonSpace(p);
	if (*p++ != ':')
		return;
	SkipJsonSpace(p);
	if (*p++ != '{')
		return;
	while (true) {
		SkipJsonSpace(p);
		BString name;
		if (!ReadJsonString(p, &name))
			return;
		SkipJsonSpace(p);
		if (*p++ != ':')
			return;
		SkipJsonSpace(p);
		if (*p++ != '{')
			return;
		while (true) {
			SkipJsonSpace(p);
			if (*p == '}') {
				p++;
				break;
			}
			BString field, value;
			if (!ReadJsonString(p, &field))
				return;
			SkipJsonSpace(p);
			if (*p++ != ':' || !ReadJsonString(p, &value))
				return;
			if (field == "version") {
				BPackageVersion version(value);
				VersionMap::iterator found = latest->find(name);
				if (found == latest->end())
					(*latest)[name] = version;
				else if (version.Compare(found->second) > 0)
					found->second = version;
			}
		}
	}
}


// --- repository signature -----------------------------------------------
//
// Every repository of pkgman.rainygirl.com that pkgman is configured with
// is checked before a job installs anything (and after each list refresh,
// for the status line): its SHA256SUMS must carry a good signature (see
// SafeOps.h), and the index pkgman cached for it must be the `repo` that
// list names. pkgman then checks each package it downloads against that
// index. A signed list is kept for the session once it verified; the cached
// index is hashed again every time (a local file, quick), and a list that
// no longer names it is fetched again.

enum SignatureState { kSignatureNone = 0, kSignatureVerified, kSignatureFailed };

static const char* kRepoSettingsDir = "/boot/system/settings/package-repositories";
static const char* kRepoCacheDir = "/boot/system/cache/package-repositories";

static BLocker sSignedSumsLock("rappmarket signed sums");
static std::map<std::string, safeops::SignedSums> sSignedSums;
// Which of safeops::kTrustedKeys verified each list in sSignedSums.
static std::map<std::string, int> sSignedKeys;

struct SignedRepo {
	BString name;      // pkgman's name for it: its settings and cache file
	std::string url;   // safeops::SignedRepoURL of its base URL
};


// Every repository pkgman is configured with, by its name (its settings
// file) and URL: read from its settings files, as verify-repo.sh does
// ("baseurl=", or "url=" in the old format). No pkgman run: quick enough
// for the window thread.
static void
FindPkgmanRepos(std::vector<SignedRepo>* repos)
{
	BDirectory dir(kRepoSettingsDir);
	if (dir.InitCheck() != B_OK)
		return;
	BEntry entry;
	while (dir.GetNextEntry(&entry) == B_OK) {
		BPath path;
		if (entry.IsDirectory() || entry.GetPath(&path) != B_OK)
			continue;
		std::string text;
		if (!safeops::ReadFile(path.Path(), &text))
			continue;
		std::vector<std::string> lines;
		safeops::SplitLines(text, &lines);
		std::string baseURL, oldURL;
		for (size_t i = 0; i < lines.size(); i++) {
			std::string line = safeops::Trim(lines[i]);
			if (line.substr(0, 8) == "baseurl=")
				baseURL = safeops::Trim(line.substr(8));
			else if (line.substr(0, 4) == "url=")
				oldURL = safeops::Trim(line.substr(4));
		}
		SignedRepo repo;
		repo.name = path.Leaf();
		repo.url = baseURL.empty() ? oldURL : baseURL;
		if (!repo.url.empty())
			repos->push_back(repo);
	}
}


// The pkgman.rainygirl.com repositories pkgman knows, url as
// safeops::SignedRepoURL gives it.
static void
FindSignedRepos(std::vector<SignedRepo>* repos)
{
	std::vector<SignedRepo> all;
	FindPkgmanRepos(&all);
	for (size_t i = 0; i < all.size(); i++) {
		all[i].url = safeops::SignedRepoURL(all[i].url);
		if (!all[i].url.empty())
			repos->push_back(all[i]);
	}
}


// pkgman's name for the repository at `url`; empty when it has none.
static BString
PkgmanRepoName(const BString& url)
{
	std::vector<SignedRepo> all;
	FindPkgmanRepos(&all);
	for (size_t i = 0; i < all.size(); i++) {
		if (safeops::SameRepoURL(all[i].url, url.String()))
			return all[i].name;
	}
	return BString();
}


// The signed list of `url`: the session's copy, or (when there is none, or
// with `refetch`) a fresh download, kept when it verifies. *usedKey, when
// given: the safeops::kTrustedKeys index that verified it.
static safeops::SignatureResult
GetSignedSums(const std::string& url, bool refetch, safeops::SignedSums* sums,
	int* curlStatus = NULL, int* usedKey = NULL)
{
	if (curlStatus != NULL)
		*curlStatus = 0;
	if (!refetch) {
		BAutolock lock(sSignedSumsLock);
		std::map<std::string, safeops::SignedSums>::const_iterator found
			= sSignedSums.find(url);
		if (found != sSignedSums.end()) {
			*sums = found->second;
			if (usedKey != NULL)
				*usedKey = sSignedKeys[url];
			return safeops::kSignatureOK;
		}
	}
	int key = -1;
	safeops::SignatureResult result = safeops::FetchSignedSums(url, sums, curlStatus,
		&key);
	if (usedKey != NULL)
		*usedKey = key;
	BAutolock lock(sSignedSumsLock);
	if (result == safeops::kSignatureOK) {
		sSignedSums[url] = *sums;
		sSignedKeys[url] = key;
	} else {
		sSignedSums.erase(url);
		sSignedKeys.erase(url);
	}
	return result;
}


static bool
CachedIndexIsSigned(const SignedRepo& repo, const safeops::SignedSums& sums)
{
	std::string path(kRepoCacheDir);
	path += "/";
	path += repo.name.String();
	return safeops::SumsAllow(sums, "repo", safeops::FileSha256(path));
}


enum RepoCheck { kRepoCheckOK, kRepoCheckIndex, kRepoCheckDownload, kRepoCheckSignature };

// *curlStatus: curl's exit status when the list could not be downloaded;
// *usedKey: the kTrustedKeys index that verified it.
static RepoCheck
CheckSignedRepo(const SignedRepo& repo, int* curlStatus, int* usedKey)
{
	bool hadCopy;
	{
		BAutolock lock(sSignedSumsLock);
		hadCopy = sSignedSums.find(repo.url) != sSignedSums.end();
	}
	// A list kept from earlier in the session may predate the index: then
	// once more with a fresh one.
	safeops::SignedSums sums;
	for (int attempt = 0; attempt < (hadCopy ? 2 : 1); attempt++) {
		safeops::SignatureResult result = GetSignedSums(repo.url, attempt > 0, &sums,
			curlStatus, usedKey);
		if (result == safeops::kSignatureDownloadFailed)
			return kRepoCheckDownload;
		if (result != safeops::kSignatureOK)
			return kRepoCheckSignature;
		if (CachedIndexIsSigned(repo, sums))
			return kRepoCheckOK;
	}
	return kRepoCheckIndex;
}


// Checks every signed repository pkgman is configured with. When a cached
// index is not the signed one and `allowRefresh`, runs `pkgman refresh` once
// and checks them all again. On failure, *failedRepo and *reason say which
// and why (localized); *noOpenssl, when given, whether that is because
// there is no openssl to check the signature with. *backupKey, when given:
// whether a list verified only with the backup key (safeops::kTrustedKeys).
static SignatureState
VerifySignedRepos(bool allowRefresh, BString* failedRepo, BString* reason,
	bool* noOpenssl = NULL, bool* backupKey = NULL)
{
	if (noOpenssl != NULL)
		*noOpenssl = false;
	if (backupKey != NULL)
		*backupKey = false;
	std::vector<SignedRepo> repos;
	FindSignedRepos(&repos);
	if (repos.empty())
		return kSignatureNone;

	if (!safeops::HaveCommand("openssl")) {
		*failedRepo = repos[0].url.c_str();
		*reason = T(kSigReasonNoOpenssl);
		if (noOpenssl != NULL)
			*noOpenssl = true;
		return kSignatureFailed;
	}

	for (int pass = 0; pass < 2; pass++) {
		bool indexMismatch = false;
		for (size_t i = 0; i < repos.size(); i++) {
			int curlStatus = 0, usedKey = -1;
			RepoCheck check = CheckSignedRepo(repos[i], &curlStatus, &usedKey);
			if (check == kRepoCheckOK) {
				if (usedKey > 0 && backupKey != NULL)
					*backupKey = true;
				continue;
			}
			*failedRepo = repos[i].url.c_str();
			if (check == kRepoCheckIndex) {
				indexMismatch = true;
				*reason = T(kSigReasonIndex);
				continue;
			}
			*reason = T(check == kRepoCheckDownload
				? kSigReasonDownload : kSigReasonSignature);
			if (check == kRepoCheckDownload && curlStatus != 0) {
				BString url(repos[i].url.c_str());
				url << "/SHA256SUMS";
				*reason << " (" << DescribeCurlFailure(curlStatus, url) << ")";
			}
			return kSignatureFailed;
		}
		if (!indexMismatch)
			return kSignatureVerified;
		if (pass > 0 || !allowRefresh)
			break;
		RunCaptured("pkgman refresh < /dev/null > /dev/null 2>&1");
	}
	return kSignatureFailed;
}


// Whether a package file downloaded from `repoURL` as `fileName` is one the
// repository's signed list names. A file whose repository publishes no
// signed list cannot be checked: false.
static bool
IsSignedPackageFile(const BString& repoURL, const BString& fileName,
	const BString& path)
{
	std::string url = safeops::SignedRepoURL(repoURL.String());
	if (url.empty())
		return false;
	std::string hash = safeops::FileSha256(path.String());
	std::string listed("packages/");
	listed += fileName.String();
	safeops::SignedSums sums;
	for (int attempt = 0; attempt < 2; attempt++) {
		if (GetSignedSums(url, attempt > 0, &sums) != safeops::kSignatureOK)
			return false;
		if (safeops::SumsAllow(sums, listed, hash))
			return true;
	}
	return false;
}


// --- older versions -------------------------------------------------------
//
// Every transaction leaves the package files it deactivated in a new
// <packages>/administrative/state_<date> folder (for the system:
// /boot/system/packages, for the user: ~/config/packages). For an installed
// package, the newest of those files with a lower version than the
// installed one is what Revert installs again. Name and version come from
// each file's package info, not its file name; what a file holds is kept
// for the session (state folders do not change).

struct OlderPackage {
	BString path;
	BPackageVersion version;
};
typedef std::map<BString, OlderPackage> OlderPackageMap;

struct PackageFileInfo {
	bool valid;
	BString name;
	BPackageVersion version;
};

static BLocker sPackageFileInfoLock("rappmarket package file infos");
static std::map<BString, PackageFileInfo> sPackageFileInfos;


static PackageFileInfo
ReadPackageFileInfo(const BString& path)
{
	{
		BAutolock lock(sPackageFileInfoLock);
		std::map<BString, PackageFileInfo>::const_iterator found
			= sPackageFileInfos.find(path);
		if (found != sPackageFileInfos.end())
			return found->second;
	}
	PackageFileInfo fileInfo;
	BPackageInfo info;
	fileInfo.valid = info.ReadFromPackageFile(path.String()) == B_OK
		&& info.InitCheck() == B_OK;
	if (fileInfo.valid) {
		fileInfo.name = info.Name();
		fileInfo.version = info.Version();
	}
	BAutolock lock(sPackageFileInfoLock);
	sPackageFileInfos[path] = fileInfo;
	return fileInfo;
}


static void
FindOlderPackages(directory_which packagesDirectory, const VersionMap& installed,
	OlderPackageMap* older)
{
	BPath adminPath;
	if (find_directory(packagesDirectory, &adminPath) != B_OK
			|| adminPath.Append("administrative") != B_OK)
		return;
	BDirectory admin(adminPath.Path());
	if (admin.InitCheck() != B_OK)
		return;
	BEntry stateEntry;
	while (admin.GetNextEntry(&stateEntry) == B_OK) {
		char stateName[B_FILE_NAME_LENGTH];
		if (stateEntry.GetName(stateName) != B_OK
				|| strncmp(stateName, "state_", 6) != 0 || !stateEntry.IsDirectory())
			continue;
		BDirectory state(&stateEntry);
		BEntry fileEntry;
		while (state.GetNextEntry(&fileEntry) == B_OK) {
			BPath filePath;
			if (fileEntry.GetPath(&filePath) != B_OK || !fileEntry.IsFile())
				continue;
			BString path(filePath.Path());
			if (path.Length() < 5 || path.FindLast(".hpkg") != path.Length() - 5)
				continue;
			PackageFileInfo info = ReadPackageFileInfo(path);
			if (!info.valid)
				continue;
			VersionMap::const_iterator have = installed.find(info.name);
			if (have == installed.end() || info.version.Compare(have->second) >= 0)
				continue;
			OlderPackageMap::iterator best = older->find(info.name);
			if (best != older->end() && best->second.version.Compare(info.version) >= 0)
				continue;
			OlderPackage candidate;
			candidate.path = path;
			candidate.version = info.version;
			(*older)[info.name] = candidate;
		}
	}
}


// Every package file the system kept in a state_* folder, by
// "<name>\t<version>": what the History window can revert to.
struct KeptPackage {
	BString path;
	bool home;
};
typedef std::map<BString, KeptPackage> KeptPackageMap;

static BString
KeptPackageKey(const BString& name, const BString& version)
{
	BString key(name);
	key << "\t" << version;
	return key;
}


static void
FindKeptPackageFiles(KeptPackageMap* kept)
{
	directory_which locations[] = {
		B_SYSTEM_PACKAGES_DIRECTORY, B_USER_PACKAGES_DIRECTORY
	};
	for (int32 l = 0; l < 2; l++) {
		BPath adminPath;
		if (find_directory(locations[l], &adminPath) != B_OK
				|| adminPath.Append("administrative") != B_OK)
			continue;
		BDirectory admin(adminPath.Path());
		if (admin.InitCheck() != B_OK)
			continue;
		BEntry stateEntry;
		while (admin.GetNextEntry(&stateEntry) == B_OK) {
			char stateName[B_FILE_NAME_LENGTH];
			if (stateEntry.GetName(stateName) != B_OK
					|| strncmp(stateName, "state_", 6) != 0 || !stateEntry.IsDirectory())
				continue;
			BDirectory state(&stateEntry);
			BEntry fileEntry;
			while (state.GetNextEntry(&fileEntry) == B_OK) {
				BPath filePath;
				if (fileEntry.GetPath(&filePath) != B_OK || !fileEntry.IsFile())
					continue;
				BString path(filePath.Path());
				if (path.Length() < 5 || path.FindLast(".hpkg") != path.Length() - 5)
					continue;
				PackageFileInfo info = ReadPackageFileInfo(path);
				if (!info.valid)
					continue;
				BString key = KeptPackageKey(info.name, info.version.ToString());
				if (kept->find(key) != kept->end())
					continue;
				KeptPackage package;
				package.path = path;
				package.home = l == 1;
				(*kept)[key] = package;
			}
		}
	}
}


struct StatusJob {
	BMessenger target;
	bool refresh;
	BStringList names;
};

static void FetchRepoNotices(BMessage* done);

// Reports, for every listed package that is installed, its installed
// version and -- if a repo has a newer one -- that version. With `refresh`
// it first runs `pkgman refresh`, so the repo caches are current, and checks
// the repository signatures against them.
static int32
StatusThreadFunc(void* data)
{
	StatusJob* job = (StatusJob*)data;

	BMessage done(kMsgStatusDone);
	if (job->refresh) {
		RunCaptured("pkgman refresh < /dev/null > /dev/null 2>&1");
		BString failedRepo, reason;
		bool noOpenssl, backupKey;
		done.AddInt32("signature",
			VerifySignedRepos(false, &failedRepo, &reason, &noOpenssl, &backupKey));
		done.AddString("sigrepo", failedRepo);
		done.AddString("sigreason", reason);
		done.AddBool("signoopenssl", noOpenssl);
		done.AddBool("sigbackup", backupKey);
		FetchRepoNotices(&done);
	}

	VersionMap installed, latest;
	bool rosterOK = CollectInstalledVersions(&installed);
	if (!ForEachRepositoryPackage(CollectLatestVersion, &latest))
		LoadLatestFromVersionsJson(&latest);

	// Older versions to revert to: of system packages, and of user packages
	// that are not installed for the system too.
	VersionMap homeInstalled;
	CollectInstalledVersions(&homeInstalled, true);
	OlderPackageMap olderSystem, olderHome;
	FindOlderPackages(B_SYSTEM_PACKAGES_DIRECTORY, installed, &olderSystem);
	FindOlderPackages(B_USER_PACKAGES_DIRECTORY, homeInstalled, &olderHome);
	for (int32 i = 0; i < job->names.CountStrings(); i++) {
		const BString& name = job->names.StringAt(i);
		bool home = installed.find(name) == installed.end();
		const VersionMap& versions = home ? homeInstalled : installed;
		const OlderPackageMap& older = home ? olderHome : olderSystem;
		OlderPackageMap::const_iterator found = older.find(name);
		VersionMap::const_iterator have = versions.find(name);
		if (found == older.end() || have == versions.end())
			continue;
		done.AddString("rname", name);
		done.AddString("rfrom", have->second.ToString());
		done.AddString("rversion", found->second.version.ToString());
		done.AddString("rpath", found->second.path);
		done.AddBool("rhome", home);
	}

	done.AddBool("refreshed", job->refresh);
	done.AddBool("roster", rosterOK);
	for (int32 i = 0; i < job->names.CountStrings(); i++) {
		const BString& name = job->names.StringAt(i);
		VersionMap::const_iterator have = installed.find(name);
		if (have == installed.end())
			continue;
		BString newer;
		VersionMap::const_iterator best = latest.find(name);
		if (best != latest.end() && best->second.Compare(have->second) > 0)
			newer = best->second.ToString();
		done.AddString("name", name);
		done.AddString("installed", have->second.ToString());
		done.AddString("latest", newer);
	}
	job->target.SendMessage(&done);

	delete job;
	return 0;
}

// Finds `name`'s current .hpkg filename in a repo by scraping its plain
// Apache-style `packages/` directory listing (`<a href="...">`) -- the
// repo index pkgman itself uses for `add-repo`/`info` has no subcommand
// to just print a resolved download URL, and old versions of a package
// can still be listed there alongside the current one, so this picks
// whichever matching entry has the highest `-<revision>-` number.
static BString
ResolveHpkgFilename(const BString& repoUrl, const BString& name)
{
	BString listCmd("curl -fsS '");
	listCmd << repoUrl << "/packages/' 2>/dev/null";
	BString listing = RunCaptured(listCmd.String());
	if (listing.Length() == 0)
		return BString();

	BString prefix(name);
	prefix << "-";
	BString suffix("-");
	suffix << PackageArch() << ".hpkg";

	BString best;
	int32 bestRevision = -1;
	int32 pos = 0;
	while (true) {
		int32 hrefPos = listing.FindFirst("href=\"", pos);
		if (hrefPos < 0)
			break;
		int32 start = hrefPos + 6;
		int32 end = listing.FindFirst("\"", start);
		if (end < 0)
			break;

		BString candidate;
		listing.CopyInto(candidate, start, end - start);
		pos = end + 1;

		if (candidate.FindFirst(prefix) == 0
				&& candidate.FindLast(suffix)
					== candidate.Length() - suffix.Length()) {
			BString middle;
			candidate.CopyInto(middle, prefix.Length(),
				candidate.Length() - prefix.Length() - suffix.Length());
			int32 lastDash = middle.FindLast('-');
			BString revisionStr = lastDash >= 0
				? BString(middle.String() + lastDash + 1) : middle;
			int32 revision = atoi(revisionStr.String());
			if (revision > bestRevision) {
				bestRevision = revision;
				best = candidate;
			}
		}
	}

	return best;
}

// `package list -p` prints one bare path per entry, with no marker for
// which ones are directories -- some packages install their main binary
// straight under apps/ (apps/RPainter), others put it inside its own
// folder alongside bundled shared libs (apps/R SDR/R SDR, next to
// apps/R SDR/lib/*.so), and the folder and binary names don't always
// even match (apps/RChromium/R Chromium). So: collect every apps/...
// entry, drop whichever ones turn out to be directories (something else
// listed starts with "<path>/"), drop anything sitting inside a
// lib/fonts/locales subfolder or whose own filename has an extension
// (shared libs and data files, not a bare Haiku executable), and take
// whichever surviving candidate is shallowest -- the main binary is
// never buried deeper than one folder in anything this repo ships.
// Plain CLI tools (curl, htop, gzip, ...) have no apps/ entry at all and
// simply get no icon -- correct, not a bug, since Haiku's own
// generic-executable icon is what they would show for them too.
static BString
FindMainBinaryPath(const BString& listOutput)
{
	PtrList<BString, true> appsPaths(16);
	const char* p = listOutput.String();
	while (*p != '\0') {
		const char* nl = strchr(p, '\n');
		size_t len = nl != NULL ? (size_t)(nl - p) : strlen(p);
		BString line(p, (int32)len);
		line.Trim();
		if (line.FindFirst("apps/") == 0 && line.Length() > 5)
			appsPaths.AddItem(new BString(line));
		if (nl == NULL)
			break;
		p = nl + 1;
	}

	BString best;
	int32 bestDepth = 1000;
	for (int32 i = 0; i < appsPaths.CountItems(); i++) {
		const BString& path = *appsPaths.ItemAt(i);

		bool isDirectory = false;
		BString childPrefix(path);
		childPrefix << "/";
		for (int32 j = 0; j < appsPaths.CountItems(); j++) {
			if (i != j && appsPaths.ItemAt(j)->FindFirst(childPrefix) == 0) {
				isDirectory = true;
				break;
			}
		}
		if (isDirectory)
			continue;

		if (path.IFindFirst("/lib/") >= 0 || path.IFindFirst("/fonts/") >= 0
				|| path.IFindFirst("/locales/") >= 0)
			continue;

		BString leaf(path);
		int32 lastSlash = leaf.FindLast('/');
		if (lastSlash >= 0)
			leaf.Remove(0, lastSlash + 1);
		if (leaf.FindFirst('.') >= 0)
			continue;

		int32 depth = 0;
		for (int32 k = 0; k < path.Length(); k++) {
			if (path[k] == '/')
				depth++;
		}
		if (depth < bestDepth) {
			bestDepth = depth;
			best = path;
		}
	}

	return best;
}

// The file of the installed package `name`: in /boot/system/packages, else
// in ~/config/packages (*home then true). False when it is not installed.
// Package names never contain '-', so "<name>-" starts only its own files.
static bool
FindInstalledPackageFile(const BString& name, BString* path, bool* home)
{
	directory_which locations[] = {
		B_SYSTEM_PACKAGES_DIRECTORY, B_USER_PACKAGES_DIRECTORY
	};
	BString prefix(name);
	prefix << "-";
	for (int32 l = 0; l < 2; l++) {
		BPath dirPath;
		if (find_directory(locations[l], &dirPath) != B_OK)
			continue;
		BDirectory dir(dirPath.Path());
		if (dir.InitCheck() != B_OK)
			continue;
		BEntry entry;
		char entryName[B_FILE_NAME_LENGTH];
		while (dir.GetNextEntry(&entry) == B_OK) {
			if (entry.GetName(entryName) != B_OK || entry.IsDirectory())
				continue;
			BString leaf(entryName);
			if (leaf.FindFirst(prefix) != 0 || leaf.FindLast(".hpkg") != leaf.Length() - 5)
				continue;
			*path = dirPath.Path();
			*path << "/" << leaf;
			if (home != NULL)
				*home = l == 1;
			return true;
		}
	}
	return false;
}


// The icon of an installed package's main apps/ binary, read off disk (no
// download): the same entry IconThreadFunc looks for in a repository's file.
static BBitmap*
InstalledPackageIcon(const BString& name)
{
	BString hpkgPath;
	bool home = false;
	if (!FindInstalledPackageFile(name, &hpkgPath, &home))
		return NULL;
	BString listCmd("package list -p ");
	listCmd << ShellQuote(hpkgPath) << " 2>/dev/null";
	BString binaryPath = FindMainBinaryPath(RunCaptured(listCmd.String()));
	if (binaryPath.Length() == 0)
		return NULL;
	BPath base;
	if (find_directory(home ? B_USER_CONFIG_DIRECTORY : B_SYSTEM_DIRECTORY, &base) != B_OK)
		return NULL;
	BString installed(base.Path());
	installed << "/" << binaryPath;
	BNode node(installed.String());
	if (node.InitCheck() != B_OK)
		return NULL;
	BNodeInfo nodeInfo(&node);
	BBitmap* bitmap = new BBitmap(BRect(0, 0, kIconPreviewSize - 1, kIconPreviewSize - 1),
		B_RGBA32);
	if (nodeInfo.GetIcon(bitmap, (icon_size)(int32)kIconPreviewSize) == B_OK)
		return bitmap;
	delete bitmap;
	return NULL;
}


// What a package without an icon of its own shows, in its row and in the
// detail panel: the system's icon for packages (the one Tracker gives .hpkg
// files), or the generic application icon when that type has none. Made
// once, on first use, at kIconPreviewSize; never freed.
static BBitmap*
GenericPackageIcon()
{
	static BBitmap* sIcon = NULL;
	static bool sTried = false;
	if (sTried)
		return sIcon;
	sTried = true;
	const char* types[] = { "application/x-vnd.haiku-package", B_APP_MIME_TYPE };
	for (size_t i = 0; i < sizeof(types) / sizeof(types[0]) && sIcon == NULL; i++) {
		BMimeType mime(types[i]);
		BBitmap* bitmap = new BBitmap(
			BRect(0, 0, kIconPreviewSize - 1, kIconPreviewSize - 1), B_RGBA32);
		uint8* data = NULL;
		size_t size = 0;
		if (mime.GetIcon(&data, &size) == B_OK && data != NULL
				&& BIconUtils::GetVectorIcon(data, size, bitmap) == B_OK) {
			sIcon = bitmap;
		} else {
			// No vector icon: the 32x32 one, scaled when drawn.
			delete bitmap;
			bitmap = new BBitmap(BRect(0, 0, 31, 31), B_RGBA32);
			if (mime.GetIcon(bitmap, B_LARGE_ICON) == B_OK)
				sIcon = bitmap;
			else
				delete bitmap;
		}
		delete[] data;
	}
	return sIcon;
}


struct IconJob {
	BMessenger target;
	BString name;
	BString repoUrl;
	int32 generation;
};

// Downloads the package's own .hpkg (skipped above kMaxIconFetchSize),
// extracts just its main apps/<Name> entry, and reads that file's own
// BEOS:ICON the same way any installed app's icon is read -- no separate
// icon metadata exists anywhere in the repo index pkgman already has, so
// the only place a real per-package icon can come from is the package
// itself.
static int32
IconThreadFunc(void* data)
{
	IconJob* job = (IconJob*)data;
	// An installed package's icon is on disk already.
	BBitmap* icon = InstalledPackageIcon(job->name);
	off_t size = 0;

	BString hpkgName = ResolveHpkgFilename(job->repoUrl, job->name);
	if (hpkgName.Length() > 0) {
		BString hpkgUrl(job->repoUrl);
		hpkgUrl << "/packages/" << hpkgName;

		BString sizeCmd("curl -fsSI '");
		sizeCmd << hpkgUrl << "' 2>/dev/null | grep -i '^content-length:'";
		BString sizeOutput = RunCaptured(sizeCmd.String());
		int32 colon = sizeOutput.FindFirst(':');
		if (colon >= 0)
			size = atoll(sizeOutput.String() + colon + 1);

		if (icon == NULL && size > 0 && size <= kMaxIconFetchSize) {
			BString tmpDir = RunCaptured("mktemp -d");
			tmpDir.Trim();
			if (tmpDir.Length() > 0) {
				BString hpkgPath(tmpDir);
				hpkgPath << "/pkg.hpkg";

				BString downloadCmd("curl -fsS -o '");
				downloadCmd << hpkgPath << "' '" << hpkgUrl << "' 2>/dev/null";
				RunCaptured(downloadCmd.String());

				BString listCmd("package list -p '");
				listCmd << hpkgPath << "' 2>/dev/null";
				BString binaryPath = FindMainBinaryPath(RunCaptured(listCmd.String()));

				if (binaryPath.Length() > 0) {
					BString extractCmd("package extract -C '");
					extractCmd << tmpDir << "' '" << hpkgPath << "' '"
						<< binaryPath << "' 2>/dev/null";
					RunCaptured(extractCmd.String());

					BString extractedPath(tmpDir);
					extractedPath << "/" << binaryPath;

					BNode node(extractedPath.String());
					if (node.InitCheck() == B_OK) {
						BNodeInfo nodeInfo(&node);
						BBitmap* bitmap = new BBitmap(BRect(0, 0,
							kIconPreviewSize - 1, kIconPreviewSize - 1), B_RGBA32);
						if (nodeInfo.GetIcon(bitmap, (icon_size)(int32)kIconPreviewSize) == B_OK)
							icon = bitmap;
						else
							delete bitmap;
					}
				}

				BString rmCmd("rm -rf '");
				rmCmd << tmpDir << "' 2>/dev/null";
				RunCaptured(rmCmd.String());
			}
		}
	}

	BMessage done(kMsgIconDone);
	done.AddString("name", job->name);
	done.AddString("repourl", job->repoUrl);
	done.AddInt32("generation", job->generation);
	if (size > 0)
		done.AddInt64("size", size);
	if (icon != NULL)
		done.AddPointer("icon", icon);
	job->target.SendMessage(&done);

	delete job;
	return 0;
}

// --- changelogs and screenshots ---------------------------------------------
//
// Optional files next to a repository's packages (see README, "Repository
// format"): <repo>/changelogs/<package>.txt (or <package>.<lang>.txt) and
// <repo>/screenshots/<package>.png. A missing file just means there is
// nothing to show. A changelog is shown only when the repository's signed
// SHA256SUMS lists it with the sha256 of the file downloaded (see SafeOps.h,
// VerifiedChangelog): a repository without a signed list shows none.
// RAPPMARKET_EXTRAS_URL, when set, is used in place of the repository URL
// for both (for testing them before they are published; curl also takes
// file:// URLs); the SHA256SUMS and SHA256SUMS.sig the changelog is checked
// against then come from there too, and must still verify with a trusted
// key.

static BString
ExtrasBase(const BString& repoUrl)
{
	const char* override = getenv("RAPPMARKET_EXTRAS_URL");
	BString base(override != NULL && override[0] != '\0' ? override : repoUrl.String());
	while (base.Length() > 0 && base[base.Length() - 1] == '/')
		base.Remove(base.Length() - 1, 1);
	return base;
}


struct ExtraJob {
	BMessenger target;
	BString name;
	BString repoUrl;
	BString key;
	BString path;      // screenshots: where the file is cached
};


// The signed list a changelog of `repoUrl` is checked against, into *sums:
// RAPPMARKET_EXTRAS_URL's when that is set, else the repository's (the
// session's copy, or with `refetch` a fresh one). False when there is none
// that verifies.
static bool
ChangelogSums(const BString& repoUrl, bool refetch, safeops::SignedSums* sums)
{
	const char* override = getenv("RAPPMARKET_EXTRAS_URL");
	if (override != NULL && override[0] != '\0') {
		BString base(ExtrasBase(repoUrl));
		return safeops::FetchSignedSums(base.String(), sums) == safeops::kSignatureOK;
	}
	std::string url = safeops::SignedRepoURL(repoUrl.String());
	if (url.empty())
		return false;
	return GetSignedSums(url, refetch, sums) == safeops::kSignatureOK;
}


// Fetches the package's changelog (the UI language's when there is one
// the signed list names, else the English one) and sends kMsgChangelogDone
// with its text: empty when there is none, or none the signed list vouches
// for.
static int32
ChangelogThreadFunc(void* data)
{
	ExtraJob* job = (ExtraJob*)data;
	std::string text;
	BString base = ExtrasBase(job->repoUrl);
	safeops::SignedSums sums;
	std::string dir = safeops::MakeTempDir();
	if (!dir.empty() && safeops::HaveCommand("openssl")
			&& ChangelogSums(job->repoUrl, false, &sums)) {
		std::vector<std::string> listed;
		const char* language = kLanguageCodes[LanguageIndex()];
		if (strcmp(language, "en") != 0)
			listed.push_back(safeops::ChangelogListedPath(job->name.String(), language));
		listed.push_back(safeops::ChangelogListedPath(job->name.String(), ""));
		std::string file = dir + "/changelog.txt";
		bool refetched = false;
		for (size_t i = 0; i < listed.size() && text.empty(); i++) {
			if (listed[i].empty())
				continue;
			int status;
			safeops::Run("rm -f " + safeops::Quote(file));
			std::string cmd("curl -fsS -m 30 --max-filesize 1048576 -o ");
			cmd += safeops::Quote(file) + " ";
			cmd += safeops::Quote(std::string(base.String()) + "/" + listed[i]);
			cmd += " < /dev/null > /dev/null 2>&1";
			safeops::Run(cmd, &status);
			if (status != 0)
				continue;	// none in this language (or at all)
			if (safeops::VerifiedChangelog(sums, listed[i], file, &text))
				break;
			// The session's list may predate the file: once more with a
			// fresh one.
			if (!refetched) {
				refetched = true;
				safeops::SignedSums fresh;
				if (ChangelogSums(job->repoUrl, true, &fresh)) {
					sums = fresh;
					safeops::VerifiedChangelog(sums, listed[i], file, &text);
				}
			}
		}
	}
	safeops::RemoveTree(dir);

	BMessage done(kMsgChangelogDone);
	done.AddString("key", job->key);
	done.AddString("text", text.c_str());
	job->target.SendMessage(&done);
	delete job;
	return 0;
}


// --- repository notice -------------------------------------------------------
//
// A signed repository can carry a short message, notice.txt (notice.<lang>.txt
// for the UI language, when there is one), shown once in an alert: only when
// its signed SHA256SUMS lists it (see SafeOps.h, VerifiedNotice), at most
// 4 KiB of plain text. Checked after each refresh, for every signed
// repository pkgman is configured with; RAPPMARKET_EXTRAS_URL is honoured as
// for changelogs. Which notices were shown is kept, by their sha256, in
// RAppMarket_notices in the settings directory.

static BString
NoticesSeenPath()
{
	BPath path;
	if (find_directory(B_USER_SETTINGS_DIRECTORY, &path) != B_OK)
		return BString();
	path.Append("RAppMarket_notices");
	return BString(path.Path());
}


static bool
NoticeSeen(const BString& id)
{
	std::string text;
	BString path = NoticesSeenPath();
	if (path.Length() == 0 || !safeops::ReadFile(path.String(), &text))
		return false;
	std::vector<std::string> lines;
	safeops::SplitLines(text, &lines);
	for (size_t i = 0; i < lines.size(); i++) {
		if (safeops::Trim(lines[i]) == id.String())
			return true;
	}
	return false;
}


// Remembers `id` as shown; keeps the newest 50.
static void
RememberNotice(const BString& id)
{
	BString path = NoticesSeenPath();
	if (path.Length() == 0 || NoticeSeen(id))
		return;
	std::string text;
	safeops::ReadFile(path.String(), &text);
	std::vector<std::string> lines;
	safeops::SplitLines(text, &lines);
	lines.push_back(id.String());
	std::string out;
	for (size_t i = lines.size() > 50 ? lines.size() - 50 : 0; i < lines.size(); i++) {
		if (!safeops::Trim(lines[i]).empty())
			out += safeops::Trim(lines[i]) + "\n";
	}
	safeops::WriteFile(path.String(), out);
}


// Adds "notice", "noticeid" and "noticerepo" to `done` for each signed
// repository's verified notice not shown before (one per distinct text).
static void
FetchRepoNotices(BMessage* done)
{
	if (!safeops::HaveCommand("openssl"))
		return;
	std::vector<SignedRepo> repos;
	FindSignedRepos(&repos);
	std::string dir = safeops::MakeTempDir();
	if (dir.empty())
		return;
	std::string file = dir + "/notice.txt";
	std::set<std::string> added;
	const char* language = kLanguageCodes[LanguageIndex()];
	for (size_t r = 0; r < repos.size(); r++) {
		BString repoUrl(repos[r].url.c_str());
		safeops::SignedSums sums;
		if (!ChangelogSums(repoUrl, false, &sums))
			continue;
		std::vector<std::string> listed;
		if (strcmp(language, "en") != 0)
			listed.push_back(safeops::NoticeListedPath(language));
		listed.push_back(safeops::NoticeListedPath(""));
		BString base = ExtrasBase(repoUrl);
		for (size_t i = 0; i < listed.size(); i++) {
			// Only what the signed list names is downloaded at all.
			if (listed[i].empty() || sums.find(listed[i]) == sums.end())
				continue;
			int status;
			safeops::Run("rm -f " + safeops::Quote(file));
			std::string cmd("curl -fsS -m 30 --max-filesize 4096 -o ");
			cmd += safeops::Quote(file) + " ";
			cmd += safeops::Quote(std::string(base.String()) + "/" + listed[i]);
			cmd += " < /dev/null > /dev/null 2>&1";
			safeops::Run(cmd, &status);
			std::string text, id;
			if (status != 0 || !safeops::VerifiedNotice(sums, listed[i], file, &text, &id))
				continue;
			if (added.insert(id).second && !NoticeSeen(BString(id.c_str()))) {
				done->AddString("notice", text.c_str());
				done->AddString("noticeid", id.c_str());
				done->AddString("noticerepo", repoUrl);
			}
			break;	// the UI language's, else the English one
		}
	}
	safeops::RemoveTree(dir);
}


static const char* kScreenshotCacheDir = "/tmp/RAppMarket-screenshots";

static BString
ScreenshotCachePath(const BString& repoUrl, const BString& name)
{
	BString file(ExtrasBase(repoUrl));
	file << "_" << name;
	for (int32 i = 0; i < file.Length(); i++) {
		char c = file[i];
		if (!isalnum((unsigned char)c) && c != '.' && c != '-' && c != '_')
			file.SetByteAt(i, '_');
	}
	BString path(kScreenshotCacheDir);
	path << "/" << file << ".png";
	return path;
}


// Downloads <repo>/screenshots/<package>.png into job->path (only when it
// changed, when there is a copy from an earlier session) and sends
// kMsgScreenshotDone with the picture, or none.
static int32
ScreenshotThreadFunc(void* data)
{
	ExtraJob* job = (ExtraJob*)data;
	BString url = ExtrasBase(job->repoUrl);
	url << "/screenshots/" << job->name << ".png";
	BString partial(job->path);
	partial << ".part";

	mkdir(kScreenshotCacheDir, 0755);
	BEntry cached(job->path.String());
	std::string cmd("curl -fsS -m 60 --max-filesize 8388608 -o ");
	cmd += safeops::Quote(partial.String());
	if (cached.Exists()) {
		cmd += " -z ";
		cmd += safeops::Quote(job->path.String());
	}
	cmd += " ";
	cmd += safeops::Quote(url.String());
	cmd += " < /dev/null 2>/dev/null";
	int status;
	safeops::Run(cmd, &status);
	off_t size = 0;
	BEntry part(partial.String());
	if (status == 0 && part.Exists() && part.GetSize(&size) == B_OK && size > 0)
		rename(partial.String(), job->path.String());
	else {
		remove(partial.String());
		// Gone from the repository: the old copy goes too.
		if (safeops::ClassifyCurlExit(status) == safeops::kFetchHTTP)
			remove(job->path.String());
	}

	BMessage done(kMsgScreenshotDone);
	done.AddString("key", job->key);
	done.AddString("path", job->path);
	BBitmap* bitmap = NULL;
	if (BEntry(job->path.String()).Exists())
		bitmap = BTranslationUtils::GetBitmapFile(job->path.String());
	if (bitmap != NULL && bitmap->IsValid())
		done.AddPointer("bitmap", bitmap);
	else
		delete bitmap;
	job->target.SendMessage(&done);
	delete job;
	return 0;
}


// Opens a web page (http/https only) or a file in its preferred application.
static void
OpenWithDefaultApp(const BString& target)
{
	if (target.Length() == 0)
		return;
	BString cmd("open ");
	cmd << ShellQuote(target) << " < /dev/null > /dev/null 2>&1 &";
	system(cmd.String());
}


static bool
IsWebURL(const BString& url)
{
	return url.IFindFirst("http://") == 0 || url.IFindFirst("https://") == 0;
}


static BString
FormatSize(off_t bytes)
{
	char text[32];
	if (bytes < 1024)
		snprintf(text, sizeof(text), "%d bytes", (int)bytes);
	else if (bytes < 1024 * 1024)
		snprintf(text, sizeof(text), "%.1f KiB", bytes / 1024.0);
	else
		snprintf(text, sizeof(text), "%.1f MiB", bytes / (1024.0 * 1024.0));
	return BString(text);
}


// pkgman's own download/checksum progress ("foo.hpkg [ KiB]") redraws one
// line with '\r' and is empty of any real number once it's not writing to
// an actual terminal (confirmed by capturing a real pkgman install over a
// plain pipe: the brackets stay blank) -- so there is no byte-level
// percentage to show for that step, from pkgman or from R InstallWizard
// either (it shows the same step as an indeterminate "Installing..." --
// see its Jobs.cpp). What IS real and worth showing live is pkgman's own
// stage-by-step messages (checksum validation, "Applying changes",
// "Cleaning up", "Done") -- this is exactly R InstallWizard's own
// RunCommand/IsWorthLogging filtering (see its PackageTools.cpp): drop
// \r-redrawn progress noise and ANSI escapes, keep only settled lines
// that have an actual letter in them.
static bool
IsWorthLoggingLine(const BString& line)
{
	if (line.Length() == 0)
		return false;
	if (line[line.Length() - 1] == ']' && line.FindLast(" [") >= 0)
		return false;
	for (int32 i = 0; i < line.Length(); i++) {
		if (isalpha((unsigned char)line[i]))
			return true;
	}
	return false;
}

// Like RunCaptured, but sends each settled line (see IsWorthLoggingLine)
// to `target` as a kMsgInstallLog as it arrives, instead of only
// returning the full output once the command has already finished -- the
// live log R AppMarket's own Install button shows, matching R
// InstallWizard's install log instead of a single static status line
// shown only after the fact.
static BString
RunCapturedStreaming(const char* command, const BMessenger& target,
	int* exitStatus)
{
	BString result;
	*exitStatus = -1;
	FILE* pipe = popen(command, "r");
	if (pipe == NULL)
		return result;

	BString line;
	int c;
	while ((c = fgetc(pipe)) != EOF) {
		if (c == '\r') {
			line = "";
		} else if (c == '\n') {
			result << line << "\n";
			BString trimmed(line);
			trimmed.Trim();
			if (IsWorthLoggingLine(trimmed)) {
				BMessage log(kMsgInstallLog);
				log.AddString("text", trimmed);
				target.SendMessage(&log);
			}
			line = "";
		} else if (c == 0x1b) {
			// ESC [ parameters final-byte -- dropped entirely.
			int next = fgetc(pipe);
			if (next == '[') {
				while ((next = fgetc(pipe)) != EOF
						&& !(next >= 0x40 && next <= 0x7e))
					;
			}
		} else if (c >= 0x20 || c == '\t') {
			line << (char)c;
		}
	}
	if (line.Length() > 0) {
		result << line;
		BString trimmed(line);
		trimmed.Trim();
		if (IsWorthLoggingLine(trimmed)) {
			BMessage log(kMsgInstallLog);
			log.AddString("text", trimmed);
			target.SendMessage(&log);
		}
	}
	int status = pclose(pipe);
	if (status != -1 && WIFEXITED(status))
		*exitStatus = WEXITSTATUS(status);
	return result;
}

// The Desktop-worthy target of an installed package under base
// (/boot/system or /boot/home/config): the target of its Deskbar entry, else
// its main apps/ binary. displayName is the name for a Desktop link;
// packagePaths, when given, gets every path of the package under apps/ and
// data/deskbar/menu/.
static bool
ResolveDesktopTarget(const BString& name, const char* base,
	BString* displayName_, BString* targetPath_, BStringList* packagePaths)
{
	BString& displayName = *displayName_;
	BString& targetPath = *targetPath_;
	displayName = "";
	targetPath = "";
	BString packagesDir(base);
	packagesDir << "/packages";
	BDirectory dir(packagesDir.String());
	if (dir.InitCheck() != B_OK)
		return false;

	BString prefix(name);
	prefix << "-";
	BString hpkgName;
	BEntry entry;
	char entryName[B_FILE_NAME_LENGTH];
	dir.Rewind();
	while (dir.GetNextEntry(&entry) == B_OK) {
		if (entry.GetName(entryName) != B_OK)
			continue;
		if (strncmp(entryName, prefix.String(), prefix.Length()) == 0) {
			hpkgName = entryName;
			break;
		}
	}
	if (hpkgName.Length() == 0)
		return false;

	BString hpkgPath(packagesDir);
	hpkgPath << "/" << hpkgName;

	BString listCmd("package list -p '");
	listCmd << hpkgPath << "' 2>/dev/null";
	BString listing = RunCaptured(listCmd.String());

	// A data/deskbar/menu/... entry is what the package itself chose to
	// show -- always installed as a real symlink, so what it resolves to
	// is read directly off disk rather than guessed from the listing.
	const char* p = listing.String();
	while (*p != '\0' && targetPath.Length() == 0) {
		const char* nl = strchr(p, '\n');
		size_t len = nl != NULL ? (size_t)(nl - p) : strlen(p);
		BString line(p, (int32)len);
		line.Trim();
		if (line.FindFirst("data/deskbar/menu/") == 0) {
			BString installedPath(base);
			installedPath << "/";
			installedPath << line;
			BEntry linkEntry(installedPath.String());
			if (linkEntry.IsSymLink()) {
				BEntry resolved(installedPath.String(), true);
				BPath resolvedPath;
				if (resolved.Exists() && !resolved.IsDirectory()
						&& resolved.GetPath(&resolvedPath) == B_OK) {
					int32 lastSlash = line.FindLast('/');
					displayName = lastSlash >= 0
						? BString(line.String() + lastSlash + 1) : line;
					targetPath = resolvedPath.Path();
				}
			}
		}
		if (nl == NULL)
			break;
		p = nl + 1;
	}

	// No Deskbar entry -- fall back to the package's own main apps/
	// binary, the same resolution icon-fetching already uses (see
	// FindMainBinaryPath).
	if (targetPath.Length() == 0) {
		BString binaryPath = FindMainBinaryPath(listing);
		if (binaryPath.Length() > 0) {
			targetPath = base;
			targetPath << "/";
			targetPath << binaryPath;
			int32 lastSlash = binaryPath.FindLast('/');
			displayName = lastSlash >= 0
				? BString(binaryPath.String() + lastSlash + 1) : binaryPath;
		}
	}

	if (packagePaths != NULL) {
		// Every path of the package under apps/ and data/deskbar/menu/: a
		// Desktop link that points at one of them belongs to it.
		const char* q = listing.String();
		while (*q != '\0') {
			const char* nl = strchr(q, '\n');
			size_t len = nl != NULL ? (size_t)(nl - q) : strlen(q);
			BString line(q, (int32)len);
			line.Trim();
			if (line.FindFirst("apps/") == 0
					|| line.FindFirst("data/deskbar/menu/") == 0) {
				BString path(base);
				path << "/" << line;
				packagePaths->Add(path);
			}
			if (nl == NULL)
				break;
			q = nl + 1;
		}
	}
	return targetPath.Length() > 0;
}


// After a successful install (never offered on uninstall), resolves the
// package's own Desktop-worthy target and asks -- synchronously, from
// this background job thread, the same way R InstallWizard asks its own
// post-install question from its own job thread rather than the window's
// -- whether to add it to the Desktop. Mirrors R InstallWizard's
// post-install step (see its AGENTS.md/PackageTools.cpp LaunchTargets),
// minus the system/home choice (R AppMarket only ever installs
// system-wide) and the multi-entry list (every R* package here is a
// single app, not a bundle).
static void
OfferDesktopIcon(const BString& name)
{
	BString displayName;
	BString targetPath;
	if (!ResolveDesktopTarget(name, "/boot/system", &displayName, &targetPath,
			NULL))
		return;

	BString question = TF(kAddDesktopIconQuestion, displayName.String());
	BAlert* alert = new BAlert(T(kWindowTitle), question.String(),
		T(kNoButton), T(kAddToDesktopButton));
	alert->SetShortcut(0, B_ESCAPE);
	int32 choice = alert->Go();
	if (choice != 1)
		return;

	BPath desktopPath;
	if (find_directory(B_DESKTOP_DIRECTORY, &desktopPath) != B_OK)
		return;
	BDirectory desktop(desktopPath.Path());
	if (desktop.InitCheck() != B_OK || desktop.Contains(displayName.String()))
		return;
	desktop.CreateSymLink(displayName.String(), targetPath.String(), NULL);
}

// After an update (or a revert) of the given packages: re-creates every
// Desktop link that belongs to one of them, at the package's current
// target. A link records the path the app had when it was added; an update
// can move the app (into a folder of its own, under another name), and
// even where it does not, the link points at a file the update took away
// and put back, which Tracker may keep showing as a broken link. A link
// belongs to a package when it points at one of the package's apps/ or
// Deskbar paths, or when it points nowhere and has the package's Desktop
// name. The new link keeps the old one's attributes (Tracker's icon
// position) and name.
static void
RefreshDesktopIcons(const BStringList& names, bool home)
{
	BPath desktopPath;
	if (find_directory(B_DESKTOP_DIRECTORY, &desktopPath) != B_OK)
		return;
	BDirectory desktop(desktopPath.Path());
	if (desktop.InitCheck() != B_OK)
		return;
	const char* base = home ? "/boot/home/config" : "/boot/system";

	for (int32 i = 0; i < names.CountStrings(); i++) {
		BString displayName, targetPath;
		BStringList packagePaths;
		if (!ResolveDesktopTarget(names.StringAt(i), base, &displayName,
				&targetPath, &packagePaths))
			continue;

		// The links first: each one fixed is moved back into the Desktop,
		// where reading on would meet it again.
		std::vector<entry_ref> links;
		desktop.Rewind();
		BEntry entry;
		while (desktop.GetNextEntry(&entry, false) == B_OK) {
			entry_ref ref;
			if (entry.IsSymLink() && entry.GetRef(&ref) == B_OK)
				links.push_back(ref);
		}
		for (size_t l = 0; l < links.size(); l++) {
			if (entry.SetTo(&links[l], false) != B_OK)
				continue;
			char linkName[B_FILE_NAME_LENGTH];
			char linkTarget[B_PATH_NAME_LENGTH];
			if (entry.GetName(linkName) != B_OK)
				continue;
			BPath linkPath;
			if (entry.GetPath(&linkPath) != B_OK)
				continue;
			ssize_t length = readlink(linkPath.Path(), linkTarget,
				sizeof(linkTarget) - 1);
			if (length <= 0)
				continue;
			linkTarget[length] = '\0';

			BEntry resolved(linkPath.Path(), true);
			bool dangling = !resolved.Exists();
			bool ours = packagePaths.HasString(linkTarget)
				|| (dangling && displayName == linkName);
			if (!ours)
				continue;

			// Tracker's attributes of the link (its place on the Desktop).
			BMessage attributes;
			{
				BNode node(&entry);
				char attrName[B_ATTR_NAME_LENGTH];
				while (node.InitCheck() == B_OK
						&& node.GetNextAttrName(attrName) == B_OK) {
					attr_info info;
					if (node.GetAttrInfo(attrName, &info) != B_OK
							|| info.size > 65536)
						continue;
					char* data = new char[info.size > 0 ? info.size : 1];
					if (node.ReadAttr(attrName, info.type, 0, data, info.size)
							== info.size) {
						BMessage one;
						one.AddString("name", attrName);
						one.AddInt32("type", (int32)info.type);
						one.AddData("data", B_RAW_TYPE, data, info.size);
						attributes.AddMessage("attr", &one);
					}
					delete[] data;
				}
			}

			// The new link is made and given those attributes in the temp
			// directory (on the boot volume too) and only then moved onto
			// the Desktop: Tracker sees it arrive with its place already set.
			BPath tempPath;
			if (find_directory(B_SYSTEM_TEMP_DIRECTORY, &tempPath) != B_OK)
				continue;
			BDirectory tempDir(tempPath.Path());
			BString tempName;
			tempName.SetToFormat("rappmarket-link-%" B_PRId32 "-%" B_PRId32,
				(int32)find_thread(NULL), i);
			BEntry(&tempDir, tempName.String()).Remove();
			BSymLink link;
			if (tempDir.CreateSymLink(tempName.String(), targetPath.String(),
					&link) != B_OK)
				continue;
			BNode node(&tempDir, tempName.String());
			BMessage one;
			for (int32 a = 0; node.InitCheck() == B_OK
					&& attributes.FindMessage("attr", a, &one) == B_OK; a++) {
				const char* attrName;
				int32 type;
				const void* data;
				ssize_t size;
				if (one.FindString("name", &attrName) == B_OK
						&& one.FindInt32("type", &type) == B_OK
						&& one.FindData("data", B_RAW_TYPE, &data, &size)
							== B_OK)
					node.WriteAttr(attrName, (type_code)type, 0, data, size);
			}
			node.Unset();
			BEntry newEntry(&tempDir, tempName.String());
			if (entry.Remove() != B_OK
					|| newEntry.MoveTo(&desktop, linkName) != B_OK)
				newEntry.Remove();
		}
	}
}

// rust_bin's own REQUIRES includes gcc, binutils, gcc_syslibs_devel and
// haiku_devel -- a native build toolchain this minimal image doesn't ship
// and "RENKU Apps" doesn't carry either. Those four are vendored "Haiku
// Project", not "RENKU", so package_repo flatly refuses to index them
// alongside this repo's own R* packages (a mixed-vendor index is rejected
// outright) -- hence the separate "RENKU System" repo that already
// publishes exactly these four (see pkgman-repo/README.md). Its own
// `haiku` package lacks this image's media-stack fixes, though, so it's
// deliberately never one of R AppMarket's built-in repos: registering it
// permanently would risk a later, unrelated rchromium install silently
// pulling that lesser `haiku` in as a dependency. Added here just long
// enough to resolve rust_bin's own dependencies, then dropped again --
// confirmed safe (the already-installed `haiku` already satisfies
// haiku_devel's own requirement, so nothing about the base system changes)
// and confirmed to leave rust_bin/gcc/binutils/etc. installed and working
// after the repo is gone.
static const char* kSystemRepoURL = "https://pkgman.rainygirl.com/arm64-system";
static const char* kSystemRepoName = "RENKU System";

static void
SendLog(const BMessenger& target, const BString& text)
{
	BMessage log(kMsgInstallLog);
	log.AddString("text", text);
	target.SendMessage(&log);
}


// Names of the job whose installed version is still below the one asked
// for.
static void
FindNotUpdated(const InstallJob* job, BStringList* names, BStringList* versions,
	BStringList* repoUrls)
{
	VersionMap installed;
	CollectInstalledVersions(&installed);
	for (int32 i = 0; i < job->names.CountStrings(); i++) {
		BPackageVersion wanted(job->versions.StringAt(i));
		VersionMap::const_iterator have = installed.find(job->names.StringAt(i));
		if (have != installed.end() && have->second.Compare(wanted) >= 0)
			continue;
		names->Add(job->names.StringAt(i));
		versions->Add(job->versions.StringAt(i));
		repoUrls->Add(job->repoUrls.StringAt(i));
	}
}


// --- the plan ---------------------------------------------------------------
//
// Before pkgman changes anything for real, the same request runs once
// without -y, answering "n": pkgman prints what it would change and stops
// (see safeops::ParsePkgmanPlan for the format). A plan that would remove a
// package nobody asked to remove, downgrade one, or touch the system
// package itself (haiku, haiku_loader, haiku_x86) is refused -- an update
// once deactivated 80 packages, `haiku` among them, and the machine did not
// start again.

// " -R" (--no-refresh) for pkgman install when it has it: the repository
// index it then uses is the one VerifySignedRepos checked, not one it
// downloads itself after the check. Older pkgman lacks it.
static const char*
NoRefreshOption()
{
	static int sHasOption = -1;
	if (sHasOption < 0) {
		BString help = RunCaptured("pkgman install --help < /dev/null 2>&1");
		sHasOption = help.FindFirst("--no-refresh") >= 0 ? 1 : 0;
	}
	return sHasOption == 1 ? " -R" : "";
}


static int
ComparePackageVersions(const std::string& a, const std::string& b)
{
	return BPackageVersion(BString(a.c_str())).Compare(
		BPackageVersion(BString(b.c_str())));
}


// Runs `pkgman <arguments>` -- the job's own request, without -y -- and
// checks what it would change. False, with *refusal saying why, when the
// plan is refused or there is none.
static bool
CheckPlannedChanges(const BString& arguments, const BStringList& requested,
	bool uninstalling, const BMessenger& target, BString* refusal)
{
	SendLog(target, T(kPlanChecking));
	BString cmd("echo n | pkgman ");
	cmd << arguments << " 2>&1";
	BString logLine("$ ");
	logLine << cmd;
	SendLog(target, logLine);
	int exitStatus;
	std::string output = safeops::Run(cmd.String(), &exitStatus);

	safeops::Plan plan;
	safeops::ParsePkgmanPlan(output, &plan);
	safeops::PlanOutcome outcome = safeops::ClassifyPlanRun(plan, exitStatus);
	if (outcome == safeops::kPlanNothingToDo) {
		SendLog(target, "Nothing to do.");
		return true;
	}
	if (outcome != safeops::kPlanListed) {
		// No plan: pkgman crashed, or found no match or problems. The end
		// of what it said, and how it ended.
		std::vector<std::string> lines;
		safeops::SplitLines(output, &lines);
		BString tail;
		int32 shown = 0;
		for (size_t i = lines.size(); i > 0 && shown < 12; i--) {
			std::string line = safeops::Trim(lines[i - 1]);
			if (line.empty() || line.substr(0, 9) == "Continue?")
				continue;
			if (shown > 0)
				tail.Prepend("\n");
			tail.Prepend(line.c_str());
			shown++;
		}
		bool crashed = outcome == safeops::kPlanCrashed;
		if (crashed || tail.Length() == 0) {
			BString ending("pkgman: ");
			if (exitStatus < 0)
				ending << "?";
			else if (exitStatus >= 128) {
				ending << "signal " << exitStatus - 128;
				if (exitStatus - 128 == SIGABRT)
					ending << " (Abort)";
			} else
				ending << "exit status " << exitStatus;
			SendLog(target, ending);
			if (tail.Length() > 0)
				tail << "\n";
			tail << ending;
		}
		*refusal = TF(crashed ? kGuardCrashed : kGuardNoPlan, tail.String());
		return false;
	}

	for (size_t i = 0; i < plan.changes.size(); i++) {
		BString line("  ");
		line << plan.changes[i].line.c_str();
		SendLog(target, line);
	}

	std::vector<std::string> names;
	for (int32 i = 0; i < requested.CountStrings(); i++)
		names.push_back(requested.StringAt(i).String());
	std::vector<std::string> offending;
	safeops::FindUnsafeChanges(plan, names, uninstalling, ComparePackageVersions,
		&offending);
	if (offending.empty())
		return true;

	static const size_t kMaxListed = 25;
	BString list;
	for (size_t i = 0; i < offending.size() && i < kMaxListed; i++) {
		if (i > 0)
			list << "\n";
		list << offending[i].c_str();
	}
	if (offending.size() > kMaxListed)
		list << "\n(+" << (int32)(offending.size() - kMaxListed) << ")";
	*refusal = TF(kGuardRefused, list.String());
	return false;
}


// Takes out of an install or update job the packages already installed in a
// version at least the repository's newest (see safeops::FindAlreadyCurrent:
// pkgman can crash on them) and returns what to say about them, one line
// each; empty when there are none. They go to *current.
static BString
TakeOutAlreadyCurrent(InstallJob* job, BStringList* current)
{
	VersionMap installed, homeInstalled, latest;
	CollectInstalledVersions(&installed);
	CollectInstalledVersions(&homeInstalled, true);
	if (!ForEachRepositoryPackage(CollectLatestVersion, &latest))
		LoadLatestFromVersionsJson(&latest);

	safeops::NameVersionMap have, available;
	std::vector<std::string> requested;
	for (int32 i = 0; i < job->names.CountStrings(); i++) {
		const BString& name = job->names.StringAt(i);
		requested.push_back(name.String());
		VersionMap::const_iterator found = installed.find(name);
		if (found != installed.end())
			have[name.String()] = found->second.ToString().String();
		else if ((found = homeInstalled.find(name)) != homeInstalled.end())
			have[name.String()] = found->second.ToString().String();
		VersionMap::const_iterator best = latest.find(name);
		if (best != latest.end())
			available[name.String()] = best->second.ToString().String();
	}

	std::vector<safeops::CurrentPackage> already;
	std::vector<std::string> remaining;
	safeops::FindAlreadyCurrent(requested, have, available,
		ComparePackageVersions, &already, &remaining);
	BString text;
	for (size_t i = 0; i < already.size(); i++) {
		const safeops::CurrentPackage& package = already[i];
		int32 index = job->names.IndexOf(BString(package.name.c_str()));
		if (index < 0)
			continue;
		job->names.Remove(index);
		if (index < job->versions.CountStrings())
			job->versions.Remove(index);
		if (index < job->repoUrls.CountStrings())
			job->repoUrls.Remove(index);
		current->Add(package.name.c_str());
		if (text.Length() > 0)
			text << "\n";
		if (ComparePackageVersions(package.installed, package.available) > 0) {
			text << TF3(kAlreadyNewer, package.name.c_str(), package.installed.c_str(),
				package.available.c_str());
		} else {
			text << TF2(kAlreadySame, package.name.c_str(),
				package.installed.c_str());
		}
	}
	return text;
}


// Checks the signed repositories before a job installs anything (see
// VerifySignedRepos). False, with *refusal, when they do not verify.
static bool
VerifyBeforeJob(const BMessenger& target, SignatureState* signature,
	BString* refusal, bool* noOpenssl, bool* backupKey)
{
	SendLog(target, T(kSigChecking));
	BString failedRepo, reason;
	*signature = VerifySignedRepos(true, &failedRepo, &reason, noOpenssl, backupKey);
	if (*signature == kSignatureFailed) {
		*refusal = TF2(kSigFailedAlert, failedRepo.String(), reason.String());
		return false;
	}
	if (*signature == kSignatureVerified)
		SendLog(target, T(*backupKey ? kSigVerifiedBackup : kSigVerified));
	return true;
}


// `pkgman update` leaves a package alone when the repository's newer one
// has another vendor (libsolv does not change vendors on an update; older
// builds of some of these packages say "Haiku Project", newer ones
// "RENKU"), and reports nothing to do. Installing the .hpkg file itself is
// an explicit choice the solver accepts, so for each package still below
// its version this downloads <repo>/packages/<name>-<version>-<arch>.hpkg
// and installs those files in one more transaction. pkgman does not check a
// file it is handed, so each one must be in its repository's signed list
// (see IsSignedPackageFile): a package from a repository without one is
// left alone, and a file the list does not name stops the whole step
// (*refusal says why).
static void
UpdateFromFiles(const InstallJob* job, int* exitStatus, BString* refusal)
{
	BStringList names, versions, repoUrls;
	FindNotUpdated(job, &names, &versions, &repoUrls);
	if (names.CountStrings() == 0)
		return;

	BString tmpDir = RunCaptured("mktemp -d");
	tmpDir.Trim();
	if (tmpDir.Length() == 0)
		return;

	BString fileArgs;
	BStringList fileNames;
	int32 files = 0;
	for (int32 i = 0; i < names.CountStrings() && refusal->Length() == 0; i++) {
		const BString& repoUrl = repoUrls.StringAt(i);
		if (safeops::SignedRepoURL(repoUrl.String()).empty())
			continue;
		const char* arches[] = { PackageArch(), "any" };
		for (int32 a = 0; a < 2; a++) {
			BString file(names.StringAt(i));
			file << "-" << versions.StringAt(i) << "-" << arches[a] << ".hpkg";
			BString path(tmpDir);
			path << "/" << file;
			BString url(repoUrl);
			url << "/packages/" << file;
			BString fetch("curl -fsS -o ");
			fetch << ShellQuote(path) << " " << ShellQuote(url) << " 2>/dev/null";
			if (system(fetch.String()) == 0) {
				BString line("$ curl ");
				line << url;
				SendLog(job->target, line);
				if (!IsSignedPackageFile(repoUrl, file, path)) {
					// Not "nothing was changed": pkgman update may have
					// updated other packages of this job already.
					*refusal = repoUrl;
					*refusal << ":\n" << TF(kSigReasonFile, file.String());
					break;
				}
				fileArgs << " " << ShellQuote(path);
				fileNames.Add(names.StringAt(i));
				files++;
				break;
			}
		}
	}

	BString planArgs("install");
	planArgs << NoRefreshOption() << fileArgs;
	if (files > 0 && refusal->Length() == 0
			&& CheckPlannedChanges(planArgs, fileNames, false, job->target, refusal)) {
		BString installCmd("pkgman install -y");
		installCmd << NoRefreshOption() << fileArgs << " < /dev/null 2>&1";
		BString line("$ ");
		line << installCmd;
		SendLog(job->target, line);
		RunCapturedStreaming(installCmd.String(), job->target, exitStatus);
	}

	BString rmCmd("rm -rf ");
	rmCmd << ShellQuote(tmpDir);
	system(rmCmd.String());
}


// --- history ----------------------------------------------------------------
//
// What each job changed, one line per package (see safeops::AppendHistory):
// the versions before and after it, read from the package kit.

static BString
HistoryPath()
{
	BPath path;
	if (find_directory(B_USER_SETTINGS_DIRECTORY, &path) != B_OK)
		return BString();
	path.Append("RAppMarket_history");
	return BString(path.Path());
}


static const char*
HistoryAction(JobKind kind)
{
	switch (kind) {
		case kJobUninstall:
			return "uninstall";
		case kJobUpdate:
			return "update";
		case kJobRevert:
			return "revert";
		default:
			return "install";
	}
}


static BString
InstalledVersionOf(const BString& name, const VersionMap& first, const VersionMap& second)
{
	VersionMap::const_iterator found = first.find(name);
	if (found != first.end())
		return found->second.ToString();
	found = second.find(name);
	return found != second.end() ? found->second.ToString() : BString();
}


// Appends one line per package of `job`: its version before (from
// beforeSystem/beforeHome) and now, and whether that package ended where
// the job meant it to.
static void
RecordHistory(const InstallJob* job, const VersionMap& beforeSystem,
	const VersionMap& beforeHome, bool refused)
{
	BString path = HistoryPath();
	if (path.Length() == 0)
		return;
	VersionMap afterSystem, afterHome;
	CollectInstalledVersions(&afterSystem);
	CollectInstalledVersions(&afterHome, true);
	const VersionMap& before1 = job->home ? beforeHome : beforeSystem;
	const VersionMap& before2 = job->home ? beforeSystem : beforeHome;
	const VersionMap& after1 = job->home ? afterHome : afterSystem;
	const VersionMap& after2 = job->home ? afterSystem : afterHome;

	std::vector<safeops::HistoryEntry> entries;
	for (int32 i = 0; i < job->names.CountStrings(); i++) {
		const BString& name = job->names.StringAt(i);
		BString wanted = i < job->versions.CountStrings()
			? job->versions.StringAt(i) : BString();
		safeops::HistoryEntry entry;
		entry.time = (long long)time(NULL);
		entry.action = HistoryAction(job->kind);
		entry.name = name.String();
		entry.from = InstalledVersionOf(name, before1, before2).String();
		entry.to = InstalledVersionOf(name, after1, after2).String();
		bool reached;
		switch (job->kind) {
			case kJobUninstall:
				reached = entry.to.empty();
				break;
			case kJobUpdate:
				reached = !entry.to.empty() && (wanted.Length() == 0
					|| ComparePackageVersions(entry.to, wanted.String()) >= 0);
				break;
			case kJobRevert:
				reached = entry.to == wanted.String();
				break;
			default:
				reached = !entry.to.empty();
				break;
		}
		// Refused, but this package was already where it was meant to be
		// (another package of the job stopped it): it did not change.
		if (reached && entry.from == entry.to && refused)
			reached = false;
		entry.result = reached ? "ok" : (refused ? "refused" : "failed");
		entries.push_back(entry);
	}
	safeops::AppendHistory(path.String(), entries);
}


static int32
InstallThreadFunc(void* data)
{
	InstallJob* job = (InstallJob*)data;

	// For the history: what is installed before the job.
	VersionMap beforeSystem, beforeHome;
	CollectInstalledVersions(&beforeSystem);
	CollectInstalledVersions(&beforeHome, true);

	bool addedSystemRepo = false;
	if (job->kind != kJobUninstall && job->names.HasString("rust_bin")
			&& strcmp(CurrentArch(), "arm64") == 0 && !IsRepoKnown(kSystemRepoURL)) {
		BMessage repoLog(kMsgInstallLog);
		repoLog.AddString("text",
			"rust_bin needs a native toolchain -- adding the RENKU System repo for it...");
		job->target.SendMessage(&repoLog);

		BString addCmd("pkgman add-repo '");
		addCmd << kSystemRepoURL << "' < /dev/null >/dev/null 2>&1";
		RunCaptured(addCmd.String());
		addedSystemRepo = IsRepoKnown(kSystemRepoURL);
	}

	for (int32 i = 0; i < job->addRepos.CountStrings(); i++) {
		const BString& url = job->addRepos.StringAt(i);
		if (IsRepoKnown(url.String()))
			continue;
		SendLog(job->target, TF(kAddingRepo, url.String()));
		BString addCmd("pkgman add-repo ");
		addCmd << ShellQuote(url) << " < /dev/null >/dev/null 2>&1";
		RunCaptured(addCmd.String());
	}

	// The request: pkgman <verb><options><operands>.
	const char* verb = job->kind == kJobUninstall ? "uninstall"
		: (job->kind == kJobUpdate ? "update" : "install");
	BString options;
	if (job->home)
		options << " -H";
	// install and revert use the index checked below (an update always
	// refreshes; see further down).
	if (job->kind == kJobInstall || job->kind == kJobRevert)
		options << NoRefreshOption();

	BString refusal;
	bool stopped = false;

	// Packages already as new as the repository's are not handed to pkgman
	// (see TakeOutAlreadyCurrent); when that leaves nothing, the job stops
	// there and says so.
	BStringList alreadyCurrent;
	BString notice;
	if (job->kind == kJobInstall || job->kind == kJobUpdate) {
		notice = TakeOutAlreadyCurrent(job, &alreadyCurrent);
		if (notice.Length() > 0)
			SendLog(job->target, notice);
		if (job->names.CountStrings() == 0)
			stopped = true;
	}
	bool nothingLeft = stopped;

	BString operands;
	BString revertDir;
	if (job->kind == kJobRevert) {
		// A copy: the state folder keeps its file as the system left it.
		revertDir = RunCaptured("mktemp -d");
		revertDir.Trim();
		BString copy(revertDir);
		copy << "/" << BPath(job->revertPath.String()).Leaf();
		BString cp("cp ");
		cp << ShellQuote(job->revertPath) << " " << ShellQuote(copy) << " 2>/dev/null";
		if (revertDir.Length() == 0 || system(cp.String()) != 0) {
			SendLog(job->target, BString("cp: ") << job->revertPath);
			stopped = true;
		}
		operands << " " << ShellQuote(copy);
	} else {
		// Package names come from packages.txt, a trusted source we just
		// fetched ourselves, or (a bundle's) from bundles.txt and the
		// repository caches -- quoted either way.
		for (int32 i = 0; i < job->names.CountStrings(); i++)
			operands << " " << ShellQuote(job->names.StringAt(i));
	}

	// Whatever pkgman installs may come from pkgman.rainygirl.com: its
	// signature first (an uninstall downloads nothing). `pkgman update` has
	// no --no-refresh and refreshes on every run, the plan check's included,
	// so for an update the signature is checked after that run, right
	// before the real one, and again after it.
	SignatureState signature = kSignatureNone;
	bool noOpenssl = false, backupKey = false;
	if (!stopped && (job->kind == kJobInstall || job->kind == kJobRevert))
		stopped = !VerifyBeforeJob(job->target, &signature, &refusal, &noOpenssl,
			&backupKey);

	if (!stopped) {
		BString planArgs(verb);
		planArgs << options << operands;
		stopped = !CheckPlannedChanges(planArgs, job->names,
			job->kind == kJobUninstall, job->target, &refusal);
	}

	if (!stopped && job->kind == kJobUpdate)
		stopped = !VerifyBeforeJob(job->target, &signature, &refusal, &noOpenssl,
			&backupKey);

	BString output;
	if (!stopped) {
		BString cmd("pkgman ");
		cmd << verb << " -y" << options << operands << " < /dev/null 2>&1";
		BString logLine("$ ");
		logLine << cmd;
		SendLog(job->target, logLine);

		int exitStatus;
		output = RunCapturedStreaming(cmd.String(), job->target, &exitStatus);

		if (job->kind == kJobUpdate) {
			BString failedRepo, reason;
			if (VerifySignedRepos(false, &failedRepo, &reason) == kSignatureFailed) {
				signature = kSignatureFailed;
				refusal = failedRepo;
				refusal << ":\n" << T(kSigChangedDuringUpdate);
			} else
				UpdateFromFiles(job, &exitStatus, &refusal);
		}
	}

	if (revertDir.Length() > 0) {
		BString rmCmd("rm -rf ");
		rmCmd << ShellQuote(revertDir);
		system(rmCmd.String());
	}

	if (addedSystemRepo) {
		BMessage dropLog(kMsgInstallLog);
		dropLog.AddString("text", "Removing the RENKU System repo again...");
		job->target.SendMessage(&dropLog);

		// drop-repo asks the same kind of interactive confirmation add-repo
		// does -- "echo yes |" answers it instead of leaving the prompt to
		// reread EOF forever (see IsRepoKnown's own note on add-repo).
		BString dropCmd("echo yes | pkgman drop-repo '");
		dropCmd << kSystemRepoName << "' >/dev/null 2>&1";
		RunCaptured(dropCmd.String());
	}

	// An update leaves the package installed either way: it went through
	// when every package is at its new version; a revert, when the package
	// is at the older one.
	bool success = !stopped && refusal.Length() == 0;
	if (refusal.Length() > 0)
		SendLog(job->target, refusal);
	if (!success) {
		// Stopped before pkgman changed anything, or refused.
	} else if (job->kind == kJobUpdate) {
		BStringList names, versions, repoUrls;
		FindNotUpdated(job, &names, &versions, &repoUrls);
		success = names.CountStrings() == 0;
	} else if (job->kind == kJobRevert) {
		VersionMap installed;
		CollectInstalledVersions(&installed, job->home);
		VersionMap::const_iterator have = installed.find(job->names.StringAt(0));
		success = have != installed.end() && have->second.Compare(
			BPackageVersion(job->versions.StringAt(0))) == 0;
	} else {
		VersionMap homeInstalled;
		if (job->home)
			CollectInstalledVersions(&homeInstalled, true);
		for (int32 i = 0; i < job->names.CountStrings(); i++) {
			const BString& name = job->names.StringAt(i);
			bool installed = job->home ? homeInstalled.find(name) != homeInstalled.end()
				: IsPackageInstalled(name);
			if (installed != (job->kind == kJobInstall))
				success = false;
		}
	}
	BMessage done(kMsgOpDone);
	if (!nothingLeft && job->names.CountStrings() > 0) {
		RecordHistory(job, beforeSystem, beforeHome, refusal.Length() > 0);
		done.AddBool("history", true);
	}

	if (success && job->kind == kJobInstall && job->names.CountStrings() == 1)
		OfferDesktopIcon(job->names.StringAt(0));
	if (success && (job->kind == kJobUpdate || job->kind == kJobRevert))
		RefreshDesktopIcons(job->names, job->home);

	for (int32 i = 0; i < job->names.CountStrings(); i++)
		done.AddString("name", job->names.StringAt(i));
	for (int32 i = 0; i < alreadyCurrent.CountStrings(); i++)
		done.AddString("name", alreadyCurrent.StringAt(i));
	done.AddInt32("kind", job->kind);
	done.AddBool("success", success);
	done.AddString("output", output);
	done.AddString("refusal", refusal);
	done.AddInt32("signature", signature);
	done.AddBool("signoopenssl", noOpenssl);
	done.AddBool("sigbackup", backupKey);
	if (notice.Length() > 0) {
		// Nothing else to do: the status line says why (the one package's
		// line, or "not changed").
		if (nothingLeft) {
			done.AddBool("unchanged", true);
			if (alreadyCurrent.CountStrings() == 1)
				done.AddString("status", notice);
			notice << "\n\n" << T(kNothingChanged);
		}
		done.AddString("notice", notice);
	}
	job->target.SendMessage(&done);

	delete job;
	return 0;
}


// --- bundles --------------------------------------------------------------
//
// Recommended sets of packages, defined in bundles.txt (see the file for
// its format, and Bundles.h for how a set is resolved): the copy on
// GitHub's main branch when it can be fetched, so a set can change without
// a new R AppMarket, else the one this package installed; plus the user's
// own RAppMarket_bundles.txt in the settings folder, if there is one. Each
// set is resolved here against this architecture's repository; a package
// it does not have may be one already installed or one another configured
// repository has (python3.14, curl and the like); what none has is skipped.

static const char* kBundlesURL
	= "https://raw.githubusercontent.com/rainygirl/renkuos-rappmarket/main/bundles.txt";
static const char* kRepoBase = "https://pkgman.rainygirl.com/";

static BString
ReadTextFile(const char* path)
{
	BString text;
	BFile file(path, B_READ_ONLY);
	off_t size;
	if (file.InitCheck() != B_OK || file.GetSize(&size) != B_OK || size <= 0
			|| size > 1024 * 1024)
		return text;
	char* buffer = text.LockBuffer((int32)size + 1);
	ssize_t read = file.Read(buffer, (size_t)size);
	text.UnlockBuffer(read > 0 ? (int32)read : 0);
	return text;
}

static BString
RepoURLForFamily(const BString& family)
{
	BString url(kRepoBase);
	url << PackageArch();
	if (family.Length() > 0)
		url << "-" << family;
	return url;
}

static void
SplitListLines(const BString& text, bundles::Names* lines)
{
	std::vector<std::string> all;
	safeops::SplitLines(text.String(), &all);
	for (size_t i = 0; i < all.size(); i++) {
		std::string line = safeops::Trim(all[i]);
		if (!line.empty())
			lines->push_back(line);
	}
}

static bool
CollectRepositoryName(void* context, const BPackageInfo& info)
{
	((std::set<std::string>*)context)->insert(info.Name().String());
	return true;
}

// What LoadBundles resolves bundles against: the RENKU Apps package lists
// (fetched as needed), the installed packages and every configured
// repository's local cache (read once, when first needed; empty on R1
// Beta 4, whose libpackage cannot list a cache: there a package only our
// repository has is all a bundle offers, as before).
class BundleSources : public bundles::Sources {
public:
	BundleSources(const BString& mainList)
		:
		fCachesRead(false)
	{
		SplitListLines(mainList, &fLists[std::string()]);
	}

	virtual const bundles::Names& List(const std::string& family)
	{
		std::map<std::string, bundles::Names>::iterator found = fLists.find(family);
		if (found != fLists.end())
			return found->second;
		BString url = RepoURLForFamily(family.c_str());
		url << "/packages.txt";
		BString cmd("curl -fsS ");
		cmd << ShellQuote(url) << " 2>/dev/null";
		bundles::Names& list = fLists[family];
		SplitListLines(RunCaptured(cmd.String()), &list);
		return list;
	}

	virtual bool IsInstalled(const std::string& name)
	{
		return IsPackageInstalled(name.c_str());
	}

	virtual bool IsInAnyRepository(const std::string& name)
	{
		if (!fCachesRead) {
			ForEachRepositoryPackage(CollectRepositoryName, &fRepositoryNames);
			fCachesRead = true;
		}
		return fRepositoryNames.find(name) != fRepositoryNames.end();
	}

private:
	std::map<std::string, bundles::Names> fLists;
	bool fCachesRead;
	std::set<std::string> fRepositoryNames;
};

// Adds a "bundle" message per bundle that has anything for this
// architecture: "title", "about" (in the UI language), "package" and
// "repo" strings. `mainList` is this architecture's packages.txt.
static void
LoadBundles(const BString& mainList, BMessage* reply)
{
	BString fetch("curl -fsSL '");
	fetch << kBundlesURL << "' 2>/dev/null";
	BString text = RunCaptured(fetch.String());
	if (text.FindFirst("bundle ") < 0) {
		BPath path;
		if (find_directory(B_SYSTEM_DATA_DIRECTORY, &path) == B_OK) {
			path.Append("rappmarket/bundles.txt");
			text = ReadTextFile(path.Path());
		}
	}
	BPath userPath;
	if (find_directory(B_USER_SETTINGS_DIRECTORY, &userPath) == B_OK) {
		userPath.Append("RAppMarket_bundles.txt");
		text << "\n" << ReadTextFile(userPath.Path());
	}

	std::vector<bundles::Def> defs;
	bundles::Parse(text.String(), kLanguageCodes, 6, &defs);

	BundleSources sources(mainList);
	bool x86Gcc2 = strcmp(PackageArch(), "x86_gcc2") == 0;
	int language = LanguageIndex();
	for (size_t i = 0; i < defs.size(); i++) {
		bundles::Names packages, families;
		bundles::Resolve(defs[i], x86Gcc2, &sources, &packages, &families);
		if (packages.empty())
			continue;
		const bundles::Def& def = defs[i];
		BMessage bundle;
		bundle.AddString("id", def.id.c_str());
		bundle.AddString("title", (!def.title[language].empty()
			? def.title[language] : (!def.title[0].empty() ? def.title[0] : def.id)).c_str());
		bundle.AddString("about", (!def.about[language].empty()
			? def.about[language] : def.about[0]).c_str());
		for (size_t p = 0; p < packages.size(); p++)
			bundle.AddString("package", packages[p].c_str());
		for (size_t r = 0; r < families.size(); r++)
			bundle.AddString("repo", RepoURLForFamily(families[r].c_str()));
		reply->AddMessage("bundle", &bundle);
	}
}

// Appends every non-blank, trimmed line of `listing` to `names` as a
// "package"/"repo"/"repourl" triple (parallel arrays, same index),
// skipping any package name already present -- a package can
// legitimately appear in more than one repo's packages.txt, and the
// first repo to list it wins the display tag.
static void
AppendUniqueLines(const BString& listing, const char* repo,
	const char* repoUrl, BMessage* names)
{
	const char* p = listing.String();
	while (*p != '\0') {
		const char* nl = strchr(p, '\n');
		size_t len = nl != NULL ? (size_t)(nl - p) : strlen(p);
		if (len > 0) {
			BString name(p, (int32)len);
			name.Trim();
			if (name.Length() > 0) {
				BString existing;
				bool found = false;
				for (int32 i = 0;
						names->FindString("package", i, &existing) == B_OK; i++) {
					if (existing == name) {
						found = true;
						break;
					}
				}
				if (!found) {
					names->AddString("package", name);
					names->AddString("repo", repo);
					names->AddString("repourl", repoUrl);
				}
			}
		}
		if (nl == NULL)
			break;
		p = nl + 1;
	}
}

static int32
RefreshThreadFunc(void* data)
{
	RefreshJob* job = (RefreshJob*)data;

	BMessage done(kMsgRefreshDone);
	bool any = false;
	BString mainList;
	BString mainUrl = RepoURLForFamily(BString());
	// Why the list could not be fetched: curl's exit status, for the main
	// repository if it failed, else the first that did.
	int failedStatus = 0;
	BString failedUrl;
	// drop-repo asks for confirmation like add-repo does (see
	// InstallThreadFunc's own drop-repo).
	for (int32 i = 0; i < job->dropUrls.CountStrings(); i++) {
		BString name = PkgmanRepoName(job->dropUrls.StringAt(i));
		if (name.Length() == 0)
			continue;
		BString dropCmd("echo yes | pkgman drop-repo ");
		dropCmd << ShellQuote(name) << " >/dev/null 2>&1";
		RunCaptured(dropCmd.String());
	}
	for (int32 i = 0; i < job->repoUrls->CountItems(); i++) {
		const BString& url = *job->repoUrls->ItemAt(i);

		if (!IsRepoKnown(url.String())) {
			BString addCmd("pkgman add-repo '");
			addCmd << url << "' < /dev/null >/dev/null 2>&1";
			RunCaptured(addCmd.String());
		}

		BString listCmd("curl -fsS '");
		listCmd << url << "/packages.txt' 2>/dev/null";
		int status;
		BString listing(safeops::Run(listCmd.String(), &status).c_str());
		if (listing.Length() == 0 && status != 0
				&& (failedStatus == 0 || url == mainUrl)) {
			failedStatus = status;
			failedUrl = url;
			failedUrl << "/packages.txt";
		}
		if (url == mainUrl)
			mainList = listing;
		if (listing.Length() > 0) {
			any = true;
			AppendUniqueLines(listing, HostFromURL(url.String()).String(),
				url.String(), &done);
		}
	}

	// A "shortdesc"/"fulldesc" pair per package, same index order as
	// "package" above, all read from the local repo caches in one pass
	// here rather than lazily per selection, so neither a row's blurb nor
	// the detail panel's full text ever makes the user wait.
	PackageTextMap texts;
	LoadRepoPackageTexts(&texts);
	BString pkgName;
	for (int32 i = 0; done.FindString("package", i, &pkgName) == B_OK; i++) {
		BString shortDesc, fullDesc, homepage;
		PackageTextMap::const_iterator found = texts.find(pkgName);
		if (found != texts.end()) {
			SetPackageTexts(pkgName, found->second.summary,
				found->second.description, &shortDesc, &fullDesc);
			homepage = found->second.homepage;
		} else
			FetchPackageInfo(pkgName, &shortDesc, &fullDesc);
		done.AddString("shortdesc", shortDesc);
		done.AddString("fulldesc", fullDesc);
		done.AddString("homepage", homepage);
	}

	LoadBundles(mainList, &done);

	done.AddBool("success", any);
	if (!any && failedStatus != 0)
		done.AddString("problem", DescribeCurlFailure(failedStatus, failedUrl));
	job->target.SendMessage(&done);

	delete job->repoUrls;
	delete job;
	return 0;
}

static const uint32 kMsgAddRepoConfirm = 'RARC';

// A small floating window for typing in a repo URL -- Haiku has no
// built-in single-line-input alert, so this is the minimal custom
// window that does the same job. Not modal: the main window stays
// usable while this is open, and closing this one (Cancel, the window
// close box, or Add) never affects it beyond the one kMsgAddRepo it
// sends on success.
class AddRepoWindow : public BWindow {
public:
	AddRepoWindow(BMessenger target)
		:
		BWindow(BRect(150, 150, 150 + Px(400), 150 + Px(80)), T(kAddRepoWindowTitle),
			B_TITLED_WINDOW,
			B_NOT_RESIZABLE | B_NOT_ZOOMABLE | B_AUTO_UPDATE_SIZE_LIMITS),
		fTarget(target)
	{
		fUrlControl = new BTextControl("url", T(kAddRepoURLLabel), "", NULL);

		BButton* addButton = new BButton("add", T(kAddRepoButton),
			new BMessage(kMsgAddRepoConfirm));
		// Cancel's own invocation message is the system "please close"
		// message directly -- BWindow already handles that by quitting,
		// so there's no need for a dedicated handler just to call Quit().
		BButton* cancelButton = new BButton("cancel", T(kCancelButton),
			new BMessage(B_QUIT_REQUESTED));

		BLayoutBuilder::Group<>(this, B_VERTICAL, 10)
			.SetInsets(10)
			.Add(fUrlControl)
			.AddGroup(B_HORIZONTAL, 10)
				.AddGlue()
				.Add(cancelButton)
				.Add(addButton)
			.End();

		addButton->MakeDefault(true);
		fUrlControl->MakeFocus(true);
	}

	void MessageReceived(BMessage* message)
	{
		if (message->what == kMsgAddRepoConfirm) {
			BString url(fUrlControl->Text());
			url.Trim();
			while (url.Length() > 0 && url[url.Length() - 1] == '/')
				url.Remove(url.Length() - 1, 1);
			if (url.Length() > 0) {
				BMessage add(kMsgAddRepo);
				add.AddString("url", url);
				fTarget.SendMessage(&add);
			}
			PostMessage(B_QUIT_REQUESTED);
			return;
		}
		BWindow::MessageReceived(message);
	}

private:
	BMessenger fTarget;
	BTextControl* fUrlControl;
};

// --- the detail panel ---------------------------------------------------------
//
// Left of the description: the selected package's icon, its homepage (a
// link), installed and download sizes, and a screenshot when the repository
// has one. Its size is fixed, so it never makes the window grow (the VAIO
// P's screen is 1600x768).

#define kDetailPanelWidth Px(250.0f)

// The icon, drawn at kIconPreviewSize; keeps a copy of the bitmap it shows.
class IconView : public BView {
public:
	IconView(const char* name)
		:
		BView(name, B_WILL_DRAW),
		fIcon(NULL)
	{
		SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
		BSize size(kIconPreviewSize - 1, kIconPreviewSize - 1);
		SetExplicitMinSize(size);
		SetExplicitMaxSize(size);
		SetExplicitPreferredSize(size);
		SetExplicitAlignment(BAlignment(B_ALIGN_LEFT, B_ALIGN_TOP));
	}

	~IconView()
	{
		delete fIcon;
	}

	void SetIcon(const BBitmap* icon)
	{
		delete fIcon;
		fIcon = icon != NULL ? new BBitmap(icon) : NULL;
		Invalidate();
	}

	void Draw(BRect updateRect)
	{
		if (fIcon == NULL)
			return;
		SetDrawingMode(B_OP_ALPHA);
		DrawBitmap(fIcon, fIcon->Bounds(), Bounds());
		SetDrawingMode(B_OP_COPY);
	}

private:
	BBitmap* fIcon;
};


// A web address that opens in the default browser when clicked. Its text
// is the whole URL (hey reads it); it draws as much as fits.
class LinkView : public BStringView {
public:
	LinkView(const char* name)
		:
		BStringView(name, "")
	{
		SetExplicitMinSize(BSize(Px(40), B_SIZE_UNSET));
		SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNSET));
	}

	void SetURL(const BString& url)
	{
		SetText(url.String());
		SetToolTip(url.Length() > 0 ? url.String() : NULL);
		Invalidate();
	}

	void Draw(BRect updateRect)
	{
		BString text(Text());
		if (text.Length() == 0)
			return;
		BFont font;
		GetFont(&font);
		font_height fh;
		font.GetHeight(&fh);
		font.TruncateString(&text, B_TRUNCATE_MIDDLE, Bounds().Width());
		rgb_color link = MakeColor(33, 110, 200);
		SetHighColor(link);
		float baseline = ceilf(fh.ascent);
		DrawString(text.String(), BPoint(0, baseline));
		StrokeLine(BPoint(0, baseline + 1),
			BPoint(font.StringWidth(text.String()), baseline + 1));
	}

	void MouseDown(BPoint where)
	{
		BString url(Text());
		if (IsWebURL(url))
			OpenWithDefaultApp(url);
	}
};


// A screenshot, scaled down to fit (never up), top-left; a click opens the
// file in its viewer. The bitmap belongs to the window's cache.
class ScreenshotView : public BView {
public:
	ScreenshotView(const char* name)
		:
		BView(name, B_WILL_DRAW | B_FULL_UPDATE_ON_RESIZE),
		fBitmap(NULL)
	{
		SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
		SetExplicitMinSize(BSize(0, 0));
		SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNLIMITED));
	}

	void SetScreenshot(const BBitmap* bitmap, const BString& path)
	{
		if (bitmap == fBitmap && path == fPath)
			return;
		fBitmap = bitmap;
		fPath = path;
		SetToolTip(bitmap != NULL ? path.String() : NULL);
		Invalidate();
	}

	void Draw(BRect updateRect)
	{
		if (fBitmap == NULL)
			return;
		BRect source = fBitmap->Bounds();
		BRect bounds = Bounds();
		float scale = std::min(1.0f, std::min((bounds.Width() + 1) / (source.Width() + 1),
			(bounds.Height() + 1) / (source.Height() + 1)));
		float width = floorf((source.Width() + 1) * scale);
		float height = floorf((source.Height() + 1) * scale);
		if (width < 2 || height < 2)
			return;
		BRect target(0, 0, width - 1, height - 1);
		DrawBitmap(fBitmap, source, target, B_FILTER_BITMAP_BILINEAR);
		SetHighColor(tint_color(ui_color(B_PANEL_BACKGROUND_COLOR), B_DARKEN_2_TINT));
		StrokeRect(target);
	}

	void MouseDown(BPoint where)
	{
		if (fBitmap != NULL)
			OpenWithDefaultApp(fPath);
	}

private:
	const BBitmap* fBitmap;
	BString fPath;
};


// --- the History window ------------------------------------------------------

static BString
HistoryTimeText(long long when)
{
	time_t seconds = (time_t)when;
	struct tm local;
	char text[64];
	if (localtime_r(&seconds, &local) == NULL
			|| strftime(text, sizeof(text), "%Y-%m-%d %H:%M", &local) == 0)
		return BString();
	return BString(text);
}


static const char*
HistoryActionText(const std::string& action)
{
	if (action == "install")
		return T(kInstall);
	if (action == "uninstall")
		return T(kUninstall);
	if (action == "update")
		return T(kUpdate);
	if (action == "revert")
		return T(kRevertButton);
	return action.c_str();
}


static const char*
HistoryResultText(const std::string& result)
{
	if (result == "ok")
		return T(kHistoryResultOK);
	if (result == "refused")
		return T(kHistoryResultRefused);
	return T(kHistoryResultFailed);
}


static BString
HistoryVersionsText(const safeops::HistoryEntry& entry)
{
	BString text(entry.from.empty() ? "\xe2\x80\x94" : entry.from.c_str());
	text << " \xe2\x86\x92 " << (entry.to.empty() ? "\xe2\x80\x94" : entry.to.c_str());
	return text;
}


// One entry: time, action, package, versions, result in columns.
class HistoryItem : public BListItem {
public:
	HistoryItem(const safeops::HistoryEntry& entry)
		:
		fEntry(entry)
	{
	}

	void Update(BView* owner, const BFont* font)
	{
		BListItem::Update(owner, font);
		font_height fh;
		font->GetHeight(&fh);
		SetHeight(ceilf(fh.ascent + fh.descent + fh.leading) + Px(6));
	}

	void DrawItem(BView* owner, BRect frame, bool complete)
	{
		rgb_color background = IsSelected()
			? ui_color(B_LIST_SELECTED_BACKGROUND_COLOR)
			: ui_color(B_LIST_BACKGROUND_COLOR);
		rgb_color text = IsSelected()
			? ui_color(B_LIST_SELECTED_ITEM_TEXT_COLOR)
			: ui_color(B_LIST_ITEM_TEXT_COLOR);
		owner->SetLowColor(background);
		owner->SetHighColor(background);
		owner->FillRect(frame);

		font_height fh;
		owner->GetFontHeight(&fh);
		float baseline = frame.top + Px(3) + ceilf(fh.ascent);
		const float columns[] = { Px(6), Px(140), Px(240), Px(400), Px(600) };
		BString cells[5];
		cells[0] = HistoryTimeText(fEntry.time);
		cells[1] = HistoryActionText(fEntry.action);
		cells[2] = fEntry.name.c_str();
		cells[3] = HistoryVersionsText(fEntry);
		cells[4] = HistoryResultText(fEntry.result);
		for (int32 i = 0; i < 5; i++) {
			float right = i < 4 ? columns[i + 1] - Px(8) : frame.right - Px(4);
			BString cell(cells[i]);
			owner->TruncateString(&cell, B_TRUNCATE_END, right - columns[i]);
			owner->SetHighColor(i == 4 && fEntry.result == "failed" && !IsSelected()
				? MakeColor(198, 40, 40) : text);
			owner->DrawString(cell.String(), BPoint(frame.left + columns[i], baseline));
		}
	}

	const safeops::HistoryEntry& Entry() const { return fEntry; }

private:
	safeops::HistoryEntry fEntry;
};


// Lists ~/config/settings/RAppMarket_history, newest first. For a selected
// entry, "Revert to before this" asks the main window to install again the
// version the package had before it -- the Revert job, with a package file
// the system kept in a state_* folder -- and is greyed out when there is no
// such file.
class HistoryWindow : public BWindow {
public:
	HistoryWindow(BRect frame, BMessenger target)
		:
		BWindow(frame, T(kHistoryWindowTitle), B_TITLED_WINDOW,
			B_ASYNCHRONOUS_CONTROLS),
		fTarget(target),
		fCanRevert(false),
		fRevertHome(false)
	{
		fList = new BListView("history", B_SINGLE_SELECTION_LIST);
		fList->SetSelectionMessage(new BMessage(kMsgHistorySelect));
		BScrollView* listScroll = new BScrollView("history-scroll", fList, 0, false,
			true);

		fDetail = new BTextView("history-detail");
		fDetail->MakeEditable(false);
		fDetail->SetWordWrap(true);
		fDetail->SetInsets(4, 4, 4, 4);
		fDetail->SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
		BScrollView* detailScroll = new BScrollView("history-detail-scroll", fDetail, 0,
			false, false, B_FANCY_BORDER);
		detailScroll->SetExplicitMinSize(BSize(B_SIZE_UNSET, Px(60)));
		detailScroll->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, Px(60)));

		fRevertButton = new BButton("history-revert", T(kHistoryRevertButton),
			new BMessage(kMsgHistoryRevert));
		fRevertButton->SetEnabled(false);

		BLayoutBuilder::Group<>(this, B_VERTICAL, 10)
			.SetInsets(10)
			.Add(listScroll, 1)
			.Add(detailScroll)
			.AddGroup(B_HORIZONTAL, 10)
				.AddGlue()
				.Add(fRevertButton)
			.End();

		PostMessage(kMsgHistoryLoad);
	}

	~HistoryWindow()
	{
		_Clear();
	}

	void MessageReceived(BMessage* message)
	{
		switch (message->what) {
			case kMsgHistoryLoad:
			case kMsgHistoryChanged:
			{
				_Load();
				bool activate = false;
				if (message->FindBool("activate", &activate) == B_OK && activate)
					Activate();
				break;
			}

			case kMsgHistorySelect:
				_ShowSelected();
				break;

			case kMsgHistoryRevert:
			{
				if (!fCanRevert)
					break;
				BMessage request(kMsgHistoryRevert);
				request.AddString("name", fRevertName);
				request.AddString("version", fRevertVersion);
				request.AddString("from", fRevertFrom);
				request.AddString("path", fRevertPath);
				request.AddBool("home", fRevertHome);
				fTarget.SendMessage(&request);
				break;
			}

			default:
				BWindow::MessageReceived(message);
		}
	}

private:
	void _Clear()
	{
		for (int32 i = fList->CountItems() - 1; i >= 0; i--)
			delete fList->RemoveItem(i);
	}

	void _Load()
	{
		int32 selected = fList->CurrentSelection();
		int32 oldCount = fList->CountItems();
		_Clear();
		fSystem.clear();
		fHome.clear();
		fKept.clear();
		CollectInstalledVersions(&fSystem);
		CollectInstalledVersions(&fHome, true);
		FindKeptPackageFiles(&fKept);

		std::string text;
		std::vector<safeops::HistoryEntry> entries;
		BString path = HistoryPath();
		if (path.Length() > 0 && safeops::ReadFile(path.String(), &text))
			safeops::ParseHistory(text, &entries);
		for (size_t i = 0; i < entries.size(); i++)
			fList->AddItem(new HistoryItem(entries[i]));
		// New entries go on top: the selection moves down with its entry.
		if (selected >= 0)
			selected += fList->CountItems() - oldCount;
		if (selected >= 0 && selected < fList->CountItems())
			fList->Select(selected);
		_ShowSelected();
	}

	void _ShowSelected()
	{
		fCanRevert = false;
		HistoryItem* item = (HistoryItem*)fList->ItemAt(fList->CurrentSelection());
		if (item == NULL) {
			fDetail->SetText(fList->CountItems() == 0 ? T(kHistoryEmpty) : "");
			fRevertButton->SetEnabled(false);
			return;
		}
		const safeops::HistoryEntry& entry = item->Entry();
		BString name(entry.name.c_str());
		BString before(entry.from.c_str());
		BString current = InstalledVersionOf(name, fSystem, fHome);

		BString text(HistoryTimeText(entry.time));
		text << "  " << HistoryActionText(entry.action) << "  " << name << "  "
			<< HistoryVersionsText(entry) << "  (" << HistoryResultText(entry.result)
			<< ")\n";
		if (before.Length() == 0)
			text << TF(kHistoryNotBefore, name.String());
		else if (current == before)
			text << TF2(kHistoryAlreadyThere, name.String(), before.String());
		else {
			KeptPackageMap::const_iterator kept = fKept.find(KeptPackageKey(name, before));
			if (kept == fKept.end())
				text << TF2(kHistoryNoKeptFile, name.String(), before.String());
			else {
				text << TF2(kHistoryCanRevert, name.String(), before.String());
				fCanRevert = true;
				fRevertName = name;
				fRevertVersion = before;
				fRevertFrom = current;
				fRevertPath = kept->second.path;
				fRevertHome = kept->second.home;
			}
		}
		fDetail->SetText(text.String());
		fRevertButton->SetEnabled(fCanRevert);
	}

	BMessenger fTarget;
	BListView* fList;
	BTextView* fDetail;
	BButton* fRevertButton;
	VersionMap fSystem;
	VersionMap fHome;
	KeptPackageMap fKept;

	// What the button reverts (the selected entry), when fCanRevert.
	bool fCanRevert;
	BString fRevertName;
	BString fRevertVersion;
	BString fRevertFrom;
	BString fRevertPath;
	bool fRevertHome;
};


// A bundle as the window keeps it: resolved for this architecture, its
// texts in the UI language.
struct Bundle {
	BString title;
	BString about;
	BStringList packages;
	BStringList repos;
};

// A Revert job's package file, when it is not the selected row's (the
// History window's "Revert to before this").
struct RevertTarget {
	BString path;
	BString version;
	bool home;
};

// A one-line status text that fits whatever width the window gives it:
// cut short with an ellipsis when it does not fit, the whole text then in
// its tooltip (with SetDetail's text, when there is one, under it). A
// BStringView asks for its text's full width instead, and at a small
// window size the layout clips it mid-word.
class StatusTextView : public BView {
public:
	StatusTextView(const char* name, const char* text)
		:
		BView(name, B_WILL_DRAW | B_FRAME_EVENTS | B_FULL_UPDATE_ON_RESIZE),
		fText(text)
	{
		SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
		SetLowUIColor(B_PANEL_BACKGROUND_COLOR);
		SetHighUIColor(B_PANEL_TEXT_COLOR);
	}

	const char* Text() const { return fText.String(); }

	void SetText(const char* text)
	{
		if (fText == text)
			return;
		fText = text;
		InvalidateLayout();
		_UpdateToolTip();
		Invalidate();
	}

	void SetDetail(const char* detail)
	{
		fDetail = detail != NULL ? detail : "";
		_UpdateToolTip();
	}

	BSize MinSize()
	{
		return BLayoutUtils::ComposeSize(ExplicitMinSize(),
			BSize(Px(60), _LineHeight()));
	}

	BSize MaxSize()
	{
		return BLayoutUtils::ComposeSize(ExplicitMaxSize(),
			BSize(B_SIZE_UNLIMITED, _LineHeight()));
	}

	BSize PreferredSize()
	{
		BFont font;
		GetFont(&font);
		return BLayoutUtils::ComposeSize(ExplicitPreferredSize(),
			BSize(ceilf(font.StringWidth(fText.String())) + Px(2), _LineHeight()));
	}

	void FrameResized(float width, float height)
	{
		BView::FrameResized(width, height);
		_UpdateToolTip();
	}

	void Draw(BRect updateRect)
	{
		BFont font;
		GetFont(&font);
		font_height fh;
		font.GetHeight(&fh);
		BString shown(fText);
		font.TruncateString(&shown, B_TRUNCATE_END, Bounds().Width());
		float baseline = floorf((Bounds().Height() - (fh.ascent + fh.descent)) / 2.0f
			+ fh.ascent);
		DrawString(shown.String(), BPoint(0, baseline));
	}

private:
	float _LineHeight()
	{
		BFont font;
		GetFont(&font);
		font_height fh;
		font.GetHeight(&fh);
		return ceilf(fh.ascent + fh.descent + fh.leading);
	}

	void _UpdateToolTip()
	{
		BFont font;
		GetFont(&font);
		bool cut = font.StringWidth(fText.String()) > Bounds().Width();
		BString tip;
		if (cut)
			tip << fText;
		if (fDetail.Length() > 0) {
			if (tip.Length() > 0)
				tip << "\n";
			tip << fDetail;
		}
		SetToolTip(tip.Length() > 0 ? tip.String() : NULL);
	}

	BString fText;
	BString fDetail;
};

// ---------------------------------------------------------------------------
// System check: renku-doctor, the package health check this package
// installs as /boot/system/bin/renku-doctor, run in the background and read
// line by line (DoctorReport.h). Its findings are listed by severity, each
// with the doctor's own hint; "Clean up..." runs renku-doctor --fix (it
// MOVES, never deletes, with a restore.sh beside what it moved) after an
// alert listing what it would move, and "Ignore..." adds a warning the
// doctor's keep list supports to that list.
//
//   RAPPMARKET_DOCTOR        the doctor to run instead of the installed one
//   RAPPMARKET_DOCTOR_DUMP   print the parsed list to stdout after each run
//   RENKU_DOCTOR_HOME        (the doctor's own) home it checks; the keep
//                            list "Ignore..." writes follows it

// The doctor, or "" when there is none.
static BString
FindDoctor()
{
	const char* override = getenv("RAPPMARKET_DOCTOR");
	if (override != NULL && override[0] != '\0') {
		BEntry entry(override);
		return entry.IsFile() ? BString(override) : BString();
	}
	static const directory_which kDirs[] = {
		B_SYSTEM_BIN_DIRECTORY, B_SYSTEM_NONPACKAGED_BIN_DIRECTORY,
		B_USER_BIN_DIRECTORY, B_USER_NONPACKAGED_BIN_DIRECTORY
	};
	for (size_t i = 0; i < sizeof(kDirs) / sizeof(kDirs[0]); i++) {
		BPath path;
		if (find_directory(kDirs[i], &path) != B_OK)
			continue;
		path.Append("renku-doctor");
		BEntry entry(path.Path());
		if (entry.IsFile())
			return BString(path.Path());
	}
	// An x86 build on the gcc2 hybrid may be told bin/x86; the package puts
	// the doctor in the primary bin.
	static const char* const kPaths[] = {
		"/boot/system/bin/renku-doctor",
		"/boot/system/non-packaged/bin/renku-doctor",
		"/boot/home/config/bin/renku-doctor",
		"/boot/home/config/non-packaged/bin/renku-doctor"
	};
	for (size_t i = 0; i < sizeof(kPaths) / sizeof(kPaths[0]); i++) {
		BEntry entry(kPaths[i]);
		if (entry.IsFile())
			return BString(kPaths[i]);
	}
	return BString();
}


// The home the doctor checks, as it works it out (RENKU_DOCTOR_HOME, else
// /boot/home), and its keep list there.
static BString
DoctorHome()
{
	const char* home = getenv("RENKU_DOCTOR_HOME");
	if (home != NULL && home[0] != '\0')
		return BString(home);
	return BString("/boot/home");
}

static BString
DoctorKeepPath()
{
	BString path(DoctorHome());
	path << "/config/settings/renku-doctor/keep";
	return path;
}


struct DoctorJob {
	BMessenger target;
	BString path;
	bool quick;
	bool fix;
	int32 run;
};

// Runs the doctor with its output on a pipe and sends each line as a
// kMsgDoctorLine, then kMsgDoctorDone with its exit status. The doctor
// ignores SIGPIPE (set before exec, the shell cannot undo it): if R
// AppMarket quits while --fix is moving files, it still finishes them and
// writes each restore.sh line.
static status_t
DoctorThreadFunc(void* data)
{
	DoctorJob* job = (DoctorJob*)data;
	int status = -1;
	bool started = false;
	int fds[2];
	if (pipe(fds) == 0) {
		const char* argv[6];
		int n = 0;
		argv[n++] = "sh";
		argv[n++] = job->path.String();
		if (job->quick)
			argv[n++] = "--quick";
		if (job->fix) {
			argv[n++] = "--fix";
			argv[n++] = "--yes";
		}
		argv[n] = NULL;
		pid_t pid = fork();
		if (pid == 0) {
			signal(SIGPIPE, SIG_IGN);
			int null = open("/dev/null", O_RDONLY);
			if (null >= 0)
				dup2(null, 0);
			dup2(fds[1], 1);
			dup2(fds[1], 2);
			close(fds[0]);
			close(fds[1]);
			execv("/bin/sh", (char* const*)argv);
			_exit(127);
		}
		close(fds[1]);
		if (pid > 0) {
			started = true;
			FILE* in = fdopen(fds[0], "r");
			if (in != NULL) {
				BString line;
				char buffer[1024];
				while (fgets(buffer, sizeof(buffer), in) != NULL) {
					size_t length = strlen(buffer);
					bool complete = length > 0 && buffer[length - 1] == '\n';
					if (complete)
						buffer[--length] = '\0';
					line << buffer;
					if (!complete)
						continue;
					BMessage message(kMsgDoctorLine);
					message.AddInt32("run", job->run);
					message.AddString("line", line);
					job->target.SendMessage(&message);
					line = "";
				}
				if (line.Length() > 0) {
					BMessage message(kMsgDoctorLine);
					message.AddInt32("run", job->run);
					message.AddString("line", line);
					job->target.SendMessage(&message);
				}
				fclose(in);
			} else
				close(fds[0]);
			int wstatus = 0;
			while (waitpid(pid, &wstatus, 0) < 0 && errno == EINTR)
				;
			if (WIFEXITED(wstatus))
				status = WEXITSTATUS(wstatus);
		} else
			close(fds[0]);
	}
	BMessage done(kMsgDoctorDone);
	done.AddInt32("run", job->run);
	done.AddInt32("status", status);
	done.AddBool("started", started);
	done.AddBool("fix", job->fix);
	job->target.SendMessage(&done);
	delete job;
	return B_OK;
}


static rgb_color
DoctorSeverityColor(doctor::Severity severity)
{
	switch (severity) {
		case doctor::kFail: return MakeColor(198, 40, 40);
		case doctor::kWarn: return MakeColor(245, 124, 0);
		case doctor::kInfo: return MakeColor(33, 110, 200);
		case doctor::kOK: return MakeColor(56, 142, 60);
		default: return MakeColor(140, 140, 140);
	}
}

static const char*
DoctorSeverityTag(doctor::Severity severity)
{
	switch (severity) {
		case doctor::kFail: return "FAIL";
		case doctor::kWarn: return "WARN";
		case doctor::kInfo: return "INFO";
		case doctor::kOK: return "OK";
		default: return "SKIP";
	}
}

static BString
DoctorGroupHeading(doctor::Severity severity, int count)
{
	static const StringKey kKeys[doctor::kSeverityCount] = {
		kDoctorGroupFail, kDoctorGroupWarn, kDoctorGroupInfo, kDoctorGroupSkip,
		kDoctorGroupOK
	};
	return TFInt(kKeys[severity], count);
}


// A row of the System check list: a severity group's heading, or one
// finding -- its icon (a red circle, an orange triangle, a blue "i", a green
// check, a grey dash), its text, and its first hint under it.
class DoctorRow : public BListItem {
public:
	DoctorRow(const BString& heading)
		:
		fHeading(true),
		fIndex(-1),
		fSeverity(doctor::kInfo),
		fText(heading)
	{
	}

	DoctorRow(const doctor::Item& item, int32 index)
		:
		fHeading(false),
		fIndex(index),
		fSeverity(item.severity),
		fText(item.text.c_str())
	{
		if (!item.hints.empty()) {
			fHint = "\xe2\x86\x92 ";	// U+2192 RIGHTWARDS ARROW
			fHint << item.hints[0].c_str();
		}
	}

	bool IsHeading() const { return fHeading; }
	const BString& Text() const { return fText; }
	int32 Index() const { return fIndex; }

	void Update(BView* owner, const BFont* font)
	{
		BListItem::Update(owner, font);
		font_height fh;
		font->GetHeight(&fh);
		float line = ceilf(fh.ascent + fh.descent + fh.leading);
		float height = line + Px(6);
		if (fHint.Length() > 0)
			height += ceilf(line * 0.85f) + Px(1);
		SetHeight(height);
	}

	void DrawItem(BView* owner, BRect frame, bool complete)
	{
		rgb_color listBackground = ui_color(B_LIST_BACKGROUND_COLOR);
		rgb_color background = IsSelected() && !fHeading
			? ui_color(B_LIST_SELECTED_BACKGROUND_COLOR)
			: fHeading ? tint_color(listBackground, B_DARKEN_1_TINT) : listBackground;
		rgb_color text = IsSelected() && !fHeading
			? ui_color(B_LIST_SELECTED_ITEM_TEXT_COLOR)
			: ui_color(B_LIST_ITEM_TEXT_COLOR);
		owner->SetLowColor(background);
		owner->SetHighColor(background);
		owner->FillRect(frame);

		BFont font;
		owner->GetFont(&font);
		font_height fh;
		font.GetHeight(&fh);
		float baseline = frame.top + Px(3) + ceilf(fh.ascent);

		if (fHeading) {
			BFont bold(font);
			bold.SetFace(B_BOLD_FACE);
			owner->SetFont(&bold);
			owner->SetHighColor(text);
			BString shown(fText);
			owner->TruncateString(&shown, B_TRUNCATE_END, frame.Width() - Px(12));
			owner->DrawString(shown.String(), BPoint(frame.left + Px(6), baseline));
			owner->SetFont(&font);
			return;
		}

		float size = ceilf(fh.ascent + fh.descent);
		BRect icon(frame.left + Px(8), frame.top + Px(3), frame.left + Px(8) + size,
			frame.top + Px(3) + size);
		_DrawIcon(owner, icon, background);

		float textX = icon.right + Px(8);
		owner->SetHighColor(text);
		BString shown(fText);
		owner->TruncateString(&shown, B_TRUNCATE_MIDDLE, frame.right - textX - Px(6));
		owner->DrawString(shown.String(), BPoint(textX, baseline));

		if (fHint.Length() > 0) {
			BFont small(font);
			small.SetSize(font.Size() * 0.85f);
			font_height sfh;
			small.GetHeight(&sfh);
			owner->SetFont(&small);
			owner->SetHighColor(IsSelected() ? text
				: tint_color(ui_color(B_LIST_ITEM_TEXT_COLOR), B_LIGHTEN_1_TINT));
			BString hint(fHint);
			owner->TruncateString(&hint, B_TRUNCATE_END, frame.right - textX - Px(6));
			owner->DrawString(hint.String(), BPoint(textX,
				baseline + ceilf(fh.descent + fh.leading) + Px(1) + ceilf(sfh.ascent)));
			owner->SetFont(&font);
		}
	}

private:
	void _DrawIcon(BView* owner, BRect icon, rgb_color background)
	{
		rgb_color color = DoctorSeverityColor(fSeverity);
		rgb_color white = MakeColor(255, 255, 255);
		owner->SetHighColor(color);
		if (fSeverity == doctor::kWarn)
			owner->FillTriangle(BPoint(icon.left + icon.Width() / 2, icon.top),
				BPoint(icon.right, icon.bottom), BPoint(icon.left, icon.bottom));
		else
			owner->FillEllipse(icon);

		float cx = icon.left + icon.Width() / 2;
		float pen = std::max(1.0f, roundf(icon.Width() / 8));
		float oldPen = owner->PenSize();
		owner->SetPenSize(pen);
		owner->SetHighColor(white);
		switch (fSeverity) {
			case doctor::kFail:
			case doctor::kWarn:
			{
				float top = icon.top + icon.Height() * (fSeverity == doctor::kWarn ? 0.35f : 0.22f);
				owner->StrokeLine(BPoint(cx, top), BPoint(cx, icon.top + icon.Height() * 0.62f));
				owner->FillEllipse(BPoint(cx, icon.top + icon.Height() * 0.8f), pen * 0.7f,
					pen * 0.7f);
				break;
			}
			case doctor::kInfo:
				owner->FillEllipse(BPoint(cx, icon.top + icon.Height() * 0.25f), pen * 0.7f,
					pen * 0.7f);
				owner->StrokeLine(BPoint(cx, icon.top + icon.Height() * 0.45f),
					BPoint(cx, icon.top + icon.Height() * 0.78f));
				break;
			case doctor::kOK:
				owner->StrokeLine(BPoint(icon.left + icon.Width() * 0.25f,
						icon.top + icon.Height() * 0.52f),
					BPoint(icon.left + icon.Width() * 0.43f, icon.top + icon.Height() * 0.7f));
				owner->StrokeLine(BPoint(icon.left + icon.Width() * 0.43f,
						icon.top + icon.Height() * 0.7f),
					BPoint(icon.left + icon.Width() * 0.76f, icon.top + icon.Height() * 0.3f));
				break;
			default:
				owner->StrokeLine(BPoint(icon.left + icon.Width() * 0.28f,
						icon.top + icon.Height() / 2),
					BPoint(icon.left + icon.Width() * 0.72f, icon.top + icon.Height() / 2));
				break;
		}
		owner->SetPenSize(oldPen);
		owner->SetLowColor(background);
	}

	bool fHeading;
	int32 fIndex;
	doctor::Severity fSeverity;
	BString fText;
	BString fHint;
};


class DoctorWindow : public BWindow {
public:
	DoctorWindow(BRect frame)
		:
		BWindow(frame, T(kDoctorWindowTitle), B_TITLED_WINDOW,
			B_ASYNCHRONOUS_CONTROLS | B_AUTO_UPDATE_SIZE_LIMITS),
		fRun(0),
		fStatus(-1),
		fBusy(false),
		fFixing(false),
		fLastQuick(false),
		fDump(getenv("RAPPMARKET_DOCTOR_DUMP") != NULL)
	{
		fSummary = new StatusTextView("doctor-summary", "");
		BFont bold(be_bold_font);
		fSummary->SetFont(&bold);

		fList = new BListView("doctor-list", B_SINGLE_SELECTION_LIST);
		fList->SetSelectionMessage(new BMessage(kMsgDoctorSelect));
		BScrollView* listScroll = new BScrollView("doctor-scroll", fList, 0, false, true);
		listScroll->SetExplicitMinSize(BSize(Px(360), Px(160)));

		fDetail = new BTextView("doctor-detail");
		fDetail->MakeEditable(false);
		fDetail->SetWordWrap(true);
		fDetail->SetInsets(4, 4, 4, 4);
		fDetail->SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
		BScrollView* detailScroll = new BScrollView("doctor-detail-scroll", fDetail, 0,
			false, true, B_FANCY_BORDER);
		detailScroll->SetExplicitMinSize(BSize(B_SIZE_UNSET, Px(96)));
		detailScroll->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, Px(96)));

		fQuickBox = new BCheckBox("doctor-quick", T(kDoctorQuick), NULL);
		fIgnoreButton = new BButton("doctor-ignore", T(kDoctorIgnoreButton),
			new BMessage(kMsgDoctorIgnore));
		fFixButton = new BButton("doctor-fix", T(kDoctorFixButton),
			new BMessage(kMsgDoctorFix));
		fRunButton = new BButton("doctor-run", T(kDoctorRunButton),
			new BMessage(kMsgDoctorRun));

		BLayoutBuilder::Group<>(this, B_VERTICAL, Px(8))
			.SetInsets(Px(10))
			.Add(fSummary)
			.Add(listScroll, 1)
			.Add(detailScroll)
			.AddGroup(B_HORIZONTAL, Px(8))
				.Add(fQuickBox)
				.AddGlue()
				.Add(fIgnoreButton)
				.Add(fFixButton)
				.Add(fRunButton)
			.End();

		_UpdateButtons();
		PostMessage(kMsgDoctorRun);
	}

	~DoctorWindow()
	{
		_ClearList();
	}

	void MessageReceived(BMessage* message)
	{
		switch (message->what) {
			case kMsgDoctorRun:
				_Start(false);
				break;

			case kMsgDoctorLine:
			{
				int32 run = -1;
				BString line;
				if (message->FindInt32("run", &run) != B_OK || run != fRun
						|| message->FindString("line", &line) != B_OK)
					break;
				if (fFixing) {
					doctor::ParseLine(line.String(), &fFixReport);
					break;
				}
				size_t before = fReport.items.size();
				doctor::ParseLine(line.String(), &fReport);
				if (fReport.items.size() != before) {
					_RebuildList();
					fSummary->SetText(TFInt(kDoctorChecking,
						(int)fReport.items.size()).String());
				}
				break;
			}

			case kMsgDoctorDone:
			{
				int32 run = -1, status = -1;
				bool started = false;
				message->FindInt32("run", &run);
				message->FindInt32("status", &status);
				message->FindBool("started", &started);
				if (run != fRun)
					break;
				fBusy = false;
				bool wasFix = fFixing;
				if (fFixing) {
					fFixing = false;
					_FixDone(status);
				} else {
					fStatus = started ? status : -1;
					_RebuildList();
					_ShowSummary();
					_ShowSelected();
				}
				_UpdateButtons();
				if (!wasFix)
					_Dump();
				break;
			}

			case kMsgDoctorSelect:
				_ShowSelected();
				_UpdateButtons();
				break;

			case kMsgDoctorFix:
				_AskFix();
				break;

			case kMsgDoctorFixConfirm:
			{
				int32 which = -1;
				if (message->FindInt32("which", &which) == B_OK && which == 1)
					_Start(true);
				break;
			}

			case kMsgDoctorIgnore:
				_AskIgnore();
				break;

			case kMsgDoctorActivate:
				Activate();
				break;

			case kMsgDoctorIgnoreConfirm:
			{
				int32 which = -1;
				BString key;
				if (message->FindInt32("which", &which) != B_OK || which != 1
						|| message->FindString("key", &key) != B_OK)
					break;
				_Ignore(key);
				break;
			}

			default:
				BWindow::MessageReceived(message);
		}
	}

private:
	// A check (fix false) or renku-doctor --quick --fix --yes, which runs
	// the checks again first: --quick, since what it moves does not depend
	// on the slow dependency check.
	void _Start(bool fix)
	{
		if (fBusy)
			return;
		fDoctor = FindDoctor();
		fRun++;
		if (fDoctor.Length() == 0) {
			fReport = doctor::Report();
			fStatus = -1;
			_RebuildList();
			fSummary->SetText(T(kDoctorWindowTitle));
			fDetail->SetText(T(kDoctorMissing));
			_UpdateButtons();
			if (fDump) {
				printf("doctor-dump: renku-doctor not found\n");
				fflush(stdout);
			}
			return;
		}
		DoctorJob* job = new DoctorJob;
		job->target = BMessenger(this);
		job->path = fDoctor;
		job->quick = fix || fQuickBox->Value() == B_CONTROL_ON;
		job->fix = fix;
		job->run = fRun;
		thread_id thread = spawn_thread(DoctorThreadFunc, "renku-doctor",
			B_LOW_PRIORITY, job);
		if (thread < 0) {
			delete job;
			return;
		}
		fBusy = true;
		fFixing = fix;
		if (fix) {
			fFixReport = doctor::Report();
			fSummary->SetText(T(kDoctorCleaning));
		} else {
			fLastQuick = job->quick;
			fReport = doctor::Report();
			_RebuildList();
			fSummary->SetText(TFInt(kDoctorChecking, 0).String());
			if (fFixResult.Length() == 0)
				fDetail->SetText("");
		}
		_UpdateButtons();
		resume_thread(thread);
	}

	void _ClearList()
	{
		for (int32 i = fList->CountItems() - 1; i >= 0; i--)
			delete fList->RemoveItem(i);
	}

	void _RebuildList()
	{
		int32 selectedIndex = -1;
		DoctorRow* selected = (DoctorRow*)fList->ItemAt(fList->CurrentSelection());
		if (selected != NULL)
			selectedIndex = selected->Index();
		_ClearList();
		int32 select = -1;
		for (int s = 0; s < doctor::kSeverityCount; s++) {
			doctor::Severity severity = (doctor::Severity)s;
			int count = doctor::CountSeverity(fReport, severity);
			if (count == 0)
				continue;
			fList->AddItem(new DoctorRow(DoctorGroupHeading(severity, count)));
			for (size_t i = 0; i < fReport.items.size(); i++) {
				if (fReport.items[i].severity != severity)
					continue;
				if ((int32)i == selectedIndex)
					select = fList->CountItems();
				fList->AddItem(new DoctorRow(fReport.items[i], (int32)i));
			}
		}
		if (select >= 0)
			fList->Select(select);
	}

	const doctor::Item* _SelectedItem()
	{
		DoctorRow* row = (DoctorRow*)fList->ItemAt(fList->CurrentSelection());
		if (row == NULL || row->IsHeading() || row->Index() < 0
				|| row->Index() >= (int32)fReport.items.size())
			return NULL;
		return &fReport.items[row->Index()];
	}

	void _ShowSummary()
	{
		BString summary;
		if (fDoctor.Length() == 0)
			summary = T(kDoctorWindowTitle);
		else if (!fReport.finished)
			summary = TFInt(kDoctorStopped, fStatus);
		else {
			if (fReport.fails == 0 && fReport.warns == 0)
				summary = T(kDoctorAllClear);
			else
				summary = TFInt2(kDoctorSummary, fReport.fails, fReport.warns);
			if (fLastQuick)
				summary << T(kDoctorQuickNote);
		}
		fSummary->SetText(summary.String());
		BString detail(fReport.header.c_str());
		if (detail.Length() > 0)
			detail.Prepend("renku-doctor: ");
		detail << (detail.Length() > 0 ? "\n" : "") << fDoctor;
		fSummary->SetDetail(detail.String());
	}

	void _ShowSelected()
	{
		const doctor::Item* item = _SelectedItem();
		if (item == NULL) {
			BString text;
			if (fDoctor.Length() == 0)
				text = T(kDoctorMissing);
			else {
				if (fFixResult.Length() > 0)
					text << fFixResult << "\n\n";
				if (!fBusy && !fReport.items.empty())
					text << T(kDoctorSelectHint);
				if (!fBusy && !fReport.other.empty()) {
					text << "\n\n" << T(kDoctorOutput);
					for (size_t i = 0; i < fReport.other.size(); i++)
						text << "\n" << fReport.other[i].c_str();
				}
			}
			fDetail->SetText(text.String());
			return;
		}
		BString text(DoctorSeverityTag(item->severity));
		text << "  " << item->text.c_str();
		if (!item->section.empty())
			text << "\n" << TF(kDoctorSection, item->section.c_str());
		if (!item->hints.empty()) {
			text << "\n\n" << T(kDoctorWhatToDo);
			for (size_t i = 0; i < item->hints.size(); i++)
				text << "\n\xe2\x80\xa2 " << item->hints[i].c_str();
		}
		if (item->severity == doctor::kWarn && !item->keepKey.empty())
			text << "\n\n" << TF(kDoctorCanIgnore, item->keepKey.c_str());
		if (item->fix != doctor::kFixNone && !item->fixRefused)
			text << "\n\n" << T(kDoctorCanFix);
		fDetail->SetText(text.String());
	}

	void _UpdateButtons()
	{
		bool idle = !fBusy;
		fRunButton->SetEnabled(idle);
		fQuickBox->SetEnabled(idle);
		std::vector<size_t> candidates;
		doctor::FixCandidates(fReport, &candidates);
		fFixButton->SetEnabled(idle && fDoctor.Length() > 0 && fReport.finished
			&& !candidates.empty());
		const doctor::Item* item = _SelectedItem();
		fIgnoreButton->SetEnabled(idle && fDoctor.Length() > 0 && item != NULL
			&& item->severity == doctor::kWarn && doctor::ValidKeepKey(item->keepKey));
	}

	void _AskFix()
	{
		if (fBusy)
			return;
		std::vector<size_t> candidates;
		doctor::FixCandidates(fReport, &candidates);
		if (candidates.empty())
			return;
		BString list;
		const size_t kShown = 12;
		for (size_t i = 0; i < candidates.size() && i < kShown; i++) {
			const doctor::Item& item = fReport.items[candidates[i]];
			StringKey key = item.fix == doctor::kFixShadow ? kDoctorFixShadow
				: item.fix == doctor::kFixTransaction ? kDoctorFixTransaction
				: kDoctorFixReports;
			if (list.Length() > 0)
				list << "\n";
			list << "\xe2\x80\xa2 " << TF(key, item.fixWhat.c_str());
		}
		if (candidates.size() > kShown)
			list << "\n\xe2\x80\xa2 ...";
		BAlert* alert = new BAlert(T(kDoctorWindowTitle),
			TF(kDoctorFixQuestion, list.String()).String(), T(kCancelButton),
			T(kDoctorFixGo), NULL, B_WIDTH_AS_USUAL, B_WARNING_ALERT);
		alert->SetShortcut(0, B_ESCAPE);
		alert->Go(new BInvoker(new BMessage(kMsgDoctorFixConfirm), this));
	}

	void _FixDone(int32 status)
	{
		const doctor::FixResult& fix = fFixReport.fix;
		BString text;
		if (!fix.ran)
			text = TFInt(kDoctorStopped, status);
		else if (fix.moved > 0) {
			text = TFInt(kDoctorFixMoved, fix.moved);
			for (size_t i = 0; i < fix.undo.size(); i++) {
				BString folder(fix.undo[i].c_str());
				int32 slash = folder.FindLast('/');
				if (slash > 0)
					folder.Truncate(slash);
				text << "\n  " << folder;
			}
			if (!fix.undo.empty()) {
				text << "\n\n" << T(kDoctorFixUndo);
				for (size_t i = 0; i < fix.undo.size(); i++)
					text << "\n  sh " << fix.undo[i].c_str();
			}
		} else
			text = T(kDoctorFixNothing);
		if (!fix.notMoved.empty()) {
			text << "\n\n" << T(kDoctorFixNotMoved);
			for (size_t i = 0; i < fix.notMoved.size(); i++)
				text << "\n  " << fix.notMoved[i].c_str();
		}
		for (size_t i = 0; i < fix.notes.size(); i++)
			text << "\n\n" << fix.notes[i].c_str();
		if (!fix.ran) {
			for (size_t i = 0; i < fFixReport.other.size(); i++)
				text << "\n" << fFixReport.other[i].c_str();
		}
		fFixResult = text;
		if (fDump) {
			printf("doctor-dump: fix status %d\n%s\n", (int)status, text.String());
			fflush(stdout);
		}
		BAlert* alert = new BAlert(T(kDoctorWindowTitle), text.String(), T(kOKButton),
			NULL, NULL, B_WIDTH_AS_USUAL,
			fix.ran ? B_INFO_ALERT : B_WARNING_ALERT);
		alert->Go(NULL);
		fList->DeselectAll();
		// What is left, now.
		_Start(false);
	}

	void _AskIgnore()
	{
		const doctor::Item* item = _SelectedItem();
		if (fBusy || item == NULL || item->severity != doctor::kWarn
				|| !doctor::ValidKeepKey(item->keepKey))
			return;
		BString question = TF2(kDoctorIgnoreQuestion, item->keepKey.c_str(),
			DoctorKeepPath().String());
		BAlert* alert = new BAlert(T(kDoctorWindowTitle), question.String(),
			T(kCancelButton), T(kDoctorIgnoreGo), NULL, B_WIDTH_AS_USUAL,
			B_WARNING_ALERT);
		alert->SetShortcut(0, B_ESCAPE);
		BMessage* reply = new BMessage(kMsgDoctorIgnoreConfirm);
		reply->AddString("key", item->keepKey.c_str());
		alert->Go(new BInvoker(reply, this));
	}

	void _Ignore(const BString& key)
	{
		BString keepPath = DoctorKeepPath();
		BString folder(keepPath);
		folder.Truncate(folder.FindLast('/'));
		create_directory(folder.String(), 0755);

		std::string existing;
		safeops::ReadFile(keepPath.String(), &existing);
		char date[32] = "";
		time_t now = time(NULL);
		struct tm local;
		if (localtime_r(&now, &local) != NULL)
			strftime(date, sizeof(date), "%Y-%m-%d", &local);
		std::string comment("added by R AppMarket's System check");
		if (date[0] != '\0')
			comment += std::string(", ") + date;
		std::string addition = doctor::KeepListAddition(existing, key.String(),
			DoctorHome().String(), comment);
		if (addition.length() > 0) {
			FILE* file = fopen(keepPath.String(), "ab");
			bool ok = file != NULL
				&& fwrite(addition.data(), 1, addition.size(), file) == addition.size();
			if (file != NULL && fclose(file) != 0)
				ok = false;
			if (!ok) {
				BAlert* alert = new BAlert(T(kDoctorWindowTitle),
					TF(kDoctorIgnoreFailed, keepPath.String()).String(), T(kOKButton),
					NULL, NULL, B_WIDTH_AS_USUAL, B_STOP_ALERT);
				alert->Go(NULL);
				return;
			}
		}
		fFixResult = "";
		_Start(false);
	}

	void _Dump()
	{
		if (!fDump)
			return;
		printf("doctor-dump: %s | exit %d | finished %d | doctor %s\n",
			fSummary->Text(), (int)fStatus, fReport.finished ? 1 : 0, fDoctor.String());
		for (int32 i = 0; i < fList->CountItems(); i++) {
			DoctorRow* row = (DoctorRow*)fList->ItemAt(i);
			if (row->IsHeading()) {
				printf("doctor-dump: [%s]\n", row->Text().String());
				continue;
			}
			const doctor::Item& item = fReport.items[row->Index()];
			printf("doctor-dump:   %-4s %s", DoctorSeverityTag(item.severity),
				item.text.c_str());
			if (!item.keepKey.empty())
				printf("  {ignore: %s}", item.keepKey.c_str());
			if (item.fix != doctor::kFixNone)
				printf("  {clean up: %s}", item.fixWhat.c_str());
			printf("\n");
			for (size_t h = 0; h < item.hints.size(); h++)
				printf("doctor-dump:        -> %s\n", item.hints[h].c_str());
		}
		printf("doctor-dump: buttons: check again %d, clean up %d, ignore %d\n",
			fRunButton->IsEnabled() ? 1 : 0, fFixButton->IsEnabled() ? 1 : 0,
			fIgnoreButton->IsEnabled() ? 1 : 0);
		fflush(stdout);
	}

	StatusTextView* fSummary;
	BListView* fList;
	BTextView* fDetail;
	BCheckBox* fQuickBox;
	BButton* fIgnoreButton;
	BButton* fFixButton;
	BButton* fRunButton;

	BString fDoctor;
	doctor::Report fReport;
	doctor::Report fFixReport;
	BString fFixResult;		// the last Clean up's outcome, until a new one
	int32 fRun;
	int32 fStatus;
	bool fBusy;
	bool fFixing;
	bool fLastQuick;
	bool fDump;
};


// --- disk usage ---------------------------------------------------------------
//
// File > Disk usage...: every installed package (both packages folders) with
// its file size, the size of the settings and cache DiskUsage.h knows for
// it, and when it was last used; data left behind by a known app that is no
// longer installed; the free space of each volume. Measuring runs on a
// thread of its own, as do Clear cache and Delete settings; Uninstall goes
// through the main window's job (pkgman, with the plan check).

static const uint32 kMsgShowDiskUsage = 'RDsk';
static const uint32 kMsgDiskScan = 'RDsS';
static const uint32 kMsgDiskScanDone = 'RDsD';
static const uint32 kMsgDiskSelect = 'RDsL';
static const uint32 kMsgDiskClearCache = 'RDcc';
static const uint32 kMsgDiskClearCacheConfirm = 'RDcC';
static const uint32 kMsgDiskDeleteSettings = 'RDds';
static const uint32 kMsgDiskDeleteSettingsConfirm = 'RDdC';
static const uint32 kMsgDiskRemoveDone = 'RDrD';
static const uint32 kMsgDiskUninstall = 'RDun';
static const uint32 kMsgDiskUninstallConfirm = 'RDuC';
// Disk usage window -> main window: uninstall "name" (bool "home").
static const uint32 kMsgDiskUninstallRequest = 'RDuR';
// Main window -> Disk usage window: "started" (an uninstall job began, or
// was refused because another runs) or "done".
static const uint32 kMsgDiskJobState = 'RDjS';
static const uint32 kMsgDiskActivate = 'RDac';


struct DiskEntry {
	diskusage::Row row;
	diskusage::AppPaths paths;
	std::vector<diskusage::PathSize> settings;
	std::vector<diskusage::PathSize> cache;
};

struct DiskVolume {
	BString name;
	long long freeBytes;
	long long capacity;
};

struct DiskScan {
	int32 run;
	BString configDir;
	std::vector<DiskEntry> entries;
	std::vector<DiskVolume> volumes;
	BString recent;		// what the registrar gave, for RAPPMARKET_DISK_DUMP
	DiskScan() : run(0) {}
};

struct DiskScanJob {
	BMessenger target;
	int32 run;
};


static BString
UserConfigDir()
{
	BPath path;
	if (find_directory(B_USER_CONFIG_DIRECTORY, &path) != B_OK)
		return BString("/boot/home/config");
	return BString(path.Path());
}


static BString
LowerCase(const char* text)
{
	BString lower(text);
	lower.ToLower();
	return lower;
}


// The registrar's recent applications, newest first: by the package an
// app's file comes from (packagefs's SYS:PACKAGE attribute, "name-version")
// and by signature (lower case). Ranks from 1. The registrar lists only
// apps the MIME database has an app hint for -- set when the app is
// launched through the roster (Deskbar, Tracker, `open`), not when a shell
// runs it directly.
static void
CollectRecentApps(std::map<BString, int>* byPackage, std::map<BString, int>* bySignature,
	BString* listed)
{
	BMessage refs;
	be_roster->GetRecentApps(&refs, 100);
	entry_ref ref;
	for (int32 i = 0; refs.FindRef("refs", i, &ref) == B_OK; i++) {
		int rank = i + 1;
		*listed << " " << rank << ":" << ref.name;
		BNode node(&ref);
		BString package;
		if (node.InitCheck() == B_OK
				&& node.ReadAttrString("SYS:PACKAGE", &package) == B_OK) {
			BString name(diskusage::PackageNameOf(package.String()).c_str());
			if (name.Length() > 0 && byPackage->find(name) == byPackage->end())
				(*byPackage)[name] = rank;
		}
		BFile file(&ref, B_READ_ONLY);
		BAppFileInfo info(&file);
		char signature[B_MIME_TYPE_LENGTH];
		if (info.InitCheck() == B_OK && info.GetSignature(signature) == B_OK) {
			BString key = LowerCase(signature);
			if (bySignature->find(key) == bySignature->end())
				(*bySignature)[key] = rank;
		}
	}
}


// The rank of an app in the recent applications list: by its package, by
// any of its signatures, and -- when the registrar gave nothing at all --
// from its settings file. 0: not there.
static int
RecentRank(const diskusage::Row& row, const diskusage::AppPaths& paths,
	const std::map<BString, int>& byPackage, const std::map<BString, int>& bySignature,
	const std::string& rosterSettings)
{
	int rank = 0;
	std::map<BString, int>::const_iterator found = byPackage.find(row.name.c_str());
	if (found != byPackage.end())
		rank = found->second;
	for (size_t i = 0; i < paths.signatures.size(); i++) {
		int candidate = 0;
		if (!byPackage.empty() || !bySignature.empty()) {
			found = bySignature.find(LowerCase(paths.signatures[i].c_str()));
			if (found != bySignature.end())
				candidate = found->second;
		} else
			candidate = diskusage::RecentRankInSettings(rosterSettings, paths.signatures[i]);
		if (candidate > 0 && (rank == 0 || candidate < rank))
			rank = candidate;
	}
	return rank;
}


static void
MeasurePaths(const BString& configDir, DiskEntry* entry)
{
	for (size_t i = 0; i < entry->paths.settings.size(); i++) {
		diskusage::PathSize size;
		size.relative = entry->paths.settings[i];
		size.stats = diskusage::Measure(diskusage::ResolveDataPath(configDir.String(),
			size.relative));
		entry->settings.push_back(size);
	}
	for (size_t i = 0; i < entry->paths.cache.size(); i++) {
		diskusage::PathSize size;
		size.relative = entry->paths.cache[i];
		size.stats = diskusage::Measure(diskusage::ResolveDataPath(configDir.String(),
			size.relative));
		entry->cache.push_back(size);
	}
	diskusage::SumData(entry->settings, entry->cache, &entry->row.settingsBytes,
		&entry->row.cacheBytes, &entry->row.dataTime);
}


static bool
AnyPathExists(const DiskEntry& entry)
{
	for (size_t i = 0; i < entry.settings.size(); i++) {
		if (entry.settings[i].stats.exists)
			return true;
	}
	for (size_t i = 0; i < entry.cache.size(); i++) {
		if (entry.cache[i].stats.exists)
			return true;
	}
	return false;
}


static void
CollectVolumes(std::vector<DiskVolume>* volumes)
{
	int32 cookie = 0;
	dev_t device;
	while ((device = next_dev(&cookie)) >= 0) {
		fs_info info;
		if (fs_stat_dev(device, &info) != 0)
			continue;
		long long capacity = (long long)info.total_blocks * info.block_size;
		if (!diskusage::ShowVolume(info.fsh_name, info.device_name,
				(info.flags & B_FS_IS_PERSISTENT) != 0,
				(info.flags & B_FS_IS_SHARED) != 0, capacity))
			continue;
		DiskVolume volume;
		volume.name = info.volume_name[0] != '\0' ? info.volume_name : info.device_name;
		volume.freeBytes = (long long)info.free_blocks * info.block_size;
		volume.capacity = capacity;
		volumes->push_back(volume);
	}
}


static status_t
DiskScanThreadFunc(void* data)
{
	DiskScanJob* job = (DiskScanJob*)data;
	DiskScan* scan = new DiskScan;
	scan->run = job->run;
	scan->configDir = UserConfigDir();

	std::map<BString, int> recentByPackage, recentBySignature;
	CollectRecentApps(&recentByPackage, &recentBySignature, &scan->recent);
	std::string rosterSettings;
	if (recentByPackage.empty() && recentBySignature.empty()) {
		BPath path;
		if (find_directory(B_USER_SETTINGS_DIRECTORY, &path) == B_OK
				&& path.Append("system/registrar/RosterSettings") == B_OK)
			safeops::ReadFile(path.Path(), &rosterSettings);
	}

	// The installed packages: the package files at the top of each
	// packages folder (older states are in administrative/).
	std::set<int> claimedApps;
	std::vector<std::string> claimedPaths;
	std::vector<diskusage::PackageDeps> deps;
	directory_which locations[] = {
		B_SYSTEM_PACKAGES_DIRECTORY, B_USER_PACKAGES_DIRECTORY
	};
	for (int32 l = 0; l < 2; l++) {
		BPath folder;
		if (find_directory(locations[l], &folder) != B_OK)
			continue;
		BDirectory dir(folder.Path());
		BEntry entry;
		while (dir.InitCheck() == B_OK && dir.GetNextEntry(&entry) == B_OK) {
			BPath path;
			struct stat st;
			if (entry.GetPath(&path) != B_OK || lstat(path.Path(), &st) != 0
					|| !S_ISREG(st.st_mode))
				continue;
			BString file(path.Path());
			if (file.Length() < 5 || file.FindLast(".hpkg") != file.Length() - 5)
				continue;
			DiskEntry disk;
			// What it provides and requires, for AnalyzeDeps below; read
			// as text (GetConfigString), BObjectList stays out (PtrList).
			BPackageInfo info;
			bool valid = info.ReadFromPackageFile(file.String()) == B_OK
				&& info.InitCheck() == B_OK;
			disk.row.name = valid ? info.Name().String()
				: diskusage::PackageNameOf(file.String());
			diskusage::PackageDeps packageDeps;
			if (valid) {
				disk.row.version = info.Version().ToString().String();
				BString config;
				if (info.GetConfigString(config) == B_OK)
					diskusage::ParsePackageInfoDeps(config.String(), &packageDeps);
			}
			packageDeps.name = disk.row.name;
			deps.push_back(packageDeps);
			disk.row.file = file.String();
			disk.row.home = l == 1;
			disk.row.installed = true;
			disk.row.protection = diskusage::ProtectionOf(disk.row.name);
			disk.row.packageBytes = (long long)st.st_size;
			disk.row.packageTime = (long long)st.st_mtime;
			int known = diskusage::FindKnownApp(disk.row.name);
			if (known >= 0) {
				claimedApps.insert(known);
				diskusage::PathsOf((size_t)known, &disk.paths);
				for (size_t i = 0; i < disk.paths.settings.size(); i++)
					claimedPaths.push_back(disk.paths.settings[i]);
				for (size_t i = 0; i < disk.paths.cache.size(); i++)
					claimedPaths.push_back(disk.paths.cache[i]);
				MeasurePaths(scan->configDir, &disk);
			}
			disk.row.recentRank = RecentRank(disk.row, disk.paths, recentByPackage,
				recentBySignature, rosterSettings);
			scan->entries.push_back(disk);
		}
	}

	// The system packages' own needs are not offered for removal, nor what
	// another installed package needs (its plan would remove that one too).
	std::vector<bool> systemNeeded;
	std::vector<std::vector<std::string> > neededBy;
	diskusage::AnalyzeDeps(deps, &systemNeeded, &neededBy);
	for (size_t i = 0; i < scan->entries.size() && i < deps.size(); i++) {
		diskusage::Row& row = scan->entries[i].row;
		if (systemNeeded[i] && row.protection == diskusage::kRemovable)
			row.protection = diskusage::kProtectedNeededBySystem;
		for (size_t n = 0; n < neededBy[i].size(); n++) {
			if (n > 0)
				row.neededBy += ", ";
			row.neededBy += neededBy[i][n];
		}
	}

	// What known apps that are not installed left behind -- unless an
	// installed package (or an earlier row) already counts the same path.
	bool secondaryX86 = strcmp(CurrentArch(), "x86") == 0;
	for (size_t i = 0; i < diskusage::kKnownAppCount; i++) {
		if (claimedApps.count((int)i) > 0)
			continue;
		DiskEntry disk;
		diskusage::PathsOf(i, &disk.paths);
		bool overlaps = false;
		std::vector<std::string> mine(disk.paths.settings);
		mine.insert(mine.end(), disk.paths.cache.begin(), disk.paths.cache.end());
		for (size_t a = 0; a < mine.size() && !overlaps; a++) {
			for (size_t b = 0; b < claimedPaths.size() && !overlaps; b++)
				overlaps = diskusage::Overlaps(mine[a], claimedPaths[b]);
		}
		if (overlaps)
			continue;
		MeasurePaths(scan->configDir, &disk);
		if (!AnyPathExists(disk))
			continue;
		disk.row.name = diskusage::DisplayName(i, secondaryX86);
		disk.row.installed = false;
		disk.row.protection = diskusage::kRemovable;
		disk.row.recentRank = RecentRank(disk.row, disk.paths, recentByPackage,
			recentBySignature, rosterSettings);
		claimedPaths.insert(claimedPaths.end(), mine.begin(), mine.end());
		scan->entries.push_back(disk);
	}

	// Biggest first.
	std::vector<diskusage::Row> rows;
	for (size_t i = 0; i < scan->entries.size(); i++)
		rows.push_back(scan->entries[i].row);
	std::vector<DiskEntry> sorted;
	diskusage::SortRows(&rows);
	std::vector<bool> taken(scan->entries.size(), false);
	for (size_t r = 0; r < rows.size(); r++) {
		for (size_t i = 0; i < scan->entries.size(); i++) {
			if (!taken[i] && scan->entries[i].row.name == rows[r].name
					&& scan->entries[i].row.file == rows[r].file) {
				taken[i] = true;
				sorted.push_back(scan->entries[i]);
				break;
			}
		}
	}
	scan->entries.swap(sorted);

	CollectVolumes(&scan->volumes);

	BMessage done(kMsgDiskScanDone);
	done.AddPointer("scan", scan);
	if (job->target.SendMessage(&done) != B_OK)
		delete scan;
	delete job;
	return B_OK;
}


struct DiskRemoveJob {
	BMessenger target;
	BString name;
	bool settings;			// else the cache
	std::vector<std::string> paths;	// absolute
	std::vector<bool> keepFolder;
};

static status_t
DiskRemoveThreadFunc(void* data)
{
	DiskRemoveJob* job = (DiskRemoveJob*)data;
	long long bytes = 0;
	BString failed;
	int32 failures = 0;
	for (size_t i = 0; i < job->paths.size(); i++) {
		diskusage::TreeStats before = diskusage::Measure(job->paths[i]);
		diskusage::RemoveResult result = diskusage::Remove(job->paths[i],
			job->keepFolder[i]);
		diskusage::TreeStats after = diskusage::Measure(job->paths[i]);
		bytes += before.bytes - after.bytes;
		for (size_t f = 0; f < result.failed.size(); f++) {
			if (failures++ < 12)
				failed << "\n" << result.failed[f].c_str();
		}
	}
	if (failures > 12)
		failed << "\n...";
	BMessage done(kMsgDiskRemoveDone);
	done.AddString("name", job->name);
	done.AddBool("settings", job->settings);
	done.AddInt64("bytes", bytes);
	done.AddInt32("failures", failures);
	done.AddString("failed", failed);
	job->target.SendMessage(&done);
	delete job;
	return B_OK;
}


// Column geometry shared by the header and the rows: name on the left,
// then package file, settings, cache and last used, right-aligned sizes.
struct DiskColumns {
	float name, file, settings, cache, used, right;

	DiskColumns(float left, float right)
	{
		this->right = right;
		used = right - Px(150);
		cache = used - Px(84);
		settings = cache - Px(84);
		file = settings - Px(84);
		name = left + Px(8);
	}
};


static void
DrawRightAligned(BView* view, const char* text, float rightEdge, float baseline)
{
	view->DrawString(text, BPoint(rightEdge - view->StringWidth(text), baseline));
}


class DiskHeaderView : public BView {
public:
	DiskHeaderView()
		:
		BView("disk-header", B_WILL_DRAW | B_FULL_UPDATE_ON_RESIZE)
	{
		SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
		SetLowUIColor(B_PANEL_BACKGROUND_COLOR);
		SetHighUIColor(B_PANEL_TEXT_COLOR);
		BFont bold(be_bold_font);
		SetFont(&bold);
	}

	BSize MinSize()
	{
		return BSize(Px(560), _Height());
	}

	BSize MaxSize()
	{
		return BSize(B_SIZE_UNLIMITED, _Height());
	}

	BSize PreferredSize()
	{
		return BSize(Px(640), _Height());
	}

	void Draw(BRect)
	{
		BRect bounds = Bounds();
		font_height fh;
		GetFontHeight(&fh);
		float baseline = bounds.top + Px(2) + ceilf(fh.ascent);
		// The list's scroll bar is on the right of the rows.
		DiskColumns columns(bounds.left + Px(2), bounds.right - B_V_SCROLL_BAR_WIDTH - Px(8));
		DrawString(T(kDiskColName), BPoint(columns.name, baseline));
		DrawRightAligned(this, T(kDiskColFile), columns.file + Px(76), baseline);
		DrawRightAligned(this, T(kDiskColSettings), columns.settings + Px(76), baseline);
		DrawRightAligned(this, T(kDiskColCache), columns.cache + Px(76), baseline);
		DrawString(T(kDiskColLastUsed), BPoint(columns.used + Px(8), baseline));
	}

private:
	float _Height()
	{
		font_height fh;
		GetFontHeight(&fh);
		return ceilf(fh.ascent + fh.descent) + Px(4);
	}
};


static BString
DiskTags(const diskusage::Row& row)
{
	BString tags;
	if (!row.installed)
		tags = T(kDiskTagLeftover);
	else if (row.protection == diskusage::kProtectedSystem
			|| row.protection == diskusage::kProtectedNeededBySystem)
		tags = T(kDiskTagSystem);
	else if (row.protection == diskusage::kProtectedSelf)
		tags = T(kDiskTagSelf);
	if (row.home) {
		if (tags.Length() > 0)
			tags << ", ";
		tags << T(kDiskTagHome);
	}
	return tags;
}


static BString
DiskLastUsedShort(const diskusage::Row& row)
{
	diskusage::LastUsed used = diskusage::ChooseLastUsed(row.recentRank, row.dataTime,
		row.packageTime);
	switch (used.source) {
		case diskusage::kUsedRecentApps:
			return TFInt(kDiskUsedRecent, used.rank);
		case diskusage::kUsedDataTime:
			return TF(kDiskUsedData, diskusage::FormatDate(used.time).c_str());
		case diskusage::kUsedPackageTime:
			return TF(kDiskUsedPackage, diskusage::FormatDate(used.time).c_str());
		default:
			return BString(T(kDiskUsedUnknown));
	}
}


static BString
DiskLastUsedLong(const diskusage::Row& row)
{
	diskusage::LastUsed used = diskusage::ChooseLastUsed(row.recentRank, row.dataTime,
		row.packageTime);
	switch (used.source) {
		case diskusage::kUsedRecentApps:
		{
			BString text = TFInt(kDiskSourceRecent, used.rank);
			if (used.time > 0)
				text << " " << TF(kDiskSourceDataToo,
					diskusage::FormatDate(used.time).c_str());
			return text;
		}
		case diskusage::kUsedDataTime:
			return TF(kDiskSourceData, diskusage::FormatDate(used.time).c_str());
		case diskusage::kUsedPackageTime:
			return TF(kDiskSourcePackage, diskusage::FormatDate(used.time).c_str());
		default:
			return BString(T(kDiskSourceUnknown));
	}
}


static BString
SizeText(long long bytes)
{
	return BString(diskusage::FormatSize(bytes).c_str());
}


class DiskRow : public BListItem {
public:
	DiskRow(const diskusage::Row& row, int32 index)
		:
		fRow(row),
		fIndex(index)
	{
	}

	int32 Index() const { return fIndex; }

	void Update(BView* owner, const BFont* font)
	{
		BListItem::Update(owner, font);
		font_height fh;
		font->GetHeight(&fh);
		float line = ceilf(fh.ascent + fh.descent + fh.leading);
		SetHeight(line + ceilf(line * 0.85f) + Px(7));
	}

	void DrawItem(BView* owner, BRect frame, bool complete)
	{
		rgb_color background = IsSelected()
			? ui_color(B_LIST_SELECTED_BACKGROUND_COLOR) : ui_color(B_LIST_BACKGROUND_COLOR);
		rgb_color text = IsSelected()
			? ui_color(B_LIST_SELECTED_ITEM_TEXT_COLOR) : ui_color(B_LIST_ITEM_TEXT_COLOR);
		rgb_color dim = IsSelected() ? text : tint_color(text, B_LIGHTEN_1_TINT);
		owner->SetLowColor(background);
		owner->SetHighColor(background);
		owner->FillRect(frame);

		BFont font;
		owner->GetFont(&font);
		font_height fh;
		font.GetHeight(&fh);
		float baseline = frame.top + Px(3) + ceilf(fh.ascent);
		DiskColumns columns(frame.left, frame.right - Px(6));

		BFont bold(font);
		bold.SetFace(B_BOLD_FACE);
		owner->SetFont(&bold);
		owner->SetHighColor(fRow.installed && fRow.protection == diskusage::kRemovable
			? text : dim);
		BString name(fRow.name.c_str());
		owner->TruncateString(&name, B_TRUNCATE_END, columns.file - columns.name - Px(8));
		owner->DrawString(name.String(), BPoint(columns.name, baseline));
		owner->SetFont(&font);

		owner->SetHighColor(text);
		if (fRow.installed)
			DrawRightAligned(owner, SizeText(fRow.packageBytes).String(),
				columns.file + Px(76), baseline);
		_DrawSize(owner, fRow.settingsBytes, columns.settings + Px(76), baseline,
			text, dim);
		_DrawSize(owner, fRow.cacheBytes, columns.cache + Px(76), baseline, text, dim);
		BString used = DiskLastUsedShort(fRow);
		owner->TruncateString(&used, B_TRUNCATE_END, columns.right - columns.used - Px(8));
		owner->DrawString(used.String(), BPoint(columns.used + Px(8), baseline));

		// Second line: version, tags, total.
		BFont small(font);
		small.SetSize(font.Size() * 0.85f);
		font_height sfh;
		small.GetHeight(&sfh);
		owner->SetFont(&small);
		owner->SetHighColor(dim);
		BString detail(fRow.version.c_str());
		BString tags = DiskTags(fRow);
		if (tags.Length() > 0) {
			if (detail.Length() > 0)
				detail << "  \xc2\xb7  ";
			detail << tags;
		}
		float second = baseline + ceilf(fh.descent + fh.leading) + Px(1) + ceilf(sfh.ascent);
		owner->TruncateString(&detail, B_TRUNCATE_END, columns.settings - columns.name);
		owner->DrawString(detail.String(), BPoint(columns.name, second));
		BString total("= ");
		total << SizeText(fRow.Total());
		DrawRightAligned(owner, total.String(), columns.cache + Px(76), second);
		owner->SetFont(&font);
	}

private:
	void _DrawSize(BView* owner, long long bytes, float right, float baseline,
		rgb_color text, rgb_color dim)
	{
		if (bytes <= 0) {
			owner->SetHighColor(dim);
			DrawRightAligned(owner, "\xe2\x80\x94", right, baseline);	// em dash
			owner->SetHighColor(text);
			return;
		}
		DrawRightAligned(owner, SizeText(bytes).String(), right, baseline);
	}

	diskusage::Row fRow;
	int32 fIndex;
};


class DiskUsageWindow : public BWindow {
public:
	DiskUsageWindow(BRect frame, const BMessenger& market)
		:
		BWindow(frame, T(kDiskWindowTitle), B_TITLED_WINDOW,
			B_ASYNCHRONOUS_CONTROLS | B_AUTO_UPDATE_SIZE_LIMITS),
		fMarket(market),
		fScan(NULL),
		fRun(0),
		fScanning(false),
		fRemoving(false),
		fUninstalling(false),
		fDump(getenv("RAPPMARKET_DISK_DUMP") != NULL)
	{
		fSummary = new StatusTextView("disk-summary", "");
		BFont bold(be_bold_font);
		fSummary->SetFont(&bold);

		fVolumes = new BTextView("disk-volumes");
		fVolumes->MakeEditable(false);
		fVolumes->MakeSelectable(false);
		fVolumes->SetWordWrap(true);
		fVolumes->SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
		fVolumes->SetLowUIColor(B_PANEL_BACKGROUND_COLOR);
		font_height fh;
		be_plain_font->GetHeight(&fh);
		float line = ceilf(fh.ascent + fh.descent + fh.leading);
		fVolumes->SetExplicitMinSize(BSize(Px(300), line * 2));
		fVolumes->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, line * 3));

		fList = new BListView("disk-list", B_SINGLE_SELECTION_LIST);
		fList->SetSelectionMessage(new BMessage(kMsgDiskSelect));
		BScrollView* listScroll = new BScrollView("disk-scroll", fList, 0, false, true);
		listScroll->SetExplicitMinSize(BSize(Px(560), Px(200)));

		fDetail = new BTextView("disk-detail");
		fDetail->MakeEditable(false);
		fDetail->SetWordWrap(true);
		fDetail->SetInsets(4, 4, 4, 4);
		fDetail->SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
		BScrollView* detailScroll = new BScrollView("disk-detail-scroll", fDetail, 0,
			false, true, B_FANCY_BORDER);
		detailScroll->SetExplicitMinSize(BSize(B_SIZE_UNSET, Px(120)));
		detailScroll->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, Px(120)));

		fRefreshButton = new BButton("disk-refresh", T(kDiskRefreshButton),
			new BMessage(kMsgDiskScan));
		fClearButton = new BButton("disk-clear", T(kDiskClearCacheButton),
			new BMessage(kMsgDiskClearCache));
		fDeleteButton = new BButton("disk-delete", T(kDiskDeleteSettingsButton),
			new BMessage(kMsgDiskDeleteSettings));
		fUninstallButton = new BButton("disk-uninstall", T(kDiskUninstallButton),
			new BMessage(kMsgDiskUninstall));

		BLayoutBuilder::Group<>(this, B_VERTICAL, Px(6))
			.SetInsets(Px(10))
			.Add(fSummary)
			.Add(fVolumes)
			.Add(new DiskHeaderView())
			.Add(listScroll, 1)
			.Add(detailScroll)
			.AddGroup(B_HORIZONTAL, Px(8))
				.Add(fRefreshButton)
				.AddGlue()
				.Add(fClearButton)
				.Add(fDeleteButton)
				.Add(fUninstallButton)
			.End();

		_UpdateButtons();
		PostMessage(kMsgDiskScan);
	}

	~DiskUsageWindow()
	{
		_ClearList();
		delete fScan;
	}

	void MessageReceived(BMessage* message)
	{
		switch (message->what) {
			case kMsgDiskScan:
				_Scan();
				break;

			case kMsgDiskScanDone:
			{
				DiskScan* scan = NULL;
				if (message->FindPointer("scan", (void**)&scan) != B_OK || scan == NULL)
					break;
				if (scan->run != fRun) {
					delete scan;
					break;
				}
				BString selected = _SelectedName();
				fScanning = false;
				delete fScan;
				fScan = scan;
				_ShowScan(selected);
				_UpdateButtons();
				_Dump();
				break;
			}

			case kMsgDiskSelect:
				// Also for a selection made by scripting (hey).
				fList->ScrollToSelection();
				_ShowSelected();
				_UpdateButtons();
				break;

			case kMsgDiskClearCache:
				_Ask(false);
				break;

			case kMsgDiskDeleteSettings:
				_Ask(true);
				break;

			case kMsgDiskClearCacheConfirm:
			case kMsgDiskDeleteSettingsConfirm:
			{
				int32 which = -1;
				BString name;
				if (message->FindInt32("which", &which) != B_OK || which != 1
						|| message->FindString("name", &name) != B_OK)
					break;
				_Remove(name, message->what == kMsgDiskDeleteSettingsConfirm);
				break;
			}

			case kMsgDiskRemoveDone:
			{
				fRemoving = false;
				BString name, failed;
				bool settings = false;
				int64 bytes = 0;
				int32 failures = 0;
				message->FindString("name", &name);
				message->FindBool("settings", &settings);
				message->FindInt64("bytes", &bytes);
				message->FindInt32("failures", &failures);
				message->FindString("failed", &failed);
				BString text = TF2(kDiskDeleted, name.String(), SizeText(bytes).String());
				fResult = text;
				if (failures > 0) {
					text << "\n\n" << TF(kDiskDeleteFailed, failed.String());
					BAlert* alert = new BAlert(T(kDiskWindowTitle), text.String(),
						T(kOKButton), NULL, NULL, B_WIDTH_AS_USUAL, B_WARNING_ALERT);
					alert->Go(NULL);
				}
				if (fDump) {
					printf("disk-dump: %s %s: %lld bytes, %d failure(s)%s\n",
						settings ? "delete settings" : "clear cache", name.String(),
						(long long)bytes, (int)failures, failed.String());
					fflush(stdout);
				}
				_Scan();
				break;
			}

			case kMsgDiskUninstall:
				_AskUninstall();
				break;

			case kMsgDiskUninstallConfirm:
			{
				int32 which = -1;
				BString name;
				bool home = false;
				if (message->FindInt32("which", &which) != B_OK || which != 1
						|| message->FindString("name", &name) != B_OK)
					break;
				message->FindBool("home", &home);
				const DiskEntry* entry = _Find(name);
				if (entry == NULL || !entry->row.installed
						|| entry->row.protection != diskusage::kRemovable)
					break;
				BMessage request(kMsgDiskUninstallRequest);
				request.AddString("name", name);
				request.AddBool("home", home);
				fMarket.SendMessage(&request);
				break;
			}

			case kMsgDiskJobState:
			{
				bool started = false, done = false;
				BString name;
				message->FindBool("started", &started);
				message->FindBool("done", &done);
				message->FindString("name", &name);
				if (started) {
					fUninstalling = true;
					fResult = TF(kDiskUninstalling, name.String());
					fSummary->SetText(fResult.String());
					if (fDump) {
						printf("disk-dump: uninstall %s started\n", name.String());
						fflush(stdout);
					}
				} else if (done) {
					fUninstalling = false;
					fResult = "";
					if (fDump) {
						bool success = false;
						message->FindBool("success", &success);
						printf("disk-dump: uninstall %s %s\n", name.String(),
							success ? "done" : "failed");
						fflush(stdout);
					}
					_Scan();
				}
				_UpdateButtons();
				break;
			}

			case kMsgDiskActivate:
				Activate();
				break;

			default:
				BWindow::MessageReceived(message);
		}
	}

private:
	void _Scan()
	{
		if (fScanning)
			return;
		DiskScanJob* job = new DiskScanJob;
		job->target = BMessenger(this);
		job->run = ++fRun;
		thread_id thread = spawn_thread(DiskScanThreadFunc, "disk usage",
			B_LOW_PRIORITY, job);
		if (thread < 0) {
			delete job;
			return;
		}
		fScanning = true;
		fSummary->SetText(T(kDiskMeasuring));
		_UpdateButtons();
		resume_thread(thread);
	}

	void _ClearList()
	{
		for (int32 i = fList->CountItems() - 1; i >= 0; i--)
			delete fList->RemoveItem(i);
	}

	const DiskEntry* _Find(const BString& name)
	{
		if (fScan == NULL)
			return NULL;
		for (size_t i = 0; i < fScan->entries.size(); i++) {
			if (name == fScan->entries[i].row.name.c_str())
				return &fScan->entries[i];
		}
		return NULL;
	}

	const DiskEntry* _Selected()
	{
		DiskRow* row = (DiskRow*)fList->ItemAt(fList->CurrentSelection());
		if (row == NULL || fScan == NULL || row->Index() < 0
				|| row->Index() >= (int32)fScan->entries.size())
			return NULL;
		return &fScan->entries[row->Index()];
	}

	BString _SelectedName()
	{
		const DiskEntry* entry = _Selected();
		return entry != NULL ? BString(entry->row.name.c_str()) : BString();
	}

	void _ShowScan(const BString& selected)
	{
		_ClearList();
		long long packages = 0, settings = 0, cache = 0;
		int32 select = -1;
		for (size_t i = 0; i < fScan->entries.size(); i++) {
			const diskusage::Row& row = fScan->entries[i].row;
			packages += row.packageBytes;
			settings += row.settingsBytes;
			cache += row.cacheBytes;
			if (selected.Length() > 0 && selected == row.name.c_str())
				select = (int32)i;
			fList->AddItem(new DiskRow(row, (int32)i));
		}
		BString summary(T(kDiskSummary));
		summary.ReplaceFirst("%s", SizeText(packages + settings + cache).String());
		summary.ReplaceFirst("%s", SizeText(packages).String());
		summary.ReplaceFirst("%s", SizeText(settings).String());
		summary.ReplaceFirst("%s", SizeText(cache).String());
		fSummary->SetText(fUninstalling ? fResult.String() : summary.String());
		fSummaryText = summary;

		BString volumes(T(kDiskFreeSpace));
		for (size_t i = 0; i < fScan->volumes.size(); i++) {
			const DiskVolume& volume = fScan->volumes[i];
			volumes << (i == 0 ? " " : "  \xc2\xb7  ")
				<< TF3(kDiskVolume, volume.name.String(),
					SizeText(volume.freeBytes).String(),
					SizeText(volume.capacity).String());
		}
		fVolumes->SetText(volumes.String());

		if (select >= 0) {
			fList->Select(select);
			fList->ScrollToSelection();
		}
		_ShowSelected();
	}

	void _AppendPaths(BString* text, const std::vector<diskusage::PathSize>& paths)
	{
		for (size_t i = 0; i < paths.size(); i++) {
			*text << "\n  ~/config/" << paths[i].relative.c_str() << "  ";
			if (paths[i].stats.exists)
				*text << SizeText(paths[i].stats.bytes);
			else
				*text << "(" << T(kDiskDetailNotThere) << ")";
		}
	}

	void _ShowSelected()
	{
		const DiskEntry* entry = _Selected();
		if (entry == NULL) {
			BString text;
			if (fResult.Length() > 0)
				text << fResult << "\n\n";
			text << T(kDiskSelectHint);
			fDetail->SetText(text.String());
			return;
		}
		const diskusage::Row& row = entry->row;
		BString text(row.name.c_str());
		if (row.version.length() > 0)
			text << " " << row.version.c_str();
		text << "  \xe2\x80\x94  " << SizeText(row.Total());
		if (!row.installed)
			text << "\n" << T(kDiskLeftoverNote);
		else {
			text << "\n" << TF2(kDiskDetailFile, row.file.c_str(),
				SizeText(row.packageBytes).String());
			if (row.home)
				text << "\n" << T(kDiskInHome);
		}
		if (row.protection == diskusage::kProtectedSystem)
			text << "\n" << T(kDiskProtectedSystem);
		else if (row.protection == diskusage::kProtectedSelf)
			text << "\n" << T(kDiskProtectedSelf);
		else if (row.protection == diskusage::kProtectedNeededBySystem)
			text << "\n" << T(kDiskNeededBySystem);
		if (row.installed && row.neededBy.length() > 0)
			text << "\n" << TF(kDiskNeededBy, row.neededBy.c_str());
		text << "\n" << DiskLastUsedLong(row);
		if (!entry->paths.known)
			text << "\n\n" << T(kDiskDetailUnknownData);
		else {
			if (!entry->settings.empty()) {
				text << "\n\n" << TF(kDiskDetailSettings, SizeText(row.settingsBytes).String());
				_AppendPaths(&text, entry->settings);
			}
			if (!entry->cache.empty()) {
				text << "\n\n" << TF(kDiskDetailCache, SizeText(row.cacheBytes).String());
				_AppendPaths(&text, entry->cache);
			}
		}
		if (fResult.Length() > 0)
			text << "\n\n" << fResult;
		fDetail->SetText(text.String());
	}

	static bool _AnyExists(const std::vector<diskusage::PathSize>& paths)
	{
		for (size_t i = 0; i < paths.size(); i++) {
			if (paths[i].stats.exists && (paths[i].stats.bytes > 0
					|| paths[i].stats.files > 0))
				return true;
		}
		return false;
	}

	bool _CanClear(const DiskEntry* entry)
	{
		return entry != NULL && _AnyExists(entry->cache);
	}

	bool _CanDeleteSettings(const DiskEntry* entry)
	{
		return entry != NULL && entry->row.protection != diskusage::kProtectedSelf
			&& _AnyExists(entry->settings);
	}

	bool _CanUninstall(const DiskEntry* entry)
	{
		return entry != NULL && entry->row.installed
			&& entry->row.protection == diskusage::kRemovable
			&& entry->row.neededBy.empty();
	}

	void _UpdateButtons()
	{
		bool idle = !fScanning && !fRemoving;
		const DiskEntry* entry = _Selected();
		fRefreshButton->SetEnabled(idle);
		fClearButton->SetEnabled(idle && _CanClear(entry));
		fDeleteButton->SetEnabled(idle && _CanDeleteSettings(entry));
		fUninstallButton->SetEnabled(idle && !fUninstalling && _CanUninstall(entry));
	}

	// The app of `entry` that is running, if any (by its signatures);
	// R AppMarket itself does not count.
	BString _RunningApp(const DiskEntry* entry)
	{
		for (size_t i = 0; i < entry->paths.signatures.size(); i++) {
			const char* signature = entry->paths.signatures[i].c_str();
			if (strcasecmp(signature, "application/x-vnd.RENKU-AppMarket") == 0)
				continue;
			if (be_roster->IsRunning(signature))
				return BString(entry->row.name.c_str());
		}
		return BString();
	}

	void _Ask(bool settings)
	{
		const DiskEntry* entry = _Selected();
		if (fScanning || fRemoving || entry == NULL
				|| !(settings ? _CanDeleteSettings(entry) : _CanClear(entry)))
			return;
		BString running = _RunningApp(entry);
		if (running.Length() > 0) {
			BAlert* alert = new BAlert(T(kDiskWindowTitle),
				TF(kDiskQuitFirst, running.String()).String(), T(kOKButton), NULL, NULL,
				B_WIDTH_AS_USUAL, B_STOP_ALERT);
			alert->Go(NULL);
			return;
		}
		const std::vector<diskusage::PathSize>& paths = settings ? entry->settings
			: entry->cache;
		BString list;
		for (size_t i = 0; i < paths.size(); i++) {
			if (!paths[i].stats.exists)
				continue;
			if (list.Length() > 0)
				list << "\n";
			list << "\xe2\x80\xa2 ~/config/" << paths[i].relative.c_str() << "  "
				<< SizeText(paths[i].stats.bytes);
		}
		long long bytes = settings ? entry->row.settingsBytes : entry->row.cacheBytes;
		BString question = TF3(settings ? kDiskDeleteSettingsQuestion
			: kDiskClearCacheQuestion, entry->row.name.c_str(), SizeText(bytes).String(),
			list.String());
		BAlert* alert = new BAlert(T(kDiskWindowTitle), question.String(),
			T(kCancelButton), T(settings ? kDiskDeleteSettingsGo : kDiskClearCacheGo),
			NULL, B_WIDTH_AS_USUAL, settings ? B_STOP_ALERT : B_WARNING_ALERT);
		alert->SetShortcut(0, B_ESCAPE);
		// Deleting settings takes a click on its own button: Enter cancels.
		if (settings)
			alert->SetDefaultButton(alert->ButtonAt(0));
		BMessage* reply = new BMessage(settings ? kMsgDiskDeleteSettingsConfirm
			: kMsgDiskClearCacheConfirm);
		reply->AddString("name", entry->row.name.c_str());
		alert->Go(new BInvoker(reply, this));
	}

	void _Remove(const BString& name, bool settings)
	{
		const DiskEntry* entry = _Find(name);
		if (fScanning || fRemoving || entry == NULL
				|| !(settings ? _CanDeleteSettings(entry) : _CanClear(entry)))
			return;
		// Started in the meantime?
		BString running = _RunningApp(entry);
		if (running.Length() > 0) {
			BAlert* alert = new BAlert(T(kDiskWindowTitle),
				TF(kDiskQuitFirst, running.String()).String(), T(kOKButton), NULL, NULL,
				B_WIDTH_AS_USUAL, B_STOP_ALERT);
			alert->Go(NULL);
			return;
		}
		DiskRemoveJob* job = new DiskRemoveJob;
		job->target = BMessenger(this);
		job->name = name;
		job->settings = settings;
		// Only what LookUp gave, and only those of the kind asked for: a
		// cache folder is emptied and kept, settings go entirely.
		const std::vector<std::string>& relative = settings ? entry->paths.settings
			: entry->paths.cache;
		for (size_t i = 0; i < relative.size(); i++) {
			if (!diskusage::IsSafeDataPath(relative[i]))
				continue;
			job->paths.push_back(diskusage::ResolveDataPath(fScan->configDir.String(),
				relative[i]));
			job->keepFolder.push_back(!settings);
		}
		thread_id thread = spawn_thread(DiskRemoveThreadFunc, "disk usage remove",
			B_NORMAL_PRIORITY, job);
		if (thread < 0) {
			delete job;
			return;
		}
		fRemoving = true;
		_UpdateButtons();
		resume_thread(thread);
	}

	void _AskUninstall()
	{
		const DiskEntry* entry = _Selected();
		if (fScanning || fUninstalling || !_CanUninstall(entry))
			return;
		BString question = TF2(kDiskUninstallQuestion, entry->row.name.c_str(),
			SizeText(entry->row.packageBytes).String());
		BAlert* alert = new BAlert(T(kDiskWindowTitle), question.String(),
			T(kCancelButton), T(kUninstall), NULL, B_WIDTH_AS_USUAL, B_WARNING_ALERT);
		alert->SetShortcut(0, B_ESCAPE);
		BMessage* reply = new BMessage(kMsgDiskUninstallConfirm);
		reply->AddString("name", entry->row.name.c_str());
		reply->AddBool("home", entry->row.home);
		alert->Go(new BInvoker(reply, this));
	}

	void _Dump()
	{
		if (!fDump || fScan == NULL)
			return;
		printf("disk-dump: %s\n", fSummaryText.String());
		printf("disk-dump: %s\n", fVolumes->Text());
		printf("disk-dump: recent apps:%s\n", fScan->recent.String());
		for (size_t i = 0; i < fScan->entries.size(); i++) {
			const DiskEntry& entry = fScan->entries[i];
			const diskusage::Row& row = entry.row;
			const char* protection = row.protection == diskusage::kProtectedSystem
				? "system" : row.protection == diskusage::kProtectedSelf ? "self"
				: row.protection == diskusage::kProtectedNeededBySystem ? "needed by system"
				: "removable";
			printf("disk-dump: %-24s pkg %lld settings %lld cache %lld total %lld"
				" | %s | %s%s%s%s | buttons: clear %d delete %d uninstall %d\n",
				row.name.c_str(), row.packageBytes, row.settingsBytes, row.cacheBytes,
				row.Total(), DiskLastUsedShort(row).String(), protection,
				row.installed ? "" : ", not installed", row.home ? ", home" : "",
				row.neededBy.empty() ? "" : (", needed by " + row.neededBy).c_str(),
				_CanClear(&entry) ? 1 : 0, _CanDeleteSettings(&entry) ? 1 : 0,
				_CanUninstall(&entry) ? 1 : 0);
			for (size_t p = 0; p < entry.settings.size(); p++)
				printf("disk-dump:     settings %s %s %lld\n", entry.settings[p].relative.c_str(),
					entry.settings[p].stats.exists ? "exists" : "missing",
					entry.settings[p].stats.bytes);
			for (size_t p = 0; p < entry.cache.size(); p++)
				printf("disk-dump:     cache %s %s %lld\n", entry.cache[p].relative.c_str(),
					entry.cache[p].stats.exists ? "exists" : "missing",
					entry.cache[p].stats.bytes);
		}
		fflush(stdout);
	}

	BMessenger fMarket;
	StatusTextView* fSummary;
	BTextView* fVolumes;
	BListView* fList;
	BTextView* fDetail;
	BButton* fRefreshButton;
	BButton* fClearButton;
	BButton* fDeleteButton;
	BButton* fUninstallButton;

	DiskScan* fScan;
	BString fSummaryText;
	BString fResult;		// the last action's outcome, until a new scan or action
	int32 fRun;
	bool fScanning;
	bool fRemoving;
	bool fUninstalling;
	bool fDump;
};


class AppMarketWindow : public BWindow {
public:
	AppMarketWindow()
		:
		BWindow(BRect(100, 100, 100 + Px(800), 100 + Px(660)), T(kWindowTitle),
			B_TITLED_WINDOW,
			// The layout's minimum is the window's: smaller, the search
			// field and the buttons were cut off at the right edge.
			B_ASYNCHRONOUS_CONTROLS | B_AUTO_UPDATE_SIZE_LIMITS),
		fAllPackages(20),
		fSortMode(kSortByPackage),
		fOperationInProgress(false),
		fUpdateCount(0),
		fDescribedItem(NULL),
		fPanelShowsLog(false),
		fActiveIconFetches(0),
		fIconGeneration(0)
	{
		fListView = new PackageListView("packages");
		fListView->SetSelectionMessage(new BMessage(kMsgSelectionChanged));
		BScrollView* scroll = new BScrollView("scroll", fListView,
			0, false, true);
		// At the window's smallest, still about three rows.
		scroll->SetExplicitMinSize(BSize(B_SIZE_UNSET, Px(140)));

		fFilterMenu = new BPopUpMenu(T(kFilterAllRepos));
		fFilterMenu->AddItem(new BMenuItem(T(kFilterAllRepos),
			new BMessage(kMsgFilterChanged)));
		fFilterField = new BMenuField("repo-filter", T(kFilterLabel), fFilterMenu);

		fSortMenu = new BPopUpMenu(T(kSortByName));
		fSortMenu->AddItem(new BMenuItem(T(kSortByName), new BMessage(kMsgSortChanged)));
		fSortMenu->AddItem(new BMenuItem(T(kSortByRepo), new BMessage(kMsgSortChanged)));
		fSortMenu->ItemAt(0)->SetMarked(true);
		fSortField = new BMenuField("sort-by", T(kSortLabel), fSortMenu);

		fShowMenu = new BPopUpMenu(T(kShowAll));
		fShowMenu->AddItem(new BMenuItem(T(kShowAll), new BMessage(kMsgFilterChanged)));
		fShowMenu->AddItem(new BMenuItem(T(kShowInstalled),
			new BMessage(kMsgFilterChanged)));
		fShowMenu->AddItem(new BMenuItem(TFInt(kShowUpdates, 0).String(),
			new BMessage(kMsgFilterChanged)));
		fShowMenu->ItemAt(0)->SetMarked(true);
		fShowField = new BMenuField("show", T(kShowLabel), fShowMenu);

		fFilterMenu->SetTargetForItems(this);
		fSortMenu->SetTargetForItems(this);
		fShowMenu->SetTargetForItems(this);

		// SetModificationMessage, not the default invocation message --
		// that only fires on Enter/focus-loss, and a search box is
		// expected to filter live as each character is typed.
		fSearchField = new BTextControl("search", T(kSearchLabel), "",
			new BMessage(kMsgSearchChanged));
		fSearchField->SetModificationMessage(new BMessage(kMsgSearchChanged));
		fSearchField->SetExplicitMaxSize(BSize(Px(220), B_SIZE_UNSET));

		fMenuBar = new BMenuBar("menubar");

		BMenu* fileMenu = new BMenu(T(kMenuFile));
		BMenuItem* historyItem = new BMenuItem(T(kMenuHistory),
			new BMessage(kMsgShowHistory));
		historyItem->SetTarget(this);
		fileMenu->AddItem(historyItem);
		BMenuItem* doctorItem = new BMenuItem(T(kMenuSystemCheck),
			new BMessage(kMsgShowDoctor));
		doctorItem->SetTarget(this);
		fileMenu->AddItem(doctorItem);
		BMenuItem* diskItem = new BMenuItem(T(kMenuDiskUsage),
			new BMessage(kMsgShowDiskUsage));
		diskItem->SetTarget(this);
		fileMenu->AddItem(diskItem);
		fileMenu->AddSeparatorItem();
		BMenuItem* quitItem = new BMenuItem(T(kMenuQuit),
			new BMessage(B_QUIT_REQUESTED), 'Q');
		fileMenu->AddItem(quitItem);
		quitItem->SetTarget(this);
		fMenuBar->AddItem(fileMenu);

		BMenu* repoMenu = new BMenu(T(kMenuRepos));
		BMenuItem* addRepoItem = new BMenuItem(T(kMenuAddRepo),
			new BMessage(kMsgShowAddRepo));
		repoMenu->AddItem(addRepoItem);
		addRepoItem->SetTarget(this);
		BMenuItem* checkItem = new BMenuItem(T(kMenuCheckUpdates),
			new BMessage(kMsgCheckUpdates));
		repoMenu->AddItem(checkItem);
		checkItem->SetTarget(this);
		repoMenu->AddSeparatorItem();
		// Populated by _RebuildRemoveRepoMenu from fCustomRepos only -- a
		// built-in repo (kRepos) never appears here, so it can't be
		// removed (see IsBuiltinRepoURL).
		fRemoveRepoMenu = new BMenu(T(kMenuRemoveRepo));
		repoMenu->AddItem(fRemoveRepoMenu);
		// Then this architecture's built-in repos, each checked when it is
		// on (see _RebuildRepoToggles).
		repoMenu->AddSeparatorItem();
		fRepoMenu = repoMenu;
		fRepoToggleStart = repoMenu->CountItems();
		fMenuBar->AddItem(repoMenu);

		// Filled from bundles.txt on every refresh (see LoadBundles).
		fBundlesMenu = new BMenu(T(kMenuBundles));
		fMenuBar->AddItem(fBundlesMenu);
		_RebuildBundlesMenu();

		LoadCustomRepos(&fCustomRepos, &fRepoChoices);
		_AdoptRegisteredRepos();
		_RebuildRemoveRepoMenu();
		_RebuildRepoToggles();

		fDescriptionView = new BTextView("description");
		fDescriptionView->MakeEditable(false);
		fDescriptionView->SetWordWrap(true);
		fDescriptionView->SetInsets(4, 4, 4, 4);
		fDescriptionView->SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
		BScrollView* descScroll = new BScrollView("description-scroll",
			fDescriptionView, 0, false, true, B_FANCY_BORDER);
		// Tall enough for about four or five lines before the vertical
		// scrollbar (already enabled -- see the BScrollView args above)
		// actually has to do anything; was two lines' worth before.
		descScroll->SetExplicitMinSize(BSize(B_SIZE_UNSET, Px(160)));
		descScroll->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, Px(220)));

		// The detail panel left of it: no taller than it, a fixed width, and
		// views that never ask for more than they are given.
		fIconView = new IconView("detail-icon");
		fHomepageView = new LinkView("detail-homepage");
		fInstalledSizeView = new BStringView("detail-installed", "");
		fInstalledSizeView->SetExplicitMinSize(BSize(Px(40), B_SIZE_UNSET));
		fInstalledSizeView->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNSET));
		fDownloadSizeView = new BStringView("detail-download", "");
		fDownloadSizeView->SetExplicitMinSize(BSize(Px(40), B_SIZE_UNSET));
		fDownloadSizeView->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNSET));
		fScreenshotView = new ScreenshotView("detail-screenshot");
		BGroupView* detailPanel = new BGroupView("detail", B_VERTICAL, Px(6));
		BLayoutBuilder::Group<>(detailPanel)
			.AddGroup(B_HORIZONTAL, Px(8))
				.Add(fIconView)
				.AddGroup(B_VERTICAL, 0, 1)
					.Add(fHomepageView)
					.Add(fInstalledSizeView)
					.Add(fDownloadSizeView)
					.AddGlue()
				.End()
			.End()
			.Add(fScreenshotView, 1);
		detailPanel->SetExplicitMinSize(BSize(kDetailPanelWidth, Px(100)));
		detailPanel->SetExplicitMaxSize(BSize(kDetailPanelWidth, Px(220)));

		// Two lines left of the buttons, each cut short to fit (see
		// StatusTextView): the window's status, and whether
		// pkgman.rainygirl.com's repositories verified (see
		// VerifySignedRepos; empty until checked, or with none configured).
		fStatus = new StatusTextView("status", T(kLoading));
		fSignatureView = new StatusTextView("signature", "");

		fUpdateAllButton = new BButton("update-all", TFInt(kUpdateAll, 0).String(),
			new BMessage(kMsgUpdateAll));
		fUpdateAllButton->SetEnabled(false);

		// Installs the older version of the selected package that the
		// system kept, when there is one (see FindOlderPackages).
		fRevertButton = new BButton("revert", T(kRevertButton), new BMessage(kMsgRevert));
		fRevertButton->SetEnabled(false);

		// The name-only BView/BListView constructors leave the view with no
		// frame at all -- they're meant to be driven entirely by a BLayout,
		// not mixed with manual MoveTo/ResizeTo (which is what silently
		// produced a correctly-populated but zero-size, invisible list the
		// first time this was tried).
		// The menu bar sits outside the 10px inset group -- it's meant to
		// span the window edge to edge, like any other menu bar.
		BLayoutBuilder::Group<>(this, B_VERTICAL, 0)
			.Add(fMenuBar)
			.AddGroup(B_VERTICAL, 10)
				.SetInsets(10)
				.AddGroup(B_HORIZONTAL, 10)
					.Add(fFilterField)
					.Add(fSortField)
					.Add(fShowField)
					.AddGlue()
					.Add(fSearchField)
				.End()
				.Add(scroll, 3)
				.AddGroup(B_HORIZONTAL, 10, 1)
					.Add(detailPanel)
					.Add(descScroll, 1)
				.End()
				.AddGroup(B_HORIZONTAL, 10)
					.AddGroup(B_VERTICAL, 0, 1)
						.Add(fStatus)
						.Add(fSignatureView)
					.End()
					.Add(fRevertButton)
					.Add(fUpdateAllButton)
				.End()
			.End();

		_Refresh();
	}

	~AppMarketWindow()
	{
		std::map<BString, BBitmap*>::iterator it = fScreenshots.begin();
		for (; it != fScreenshots.end(); ++it)
			delete it->second;
	}

	// The main window is the application: closing it quits, instead of
	// leaving a windowless R AppMarket in the Deskbar.
	bool QuitRequested()
	{
		be_app->PostMessage(B_QUIT_REQUESTED);
		return true;
	}

	void MessageReceived(BMessage* message)
	{
		switch (message->what) {
			case kMsgRefreshDone:
				_HandleRefreshDone(message);
				break;

			case kMsgSelectionChanged:
			{
				// Both the description and the icon are already sitting on
				// the PackageItem itself -- fetched up front for the whole
				// list at refresh time (see _HandleRefreshDone and
				// _QueueIconFetches) -- so selecting something just shows
				// what's already there, no fetch, no wait.
				PackageItem* item
					= (PackageItem*)fListView->ItemAt(fListView->CurrentSelection());
				// The same row again (the list was rebuilt and it was
				// re-selected): whatever the panel shows stays, a running
				// job's log included.
				if (item == fDescribedItem)
					break;
				fDescribedItem = item;
				_DescribeItem(item);
				_UpdateRevertButton();
				break;
			}

			case kMsgShowHistory:
			{
				if (fHistoryWindow.IsValid()) {
					BMessage activate(kMsgHistoryChanged);
					activate.AddBool("activate", true);
					fHistoryWindow.SendMessage(&activate);
					break;
				}
				BRect frame = Frame();
				frame.OffsetBy(Px(40), Px(40));
				frame.right = frame.left + Px(720);
				frame.bottom = frame.top + Px(440);
				HistoryWindow* window = new HistoryWindow(frame, BMessenger(this));
				fHistoryWindow = BMessenger(window);
				window->Show();
				break;
			}

			case kMsgShowDiskUsage:
			{
				if (fDiskWindow.IsValid()) {
					fDiskWindow.SendMessage(kMsgDiskActivate);
					break;
				}
				BRect frame = Frame();
				frame.OffsetBy(Px(80), Px(80));
				frame.right = frame.left + Px(760);
				frame.bottom = frame.top + Px(600);
				DiskUsageWindow* window = new DiskUsageWindow(frame, BMessenger(this));
				fDiskWindow = BMessenger(window);
				window->Show();
				break;
			}

			case kMsgDiskUninstallRequest:
			{
				// From the Disk usage window, which asked first. The same
				// job as a row's Uninstall button (plan check included).
				BString name;
				bool home = false;
				message->FindString("name", &name);
				message->FindBool("home", &home);
				if (name.Length() == 0
						|| diskusage::ProtectionOf(name.String()) != diskusage::kRemovable)
					break;
				if (fOperationInProgress) {
					BAlert* alert = new BAlert(T(kDiskWindowTitle), T(kDiskBusy),
						T(kOKButton), NULL, NULL, B_WIDTH_AS_USUAL, B_INFO_ALERT);
					alert->Go(NULL);
					break;
				}
				BStringList names;
				names.Add(name);
				fDiskUninstall = name;
				_StartJob(kJobUninstall, names, name, NULL, NULL, home);
				BMessage state(kMsgDiskJobState);
				state.AddBool("started", true);
				state.AddString("name", name);
				fDiskWindow.SendMessage(&state);
				break;
			}

			case kMsgShowDoctor:
			{
				if (fDoctorWindow.IsValid()) {
					fDoctorWindow.SendMessage(kMsgDoctorActivate);
					break;
				}
				BRect frame = Frame();
				frame.OffsetBy(Px(60), Px(60));
				frame.right = frame.left + Px(720);
				frame.bottom = frame.top + Px(520);
				DoctorWindow* window = new DoctorWindow(frame);
				fDoctorWindow = BMessenger(window);
				window->Show();
				break;
			}

			case kMsgHistoryRevert:
			{
				// From the History window; asks first (kMsgHistoryRevertConfirm).
				BString name, version, from, path;
				bool home = false;
				message->FindString("name", &name);
				message->FindString("version", &version);
				message->FindString("from", &from);
				message->FindString("path", &path);
				message->FindBool("home", &home);
				if (name.Length() == 0 || path.Length() == 0)
					break;
				if (fOperationInProgress) {
					BAlert* busy = new BAlert(T(kWindowTitle), T(kHistoryBusy),
						T(kOKButton));
					busy->Go(NULL);
					break;
				}
				BString question = TF3(kRevertQuestion, name.String(),
					from.Length() > 0 ? from.String() : T(kHistoryNotInstalled),
					version.String());
				BAlert* alert = new BAlert(T(kWindowTitle), question.String(),
					T(kCancelButton), T(kRevertButton), NULL, B_WIDTH_AS_USUAL,
					B_WARNING_ALERT);
				alert->SetShortcut(0, B_ESCAPE);
				BMessage* reply = new BMessage(*message);
				reply->what = kMsgHistoryRevertConfirm;
				alert->Go(new BInvoker(reply, this));
				break;
			}

			case kMsgHistoryRevertConfirm:
			{
				int32 which = -1;
				BString name;
				RevertTarget target;
				target.home = false;
				message->FindInt32("which", &which);
				message->FindString("name", &name);
				message->FindString("version", &target.version);
				message->FindString("path", &target.path);
				message->FindBool("home", &target.home);
				if (which != 1 || fOperationInProgress || name.Length() == 0)
					break;
				BStringList names;
				names.Add(name);
				_StartJob(kJobRevert, names, name, NULL, &target);
				break;
			}

			case kMsgChangelogDone:
			{
				BString key, text;
				message->FindString("key", &key);
				message->FindString("text", &text);
				fChangelogs[key] = text;
				fChangelogPending.erase(key);
				if (fDescribedItem != NULL && !fPanelShowsLog
						&& _ExtrasKey(fDescribedItem) == key && text.Length() > 0)
					_DescribeItem(fDescribedItem);
				break;
			}

			case kMsgScreenshotDone:
			{
				BString key, path;
				BBitmap* bitmap = NULL;
				message->FindString("key", &key);
				message->FindString("path", &path);
				message->FindPointer("bitmap", (void**)&bitmap);
				fScreenshotPending.erase(key);
				std::map<BString, BBitmap*>::iterator old = fScreenshots.find(key);
				if (old != fScreenshots.end()) {
					fScreenshotView->SetScreenshot(NULL, BString());
					delete old->second;
				}
				fScreenshots[key] = bitmap;
				fScreenshotPaths[key] = path;
				if (fDescribedItem != NULL && _ExtrasKey(fDescribedItem) == key)
					_UpdateDetailPanel(fDescribedItem);
				break;
			}

			case kMsgAction:
			{
				// Sent by PackageListView::MouseDown with the specific row
				// clicked -- not necessarily (though usually, by then) the
				// current selection, so this reads straight from the index
				// it carries rather than fListView->CurrentSelection().
				int32 index = -1;
				message->FindInt32("index", &index);
				bool update = false;
				message->FindBool("update", &update);
				PackageItem* item = (PackageItem*)fListView->ItemAt(index);
				if (item != NULL && !fOperationInProgress) {
					BStringList names;
					names.Add(item->PackageName());
					JobKind kind = update ? kJobUpdate
						: (item->Installed() ? kJobUninstall : kJobInstall);
					_StartJob(kind, names, item->PackageName());
				}
				break;
			}

			case kMsgUpdateAll:
			{
				if (fOperationInProgress)
					break;
				BStringList names;
				for (int32 i = 0; i < fAllPackages.CountItems(); i++) {
					if (fAllPackages.ItemAt(i)->HasUpdate())
						names.Add(fAllPackages.ItemAt(i)->PackageName());
				}
				if (names.CountStrings() == 1)
					_StartJob(kJobUpdate, names, names.StringAt(0));
				else if (names.CountStrings() > 1) {
					_StartJob(kJobUpdate, names,
						TFInt(kPackagesCount, names.CountStrings()));
				}
				break;
			}

			case kMsgBundle:
				_HandleBundle(message);
				break;

			case kMsgRevert:
			{
				// Asks first (asynchronously: kMsgRevertConfirm).
				PackageItem* item
					= (PackageItem*)fListView->ItemAt(fListView->CurrentSelection());
				if (item == NULL || item->RevertPath().Length() == 0
						|| fOperationInProgress)
					break;
				BString question = TF3(kRevertQuestion, item->PackageName().String(),
					item->RevertFrom().String(), item->RevertVersion().String());
				BAlert* alert = new BAlert(T(kWindowTitle), question.String(),
					T(kCancelButton), T(kRevertButton), NULL, B_WIDTH_AS_USUAL,
					B_WARNING_ALERT);
				alert->SetShortcut(0, B_ESCAPE);
				BMessage* reply = new BMessage(kMsgRevertConfirm);
				reply->AddString("name", item->PackageName());
				reply->AddString("path", item->RevertPath());
				alert->Go(new BInvoker(reply, this));
				break;
			}

			case kMsgRevertConfirm:
			{
				int32 which = -1;
				BString name, path;
				message->FindInt32("which", &which);
				message->FindString("name", &name);
				message->FindString("path", &path);
				PackageItem* item = _FindPackage(name);
				// The same file still on offer (a status scan may have run).
				if (which != 1 || fOperationInProgress || item == NULL
						|| item->RevertPath() != path)
					break;
				BStringList names;
				names.Add(name);
				_StartJob(kJobRevert, names, name);
				break;
			}

			case kMsgBundleConfirm:
			{
				int32 which = -1, index = -1;
				message->FindInt32("which", &which);
				message->FindInt32("index", &index);
				if (which != 1 || fOperationInProgress || index < 0
						|| index >= (int32)fBundles.size())
					break;
				const Bundle& bundle = fBundles[index];
				BStringList toInstall, installed;
				_SplitInstalled(bundle, &toInstall, &installed);
				if (toInstall.CountStrings() > 0)
					_StartJob(kJobInstall, toInstall, bundle.title, &bundle.repos);
				break;
			}

			case kMsgCheckUpdates:
				if (!fOperationInProgress && fAllPackages.CountItems() > 0)
					_StartStatusScan(true);
				break;

			case kMsgStatusDone:
				_HandleStatusDone(message);
				break;

			case kMsgOpDone:
			{
				_HandleOpDone(message);
				bool history = false;
				if (message->FindBool("history", &history) == B_OK && history
						&& fHistoryWindow.IsValid())
					fHistoryWindow.SendMessage(kMsgHistoryChanged);
				if (fDiskUninstall.Length() > 0) {
					bool success = false;
					message->FindBool("success", &success);
					BMessage state(kMsgDiskJobState);
					state.AddBool("done", true);
					state.AddBool("success", success);
					state.AddString("name", fDiskUninstall);
					fDiskWindow.SendMessage(&state);
					fDiskUninstall = "";
				}
				break;
			}

			case kMsgInstallLog:
			{
				BString text;
				message->FindString("text", &text);
				text << "\n";
				int32 end = fDescriptionView->TextLength();
				fDescriptionView->Insert(end, text.String(), text.Length());
				// BTextView scrolls to the selection on every insert, not
				// to whatever was just inserted -- the caret has to be
				// moved to the end itself, every time, or the view jumps
				// back to wherever it was left (see R InstallWizard's own
				// AGENTS.md note on the exact same behavior).
				int32 newEnd = fDescriptionView->TextLength();
				fDescriptionView->Select(newEnd, newEnd);
				fDescriptionView->ScrollToSelection();
				break;
			}

			case kMsgIconDone:
				_HandleIconDone(message);
				break;

			case kMsgFilterChanged:
				_RebuildVisibleList();
				break;

			case kMsgSortChanged:
				fSortMode = fSortMenu->FindMarkedIndex() == 1
					? kSortByRepoName : kSortByPackage;
				_RebuildVisibleList();
				break;

			case kMsgSearchChanged:
				_RebuildVisibleList();
				break;

			case kMsgShowAddRepo:
			{
				AddRepoWindow* addWindow = new AddRepoWindow(BMessenger(this));
				BRect mainFrame = Frame();
				addWindow->MoveTo(mainFrame.left + Px(60), mainFrame.top + Px(80));
				addWindow->Show();
				break;
			}

			case kMsgAddRepo:
				_HandleAddRepo(message);
				break;

			case kMsgRemoveRepo:
				_HandleRemoveRepo(message);
				break;

			case kMsgToggleRepo:
				_HandleToggleRepo(message);
				break;

			case kMsgToggleRepoConfirm:
			{
				int32 which = -1, index = -1;
				message->FindInt32("which", &which);
				message->FindInt32("index", &index);
				if (which == 1 && index >= 0 && index < kRepoCount)
					_SetRepoOn(index, true);
				break;
			}

			case kMsgAddRepoTrusted:
			{
				int32 which = -1;
				message->FindInt32("which", &which);
				if (which == 1)
					_AddCustomRepo(message);
				break;
			}

			default:
				BWindow::MessageReceived(message);
		}
	}

private:
	void _Refresh()
	{
		fStatus->SetText(T(kFetchingList));

		PtrList<BString, true>* urls = new PtrList<BString, true>(8);
		const char* arch = CurrentArch();
		for (int32 i = 0; i < kRepoCount; i++) {
			if (strcmp(kRepos[i].arch, arch) == 0 && _IsRepoOn(i))
				urls->AddItem(new BString(kRepos[i].url));
		}
		for (int32 i = 0; i < fCustomRepos.CountItems(); i++)
			urls->AddItem(new BString(*fCustomRepos.ItemAt(i)));

		RefreshJob* job = new RefreshJob;
		job->target = BMessenger(this);
		job->repoUrls = urls;
		job->dropUrls = fDropUrls;
		fDropUrls.MakeEmpty();
		thread_id t = spawn_thread(RefreshThreadFunc, "appmarket-refresh",
			B_NORMAL_PRIORITY, job);
		if (t >= 0) {
			resume_thread(t);
		} else {
			delete urls;
			delete job;
		}
	}

	// Adding a repo that's already covered -- either a built-in one or
	// one already in fCustomRepos -- is a silent no-op rather than a
	// duplicate entry or an error dialog: harmless either way, and not
	// worth a confirmation the user didn't ask for.
	void _HandleAddRepo(BMessage* message)
	{
		BString url;
		if (message->FindString("url", &url) != B_OK || url.Length() == 0)
			return;

		if (IsBuiltinRepoURL(url))
			return;
		for (int32 i = 0; i < fCustomRepos.CountItems(); i++) {
			if (fCustomRepos.ItemAt(i)->ICompare(url) == 0)
				return;
		}

		// A repo R AppMarket cannot vouch for is only added once the user
		// says so (kMsgAddRepoTrusted).
		BMessage* reply = new BMessage(kMsgAddRepoTrusted);
		reply->AddString("url", url);
		if (_ConfirmUntrustedRepo(url, reply))
			return;
		_AddCustomRepo(reply);
		delete reply;
	}

	void _AddCustomRepo(BMessage* message)
	{
		BString url;
		if (message->FindString("url", &url) != B_OK || url.Length() == 0)
			return;
		for (int32 i = 0; i < fCustomRepos.CountItems(); i++) {
			if (fCustomRepos.ItemAt(i)->ICompare(url) == 0)
				return;
		}
		fCustomRepos.AddItem(new BString(url));
		SaveCustomRepos(fCustomRepos, fRepoChoices);
		_RebuildRemoveRepoMenu();
		_Refresh();
	}

	// For a repo with a RepoWarning: asks whether to use it anyway,
	// asynchronously -- `reply` comes back with "which" 1 when the user
	// says yes -- and returns true. Returns false, `reply` untouched (the
	// caller still owns it), for a repo that needs no asking.
	bool _ConfirmUntrustedRepo(const BString& url, BMessage* reply)
	{
		if (!kShowRepoWarnings)
			return false;
		int trust = safeops::RepoTrust(url.String());
		if (trust == safeops::kRepoTrusted)
			return false;
		BString host = HostFromURL(url.String());
		BString text;
		if ((trust & safeops::kRepoUnsigned) != 0)
			text << TF(kRepoWarnUnsigned, host.String());
		if ((trust & safeops::kRepoPlainHttp) != 0) {
			if (text.Length() > 0)
				text << "\n\n";
			text << TF(kRepoWarnHttp, host.String());
		}
		text << "\n\n" << url << "\n\n" << T(kRepoUseAnyway);
		BAlert* alert = new BAlert(T(kWindowTitle), text.String(), T(kCancelButton),
			T(kRepoUseButton), NULL, B_WIDTH_AS_USUAL, B_WARNING_ALERT);
		alert->SetShortcut(0, B_ESCAPE);
		alert->Go(new BInvoker(reply, this));
		return true;
	}

	// Whether built-in repo kRepos[index] is used: the user's choice, else
	// RepoDef::onByDefault.
	bool _IsRepoOn(int32 index) const
	{
		RepoChoiceMap::const_iterator found = fRepoChoices.find(kRepos[index].url);
		return found != fRepoChoices.end() ? found->second : kRepos[index].onByDefault;
	}

	// A built-in repo that is off by default but already registered with
	// pkgman -- an earlier version turned every repo on -- stays on for
	// this user (recorded, so it does not depend on pkgman from now on).
	void _AdoptRegisteredRepos()
	{
		std::vector<SignedRepo> registered;
		bool read = false;
		bool changed = false;
		const char* arch = CurrentArch();
		for (int32 i = 0; i < kRepoCount; i++) {
			if (kRepos[i].onByDefault || strcmp(kRepos[i].arch, arch) != 0
					|| fRepoChoices.find(kRepos[i].url) != fRepoChoices.end())
				continue;
			if (!read) {
				FindPkgmanRepos(&registered);
				read = true;
			}
			for (size_t j = 0; j < registered.size(); j++) {
				if (safeops::SameRepoURL(registered[j].url, kRepos[i].url)) {
					fRepoChoices[kRepos[i].url] = true;
					changed = true;
					break;
				}
			}
		}
		if (changed)
			SaveCustomRepos(fCustomRepos, fRepoChoices);
	}

	void _SetRepoOn(int32 index, bool on)
	{
		fRepoChoices[kRepos[index].url] = on;
		SaveCustomRepos(fCustomRepos, fRepoChoices);
		// Off: dropped from pkgman too (by the next refresh), so nothing
		// is installed from it behind the list's back.
		if (!on)
			fDropUrls.Add(kRepos[index].url);
		_RebuildRepoToggles();
		_Refresh();
	}

	// Turning a repo on asks first when it has a RepoWarning; off does not.
	void _HandleToggleRepo(BMessage* message)
	{
		int32 index = -1;
		if (message->FindInt32("index", &index) != B_OK || index < 0
				|| index >= kRepoCount)
			return;
		if (_IsRepoOn(index)) {
			_SetRepoOn(index, false);
			return;
		}
		BMessage* reply = new BMessage(kMsgToggleRepoConfirm);
		reply->AddInt32("index", index);
		if (_ConfirmUntrustedRepo(kRepos[index].url, reply))
			return;
		delete reply;
		_SetRepoOn(index, true);
	}

	// The checkable built-in repos at the end of the Repos menu.
	void _RebuildRepoToggles()
	{
		if (fRepoMenu->CountItems() > fRepoToggleStart) {
			fRepoMenu->RemoveItems(fRepoToggleStart,
				fRepoMenu->CountItems() - fRepoToggleStart, true);
		}
		const char* arch = CurrentArch();
		for (int32 i = 0; i < kRepoCount; i++) {
			if (strcmp(kRepos[i].arch, arch) != 0)
				continue;
			BMessage* msg = new BMessage(kMsgToggleRepo);
			msg->AddInt32("index", i);
			RepoMenuItem* item = new RepoMenuItem(HostFromURL(kRepos[i].url).String(),
				kRepos[i].url, msg);
			item->SetMarked(_IsRepoOn(i));
			fRepoMenu->AddItem(item);
			item->SetTarget(this);
		}
	}

	void _HandleRemoveRepo(BMessage* message)
	{
		BString url;
		if (message->FindString("url", &url) != B_OK)
			return;

		for (int32 i = 0; i < fCustomRepos.CountItems(); i++) {
			if (*fCustomRepos.ItemAt(i) == url) {
				// RemoveItemAt detaches without deleting regardless of the
				// list's own Owning flag -- unlike RemoveItems(..., true)
				// used elsewhere in this file, it always leaves freeing
				// the item to the caller.
				delete fCustomRepos.RemoveItemAt(i);
				break;
			}
		}
		SaveCustomRepos(fCustomRepos, fRepoChoices);
		_RebuildRemoveRepoMenu();
		_Refresh();
	}

	// Lists only fCustomRepos -- a built-in repo (kRepos) never appears
	// here at all, so there's no way to remove one from this menu, by
	// design (see IsBuiltinRepoURL).
	void _RebuildRemoveRepoMenu()
	{
		fRemoveRepoMenu->RemoveItems(0, fRemoveRepoMenu->CountItems(), true);

		if (fCustomRepos.CountItems() == 0) {
			BMenuItem* placeholder = new BMenuItem(T(kMenuRemoveRepoEmpty), NULL);
			placeholder->SetEnabled(false);
			fRemoveRepoMenu->AddItem(placeholder);
			return;
		}

		for (int32 i = 0; i < fCustomRepos.CountItems(); i++) {
			const BString& url = *fCustomRepos.ItemAt(i);
			BMessage* msg = new BMessage(kMsgRemoveRepo);
			msg->AddString("url", url);
			BMenuItem* item = new RepoMenuItem(url.String(), url.String(), msg);
			fRemoveRepoMenu->AddItem(item);
			item->SetTarget(this);
		}
	}

	void _HandleRefreshDone(BMessage* message)
	{
		bool success = false;
		message->FindBool("success", &success);
		if (!success) {
			BString problem;
			if (message->FindString("problem", &problem) == B_OK
					&& problem.Length() > 0)
				fStatus->SetText(TF(kCouldNotReachBecause, problem.String()).String());
			else
				fStatus->SetText(T(kCouldNotReach));
			return;
		}

		// fListView only ever holds pointers borrowed from fAllPackages (see
		// _RebuildVisibleList) -- clear it with RemoveItem(int32), which
		// does not delete, never MakeEmpty(), which does.
		for (int32 i = fListView->CountItems() - 1; i >= 0; i--)
			fListView->RemoveItem(i);
		// Old PackageItems are about to be deleted -- drop every view that
		// might still be pointing at one of them first.
		fDescriptionView->SetText("");
		fDescribedItem = NULL;
		_UpdateDetailPanel(NULL);
		fAllPackages.MakeEmpty();

		BString name, repo, repoUrl, shortDesc, fullDesc, homepage;
		for (int32 i = 0; message->FindString("package", i, &name) == B_OK; i++) {
			message->FindString("repo", i, &repo);
			message->FindString("repourl", i, &repoUrl);
			message->FindString("shortdesc", i, &shortDesc);
			message->FindString("fulldesc", i, &fullDesc);
			homepage = "";
			message->FindString("homepage", i, &homepage);
			PackageItem* item = new PackageItem(name, repo, repoUrl,
				IsPackageInstalled(name), shortDesc, fullDesc);
			item->SetHomepage(homepage);
			fAllPackages.AddItem(item);
		}

		fBundles.clear();
		BMessage bundleMessage;
		for (int32 i = 0; message->FindMessage("bundle", i, &bundleMessage) == B_OK;
				i++) {
			Bundle bundle;
			bundleMessage.FindString("title", &bundle.title);
			bundleMessage.FindString("about", &bundle.about);
			BString value;
			for (int32 j = 0; bundleMessage.FindString("package", j, &value) == B_OK; j++)
				bundle.packages.Add(value);
			for (int32 j = 0; bundleMessage.FindString("repo", j, &value) == B_OK; j++)
				bundle.repos.Add(value);
			fBundles.push_back(bundle);
		}
		_RebuildBundlesMenu();

		_RebuildRepoFilterMenu();
		_RebuildVisibleList();
		_QueueIconFetches();
		_StartStatusScan(true);
	}

	void _RebuildBundlesMenu()
	{
		fBundlesMenu->RemoveItems(0, fBundlesMenu->CountItems(), true);
		if (fBundles.empty()) {
			BMenuItem* placeholder = new BMenuItem(T(kMenuBundlesEmpty), NULL);
			placeholder->SetEnabled(false);
			fBundlesMenu->AddItem(placeholder);
			return;
		}
		for (size_t i = 0; i < fBundles.size(); i++) {
			BString label(fBundles[i].title);
			label << " (" << fBundles[i].packages.CountStrings() << ")";
			BMessage* msg = new BMessage(kMsgBundle);
			msg->AddInt32("index", (int32)i);
			BMenuItem* item = new BMenuItem(label.String(), msg);
			fBundlesMenu->AddItem(item);
			item->SetTarget(this);
		}
	}

	bool _IsInstalled(const BString& name) const
	{
		PackageItem* item = _FindPackage(name);
		return item != NULL ? item->Installed() : IsPackageInstalled(name);
	}

	void _SplitInstalled(const Bundle& bundle, BStringList* toInstall,
		BStringList* installed) const
	{
		for (int32 i = 0; i < bundle.packages.CountStrings(); i++) {
			const BString& name = bundle.packages.StringAt(i);
			if (_IsInstalled(name))
				installed->Add(name);
			else
				toInstall->Add(name);
		}
	}

	// Shows what the bundle holds and asks before installing what is
	// missing (asynchronously: the answer comes back as kMsgBundleConfirm).
	void _HandleBundle(BMessage* message)
	{
		int32 index = -1;
		message->FindInt32("index", &index);
		if (index < 0 || index >= (int32)fBundles.size())
			return;
		const Bundle& bundle = fBundles[index];
		BStringList toInstall, installed;
		_SplitInstalled(bundle, &toInstall, &installed);

		BString text(bundle.title);
		if (bundle.about.Length() > 0)
			text << "\n" << bundle.about;
		if (toInstall.CountStrings() > 0) {
			text << "\n\n" << TFInt(kBundleToInstall, toInstall.CountStrings())
				<< "\n" << toInstall.Join(", ");
		}
		if (installed.CountStrings() > 0) {
			text << "\n\n" << TFInt(kBundleAlreadyInstalled, installed.CountStrings())
				<< "\n" << installed.Join(", ");
		}

		BAlert* alert;
		if (toInstall.CountStrings() == 0) {
			text << "\n\n" << T(kBundleAllInstalled);
			alert = new BAlert(T(kWindowTitle), text.String(), T(kOKButton));
			alert->Go(NULL);
			return;
		}
		if (fOperationInProgress)
			return;
		alert = new BAlert(T(kWindowTitle), text.String(), T(kCancelButton),
			T(kBundleInstallButton));
		alert->SetShortcut(0, B_ESCAPE);
		BMessage* reply = new BMessage(kMsgBundleConfirm);
		reply->AddInt32("index", index);
		alert->Go(new BInvoker(reply, this));
	}

	// Asks StatusThreadFunc for the installed and newest versions of every
	// listed package. With `refresh` (after loading the list, or Check for
	// Updates) it runs `pkgman refresh` first; no other pkgman may run
	// meanwhile, so the buttons are off until it reports back.
	void _StartStatusScan(bool refresh)
	{
		StatusJob* job = new StatusJob;
		job->target = BMessenger(this);
		job->refresh = refresh;
		for (int32 i = 0; i < fAllPackages.CountItems(); i++)
			job->names.Add(fAllPackages.ItemAt(i)->PackageName());

		if (refresh) {
			fOperationInProgress = true;
			PackageItem::sButtonsEnabled = false;
			fUpdateAllButton->SetEnabled(false);
			fListView->Invalidate();
			fStatus->SetText(T(kCheckingUpdates));
		}

		thread_id t = spawn_thread(StatusThreadFunc, "appmarket-status",
			B_NORMAL_PRIORITY, job);
		if (t >= 0)
			resume_thread(t);
		else {
			delete job;
			if (refresh)
				_EndOperation();
		}
	}

	void _ShowSignatureState(BMessage* message)
	{
		int32 state = kSignatureNone;
		if (message->FindInt32("signature", &state) != B_OK)
			return;
		if (state == kSignatureNone) {
			fSignatureView->SetText("");
			fSignatureView->SetDetail(NULL);
			return;
		}
		bool verified = state == kSignatureVerified;
		bool noOpenssl = false, backupKey = false;
		message->FindBool("signoopenssl", &noOpenssl);
		message->FindBool("sigbackup", &backupKey);
		fSignatureView->SetText(T(verified
			? (backupKey ? kSigVerifiedBackup : kSigVerified)
			: (noOpenssl ? kSigNoOpenssl : kSigFailed)));
		fSignatureView->SetHighColor(verified
			? ui_color(B_PANEL_TEXT_COLOR) : MakeColor(198, 40, 40));
		BString detail;
		if (!verified) {
			BString repo, reason;
			message->FindString("sigrepo", &repo);
			message->FindString("sigreason", &reason);
			detail << repo;
			if (repo.Length() > 0 && reason.Length() > 0)
				detail << "\n";
			detail << reason;
		}
		fSignatureView->SetDetail(detail.Length() > 0 ? detail.String() : NULL);
		fSignatureView->Invalidate();
	}

	// A repository's signed notice (FetchRepoNotices), once: remembered as
	// shown before the alert goes up.
	void _ShowRepoNotices(BMessage* message)
	{
		BString text, id, repo;
		for (int32 i = 0; message->FindString("notice", i, &text) == B_OK; i++) {
			if (message->FindString("noticeid", i, &id) != B_OK || NoticeSeen(id))
				continue;
			message->FindString("noticerepo", i, &repo);
			RememberNotice(id);
			BString body(TF(kRepoNotice, repo.String()));
			body << "\n\n" << text;
			BAlert* alert = new BAlert(T(kWindowTitle), body.String(), T(kOKButton),
				NULL, NULL, B_WIDTH_AS_USUAL, B_INFO_ALERT);
			alert->SetShortcut(0, B_ESCAPE);
			alert->Go(NULL);
		}
	}

	void _HandleStatusDone(BMessage* message)
	{
		bool refreshed = false, roster = false;
		message->FindBool("refreshed", &refreshed);
		message->FindBool("roster", &roster);
		_ShowSignatureState(message);
		_ShowRepoNotices(message);

		std::map<BString, int32> reported;
		BString name;
		for (int32 i = 0; message->FindString("name", i, &name) == B_OK; i++)
			reported[name] = i;

		std::map<BString, int32> reverts;
		for (int32 i = 0; message->FindString("rname", i, &name) == B_OK; i++)
			reverts[name] = i;

		fUpdateCount = 0;
		for (int32 i = 0; i < fAllPackages.CountItems(); i++) {
			PackageItem* item = fAllPackages.ItemAt(i);
			std::map<BString, int32>::const_iterator revert
				= reverts.find(item->PackageName());
			if (revert != reverts.end()) {
				BString path, version, from;
				bool home = false;
				message->FindString("rpath", revert->second, &path);
				message->FindString("rversion", revert->second, &version);
				message->FindString("rfrom", revert->second, &from);
				message->FindBool("rhome", revert->second, &home);
				item->SetRevert(path, version, from, home);
			} else
				item->SetRevert(BString(), BString(), BString(), false);
			std::map<BString, int32>::const_iterator found
				= reported.find(item->PackageName());
			if (found != reported.end()) {
				BString installed, latest;
				message->FindString("installed", found->second, &installed);
				message->FindString("latest", found->second, &latest);
				item->SetInstalled(true);
				item->SetVersions(installed, latest);
			} else {
				if (roster)
					item->SetInstalled(false);
				item->SetVersions(BString(), BString());
			}
			if (item->HasUpdate())
				fUpdateCount++;
		}

		fShowMenu->ItemAt(kShowUpdatablePackages)->SetLabel(
			TFInt(kShowUpdates, fUpdateCount).String());
		fUpdateAllButton->SetLabel(TFInt(kUpdateAll, fUpdateCount).String());

		if (refreshed)
			_EndOperation();
		else {
			fUpdateAllButton->SetEnabled(fUpdateCount > 0 && !fOperationInProgress);
			_UpdateRevertButton();
		}
		// After a job the status line keeps saying how it went.
		BString status(fStatus->Text());
		_RebuildVisibleList(true);
		if (!refreshed)
			fStatus->SetText(status.String());

		// The selected row's version lines in the description panel (after a
		// job it keeps the job's log instead).
		if (refreshed && fListView->CurrentSelection() >= 0) {
			fDescribedItem = NULL;
			PostMessage(kMsgSelectionChanged);
		}
	}

	void _EndOperation()
	{
		fOperationInProgress = false;
		PackageItem::sButtonsEnabled = true;
		fUpdateAllButton->SetEnabled(fUpdateCount > 0);
		fListView->Invalidate();
		_UpdateRevertButton();
	}

	// "Revert to <version>" for the selected package, when the system kept
	// an older one.
	void _UpdateRevertButton()
	{
		PackageItem* item
			= (PackageItem*)fListView->ItemAt(fListView->CurrentSelection());
		bool available = item != NULL && item->RevertPath().Length() > 0;
		fRevertButton->SetLabel(available
			? TF(kRevert, item->RevertVersion().String()).String() : T(kRevertButton));
		fRevertButton->SetEnabled(available && !fOperationInProgress);
	}

	// Repopulates the filter dropdown from whichever repos actually showed
	// up in this refresh (not from kRepos -- a repo that matched the
	// architecture but came back empty shouldn't offer an empty filter).
	void _RebuildRepoFilterMenu()
	{
		BMenuItem* marked = fFilterMenu->FindMarked();
		BString previousSelection = marked != NULL ? marked->Label() : "";

		// RemoveItems(..., true) rather than RemoveItem()+delete in a loop:
		// BMenuField wraps fFilterMenu in its own internal menu bar, which
		// tracks the currently-displayed item to draw the field's closed-
		// state label. Deleting items by hand, one RemoveItem() at a time,
		// left that tracking holding a dangling pointer once the marked
		// item was gone, corrupting the heap in a way that only actually
		// crashed later and elsewhere (confirmed via a live crash: Haiku's
		// own debug_server caught a "bogus pointer (double free?)" inside
		// BList::_ResizeArray during a completely unrelated BListView
		// redraw). RemoveItems() is BMenu's own blessed bulk-removal path
		// and updates whatever BMenuField/the internal menu bar needs
		// updated as part of the same call, instead of leaving that for us
		// to get wrong by hand.
		fFilterMenu->RemoveItems(0, fFilterMenu->CountItems(), true);

		BMenuItem* allItem = new BMenuItem(T(kFilterAllRepos),
			new BMessage(kMsgFilterChanged));
		fFilterMenu->AddItem(allItem);
		allItem->SetTarget(this);

		PtrList<BString, true> seen(8);
		for (int32 i = 0; i < fAllPackages.CountItems(); i++) {
			const BString& repo = fAllPackages.ItemAt(i)->Repo();
			bool found = false;
			for (int32 j = 0; j < seen.CountItems(); j++) {
				if (*seen.ItemAt(j) == repo) {
					found = true;
					break;
				}
			}
			if (!found) {
				seen.AddItem(new BString(repo));
				BMenuItem* item = new RepoMenuItem(repo.String(),
					fAllPackages.ItemAt(i)->RepoUrl().String(),
					new BMessage(kMsgFilterChanged));
				fFilterMenu->AddItem(item);
				item->SetTarget(this);
				if (repo == previousSelection)
					item->SetMarked(true);
			}
		}

		if (fFilterMenu->FindMarked() == NULL)
			allItem->SetMarked(true);
	}

	// Rebuilds fListView's visible contents from fAllPackages according to
	// the current filter + search + sort selection. Never deletes a
	// PackageItem -- fAllPackages owns all of them regardless of which ones
	// are visible. Capped at kMaxVisiblePackages: a repo filter or search
	// can still leave hundreds of matches, and there's no reason to hand
	// BListView all of them at once when only the first couple of screens'
	// worth could ever be seen without scrolling past what the search was
	// narrowing down in the first place.
	//
	// keepScroll: the same rows again with new states (after a job, or the
	// installed-package scan) -- the list stays where it was scrolled to,
	// instead of going back to the top as emptying and refilling the
	// BListView does. A new filter, search or sort starts from the top.
	void _RebuildVisibleList(bool keepScroll = false)
	{
		float scrollTop = fListView->Bounds().top;
		BMenuItem* marked = fFilterMenu->FindMarked();
		BString filterRepo = marked != NULL ? marked->Label() : "";
		bool showAll = marked == NULL || filterRepo == T(kFilterAllRepos);

		BString search(fSearchField->Text());
		search.Trim();
		bool hasSearch = search.Length() > 0;
		int32 show = fShowMenu->FindMarkedIndex();

		if (fSortMode == kSortByRepoName)
			fAllPackages.SortItems(_CompareByRepo);
		else
			fAllPackages.SortItems(_CompareByPackage);

		PackageItem* selected
			= (PackageItem*)fListView->ItemAt(fListView->CurrentSelection());
		for (int32 i = fListView->CountItems() - 1; i >= 0; i--)
			fListView->RemoveItem(i);

		int32 matched = 0;
		int32 shown = 0;
		for (int32 i = 0; i < fAllPackages.CountItems(); i++) {
			PackageItem* item = fAllPackages.ItemAt(i);
			if (!showAll && item->Repo() != filterRepo)
				continue;
			if (show == kShowInstalledPackages && !item->Installed())
				continue;
			if (show == kShowUpdatablePackages && !item->HasUpdate())
				continue;
			if (hasSearch && item->PackageName().IFindFirst(search) < 0
					&& item->ShortDescription().IFindFirst(search) < 0)
				continue;

			matched++;
			if (shown < kMaxVisiblePackages) {
				fListView->AddItem(item);
				shown++;
			}
		}
		if (selected != NULL && fListView->HasItem(selected))
			fListView->Select(fListView->IndexOf(selected));
		if (keepScroll && scrollTop > 0) {
			int32 count = fListView->CountItems();
			float bottom = count > 0 ? fListView->ItemFrame(count - 1).bottom : 0;
			float maxTop = bottom - fListView->Bounds().Height();
			if (scrollTop > maxTop)
				scrollTop = maxTop;
			if (scrollTop > 0)
				fListView->ScrollTo(0, scrollTop);
		}

		// A running job's own status line stays until it finishes.
		if (fOperationInProgress)
			return;
		BString status = shown < matched
			? TFInt2(kPackagesCountCapped, shown, matched)
			: TFInt(kPackagesCount, matched);
		if (fUpdateCount > 0)
			status << "  \xc2\xb7  " << TFInt(kUpdatesAvailable, fUpdateCount);
		else if (fAllPackages.CountItems() > 0)
			status << "  \xc2\xb7  " << T(kUpToDate);
		fStatus->SetText(status.String());
	}

	static int _CompareByPackage(const PackageItem* a, const PackageItem* b)
	{
		return a->PackageName().ICompare(b->PackageName());
	}

	static int _CompareByRepo(const PackageItem* a, const PackageItem* b)
	{
		int cmp = a->Repo().ICompare(b->Repo());
		return cmp != 0 ? cmp : a->PackageName().ICompare(b->PackageName());
	}

	// Changelogs and screenshots are kept by repository and package.
	static BString _ExtrasKey(const PackageItem* item)
	{
		BString key(item->RepoUrl());
		key << "\n" << item->PackageName();
		return key;
	}

	// The description panel for `item`: its text, versions and, for an
	// update, what the changelog says is new since the installed version
	// (fetched once per session; see ChangelogThreadFunc).
	void _DescribeItem(PackageItem* item)
	{
		fPanelShowsLog = false;
		_UpdateDetailPanel(item);
		if (item == NULL) {
			fDescriptionView->SetText("");
			return;
		}
		BString text(item->FullDescription().Length() > 0
			? item->FullDescription().String() : T(kNoDescription));
		if (item->Installed() && item->InstalledVersion().Length() > 0) {
			text << "\n\n"
				<< TF(kInstalledVersion, item->InstalledVersion().String());
			if (item->HasUpdate()) {
				text << "\n"
					<< TF(kAvailableVersion, item->LatestVersion().String());
			}
		}
		if (item->RevertPath().Length() > 0) {
			text << "\n"
				<< TF(kPreviousVersion, item->RevertVersion().String());
		}
		if (item->HasUpdate())
			text << _ChangelogText(item);
		fDescriptionView->SetText(text.String());
	}

	// "\n\nWhat's new:\n\n<version>\n<text>...\n\n(Checked...)" for an
	// update, when its signed changelog has entries newer than the installed
	// version, up to the one the update installs; empty otherwise (no
	// changelog, none the signed list vouches for, or still being fetched).
	BString _ChangelogText(PackageItem* item)
	{
		BString key = _ExtrasKey(item);
		std::map<BString, BString>::const_iterator found = fChangelogs.find(key);
		if (found == fChangelogs.end()) {
			if (fChangelogPending.find(key) == fChangelogPending.end()) {
				ExtraJob* job = new ExtraJob;
				job->target = BMessenger(this);
				job->name = item->PackageName();
				job->repoUrl = item->RepoUrl();
				job->key = key;
				thread_id t = spawn_thread(ChangelogThreadFunc, "appmarket-changelog",
					B_LOW_PRIORITY, job);
				if (t >= 0) {
					fChangelogPending.insert(key);
					resume_thread(t);
				} else
					delete job;
			}
			return BString();
		}
		std::vector<safeops::ChangelogEntry> entries, newer;
		safeops::ParseChangelog(found->second.String(), &entries);
		safeops::ChangelogSince(entries, item->InstalledVersion().String(),
			item->LatestVersion().String(), ComparePackageVersions, &newer);
		if (newer.empty())
			return BString();
		BString text("\n\n");
		text << T(kChangelogTitle);
		for (size_t i = 0; i < newer.size(); i++) {
			text << "\n\n" << newer[i].version.c_str();
			if (!newer[i].text.empty())
				text << "\n" << newer[i].text.c_str();
		}
		// ChangelogThreadFunc hands over only a changelog the signed list
		// names with its sha256
		text << "\n\n" << T(kChangelogSigned);
		return text;
	}

	// The detail panel: icon, homepage, sizes, screenshot (fetched lazily,
	// once per session; see ScreenshotThreadFunc).
	void _UpdateDetailPanel(PackageItem* item)
	{
		if (item == NULL) {
			fIconView->SetIcon(NULL);
			fHomepageView->SetURL(BString());
			fInstalledSizeView->SetText("");
			fDownloadSizeView->SetText("");
			fScreenshotView->SetScreenshot(NULL, BString());
			return;
		}
		fIconView->SetIcon(item->Icon() != NULL ? item->Icon() : GenericPackageIcon());

		BString installedPath;
		bool home = false;
		bool installed = item->Installed()
			&& FindInstalledPackageFile(item->PackageName(), &installedPath, &home);
		// Without the repo caches' info (R1 Beta 4), the installed file's.
		if (item->Homepage().Length() == 0 && installed) {
			BPackageInfo info;
			if (info.ReadFromPackageFile(installedPath.String()) == B_OK
					&& !info.URLList().IsEmpty())
				item->SetHomepage(info.URLList().StringAt(0));
		}
		fHomepageView->SetURL(item->Homepage());

		off_t size = 0;
		BEntry file(installedPath.String());
		if (installed && file.GetSize(&size) == B_OK)
			fInstalledSizeView->SetText(TF(kInstalledSize, FormatSize(size).String()));
		else
			fInstalledSizeView->SetText("");
		if (item->DownloadSize() > 0) {
			fDownloadSizeView->SetText(
				TF(kDownloadSize, FormatSize(item->DownloadSize()).String()));
		} else
			fDownloadSizeView->SetText("");

		BString key = _ExtrasKey(item);
		std::map<BString, BBitmap*>::const_iterator shot = fScreenshots.find(key);
		if (shot != fScreenshots.end()) {
			fScreenshotView->SetScreenshot(shot->second, fScreenshotPaths[key]);
			return;
		}
		fScreenshotView->SetScreenshot(NULL, BString());
		if (fScreenshotPending.find(key) != fScreenshotPending.end())
			return;
		ExtraJob* job = new ExtraJob;
		job->target = BMessenger(this);
		job->name = item->PackageName();
		job->repoUrl = item->RepoUrl();
		job->key = key;
		job->path = ScreenshotCachePath(item->RepoUrl(), item->PackageName());
		thread_id t = spawn_thread(ScreenshotThreadFunc, "appmarket-screenshot",
			B_LOW_PRIORITY, job);
		if (t >= 0) {
			fScreenshotPending.insert(key);
			resume_thread(t);
		} else
			delete job;
	}

	PackageItem* _FindPackage(const BString& name) const
	{
		for (int32 i = 0; i < fAllPackages.CountItems(); i++) {
			if (fAllPackages.ItemAt(i)->PackageName() == name)
				return fAllPackages.ItemAt(i);
		}
		return NULL;
	}

	// One pkgman transaction for `names`; `label` names it in the status
	// line (a package name, or "3 packages").
	// `home`: an uninstall of a package in ~/config/packages (pkgman -H).
	void _StartJob(JobKind kind, const BStringList& names, const BString& label,
		const BStringList* addRepos = NULL, const RevertTarget* revert = NULL,
		bool home = false)
	{
		fOperationInProgress = true;
		PackageItem::sButtonsEnabled = false;
		fUpdateAllButton->SetEnabled(false);
		fRevertButton->SetEnabled(false);
		for (int32 i = 0; i < names.CountStrings(); i++) {
			PackageItem* item = _FindPackage(names.StringAt(i));
			if (item != NULL)
				item->SetBusy(true, kind);
		}
		fListView->Invalidate();

		fJobLabel = label;
		StringKey key = kind == kJobInstall ? kInstalling
			: (kind == kJobUninstall ? kRemoving
				: (kind == kJobUpdate ? kUpdating : kReverting));
		fStatus->SetText(TF(key, label.String()).String());
		// Commandeered as this run's live log (see kMsgInstallLog) until
		// the user selects something else.
		fDescriptionView->SetText("");
		fPanelShowsLog = true;

		InstallJob* job = new InstallJob;
		job->target = BMessenger(this);
		job->kind = kind;
		job->names = names;
		job->home = kind == kJobUninstall && home;
		for (int32 i = 0; i < names.CountStrings(); i++) {
			PackageItem* item = _FindPackage(names.StringAt(i));
			if (kind == kJobRevert && revert != NULL) {
				job->versions.Add(revert->version);
				job->revertPath = revert->path;
				job->home = revert->home;
			} else if (kind == kJobRevert && item != NULL) {
				job->versions.Add(item->RevertVersion());
				job->revertPath = item->RevertPath();
				job->home = item->RevertHome();
			} else
				job->versions.Add(item != NULL ? item->LatestVersion() : BString());
			job->repoUrls.Add(item != NULL ? item->RepoUrl() : BString());
		}
		if (addRepos != NULL)
			job->addRepos = *addRepos;
		thread_id t = spawn_thread(InstallThreadFunc, "appmarket-install",
			B_NORMAL_PRIORITY, job);
		if (t >= 0) {
			resume_thread(t);
		} else {
			delete job;
			for (int32 i = 0; i < names.CountStrings(); i++) {
				PackageItem* item = _FindPackage(names.StringAt(i));
				if (item != NULL)
					item->SetBusy(false, kind);
			}
			_EndOperation();
		}
	}

	void _HandleOpDone(BMessage* message)
	{
		int32 kind = kJobInstall;
		bool success = false;
		message->FindInt32("kind", &kind);
		message->FindBool("success", &success);

		// Looked up in fAllPackages, not fListView: a package might have been
		// filtered out of the visible list by the time its job finishes, but
		// its busy/installed state still has to be cleared.
		BString name;
		for (int32 i = 0; message->FindString("name", i, &name) == B_OK; i++) {
			PackageItem* item = _FindPackage(name);
			if (item == NULL)
				continue;
			if (success && (kind == kJobInstall || kind == kJobUninstall))
				item->SetInstalled(kind == kJobInstall);
			item->SetBusy(false, (JobKind)kind);
		}
		_EndOperation();

		StringKey key = !success ? kFailed : (kind == kJobInstall ? kInstalledDone
			: (kind == kJobUninstall ? kRemovedDone
				: (kind == kJobUpdate ? kUpdatedDone : kRevertedDone)));
		BString refusal;
		message->FindString("refusal", &refusal);
		bool unchanged = false;
		message->FindBool("unchanged", &unchanged);
		if (refusal.Length() > 0 || unchanged)
			key = kStopped;
		BString statusText;
		if (message->FindString("status", &statusText) == B_OK)
			fStatus->SetText(statusText.String());
		else
			fStatus->SetText(TF(key, fJobLabel.String()).String());

		int32 signature = kSignatureNone;
		if (message->FindInt32("signature", &signature) == B_OK
				&& signature != kSignatureNone) {
			BMessage state(*message);
			if (signature == kSignatureFailed)
				state.AddString("sigreason", refusal);
			_ShowSignatureState(&state);
		}

		// Refused before pkgman changed anything: say why.
		if (refusal.Length() > 0) {
			BAlert* alert = new BAlert(T(kWindowTitle), refusal.String(),
				T(kOKButton), NULL, NULL, B_WIDTH_AS_USUAL, B_STOP_ALERT);
			alert->Go(NULL);
		} else {
			// Packages left alone because they are already current.
			BString notice;
			if (message->FindString("notice", &notice) == B_OK
					&& notice.Length() > 0) {
				BAlert* alert = new BAlert(T(kWindowTitle), notice.String(),
					T(kOKButton), NULL, NULL, B_WIDTH_AS_USUAL, B_INFO_ALERT);
				alert->Go(NULL);
			}
		}

		// Installed versions changed: re-read them (no pkgman refresh).
		_StartStatusScan(false);
	}

	// Fills fIconQueue with every package just listed and starts fetching
	// (see _PumpIconQueue) -- called once per refresh, not per selection:
	// the whole list's icons load in the background regardless of what's
	// selected, capped at kMaxConcurrentIconFetches real .hpkg downloads
	// at a time. fIconGeneration is bumped so any job still in flight from
	// a previous refresh (its target PackageItems already deleted) is
	// recognized as stale and discarded instead of applied.
	void _QueueIconFetches()
	{
		fIconGeneration++;
		fIconQueue.MakeEmpty();
		for (int32 i = 0; i < fAllPackages.CountItems(); i++)
			fIconQueue.AddItem(fAllPackages.ItemAt(i));
		_PumpIconQueue();
	}

	void _PumpIconQueue()
	{
		while (fActiveIconFetches < kMaxConcurrentIconFetches
				&& fIconQueue.CountItems() > 0) {
			PackageItem* item = fIconQueue.RemoveItemAt(0);

			IconJob* job = new IconJob;
			job->target = BMessenger(this);
			job->name = item->PackageName();
			job->repoUrl = item->RepoUrl();
			job->generation = fIconGeneration;
			thread_id t = spawn_thread(IconThreadFunc, "appmarket-icon",
				B_LOW_PRIORITY, job);
			if (t >= 0) {
				fActiveIconFetches++;
				resume_thread(t);
			} else {
				delete job;
			}
		}
	}

	void _HandleIconDone(BMessage* message)
	{
		BString name, repoUrl;
		int32 generation = -1;
		message->FindString("name", &name);
		message->FindString("repourl", &repoUrl);
		message->FindInt32("generation", &generation);

		BBitmap* icon = NULL;
		message->FindPointer("icon", (void**)&icon);
		int64 size = -1;
		message->FindInt64("size", &size);

		// A refresh happened while this fetch was still in flight -- the
		// PackageItem it was for is already gone, so just free the icon
		// and skip matching it to anything.
		if (generation != fIconGeneration) {
			delete icon;
		} else {
			PackageItem* target = NULL;
			for (int32 i = 0; i < fAllPackages.CountItems(); i++) {
				PackageItem* candidate = fAllPackages.ItemAt(i);
				if (candidate->PackageName() == name
						&& candidate->RepoUrl() == repoUrl) {
					target = candidate;
					break;
				}
			}
			if (target != NULL) {
				if (size > 0)
					target->SetDownloadSize(size);
				if (icon != NULL) {
					target->SetIcon(icon);
					int32 visibleIndex = fListView->IndexOf(target);
					if (visibleIndex >= 0)
						fListView->InvalidateItem(visibleIndex);
				}
				if (target == fDescribedItem)
					_UpdateDetailPanel(target);
			} else {
				delete icon;
			}
		}

		fActiveIconFetches--;
		_PumpIconQueue();
	}

	BListView* fListView;
	BPopUpMenu* fFilterMenu;
	BMenuField* fFilterField;
	BPopUpMenu* fSortMenu;
	BMenuField* fSortField;
	BPopUpMenu* fShowMenu;
	BMenuField* fShowField;
	BButton* fUpdateAllButton;
	BButton* fRevertButton;
	BTextControl* fSearchField;
	BMenuBar* fMenuBar;
	BMenu* fRemoveRepoMenu;
	BMenu* fRepoMenu;
	// Where _RebuildRepoToggles' items start in fRepoMenu.
	int32 fRepoToggleStart;
	BMenu* fBundlesMenu;
	BTextView* fDescriptionView;
	StatusTextView* fStatus;
	StatusTextView* fSignatureView;

	PtrList<PackageItem, true> fAllPackages;
	SortMode fSortMode;

	// True while some row's install/uninstall job is running -- see
	// _StartJob/_HandleOpDone and PackageItem::sButtonsEnabled.
	bool fOperationInProgress;
	BString fJobLabel;
	// Installed packages with a newer version in a repo.
	int32 fUpdateCount;
	// Whose text the description panel shows (see kMsgSelectionChanged).
	PackageItem* fDescribedItem;
	// Whether it shows a job's log instead (see _StartJob).
	bool fPanelShowsLog;

	IconView* fIconView;
	LinkView* fHomepageView;
	BStringView* fInstalledSizeView;
	BStringView* fDownloadSizeView;
	ScreenshotView* fScreenshotView;

	// The session's changelogs (empty: none) and screenshots (NULL: none),
	// by _ExtrasKey, and those being fetched.
	std::map<BString, BString> fChangelogs;
	std::set<BString> fChangelogPending;
	std::map<BString, BBitmap*> fScreenshots;
	std::map<BString, BString> fScreenshotPaths;
	std::set<BString> fScreenshotPending;

	BMessenger fHistoryWindow;
	BMessenger fDoctorWindow;
	BMessenger fDiskWindow;
	// The package the Disk usage window asked to uninstall, while that job
	// runs: the window hears when it is done.
	BString fDiskUninstall;

	// The bundles that apply here, as resolved by LoadBundles.
	std::vector<Bundle> fBundles;

	// Repos the user has added at runtime (see AddRepoWindow), persisted
	// via SaveCustomRepos/LoadCustomRepos -- kRepos itself never changes.
	PtrList<BString, true> fCustomRepos;
	// The user's on/off choices for built-in repos (see _IsRepoOn), and
	// those just turned off, for the next refresh to drop from pkgman.
	RepoChoiceMap fRepoChoices;
	BStringList fDropUrls;

	// Background icon prefetch (see _QueueIconFetches/_PumpIconQueue).
	// fIconQueue holds borrowed pointers only -- fAllPackages above is
	// what owns every PackageItem.
	PtrList<PackageItem, false> fIconQueue;
	int32 fActiveIconFetches;
	int32 fIconGeneration;
};

class AppMarketApp : public BApplication {
public:
	AppMarketApp() : BApplication("application/x-vnd.RENKU-AppMarket") {}

	void ReadyToRun()
	{
		AppMarketWindow* window = new AppMarketWindow();
		window->Show();
	}
};

// On x86_gcc2 some command-line tools exist only for the x86 secondary
// architecture (curl comes as curl_x86, in bin/x86), and an app started
// from Tracker or Deskbar has no bin/x86 in its PATH. Append those
// directories, after the primary ones, so the curl calls here find it.
static void
AddSecondaryArchBinsToPath()
{
	static const char* const kDirs[] = {
		"/boot/home/config/non-packaged/bin/x86",
		"/boot/home/config/bin/x86",
		"/boot/system/non-packaged/bin/x86",
		"/boot/system/bin/x86",
	};
	const char* current = getenv("PATH");
	BString path(current != NULL ? current : "/bin");
	BString padded(":");
	padded << path << ":";
	for (size_t i = 0; i < sizeof(kDirs) / sizeof(kDirs[0]); i++) {
		BString entry(":");
		entry << kDirs[i] << ":";
		if (padded.FindFirst(entry) >= 0)
			continue;
		BEntry dir(kDirs[i]);
		if (!dir.IsDirectory())
			continue;
		path << ":" << kDirs[i];
		padded << kDirs[i] << ":";
	}
	setenv("PATH", path.String(), 1);
}

int
main()
{
	AddSecondaryArchBinsToPath();
	AppMarketApp app;
	app.Run();
	return 0;
}
