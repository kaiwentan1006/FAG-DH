/*
This file is part of DHgram Desktop,
the unofficial desktop client based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/kaiwentan1006/FAG-DH/blob/main/LEGAL
*/

// thx ayugram

#include "dh/url_handlers/dh_url_handlers.h"

#include "dh/utils/telegram_helpers.h"

#include "dh/settings/dh_settings.h"
#include "dh/lang/dh_lang.h"

#include "base/qthelp_url.h"

#include "lang_auto.h"
#include "mainwindow.h"
#include "ui/boxes/confirm_box.h"
#include "dh/utils/telegram_helpers.h"
#include "boxes/abstract_box.h"
#include "core/application.h"
#include "data/data_session.h"
#include "data/data_user.h"

namespace DHUrlHandlers
{

bool HandleSomeText(
	Window::SessionController *controller,
	const Match &match,
	const QVariant &context)
{
	if (!controller) {
		return false;
	}

    std::vector<QString> responds = {
        "Meow ^_^",
        "Use DHgram ;)",
        "Nothing...",
        "just something...",
        "DHgram4ik ><",
        "DHgram4ik :>"
    };

    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<> dis(0, responds.size() - 1);

    int randomIndex = dis(gen);
    
    QString respond = responds[randomIndex];

	controller->showToast(respond, 500);
	return true;
}

bool HandleNothing(
	Window::SessionController *controller,
	const Match &match,
	const QVariant &context)
{
	if (!controller) {
		return false;
	}
	controller->showToast(DHlang::Translate(QString("dh_not_found")), 500);
	return true;
}

// thx ayugram
bool ResolveUser(
	Window::SessionController *controller,
	const Match &match,
	const QVariant &context) {
	if (!controller) {
		return false;
	}
	const auto params = url_parse_params(
		match->captured(1),
		qthelp::UrlParamNameTransform::ToLower);
	const auto userId = params.value(qsl("id")).toLongLong();
	if (userId <= 0) {
		return false;
	}
	// A user link opens only users, never a chat with the same bare id.
	const auto peer = controller->session().data().peerLoaded(
		peerFromUser(UserId(BareId(userId))));
	if (peer != nullptr) {
		controller->showPeerInfo(peer);
		return true;
	}

	searchById(userId,
			   &controller->session(),
			   [=](const QString &title, UserData *data)
			   {
				   if (data) {
					   controller->showPeerInfo(data);
					   return;
				   }

				   Core::App().hideMediaView();
				   controller->showToast(DHlang::Translate(QString("dh_not_found")), 500);
			   });

	return true;
}

}