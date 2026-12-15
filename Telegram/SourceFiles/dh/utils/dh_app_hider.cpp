/*
This file is part of DHgram Desktop,
the unofficial desktop client based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/kaiwentan1006/FAG-DH/blob/main/LEGAL
*/

#include "dh/utils/dh_app_hider.h"

#include "dh/settings/dh_settings.h"

#include "base/flat_map.h"
#include "core/application.h"

#include <QtCore/QFileInfo>
#include <QtCore/QStringList>

#ifdef Q_OS_WIN
#include <windows.h>
#endif // Q_OS_WIN

namespace DHAppHider {
namespace {

using namespace DHSettings::JsonSettings;

[[nodiscard]] QString MasterKey() {
	return u"hide_programs"_q;
}

[[nodiscard]] QString ListKey() {
	return u"hidden_programs"_q;
}

// The list is saved as one newline-separated string, because the settings
// store keeps strings, not arrays.
[[nodiscard]] base::flat_set<QString> ParseList(const QString &value) {
	auto result = base::flat_set<QString>();
	for (const auto &part : value.split('\n', Qt::SkipEmptyParts)) {
		const auto exe = part.trimmed().toLower();
		if (!exe.isEmpty()) {
			result.emplace(exe);
		}
	}
	return result;
}

[[nodiscard]] QString JoinList(const base::flat_set<QString> &programs) {
	auto parts = QStringList();
	parts.reserve(programs.size());
	for (const auto &exe : programs) {
		parts.push_back(exe);
	}
	return parts.join('\n');
}

#ifdef Q_OS_WIN

[[nodiscard]] QString ExeOfProcess(DWORD processId) {
	if (!processId) {
		return QString();
	}
	const auto process = OpenProcess(
		PROCESS_QUERY_LIMITED_INFORMATION,
		FALSE,
		processId);
	if (!process) {
		// Elevated or protected processes can't be read by us: skipped.
		return QString();
	}
	auto buffer = std::array<wchar_t, MAX_PATH>{};
	auto size = DWORD(buffer.size());
	auto result = QString();
	if (QueryFullProcessImageNameW(process, 0, buffer.data(), &size)) {
		result = QFileInfo(
			QString::fromWCharArray(buffer.data(), size)).fileName().toLower();
	}
	CloseHandle(process);
	return result;
}

[[nodiscard]] bool IsTopLevel(HWND hwnd) {
	return hwnd && (GetAncestor(hwnd, GA_ROOT) == hwnd);
}

// A window that stands for a program in the task switcher: the kind the
// user means by "a running program". Skips tool windows and owned popups.
[[nodiscard]] bool IsAppWindow(HWND hwnd) {
	if (!IsWindowVisible(hwnd) || !IsTopLevel(hwnd) || GetWindow(hwnd, GW_OWNER)) {
		return false;
	}
	const auto exStyle = GetWindowLongW(hwnd, GWL_EXSTYLE);
	if (exStyle & WS_EX_TOOLWINDOW) {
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

struct Collector {
	DWORD ownProcess = 0;
	base::flat_map<QString, QString> byExe; // exe -> first title
};

BOOL CALLBACK CollectWindow(HWND hwnd, LPARAM param) {
	const auto collector = reinterpret_cast<Collector*>(param);
	auto process = DWORD();
	GetWindowThreadProcessId(hwnd, &process);
	if (process == collector->ownProcess || !IsAppWindow(hwnd)) {
		return TRUE;
	}
	const auto exe = ExeOfProcess(process);
	if (exe.isEmpty() || collector->byExe.contains(exe)) {
		return TRUE;
	}
	collector->byExe.emplace(exe, TitleOf(hwnd));
	return TRUE;
}

class Manager final {
public:
	Manager()
	: _engaged(GetBool(MasterKey())) {
		Events(MasterKey()) | rpl::start_with_next([=](const QString &) {
			// Turning the "while DHgram is open" setting on or off also
			// sets whether we hide right now.
			_engaged = GetBool(MasterKey());
			refresh();
		}, _lifetime);
		Events(ListKey()) | rpl::start_with_next([=](const QString &) {
			if (_active) {
				applyHiding();
			}
		}, _lifetime);
	}

	~Manager() {
		deactivate();
	}

	void refresh() {
		const auto active = _engaged
			&& Core::IsAppLaunched()
			&& !Core::Quitting();
		if (active == _active) {
			return;
		}
		if (active) {
			activate();
		} else {
			deactivate();
		}
	}

	void reapply() {
		if (_active) {
			applyHiding();
		}
	}

	bool toggle() {
		setEngaged(!_engaged);
		return _engaged;
	}

	void setEngaged(bool engaged) {
		if (_engaged != engaged) {
			_engaged = engaged;
			refresh();
		}
	}

	[[nodiscard]] bool hiding() const {
		return _active;
	}

private:
	static void CALLBACK WindowShown(
			HWINEVENTHOOK hook,
			DWORD event,
			HWND hwnd,
			LONG object,
			LONG child,
			DWORD thread,
			DWORD time);

	void activate() {
		_active = true;
		// A window of a chosen program that opens later is hidden too.
		_hook = SetWinEventHook(
			EVENT_OBJECT_SHOW,
			EVENT_OBJECT_SHOW,
			nullptr,
			&Manager::WindowShown,
			0,
			0,
			WINEVENT_OUTOFCONTEXT);
		applyHiding();
	}

	void deactivate() {
		if (_hook) {
			UnhookWinEvent(_hook);
			_hook = nullptr;
		}
		restoreAll();
		_active = false;
	}

	void applyHiding() {
		_chosen = Chosen();
		EnumWindows([](HWND hwnd, LPARAM param) -> BOOL {
			reinterpret_cast<Manager*>(param)->hideIfChosen(hwnd);
			return TRUE;
		}, reinterpret_cast<LPARAM>(this));
	}

	void hideIfChosen(HWND hwnd) {
		if (!_active || !IsAppWindow(hwnd)) {
			return;
		}
		auto process = DWORD();
		GetWindowThreadProcessId(hwnd, &process);
		if (process == GetCurrentProcessId()) {
			return;
		}
		if (_chosen.contains(ExeOfProcess(process))) {
			if (ShowWindow(hwnd, SW_HIDE)) {
				// Only the windows we hid are shown again, so a window
				// the program hid itself stays hidden.
				_hidden.emplace(hwnd);
			}
		}
	}

	void restoreAll() {
		for (const auto hwnd : _hidden) {
			if (IsWindow(hwnd)) {
				ShowWindow(hwnd, SW_SHOW);
			}
		}
		_hidden.clear();
	}

	bool _engaged = false;
	bool _active = false;
	HWINEVENTHOOK _hook = nullptr;
	base::flat_set<QString> _chosen;
	base::flat_set<HWND> _hidden;
	rpl::lifetime _lifetime;

};

Manager *Instance = nullptr;

void Manager::WindowShown(
		HWINEVENTHOOK hook,
		DWORD event,
		HWND hwnd,
		LONG object,
		LONG child,
		DWORD thread,
		DWORD time) {
	constexpr auto kWindowObject = LONG(0); // OBJID_WINDOW
	constexpr auto kSelf = LONG(0); // CHILDID_SELF
	if (Instance && object == kWindowObject && child == kSelf) {
		Instance->hideIfChosen(hwnd);
	}
}

#endif // Q_OS_WIN

} // namespace

void Start() {
#ifdef Q_OS_WIN
	if (!Instance) {
		Instance = new Manager();
	}
	Instance->refresh();
#endif // Q_OS_WIN
}

void Finish() {
#ifdef Q_OS_WIN
	// Every hidden window is shown again before the app goes away.
	delete Instance;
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

std::vector<Program> RunningPrograms() {
	auto result = std::vector<Program>();
#ifdef Q_OS_WIN
	auto collector = Collector{ .ownProcess = GetCurrentProcessId() };
	EnumWindows(&CollectWindow, reinterpret_cast<LPARAM>(&collector));
	result.reserve(collector.byExe.size());
	for (const auto &[exe, title] : collector.byExe) {
		result.push_back({ .exe = exe, .title = title });
	}
#endif // Q_OS_WIN
	return result;
}

base::flat_set<QString> Chosen() {
	return ParseList(GetString(ListKey()));
}

void SetChosen(const base::flat_set<QString> &programs) {
	Set(ListKey(), JoinList(programs));
	Write();
#ifdef Q_OS_WIN
	if (Instance) {
		Instance->reapply();
	}
#endif // Q_OS_WIN
}

bool Toggle() {
#ifdef Q_OS_WIN
	if (!Instance) {
		Instance = new Manager();
	}
	return Instance->toggle();
#else // Q_OS_WIN
	return false;
#endif // Q_OS_WIN
}

void SetEngaged(bool engaged) {
#ifdef Q_OS_WIN
	if (!Instance) {
		Instance = new Manager();
	}
	Instance->setEngaged(engaged);
#endif // Q_OS_WIN
}

bool Hiding() {
#ifdef Q_OS_WIN
	return Instance && Instance->hiding();
#else // Q_OS_WIN
	return false;
#endif // Q_OS_WIN
}

} // namespace DHAppHider
