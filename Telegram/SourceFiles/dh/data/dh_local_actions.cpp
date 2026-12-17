/*
This file is part of DHgram Desktop,
the unofficial desktop client based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/kaiwentan1006/FAG-DH/blob/main/LEGAL
*/

#include "dh/data/dh_local_actions.h"

#include "dh/data/dh_local_store.h"
#include "dh/lang/dh_lang.h"
#include "dh/ui/dh_media_blur.h"

#include "data/data_peer.h"
#include "history/history.h"
#include "history/history_item.h"
#include "main/main_session.h"
#include "ui/widgets/popup_menu.h"
#include "styles/style_menu_icons.h"

namespace DHData {

void AddMessageActions(
		not_null<Ui::PopupMenu*> menu,
		not_null<HistoryItem*> item) {
	const auto weak = base::make_weak(&item->history()->session());
	const auto id = item->fullId();
	if (DHMediaBlur::HasBlurrableMedia(item)) {
		const auto blurred = DHMediaBlur::IsItemMediaBlurred(item);
		menu->addAction(
			DHlang::Translate(blurred
				? u"dh_unblur_media"_q
				: u"dh_blur_media"_q),
			[=] {
				if (const auto strong = weak.get()) {
					strong->faLocalStore().toggleMediaBlur(id);
				}
			},
			blurred ? &st::menuIconSpoilerOff : &st::menuIconSpoiler);
	}
	if (IsServerMsgId(id.msg)) {
		menu->addAction(
			DHlang::Translate(u"dh_hide_locally"_q),
			[=] {
				if (const auto strong = weak.get()) {
					strong->faLocalStore().hide({ id });
				}
			},
			&st::menuIconDisable);
	}
	const auto chat = item->history()->peer;
	const auto sender = item->from();
	const auto group = chat->isChat() || chat->isMegagroup();
	if (group && !item->out() && sender != chat) {
		const auto chatId = chat->id;
		const auto senderId = sender->id;
		menu->addAction(
			DHlang::Translate(u"dh_hide_sender_locally"_q).arg(
				sender->shortName()),
			[=] {
				if (const auto strong = weak.get()) {
					strong->faLocalStore().hideSender(chatId, senderId);
				}
			},
			&st::menuIconBlock);
	}
}

void AddHideSelectedAction(
		not_null<Ui::PopupMenu*> menu,
		not_null<Main::Session*> session,
		MessageIdsList ids,
		Fn<void()> done) {
	if (ids.empty()) {
		return;
	}
	const auto weak = base::make_weak(session);
	menu->addAction(
		DHlang::Translate(u"dh_hide_selected_locally"_q),
		[=] {
			if (const auto strong = weak.get()) {
				strong->faLocalStore().hide(ids);
			}
			if (done) {
				done();
			}
		},
		&st::menuIconDisable);
}

} // namespace DHData
