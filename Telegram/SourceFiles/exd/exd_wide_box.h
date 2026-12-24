#pragma once

#include "ui/effects/animations.h"

#include "base/event_filter.h"
#include "exd/exd_grouped_row.h"
#include "ui/layers/generic_box.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/checkbox.h"
#include "ui/widgets/scroll_area.h"
#include "ui/wrap/vertical_layout.h"
#include "styles/style_info.h"
#include "styles/style_layers.h"
#include "styles/style_settings.h"
#include "styles/style_widgets.h"

#include <QtCore/QPointer>
#include <QtGui/QtEvents>

namespace Exd::WideBox {

struct Parts {
	Ui::RpWidget *root = nullptr;
	Ui::VerticalLayout *side = nullptr;
	Ui::VerticalLayout *foot = nullptr;
	Ui::VerticalLayout *body = nullptr;
	Ui::ScrollArea *scroll = nullptr;
	bool narrow = false;
};

[[nodiscard]] inline int Px(int value) {
	return style::ConvertScale(value);
}

[[nodiscard]] inline bool Narrow(QSize outer) {
	return outer.width() < Px(620);
}

[[nodiscard]] inline QSize Size(QSize outer, int wanted = 912) {
	const auto skip = Px(24);
	if (Narrow(outer)) {
		return QSize(
			std::max(outer.width() - skip, Px(300)),
			std::max(std::min(outer.height() - skip, Px(620)), Px(300)));
	}
	const auto width = std::max(std::min({
		outer.width() - skip,
		(outer.height() - skip) * 16 / 9,
		Px(wanted),
	}), Px(560));
	return QSize(width, width * 9 / 16);
}

[[nodiscard]] inline QColor SideFill() {
	return style::Md3Grouped()
		? Ui::Md3PlaqueBg(st::windowBg->c)
		: st::windowBgOver->c;
}

[[nodiscard]] inline QBrush TonalBrush(QColor base) {
	return QBrush(anim::color(base, st::windowBgActive->c, .2));
}

inline void OnWindowResize(
		not_null<QWidget*> context,
		not_null<QWidget*> outer,
		Fn<void()> callback) {
	base::install_event_filter(context, outer, [=](not_null<QEvent*> e) {
		if (e->type() == QEvent::Resize) {
			crl::on_main(context, callback);
		}
		return base::EventFilterResult::Continue;
	});
}

// Size
inline void Apply(
		not_null<Ui::GenericBox*> box,
		not_null<Ui::RpWidget*> root,
		QSize updated) {
	root->resize(updated);
	box->exdResize(updated.width(), updated.height());
	for (auto w = root->parentWidget(); w; w = w->parentWidget()) {
		const auto viewport = w->parentWidget();
		const auto area = viewport
			? dynamic_cast<Ui::ScrollArea*>(viewport->parentWidget())
			: nullptr;
		if (area && area->widget() == w) {
			if (const auto wrap = dynamic_cast<Ui::RpWidget*>(w)) {
				wrap->resizeToWidth(updated.width());
			}
			break;
		}
	}
	root->resize(updated);
}

[[nodiscard]] inline not_null<Ui::RpWidget*> SetupRoot(
		not_null<Ui::GenericBox*> box,
		not_null<QWidget*> outer) {
	const auto size = Size(outer->size());
	box->setStyle(st::exdInstallBox);
	box->setNoContentMargin(true);
	box->setWidth(size.width());
	box->setMaxHeight(size.height());
	const auto root = box->addRow(
		object_ptr<Ui::RpWidget>(box),
		style::margins());
	root->resize(size);
	OnWindowResize(root, outer, [=] {
		const auto updated = Size(outer->size());
		if (updated != root->size()) {
			Apply(box, root, updated);
		}
	});
	return root;
}

// Columns
inline void FillRoot(not_null<Ui::RpWidget*> root, Parts &result) {
	result.root = root;
	const auto panel = Ui::CreateChild<Ui::RpWidget>(root);
	const auto scroll = Ui::CreateChild<Ui::ScrollArea>(
		root,
		st::defaultScrollArea);
	result.scroll = scroll;
	const auto inner = scroll->setOwnedWidget(
		object_ptr<Ui::VerticalLayout>(scroll));
	const auto foot = Ui::CreateChild<Ui::VerticalLayout>(
		result.narrow ? root.get() : panel);
	result.foot = foot;

	auto sideScroll = (Ui::ScrollArea*)nullptr;
	if (result.narrow) {
		panel->hide();
		result.side = inner->add(object_ptr<Ui::VerticalLayout>(inner));
	} else {
		sideScroll = Ui::CreateChild<Ui::ScrollArea>(
			panel,
			st::defaultScrollArea);
		result.side = sideScroll->setOwnedWidget(
			object_ptr<Ui::VerticalLayout>(sideScroll));
		panel->paintRequest() | rpl::on_next([=] {
			auto p = QPainter(panel);
			auto hq = PainterHighQualityEnabler(p);
			const auto radius = st::boxRadius;
			p.setClipRect(panel->rect());
			p.setPen(Qt::NoPen);
			p.setBrush(SideFill());
			p.drawRoundedRect(
				panel->rect().adjusted(0, 0, 2 * radius, 0),
				radius,
				radius);
		}, panel->lifetime());
	}
	result.body = inner->add(
		object_ptr<Ui::VerticalLayout>(inner),
		result.narrow
			? style::margins(Px(10), Px(12), Px(10), Px(12))
			: style::margins(Px(20), Px(22), Px(20), Px(24)));

	const auto narrow = result.narrow;
	const auto side = result.side;
	const auto layout = [=] {
		const auto width = root->width();
		const auto height = root->height();
		if (width <= 0 || height <= 0) {
			return;
		}
		if (narrow) {
			foot->resizeToWidth(width);
			foot->moveToLeft(0, height - foot->height(), width);
			scroll->setGeometry(0, 0, width, height - foot->height());
			inner->resizeToWidth(width);
			return;
		}
		const auto left = std::min(Px(300), width * 2 / 5);
		panel->setGeometry(0, 0, left, height);
		foot->resizeToWidth(left);
		foot->moveToLeft(0, height - foot->height(), left);
		sideScroll->setGeometry(0, 0, left, height - foot->height());
		side->resizeToWidth(left);
		scroll->setGeometry(left, 0, width - left, height);
		inner->resizeToWidth(width - left);
	};
	rpl::merge(
		root->sizeValue() | rpl::to_empty,
		foot->heightValue() | rpl::to_empty
	) | rpl::on_next(layout, root->lifetime());
}

[[nodiscard]] inline Parts Setup(
		not_null<Ui::GenericBox*> box,
		not_null<QWidget*> outer) {
	const auto size = Size(outer->size());
	auto result = Parts();
	result.narrow = Narrow(outer->size());
	box->setStyle(st::exdInstallBox);
	box->setNoContentMargin(true);
	box->setWidth(size.width());
	box->setMaxHeight(size.height());

	const auto root = box->addRow(
		object_ptr<Ui::RpWidget>(box),
		style::margins());
	root->resize(size);
	result.root = root;

	FillRoot(root, result);
	const auto narrow = result.narrow;

	OnWindowResize(root, outer, [=] {
		auto now = outer->size();
		if (Narrow(now) != narrow) {
			now.setWidth(narrow
				? std::min(now.width(), Px(619))
				: std::max(now.width(), Px(620)));
		}
		const auto updated = Size(now);
		if (updated == root->size()) {
			return;
		}
		Apply(box, root, updated);
	});
	return result;
}

// Single column
inline void Fix(
		not_null<Ui::GenericBox*> box,
		not_null<QWidget*> outer,
		bool bars) {
	const auto size = Size(outer->size(), 800);
	const auto &st = st::defaultBox;
	const auto extra = bars
		? (st::boxTitleHeight
			+ st.buttonPadding.top()
			+ st.buttonHeight
			+ st.buttonPadding.bottom())
		: 0;
	const auto height = std::max(size.height() - extra, Px(200));
	box->setWidth(size.width());
	box->setMinHeight(height);
	box->setMaxHeight(height);
}

// Toggle
class ToggleRow final : public Ui::AbstractButton {
public:
	ToggleRow(
		QWidget *parent,
		const QString &title,
		const QString &about,
		bool checked,
		bool first,
		bool last)
	: AbstractButton(parent)
	, _title(title)
	, _about(about)
	, _toggle(st::infoProfileToggle, checked, [=] { update(); })
	, _first(first)
	, _last(last) {
		setAccessibleName(title);
		setClickedCallback([=] {
			_toggle.setChecked(!_toggle.checked(), anim::type::normal);
			if (_changed) {
				_changed(_toggle.checked());
			}
		});
	}

