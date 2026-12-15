/*
This file is part of DHgram Desktop,
the unofficial desktop client based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/kaiwentan1006/FAG-DH/blob/main/LEGAL
*/

#include "dh/settings_menu/sections/dh_advanced.h"

#include "dh/settings/dh_settings.h"
#include "dh/settings_menu/dh_settings_toggles.h"
#include "dh/utils/dh_app_hider.h"
#include "dh/lang/dh_lang.h"

#include "lang_auto.h"
#include "settings/settings_common.h"
#include "ui/layers/generic_box.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/checkbox.h"
#include "ui/widgets/labels.h"
#include "ui/wrap/vertical_layout.h"
#include "ui/vertical_list.h"
#include "window/window_session_controller.h"
#include "styles/style_layers.h"
#include "styles/style_settings.h"
#include "styles/style_menu_icons.h"

namespace Settings {
namespace {

void ChoosePrograms(not_null<Ui::GenericBox*> box) {
	box->setTitle(DHlang::RplTranslate(u"dh_hide_programs_choose"_q));

	const auto chosen = DHAppHider::Chosen();
	auto programs = DHAppHider::RunningPrograms();

	// Chosen programs that aren't running now are still listed, so they
	// can be unchecked without starting them again.
	auto seen = base::flat_set<QString>();
	for (const auto &program : programs) {
		seen.emplace(program.exe);
	}
	for (const auto &exe : chosen) {
		if (!seen.contains(exe)) {
			programs.push_back({
				.exe = exe,
				.title = DHlang::Translate(u"dh_hide_programs_not_running"_q),
			});
		}
	}

	std::sort(programs.begin(), programs.end(), [](
			const DHAppHider::Program &a,
			const DHAppHider::Program &b) {
		return a.exe.compare(b.exe, Qt::CaseInsensitive) < 0;
	});

	if (programs.empty()) {
		box->addRow(object_ptr<Ui::FlatLabel>(
			box,
			DHlang::RplTranslate(u"dh_hide_programs_none"_q),
			st::boxDividerLabel));
		box->addButton(tr::lng_box_ok(), [=] { box->closeBox(); });
		return;
	}

	const auto boxes = box->lifetime().make_state<
		std::vector<std::pair<QString, Ui::Checkbox*>>>();
	for (const auto &program : programs) {
		const auto label = program.title.isEmpty()
			? program.exe
			: (program.title + u" — "_q + program.exe);
		const auto checkbox = box->addRow(object_ptr<Ui::Checkbox>(
			box,
			label,
			chosen.contains(program.exe)));
		boxes->emplace_back(program.exe, checkbox);
	}

	box->addButton(tr::lng_settings_save(), [=] {
		auto result = base::flat_set<QString>();
		for (const auto &[exe, checkbox] : *boxes) {
			if (checkbox->checked()) {
				result.emplace(exe);
			}
		}
		DHAppHider::SetChosen(result);
		box->closeBox();
	});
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

void DHAdvanced::SetupHidePrograms(
		not_null<Ui::VerticalLayout *> container,
		not_null<Window::SessionController *> controller) {
	if (!DHAppHider::Supported()) {
		return;
	}
	Ui::AddSubsectionTitle(container, DHlang::RplTranslate(u"dh_hide_programs_title"_q));

	DHSettings::AddJsonToggle(
		container,
		u"dh_hide_programs"_q,
		u"hide_programs"_q);

	AddButtonWithLabel(
		container,
		DHlang::RplTranslate(u"dh_hide_programs_choose"_q),
		rpl::single(QString()),
		st::settingsButtonNoIcon
	)->addClickHandler([=] {
		controller->show(Box(ChoosePrograms));
	});

	Ui::AddSkip(container);
	Ui::AddDividerText(container, DHlang::RplTranslate(u"dh_hide_programs_about"_q));
}

void DHAdvanced::SetupFAAdvanced(
		not_null<Ui::VerticalLayout *> container,
		not_null<Window::SessionController *> controller) {
	Ui::AddSkip(container);
	SetupHidePrograms(container, controller);
}

void DHAdvanced::setupContent(not_null<Window::SessionController *> controller) {
	const auto content = Ui::CreateChild<Ui::VerticalLayout>(this);

	SetupFAAdvanced(content, controller);

	Ui::ResizeFitChild(this, content);
}

} // namespace Settings
