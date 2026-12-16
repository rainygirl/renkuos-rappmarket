// Host-side test of Bundles.h against this checkout's bundles.txt, with
// made-up package lists: what each architecture's RENKU Apps repository
// lists, what is installed and what the other configured repositories
// (HaikuPorts) have.
//
//   bundles_test <bundles.txt>
#include "../Bundles.h"

#include <cstdio>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

using namespace bundles;

static int sFailures = 0;

static void
Check(bool condition, const char* what)
{
	printf("%s  %s\n", condition ? "ok  " : "FAIL", what);
	if (!condition)
		sFailures++;
}

static const char* kLanguages[6] = {"en", "ko", "ja", "it", "fr", "es"};

static Names
Words(const char* text)
{
	Names names;
	SplitWords(text, &names);
	return names;
}

class FakeSources : public Sources {
public:
	std::map<std::string, Names> lists;
	std::set<std::string> installed;
	std::set<std::string> elsewhere;
	std::vector<std::string> asked;

	virtual const Names& List(const std::string& family)
	{
		return lists[family];
	}

	virtual bool IsInstalled(const std::string& name)
	{
		asked.push_back(name);
		return installed.count(name) > 0;
	}

	virtual bool IsInAnyRepository(const std::string& name)
	{
		asked.push_back(name);
		return elsewhere.count(name) > 0;
	}

	void SetList(const std::string& family, const char* names)
	{
		lists[family] = Words(names);
	}

	void SetInstalled(const char* names)
	{
		Names words = Words(names);
		installed = std::set<std::string>(words.begin(), words.end());
	}

	void SetElsewhere(const char* names)
	{
		Names words = Words(names);
		elsewhere = std::set<std::string>(words.begin(), words.end());
	}
};

static const Def*
Find(const std::vector<Def>& defs, const char* id)
{
	for (size_t i = 0; i < defs.size(); i++) {
		if (defs[i].id == id)
			return &defs[i];
	}
	return NULL;
}

static std::string
Join(const Names& names)
{
	std::string text;
	for (size_t i = 0; i < names.size(); i++) {
		if (i > 0)
			text += " ";
		text += names[i];
	}
	return text;
}

static Names
ResolveNames(const Def& def, bool x86Gcc2, FakeSources* sources,
	Names* families = NULL)
{
	Names packages, ignored;
	Resolve(def, x86Gcc2, sources, &packages, families != NULL ? families : &ignored);
	printf("      -> %s\n", Join(packages).c_str());
	return packages;
}

// The RENKU Apps lists once curl, gzip, tar, wget and python3.14 are no
// longer in arm64's.
static const char* kArm64List
	= "rappmarket git github_cli lazygit fzf golang_bin rust_bin nodejs_bin hugo"
	  " caddy htop fastfetch koreanime koreanpack rchromium";
static const char* kX86Gcc2List
	= "rappmarket_x86 git_x86 fzf_x86 gohugo_x86 caddy_x86 htop htop_x86"
	  " koreanime koreanpack_x86";

static void
TestParse(const std::vector<Def>& defs)
{
	const Def* developers = Find(defs, "developers");
	const Def* korean = Find(defs, "korean");
	const Def* everything = Find(defs, "everything");
	Check(developers != NULL && korean != NULL && everything != NULL,
		"bundles.txt: korean, developers and everything");
	if (developers == NULL || korean == NULL || everything == NULL)
		return;
	Check(developers->title[0] == "Developers" && developers->title[1] == "개발자",
		"titles: English and title.ko");
	Check(!developers->about[5].empty(), "about.es");

	bool hugoLine = false, golangLine = false, oldHugo = false;
	for (size_t i = 0; i < developers->packages.size(); i++) {
		std::string line = Join(developers->packages[i]);
		if (line == "gohugo hugo")
			hugoLine = true;
		if (line == "golang_bin golang")
			golangLine = true;
		if (line == "hugo")
			oldHugo = true;
	}
	Check(hugoLine && !oldHugo, "developers: package gohugo hugo");
	Check(golangLine, "developers: package golang_bin golang");
	Check(Has(developers->renkuOnly, "gohugo") && Has(developers->renkuOnly, "hugo"),
		"developers: renku-only gohugo hugo");
	Check(everything->all && Has(everything->except, "rappmarket")
			&& Has(everything->except, "gma500"),
		"everything: all, except ...");

	std::vector<Def> more;
	Parse("package orphan\n"
		"bundle   x  \n"
		"  title   Some title  \n"
		"title.ko 제목\n"
		"titlex nope\n"
		"package a  b@webpositive\n"
		"renku-only a\n"
		"unknown-key whatever\n", kLanguages, 6, &more);
	Check(more.size() == 1 && more[0].id == "x", "a line before any bundle is ignored");
	if (more.size() == 1) {
		Check(more[0].title[0] == "Some title" && more[0].title[1] == "제목",
			"spaces trimmed; title.ko");
		Check(more[0].packages.size() == 1
				&& Join(more[0].packages[0]) == "a b@webpositive",
			"alternatives split on spaces");
		Check(Join(more[0].renkuOnly) == "a", "renku-only read");
	}
}