	void setChanged(Fn<void(bool)> changed) {
		_changed = std::move(changed);
	}
	void setAbout(const QString &about) {
		_about = about;
		resizeToWidth(width());
		update();
	}

protected:
	int resizeGetHeight(int width) override {
		return _about.isEmpty()
			? (st::boxTextFont->height + Px(24))
			: (st::boxTextFont->height + aboutHeight(width) + Px(26));
	}
	void paintEvent(QPaintEvent *e) override {
		auto p = QPainter(this);
		auto hq = PainterHighQualityEnabler(p);
		p.fillPath(
			Md3::RowShape(rect(), _first, _last),
			anim::color(
				SideFill(),
				st::windowFg->c,
				(isOver() || isDown()) ? .035 : 0.));
		const auto left = Px(16);
		const auto size = _toggle.getSize();
		auto top = Px(12);
		p.setPen(st::windowFg);
		p.setFont(st::boxTextFont);
		p.drawText(
			left,
			top + st::boxTextFont->ascent,
			st::boxTextFont->elided(_title, textWidth(width())));
		top += st::boxTextFont->height + Px(2);
		p.setPen(st::windowSubTextFg);
		p.setFont(st::normalFont);
		p.drawText(
			QRect(left, top, textWidth(width()), aboutHeight(width())),
			Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
			_about);
		_toggle.paint(
			p,
			width() - Px(16) - size.width(),
			(height() - size.height()) / 2,
			width());
	}

private:
	[[nodiscard]] int textWidth(int width) const {
		return std::max(
			width - Px(32) - _toggle.getSize().width() - Px(14),
			Px(40));
	}
	[[nodiscard]] int aboutHeight(int width) const {
		return QFontMetrics(st::normalFont->f).boundingRect(
			QRect(0, 0, textWidth(width), 1 << 16),
			Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
			_about).height();
	}

