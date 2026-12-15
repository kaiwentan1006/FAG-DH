/*
This file is part of DHgram Desktop,
the unofficial desktop client based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/kaiwentan1006/FAG-DH/blob/main/LEGAL
*/

#include "dh/utils/dh_privacy.h"

#include "dh/lang/dh_lang.h"
#include "dh/settings/dh_settings.h"
#include "dh/utils/dh_app_hider.h"

#include "base/invoke_queued.h"
#include "base/timer.h"
#include "core/application.h"
#include "main/main_domain.h"
#include "mainwindow.h"
#include "storage/storage_domain.h"
#include "ui/painter.h"
#include "ui/rp_widget.h"
#include "window/window_controller.h"
#include "styles/style_basic.h"

#include <QtCore/QMimeData>
#include <QtGui/QClipboard>
#include <QtGui/QGuiApplication>
#include <QtGui/qevent.h>
#include <QtWidgets/QApplication>

#ifdef Q_OS_WIN
#include <windows.h>
#include <ole2.h>

#if __has_include(<QtGui/qwindowsmimeconverter.h>)
#include <QtGui/qwindowsmimeconverter.h>
#define DH_PRIVATE_CLIPBOARD_FORMATS
#endif // __has_include(<QtGui/qwindowsmimeconverter.h>)
#endif // Q_OS_WIN

namespace DHPrivacy {
namespace {

using namespace DHSettings::JsonSettings;

[[nodiscard]] bool Enabled(const QString &key) {
	return GetBool(key);
}

[[nodiscard]] bool CanAutoLock() {
	return Core::IsAppLaunched()
		&& !Core::Quitting()
		&& HasPasscode()
		&& !Core::App().passcodeLocked();
}

void LockNow() {
	if (CanAutoLock()) {
		Core::App().lockByPasscode();
	}
}

void ForEachMainWindow(Fn<void(not_null<::MainWindow*>)> callback) {
	// Qt signals keep coming while the windows are being destroyed.
	if (!Core::IsAppLaunched() || Core::Quitting()) {
		return;
	}
	for (const auto widget : QApplication::topLevelWidgets()) {
		const auto window = Core::App().findWindow(widget);
		if (window && window->widget().get() == widget) {
			callback(window->widget());
		}
	}
}

void ClearOwnedClipboard() {
	const auto clipboard = QGuiApplication::clipboard();
	if (clipboard && clipboard->ownsClipboard()) {
		clipboard->clear();
	}
}

// Locks only when no main window is left on the screen: closing one of
// several windows or minimizing a separate chat window doesn't lock.
void LockIfAllHidden() {
	auto shown = false;
	ForEachMainWindow([&](not_null<::MainWindow*> window) {
		if (window->isVisible()
			&& !(window->windowState() & Qt::WindowMinimized)) {
			shown = true;
		}
	});
	if (!shown) {
		LockNow();
	}
}

[[nodiscard]] bool AppIsInForeground() {
#ifdef Q_OS_WIN
	// Not the Qt application state: it is "inactive" as well while
	// a mini app (WebView2) or a system file dialog has the focus.
	auto process = DWORD();
	GetWindowThreadProcessId(GetForegroundWindow(), &process);
	return (process == GetCurrentProcessId());
#else // Q_OS_WIN
	return (QGuiApplication::applicationState() == Qt::ApplicationActive);
#endif // Q_OS_WIN
}

#ifdef Q_OS_WIN

// The names Qt gives to the native Windows clipboard formats.
[[nodiscard]] QString NativeFormat(const char *name) {
	return u"application/x-qt-windows-mime;value=\""_q
		+ QString::fromLatin1(name)
		+ '"';
}

[[nodiscard]] QByteArray DwordBytes(quint32 value) {
	return QByteArray(reinterpret_cast<const char*>(&value), sizeof(value));
}

// For Qt builds without QWindowsMimeConverter (before 6.5, the default
// Qt 5 build): the copy is replaced right away by the same content with
// the private formats. Windows puts a copy to the history later than
// that, tested: 0 of 20 copies reached it.
void ResendPrivate(not_null<QClipboard*> clipboard) {
	const auto source = clipboard->mimeData();
	const auto marker = NativeFormat("CanIncludeInClipboardHistory");
	if (!source || source->hasFormat(marker)) {
		return;
	}
	auto copy = std::make_unique<QMimeData>();
	const auto native = u"application/x-qt-windows-mime"_q;
	for (const auto &format : source->formats()) {
		if (format != u"application/x-qt-image"_q
			&& !format.startsWith(native)) {
			copy->setData(format, source->data(format));
		}
	}
	if (source->hasImage()) {
		copy->setImageData(source->imageData());
	}
	copy->setData(
		NativeFormat("ExcludeClipboardContentFromMonitorProcessing"),
		DwordBytes(1));
	copy->setData(marker, DwordBytes(0));
	copy->setData(NativeFormat("CanUploadToCloudClipboard"), DwordBytes(0));
	clipboard->setMimeData(copy.release());
}

#endif // Q_OS_WIN

#ifdef DH_PRIVATE_CLIPBOARD_FORMATS

// Adds the formats Windows checks before it puts the clipboard content
// to the history (Win+V), syncs it to other devices or tells the
// clipboard monitors about it. They are offered with every copy and
// drag from the app, so they are there at the moment of the copy.
class PrivateFormats final : public QWindowsMimeConverter {
public:
	PrivateFormats()
	: _exclude(Register(L"ExcludeClipboardContentFromMonitorProcessing"))
	, _history(Register(L"CanIncludeInClipboardHistory"))
	, _cloud(Register(L"CanUploadToCloudClipboard")) {
	}