static void
TestArm64(const std::vector<Def>& defs)
{
	const Def& developers = *Find(defs, "developers");
	FakeSources sources;
	sources.SetList("", kArm64List);
	// The image ships curl, wget, gzip and tar; python3.14 comes from
	// another configured repository.
	sources.SetInstalled("haiku curl wget gzip tar");
	sources.SetElsewhere("python3.14 curl wget golang hugo");

	printf("arm64, developers:\n");
	Names packages = ResolveNames(developers, false, &sources);
	Check(Has(packages, "python3.14"),
		"arm64: python3.14 from another repository stays in the bundle");
	Check(Has(packages, "curl") && Has(packages, "wget"),
		"arm64: curl and wget, installed with the image, count");
	Check(Has(packages, "hugo") && !Has(packages, "gohugo"), "arm64: hugo is ours");
	Check(Has(packages, "golang_bin") && !Has(packages, "golang"),
		"arm64: golang_bin, ours, before golang");
	Check(packages.size() == developers.packages.size(),
		"arm64: one package per line, none dropped");

	// Not installed and nowhere: left out, as before.
	sources.SetInstalled("haiku");
	sources.SetElsewhere("curl");
	printf("arm64, developers, python3.14 and wget nowhere:\n");
	packages = ResolveNames(developers, false, &sources);
	Check(!Has(packages, "python3.14") && !Has(packages, "wget"),
		"arm64: what no repository has is left out");
	Check(Has(packages, "curl"), "arm64: curl from another repository");

	// Ours first, even with the name installed or elsewhere.
	sources.SetList("", "curl hugo");
	sources.SetInstalled("curl");
	sources.SetElsewhere("curl hugo");
	sources.asked.clear();
	printf("arm64, developers, curl still ours:\n");
	packages = ResolveNames(developers, false, &sources);
	Check(!Has(sources.asked, "curl") && !Has(sources.asked, "hugo"),
		"arm64: a name our repository lists is not looked for elsewhere");
}

static void
TestX86Gcc2(const std::vector<Def>& defs)
{
	const Def& developers = *Find(defs, "developers");
	FakeSources sources;
	sources.SetList("", kX86Gcc2List);
	sources.SetInstalled("haiku curl wget");
	// HaikuPorts: hugo_x86 there is the interactive fiction system.
	sources.SetElsewhere("hugo hugo_x86 curl curl_x86 wget wget_x86 python3.10_x86");

	printf("x86_gcc2, developers:\n");
	Names packages = ResolveNames(developers, true, &sources);
	Check(Has(packages, "gohugo_x86"), "x86_gcc2: gohugo resolves to gohugo_x86");
	Check(!Has(packages, "hugo_x86") && !Has(packages, "hugo"),
		"x86_gcc2: never HaikuPorts' hugo");
	Check(Has(packages, "curl") && !Has(packages, "curl_x86"),
		"x86_gcc2: the installed curl counts; curl_x86 is not added");
	Check(Has(packages, "git_x86") && !Has(packages, "git"), "x86_gcc2: git_x86 is ours");
	Check(!Has(packages, "python3.14_x86") && !Has(packages, "python3.14"),
		"x86_gcc2: python3.14 nowhere: left out");

	// Before gohugo_x86 is published: our list still names hugo_x86.
	sources.SetList("", "hugo_x86");
	printf("x86_gcc2, developers, our list with the old hugo_x86:\n");
	packages = ResolveNames(developers, true, &sources);
	Check(Has(packages, "hugo_x86"), "x86_gcc2: our own hugo_x86 while it is listed");

	// No Go Hugo of ours at all: HaikuPorts' hugo is not taken, nor an
	// installed one counted.
	sources.SetList("", "git_x86");
	sources.SetInstalled("hugo_x86 hugo");
	sources.asked.clear();
	printf("x86_gcc2, developers, no gohugo_x86 of ours:\n");
	packages = ResolveNames(developers, true, &sources);
	Check(!Has(packages, "hugo_x86") && !Has(packages, "hugo")
			&& !Has(packages, "gohugo_x86") && !Has(packages, "gohugo"),
		"x86_gcc2: renku-only: no hugo from elsewhere, installed or not");
	Check(!Has(sources.asked, "hugo_x86") && !Has(sources.asked, "gohugo_x86"),
		"x86_gcc2: renku-only names are not even looked for");

	// Our list: <name>_x86 before <name>.
	Check(Join(Candidates("gohugo", true)) == "gohugo_x86 gohugo"
			&& Join(Candidates("gohugo", false)) == "gohugo"
			&& Join(Candidates("git_x86", true)) == "git_x86",
		"candidates: _x86 first on x86_gcc2 only, never twice");

	// A line with a candidate installed and another elsewhere: installed wins.
	Def def;
	def.packages.push_back(Words("tool"));
	sources.SetList("", "");
	sources.SetInstalled("tool");
	sources.SetElsewhere("tool_x86");
	printf("x86_gcc2, tool installed, tool_x86 elsewhere:\n");
	packages = ResolveNames(def, true, &sources);
	Check(Join(packages) == "tool", "x86_gcc2: an installed name before a repository's");
}

