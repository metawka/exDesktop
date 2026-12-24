#include "exd/exd_winter.h"

#include "base/random.h"
#include "base/timer.h"
#include "exd/exd_config.h"
#include "ui/painter.h"
#include "ui/power_saving.h"
#include "ui/rp_widget.h"
#include "styles/style_widgets.h"

#include <QtCore/QDate>
#include <QtGui/QPainterPath>
#include <QtGui/QWindow>
#include <QtWidgets/QApplication>

namespace Exd::Winter {
namespace {

#ifdef Q_OS_WIN
constexpr auto kOverlay = true;
#else // Q_OS_WIN
constexpr auto kOverlay = false;
#endif // Q_OS_WIN
constexpr auto kFrame = crl::time(33);
constexpr auto kRecheck = 30 * 60 * crl::time(1000);
constexpr auto kSprites = 5;
constexpr auto kFade = 0.012;

[[nodiscard]] bool Season(QDate date) {
	return (date.month() == 12 && date.day() >= 15)
		|| (date.month() == 1 && date.day() <= 14);
}

[[nodiscard]] rpl::variable<bool> &ActiveVariable() {
	static auto result = rpl::variable<bool>(false);
	static auto lifetime = rpl::lifetime();
	static auto timer = std::unique_ptr<base::Timer>();
	if (!timer) {
		const auto check = [] {
			const auto mode = Mode(Int(u"winter_mode"_q));
			result = (mode == Mode::Always)
				|| (mode == Mode::Auto && Season(QDate::currentDate()));
		};
		timer = std::make_unique<base::Timer>(check);
		timer->callEach(kRecheck);
		Config::Instance().intChanges(
			u"winter_mode"_q
		) | rpl::on_next(check, lifetime);
	}
	return result;
}

[[nodiscard]] float64 Random() {
	return base::RandomValue<uint32>() / 4294967296.;
}

[[nodiscard]] QImage Sprite(int index, int side, QColor color) {
	const auto ratio = style::DevicePixelRatio();
	auto result = QImage(
		QSize(side, side) * ratio,
		QImage::Format_ARGB32_Premultiplied);
	result.setDevicePixelRatio(ratio);
	result.fill(Qt::transparent);
	auto p = QPainter(&result);
	auto hq = PainterHighQualityEnabler(p);
	const auto center = side / 2.;
	if (index < 3) {
		p.setPen(Qt::NoPen);
		p.setBrush(color);
		const auto radius = side * .36;
		p.drawEllipse(QPointF(center, center), radius, radius);
		return result;
	}
	p.translate(center, center);
	p.setPen(QPen(color, std::max(side * .08, 1.), Qt::SolidLine, Qt::RoundCap));
	const auto length = side * .42;
	for (auto i = 0; i != 6; ++i) {
		p.drawLine(QPointF(0, 0), QPointF(0, -length));
		p.drawLine(
			QPointF(0, -length * .62),
			QPointF(length * .24, -length * .88));
		p.drawLine(
			QPointF(0, -length * .62),
			QPointF(-length * .24, -length * .88));
		p.rotate(60);
	}
	return result;
}

struct Flake {
	float64 x = 0.;
	float64 y = 0.;
	float64 speed = 0.;
	float64 sway = 0.;
	float64 phase = 0.;
	float64 alpha = 0.;
	int sprite = 0;
};

class Snow final : public Ui::RpWidget {
public:
	explicit Snow(not_null<Ui::RpWidget*> body)
	: RpWidget(kOverlay ? body->window() : body.get())
	, _body(body.get())
	, _timer([=] { step(); }) {
		setAttribute(Qt::WA_TransparentForMouseEvents);
		setAttribute(Qt::WA_NoSystemBackground);
		setFocusPolicy(Qt::NoFocus);
		if (kOverlay) {
			setWindowFlags(Qt::Tool
				| Qt::FramelessWindowHint
				| Qt::NoDropShadowWindowHint
				| Qt::WindowTransparentForInput
				| Qt::WindowDoesNotAcceptFocus);
			setAttribute(Qt::WA_TranslucentBackground);
			setAttribute(Qt::WA_ShowWithoutActivating);
			hide();
		}
		body->sizeValue() | rpl::on_next([=](QSize size) {
			if (!kOverlay) {
				setGeometry(QRect(QPoint(), size));
			} else if (isVisible()) {
				follow();
			}
			fill();
		}, lifetime());
		style::PaletteChanged() | rpl::on_next([=] {
			_sprites.clear();
		}, lifetime());
		rpl::combine(
			ActiveValue(),
			Config::Instance().boolChanges(u"winter_snow"_q),
			Config::Instance().intChanges(u"winter_density"_q)
		) | rpl::on_next([=](bool active, bool snow, int) {
			_enabled = active && snow;
			_flakes.clear();
			if (_enabled) {
				_visible = 0.;
				if (!kOverlay) {
					show();
					raise();
				}
				fill();
				_timer.callEach(kFrame);
			} else {
				_timer.cancel();
				hide();
			}
		}, lifetime());
	}

protected:
	void paintEvent(QPaintEvent *e) override {
		if (_visible <= 0.
			|| _sprites.empty()
			|| qApp->property("exdRendering").toBool()) {
			return;
		}
		auto p = QPainter(this);
		const auto limit = float64(height());
		for (const auto &flake : _flakes) {
			const auto rest = std::clamp(
				(limit - flake.y) / (limit * .25),
				0.,
				1.);
			p.setOpacity(flake.alpha * rest * _visible);
			p.drawImage(position(flake), _sprites[flake.sprite]);
		}
	}

private:
	[[nodiscard]] QPointF position(const Flake &flake) const {
		const auto &sprite = _sprites[flake.sprite];
		const auto side = sprite.width() / sprite.devicePixelRatio();
		return {
			flake.x + std::sin(flake.phase) * flake.sway - side / 2.,
			flake.y - side / 2.,
		};
	}
	[[nodiscard]] QRect area(const Flake &flake) const {
		const auto &sprite = _sprites[flake.sprite];
		const auto side = sprite.width() / sprite.devicePixelRatio();
		return QRectF(position(flake), QSizeF(side, side))
			.toAlignedRect()
			.marginsAdded({ 1, 1, 1, 1 });
	}
	void prepareSprites() {
		if (!_sprites.empty()) {
			return;
		}
		const auto dark = st::windowBg->c.lightnessF() < .5;
		const auto color = dark ? QColor(236, 242, 250) : QColor(120, 156, 198);
		const auto sides = std::array{ 4, 6, 8, 13, 17 };
		for (auto i = 0; i != kSprites; ++i) {
			_sprites.push_back(
				Sprite(i, style::ConvertScale(sides[i]), color));
		}
	}
	void reset(Flake &flake, bool anywhere) {
		flake.x = Random() * width();
		flake.y = anywhere
			? (Random() * height())
			: -style::ConvertScale(20) * Random();
		const auto kind = Random();
		flake.sprite = (kind < .4)
			? 0
			: (kind < .72)
			? 1
			: (kind < .88)
			? 2
			: (kind < .96)
			? 3
			: 4;
		flake.speed = style::ConvertScale(1.)
			* (.55 + .17 * flake.sprite + .5 * Random());
		flake.sway = style::ConvertScale(4.) * (1. + 2. * Random());
		flake.phase = Random() * 6.28;
		flake.alpha = .35 + .4 * Random();
	}
	void fill() {
		if (!_enabled || size().isEmpty()) {
			return;
		}
		const auto unit = style::ConvertScale(1.);
		const auto area = (width() / unit) * (height() / unit);
		const auto density = std::clamp(Int(u"winter_density"_q), 0, 2);
		const auto per = (density == 0)
			? 24000.
			: (density == 1)
			? 13000.
			: 7000.;
		const auto count = std::clamp(int(area / per), 12, 260);
		while (int(_flakes.size()) > count) {
			_flakes.pop_back();
		}
		while (int(_flakes.size()) < count) {
			_flakes.push_back({});
			reset(_flakes.back(), true);
		}
	}
	void follow() {
		const auto target = QRect(
			_body->mapToGlobal(QPoint()),
			_body->size());
		if (geometry() != target) {
			setGeometry(target);
			fill();
		}
	}
	void step() {
		if (!_body) {
			return;
		}
		const auto top = _body->window();
		const auto shown = top->isActiveWindow()
			&& !top->isMinimized()
			&& _body->isVisible()
			&& !qApp->property("exdSnowPaused").toBool()
			&& !PowerSaving::On(PowerSaving::kChatBackground);
		if (!shown && _visible <= 0.) {
			return;
		}
		_visible = std::clamp(_visible + (shown ? 1 : -4) * kFade, 0., 1.);
		if (kOverlay) {
			if (_visible <= 0. || top->isMinimized() || !top->isVisible()) {
				_visible = 0.;
				hide();
				return;
			}
			follow();
			if (!isVisible()) {
				show();
			}
		} else if (parentWidget()->children().back() != this) {
			raise();
		}
		prepareSprites();
		auto dirty = QRegion();
		for (auto &flake : _flakes) {
			const auto was = area(flake);
			flake.y += flake.speed;
			flake.phase += .025;
			if (flake.y > height()) {
				reset(flake, false);
				dirty += was;
				dirty += area(flake);
			} else {
				dirty += was.united(area(flake));
			}
		}
		update(dirty);
	}

