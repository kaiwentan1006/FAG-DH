/*
This file is part of DHgram Desktop,
the unofficial desktop client based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/kaiwentan1006/FAG-DH/blob/main/LEGAL
*/

#pragma once

#include "base/timer.h"

class HistoryItem;

namespace Main {
class Session;
} // namespace Main

namespace DHData {

// Per-account data that exists only on this device, stored encrypted
// in the account local storage next to the other tdata files.
class LocalStore final {
public:
	explicit LocalStore(not_null<Main::Session*> session);
	~LocalStore();

	[[nodiscard]] bool isHidden(not_null<const HistoryItem*> item) const;
	[[nodiscard]] int hiddenCount(PeerId peer) const;
	[[nodiscard]] int hiddenCount() const;
	void hide(const MessageIdsList &ids);
	void unhide(PeerId peer);
	void unhideAll();

	// Senders hidden in one chat: everything they post there is hidden.
	[[nodiscard]] bool isSenderHidden(PeerId chat, PeerId sender) const;
	[[nodiscard]] int hiddenSendersCount(PeerId chat) const;
	[[nodiscard]] int hiddenSendersCount() const;
	void hideSender(PeerId chat, PeerId sender);
	void unhideSenders(PeerId chat);
	void unhideAllSenders();

	// Blur chosen for one message, std::nullopt when it follows
	// the settings of its kind of media.
	[[nodiscard]] std::optional<bool> mediaBlurOverride(FullMsgId id) const;
	// Flips the current blur of the message, with wholeAlbum also of
	// the other parts of its album, as shown in the chat.
	void toggleMediaBlur(FullMsgId id, bool wholeAlbum = true);

	[[nodiscard]] rpl::producer<> changes() const;

private:
	using SenderKey = std::pair<PeerId, PeerId>;

	void load();
	void save();
	void writeNow();
	void unhideWhere(Fn<bool(FullMsgId)> condition);
	void unhideSendersWhere(Fn<bool(const SenderKey&)> condition);
	void refreshViews(const std::vector<FullMsgId> &ids) const;
	void refreshChatViews(base::flat_set<PeerId> chats) const;
	void repaintMedia(FullMsgId id) const;
	void refreshAllMedia() const;

	const not_null<Main::Session*> _session;
	base::flat_set<FullMsgId> _hidden;
	base::flat_set<SenderKey> _hiddenSenders;
	base::flat_map<FullMsgId, bool> _mediaBlur;
	base::Timer _saveTimer;
	rpl::event_stream<> _changes;
	rpl::lifetime _lifetime;

};

// Hidden by the user (message or sender) or by one of the automatic
// rules, see HideRules() in dh_local_store.cpp to add one.
[[nodiscard]] bool IsHiddenLocally(not_null<const HistoryItem*> item);

} // namespace DHData
