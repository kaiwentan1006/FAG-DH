/*
This file is part of DHgram Desktop,
the unofficial desktop client based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/kaiwentan1006/FAG-DH/blob/main/LEGAL
*/

#include "dh/settings_menu/dh_settings_toggles.h"

#include "dh/settings/dh_settings.h"
#include "dh/lang/dh_lang.h"

#include "core/application.h"
#include "lang_auto.h"
#include "settings/settings_common.h"
#include "ui/boxes/confirm_box.h"
#include "ui/layers/generic_box.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/continuous_sliders.h"
#include "ui/widgets/fields/input_field.h"
#include "ui/widgets/labels.h"
#include "ui/wrap/vertical_layout.h"
#include "window/window_session_controller.h"
#include "styles/style_layers.h"
#include "styles/style_settings.h"
#include "styles/style_widgets.h"

namespace DHSettings {
namespace {

[[nodiscard]] rpl::producer<bool> AddToggle(
		not_null<Ui::VerticalLayout*> container,
		const QString &langKey,
		const QString &option) {
	return container->add(object_ptr<Ui::SettingsButton>(
		container,
		DHlang::RplTranslate(langKey),
		st::settingsButtonNoIcon
	))->toggleOn(
		// Follows the changes made elsewhere, like by a shortcut.
		rpl::single(
			JsonSettings::GetBool(option)
		) | rpl::then(
			JsonSettings::Events(option) | rpl::map([=](const QString &) {
				return JsonSettings::GetBool(option);
			})
		)
	)->toggledValue(
	) | rpl::filter([=](bool enabled) {
		return (enabled != JsonSettings::GetBool(option));
	});
}

} // namespace

void AddJsonToggle(
		not_null<Ui::VerticalLayout*> container,
		const QString &langKey,
		const QString &option) {
	AddToggle(
		container,
		langKey,
		option
	) | rpl::start_with_next([=](bool enabled) {
		JsonSettings::Set(option, enabled);
		JsonSettings::Write();
	}, container->lifetime());
}

void AddJsonRestartToggle(
		not_null<Ui::VerticalLayout*> container,
		not_null<Window::SessionController*> controller,
		const QString &langKey,
		const QString &option) {
	AddToggle(
		container,
		langKey,
		option
	) | rpl::start_with_next([=](bool enabled) {
		JsonSettings::Set(option, enabled);
		JsonSettings::Write();
		const auto restarting = std::make_shared<bool>(false);
		auto box = Ui::MakeConfirmBox({
			.text = DHlang::RplTranslate(u"dh_setting_need_restart"_q),
			.confirmed = [=] {
				*restarting = true;
				Core::Restart();
			},
			.confirmText = DHlang::RplTranslate(u"dh_restart"_q),
		});
		// Closed without restarting (Cancel, Esc, a click outside):
		// the change is undone, the toggle follows the setting back.
		box->boxClosing() | rpl::start_with_next([=] {
			if (!*restarting) {
				JsonSettings::Set(option, !enabled);
				JsonSettings::Write();
			}
		}, box->lifetime());
		controller->show(std::move(box));
	}, container->lifetime());
}

void AddJsonSlider(
		not_null<Ui::VerticalLayout*> container,
		const QString &option,
		Fn<QString(int)> label,
		Fn<void(int)> changed) {
	const auto range = JsonSettings::IntSettingRange(option);
	Assert(range.has_value());

	const auto labelWidget = container->add(
		object_ptr<Ui::LabelSimple>(
			container,
			st::settingsAudioVolumeLabel),
		st::settingsAudioVolumeLabelPadding);
	const auto slider = container->add(
		object_ptr<Ui::MediaSlider>(
			container,
			st::settingsAudioVolumeSlider),
		st::settingsAudioVolumeSliderPadding);
	const auto updateLabel = [=](int value) {
		labelWidget->setText(label(value));
	};
	const auto min = range->min;
	slider->resize(st::settingsAudioVolumeSlider.seekSize);
	slider->setPseudoDiscrete(
		range->max - min + 1,
		[=](int index) { return min + index; },
		JsonSettings::GetInt(option),
		[=](int value) {
			updateLabel(value);
			JsonSettings::Set(option, value);
			JsonSettings::Write();
			if (changed) {
				changed(value);
			}
		});
	updateLabel(JsonSettings::GetInt(option));
}

void AddJsonKeySequence(
		not_null<Ui::VerticalLayout*> container,
		not_null<Window::SessionController*> controller,
		const QString &langKey,
		const QString &option,
		KeySequenceDescriptor descriptor) {
	const auto labelText = descriptor.label;
	const auto problem = descriptor.problem;
	const auto valid = descriptor.valid;
	auto refreshes = rpl::producer<>(
		JsonSettings::Events(option) | rpl::to_empty);
	if (descriptor.labelChanges) {
		refreshes = rpl::merge(
			std::move(refreshes),
			descriptor.labelChanges());
	}
	auto label = rpl::single(
		rpl::empty
	) | rpl::then(
		std::move(refreshes)
	) | rpl::map([=] {
		return labelText(option);
	});
	const auto about = descriptor.aboutLangKey;
	Settings::AddButtonWithLabel(
		container,
		DHlang::RplTranslate(langKey),
		std::move(label),
		st::settingsButtonNoIcon
	)->addClickHandler([=] {
		controller->show(Box([=](not_null<Ui::GenericBox*> box) {
			box->setTitle(DHlang::RplTranslate(langKey));
			const auto field = box->addRow(object_ptr<Ui::InputField>(
				box,
				st::defaultInputField,
				DHlang::RplTranslate(u"dh_key_sequence_placeholder"_q),
				JsonSettings::GetString(option)));
			const auto error = box->addRow(object_ptr<Ui::FlatLabel>(
				box,
				QString(),
				st::boxDividerLabel));
			error->setTextColorOverride(st::boxTextFgError->c);
			error->hide();
			box->addRow(object_ptr<Ui::FlatLabel>(
				box,
				DHlang::RplTranslate(about),
				st::boxDividerLabel));
			box->setFocusCallback([=] {
				field->setFocusFast();
			});
			const auto showProblem = [=](const QString &text) {
				error->setText(text);
				error->setVisible(!text.isEmpty());
				if (!text.isEmpty()) {
					field->showError();
				}
			};
			const auto save = [=] {
				const auto text = field->getLastText().trimmed();
				if (!text.isEmpty() && !valid(text)) {
					showProblem(DHlang::Translate(
						u"dh_global_shortcut_invalid_about"_q));
					return;
				}
				JsonSettings::Set(option, text);
				JsonSettings::Write();
				// The box stays open when the saved value doesn't work,
				// so another combination can be tried right away.
				const auto why = problem ? problem(option) : QString();
				if (!why.isEmpty()) {
					showProblem(why);
					return;
				}
				box->closeBox();
			};
			field->submits(
			) | rpl::start_with_next([=](Qt::KeyboardModifiers) {
				save();
			}, field->lifetime());
			box->addButton(tr::lng_settings_save(), save);
			box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
		}));
	});
}

} // namespace DHSettings
