#pragma once

#include "ui/painter.h"
#include "ui/rp_widget.h"
#include "ui/widgets/buttons.h"
#include "styles/style_basic.h"
#include "styles/style_chat_helpers.h"

namespace Exd {

class CharsCounter final : public Ui::RpWidget {
public:
	explicit CharsCounter(QWidget *parent) : RpWidget(parent) {
		setAttribute(Qt::WA_TransparentForMouseEvents);
		const auto &font = st::exdCharsCounter.style.font;
		resize(
			2 * style::ConvertScale(12),
			font->height + 2 * style::ConvertScale(5));
		if (style::Md3Grouped()) {
			Ui::SetMd3Panel(this, { QMargins(), height() / 2 });
		}
	}

	bool setCount(int count, int limit) {
		const auto close = (count * 10 >= limit * 9);
		const auto text = close
			? (QString::number(count) + u" / "_q + QString::number(limit))
			: QString::number(count);
		if (_text == text) {
			return false;
		}
		_text = text;
		const auto &font = st::exdCharsCounter.style.font;
		const auto now = font->width(text) + 2 * style::ConvertScale(12);
		update();
		if (now == width()) {
			return false;
		}
		resize(now, height());
		return true;
	}

protected:
	void paintEvent(QPaintEvent *e) override {
		auto p = QPainter(this);
		if (!Ui::InMd3Glass(this)) {
			auto hq = PainterHighQualityEnabler(p);
			const auto base = st::historyComposeAreaBg->c;
			const auto line = std::max(style::ConvertScale(1), 1);
			const auto half = line / 2.;
			const auto radius = height() / 2.;
			p.setPen(QPen(Ui::Md3PlaqueOutline(base), line));
			p.setBrush(Ui::Md3PlaqueBg(base));
			p.drawRoundedRect(
				QRectF(rect()).marginsRemoved({ half, half, half, half }),
				radius - half,
				radius - half);
		}
		p.setFont(st::exdCharsCounter.style.font);
		p.setPen(st::windowSubTextFg);
		p.drawText(rect(), _text, style::al_center);
	}

private:
	QString _text;

};

} // namespace Exd