	QString _title;
	QString _about;
	Ui::ToggleView _toggle;
	Fn<void(bool)> _changed;
	bool _first = false;
	bool _last = false;

};

// Selector
class ModeSelector final : public Ui::RpWidget {
public:
	ModeSelector(
		QWidget *parent,
		std::vector<QString> labels,
		int selected,
		Fn<void(int)> changed)
	: RpWidget(parent)
	, _labels(std::move(labels))
	, _selected(selected)
	, _changed(std::move(changed))
	, _hovers(_labels.size()) {
		setMouseTracking(true);
		setCursor(style::cur_pointer);
		resize(width(), st::exdUpdateModeHeight);
	}

protected:
	void paintEvent(QPaintEvent *e) override {
		auto p = QPainter(this);
		auto hq = PainterHighQualityEnabler(p);
		const auto count = int(_labels.size());
		if (!count) {
			return;
		}
		const auto full = QRectF(rect());
		const auto radius = full.height() / 2.;
		p.setPen(Qt::NoPen);
		p.setBrush(SideFill());
		p.drawRoundedRect(full, radius, radius);

		const auto inner = full.marginsRemoved({ 4., 4., 4., 4. });
		const auto each = inner.width() / count;
		const auto position = _move.value(_selected);
		const auto pill = QRectF(
			inner.x() + each * position,
			inner.y(),
			each,
			inner.height());
		for (auto i = 0; i != count; ++i) {
			const auto hover = _hovers[i].value((i == _over) ? 1. : 0.);
			if (hover > 0. && i != _selected) {
				auto color = st::windowFg->c;
				color.setAlphaF(0.06 * hover);
				p.setBrush(color);
				p.drawRoundedRect(
					QRectF(inner.x() + each * i, inner.y(), each, inner.height()),
					inner.height() / 2.,
					inner.height() / 2.);
			}
		}
		p.setBrush(st::activeButtonBg);
		p.drawRoundedRect(pill, inner.height() / 2., inner.height() / 2.);
		p.setFont(st::normalFont);
		for (auto i = 0; i != count; ++i) {
			const auto segment = QRectF(
				inner.x() + each * i,
				inner.y(),
				each,
				inner.height());
			const auto active = 1. - std::min(std::abs(position - i), 1.);
			p.setPen(anim::color(
				st::windowFg,
				st::activeButtonFg,
				active));
			p.drawText(
				segment,
				st::normalFont->elided(_labels[i], int(each) - 8),
				style::al_center);
		}
	}

