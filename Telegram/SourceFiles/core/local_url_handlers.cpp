/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "core/local_url_handlers.h"
#include "ui/boxes/country_select_box.h"
#include "ui/boxes/choose_font_box.h"
#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>
#include <QtCore/QTimer>
#include "styles/style_layers.h"
#include "ui/widgets/checkbox.h"
#include "ui/wrap/vertical_layout.h"
#include "ui/layers/generic_box.h"
#include "base/unixtime.h"
#include "api/api_who_reacted.h"
#include "boxes/story_drafts_box.h"
#include "boxes/story_privacy_box.h"
#include "chat_helpers/emoji_sets_manager.h"
#include "info/channel_statistics/boosts/giveaway/giveaway_type_row.h"
#include "passport/ui/passport_form_row.h"
#include "calls/calls_instance.h"
#include "calls/group/calls_group_call.h"
#include "calls/group/calls_group_common.h"
#include "exd/exd_full_player.h"
#include "exd/exd_test_script.h"
#include "intro/intro_widget.h"

#include "ayu/features/message_shot/message_shot.h"

#include "settings/sections/settings_exd.h"
#include "exd/exd_ai_chat.h"
#include "exd/exd_welcome.h"
#include "exd/exd_feed.h"
#include "exd/exd_ai_chat_section.h"
#include "exd/exd_plugins_ui.h"
#include "exd/exd_plugins.h"
#include "exd/exd_config.h"
#include "exd/exd_streamer.h"
#include "exd/exd_badges.h"
#include "info/stories/info_stories_widget.h"
#include "settings.h"
#include <QtCore/QDir>
#include "ui/widgets/fields/input_field.h"
#include "exd/exd_update_box.h"

#include "core/deep_links/deep_links_router.h"
#include "api/api_confirm_phone.h"
#include "api/api_chat_filters.h"
#include "api/api_chat_invite.h"
#include "api/api_premium.h"
#include "base/qthelp_regex.h"
#include "base/qthelp_url.h"
#include "lang/lang_cloud_manager.h"
#include "lang/lang_keys.h"
#include "core/update_checker.h"
#include "core/application.h"
#include "core/click_handler_types.h"
#include "dialogs/ui/dialogs_suggestions.h"
#include "boxes/background_preview_box.h"
#include "ui/layers/box_content.h"
#include "ui/boxes/confirm_box.h"
#include "ui/boxes/edit_birthday_box.h"
#include "ui/integration.h"
#include "payments/payments_non_panel_process.h"
#include "boxes/peers/edit_peer_info_box.h"
#include "boxes/share_box.h"
#include "boxes/connection_box.h"
#include "boxes/gift_premium_box.h"
#include "boxes/edit_privacy_box.h"
#include "boxes/premium_preview_box.h"
#include "boxes/preview_ai_tone_box.h"
#include "boxes/sticker_set_box.h"
#include "boxes/star_gift_box.h"
#include "boxes/language_box.h"
#include "boxes/url_auth_box.h"
#include "passport/passport_form_controller.h"
#include "ui/toast/toast.h"
#include "ui/vertical_list.h"
#include "data/components/credits.h"
#include "data/data_ai_compose_tones.h"
#include "data/data_birthday.h"
#include "data/data_channel.h"
#include "data/data_document.h"
#include "data/data_media_types.h"
#include "data/data_poll.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "media/player/media_player_instance.h"
#include "media/view/media_view_open_common.h"
#include "window/window_session_controller.h"
#include "window/window_session_controller_link_info.h"
#include "window/window_controller.h"
#include "window/window_peer_menu.h"
#include "window/themes/window_theme_editor_box.h" // GenerateSlug.
#include "payments/payments_checkout_process.h"
#include "settings/sections/settings_credits.h"
#include "settings/settings_credits_graphics.h"
#include "settings/settings_privacy_controllers.h"
#include "settings/sections/settings_premium.h"
#include "storage/storage_account.h"
#include "storage/storage_shared_media.h"
#include "mainwidget.h"
#include "main/main_account.h"
#include "main/main_app_config.h"
#include "main/main_domain.h"
#include "main/main_session.h"
#include "info/info_controller.h"
#include "info/info_memento.h"
#include "info/profile/info_profile_values.h"
#include "inline_bots/bot_attach_web_view.h"
#include "history/history.h"
#include "history/history_item.h"
#include "iv/iv_instance.h"
#include "wallet/wallet_panel.h"
#include "wallet/wallet_ton_connect_link.h"
#include "apiwrap.h"
#include "window/themes/window_theme.h"

#include "styles/style_chat_helpers.h"

#include <QtGui/QGuiApplication>
#include "base/call_delayed.h"
#include "window/main_window.h"
#include "history/view/history_view_element.h"
#include "history/view/history_view_pinned_section.h"
#include "history/view/history_view_scheduled_section.h"
#include "menu/menu_mark_as_read.h"
#include "data/data_folder.h"
#include "dialogs/dialogs_main_list.h"
#include "dialogs/dialogs_indexed_list.h"
#include "dialogs/dialogs_row.h"
#include "window/window_columns.h"
#include "exd/exd_md3.h"
#include "ui/widgets/buttons.h"
#include <QtWidgets/QApplication>
#include <QtGui/QClipboard>
#include <QtCore/QPointer>
#include "base/timer.h"

namespace Core {
namespace {

using Match = qthelp::RegularExpressionMatch;

constexpr auto kGetPremiumLocal = "internal:tme_getpremium"_cs;
constexpr auto kGetPremiumRefMaxLength = 32;

class PersonalChannelController final : public PeerListController {
public:
	explicit PersonalChannelController(
		not_null<Window::SessionController*> window);
	~PersonalChannelController();

