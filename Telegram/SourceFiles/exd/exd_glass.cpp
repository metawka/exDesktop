#include "exd/exd_glass.h"

#include "exd/exd_md3.h"
#include "ui/image/image_prepare.h"
#include "ui/painter.h"
#include "ui/widgets/buttons.h"
#include "styles/palette.h"
#include "styles/style_chat_helpers.h"

#include <QtGui/QPaintEngine>
#include <QtGui/QPainterPath>

namespace Exd {
namespace {

constexpr auto kRefreshDelay = crl::time(33);
constexpr auto kDownscale = 4;
constexpr auto kBlurRadius = 4;
constexpr auto kTintOpacity = 0.8;
constexpr auto kOutsideWallpaper = 0.5;
constexpr auto kFadeSteps = 8;

[[nodiscard]] QImage ResolveSource(QPainter &p) {
	const auto engine = p.paintEngine();
	const auto device = engine ? engine->paintDevice() : nullptr;
	if (!device) {
		return QImage();
	} else if (device->devType() == QInternal::Image) {
		const auto image = static_cast<const QImage*>(device);
		return (image->depth() == 32)
			? QImage(
				image->constBits(),
				image->width(),
				image->height(),
				image->bytesPerLine(),
				image->format())
			: QImage();
	} else if (device->devType() == QInternal::Pixmap) {
		auto image = static_cast<const QPixmap*>(device)->toImage();
		image.setDevicePixelRatio(1.);
		return (image.depth() == 32) ? image : QImage();
	}
	return QImage();
}

} // namespace

Glass::Glass(QWidget *parent, GlassDescriptor descriptor)
: RpWidget(parent)
, _descriptor(std::move(descriptor))
, _shadow(st::exdGlassShadow)
, _refreshTimer([=] {
	for (auto &band : _bands) {
		if (band.dirty) {
			band.force = true;
			update(band.rect);
		}
	}
}) {
	setAttribute(Qt::WA_TransparentForMouseEvents);
	_shadow.setExdColor(st::shadowFg->c);
	style::PaletteChanged(
	) | rpl::on_next([=] {
		_shadow.setExdColor(st::shadowFg->c);
		update();
	}, lifetime());
}

void Glass::collectPanels(GlassLayout &layout) const {
	const auto host = parentWidget();
	for (const auto widget : host->findChildren<QWidget*>()) {
		const auto panel = Ui::LookupMd3Panel(widget);
		if (!panel || !widget->isVisibleTo(host)) {
			continue;
		}
		const auto rect = QRect(
			widget->mapTo(host, QPoint()),
			widget->size()).marginsRemoved(panel->margins);
		if (rect.isEmpty()
			|| ranges::any_of(layout.shapes, [&](const GlassShape &shape) {
				return shape.rect.contains(rect);
			})) {
			continue;
		}
		layout.shapes.push_back({
			.rect = rect,
			.radius = panel->radius,
			.base = st::historyComposePillBg->c,
		});
	}
}

void Glass::syncBands(const GlassLayout &layout) {
	const auto skip = st::exdGlassFade;
	const auto middle = height() / 2;
	auto top = layout.topEdge;
	auto bottom = layout.bottomEdge ? layout.bottomEdge : height();
	for (const auto &shape : layout.shapes) {
		if (shape.rect.height() >= middle) {
			continue;
		} else if (shape.rect.center().y() < middle) {
			top = std::max(top, shape.rect.y() + shape.rect.height());
		} else {
			bottom = std::min(bottom, shape.rect.y());
		}
	}
	const auto apply = [&](Band &band, QRect wanted) {
		wanted = wanted.intersected(rect());
		if (band.rect != wanted) {
			band.rect = wanted;
			band.covered = band.covered.intersected(wanted);
			band.dirty = true;
			if (wanted.isEmpty()) {
				band.sharp = QImage();
				band.sharpArea = QRect();
				band.blurred = QImage();
				band.blurredRect = QRect();
			}
		}
	};
	apply(_bands[0], top ? QRect(0, 0, width(), top + skip) : QRect());
	apply(_bands[1], (bottom < height())
		? QRect(0, bottom - skip, width(), height() - bottom + skip)
		: QRect());
}

const Glass::Band *Glass::bandFor(QRect rect) const {
	for (const auto &band : _bands) {
		if (!band.blurred.isNull() && band.blurredRect.contains(rect)) {
			return &band;
		}
	}
	return nullptr;
}

void Glass::capture(QPainter &p, const QRegion &region) {
	const auto touched = ranges::any_of(_bands, [&](const Band &band) {
		return !band.rect.isEmpty() && region.intersects(band.rect);
	});
	const auto &transform = p.deviceTransform();
	if (!touched || transform.type() > QTransform::TxScale) {
		return;
	}
	const auto source = ResolveSource(p);
	if (source.isNull()) {
		return;
	}
	for (auto &band : _bands) {
		if (!band.rect.isEmpty() && region.intersects(band.rect)) {
			captureBand(band, source, transform, region);
		}
	}
}

void Glass::captureBand(
		Band &band,
		const QImage &source,
		const QTransform &transform,
		const QRegion &region) {
	const auto area = transform.mapRect(QRectF(band.rect)).toAlignedRect();
	if (area.isEmpty()) {
		return;
	}
	if (band.sharpArea != area
		|| band.sharp.size() != area.size()
		|| band.sharp.format() != source.format()) {
		auto sharp = QImage(area.size(), source.format());
		sharp.fill(st::windowBg->c);
		const auto common = band.sharpArea.intersected(area);
		if (!band.sharp.isNull()
			&& band.sharp.format() == source.format()
			&& !common.isEmpty()) {
			auto q = QPainter(&sharp);
			q.setCompositionMode(QPainter::CompositionMode_Source);
			q.drawImage(
				common.topLeft() - area.topLeft(),
				band.sharp,
				common.translated(-band.sharpArea.topLeft()));
		} else {
			band.covered = QRegion();
		}
		band.sharp = std::move(sharp);
		band.sharpArea = area;
		band.dirty = true;
	}
	band.covered += region.intersected(band.rect);
	const auto bits = band.sharp.bits();
	const auto perLine = band.sharp.bytesPerLine();
	for (const auto &part : region.intersected(band.rect)) {
		const auto from = transform.mapRect(
			QRectF(part)
		).toAlignedRect().intersected(area).intersected(source.rect());
		if (from.isEmpty()) {
			continue;
		}
		const auto bytes = size_t(from.width()) * 4;
		const auto left = (from.x() - area.x()) * 4;
		for (auto y = from.y(); y != from.y() + from.height(); ++y) {
			const auto src = source.constScanLine(y) + from.x() * 4;
			const auto dst = bits + (y - area.y()) * perLine + left;
			if (memcmp(dst, src, bytes) != 0) {
				memcpy(dst, src, bytes);
				band.dirty = true;
			}
		}
	}
	if (!band.dirty) {
		band.force = false;
		return;
	}
	const auto whole = QRegion(band.rect);
	const auto full = whole.subtracted(region).isEmpty();
	const auto ready = whole.subtracted(band.covered).isEmpty();
	if (!ready || (!full && !band.force)) {
		if (!_refreshTimer.isActive()) {
			_refreshTimer.callOnce(kRefreshDelay);
		}
		return;
	}
	const auto factor = kDownscale * style::DevicePixelRatio();
	auto small = band.sharp.scaled(
		std::max(area.width() / factor, 1),
		std::max(area.height() / factor, 1),
		Qt::IgnoreAspectRatio,
		Qt::SmoothTransformation);
	band.blurred = Images::BlurLargeImage(std::move(small), kBlurRadius);
	band.blurredRect = band.rect;
	band.dirty = false;
	band.force = false;
}

void Glass::paintMasked(
		QPainter &p,
		QRect area,
		Mask mask,
		Fn<void(QPainter&)> content) const {
	if (area.isEmpty()) {
		return;
	}
	const auto ratio = style::DevicePixelRatio();
	auto image = QImage(
		area.size() * ratio,
		QImage::Format_ARGB32_Premultiplied);
	image.setDevicePixelRatio(ratio);
	image.fill(Qt::transparent);
	{
		auto q = QPainter(&image);
		q.save();
		q.translate(-area.topLeft());
		q.setClipRect(area);
		content(q);
		q.restore();

		auto gradient = QLinearGradient(0, 0, 0, area.height());
		const auto steps = mask.smooth ? kFadeSteps : 1;
		for (auto i = 0; i <= steps; ++i) {
			const auto progress = i / float64(steps);
			const auto eased = progress * progress * (3. - 2. * progress);
			auto color = QColor(Qt::black);
			color.setAlphaF(mask.from + (mask.till - mask.from) * eased);
			gradient.setColorAt(progress, color);
		}
		q.setCompositionMode(QPainter::CompositionMode_DestinationIn);
		q.fillRect(QRect(QPoint(), area.size()), gradient);
	}
	p.drawImage(area.topLeft(), image);
}

void Glass::paintOutside(
		QPainter &p,
		const QRegion &region,
		const GlassLayout &layout,
		bool glass) {
	const auto paint = [&](QRect area, const Band &band, Mask mask) {
		const auto blur = !glass && !band.blurred.isNull();
		if (blur) {
			paintMasked(p, area, mask, [&](QPainter &q) {
				q.setRenderHint(QPainter::SmoothPixmapTransform);
				q.drawImage(band.blurredRect, band.blurred);
			});
			mask.from *= kOutsideWallpaper;
			mask.till *= kOutsideWallpaper;
		}
		paintMasked(p, area, mask, [&](QPainter &q) {
			_descriptor.paintWallpaper(q, area);
		});
	};
	const auto solid = [&](QRect area, const Band &band) {
		auto left = region.intersected(area);
		for (const auto &shape : layout.shapes) {
			const auto radius = std::min(
				shape.radius,
				shape.rect.height() / 2);
			left -= shape.rect.adjusted(radius, 0, -radius, 0);
			left -= shape.rect.adjusted(0, radius, 0, -radius);
		}
		for (const auto &part : left) {
			paint(part, band, {});
		}
	};
	const auto size = st::exdGlassFade;
	if (const auto edge = layout.topEdge; edge > 0) {
		solid({ 0, 0, width(), edge }, _bands[0]);
		const auto strip = QRect(0, edge, width(), size);
		if (region.intersects(strip)) {
			paint(strip, _bands[0], { 1., 0., true });
		}
	}
	if (const auto edge = layout.bottomEdge; edge > 0 && edge < height()) {
		solid({ 0, edge, width(), height() - edge }, _bands[1]);
		const auto bottomSize = st::exdGlassFadeBottom;
		const auto strip = QRect(
			0,
			edge - bottomSize,
			width(),
			bottomSize);
		if (region.intersects(strip)) {
			paint(strip, _bands[1], { 0., 1., true });
		}
	}
}

void Glass::paintShape(
		QPainter &p,
		const GlassShape &shape,
		bool glass) {
	const auto radius = std::min(shape.radius, shape.rect.height() / 2);
	_shadow.paint(p, shape.rect, radius);

	auto hq = PainterHighQualityEnabler(p);
	auto bg = Ui::Md3PlaqueBg(shape.base);
	p.setPen(Qt::NoPen);
	const auto inside = shape.rect.intersected(rect());
	if (const auto band = glass ? bandFor(inside) : nullptr) {
		auto transform = QTransform::fromTranslate(
			band->blurredRect.x(),
			band->blurredRect.y());
		transform.scale(
			band->blurredRect.width() / float64(band->blurred.width()),
			band->blurredRect.height() / float64(band->blurred.height()));
		auto brush = QBrush(band->blurred);
		brush.setTransform(transform);
		p.setBrush(brush);
		p.drawRoundedRect(shape.rect, radius, radius);
		bg.setAlphaF(kTintOpacity);
	}
	p.setBrush(bg);
	p.drawRoundedRect(shape.rect, radius, radius);

	const auto line = std::max(style::ConvertScale(1), 1);
	const auto half = line / 2.;
	p.setPen(QPen(Ui::Md3PlaqueOutline(shape.base), line));
	p.setBrush(Qt::NoBrush);
	p.drawRoundedRect(
		QRectF(shape.rect).marginsRemoved({ half, half, half, half }),
		radius - half,
		radius - half);
}

void Glass::paintEvent(QPaintEvent *e) {
	if (_descriptor.skipPaint(e)) {
		return;
	}
	auto layout = _descriptor.layout();
	if (!layout.active) {
		return;
	}
	collectPanels(layout);
	syncBands(layout);

	const auto &region = e->region();
	const auto glass = Md3::PanelsGlass();
	auto p = Painter(this);
	capture(p, region);
	paintOutside(p, region, layout, glass);
	const auto extend = _shadow.extend();
	for (const auto &shape : layout.shapes) {
		if (region.intersects(shape.rect.marginsAdded(extend))) {
			paintShape(p, shape, glass);
		}
	}
	if (_descriptor.paintOver) {
		_descriptor.paintOver(p, e->rect());
	}
}

} // namespace Exd