	void mouseMoveEvent(QMouseEvent *e) override {
		setOver(indexAt(e->pos()));
	}

	void leaveEventHook(QEvent *e) override {
		setOver(-1);
	}

	void mousePressEvent(QMouseEvent *e) override {
		const auto index = indexAt(e->pos());
		if (index < 0 || index == _selected) {
			return;
		}
		_move.start(
			[=] { update(); },
			_selected,
			index,
			st::exdUpdateModeDuration,
			anim::easeOutCubic);
		_selected = index;
		update();
		if (_changed) {
			_changed(index);
		}
	}

private:
	[[nodiscard]] int indexAt(QPoint point) const {
		const auto count = int(_labels.size());
		if (!count || !rect().contains(point)) {
			return -1;
		}
		return std::clamp(point.x() * count / std::max(width(), 1), 0, count - 1);
	}

	void setOver(int index) {
		if (_over == index) {
			return;
		}
		const auto was = _over;
		_over = index;
		for (const auto i : { was, index }) {
			if (i >= 0) {
				_hovers[i].start(
					[=] { update(); },
					(i == index) ? 0. : 1.,
					(i == index) ? 1. : 0.,
					st::exdUpdateModeDuration);
			}
		}
	}

	std::vector<QString> _labels;
	int _selected = 0;
	int _over = -1;
	Fn<void(int)> _changed;
	Ui::Animations::Simple _move;
	std::vector<Ui::Animations::Simple> _hovers;

};

// Buttons
inline not_null<Ui::RoundButton*> AddButton(
		not_null<Ui::VerticalLayout*> foot,
		rpl::producer<QString> text,
		bool primary) {
	const auto side = Px(24);
	const auto first = !foot->count();
	const auto button = foot->add(
		object_ptr<Ui::RoundButton>(
			foot,
			std::move(text),
			primary ? st::exdInstallButton : st::exdWideTonal),
		style::margins(side, first ? Px(8) : Px(6), side, 0));
	button->setFullRadius(true);
	button->setTextTransform(Ui::RoundButtonTextTransform::NoTransform);
	if (!primary) {
		button->setBrushOverride(TonalBrush(SideFill()));
	}
	foot->widthValue() | rpl::on_next([=](int width) {
		if (width > 2 * side) {
			button->setFullWidth(width - 2 * side);
		}
	}, button->lifetime());
	return button;
}

inline void FinishFoot(not_null<Ui::VerticalLayout*> foot) {
	foot->add(object_ptr<Ui::FixedHeightWidget>(foot, Px(20)));
}

} // namespace Exd::WideBox
