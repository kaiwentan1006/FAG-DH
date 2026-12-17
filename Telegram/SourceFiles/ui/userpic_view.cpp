/*
This file is part of DHgram Desktop,
the unofficial desktop client based on Telegram Desktop.

For license and copyright information please follow this link:
https://github.com/kaiwentan1006/FAG-DH/blob/main/LEGAL
*/

#include "dh/settings/dh_settings.h"

#include "ui/userpic_view.h"

#include "ui/empty_userpic.h"
#include "ui/painter.h"
#include "ui/image/image_prepare.h"

namespace Ui {

float64 ForumUserpicRadiusMultiplier() {
	return 0.3;
}

bool PeerUserpicLoading(const PeerUserpicView &view) {
	return view.cloud && view.cloud->isNull();
}

void ValidateUserpicCache(
		PeerUserpicView &view,
		const QImage *cloud,
		const EmptyUserpic *empty,
		int size,
		PeerUserpicShape shape) {
	Expects(cloud != nullptr || empty != nullptr);

	const auto full = QSize(size, size);
	const auto version = style::PaletteVersion();
	const auto shapeValue = static_cast<uint32>(shape) & 3;

	// DHgram: optional custom corner radius for every userpic shape
	// except the monoforum one, part of the cache key.
	const auto roundness = DHSettings::JsonSettings::UserpicRoundness();
	const auto roundnessKey = roundness
		? std::clamp(int(std::lround(*roundness * 100)), 0, 100)
		: -1;

	const auto regenerate = (view.cached.size() != QSize(size, size))
		|| (view.shape != shapeValue)
		|| (view.roundness != roundnessKey)
		|| (cloud && !view.empty.null())
		|| (empty && empty != view.empty.get())
		|| (empty && view.paletteVersion != version);
	if (!regenerate) {
		return;
	}
	view.empty = empty;
	view.shape = shapeValue;
	view.roundness = roundnessKey;
	view.paletteVersion = version;

	const auto forum = (shape == PeerUserpicShape::Forum);
	const auto monoforum = (shape == PeerUserpicShape::Monoforum);

	// Radius in pixels of the cached image, std::nullopt for a circle.
	const auto radius = [&]() -> std::optional<float64> {
		if (roundness) {
			return size * *roundness;
		} else if (forum) {
			return size * Ui::ForumUserpicRadiusMultiplier();
		}
		return std::nullopt;
	}();

	if (cloud) {
		view.cached = cloud->scaled(
			full,
			Qt::IgnoreAspectRatio,
			Qt::SmoothTransformation);
		if (monoforum) {
			view.cached = Ui::ApplyMonoforumShape(std::move(view.cached));
		} else if (radius) {
			// CornersMask takes the radius in logical pixels.
			view.cached = Images::Round(
				std::move(view.cached),
				Images::CornersMask(*radius / style::DevicePixelRatio()));
		} else {
			view.cached = Images::Circle(std::move(view.cached));
		}
	} else {
		if (view.cached.size() != full) {
			view.cached = QImage(full, QImage::Format_ARGB32_Premultiplied);
		}
		view.cached.fill(Qt::transparent);

		auto p = QPainter(&view.cached);
		if (monoforum) {
			empty->paintMonoforum(p, 0, 0, size, size);
		} else if (radius) {
			empty->paintRounded(p, 0, 0, size, size, int(*radius));
		} else {
			empty->paintCircle(p, 0, 0, size, size);
		}
	}
}

} // namespace Ui
