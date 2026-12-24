/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "intro/intro_qr.h"

#include "base/unixtime.h"
#include "boxes/abstract_box.h"
#include "core/application.h"
#include "core/core_cloud_password.h"
#include "core/update_checker.h"
#include "data/components/passkeys.h"
#include "exd/exd_app_icon.h"
#include "exd/exd_config.h"
#include "data/data_passkey_deserialize.h"
#include "intro/intro_password_check.h"
#include "intro/intro_phone.h"
#include "intro/intro_widget.h"
#include "lang/lang_keys.h"
#include "main/main_account.h"
#include "main/main_app_config.h"
#include "platform/platform_webauthn.h"
#include "qr/qr_generate.h"
#include "ui/boxes/confirm_box.h"
#include "ui/effects/radial_animation.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/labels.h"
#include "ui/wrap/vertical_layout.h"
#include "ui/painter.h"

#include "styles/style_intro.h"

namespace Intro {
namespace details {
namespace {

[[nodiscard]] QImage TelegramQr(const Qr::Data &data) {
	Expects(data.size > 0);

	const auto ratio = style::DevicePixelRatio();
	const auto side = st::exdIntroQrCode;
	auto result = QImage(
		QSize(side, side) * ratio,
		QImage::Format_ARGB32_Premultiplied);
	result.fill(Qt::transparent);
	auto p = QPainter(&result);
	auto hq = PainterHighQualityEnabler(p);
	const auto cell = side * ratio / double(data.size);
	const auto dark = QColor(23, 33, 43);
	const auto finder = [&](int x, int y) {
		const auto in = [&](int from) {
			return (x >= from) && (x < from + 7);
		};
		const auto last = data.size - 7;
		return (in(0) && y < 7) || (in(last) && y < 7) || (in(0) && y >= last);
	};
	const auto logo = (st::exdIntroQrLogo + 2 * style::ConvertScale(4))
		* ratio;
	const auto center = QRectF(
		(result.width() - logo) / 2.,
		(result.height() - logo) / 2.,
		logo,
		logo);
	p.setPen(Qt::NoPen);
	p.setBrush(dark);
	for (auto y = 0; y != data.size; ++y) {
		for (auto x = 0; x != data.size; ++x) {
			const auto rect = QRectF(x * cell, y * cell, cell, cell);
			if (!data.values[y * data.size + x]
				|| finder(x, y)
				|| center.intersects(rect)) {
				continue;
			}
			const auto skip = cell * .04;
			p.drawEllipse(rect.marginsRemoved({ skip, skip, skip, skip }));
		}
	}
	const auto last = (data.size - 7) * cell;
	for (const auto &point : {
			QPointF(0, 0),
			QPointF(last, 0),
			QPointF(0, last) }) {
		p.setPen(QPen(dark, cell));
		p.setBrush(Qt::NoBrush);
		p.drawRoundedRect(
			QRectF(
				point.x() + cell / 2.,
				point.y() + cell / 2.,
				6 * cell,
				6 * cell),
			2 * cell,
			2 * cell);
		p.setPen(Qt::NoPen);
		p.setBrush(dark);
		p.drawRoundedRect(
			QRectF(
				point.x() + 2 * cell,
				point.y() + 2 * cell,
				3 * cell,
				3 * cell),
			cell,
			cell);
	}
	p.end();
	result.setDevicePixelRatio(ratio);
	return result;
}

[[nodiscard]] QColor QrActiveColor() {
	return QColor(0x40, 0xA7, 0xE3); // Default windowBgActive.
}

[[nodiscard]] not_null<Ui::RpWidget*> PrepareQrWidget(
		not_null<QWidget*> parent,
		rpl::producer<QByteArray> codes,
		rpl::producer<bool> active) {
	struct State {
		explicit State(Fn<void()> callback)
		: waiting(callback, st::defaultInfiniteRadialAnimation) {
		}

		QImage previous;
		QImage qr;
		QImage center;
		Ui::Animations::Simple shown;
		Ui::InfiniteRadialAnimation waiting;
	};
	auto qrs = std::move(
		codes
	) | rpl::map([](const QByteArray &code) {
		return Qr::Encode(code, Qr::Redundancy::Quartile);
	});
	auto palettes = rpl::single(rpl::empty) | rpl::then(
		style::PaletteChanged()
	);
	class QrWidget final : public Ui::RpWidget {
	public:
		using RpWidget::RpWidget;

		QAccessible::Role accessibilityRole() override {
			return QAccessible::Role::Graphic;
		}
		QString accessibilityName() override {
			return tr::lng_intro_qr_title(tr::now);
		}

	};
	auto result = Ui::CreateChild<QrWidget>(parent.get());
	const auto state = result->lifetime().make_state<State>(
		[=] { result->update(); });
	state->waiting.start();
	const auto size = st::exdIntroQrSize;
	result->resize(size, size);
	rpl::combine(
		std::move(qrs),
		rpl::duplicate(palettes)
	) | rpl::map([](const Qr::Data &code, const auto &) {
		return TelegramQr(code);
	}) | rpl::on_next([=](QImage &&image) {
		state->previous = std::move(state->qr);
		state->qr = std::move(image);
		state->waiting.stop();
		state->shown.stop();
		state->shown.start(
			[=] { result->update(); },
			0.,
			1.,
			st::fadeWrapDuration);
	}, result->lifetime());
	std::move(
		palettes
	) | rpl::map([] {
		auto result = Exd::AppIcon::Render(
			st::exdIntroQrLogo * style::DevicePixelRatio(),
			Exd::String(u"app_icon"_q),
			true);
		result.setDevicePixelRatio(style::DevicePixelRatio());
		return result;
	}) | rpl::on_next([=](QImage &&image) {
		state->center = std::move(image);
	}, result->lifetime());
	std::move(
		active
	) | rpl::on_next([=](bool active) {
		if (active) {
			state->previous = QImage();
			state->qr = QImage();
			state->shown.stop();
			state->waiting.start();
		} else {
			state->waiting.stop(anim::type::instant);
		}
		result->update();
	}, result->lifetime());
	result->paintRequest(
	) | rpl::on_next([=](QRect clip) {
		auto p = QPainter(result);
		const auto has = !state->qr.isNull();
		const auto shown = has ? state->shown.value(1.) : 0.;
		const auto size = QSize(st::exdIntroQrCode, st::exdIntroQrCode);
		const auto qr = QRect(
			(result->width() - size.width()) / 2,
			(result->height() - size.height()) / 2,
			size.width(),
			size.height());
		const auto radius = st::exdIntroQrRadius;
		auto hq = PainterHighQualityEnabler(p);
		p.setPen(Qt::NoPen);
		p.setBrush(Qt::white);
		p.drawRoundedRect(result->rect(), radius, radius);
		if (!state->qr.isNull()) {
			if (shown == 1.) {
				state->previous = QImage();
			} else if (!state->previous.isNull()) {
				p.drawImage(qr, state->previous);
			}
			p.setOpacity(shown);
			p.drawImage(qr, state->qr);
			p.setOpacity(1.);
		}
		const auto rect = QRect(
			(result->width() - st::exdIntroQrLogo) / 2,
			(result->height() - st::exdIntroQrLogo) / 2,
			st::exdIntroQrLogo,
			st::exdIntroQrLogo);
		p.drawImage(rect, state->center);
		if (!anim::Disabled() && state->waiting.animating()) {
			auto hq = PainterHighQualityEnabler(p);
			const auto line = st::radialLine;
			const auto radial = state->waiting.computeState();
			auto pen = QPen(QrActiveColor());
			pen.setWidth(line);
			pen.setCapStyle(Qt::RoundCap);
			p.setOpacity(radial.shown * (1. - shown));
			p.setPen(pen);
			p.drawArc(
				rect.marginsAdded({ line, line, line, line }),
				radial.arcFrom,
				radial.arcLength);
			p.setOpacity(1.);
		}
	}, result->lifetime());
	return result;
}

} // namespace

QrWidget::QrWidget(
	QWidget *parent,
	not_null<Main::Account*> account,
	not_null<Data*> data)
: Step(parent, account, data)
, _refreshTimer([=] { refreshCode(); }) {
	setTitleText(rpl::single(QString()));
	setDescriptionText(rpl::single(QString()));
	setErrorCentered(true);

	cancelNearestDcRequest();

	account->mtpUpdates(
	) | rpl::on_next([=](const MTPUpdates &updates) {
		checkForTokenUpdate(updates);
	}, lifetime());

	setupControls();
	account->mtpMainSessionValue(
	) | rpl::on_next([=](not_null<MTP::Instance*> instance) {
		cancelled();
		if (&api().instance() != instance) {
			apiClear();
		}
		refreshCode();
	}, lifetime());

	account->appConfig().value(
	) | rpl::filter([=] {
		return !_passkey;
	}) | rpl::on_next([=] {
		setupPasskeyLink();
	}, lifetime());
}

QString QrWidget::accessibilityName() {
	return tr::lng_intro_qr_title(tr::now);
}

QString QrWidget::accessibilityDescription() {
	const auto phrases = {
		tr::lng_intro_qr_step1,
		tr::lng_intro_qr_step2,
		tr::lng_intro_qr_step3,
	};
	auto result = QString();
	auto index = 0;
	for (const auto &phrase : phrases) {
		result.append(QString::number(++index)).append(". ").append(phrase(tr::now)).append('\n');
	}
	return result;
}

int QrWidget::errorTop() const {
	return contentTop() + exdContentHeight() + style::ConvertScale(4);
}

void QrWidget::checkForTokenUpdate(const MTPUpdates &updates) {
	updates.match([&](const MTPDupdateShort &data) {
		checkForTokenUpdate(data.vupdate());
	}, [&](const MTPDupdates &data) {
		for (const auto &update : data.vupdates().v) {
			checkForTokenUpdate(update);
		}
	}, [&](const MTPDupdatesCombined &data) {
		for (const auto &update : data.vupdates().v) {
			checkForTokenUpdate(update);
		}
	}, [](const auto &) {});
}

void QrWidget::checkForTokenUpdate(const MTPUpdate &update) {
	update.match([&](const MTPDupdateLoginToken &data) {
		if (_requestId) {
			_forceRefresh = true;
		} else {
			_refreshTimer.cancel();
			refreshCode();
		}
	}, [](const auto &) {});
}

void QrWidget::submit() {
	goNextOrBack<PhoneWidget>();
}

rpl::producer<QString> QrWidget::nextButtonText() const {
	return rpl::single(QString());
}

void QrWidget::setupControls() {
	const auto code = PrepareQrWidget(
		this,
		_qrCodes.events(),
		_qrActive.events());
	_exdCode = code;
	_exdTitle = Ui::CreateChild<Ui::FlatLabel>(
		this,
		tr::lng_exd_intro_to_qr(),
		st::exdIntroQrTitle);
	_exdSteps = Ui::CreateChild<Ui::VerticalLayout>(this);
	const auto steps = _exdSteps;
	const auto texts = {
		tr::lng_exd_intro_step1,
		tr::lng_exd_intro_step2,
		tr::lng_exd_intro_step3,
	};
	auto index = 0;
	for (const auto &text : texts) {
		const auto label = steps->add(
			object_ptr<Ui::FlatLabel>(
				steps,
				text(),
				st::exdIntroQrStep),
			style::margins(
				style::ConvertScale(20),
				style::ConvertScale(4),
				0,
				style::ConvertScale(4)));
		const auto number = Ui::CreateChild<Ui::FlatLabel>(
			steps,
			QString::number(++index) + ".",
			st::exdIntroQrStep);
		label->positionValue() | rpl::on_next([=](QPoint position) {
			number->moveToLeft(0, position.y());
		}, number->lifetime());
	}
	_skip = Ui::CreateChild<Ui::RoundButton>(
		this,
		tr::lng_exd_intro_to_phone(),
		st::exdIntroText);
	_skip->setTextTransform(Ui::RoundButtonTextTransform::NoTransform);
	sizeValue() | rpl::on_next([=](QSize) {
		exdLayout();
	}, lifetime());

	_skip->setClickedCallback([=] { submit(); });
}

int QrWidget::exdContentHeight() const {
	return (_exdCode && _exdTitle && _exdSteps && _skip)
		? (_exdCode->height()
			+ style::ConvertScale(20 + 10 + 12)
			+ _exdTitle->height()
			+ _exdSteps->height()
			+ _skip->height()
			+ (_passkey ? _passkey->height() : 0))
		: Step::exdContentHeight();
}

void QrWidget::exdLayout() {
	if (!_skip || !width()) {
		return;
	}
	const auto left = contentLeft();
	const auto full = st::introNextButton.width;
	_exdTitle->resizeToWidth(full);
	_exdSteps->resizeToWidth(full);
	auto top = contentTop();
	_exdCode->moveToLeft((width() - _exdCode->width()) / 2, top);
	top += _exdCode->height() + style::ConvertScale(20);
	_exdTitle->moveToLeft(left, top);
	top += _exdTitle->height() + style::ConvertScale(10);
	_exdSteps->moveToLeft(left, top);
	top += _exdSteps->height() + style::ConvertScale(12);
	_skip->moveToLeft(left, top);
	top += _skip->height();
	if (_passkey) {
		_passkey->moveToLeft(left, top);
	}
}

void QrWidget::setupPasskeyLink() {
	Expects(!_passkey);

	if (!account().appConfig().settingsDisplayPasskeys()
		|| !Platform::WebAuthn::IsSupported()) {
		return;
	}
	_passkey = Ui::CreateChild<Ui::RoundButton>(
		this,
		tr::lng_intro_qr_passkey(),
		st::exdIntroText);
	_passkey->setTextTransform(Ui::RoundButtonTextTransform::NoTransform);
	_passkey->show();
	exdLayout();
	_passkey->setClickedCallback([=] {
		const auto attempt = [=](
				const ::Data::Passkey::LoginData &loginData) {
			const auto initialDc = _passkeyLoginDc;
			Platform::WebAuthn::Login(loginData, crl::guard(this, [=](
					Platform::WebAuthn::LoginResult result) {
				if (result.userHandle.isEmpty()) {
					using Error = Platform::WebAuthn::Error;
					if (result.error == Error::UnsignedBuild) {
						showError(
							tr::lng_settings_passkeys_unsigned_error());
					}
					return;
				}
				::Data::FinishPasskeyLogin(
					api(),
					initialDc,
					result,
					[=](const MTPauth_Authorization &auth) { done(auth); },
					[=](QString error) {
						_passkeyLoginData = std::nullopt;
						if (error == u"SESSION_PASSWORD_NEEDED"_q) {
							sendCheckPasswordRequest();
						} else {
							showError(rpl::single(error));
						}
					});
			}));
		};
		if (_passkeyLoginData
			&& (crl::now() - _passkeyLoginTime
				< crl::time(_passkeyLoginData->timeout))) {
			attempt(*_passkeyLoginData);
		} else {
			_passkeyLoginData = std::nullopt;
			const auto initedDc = api().instance().mainDcId();
			::Data::InitPasskeyLogin(api(), [=](
				const ::Data::Passkey::LoginData &loginData) {
				_passkeyLoginData = loginData;
				_passkeyLoginTime = crl::now();
				_passkeyLoginDc = initedDc;
				attempt(loginData);
			});
		}
	});
}

void QrWidget::refreshCode() {
	if (_requestId || _stopped) {
		return;
	}
	_requestId = api().request(MTPauth_ExportLoginToken(
		MTP_int(ApiId),
		MTP_string(ApiHash),
		MTP_vector<MTPlong>(0)
	)).done([=](const MTPauth_LoginToken &result) {
		handleTokenResult(result);
	}).fail([=](const MTP::Error &error) {
		showTokenError(error);
	}).send();
}

void QrWidget::handleTokenResult(const MTPauth_LoginToken &result) {
	result.match([&](const MTPDauth_loginToken &data) {
		_requestId = 0;
		showToken(data.vtoken().v);

		if (base::take(_forceRefresh)) {
			refreshCode();
		} else {
			const auto left = data.vexpires().v - base::unixtime::now();
			_refreshTimer.callOnce(std::max(left, 1) * crl::time(1000));
		}
	}, [&](const MTPDauth_loginTokenMigrateTo &data) {
		importTo(data.vdc_id().v, data.vtoken().v);
	}, [&](const MTPDauth_loginTokenSuccess &data) {
		done(data.vauthorization());
	});
}

void QrWidget::showTokenError(const MTP::Error &error) {
	_requestId = 0;
	if (error.type() == u"SESSION_PASSWORD_NEEDED"_q) {
		sendCheckPasswordRequest();
	} else if (base::take(_forceRefresh)) {
		refreshCode();
	} else {
		showError(rpl::single(error.type()));
	}
}

void QrWidget::showToken(const QByteArray &token) {
	const auto encoded = token.toBase64(QByteArray::Base64UrlEncoding);
	_qrCodes.fire_copy("tg://login?token=" + encoded);
}

void QrWidget::importTo(MTP::DcId dcId, const QByteArray &token) {
	Expects(_requestId != 0);

	api().instance().setMainDcId(dcId);
	_requestId = api().request(MTPauth_ImportLoginToken(
		MTP_bytes(token)
	)).done([=](const MTPauth_LoginToken &result) {
		handleTokenResult(result);
	}).fail([=](const MTP::Error &error) {
		showTokenError(error);
	}).toDC(dcId).send();
}

void QrWidget::done(const MTPauth_Authorization &authorization) {
	finish(authorization);
}

void QrWidget::sendCheckPasswordRequest() {
	_requestId = api().request(MTPaccount_GetPassword(
	)).done([=](const MTPaccount_Password &result) {
		result.match([&](const MTPDaccount_password &data) {
			getData()->pwdState = Core::ParseCloudPasswordState(data);
			if (!data.vcurrent_algo() || !data.vsrp_id() || !data.vsrp_B()) {
				LOG(("API Error: No current password received on login."));
				goReplace<QrWidget>(Animate::Forward);
				return;
			} else if (!getData()->pwdState.hasPassword) {
				const auto callback = [=](Fn<void()> &&close) {
					Core::UpdateApplication();
					close();
				};
				Ui::show(Ui::MakeConfirmBox({
					.text = tr::lng_passport_app_out_of_date(),
					.confirmed = callback,
					.confirmText = tr::lng_menu_update(),
				}));
				return;
			}
			goReplace<PasswordCheckWidget>(Animate::Forward);
		});
	}).fail([=](const MTP::Error &error) {
		showTokenError(error);
	}).send();
}

void QrWidget::activate() {
	Step::activate();
	showChildren();

	if (base::take(_stopped)) {
		_qrActive.fire(true);
		refreshCode();
	}
	if (_skip) {
		_skip->setFocus(Qt::OtherFocusReason);
	}
}

void QrWidget::finished() {
	Step::finished();
	_stopped = true;
	_forceRefresh = false;
	_qrActive.fire(false);
	hideError();
	_refreshTimer.cancel();
	apiClear();
	cancelled();
}

void QrWidget::cancelled() {
	api().request(base::take(_requestId)).cancel();
}

QImage TelegramLogoImage() {
	const auto size = QSize(st::introQrCenterSize, st::introQrCenterSize);
	auto result = QImage(
		size * style::DevicePixelRatio(),
		QImage::Format_ARGB32_Premultiplied);
	result.fill(Qt::transparent);
	result.setDevicePixelRatio(style::DevicePixelRatio());
	{
		auto p = QPainter(&result);
		auto hq = PainterHighQualityEnabler(p);
		p.setBrush(QrActiveColor());
		p.setPen(Qt::NoPen);
		p.drawEllipse(QRect(QPoint(), size));
		auto glyph = QImage(u":/gui/art/app_icon_glyph.png"_q).scaled(
			size * style::DevicePixelRatio(),
			Qt::IgnoreAspectRatio,
			Qt::SmoothTransformation).convertToFormat(
				QImage::Format_ARGB32_Premultiplied);
		{
			auto q = QPainter(&glyph);
			q.setCompositionMode(QPainter::CompositionMode_SourceIn);
			q.fillRect(glyph.rect(), st::activeButtonFg->c);
		}
		glyph.setDevicePixelRatio(style::DevicePixelRatio());
		p.drawImage(QRect(QPoint(), size), glyph);
	}
	return result;
}

} // namespace details
} // namespace Intro
