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
    class DHAdvanced : public Section<DHAdvanced> {
    public:
        DHAdvanced(QWidget *parent, not_null<Window::SessionController *> controller);

        [[nodiscard]] rpl::producer<QString> title() override;

    private:
        void SetupProtectedFrame(not_null<Ui::VerticalLayout *> container, not_null<Window::SessionController *> controller);

        void SetupFAAdvanced(not_null<Ui::VerticalLayout *> container, not_null<Window::SessionController *> controller);
        void setupContent(not_null<Window::SessionController *> controller);
    };

} // namespace Settings