	bool canConvertFromMime(
			const FORMATETC &formatetc,
			const QMimeData *mimeData) const override {
		return mimeData
			&& Enabled(u"clipboard_private"_q)
			&& (formatetc.tymed & TYMED_HGLOBAL)
			&& ours(formatetc.cfFormat);
	}

	bool convertFromMime(
			const FORMATETC &formatetc,
			const QMimeData *mimeData,
			STGMEDIUM *pmedium) const override {
		if (!pmedium || !canConvertFromMime(formatetc, mimeData)) {
			return false;
		}
		// The history and cloud formats need a DWORD 0 to say "no",
		// the monitoring one is checked only for the presence.
		const auto value = DWORD(formatetc.cfFormat == _exclude ? 1 : 0);
		const auto global = GlobalAlloc(GMEM_MOVEABLE, sizeof(DWORD));
		if (!global) {
			return false;
		}
		const auto data = static_cast<DWORD*>(GlobalLock(global));
		if (!data) {
			GlobalFree(global);
			return false;
		}
		*data = value;
		GlobalUnlock(global);
		pmedium->tymed = TYMED_HGLOBAL;
		pmedium->hGlobal = global;
		pmedium->pUnkForRelease = nullptr;
		return true;
	}

	QList<FORMATETC> formatsForMime(
			const QString &mimeType,
			const QMimeData *mimeData) const override {
		// Asked for every format of the data: answer once, for the first.
		if (!mimeData
			|| !Enabled(u"clipboard_private"_q)
			|| mimeData->formats().value(0) != mimeType) {
			return {};
		}
		auto result = QList<FORMATETC>();
		for (const auto format : { _exclude, _history, _cloud }) {
			if (format) {
				result.push_back(Format(format));
			}
		}
		return result;
	}

	bool canConvertToMime(
			const QString &mimeType,
			IDataObject *pDataObj) const override {
		return false;
	}

	QVariant convertToMime(
			const QString &mimeType,
			IDataObject *pDataObj,
			QMetaType preferredType) const override {
		return QVariant();
	}

	QString mimeForFormat(const FORMATETC &formatetc) const override {
		return QString();
	}

private:
	[[nodiscard]] static UINT Register(const wchar_t *name) {
		return RegisterClipboardFormatW(name);
	}

