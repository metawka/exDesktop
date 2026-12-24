/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "info/info_layer_widget.h"

#include "core/application.h"
#include "exd/exd_wide_settings.h"
#include "settings/sections/settings_exd.h"
#include "info/info_controller.h"
#include "lang/lang_keys.h"
#include "ui/painter.h"
#include "ui/ui_utility.h"
#include "info/info_content_widget.h"
#include "info/info_memento.h"
#include "main/main_session.h"
#include "ui/widgets/buttons.h"
#include "ui/cached_round_corners.h"
#include "ui/focus_persister.h"
#include "ui/rp_widget.h"
#include "window/main_window.h"
#include "window/section_widget.h"
#include "window/window_controller.h"
#include "window/window_session_controller.h"

#include "styles/style_info.h"
#include "styles/style_layers.h"

namespace Info {

LayerWidget::LayerWidget(
	not_null<Window::SessionController*> controller,
	not_null<Memento*> memento)
: _controller(controller)
, _contentWrap(this, controller, Wrap::Layer, memento) {
	controller->registerActiveLayerSection(_contentWrap.data());
	setupHeightConsumers();
	setupWide();
	controller->window().replaceFloatPlayerDelegate(floatPlayerDelegate());
}

LayerWidget::LayerWidget(
	not_null<Window::SessionController*> controller,
	not_null<MoveMemento*> memento)
: _controller(controller)
, _contentWrap(memento->takeContent(this, Wrap::Layer)) {
	controller->registerActiveLayerSection(_contentWrap.data());
	setupHeightConsumers();
	setupWide();
	controller->window().replaceFloatPlayerDelegate(floatPlayerDelegate());
}

auto LayerWidget::floatPlayerDelegate()
-> not_null<::Media::Player::FloatDelegate*> {
	return static_cast<::Media::Player::FloatDelegate*>(this);
}

not_null<Ui::RpWidget*> LayerWidget::floatPlayerWidget() {
	return this;
}

void LayerWidget::floatPlayerToggleGifsPaused(bool paused) {
	constexpr auto kReason = Window::GifPauseReason::RoundPlaying;
	if (paused) {
		_controller->enableGifPauseReason(kReason);
	} else {
		_controller->disableGifPauseReason(kReason);
	}
}

auto LayerWidget::floatPlayerGetSection(Window::Column column)
-> not_null<::Media::Player::FloatSectionDelegate*> {
	Expects(_contentWrap != nullptr);

	return _contentWrap;
}

void LayerWidget::floatPlayerEnumerateSections(Fn<void(
		not_null<::Media::Player::FloatSectionDelegate*> widget,
		Window::Column widgetColumn)> callback) {
	Expects(_contentWrap != nullptr);

	callback(_contentWrap, Window::Column::Second);
}

bool LayerWidget::floatPlayerIsVisible(not_null<HistoryItem*> item) {
	return false;
}

void LayerWidget::floatPlayerDoubleClickEvent(
		not_null<const HistoryItem*> item) {
	_controller->showMessage(item);
}

void LayerWidget::setupHeightConsumers() {
	Expects(_contentWrap != nullptr);

	_contentWrap->scrollTillBottomChanges(
	) | rpl::filter([this] {
		if (!_inResize) {
			return true;
		}
		_pendingResize = true;
		return false;
	}) | rpl::on_next([this] {
		resizeToWidth(width());
	}, lifetime());

	_contentWrap->grabbingForExpanding(
	) | rpl::on_next([=](bool grabbing) {
		if (grabbing) {
			_savedHeight = _contentWrapHeight;
			_savedHeightAnimation = base::take(_heightAnimation);
			setContentHeight(_desiredHeight);
		} else {
			_heightAnimation = base::take(_savedHeightAnimation);
			setContentHeight(_savedHeight);
		}
	}, lifetime());

	_contentWrap->desiredHeightValue(
	) | rpl::on_next([this](int height) {
		if (!height) {
			// New content arrived.
			_heightAnimated = _heightAnimation.animating();
			return;
		}
		std::swap(_desiredHeight, height);
		if (!height
			|| (_heightAnimated && !_heightAnimation.animating())) {
			_heightAnimated = true;
			setContentHeight(_desiredHeight);
		} else {
			_heightAnimated = true;
			_heightAnimation.start([=] {
				setContentHeight(_heightAnimation.value(_desiredHeight));
			}, _contentWrapHeight, _desiredHeight, st::slideDuration);
			if (_inResize) {
				_pendingResize = true;
			} else {
				resizeToWidth(width());
			}
		}
	}, lifetime());
}

void LayerWidget::setContentHeight(int height) {
	if (_contentWrapHeight == height) {
		return;
	}
	_contentWrapHeight = height;
	if (_inResize) {
		_pendingResize = true;
	} else if (_contentWrap) {
		resizeToWidth(width());
	}
}

void LayerWidget::showFinished() {
	if (!_contentWrap) {
		// parentResized() may have moved the content out into a
		// MoveMemento and only queued hideSpecialLayer(), so we stay
		// alive with no content for at least one event loop turn.
		return;
	}
	floatPlayerShowVisible();
	_contentWrap->showFast();
	if (_widePage) {
		_contentWrap->hide();
	}
}

void LayerWidget::parentResized() {
	if (!_contentWrap) {
		return;
	}

	auto parentSize = parentWidget()->size();
	auto parentWidth = parentSize.width();
	if (parentWidth < MinimalSupportedWidth()) {
		Ui::FocusPersister persister(this);
		restoreFloatPlayerDelegate();
		unregisterActiveLayerSection();

		auto memento = std::make_shared<MoveMemento>(std::move(_contentWrap));

		// We want to call hideSpecialLayer synchronously to avoid glitches,
		// but we can't destroy LayerStackWidget from its' resizeEvent,
		// because QWidget has such code for resizing:
		//
		// QResizeEvent e(r.size(), olds);
		// QApplication::sendEvent(q, &e);
		// if (q->windowHandle())
		//   q->update();
		//
		// So we call it queued. It would be cool to call it 'right after'
		// the resize event handling was finished.
		InvokeQueued(this, [=] {
			_controller->hideSpecialLayer(anim::type::instant);
		});
		_controller->showSection(
			std::move(memento),
			Window::SectionShow(
				Window::SectionShow::Way::Forward,
				anim::type::instant,
				anim::activation::background));
	//
	// There was a layout logic which caused layer info to become a
	// third column info if the window size allows, but it was decided
	// to keep layer info and third column info separated.
	//
	//} else if (_controller->canShowThirdSectionWithoutResize()) {
	//	takeToThirdSection();
	} else {
		if (_wideSettings) {
			refreshWide();
		} else {
			resizeToWidth(wantedWidth());
		}
	}
}

bool LayerWidget::takeToThirdSection() {
	return false;
	//
	// There was a layout logic which caused layer info to become a
	// third column info if the window size allows, but it was decided
	// to keep layer info and third column info separated.
	//
	//Ui::FocusPersister persister(this);
	//auto localCopy = _controller;
	//auto memento = MoveMemento(std::move(_contentWrap));
	//localCopy->hideSpecialLayer(anim::type::instant);

	//// When creating third section in response to the window
	//// size allowing it to fit without window resize we want
	//// to save that we didn't extend the window while showing
	//// the third section, so that when we close it we won't
	//// shrink the window size.
	////
	//// See https://github.com/telegramdesktop/tdesktop/issues/4091
	//localCopy->session()().settings().setThirdSectionExtendedBy(0);

	//localCopy->session()().settings().setThirdSectionInfoEnabled(true);
	//localCopy->session()().saveSettingsDelayed();
	//localCopy->showSection(
	//	std::move(memento),
	//	Window::SectionShow(
	//		Window::SectionShow::Way::ClearStack,
	//		anim::type::instant,
	//		anim::activation::background));
	//return true;
}

bool LayerWidget::showSectionInternal(
		not_null<Window::SectionMemento*> memento,
		const Window::SectionShow &params) {
	const auto info = dynamic_cast<Memento*>(memento.get());
	const auto next = (info && _contentWrap && _contentWrap->content())
		? info->content()->section()
		: Section(Section::Type::Profile);
	if (_wideSettings
		&& next.type() == Section::Type::Settings
		&& !_controller->highlightControlId().isEmpty()) {
		const auto now = _contentWrap->controller()->section();
		if (now.type() == Section::Type::Settings
			&& now.settingsType() == next.settingsType()) {
			_contentWrap->content()->showFinished();
			if (_controller->highlightControlId().isEmpty()) {
				if (params.activation != anim::activation::background) {
					_controller->parentController()->hideLayer();
				}
				return true;
			}
		}
	}
	if (_contentWrap && _contentWrap->showInternal(memento, params)) {
		if (params.activation != anim::activation::background) {
			_controller->parentController()->hideLayer();
		}
		return true;
	}
	return false;
}

bool LayerWidget::closeByOutsideClick() const {
	return _contentWrap ? _contentWrap->closeByOutsideClick() : true;
}

bool LayerWidget::closeByBackButton() {
	if (_widePage) {
		closePage();
		return true;
	}
	return _contentWrap
		? _contentWrap->closeByBackButton()
		: Ui::LayerWidget::closeByBackButton();
}

int LayerWidget::MinimalSupportedWidth() {
	const auto minimalMargins = 2 * st::infoMinimalLayerMargin;
	return st::infoMinimalWidth + minimalMargins;
}

QSize LayerWidget::MaxVisibleSize(QSize parent) {
	const auto top = std::clamp(
		parent.height() / 24,
		st::infoLayerTopMinimal,
		st::infoLayerTopMaximal);
	return QSize(
		std::min(
			parent.width() - 2 * st::infoMinimalLayerMargin,
			st::infoDesiredWidth),
		parent.height() - top);
}

bool LayerWidget::wide() const {
	return _wideSettings
		&& Exd::WideSettings::Enabled(_controller);
}

int LayerWidget::wantedWidth() const {
	const auto parentSize = parentWidget()->size();
	return wide()
		? Exd::WideSettings::LayerSize(parentSize).width()
		: MaxVisibleSize(parentSize).width();
}

void LayerWidget::setupWide() {
	_contentWrap->setExdBeforeShow([=](const Section &section) {
		return beforeShow(section);
	});
	const auto checkClose = [=] {
		const auto section = _contentWrap->controller()->section();
		_wideCloseMissing = (section.type() == Section::Type::Settings)
			&& Exd::WideSettings::Enabled(_controller)
			&& Exd::WideSettings::HasPreview(section.settingsType());
	};
	checkClose();
	_contentWrap->contentChanged() | rpl::on_next([=] {
		checkClose();
		crl::on_main(this, [=] { refreshWide(); });
	}, lifetime());
	refreshWide();
}

void LayerWidget::refreshWide() {
	if (!_contentWrap) {
		return;
	}
	if (!_widePage) {
		applyWide(_contentWrap->controller()->section());
	} else {
		if (!wide()) {
			hidePage();
			applyWide(_contentWrap->controller()->section());
		} else {
			resizeToWidth(wantedWidth());
		}
	}
	if (parentWidget() && wide()) {
		const auto pending = Exd::WideSettings::TakePendingPage();
		if (pending != Exd::WideSettings::Page::None) {
			showPage(pending);
		}
	}
	if (const auto cover = _wideCover.data()) {
		_wideCover = nullptr;
		cover->fade();
	}
}

bool LayerWidget::beforeShow(const Section &section) {
	if (!wide() || !_wideSide || isHidden()) {
		return false;
	}
	coverWide();
	hidePage();
	applyWide(section);
	_wideCover->raise();
	return true;
}

void LayerWidget::coverWide() {
	delete _wideCover.data();
	_wideCover = Ui::CreateChild<Exd::WideSettings::Cover>(
		this,
		Ui::GrabWidget(this));
}

void LayerWidget::hidePage() {
	if (!_widePage) {
		return;
	}
	_widePageBody = nullptr;
	_widePage.destroy();
	if (_contentWrap) {
		_contentWrap->show();
	}
}

void LayerWidget::closePage() {
	if (!_widePage) {
		return;
	}
	const auto section = _contentWrap->controller()->section();
	if (section.type() == Section::Type::Settings
		&& (section.settingsType() == ::Settings::ExdPluginsId()
			|| section.settingsType() == ::Settings::ExdPluginsEngineId())) {
		_controller->showSettings(
			::Settings::ExdId(),
			Window::SectionShow::Way::ClearStack);
		return;
	}
	coverWide();
	hidePage();
	refreshWide();
	setInnerFocus();
}

void LayerWidget::showPage(Exd::WideSettings::Page page) {
	if (!_contentWrap || !_wideSide || !wide()) {
		return;
	}
	if (!isHidden()) {
		coverWide();
	}
	hidePage();
	_widePage.create(this);
	_widePageBody = Ui::CreateChild<Ui::RpWidget>(_widePage.data());
	_widePreview->hide();
	_wideClose->hide();
	resizeToWidth(wantedWidth());
	Exd::WideSettings::FillPage(
		_widePageBody,
		_controller,
		crl::guard(this, [=] { closePage(); }));
	_widePageBody->show();
	_widePage->show();
	_contentWrap->hide();
	_wideSide->hide();
	if (_wideCover) {
		base::take(_wideCover)->fade();
	}
}

void LayerWidget::applyWide(const Section &section) {
	const auto settings = (section.type() == Section::Type::Settings);
	const auto was = _wideSettings;
	if (settings) {
		_wideSettings = true;
	}
	if (!_wideSettings) {
		return;
	}
	if (!_wideSide) {
		_wideSide = Ui::CreateChild<Exd::WideSettings::Side>(
			this,
			_controller,
			[=](::Settings::Type type) {
				if (!_contentWrap || !_contentWrap->content()) {
					return;
				}
				_contentWrap->content()->checkBeforeClose(crl::guard(this, [=] {
					_controller->showSettings(
						type,
						Window::SectionShow::Way::ClearStack);
				}));
			});
		Exd::WideSettings::SetPageHandler(
			this,
			_controller,
			[=](Exd::WideSettings::Page page) { showPage(page); });
		_widePreview = Ui::CreateChild<Exd::WideSettings::Preview>(
			this,
			_controller);
		_widePreview->hide();
		_widePreview->watch(_contentWrap.data());
		_wideClose = Ui::CreateChild<Ui::IconButton>(
			this,
			st::infoLayerTopBarClose);
		_wideClose->setAccessibleName(tr::lng_sr_close_panel(tr::now));
		_wideClose->setClickedCallback([=] {
			if (_contentWrap && _contentWrap->content()) {
				_contentWrap->content()->checkBeforeClose(crl::guard(this, [=] {
					_controller->hideSpecialLayer();
				}));
			}
		});
	}
	if (settings) {
		_wideSide->setCurrent(section.settingsType());
	}
	const auto preview = settings
		&& Exd::WideSettings::HasPreview(section.settingsType());
	_wideSide->setVisible(wide());
	setProperty("exdWide", wide());
	const auto previewWas = !_widePreview->isHidden();
	_widePreview->setVisible(preview && wide());
	_wideClose->setVisible(_wideCloseMissing);
	if (was || parentWidget()) {
		resizeToWidth(wantedWidth());
		update();
	}
	if (!previewWas && !_widePreview->isHidden()) {
		_widePreview->refreshNow();
	}
}

QRect LayerWidget::countWideGeometry() {
	const auto parentSize = parentWidget()->size();
	const auto size = Exd::WideSettings::LayerSize(parentSize);
	const auto side = Exd::WideSettings::SideWidth();
	const auto preview = _widePreview && !_widePreview->isHidden();
	const auto radius = st::boxRadius;
	const auto width = preview
		? Exd::WideSettings::ListWidth()
		: (size.width() - side);
	_tillBottom = _contentTillBottom = false;
	_wideSide->setGeometry(0, 0, side, size.height());
	_contentWrap->updateGeometry(
		{ side, 0, width, size.height() - radius },
		false,
		false,
		0,
		size.height());
	const auto top = _wideClose->height();
	if (preview) {
		const auto skip = style::ConvertScale(14);
		const auto left = side + width + style::ConvertScale(4);
		_widePreview->setGeometry(
			left,
			top,
			size.width() - left - skip,
			size.height() - top - skip);
	}
	if (_widePage) {
		const auto x = style::ConvertScale(4);
		const auto y = style::ConvertScale(8);
		_widePage->setGeometry(QRect(QPoint(), size));
		_widePageBody->setGeometry(
			x,
			y,
			size.width() - 2 * x,
			size.height() - 2 * y);
		_widePage->raise();
	}
	_wideClose->moveToRight(0, 0, size.width());
	_wideClose->raise();
	return QRect(
		QPoint(
			(parentSize.width() - size.width()) / 2,
			(parentSize.height() - size.height()) / 2),
		size);
}

int LayerWidget::resizeGetHeight(int newWidth) {
	if (!parentWidget() || !_contentWrap || !newWidth) {
		return 0;
	}
	constexpr auto kMaxAttempts = 16;
	auto attempts = 0;
	while (true) {
		_inResize = true;
		const auto newGeometry = countGeometry(newWidth);
		_inResize = false;
		if (!_pendingResize) {
			const auto oldGeometry = geometry();
			if (newGeometry != oldGeometry) {
				_contentWrap->forceContentRepaint();
			}
			if (newGeometry.topLeft() != oldGeometry.topLeft()) {
				move(newGeometry.topLeft());
			}
			floatPlayerUpdatePositions();
			return newGeometry.height();
		}
		_pendingResize = false;
		Assert(attempts++ < kMaxAttempts);
	}
}

QRect LayerWidget::countGeometry(int newWidth) {
	if (wide() && _wideSide) {
		return countWideGeometry();
	}
	if (_wideClose && !_wideClose->isHidden()) {
		_wideClose->moveToRight(0, 0, newWidth);
		_wideClose->raise();
	}
	const auto &parentSize = parentWidget()->size();
	const auto windowWidth = parentSize.width();
	const auto windowHeight = parentSize.height();
	const auto maxVisibleHeight = MaxVisibleSize(parentSize).height();
	const auto newLeft = (windowWidth - newWidth) / 2;
	const auto newTop = windowHeight - maxVisibleHeight;
	const auto newBottom = newTop;

	const auto bottomRadius = st::boxRadius;
	// Top rounding is included in _contentWrapHeight.
	auto desiredHeight = _contentWrapHeight + bottomRadius;
	accumulate_min(desiredHeight, maxVisibleHeight - newBottom);

	// First resize content to new width and get the new desired height.
	const auto contentLeft = 0;
	const auto contentTop = 0;
	const auto contentBottom = bottomRadius;
	const auto contentWidth = newWidth;
	auto contentHeight = desiredHeight - contentTop - contentBottom;
	const auto scrollTillBottom = _contentWrap->scrollTillBottom(
		contentHeight);
	auto additionalScroll = std::min(scrollTillBottom, newBottom);

	const auto expanding = (_desiredHeight > _contentWrapHeight);

	desiredHeight += additionalScroll;
	contentHeight += additionalScroll;
	_tillBottom = (desiredHeight >= maxVisibleHeight);
	if (_tillBottom) {
		additionalScroll += contentBottom;
	}
	_contentTillBottom = _tillBottom && !_contentWrap->scrollBottomSkip();
	if (_contentTillBottom) {
		contentHeight += contentBottom;
	}
	_contentWrap->updateGeometry({
		contentLeft,
		contentTop,
		contentWidth,
		contentHeight,
	}, expanding, _contentTillBottom, additionalScroll, maxVisibleHeight);

	return QRect(newLeft, newTop, newWidth, desiredHeight);
}

void LayerWidget::doSetInnerFocus() {
	if (_widePage) {
		if (!Ui::InFocusChain(_widePage.data())) {
			_widePage->setFocus();
		}
	} else if (_contentWrap) {
		_contentWrap->setInnerFocus();
	}
}

void LayerWidget::paintEvent(QPaintEvent *e) {
	if (!_contentWrap) {
		// parentResized() may have moved the content out into a MoveMemento
		// and only queued hideSpecialLayer(), and LayerStackWidget renders
		// us synchronously through Ui::Shadow::grab() during transitions.
		return;
	}
	auto p = QPainter(this);

	if (wide() && _wideSide) {
		auto hq = PainterHighQualityEnabler(p);
		p.setPen(Qt::NoPen);
		p.setBrush(st::boxBg);
		p.drawRoundedRect(rect(), st::boxRadius, st::boxRadius);
		return;
	}
	const auto clip = e->rect();
	const auto radius = st::boxRadius;
	const auto &corners = Ui::CachedCornerPixmaps(Ui::BoxCorners);
	if (!_tillBottom) {
		const auto bottom = QRect{ 0, height() - radius, width(), radius };
		if (clip.intersects(bottom)) {
			if (const auto rounding = _contentWrap->bottomSkipRounding()) {
				rounding->paint(p, rect(), RectPart::FullBottom);
			} else {
				Ui::FillRoundRect(p, bottom, st::boxBg, {
					.p = { QPixmap(), QPixmap(), corners.p[2], corners.p[3] }
				});
			}
		}
	} else if (!_contentTillBottom) {
		const auto rounding = _contentWrap->bottomSkipRounding();
		const auto &color = rounding ? rounding->color() : st::boxBg;
		p.fillRect(0, height() - radius, width(), radius, color);
	}
	if (_contentWrap->animatingShow()) {
		const auto top = QRect{ 0, 0, width(), radius };
		if (clip.intersects(top)) {
			Ui::FillRoundRect(p, top, st::boxBg, {
				.p = { corners.p[0], corners.p[1], QPixmap(), QPixmap() }
			});
		}
		p.fillRect(0, radius, width(), height() - 2 * radius, st::boxBg);
	}
}

void LayerWidget::restoreFloatPlayerDelegate() {
	if (!_floatPlayerDelegateRestored) {
		_floatPlayerDelegateRestored = true;
		_controller->window().restoreFloatPlayerDelegate(
			floatPlayerDelegate());
	}
}

void LayerWidget::unregisterActiveLayerSection() {
	if (_contentWrap) {
		_controller->unregisterActiveLayerSection(_contentWrap.data());
	}
}

void LayerWidget::closeHook() {
	unregisterActiveLayerSection();
	restoreFloatPlayerDelegate();
}

LayerWidget::~LayerWidget() {
	unregisterActiveLayerSection();
	if (!Core::Quitting()) {
		restoreFloatPlayerDelegate();
	}
}

} // namespace Info