	Main::Session &session() const override;
	void prepare() override;
	void rowClicked(not_null<PeerListRow*> row) override;
	[[nodiscard]] rpl::producer<not_null<ChannelData*>> chosen() const;

private:
	const not_null<Window::SessionController*> _window;
	rpl::event_stream<not_null<ChannelData*>> _chosen;
	mtpRequestId _requestId = 0;

};

PersonalChannelController::PersonalChannelController(
	not_null<Window::SessionController*> window)
: _window(window) {
}

PersonalChannelController::~PersonalChannelController() {
	if (_requestId) {
		_window->session().api().request(_requestId).cancel();
	}
}

Main::Session &PersonalChannelController::session() const {
	return _window->session();
}

void PersonalChannelController::prepare() {
	setDescription(object_ptr<Ui::FlatLabel>(
		nullptr,
		tr::lng_contacts_loading(),
		computeListSt().about));

	using Flag = MTPchannels_GetAdminedPublicChannels::Flag;
	_requestId = _window->session().api().request(
		MTPchannels_GetAdminedPublicChannels(
			MTP_flags(Flag::f_for_personal))
	).done([=](const MTPmessages_Chats &result) {
		_requestId = 0;

		setDescription(nullptr);
		const auto &chats = result.match([](const auto &data) {
			return data.vchats().v;
		});
		const auto owner = &_window->session().data();
		for (const auto &chat : chats) {
			if (const auto peer = owner->processChat(chat)) {
				const auto rowId = peer->id.value;
				const auto channel = peer->asChannel();
				if (channel && !delegate()->peerListFindRow(rowId)) {
					auto row = std::make_unique<PeerListRow>(peer);
					row->setCustomStatus(tr::lng_chat_status_subscribers(
						tr::now,
						lt_count,
						channel->membersCount()));
					delegate()->peerListAppendRow(std::move(row));
				}
			}
		}
		if (!delegate()->peerListFullRowsCount()) {
			auto none = rpl::combine(
				tr::lng_settings_channel_no_yet(tr::marked),
				tr::lng_settings_channel_start()
			) | rpl::map([](TextWithEntities &&text, const QString &link) {
				return text.append('\n').append(tr::link(link));
			});
			auto label = object_ptr<Ui::FlatLabel>(
				nullptr,
				std::move(none),
				computeListSt().about);
			label->setClickHandlerFilter([=](const auto &...) {
				_window->showNewChannel();
				return false;
			});
			setDescription(std::move(label));
		}
		delegate()->peerListRefreshRows();
	}).send();
}

void PersonalChannelController::rowClicked(not_null<PeerListRow*> row) {
	if (const auto channel = row->peer()->asChannel()) {
		_chosen.fire_copy(channel);
	}
}

auto PersonalChannelController::chosen() const
-> rpl::producer<not_null<ChannelData*>> {
	return _chosen.events();
}

void SavePersonalChannel(
		not_null<Window::SessionController*> window,
		ChannelData *channel) {
	const auto self = window->session().user();
	const auto history = channel
		? channel->owner().history(channel->id).get()
		: nullptr;
	const auto item = history
		? history->lastServerMessage()
		: nullptr;
	const auto channelId = channel
		? peerToChannel(channel->id)
		: ChannelId();
	const auto messageId = item ? item->id : MsgId();
	if (self->personalChannelId() != channelId
		|| (messageId
			&& self->personalChannelMessageId() != messageId)) {
		self->setPersonalChannel(channelId, messageId);
		self->session().api().request(MTPaccount_UpdatePersonalChannel(
			channel ? channel->inputChannel() : MTP_inputChannelEmpty()
		)).done(crl::guard(window, [=] {
			window->showToast((channel
				? tr::lng_settings_channel_saved
				: tr::lng_settings_channel_removed)(tr::now));
		})).fail(crl::guard(window, [=](const MTP::Error &error) {
			window->showToast(u"Error: "_q + error.type());
		})).send();
	}
}

bool JoinGroupByHash(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	Api::CheckChatInvite(controller, match->captured(1));
	controller->window().activate();
	return true;
}

bool JoinFilterBySlug(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	Api::CheckFilterInvite(controller, match->captured(1));
	controller->window().activate();
	return true;
}

bool ShowStickerSet(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	Core::App().hideMediaView();
	controller->show(Box<StickerSetBox>(
		controller->uiShow(),
		StickerSetIdentifier{ .shortName = match->captured(2) },
		(match->captured(1) == "addemoji"
			? Data::StickersType::Emoji
			: Data::StickersType::Stickers)));
	controller->window().activate();
	return true;
}

bool ShowTheme(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	const auto fromMessageId = context.value<ClickHandlerContext>().itemId;
	Core::App().hideMediaView();
	controller->session().data().cloudThemes().resolve(
		&controller->window(),
		match->captured(1),
		fromMessageId);
	controller->window().activate();
	return true;
}

bool ShowAiStyle(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	const auto slug = match->captured(1);
	Core::App().hideMediaView();
	const auto weak = base::make_weak(controller);
	auto &tones = controller->session().data().aiComposeTones();
	tones.resolve(slug, [=](Data::AiComposeTone tone) {
		const auto strong = weak.get();
		if (!strong) {
			return;
		}
		strong->window().show(Box(
			PreviewAiToneBox,
			&strong->session(),
			std::move(tone),
			weak));
	}, [=](const MTP::Error &error) {
		const auto strong = weak.get();
		if (!strong) {
			return;
		} else if (error.type() == u"AICOMPOSE_TONE_SLUG_INVALID"_q) {
			strong->window().showToast(
				tr::lng_ai_compose_tone_invalid(tr::now));
		} else if (!MTP::IgnoreError(error)) {
			strong->window().showToast(error.type());
		}
	});
	controller->window().activate();
	return true;
}

void ShowLanguagesBox(Window::SessionController *controller) {
	static auto Guard = base::binary_guard();
	Guard = LanguageBox::Show(controller);
}

bool SetLanguage(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (match->capturedView(1).isEmpty()) {
		ShowLanguagesBox(controller);
	} else {
		const auto languageId = match->captured(2);
		Lang::CurrentCloudManager().switchWithWarning(languageId);
	}
	if (controller) {
		controller->window().activate();
	}
	return true;
}

bool ShareUrl(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	const auto params = url_parse_params(
		match->captured(1),
		qthelp::UrlParamNameTransform::ToLower);
	const auto url = params.value(u"url"_q);
	const auto start = ranges::find_if(url, [](QChar ch) {
		return !ch.isSpace()
			&& (ch != QChar::ObjectReplacementCharacter);
	});
	if (url.isEmpty() || (start != url.cend() && *start == '@')) {
		// Don't allow to insert an inline bot query by share url link.
		return false;
	}

	const auto text = params.value("text");
	const auto chosen = [=](not_null<Data::Thread*> thread) {
		const auto content = controller->content();
		return content->shareUrl(thread, url, text);
	};
	Window::ShowChooseRecipientBox(controller, chosen);
	controller->window().activate();
	return true;
}

bool ConfirmPhone(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	const auto params = url_parse_params(
		match->captured(1),
		qthelp::UrlParamNameTransform::ToLower);
	const auto phone = params.value(u"phone"_q);
	const auto hash = params.value(u"hash"_q);
	if (phone.isEmpty() || hash.isEmpty()) {
		return false;
	}
	controller->session().api().confirmPhone().resolve(
		controller,
		phone,
		hash);
	controller->window().activate();
	return true;
}

bool ApplySocksProxy(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	auto params = url_parse_params(
		match->captured(1),
		qthelp::UrlParamNameTransform::ToLower);
	ProxiesBoxController::ShowApplyConfirmation(
		controller,
		MTP::ProxyData::Type::Socks5,
		params);
	if (controller) {
		controller->window().activate();
	}
	return true;
}

bool ApplyMtprotoProxy(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	auto params = url_parse_params(
		match->captured(1),
		qthelp::UrlParamNameTransform::ToLower);
	auto &secret = params[u"secret"_q];
	secret.replace('+', '-').replace('/', '_');
	ProxiesBoxController::ShowApplyConfirmation(
		controller,
		MTP::ProxyData::Type::Mtproto,
		params);
	if (controller) {
		controller->window().activate();
	}
	return true;
}

bool ApplyWebProxy(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	auto params = url_parse_params(
		match->captured(1),
		qthelp::UrlParamNameTransform::ToLower);
	ProxiesBoxController::ShowApplyConfirmation(
		controller,
		MTP::ProxyData::Type::Web,
		params);
	if (controller) {
		controller->window().activate();
	}
	return true;
}

bool ShowPassportForm(
		Window::SessionController *controller,
		const QMap<QString, QString> &params) {
	if (!controller) {
		return false;
	}
	const auto botId = params.value("bot_id", QString()).toULongLong();
	const auto scope = params.value("scope", QString());
	const auto callback = params.value("callback_url", QString());
	const auto publicKey = params.value("public_key", QString());
	const auto nonce = params.value(
		Passport::NonceNameByScope(scope),
		QString());
	controller->showPassportForm(Passport::FormRequest(
		botId,
		scope,
		callback,
		publicKey,
		nonce));
	return true;
}

bool ShowPassport(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	return ShowPassportForm(
		controller,
		url_parse_params(
			match->captured(1),
			qthelp::UrlParamNameTransform::ToLower));
}

bool ShowWallPaper(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	const auto params = url_parse_params(
		match->captured(1),
		qthelp::UrlParamNameTransform::ToLower);
	// const auto bg = params.value(u"bg_color"_q);
	const auto color = params.value(u"color"_q);
	const auto gradient = params.value(u"gradient"_q);
	const auto result = BackgroundPreviewBox::Start(
		controller,
		(!color.isEmpty()
			? color
			: !gradient.isEmpty()
			? gradient
			: params.value(u"slug"_q)),
		params);
	controller->window().activate();
	return result;
}

[[nodiscard]] ChatAdminRights ParseRequestedAdminRights(
		const QString &value) {
	auto result = ChatAdminRights();
	for (const auto &element : value.split(QRegularExpression(u"[+ ]"_q))) {
		if (element.isEmpty()) {
			continue;
		} else if (element == u"change_info"_q) {
			result |= ChatAdminRight::ChangeInfo;
		} else if (element == u"post_messages"_q) {
			result |= ChatAdminRight::PostMessages;
		} else if (element == u"edit_messages"_q) {
			result |= ChatAdminRight::EditMessages;
		} else if (element == u"delete_messages"_q) {
			result |= ChatAdminRight::DeleteMessages;
		} else if (element == u"restrict_members"_q) {
			result |= ChatAdminRight::BanUsers;
		} else if (element == u"invite_users"_q) {
			result |= ChatAdminRight::InviteByLinkOrAdd;
		} else if (element == u"manage_topics"_q) {
			result |= ChatAdminRight::ManageTopics;
		} else if (element == u"pin_messages"_q) {
			result |= ChatAdminRight::PinMessages;
		} else if (element == u"promote_members"_q) {
			result |= ChatAdminRight::AddAdmins;
		} else if (element == u"post_stories"_q) {
			result |= ChatAdminRight::PostStories;
		} else if (element == u"edit_stories"_q) {
			result |= ChatAdminRight::EditStories;
		} else if (element == u"delete_stories"_q) {
			result |= ChatAdminRight::DeleteStories;
		} else if (element == u"manage_video_chats"_q) {
			result |= ChatAdminRight::ManageCall;
		} else if (element == u"manage_direct_messages"_q) {
			result |= ChatAdminRight::ManageDirect;
		} else if (element == u"manage_welcome_messages"_q) {
			result |= ChatAdminRight::ManageWelcomeMessages;
		} else if (element == u"anonymous"_q) {
			result |= ChatAdminRight::Anonymous;
		} else if (element == u"manage_chat"_q) {
			result |= ChatAdminRight::Other;
		} else {
			continue;
		}
	}
	return result;
}

std::optional<Storage::SharedMediaType> ParseSharedMediaType(
		const QString &value) {
	using Type = Storage::SharedMediaType;
	const auto lowered = value.toLower();
	if (lowered == u"media"_q) {
		return Type::PhotoVideo;
	} else if (lowered == u"photos"_q) {
		return Type::Photo;
	} else if (lowered == u"videos"_q) {
		return Type::Video;
	} else if (lowered == u"gifs"_q) {
		return Type::GIF;
	} else if (lowered == u"files"_q) {
		return Type::File;
	} else if (lowered == u"music"_q) {
		return Type::MusicFile;
	} else if (lowered == u"links"_q) {
		return Type::Link;
	} else if (lowered == u"voice"_q) {
		return Type::RoundVoiceFile;
	} else if (lowered == u"polls"_q) {
		return Type::Poll;
	}
	return std::nullopt;
}

bool SidebarRequested(const QMap<QString, QString> &params) {
	const auto value = params.value(u"sidebar"_q);
	if (value.isEmpty()) {
		return params.contains(u"sidebar"_q);
	}
	return value.compare(u"false"_q, Qt::CaseInsensitive) != 0
		&& value != u"0"_q;
}

std::optional<TimeId> VideoTimestampParam(
		const QMap<QString, QString> &params) {
	const auto value = params.value(u"t"_q);
	if (value.isEmpty()) {
		return std::nullopt;
	}
	return ParseVideoTimestamp(value);
}

bool OpenTonConnectQuery(
		not_null<Window::SessionController*> controller,
		const QString &query,
		const QVariant &context) {
	if (const auto link = Wallet::ParseTonConnectLink(query)) {
		const auto my = context.value<ClickHandlerContext>();
		const auto show = my.botWebviewContext ? my.show : nullptr;
		if (show
			&& link->kind == Wallet::TonConnectLinkKind::Connect
			&& !my.sessionWindow) {
			return true;
		}
		Wallet::OpenTonConnectLink(controller, *link, show);
	} else {
		controller->showToast(tr::lng_wallet_send_link_invalid(tr::now));
	}
	return true;
}

bool ResolveContactToken(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	const auto params = url_parse_params(
		match->captured(1),
		qthelp::UrlParamNameTransform::ToLower);
	const auto token = params.value(u"token"_q);
	if (token.isEmpty()) {
		controller->showToast(tr::lng_contact_link_invalid(tr::now));
		return true;
	}
	const auto myContext = context.value<ClickHandlerContext>();
	controller->window().activate();
	controller->showPeerByLink(Window::PeerByLinkInfo{
		.contactToken = token,
		.noPaidToken = params.value(u"free"_q),
		.clickFromMessageId = myContext.itemId,
	});
	return true;
}

bool ResolveUsernameOrPhone(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	const auto params = url_parse_params(
		match->captured(1),
		qthelp::UrlParamNameTransform::ToLower);

	if (!params.value(u"domain"_q).compare(
			u"sendgrams"_q,
			Qt::CaseInsensitive)) {
		const auto query = Wallet::TonConnectStartParamQuery(
			params.value(u"startapp"_q));
		if (query) {
			return OpenTonConnectQuery(controller, *query, context);
		}
	}

	// Any parameter, like start or startapp, still goes to the bot.
	if (params.size() == 1
		&& Wallet::OpenWalletInsteadOfOldBot(
			controller,
			params.value(u"domain"_q))) {
		return true;
	}

	const auto domainParam = params.value(u"domain"_q);
	const auto appnameParam = params.value(u"appname"_q);
	const auto myContext = context.value<ClickHandlerContext>();

	if (domainParam == u"giftcode"_q && !appnameParam.isEmpty()) {
		const auto itemId = myContext.itemId;
		const auto item = controller->session().data().message(itemId);
		const auto fromId = item ? item->from()->id : PeerId();
		const auto selfId = controller->session().userPeerId();
		const auto toId = !item
			? PeerId()
			: (fromId == selfId)
			? item->history()->peer->id
			: selfId;
		ResolveGiftCode(controller, appnameParam, fromId, toId);
		return true;
	}
	if (domainParam == u"oauth"_q) {
		const auto token = params.value(u"startapp"_q);
		if (!token.isEmpty()) {
			UrlAuthBox::ActivateUrl(
				controller->uiShow(),
				&controller->session(),
				u"tg://resolve?domain=oauth&startapp="_q
					+ qthelp::url_encode(token),
				context);
			return true;
		}
	}

	// Fix t.me/s/username links.
	const auto webChannelPreviewLink = (domainParam == u"s"_q)
		&& !appnameParam.isEmpty();
	const auto domain = webChannelPreviewLink ? appnameParam : domainParam;
	const auto phone = params.value(u"phone"_q);
	const auto validDomain = [](const QString &domain) {
		return qthelp::regex_match(
			u"^[a-zA-Z0-9\\.\\_]+$"_q,
			domain,
			{}
		).valid();
	};
	const auto validPhone = [](const QString &phone) {
		return qthelp::regex_match(u"^[0-9]+$"_q, phone, {}).valid();
	};
	if (domainParam == u"telegrampassport"_q) {
		return ShowPassportForm(controller, params);
	} else if (!validDomain(domain) && !validPhone(phone)) {
		return false;
	}
	using ResolveType = Window::ResolveType;
	const auto sharedMediaTab = ParseSharedMediaType(
		params.value(u"tab"_q));
	auto resolveType = params.contains(u"profile"_q)
		? ResolveType::Profile
		: ResolveType::Default;
	auto startToken = params.value(u"start"_q);
	auto referral = params.value(u"ref"_q);
	if (!startToken.isEmpty()) {
		resolveType = ResolveType::BotStart;
		if (referral.isEmpty()) {
			const auto appConfig = &controller->session().appConfig();
			const auto &prefixes = appConfig->startRefPrefixes();
			for (const auto &prefix : prefixes) {
				if (startToken.startsWith(prefix)) {
					referral = startToken.mid(prefix.size());
					break;
				}
			}
		}
	} else if (params.contains(u"startgroup"_q)) {
		resolveType = ResolveType::AddToGroup;
		startToken = params.value(u"startgroup"_q);
	} else if (params.contains(u"startchannel"_q)) {
		resolveType = ResolveType::AddToChannel;
	} else if (params.contains(u"boost"_q)) {
		resolveType = ResolveType::Boost;
	}
	auto post = ShowAtUnreadMsgId;
	auto adminRights = ChatAdminRights();
	if (resolveType == ResolveType::AddToGroup
		|| resolveType == ResolveType::AddToChannel) {
		adminRights = ParseRequestedAdminRights(params.value(u"admin"_q));
	}
	const auto postParam = params.value(u"post"_q);
	if (const auto postId = postParam.toInt()) {
		post = postId;
	}
	const auto storyParam = params.value(u"story"_q);
	const auto storyAlbumParam = params.value(u"album"_q);
	const auto storyAlbumId = storyAlbumParam.toInt();
	const auto giftCollectionParam = params.value(u"collection"_q);
	const auto giftCollectionId = giftCollectionParam.toInt();
	const auto appname = webChannelPreviewLink ? QString() : appnameParam;
	const auto commentParam = params.value(u"comment"_q);
	const auto commentId = commentParam.toInt();
	const auto topicParam = params.value(u"topic"_q);
	const auto topicId = topicParam.toInt();
	const auto threadParam = params.value(u"thread"_q);
	const auto threadId = topicId ? topicId : threadParam.toInt();
	const auto gameParam = params.value(u"game"_q);
	const auto pollOption = PollOptionFromLink(
		params.value(u"option"_q));
	if (params.contains(u"direct"_q)) {
		resolveType = ResolveType::ChannelDirect;
	}
	if (!gameParam.isEmpty() && validDomain(gameParam)) {
		startToken = gameParam;
		resolveType = ResolveType::ShareGame;
	}
	if (!appname.isEmpty()) {
		resolveType = ResolveType::BotApp;
		if (startToken.isEmpty() && params.contains(u"startapp"_q)) {
			startToken = params.value(u"startapp"_q);
		}
	}
	controller->window().activate();
	controller->showPeerByLink(Window::PeerByLinkInfo{
		.usernameOrId = domain,
		.phone = phone,
		.messageId = post,
		.pollOption = pollOption,
		.storyParam = storyParam,
		.storyAlbumId = storyAlbumId,
		.giftCollectionId = giftCollectionId,
		.sharedMediaTab = sharedMediaTab,
		.sidebar = SidebarRequested(params),
		.videoTimestamp = VideoTimestampParam(params),
		.text = params.value(u"text"_q),
		.repliesInfo = commentId
			? Window::RepliesByLinkInfo{
				Window::CommentId{ commentId }
			}
			: threadId
			? Window::RepliesByLinkInfo{
				Window::ThreadId{ threadId }
			}
			: Window::RepliesByLinkInfo{ v::null },
		.resolveType = resolveType,
		.referral = referral,
		.noPaidToken = params.value(u"free"_q),
		.startToken = startToken,
		.startAdminRights = adminRights,
		.startAutoSubmit = myContext.botStartAutoSubmit,
		.botAppName = (appname.isEmpty() ? postParam : appname),
		.botAppForceConfirmation = myContext.mayShowConfirmation,
		.botAppFullScreen = (params.value(u"mode"_q) == u"fullscreen"_q),
		.attachBotUsername = params.value(u"attach"_q),
		.attachBotToggleCommand = (params.contains(u"startattach"_q)
			? params.value(u"startattach"_q)
			: (appname.isEmpty() && params.contains(u"startapp"_q))
			? params.value(u"startapp"_q)
			: std::optional<QString>()),
		.attachBotMainOpen = (appname.isEmpty()
			&& params.contains(u"startapp"_q)),
		.attachBotMainCompact = (appname.isEmpty()
			&& params.contains(u"startapp"_q)
			&& (params.value(u"mode"_q) == u"compact"_q)),
		.attachBotChooseTypes = InlineBots::ParseChooseTypes(
			params.value(u"choose"_q)),
		.voicechatHash = (params.contains(u"livestream"_q)
			? std::make_optional(params.value(u"livestream"_q))
			: params.contains(u"videochat"_q)
			? std::make_optional(params.value(u"videochat"_q))
			: params.contains(u"voicechat"_q)
			? std::make_optional(params.value(u"voicechat"_q))
			: std::nullopt),
		.clickFromMessageId = myContext.itemId,
		.clickFromBotWebviewContext = myContext.botWebviewContext,
		.historyInNewWindow =
			(params.value(u"tdesktop_target"_q) == u"blank"_q),
	});
	return true;
}

bool ResolvePrivatePost(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	const auto params = url_parse_params(
		match->captured(1),
		qthelp::UrlParamNameTransform::ToLower);
	const auto channelId = ChannelId(
		params.value(u"channel"_q).toULongLong());
	const auto msgId = params.value(u"post"_q).toInt();
	const auto commentParam = params.value(u"comment"_q);
	const auto commentId = commentParam.toInt();
	const auto topicParam = params.value(u"topic"_q);
	const auto topicId = topicParam.toInt();
	const auto threadParam = params.value(u"thread"_q);
	const auto threadId = topicId ? topicId : threadParam.toInt();
	const auto pollOption = PollOptionFromLink(
		params.value(u"option"_q));
	if (!channelId || (msgId && !IsServerMsgId(msgId))) {
		return false;
	}
	const auto my = context.value<ClickHandlerContext>();
	controller->showPeerByLink(Window::PeerByLinkInfo{
		.usernameOrId = channelId,
		.messageId = msgId,
		.pollOption = pollOption,
		.sharedMediaTab = ParseSharedMediaType(params.value(u"tab"_q)),
		.sidebar = SidebarRequested(params),
		.videoTimestamp = VideoTimestampParam(params),
		.repliesInfo = commentId
			? Window::RepliesByLinkInfo{
				Window::CommentId{ commentId }
			}
			: threadId
			? Window::RepliesByLinkInfo{
				Window::ThreadId{ threadId }
			}
			: Window::RepliesByLinkInfo{ v::null },
		.clickFromMessageId = my.itemId,
		.clickFromBotWebviewContext = my.botWebviewContext,
	});
	controller->window().activate();
	return true;
}

bool HandleUnknown(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	const auto request = match->captured(1);
	const auto callback = crl::guard(controller, [=](
			TextWithEntities message,
			bool updateRequired) {
		if (updateRequired) {
			const auto callback = [=](Fn<void()> &&close) {
				Core::UpdateApplication();
				close();
			};
			controller->show(Ui::MakeConfirmBox({
				.text = message,
				.confirmed = callback,
				.confirmText = tr::lng_menu_update(),
			}));
		} else {
			controller->show(Ui::MakeInformBox(message));
		}
	});
	controller->session().api().requestDeepLinkInfo(request, callback);
	return true;
}

bool OpenMediaTimestamp(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	const auto position = match->captured(2).toInt();
	if (position < 0) {
		return false;
	}
	const auto base = match->captured(1);
	if (base.startsWith(u"doc"_q)) {
		const auto parts = base.mid(3).split('_');
		const auto documentId = parts.value(0).toULongLong();
		const auto itemId = FullMsgId(
			PeerId(parts.value(1).toULongLong()),
			MsgId(parts.value(2).toLongLong()));
		const auto session = &controller->session();
		const auto document = session->data().document(documentId);
		const auto context = session->data().message(itemId);
		const auto time = position * crl::time(1000);
		if (document->isVideoFile()) {
			controller->window().openInMediaView(Media::View::OpenRequest(
				controller,
				document,
				context,
				context ? context->topicRootId() : MsgId(0),
				context ? context->sublistPeerId() : PeerId(0),
				false,
				time,
				false,
				true));
		} else if (document->isSong() || document->isVoiceMessage()) {
			session->local().setMediaLastPlaybackPosition(documentId, time);
			Media::Player::instance()->play({ document, itemId });
		}
		return true;
	}
	return false;
}

bool ShowInviteLink(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	const auto base64link = match->captured(1).toLatin1();
	const auto link = QString::fromUtf8(QByteArray::fromBase64(base64link));
	if (link.isEmpty()) {
		return false;
	}
	QGuiApplication::clipboard()->setText(link);
	controller->showToast({
		.text = { tr::lng_group_invite_copied(tr::now) },
		.iconLottie = u"toast/voip_invite"_q,
		.iconLottieSize = st::toastLottieIconSize,
	});
	return true;
}

bool CopyPeerId(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	TextUtilities::SetClipboardText({ match->captured(1) });
	if (controller) {
		controller->showToast({
			.text = { u"ID copied to clipboard."_q },
			.iconLottie = u"toast/copy"_q,
			.iconLottieSize = st::toastLottieIconSize,
		});
	}
	return true;
}

bool ShowSearchTagsPromo(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	ShowPremiumPreviewBox(controller, PremiumFeature::TagsForMessages);
	return true;
}

bool ShowEditBirthday(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	} else if (controller->showFrozenError()) {
		return true;
	}

