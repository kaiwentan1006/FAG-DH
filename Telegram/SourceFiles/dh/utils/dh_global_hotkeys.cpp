/*
This file is part of DHgram Desktop,
the unofficial desktop client based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/kaiwentan1006/FAG-DH/blob/main/LEGAL
*/

#include "dh/utils/dh_global_hotkeys.h"

#include "dh/lang/dh_lang.h"
#include "dh/settings/dh_settings.h"
#include "dh/utils/dh_capture_protection.h"
#include "dh/utils/dh_privacy.h"
#include "dh/utils/dh_app_hider.h"

#include "base/flat_map.h"
#include "base/invoke_queued.h"
#include "core/application.h"
#include "mainwindow.h"
#include "window/window_controller.h"

#include <QtGui/QGuiApplication>
#include <QtGui/QKeySequence>

#ifdef Q_OS_WIN
#include <windows.h>
#endif // Q_OS_WIN

namespace DHGlobalHotkeys {
namespace {

struct Combination {
	Qt::Key key = Qt::Key(0);
	Qt::KeyboardModifiers modifiers;
};

[[nodiscard]] std::optional<Combination> Parse(const QString &sequence) {
	const auto trimmed = sequence.trimmed();
	if (trimmed.isEmpty()) {
		return std::nullopt;
	}
	const auto parsed = QKeySequence::fromString(
		trimmed,
		QKeySequence::PortableText);
	if (parsed.count() != 1) {
		return std::nullopt;
	}
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
	const auto combination = parsed[0];
	const auto result = Combination{
		.key = combination.key(),
		.modifiers = combination.keyboardModifiers(),
	};
#else // Qt >= 6.0.0
	const auto value = parsed[0];
	const auto result = Combination{
		.key = Qt::Key(value & ~Qt::KeyboardModifierMask),
		.modifiers = Qt::KeyboardModifiers(value & Qt::KeyboardModifierMask),
	};
#endif // Qt < 6.0.0
	if (!result.key || result.key == Qt::Key_unknown) {
		return std::nullopt;
	}
	return result;
}

[[nodiscard]] bool IsFunctionKey(Qt::Key key) {
	return (key >= Qt::Key_F1 && key <= Qt::Key_F24);
}

[[nodiscard]] bool HasCommandModifier(Qt::KeyboardModifiers modifiers) {
	return (modifiers
		& (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier));
}

#ifdef Q_OS_WIN

constexpr auto kWindowClass = L"DHgramGlobalHotkeys";

void ToggleWindow() {
	const auto window = Core::App().activePrimaryWindow();
	if (!window) {
		return;
	}
	const auto widget = window->widget();
	const auto shown = !widget->isHidden()
		&& !widget->isMinimized()
		&& (QGuiApplication::applicationState() == Qt::ApplicationActive);
	if (!shown) {
		widget->showFromTray();
		return;
	}
	Core::App().hideMediaView();
	// Without a tray icon there would be no way back but the shortcut.
	if (!widget->minimizeToTray()) {
		widget->setWindowState(widget->windowState() | Qt::WindowMinimized);
	}
}

void ToggleCaptureProtection() {
	const auto active = DHCaptureProtection::Toggle();
	const auto window = Core::App().activePrimaryWindow();
	if (window
		&& !window->widget()->isHidden()
		&& !window->widget()->isMinimized()) {
		window->showToast(DHlang::Translate(active
			? u"dh_screen_capture_protection_on"_q
			: u"dh_screen_capture_protection_off"_q));
	}
}

void ToggleHidePrograms() {
	const auto hiding = DHAppHider::Toggle();
	const auto window = Core::App().activePrimaryWindow();
	if (window
		&& !window->widget()->isHidden()
		&& !window->widget()->isMinimized()) {
		window->showToast(DHlang::Translate(hiding
			? u"dh_hide_programs_on"_q
			: u"dh_hide_programs_off"_q));
	}
}

struct NativeCombination {
	UINT key = 0;
	UINT modifiers = 0;
};

[[nodiscard]] UINT NumpadKey(Qt::Key key) {
	if (key >= Qt::Key_0 && key <= Qt::Key_9) {
		return VK_NUMPAD0 + UINT(key - Qt::Key_0);
	}
	switch (key) {
	case Qt::Key_Asterisk: return VK_MULTIPLY;
	case Qt::Key_Plus: return VK_ADD;
	case Qt::Key_Minus: return VK_SUBTRACT;
	case Qt::Key_Period: return VK_DECIMAL;
	case Qt::Key_Slash: return VK_DIVIDE;
	case Qt::Key_Enter:
	case Qt::Key_Return: return VK_RETURN;
	default: return 0;
	}
}

[[nodiscard]] UINT SpecialKey(Qt::Key key) {
	if (IsFunctionKey(key)) {
		return VK_F1 + UINT(key - Qt::Key_F1);
	}
	switch (key) {
	case Qt::Key_Space: return VK_SPACE;
	case Qt::Key_Return:
	case Qt::Key_Enter: return VK_RETURN;
	case Qt::Key_Tab: return VK_TAB;
	case Qt::Key_Escape: return VK_ESCAPE;
	case Qt::Key_Backspace: return VK_BACK;
	case Qt::Key_Insert: return VK_INSERT;
	case Qt::Key_Delete: return VK_DELETE;
	case Qt::Key_Home: return VK_HOME;
	case Qt::Key_End: return VK_END;
	case Qt::Key_PageUp: return VK_PRIOR;
	case Qt::Key_PageDown: return VK_NEXT;
	case Qt::Key_Left: return VK_LEFT;
	case Qt::Key_Right: return VK_RIGHT;
	case Qt::Key_Up: return VK_UP;
	case Qt::Key_Down: return VK_DOWN;
	case Qt::Key_Pause: return VK_PAUSE;
	case Qt::Key_Print: return VK_SNAPSHOT;
	default: return 0;
	}
}

[[nodiscard]] std::optional<NativeCombination> ToNative(
		Combination combination) {
	const auto key = combination.key;
	auto modifiers = combination.modifiers;
	auto result = NativeCombination();
	if (modifiers & Qt::KeypadModifier) {
		result.key = NumpadKey(key);
	} else if (key >= Qt::Key_A && key <= Qt::Key_Z) {
		// Virtual key codes of letters and digits are their ASCII codes,
		// whatever keyboard layout is active.
		result.key = UINT('A') + UINT(key - Qt::Key_A);
	} else if (key >= Qt::Key_0 && key <= Qt::Key_9) {
		result.key = UINT('0') + UINT(key - Qt::Key_0);
	} else if (const auto special = SpecialKey(key)) {
		result.key = special;
	} else if (key > Qt::Key_Space && key <= Qt::Key_AsciiTilde) {
		// Punctuation depends on the layout: ask it, including the Shift
		// the character may need, "!" is Shift+1 on the US layout.
		const auto scanned = VkKeyScanW(wchar_t(key));
		if (scanned == -1) {
			return std::nullopt;
		}
		const auto shiftState = HIBYTE(scanned);
		if (shiftState & ~1) {
			// Needs Ctrl or Alt (AltGr), can't be a separate shortcut.
			return std::nullopt;
		} else if (shiftState & 1) {
			modifiers |= Qt::ShiftModifier;
		}
		result.key = LOBYTE(scanned);
	}
	if (!result.key) {
		return std::nullopt;
	}
	result.modifiers = MOD_NOREPEAT;
	if (modifiers & Qt::ShiftModifier) {
		result.modifiers |= MOD_SHIFT;
	}
	if (modifiers & Qt::ControlModifier) {
		result.modifiers |= MOD_CONTROL;
	}
	if (modifiers & Qt::AltModifier) {
		result.modifiers |= MOD_ALT;
	}
	if (modifiers & Qt::MetaModifier) {
		result.modifiers |= MOD_WIN;
	}
	return result;
}

class Registrar final {
public:
	Registrar();
	~Registrar();

