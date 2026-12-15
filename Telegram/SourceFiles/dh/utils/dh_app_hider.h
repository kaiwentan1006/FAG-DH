/*
This file is part of DHgram Desktop,
the unofficial desktop client based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/kaiwentan1006/FAG-DH/blob/main/LEGAL
*/

#pragma once

#include "base/flat_set.h"

namespace DHAppHider {

// One program with at least one visible window right now, for the list
// the user picks from. `exe` (the lowercased file name, e.g. "chrome.exe")
// is the stable key that is saved and matched, `title` is only for display.
struct Program {
	QString exe;
	QString title;
};

// Hides and restores the windows of the chosen programs while DHgram runs,
// so that no one who looks at this screen sees them. Only the windows are
// hidden, with the normal Windows calls, the programs keep running. Called
// once at start and once at the end.
void Start();
void Finish();

[[nodiscard]] bool Supported();

// The programs that have a visible window now, without DHgram itself.
[[nodiscard]] std::vector<Program> RunningPrograms();

// The chosen programs (lowercased file names), read from and saved to the
// settings. SetChosen() saves and, if the feature is on, applies right away.
[[nodiscard]] base::flat_set<QString> Chosen();
void SetChosen(const base::flat_set<QString> &programs);

// Turns the hiding on or off at any moment, for the global shortcut and
// the panic action, without changing the saved "while DHgram is open"
// setting. Toggle() returns the new intent (true means hiding now).
bool Toggle();
void SetEngaged(bool engaged);
[[nodiscard]] bool Hiding();

} // namespace DHAppHider