	const auto captured = match->captured(1);
	if (captured.startsWith(u":suggest:"_q)) {
		const auto userIdStr = captured.mid(9); // Skip ":suggest:"
		const auto userId = UserId(userIdStr.toULongLong());
		if (!userId) {
			return false;
		}

		const auto targetUser
			= controller->session().data().userLoaded(userId);
		if (!targetUser) {
			return false;
		}

		const auto save = [=](Data::Birthday result) {
			using BFlag = MTPDbirthday::Flag;
			controller->session().api().request(MTPusers_SuggestBirthday(
				targetUser->inputUser(),
				MTP_birthday(
					MTP_flags(result.year() ? BFlag::f_year : BFlag()),
					MTP_int(result.day()),
					MTP_int(result.month()),
					MTP_int(result.year()))
			)).done(crl::guard(controller, [=] {
				controller->showPeerHistory(targetUser);
				controller->showToast(
					tr::lng_settings_birthday_suggested(
						tr::now,
						lt_user,
						targetUser->name()));
			})).fail(crl::guard(controller, [=](const MTP::Error &error) {
				const auto type = error.type();
				controller->showToast(type.startsWith(u"FLOOD_WAIT_"_q)
					? tr::lng_flood_error(tr::now)
					: (u"Error: "_q + error.type()));
			})).handleFloodErrors().send();
		};

		controller->show(Box([=](not_null<Ui::GenericBox*> box) {
			box->setTitle(tr::lng_suggest_birthday_box_title(
				lt_user,
				Info::Profile::NameValue(targetUser)));
			Ui::EditBirthdayBox(
				box,
				Data::Birthday(),
				save,
				Ui::EditBirthdayType::Suggest);
		}));
		return true;
	}

	const auto user = controller->session().user();
	const auto save = [=](Data::Birthday result) {
		user->setBirthday(result);

		using Flag = MTPaccount_UpdateBirthday::Flag;
		using BFlag = MTPDbirthday::Flag;
		user->session().api().request(MTPaccount_UpdateBirthday(
			MTP_flags(result ? Flag::f_birthday : Flag()),
			MTP_birthday(
				MTP_flags(result.year() ? BFlag::f_year : BFlag()),
				MTP_int(result.day()),
				MTP_int(result.month()),
				MTP_int(result.year()))
		)).done(crl::guard(controller, [=] {
			controller->showToast(tr::lng_settings_birthday_saved(tr::now));
		})).fail(crl::guard(controller, [=](const MTP::Error &error) {
			const auto type = error.type();
			controller->showToast(type.startsWith(u"FLOOD_WAIT_"_q)
				? tr::lng_flood_error(tr::now)
				: (u"Error: "_q + error.type()));
		})).handleFloodErrors().send();
	};
	if (captured.startsWith(u":suggestion_"_q)) {
		const auto suggested = Data::Birthday::FromSerialized(
			captured.mid(u":suggestion_"_q.size()).toInt());
		controller->show(Box(
			Ui::EditBirthdayBox,
			suggested,
			save,
			Ui::EditBirthdayType::ConfirmSuggestion));
	} else if (captured.isEmpty()) {
		controller->show(Box(
			Ui::EditBirthdayBox,
			user->birthday(),
			save,
			Ui::EditBirthdayType::Edit));
	} else {
		controller->show(Box([=](not_null<Ui::GenericBox*> box) {
			Ui::EditBirthdayBox(box, user->birthday(), save);

			const auto container = box->verticalLayout();
			const auto session = &user->session();
			const auto key = Api::UserPrivacy::Key::Birthday;
			session->api().userPrivacy().reload(key);
			auto isExactlyContacts = session->api().userPrivacy().value(
				key
			) | rpl::map([=](const Api::UserPrivacy::Rule &value) {
				return (value.option == Api::UserPrivacy::Option::Contacts)
					&& value.always.peers.empty()
					&& !value.always.premiums
					&& value.never.peers.empty();
			}) | rpl::distinct_until_changed();
			Ui::AddSkip(container);
			const auto link = u"internal:edit_privacy_birthday:from_box"_q;
			Ui::AddDividerText(container, rpl::conditional(
				std::move(isExactlyContacts),
				tr::lng_settings_birthday_contacts(
					lt_link,
					tr::lng_settings_birthday_contacts_link(tr::url(link)),
					tr::marked),
				tr::lng_settings_birthday_about(
					lt_link,
					tr::lng_settings_birthday_about_link(tr::url(link)),
					tr::marked)));
		}));

	}
	return true;
}

bool ShowEditBirthdayPrivacy(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	const auto isFromBox = !match->captured(1).isEmpty();
	auto syncLifetime = controller->session().api().userPrivacy().value(
		Api::UserPrivacy::Key::Birthday
	) | rpl::take(
		1
	) | rpl::on_next([=](const Api::UserPrivacy::Rule &value) {
		if (isFromBox) {
			using namespace ::Settings;
			class Controller final : public BirthdayPrivacyController {
				object_ptr<Ui::RpWidget> setupAboveWidget(
					not_null<Window::SessionController*> controller,
					not_null<QWidget*> parent,
					rpl::producer<Option> optionValue,
					not_null<QWidget*> outerContainer) override {
					return { nullptr };
				}
			};
			controller->show(Box<EditPrivacyBox>(
				controller,
				std::make_unique<Controller>(),
				value));
			return;
		}
		controller->show(Box<EditPrivacyBox>(
			controller,
			std::make_unique<::Settings::BirthdayPrivacyController>(),
			value));
	});
	return true;
}

bool ShowEditPersonalChannel(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	} else if (controller->showFrozenError()) {
		return true;
	}
	const auto maybePeerId = match->captured(1);
	const auto maybeRemove = match->captured(2);

	if (!maybePeerId.isEmpty()) {
		if (const auto peerId = PeerId(maybePeerId.toULongLong())) {
			if (const auto peer = controller->session().data().peer(peerId)) {
				if (const auto channel = peer->asChannel()) {
					SavePersonalChannel(controller, channel);
					return true;
				}
			}
		}
	} else if (!maybeRemove.isEmpty()) {
		SavePersonalChannel(controller, nullptr);
		return true;
	}

	auto listController = std::make_unique<PersonalChannelController>(
		controller);
	const auto rawController = listController.get();
	auto initBox = [=](not_null<PeerListBox*> box) {
		box->setTitle(tr::lng_settings_channel_label());
		box->addButton(tr::lng_box_done(), [=] {
			box->closeBox();
		});

		const auto save = [=](ChannelData *channel) {
			SavePersonalChannel(controller, channel);
			box->closeBox();
		};

		rawController->chosen(
		) | rpl::on_next([=](not_null<ChannelData*> channel) {
			save(channel);
		}, box->lifetime());

		if (controller->session().user()->personalChannelId()) {
			box->addLeftButton(tr::lng_settings_channel_remove(), [=] {
				save(nullptr);
			});
		}
	};
	controller->show(Box<PeerListBox>(
		std::move(listController),
		std::move(initBox)));
	return true;
}

bool ShowCollectiblePhone(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	const auto phone = match->captured(1);
	const auto peerId = PeerId(match->captured(2).toULongLong());
	controller->resolveCollectible(
		peerId,
		phone.startsWith('+') ? phone : '+' + phone);
	return true;
}

bool ShowCollectibleUsername(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	const auto username = match->captured(1);
	const auto peerId = PeerId(match->captured(2).toULongLong());
	const auto weak = base::make_weak(controller);
	controller->resolveCollectible(peerId, username, [=](const QString &e) {
		if (e == u"COLLECTIBLE_NOT_FOUND"_q) {
			if (const auto strong = weak.get()) {
				TextUtilities::SetClipboardText({
					strong->session().createInternalLinkFull(username)
				});
				strong->showToast({
					.text = { tr::lng_username_copied(tr::now) },
					.iconLottie = u"toast/voip_invite"_q,
					.iconLottieSize = st::toastLottieIconSize,
				});
			}
		}
	});
	return true;
}

bool CopyUsernameLink(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	const auto username = match->captured(1);
	TextUtilities::SetClipboardText({
		controller->session().createInternalLinkFull(username)
	});
	controller->showToast({
		.text = { tr::lng_username_copied(tr::now) },
		.iconLottie = u"toast/voip_invite"_q,
		.iconLottieSize = st::toastLottieIconSize,
	});
	return true;
}

bool CopyUsername(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	const auto username = match->captured(1);
	TextUtilities::SetClipboardText({ '@' + username });
	controller->showToast({
		.text = { tr::lng_username_text_copied(tr::now) },
		.iconLottie = u"toast/copy"_q,
		.iconLottieSize = st::toastLottieIconSize,
	});
	return true;
}

bool EditPaidMessagesFee(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	const auto peerId = PeerId(match->captured(1).toULongLong());
	if (const auto id = peerToChannel(peerId)) {
		const auto channel = controller->session().data().channelLoaded(id);
		if (channel && channel->canEditPermissions()) {
			ShowEditChatPermissions(controller, channel);
		}
	} else {
		controller->show(Box(EditMessagesPrivacyBox, controller, QString()));
	}
	return true;
}

bool ShowCommonGroups(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	const auto peerId = PeerId(match->captured(1).toULongLong());
	if (const auto id = peerToUser(peerId)) {
		const auto user = controller->session().data().userLoaded(id);
		if (user) {
			controller->showSection(
				std::make_shared<Info::Memento>(
					user,
					Info::Section::Type::CommonGroups));
		}
	}
	return true;
}

bool EditPeer(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	const auto peerId = PeerId(match->captured(1).toULongLong());
	if (const auto peer = controller->session().data().peerLoaded(peerId)) {
		controller->showEditPeerBox(peer);
	}
	return true;
}

bool ShowStarsExamples(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	controller->show(Dialogs::StarsExamplesBox(controller));
	return true;
}

bool ShowPopularAppsAbout(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	controller->show(Dialogs::PopularAppsAboutBox(controller));
	return true;
}

