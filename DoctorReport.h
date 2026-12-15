// renku-doctor's report, read line by line for the System check window.
//
// The doctor (doctor/renku-doctor.sh) prints one finding per line, tagged in
// a six-character column:
//
//   OK    <text>       FAIL  <text>       SKIP  <text>
//   WARN  <text>       INFO  <text>
//         -> <hint>    (what to do about the finding above it)
//   --- <section>      (e.g. "--- Wi-Fi"), and at the end of the checks
//   --- <n> FAIL, <m> WARN
//
// then, with --fix, "--fix: ..." lines and indented "moved: <path>",
// "not moved ...: <path>" and "sh <folder>/restore.sh" lines.
//
// Some warnings the doctor lets the user silence with a line in its keep
// list (~/config/settings/renku-doctor/keep): a non-packaged file's path, a
// leftover packages/administrative/transaction-* entry, "usb:<vid>:<pid>".
// Some are what --fix moves: an older non-packaged file shadowing a newer
// packaged one, a leftover transaction entry, crash reports on the Desktop.
// Item::keepKey and Item::fix say which; they are read from the line's text,
// so they follow the doctor's wording (tests/doctor_test.cpp checks them
// against its real output).
//
// Plain C++98 and std::string only, like SafeOps.h: it builds with gcc2 and
// on a development host.
#ifndef RAPPMARKET_DOCTORREPORT_H
#define RAPPMARKET_DOCTORREPORT_H

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace doctor {

// In the order the window groups them.
enum Severity { kFail = 0, kWarn, kInfo, kSkip, kOK, kSeverityCount };

// What renku-doctor --fix would move for a finding.
enum FixKind { kFixNone = 0, kFixShadow, kFixTransaction, kFixReports };

struct Item {
	Severity severity;
	std::string text;			// after the tag
	std::string section;		// "" before the first "--- <section>"
	std::vector<std::string> hints;
	std::string keepKey;		// the keep-list line that silences it, or ""
	FixKind fix;
	std::string fixWhat;		// shadow: the file; transaction: the entry;
								// reports: the names the line lists
	bool fixRefused;			// a hint says --fix will not offer it now

	Item() : severity(kInfo), fix(kFixNone), fixRefused(false) {}
};

// What a --fix run said about its moves.
struct FixResult {
	bool ran;					// a "--fix:" line was seen
	bool nothingToMove;
	bool noTerminal;			// it would ask, but had no terminal and no --yes
	int offered;				// -1 when not said
	int moved;					// -1 when not said
	int left;
	std::string backupDir;
	std::string reportsDir;
	std::vector<std::string> movedPaths;
	std::vector<std::string> notMoved;	// the doctor's whole line
	std::vector<std::string> undo;		// restore.sh paths
	std::vector<std::string> notes;		// other "--fix:" lines and hints

	FixResult()
		: ran(false), nothingToMove(false), noTerminal(false), offered(-1),
		moved(-1), left(0) {}
};

struct Report {
	std::string header;			// "renku-doctor: <host>, <release>"
	std::vector<Item> items;
	bool finished;				// its "--- n FAIL, m WARN" line was seen
	int fails;
	int warns;
	FixResult fix;
	std::vector<std::string> other;	// lines that fit none of the above

	// parser state
	std::string section;
	bool inUndo;

	Report() : finished(false), fails(0), warns(0), inUndo(false) {}
};


inline bool
StartsWith(const std::string& text, const char* prefix)
{
	size_t i = 0;
	for (; prefix[i] != '\0'; i++) {
		if (i >= text.size() || text[i] != prefix[i])
			return false;
	}
	return true;
}


inline std::string
TrimBlanks(const std::string& text)
{
	size_t start = 0, end = text.size();
	while (start < end && (text[start] == ' ' || text[start] == '\t'
			|| text[start] == '\r' || text[start] == '\n'))
		start++;
	while (end > start && (text[end - 1] == ' ' || text[end - 1] == '\t'
			|| text[end - 1] == '\r' || text[end - 1] == '\n'))
		end--;
	return text.substr(start, end - start);
}


// The text after "<prefix>", when `text` starts with it.
inline bool
After(const std::string& text, const char* prefix, std::string* rest)
{
	if (!StartsWith(text, prefix))
		return false;
	size_t n = 0;
	while (prefix[n] != '\0')
		n++;
	*rest = text.substr(n);
	return true;
}


// The packages/administrative/transaction-* entry a path is in (or is).
inline std::string
TransactionEntry(const std::string& path)
{
	static const char* const kMark = "/packages/administrative/transaction-";
	size_t at = path.find(kMark);
	if (at == std::string::npos)
		return std::string();
	size_t end = at + std::string(kMark).size();
	while (end < path.size() && path[end] != '/' && path[end] != ' ')
		end++;
	return path.substr(0, end);
}


// Fills keepKey, fix and fixWhat from the finding's text.
inline void
ClassifyItem(Item* item)
{
	std::string rest;
	const std::string& t = item->text;
	if (item->severity == kWarn) {
		if (After(t, "older non-packaged file shadows a newer packaged one: ", &rest)) {
			item->keepKey = rest;
			item->fix = kFixShadow;
			item->fixWhat = rest;
		} else if (After(t, "non-packaged file overrides a packaged one: ", &rest)) {
			item->keepKey = rest;
		} else if (After(t, "leftover transaction file, incomplete: ", &rest)
				|| After(t, "leftover transaction file: ", &rest)
				|| After(t, "empty leftover transaction directory: ", &rest)) {
			std::string entry = TransactionEntry(rest);
			if (!entry.empty()) {
				item->keepKey = entry;
				item->fix = kFixTransaction;
				item->fixWhat = entry;
			}
		} else if (After(t, "USB device ", &rest)
				&& rest.find(": no driver takes it") != std::string::npos) {
			// "USB device 054c:0279 "Sony Corp." (/dev/...): no driver takes it ..."
			size_t end = 0;
			while (end < rest.size() && rest[end] != ' ' && rest[end] != ':')
				end++;
			if (end < rest.size() && rest[end] == ':') {
				size_t pidEnd = end + 1;
				while (pidEnd < rest.size() && rest[pidEnd] != ' ' && rest[pidEnd] != ':')
					pidEnd++;
				if (end > 0 && pidEnd > end + 1)
					item->keepKey = "usb:" + rest.substr(0, pidEnd);
			}
		}
	}
	if ((item->severity == kWarn || item->severity == kInfo)
			&& t.find(" on the Desktop: ") != std::string::npos
			&& t.find("crash report") != std::string::npos) {
		item->fix = kFixReports;
		item->fixWhat = TrimBlanks(t.substr(t.find(" on the Desktop: ") + 17));
	}
}


inline void
ParseFixLine(const std::string& line, Report* report)
{
	FixResult& fix = report->fix;
	std::string rest;
	std::string trimmed = TrimBlanks(line);
	if (After(line, "--fix: ", &rest)) {
		fix.ran = true;
		report->inUndo = false;
		int a = 0, b = 0;
		if (rest == "nothing to move") {
			fix.nothingToMove = true;
			fix.moved = 0;
		} else if (rest == "nothing moved") {
			fix.moved = 0;
		} else if (rest.find("there is no terminal to ask on") != std::string::npos) {
			fix.noTerminal = true;
			fix.moved = 0;
			if (sscanf(rest.c_str(), "%d item", &a) == 1)
				fix.offered = a;
		} else if (rest.find(" can be moved (not deleted): files to ") != std::string::npos) {
			if (sscanf(rest.c_str(), "%d item", &a) == 1)
				fix.offered = a;
			size_t at = rest.find(": files to ") + 11;
			size_t comma = rest.find(", crash reports to ", at);
			if (comma == std::string::npos)
				fix.backupDir = rest.substr(at);
			else {
				fix.backupDir = rest.substr(at, comma - at);
				fix.reportsDir = rest.substr(comma + 19);
			}
		} else if (sscanf(rest.c_str(), "moved %d, left %d", &a, &b) == 2) {
			fix.moved = a;
			fix.left = b;
			report->inUndo = true;
		} else
			fix.notes.push_back(rest);
		return;
	}
	if (After(trimmed, "moved: ", &rest))
		fix.movedPaths.push_back(rest);
	else if (StartsWith(trimmed, "not moved") || StartsWith(trimmed, "could not move"))
		fix.notMoved.push_back(trimmed);
	else if (report->inUndo && After(trimmed, "sh ", &rest))
		fix.undo.push_back(rest);
	else if (After(trimmed, "-> ", &rest))
		fix.notes.push_back(rest);
	else if (!trimmed.empty())
		fix.notes.push_back(trimmed);
}


// One line of output, as it arrives.
inline void
ParseLine(const std::string& rawLine, Report* report)
{
	std::string line(rawLine);
	while (!line.empty() && (line[line.size() - 1] == '\r' || line[line.size() - 1] == '\n'))
		line.erase(line.size() - 1);
	if (TrimBlanks(line).empty())
		return;

	if (report->fix.ran || StartsWith(line, "--fix: ")) {
		ParseFixLine(line, report);
		return;
	}

	static const struct { const char* tag; Severity severity; } kTags[] = {
		{ "OK    ", kOK }, { "WARN  ", kWarn }, { "FAIL  ", kFail },
		{ "INFO  ", kInfo }, { "SKIP  ", kSkip }
	};
	for (size_t i = 0; i < sizeof(kTags) / sizeof(kTags[0]); i++) {
		if (StartsWith(line, kTags[i].tag)) {
			Item item;
			item.severity = kTags[i].severity;
			item.text = TrimBlanks(line.substr(6));
			item.section = report->section;
			ClassifyItem(&item);
			report->items.push_back(item);
			return;
		}
	}

	std::string rest;
	if (After(line, "      -> ", &rest)) {
		if (report->items.empty()) {
			report->other.push_back(TrimBlanks(line));
			return;
		}
		Item& last = report->items[report->items.size() - 1];
		last.hints.push_back(rest);
		if (StartsWith(rest, "--fix will not offer it")) {
			// The hint follows the entry's last file: it holds for them all.
			for (size_t i = 0; i < report->items.size(); i++) {
				if (report->items[i].fix == last.fix && report->items[i].fixWhat == last.fixWhat)
					report->items[i].fixRefused = true;
			}
		}
		return;
	}
	if (After(line, "--- ", &rest)) {
		int fails = 0, warns = 0;
		char tail = 0;
		if (sscanf(rest.c_str(), "%d FAIL, %d WARN%c", &fails, &warns, &tail) == 2) {
			report->finished = true;
			report->fails = fails;
			report->warns = warns;
			report->section.erase();
		} else
			report->section = TrimBlanks(rest);
		return;
	}
	if (After(line, "renku-doctor: ", &rest) && report->header.empty()
			&& report->items.empty()) {
		report->header = rest;
		return;
	}
	report->other.push_back(TrimBlanks(line));
}


inline void
ParseOutput(const std::string& text, Report* report)
{
	size_t start = 0;
	while (start < text.size()) {
		size_t end = text.find('\n', start);
		if (end == std::string::npos)
			end = text.size();
		ParseLine(text.substr(start, end - start), report);
		start = end + 1;
	}
}


inline int
CountSeverity(const Report& report, Severity severity)
{
	int count = 0;
	for (size_t i = 0; i < report.items.size(); i++) {
		if (report.items[i].severity == severity)
			count++;
	}
	return count;
}


// Indexes into report.items of what --fix would move, one per entry (a
// transaction entry's files are one item each in the report).
inline void
FixCandidates(const Report& report, std::vector<size_t>* indexes)
{
	indexes->clear();
	for (size_t i = 0; i < report.items.size(); i++) {
		const Item& item = report.items[i];
		if (item.fix == kFixNone || item.fixRefused)
			continue;
		bool seen = false;
		for (size_t j = 0; j < indexes->size() && !seen; j++) {
			const Item& other = report.items[(*indexes)[j]];
			seen = other.fix == item.fix && other.fixWhat == item.fixWhat;
		}
		if (!seen)
			indexes->push_back(i);
	}
}


// A line the keep list can take: one line, not a comment, no blanks around
// it (the doctor's `read` drops them, and then the path would not match).
inline bool
ValidKeepKey(const std::string& key)
{
	if (key.empty() || key[0] == '#' || key != TrimBlanks(key))
		return false;
	return key.find('\n') == std::string::npos && key.find('\r') == std::string::npos;
}


// Whether the keep list's text already lists `key`, read the way the doctor
// reads it: "#" comments and empty lines skipped, "~/" for `home`, trailing
// slashes dropped.
inline bool
KeepListHas(const std::string& keepText, const std::string& key, const std::string& home)
{
	std::string want(key);
	while (want.size() > 1 && want[want.size() - 1] == '/')
		want.erase(want.size() - 1);
	size_t start = 0;
	while (start < keepText.size()) {
		size_t end = keepText.find('\n', start);
		if (end == std::string::npos)
			end = keepText.size();
		std::string line = TrimBlanks(keepText.substr(start, end - start));
		start = end + 1;
		if (line.empty() || line[0] == '#')
			continue;
		if (StartsWith(line, "~/"))
			line = home + "/" + line.substr(2);
		while (line.size() > 1 && line[line.size() - 1] == '/')
			line.erase(line.size() - 1);
		if (line == want)
			return true;
	}
	return false;
}


// What to append to the keep list (its current text `existing`) to add
// `key` under a "# <comment>" line: "" when it is already there or cannot
// be listed.
inline std::string
KeepListAddition(const std::string& existing, const std::string& key,
	const std::string& home, const std::string& comment)
{
	if (!ValidKeepKey(key) || KeepListHas(existing, key, home))
		return std::string();
	std::string add;
	if (!existing.empty() && existing[existing.size() - 1] != '\n')
		add += "\n";
	if (!comment.empty() && comment.find('\n') == std::string::npos)
		add += "# " + comment + "\n";
	add += key + "\n";
	return add;
}

} // namespace doctor

#endif // RAPPMARKET_DOCTORREPORT_H
