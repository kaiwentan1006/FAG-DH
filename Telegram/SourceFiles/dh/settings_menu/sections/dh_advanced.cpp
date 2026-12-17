/*
This file is part of DHgram Desktop,
the unofficial desktop client based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/kaiwentan1006/FAG-DH/blob/main/LEGAL
*/

#include "dh/settings_menu/sections/dh_advanced.h"

#include "dh/utils/dh_protected_frame.h"
#include "dh/lang/dh_lang.h"

#include "lang_auto.h"
#include "settings/settings_common.h"
#include "ui/layers/generic_box.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/labels.h"
#include "ui/wrap/vertical_layout.h"
#include "ui/vertical_list.h"
#include "window/window_session_controller.h"
#include "styles/style_layers.h"
#include "styles/style_settings.h"
#include "styles/style_menu_icons.h"

#include <algorithm>

namespace Settings {
namespace {

[[nodiscard]] QString ResultMessage(DHProtectedFrame::Result result) {
	using Result = DHProtectedFrame::Result;
	switch (result) {
	case Result::Ok:
		return DHlang::Translate(u"dh_protect_app_result_ok"_q);
	case Result::OkBlackOnly:
		return DHlang::Translate(u"dh_protect_app_result_black"_q);
	case Result::Gone:
		return DHlang::Translate(u"dh_protect_app_result_gone"_q);
	case Result::AlreadyFramed:
		return DHlang::Translate(u"dh_protect_app_result_already"_q);
	case Result::AccessDenied:
		return DHlang::Translate(u"dh_protect_app_result_denied"_q);
	case Result::Failed:
		break;
	}
	return DHlang::Translate(u"dh_protect_app_result_failed"_q);
}

void ChooseWindow(
		not_null<Ui::GenericBox*> box,
		not_null<Window::SessionController*> controller) {
	box->setTitle(DHlang::RplTranslate(u"dh_protect_app_choose"_q));

	box->addRow(object_ptr<Ui::FlatLabel>(
		box,
		DHlang::RplTranslate(u"dh_protect_app_choose_about"_q),
		st::boxDividerLabel));

	auto windows = DHProtectedFrame::RunningWindows();
	std::sort(windows.begin(), windows.end(), [](
			const DHProtectedFrame::Window &a,
			const DHProtectedFrame::Window &b) {
		return a.title.compare(b.title, Qt::CaseInsensitive) < 0;
	});

	if (windows.empty()) {
		box->addRow(object_ptr<Ui::FlatLabel>(
			box,
			DHlang::RplTranslate(u"dh_protect_app_none"_q),
			st::boxDividerLabel));
		box->addButton(tr::lng_box_ok(), [=] { box->closeBox(); });
		return;
	}

	for (const auto &window : windows) {
		const auto handle = window.handle;
		const auto label = window.exe.isEmpty()
			? window.title
			: (window.title + u" — "_q + window.exe);
		const auto note = window.multiWindow
			? DHlang::Translate(u"dh_protect_app_multi"_q)
			: QString();
		Settings::AddButtonWithLabel(
			box->verticalLayout(),
			rpl::single(label),
			rpl::single(note),
			st::settingsButtonNoIcon
		)->setClickedCallback([=] {
			const auto result = DHProtectedFrame::Embed(handle);
			controller->showToast(ResultMessage(result));
			box->closeBox();
		});
	}

	box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
}

} // namespace

rpl::producer<QString> DHAdvanced::title() {
	return DHlang::RplTranslate(u"dh_advanced"_q);
}

DHAdvanced::DHAdvanced(
		QWidget *parent,
		not_null<Window::SessionController *> controller)
		: Section(parent) {
	setupContent(controller);
}

void DHAdvanced::SetupProtectedFrame(
		not_null<Ui::VerticalLayout *> container,
		not_null<Window::SessionController *> controller) {
	if (!DHProtectedFrame::Supported()) {
		return;
	}
	Ui::AddSubsectionTitle(container, DHlang::RplTranslate(u"dh_protect_app_title"_q));

	AddButtonWithLabel(
		container,
		DHlang::RplTranslate(u"dh_protect_app"_q),
		rpl::single(QString()),
		st::settingsButtonNoIcon
	)->addClickHandler([=] {
		controller->show(Box([=](not_null<Ui::GenericBox*> box) {
			ChooseWindow(box, controller);
		}));
	});

	Ui::AddSkip(container);
	Ui::AddDividerText(container, DHlang::RplTranslate(u"dh_protect_app_about"_q));
}

void DHAdvanced::SetupFAAdvanced(
		not_null<Ui::VerticalLayout *> container,
		not_null<Window::SessionController *> controller) {
	Ui::AddSkip(container);
	SetupProtectedFrame(container, controller);
}

void DHAdvanced::setupContent(not_null<Window::SessionController *> controller) {
	const auto content = Ui::CreateChild<Ui::VerticalLayout>(this);

	SetupFAAdvanced(content, controller);

	Ui::ResizeFitChild(this, content);
}

} // namespace Settings