void ExportTestChatTheme(
		not_null<Window::SessionController*> controller,
		not_null<const Data::CloudTheme*> theme) {
	const auto session = &controller->session();
	const auto show = controller->uiShow();
	const auto inputSettings = [&](Data::CloudThemeType type)
	-> std::optional<MTPInputThemeSettings> {
		const auto i = theme->settings.find(type);
		if (i == end(theme->settings)) {
			show->showToast(u"Something went wrong :("_q);
			return std::nullopt;
		}
		const auto &fields = i->second;
		if (!fields.paper
			|| !fields.paper->isPattern()
			|| fields.paper->backgroundColors().empty()
			|| !fields.paper->hasShareUrl()) {
			show->showToast(u"Something went wrong :("_q);
			return std::nullopt;
		}
		const auto &bg = fields.paper->backgroundColors();
		const auto url = fields.paper->shareUrl(&show->session());
		const auto from = url.indexOf("bg/");
		const auto till = url.indexOf("?");
		if (from < 0 || till <= from) {
			show->showToast(u"Bad WallPaper link: "_q + url);
			return std::nullopt;
		}

		using Setting = MTPDinputThemeSettings::Flag;
		using Paper = MTPDwallPaperSettings::Flag;
		const auto color = [](const QColor &color) {
			const auto red = color.red();
			const auto green = color.green();
			const auto blue = color.blue();
			return int(((uint32(red) & 0xFFU) << 16)
				| ((uint32(green) & 0xFFU) << 8)
				| (uint32(blue) & 0xFFU));
		};
		const auto colors = [&](const std::vector<QColor> &colors) {
			auto result = QVector<MTPint>();
			result.reserve(colors.size());
			for (const auto &single : colors) {
				result.push_back(MTP_int(color(single)));
			}
			return result;
		};
		const auto slug = url.mid(from + 3, till - from - 3);
		const auto settings = Setting::f_wallpaper
			| Setting::f_wallpaper_settings
			| (fields.outgoingAccentColor
				? Setting::f_outbox_accent_color
				: Setting(0))
			| (!fields.outgoingMessagesColors.empty()
				? Setting::f_message_colors
				: Setting(0));
		const auto papers = Paper::f_background_color
			| Paper::f_intensity
			| (bg.size() > 1
				? Paper::f_second_background_color
				: Paper(0))
			| (bg.size() > 2
				? Paper::f_third_background_color
				: Paper(0))
			| (bg.size() > 3
				? Paper::f_fourth_background_color
				: Paper(0));
		return MTP_inputThemeSettings(
			MTP_flags(settings),
			((type == Data::CloudThemeType::Dark)
				? MTP_baseThemeTinted()
				: MTP_baseThemeClassic()),
			MTP_int(color(fields.accentColor)),
			MTP_int(color(fields.outgoingAccentColor.value_or(
				Qt::black))),
			MTP_vector<MTPint>(colors(fields.outgoingMessagesColors)),
			MTP_inputWallPaperSlug(MTP_string(slug)),
			MTP_wallPaperSettings(
				MTP_flags(papers),
				MTP_int(color(bg[0])),
				MTP_int(color(bg.size() > 1 ? bg[1] : Qt::black)),
				MTP_int(color(bg.size() > 2 ? bg[2] : Qt::black)),
				MTP_int(color(bg.size() > 3 ? bg[3] : Qt::black)),
				MTP_int(fields.paper->patternIntensity()),
				MTP_int(0), // rotation
				MTPstring())); // emoticon
	};
	const auto light = inputSettings(Data::CloudThemeType::Light);
	if (!light) {
		return;
	}
	const auto dark = inputSettings(Data::CloudThemeType::Dark);
	if (!dark) {
		return;
	}
	session->api().request(MTPaccount_CreateTheme(
		MTP_flags(MTPaccount_CreateTheme::Flag::f_settings),
		MTP_string(Window::Theme::GenerateSlug()),
		MTP_string(theme->title + " Desktop"),
		MTPInputDocument(),
		MTP_vector<MTPInputThemeSettings>(QVector<MTPInputThemeSettings>{
			*light,
			*dark,
		})
	)).done([=](const MTPTheme &result) {
		const auto slug = Data::CloudTheme::Parse(session, result, true).slug;
		QGuiApplication::clipboard()->setText(
			session->createInternalLinkFull("addtheme/" + slug));
		show->showToast({
			.text = { tr::lng_background_link_copied(tr::now) },
			.iconLottie = u"toast/voip_invite"_q,
			.iconLottieSize = st::toastLottieIconSize,
		});
	}).fail([=](const MTP::Error &error) {
		show->showToast(u"Error: "_q + error.type());
	}).send();
}

bool ResolveTestChatTheme(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	const auto params = url_parse_params(
		match->captured(1),
		qthelp::UrlParamNameTransform::ToLower);
	if (const auto history = controller->activeChatCurrent().history()) {
		controller->clearCachedChatThemes();
		const auto owner = &history->owner();
		const auto theme = owner->cloudThemes().updateThemeFromLink(
			history->peer->themeToken(),
			params);
		if (theme) {
			if (!params["export"].isEmpty()) {
				ExportTestChatTheme(controller, &*theme);
			}
			const auto recache = [&](Data::CloudThemeType type) {
				[[maybe_unused]] auto value = theme->settings.contains(type)
					? controller->cachedChatThemeValue(
						*theme,
						Data::WallPaper(0),
						type)
					: nullptr;
			};
			recache(Data::CloudThemeType::Dark);
			recache(Data::CloudThemeType::Light);
		}
	}
	return true;
}

bool ResolveInvoice(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	const auto params = url_parse_params(
		match->captured(1),
		qthelp::UrlParamNameTransform::ToLower);
	const auto slug = params.value(u"slug"_q);
	if (slug.isEmpty()) {
		return false;
	}
	const auto window = &controller->window();
	Payments::CheckoutProcess::Start(
		&controller->session(),
		slug,
		crl::guard(window, [=](auto) { window->activate(); }),
		Payments::ProcessNonPanelPaymentFormFactory(controller));
	return true;
}

bool ResolvePremiumOffer(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	const auto params = url_parse_params(
		match->captured(1).mid(1),
		qthelp::UrlParamNameTransform::ToLower);
	const auto refAddition = params.value(u"ref"_q);
	const auto ref = "deeplink"
		+ (refAddition.isEmpty() ? QString() : '_' + refAddition);
	::Settings::ShowPremium(controller, ref);
	controller->window().activate();
	return true;
}

[[nodiscard]] QString GetPremiumSource(const QString &ref) {
	const auto lower = ref.toLower();
	const auto allowed = [](QChar ch) {
		return (ch >= 'a' && ch <= 'z')
			|| (ch >= '0' && ch <= '9')
			|| (ch == '_');
	};
	const auto valid = !lower.isEmpty()
		&& (lower.size() <= kGetPremiumRefMaxLength)
		&& ranges::all_of(lower, allowed);
	return valid ? (u"tme_getpremium_"_q + lower) : u"tme_getpremium"_q;
}

bool ResolveGetPremium(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	const auto params = url_parse_params(
		match->captured(1).mid(1),
		qthelp::UrlParamNameTransform::ToLower);
	::Settings::ShowPremium(
		controller,
		GetPremiumSource(params.value(u"ref"_q)));
	controller->window().activate();
	return true;
}

[[nodiscard]] QString GetPremiumLocalUrl(QStringView query) {
	const auto hash = query.indexOf('#');
	const auto path = (hash >= 0) ? query.left(hash) : query;
	const auto question = path.indexOf('?');
	const auto ref = (question >= 0)
		? url_parse_params(
			path.mid(question + 1).toString(),
			qthelp::UrlParamNameTransform::ToLower).value(u"ref"_q)
		: QString();
	// internal:, so no external tg:// link can report this source.
	return kGetPremiumLocal.utf16()
		+ (ref.isEmpty() ? QString() : (u"?ref="_q + qthelp::url_encode(ref)));
}

bool ResolvePremiumMultigift(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	Ui::ChooseStarGiftRecipient(controller);
	controller->window().activate();
	return true;
}

bool ResolveLoginCode(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	const auto loginCode = match->captured(2);
	const auto &domain = Core::App().domain();
	if (loginCode.isEmpty() || (!controller && !domain.started())) {
		return false;
	};
	(controller
		? controller->session().account()
		: domain.active()).handleLoginCode(loginCode);
	if (controller) {
		controller->window().activate();
	} else if (const auto window = Core::App().activeWindow()) {
		window->activate();
	}
	return true;
}

bool ResolveBoost(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	const auto params = url_parse_params(
		match->captured(1),
		qthelp::UrlParamNameTransform::ToLower);
	const auto domainParam = params.value(u"domain"_q);
	const auto channelParam = params.contains(u"c"_q)
		? params.value(u"c"_q)
		: params.value(u"channel"_q);

	const auto myContext = context.value<ClickHandlerContext>();
	controller->window().activate();
	controller->showPeerByLink(Window::PeerByLinkInfo{
		.usernameOrId = (!domainParam.isEmpty()
			? std::variant<QString, ChannelId>(domainParam)
			: ChannelId(BareId(channelParam.toULongLong()))),
		.resolveType = Window::ResolveType::Boost,
		.clickFromMessageId = myContext.itemId,
	});
	return true;
}

bool ResolveTopUp(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	const auto params = url_parse_params(
		match->captured(1),
		qthelp::UrlParamNameTransform::ToLower);
	const auto amount = std::clamp(
		params.value(u"balance"_q).toULongLong(),
		qulonglong(1),
		qulonglong(1'000'000));
	const auto purpose = params.value(u"purpose"_q);
	const auto weak = base::make_weak(controller);
	const auto done = [=](::Settings::SmallBalanceResult result) {
		if (result == ::Settings::SmallBalanceResult::Already) {
			if (const auto strong = weak.get()) {
				const auto filter = [=](const auto &...) {
					strong->showSettings(::Settings::CreditsId());
					return false;
				};
				strong->showToast(Ui::Toast::Config{
					.text = tr::lng_credits_enough(
						tr::now,
						lt_link,
						tr::link(
							tr::bold(
								tr::lng_credits_enough_link(tr::now))),
						tr::rich),
					.filter = filter,
					.duration = 4 * crl::time(1000),
				});
			}
		}
	};
	::Settings::MaybeRequestBalanceIncrease(
		controller->uiShow(),
		amount,
		::Settings::SmallBalanceDeepLink{ .purpose = purpose },
		done);
	return true;
}


bool ResolveChatLink(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	const auto myContext = context.value<ClickHandlerContext>();
	const auto slug = match->captured(1);
	controller->window().activate();
	controller->showPeerByLink(Window::PeerByLinkInfo{
		.chatLinkSlug = match->captured(1),
		.clickFromMessageId = myContext.itemId,
		.clickFromBotWebviewContext = myContext.botWebviewContext,
	});
	return true;
}

bool ResolveUniqueGift(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	const auto slug = match->captured(1);
	if (slug.isEmpty()) {
		return false;
	}
	ResolveAndShowUniqueGift(controller->uiShow(), slug);
	return true;
}

bool ResolveGiftAuction(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	const auto slug = match->captured(1);
	if (slug.isEmpty()) {
		return false;
	}
	controller->showStarGiftAuction(slug);
	return true;
}

bool ResolveConferenceCall(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	const auto slug = match->captured(1);
	if (slug.isEmpty()) {
		return false;
	}
	const auto myContext = context.value<ClickHandlerContext>();
	controller->window().activate();
	controller->resolveConferenceCall(match->captured(1), myContext.itemId);
	return true;
}

bool ResolveStarsSettings(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	controller->showSettings(::Settings::CreditsId());
	controller->window().activate();
	return true;
}

bool ResolveTonSettings(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	controller->showSettings(::Settings::CurrencyId());
	controller->window().activate();
	return true;
}

bool ResolveSendGrams(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	const auto params = url_parse_params(
		match->captured(1).mid(1),
		qthelp::UrlParamNameTransform::ToLower);
	const auto query = Wallet::TonConnectStartParamQuery(
		params.value(u"startapp"_q));
	if (query) {
		return OpenTonConnectQuery(controller, *query, context);
	}
	Wallet::OpenSendGramsLink(
		controller,
		params.value(u"to"_q),
		params.value(u"amount"_q));
	return true;
}

bool ResolveOAuth(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	const auto params = url_parse_params(
		match->captured(1),
		qthelp::UrlParamNameTransform::ToLower);
	const auto token = params.value(u"token"_q);
	if (token.isEmpty()) {
		return false;
	}
	UrlAuthBox::ActivateUrl(
		controller->uiShow(),
		&controller->session(),
		u"tg://oauth?token="_q + qthelp::url_encode(token),
		context);
	return true;
}

} // namespace

bool TryRouterForLocalUrl(
		Window::SessionController *controller,
		const QString &command,
		const QVariant &context) {
	return DeepLinks::Router::Instance().tryHandle(
		controller,
		command,
		context.value<ClickHandlerContext>().preview);
}

bool ShowExdPlugin(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller || !Exd::Plugins::Started()) {
		return false;
	}
	Exd::Plugins::ShowPluginSettings(controller, match->captured(1));
	return true;
}

bool ShowExdFeed(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	Exd::ShowChannelFeed(controller);
	return true;
}

bool ShowExdWelcome(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	Exd::ShowWelcomeBox(controller);
	return true;
}

bool ShowExdAiChat(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	Exd::ShowAiChat(controller);
	return true;
}

bool ShowExdSupport(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	::Settings::ShowExdSupportBox(controller);
	return true;
}

bool ShowExdUpdate(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	Exd::ShowUpdateBox(controller);
	return true;
}

