// bundles.txt (see the file for its format): read into Def, and each
// bundle resolved for one machine into the package names to install.
//
// A "package" line names alternatives; the first one the RENKU Apps
// repository (or the <arch>-<family> repository a name@family names) has
// is taken, on x86_gcc2 <name>_x86 before <name>. When the repository has
// none of them, the line's plain names (no @family, none of the bundle's
// "renku-only" names) are looked for elsewhere: one already installed
// satisfies the line; else the first any configured repository has is
// handed to pkgman like the others, through the same plan check. A line
// nothing satisfies is left out.
//
// Plain C++98 and std::string only, like SafeOps.h: it builds with gcc2 and
// on a development host, where tests/bundles_test.cpp runs it.
#ifndef RAPPMARKET_BUNDLES_H
#define RAPPMARKET_BUNDLES_H

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

namespace bundles {

typedef std::vector<std::string> Names;

struct Def {
	std::string id;
	// [0] English, [1..] the translations, in the order of the language
	// codes Parse is given.
	std::vector<std::string> title;
	std::vector<std::string> about;
	// One entry per "package" line: its alternatives, in order.
	std::vector<Names> packages;
	bool all;
	Names except;
	// Never taken from another repository than RENKU Apps: a different
	// program has that name there (HaikuPorts' hugo_x86 is the Hugo
	// interactive fiction system, not the Go site generator).
	Names renkuOnly;

