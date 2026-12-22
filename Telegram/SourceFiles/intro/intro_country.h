#pragma once

#include "base/event_filter.h"
#include "intro/intro_step.h"
#include "intro/intro_widget.h"
#include "lang/lang_keys.h"
#include "ui/boxes/country_select_box.h"
#include "ui/painter.h"
#include "ui/widgets/fields/input_field.h"
#include "ui/widgets/scroll_area.h"
#include "styles/style_intro.h"
#include "styles/style_layers.h"
#include "styles/style_menu_icons.h"

#include <QtGui/QtEvents>
#include <QtWidgets/QTextEdit>

namespace Intro::details {

class CountryWidget final : public Step {
public:
	CountryWidget(
		QWidget *parent,
		not_null<Main::Account*> account,
		not_null<Data*> data)
	: Step(parent, account, data)
	, _back(this)
	, _search(
		this,
		st::exdIntroSearch,
		tr::lng_exd_intro_search())
	, _scroll(this, st::defaultSolidScroll)
	, _list(Ui::CreateCountryList(_scroll.data(), data->country)) {
		setTitleText(tr::lng_exd_intro_country());
		setDescriptionText(rpl::single(QString()));
		_inner = _scroll->setOwnedWidget(std::move(_list.widget));
		_back->setAttribute(Qt::WA_TransparentForMouseEvents);
		_back->paintRequest() | rpl::on_next([=] {
			auto p = QPainter(_back.data());
			auto hq = PainterHighQualityEnabler(p);
			const auto radius = _back->height() / 2.;
			p.setPen(Qt::NoPen);
			p.setBrush(anim::color(st::windowBg, st::windowFg, 0.055));
			p.drawRoundedRect(_back->rect(), radius, radius);
			const auto &icon = st::menuIconSearch;
			icon.paint(
				p,
				style::ConvertScale(14),
				(_back->height() - icon.height()) / 2,
				_back->width());
		}, _back->lifetime());
		_search->changes() | rpl::on_next([=] {
			_scroll->scrollToY(0);
			_list.filter(_search->getLastText());
		}, _search->lifetime());
		_search->submits() | rpl::on_next([=] {
			_list.submit();
		}, _search->lifetime());
		_search->customUpDown(true);
		base::install_event_filter(_search->rawTextEdit().get(), [=](
				not_null<QEvent*> e) {
			if (e->type() == QEvent::KeyPress
				&& _list.navigate(
					static_cast<QKeyEvent*>(e.get()),
					_scroll->height())) {
				return base::EventFilterResult::Cancel;
			}
			return base::EventFilterResult::Continue;
		});
		std::move(
			_list.scroll
		) | rpl::on_next([=](Ui::ScrollToRequest request) {
			_scroll->scrollToY(request.ymin, request.ymax);
		}, lifetime());
		std::move(
			_list.chosen
		) | rpl::on_next([=](const Ui::CountrySelectBox::Entry &entry) {
			if (entry.iso2.isEmpty() || animating()) {
				return;
			}
			getData()->country = entry.iso2;
			getData()->exdCountryCode = entry.code;
			getData()->exdCountryChosen.fire({});
			crl::on_main(this, [=] { goBack(); });
		}, lifetime());
	}

	bool hasBack() const override {
		return true;
	}
	int exdShape() const override {
		return 2;
	}
	int contentTop() const override {
		return st::exdIntroTop;
	}
	rpl::producer<QString> nextButtonText() const override {
		return rpl::single(QString());
	}
	void setInnerFocus() override {
		_search->setFocusFast();
	}
	void activate() override {
		Step::activate();
		showChildren();
		setInnerFocus();
	}
	void submit() override {
		_list.submit();
	}

protected:
	void resizeEvent(QResizeEvent *e) override {
		Step::resizeEvent(e);
		const auto left = contentLeft();
		const auto width = st::introNextButton.width;
		const auto top = contentTop() + style::ConvertScale(46);
		const auto pill = style::ConvertScale(44);
		_back->setGeometry(left, top, width, pill);
		const auto icon = style::ConvertScale(46);
		_search->resizeToWidth(width - icon - style::ConvertScale(16));
		_search->moveToLeft(
			left + icon,
			top + (pill - _search->height()) / 2);
		const auto inset = style::ConvertScale(10);
		const auto listTop = top + pill + style::ConvertScale(14);
		_scroll->setGeometry(
			left - inset,
			listTop,
			width + 2 * inset,
			std::max(height() - listTop - style::ConvertScale(28), 1));
		_inner->resizeToWidth(_scroll->width());
	}

private:
	object_ptr<Ui::RpWidget> _back;
	object_ptr<Ui::InputField> _search;
	object_ptr<Ui::ScrollArea> _scroll;
	Ui::CountryList _list;
	QPointer<Ui::RpWidget> _inner;

};

} // namespace Intro::details