bool ShowExdTestBox(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!QFile::exists(cWorkingDir() + u"exd_test.enable"_q)) {
		return false;
	}
	if (!controller) {
		const auto kind = match->captured(1);
		const auto window = QApplication::activeWindow()
			? QApplication::activeWindow()
			: Core::App().activePrimaryWindow()
			? Core::App().activePrimaryWindow()->widget().get()
			: nullptr;
		if (!window) {
			return false;
		} else if (kind == u"intro"_q) {
			for (const auto widget : window->findChildren<QWidget*>()) {
				if (const auto intro = dynamic_cast<Intro::Widget*>(widget)) {
					intro->exdTestStep(match->captured(3).toInt());
					return true;
				}
			}
		} else if (kind == u"grab"_q) {
			const auto folder = cWorkingDir() + u"tdata/exd_test/"_q;
			QDir().mkpath(folder);
			window->grab().save(folder + u"grab.png"_q);
			return true;
		}
		return false;
	}
	if (match->captured(1) == u"perm"_q
		&& !match->captured(3).isEmpty()) {
		const auto index = match->captured(3).toInt();
		const auto path = cWorkingDir()
			+ u"tdata/plugins/plugins/word_counter.plugin"_q;
		if (index == 1) {
			Exd::Plugins::ShowPortedPlugins(controller);
		} else if (index == 2) {
			Exd::Plugins::RunGuard(controller, path, QString());
		} else if (index == 3) {
			const auto self = controller->session().user();
			controller->session().api().request(MTPmessages_Search(
				MTP_flags(0),
				self->input(),
				MTP_string(),
				MTP_inputPeerEmpty(),
				MTPInputPeer(),
				MTPVector<MTPReaction>(),
				MTPint(),
				MTP_inputMessagesFilterMusic(),
				MTP_int(0),
				MTP_int(0),
				MTP_int(0),
				MTP_int(0),
				MTP_int(1),
				MTP_int(0),
				MTP_int(0),
				MTP_long(0)
			)).done([=](const MTPmessages_Messages &result) {
				result.match([](const MTPDmessages_messagesNotModified &) {
				}, [&](const auto &data) {
					auto &owner = self->owner();
					owner.processUsers(data.vusers());
					owner.processChats(data.vchats());
					for (const auto &message : data.vmessages().v) {
						const auto item = owner.addNewMessage(
							message,
							MessageFlags(),
							NewMessageType::Existing);
						const auto media = item ? item->media() : nullptr;
						const auto document = media
							? media->document()
							: nullptr;
						if (document) {
							Media::Player::instance()->play(
								AudioMsgId(document, item->fullId()));
							Media::Player::instance()->pause(
								AudioMsgId::Type::Song);
						}
					}
				});
			}).send();
		} else if (index == 4) {
			Window::Theme::ToggleNightMode();
			Window::Theme::KeepApplied();
		} else if (index == 5) {
			Exd::Config::Instance().setBool(
				u"feed_wide_posts"_q,
				match->captured(4).toInt() != 0);
		}
		return true;
	}
	if (match->captured(1) == u"perm"_q) {
		const auto id = [&] {
			for (const auto &entry : Exd::Plugins::Call(u"list"_q).toArray()) {
				return entry.toObject().value(u"id"_q).toString();
			}
			return QString();
		}();
		Exd::Plugins::ShowPermissionAlert(controller, QJsonObject{
			{ u"message"_q, tr::lng_exd_perm_request_about(tr::now) },
			{ u"exd"_q, QJsonObject{
				{ u"kind"_q, u"net"_q },
				{ u"plugin"_q, id },
				{ u"target"_q, u"example.com"_q },
			} },
			{ u"buttons"_q, QJsonArray{
				QJsonObject{ { u"which"_q, -1 }, { u"text"_q, tr::lng_box_yes(tr::now) } },
				QJsonObject{ { u"which"_q, -2 }, { u"text"_q, tr::lng_cancel(tr::now) } },
			} },
		}, [](QJsonValue) {});
		return true;
	}
	if (match->captured(1) == u"do"_q) {
		Exd::TestScript::Run(controller);
		return true;
	}
	if (match->captured(1) == u"profile"_q) {
		controller->showSection(
			Info::Stories::MakeMyProfile(controller->session().user()));
		return true;
	} else if (match->captured(1) == u"player"_q) {
		if (const auto history = controller->activeChatCurrent().history()) {
			for (const auto &block : history->blocks) {
				for (const auto &view : block->messages) {
					const auto item = view->data();
					const auto media = item->media();
					const auto document = media ? media->document() : nullptr;
					if (document && document->isSong()) {
						Media::Player::instance()->play(
							AudioMsgId(document, item->fullId()));
						if (match->captured(3).isEmpty()) {
							Exd::FullPlayer::Show(controller);
						}
						return true;
					}
				}
			}
		}
		Exd::FullPlayer::Show(controller);
		return true;
	} else if (match->captured(1) == u"screens"_q) {
		const auto index = match->captured(3).toInt();
		const auto self = controller->session().user();
		if (index == 0) {
			controller->show(
				Box<Ui::Emoji::ManageSetsBox>(&controller->session()));
		} else if (index == 1) {
			const auto preview = [] {
				const auto ratio = style::DevicePixelRatio();
				auto result = QImage(
					QSize(st::boxWidth, st::boxWidth) * ratio,
					QImage::Format_ARGB32_Premultiplied);
				result.setDevicePixelRatio(ratio);
				result.fill(st::windowBgOver->c);
				return result;
			};
			controller->show(Box(
				Ui::ChooseFontBox,
				Fn<QImage()>(preview),
				QString(),
				Fn<void(QString)>([](QString) {})));
		} else if (index == 2) {
			controller->show(Box([](not_null<Ui::GenericBox*> box) {
				using Row = Giveaway::GiveawayTypeRow;
				using Type = Row::Type;
				box->setTitle(rpl::single(u"Giveaway"_q));
				const auto inner = box->verticalLayout();
				const auto group = std::make_shared<Ui::RadioenumGroup<Type>>(
					Type::Random);
				for (const auto type : { Type::Random, Type::SpecificUsers }) {
					inner->add(object_ptr<Row>(
						inner,
						type,
						rpl::single(u"Subtitle"_q),
						false))->addRadio(group);
				}
				box->addButton(tr::lng_close(), [=] { box->closeBox(); });
			}));
		} else if (index == 3) {
			ShowStoryDraftsBox(controller);
		} else if (index == 4) {
			controller->show(ChooseStoryPostAsBox({
				.controller = controller,
				.peers = { self },
				.selected = self,
				.done = [](not_null<PeerData*>) {},
			}));
		} else if (index == 5) {
			controller->show(Box([](not_null<Ui::GenericBox*> box) {
				box->setTitle(rpl::single(u"Passport"_q));
				const auto inner = box->verticalLayout();
				for (auto i = 0; i != 4; ++i) {
					inner->add(object_ptr<Passport::Ui::FormRow>(
						inner))->updateContent(
							u"Document %1"_q.arg(i + 1),
							u"Description"_q,
							(i == 1),
							(i == 2),
							anim::type::instant);
				}
				box->addButton(tr::lng_close(), [=] { box->closeBox(); });
			}));
		} else if (index == 6) {
			const auto window = controller->widget()->window();
			for (const auto widget : window->findChildren<QWidget*>()) {
				const auto field = dynamic_cast<Ui::InputField*>(widget);
				if (field && field->isVisible()
					&& field->mapTo(window, QPoint()).y()
						> window->height() / 2) {
					const auto fill = match->captured(4).toInt() == 1;
					field->setTextWithTags({ fill
						? (u"123456789:AAH"_q + QString(32, QChar('x')))
						: QString() });
					break;
				}
			}
		} else if (index == 7) {
			Exd::Config::Instance().setBool(
				u"exd_paste_guard"_q,
				match->captured(4).toInt() == 1);
		} else if (index == 8) {
			controller->showToast(Api::FormatReadDate(
				base::unixtime::now(),
				QDateTime::currentDateTime()));
		}
		return true;
	} else if (match->captured(1) == u"conf"_q) {
		const auto action = match->captured(3).toInt();
		auto &calls = Core::App().calls();
		const auto log = [](const QString &line) {
			auto file = QFile(cWorkingDir() + u"exd_conf.log"_q);
			if (file.open(QIODevice::Append)) {
				file.write((QTime::currentTime().toString(u"HH:mm:ss.zzz "_q)
					+ line
					+ u"\n"_q).toUtf8());
			}
		};
		if (action == 0) {
			if (!calls.inCall() && !calls.inGroupCall()) {
				log(u"start"_q);
				calls.startOrJoinConferenceCall({
					.show = controller->uiShow(),
					.muted = true,
				});
			}
			return true;
		}
		const auto call = calls.currentGroupCall();
		if (!call) {
			log(u"no call"_q);
			return true;
		}
		if (action == 1) {
			log(u"state=%1 instance=%2 muted=%3 camera=%4 screen=%5 frames=%6"_q
				.arg(int(call->state()))
				.arg(int(call->instanceState()))
				.arg(int(call->muted()))
				.arg(call->isSharingCamera() ? 1 : 0)
				.arg(call->isSharingScreen() ? 1 : 0)
				.arg(call->hasVideoWithFrames() ? 1 : 0));
		} else if (action == 2) {
			auto best = (QWidget*)nullptr;
			for (const auto widget : QApplication::topLevelWidgets()) {
				if (widget->isVisible()
					&& !widget->isMinimized()
					&& (!best || widget->width() * widget->height()
						> best->width() * best->height())) {
					best = widget;
				}
			}
			if (best) {
				const auto id = u"desktop_capturer_window_%1"_q.arg(
					qulonglong(best->winId()));
				log(u"share "_q + id);
				call->toggleScreenSharing(id);
			}
		} else if (action == 3) {
			log(u"unshare"_q);
			call->toggleScreenSharing(std::nullopt);
		} else if (action == 4) {
			log(u"hangup"_q);
			call->hangup();
		}
		return true;
	} else if (match->captured(1) == u"gift"_q) {
		Ui::ChooseStarGiftRecipient(controller);
		return true;
	} else if (match->captured(1) == u"country"_q) {
		controller->show(Box<Ui::CountrySelectBox>());
		return true;
	} else if (match->captured(1) == u"third"_q) {
		auto &columns = controller->columns();
		columns.setThirdSectionInfoEnabled(
			!columns.thirdSectionInfoEnabled());
		return true;
	} else if (match->captured(1) == u"menu"_q) {
		controller->widget()->showMainMenu();
		return true;
	} else if (match->captured(1) == u"esc"_q) {
		controller->hideLayer(anim::type::instant);
		controller->window().hideSettingsAndLayer();
		return true;
	} else if (match->captured(1) == u"newwin"_q) {
		const auto index = match->captured(3).toInt();
		auto peer = (PeerData*)controller->session().user().get();
		auto i = 0;
		for (const auto &row : controller->session().data().chatsList()->indexed()->all()) {
			if (const auto history = row->history()) {
				if (++i == index) {
					peer = history->peer;
					break;
				}
			}
		}
		LOG(("ExdTest: newwin index=%1 peer=%2 name=%3").arg(index).arg(peer->id.value).arg(peer->name()));
		controller->showInNewWindow(Window::SeparateId(not_null<PeerData*>(peer)));
		return true;
	} else if (match->captured(1) == u"plugins"_q) {
		Exd::Plugins::ShowPluginsWindow(controller);
		return true;
	} else if (match->captured(1) == u"shot"_q) {
		const auto history = controller->activeChatCurrent().history();
		if (!history) {
			return false;
		}
		auto ids = MessageIdsList();
		for (const auto &block : ranges::views::reverse(history->blocks)) {
			for (const auto &view : ranges::views::reverse(block->messages)) {
				if (ids.size() < (match->captured(3).isEmpty() ? 3 : match->captured(3).toInt())
					&& !view->data()->isService()) {
					ids.insert(ids.begin(), view->data()->fullId());
				}
			}
		}
		AyuFeatures::MessageShot::Show(controller, ids);
		return true;
	} else if (match->captured(1) == u"kpm"_q) {
		qApp->setProperty("exd_open_kpm", true);
		Exd::Plugins::ShowPluginsWindow(controller);
		return true;
	} else if (match->captured(1) == u"pwresize"_q) {
		const auto window = controller->widget()->window();
		window->showNormal();
		window->resize(900, 700);
		const auto weak = base::make_weak(controller);
		base::call_delayed(800, [=] {
			if (const auto strong = weak.get()) {
				Exd::Plugins::ShowPluginsWindow(strong);
			}
		});
		base::call_delayed(2500, [=] {
			window->showMaximized();
		});
		base::call_delayed(4500, [=] {
			auto lines = QStringList();
			const auto dump = [&](const auto &self, QWidget *w, int depth) -> void {
				if (!w || depth > 7) {
					return;
				}
				const auto g = w->geometry();
				lines.push_back(QString(depth * 2, ' ')
					+ QString::fromLatin1(w->metaObject()->className())
					+ u" "_q + QString::number(g.x()) + ','
					+ QString::number(g.y()) + ' '
					+ QString::number(g.width()) + 'x'
					+ QString::number(g.height())
					+ (w->isVisible() ? QString() : u" hidden"_q));
				for (const auto child : w->findChildren<QWidget*>(
						QString(),
						Qt::FindDirectChildrenOnly)) {
					self(self, child, depth + 1);
				}
			};
			lines.push_back(u"window "_q
				+ QString::number(window->width()) + 'x'
				+ QString::number(window->height()));
			if (const auto root = window->findChild<QWidget*>(u"exd_plugins_root"_q)) {
				for (auto w = root; w; w = w->parentWidget()) {
					const auto g = w->geometry();
					lines.push_back(QString::fromLatin1(w->metaObject()->className())
						+ u" "_q + QString::number(g.x()) + ','
						+ QString::number(g.y()) + ' '
						+ QString::number(g.width()) + 'x'
						+ QString::number(g.height()));
				}
			} else {
				lines.push_back(u"no plugins root"_q);
			}
			auto f = QFile(u"exd_pwresize.txt"_q);
			if (f.open(QIODevice::WriteOnly)) {
				f.write(lines.join(QChar('\n')).toUtf8());
			}
		});
		return true;
	} else if (match->captured(1) == u"md3"_q) {
		Exd::Md3::ShowSettingsBox(controller);
		return true;
	} else if (match->captured(1) == u"close"_q) {
		controller->clearSectionStack();
		controller->showPeerHistory(
			PeerId(),
			Window::SectionShow::Way::ClearStack);
		return true;
	} else if (match->captured(1) == u"self"_q) {
		controller->showPeerHistory(
			controller->session().user(),
			Window::SectionShow::Way::ClearStack);
		return true;
	} else if (match->captured(1) == u"state"_q) {
		const auto focused = QApplication::focusWidget();
		LOG(("EXD_STATE: focus=%1 third=%2"
			).arg(focused ? QString::fromLatin1(focused->metaObject()->className()) : u"none"_q
			).arg(controller->columns().thirdSectionInfoEnabled() ? 1 : 0));
		return true;
	} else if (match->captured(1) == u"archive"_q) {
		if (const auto folder = controller->session().data().folderLoaded(
				Data::Folder::kId)) {
			controller->openFolder(folder);
		}
		return true;
	} else if (match->captured(1) == u"archiveread"_q) {
		if (const auto folder = controller->session().data().folderLoaded(
				Data::Folder::kId)) {
			for (const auto &row : folder->chatsList()->indexed()->all()) {
				if (const auto thread = row->key().thread()) {
					if (MarkAsReadMenu::IsUnreadThread(thread)) {
						MarkAsReadMenu::MarkAsReadThread(thread);
						break;
					}
				}
			}
		}
		return true;
	} else if (match->captured(1) == u"crash"_q) {
		*static_cast<volatile int*>(nullptr) = 0;
		return true;
	} else if (match->captured(1) == u"forward"_q) {
		const auto self = controller->session().user();
		const auto history = self->owner().history(self);
		auto ids = MessageIdsList();
		for (const auto &block : history->blocks) {
			for (const auto &view : block->messages) {
				ids.push_back(view->data()->fullId());
			}
		}
		if (!ids.empty()) {
			Window::ShowForwardMessagesBox(controller, { ids.back() });
		}
		return true;
	} else if (match->captured(1) == u"lmb"_q) {
		const auto window = controller->widget()->window();
		const auto point = QPoint(
			match->captured(3).toInt(),
			match->captured(4).toInt());
		base::call_delayed(300, window, [=] {
			const auto global = window->mapToGlobal(point);
			const auto target = QApplication::widgetAt(global);
			if (!target) {
				return;
			}
			const auto local = target->mapFromGlobal(global);
			auto move = QMouseEvent(
				QEvent::MouseMove,
				QPointF(local),
				QPointF(global),
				Qt::NoButton,
				Qt::NoButton,
				Qt::NoModifier);
			QApplication::sendEvent(target, &move);
			auto press = QMouseEvent(
				QEvent::MouseButtonPress,
				QPointF(local),
				QPointF(global),
				Qt::LeftButton,
				Qt::LeftButton,
				Qt::NoModifier);
			QApplication::sendEvent(target, &press);
			auto release = QMouseEvent(
				QEvent::MouseButtonRelease,
				QPointF(local),
				QPointF(global),
				Qt::LeftButton,
				Qt::NoButton,
				Qt::NoModifier);
			QApplication::sendEvent(target, &release);
		});
		return true;
	} else if (match->captured(1) == u"toast"_q
		|| match->captured(1) == u"type"_q
		|| match->captured(1) == u"grab"_q) {
		const auto kind = match->captured(1);
		const auto window = controller->widget()->window();
		const auto folder = cWorkingDir() + u"tdata/exd_test/"_q;
		QDir().mkpath(folder);
		const auto grab = [=](const QString &name) {
			window->grab().save(folder + name + u".png"_q);
		};
		if (kind == u"toast"_q) {
			controller->showToast(u"Audio added to your Profile."_q);
			base::call_delayed(700, window, [=] { grab(u"grab_toast"_q); });
		} else if (kind == u"type"_q) {
			auto best = (Ui::InputField*)nullptr;
			for (const auto widget : window->findChildren<QWidget*>()) {
				const auto field = dynamic_cast<Ui::InputField*>(widget);
				if (field
					&& field->isVisible()
					&& (!best
						|| field->mapTo(window, QPoint()).y()
							> best->mapTo(window, QPoint()).y())) {
					best = field;
				}
			}
			if (!best) {
				return false;
			}
			const auto weak = QPointer<Ui::InputField>(best);
			best->setTextWithTags({ u"Проверка счётчика символов"_q });
			base::call_delayed(500, window, [=] {
				grab(u"grab_type"_q);
				if (weak) {
					weak->setTextWithTags({});
				}
			});
		} else if (!match->captured(3).isEmpty()) {
			static auto Mirror = (QTimer*)nullptr;
			if (!Mirror) {
				Mirror = new QTimer(qApp);
				const auto path = folder + u"mirror.jpg"_q;
				QObject::connect(Mirror, &QTimer::timeout, [=] {
					auto area = QRect();
					auto list = std::vector<QWidget*>();
					for (const auto top : QApplication::topLevelWidgets()) {
						if (top->isVisible()
							&& top->width() > 40
							&& !top->isMinimized()
							&& !top->testAttribute(Qt::WA_DontShowOnScreen)
							&& top->windowOpacity() > 0.) {
							list.push_back(top);
							area = area.united(top->geometry());
						}
					}
					if (area.isEmpty()) {
						return;
					}
					ranges::sort(list, std::greater<>(), [](QWidget *top) {
						return top->width() * top->height();
					});
					auto image = QImage(area.size(), QImage::Format_RGB32);
					image.fill(Qt::black);
					{
						auto p = QPainter(&image);
						for (const auto top : list) {
							if (!top->inherits("QOpenGLWidget")) {
								p.drawPixmap(
									top->geometry().translated(-area.topLeft()),
									top->grab());
							}
						}
					}
					image.save(path + u".tmp"_q, "JPG", 80);
					QFile::remove(path);
					QFile::rename(path + u".tmp"_q, path);
				});
			}
			Mirror->start(std::max(match->captured(3).toInt(), 150));
		} else {
			grab(u"grab"_q);
		}
		return true;
	} else if (match->captured(1) == u"paste"_q) {
		const auto clipboard = QGuiApplication::clipboard();
		const auto saved = clipboard->text();
		clipboard->setText(
			u"123456789:AAH"_q + QString(32, QChar('x')));
		const auto send = [](QWidget *target, int key, Qt::KeyboardModifiers m) {
			auto press = QKeyEvent(QEvent::KeyPress, key, m);
			QApplication::sendEvent(target, &press);
			auto release = QKeyEvent(QEvent::KeyRelease, key, m);
			QApplication::sendEvent(target, &release);
		};
		const auto target = QApplication::focusWidget();
		LOG(("EXD_PASTE focus=%1").arg(target
			? target->metaObject()->className()
			: "null"));
		if (target) {
			send(target, Qt::Key_V, Qt::ControlModifier);
			base::call_delayed(2500, controller, [=] {
				if (const auto now = QApplication::focusWidget()) {
					send(now, Qt::Key_A, Qt::ControlModifier);
					send(now, Qt::Key_Delete, Qt::NoModifier);
				}
				QGuiApplication::clipboard()->setText(saved);
			});
		}
		return true;
	} else if (match->captured(1) == u"pinned"_q) {
		const auto history = controller->activeChatCurrent().history();
		if (!history) {
			return false;
		}
		controller->showSection(
			std::make_shared<HistoryView::PinnedMemento>(history));
		return true;
	} else if (match->captured(1) == u"scheduled"_q) {
		const auto history = controller->activeChatCurrent().history();
		if (!history) {
			return false;
		}
		controller->showSection(
			std::make_shared<HistoryView::ScheduledMemento>(history));
		return true;
	} else if (match->captured(1) == u"ai"_q) {
		Exd::ShowAiChatSection(controller);
		return true;
	} else if (match->captured(1) == u"feed"_q) {
		Exd::ShowChannelFeed(controller);
		return true;
	} else if (match->captured(1) == u"groups"_q) {
		auto f = QFile(u"exd_groups.txt"_q);
		if (f.open(QIODevice::WriteOnly)) {
			const auto window = controller->widget();
			auto lines = QStringList();
			for (const auto w : QApplication::allWidgets()) {
				if (w->window() != window
					|| !w->isVisible()
					|| !Ui::GroupedItemDebug(w)) {
					continue;
				}
				const auto g = QRect(w->mapTo(window, QPoint()), w->size());
				auto chain = QString();
				auto parent = w->parentWidget();
				for (auto i = 0; parent && i != 4; ++i) {
					chain += u" < "_q
						+ QString::fromLatin1(parent->metaObject()->className())
						+ u"("_q + QString::number(parent->y())
						+ u","_q + QString::number(parent->height()) + u")"_q;
					parent = parent->parentWidget();
				}
				lines.push_back(QString::number(g.y()).rightJustified(6, '0') + u" "_q + u"%1 %2 y=%3..%4 x=%5 w=%6 local=%7 above=%8 below=%9 %10"_q
					.arg(QString::fromLatin1(w->metaObject()->className()))
					.arg(quintptr(w), 0, 16)
					.arg(g.y())
					.arg(g.y() + g.height())
					.arg(g.x())
					.arg(g.width())
					.arg(w->y())
					.arg(Ui::GroupedNeighbourDebug(w, true))
					.arg(Ui::GroupedNeighbourDebug(w, false))
					.arg(chain));
			}
			lines.sort();
			f.write(lines.join('\n').toUtf8());
		}
		return true;
	} else if (match->captured(1) == u"probe"_q) {
		class Probe final : public QObject {
		public:
			std::map<QString, int> counts;
			bool eventFilter(QObject *o, QEvent *e) override {
				const auto type = e->type();
				if (type == QEvent::Resize
					|| type == QEvent::Move
					|| type == QEvent::Show
					|| type == QEvent::Hide
					|| type == QEvent::Paint
					|| type == QEvent::ZOrderChange) {
					if (const auto w = qobject_cast<QWidget*>(o)) {
						auto key = QString::fromLatin1(o->metaObject()->className())
							+ u" "_q + QString::number(int(type))
							+ u" "_q + QString::number(w->width())
							+ u"x"_q + QString::number(w->height());
						++counts[key];
					}
				}
				return false;
			}
		};
		const auto probe = new Probe();
		qApp->installEventFilter(probe);
		base::call_delayed(3000, [=] {
			qApp->removeEventFilter(probe);
			auto f = QFile(u"exd_probe.txt"_q);
			if (f.open(QIODevice::WriteOnly)) {
				for (const auto &[key, count] : probe->counts) {
					if (count >= 6) {
						f.write((key + u" = "_q + QString::number(count) + u"\n"_q).toUtf8());
					}
				}
			}
			delete probe;
		});
		return true;
	} else if (match->captured(1) == u"fuzz"_q) {
		struct FuzzState {
			std::vector<QPointer<QWidget>> list;
			int index = 0;
			base::Timer timer;
			bool opened = false;
		};
		const auto state = std::make_shared<FuzzState>();
		for (const auto top : QApplication::topLevelWidgets()) {
			if (!top->isVisible()) {
				continue;
			}
			for (const auto child : top->findChildren<QWidget*>()) {
				if (child->isVisible()
					&& child->width() > 4
					&& child->height() > 4) {
					state->list.push_back(child);
				}
			}
		}
		const auto file = std::make_shared<QFile>(
			cWorkingDir() + u"exd_fuzz.txt"_q);
		file->open(QIODevice::WriteOnly | QIODevice::Truncate);
		const auto write = [=](const QString &text) {
			file->write(text.toUtf8() + QByteArray(1, char(10)));
			file->flush();
		};
		write(u"total %1"_q.arg(state->list.size()));
		state->timer.setCallback([=] {
			if (const auto popup = QApplication::activePopupWidget()) {
				popup->close();
				return;
			}
			while (state->index < int(state->list.size())) {
				const auto widget = state->list[state->index++].data();
				if (!widget || !widget->isVisible()) {
					continue;
				}
				const auto global = widget->mapToGlobal(
					widget->rect().center());
				const auto target = QApplication::widgetAt(global);
				if (!target) {
					continue;
				}
				write(u"%1 %2 %3 %4,%5"_q
					.arg(state->index)
					.arg(target->metaObject()->className())
					.arg(target->objectName())
					.arg(global.x())
					.arg(global.y()));
				const auto local = target->mapFromGlobal(global);
				auto move = QMouseEvent(
					QEvent::MouseMove,
					QPointF(local),
					QPointF(global),
					Qt::NoButton,
					Qt::NoButton,
					Qt::NoModifier);
				QApplication::sendEvent(target, &move);
				if (const auto alive = QPointer<QWidget>(target)) {
					auto press = QMouseEvent(
						QEvent::MouseButtonPress,
						QPointF(local),
						QPointF(global),
						Qt::RightButton,
						Qt::RightButton,
						Qt::NoModifier);
					QApplication::sendEvent(alive, &press);
				}
				if (const auto alive = QPointer<QWidget>(target)) {
					auto release = QMouseEvent(
						QEvent::MouseButtonRelease,
						QPointF(local),
						QPointF(global),
						Qt::RightButton,
						Qt::NoButton,
						Qt::NoModifier);
					QApplication::sendEvent(alive, &release);
				}
				if (const auto alive = QPointer<QWidget>(target)) {
					auto menu = QContextMenuEvent(
						QContextMenuEvent::Mouse,
						local,
						global);
					QApplication::sendEvent(alive, &menu);
				}
				return;
			}
			write(u"done"_q);
			state->timer.cancel();
			file->close();
		});
		state->timer.callEach(350);
		return true;
	} else if (match->captured(1) == u"rmb"_q) {
		const auto window = controller->widget()->window();
		const auto point = QPoint(
			match->captured(3).toInt(),
			match->captured(4).toInt());
		base::call_delayed(300, window, [=] {
			const auto global = window->mapToGlobal(point);
			const auto target = QApplication::widgetAt(global);
			if (!target) {
				return;
			}
			const auto local = target->mapFromGlobal(global);
			auto move = QMouseEvent(
				QEvent::MouseMove,
				QPointF(local),
				QPointF(global),
				Qt::NoButton,
				Qt::NoButton,
				Qt::NoModifier);
			QApplication::sendEvent(target, &move);
			auto press = QMouseEvent(
				QEvent::MouseButtonPress,
				QPointF(local),
				QPointF(global),
				Qt::RightButton,
				Qt::RightButton,
				Qt::NoModifier);
			QApplication::sendEvent(target, &press);
			auto release = QMouseEvent(
				QEvent::MouseButtonRelease,
				QPointF(local),
				QPointF(global),
				Qt::RightButton,
				Qt::NoButton,
				Qt::NoModifier);
			QApplication::sendEvent(target, &release);
			auto menu = QContextMenuEvent(
				QContextMenuEvent::Mouse,
				local,
				global);
			QApplication::sendEvent(target, &menu);
		});
		return true;
	}
	const auto folder = QDir(cWorkingDir() + u"tdata/exd_test"_q);
	const auto files = folder.entryList({ u"*.plugin"_q }, QDir::Files);
	if (files.isEmpty()) {
		return true;
	}
	const auto path = folder.absoluteFilePath(files.front());
	if (match->captured(1) == u"port"_q) {
		Exd::Plugins::ShowPortSetupBox(controller, path);
	} else {
		Exd::Plugins::ShowInstallBox(controller, path, true);
	}
	return true;
}

