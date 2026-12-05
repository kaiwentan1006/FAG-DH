/*
This file is part of DHgram Desktop,
the unofficial desktop client based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/kaiwentan1006/FAG-DH/blob/main/LEGAL
*/

#pragma once

namespace DHPrivacy {

// Privacy features for the people around and the programs nearby:
//  - "privacy_curtain": the main windows are covered while the app
//    isn't the active one, the content shows again on activation.
//  - "lock_on_system_lock": locked by the passcode when Windows locks,
//    the user logs off or the session is switched.
//  - "lock_on_minimize": locked by the passcode when the main window is
//    minimized or hidden to the tray.
//  - "clipboard_private": text and media copied from the app don't go
//    to the Windows clipboard history, the cloud clipboard and
//    clipboard monitoring programs.
//  - "clipboard_clear_seconds": copied content is removed after this
//    many seconds, if it is still in the clipboard. 0 keeps it.
// The passcode features do nothing without a local passcode.
void Start();

// Called by the platform integration on the session lock changes.
void SystemLockChanged(bool locked);

// Locks by the passcode if there is one, closes the media viewer, hides
// all the windows and clears the clipboard if it holds app content.
void Panic();

[[nodiscard]] bool HasPasscode();

} // namespace DHPrivacy
