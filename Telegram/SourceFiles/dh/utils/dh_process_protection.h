/*
This file is part of DHgram Desktop,
the unofficial desktop client based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/kaiwentan1006/FAG-DH/blob/main/LEGAL
*/

#pragma once

namespace DHProcessProtection {

// Hardens the process against other programs of the same user:
//  - "protect_process_memory": other processes can't read or write
//    the memory, inject threads or change this protection, only wait
//    for the process, query its name and end it.
//  - "block_untrusted_dlls": no DLLs from network shares or from files
//    written by low integrity (sandboxed, downloaded) processes,
//    system DLLs are preferred over ones next to the executable.
//  - "block_legacy_hooks": no DLLs injected through global window hooks,
//    AppInit_DLLs or legacy input methods. Off by default, old IMEs
//    stop working in the app.
// Called once, early at start, after the settings are loaded.
// A change of these settings applies after a restart.
void Apply();

[[nodiscard]] bool Supported();

} // namespace DHProcessProtection