	const QPointer<Ui::RpWidget> _body;
	std::vector<Flake> _flakes;
	std::vector<QImage> _sprites;
	float64 _visible = 0.;
	bool _enabled = false;
	base::Timer _timer;

};

} // namespace

bool Active() {
	return ActiveVariable().current();
}

rpl::producer<bool> ActiveValue() {
	return ActiveVariable().value();
}

void Attach(not_null<Ui::RpWidget*> body) {
	Ui::CreateChild<Snow>(body.get());
}

// Hat
void PaintHat(QPainter &p, QRect logo) {
	const auto side = float64(logo.width());
	p.save();
	auto hq = PainterHighQualityEnabler(p);
	p.translate(logo.x() + side * .2, logo.y() + side * .13);
	p.rotate(-24);
	p.scale(side / 34., side / 34.);
	p.setPen(Qt::NoPen);

	auto cone = QPainterPath();
	cone.moveTo(-8.5, 0.);
	cone.cubicTo(-7., -7., -2., -12., 4., -12.5);
	cone.cubicTo(8., -12.8, 11., -10., 12.5, -5.5);
	cone.cubicTo(9., -7.5, 7.5, -6., 8.5, 0.);
	cone.closeSubpath();
	p.setBrush(QColor(0xD8, 0x2F, 0x3C));
	p.drawPath(cone);

	auto shade = QPainterPath();
	shade.moveTo(4., -12.5);
	shade.cubicTo(8., -12.8, 11., -10., 12.5, -5.5);
	shade.cubicTo(9., -7.5, 7.5, -6., 8.5, 0.);
	shade.cubicTo(5., -3., 5.5, -8., 4., -12.5);
	shade.closeSubpath();
	p.setBrush(QColor(0xB3, 0x20, 0x2E));
	p.drawPath(shade);

	p.setBrush(QColor(0xF7, 0xF9, 0xFC));
	p.drawRoundedRect(QRectF(-10.5, -2.4, 21., 5.2), 2.6, 2.6);
	p.drawEllipse(QPointF(13., -4.), 2.8, 2.8);
	p.restore();
}

} // namespace Exd::Winter