	[[nodiscard]] static FORMATETC Format(UINT format) {
		auto result = FORMATETC();
		result.cfFormat = CLIPFORMAT(format);
		result.ptd = nullptr;
		result.dwAspect = DVASPECT_CONTENT;
		result.lindex = -1;
		result.tymed = TYMED_HGLOBAL;
		return result;
	}

	[[nodiscard]] bool ours(UINT format) const {
		return format
			&& (format == _exclude
				|| format == _history
				|| format == _cloud);
	}

	const UINT _exclude = 0;
	const UINT _history = 0;
	const UINT _cloud = 0;

};

#endif // DH_PRIVATE_CLIPBOARD_FORMATS

[[nodiscard]] QString CurtainName() {
	return u"dh_privacy_curtain"_q;
}

class Curtain final : public Ui::RpWidget {
public:
	explicit Curtain(not_null<QWidget*> parent) : RpWidget(parent) {
		// Found by the name: RpWidget has no meta object of its own,
		// findChild<Curtain*> would return any child.
		setObjectName(CurtainName());
		setAttribute(Qt::WA_OpaquePaintEvent);
	}

protected:
	void paintEvent(QPaintEvent *e) override {
		auto p = QPainter(this);
		p.fillRect(e->rect(), st::windowBg);
		p.setFont(st::semiboldFont);
		p.setPen(st::windowSubTextFg);
		p.drawText(
			rect(),
			DHlang::Translate(u"dh_privacy_curtain_text"_q),
			style::al_center);
	}

	void mousePressEvent(QMouseEvent *e) override {
		// The click that brings the window back doesn't reach the content.
		e->accept();
	}

};

class Guard;
Guard *Instance = nullptr;

class Guard final : public QObject {
public:
	explicit Guard(QObject *parent) : QObject(parent) {
		_clearTimer.setCallback(ClearOwnedClipboard);

		if (const auto clipboard = QGuiApplication::clipboard()) {
			connect(clipboard, &QClipboard::dataChanged, this, [=] {
				clipboardChanged();
			});
		}

		connect(
			qApp,
			&QGuiApplication::applicationStateChanged,
			this,
			[=] { refreshCurtains(); });
		Events(
			u"privacy_curtain"_q
		) | rpl::start_with_next([=](const QString &) {
			watchForeground(Enabled(u"privacy_curtain"_q));
			refreshCurtains();
		}, _lifetime);
		watchForeground(Enabled(u"privacy_curtain"_q));
		Events(
			u"clipboard_clear_seconds"_q
		) | rpl::start_with_next([=](const QString &) {
			if (GetInt(u"clipboard_clear_seconds"_q) <= 0) {
				_clearTimer.cancel();
			}
		}, _lifetime);
	}

	void panic() {
		LockNow();
		Core::App().hideMediaView();
		ForEachMainWindow([](not_null<::MainWindow*> widget) {
			// Without a tray icon there is no way back but minimized.
			if (!widget->minimizeToTray()) {
				widget->setWindowState(
					widget->windowState() | Qt::WindowMinimized);
			}
		});
		// Also hide the windows of the chosen other programs.
		DHAppHider::SetEngaged(true);
		_clearTimer.cancel();
		ClearOwnedClipboard();
	}

protected:
	bool eventFilter(QObject *object, QEvent *event) override {
		// This filter sees every event of the app: cheap checks first.
		const auto type = event->type();
		if ((type == QEvent::WindowStateChange || type == QEvent::Hide)
			&& object->isWidgetType()
			&& static_cast<QWidget*>(object)->isWindow()
			&& Enabled(u"lock_on_minimize"_q)
			&& CanAutoLock()) {
			const auto widget = static_cast<QWidget*>(object);
			const auto hidden = (type == QEvent::Hide)
				|| (widget->windowState() & Qt::WindowMinimized);
			const auto window = hidden
				? Core::App().findWindow(widget)
				: nullptr;
			if (window && window->widget().get() == widget) {
				// After the window state change is done, so the state
				// of all the windows is known.
				InvokeQueued(this, LockIfAllHidden);
			}
		}
		return QObject::eventFilter(object, event);
	}

public:
	~Guard() {
		watchForeground(false);
	}

