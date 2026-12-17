/*
This file is part of DHgram Desktop,
the unofficial desktop client based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/kaiwentan1006/FAG-DH/blob/main/LEGAL
*/

#include "dh/utils/dh_capture_protection.h"

#include "dh/settings/dh_settings.h"
#include "core/application.h"
#include "window/notifications_manager.h"

#include <QtGui/QGuiApplication>
#include <QtGui/QWindow>
#include <QtGui/qevent.h>
#include <QtCore/QAbstractNativeEventFilter>

#ifdef Q_OS_WIN
#include <windows.h>
#include <dwmapi.h>

// Available since Windows 10 2004, older SDK headers lack it.
#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif // WDA_EXCLUDEFROMCAPTURE
#endif // Q_OS_WIN

namespace DHCaptureProtection {
namespace {

[[nodiscard]] QString SettingKey() {
	return u"screen_capture_protection"_q;
}

#ifdef Q_OS_WIN
void SetDwmFlag(HWND hwnd, DWORD attribute, bool value) {
	const auto flag = BOOL(value ? TRUE : FALSE);
	DwmSetWindowAttribute(hwnd, attribute, &flag, sizeof(flag));
}
#endif // Q_OS_WIN

void Apply(not_null<QWindow*> window, bool enabled) {
#ifdef Q_OS_WIN
	// Display affinity exists only for top-level windows,
	// native children are captured as a part of their top-level.
	if (!window->handle() || window->parent()) {
		return;
	}
	const auto hwnd = reinterpret_cast<HWND>(window->winId());
	if (!enabled) {
		SetWindowDisplayAffinity(hwnd, WDA_NONE);
	} else if (!SetWindowDisplayAffinity(hwnd, WDA_EXCLUDEFROMCAPTURE)) {
		// Before Windows 10 2004 the window is captured as a black area.
		if (!SetWindowDisplayAffinity(hwnd, WDA_MONITOR)) {
			LOG(("DH Capture Protection: "
				"SetWindowDisplayAffinity failed, error %1."
				).arg(GetLastError()));
		}
	}

	// Taskbar thumbnails, Alt+Tab and Peek are drawn by the shell from
	// the window content, not affected by the display affinity.
	// The main window draws its own static preview on top of this,
	// see Platform::MainWindow::setupPreviewPasscodeLock.
	SetDwmFlag(hwnd, DWMWA_FORCE_ICONIC_REPRESENTATION, enabled);
	SetDwmFlag(hwnd, DWMWA_DISALLOW_PEEK, enabled);
#endif // Q_OS_WIN
}

#ifdef Q_OS_WIN
// Windows that aren't QWindow: mini app (WebView2) hosts, system file
// dialogs, windows of other threads and libraries of the process.
void ApplyNative(HWND hwnd, bool enabled) {
	auto current = DWORD();
	if (GetWindowDisplayAffinity(hwnd, &current)) {
		const auto done = enabled
			? (current == WDA_EXCLUDEFROMCAPTURE || current == WDA_MONITOR)
			: (current == WDA_NONE);
		if (done) {
			return;
		}
	}
	if (!enabled) {
		SetWindowDisplayAffinity(hwnd, WDA_NONE);
	} else if (!SetWindowDisplayAffinity(hwnd, WDA_EXCLUDEFROMCAPTURE)) {
		SetWindowDisplayAffinity(hwnd, WDA_MONITOR);
	}
}

[[nodiscard]] bool IsTopLevel(HWND hwnd) {
	return hwnd && (GetAncestor(hwnd, GA_ROOT) == hwnd);
}

BOOL CALLBACK ApplyToOwnWindow(HWND hwnd, LPARAM enabled) {
	auto process = DWORD();
	GetWindowThreadProcessId(hwnd, &process);
	if (process == GetCurrentProcessId() && IsTopLevel(hwnd)) {
		ApplyNative(hwnd, enabled != 0);
	}
	return TRUE;
}

void CALLBACK WindowEvent(
		HWINEVENTHOOK hook,
		DWORD event,
		HWND hwnd,
		LONG object,
		LONG child,
		DWORD thread,
		DWORD time) {
	constexpr auto kWindowObject = LONG(0); // OBJID_WINDOW
	constexpr auto kSelf = LONG(0); // CHILDID_SELF
	if ((event == EVENT_OBJECT_CREATE || event == EVENT_OBJECT_SHOW)
		&& object == kWindowObject
		&& child == kSelf
		&& IsTopLevel(hwnd)) {
		ApplyNative(hwnd, true);
	}
}

// Every top-level window of the process, as soon as it is created
// or shown, by any thread. Delivered on this thread, out of context.
HWINEVENTHOOK WindowsHook = nullptr;

void WatchNativeWindows(bool watch) {
	if (watch && !WindowsHook) {
		WindowsHook = SetWinEventHook(
			EVENT_OBJECT_CREATE,
			EVENT_OBJECT_SHOW,
			nullptr,
			WindowEvent,
			GetCurrentProcessId(),
			0,
			WINEVENT_OUTOFCONTEXT);
		if (!WindowsHook) {
			LOG(("DH Capture Protection: SetWinEventHook failed, "
				"error %1.").arg(GetLastError()));
		}
	} else if (!watch && WindowsHook) {
		UnhookWinEvent(WindowsHook);
		WindowsHook = nullptr;
	}
}
#endif // Q_OS_WIN

void ApplyToAll(bool enabled) {
	for (const auto window : QGuiApplication::allWindows()) {
		Apply(window, enabled);
	}
#ifdef Q_OS_WIN
	WatchNativeWindows(enabled);
	EnumWindows(ApplyToOwnWindow, enabled ? 1 : 0);
#endif // Q_OS_WIN
}

void DisconnectAccessibilityClients() {
#ifdef Q_OS_WIN
	// Readers connected before the protection keep their providers,
	// let them go. The library is loaded only if a reader connected.
	const auto library = GetModuleHandleW(L"UIAutomationCore.dll");
	if (!library) {
		return;
	}
	using Method = HRESULT(WINAPI*)();
	const auto method = reinterpret_cast<Method>(
		GetProcAddress(library, "UiaDisconnectAllProviders"));
	if (method) {
		method();
	}
#endif // Q_OS_WIN
}

class Protector final
	: public QObject
	, public QAbstractNativeEventFilter {
public:
	explicit Protector(QObject *parent)
	: QObject(parent)
	, _active(Active()) {
		ApplyToAll(_active);
		if (_active) {
			DisconnectAccessibilityClients();
		}

		// Subscribed before any window, so the windows that refine
		// the defaults from ApplyToAll() get the change after it.
		DHSettings::JsonSettings::Events(
			SettingKey()
		) | rpl::start_with_next([=](const QString &) {
			const auto active = Active();
			if (_active == active) {
				return; // Set() without a change.
			}
			_active = active;
			ApplyToAll(active);
			if (active) {
				DisconnectAccessibilityClients();
			}

			auto &notifications = Core::App().notifications();
			if (active) {
				// Toasts already in the Action Center can be captured.
				notifications.clearAllFast();
			}
			notifications.createManager();
		}, _lifetime);
	}

protected:
	bool eventFilter(QObject *object, QEvent *event) override {
		// This filter sees every event of the app: cheap checks first.
		const auto type = event->type();
		if (_active
			&& (type == QEvent::PlatformSurface
				|| type == QEvent::ParentChange)
			&& object->isWindowType()) {
			const auto created = (type == QEvent::ParentChange)
				|| (static_cast<QPlatformSurfaceEvent*>(
					event)->surfaceEventType()
						== QPlatformSurfaceEvent::SurfaceCreated);
			if (created) {
				// A native child that becomes top-level keeps its handle,
				// so it gets no new SurfaceCreated: catch it here.
				Apply(static_cast<QWindow*>(object), true);
			}
		}
		return QObject::eventFilter(object, event);
	}

	bool nativeEventFilter(
			const QByteArray &eventType,
			void *message,
			native_event_filter_result *result) override {
#ifdef Q_OS_WIN
		if (!_active) {
			return false;
		}
		const auto msg = static_cast<MSG*>(message);
		// PrintWindow() from other processes is already blank because
		// of the display affinity, it doesn't send WM_PRINT at all.
		switch (msg->message) {
		case WM_GETOBJECT: {
			// UI Automation and MSAA clients can read all the text
			// of the window without a single pixel: screen readers,
			// but also any program that wants the messages.
			constexpr auto kUiaRootObjectId = LONG(-25);
			constexpr auto kClientObjectId = LONG(-4); // OBJID_CLIENT
			const auto id = LONG(msg->lParam);
			if (id == kUiaRootObjectId || id == kClientObjectId) {
				if (result) {
					*result = 0;
				}
				return true;
			}
		} break;
		}
#endif // Q_OS_WIN
		return false;
	}

private:
	bool _active = false;
	rpl::lifetime _lifetime;

};

} // namespace

void Start() {
	if (!Supported()) {
		return;
	}
	static const auto protector = [] {
		const auto result = new Protector(qApp);
		qApp->installEventFilter(result);
		qApp->installNativeEventFilter(result);
		return result;
	}();
	Q_UNUSED(protector);
}

bool Supported() {
#ifdef Q_OS_WIN
	return true;
#else // Q_OS_WIN
	return false;
#endif // Q_OS_WIN
}

bool Active() {
	return Supported()
		&& DHSettings::JsonSettings::GetBool(SettingKey());
}

rpl::producer<bool> ActiveValue() {
	return rpl::single(
		Active()
	) | rpl::then(
		DHSettings::JsonSettings::Events(
			SettingKey()
		) | rpl::map([](const QString &) {
			return Active();
		})
	) | rpl::distinct_until_changed();
}

bool Toggle() {
	const auto enabled = !DHSettings::JsonSettings::GetBool(SettingKey());
	DHSettings::JsonSettings::Set(SettingKey(), enabled);
	DHSettings::JsonSettings::Write();
	return Active();
}

} // namespace DHCaptureProtection
