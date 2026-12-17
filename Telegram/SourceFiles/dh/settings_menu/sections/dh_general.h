/*
This file is part of DHgram Desktop,
the unofficial desktop client based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/kaiwentan1006/FAG-DH/blob/main/LEGAL
*/

#pragma once

#include "settings/settings_common.h"
#include "settings/settings_common_session.h"

class BoxContent;

namespace Window {
    class Controller;

    class SessionController;
} // namespace Window

namespace Settings {
    class DHGeneral : public Section<DHGeneral> {
    public:
        DHGeneral(QWidget *parent, not_null<Window::SessionController *> controller);

        [[nodiscard]] rpl::producer<QString> title() override;

    private:
        void SetupGeneral(not_null<Ui::VerticalLayout *> container, not_null<Window::SessionController *> controller);
        void SetupPrivacy(not_null<Ui::VerticalLayout *> container, not_null<Window::SessionController *> controller);
        void SetupGlobalShortcuts(not_null<Ui::VerticalLayout *> container, not_null<Window::SessionController *> controller);
        
        void SetupFAGeneral(not_null<Ui::VerticalLayout *> container, not_null<Window::SessionController *> null);
        void setupContent(not_null<Window::SessionController *> controller);
    };

} // namespace Settings