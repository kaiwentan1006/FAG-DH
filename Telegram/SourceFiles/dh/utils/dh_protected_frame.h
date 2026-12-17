/*
This file is part of DHgram Desktop,
the unofficial desktop client based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/kaiwentan1006/FAG-DH/blob/main/LEGAL
*/

#pragma once

namespace DHProtectedFrame {

// One top-level window of another program, for the picker. `handle` is
// the HWND kept as an integer; `title` and `exe` are for display.
// `multiWindow` is true when the program has more than one top-level
// window, so the user knows its other windows will not be protected.
struct Window {
	quintptr handle = 0;
	QString title;
	QString exe;
	bool multiWindow = false;
};

// What happened when we tried to frame a window. The picker turns this
// into a clear message, so a silent half-working frame can't happen.
enum class Result {
	Ok, // Framed and excluded from capture; visible and usable.
	OkBlackOnly, // Framed, but this Windows can only show it black in
	             // capture (before Windows 10 2004). Still usable.
	Gone, // The window closed before we could frame it.
	AlreadyFramed, // That window is already inside a frame.
	AccessDenied, // Elevated or protected program; can't be framed.
	Failed, // Reparenting failed for another reason.
};

[[nodiscard]] bool Supported();

// Top-level application windows that exist now, without DHgram's own.
[[nodiscard]] std::vector<Window> RunningWindows();

// Puts that window inside a DHgram frame that is excluded from screen
// capture, so the program stays visible and usable on the monitor but
// is absent from screen sharing, recording and remote desktop. The
// window becomes a normal top-level window again when the frame closes.
[[nodiscard]] Result Embed(quintptr handle);

// Releases every framed window back to a normal top-level window. Must
// run before the app's windows are destroyed, so a framed program is
// never left as a child of a destroyed frame.
void Finish();

} // namespace DHProtectedFrame