static void
TestX86_64(const std::vector<Def>& defs)
{
	const Def& developers = *Find(defs, "developers");
	FakeSources sources;
	sources.SetList("", "git hugo python3.14 curl wget");
	printf("x86_64, developers:\n");
	Names packages = ResolveNames(developers, false, &sources);
	Check(Has(packages, "hugo") && !Has(packages, "gohugo"), "x86_64: hugo is ours");
	Check(Has(packages, "python3.14"), "x86_64: python3.14 ours");
}

static void
TestFamilies(const std::vector<Def>& defs)
{
	const Def& korean = *Find(defs, "korean");
	FakeSources sources;
	sources.SetList("", "koreanime koreanpack rchromium");
	sources.SetList("webpositive", "noto_sans_cjk_kr");
	Names families;
	printf("arm64, korean:\n");
	Names packages = ResolveNames(korean, false, &sources, &families);
	Check(Has(packages, "noto_sans_cjk_kr") && Join(families) == "webpositive",
		"@webpositive: from that repository, which the bundle registers");

	sources.SetList("webpositive", "");
	sources.SetElsewhere("noto_sans_cjk_kr");
	families.clear();
	printf("arm64, korean, no webpositive list:\n");
	packages = ResolveNames(korean, false, &sources, &families);
	Check(!Has(packages, "noto_sans_cjk_kr") && families.empty(),
		"@webpositive: never looked for elsewhere");
}

static void
TestAll(const std::vector<Def>& defs)
{
	const Def& everything = *Find(defs, "everything");
	FakeSources sources;
	sources.SetList("", "rappmarket_x86 rtiler rtiler_x86 rmemo gma500 gohugo_x86");
	sources.SetElsewhere("python3.14");
	printf("x86_gcc2, everything:\n");
	Names packages = ResolveNames(everything, true, &sources);
	Check(Join(packages) == "rtiler_x86 rmemo gohugo_x86",
		"everything: excepts, and the _x86 build of apps listed twice");
}

int
main(int argc, char** argv)
{
	if (argc != 2) {
		fprintf(stderr, "usage: %s <bundles.txt>\n", argv[0]);
		return 2;
	}
	std::ifstream file(argv[1]);
	std::stringstream text;
	text << file.rdbuf();
	std::vector<Def> defs;
	Parse(text.str(), kLanguages, 6, &defs);

	TestParse(defs);
	if (Find(defs, "developers") != NULL && Find(defs, "korean") != NULL
			&& Find(defs, "everything") != NULL) {
		TestArm64(defs);
		TestX86Gcc2(defs);
		TestX86_64(defs);
		TestFamilies(defs);
		TestAll(defs);
	}

	printf("%s\n", sFailures == 0 ? "bundles: all passed" : "bundles: FAILED");
	return sFailures == 0 ? 0 : 1;
}
