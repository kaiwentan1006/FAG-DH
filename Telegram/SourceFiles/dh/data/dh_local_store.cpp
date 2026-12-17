/*
This file is part of DHgram Desktop,
the unofficial desktop client based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/kaiwentan1006/FAG-DH/blob/main/LEGAL
*/

#include "dh/data/dh_local_store.h"

#include "dh/settings/dh_settings.h"
#include "dh/ui/dh_media_blur.h"

#include "data/data_forum_topic.h"
#include "data/data_groups.h"
#include "data/data_histories.h"
#include "data/data_peer.h"
#include "data/data_saved_sublist.h"
#include "data/data_session.h"
#include "dialogs/ui/dialogs_message_view.h"
#include "history/history.h"
#include "history/history_item.h"
#include "history/history_item_components.h"
#include "main/main_session.h"
#include "storage/storage_account.h"

#include <QtCore/QDataStream>

namespace DHData {
namespace {

// Bump when the serialized layout changes. Unknown newer data is dropped.
// Version 3 stores the chosen blur of a message instead of a flip
// of the default, older flips are dropped as they can't be converted.
constexpr auto kSerializeVersion = qint32(3);
constexpr auto kOldestReadableVersion = qint32(1);
constexpr auto kHiddenSendersSinceVersion = qint32(2);
constexpr auto kBlurOverridesSinceVersion = qint32(3);

// Several changes in a row are written once.
constexpr auto kSaveDelay = crl::time(1000);

using IdsSet = base::flat_set<FullMsgId>;
using SendersSet = base::flat_set<std::pair<PeerId, PeerId>>;
using BlurMap = base::flat_map<FullMsgId, bool>;

// Automatic hiding of whole kinds of messages, each one turned on by
// a bool setting. To add a rule: append it here, add its settingKey to
// the definitions in dh/settings/dh_settings.cpp and a toggle for it
// in the chats section of the settings.
struct HideRule {
	QString settingKey;
	bool (*matches)(not_null<const HistoryItem*> item) = nullptr;
};

[[nodiscard]] const std::vector<HideRule> &HideRules() {
	static const auto result = std::vector<HideRule>{
		{
			.settingKey = u"hide_membership_messages"_q,
			.matches = [](not_null<const HistoryItem*> item) {
				return item->Has<HistoryServiceMembership>();
			},
		},
		{
			.settingKey = u"hide_unsupported_messages"_q,
			.matches = [](not_null<const HistoryItem*> item) {
				return item->isUnsupportedMedia();
			},
		},
	};
	return result;
}

void WriteSet(QDataStream &stream, const IdsSet &ids) {
	stream << quint32(ids.size());
	for (const auto &id : ids) {
		stream << SerializePeerId(id.peer) << qint64(id.msg.bare);
	}
}

[[nodiscard]] IdsSet ReadSet(QDataStream &stream) {
	auto result = IdsSet();
	auto count = quint32();
	stream >> count;
	for (auto i = quint32(); i != count; ++i) {
		auto peer = quint64();
		auto msg = qint64();
		stream >> peer >> msg;
		if (stream.status() != QDataStream::Ok) {
			break;
		}
		result.emplace(FullMsgId(DeserializePeerId(peer), MsgId(msg)));
	}
	return result;
}

void WriteSenders(QDataStream &stream, const SendersSet &senders) {
	stream << quint32(senders.size());
	for (const auto &[chat, sender] : senders) {
		stream << SerializePeerId(chat) << SerializePeerId(sender);
	}
}

void WriteBlur(QDataStream &stream, const BlurMap &blur) {
	auto count = quint32();
	for (const auto &[id, blurred] : blur) {
		count += IsServerMsgId(id.msg) ? 1 : 0;
	}
	stream << count;
	for (const auto &[id, blurred] : blur) {
		// Local ids are reused after a restart, keep them in memory only.
		if (IsServerMsgId(id.msg)) {
			stream
				<< SerializePeerId(id.peer)
				<< qint64(id.msg.bare)
				<< quint8(blurred ? 1 : 0);
		}
	}
}

[[nodiscard]] BlurMap ReadBlur(QDataStream &stream) {
	auto result = BlurMap();
	auto count = quint32();
	stream >> count;
	for (auto i = quint32(); i != count; ++i) {
		auto peer = quint64();
		auto msg = qint64();
		auto blurred = quint8();
		stream >> peer >> msg >> blurred;
		if (stream.status() != QDataStream::Ok) {
			break;
		}
		result.emplace(
			FullMsgId(DeserializePeerId(peer), MsgId(msg)),
			(blurred != 0));
	}
	return result;
}

[[nodiscard]] SendersSet ReadSenders(QDataStream &stream) {
	auto result = SendersSet();
	auto count = quint32();
	stream >> count;
	for (auto i = quint32(); i != count; ++i) {
		auto chat = quint64();
		auto sender = quint64();
		stream >> chat >> sender;
		if (stream.status() != QDataStream::Ok) {
			break;
		}
		result.emplace(DeserializePeerId(chat), DeserializePeerId(sender));
	}
	return result;
}

} // namespace

LocalStore::LocalStore(not_null<Main::Session*> session)
: _session(session)
, _saveTimer([=] { writeNow(); }) {
	load();

	for (const auto &rule : HideRules()) {
		const auto matches = rule.matches;
		DHSettings::JsonSettings::Events(
			rule.settingKey
		) | rpl::start_with_next([=](const QString &) {
			_session->data().requestItemViewsRefresh([=](
					not_null<const HistoryItem*> item) {
				return matches(item);
			});
		}, _lifetime);
	}

	for (const auto &key : DHMediaBlur::KindSettingKeys()) {
		DHSettings::JsonSettings::Events(
			key
		) | rpl::start_with_next([=](const QString &) {
			refreshAllMedia();
		}, _lifetime);
	}
	// Strength is read while painting and changes on every slider step,
	// so a repaint is enough and a full refresh would be too heavy.
	DHSettings::JsonSettings::Events(
		DHMediaBlur::StrengthSettingKey()
	) | rpl::start_with_next([=](const QString &) {
		_session->data().requestItemViewsRepaint(
			DHMediaBlur::HasBlurrableMedia);
	}, _lifetime);
}

LocalStore::~LocalStore() {
	if (_saveTimer.isActive()) {
		_saveTimer.cancel();
		writeNow();
	}
}

void LocalStore::refreshAllMedia() const {
	const auto owner = &_session->data();
	owner->requestItemViewsRefresh(DHMediaBlur::HasBlurrableMedia);
	owner->histories().enumerate([](not_null<History*> history) {
		// Chat list previews cache their thumbnails until invalidated.
		const auto item = history->chatListMessage();
		if (item && DHMediaBlur::HasBlurrableMedia(item)) {
			history->lastItemDialogsView().itemInvalidated(item);
			history->updateChatListEntry();
		}
	});
}

bool LocalStore::isHidden(not_null<const HistoryItem*> item) const {
	if (!_hidden.empty() && _hidden.contains(item->fullId())) {
		return true;
	} else if (_hiddenSenders.empty()
		|| item->out()
		// In Recent Actions from() is the admin who did the action.
		|| item->isAdminLogEntry()) {
		return false;
	}
	// Both parts of a group upgraded to a supergroup share the senders.
	return isSenderHidden(
		item->history()->peer->migrateToOrMe()->id,
		item->from()->id);
}

int LocalStore::hiddenCount(PeerId peer) const {
	return int(ranges::count(_hidden, peer, &FullMsgId::peer));
}

int LocalStore::hiddenCount() const {
	return int(_hidden.size());
}

void LocalStore::hide(const MessageIdsList &ids) {
	auto added = std::vector<FullMsgId>();
	const auto add = [&](FullMsgId id) {
		if (IsServerMsgId(id.msg) && !_hidden.contains(id)) {
			_hidden.emplace(id);
			added.push_back(id);
		}
	};
	const auto owner = &_session->data();
	for (const auto &id : ids) {
		const auto item = owner->message(id);
		const auto group = item ? owner->groups().find(item) : nullptr;
		if (group) {
			for (const auto &part : group->items) {
				add(part->fullId());
			}
		} else {
			add(id);
		}
	}
	if (added.empty()) {
		return;
	}
	save();
	refreshViews(added);
	_changes.fire({});
}

void LocalStore::unhide(PeerId peer) {
	unhideWhere([=](FullMsgId id) { return id.peer == peer; });
}

void LocalStore::unhideAll() {
	unhideWhere([](FullMsgId) { return true; });
}

void LocalStore::unhideWhere(Fn<bool(FullMsgId)> condition) {
	auto removed = std::vector<FullMsgId>();
	for (const auto &id : _hidden) {
		if (condition(id)) {
			removed.push_back(id);
		}
	}
	if (removed.empty()) {
		return;
	}
	for (const auto &id : removed) {
		_hidden.remove(id);
	}
	save();
	refreshViews(removed);
	_changes.fire({});
}

bool LocalStore::isSenderHidden(PeerId chat, PeerId sender) const {
	return !_hiddenSenders.empty()
		&& _hiddenSenders.contains(SenderKey{ chat, sender });
}

int LocalStore::hiddenSendersCount(PeerId chat) const {
	if (const auto peer = _session->data().peerLoaded(chat)) {
		chat = peer->migrateToOrMe()->id;
	}
	return int(ranges::count(_hiddenSenders, chat, &SenderKey::first));
}

int LocalStore::hiddenSendersCount() const {
	return int(_hiddenSenders.size());
}

void LocalStore::hideSender(PeerId chat, PeerId sender) {
	if (const auto peer = _session->data().peerLoaded(chat)) {
		chat = peer->migrateToOrMe()->id;
	}
	if (!chat || !sender || isSenderHidden(chat, sender)) {
		return;
	}
	_hiddenSenders.emplace(chat, sender);
	save();
	refreshChatViews({ chat });
	_changes.fire({});
}

void LocalStore::unhideSenders(PeerId chat) {
	if (const auto peer = _session->data().peerLoaded(chat)) {
		chat = peer->migrateToOrMe()->id;
	}
	unhideSendersWhere([=](const SenderKey &key) {
		return key.first == chat;
	});
}

void LocalStore::unhideAllSenders() {
	unhideSendersWhere([](const SenderKey &) { return true; });
}

void LocalStore::unhideSendersWhere(Fn<bool(const SenderKey&)> condition) {
	auto chats = base::flat_set<PeerId>();
	auto removed = std::vector<SenderKey>();
	for (const auto &key : _hiddenSenders) {
		if (condition(key)) {
			removed.push_back(key);
			chats.emplace(key.first);
		}
	}
	if (removed.empty()) {
		return;
	}
	for (const auto &key : removed) {
		_hiddenSenders.remove(key);
	}
	save();
	refreshChatViews(std::move(chats));
	_changes.fire({});
}

std::optional<bool> LocalStore::mediaBlurOverride(FullMsgId id) const {
	if (_mediaBlur.empty()) {
		return std::nullopt;
	}
	const auto i = _mediaBlur.find(id);
	return (i != end(_mediaBlur)) ? std::make_optional(i->second) : std::nullopt;
}

void LocalStore::toggleMediaBlur(FullMsgId id, bool wholeAlbum) {
	const auto owner = &_session->data();
	const auto item = id ? owner->message(id) : nullptr;
	if (!item) {
		return;
	}
	const auto blurred = !DHMediaBlur::IsItemMediaBlurred(item);
	const auto apply = [&](not_null<HistoryItem*> part) {
		if (!DHMediaBlur::HasBlurrableMedia(part)) {
			return;
		} else if (DHMediaBlur::IsBlurredByDefault(part) == blurred) {
			// Same as the settings: nothing to remember.
			_mediaBlur.remove(part->fullId());
		} else {
			_mediaBlur[part->fullId()] = blurred;
		}
	};
	const auto group = wholeAlbum ? owner->groups().find(item) : nullptr;
	if (group) {
		for (const auto &part : group->items) {
			apply(part);
		}
	} else {
		apply(item);
	}
	save();
	repaintMedia(id);
	_changes.fire({});
}

rpl::producer<> LocalStore::changes() const {
	return _changes.events();
}

void LocalStore::load() {
	const auto bytes = _session->local().readFALocalData();
	if (bytes.isEmpty()) {
		return;
	}
	QDataStream stream(bytes);
	stream.setVersion(QDataStream::Qt_5_1);
	auto version = qint32();
	stream >> version;
	if (stream.status() != QDataStream::Ok
		|| version < kOldestReadableVersion
		|| version > kSerializeVersion) {
		return;
	}
	auto hidden = ReadSet(stream);
	auto blur = BlurMap();
	if (version >= kBlurOverridesSinceVersion) {
		blur = ReadBlur(stream);
	} else {
		// Old flips of the default, skipped.
		[[maybe_unused]] const auto flips = ReadSet(stream);
	}
	auto senders = (version >= kHiddenSendersSinceVersion)
		? ReadSenders(stream)
		: SendersSet();
	if (stream.status() != QDataStream::Ok) {
		return;
	}
	_hidden = std::move(hidden);
	_mediaBlur = std::move(blur);
	_hiddenSenders = std::move(senders);
}

void LocalStore::save() {
	if (!_saveTimer.isActive()) {
		_saveTimer.callOnce(kSaveDelay);
	}
}

void LocalStore::writeNow() {
	auto bytes = QByteArray();
	{
		QDataStream stream(&bytes, QIODevice::WriteOnly);
		stream.setVersion(QDataStream::Qt_5_1);
		stream << kSerializeVersion;
		WriteSet(stream, _hidden);
		WriteBlur(stream, _mediaBlur);
		WriteSenders(stream, _hiddenSenders);
	}
	_session->local().writeFALocalData(bytes);
}

void LocalStore::refreshViews(const std::vector<FullMsgId> &ids) const {
	const auto owner = &_session->data();
	for (const auto &id : ids) {
		if (const auto item = owner->message(id)) {
			owner->requestItemViewRefresh(item);
		}
	}
}

void LocalStore::refreshChatViews(base::flat_set<PeerId> chats) const {
	_session->data().requestItemViewsRefresh([=](
			not_null<const HistoryItem*> item) {
		return chats.contains(item->history()->peer->migrateToOrMe()->id);
	});
}

void LocalStore::repaintMedia(FullMsgId id) const {
	const auto owner = &_session->data();
	const auto item = owner->message(id);
	if (!item) {
		return;
	}
	const auto repaint = [&](not_null<HistoryItem*> item) {
		// Chat list previews cache their thumbnails until invalidated,
		// and an invalidated preview no longer repaints its row by itself.
		const auto history = item->history();
		history->lastItemDialogsView().itemInvalidated(item);
		history->updateChatListEntry();
		if (const auto topic = item->topic()) {
			topic->lastItemDialogsView().itemInvalidated(item);
			topic->updateChatListEntry();
		}
		if (const auto sublist = item->savedSublist()) {
			sublist->lastItemDialogsView().itemInvalidated(item);
			sublist->updateChatListEntry();
		}
		owner->requestItemRepaint(item);
	};
	if (const auto group = owner->groups().find(item)) {
		for (const auto &part : group->items) {
			repaint(part);
		}
	} else {
		repaint(item);
	}
}

bool IsHiddenLocally(not_null<const HistoryItem*> item) {
	for (const auto &rule : HideRules()) {
		if (rule.matches(item)
			&& DHSettings::JsonSettings::GetBool(rule.settingKey)) {
			return true;
		}
	}
	return item->history()->session().faLocalStore().isHidden(item);
}

} // namespace DHData
