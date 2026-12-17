/*
This file is part of DHgram Desktop,
the unofficial desktop client based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/kaiwentan1006/FAG-DH/blob/main/LEGAL
*/

// thanks rabbitGram

#include <ui/boxes/single_choice_box.h>

#include "dh/settings_menu/dh_settings_menu.h"
#include "dh/settings_menu/sections/dh_general.h"
#include "dh/settings_menu/sections/dh_chats.h"
#include "dh/settings_menu/sections/dh_appearance.h"
#include "dh/settings_menu/sections/dh_advanced.h"
#include "dh/settings_menu/sections/dh_logs.h"
#include "dh/utils/dh_protected_frame.h"

#include "dh/lang/dh_lang.h"
#include "dh/settings/dh_settings.h"

#include "core/application.h"
#include "lang_auto.h"
#include "mainwindow.h"
#include "settings/settings_common.h"
#include "ui/wrap/vertical_layout.h"
#include "ui/wrap/slide_wrap.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/labels.h"
#include "ui/widgets/checkbox.h"
#include "ui/vertical_list.h"
#include "boxes/connection_box.h"
#include "platform/platform_specific.h"
#include "window/window_session_controller.h"
#include "lang/lang_instance.h"
#include "core/application.h"
#include "storage/localstorage.h"
#include "data/data_session.h"
#include "main/main_session.h"
#include "styles/style_settings.h"
#include "styles/style_layers.h"
#include "styles/style_menu_icons.h"
#include "styles/style_payments.h"
#include "apiwrap.h"
#include "api/api_blocked_peers.h"
#include "ui/widgets/continuous_sliders.h"
#include "ui/basic_click_handlers.h"

#define SettingsMenuJsonSwitch(LangKey, Option) container->add(object_ptr<Button>( \
	container, \
    DHlang::RplTranslate(QString(#LangKey)), \
	st::settingsButtonNoIcon \
))->toggleOn( \
	rpl::single(::DHSettings::JsonSettings::GetBool(#Option)) \
)->toggledValue( \
) | rpl::filter([](bool enabled) { \
	return (enabled != ::DHSettings::JsonSettings::GetBool(#Option)); \
}) | rpl::start_with_next([](bool enabled) { \
	::DHSettings::JsonSettings::Write(); \
	::DHSettings::JsonSettings::Set(#Option, enabled); \
	::DHSettings::JsonSettings::Write(); \
}, container->lifetime());

namespace Settings {

    rpl::producer<QString> DH::title() {
        return DHlang::RplTranslate(QString("dh_client_preferences"));
    }

    DH::DH(
            QWidget *parent,
            not_null<Window::SessionController *> controller)
            : Section(parent) {
        setupContent(controller);
    }

    void DH::SetupFASettings(not_null<Ui::VerticalLayout *> container, not_null<Window::SessionController *> controller) {
    	AddSubsectionTitle(container, DHlang::RplTranslate(QString("dh_categories")));
    	
		const auto addSection = [&](
				rpl::producer<QString> label,
				Type type,
				IconDescriptor &&descriptor) {
			AddButtonWithIcon(
				container,
				std::move(label),
				st::settingsButton,
				std::move(descriptor)
			)->addClickHandler([=] {
				showOther(type);
			});
		};
    	addSection(
			DHlang::RplTranslate(QString("dh_general")),
			DHGeneral::Id(),
			{ &st::menuIconShowAll });
    	addSection(
			DHlang::RplTranslate(QString("dh_chats")),
			DHChats::Id(),
			{ &st::menuIconChatBubble });
    	addSection(
			DHlang::RplTranslate(QString("dh_appearance")),
			DHAppearance::Id(),
			{ &st::menuIconPalette });
		if (DHProtectedFrame::Supported()) {
			addSection(
				DHlang::RplTranslate(QString("dh_advanced")),
				DHAdvanced::Id(),
				{ &st::menuIconManage });
		}
    	addSection(
			DHlang::RplTranslate(QString("dh_debug_logs")),
			DHLogs::Id(),
			{ &st::menuIconClear });
    }

    void DH::SetupOther(not_null<Ui::VerticalLayout *> container, not_null<Window::SessionController *> controller) {
    	AddSubsectionTitle(container, DHlang::RplTranslate(QString("dh_other")));

    	AddButtonWithLabel(
			container,
			DHlang::RplTranslate(QString("dh_dc_status")),
			rpl::single(QString("")),
			st::settingsButton,
			{ &st::menuIconStats }
		)->setClickedCallback([=] {
			Core::App().openLocalUrl("tg://resolve?domain=tgDC_status", {});
		});
    }

    void DH::SetupDown(not_null<Ui::VerticalLayout *> container, not_null<Window::SessionController *> controller) {

		AddSubsectionTitle(container, rpl::single(QString("DHgram")));

		const auto addSection = [&](
				rpl::producer<QString> label,
				Type type,
				IconDescriptor &&descriptor) {
			AddButtonWithIcon(
				container,
				std::move(label),
				st::settingsButton,
				std::move(descriptor)
			)->addClickHandler([=] {
				showOther(type);
			});
		};

    	AddButtonWithLabel(
			container,
			DHlang::RplTranslate(QString("dh_restart_client")),
			rpl::single(QString("")),
			st::settingsButton,
			{ &st::menuIconSettings }
		)->setClickedCallback([=] {
			Core::Restart();
		});

    	AddButtonWithLabel(
			container,
			DHlang::RplTranslate(QString("dh_quit_client")),
			rpl::single(QString("")),
			st::settingsButton,
			{ &st::menuIconSettings }
		)->setClickedCallback([=] {
			Core::Quit();
		});
    }

    void DH::setupContent(not_null<Window::SessionController *> controller) {
        const auto content = Ui::CreateChild<Ui::VerticalLayout>(this);

    	Ui::AddSkip(content);
        SetupFASettings(content, controller);

    	Ui::AddSkip(content);
    	Ui::AddDivider(content);
    	Ui::AddSkip(content);
    	SetupOther(content, controller);

		Ui::AddSkip(content);
    	Ui::AddDivider(content);
    	Ui::AddSkip(content);
    	SetupDown(content, controller);

        Ui::ResizeFitChild(this, content);
    }
} // namespace Settings