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
struct Window {
	quintptr handle = 0;
	QString title;
	QString exe;
};

[[nodiscard]] bool Supported();

// Top-level application windows that exist now, without DHgram's own.
[[nodiscard]] std::vector<Window> RunningWindows();

// Puts that window inside a DHgram frame that is excluded from screen
// capture, so the program stays visible and usable on the monitor but
// is absent from screen sharing, recording and remote desktop. The
// window is a normal top-level window again when the frame is closed.
// Returns false if the window is gone or already framed.
bool Embed(quintptr handle);

// Releases every framed window back to a normal top-level window. Must
// run before the app's windows are destroyed, so a framed program is
// never left as a child of a destroyed frame.
void Finish();

} // namespace DHProtectedFrame
