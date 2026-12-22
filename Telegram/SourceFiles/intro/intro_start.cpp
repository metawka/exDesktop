/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "intro/intro_start.h"

#include "intro/intro_phone.h"
#include "intro/intro_qr.h"
#include "lang/lang_keys.h"
#include "main/main_account.h"
#include "main/main_app_config.h"
#include "ui/effects/animation_value.h"
#include "ui/widgets/buttons.h"
#include "styles/style_intro.h"

namespace Intro {
namespace details {

StartWidget::StartWidget(
	QWidget *parent,
	not_null<Main::Account*> account,
	not_null<Data*> data)
: Step(parent, account, data)
, _qr(this, tr::lng_exd_intro_qr(), st::exdIntroTonal) {
	setMouseTracking(true);
	setTitleText(tr::lng_exd_intro_title());
	setDescriptionText(tr::lng_exd_intro_method());
	_qr->setTextTransform(Ui::RoundButtonTextTransform::NoTransform);
	_qr->setBrushOverride(QBrush(anim::color(
		st::windowBg->c,
		st::windowBgActive->c,
		.2)));
	_qr->setClickedCallback([=] {
		if (!animating()) {
			this->account().destroyStaleAuthorizationKeys();
			goNext<QrWidget>();
		}
	});
	show();
}

int StartWidget::exdNextTop() const {
	return style::ConvertScale(81);
}

int StartWidget::exdContentHeight() const {
	return exdNextTop()
		+ 2 * st::introNextButton.height
		+ style::ConvertScale(8);
}

void StartWidget::resizeEvent(QResizeEvent *e) {
	Step::resizeEvent(e);
	_qr->moveToLeft(
		contentLeft(),
		contentTop()
			+ exdNextTop()
			+ st::introNextButton.height
			+ style::ConvertScale(8));
}

void StartWidget::submit() {
	account().destroyStaleAuthorizationKeys();
	goNext<PhoneWidget>();
}

rpl::producer<QString> StartWidget::nextButtonText() const {
	return tr::lng_exd_intro_phone();
}

rpl::producer<> StartWidget::nextButtonFocusRequests() const {
	return _nextButtonFocusRequests.events();
}

void StartWidget::activate() {
	Step::activate();
	showChildren();
	setInnerFocus();
}

void StartWidget::setInnerFocus() {
	_nextButtonFocusRequests.fire({});
}

} // namespace details
} // namespace Intro
