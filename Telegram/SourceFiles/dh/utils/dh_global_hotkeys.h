/*
This file is part of DHgram Desktop,
the unofficial desktop client based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/kaiwentan1006/FAG-DH/blob/main/LEGAL
*/

#pragma once

namespace DHGlobalHotkeys {

// System wide shortcuts, they work while the app is hidden or inactive.
// While one is registered, the system delivers its combination only
// to this app, so every shortcut is off until the user sets it.
//
// To add a shortcut:
//  1. Append an Action to the list in Actions() (dh_global_hotkeys.cpp).
//  2. Add its settingKey to the definitions in dh/settings/dh_settings.cpp
//     as a QStringSetting with an empty default.
//  3. Add its langKey to Resources/langs/dh/en.json.
// The settings page lists every action by itself.
struct Action {
	QString settingKey; // QKeySequence portable text, empty turns it off.
	QString langKey; // Name of the shortcut in the settings.
	Fn<void()> callback;
	bool whileLocked = false; // Also runs while the passcode lock is shown.
};

enum class Status {
	Off, // No combination set.
	Active, // Registered and working.
	Invalid, // The combination can't be a global shortcut.
	Unavailable, // Another app (or another action) already owns it.
};

void Start();
void Finish();

[[nodiscard]] bool Supported();
[[nodiscard]] const std::vector<Action> &Actions();

[[nodiscard]] Status CurrentStatus(const QString &settingKey);
[[nodiscard]] rpl::producer<> StatusChanges();

// A combination needs Ctrl, Alt or Win, except for F1-F24:
// a plain or Shift-only key would stop working in every other app.
[[nodiscard]] bool IsValid(const QString &sequence);
[[nodiscard]] QString ReadableText(const QString &sequence);

// The current combination of the action for the settings row,
// with a note when it doesn't work.
[[nodiscard]] QString StatusText(const QString &settingKey);
// Why the current combination doesn't work, empty if it does.
[[nodiscard]] QString ProblemText(const QString &settingKey);

} // namespace DHGlobalHotkeys
