/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include "intro/intro_step.h"

namespace Ui {
class FlatLabel;
class LinkButton;
class RoundButton;
} // namespace Ui

namespace Intro {
namespace details {

class StartWidget : public Step {
public:
	StartWidget(
		QWidget *parent,
		not_null<Main::Account*> account,
		not_null<Data*> data);

	void submit() override;
	rpl::producer<QString> nextButtonText() const override;
	rpl::producer<> nextButtonFocusRequests() const override;
	void activate() override;
	void setInnerFocus() override;
	int exdNextTop() const override;
	int exdContentHeight() const override;
	int exdShape() const override {
		return 0;
	}

protected:
	void resizeEvent(QResizeEvent *e) override;

private:
	object_ptr<Ui::RoundButton> _qr;
	rpl::event_stream<> _nextButtonFocusRequests;

};

} // namespace details
} // namespace Intro
