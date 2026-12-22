#pragma once

#include "lang/lang_keys.h"
#include "ui/effects/animations.h"
#include "ui/painter.h"
#include "ui/rp_widget.h"
#include "styles/style_intro.h"

#include <QtGui/QPainterPath>

namespace Intro::details {

class ExdPanel final : public Ui::RpWidget {
public:
	explicit ExdPanel(QWidget *parent) : RpWidget(parent) {
		setAttribute(Qt::WA_OpaquePaintEvent);
		_to = Shape(0);
		_from = _to;
	}

	void showShape(int index) {
		if (_index == index) {
			return;
		}
		_from = current();
		_to = Shape(index);
		_index = index;
		_morph.start(
			[=] { update(); },
			0.,
			1.,
			crl::time(900),
			anim::easeOutQuint);
	}

protected:
	void paintEvent(QPaintEvent *e) override {
		auto p = QPainter(this);
		auto hq = PainterHighQualityEnabler(p);
		p.fillRect(e->rect(), QColor(255, 106, 85));

		const auto &titleFont = st::exdIntroBrandTitle;
		const auto &aboutFont = st::exdIntroBrandAbout;
		const auto skip = st::exdIntroBrandSkip;
		const auto inner = std::max(width() - 2 * skip, 1);
		const auto about = tr::lng_exd_intro_about(tr::now);
		const auto aboutHeight = QFontMetrics(aboutFont->f).boundingRect(
			QRect(0, 0, inner, 1 << 16),
			Qt::AlignLeft | Qt::TextWordWrap,
			about).height();
		const auto aboutTop = height() - skip - aboutHeight;
		const auto titleTop = aboutTop
			- style::ConvertScale(12)
			- titleFont->height;
		p.setPen(Qt::white);
		p.setFont(aboutFont);
		p.drawText(
			QRect(skip, aboutTop, inner, aboutHeight),
			Qt::AlignLeft | Qt::TextWordWrap,
			about);
		p.setFont(titleFont);
		p.drawText(
			skip,
			titleTop + titleFont->ascent,
			u"exDesktop"_q);

		const auto area = QRectF(
			skip,
			skip,
			inner,
			std::min(
				titleTop - 2. * skip,
				double(style::ConvertScale(320))));
		if (area.height() < style::ConvertScale(60)) {
			return;
		}
		p.setPen(Qt::NoPen);
		p.setBrush(Qt::white);
		for (const auto &tile : current()) {
			paintTile(p, area, tile);
		}
	}

private:
	struct Tile {
		std::array<double, 4> rect;
		std::array<double, 4> radius;
	};
	using Tiles = std::array<Tile, 3>;

	[[nodiscard]] static Tiles Shape(int index) {
		static const auto shapes = std::array<Tiles, 5>{ {
			{ {
				{ { 0, 0, 29, 40 }, { 64, 4, 4, 4 } },
				{ { 29, 0, 71, 40 }, { 4, 64, 4, 4 } },
				{ { 0, 40, 100, 60 }, { 4, 4, 64, 64 } },
			} },
			{ {
				{ { 0, 0, 60, 46 }, { 90, 90, 90, 90 } },
				{ { 60, 0, 40, 46 }, { 36, 36, 36, 36 } },
				{ { 0, 46, 100, 54 }, { 36, 36, 36, 36 } },
			} },
			{ {
				{ { 0, 0, 32, 100 }, { 60, 60, 60, 60 } },
				{ { 32, 0, 68, 44 }, { 32, 32, 32, 32 } },
				{ { 32, 44, 68, 56 }, { 110, 110, 110, 110 } },
			} },
			{ {
				{ { 0, 0, 100, 44 }, { 80, 80, 80, 80 } },
				{ { 0, 44, 48, 56 }, { 32, 32, 32, 32 } },
				{ { 48, 44, 52, 56 }, { 110, 110, 110, 110 } },
			} },
			{ {
				{ { 0, 0, 50, 60 }, { 110, 110, 110, 110 } },
				{ { 50, 0, 50, 60 }, { 32, 32, 32, 32 } },
				{ { 0, 60, 100, 40 }, { 70, 70, 70, 70 } },
			} },
		} };
		return shapes[std::clamp(index, 0, 4)];
	}
	[[nodiscard]] Tiles current() const {
		const auto progress = _morph.value(1.);
		auto result = _to;
		const auto mix = [&](double a, double b) {
			return a + (b - a) * progress;
		};
		for (auto i = 0; i != 3; ++i) {
			for (auto j = 0; j != 4; ++j) {
				result[i].rect[j] = mix(_from[i].rect[j], _to[i].rect[j]);
				result[i].radius[j] = mix(
					_from[i].radius[j],
					_to[i].radius[j]);
			}
		}
		return result;
	}
	static void paintTile(QPainter &p, QRectF area, const Tile &tile) {
		const auto half = style::ConvertScaleExact(14.) / 2.;
		const auto [l, t, w, h] = tile.rect;
		const auto edge = [&](double value) {
			return half * std::clamp(value / 8., 0., 1.);
		};
		const auto rect = QRectF(
			area.x() + l * area.width() / 100. + edge(l),
			area.y() + t * area.height() / 100. + edge(t),
			w * area.width() / 100. - edge(l) - edge(100. - l - w),
			h * area.height() / 100. - edge(t) - edge(100. - t - h));
		if (rect.width() <= 0. || rect.height() <= 0.) {
			return;
		}
		const auto limit = std::min(rect.width(), rect.height()) / 2.;
		const auto radius = [&](int index) {
			return std::min(
				style::ConvertScaleExact(tile.radius[index]),
				limit);
		};
		const auto tl = radius(0);
		const auto tr = radius(1);
		const auto br = radius(2);
		const auto bl = radius(3);
		auto path = QPainterPath();
		path.moveTo(rect.left() + tl, rect.top());
		path.lineTo(rect.right() - tr, rect.top());
		path.arcTo(rect.right() - 2 * tr, rect.top(), 2 * tr, 2 * tr, 90, -90);
		path.lineTo(rect.right(), rect.bottom() - br);
		path.arcTo(
			rect.right() - 2 * br,
			rect.bottom() - 2 * br,
			2 * br,
			2 * br,
			0,
			-90);
		path.lineTo(rect.left() + bl, rect.bottom());
		path.arcTo(
			rect.left(),
			rect.bottom() - 2 * bl,
			2 * bl,
			2 * bl,
			270,
			-90);
		path.lineTo(rect.left(), rect.top() + tl);
		path.arcTo(rect.left(), rect.top(), 2 * tl, 2 * tl, 180, -90);
		path.closeSubpath();
		p.drawPath(path);
	}

	int _index = 0;
	Tiles _from;
	Tiles _to;
	Ui::Animations::Simple _morph;

};

} // namespace Intro::details
