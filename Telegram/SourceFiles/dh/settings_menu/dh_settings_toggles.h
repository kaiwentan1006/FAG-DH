/*
This file is part of DHgram Desktop,
the unofficial desktop client based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/kaiwentan1006/FAG-DH/blob/main/LEGAL
*/

#pragma once

namespace Ui {
class VerticalLayout;
} // namespace Ui

namespace Window {
class SessionController;
} // namespace Window

namespace DHSettings {

void AddJsonToggle(
	not_null<Ui::VerticalLayout*> container,
	const QString &langKey,
	const QString &option);

void AddJsonRestartToggle(
	not_null<Ui::VerticalLayout*> container,
	not_null<Window::SessionController*> controller,
	const QString &langKey,
	const QString &option);

// Slider over the IntRange declared for the option in the definition map.
void AddJsonSlider(
	not_null<Ui::VerticalLayout*> container,
	const QString &option,
	Fn<QString(int)> label,
	Fn<void(int)> changed = nullptr);

struct KeySequenceDescriptor {
	// Whether the typed text can be saved at all.
	Fn<bool(const QString &sequence)> valid;
	// Text of the row for the option's current value.
	Fn<QString(const QString &option)> label;
	// After saving: why the new value doesn't work, empty if it does.
	Fn<QString(const QString &option)> problem;
	// Refreshes of the row besides changes of the option itself.
	Fn<rpl::producer<>()> labelChanges;
	QString aboutLangKey;
};

// Row showing a key sequence option, a click opens a box to edit it.
void AddJsonKeySequence(
	not_null<Ui::VerticalLayout*> container,
	not_null<Window::SessionController*> controller,
	const QString &langKey,
	const QString &option,
	KeySequenceDescriptor descriptor);

} // namespace DHSettings
