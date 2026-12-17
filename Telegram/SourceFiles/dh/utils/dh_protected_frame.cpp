/*
This file is part of DHgram Desktop,
the unofficial desktop client based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/kaiwentan1006/FAG-DH/blob/main/LEGAL
*/

#include "dh/utils/dh_protected_frame.h"

#include "dh/lang/dh_lang.h"

#include <QtCore/QFileInfo>

#ifdef Q_OS_WIN
#include <windows.h>
#include <vector>
#include <memory>
#include <array>
#include <algorithm>

// Available since Windows 10 2004, older SDK headers lack it.
#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif // WDA_EXCLUDEFROMCAPTURE

// Mixed-mode DPI hosting lets a window host a child of a different DPI
// awareness without the child being stretched or clipped. Declared here
// because older SDK headers may not expose it; resolved at runtime.
#ifndef DPI_HOSTING_BEHAVIOR_MIXED
#define DPI_HOSTING_BEHAVIOR_MIXED 1
#define DPI_HOSTING_BEHAVIOR_DEFAULT 0
#endif // DPI_HOSTING_BEHAVIOR_MIXED
#endif // Q_OS_WIN

namespace DHProtectedFrame {
namespace {

#ifdef Q_OS_WIN

constexpr auto kHostClass = L"DHgramProtectedFrame";

// The decorations a window carries as a normal top-level window but not
// as a clean child inside our frame. Stripped on embed, restored on
// release so the program looks exactly as it did before.
constexpr auto kDecorations = LONG_PTR(WS_CAPTION
	| WS_THICKFRAME
	| WS_MINIMIZEBOX
	| WS_MAXIMIZEBOX
	| WS_SYSMENU
	| WS_POPUP);

// What a framed window needs to go back to exactly how it was.
struct Framed {
	HWND host = nullptr;
	HWND target = nullptr;
	HWND prevParent = nullptr;
	DWORD hostThread = 0;
	DWORD targetThread = 0;
	HWINEVENTHOOK destroyHook = nullptr;
	bool inputAttached = false;
	LONG_PTR style = 0;
	LONG_PTR exStyle = 0;
	RECT rect = {};
};

std::vector<std::unique_ptr<Framed>> List;

// SetThreadDpiHostingBehavior isn't in every SDK; resolve it at runtime.
using SetDpiHosting = int(WINAPI*)(int);
[[nodiscard]] SetDpiHosting DpiHostingSetter() {
	static const auto result = [] {
		const auto user32 = GetModuleHandleW(L"user32.dll");
		return user32
			? reinterpret_cast<SetDpiHosting>(
				GetProcAddress(user32, "SetThreadDpiHostingBehavior"))
			: nullptr;
	}();
	return result;
}

[[nodiscard]] bool IsTopLevel(HWND hwnd) {
	return hwnd && (GetAncestor(hwnd, GA_ROOT) == hwnd);
}

[[nodiscard]] bool IsAppWindow(HWND hwnd) {
	if (!IsWindowVisible(hwnd)
		|| !IsTopLevel(hwnd)
		|| GetWindow(hwnd, GW_OWNER)) {
		return false;
	}
	if (GetWindowLongW(hwnd, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) {
		return false;
	}
	return (GetWindowTextLengthW(hwnd) > 0);
}

[[nodiscard]] QString TitleOf(HWND hwnd) {
	const auto length = GetWindowTextLengthW(hwnd);
	if (length <= 0) {
		return QString();
	}
	auto buffer = std::vector<wchar_t>(length + 1);
	const auto copied = GetWindowTextW(hwnd, buffer.data(), length + 1);
	return QString::fromWCharArray(buffer.data(), copied);
}

[[nodiscard]] QString ExeOf(HWND hwnd) {
	auto processId = DWORD();
	GetWindowThreadProcessId(hwnd, &processId);
	if (!processId) {
		return QString();
	}
	const auto process = OpenProcess(
		PROCESS_QUERY_LIMITED_INFORMATION,
		FALSE,
		processId);
	if (!process) {
		return QString();
	}
	auto buffer = std::array<wchar_t, MAX_PATH>{};
	auto size = DWORD(buffer.size());
	auto result = QString();
	if (QueryFullProcessImageNameW(process, 0, buffer.data(), &size)) {
		result = QFileInfo(
			QString::fromWCharArray(buffer.data(), size)).fileName();
	}
	CloseHandle(process);
	return result;
}

[[nodiscard]] Framed *Find(HWND target) {
	for (const auto &framed : List) {
		if (framed->target == target) {
			return framed.get();
		}
	}
	return nullptr;
}

[[nodiscard]] Framed *FindByHost(HWND host) {
	for (const auto &framed : List) {
		if (framed->host == host) {
			return framed.get();
		}
	}
	return nullptr;
}

// Keyboard goes to the focus window of the foreground thread. A child
// from another process can only become that focus window while the two
// input queues are attached, so this is what makes the framed program
// typeable. Detached again the moment the frame goes away.
void AttachInput(Framed *framed) {
	if (!framed->inputAttached
		&& framed->targetThread
		&& framed->targetThread != framed->hostThread) {
		if (AttachThreadInput(framed->hostThread, framed->targetThread, TRUE)) {
			framed->inputAttached = true;
		}
	}
}

void DetachInput(Framed *framed) {
	if (framed->inputAttached) {
		AttachThreadInput(framed->hostThread, framed->targetThread, FALSE);
		framed->inputAttached = false;
	}
}

// Returns the target to a normal top-level window exactly as it was.
// Guards every step: the program may have closed the window itself.
void Restore(Framed *framed) {
	if (framed->destroyHook) {
		UnhookWinEvent(framed->destroyHook);
		framed->destroyHook = nullptr;
	}
	DetachInput(framed);
	const auto target = framed->target;
	if (target && IsWindow(target)) {
		SetParent(target, framed->prevParent);
		SetWindowLongPtrW(target, GWL_STYLE, framed->style);
		SetWindowLongPtrW(target, GWL_EXSTYLE, framed->exStyle);
		SetWindowPos(
			target,
			HWND_TOP,
			framed->rect.left,
			framed->rect.top,
			framed->rect.right - framed->rect.left,
			framed->rect.bottom - framed->rect.top,
			SWP_FRAMECHANGED | SWP_SHOWWINDOW);
	}
}

void RemoveFromList(Framed *framed) {
	for (auto i = List.begin(); i != List.end(); ++i) {
		if (i->get() == framed) {
			List.erase(i);
			return;
		}
	}
}

void ResizeChildToHost(const Framed *framed) {
	if (framed->target && IsWindow(framed->target)) {
		auto client = RECT();
		GetClientRect(framed->host, &client);
		SetWindowPos(
			framed->target,
			nullptr,
			0,
			0,
			client.right,
			client.bottom,
			SWP_NOZORDER | SWP_NOACTIVATE);
	}
}

// Releases a frame and destroys its host. Order matters: restore the
// target to a top-level window before the host dies, so the child is
// never destroyed together with its frame.
void CloseFrame(Framed *framed) {
	const auto host = framed->host;
	Restore(framed);
	RemoveFromList(framed);
	if (host && IsWindow(host)) {
		DestroyWindow(host);
	}
}

// Fires when any window in the target's process is destroyed. If it's
// the framed window itself (the program closed it), tear the empty
// frame down so no dead host is left behind.
void CALLBACK OnDestroy(
		HWINEVENTHOOK hook,
		DWORD event,
		HWND hwnd,
		LONG idObject,
		LONG idChild,
		DWORD thread,
		DWORD time) {
	Q_UNUSED(hook);
	Q_UNUSED(event);
	Q_UNUSED(thread);
	Q_UNUSED(time);
	if (idObject != OBJID_WINDOW || idChild != CHILDID_SELF || !hwnd) {
		return;
	}
	if (const auto framed = Find(hwnd)) {
		CloseFrame(framed);
	}
}

LRESULT CALLBACK HostProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
	switch (msg) {
	case WM_SIZE:
		if (const auto framed = FindByHost(hwnd)) {
			ResizeChildToHost(framed);
		}
		return 0;
	case WM_SETFOCUS:
		// Hand keyboard focus straight to the framed program.
		if (const auto framed = FindByHost(hwnd)) {
			if (framed->target && IsWindow(framed->target)) {
				SetFocus(framed->target);
			}
		}
		return 0;
	case WM_ACTIVATE:
		if (LOWORD(wParam) != WA_INACTIVE) {
			if (const auto framed = FindByHost(hwnd)) {
				if (framed->target && IsWindow(framed->target)) {
					SetFocus(framed->target);
				}
			}
		}
		break;
	case WM_CLOSE:
		// Closing the frame releases the program, it doesn't close it.
		if (const auto framed = FindByHost(hwnd)) {
			CloseFrame(framed);
		} else {
			DestroyWindow(hwnd);
		}
		return 0;
	}
	return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void EnsureClass() {
	static const auto once = [] {
		auto wc = WNDCLASSEXW{ sizeof(WNDCLASSEXW) };
		wc.lpfnWndProc = &HostProc;
		wc.hInstance = GetModuleHandleW(nullptr);
		wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
		wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
		wc.lpszClassName = kHostClass;
		RegisterClassExW(&wc);
		return true;
	}();
	Q_UNUSED(once);
}

[[nodiscard]] bool ExcludeFromCapture(HWND host) {
	return SetWindowDisplayAffinity(host, WDA_EXCLUDEFROMCAPTURE) != 0;
}

[[nodiscard]] bool BlackInCapture(HWND host) {
	// Before Windows 10 2004 a window can only be blacked out, not
	// removed, from capture. Still keeps the content off a screen share.
	return SetWindowDisplayAffinity(host, WDA_MONITOR) != 0;
}

[[nodiscard]] HWND CreateHost(const RECT &rect, const QString &title) {
	const auto width = std::max(rect.right - rect.left, LONG(320));
	const auto height = std::max(rect.bottom - rect.top, LONG(240));
	const auto text = (title + u" — DHgram"_q).toStdWString();

	// Let the host carry a child of any DPI awareness without glitches.
	const auto setter = DpiHostingSetter();
	const auto previous = setter
		? setter(DPI_HOSTING_BEHAVIOR_MIXED)
		: 0;
	const auto host = CreateWindowExW(
		WS_EX_APPWINDOW,
		kHostClass,
		text.c_str(),
		WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, // Shown only after reparent.
		rect.left,
		rect.top,
		width,
		height,
		nullptr,
		nullptr,
		GetModuleHandleW(nullptr),
		nullptr);
	if (setter) {
		setter(previous);
	}
	return host;
}

BOOL CALLBACK CollectWindow(HWND hwnd, LPARAM param) {
	const auto list = reinterpret_cast<std::vector<Window>*>(param);
	auto processId = DWORD();
	GetWindowThreadProcessId(hwnd, &processId);
	// Our own windows (including the frame hosts) are skipped here.
	if (processId == GetCurrentProcessId() || !IsAppWindow(hwnd)) {
		return TRUE;
	}
	list->push_back({
		.handle = reinterpret_cast<quintptr>(hwnd),
		.title = TitleOf(hwnd),
		.exe = ExeOf(hwnd),
	});
	return TRUE;
}

#endif // Q_OS_WIN

} // namespace

bool Supported() {
#ifdef Q_OS_WIN
	return true;
#else // Q_OS_WIN
	return false;
#endif // Q_OS_WIN
}

std::vector<Window> RunningWindows() {
	auto result = std::vector<Window>();
#ifdef Q_OS_WIN
	EnumWindows(&CollectWindow, reinterpret_cast<LPARAM>(&result));

	// Mark programs that own more than one window, so the picker can warn
	// that framing one window leaves that program's others unprotected.
	for (auto &window : result) {
		auto owner = DWORD();
		GetWindowThreadProcessId(
			reinterpret_cast<HWND>(window.handle),
			&owner);
		auto count = 0;
		for (const auto &other : result) {
			auto id = DWORD();
			GetWindowThreadProcessId(
				reinterpret_cast<HWND>(other.handle),
				&id);
			if (id == owner) {
				++count;
			}
		}
		window.multiWindow = (count > 1);
	}
#endif // Q_OS_WIN
	return result;
}

Result Embed(quintptr handle) {
#ifdef Q_OS_WIN
	const auto target = reinterpret_cast<HWND>(handle);
	if (!target || !IsWindow(target)) {
		return Result::Gone;
	} else if (Find(target)) {
		return Result::AlreadyFramed;
	}

	// We can only touch windows of our own integrity level or lower; an
	// elevated program's window refuses us. Probe before building a host.
	auto targetProcessId = DWORD();
	const auto targetThread = GetWindowThreadProcessId(
		target,
		&targetProcessId);
	const auto probe = OpenProcess(
		PROCESS_QUERY_LIMITED_INFORMATION,
		FALSE,
		targetProcessId);
	if (!probe) {
		return Result::AccessDenied;
	}
	CloseHandle(probe);

	EnsureClass();

	auto rect = RECT();
	GetWindowRect(target, &rect);

	const auto host = CreateHost(rect, TitleOf(target));
	if (!host) {
		return Result::Failed;
	}

	const auto excluded = ExcludeFromCapture(host);
	if (!excluded) {
		BlackInCapture(host);
	}

	auto framed = std::make_unique<Framed>();
	framed->host = host;
	framed->target = target;
	framed->prevParent = GetParent(target);
	framed->hostThread = GetCurrentThreadId();
	framed->targetThread = targetThread;
	framed->style = GetWindowLongPtrW(target, GWL_STYLE);
	framed->exStyle = GetWindowLongPtrW(target, GWL_EXSTYLE);
	framed->rect = rect;

	// Reparent first; if Windows refuses (a protected window), undo the
	// host and report it rather than leaving a dead, empty frame.
	if (!SetParent(target, host)) {
		DestroyWindow(host);
		return Result::AccessDenied;
	}

	// A clean child: no caption or resizing border of its own, just the
	// program's content filling our frame.
	SetWindowLongPtrW(
		target,
		GWL_STYLE,
		(framed->style & ~kDecorations) | WS_CHILD);

	const auto raw = framed.get();
	List.push_back(std::move(framed));

	// Route keyboard to the framed program and keep the empty frame from
	// outliving a window the program closes itself.
	AttachInput(raw);
	raw->destroyHook = SetWinEventHook(
		EVENT_OBJECT_DESTROY,
		EVENT_OBJECT_DESTROY,
		nullptr,
		&OnDestroy,
		targetProcessId,
		0,
		WINEVENT_OUTOFCONTEXT);

	ResizeChildToHost(raw);
	ShowWindow(host, SW_SHOW);
	ShowWindow(target, SW_SHOW);
	SetForegroundWindow(host);
	SetFocus(target);

	return excluded ? Result::Ok : Result::OkBlackOnly;
#else // Q_OS_WIN
	Q_UNUSED(handle);
	return Result::Failed;
#endif // Q_OS_WIN
}

void Finish() {
#ifdef Q_OS_WIN
	// Release every program first, then destroy the frames, so a child
	// window is never destroyed together with its frame.
	for (const auto &framed : List) {
		Restore(framed.get());
	}
	for (const auto &framed : List) {
		if (framed->host && IsWindow(framed->host)) {
			DestroyWindow(framed->host);
		}
	}
	List.clear();
#endif // Q_OS_WIN
}

} // namespace DHProtectedFrame
