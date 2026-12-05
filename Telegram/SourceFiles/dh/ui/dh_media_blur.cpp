/*
This file is part of DHgram Desktop,
the unofficial desktop client based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/kaiwentan1006/FAG-DH/blob/main/LEGAL
*/

#include "dh/ui/dh_media_blur.h"

#include "dh/data/dh_local_store.h"
#include "dh/settings/dh_settings.h"

#include "data/data_document.h"
#include "data/data_file_click_handler.h"
#include "data/data_media_types.h"
#include "data/data_game.h"
#include "data/data_session.h"
#include "data/data_stories.h"
#include "data/data_story.h"
#include "data/data_web_page.h"
#include "history/history.h"
#include "history/history_item.h"
#include "history/view/history_view_element.h"
#include "history/view/media/history_view_document.h"
#include "history/view/media/history_view_gif.h"
#include "history/view/media/history_view_photo.h"
#include "main/main_session.h"
#include "ui/image/image_prepare.h"
#include "ui/painter.h"

namespace DHMediaBlur {
namespace {

[[nodiscard]] QString SettingKey(Kind kind) {
	switch (kind) {
	case Kind::Photo: return u"blur_photos"_q;
	case Kind::Video: return u"blur_videos"_q;
	case Kind::Sticker: return u"blur_stickers"_q;
	case Kind::File: return u"blur_files"_q;
	}
	Unexpected("Kind in DHMediaBlur::SettingKey.");
}

[[nodiscard]] std::optional<Kind> DocumentKind(
		not_null<const DocumentData*> document) {
	if (document->sticker()) {
		return Kind::Sticker;
	} else if (document->isAnimation()
		|| document->isVideoFile()
		|| document->isVideoMessage()) {
		return Kind::Video;
	} else if (document->hasThumbnail()) {
		return Kind::File;
	}
	return std::nullopt;
}

[[nodiscard]] std::optional<Kind> VisualKind(
		PhotoData *photo,
		DocumentData *document) {
	if (document) {
		return DocumentKind(document);
	} else if (photo) {
		return Kind::Photo;
	}
	return std::nullopt;
}

// The same classification as the views use, so whatever is shown
// blurred can also be unblurred from the menu and with Alt+K.
// To blur a new kind of message media, teach this function about it.
[[nodiscard]] std::optional<Kind> ItemKind(
		not_null<const HistoryItem*> item) {
	const auto media = item->media();
	if (!media) {
		return std::nullopt;
	} else if (const auto webpage = media->webpage()) {
		return VisualKind(webpage->photo, webpage->document);
	} else if (const auto kind = VisualKind(media->photo(), media->document())) {
		return kind;
	} else if (const auto game = media->game()) {
		return VisualKind(game->photo, game->document);
	} else if (const auto invoice = media->invoice()) {
		// Paid media shows its first part, other invoices their photo.
		if (!invoice->extendedMedia.empty()) {
			const auto &first = invoice->extendedMedia.front();
			return VisualKind(first->photo(), first->document());
		}
		return VisualKind(invoice->photo, nullptr);
	} else if (const auto storyId = media->storyId()) {
		const auto story = item->history()->owner().stories().lookup(storyId);
		return story
			? VisualKind((*story)->photo(), (*story)->document())
			: std::nullopt;
	}
	return std::nullopt;
}

} // namespace

std::vector<QString> KindSettingKeys() {
	return {
		SettingKey(Kind::Photo),
		SettingKey(Kind::Video),
		SettingKey(Kind::Sticker),
		SettingKey(Kind::File),
	};
}

QString StrengthSettingKey() {
	return u"blur_strength"_q;
}

std::optional<Kind> KindOf(not_null<const HistoryView::Media*> media) {
	const auto raw = media.get();
	if (dynamic_cast<const HistoryView::Photo*>(raw)) {
		return Kind::Photo;
	} else if (dynamic_cast<const HistoryView::Gif*>(raw)) {
		return Kind::Video;
	} else if (dynamic_cast<const HistoryView::Document*>(raw)) {
		// A video sent as a file is still a video.
		const auto document = media->getDocument();
		return document ? DocumentKind(document) : std::nullopt;
	}
	return std::nullopt;
}

bool IsBlurred(Kind kind, not_null<const HistoryItem*> item) {
	const auto chosen = item->history()->session().faLocalStore(
	).mediaBlurOverride(item->fullId());
	return chosen
		? *chosen
		: DHSettings::JsonSettings::GetBool(SettingKey(kind));
}

bool IsBlurredByDefault(not_null<const HistoryItem*> item) {
	const auto kind = ItemKind(item);
	return kind && DHSettings::JsonSettings::GetBool(SettingKey(*kind));
}

bool IsBlurred(
		not_null<const HistoryView::Media*> media,
		not_null<const HistoryItem*> item) {
	const auto kind = KindOf(media);
	return kind && IsBlurred(*kind, item);
}

bool HasBlurrableMedia(not_null<const HistoryItem*> item) {
	return ItemKind(item).has_value();
}

bool IsItemMediaBlurred(not_null<const HistoryItem*> item) {
	const auto kind = ItemKind(item);
	return kind && IsBlurred(*kind, item);
}

std::optional<FullMsgId> HoveredMediaItem(
		not_null<Main::Session*> session) {
	if (const auto link = ClickHandler::getActive()) {
		if (const auto file = dynamic_cast<FileClickHandler*>(link.get())) {
			const auto item = session->data().message(file->context());
			if (item && HasBlurrableMedia(item)) {
				return item->fullId();
			}
		}
	}
	// Not Element::Moused(): it stays set after the cursor leaves
	// the messages, Alt+K would toggle a message nobody points at.
	using HistoryView::Element;
	const auto views = {
		Element::HoveredLink(),
		Element::Hovered(),
	};
	for (const auto view : views) {
		if (view
			&& (&view->history()->session() == session)
			&& HasBlurrableMedia(view->data())) {
			return view->data()->fullId();
		}
	}
	return std::nullopt;
}

void Paint(
		Painter &p,
		QRect area,
		bool blurred,
		Fn<void(Painter&)> paint) {
	if (!blurred || area.isEmpty()) {
		paint(p);
		return;
	}
	const auto downscale = DHSettings::JsonSettings::GetInt(
		StrengthSettingKey());
	const auto full = area.size() * style::DevicePixelRatio();
	const auto small = QSize(
		std::max(full.width() / downscale, 1),
		std::max(full.height() / downscale, 1));
	auto image = QImage(small, QImage::Format_ARGB32_Premultiplied);
	image.fill(Qt::transparent);
	{
		auto q = Painter(&image);
		q.setRenderHint(QPainter::SmoothPixmapTransform);
		q.scale(
			small.width() / float64(area.width()),
			small.height() / float64(area.height()));
		q.translate(-area.topLeft());
		paint(q);
	}
	image = Images::Blur(std::move(image));

	auto hq = PainterHighQualityEnabler(p);
	p.drawImage(area, image);
}

void PaintKeepingOutside(
		Painter &p,
		QRect area,
		QRect outer,
		bool blurred,
		Fn<void(Painter&)> paint) {
	if (!blurred || area.isEmpty()) {
		paint(p);
		return;
	}
	p.save();
	p.setClipRegion(
		QRegion(outer).subtracted(QRegion(area)),
		Qt::IntersectClip);
	paint(p);
	p.restore();
	Paint(p, area, true, paint);
}

QImage BlurImage(QImage image) {
	if (image.isNull()) {
		return image;
	}
	const auto ratio = image.devicePixelRatio();
	const auto size = image.size();
	const auto downscale = DHSettings::JsonSettings::GetInt(
		StrengthSettingKey());
	auto small = image.scaled(
		std::max(size.width() / downscale, 1),
		std::max(size.height() / downscale, 1),
		Qt::IgnoreAspectRatio,
		Qt::SmoothTransformation
	).convertToFormat(QImage::Format_ARGB32_Premultiplied);
	small = Images::Blur(std::move(small));
	auto result = small.scaled(
		size,
		Qt::IgnoreAspectRatio,
		Qt::SmoothTransformation);
	result.setDevicePixelRatio(ratio);
	return result;
}

} // namespace DHMediaBlur