bool ShowExdBadge(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	const auto id = match->captured(1).toULongLong();
	const auto session = &controller->session();
	const auto loaded = id
		? session->data().peerLoaded(peerFromUser(UserId(id)))
		: nullptr;
	const auto peer = loaded
		? not_null<PeerData*>(loaded)
		: not_null<PeerData*>(session->user());
	::Settings::ShowExdBadgeBox(
		controller,
		peer,
		Exd::BadgeCustomText(peer),
		false);
	return true;
}

bool ToggleExdMode(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	const auto mode = match->captured(1);
	const auto streamer = (mode == u"streamer"_q);
	if (!streamer && !Exd::Bool(u"ayu_features"_q)) {
		return true;
	}
	const auto toggle = [=] {
		if (streamer) {
			Exd::Config::Instance().setBool(
				u"streamer_mode"_q,
				!Exd::Streamer::Active());
		} else {
			Exd::SetGhostAll(!Exd::GhostActive());
		}
	};
	if (!context.isValid()) {
		toggle();
		return true;
	} else if (!controller) {
		return false;
	}
	const auto text = streamer
		? (Exd::Streamer::Active()
			? tr::lng_exd_jump_streamer_off(tr::now)
			: tr::lng_exd_jump_streamer_on(tr::now))
		: (Exd::GhostActive()
			? tr::lng_exd_jump_ghost_off(tr::now)
			: tr::lng_exd_jump_ghost_on(tr::now));
	controller->show(Ui::MakeConfirmBox({
		.text = text + u"?"_q,
		.confirmed = [=](Fn<void()> &&close) {
			toggle();
			close();
		},
	}));
	return true;
}

