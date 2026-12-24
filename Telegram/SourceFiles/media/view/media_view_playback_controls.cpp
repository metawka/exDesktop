/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "media/view/media_view_playback_controls.h"

#include "exd/exd_viewer_panels.h"
#include "lang/lang_keys.h"
#include "media/audio/media_audio.h"
#include "media/player/media_player_button.h"
#include "media/player/media_player_dropdown.h"
#include "media/view/media_view_playback_progress.h"
#include "ui/effects/fade_animation.h"
#include "ui/text/format_values.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/continuous_sliders.h"
#include "ui/widgets/cross_fade_label.h"
#include "ui/widgets/labels.h"
#include "ui/cached_round_corners.h"
#include "ui/painter.h"

#include "styles/style_media_view.h"
#include "styles/style_widgets.h"

namespace Media {
namespace View {
namespace  {

constexpr auto kEps = 0.005;

} // namespace

PlaybackControls::PlaybackControls(
	QWidget *parent,
	not_null<Delegate*> delegate)
: RpWidget(parent)
, _delegate(delegate)
, _exd(Exd::Viewer::Enabled())
, _speedControllable(Media::Audio::SupportsSpeedControl())
, _qualitiesList(_delegate->playbackControlsQualities())
, _playPauseResume(this, st::mediaviewPlayButton)
, _playbackSlider(
	this,
	_exd ? st::exdViewerSlider : st::mediaviewPlayback)
, _playbackProgress(std::make_unique<PlaybackProgress>())
, _volumeToggle(this, st::mediaviewVolumeToggle)
, _volumeController(
	this,
	_exd ? st::exdViewerSlider : st::mediaviewPlayback)
, _speedToggle((_speedControllable || !_qualitiesList.empty())
	? object_ptr<Player::SettingsButton>(
		this,
		_exd ? st::exdViewerSpeedButton : st::mediaviewSpeedButton)
	: nullptr)
, _fullScreenToggle(this, st::mediaviewFullScreenButton)
, _pictureInPicture(this, st::mediaviewPipButton)
, _playedAlready(this, st::mediaviewPlayProgressLabel)
, _toPlayLeft(this, st::mediaviewPlayProgressLabel)
, _speedController(_speedToggle
	? std::make_unique<Player::SpeedController>(
		_speedToggle.data(),
		_speedToggle->st(),
		parent,
		[=](bool) {},
		(_speedControllable
			? [=](bool lastNonDefault) {
				return speedLookup(lastNonDefault);
			}
			: Fn<float64(bool)>()),
		(_speedControllable
			? [=](float64 speed) { saveSpeed(speed); }
			: Fn<void(float64)>()),
		_qualitiesList,
		[=] { return _delegate->playbackControlsCurrentQuality(); },
		[=](Media::VideoQuality quality) { saveQuality(quality); })
	: nullptr)
, _fadeAnimation(std::make_unique<Ui::FadeAnimation>(this)) {
	_fadeAnimation->show();
	_fadeAnimation->setFinishedCallback([=] {
		fadeFinished();
	});
	_fadeAnimation->setUpdatedCallback([=](float64 opacity) {
		fadeUpdated(opacity);
	});

	_speedToggle->setSpeed(_speedControllable
		? _delegate->playbackControlsCurrentSpeed(false)
		: 1.);
	updateSpeedToggleQuality();

	if (const auto controller = _speedController.get()) {
		controller->menuToggledValue(
		) | rpl::on_next([=](bool toggled) {
			_speedToggle->setActive(toggled);
		}, _speedToggle->lifetime());
	}

	_pictureInPicture->addClickHandler([=] {
		_delegate->playbackControlsToPictureInPicture();
	});

	_volumeController->setValue(_delegate->playbackControlsCurrentVolume());
	_volumeController->setChangeProgressCallback([=](float64 value) {
		_delegate->playbackControlsVolumeChanged(value);
		updateVolumeToggleIcon();
	});
	_volumeController->setChangeFinishedCallback([=](float64) {
		_delegate->playbackControlsVolumeChangeFinished();
	});
	updateVolumeToggleIcon();
	_volumeToggle->setClickedCallback([=] {
		_delegate->playbackControlsVolumeToggled();
		_volumeController->setValue(_delegate->playbackControlsCurrentVolume());
		updateVolumeToggleIcon();
	});

	_playPauseResume->addClickHandler([=] {
		if (_showPause) {
			_delegate->playbackControlsPause();
		} else {
			_delegate->playbackControlsPlay();
		}
	});
	_fullScreenToggle->addClickHandler([=] {
		if (_inFullScreen) {
			_delegate->playbackControlsFromFullScreen();
		} else {
			_delegate->playbackControlsToFullScreen();
		}
	});

	_playbackProgress->setValueChangedCallback([=](
			float64 value,
			float64 receivedTill) {
		_playbackSlider->setValue(value, receivedTill);
	});
	_playbackSlider->setChangeProgressCallback([=](float64 value) {
		_playbackProgress->setValue(value, false);

		// This may destroy PlaybackControls.
		handleSeekProgress(value);
	});
	_playbackSlider->setChangeFinishedCallback([=](float64 value) {
		_playbackProgress->setValue(value, false);
		handleSeekFinished(value);
	});
	if (_exd) {
		setupExd();
	}
}

// Expressive
QSize PlaybackControls::ExdSize() {
	return QSize(style::ConvertScale(820), style::ConvertScale(94));
}

void PlaybackControls::setupExd() {
	using Action = Exd::Viewer::Action;
	if (_speedToggle) {
		_speedToggle->setExdChip();
	}
	_playPauseResume->resize(0, 0);
	_exdPlay = Ui::CreateChild<Exd::Viewer::PlayButton>(this);
	_exdPlay->show();
	_exdPlay->setAccessibleName(tr::lng_exd_viewer_play(tr::now));
	_exdPlay->setClickedCallback([=] {
		if (_showPause) {
			_delegate->playbackControlsPause();
		} else {
			_delegate->playbackControlsPlay();
		}
	});
	const auto size = QSize(style::ConvertScale(40), style::ConvertScale(40));
	for (const auto action : {
			Action::Back,
			Action::Ahead,
			Action::Rotate,
			Action::Forward,
			Action::Save,
			Action::More }) {
		const auto button = Ui::CreateChild<Exd::Viewer::Button>(
			this,
			action,
			size);
		button->show();
		button->setClickedCallback([=] {
			_delegate->playbackControlsExdAction(action);
		});
		_exdButtons.push_back(button);
	}
	_playbackSlider->setMouseTracking(true);
	_playbackSlider->events(
	) | rpl::on_next([=](not_null<QEvent*> e) {
		if (e->type() == QEvent::MouseMove) {
			updateExdTip(static_cast<QMouseEvent*>(e.get())->pos().x());
		} else if (e->type() == QEvent::Leave || e->type() == QEvent::Hide) {
			updateExdTip({});
		}
	}, _playbackSlider->lifetime());
	refreshExdActions();
}

void PlaybackControls::refreshExdActions() {
	if (!_exd) {
		return;
	}
	auto shown = base::flat_set<Exd::Viewer::Action>();
	for (const auto button : _exdButtons) {
		if (_delegate->playbackControlsExdShown(button->action())) {
			shown.emplace(button->action());
		}
	}
	if (_exdShown != shown) {
		_exdShown = std::move(shown);
		layoutExd();
	}
}

QRect PlaybackControls::exdGeometry(Exd::Viewer::Action action) const {
	for (const auto button : _exdButtons) {
		if (button->action() == action) {
			return button->geometry().translated(pos());
		}
	}
	return geometry();
}

void PlaybackControls::updateExdTip(std::optional<int> x) {
	if (!x || !_lastDurationMs || !parentWidget()) {
		_exdTip = nullptr;
		return;
	}
	const auto width = std::max(_playbackSlider->width(), 1);
	const auto part = std::clamp(*x / float64(width), 0., 1.);
	_exdTipText = Ui::FormatDurationText(
		qint64(part * _lastDurationMs) / 1000);
	if (!_exdTip) {
		_exdTip = base::make_unique_q<Ui::RpWidget>(parentWidget());
		const auto raw = _exdTip.get();
		raw->setAttribute(Qt::WA_TransparentForMouseEvents);
		raw->paintRequest(
		) | rpl::on_next([=] {
			auto p = QPainter(raw);
			auto hq = PainterHighQualityEnabler(p);
			p.setPen(Qt::NoPen);
			p.setBrush(Exd::Viewer::PanelBg());
			const auto radius = raw->height() / 2.;
			p.drawRoundedRect(raw->rect(), radius, radius);
			p.setFont(st::normalFont);
			p.setPen(st::mediaviewControlFg);
			p.drawText(raw->rect(), _exdTipText, style::al_center);
		}, raw->lifetime());
		raw->show();
		raw->raise();
	}
	const auto tip = QSize(
		st::normalFont->width(_exdTipText) + style::ConvertScale(20),
		style::ConvertScale(26));
	const auto point = pos()
		+ _playbackSlider->pos()
		+ QPoint(int(part * width), 0);
	_exdTip->setGeometry(QRect(
		QPoint(
			point.x() - tip.width() / 2,
			y() - tip.height() - style::ConvertScale(6)),
		tip));
	_exdTip->update();
}

void PlaybackControls::layoutExd() {
	using Action = Exd::Viewer::Action;
	const auto s = [](int value) { return style::ConvertScale(value); };
	const auto padding = s(14);
	_playbackSlider->resize(width() - 2 * padding - s(6), s(26));
	_playbackSlider->moveToLeft(padding + s(3), s(8));
	auto rowTop = s(8 + 26 + 4);
	if (_timestampLabel) {
		_timestampLabel->resize(
			_playbackSlider->width(),
			_timestampLabel->height());
		_timestampLabel->moveToLeft(_playbackSlider->x(), rowTop - s(4));
		rowTop += st::mediaviewTimestampLabelHeight;
	}
	const auto middle = rowTop + s(21);
	const auto place = [&](not_null<QWidget*> widget, int x) {
		widget->move(x, middle - widget->height() / 2);
		return x + widget->width();
	};
	const auto find = [&](Action action) -> Exd::Viewer::Button* {
		for (const auto button : _exdButtons) {
			if (button->action() == action) {
				return button;
			}
		}
		return nullptr;
	};
	const auto off = QPoint(-s(1000), -s(1000));
	auto left = padding - s(4);
	left = place(find(Action::Back), left) + s(6);
	left = place(_exdPlay, left) + s(6);
	left = place(find(Action::Ahead), left) + s(8);

	auto right = width() - padding + s(4);
	const auto placeRight = [&](QWidget *widget) {
		if (!widget) {
			return;
		}
		right -= widget->width();
		place(widget, right);
		right -= s(3);
	};
	placeRight(_fullScreenToggle.data());
	for (const auto action : {
			Action::More,
			Action::Save,
			Action::Forward,
			Action::Rotate }) {
		const auto button = find(action);
		const auto fits = (action == Action::More)
			|| (right - left > s(260));
		if (_exdShown.contains(action) && fits) {
			placeRight(button);
		} else {
			button->move(off);
		}
	}
	placeRight(_pictureInPicture.data());
	if (_speedToggle) {
		placeRight(_speedToggle.data());
	}
	const auto time = _playedAlready->width();
	if (right - left > time + s(8)) {
		left = place(_playedAlready.data(), left) + s(8);
	} else {
		_playedAlready->move(off);
	}
	_toPlayLeft->move(off);
	if (right - left > _volumeToggle->width() + s(104)) {
		left = place(_volumeToggle.data(), left) + s(4);
		_volumeController->resize(s(92), s(26));
		left = place(_volumeController.data(), left) + s(8);
	} else {
		_volumeToggle->move(off);
		_volumeController->move(off);
	}
	if (_downloadProgress) {
		if (right - left > _downloadProgress->width()) {
			place(_downloadProgress.data(), left);
		} else {
			_downloadProgress->move(off);
		}
	}
}

void PlaybackControls::handleSeekProgress(float64 progress) {
	if (!_lastDurationMs) return;

	const auto positionMs = std::clamp(
		static_cast<crl::time>(progress * _lastDurationMs),
		crl::time(0),
		_lastDurationMs);
	if (_seekPositionMs != positionMs) {
		_seekPositionMs = positionMs;
		refreshTimeTexts();
		updateTimestampLabel();

		// This may destroy PlaybackControls.
		_delegate->playbackControlsSeekProgress(positionMs);
	}
}

void PlaybackControls::handleSeekFinished(float64 progress) {
	if (!_lastDurationMs) return;

	const auto positionMs = std::clamp(
		static_cast<crl::time>(progress * _lastDurationMs),
		crl::time(0),
		_lastDurationMs);
	_seekPositionMs = -1;
	refreshTimeTexts();

	// This may destroy PlaybackControls.
	_delegate->playbackControlsSeekFinished(positionMs);
}

template <typename Callback>
void PlaybackControls::startFading(Callback start) {
	if (!_fadeAnimation->animating()) {
		showChildren();
		_playbackSlider->disablePaint(true);
		_volumeController->disablePaint(true);
		_childrenHidden = false;
	}
	start();
	if (_fadeAnimation->animating()) {
		for (const auto child : children()) {
			if (child->isWidgetType()
				&& child != _playbackSlider
				&& child != _volumeController) {
				static_cast<QWidget*>(child)->hide();
			}
		}
		_childrenHidden = true;
	} else {
		fadeFinished();
	}
	_playbackSlider->disablePaint(false);
	_volumeController->disablePaint(false);
}

void PlaybackControls::showAnimated() {
	startFading([this]() {
		_fadeAnimation->fadeIn(st::mediaviewShowDuration);
	});
}

void PlaybackControls::hideAnimated() {
	startFading([this]() {
		_fadeAnimation->fadeOut(st::mediaviewHideDuration);
	});
}

void PlaybackControls::fadeFinished() {
	fadeUpdated(_fadeAnimation->visible() ? 1. : 0.);
}

void PlaybackControls::fadeUpdated(float64 opacity) {
	_playbackSlider->setFadeOpacity(opacity);
	_volumeController->setFadeOpacity(opacity);
}

float64 PlaybackControls::speedLookup(bool lastNonDefault) const {
	return _delegate->playbackControlsCurrentSpeed(lastNonDefault);
}

void PlaybackControls::saveSpeed(float64 speed) {
	_speedToggle->setSpeed(speed);
	_delegate->playbackControlsSpeedChanged(speed);
}

void PlaybackControls::saveQuality(Media::VideoQuality quality) {
	_speedToggle->setQuality(quality);
	_delegate->playbackControlsQualityChanged(quality);
}

void PlaybackControls::updateSpeedToggleQuality() {
	const auto qualities = _delegate->playbackControlsQualities();
	if (_qualitiesList != qualities) {
		_qualitiesList = qualities;
		if (_speedController) {
			_speedController->setQualities(qualities);
		}
	}
	_speedToggle->setQuality(_delegate->playbackControlsCurrentQuality());
}

void PlaybackControls::updatePlaybackSpeed(float64 speed) {
	DEBUG_LOG(("Media playback speed: update to %1.").arg(speed));
	saveSpeed(speed);
	if (_speedController) {
		_speedController->reloadFromLookup();
	}
	resizeEvent(nullptr);
}

void PlaybackControls::updatePlaybackVolume(float64 volume) {
	_delegate->playbackControlsVolumeChanged(volume);
	_volumeController->setValue(volume);
	updateVolumeToggleIcon();
}

void PlaybackControls::updatePlayback(const Player::TrackState &state) {
	updatePlayPauseResumeState(state);
	_playbackProgress->updateState(state, countDownloadedTillPercent(state));
	updateTimeTexts(state);
	updateTimestampLabel();
}

void PlaybackControls::updateVolumeToggleIcon() {
	const auto volume = _delegate->playbackControlsCurrentVolume();
	_volumeToggle->setIconOverride([&] {
		return (volume <= 0.)
			? nullptr
			: (volume < 1 / 2.)
			? &st::mediaviewVolumeIcon1
			: &st::mediaviewVolumeIcon2;
	}(), [&] {
		return (volume <= 0.)
			? nullptr
			: (volume < 1 / 2.)
			? &st::mediaviewVolumeIcon1Over
			: &st::mediaviewVolumeIcon2Over;
	}());
}

float64 PlaybackControls::countDownloadedTillPercent(
		const Player::TrackState &state) const {
	if (_loadingReady > 0 && _loadingReady == _loadingTotal) {
		return 1.;
	}
	const auto header = state.fileHeaderSize;
	if (!header || _loadingReady <= header || _loadingTotal <= header) {
		return 0.;
	}
	return (_loadingReady - header) / float64(_loadingTotal - header);
}

void PlaybackControls::setTimestamps(std::vector<TimestampData> timestamps) {
	_playbackSlider->clearDividers();
	_playbackSlider->setDividerStyle(
		Ui::MediaSlider::DividerStyle::Gaps);
	_timestamps = std::move(timestamps);
	for (const auto &ts : _timestamps) {
		if (ts.position > 0.) {
			_playbackSlider->addDivider(
				ts.position,
				st::mediaviewPlaybackTimestamp);
		}
	}
	const auto hasLabels = ranges::any_of(
		_timestamps,
		[](const auto &ts) { return !ts.label.isEmpty(); });
	if (hasLabels && !_timestampLabel) {
		_timestampLabel.create(
			this,
			st::mediaviewTimestampLabel);
		_timestampLabel->show();
	} else if (!hasLabels) {
		_timestampLabel.destroy();
	}
	_playbackSlider->update();
	_currentTimestampIndex = -1;
	updateTimestampLabel();
}

bool PlaybackControls::hasTimestamps() const {
	return _timestampLabel != nullptr;
}

auto PlaybackControls::nextTimestamp(float64 progress) const
-> std::optional<TimestampData> {
	for (const auto &ts : _timestamps) {
		if (ts.position > progress + kEps) {
			return ts;
		}
	}
	return std::nullopt;
}

auto PlaybackControls::prevTimestamp(float64 progress) const
-> std::optional<TimestampData> {
	for (auto i = int(_timestamps.size()) - 1; i >= 0; --i) {
		if (_timestamps[i].position < progress - kEps) {
			return _timestamps[i];
		}
	}
	return std::nullopt;
}

void PlaybackControls::updateTimestampLabel() {
	if (!_timestampLabel) {
		return;
	}
	const auto progress = _playbackSlider->value();
	auto index = -1;
	for (auto i = int(_timestamps.size()) - 1; i >= 0; --i) {
		if (_timestamps[i].position <= progress) {
			index = i;
			break;
		}
	}
	if (index == _currentTimestampIndex) {
		return;
	}
	const auto previous = _currentTimestampIndex;
	_currentTimestampIndex = index;
	_timestampLabel->setDirection((index > previous) ? 1 : -1);
	auto text = (index >= 0) ? _timestamps[index].label : QString();
	const auto maxWidth = _playbackSlider->width();
	if (maxWidth > 0
		&& st::mediaviewTimestampLabel.font->width(text) > maxWidth) {
		text = st::mediaviewTimestampLabel.font->elided(text, maxWidth);
	}
	_timestampLabel->setText(text);
	resizeEvent(nullptr);
	refreshFadeCache();
}

void PlaybackControls::setLoadingProgress(int64 ready, int64 total) {
	if (_loadingReady == ready && _loadingTotal == total) {
		return;
	}
	_loadingReady = ready;
	_loadingTotal = total;
	if (_loadingReady != 0 && _loadingReady != _loadingTotal) {
		if (!_downloadProgress) {
			_downloadProgress.create(this, st::mediaviewPlayProgressLabel);
			_downloadProgress->setVisible(!_fadeAnimation->animating());
			_loadingPercent = -1;
		}
		const auto progress = total ? (ready / float64(total)) : 0.;
		const auto percent = int(base::SafeRound(progress * 100));
		if (_loadingPercent != percent) {
			_loadingPercent = percent;
			_downloadProgress->setText(QString::number(percent) + '%');
			updateDownloadProgressPosition();
			refreshFadeCache();
		}
	} else {
		_downloadProgress.destroy();
	}
}

void PlaybackControls::refreshFadeCache() {
	if (!_fadeAnimation->animating()) {
		return;
	}
	startFading([&] {
		_fadeAnimation->refreshCache();
	});
}

void PlaybackControls::updatePlayPauseResumeState(const Player::TrackState &state) {
	auto showPause = ShowPauseIcon(state.state) || (_seekPositionMs >= 0);
	if (showPause != _showPause) {
		_showPause = showPause;
		if (_exdPlay) {
			_exdPlay->setPlaying(showPause);
			_exdPlay->setAccessibleName(showPause
				? tr::lng_exd_viewer_pause(tr::now)
				: tr::lng_exd_viewer_play(tr::now));
		}
		_playPauseResume->setIconOverride(_showPause ? &st::mediaviewPauseIcon : nullptr, _showPause ? &st::mediaviewPauseIconOver : nullptr);
	}
}

void PlaybackControls::updateTimeTexts(const Player::TrackState &state) {
	qint64 position = 0;

	if (Player::IsStoppedAtEnd(state.state)) {
		position = state.length;
	} else if (!Player::IsStoppedOrStopping(state.state)) {
		position = state.position;
	} else {
		position = 0;
	}
	auto playFrequency = state.frequency;
	auto playAlready = position / playFrequency;
	auto playLeft = (state.length / playFrequency) - playAlready;

	_lastDurationMs = (state.length * crl::time(1000)) / playFrequency;

	_timeAlready = Ui::FormatDurationText(playAlready);
	auto minus = QChar(8722);
	_timeLeft = minus + Ui::FormatDurationText(playLeft);

	if (_seekPositionMs < 0) {
		refreshTimeTexts();
	}
}

void PlaybackControls::refreshTimeTexts() {
	auto alreadyChanged = false, leftChanged = false;
	auto timeAlready = _timeAlready;
	auto timeLeft = _timeLeft;
	if (_seekPositionMs >= 0) {
		auto playAlready = _seekPositionMs / crl::time(1000);
		auto playLeft = (_lastDurationMs / crl::time(1000)) - playAlready;

		timeAlready = Ui::FormatDurationText(playAlready);
		auto minus = QChar(8722);
		timeLeft = minus + Ui::FormatDurationText(playLeft);
	}

	if (_exd) {
		timeAlready += u" / "_q + Ui::FormatDurationText(
			_lastDurationMs / crl::time(1000));
	}
	_playedAlready->setText(timeAlready, &alreadyChanged);
	_toPlayLeft->setText(timeLeft, &leftChanged);
	if (alreadyChanged || leftChanged) {
		resizeEvent(nullptr);
		refreshFadeCache();
	}
}

void PlaybackControls::setInFullScreen(bool inFullScreen) {
	if (_inFullScreen != inFullScreen) {
		_inFullScreen = inFullScreen;
		_fullScreenToggle->setIconOverride(
			_inFullScreen ? &st::mediaviewFullScreenOutIcon : nullptr,
			_inFullScreen ? &st::mediaviewFullScreenOutIconOver : nullptr);
	}
}

void PlaybackControls::resizeEvent(QResizeEvent *e) {
	if (_exd) {
		if (_exdPlay) {
			layoutExd();
		}
		return;
	}
	const auto textSkip = st::mediaviewPlayProgressSkip;
	const auto textLeft = st::mediaviewPlayProgressLeft;
	const auto textTop = st::mediaviewPlayProgressTop;
	_playedAlready->moveToLeft(textLeft + textSkip, textTop);
	_toPlayLeft->moveToRight(textLeft + textSkip, textTop);
	const auto remove = 2 * textLeft + 4 * textSkip + _playedAlready->width() + _toPlayLeft->width();
	auto playbackWidth = width() - remove;
	_playbackSlider->resize(playbackWidth, st::mediaviewPlayback.seekSize.height());
	_playbackSlider->moveToLeft(textLeft + 2 * textSkip + _playedAlready->width(), st::mediaviewPlaybackTop);

	if (_timestampLabel) {
		_timestampLabel->resize(
			_playbackSlider->width(),
			_timestampLabel->height());
		_timestampLabel->moveToLeft(
			_playbackSlider->x(),
			st::mediaviewTimestampLabelTop);
	}

	_playPauseResume->moveToLeft(
		(width() - _playPauseResume->width()) / 2,
		st::mediaviewPlayButtonTop);

	auto right = st::mediaviewButtonsRight;
	if (_speedToggle) {
		_speedToggle->moveToRight(right, st::mediaviewButtonsTop);
		right += _speedToggle->width() + st::mediaviewPipButtonSkip;
	}
	_pictureInPicture->moveToRight(right, st::mediaviewButtonsTop);
	right += _pictureInPicture->width() + st::mediaviewFullScreenButtonSkip;
	_fullScreenToggle->moveToRight(right, st::mediaviewButtonsTop);

	updateDownloadProgressPosition();

	auto left = st::mediaviewVolumeToggleLeft;
	_volumeToggle->moveToLeft(left, st::mediaviewVolumeTop);
	left += _volumeToggle->width() + st::mediaviewVolumeSkip;
	_volumeController->resize(
		st::mediaviewVolumeWidth,
		st::mediaviewPlayback.seekSize.height());
	_volumeController->moveToLeft(left, st::mediaviewVolumeTop + (_volumeToggle->height() - _volumeController->height()) / 2);
}

void PlaybackControls::updateDownloadProgressPosition() {
	if (!_downloadProgress) {
		return;
	} else if (_exd) {
		if (_exdPlay) {
			layoutExd();
		}
		return;
	}
	const auto left = _playPauseResume->x() + _playPauseResume->width();
	const auto right = _fullScreenToggle->x();
	const auto available = right - left;
	const auto x = left + (available - _downloadProgress->width()) / 2;
	const auto y = _playPauseResume->y() + (_playPauseResume->height() - _downloadProgress->height()) / 2;
	_downloadProgress->move(x, y);
}

void PlaybackControls::paintEvent(QPaintEvent *e) {
	auto p = QPainter(this);

	if (_fadeAnimation->paint(p)) {
		return;
	}
	if (_childrenHidden) {
		showChildren();
		_playbackSlider->setFadeOpacity(1.);
		_volumeController->setFadeOpacity(1.);
		_childrenHidden = false;
	}
	if (_exd) {
		auto hq = PainterHighQualityEnabler(p);
		p.setPen(Qt::NoPen);
		p.setBrush(Exd::Viewer::PanelBg());
		const auto radius = std::min(
			style::ConvertScale(28) * 1.,
			height() / 2.);
		p.drawRoundedRect(rect(), radius, radius);
		return;
	}
	Ui::FillRoundRect(p, rect(), st::mediaviewSaveMsgBg, Ui::MediaviewSaveCorners);
}

void PlaybackControls::mousePressEvent(QMouseEvent *e) {
	e->accept(); // Don't pass event to the Media::View::OverlayWidget.
}

bool PlaybackControls::hasMenu() const {
	return _speedController && _speedController->menu();
}

bool PlaybackControls::dragging() const {
	return _volumeController->isChanging()
		|| _playbackSlider->isChanging()
		|| _playPauseResume->isOver()
		|| _volumeToggle->isOver()
		|| (_speedToggle && _speedToggle->isOver())
		|| _fullScreenToggle->isOver()
		|| _pictureInPicture->isOver()
		|| (_exdPlay && _exdPlay->isOver())
		|| ranges::any_of(_exdButtons, [](const auto &button) {
			return button->isOver();
		})
		|| hasMenu();
}

PlaybackControls::~PlaybackControls() = default;

} // namespace View
} // namespace Media
