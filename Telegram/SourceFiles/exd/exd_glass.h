#pragma once

#include "base/timer.h"
#include "ui/rp_widget.h"
#include "ui/widgets/shadow.h"

class Painter;

namespace Exd {

struct GlassShape {
	QRect rect;
	int radius = 0;
	QColor base;
};

struct GlassLayout {
	bool active = false;
	int topEdge = 0;
	int bottomEdge = 0;
	std::vector<GlassShape> shapes;
};

struct GlassDescriptor {
	Fn<GlassLayout()> layout;
	Fn<void(QPainter &p, QRect clip)> paintWallpaper;
	Fn<void(Painter &p, QRect clip)> paintOver;
	Fn<bool(not_null<QPaintEvent*>)> skipPaint;
};

class Glass final : public Ui::RpWidget {
public:
	Glass(QWidget *parent, GlassDescriptor descriptor);

private:
	struct Band {
		QRect rect;
		QImage sharp;
		QRect sharpArea;
		QRegion covered;
		QImage blurred;
		QRect blurredRect;
		bool dirty = true;
		bool force = false;
	};
	struct Mask {
		float64 from = 1.;
		float64 till = 1.;
		bool smooth = false;
	};

	void paintEvent(QPaintEvent *e) override;

	void collectPanels(GlassLayout &layout) const;
	void syncBands(const GlassLayout &layout);
	void capture(QPainter &p, const QRegion &region);
	void captureBand(
		Band &band,
		const QImage &source,
		const QTransform &transform,
		const QRegion &region);
	void paintOutside(
		QPainter &p,
		const QRegion &region,
		const GlassLayout &layout,
		bool glass);
	void paintMasked(
		QPainter &p,
		QRect area,
		Mask mask,
		Fn<void(QPainter&)> content) const;
	void paintShape(
		QPainter &p,
		const GlassShape &shape,
		bool glass);
	[[nodiscard]] const Band *bandFor(QRect rect) const;

	const GlassDescriptor _descriptor;
	Ui::BoxShadow _shadow;
	std::array<Band, 2> _bands;
	base::Timer _refreshTimer;

};

} // namespace Exd