bool OpenChatById(
		Window::SessionController *controller,
		const Match &match,
		const QVariant &context) {
	if (!controller) {
		return false;
	}
	auto text = match->captured(1);
	const auto negative = text.startsWith('-');
	if (negative) {
		text = text.mid(1);
	}
	const auto botApiChannel = negative && text.startsWith(u"100"_q)
		&& text.size() > 12;
	if (botApiChannel) {
		text = text.mid(3);
	}
	const auto bare = text.toULongLong();
	if (!bare) {
		return false;
	}
	const auto owner = &controller->session().data();
	auto peer = (PeerData*)nullptr;
	if (botApiChannel) {
		peer = owner->peerLoaded(peerFromChannel(ChannelId(bare)));
	} else {
		peer = owner->peerLoaded(peerFromChannel(ChannelId(bare)));
		if (!peer) {
			peer = owner->peerLoaded(peerFromChat(ChatId(bare)));
		}
	}
	if (!peer) {
		controller->showToast(tr::lng_exd_chat_not_found(tr::now));
		return true;
	}
	controller->showPeerHistory(
		peer,
		Window::SectionShow::Way::Forward);
	return true;
}

const std::vector<LocalUrlHandler> &LocalUrlHandlers() {
	static auto Result = std::vector<LocalUrlHandler>{
		{
			u"^plugin/?\\?id=([a-zA-Z0-9\\.\\_\\-]+)(&|$)"_q,
			ShowExdPlugin
		},
		{
			u"^feed/?(\\?.*)?$"_q,
			ShowExdFeed
		},
		{
			u"^aichat/?(\\?.*)?$"_q,
			ShowExdAiChat
		},
		{
			u"^welcome/?(\\?.*)?$"_q,
			ShowExdWelcome
		},
		{
			u"^(donate|support)/?(\\?.*)?$"_q,
			ShowExdSupport
		},
		{
			u"^exd_toggle/?\\?mode=(streamer|ghost)(&|$)"_q,
			ToggleExdMode
		},
		{
			u"^exd_badge/?\\?id=([0-9]+)(&|$)"_q,
			ShowExdBadge
		},
		{
			u"^exd_test_box/?\\?kind=(install|port|profile|crash|rmb|forward|archive|archiveread|close|self|state|third|menu|esc|plugins|md3|lmb|fuzz|paste|ai|feed|probe|pwresize|kpm|shot|pinned|scheduled|groups|toast|type|grab|newwin|player|gift|country|screens|conf|intro|perm|do)(&x=(\\d+)&y=(\\d+))?(&|$)"_q,
			ShowExdTestBox
		},
		{
			u"^exd_update/?(\\?.*)?$"_q,
			ShowExdUpdate
		},
		{
			u"^chat/?\\?id=(-?[0-9]+)(&|$)"_q,
			OpenChatById
		},
		{
			u"^join/?\\?invite=([a-zA-Z0-9\\.\\_\\-]+)(&|$)"_q,
			JoinGroupByHash
		},
		{
			u"^addlist/?\\?slug=([a-zA-Z0-9\\.\\_\\-]+)(&|$)"_q,
			JoinFilterBySlug
		},
		{
			u"^(addstickers|addemoji)/?\\?set=([a-zA-Z0-9\\.\\_]+)(&|$)"_q,
			ShowStickerSet
		},
		{
			u"^addtheme/?\\?slug=([a-zA-Z0-9\\.\\_]+)(&|$)"_q,
			ShowTheme
		},
		{
			u"^addstyle/?\\?slug=([a-zA-Z0-9\\.\\_]+)(&|$)"_q,
			ShowAiStyle
		},
		{
			u"^setlanguage/?(\\?lang=([a-zA-Z0-9\\.\\_\\-]+))?(&|$)"_q,
			SetLanguage
		},
		{
			u"^msg_url/?\\?(.+)(#|$)"_q,
			ShareUrl
		},
		{
			u"^confirmphone/?\\?(.+)(#|$)"_q,
			ConfirmPhone
		},
		{
			u"^socks/?\\?(.+)(#|$)"_q,
			ApplySocksProxy
		},
		{
			u"^proxy/?\\?(.+)(#|$)"_q,
			ApplyMtprotoProxy
		},
		{
			u"^webproxy/?\\?(.+)(#|$)"_q,
			ApplyWebProxy
		},
		{
			u"^passport/?\\?(.+)(#|$)"_q,
			ShowPassport
		},
		{
			u"^bg/?\\?(.+)(#|$)"_q,
			ShowWallPaper
		},
		{
			u"^resolve/?\\?(.+)(#|$)"_q,
			ResolveUsernameOrPhone
		},
		{
			u"^contact/?(?:\\?([^#]*))?(?:#.*)?$"_q,
			ResolveContactToken
		},
		{
			u"^privatepost/?\\?(.+)(#|$)"_q,
			ResolvePrivatePost
		},
		{
			u"^test_chat_theme/?\\?(.+)(#|$)"_q,
			ResolveTestChatTheme,
		},
		{
			u"^invoice/?\\?(.+)(#|$)"_q,
			ResolveInvoice,
		},
		{
			u"^premium_offer/?(\\?.+)?(#|$)"_q,
			ResolvePremiumOffer,
		},
		{
			u"^premium_multigift/?\\?(.+)(#|$)"_q,
			ResolvePremiumMultigift,
		},
		{
			u"^login/?(\\?code=([0-9]+))(&|$)"_q,
			ResolveLoginCode
		},
		{
			u"^boost/?\\?(.+)(#|$)"_q,
			ResolveBoost,
		},
		{
			u"^message/?\\?slug=([a-zA-Z0-9\\.\\_\\-]+)(&|$)"_q,
			ResolveChatLink
		},
		{
			u"^stars_topup/?\\?(.+)(#|$)"_q,
			ResolveTopUp
		},
		{
			u"^nft/?\\?slug=([a-zA-Z0-9\\.\\_\\-]+)(&|$)"_q,
			ResolveUniqueGift
		},
		{
			u"^stargift_auction/?\\?slug=([a-zA-Z0-9\\.\\_\\-]+)(&|$)"_q,
			ResolveGiftAuction
		},
		{
			u"^call/?\\?slug=([a-zA-Z0-9\\.\\_\\-]+)(&|$)"_q,
			ResolveConferenceCall
		},
		{
			u"^stars/?(^\\?.*)?(#|$)"_q,
			ResolveStarsSettings
		},
		{
			u"^(ton|grams)/?(^\\?.*)?(#|$)"_q,
			ResolveTonSettings
		},
		{
			u"^sendgrams/?(\\?.+)?(#|$)"_q,
			ResolveSendGrams
		},
		{
			u"^oauth/?\\?(.+)(#|$)"_q,
			ResolveOAuth
		},
		{
			u"^([^\\?]+)(\\?|#|$)"_q,
			HandleUnknown
		},
	};
	return Result;
}

const std::vector<LocalUrlHandler> &InternalUrlHandlers() {
	static auto Result = std::vector<LocalUrlHandler>{
		{
			u"^media_timestamp/?\\?base=([a-zA-Z0-9\\.\\_\\-]+)&t=(\\d+)(&|$)"_q,
			OpenMediaTimestamp
		},
		{
			u"^show_invite_link/?\\?link=([a-zA-Z0-9_\\+\\/\\=\\-]+)(&|$)"_q,
			ShowInviteLink
		},
		{
			u"^copy:(.+)$"_q,
			CopyPeerId
		},
		{
			u"^about_tags$"_q,
			ShowSearchTagsPromo
		},
		{
			u"^edit_birthday(.*)$"_q,
			ShowEditBirthday,
		},
		{
			u"^edit_privacy_birthday(.*)$"_q,
			ShowEditBirthdayPrivacy,
		},
		{
			u"^edit_personal_channel(?::(?:(\\d{2,})|(remove)))?$"_q,
			ShowEditPersonalChannel,
		},
		{
			u"^collectible_phone/([\\+0-9\\-\\s]+)@([0-9]+)$"_q,
			ShowCollectiblePhone,
		},
		{
			u"^collectible_username/([a-zA-Z0-9\\-\\_\\.]+)@([0-9]+)$"_q,
			ShowCollectibleUsername,
		},
		{
			u"^username_link/([a-zA-Z0-9\\-\\_\\.]+)@([0-9]+)$"_q,
			CopyUsernameLink,
		},
		{
			u"^username_regular/([a-zA-Z0-9\\-\\_\\.]+)@([0-9]+)$"_q,
			CopyUsername,
		},
		{
			u"^edit_paid_messages_fee/([0-9]+)$"_q,
			EditPaidMessagesFee,
		},
		{
			u"^common_groups/([0-9]+)$"_q,
			ShowCommonGroups,
		},
		{
			u"^edit_peer/([0-9]+)$"_q,
			EditPeer,
		},
		{
			u"^stars_examples$"_q,
			ShowStarsExamples,
		},
		{
			u"^about_popular_apps$"_q,
			ShowPopularAppsAbout,
		},
		{
			u"^tme_getpremium(\\?.*)?$"_q,
			ResolveGetPremium,
		},
	};
	return Result;
}