	Def() : all(false) {}
};

// Where a bundle is resolved: the RENKU Apps package lists, what is
// installed, and what the other configured repositories have.
class Sources {
public:
	virtual ~Sources() {}
	// packages.txt of the RENKU Apps repository ("" = this
	// architecture's, else <arch>-<family>).
	virtual const Names& List(const std::string& family) = 0;
	virtual bool IsInstalled(const std::string& name) = 0;
	// Whether any configured repository has a package of that name.
	virtual bool IsInAnyRepository(const std::string& name) = 0;
};

inline bool
Has(const Names& names, const std::string& name)
{
	return std::find(names.begin(), names.end(), name) != names.end();
}

inline void
AddUnique(Names* names, const std::string& name)
{
	if (!Has(*names, name))
		names->push_back(name);
}

inline std::string
TrimSpace(const std::string& text)
{
	size_t start = 0, end = text.size();
	while (start < end && isspace((unsigned char)text[start]))
		start++;
	while (end > start && isspace((unsigned char)text[end - 1]))
		end--;
	return text.substr(start, end - start);
}

inline void
SplitWords(const std::string& text, Names* words)
{
	size_t i = 0;
	while (i < text.size()) {
		while (i < text.size() && isspace((unsigned char)text[i]))
			i++;
		size_t start = i;
		while (i < text.size() && !isspace((unsigned char)text[i]))
			i++;
		if (i > start)
			words->push_back(text.substr(start, i - start));
	}
}

inline bool
EndsWithX86(const std::string& name)
{
	return name.size() > 4 && name.substr(name.size() - 4) == "_x86";
}

// The names `name` may have on this architecture, in the order tried:
// <name>_x86 before <name> on x86_gcc2.
inline Names
Candidates(const std::string& name, bool x86Gcc2)
{
	Names names;
	if (x86Gcc2 && !EndsWithX86(name))
		names.push_back(name + "_x86");
	names.push_back(name);
	return names;
}

// Reads bundles.txt. `languages` are the codes of the translations
// (title.<code>, about.<code>), languages[0] being English's.
inline void
Parse(const std::string& text, const char* const* languages, int languageCount,
	std::vector<Def>* defs)
{
	size_t start = 0;
	while (start < text.size()) {
		size_t nl = text.find('\n', start);
		size_t end = nl != std::string::npos ? nl : text.size();
		std::string line = TrimSpace(text.substr(start, end - start));
		start = end + 1;
		if (line.empty() || line[0] == '#')
			continue;

		size_t space = 0;
		while (space < line.size() && !isspace((unsigned char)line[space]))
			space++;
		std::string key = line.substr(0, space);
		std::string rest = TrimSpace(line.substr(space));

		if (key == "bundle") {
			defs->push_back(Def());
			defs->back().id = rest;
			defs->back().title.resize(languageCount);
			defs->back().about.resize(languageCount);
			continue;
		}
		if (defs->empty())
			continue;
		Def& def = defs->back();

		if (key == "package") {
			Names alternatives;
			SplitWords(rest, &alternatives);
			if (!alternatives.empty())
				def.packages.push_back(alternatives);
		} else if (key == "all")
			def.all = true;
		else if (key == "except")
			SplitWords(rest, &def.except);
		else if (key == "renku-only")
			SplitWords(rest, &def.renkuOnly);
		else if (key.substr(0, 5) == "title" || key.substr(0, 5) == "about") {
			std::vector<std::string>& field
				= key.substr(0, 5) == "title" ? def.title : def.about;
			if (key.size() == 5) {
				field[0] = rest;
				continue;
			}
			for (int l = 1; l < languageCount; l++) {
				if (key == key.substr(0, 5) + "." + languages[l])
					field[l] = rest;
			}
		}
	}
}

// Resolves `def` into the package names to install (`packages`, in order;
// some may be installed already) and the RENKU Apps repository families
// they need registered (`families`, never "").
inline void
Resolve(const Def& def, bool x86Gcc2, Sources* sources, Names* packages,
	Names* families)
{
	for (size_t i = 0; i < def.packages.size(); i++) {
		const Names& alternatives = def.packages[i];
		bool done = false;

		// The RENKU Apps repository.
		for (size_t a = 0; a < alternatives.size() && !done; a++) {
			std::string name = alternatives[a], family;
			size_t at = name.find('@');
			if (at != std::string::npos) {
				family = name.substr(at + 1);
				name.erase(at);
			}
			const Names& list = sources->List(family);
			Names candidates = Candidates(name, x86Gcc2);
			for (size_t c = 0; c < candidates.size() && !done; c++) {
				if (!Has(list, candidates[c]))
					continue;
				AddUnique(packages, candidates[c]);
				if (!family.empty())
					AddUnique(families, family);
				done = true;
			}
		}
		if (done)
			continue;

		// Elsewhere: what may come from any repository, installed first.
		Names elsewhere;
		for (size_t a = 0; a < alternatives.size(); a++) {
			const std::string& name = alternatives[a];
			if (name.find('@') != std::string::npos || Has(def.renkuOnly, name))
				continue;
			Names candidates = Candidates(name, x86Gcc2);
			for (size_t c = 0; c < candidates.size(); c++)
				AddUnique(&elsewhere, candidates[c]);
		}
		for (size_t c = 0; c < elsewhere.size() && !done; c++) {
			if (sources->IsInstalled(elsewhere[c])) {
				AddUnique(packages, elsewhere[c]);
				done = true;
			}
		}
		for (size_t c = 0; c < elsewhere.size() && !done; c++) {
			if (sources->IsInAnyRepository(elsewhere[c])) {
				AddUnique(packages, elsewhere[c]);
				done = true;
			}
		}
	}

	if (def.all) {
		const Names& list = sources->List(std::string());
		for (size_t i = 0; i < list.size(); i++) {
			const std::string& name = list[i];
			std::string base = EndsWithX86(name) ? name.substr(0, name.size() - 4) : name;
			if (Has(def.except, name) || Has(def.except, base))
				continue;
			// x86_gcc2 lists some apps twice (gcc2 and _x86 builds).
			if (base == name && x86Gcc2 && Has(list, name + "_x86"))
				continue;
			AddUnique(packages, name);
		}
	}
}

}	// namespace bundles

#endif	// RAPPMARKET_BUNDLES_H
