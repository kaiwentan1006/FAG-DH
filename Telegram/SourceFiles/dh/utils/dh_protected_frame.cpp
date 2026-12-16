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
#endif // Q_OS_WIN

namespace DHProtectedFrame {
namespace {

#ifdef Q_OS_WIN

constexpr auto kHostClass = L"DHgramProtectedFrame";

// What a framed window needs to go back to exactly how it was.
struct Framed {
	HWND host = nullptr;
	HWND target = nullptr;
	HWND prevParent = nullptr;
	LONG_PTR style = 0;
	LONG_PTR exStyle = 0;
	RECT rect = {};
};

std::vector<std::unique_ptr<Framed>> List;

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

// Returns the target to a normal top-level window exactly as it was.
// Guards every step: the program may have closed the window itself.
void Restore(Framed *framed) {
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

LRESULT CALLBACK HostProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
	switch (msg) {
	case WM_SIZE:
		if (const auto framed = FindByHost(hwnd)) {
			ResizeChildToHost(framed);
		}
		return 0;
	case WM_CLOSE:
		// Closing the frame releases the program, it doesn't close it.
		if (const auto framed = FindByHost(hwnd)) {
			Restore(framed);
			RemoveFromList(framed);
		}
		DestroyWindow(hwnd);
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

[[nodiscard]] bool SetCaptureExcluded(HWND host) {
	if (SetWindowDisplayAffinity(host, WDA_EXCLUDEFROMCAPTURE)) {
		return true;
	}
	// Before Windows 10 2004 the frame can only be shown as black.
	return SetWindowDisplayAffinity(host, WDA_MONITOR) != 0;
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
#endif // Q_OS_WIN
	return result;
}

bool Embed(quintptr handle) {
#ifdef Q_OS_WIN
	const auto target = reinterpret_cast<HWND>(handle);
	if (!target || !IsWindow(target) || Find(target)) {
		return false;
	}
	EnsureClass();

	auto rect = RECT();
	GetWindowRect(target, &rect);
	const auto width = std::max(rect.right - rect.left, LONG(320));
	const auto height = std::max(rect.bottom - rect.top, LONG(240));

	const auto title = (TitleOf(target) + u" — DHgram"_q).toStdWString();
	const auto host = CreateWindowExW(
		WS_EX_APPWINDOW,
		kHostClass,
		title.c_str(),
		WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN | WS_VISIBLE,
		rect.left,
		rect.top,
		width,
		height,
		nullptr,
		nullptr,
		GetModuleHandleW(nullptr),
		nullptr);
	if (!host) {
		return false;
	}
	SetCaptureExcluded(host);

	auto framed = std::make_unique<Framed>();
	framed->host = host;
	framed->target = target;
	framed->prevParent = GetParent(target);
	framed->style = GetWindowLongPtrW(target, GWL_STYLE);
	framed->exStyle = GetWindowLongPtrW(target, GWL_EXSTYLE);
	framed->rect = rect;
	const auto raw = framed.get();
	List.push_back(std::move(framed));

	SetParent(target, host);
	SetWindowLongPtrW(
		target,
		GWL_STYLE,
		(raw->style & ~WS_POPUP) | WS_CHILD);
	ResizeChildToHost(raw);
	ShowWindow(target, SW_SHOW);
	return true;
#else // Q_OS_WIN
	Q_UNUSED(handle);
	return false;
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
