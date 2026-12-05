/*
This file is part of DHgram Desktop,
the unofficial desktop client based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/kaiwentan1006/FAG-DH/blob/main/LEGAL
*/

#include <ui/boxes/single_choice_box.h>

#include "dh/settings/dh_settings.h"
#include "dh/settings_menu/sections/dh_logs.h"
#include "dh/settings_menu/dh_settings_toggles.h"

#include "dh/lang/dh_lang.h"
#include "dh/utils/telegram_helpers.h"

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
#include "apiwrap.h"
#include "api/api_blocked_peers.h"
#include "ui/widgets/continuous_sliders.h"

namespace Settings {

    rpl::producer<QString> DHLogs::title() {
        return DHlang::RplTranslate(QString("dh_debug_logs"));
    }

    DHLogs::DHLogs(
            QWidget *parent,
            not_null<Window::SessionController *> controller)
            : Section(parent) {
        setupContent(controller);
    }

    void DHLogs::SetupLogs(not_null<Ui::VerticalLayout *> container, not_null<Window::SessionController *> controller) {
        Ui::AddSubsectionTitle(container, DHlang::RplTranslate(QString("dh_debug_logs")));
    	
    	AddButtonWithLabel(
			container,
			DHlang::RplTranslate(QString("dh_clean_debug_logs")),
			rpl::single(QString("")),
			st::settingsButton,
			{ &st::menuIconClear }
		)->setClickedCallback([=] {
			cleanDebugLogs();
			controller->showToast(
				DHlang::Translate(QString("dh_cleaned_debug_logs")),
				1000);
		});
		
		DHSettings::AddJsonToggle(
			container,
			u"dh_debug_logs"_q,
			u"debug_logs"_q);

		Ui::AddSkip(container);
		Ui::AddDividerText(container, DHlang::RplTranslate(QString("dh_logs_dir")));
    }

    void DHLogs::SetupFALogs(not_null<Ui::VerticalLayout *> container, not_null<Window::SessionController *> controller) {
		Ui::AddSkip(container);
    	SetupLogs(container, controller);
    }

    void DHLogs::setupContent(not_null<Window::SessionController *> controller) {
        const auto content = Ui::CreateChild<Ui::VerticalLayout>(this);

        SetupFALogs(content, controller);

        Ui::ResizeFitChild(this, content);
    }
} // namespace Settings

// thanks rabbitGram