QString TryConvertUrlToLocal(QString url) {
	if (url.size() > 8192) {
		url = url.mid(0, 8192);
	}
	if (url.startsWith(u"tc://"_q, Qt::CaseInsensitive)) {
		const auto query = url.indexOf('?');
		return u"tg://sendgrams?startapp="_q
			+ Wallet::TonConnectStartParam(
				(query < 0) ? QString() : url.mid(query + 1));
	}

	using namespace qthelp;
	auto matchOptions = RegExOption::CaseInsensitive;
	auto tonsiteMatch = (url.indexOf(u".ton") >= 0)
		? regex_match(u"^(https?://)?[^/@:]+\\.ton($|/)"_q, url, matchOptions)
		: RegularExpressionMatch(QRegularExpressionMatch());
	if (tonsiteMatch) {
		const auto protocol = tonsiteMatch->captured(1);
		return u"tonsite://"_q + url.mid(protocol.size());
	}
	auto subdomainMatch = regex_match(u"^(https?://)?([a-zA-Z0-9\\_]+)\\.t\\.me"_q, url, matchOptions);
	if (subdomainMatch) {
		const auto name = subdomainMatch->captured(2);
		if (name.size() > 1 && name != "www") {
			const auto protocol = subdomainMatch->captured(1);
			auto tail = url.mid(
				protocol.size() + name.size() + u".t.me"_q.size());
			const auto fragment = tail.indexOf('#');
			if (fragment >= 0) {
				tail.truncate(fragment);
			}
			if (!tail.isEmpty()
				&& !tail.startsWith('/')
				&& !tail.startsWith('?')) {
				return url;
			}
			const auto result = TryConvertUrlToLocal(
				protocol + "t.me/" + name + tail);
			return (result.startsWith("tg://resolve?domain=")
					|| IsGetPremiumLocalUrl(result))
				? result
				: url;
		}
	}
	auto telegramMeMatch = regex_match(u"^(https?://)?(www\\.)?(telegram\\.(me|dog)|t\\.me)/(.+)$"_q, url, matchOptions);
	if (telegramMeMatch) {
		const auto query = telegramMeMatch->capturedView(5);
		if (const auto contactMatch = regex_match(
				u"^contact/([^?#]*)(?:\\?([^#]*))?(?:#.*)?$"_q,
				query,
				matchOptions)) {
			const auto token = QUrl::fromPercentEncoding(
				contactMatch->captured(1).toUtf8());
			const auto encoded = QString::fromLatin1(
				QUrl::toPercentEncoding(token, ":"));
			const auto params = contactMatch->captured(2);
			return u"tg://contact?token="_q + encoded
				+ (params.isEmpty() ? QString() : '&' + params);
		} else if (const auto phoneMatch = regex_match(u"^\\+([0-9]+)(\\?|$)"_q, query, matchOptions)) {
			const auto params = query.mid(phoneMatch->captured(0).size()).toString();
			return u"tg://resolve?phone="_q + phoneMatch->captured(1) + (params.isEmpty() ? QString() : '&' + params);
		} else if (const auto joinChatMatch = regex_match(u"^(joinchat/|\\+|\\%20)([a-zA-Z0-9\\.\\_\\-]+)(\\?|$)"_q, query, matchOptions)) {
			return u"tg://join?invite="_q + url_encode(joinChatMatch->captured(2));
		} else if (const auto joinFilterMatch = regex_match(u"^(addlist/)([a-zA-Z0-9\\.\\_\\-]+)(\\?|$)"_q, query, matchOptions)) {
			return u"tg://addlist?slug="_q + url_encode(joinFilterMatch->captured(2));
		} else if (const auto stickerSetMatch = regex_match(u"^(addstickers|addemoji)/([a-zA-Z0-9\\.\\_]+)(\\?|$)"_q, query, matchOptions)) {
			return u"tg://"_q + stickerSetMatch->captured(1) + "?set=" + url_encode(stickerSetMatch->captured(2));
		} else if (const auto themeMatch = regex_match(u"^addtheme/([a-zA-Z0-9\\.\\_]+)(\\?|$)"_q, query, matchOptions)) {
			return u"tg://addtheme?slug="_q + url_encode(themeMatch->captured(1));
		} else if (const auto addStyleMatch = regex_match(u"^addstyle/([a-zA-Z0-9\\.\\_]+)(\\?|$)"_q, query, matchOptions)) {
			return u"tg://addstyle?slug="_q + url_encode(addStyleMatch->captured(1));
		} else if (const auto languageMatch = regex_match(u"^setlanguage/([a-zA-Z0-9\\.\\_\\-]+)(\\?|$)"_q, query, matchOptions)) {
			return u"tg://setlanguage?lang="_q + url_encode(languageMatch->captured(1));
		} else if (const auto shareUrlMatch = regex_match(u"^share/url/?\\?(.+)$"_q, query, matchOptions)) {
			return u"tg://msg_url?"_q + shareUrlMatch->captured(1);
		} else if (const auto confirmPhoneMatch = regex_match(u"^confirmphone/?\\?(.+)"_q, query, matchOptions)) {
			return u"tg://confirmphone?"_q + confirmPhoneMatch->captured(1);
		} else if (const auto ivMatch = regex_match(u"^iv/?\\?(.+)(#|$)"_q, query, matchOptions)) {
			//
			// We need to show our t.me page, not the url directly.
			//
			//auto params = url_parse_params(ivMatch->captured(1), UrlParamNameTransform::ToLower);
			//auto previewedUrl = params.value(u"url"_q);
			//if (previewedUrl.startsWith(u"http://"_q, Qt::CaseInsensitive)
			//	|| previewedUrl.startsWith(u"https://"_q, Qt::CaseInsensitive)) {
			//	return previewedUrl;
			//}
			return url;
		} else if (const auto socksMatch = regex_match(u"^socks/?\\?(.+)(#|$)"_q, query, matchOptions)) {
			return u"tg://socks?"_q + socksMatch->captured(1);
		} else if (const auto proxyMatch = regex_match(u"^proxy/?\\?(.+)(#|$)"_q, query, matchOptions)) {
			return u"tg://proxy?"_q + proxyMatch->captured(1);
		} else if (const auto webproxyMatch = regex_match(
				u"^webproxy/?\\?(.+)(#|$)"_q,
				query,
				matchOptions)) {
			return u"tg://webproxy?"_q + webproxyMatch->captured(1);
		} else if (const auto invoiceMatch = regex_match(u"^(invoice/|\\$)([a-zA-Z0-9_\\-]+)(\\?|#|$)"_q, query, matchOptions)) {
			return u"tg://invoice?slug="_q + invoiceMatch->captured(2);
		} else if (const auto bgMatch = regex_match(u"^bg/([a-zA-Z0-9\\.\\_\\-\\~]+)(\\?(.+)?)?$"_q, query, matchOptions)) {
			const auto params = bgMatch->captured(3);
			const auto bg = bgMatch->captured(1);
			const auto type = regex_match(u"^[a-fA-F0-9]{6}^"_q, bg)
				? "color"
				: (regex_match(u"^[a-fA-F0-9]{6}\\-[a-fA-F0-9]{6}$"_q, bg)
					|| regex_match(u"^[a-fA-F0-9]{6}(\\~[a-fA-F0-9]{6}){1,3}$"_q, bg))
				? "gradient"
				: "slug";
			return u"tg://bg?"_q + type + '=' + bg + (params.isEmpty() ? QString() : '&' + params);
		} else if (const auto chatlinkMatch = regex_match(u"^m/([a-zA-Z0-9\\.\\_\\-]+)(\\?|$)"_q, query, matchOptions)) {
			const auto slug = chatlinkMatch->captured(1);
			return u"tg://message?slug="_q + slug;
		} else if (const auto nftMatch = regex_match(u"^nft/([a-zA-Z0-9\\.\\_\\-]+)(\\?|$)"_q, query, matchOptions)) {
			const auto slug = nftMatch->captured(1);
			return u"tg://nft?slug="_q + slug;
		} else if (const auto auctionMatch = regex_match(u"^auction/([a-zA-Z0-9\\.\\_\\-]+)(\\?|$)"_q, query, matchOptions)) {
			const auto slug = auctionMatch->captured(1);
			return u"tg://stargift_auction?slug="_q + slug;
		} else if (const auto callMatch = regex_match(u"^call/([a-zA-Z0-9\\.\\_\\-]+)(\\?|$)"_q, query, matchOptions)) {
			const auto slug = callMatch->captured(1);
			return u"tg://call?slug="_q + slug;
		} else if (const auto sendGramsMatch = regex_match(u"^sendgrams/?(\\?(.*))?$"_q, query, matchOptions)) {
			const auto params = sendGramsMatch->captured(2);
			return u"tg://sendgrams"_q
				+ (params.isEmpty() ? QString() : '?' + params);
		} else if (const auto newbotMatch = regex_match(u"^newbot/([a-zA-Z0-9\\.\\_]+)(/([a-zA-Z0-9\\.\\_]*))?(/?\\?(.+))?$"_q, query, matchOptions)) {
			const auto manager = newbotMatch->captured(1);
			const auto username = newbotMatch->captured(3);
			const auto params = newbotMatch->captured(5);
			auto result = u"tg://newbot?manager="_q + url_encode(manager);
			if (!username.isEmpty()) {
				result += u"&username="_q + url_encode(username);
			}
			if (!params.isEmpty()) {
				result += '&' + params;
			}
			return result;
		} else if (const auto botInviteMatch = regex_match(u"^botinvite/([a-zA-Z0-9\\.\\_]+)/?(\\?|#|$)"_q, query, matchOptions)) {
			return u"tg://botinvite?username="_q + url_encode(botInviteMatch->captured(1));
		} else if (const auto privateMatch = regex_match(u"^"
			"c/(\\-?\\d+)"
			"("
				"/?\\?|"
				"/?$|"
				"/\\d+/?(\\?|$)|"
				"/\\d+/\\d+/?(\\?|$)"
			")"_q, query, matchOptions)) {
			const auto channel = privateMatch->captured(1);
			const auto params = query.mid(privateMatch->captured(0).size()).toString();
			if (params.indexOf("boost", 0, Qt::CaseInsensitive) >= 0
				&& params.toLower().split('&').contains(u"boost"_q)) {
				return u"tg://boost?channel="_q + channel;
			}
			const auto base = u"tg://privatepost?channel="_q + channel;
			auto added = QString();
			if (const auto threadPostMatch = regex_match(u"^/(\\d+)/(\\d+)(/?\\?|/?$)"_q, privateMatch->captured(2))) {
				added = u"&topic=%1&post=%2"_q.arg(threadPostMatch->captured(1), threadPostMatch->captured(2));
			} else if (const auto postMatch = regex_match(u"^/(\\d+)(/?\\?|/?$)"_q, privateMatch->captured(2))) {
				added = u"&post="_q + postMatch->captured(1);
			}
			return base + added + (params.isEmpty() ? QString() : '&' + params);
		} else if (regex_match(u"^getpremium(/|\\?|#|$)"_q, query, matchOptions)) {
			return GetPremiumLocalUrl(query);
		} else if (const auto usernameMatch = regex_match(u"^"
			"([a-zA-Z0-9\\.\\_]+)"
			"("
				"/?\\?|"
				"/?$|"
				"/[a-zA-Z0-9\\.\\_\\-]+/?(\\?|$)|"
				"/\\d+/?(\\?|$)|"
				"/s/(\\d+|live)/?(\\?|$)|"
				"/a/\\d+/?(\\?|$)|"
				"/c/\\d+/?(\\?|$)|"
				"/\\d+/\\d+/?(\\?|$)"
			")"_q, query, matchOptions)) {
			const auto domain = usernameMatch->captured(1);
			const auto params = query.mid(usernameMatch->captured(0).size()).toString();
			if (params.indexOf("boost", 0, Qt::CaseInsensitive) >= 0
				&& params.toLower().split('&').contains(u"boost"_q)) {
				return u"tg://boost?domain="_q + domain;
			} else if (domain == u"boost"_q) {
				if (const auto domainMatch = regex_match(u"^/([a-zA-Z0-9\\.\\_]+)(/?\\?|/?$)"_q, usernameMatch->captured(2))) {
					return u"tg://boost?domain="_q + domainMatch->captured(1);
				} else if (params.indexOf("c=", 0, Qt::CaseInsensitive) >= 0) {
					return u"tg://boost?"_q + params;
				}
			}
			const auto base = u"tg://resolve?domain="_q + url_encode(usernameMatch->captured(1));
			auto added = QString();
			if (const auto threadPostMatch = regex_match(u"^/(\\d+)/(\\d+)(/?\\?|/?$)"_q, usernameMatch->captured(2))) {
				added = u"&topic=%1&post=%2"_q.arg(threadPostMatch->captured(1), threadPostMatch->captured(2));
			} else if (const auto postMatch = regex_match(u"^/(\\d+)(/?\\?|/?$)"_q, usernameMatch->captured(2))) {
				added = u"&post="_q + postMatch->captured(1);
			} else if (const auto storyMatch = regex_match(u"^/s/(\\d+|live)(/?\\?|/?$)"_q, usernameMatch->captured(2))) {
				added = u"&story="_q + storyMatch->captured(1);
			} else if (const auto albumMatch = regex_match(u"^/a/(\\d+)(/?\\?|/?$)"_q, usernameMatch->captured(2))) {
				added = u"&album="_q + albumMatch->captured(1);
			} else if (const auto collectionMatch = regex_match(u"^/c/(\\d+)(/?\\?|/?$)"_q, usernameMatch->captured(2))) {
				added = u"&collection="_q + collectionMatch->captured(1);
			} else if (const auto appNameMatch = regex_match(u"^/([a-zA-Z0-9\\.\\_\\-]+)(/?\\?|/?$)"_q, usernameMatch->captured(2))) {
				added = u"&appname="_q + appNameMatch->captured(1);
			}
			return base + added + (params.isEmpty() ? QString() : '&' + params);
		}
	}
	return url;
}

bool IsGetPremiumLocalUrl(const QString &url) {
	const auto prefix = kGetPremiumLocal.utf16();
	return url.startsWith(prefix, Qt::CaseInsensitive)
		&& ((url.size() == prefix.size()) || (url[prefix.size()] == '?'));
}

bool IsMiniAppUrl(const QString &url) {
	const auto local = TryConvertUrlToLocal(url);
	const auto prefix = u"tg://resolve?"_q;
	if (!local.startsWith(prefix, Qt::CaseInsensitive)) {
		return false;
	}
	const auto params = qthelp::url_parse_params(
		local.mid(prefix.size()),
		qthelp::UrlParamNameTransform::ToLower);
	return params.contains(u"appname"_q)
		|| params.contains(u"startapp"_q)
		|| params.contains(u"attach"_q);
}

struct InternalLinkCheckResult {
	QString command;
	QString username;
};

[[nodiscard]] InternalLinkCheckResult InternalLinkCheck(const QString &url) {
	const auto urlTrimmed = url.trimmed();
	if (!urlTrimmed.startsWith(u"tg://"_q, Qt::CaseInsensitive)) {
		return {};
	}
	const auto command = base::StringViewMid(
		urlTrimmed,
		u"tg://"_q.size(),
		8192);

	using namespace qthelp;
	const auto matchOptions = RegExOption::CaseInsensitive;
	const auto usernameMatch = regex_match(
		u"^resolve/?\\?(.+)(#|$)"_q,
		command,
		matchOptions);
	auto username = QString();
	if (usernameMatch->hasMatch()) {
		const auto params = url_parse_params(
			usernameMatch->captured(1),
			UrlParamNameTransform::ToLower);
		username = params.value(u"domain"_q);
	}
	return { .command = command.toString(), .username = username };
}

bool InternalPassportLink(const QString &url) {
	const auto result = InternalLinkCheck(url);

	using namespace qthelp;
	const auto matchOptions = RegExOption::CaseInsensitive;
	const auto authMatch = regex_match(
		u"^passport/?\\?(.+)(#|$)"_q,
		result.command,
		matchOptions);
	const auto authLegacy = (result.username == u"telegrampassport"_q);
	return authMatch->hasMatch() || authLegacy;
}

bool InternalPassportOrOAuthLink(const QString &url) {
	const auto result = InternalLinkCheck(url);

	using namespace qthelp;
	const auto matchOptions = RegExOption::CaseInsensitive;
	const auto oauthMatch = regex_match(
		u"^oauth/?\\?(.+)(#|$)"_q,
		result.command,
		matchOptions);
	const auto oauthLegacy = (result.username == u"oauth"_q);
	return InternalPassportLink(url)
		|| oauthMatch->hasMatch()
		|| oauthLegacy;
}

bool StartUrlRequiresActivate(const QString &url) {
	return Core::App().passcodeLocked() || !InternalPassportLink(url);
}

void ResolveAndShowUniqueGift(
		std::shared_ptr<ChatHelpers::Show> show,
		const QString &slug,
		bool inMediaView) {
	struct Request {
		base::weak_ptr<Main::Session> weak;
		QString slug;
		mtpRequestId id = 0;
	};
	static auto request = Request();

	const auto session = &show->session();
	if (request.weak.get() == session && request.slug == slug) {
		return;
	} else if (const auto strong = request.weak.get()) {
		strong->api().request(request.id).cancel();
	}
	request.weak = session;
	request.slug = slug;
	const auto clear = [=] {
		if (request.weak.get() == session && request.slug == slug) {
			request = {};
		}
	};
	request.id = session->api().request(
		MTPpayments_GetUniqueStarGift(MTP_string(slug))
	).done([=](const MTPpayments_UniqueStarGift &result) {
		clear();

		const auto &data = result.data();
		session->data().processUsers(data.vusers());
		session->data().processChats(data.vchats());
		if (Core::App().passcodeLocked()) {
			return;
		}
		if (const auto gift = Api::FromTL(session, data.vgift())) {
			if (!inMediaView) {
				Core::App().hideMediaView();
			} else if (!show->valid() || (&show->session() != session)) {
				return;
			}

			using namespace ::Settings;
			show->show(Box(
				GlobalStarGiftBox,
				show,
				*gift,
				StarGiftResaleInfo(),
				(inMediaView
					? DarkCreditsEntryBoxStyle()
					: CreditsEntryBoxStyleOverrides()),
				nullptr));
			show->activate();
		}
	}).fail([=](const MTP::Error &error) {
		clear();
		if (!Ui::ShowGiftErrorToast(show, error)) {
			show->showToast(u"Error: "_q + error.type());
		}
	}).send();
}

TimeId ParseVideoTimestamp(QStringView value) {
	const auto kExp = u"^(?:(\\d+)h)?(?:(\\d+)m)?(?:(\\d+)s)?$"_q;
	const auto m = QRegularExpression(kExp).match(value);
	if (!m.hasMatch()) {
		return value.toInt();
	}
	auto total = int64(0);
	for (auto i = 1; i != 4; ++i) {
		const auto component = m.capturedView(i);
		auto ok = true;
		const auto parsed = component.isEmpty() ? 0 : component.toInt(&ok);
		if (!ok) {
			return 0;
		}
		total = total * 60 + parsed;
	}
	return (total > std::numeric_limits<TimeId>::max()) ? 0 : TimeId(total);
}

} // namespace Core
