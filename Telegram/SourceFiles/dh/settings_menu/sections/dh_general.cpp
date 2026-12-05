/*
This file is part of DHgram Desktop,
the unofficial desktop client based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/kaiwentan1006/FAG-DH/blob/main/LEGAL
*/

#include <ui/boxes/single_choice_box.h>

#include "dh/settings/dh_settings.h"
#include "dh/settings_menu/sections/dh_general.h"
#include "dh/settings_menu/dh_settings_toggles.h"
#include "dh/utils/dh_capture_protection.h"
#include "dh/utils/dh_global_hotkeys.h"
#include "dh/utils/dh_privacy.h"

#include "dh/lang/dh_lang.h"

#include "lang_auto.h"
#include "mainwindow.h"
#include "settings/settings_common.h"
#include "ui/wrap/vertical_layout.h"
#include "ui/wrap/slide_wrap.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/labels.h"
#include "ui/widgets/checkbox.h"
#include "ui/vertical_list.h"
#include "ui/boxes/confirm_box.h"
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
#include "apiwrap.h"
#include "api/api_blocked_peers.h"
#include "ui/widgets/continuous_sliders.h"

namespace Settings {

    rpl::producer<QString> DHGeneral::title() {
        return DHlang::RplTranslate(QString("dh_general"));
    }

    DHGeneral::DHGeneral(
            QWidget *parent,
            not_null<Window::SessionController *> controller)
            : Section(parent) {
        setupContent(controller);
    }

    void DHGeneral::SetupGeneral(not_null<Ui::VerticalLayout *> container, not_null<Window::SessionController *> controller) {
        Ui::AddSubsectionTitle(container, DHlang::RplTranslate(QString("dh_general")));

		const auto toggles = {
			std::pair{ u"dh_show_seconds_message"_q, u"seconds_message"_q },
			std::pair{ u"dh_disable_ads"_q, u"disable_ads"_q },
			std::pair{ u"dh_show_start_token"_q, u"show_start_token"_q },
			std::pair{ u"dh_show_peer_ids"_q, u"show_peer_id"_q },
			std::pair{ u"dh_show_dc_ids"_q, u"show_dc_id"_q },
			std::pair{ u"dh_id_in_botapi_type"_q, u"show_id_botapi"_q },
			std::pair{ u"dh_local_tg_premium"_q, u"local_premium"_q },
			std::pair{ u"dh_show_registration_date"_q, u"show_registration_date"_q },
			std::pair{ u"dh_hide_phone_in_settings"_q, u"hide_phone_number"_q },
			std::pair{ u"dh_mark_read_after_action"_q, u"mark_read_after_action"_q },
		};
		for (const auto &[langKey, option] : toggles) {
			DHSettings::AddJsonToggle(container, langKey, option);
		}
		DHSettings::AddJsonRestartToggle(
			container,
			controller,
			u"dh_hide_stories"_q,
			u"hide_stories"_q);
    }

    void DHGeneral::SetupPrivacy(not_null<Ui::VerticalLayout *> container, not_null<Window::SessionController *> controller) {
		if (!DHCaptureProtection::Supported()) {
			return;
		}
		const auto section = [&](const QString &titleKey) {
			Ui::AddSkip(container);
			Ui::AddDivider(container);
			Ui::AddSkip(container);
			Ui::AddSubsectionTitle(container, DHlang::RplTranslate(titleKey));
		};
		const auto about = [&](const QString &langKey) {
			Ui::AddSkip(container);
			Ui::AddDividerText(container, DHlang::RplTranslate(langKey));
		};

		section(u"dh_privacy"_q);
		DHSettings::AddJsonToggle(
			container,
			u"dh_screen_capture_protection"_q,
			u"screen_capture_protection"_q);
		DHSettings::AddJsonToggle(
			container,
			u"dh_privacy_curtain"_q,
			u"privacy_curtain"_q);
		about(u"dh_screen_capture_protection_about"_q);

		Ui::AddSkip(container);
		Ui::AddSubsectionTitle(container, DHlang::RplTranslate(u"dh_auto_lock"_q));
		DHSettings::AddJsonToggle(
			container,
			u"dh_lock_on_system_lock"_q,
			u"lock_on_system_lock"_q);
		DHSettings::AddJsonToggle(
			container,
			u"dh_lock_on_minimize"_q,
			u"lock_on_minimize"_q);
		about(DHPrivacy::HasPasscode()
			? u"dh_auto_lock_about"_q
			: u"dh_auto_lock_no_passcode"_q);

		Ui::AddSkip(container);
		Ui::AddSubsectionTitle(container, DHlang::RplTranslate(u"dh_clipboard"_q));
		DHSettings::AddJsonToggle(
			container,
			u"dh_clipboard_private"_q,
			u"clipboard_private"_q);
		DHSettings::AddJsonSlider(
			container,
			u"clipboard_clear_seconds"_q,
			[](int seconds) {
				return seconds
					? DHlang::Translate(u"dh_clipboard_clear_after"_q).arg(seconds)
					: DHlang::Translate(u"dh_clipboard_clear_never"_q);
			});
		about(u"dh_clipboard_about"_q);

		section(u"dh_app_protection"_q);
		const auto restartToggles = {
			std::pair{ u"dh_protect_process_memory"_q, u"protect_process_memory"_q },
			std::pair{ u"dh_block_untrusted_dlls"_q, u"block_untrusted_dlls"_q },
			std::pair{ u"dh_block_legacy_hooks"_q, u"block_legacy_hooks"_q },
		};
		for (const auto &[langKey, option] : restartToggles) {
			DHSettings::AddJsonRestartToggle(container, controller, langKey, option);
		}
		about(u"dh_app_protection_about"_q);
    }

    void DHGeneral::SetupGlobalShortcuts(not_null<Ui::VerticalLayout *> container, not_null<Window::SessionController *> controller) {
		if (!DHGlobalHotkeys::Supported()) {
			return;
		}
		Ui::AddSkip(container);
		Ui::AddSubsectionTitle(container, DHlang::RplTranslate(u"dh_global_shortcuts"_q));
		const auto descriptor = DHSettings::KeySequenceDescriptor{
			.valid = DHGlobalHotkeys::IsValid,
			.label = DHGlobalHotkeys::StatusText,
			.problem = DHGlobalHotkeys::ProblemText,
			.labelChanges = DHGlobalHotkeys::StatusChanges,
			.aboutLangKey = u"dh_global_shortcut_edit_about"_q,
		};
		// One row per action, see DHGlobalHotkeys::Actions().
		for (const auto &action : DHGlobalHotkeys::Actions()) {
			DHSettings::AddJsonKeySequence(
				container,
				controller,
				action.langKey,
				action.settingKey,
				descriptor);
		}
		Ui::AddSkip(container);
		Ui::AddDividerText(
			container,
			DHlang::RplTranslate(u"dh_global_shortcuts_about"_q));
    }

    void DHGeneral::SetupFAGeneral(not_null<Ui::VerticalLayout *> container, not_null<Window::SessionController *> controller) {
		Ui::AddSkip(container);
    	SetupGeneral(container, controller);
    	SetupPrivacy(container, controller);
    	SetupGlobalShortcuts(container, controller);
    }

    void DHGeneral::setupContent(not_null<Window::SessionController *> controller) {
        const auto content = Ui::CreateChild<Ui::VerticalLayout>(this);

        SetupFAGeneral(content, controller);

        Ui::ResizeFitChild(this, content);
    }
} // namespace Settings

// thanks rabbitGram