	void refreshCurtains() {
		if (!Core::IsAppLaunched() || Core::Quitting()) {
			return;
		}
		const auto cover = Enabled(u"privacy_curtain"_q)
			&& !AppIsInForeground();
		ForEachMainWindow([&](not_null<::MainWindow*> window) {
			const auto body = window->bodyWidget();
			if (!body) {
				return;
			}
			auto curtain = body->findChild<QWidget*>(
				CurtainName(),
				Qt::FindDirectChildrenOnly);
			if (!cover) {
				if (curtain) {
					curtain->hide();
				}
				return;
			}
			if (!curtain) {
				const auto created = Ui::CreateChild<Curtain>(body);
				body->sizeValue(
				) | rpl::start_with_next([=](QSize size) {
					created->setGeometry(QRect(QPoint(), size));
				}, created->lifetime());
				curtain = created;
			}
			curtain->raise();
			curtain->show();
		});
	}

private:
#ifdef Q_OS_WIN
	static void CALLBACK ForegroundChanged(
			HWINEVENTHOOK hook,
			DWORD event,
			HWND hwnd,
			LONG object,
			LONG child,
			DWORD thread,
			DWORD time) {
		if (Instance) {
			Instance->refreshCurtains();
		}
	}
#endif // Q_OS_WIN

	// Every switch between any apps, delivered on this thread. Qt doesn't
	// tell when the focus goes from a mini app to another program.
	void watchForeground(bool watch) {
#ifdef Q_OS_WIN
		if (watch && !_foregroundHook) {
			_foregroundHook = SetWinEventHook(
				EVENT_SYSTEM_FOREGROUND,
				EVENT_SYSTEM_FOREGROUND,
				nullptr,
				ForegroundChanged,
				0,
				0,
				WINEVENT_OUTOFCONTEXT);
		} else if (!watch && _foregroundHook) {
			UnhookWinEvent(_foregroundHook);
			_foregroundHook = nullptr;
		}
#endif // Q_OS_WIN
	}

	void clipboardChanged() {
		if (!Core::IsAppLaunched() || Core::Quitting()) {
			return;
		}
		const auto clipboard = QGuiApplication::clipboard();
		const auto owned = clipboard->ownsClipboard();
#if defined Q_OS_WIN && !defined DH_PRIVATE_CLIPBOARD_FORMATS
		if (owned && !_resending && Enabled(u"clipboard_private"_q)) {
			_resending = true;
			ResendPrivate(clipboard);
			_resending = false;
		}
#endif // Q_OS_WIN && !DH_PRIVATE_CLIPBOARD_FORMATS
		const auto seconds = GetInt(u"clipboard_clear_seconds"_q);
		if (seconds > 0 && owned) {
			_clearTimer.callOnce(crl::time(seconds) * 1000);
		} else {
			_clearTimer.cancel();
		}
	}

	base::Timer _clearTimer;
	bool _resending = false;
#ifdef Q_OS_WIN
	HWINEVENTHOOK _foregroundHook = nullptr;
#endif // Q_OS_WIN
	rpl::lifetime _lifetime;

};

} // namespace

void Start() {
	if (Instance) {
		return;
	}
	Instance = new Guard(qApp);
	qApp->installEventFilter(Instance);
#ifdef DH_PRIVATE_CLIPBOARD_FORMATS
	// Registers itself in Qt, has to live while the clipboard is used,
	// which is until the very end: never destroyed.
	static const auto formats = new PrivateFormats();
	Q_UNUSED(formats);
#endif // DH_PRIVATE_CLIPBOARD_FORMATS
}

void SystemLockChanged(bool locked) {
	if (locked && Enabled(u"lock_on_system_lock"_q)) {
		// Called from the window procedure: the lock creates widgets.
		InvokeQueued(qApp, LockNow);
	}
}

void Panic() {
	if (Instance) {
		Instance->panic();
	}
}

bool HasPasscode() {
	return Core::IsAppLaunched()
		&& Core::App().domain().local().hasLocalPasscode();
}

} // namespace DHPrivacy