	void add(int id, const Action &action);
	void fire(int id);

	[[nodiscard]] Status status(const QString &settingKey) const;
	[[nodiscard]] rpl::producer<> changes() const;

private:
	struct Entry {
		Action action;
		Status status = Status::Off;
		bool registered = false;
	};

	static LRESULT CALLBACK Procedure(
		HWND hwnd,
		UINT message,
		WPARAM wParam,
		LPARAM lParam);

	void update(int id);

	HWND _hwnd = nullptr;
	base::flat_map<int, Entry> _entries;
	rpl::event_stream<> _changes;
	rpl::lifetime _lifetime;

};

std::unique_ptr<Registrar> Instance;

Registrar::Registrar() {
	const auto instance = GetModuleHandleW(nullptr);
	auto windowClass = WNDCLASSEXW{ sizeof(WNDCLASSEXW) };
	windowClass.lpfnWndProc = Procedure;
	windowClass.hInstance = instance;
	windowClass.lpszClassName = kWindowClass;
	if (!RegisterClassExW(&windowClass)
		&& GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
		LOG(("DH Global Hotkeys: RegisterClassEx failed, error %1."
			).arg(GetLastError()));
		return;
	}
	// A message-only window gets the hotkeys from any message loop,
	// including the modal ones of menus and window moving.
	_hwnd = CreateWindowExW(
		0,
		kWindowClass,
		L"",
		0,
		0,
		0,
		0,
		0,
		HWND_MESSAGE,
		nullptr,
		instance,
		nullptr);
	if (!_hwnd) {
		LOG(("DH Global Hotkeys: CreateWindowEx failed, error %1."
			).arg(GetLastError()));
	}
}

Registrar::~Registrar() {
	_lifetime.destroy();
	if (!_hwnd) {
		return;
	}
	// Release the combinations right away, a restarted instance
	// may want to register them before this process is gone.
	for (const auto &[id, entry] : _entries) {
		if (entry.registered) {
			UnregisterHotKey(_hwnd, id);
		}
	}
	DestroyWindow(_hwnd);
}

void Registrar::add(int id, const Action &action) {
	_entries[id] = Entry{ .action = action };
	update(id);
	DHSettings::JsonSettings::Events(
		action.settingKey
	) | rpl::start_with_next([=](const QString &) {
		update(id);
	}, _lifetime);
}

void Registrar::update(int id) {
	const auto i = _entries.find(id);
	if (i == end(_entries)) {
		return;
	}
	auto &entry = i->second;
	if (entry.registered) {
		UnregisterHotKey(_hwnd, id);
		entry.registered = false;
	}
	const auto sequence = DHSettings::JsonSettings::GetString(
		entry.action.settingKey).trimmed();
	const auto combination = IsValid(sequence)
		? ToNative(*Parse(sequence))
		: std::nullopt;
	if (sequence.isEmpty()) {
		entry.status = Status::Off;
	} else if (!combination) {
		entry.status = Status::Invalid;
		LOG(("DH Global Hotkeys: Can't use '%1' for %2."
			).arg(sequence, entry.action.settingKey));
	} else if (!_hwnd) {
		entry.status = Status::Unavailable;
	} else if (RegisterHotKey(
			_hwnd,
			id,
			combination->modifiers,
			combination->key)) {
		entry.registered = true;
		entry.status = Status::Active;
	} else {
		// Another app or another action already owns the combination.
		entry.status = Status::Unavailable;
		LOG(("DH Global Hotkeys: RegisterHotKey '%1' failed, error %2."
			).arg(sequence).arg(GetLastError()));
	}
	_changes.fire({});
}

void Registrar::fire(int id) {
	const auto i = _entries.find(id);
	if (i == end(_entries) || !i->second.action.callback) {
		return;
	} else if (!Core::IsAppLaunched() || Core::Quitting()) {
		return;
	} else if (!i->second.action.whileLocked
		&& Core::App().passcodeLocked()) {
		return;
	}
	i->second.action.callback();
}

Status Registrar::status(const QString &settingKey) const {
	for (const auto &[id, entry] : _entries) {
		if (entry.action.settingKey == settingKey) {
			return entry.status;
		}
	}
	return Status::Off;
}

rpl::producer<> Registrar::changes() const {
	return _changes.events();
}

LRESULT CALLBACK Registrar::Procedure(
		HWND hwnd,
		UINT message,
		WPARAM wParam,
		LPARAM lParam) {
	if (message == WM_HOTKEY) {
		const auto id = int(wParam);
		// Leave the native callback before touching the windows,
		// the registrar may be gone by the time this runs.
		InvokeQueued(qApp, [=] {
			if (Instance) {
				Instance->fire(id);
			}
		});
		return 0;
	}
	return DefWindowProcW(hwnd, message, wParam, lParam);
}

#endif // Q_OS_WIN

} // namespace

const std::vector<Action> &Actions() {
#ifdef Q_OS_WIN
	static const auto result = std::vector<Action>{
		{
			.settingKey = u"toggle_window_hotkey"_q,
			.langKey = u"dh_global_shortcut_toggle_window"_q,
			.callback = ToggleWindow,
			// Showing the window shows the passcode lock, that is fine.
			.whileLocked = true,
		},
		{
			.settingKey = u"toggle_screen_capture_protection_hotkey"_q,
			.langKey = u"dh_global_shortcut_toggle_capture_protection"_q,
			.callback = ToggleCaptureProtection,
		},
		{
			.settingKey = u"toggle_hide_programs_hotkey"_q,
			.langKey = u"dh_global_shortcut_toggle_hide_programs"_q,
			.callback = ToggleHidePrograms,
		},
		{
			.settingKey = u"panic_hotkey"_q,
			.langKey = u"dh_global_shortcut_panic"_q,
			.callback = DHPrivacy::Panic,
			// Hides the windows even when they show the passcode lock.
			.whileLocked = true,
		},
	};
#else // Q_OS_WIN
	static const auto result = std::vector<Action>();
#endif // Q_OS_WIN
	return result;
}

void Start() {
#ifdef Q_OS_WIN
	if (Instance) {
		return;
	}
	Instance = std::make_unique<Registrar>();
	const auto &actions = Actions();
	for (auto i = 0; i != int(actions.size()); ++i) {
		Instance->add(i + 1, actions[i]);
	}
#endif // Q_OS_WIN
}

void Finish() {
#ifdef Q_OS_WIN
	Instance = nullptr;
#endif // Q_OS_WIN
}

bool Supported() {
#ifdef Q_OS_WIN
	return true;
#else // Q_OS_WIN
	return false;
#endif // Q_OS_WIN
}

Status CurrentStatus(const QString &settingKey) {
#ifdef Q_OS_WIN
	return Instance ? Instance->status(settingKey) : Status::Off;
#else // Q_OS_WIN
	return Status::Off;
#endif // Q_OS_WIN
}

rpl::producer<> StatusChanges() {
#ifdef Q_OS_WIN
	return Instance ? Instance->changes() : rpl::never<>();
#else // Q_OS_WIN
	return rpl::never<>();
#endif // Q_OS_WIN
}

bool IsValid(const QString &sequence) {
	const auto combination = Parse(sequence);
	if (!combination) {
		return false;
	} else if (!IsFunctionKey(combination->key)
		&& !HasCommandModifier(combination->modifiers)) {
		return false;
	}
#ifdef Q_OS_WIN
	return ToNative(*combination).has_value();
#else // Q_OS_WIN
	return true;
#endif // Q_OS_WIN
}

QString ReadableText(const QString &sequence) {
	return Parse(sequence)
		? QKeySequence::fromString(
			sequence.trimmed(),
			QKeySequence::PortableText).toString(QKeySequence::NativeText)
		: sequence.trimmed().isEmpty()
		? DHlang::Translate(u"dh_global_shortcut_off"_q)
		: sequence.trimmed();
}

QString StatusText(const QString &settingKey) {
	const auto sequence = DHSettings::JsonSettings::GetString(settingKey);
	const auto text = ReadableText(sequence);
	const auto problem = ProblemText(settingKey);
	return problem.isEmpty() ? text : u"%1 (%2)"_q.arg(text, problem);
}

QString ProblemText(const QString &settingKey) {
	switch (CurrentStatus(settingKey)) {
	case Status::Invalid:
		return DHlang::Translate(u"dh_global_shortcut_invalid"_q);
	case Status::Unavailable:
		return DHlang::Translate(u"dh_global_shortcut_unavailable"_q);
	case Status::Off:
	case Status::Active:
		break;
	}
	return QString();
}

} // namespace DHGlobalHotkeys
