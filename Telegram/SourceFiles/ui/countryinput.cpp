/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "ui/countryinput.h"

#include "countries/countries_instance.h"
#include "lang/lang_keys.h"
#include "exd/exd_grouped_row.h"
#include "ui/boxes/country_select_box.h"
#include "ui/painter.h"

#include "styles/style_intro.h"
#include "styles/style_layers.h"
#include "styles/style_widgets.h"

CountryInput::CountryInput(
	QWidget *parent,
	std::shared_ptr<Ui::Show> show,
	const style::InputField &st)
: RpWidget(parent)
, _show(show)
, _st(st)
, _text(tr::lng_country_code(tr::now)) {
	resize(_st.width, _st.heightMin);
	setFocusPolicy(Qt::StrongFocus);
}

void CountryInput::exdSetRow(Fn<void()> callback) {
	_exdRow = std::move(callback);
	setCursor(style::cur_pointer);
	update();
}

void CountryInput::exdPaintRow() {
	auto p = QPainter(this);
	auto hq = PainterHighQualityEnabler(p);
	p.fillPath(
		Exd::Md3::RowShape(rect(), true, false),
		anim::color(
			st::windowBg,
			st::windowFg,
			(_active || hasFocus()) ? 0.09 : 0.055));
	const auto size = style::ConvertScale(28);
	const auto left = style::ConvertScale(16);
	Ui::PaintCountryFlag(
		p,
		_chosenIso,
		QRect(left, (height() - size) / 2, size, size));
	const auto text = left + size + style::ConvertScale(14);
	const auto &icon = st::introCountryIcon;
	const auto right = width() - left - icon.width();
	icon.paint(p, right, (height() - icon.height()) / 2, width());
	const auto &font = st::boxTextFont;
	p.setFont(font);
	p.setPen(st::windowFg);
	p.drawText(
		text,
		(height() - font->height) / 2 + font->ascent,
		font->elided(_name, right - text - style::ConvertScale(8)));
}

void CountryInput::paintEvent(QPaintEvent *e) {
	if (_exdRow) {
		exdPaintRow();
		return;
	}
	auto p = QPainter(this);

	QRect r(rect().intersected(e->rect()));
	if (_st.textBg->c.alphaF() > 0.) {
		p.fillRect(r, _st.textBg);
	}
	if (_st.border) {
		p.fillRect(
			0,
			height() - _st.border,
			width(),
			_st.border,
			_st.borderFg);
	}

	st::introCountryIcon.paint(
		p,
		width()
			- st::introCountryIcon.width()
			- st::introCountryIconPosition.x(),
		st::introCountryIconPosition.y(),
		width());

	p.setFont(_st.style.font);
	p.setPen(_st.textFg);
	p.drawText(rect().marginsRemoved(_st.textMargins), _text, _st.textAlign);
}

void CountryInput::mouseMoveEvent(QMouseEvent *e) {
	bool newActive = rect().contains(e->pos());
	if (_active != newActive) {
		_active = newActive;
		setCursor(_active ? style::cur_pointer : style::cur_default);
		update();
	}
}

void CountryInput::mousePressEvent(QMouseEvent *e) {
	mouseMoveEvent(e);
	if (_exdRow) {
		if (_active && e->button() == Qt::LeftButton) {
			_exdRow();
		}
		return;
	}
	if (_active) {
		auto object = Box<Ui::CountrySelectBox>();
		const auto box = base::make_weak(object.data());
		_show->showBox(std::move(object), Ui::LayerOption::CloseOther);
		box->entryChosen(
		) | rpl::on_next([=](
				const Ui::CountrySelectBox::Entry &entry) {
			if (box) {
				box->closeBox();
			}

			const auto &list = Countries::Instance().list();
			const auto infoIt = ranges::find(
				list,
				entry.iso2,
				&Countries::Info::iso2);
			if (infoIt == end(list)) {
				return;
			}
			const auto info = *infoIt;
			const auto it = ranges::find(
				info.codes,
				entry.code,
				&Countries::CallingCodeInfo::callingCode);
			if (it != end(info.codes)) {
				chooseCountry(
					&info,
					std::distance(begin(info.codes), it));
			}
		}, lifetime());
	}
}

void CountryInput::keyPressEvent(QKeyEvent* e) {
	if (e->key() == Qt::Key_Enter || e->key() == Qt::Key_Return || e->key() == Qt::Key_Space) {
		if (_exdRow) {
			_exdRow();
			return;
		}
		auto object = Box<Ui::CountrySelectBox>();
		const auto box = base::make_weak(object.data());
		_show->showBox(std::move(object), Ui::LayerOption::CloseOther);
		box->entryChosen(
		) | rpl::on_next([=](
			const Ui::CountrySelectBox::Entry& entry) {
				if (box) {
					box->closeBox();
				}

				const auto& list = Countries::Instance().list();
				const auto infoIt = ranges::find(
					list,
					entry.iso2,
					&Countries::Info::iso2);
				if (infoIt == end(list)) {
					return;
				}
				const auto info = *infoIt;
				const auto it = ranges::find(
					info.codes,
					entry.code,
					&Countries::CallingCodeInfo::callingCode);
				if (it != end(info.codes)) {
					chooseCountry(
						&info,
						std::distance(begin(info.codes), it));
				}
			}, lifetime());
	} else {
		RpWidget::keyPressEvent(e);
	}
}

void CountryInput::enterEventHook(QEnterEvent *e) {
	setMouseTracking(true);
}

void CountryInput::leaveEventHook(QEvent *e) {
	setMouseTracking(false);
	_active = false;
	setCursor(style::cur_default);
	update();
}

void CountryInput::onChooseCode(const QString &code) {
	_show->hideLayer();
	_chosenIso = QString();
	if (code.length()) {
		const auto &byCode = Countries::Instance().byCode();
		const auto i = byCode.constFind(code);
		if (i != byCode.cend()) {
			const auto info = *i;
			_chosenIso = info->iso2;
			setText(info->name);
		} else {
			setText(tr::lng_bad_country_code(tr::now));
		}
	} else {
		setText(tr::lng_country_code(tr::now));
	}
	update();
}

bool CountryInput::chooseCountry(const QString &iso) {
	const auto &byISO2 = Countries::Instance().byISO2();
	const auto i = byISO2.constFind(iso);
	const auto info = (i != byISO2.cend()) ? (*i) : nullptr;

	_chosenIso = QString();
	if (info) {
		chooseCountry(info, 0);
		return true;
	}
	return false;
}

void CountryInput::chooseCountry(
		not_null<const Countries::Info*> info,
		int codeIndex) {
	_chosenIso = info->iso2;
	setText(info->name);
	_codeChanged.fire_copy(info->codes[codeIndex].callingCode);
	update();
}

rpl::producer<QString> CountryInput::codeChanged() const {
	return _codeChanged.events();
}

void CountryInput::setText(const QString &newText) {
	_name = newText;
	_text = _st.style.font->elided(
		newText,
		width() - _st.textMargins.left() - _st.textMargins.right());
	accessibilityNameChanged();
}
