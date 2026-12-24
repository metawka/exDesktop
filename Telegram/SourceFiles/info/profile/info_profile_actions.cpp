/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "info/profile/info_profile_actions.h"

#include "exd/exd_config.h"
#include "exd/exd_streamer.h"
#include "exd/exd_plugins.h"

#include "api/api_blocked_peers.h"
#include "api/api_chat_participants.h"
#include "api/api_credits.h"
#include "api/api_news_feed.h"
#include "api/api_report.h"
#include "api/api_statistics.h"
#include "apiwrap.h"
#include "base/qt/qt_key_modifiers.h"
#include "base/call_delayed.h"
#include "base/event_filter.h"
#include "base/options.h"
#include "base/timer_rpl.h"
#include "base/unixtime.h"
#include "boxes/peers/add_bot_to_chat_box.h"
#include "boxes/peers/edit_contact_box.h"
#include "boxes/peers/edit_participants_box.h"
#include "boxes/peers/edit_peer_info_box.h"
#include "boxes/peers/invite_to_bot_box.h"
#include "boxes/peers/verify_peers_box.h"
#include "boxes/choose_filter_box.h"
#include "boxes/peer_list_box.h"
#include "boxes/report_messages_box.h"
#include "boxes/share_box.h"
#include "boxes/star_gift_box.h"
#include "boxes/translate_box.h"
#include "core/application.h"
#include "core/click_handler_types.h"
#include "core/ui_integration.h"
#include "data/business/data_business_common.h"
#include "data/business/data_business_info.h"
#include "data/components/credits.h"
#include "data/notify/data_notify_settings.h"
#include "data/stickers/data_custom_emoji.h"
#include "data/data_changes.h"
#include "data/data_channel.h"
#include "data/data_chat.h"
#include "data/data_chat_filters.h"
#include "data/data_folder.h"
#include "data/data_forum.h"
#include "data/data_forum_topic.h"
#include "data/data_peer_values.h"
#include "data/data_saved_sublist.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "dialogs/ui/dialogs_layout.h"
#include "dialogs/ui/dialogs_message_view.h"
#include "history/view/reactions/history_view_reactions_list.h"
#include "history/view/history_view_item_preview.h"
#include "history/history.h"
#include "history/history_item.h"
#include "history/history_item_components.h"
#include "history/history_item_helpers.h"
#include "history/history_location_manager.h"
#include "info/bot/earn/info_bot_earn_widget.h"
#include "info/bot/starref/info_bot_starref_common.h"
#include "info/channel_statistics/earn/earn_format.h"
#include "info/channel_statistics/earn/earn_icons.h"
#include "info/channel_statistics/earn/info_channel_earn_list.h"
#include "info/profile/info_profile_icon.h"
#include "info/profile/info_profile_phone_menu.h"
#include "info/profile/info_profile_text.h"
#include "info/profile/info_profile_values.h"
#include "info/profile/info_profile_widget.h"
#include "info/info_controller.h"
#include "info/info_memento.h"
#include "inline_bots/bot_attach_web_view.h"
#include "iv/iv_instance.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "menu/menu_mute.h"
#include "settings/settings_common.h"
#include "support/support_helper.h"
#include "ui/boxes/peer_qr_box.h"
#include "ui/boxes/report_box_graphics.h"
#include "ui/controls/userpic_button.h"
#include "ui/effects/credits_graphics.h"
#include "ui/effects/toggle_arrow.h"
#include "ui/style/style_core.h"
#include "ui/userpic_view.h"
#include "ui/effects/animations.h"
#include "ui/text/format_values.h"
#include "ui/text/text_custom_emoji.h"
#include "ui/text/text_utilities.h"
#include "ui/text/text_variant.h"
#include "ui/toast/toast.h"
#include "ui/widgets/menu/menu_add_action_callback.h"
#include "ui/widgets/menu/menu_add_action_callback_factory.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/checkbox.h"
#include "ui/widgets/labels.h"
#include "ui/widgets/popup_menu.h"
#include "ui/wrap/padding_wrap.h"
#include "ui/wrap/slide_wrap.h"
#include "ui/wrap/vertical_layout.h"
#include "ui/painter.h"
#include "ui/rect.h"
#include "ui/ui_utility.h"
#include "ui/vertical_list.h"
#include "window/window_controller.h" // Window::Controller::show.
#include "window/window_peer_menu.h"
#include "window/window_peer_menu_contact.h"
#include "window/window_separate_id.h"
#include "window/window_session_controller.h"

#include "styles/style_boxes.h"
#include "styles/style_channel_earn.h" // st::channelEarnCurrencyCommonMargins
#include "styles/style_chat_helpers.h"
#include "styles/style_info.h"
#include "styles/style_info_profile_actions.h"
#include "styles/style_layers.h"
#include "styles/style_menu_icons.h"
#include "styles/style_settings.h" // settingsButtonRightSkip.
#include "styles/style_window.h" // mainMenuToggleFourStrokes.

#include <QtGui/QGuiApplication>
#include <QtGui/QClipboard>

namespace Info {
namespace Profile {
namespace {

constexpr auto kDay = Data::WorkingInterval::kDay;
constexpr auto kPeerIdLinkIndex = uint16(1);

class DraggableUrlClickHandler final : public UrlClickHandler {
public:
	DraggableUrlClickHandler(const QString &url, QString drag)
	: UrlClickHandler(url, false)
	, _drag(std::move(drag)) {
	}
	QString dragText() const override {
		return _drag;
	}

private:
	const QString _drag;

};

base::options::toggle ShowPeerIdBelowAbout({
	.id = kOptionShowPeerIdBelowAbout,
	.name = "Show Peer IDs in Profile",
	.description = "Show peer IDs from API below their Bio / Description."
		" Add contact IDs to exported data.",
});

base::options::toggle ShowChannelJoinedBelowAbout({
	.id = kOptionShowChannelJoinedBelowAbout,
	.name = "Show Channel Joined Date in Profile",
	.description = "Show when you join Channel under its Description.",
});

[[nodiscard]] bool ShowPeerId() {
	return ShowPeerIdBelowAbout.value();
}

[[nodiscard]] QString PeerIdText(not_null<PeerData*> peer) {
	auto raw = QString::number(peer->id.value & PeerId::kChatTypeMask);
	if (peer->isSelf()) {
		raw = Exd::Streamer::MaskId(raw);
	}
	if (Exd::Int(u"show_id_dc"_q) != 2) {
		return raw;
	} else if (peer->isChat()) {
		return u"-"_q + raw;
	} else if (peer->isChannel()) {
		return u"-100"_q + raw;
	}
	return raw;
}

[[nodiscard]] int PeerDcId(not_null<PeerData*> peer) {
	const auto &data = peer->userpicLocation().file().data;
	if (const auto storage = std::get_if<StorageFileLocation>(&data)) {
		return storage->dcId();
	}
	return 0;
}

[[nodiscard]] TimeId RegistrationDate(uint64 id) {
	static const auto points = std::vector<std::pair<uint64, TimeId>>{
		{ 1000000ULL, 1380326400 },
		{ 2768409ULL, 1383264000 },
		{ 7679610ULL, 1388448000 },
		{ 11538514ULL, 1391212000 },
		{ 15835244ULL, 1392940000 },
		{ 23646077ULL, 1393459000 },
		{ 38015510ULL, 1393632000 },
		{ 44634663ULL, 1399334000 },
		{ 46145305ULL, 1400198000 },
		{ 54845238ULL, 1411257000 },
		{ 63263518ULL, 1414454000 },
		{ 101260938ULL, 1425600000 },
		{ 101323197ULL, 1426204000 },
		{ 103151531ULL, 1433376000 },
		{ 109393468ULL, 1439078000 },
		{ 112594714ULL, 1439683000 },
		{ 124872445ULL, 1439856000 },
		{ 125828524ULL, 1444003000 },
		{ 133909606ULL, 1444176000 },
		{ 143445125ULL, 1448928000 },
		{ 148670295ULL, 1452211000 },
		{ 152079341ULL, 1453420000 },
		{ 171295414ULL, 1457481000 },
		{ 181783990ULL, 1460246000 },
		{ 222021233ULL, 1465344000 },
		{ 225034354ULL, 1466208000 },
		{ 278941742ULL, 1473465000 },
		{ 285253072ULL, 1476835000 },
		{ 294851037ULL, 1479600000 },
		{ 297621225ULL, 1481846000 },
		{ 328594461ULL, 1482969000 },
		{ 337808429ULL, 1487707000 },
		{ 341546272ULL, 1487782000 },
		{ 352940995ULL, 1487894000 },
		{ 369669043ULL, 1490918000 },
		{ 400169472ULL, 1501459000 },
		{ 616816630ULL, 1529625600 },
		{ 681896077ULL, 1532821500 },
		{ 727572658ULL, 1543708800 },
		{ 925078064ULL, 1563290000 },
		{ 928636984ULL, 1581513420 },
		{ 1054883348ULL, 1585674420 },
		{ 1145856008ULL, 1586342040 },
		{ 1227964864ULL, 1596127860 },
		{ 1382531194ULL, 1600188120 },
		{ 1658586909ULL, 1613148540 },
		{ 1660971491ULL, 1613329440 },
		{ 1692464211ULL, 1615402500 },
		{ 1719536397ULL, 1619293500 },
		{ 1721844091ULL, 1620224820 },
		{ 1807942741ULL, 1625520300 },
		{ 1972424006ULL, 1631669400 },
		{ 1974255900ULL, 1634000000 },
		{ 2078711279ULL, 1634321820 },
		{ 2120496865ULL, 1636714020 },
		{ 2138472342ULL, 1637590800 },
		{ 5186883095ULL, 1648764360 },
		{ 5318092331ULL, 1652024220 },
		{ 5362593868ULL, 1652024520 },
		{ 5409444610ULL, 1659025020 },
		{ 5416026704ULL, 1660925460 },
		{ 5465223076ULL, 1661710860 },
		{ 5499934702ULL, 1662130740 },
		{ 5608562550ULL, 1664012820 },
		{ 5666819340ULL, 1664112240 },
		{ 5778063231ULL, 1667477640 },
		{ 5802242180ULL, 1671821040 },
		{ 5853442730ULL, 1674866100 },
		{ 6020888206ULL, 1675534800 },
		{ 6057123350ULL, 1676198350 },
		{ 6058560984ULL, 1686907980 },
		{ 6182056052ULL, 1687870740 },
		{ 6279839148ULL, 1688399160 },
		{ 6321562426ULL, 1688486760 },
		{ 6386727079ULL, 1691696880 },
		{ 6429580803ULL, 1692082680 },
		{ 6813121418ULL, 1698489600 },
		{ 6865576492ULL, 1699052400 },
		{ 6925870357ULL, 1701192327 },
		{ 7000000000ULL, 1711889200 },
		{ 7103700000ULL, 1713866400 },
		{ 7107400000ULL, 1718272800 },
		{ 7366200000ULL, 1723024800 },
		{ 7398600000ULL, 1723024800 },
		{ 7423300000ULL, 1723716000 },
		{ 7444300000ULL, 1723975200 },
		{ 7469400000ULL, 1725098400 },
		{ 7469700000ULL, 1726221600 },
		{ 7533900000ULL, 1726480800 },
		{ 7625100000ULL, 1727690400 },
		{ 7654300000ULL, 1728208800 },
		{ 7657400000ULL, 1731841200 },
		{ 7683400000ULL, 1732446000 },
		{ 7939700000ULL, 1732791600 },
		{ 7958700000ULL, 1735642800 },
		{ 8085100000ULL, 1738494000 },
		{ 8102800000ULL, 1739012400 },
		{ 8174700000ULL, 1740567600 },
		{ 8178600000ULL, 1740999600 },
		{ 9299605786ULL, 1795132800 },
	};
	if (id <= points.front().first) {
		return points.front().second;
	}
	for (auto i = 1; i != int(points.size()); ++i) {
		const auto &[toId, toDate] = points[i];
		if (id <= toId) {
			const auto &[fromId, fromDate] = points[i - 1];
			const auto ratio = double(id - fromId) / double(toId - fromId);
			return fromDate + TimeId(ratio * (toDate - fromDate));
		}
	}
	return points.back().second;
}

[[nodiscard]] QString RegistrationText(not_null<UserData*> user) {
	const auto exactMonth = user->registrationMonth();
	const auto exactYear = user->registrationYear();
	const auto exact = (exactMonth > 0) && (exactYear > 0);
	const auto date = exact
		? QDate(exactYear, exactMonth, 1)
		: base::unixtime::parse(
			RegistrationDate(
				user->id.value & PeerId::kChatTypeMask)).date();
	const auto &phrase = exact
		? tr::lng_exd_registered_exact
		: tr::lng_exd_registered;
	return phrase(
		tr::now,
		lt_date,
		langMonthOfYearFull(date.month(), date.year()));
}

[[nodiscard]] QString PeerDcText(not_null<PeerData*> peer) {
	auto dc = int(peer->owner().statsDcId(peer));
	if (!dc) {
		dc = PeerDcId(peer);
	}
	if (dc < 1) {
		return u"ID"_q;
	}
	const auto location = [&] {
		switch (dc) {
		case 1:
		case 3: return u"Miami FL, USA"_q;
		case 2:
		case 4: return u"Amsterdam, NL"_q;
		case 5: return u"Singapore, SG"_q;
		}
		return QString();
	}();
	return location.isEmpty()
		? (u"DC"_q + QString::number(dc))
		: (u"DC"_q + QString::number(dc) + u", "_q + location);
}

[[nodiscard]] rpl::producer<TextWithEntities> UsernamesSubtext(
		not_null<PeerData*> peer,
		rpl::producer<QString> fallback) {
	return rpl::combine(
		UsernamesValue(peer),
		std::move(fallback)
	) | rpl::map([](std::vector<TextWithEntities> usernames, QString text) {
		if (usernames.size() < 2) {
			return TextWithEntities{ .text = text };
		} else {
			auto result = TextWithEntities();
			result.append(tr::lng_info_usernames_label(tr::now));
			result.append(' ');
			auto &&subrange = ranges::make_subrange(
				begin(usernames) + 1,
				end(usernames));
			for (auto &username : std::move(subrange)) {
				const auto isLast = (usernames.back() == username);
				result.append(tr::link(
					'@' + base::take(username.text),
					username.entities.front().data()));
				if (!isLast) {
					result.append(u", "_q);
				}
			}
			return result;
		}
	});
}

[[nodiscard]] rpl::producer<TextWithEntities> TopicSubtext(
		not_null<PeerData*> peer) {
	return rpl::conditional(
		UsernamesValue(peer) | rpl::map([](std::vector<TextWithEntities> v) {
			return !v.empty();
		}),
		tr::lng_filters_link_subtitle(tr::marked),
		tr::lng_info_link_topic_label(tr::marked));
}

[[nodiscard]] Fn<void(QString)> UsernamesLinkCallback(
		not_null<PeerData*> peer,
		not_null<Window::SessionController*> controller,
		const QString &addToLink) {
	const auto weak = base::make_weak(controller);
	return [=](QString link) {
		if (link.startsWith(u"internal:"_q)) {
			Core::App().openInternalUrl(link,
				QVariant::fromValue(ClickHandlerContext{
					.sessionWindow = weak,
				}));
			return;
		} else if (!link.startsWith(u"https://"_q)) {
			link = peer->session().createInternalLinkFull(peer->username())
				+ addToLink;
		}
		if (!link.isEmpty()) {
			TextUtilities::SetClipboardText({ link });
			if (const auto strong = weak.get()) {
				strong->showToast({
					.text = {
						tr::lng_channel_public_link_copied(tr::now),
					},
					.iconLottie = u"toast/voip_invite"_q,
					.iconLottieSize = st::toastLottieIconSize,
				});
			}
		}
	};
}

[[nodiscard]] object_ptr<Ui::RpWidget> CreateSkipWidget(
		not_null<Ui::RpWidget*> parent) {
	return Ui::CreateSkipWidget(parent, st::infoProfileSkip);
}

[[nodiscard]] rpl::producer<TextWithEntities> AboutWithAdvancedValue(
		not_null<PeerData*> peer) {

	return AboutValue(
		peer
	) | rpl::map([=](TextWithEntities &&value) {
		if (ShowPeerId()) {
			using namespace Ui::Text;
			if (!value.empty()) {
				value.append("\n\n");
			}
			value.append(Italic(u"id: "_q));
			value.append(Link(Italic(PeerIdText(peer)), kPeerIdLinkIndex));
			if (const auto dc = PeerDcId(peer)) {
				value.append(Italic(u" · DC "_q + QString::number(dc)));
			}
		}
		if (ShowChannelJoinedBelowAbout.value()) {
			if (const auto channel = peer->asChannel()) {
				if (!channel->amCreator() && channel->inviteDate) {
					if (!value.empty()) {
						if (ShowPeerId()) {
							value.append("\n");
						} else {
							value.append("\n\n");
						}
					}
					using namespace Ui::Text;
					value.append((channel->isMegagroup()
						? tr::lng_you_joined_group
						: tr::lng_action_you_joined)(
							tr::now,
							tr::italic));
					value.append(Italic(": "));
					const auto raw = channel->inviteDate;
					value.append(Link(
						Italic(langDateTimeFull(base::unixtime::parse(raw))),
						"internal:~join_date~:show:" + QString::number(raw)));
				}
			}
		}
		return std::move(value);
	});
}

void SetupAboutPeerIdDrag(
		not_null<Ui::FlatLabel*> label,
		not_null<PeerData*> peer) {
	if (!ShowPeerId()) {
		return;
	}
	const auto id = PeerIdText(peer);
	AboutValue(
		peer
	) | rpl::on_next([=] {
		label->setLink(
			kPeerIdLinkIndex,
			std::make_shared<DraggableUrlClickHandler>(
				u"internal:~peer_id~:copy:"_q + id,
				id));
	}, label->lifetime());
}

[[nodiscard]] bool AreNonTrivialHours(const Data::WorkingHours &hours) {
	if (!hours) {
		return false;
	}
	const auto &intervals = hours.intervals.list;
	for (auto i = 0; i != 7; ++i) {
		const auto day = Data::WorkingInterval{ i * kDay, (i + 1) * kDay };
		for (const auto &interval : intervals) {
			const auto intersection = interval.intersected(day);
			if (intersection && intersection != day) {
				return true;
			}
		}
	}
	return false;
}

[[nodiscard]] TimeId OpensIn(
		const Data::WorkingIntervals &intervals,
		TimeId now) {
	using namespace Data;

	while (now < 0) {
		now += WorkingInterval::kWeek;
	}
	while (now > WorkingInterval::kWeek) {
		now -= WorkingInterval::kWeek;
	}
	auto closest = WorkingInterval::kWeek;
	for (const auto &interval : intervals.list) {
		if (interval.start <= now && interval.end > now) {
			return TimeId(0);
		} else if (interval.start > now && interval.start - now < closest) {
			closest = interval.start - now;
		} else if (interval.start < now) {
			const auto next = interval.start + WorkingInterval::kWeek - now;
			if (next < closest) {
				closest = next;
			}
		}
	}
	return closest;
}

[[nodiscard]] rpl::producer<QString> OpensInText(
		rpl::producer<TimeId> in,
		rpl::producer<bool> hoursExpanded,
		rpl::producer<QString> fallback) {
	return rpl::combine(
		std::move(in),
		std::move(hoursExpanded),
		std::move(fallback)
	) | rpl::map([](TimeId in, bool hoursExpanded, QString fallback) {
		return (!in || hoursExpanded)
			? std::move(fallback)
			: (in >= 86400)
			? tr::lng_info_hours_opens_in_days(tr::now, lt_count, in / 86400)
			: (in >= 3600)
			? tr::lng_info_hours_opens_in_hours(tr::now, lt_count, in / 3600)
			: tr::lng_info_hours_opens_in_minutes(
				tr::now,
				lt_count,
				std::max(in / 60, 1));
	});
}

[[nodiscard]] QString FormatDayTime(TimeId time) {
	const auto wrap = [](TimeId value) {
		const auto hours = value / 3600;
		const auto minutes = (value % 3600) / 60;
		return QString::number(hours).rightJustified(2, u'0')
			+ ':'
			+ QString::number(minutes).rightJustified(2, u'0');
	};
	return (time > kDay)
		? tr::lng_info_hours_next_day(tr::now, lt_time, wrap(time - kDay))
		: wrap(time == kDay ? 0 : time);
}

[[nodiscard]] QString JoinIntervals(const Data::WorkingIntervals &data) {
	auto result = QStringList();
	result.reserve(data.list.size());
	for (const auto &interval : data.list) {
		const auto start = FormatDayTime(interval.start);
		const auto end = FormatDayTime(interval.end);
		result.push_back(start + u" - "_q + end);
	}
	return result.join('\n');
}

[[nodiscard]] QString FormatDayHours(
		const Data::WorkingHours &hours,
		const Data::WorkingIntervals &mine,
		bool my,
		int day) {
	using namespace Data;

	const auto local = ExtractDayIntervals(hours.intervals, day);
	if (IsFullOpen(local)) {
		return tr::lng_info_hours_open_full(tr::now);
	}
	const auto use = my ? ExtractDayIntervals(mine, day) : local;
	if (!use) {
		return tr::lng_info_hours_closed(tr::now);
	}
	return JoinIntervals(use);
}

[[nodiscard]] Data::WorkingIntervals ShiftedIntervals(
		Data::WorkingIntervals intervals,
		int delta) {
	auto &list = intervals.list;
	if (!delta || list.empty()) {
		return { std::move(list) };
	}
	for (auto &interval : list) {
		interval.start += delta;
		interval.end += delta;
	}
	while (list.front().start < 0) {
		constexpr auto kWeek = Data::WorkingInterval::kWeek;
		const auto first = list.front();
		if (first.end > 0) {
			list.push_back({ first.start + kWeek, kWeek });
			list.front().start = 0;
		} else {
			list.push_back(first.shifted(kWeek));
			list.erase(list.begin());
		}
	}
	return intervals.normalized();
}

[[nodiscard]] object_ptr<Ui::SlideWrap<>> CreateWorkingHours(
		not_null<QWidget*> parent,
		not_null<UserData*> user) {
	using namespace Data;

	auto result = object_ptr<Ui::SlideWrap<Ui::RoundButton>>(
		parent,
		object_ptr<Ui::RoundButton>(
			parent,
			rpl::single(QString()),
			st::infoHoursOuter),
		st::infoProfileLabeledPadding - st::infoHoursOuterMargin);
	Ui::SetupGroupedRowBackground(result.data());
	const auto button = result->entity();
	button->setTextTransform(Ui::RoundButtonTextTransform::ToUpper);
	const auto inner = Ui::CreateChild<Ui::VerticalLayout>(button);
	button->widthValue() | rpl::on_next([=](int width) {
		const auto margin = st::infoHoursOuterMargin;
		inner->resizeToWidth(width - margin.left() - margin.right());
		inner->move(margin.left(), margin.top());
	}, inner->lifetime());
	inner->heightValue() | rpl::on_next([=](int height) {
		const auto margin = st::infoHoursOuterMargin;
		height += margin.top() + margin.bottom();
		button->resize(button->width(), height);
	}, inner->lifetime());

	const auto info = &user->owner().businessInfo();

	struct State {
		rpl::variable<WorkingHours> hours;
		rpl::variable<TimeId> time;
		rpl::variable<int> day;
		rpl::variable<int> timezoneDelta;

		rpl::variable<WorkingIntervals> mine;
		rpl::variable<WorkingIntervals> mineByDays;
		rpl::variable<TimeId> opensIn;
		rpl::variable<bool> opened;
		rpl::variable<bool> expanded;
		rpl::variable<bool> nonTrivial;
		rpl::variable<bool> myTimezone;

		rpl::event_stream<> recounts;
	};
	const auto state = inner->lifetime().make_state<State>();

	auto recounts = state->recounts.events_starting_with_copy(rpl::empty);
	const auto recount = [=] {
		state->recounts.fire({});
	};

	state->hours = user->session().changes().peerFlagsValue(
		user,
		PeerUpdate::Flag::BusinessDetails
	) | rpl::map([=] {
		return user->businessDetails().hours;
	});
	state->nonTrivial = state->hours.value() | rpl::map(AreNonTrivialHours);

	const auto seconds = QTime::currentTime().msecsSinceStartOfDay() / 1000;
	const auto inMinute = seconds % 60;
	const auto firstTick = inMinute ? (61 - inMinute) : 1;
	state->time = rpl::single(rpl::empty) | rpl::then(
		base::timer_once(firstTick * crl::time(1000))
	) | rpl::then(
		base::timer_each(60 * crl::time(1000))
	) | rpl::map([] {
		const auto local = QDateTime::currentDateTime();
		const auto day = local.date().dayOfWeek() - 1;
		const auto seconds = local.time().msecsSinceStartOfDay() / 1000;
		return day * kDay + seconds;
	});

	state->day = state->time.value() | rpl::map([](TimeId time) {
		return time / kDay;
	});
	state->timezoneDelta = rpl::combine(
		state->hours.value(),
		info->timezonesValue()
	) | rpl::filter([](
			const WorkingHours &hours,
			const Timezones &timezones) {
		return ranges::contains(
			timezones.list,
			hours.timezoneId,
			&Timezone::id);
	}) | rpl::map([](WorkingHours &&hours, const Timezones &timezones) {
		const auto &list = timezones.list;
		const auto closest = FindClosestTimezoneId(list);
		const auto i = ranges::find(list, closest, &Timezone::id);
		const auto j = ranges::find(list, hours.timezoneId, &Timezone::id);
		Assert(i != end(list));
		Assert(j != end(list));
		return i->utcOffset - j->utcOffset;
	});

	state->mine = rpl::combine(
		state->hours.value(),
		state->timezoneDelta.value()
	) | rpl::map([](WorkingHours &&hours, int delta) {
		return ShiftedIntervals(hours.intervals, delta);
	});

	state->opensIn = rpl::combine(
		state->mine.value(),
		state->time.value()
	) | rpl::map([](const WorkingIntervals &mine, TimeId time) {
		return OpensIn(mine, time);
	});
	state->opened = state->opensIn.value() | rpl::map(rpl::mappers::_1 == 0);

	state->mineByDays = rpl::combine(
		state->hours.value(),
		state->timezoneDelta.value()
	) | rpl::map([](WorkingHours &&hours, int delta) {
		auto full = std::array<bool, 7>();
		auto withoutFullDays = hours.intervals;
		for (auto i = 0; i != 7; ++i) {
			if (IsFullOpen(ExtractDayIntervals(hours.intervals, i))) {
				full[i] = true;
				withoutFullDays = ReplaceDayIntervals(
					withoutFullDays,
					i,
					Data::WorkingIntervals());
			}
		}
		auto result = ShiftedIntervals(withoutFullDays, delta);
		for (auto i = 0; i != 7; ++i) {
			if (full[i]) {
				result = ReplaceDayIntervals(
					result,
					i,
					Data::WorkingIntervals{ { { 0, kDay } } });
			}
		}
		return result;
	});

	const auto dayHoursText = [=](int day) {
		return rpl::combine(
			state->hours.value(),
			state->mineByDays.value(),
			state->myTimezone.value()
		) | rpl::map([=](
				const WorkingHours &hours,
				const WorkingIntervals &mine,
				bool my) {
			return FormatDayHours(hours, mine, my, day);
		});
	};
	const auto dayHoursTextValue = [=](rpl::producer<int> day) {
		return std::move(day)
			| rpl::map(dayHoursText)
			| rpl::flatten_latest();
	};

	const auto openedWrap = inner->add(object_ptr<Ui::RpWidget>(inner));
	const auto opened = Ui::CreateChild<Ui::FlatLabel>(
		openedWrap,
		rpl::conditional(
			state->opened.value(),
			tr::lng_info_work_open(),
			tr::lng_info_work_closed()
		) | rpl::after_next(recount),
		st::infoHoursState);
	opened->setAttribute(Qt::WA_TransparentForMouseEvents);
	const auto timing = Ui::CreateChild<Ui::FlatLabel>(
		openedWrap,
		OpensInText(
			state->opensIn.value(),
			state->expanded.value(),
			dayHoursTextValue(state->day.value())
		) | rpl::after_next(recount),
		st::infoHoursValue);
	const auto timingArrow = Ui::CreateChild<Ui::RpWidget>(openedWrap);
	timingArrow->resize(Size(timing->st().style.font->height));
	timing->setAttribute(Qt::WA_TransparentForMouseEvents);
	state->opened.value() | rpl::on_next([=](bool value) {
		opened->setTextColorOverride(value
			? st::boxTextFgGood->c
			: st::boxTextFgError->c);
	}, opened->lifetime());

	rpl::combine(
		openedWrap->widthValue(),
		opened->heightValue(),
		timing->sizeValue()
	) | rpl::on_next([=](int width, int h1, QSize size) {
		opened->moveToLeft(0, 0, width);
		timingArrow->moveToRight(0, 0, width);
		timing->moveToRight(timingArrow->width(), 0, width);

		const auto margins = opened->getMargins();
		const auto added = margins.top() + margins.bottom();
		openedWrap->resize(width, std::max(h1, size.height()) - added);
	}, openedWrap->lifetime());

	rpl::combine(
		state->opened.value(),
		state->opensIn.value(),
		state->expanded.value(),
		dayHoursTextValue(state->day.value())
	) | rpl::on_next([=](
			bool opened,
			TimeId opensIn,
			bool expanded,
			const QString &timing) {
		const auto status = (opened
			? tr::lng_info_work_open
			: tr::lng_info_work_closed)(tr::now);
		const auto when = (!opensIn || expanded)
			? timing
			: (opensIn >= 86400)
			? tr::lng_info_hours_opens_in_days(tr::now, lt_count, opensIn / 86400)
			: (opensIn >= 3600)
			? tr::lng_info_hours_opens_in_hours(tr::now, lt_count, opensIn / 3600)
			: tr::lng_info_hours_opens_in_minutes(
				tr::now,
				lt_count,
				std::max(opensIn / 60, 1));
		button->setAccessibleName(
			tr::lng_info_hours_label(tr::now) + ": " + status + ", " + when);
	}, inner->lifetime());

	const auto labelWrap = inner->add(object_ptr<Ui::RpWidget>(inner));
	const auto label = Ui::CreateChild<Ui::FlatLabel>(
		labelWrap,
		tr::lng_info_hours_label(),
		st::infoLabel);
	label->setAttribute(Qt::WA_TransparentForMouseEvents);
	auto linkText = rpl::combine(
		state->nonTrivial.value(),
		state->hours.value(),
		state->mine.value(),
		state->myTimezone.value()
	) | rpl::map([=](
			bool complex,
			const WorkingHours &hours,
			const WorkingIntervals &mine,
			bool my) {
		return (!complex || hours.intervals == mine)
			? rpl::single(QString())
			: my
			? tr::lng_info_hours_my_time()
			: tr::lng_info_hours_local_time();
	}) | rpl::flatten_latest();
	const auto link = Ui::CreateChild<Ui::RoundButton>(
		labelWrap,
		std::move(linkText),
		st::defaultTableSmallButton);
	link->setClickedCallback([=] {
		state->myTimezone = !state->myTimezone.current();
		state->expanded = true;
	});
	rpl::combine(
		state->nonTrivial.value(),
		state->hours.value(),
		state->mine.value()
	) | rpl::on_next([=](
			bool complex,
			const WorkingHours &hours,
			const WorkingIntervals &mine) {
		link->setVisible(complex && hours.intervals != mine);
	}, link->lifetime());

	rpl::combine(
		labelWrap->widthValue(),
		label->heightValue(),
		link->sizeValue()
	) | rpl::on_next([=](int width, int h1, QSize size) {
		label->moveToLeft(0, 0, width);
		link->moveToRight(0, 0, width);

		const auto margins = label->getMargins();
		const auto added = margins.top() + margins.bottom();
		labelWrap->resize(width, std::max(h1, size.height()) - added);
	}, labelWrap->lifetime());

	const auto other = inner->add(
		object_ptr<Ui::SlideWrap<Ui::VerticalLayout>>(
			inner,
			object_ptr<Ui::VerticalLayout>(inner)));
	other->toggleOn(state->expanded.value(), anim::type::normal);
	constexpr auto kSlideDuration = float64(st::slideWrapDuration);
	other->setDuration(kSlideDuration);
	{
		const auto arrowAnimation
			= other->lifetime().make_state<Ui::Animations::Basic>();
		arrowAnimation->init([=] {
			timingArrow->update();
			if (!other->animating()) {
				arrowAnimation->stop();
			}
		});
		timingArrow->paintRequest() | rpl::on_next([=] {
			auto p = QPainter(timingArrow);
			const auto progress = other->animating()
				? (crl::now() - arrowAnimation->started()) / kSlideDuration
				: 1.;

			const auto path = Ui::ToggleUpDownArrowPath(
				timingArrow->width() / 2,
				timingArrow->height() / 2,
				st::infoHoursArrowSize,
				st::mainMenuToggleFourStrokes,
				other->toggled() ? progress : 1 - progress);

			auto hq = PainterHighQualityEnabler(p);
			p.fillPath(path, timing->st().textFg);
		}, timingArrow->lifetime());
		state->expanded.value() | rpl::on_next([=] {
			arrowAnimation->start();
		}, other->lifetime());
	}

	other->finishAnimating();
	const auto days = other->entity();

	for (auto i = 1; i != 7; ++i) {
		const auto dayWrap = days->add(
			object_ptr<Ui::RpWidget>(other),
			QMargins(0, st::infoHoursDaySkip, 0, 0));
		auto label = state->day.value() | rpl::map([=](int day) {
			switch ((day + i) % 7) {
			case 0: return tr::lng_hours_monday();
			case 1: return tr::lng_hours_tuesday();
			case 2: return tr::lng_hours_wednesday();
			case 3: return tr::lng_hours_thursday();
			case 4: return tr::lng_hours_friday();
			case 5: return tr::lng_hours_saturday();
			case 6: return tr::lng_hours_sunday();
			}
			Unexpected("Index in working hours.");
		}) | rpl::flatten_latest();
		const auto dayLabel = Ui::CreateChild<Ui::FlatLabel>(
			dayWrap,
			std::move(label),
			st::infoHoursDayLabel);
		dayLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
		const auto dayHours = Ui::CreateChild<Ui::FlatLabel>(
			dayWrap,
			dayHoursTextValue(state->day.value()
				| rpl::map((rpl::mappers::_1 + i) % 7)),
			st::infoHoursValue);
		dayHours->setAttribute(Qt::WA_TransparentForMouseEvents);
		rpl::combine(
			dayWrap->widthValue(),
			dayLabel->heightValue(),
			dayHours->sizeValue()
		) | rpl::on_next([=](int width, int h1, QSize size) {
			dayLabel->moveToLeft(0, 0, width);
			dayHours->moveToRight(0, 0, width);

			const auto margins = dayLabel->getMargins();
			const auto added = margins.top() + margins.bottom();
			dayWrap->resize(width, std::max(h1, size.height()) - added);
		}, dayWrap->lifetime());
	}

	button->setClickedCallback([=] {
		state->expanded = !state->expanded.current();
	});

	result->toggleOn(state->hours.value(
	) | rpl::map([](const WorkingHours &data) {
		return bool(data);
	}));

	return result;
}

void DeleteContactNote(
		not_null<UserData*> user,
		Fn<void(const QString &)> showError = nullptr) {
	user->session().api().request(MTPcontacts_UpdateContactNote(
		user->inputUser(),
		MTP_textWithEntities(MTP_string(), MTP_vector<MTPMessageEntity>())
	)).done([=] {
		user->setNote(TextWithEntities());
	}).fail([=](const MTP::Error &error) {
		if (showError) {
			showError(error.description());
		}
	}).send();
}

[[nodiscard]] object_ptr<Ui::SlideWrap<>> CreateNotes(
		not_null<QWidget*> parent,
		not_null<Window::SessionController*> controller,
		not_null<UserData*> user) {
	auto allNotesText = user->session().changes().peerFlagsValue(
		user,
		Data::PeerUpdate::Flag::FullInfo
	) | rpl::map([=] {
		return user->note();
	});

	auto notesText = rpl::duplicate(
		allNotesText
	) | rpl::filter([](const TextWithEntities &note) {
		return !note.text.isEmpty();
	});

	auto result = object_ptr<Ui::SlideWrap<Ui::VerticalLayout>>(
		parent,
		object_ptr<Ui::VerticalLayout>(parent));
	result->toggleOn(rpl::duplicate(
		allNotesText
	) | rpl::map([](const TextWithEntities &note) {
		return !note.text.isEmpty();
	}));
	result->finishAnimating();

	const auto notesContainer = result->entity();

	const auto context = Ui::Text::MarkedContext{
		.customEmojiFactory = user->owner().customEmojiManager().factory(
			Data::CustomEmojiManager::SizeTag::Normal)
	};

	auto notesLine = CreateTextWithLabel(
		notesContainer,
		tr::lng_info_notes_label(TextWithEntities::Simple),
		rpl::duplicate(notesText),
		st::infoLabel,
		st::infoLabeled,
		st::infoProfileLabeledPadding);

	std::move(
		notesText
	) | rpl::on_next([=, raw = notesLine.text](
			TextWithEntities note) {
		TextUtilities::ParseEntities(note, TextParseLinks);
		raw->setMarkedText(note, context);
	}, notesLine.text->lifetime());

	notesLine.text->setContextMenuHook([=, raw = notesLine.text](
			Ui::FlatLabel::ContextMenuRequest request) {
		raw->fillContextMenu(request);
		const auto addAction = Ui::Menu::CreateAddActionCallback(
			request.menu);
		addAction({
			.text = tr::lng_edit_note(tr::now),
			.handler = [=] {
				controller->window().show(
					Box(EditContactNoteBox, controller, user));
			},
		});
		addAction({
			.text = tr::lng_delete_note(tr::now),
			.handler = [=] {
				DeleteContactNote(user, [=](const QString &error) {
					controller->showToast(error);
				});
			},
			.isAttention = true,
		});
	});

	rpl::merge(
		notesLine.wrap->events(),
		notesLine.subtext->events()
	) | rpl::on_next([=, raw = notesLine.text](not_null<QEvent*> e) {
		if (e->type() == QEvent::ContextMenu) {
			const auto ce = static_cast<QContextMenuEvent*>(e.get());
			QCoreApplication::postEvent(
				raw,
				new QContextMenuEvent(
					ce->reason(),
					ce->pos(),
					ce->globalPos()));
		}
	}, notesLine.wrap->lifetime());

	const auto subtextLabel = Ui::CreateChild<Ui::FlatLabel>(
		notesLine.wrap->entity(),
		tr::lng_info_notes_private(tr::now),
		st::infoLabel);
	subtextLabel->setAttribute(Qt::WA_TransparentForMouseEvents);

	rpl::combine(
		notesLine.wrap->entity()->widthValue(),
		notesLine.subtext->geometryValue()
	) | rpl::on_next([=, skip = st::lineWidth * 5](
			int width,
			const QRect &subtextGeometry) {
		subtextLabel->moveToRight(
			0,
			subtextGeometry.y() + skip,
			width);
	}, subtextLabel->lifetime());

	notesContainer->add(std::move(notesLine.wrap));

	return result;
}

[[nodiscard]] object_ptr<Ui::SlideWrap<>> CreateBirthday(
		not_null<QWidget*> parent,
		not_null<Window::SessionController*> controller,
		not_null<UserData*> user) {
	using namespace Data;

	auto result = object_ptr<Ui::SlideWrap<Ui::RoundButton>>(
		parent,
		object_ptr<Ui::RoundButton>(
			parent,
			rpl::single(QString()),
			st::infoHoursOuter),
		st::infoProfileLabeledPadding - st::infoHoursOuterMargin);
	result->setDuration(st::infoSlideDuration);
	Ui::SetupGroupedRowBackground(result.data());
	const auto button = result->entity();
	button->setTextTransform(Ui::RoundButtonTextTransform::ToUpper);

	auto outer = Ui::CreateChild<Ui::SlideWrap<Ui::VerticalLayout>>(
		button,
		object_ptr<Ui::VerticalLayout>(button),
		st::infoHoursOuterMargin);
	const auto layout = outer->entity();
	layout->setAttribute(Qt::WA_TransparentForMouseEvents);

	auto birthday = BirthdayValue(
		user
	) | rpl::start_spawning(result->lifetime());

	auto label = BirthdayLabelText(rpl::duplicate(birthday));
	auto text = BirthdayValueMarkedText(user, rpl::duplicate(birthday));

	const auto giftIcon = Ui::CreateChild<Ui::RpWidget>(layout);
	giftIcon->resize(st::birthdayTodayIcon.size());
	layout->sizeValue() | rpl::on_next([=](QSize size) {
		giftIcon->moveToRight(
			0,
			(size.height() - giftIcon->height()) / 2,
			size.width());
	}, giftIcon->lifetime());
	giftIcon->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(giftIcon);
		st::birthdayTodayIcon.paint(p, 0, 0, giftIcon->width());
	}, giftIcon->lifetime());

	rpl::duplicate(
		birthday
	) | rpl::map([](Data::Birthday value) {
		return Data::IsBirthdayTodayValue(value);
	}) | rpl::flatten_latest(
	) | rpl::distinct_until_changed(
	) | rpl::on_next([=](bool today) {
		const auto disable = !today && user->session().premiumCanBuy();
		button->setDisabled(disable);
		button->setAttribute(Qt::WA_TransparentForMouseEvents, disable);
		button->clearState();
		giftIcon->setVisible(!disable);
	}, result->lifetime());

	BirthdayValueText(
		rpl::duplicate(birthday),
		true
	) | rpl::on_next([=](const QString &accessibleText) {
		button->setAccessibleName(
			tr::lng_info_birthday_label(tr::now) + ": " + accessibleText);
	}, button->lifetime());

	auto nonEmptyText = std::move(
		text
	) | rpl::before_next([slide = result.data()](
			const TextWithEntities &value) {
		if (value.text.isEmpty()) {
			slide->hide(anim::type::normal);
		}
	}) | rpl::filter([](const TextWithEntities &value) {
		return !value.text.isEmpty();
	}) | rpl::after_next([slide = result.data()](
			const TextWithEntities &value) {
		slide->show(anim::type::normal);
	});
	layout->add(object_ptr<Ui::FlatLabel>(
		layout,
		std::move(nonEmptyText),
		st::birthdayLabeled,
		st::defaultPopupMenu,
		Ui::Text::MarkedContext{
			.customEmojiFactory = user->owner().customEmojiManager().factory(
				Data::CustomEmojiManager::SizeTag::Normal),
		}));
	layout->add(Ui::CreateSkipWidget(layout, st::infoLabelSkip));
	layout->add(object_ptr<Ui::FlatLabel>(
		layout,
		std::move(
			label
		) | rpl::after_next([=] {
			layout->resizeToWidth(layout->widthNoMargins());
		}),
		st::birthdayLabel));
	result->finishAnimating();

	Ui::ResizeFitChild(button, outer);

	button->setClickedCallback([=] {
		if (!button->isDisabled()) {
			Ui::ShowStarGiftBox(controller, user);
		}
	});

	return result;
}

template <typename Text, typename ToggleOn, typename Callback>
auto AddActionButton(
		not_null<Ui::VerticalLayout*> parent,
		Text &&text,
		ToggleOn &&toggleOn,
		Callback &&callback,
		const style::icon *icon,
		const style::SettingsButton &st = st::infoSharedMediaButton) {
	auto result = parent->add(object_ptr<Ui::SlideWrap<Ui::SettingsButton>>(
		parent,
		object_ptr<Ui::SettingsButton>(
			parent,
			std::move(text),
			st))
	);
	result->setDuration(
		st::infoSlideDuration
	)->toggleOn(
		std::move(toggleOn)
	)->entity()->addClickHandler(std::move(callback));
	result->finishAnimating();
	if (icon) {
		object_ptr<Profile::FloatingIcon>(
			result,
			*icon,
			st::infoSharedMediaButtonIconPosition);
	}
	return result;
};

template <typename Text, typename ToggleOn, typename Callback>
auto AddMainButton(
		not_null<Ui::VerticalLayout*> parent,
		Text &&text,
		ToggleOn &&toggleOn,
		Callback &&callback,
		Ui::MultiSlideTracker *tracker = nullptr,
		Ui::MultiSlideTracker *buttonTracker = nullptr,
		const style::SettingsButton &st = st::infoMainButton) {
	const auto grouped = style::Md3Grouped();
	const auto button = AddActionButton(
		parent,
		std::move(text) | rpl::map([=](const QString &value) {
			return grouped ? value : tr::upper(value);
		}),
		std::move(toggleOn),
		std::move(callback),
		nullptr,
		st);
	if (tracker) {
		tracker->track(button);
	}
	if (buttonTracker) {
		buttonTracker->track(button);
	}
	return button->entity();
}

rpl::producer<CreditsAmount> AddCurrencyAction(
		not_null<UserData*> user,
		not_null<Ui::VerticalLayout*> wrap,
		not_null<Controller*> controller) {
	struct State final {
		rpl::variable<CreditsAmount> balance;
		Ui::Text::CustomEmojiHelper helper;
	};
	const auto state = wrap->lifetime().make_state<State>();
	const auto parentController = controller->parentController();
	const auto wrapButton = AddActionButton(
		wrap,
		tr::lng_manage_peer_bot_balance_currency(),
		state->balance.value(
		) | rpl::map(rpl::mappers::_1 > CreditsAmount(0)),
		[=] { parentController->showSection(Info::ChannelEarn::Make(user)); },
		nullptr);
	{
		const auto button = wrapButton->entity();
		const auto icon = Ui::CreateChild<Ui::RpWidget>(button);
		icon->resize(st::infoIconReport.size());
		const auto image = Ui::Earn::MenuIconCurrency(icon->size());
		icon->paintRequest() | rpl::on_next([=] {
			auto p = QPainter(icon);
			p.drawImage(0, 0, image);
		}, icon->lifetime());

		button->sizeValue(
		) | rpl::on_next([=](const QSize &size) {
			icon->move(st::infoEarnCurrencyIconPosition);
		}, icon->lifetime());
	}
	const auto balance = user->session().credits().balanceCurrency(user->id);
	if (balance) {
		state->balance = balance;
	}
	{
		const auto weak = base::make_weak(wrap);
		const auto currencyLoadLifetime
			= std::make_shared<rpl::lifetime>();
		const auto currencyLoad
			= currencyLoadLifetime->make_state<Api::EarnStatistics>(user);
		const auto done = [=](CreditsAmount balance) {
			if ([[maybe_unused]] const auto strong = weak.get()) {
				state->balance = balance;
				currencyLoadLifetime->destroy();
			}
		};
		currencyLoad->request() | rpl::on_error_done(
			[=](const QString &error) {
				done(CreditsAmount(0, CreditsType::Ton));
			},
			[=] { done(currencyLoad->data().currentBalance); },
			*currencyLoadLifetime);
	}
	const auto &st = st::infoSharedMediaButton;
	const auto button = wrapButton->entity();
	const auto name = Ui::CreateChild<Ui::FlatLabel>(button, st.rightLabel);
	const auto icon = state->helper.paletteDependent({ .factory = [=] {
		return Ui::Earn::IconCurrencyTwoTone(
			st.rightLabel.style.font,
			st.rightLabel.textFg->c);
	}, .margin = st::channelEarnCurrencyCommonMargins });
	name->show();
	rpl::combine(
		button->widthValue(),
		tr::lng_manage_peer_bot_balance_currency(),
		state->balance.value()
	) | rpl::on_next([=, &st](
			int width,
			const QString &button,
			CreditsAmount balance) {
		const auto available = width
			- rect::m::sum::h(st.padding)
			- st.style.font->width(button)
			- st::settingsButtonRightSkip;
		name->setMarkedText(
			base::duplicate(icon)
				.append(QChar(' '))
				.append(Info::ChannelEarn::MajorPart(balance))
				.append(Info::ChannelEarn::MinorPart(balance)),
			state->helper.context());
		name->resizeToNaturalWidth(available);
		name->moveToRight(st::settingsButtonRightSkip, st.padding.top());
	}, name->lifetime());
	name->setAttribute(Qt::WA_TransparentForMouseEvents);
	wrapButton->finishAnimating();
	return state->balance.value();
}

rpl::producer<CreditsAmount> AddCreditsAction(
		not_null<UserData*> user,
		not_null<Ui::VerticalLayout*> wrap,
		not_null<Controller*> controller) {
	struct State final {
		rpl::variable<CreditsAmount> balance;
	};
	const auto state = wrap->lifetime().make_state<State>();
	const auto parentController = controller->parentController();
	const auto wrapButton = AddActionButton(
		wrap,
		tr::lng_manage_peer_bot_balance_credits(),
		state->balance.value(
		) | rpl::map(rpl::mappers::_1 > CreditsAmount(0)),
		[=] { parentController->showSection(Info::BotEarn::Make(user)); },
		nullptr);
	{
		const auto button = wrapButton->entity();
		const auto icon = Ui::CreateChild<Ui::RpWidget>(button);
		const auto image = Ui::Earn::MenuIconCredits();
		icon->resize(image.size() / style::DevicePixelRatio());
		icon->paintRequest() | rpl::on_next([=] {
			auto p = QPainter(icon);
			p.drawImage(0, 0, image);
		}, icon->lifetime());

		button->sizeValue(
		) | rpl::on_next([=](const QSize &size) {
			icon->move(st::infoEarnCreditsIconPosition);
		}, icon->lifetime());
	}
	if (const auto balance = user->session().credits().balance(user->id)) {
		state->balance = balance;
	}
	{
		const auto api = wrap->lifetime().make_state<Api::CreditsStatus>(
			user);
		api->request({}, [=](Data::CreditsStatusSlice data) {
			state->balance = data.balance;
		});
	}
	const auto &st = st::infoSharedMediaButton;
	const auto button = wrapButton->entity();
	const auto name = Ui::CreateChild<Ui::FlatLabel>(button, st.rightLabel);

	auto helper = Ui::Text::CustomEmojiHelper();
	const auto icon = helper.paletteDependent(Ui::Earn::IconCreditsEmoji());
	const auto context = helper.context([=] { name->update(); });
	name->show();
	rpl::combine(
		button->widthValue(),
		tr::lng_manage_peer_bot_balance_credits(),
		state->balance.value()
	) | rpl::on_next([=, &st](
			int width,
			const QString &button,
			CreditsAmount balance) {
		const auto available = width
			- rect::m::sum::h(st.padding)
			- st.style.font->width(button)
			- st::settingsButtonRightSkip;
		name->setMarkedText(
			base::duplicate(icon)
				.append(QChar(' '))
				.append(Lang::FormatCreditsAmountDecimal(balance)),
			context);
		name->resizeToNaturalWidth(available);
		name->moveToRight(st::settingsButtonRightSkip, st.padding.top());
	}, name->lifetime());
	name->setAttribute(Qt::WA_TransparentForMouseEvents);
	wrapButton->finishAnimating();
	return state->balance.value();
}

using BlockPart = Ui::VerticalBlocks::Part;

class DetailsFiller {
public:
	DetailsFiller(
		not_null<Controller*> controller,
		Ui::VerticalBlocks blocks,
		not_null<PeerData*> peer,
		Origin origin);
	DetailsFiller(
		not_null<Controller*> controller,
		Ui::VerticalBlocks blocks,
		not_null<Data::SavedSublist*> sublist);
	DetailsFiller(
		not_null<Controller*> controller,
		Ui::VerticalBlocks blocks,
		not_null<Data::ForumTopic*> topic);

	void buildBlocks();

private:
	[[nodiscard]] BlockPart makePersonalChannel(not_null<UserData*> user);
	[[nodiscard]] BlockPart makeInfo();
	[[nodiscard]] BlockPart makeAddAsContact(not_null<UserData*> user);
	void addBotVerify();
	void addMainApp(not_null<UserData*> user);
	[[nodiscard]] BlockPart makeBotPermissions(not_null<UserData*> user);
	void addManagedBotFooter(not_null<UserData*> managerUser);
	[[nodiscard]] BlockPart makeInviteToBot(not_null<UserData*> bot);
	[[nodiscard]] BlockPart makeReportOrDeleteReaction();
	[[nodiscard]] BlockPart makeViewChannel(not_null<ChannelData*> channel);
	[[nodiscard]] BlockPart makeCommunityLink(not_null<PeerData*> peer);
	void addCommunityHiddenNote();
	[[nodiscard]] BlockPart makeTopicsList(not_null<Data::Forum*> forum);

	[[nodiscard]] BlockPart makeDeleteReactionSection(GroupReactionOrigin data);
	[[nodiscard]] BlockPart makeReportReactionSection(
		GroupReactionOrigin data,
		bool ban);

	not_null<Controller*> _controller;
	Ui::VerticalBlocks _blocks;
	not_null<PeerData*> _peer;
	Data::ForumTopic *_topic = nullptr;
	Data::SavedSublist *_sublist = nullptr;
	Origin _origin;

};

class ActionsFiller {
public:
	ActionsFiller(
		not_null<Controller*> controller,
		Ui::VerticalBlocks blocks,
		not_null<PeerData*> peer);

	void fill();

private:
	void startPart();
	void startBlock();
	void addAffiliateProgram(not_null<UserData*> user);
	void addBalanceActions(not_null<UserData*> user);
	void addInviteToGroupAction(not_null<UserData*> user);
	void addShareContactAction(not_null<UserData*> user);
	void addEditContactAction(not_null<UserData*> user);
	void addDeleteContactAction(not_null<UserData*> user);
	void addBotCommandActions(not_null<UserData*> user);
	void addFastButtonsMode(not_null<UserData*> user);
	void addReportAction();
	void addBlockAction(not_null<UserData*> user);
	void addLeaveChannelAction(not_null<ChannelData*> channel);
	void addJoinChannelAction(not_null<ChannelData*> channel);
	void fillUserActions(not_null<UserData*> user);
	void fillChannelActions(not_null<ChannelData*> channel);

	not_null<Controller*> _controller;
	Ui::VerticalBlocks _blocks;
	not_null<PeerData*> _peer;
	Ui::VerticalLayout *_wrap = nullptr;

};

void ReportReactionBox(
		not_null<Ui::GenericBox*> box,
		not_null<Window::SessionController*> controller,
		not_null<PeerData*> participant,
		GroupReactionOrigin data,
		bool ban,
		Fn<void()> sent) {
	box->setTitle(tr::lng_report_reaction_title());
	box->addRow(object_ptr<Ui::FlatLabel>(
		box,
		tr::lng_report_reaction_about(),
		st::boxLabel));
	const auto check = ban
		? box->addRow(
			object_ptr<Ui::Checkbox>(
				box,
				tr::lng_report_and_ban_button(tr::now),
				true),
			st::boxRowPadding + QMargins{ 0, st::boxLittleSkip, 0, 0 })
		: nullptr;
	box->addButton(tr::lng_report_button(), [=] {
		const auto chat = data.group->asChat();
		const auto channel = data.group->asMegagroup();
		if (check && check->checked()) {
			if (chat) {
				chat->session().api().chatParticipants().kick(
					chat,
					participant);
			} else if (channel) {
				channel->session().api().chatParticipants().kick(
					channel,
					participant,
					ChatRestrictionsInfo());
			}
		}
		Api::ReportReaction(
			controller->uiShow(),
			data.group,
			data.messageId,
			participant);
		sent();
		box->closeBox();
	}, st::attentionBoxButton);
	box->addButton(tr::lng_cancel(), [=] {
		box->closeBox();
	});
}

DetailsFiller::DetailsFiller(
	not_null<Controller*> controller,
	Ui::VerticalBlocks blocks,
	not_null<PeerData*> peer,
	Origin origin)
: _controller(controller)
, _blocks(blocks)
, _peer(peer)
, _origin(origin) {
}

DetailsFiller::DetailsFiller(
	not_null<Controller*> controller,
	Ui::VerticalBlocks blocks,
	not_null<Data::SavedSublist*> sublist)
: _controller(controller)
, _blocks(blocks)
, _peer(sublist->sublistPeer())
, _sublist(sublist) {
}

DetailsFiller::DetailsFiller(
	not_null<Controller*> controller,
	Ui::VerticalBlocks blocks,
	not_null<Data::ForumTopic*> topic)
: _controller(controller)
, _blocks(blocks)
, _peer(topic->peer())
, _topic(topic) {
}

template <typename T>
bool SetClickContext(
		const ClickHandlerPtr &handler,
		const ClickContext &context) {
	if (const auto casted = std::dynamic_pointer_cast<T>(handler)) {
		casted->T::onClick(context);
		return true;
	}
	return false;
}

BlockPart DetailsFiller::makeInfo() {
	const auto parent = _blocks.layout();
	auto wrap = object_ptr<Ui::SlideWrap<Ui::VerticalLayout>>(
		parent,
		object_ptr<Ui::VerticalLayout>(parent));
	const auto raw = wrap.data();
	const auto result = raw->entity();
	auto tracker = Ui::MultiSlideTracker();

	// Fill context for a mention / hashtag / bot command link.
	const auto infoClickFilter = [=,
		peer = _peer.get(),
		window = _controller->parentController()](
			const ClickHandlerPtr &handler,
			Qt::MouseButton button) {
		const auto context = ClickContext{
			button,
			QVariant::fromValue(ClickHandlerContext{
				.sessionWindow = base::make_weak(window),
				.peer = peer,
			})
		};
		if (SetClickContext<BotCommandClickHandler>(handler, context)) {
			return false;
		} else if (SetClickContext<MentionClickHandler>(handler, context)) {
			return false;
		} else if (SetClickContext<HashtagClickHandler>(handler, context)) {
			return false;
		} else if (SetClickContext<CashtagClickHandler>(handler, context)) {
			return false;
		} else if (handler->url().startsWith(u"internal:~join_date~:"_q)) {
			const auto joinDate = handler->url().split(
				u"show:"_q,
				Qt::SkipEmptyParts).last();
			if (!joinDate.isEmpty()) {
				const auto weak = base::make_weak(window);
				window->session().api().resolveJumpToTime(
					Dialogs::Key(peer->owner().history(peer)),
					TimeId(joinDate.toULongLong()),
					[=](not_null<PeerData*> p, MsgId m) {
						const auto f = Window::SectionShow::Way::Forward;
						if (const auto strong = weak.get()) {
							strong->showPeerHistory(p, f, m);
						}
					});
				return false;
			}
		} else if (SetClickContext<UrlClickHandler>(handler, context)) {
			return false;
		}
		return true;
	};

	const auto setupAboutContextMenu = [&,
			peer = _peer.get(),
			controller = _controller->parentController()](
			not_null<Ui::FlatLabel*> label,
			rpl::producer<TextWithEntities> &&text) {
		struct State {
			rpl::variable<TextWithEntities> labelText;
			rpl::variable<TextWithEntities> aboutText;
		};
		const auto state = label->lifetime().make_state<State>();
		state->labelText = std::move(text);
		state->aboutText = AboutValue(peer);
		label->setContextMenuHook([=](
				Ui::FlatLabel::ContextMenuRequest request) {
			if (request.link) {
				const auto &url = request.link->url();
				if (url.startsWith(u"internal:~peer_id~:"_q)) {
					const auto weak = base::make_weak(controller);
					request.menu->addAction(u"Copy ID"_q, [=] {
						Core::App().openInternalUrl(
							url,
							QVariant::fromValue(ClickHandlerContext{
								.sessionWindow = weak,
							}));
					});
					return;
				}
			}
			const auto selected = !request.selection.empty();
			const auto full = state->labelText.current();
			const auto about = state->aboutText.current();
			const auto advanced = (about.text.size() < full.text.size());
			if (selected || !advanced) {
				label->fillContextMenu(request);
			} else {
				if (!about.empty()) {
					request.menu->addAction(
						tr::lng_context_copy_text(tr::now),
						[=] {
							TextUtilities::SetClipboardText(
								TextForMimeData::WithExpandedLinks(about));
						});
				}
				if (const auto link = request.link) {
					const auto copy = link->copyToClipboardContextItemText();
					if (!copy.isEmpty()) {
						request.menu->addAction(
							copy,
							[text = link->copyToClipboardText()] {
								TextUtilities::SetClipboardText({ text });
							});
					}
				}
			}
			if (Ui::SkipTranslate(selected ? full : about)) {
				return;
			}
			auto item = (selected
				? tr::lng_context_translate_selected
				: tr::lng_context_translate)(tr::now);
			request.menu->addAction(std::move(item), [=] {
				controller->window().show(Box(
					Ui::TranslateBox,
					peer,
					MsgId(),
					(selected
						? Ui::Text::Mid(
							full,
							request.selection.from,
							request.selection.to - request.selection.from)
						: about),
					false));
			});
		});
	};

	auto exdRows = QJsonArray();
	if (!_topic && Exd::Plugins::Started()) {
		const auto user = _peer->asUser();
		const auto phone = user ? user->phone() : QString();
		const auto username = _peer->username();
		exdRows = Exd::Plugins::ProfileRows(
			Exd::Plugins::DialogId(_peer),
			phone.isEmpty() ? QString() : (u"+"_q + phone),
			username.isEmpty() ? QString() : (u"@"_q + username),
			_peer->about());
	}
	const auto exdText = [=](
			const QString &kind,
			rpl::producer<TextWithEntities> &&text)
	-> rpl::producer<TextWithEntities> {
		for (const auto &value : exdRows) {
			const auto row = value.toObject();
			if (row.value(u"kind"_q).toString() == kind) {
				return rpl::single(
					TextWithEntities{ row.value(u"text"_q).toString() });
			}
		}
		return std::move(text);
	};

	const auto addInfoLineGeneric = [&](
			v::text::data &&label,
			rpl::producer<TextWithEntities> &&text,
			const style::FlatLabel &textSt = st::infoLabeled,
			const style::margins &padding = st::infoProfileLabeledPadding,
			const style::PopupMenu &stMenu = st::defaultPopupMenu) {
		auto line = CreateTextWithLabel(
			result,
			v::text::take_marked(std::move(label)),
			std::move(text),
			st::infoLabel,
			textSt,
			padding,
			stMenu);
		tracker.track(result->add(std::move(line.wrap)));

		line.text->setClickHandlerFilter(infoClickFilter);
		return line;
	};
	const auto addInfoLine = [&](
			v::text::data &&label,
			rpl::producer<TextWithEntities> &&text,
			const style::FlatLabel &textSt = st::infoLabeled,
			const style::margins &padding = st::infoProfileLabeledPadding,
			const style::PopupMenu &stMenu = st::defaultPopupMenu) {
		return addInfoLineGeneric(
			std::move(label),
			std::move(text),
			textSt,
			padding,
			stMenu);
	};
	const auto addInfoOneLine = [&](
			v::text::data &&label,
			rpl::producer<TextWithEntities> &&text,
			const QString &contextCopyText,
			const style::margins &padding = st::infoProfileLabeledPadding,
			const style::PopupMenu &stMenu = st::defaultPopupMenu) {
		auto result = addInfoLine(
			std::move(label),
			std::move(text),
			st::infoLabeledOneLine,
			padding,
			stMenu);
		result.text->setDoubleClickSelectsParagraph(true);
		result.text->setContextCopyText(contextCopyText);
		return result;
	};
	const auto fitLabelToButton = [&](
			not_null<Ui::RpWidget*> button,
			not_null<Ui::FlatLabel*> label,
			int rightSkip) {
		const auto parent = label->parentWidget();
		const auto container = result;
		rpl::combine(
			container->widthValue(),
			label->geometryValue(),
			button->sizeValue(),
			button->shownValue()
		) | rpl::on_next([=](
				int width,
				QRect,
				QSize buttonSize,
				bool buttonShown) {
			button->moveToRight(
				rightSkip,
				(parent->height() - buttonSize.height()) / 2);
			const auto x = Ui::MapFrom(container, label, QPoint(0, 0)).x();
			const auto s = buttonShown
				? Ui::MapFrom(container, button, QPoint(0, 0)).x()
				: width;
			label->resizeToWidth(s - x);
		}, button->lifetime());
	};
	const auto controller = _controller->parentController();
	const auto weak = base::make_weak(controller);
	const auto peerIdRaw = QString::number(_peer->id.value);
	const auto lnkHook = [=](Ui::FlatLabel::ContextMenuRequest request) {
		const auto strong = weak.get();
		if (!strong || !request.link) {
			return;
		}
		const auto url = request.link->url();
		if (url.startsWith(u"https://")) {
			request.menu->addAction(
				tr::lng_context_copy_link(tr::now),
				[=] {
					TextUtilities::SetClipboardText({ url });
					if (const auto strong = weak.get()) {
						strong->showToast({
							.text = {
								tr::lng_channel_public_link_copied(tr::now),
							},
							.iconLottie = u"toast/voip_invite"_q,
							.iconLottieSize = st::toastLottieIconSize,
						});
					}
				});
			request.menu->addAction(
				tr::lng_group_invite_share(tr::now),
				[=] {
					if (const auto strong = weak.get()) {
						FastShareLink(strong, url);
					}
				});
			return;
		}
		static const auto kPrefix = QRegularExpression(u"^internal:"
			"(collectible_username|username_link|username_regular)/"
			"([a-zA-Z0-9\\-\\_\\.]+)@"_q);
		const auto match = kPrefix.match(url);
		if (!match.hasMatch()) {
			return;
		}
		const auto username = match.captured(2);
		const auto fullname = username + '@' + peerIdRaw;
		const auto mentionLink = "internal:username_regular/" + fullname;
		const auto linkLink = "internal:username_link/" + fullname;
		const auto context = QVariant::fromValue(ClickHandlerContext{
			.sessionWindow = weak,
		});
		const auto session = &strong->session();
		const auto link = session->createInternalLinkFull(username);
		request.menu->addAction(
			tr::lng_context_copy_mention(tr::now),
			[=] { Core::App().openInternalUrl(mentionLink, context); });
		request.menu->addAction(
			tr::lng_context_copy_link(tr::now),
			[=] { Core::App().openInternalUrl(linkLink, context); });
		request.menu->addAction(
			tr::lng_group_invite_share(tr::now),
			[=] {
				if (const auto strong = weak.get()) {
					FastShareLink(strong, link);
				}
			});
	};
	if (const auto user = _peer->asUser()) {
		if (user->session().supportMode()) {
			addInfoLineGeneric(
				user->session().supportHelper().infoLabelValue(user),
				user->session().supportHelper().infoTextValue(user));
		}

		const auto phoneLine = addInfoOneLine(
			tr::lng_info_mobile_label(),
			exdText(
				u"phone"_q,
				PhoneWithSpoilerValue(user, PhoneOrHiddenValue(user))),
			tr::lng_profile_copy_phone(tr::now),
			st::infoProfileLabeledPadding,
			st::popupMenuWithIcons);
		{
			const auto phoneLabel = phoneLine.text;
			const auto hook = [=](Ui::FlatLabel::ContextMenuRequest request) {
				if (request.selection.empty()) {
					const auto callback = [=] {
						CopyPhoneToClipboard(PhoneOrHiddenValue(user));
					};
					request.menu->addAction(
						tr::lng_profile_copy_phone(tr::now),
						callback,
						&st::menuIconCopy);
				} else {
					phoneLabel->fillContextMenu(request);
				}
				AddPhoneMenu(request.menu, user);
				AddPhoneSpoilerMenu(request.menu, user);
			};
			phoneLabel->setContextMenuHook(hook);
		}
		auto label = user->isBot()
			? tr::lng_info_about_label()
			: tr::lng_info_bio_label();
		const auto about = addInfoLine(
			std::move(label),
			exdText(
				u"bio"_q,
				(user->isSelf() && Exd::Streamer::HideProfile())
					? rpl::single(TextWithEntities()) | rpl::type_erased
					: AboutWithAdvancedValue(user)));
		setupAboutContextMenu(about.text, AboutWithAdvancedValue(user));
		SetupAboutPeerIdDrag(about.text, user);

		const auto usernameLine = addInfoOneLine(
			(user->isSelf()
				&& (Exd::Streamer::Username()
					!= Exd::Streamer::UsernameMode::Shown))
				? (tr::lng_info_username_label(tr::marked)
					| rpl::type_erased)
				: UsernamesSubtext(_peer, tr::lng_info_username_label()),
			exdText(u"username"_q, UsernameValue(user, true) | rpl::map([=](
					TextWithEntities u) {
				return u.text.isEmpty()
					? TextWithEntities()
					: tr::link(u, UsernameUrl(user, u.text.mid(1)));
			})),
			QString(),
			st::infoProfileLabeledUsernamePadding);
		const auto callback = UsernamesLinkCallback(
			_peer,
			controller,
			QString());
		usernameLine.text->overrideLinkClickHandler(callback);
		usernameLine.subtext->overrideLinkClickHandler(callback);
		usernameLine.text->setContextMenuHook(lnkHook);
		usernameLine.subtext->setContextMenuHook(lnkHook);
		UsernameValue(
			user,
			true
		) | rpl::on_next([=, label = usernameLine.text](
				const TextWithEntities &u) {
			if (u.text.isEmpty()) {
				return;
			}
			const auto username = u.text.mid(1);
			label->setLink(1, std::make_shared<DraggableUrlClickHandler>(
				UsernameUrl(user, username),
				user->session().createInternalLinkFull(username)));
		}, usernameLine.text->lifetime());

		const auto qrButton = Ui::CreateChild<Ui::IconButton>(
			usernameLine.text->parentWidget(),
			st::infoProfileLabeledButtonQr);
		qrButton->setAccessibleName(tr::lng_group_invite_context_qr(tr::now));
		const auto rightSkip = st::infoProfileLabeledButtonQrRightSkip;
		const auto showQr = [=, show = controller->uiShow()] {
			Ui::DefaultShowFillPeerQrBoxCallback(show, user);
			return false;
		};
		if (user->isSelf()) {
			const auto phoneQr = Ui::CreateChild<Ui::IconButton>(
				phoneLine.text->parentWidget(),
				st::infoProfileLabeledButtonQr);
			phoneQr->setAccessibleName(tr::lng_group_invite_context_qr(tr::now));
			fitLabelToButton(phoneQr, phoneLine.text, rightSkip);
			fitLabelToButton(phoneQr, phoneLine.subtext, rightSkip);
			phoneQr->setClickedCallback(showQr);
			UsernameValue(user, true) | rpl::on_next([=](
					const TextWithEntities &username) {
				const auto hasUsername = !username.text.isEmpty();
				phoneQr->setVisible(!hasUsername);
				qrButton->setVisible(hasUsername);
			}, qrButton->lifetime());
		} else {
			UsernamesValue(_peer) | rpl::on_next([=](const auto &u) {
				qrButton->setVisible(!u.empty());
			}, qrButton->lifetime());
		}
		fitLabelToButton(qrButton, usernameLine.text, rightSkip);
		fitLabelToButton(qrButton, usernameLine.subtext, rightSkip);
		qrButton->setClickedCallback(showQr);

		if (!user->isBot()
			&& (!user->isSelf() || !Exd::Streamer::HideProfile())) {
			tracker.track(result->add(
				CreateBirthday(result, controller, user),
				{},
				style::al_justify));
			tracker.track(result->add(
				CreateWorkingHours(result, user), {}, style::al_justify));

			tracker.track(result->add(
				CreateNotes(result, controller, user), {}, style::al_justify));

			auto locationText = user->session().changes().peerFlagsValue(
				user,
				Data::PeerUpdate::Flag::BusinessDetails
			) | rpl::map([=] {
				const auto &details = user->businessDetails();
				if (!details.location) {
					return TextWithEntities();
				} else if (!details.location.point) {
					return TextWithEntities{ details.location.address };
				}
				return tr::link(
					TextUtilities::SingleLine(details.location.address),
					LocationClickHandler::Url(*details.location.point));
			});
			addInfoOneLine(
				tr::lng_info_location_label(),
				std::move(locationText),
				QString()
			).text->setLinksTrusted();
		}
	} else {
		const auto topicRootId = _topic ? _topic->rootId() : 0;
		const auto addToLink = topicRootId
			? ('/' + QString::number(topicRootId.bare))
			: QString();
		auto linkText = LinkValue(
			_peer,
			true,
			topicRootId
		) | rpl::map([=](const LinkWithUrl &link) {
			const auto text = link.text;
			return text.isEmpty()
				? TextWithEntities()
				: tr::link(
					(text.startsWith(u"https://"_q)
						? text.mid(u"https://"_q.size())
						: text) + addToLink,
					(addToLink.isEmpty() ? link.url : (text + addToLink)));
		});
		const auto linkLine = addInfoOneLine(
			(topicRootId
				? TopicSubtext(_peer)
				: UsernamesSubtext(_peer, tr::lng_info_link_label())),
			std::move(linkText),
			QString());
		const auto controller = _controller->parentController();
		const auto linkCallback = UsernamesLinkCallback(
			_peer,
			controller,
			addToLink);
		linkLine.text->overrideLinkClickHandler(linkCallback);
		linkLine.subtext->overrideLinkClickHandler(linkCallback);
		linkLine.text->setContextMenuHook(lnkHook);
		linkLine.subtext->setContextMenuHook(lnkHook);
		LinkValue(
			_peer,
			true,
			topicRootId
		) | rpl::on_next([=, label = linkLine.text](const LinkWithUrl &link) {
			if (link.text.isEmpty()) {
				return;
			}
			label->setLink(1, std::make_shared<DraggableUrlClickHandler>(
				addToLink.isEmpty() ? link.url : (link.text + addToLink),
				link.text + addToLink));
		}, linkLine.text->lifetime());
		if (!topicRootId || !_peer->username().isEmpty()) {
			const auto qr = Ui::CreateChild<Ui::IconButton>(
				linkLine.text->parentWidget(),
				st::infoProfileLabeledButtonQr);
			qr->setAccessibleName(tr::lng_group_invite_context_qr(tr::now));
			UsernamesValue(_peer) | rpl::on_next([=](const auto &u) {
				qr->setVisible(!u.empty());
			}, qr->lifetime());
			const auto rightSkip = st::infoProfileLabeledButtonQrRightSkip;
			fitLabelToButton(qr, linkLine.text, rightSkip);
			fitLabelToButton(qr, linkLine.subtext, rightSkip);
			const auto peer = _peer;
			qr->setClickedCallback([=, show = controller->uiShow()] {
				Ui::DefaultShowFillPeerQrBoxCallback(show, peer);
				return false;
			});
		}

		if (const auto channel = _topic ? nullptr : _peer->asChannel()) {
			auto locationText = LocationValue(
				channel
			) | rpl::map([](const ChannelLocation *location) {
				return location
					? tr::link(
						TextUtilities::SingleLine(location->address),
						LocationClickHandler::Url(location->point))
					: TextWithEntities();
			});
			addInfoOneLine(
				tr::lng_info_location_label(),
				std::move(locationText),
				QString()
			).text->setLinksTrusted();
		}

		const auto about = addInfoLine(tr::lng_info_about_label(), _topic
			? rpl::single(TextWithEntities())
			: exdText(u"bio"_q, AboutWithAdvancedValue(_peer)));
		if (!_topic) {
			setupAboutContextMenu(about.text, AboutWithAdvancedValue(_peer));
			SetupAboutPeerIdDrag(about.text, _peer);
		}
	}
	if (!_topic && Exd::Int(u"show_id_dc"_q)) {
		const auto peer = _peer;
		const auto id = PeerIdText(peer);
		const auto line = addInfoOneLine(
			rpl::single(PeerDcText(peer)),
			rpl::single(TextWithEntities{ id }),
			id);
		const auto copy = [=] {
			QGuiApplication::clipboard()->setText(id);
			controller->showToast(tr::lng_text_copied(tr::now));
		};
		if (const auto user = peer->asUser()) {
			const auto calendar = Ui::CreateChild<Ui::IconButton>(
				line.text->parentWidget(),
				st::infoProfileLabeledButtonCalendar);
			const auto rightSkip = st::infoProfileLabeledButtonQrRightSkip;
			fitLabelToButton(calendar, line.text, rightSkip);
			fitLabelToButton(calendar, line.subtext, rightSkip);
			calendar->setClickedCallback([=] {
				controller->showToast(RegistrationText(user));
			});
		}
		for (const auto label : { line.text, line.subtext }) {
			label->setCursor(style::cur_pointer);
			base::install_event_filter(label, [=](not_null<QEvent*> e) {
				if (e->type() == QEvent::MouseButtonRelease
					&& static_cast<QMouseEvent*>(e.get())->button()
						== Qt::LeftButton) {
					copy();
				}
				return base::EventFilterResult::Continue;
			});
		}
	}
	for (const auto &value : exdRows) {
		const auto row = value.toObject();
		if (row.value(u"kind"_q).toString() != u"add"_q) {
			continue;
		}
		const auto text = row.value(u"text"_q).toString();
		addInfoOneLine(
			rpl::single(row.value(u"value"_q).toString()),
			rpl::single(TextWithEntities{ text }),
			text);
	}
	raw->toggleOn(tracker.atLeastOneShownValue());
	raw->finishAnimating();

	return BlockPart{
		.widget = std::move(wrap),
		.shown = raw->toggledValue(),
	};
}

BlockPart DetailsFiller::makePersonalChannel(not_null<UserData*> user) {
	const auto parent = _blocks.layout();
	auto result = object_ptr<Ui::SlideWrap<Ui::VerticalLayout>>(
		parent,
		object_ptr<Ui::VerticalLayout>(parent));
	Ui::SetupGroupedRowBackground(result.data());
	const auto container = result->entity();
	const auto window = _controller->parentController();
	const auto duration = st::slideWrapDuration;

	const auto exdHasMessage = result->lifetime().make_state<
		rpl::variable<bool>>(false);
	const auto exdMissing = result->lifetime().make_state<
		rpl::variable<bool>>(false);
	result->toggleOn(rpl::combine(
		PersonalChannelValue(user),
		exdHasMessage->value(),
		exdMissing->value()
	) | rpl::map([=](ChannelData *channel, bool hasMessage, bool missing) {
		return channel
			&& (!user->personalChannelMessageId() || hasMessage || missing);
	}));
	result->finishAnimating();

	auto channel = PersonalChannelValue(
		user
	) | rpl::start_spawning(result->lifetime());

	const auto channelLabelFactory = [=](rpl::producer<ChannelData*> c) {
		return rpl::combine(
			tr::lng_info_personal_channel_label(tr::marked),
			std::move(c)
		) | rpl::map([](TextWithEntities &&text, ChannelData *channel) {
			const auto count = channel ? channel->membersCount() : 0;
			if (count > 1) {
				text.append(' ')
				.append(Ui::kQBullet)
				.append(' ')
				.append(
					tr::lng_chat_status_subscribers(
						tr::now,
						lt_count_decimal,
						count));
			}
			return text;
		});
	};
	if (user->isSelf()) {
		struct State {
			base::unique_qptr<Ui::PopupMenu> menu;
		};
		const auto state = container->lifetime().make_state<State>();
		base::install_event_filter(container, [=](
				not_null<QEvent*> e) {
			if (e->type() == QEvent::ContextMenu) {
				const auto ce = static_cast<QContextMenuEvent*>(e.get());
				state->menu = base::make_unique_q<Ui::PopupMenu>(
					container,
					st::defaultPopupMenu);
				state->menu->addAction(
					tr::lng_settings_channel_menu_remove(tr::now),
					[] {
						UrlClickHandler::Open(
							u"internal:edit_personal_channel:remove"_q);
					});
				state->menu->popup(ce->globalPos());
				return base::EventFilterResult::Cancel;
			}
			return base::EventFilterResult::Continue;
		}, container->lifetime());
	}

	{
		const auto onlyChannelWrap = container->add(
			object_ptr<Ui::SlideWrap<Ui::VerticalLayout>>(
				container,
				object_ptr<Ui::VerticalLayout>(container)));
		onlyChannelWrap->toggleOn(rpl::combine(
			rpl::duplicate(channel),
			exdHasMessage->value(),
			exdMissing->value()
		) | rpl::map([=](ChannelData*, bool hasMessage, bool missing) {
			return user->personalChannelId()
				&& !hasMessage
				&& (!user->personalChannelMessageId() || missing);
		}));
		onlyChannelWrap->finishAnimating();

		auto text = rpl::duplicate(
			channel
		) | rpl::map([=](ChannelData *channel) {
			return channel ? NameValue(channel) : rpl::single(QString());
		}) | rpl::flatten_latest() | rpl::map([](const QString &name) {
			return name.isEmpty() ? TextWithEntities() : tr::link(name);
		});
		auto line = CreateTextWithLabel(
			onlyChannelWrap->entity(),
			channelLabelFactory(rpl::duplicate(channel)),
			std::move(text),
			st::infoLabel,
			st::infoLabeled,
			st::infoProfilePersonalChannelPadding);
		onlyChannelWrap->entity()->add(std::move(line.wrap));

		line.text->setClickHandlerFilter([=](
				const ClickHandlerPtr &handler,
				Qt::MouseButton button) {
			if (const auto channelId = user->personalChannelId()) {
				window->showPeerInfo(peerFromChannel(channelId));
			}
			return false;
		});

		object_ptr<FloatingIcon>(
			onlyChannelWrap,
			st::infoIconMediaChannel,
			st::infoPersonalChannelIconPosition);
	}

	{
		const auto messageChannelWrap = container->add(
			object_ptr<Ui::SlideWrap<Ui::VerticalLayout>>(
				container,
				object_ptr<Ui::VerticalLayout>(container)));
		messageChannelWrap->setDuration(duration);
		messageChannelWrap->toggleOn(rpl::combine(
			rpl::duplicate(channel),
			exdHasMessage->value()
		) | rpl::map([=](ChannelData*, bool hasMessage) {
			return user->personalChannelId() && hasMessage;
		}));
		messageChannelWrap->finishAnimating();
		messageChannelWrap->toggledValue(
		) | rpl::filter(rpl::mappers::_1) | rpl::on_next([=] {
			messageChannelWrap->resizeToWidth(messageChannelWrap->width());
		}, messageChannelWrap->lifetime());

		const auto clear = [=] {
			*exdHasMessage = false;
			*exdMissing = false;
			while (messageChannelWrap->entity()->count()) {
				delete messageChannelWrap->entity()->widgetAt(0);
			}
		};

		const auto rebuild = [=](
				not_null<HistoryItem*> item,
				anim::type animated) {
			const auto &stUserpic = st::infoPersonalChannelUserpic;
			const auto &stLabeled = st::infoProfilePersonalChannelPadding;

			messageChannelWrap->toggle(false, anim::type::instant);
			clear();

			const auto inner = messageChannelWrap->entity()->add(
				object_ptr<Ui::VerticalLayout>(messageChannelWrap->entity()));

			const auto line = inner->add(
				object_ptr<Ui::FixedHeightWidget>(
					inner,
					stUserpic.photoSize + rect::m::sum::v(stLabeled)));
			const auto userpic = Ui::CreateChild<Ui::UserpicButton>(
				line,
				item->history()->peer,
				st::infoPersonalChannelUserpic);

			userpic->moveToLeft(
				-st::infoPersonalChannelUserpicSkip
					+ (stLabeled.left() - stUserpic.photoSize) / 2,
				stLabeled.top());
			userpic->setAttribute(Qt::WA_TransparentForMouseEvents);

			const auto date = Ui::CreateChild<Ui::FlatLabel>(
				line,
				Ui::FormatDialogsDate(ItemDateTime(item)),
				st::infoPersonalChannelDateLabel);

			const auto name = Ui::CreateChild<Ui::FlatLabel>(
				line,
				NameValue(item->history()->peer),
				st::infoPersonalChannelNameLabel);

			const auto preview = Ui::CreateChild<Ui::RpWidget>(line);
			auto &lifetime = preview->lifetime();
			using namespace Dialogs::Ui;
			struct State {
				MessageView view;
				HistoryItem *item = nullptr;
				rpl::lifetime lifetime;
			};
			const auto state = lifetime.make_state<State>();
			state->item = item;
			item->history()->session().changes().realtimeMessageUpdates(
				Data::MessageUpdate::Flag::Destroyed
			) | rpl::on_next([=](const Data::MessageUpdate &update) {
				if (update.item == state->item) {
					state->lifetime.destroy();
					state->item = nullptr;
					preview->update();
				}
			}, state->lifetime);

			preview->resize(0, st::infoLabeled.style.font->height);
			preview->paintRequest(
			) | rpl::on_next([=] {
				auto p = QPainter(preview);
				const auto item = state->item;
				if (!item) {
					p.setPen(st::infoPersonalChannelDateLabel.textFg);
					p.setBrush(Qt::NoBrush);
					p.setFont(st::infoPersonalChannelDateLabel.style.font);
					p.drawText(
						preview->rect(),
						tr::lng_deleted_message(tr::now),
						style::al_left);
					return;
				}
				if (!state->view.prepared(item, nullptr, nullptr)) {
					const auto repaint = [=] { preview->update(); };
					state->view.prepare(
						item,
						nullptr,
						nullptr,
						repaint,
						{});
				}
				state->view.paint(p, preview->rect(), {
					.st = &st::defaultDialogRow,
					.currentBg = st::boxBg->b,
				});
			}, preview->lifetime());

			line->sizeValue() | rpl::filter_size(
			) | rpl::on_next([=](const QSize &size) {
				const auto left = stLabeled.left();
				const auto right = st::infoPersonalChannelDateSkip;
				const auto top = stLabeled.top();
				date->moveToRight(right, top, size.width());

				name->resizeToWidth(size.width()
					- left
					- date->width()
					- st::defaultVerticalListSkip
					- right);
				name->moveToLeft(left, top);

				preview->resize(
					size.width() - left - right,
					st::infoLabeled.style.font->height);
				preview->moveToLeft(
					left,
					size.height() - stLabeled.bottom() - preview->height());
			}, preview->lifetime());

			{
				inner->add(
					object_ptr<Ui::FlatLabel>(
						inner,
						channelLabelFactory(
							rpl::single(item->history()->peer->asChannel())),
						st::infoLabel),
					QMargins(
						st::infoProfilePersonalChannelPadding.left(),
						0,
						st::infoProfilePersonalChannelPadding.right(),
						st::infoProfilePersonalChannelPadding.bottom()));
			}
			{
				const auto button = Ui::CreateSimpleRectButton(
					messageChannelWrap->entity(),
					st::defaultRippleAnimation);
				inner->geometryValue(
				) | rpl::on_next([=](const QRect &rect) {
					button->setGeometry(rect);
				}, button->lifetime());
				const auto channelPeer = item->history()->peer;
				const auto msg = item->fullId().msg;
				const auto openInWindow = [=] {
					window->showInNewWindow(
						Window::SeparateId(channelPeer),
						msg);
				};
				const auto openInCurrent = [=] {
					window->showPeerHistory(
						channelPeer,
						Window::SectionShow::Way::Forward,
						msg);
				};
				button->setAcceptBoth();
				struct State {
					base::unique_qptr<Ui::PopupMenu> menu;
				};
				const auto state
					= button->lifetime().make_state<State>();
				button->addClickHandler([=](Qt::MouseButton mouse) {
					if (mouse == Qt::RightButton) {
						state->menu = base::make_unique_q<Ui::PopupMenu>(
							button,
							st::popupMenuWithIcons);
						state->menu->addAction(
							tr::lng_context_new_window(tr::now),
							[=] {
								base::call_delayed(
									st::popupMenuWithIcons.showDuration,
									crl::guard(button, openInWindow));
							},
							&st::menuIconNewWindow);
						state->menu->popup(QCursor::pos());
						return;
					}
					if (base::IsCtrlPressed()
						|| mouse == Qt::MiddleButton) {
						openInWindow();
					} else {
						openInCurrent();
					}
				});
				button->lower();
				inner->lifetime().make_state<base::unique_qptr<Ui::RpWidget>>(
					button);
				button->setAccessibleName(tr::lng_profile_view_channel(tr::now));
			}
			inner->setAttribute(Qt::WA_TransparentForMouseEvents);

			Ui::ToggleChildrenVisibility(messageChannelWrap->entity(), true);
			Ui::ToggleChildrenVisibility(line, true);
			*exdHasMessage = true;
			messageChannelWrap->toggle(true, animated);
		};

		rpl::duplicate(
			channel
		) | rpl::on_next([=](ChannelData *channel) {
			if (!channel && messageChannelWrap->animating()) {
				base::call_delayed(duration, messageChannelWrap, clear);
			} else {
				clear();
			}
			if (!channel || !user->personalChannelMessageId()) {
				return;
			}
			const auto id = FullMsgId(
				channel->id,
				user->personalChannelMessageId());
			if (const auto item = user->session().data().message(id)) {
				return rebuild(item, anim::type::instant);
			}
			{
				const auto &stUserpic = st::infoPersonalChannelUserpic;
				const auto &stLabeled = st::infoProfilePersonalChannelPadding;
				const auto &font = st::infoLabel.style.font;
				const auto lineHeight = st::infoLabel.style.lineHeight
					? st::infoLabel.style.lineHeight
					: font->height;
				messageChannelWrap->entity()->add(
					object_ptr<Ui::FixedHeightWidget>(
						messageChannelWrap->entity(),
						stUserpic.photoSize
							+ rect::m::sum::v(stLabeled)
							+ lineHeight
							+ stLabeled.bottom()));
				*exdHasMessage = true;
				messageChannelWrap->toggle(true, anim::type::instant);
			}
			user->session().api().requestMessageData(
				channel,
				user->personalChannelMessageId(),
				crl::guard(container, [=] {
					if (const auto i = user->session().data().message(id)) {
						rebuild(i, anim::type::instant);
					} else {
						*exdMissing = true;
					}
				}));
		}, messageChannelWrap->lifetime());
		messageChannelWrap->finishAnimating();
	}

	result->finishAnimating();
	const auto raw = result.data();
	return BlockPart{
		.widget = std::move(result),
		.shown = raw->toggledValue(),
	};
}

void DetailsFiller::addMainApp(not_null<UserData*> user) {
	const auto parent = _blocks.layout();
	auto wrap = object_ptr<Ui::SlideWrap<Ui::VerticalLayout>>(
		parent,
		object_ptr<Ui::VerticalLayout>(parent));
	const auto raw = wrap.data();
	const auto inner = raw->entity();
	const auto button = inner->add(
		object_ptr<Ui::RoundButton>(
			inner,
			tr::lng_profile_open_app(),
			st::infoOpenApp),
		st::infoOpenAppMargin,
		style::al_justify);
	button->setFullRadius(true);

	const auto controller = _controller->parentController();
	button->setClickedCallback([=] {
		user->session().attachWebView().open({
			.bot = user,
			.context = {
				.controller = controller,
				.maySkipConfirmation = true,
			},
			.source = InlineBots::WebViewSourceBotProfile(),
		});
	});

	const auto url = tr::lng_mini_apps_tos_url(tr::now);
	auto textProducer = rpl::combine(
		tr::lng_profile_open_app_about(
			lt_terms,
			tr::lng_profile_open_app_terms(tr::url(url)),
			tr::marked),
		user->session().changes().peerFlagsValue(
			user,
			Data::PeerUpdate::Flag::VerifyInfo)
	) | rpl::map([=](TextWithEntities text, auto) {
		if (const auto verify = user->botVerifyDetails()) {
			text = text.append(u"\n\n"_q).append(verify->description);
		}
		return text;
	});
	auto setup = [url, controller](not_null<Ui::FlatLabel*> label) {
		label->setClickHandlerFilter([=](
				const ClickHandlerPtr &link,
				Qt::MouseButton) {
			if (link && link->url() == url) {
				HiddenUrlClickHandler::OpenTranslated(
					tr::lng_mini_apps_tos_url,
					QVariant::fromValue(ClickHandlerContext{
						.sessionWindow = controller,
					}));
				return false;
			}
			return true;
		});
	};

	_blocks.add(std::move(wrap));
	_blocks.addAbout({
		.text = std::move(textProducer),
		.setup = std::move(setup),
	});
}

BlockPart DetailsFiller::makeBotPermissions(not_null<UserData*> user) {
	const auto parent = _blocks.layout();
	auto wrap = object_ptr<Ui::SlideWrap<Ui::VerticalLayout>>(
		parent,
		object_ptr<Ui::VerticalLayout>(parent));
	const auto raw = wrap.data();
	const auto inner = raw->entity();
	AddSkip(inner);
	AddSubsectionTitle(inner, tr::lng_profile_bot_permissions_title());
	const auto emoji = inner->add(
		object_ptr<Ui::SettingsButton>(
			inner,
			tr::lng_profile_bot_emoji_status_access(),
			st::infoSharedMediaButton));
	object_ptr<Profile::FloatingIcon>(
		emoji,
		st::infoIconEmojiStatusAccess,
		st::infoSharedMediaButtonIconPosition);

	emoji->toggleOn(
		rpl::single(bool(user->botInfo->canManageEmojiStatus))
	)->toggledValue() | rpl::filter([=](bool allowed) {
		return allowed != user->botInfo->canManageEmojiStatus;
	}) | rpl::on_next([=](bool allowed) {
		user->botInfo->canManageEmojiStatus = allowed;
		const auto session = &user->session();
		session->api().request(MTPbots_ToggleUserEmojiStatusPermission(
			user->inputUser(),
			MTP_bool(allowed)
		)).send();
	}, emoji->lifetime());
	AddSkip(inner);
	return BlockPart{
		.widget = std::move(wrap),
		.shown = rpl::single(true),
	};
}

BlockPart DetailsFiller::makeAddAsContact(not_null<UserData*> user) {
	const auto parent = _blocks.layout();
	auto wrap = object_ptr<Ui::SlideWrap<Ui::VerticalLayout>>(
		parent,
		object_ptr<Ui::VerticalLayout>(parent));
	const auto raw = wrap.data();
	AddMainButton(
		raw->entity(),
		tr::lng_info_add_as_contact(),
		CanAddContactValue(user),
		[=, controller = _controller->parentController()] {
			controller->uiShow()->show(
				Box(EditContactBox, controller, user));
		},
		nullptr,
		nullptr);
	raw->toggleOn(CanAddContactValue(user));
	return BlockPart{
		.widget = std::move(wrap),
		.shown = raw->toggledValue(),
	};
}

void DetailsFiller::addBotVerify() {
	const auto peer = _peer.get();
	auto shown = peer->session().changes().peerFlagsValue(
		peer,
		Data::PeerUpdate::Flag::VerifyInfo
			| Data::PeerUpdate::Flag::FullInfo
	) | rpl::map([=] {
		const auto info = peer->botVerifyDetails();
		if (!info || info->description.empty()) {
			return false;
		}
		if (const auto user = peer->asUser()) {
			if (user->botInfo && user->botInfo->hasMainApp) {
				return false;
			}
		}
		return true;
	}) | rpl::distinct_until_changed();

	auto description = peer->session().changes().peerFlagsValue(
		peer,
		Data::PeerUpdate::Flag::VerifyInfo
	) | rpl::map([=] {
		const auto info = peer->botVerifyDetails();
		return info ? info->description : TextWithEntities();
	});

	_blocks.addNote({
		.text = std::move(description),
		.shown = std::move(shown),
	});
}

void DetailsFiller::addManagedBotFooter(not_null<UserData*> managerUser) {
	const auto botUsername = managerUser->username();
	const auto linkText = botUsername.isEmpty()
		? managerUser->name()
		: (u"@"_q + botUsername);
	auto text = tr::lng_managed_bot_label(
		lt_icon,
		rpl::single(Ui::Text::IconEmoji(&st::managedBotIconEmoji)),
		lt_bot,
		rpl::single(tr::link(linkText)),
		tr::marked);
	const auto weak = base::make_weak(_controller);
	auto setup = [=](not_null<Ui::FlatLabel*> label) {
		label->setClickHandlerFilter([=](const auto &...) {
			if (const auto strong = weak.get()) {
				strong->showPeerInfo(managerUser);
			}
			return false;
		});
	};
	_blocks.addNote({
		.text = std::move(text),
		.setup = std::move(setup),
	});
}

BlockPart DetailsFiller::makeInviteToBot(not_null<UserData*> bot) {
	const auto parent = _blocks.layout();
	auto wrap = object_ptr<Ui::SlideWrap<Ui::VerticalLayout>>(
		parent,
		object_ptr<Ui::VerticalLayout>(parent));
	const auto raw = wrap.data();
	AddActionButton(
		raw->entity(),
		tr::lng_profile_invite_to_bot(),
		rpl::single(true),
		[=, show = _controller->uiShow()] {
			ShowInviteToBotBox(show, bot);
		},
		&st::infoIconInviteToBot,
		st::infoInviteToBotButton);
	raw->toggleOn(bot->session().changes().peerFlagsValue(
		bot,
		Data::PeerUpdate::Flag::ManagedBot
	) | rpl::map([=] {
		return CanInviteToBot(bot);
	}) | rpl::distinct_until_changed());
	return BlockPart{
		.widget = std::move(wrap),
		.shown = raw->toggledValue(),
	};
}

BlockPart DetailsFiller::makeReportOrDeleteReaction() {
	if (_peer->isSelf()) {
		return BlockPart{ .widget = nullptr };
	}
	auto result = BlockPart{ .widget = nullptr };
	v::match(_origin.data, [&](GroupReactionOrigin data) {
		if (HistoryView::Reactions::CanModerateReactionByDeleteMessages(
				data.group)) {
			result = makeDeleteReactionSection(data);
			return;
		}
		const auto capabilities = Api::GetReactionReportCapabilities(
			data.group,
			_peer);
		if (capabilities.canReport) {
			result = makeReportReactionSection(data, capabilities.canBan);
		}
	}, [](const auto &) {});
	return result;
}

BlockPart DetailsFiller::makeDeleteReactionSection(GroupReactionOrigin data) {
	const auto parent = _blocks.layout();
	const auto peer = _peer;
	const auto controller = _controller->parentController();
	auto wrap = object_ptr<Ui::SlideWrap<Ui::VerticalLayout>>(
		parent,
		object_ptr<Ui::VerticalLayout>(parent));
	const auto raw = wrap.data();
	auto shown = rpl::single(true);
	raw->toggleOn(rpl::duplicate(shown));
	AddMainButton(
		raw->entity(),
		tr::lng_context_delete_this_reaction(),
		std::move(shown),
		[=] {
			HistoryView::Reactions::ShowModerateReactionBox(
				controller,
				data.group,
				data.messageId,
				peer);
		},
		nullptr,
		nullptr,
		st::infoMainButtonAttention);
	return BlockPart{
		.widget = std::move(wrap),
		.shown = raw->toggledValue(),
	};
}

BlockPart DetailsFiller::makeReportReactionSection(
		GroupReactionOrigin data,
		bool ban) {
	const auto parent = _blocks.layout();
	const auto peer = _peer;
	const auto controller = _controller->parentController();
	const auto forceHidden = std::make_shared<rpl::variable<bool>>(false);
	const auto user = peer->asUser();
	auto wrap = object_ptr<Ui::SlideWrap<Ui::VerticalLayout>>(
		parent,
		object_ptr<Ui::VerticalLayout>(parent));
	const auto raw = wrap.data();
	auto shown = user
		? rpl::combine(
			Info::Profile::IsContactValue(user),
			forceHidden->value(),
			!rpl::mappers::_1 && !rpl::mappers::_2
		) | rpl::type_erased
		: (forceHidden->value() | rpl::map(!rpl::mappers::_1));
	const auto sent = [=] {
		*forceHidden = true;
	};
	raw->toggleOn(rpl::duplicate(shown));
	AddMainButton(
		raw->entity(),
		(ban
			? tr::lng_report_and_ban()
			: tr::lng_report_reaction()),
		std::move(shown),
		[=] { controller->show(
			Box(ReportReactionBox, controller, peer, data, ban, sent)); },
		nullptr,
		nullptr,
		st::infoMainButtonAttention);
	return BlockPart{
		.widget = std::move(wrap),
		.shown = raw->toggledValue(),
	};
}

BlockPart DetailsFiller::makeViewChannel(not_null<ChannelData*> channel) {
	using namespace rpl::mappers;

	const auto parent = _blocks.layout();
	auto wrap = object_ptr<Ui::SlideWrap<Ui::VerticalLayout>>(
		parent,
		object_ptr<Ui::VerticalLayout>(parent));
	const auto raw = wrap.data();

	const auto window = _controller->parentController();
	auto activePeerValue = window->activeChatValue(
	) | rpl::map([](Dialogs::Key key) {
		return key.peer();
	});
	auto viewChannelVisible = rpl::combine(
		_controller->wrapValue(),
		std::move(activePeerValue),
		(_1 != Wrap::Side) || (_2 != channel));
	const auto openInWindow = [=] {
		window->showInNewWindow(Window::SeparateId(channel));
	};
	const auto openInCurrent = [=] {
		window->showPeerHistory(
			channel,
			Window::SectionShow::Way::Forward);
	};
	struct State {
		base::unique_qptr<Ui::PopupMenu> menu;
	};
	const auto state = raw->lifetime().make_state<State>();
	auto viewChannel = [=](Qt::MouseButton mouse) {
		if (mouse == Qt::RightButton) {
			return;
		}
		if (base::IsCtrlPressed() || mouse == Qt::MiddleButton) {
			openInWindow();
		} else {
			openInCurrent();
		}
	};
	raw->toggleOn(rpl::duplicate(viewChannelVisible));
	const auto button = AddMainButton(
		raw->entity(),
		tr::lng_profile_view_channel(),
		std::move(viewChannelVisible),
		std::move(viewChannel),
		nullptr,
		nullptr);
	button->setAcceptBoth();
	button->addClickHandler([=](Qt::MouseButton mouse) {
		if (mouse != Qt::RightButton) {
			return;
		}
		state->menu = base::make_unique_q<Ui::PopupMenu>(
			button,
			st::popupMenuWithIcons);
		state->menu->addAction(
			tr::lng_context_new_window(tr::now),
			[=] {
				base::call_delayed(
					st::popupMenuWithIcons.showDuration,
					crl::guard(button, openInWindow));
			},
			&st::menuIconNewWindow);
		state->menu->popup(QCursor::pos());
	});
	return BlockPart{
		.widget = std::move(wrap),
		.shown = raw->toggledValue(),
	};
}

BlockPart DetailsFiller::makeCommunityLink(not_null<PeerData*> peer) {
	const auto parent = _blocks.layout();
	auto wrap = object_ptr<Ui::SlideWrap<Ui::VerticalLayout>>(
		parent,
		object_ptr<Ui::VerticalLayout>(parent));
	const auto raw = wrap.data();
	const auto container = raw->entity();
	const auto window = _controller->parentController();
	const auto community = peer->owner().channel(
		Data::PeerLinkedCommunityId(peer));

	const auto &item = st::peerListBoxItem;
	const auto row = container->add(object_ptr<Ui::RippleButton>(
		container,
		st::defaultRippleAnimation));
	row->resize(row->width(), item.height);
	row->setProperty("md3GroupedRow", true);
	struct RowState {
		Ui::PeerUserpicView userpic;
		Ui::Animations::Simple over;
		bool overShown = false;
		QString status;
	};
	const auto state = row->lifetime().make_state<RowState>();
	const auto updateStatus = [=] {
		const auto info = community->communityInfo();
		const auto count = info ? int(info->linkedPeers().size()) : 0;
		state->status = count
			? tr::lng_community_profile_status(tr::now, lt_count, count)
			: tr::lng_community_title(tr::now);
		row->update();
	};
	updateStatus();
	community->loadUserpic();
	community->session().downloaderTaskFinished(
	) | rpl::on_next([=] {
		row->update();
	}, row->lifetime());
	community->session().changes().peerUpdates(
		community,
		Data::PeerUpdate::Flag::FullInfo
			| Data::PeerUpdate::Flag::Name
			| Data::PeerUpdate::Flag::Photo
	) | rpl::on_next(updateStatus, row->lifetime());
	row->events() | rpl::on_next([=](not_null<QEvent*> e) {
		const auto type = e->type();
		if (type != QEvent::Enter && type != QEvent::Leave) {
			return;
		}
		const auto shown = (type == QEvent::Enter);
		if (state->overShown == shown) {
			return;
		}
		state->overShown = shown;
		state->over.start(
			[=] { row->update(); },
			shown ? 0. : 1.,
			shown ? 1. : 0.,
			st::universalDuration);
	}, row->lifetime());
	row->paintRequest() | rpl::on_next([=] {
		auto p = Painter(row);
		const auto over = state->over.value(state->overShown ? 1. : 0.);
		if (style::Md3Grouped()) {
			const auto path = Ui::PaintGroupedRow(
				p,
				row,
				st::windowBg->c,
				over);
			p.save();
			p.setClipPath(path);
			row->paintRipple(p, 0, 0);
			p.restore();
		} else {
			p.fillRect(row->rect(), st::windowBg);
			if (over > 0.) {
				p.setOpacity(over);
				p.fillRect(row->rect(), st::windowBgOver);
				p.setOpacity(1.);
			}
			row->paintRipple(p, 0, 0);
		}
		const auto inset = style::Md3Grouped() ? style::ConvertScale(10) : 0;
		const auto left = inset + item.photoPosition.x();
		if (community->hasUserpic()
			&& community->useEmptyUserpic(state->userpic)) {
			community->loadUserpic();
			auto hq = PainterHighQualityEnabler(p);
			p.setPen(Qt::NoPen);
			p.setBrush(st::windowBgOver);
			p.drawEllipse(
				left,
				item.photoPosition.y(),
				item.photoSize,
				item.photoSize);
		} else {
			community->paintUserpicLeft(
				p,
				state->userpic,
				left,
				item.photoPosition.y(),
				row->width(),
				item.photoSize);
		}
		const auto textLeft = inset + item.namePosition.x();
		const auto available = row->width() - textLeft - inset
			- item.photoPosition.x();
		if (available <= 0) {
			return;
		}
		p.setPen(st::contactsNameFg);
		p.setFont(st::semiboldFont);
		p.drawTextLeft(
			textLeft,
			item.namePosition.y(),
			row->width(),
			st::semiboldFont->elided(community->name(), available));
		p.setPen(st::contactsStatusFg);
		p.setFont(st::contactsStatusFont);
		p.drawTextLeft(
			textLeft,
			item.statusPosition.y(),
			row->width(),
			st::contactsStatusFont->elided(state->status, available));
	}, row->lifetime());
	row->setAcceptBoth(true);
	row->clicks() | rpl::on_next([=](Qt::MouseButton button) {
		if (button == Qt::LeftButton) {
			window->showPeerInfo(community);
			return;
		} else if (button != Qt::RightButton) {
			return;
		}
		const auto history = community->owner().history(community);
		if (!history->owner().chatsFilters().has()
			|| !history->inChatList()
			|| (community->isCommunity()
				&& !community->collapsedInDialogs())) {
			return;
		}
		const auto menu = row->lifetime().make_state<
			base::unique_qptr<Ui::PopupMenu>>();
		*menu = base::make_unique_q<Ui::PopupMenu>(
			row,
			st::popupMenuWithIcons);
		Ui::Menu::CreateAddActionCallback(menu->get())({
			.text = tr::lng_filters_menu_add(tr::now),
			.handler = nullptr,
			.icon = &st::menuIconAddToFolder,
			.fillSubmenu = [&](not_null<Ui::PopupMenu*> submenu) {
				FillChooseFilterMenu(window, submenu, history);
			},
			.submenuSt = &st::foldersMenu,
		});
		(*menu)->popup(QCursor::pos());
	}, row->lifetime());

	if (!community->wasFullUpdated()) {
		community->session().api().requestFullPeer(community);
	}

	raw->toggle(true, anim::type::instant);
	return BlockPart{
		.widget = std::move(wrap),
		.shown = raw->toggledValue(),
	};
}

void DetailsFiller::addCommunityHiddenNote() {
	const auto peer = _peer.get();
	const auto community = peer->owner().channel(
		Data::PeerLinkedCommunityId(peer));
	auto shown = peer->session().changes().peerFlagsValue(
		community,
		Data::PeerUpdate::Flag::FullInfo
	) | rpl::map([=] {
		return community->communityInfo();
	}) | rpl::map([=](Data::CommunityInfo *info) -> rpl::producer<bool> {
		if (!info) {
			return rpl::single(false);
		}
		return info->linkedPeersValue() | rpl::map([=] {
			return info->isHidden(peer);
		});
	}) | rpl::flatten_latest() | rpl::distinct_until_changed();

	_blocks.addAbout({
		.text = tr::lng_community_hidden_chat_about(tr::marked),
		.shown = std::move(shown),
	});
}

BlockPart DetailsFiller::makeTopicsList(not_null<Data::Forum*> forum) {
	using namespace rpl::mappers;

	const auto parent = _blocks.layout();
	auto wrap = object_ptr<Ui::SlideWrap<Ui::VerticalLayout>>(
		parent,
		object_ptr<Ui::VerticalLayout>(parent));
	const auto raw = wrap.data();
	const auto window = _controller->parentController();
	const auto peer = forum->peer();
	auto showTopicsVisible = rpl::combine(
		window->adaptive().oneColumnValue(),
		window->shownForum().value(),
		_1 || (_2 != forum));
	const auto callback = [=] {
		if (const auto forum = peer->forum()) {
			if (peer->useSubsectionTabs()) {
				window->searchInChat(forum->history());
			} else {
				window->showForum(forum);
			}
		}
	};
	raw->toggleOn(rpl::duplicate(showTopicsVisible));
	AddMainButton(
		raw->entity(),
		tr::lng_forum_show_topics_list(),
		std::move(showTopicsVisible),
		callback,
		nullptr,
		nullptr);
	return BlockPart{
		.widget = std::move(wrap),
		.shown = raw->toggledValue(),
	};
}

void DetailsFiller::buildBlocks() {
	Expects(!_topic || !_topic->creating());

	if (const auto user = _sublist ? nullptr : _peer->asUser()) {
		if (!user->isSelf() || !Exd::Streamer::HideProfile()) {
			_blocks.add(makePersonalChannel(user));
			// MD3: channel, info and contact button form one block.
			if (!style::Md3Grouped()) {
				_blocks.addSeparator();
			}
		}
	}
	if (Data::PeerLinkedCommunityId(_peer)) {
		_blocks.add(makeCommunityLink(_peer));
		addCommunityHiddenNote();
	}
	_blocks.add(makeInfo());
	if (const auto user = _peer->asUser()) {
		_blocks.add(makeAddAsContact(user));
		addBotVerify();
		if (const auto info = user->botInfo.get()) {
			if (info->hasMainApp) {
				addMainApp(user);
			}
			if (info->canManageEmojiStatus) {
				_blocks.addSeparator();
				_blocks.add(makeBotPermissions(user));
			}
			if (const auto id = user->botManagerId()) {
				if (const auto mgr = user->owner().userLoaded(id)) {
					addManagedBotFooter(mgr);
				}
			}
			if (!_topic && !_sublist) {
				if (!style::Md3Grouped()) {
					_blocks.addSeparator();
				}
				_blocks.add(makeInviteToBot(user));
			}
		}
		if (!_sublist) {
			auto reactionSection = makeReportOrDeleteReaction();
			if (reactionSection.widget) {
				if (style::Md3Grouped()) {
					_blocks.addSeparator();
				}
				_blocks.add(std::move(reactionSection));
			}
		}
	} else if (const auto channel = _peer->asChannel()) {
		addBotVerify();
		if (!channel->isMegagroup()) {
			_blocks.add(makeViewChannel(channel));
		}
		if (const auto forum = channel->forum()) {
			_blocks.add(makeTopicsList(forum));
		}
	}
}

ActionsFiller::ActionsFiller(
	not_null<Controller*> controller,
	Ui::VerticalBlocks blocks,
	not_null<PeerData*> peer)
: _controller(controller)
, _blocks(blocks)
, _peer(peer) {
}

void ActionsFiller::startPart() {
	_wrap = _blocks.add(object_ptr<Ui::VerticalLayout>(_blocks.layout()));
}

void ActionsFiller::startBlock() {
	_blocks.addSeparator();
	startPart();
}

void ActionsFiller::addAffiliateProgram(not_null<UserData*> user) {
	if (!user->isBot()) {
		return;
	}

	const auto parent = _blocks.layout();
	_blocks.addSeparator();
	const auto wrap = _blocks.add(
		object_ptr<Ui::SlideWrap<Ui::VerticalLayout>>(
			parent,
			object_ptr<Ui::VerticalLayout>(parent)));
	const auto inner = wrap->entity();
	auto program = user->session().changes().peerFlagsValue(
		user,
		Data::PeerUpdate::Flag::StarRefProgram
	) | rpl::map([=] {
		return user->botInfo->starRefProgram;
	}) | rpl::start_spawning(inner->lifetime());
	auto commission = rpl::duplicate(
		program
	) | rpl::filter([=](StarRefProgram program) {
		return program.commission > 0;
	}) | rpl::map([=](StarRefProgram program) {
		return Info::BotStarRef::FormatCommission(program.commission);
	});
	const auto show = _controller->uiShow();

	struct StarRefRecipients {
		std::vector<not_null<PeerData*>> list;
		bool requested = false;
		Fn<void()> open;
	};
	const auto recipients = inner->lifetime().make_state<StarRefRecipients>();
	recipients->open = [=] {
		if (!recipients->list.empty()) {
			const auto program = user->botInfo->starRefProgram;
			show->show(Info::BotStarRef::JoinStarRefBox(
				{ user, { program } },
				user->session().user(),
				recipients->list));
		} else if (!recipients->requested) {
			recipients->requested = true;
			const auto done = crl::guard(inner, [=](
					std::vector<not_null<PeerData*>> list) {
				recipients->list = std::move(list);
				recipients->open();
			});
			Info::BotStarRef::ResolveRecipients(&user->session(), done);
		}
	};

	inner->add(EditPeerInfoBox::CreateButton(
		inner,
		tr::lng_manage_peer_bot_star_ref(),
		rpl::duplicate(commission),
		recipients->open,
		st::infoSharedMediaCountButton,
		{ .icon = &st::menuIconSharing }));

	wrap->toggleOn(std::move(
		program
	) | rpl::map([](StarRefProgram program) {
		return program.commission > 0;
	}));
	wrap->finishAnimating();

	_blocks.addAbout({
		.text = tr::lng_manage_peer_bot_star_ref_about(
			lt_bot,
			rpl::single(TextWithEntities{ user->name() }),
			lt_amount,
			std::move(commission) | rpl::map(tr::marked),
			tr::rich),
	});
}

void ActionsFiller::addBalanceActions(not_null<UserData*> user) {
	const auto parent = _blocks.layout();
	_blocks.addSeparator();
	const auto wrap = _blocks.add(
		object_ptr<Ui::SlideWrap<Ui::VerticalLayout>>(
			parent,
			object_ptr<Ui::VerticalLayout>(parent)));
	const auto inner = wrap->entity();
	Ui::AddSubsectionTitle(inner, tr::lng_manage_peer_bot_balance());
	auto currencyBalance = AddCurrencyAction(user, inner, _controller);
	auto creditsBalance = AddCreditsAction(user, inner, _controller);
	wrap->toggleOn(
		rpl::combine(
			std::move(currencyBalance),
			std::move(creditsBalance)
		) | rpl::map((rpl::mappers::_1 > CreditsAmount(0))
			|| (rpl::mappers::_2 > CreditsAmount(0))));
}

void ActionsFiller::addInviteToGroupAction(not_null<UserData*> user) {
	const auto notEmpty = [](const QString &value) {
		return !value.isEmpty();
	};
	const auto controller = _controller->parentController();
	AddActionButton(
		_wrap,
		InviteToChatButton(user) | rpl::filter(notEmpty),
		InviteToChatButton(user) | rpl::map(notEmpty),
		[=] { AddBotToGroupBoxController::Start(controller, user); },
		&st::infoIconAddMember);
	_blocks.addNote({
		.text = InviteToChatAbout(user) | rpl::map(tr::marked),
	});
	startPart();
}

void ActionsFiller::addShareContactAction(not_null<UserData*> user) {
	const auto controller = _controller->parentController();
	AddActionButton(
		_wrap,
		tr::lng_info_share_contact(),
		CanShareContactValue(user),
		[=] { Window::PeerMenuShareContactBox(controller, user); },
		&st::infoIconShare);
}

void ActionsFiller::addEditContactAction(not_null<UserData*> user) {
	const auto controller = _controller->parentController();
	const auto edit = [=] {
		if (controller->showFrozenError()) {
			return;
		}
		controller->window().show(Box(EditContactBox, controller, user));
	};
	AddActionButton(
		_wrap,
		tr::lng_info_edit_contact(),
		IsContactValue(user),
		edit,
		&st::infoIconEdit);
}

void ActionsFiller::addDeleteContactAction(not_null<UserData*> user) {
	const auto controller = _controller->parentController();
	AddActionButton(
		_wrap,
		tr::lng_info_delete_contact(),
		IsContactValue(user),
		[=] { Window::PeerMenuDeleteContact(controller, user); },
		&st::infoIconDelete);
}

void ActionsFiller::addFastButtonsMode(not_null<UserData*> user) {
	Expects(user->isBot());

	const auto bots = &user->session().fastButtonsBots();
	const auto button = _wrap->add(object_ptr<Ui::SettingsButton>(
		_wrap,
		rpl::single(u"Fast buttons mode"_q),
		st::infoSharedMediaButton));
	object_ptr<Info::Profile::FloatingIcon>(
		button,
		st::infoIconMediaBot,
		st::infoSharedMediaButtonIconPosition);

	button->toggleOn(bots->enabledValue(user));
	button->toggledValue(
	) | rpl::filter([=](bool value) {
		return value != bots->enabled(user);
	}) | rpl::on_next([=](bool value) {
		bots->setEnabled(user, value);
	}, button->lifetime());

	startBlock();
}

void ActionsFiller::addBotCommandActions(not_null<UserData*> user) {
	if (FastButtonsMode()) {
		addFastButtonsMode(user);
	}
	const auto window = _controller->parentController();
	const auto findBotCommand = [user](const QString &command) {
		if (!user->isBot()) {
			return QString();
		}
		for (const auto &data : user->botInfo->commands) {
			const auto isSame = !data.command.compare(
				command,
				Qt::CaseInsensitive);
			if (isSame) {
				return data.command;
			}
		}
		return QString();
	};
	const auto hasBotCommandValue = [=](const QString &command) {
		return user->session().changes().peerFlagsValue(
			user,
			Data::PeerUpdate::Flag::BotCommands
		) | rpl::map([=] {
			return !findBotCommand(command).isEmpty();
		});
	};
	const auto makeOtherContext = [=] {
		return QVariant::fromValue(ClickHandlerContext{
			.sessionWindow = base::make_weak(window),
			.peer = user,
		});
	};
	const auto sendBotCommand = [=](const QString &command) {
		const auto original = findBotCommand(command);
		if (original.isEmpty()) {
			return false;
		}
		BotCommandClickHandler('/' + original).onClick(ClickContext{
			Qt::LeftButton,
			makeOtherContext()
		});
		return true;
	};
	const auto addBotCommand = [=](
			rpl::producer<QString> text,
			const QString &command,
			const style::icon *icon = nullptr) {
		AddActionButton(
			_wrap,
			std::move(text),
			hasBotCommandValue(command),
			[=] { sendBotCommand(command); },
			icon);
	};
	addBotCommand(
		tr::lng_profile_bot_help(),
		u"help"_q,
		&st::infoIconInformation);
	addBotCommand(
		tr::lng_profile_bot_settings(),
		u"settings"_q,
		&st::infoIconSettings);
	//addBotCommand(tr::lng_profile_bot_privacy(), u"privacy"_q);
	const auto openUrl = [=](const QString &url) {
		Core::App().iv().openWithIvPreferred(
			&user->session(),
			url,
			makeOtherContext());
	};
	const auto openPrivacyPolicy = [=] {
		if (const auto info = user->botInfo.get()) {
			if (!info->privacyPolicyUrl.isEmpty()) {
				openUrl(info->privacyPolicyUrl);
				return;
			}
		}
		if (!sendBotCommand(u"privacy"_q)) {
			HiddenUrlClickHandler::OpenTranslatedWithIv(
				&user->session(),
				tr::lng_profile_bot_privacy_url,
				makeOtherContext());
		}
	};
	AddActionButton(
		_wrap,
		tr::lng_profile_bot_privacy(),
		rpl::single(true),
		openPrivacyPolicy,
		&st::infoIconPrivacyPolicy);
}

void ActionsFiller::addReportAction() {
	const auto peer = _peer;
	const auto controller = _controller->parentController();
	const auto report = [=] {
		ShowReportMessageBox(controller->uiShow(), peer, {}, {});
	};
	AddActionButton(
		_wrap,
		tr::lng_profile_report(),
		rpl::single(true),
		report,
		&st::infoIconReport,
		st::infoBlockButton);
}

void ActionsFiller::addBlockAction(not_null<UserData*> user) {
	const auto controller = _controller->parentController();
	const auto window = &controller->window();

	auto text = user->session().changes().peerFlagsValue(
		user,
		Data::PeerUpdate::Flag::IsBlocked
	) | rpl::map([=] {
		switch (user->blockStatus()) {
		case UserData::BlockStatus::Blocked:
			return ((user->isBot() && !user->isSupport())
				? tr::lng_profile_restart_bot
				: tr::lng_profile_unblock_user)();
		case UserData::BlockStatus::NotBlocked:
		default:
			return ((user->isBot() && !user->isSupport())
				? tr::lng_profile_block_bot
				: tr::lng_profile_block_user)();
		}
	}) | rpl::flatten_latest(
	) | rpl::start_spawning(_wrap->lifetime());

	auto toggleOn = rpl::duplicate(
		text
	) | rpl::map([](const QString &text) {
		return !text.isEmpty();
	});
	auto callback = [=] {
		if (user->isBlocked()) {
			const auto show = controller->uiShow();
			Window::PeerMenuUnblockUserWithBotRestart(show, user);
			if (user->isBot()) {
				controller->showPeerHistory(user);
			}
		} else if (user->isBot()) {
			user->session().api().blockedPeers().block(user);
		} else {
			window->show(Box(
				Window::PeerMenuBlockUserBox,
				window,
				user,
				v::null,
				v::null));
		}
	};
	AddActionButton(
		_wrap,
		rpl::duplicate(text),
		std::move(toggleOn),
		std::move(callback),
		&st::infoIconBlock,
		st::infoBlockButton);
}

void ActionsFiller::addLeaveChannelAction(not_null<ChannelData*> channel) {
	Expects(_controller->parentController());

	AddActionButton(
		_wrap,
		tr::lng_profile_leave_channel(),
		AmInChannelValue(channel),
		Window::DeleteAndLeaveHandler(
			_controller->parentController(),
			channel),
		&st::infoIconLeave);
}

void ActionsFiller::addJoinChannelAction(
		not_null<ChannelData*> channel) {
	auto newsMode = Api::NewsAvailableValue(&channel->session())
		| rpl::map([=](bool available) {
			return available && channel->isBroadcast();
		});
	auto joinVisible = rpl::combine(
		AmInChannelValue(channel),
		std::move(newsMode)
	) | rpl::map([=](bool amIn, bool news) {
		return news ? !channel->amParticipant() : !amIn;
	}) | rpl::start_spawning(_wrap->lifetime());
	AddActionButton(
		_wrap,
		tr::lng_profile_join_channel(),
		rpl::duplicate(joinVisible),
		[=] { channel->session().api().joinChannel(channel); },
		&st::infoIconAddMember);
	_wrap->add(object_ptr<Ui::SlideWrap<Ui::FixedHeightWidget>>(
		_wrap,
		CreateSkipWidget(
			_wrap,
			st::infoBlockButtonSkip))
	)->setDuration(
		st::infoSlideDuration
	)->toggleOn(
		rpl::duplicate(joinVisible)
	);
}

void ActionsFiller::fillUserActions(not_null<UserData*> user) {
	if (user->isBot()) {
		addAffiliateProgram(user);
		addBalanceActions(user);
	}
	startBlock();
	if (user->isBot()) {
		addInviteToGroupAction(user);
	}
	addShareContactAction(user);
	if (!user->isSelf()) {
		addEditContactAction(user);
		addDeleteContactAction(user);
	}
	if (CanReportBot(user)) {
		addBotCommandActions(user);
		_wrap->add(CreateSkipWidget(_wrap, st::infoBlockButtonSkip));
		addReportAction();
	}
	if (!user->isSelf() && !user->isSupport() && !user->isVerifyCodes()) {
		addBlockAction(user);
	}
}

void ActionsFiller::fillChannelActions(
		not_null<ChannelData*> channel) {
	startBlock();
	addJoinChannelAction(channel);
	addLeaveChannelAction(channel);
	if (!channel->amCreator()) {
		addReportAction();
	}
}

void ActionsFiller::fill() {
	if (const auto user = _peer->asUser()) {
		fillUserActions(user);
	} else if (const auto channel = _peer->asChannel()) {
		if (!channel->isMegagroup()) {
			fillChannelActions(channel);
		}
	}
}

} // namespace

const char kOptionShowPeerIdBelowAbout[] = "show-peer-id-below-about";
const char kOptionShowChannelJoinedBelowAbout[] = "show-channel-joined-below-about";

void AddActionsBlocks(
		Ui::VerticalBlocks blocks,
		not_null<Controller*> controller,
		not_null<PeerData*> peer) {
	ActionsFiller filler(controller, blocks, peer);
	filler.fill();
}

void SetupAddChannelMember(
		not_null<Window::SessionNavigation*> navigation,
		not_null<Ui::RpWidget*> parent,
		not_null<ChannelData*> channel) {
	auto add = Ui::CreateChild<Ui::IconButton>(
		parent.get(),
		st::infoMembersAddMember);
	add->setAccessibleName(tr::lng_channel_add_members(tr::now));
	add->showOn(CanAddMemberValue(channel));
	add->addClickHandler([=] {
		Window::PeerMenuAddChannelMembers(navigation, channel);
	});
	parent->widthValue(
	) | rpl::on_next([add](int newWidth) {
		auto availableWidth = newWidth
			- st::infoMembersButtonPosition.x();
		add->moveToLeft(
			availableWidth - add->width(),
			st::infoMembersButtonPosition.y(),
			newWidth);
	}, add->lifetime());
}

object_ptr<Ui::RpWidget> SetupChannelMembersAndManage(
		not_null<Controller*> controller,
		not_null<Ui::RpWidget*> parent,
		not_null<PeerData*> peer) {
	using namespace rpl::mappers;

	auto channel = peer->asChannel();
	if (!channel || channel->isMegagroup()) {
		return { nullptr };
	}

	auto result = object_ptr<Ui::SlideWrap<Ui::VerticalLayout>>(
		parent,
		object_ptr<Ui::VerticalLayout>(parent));
	if (!style::Md3Grouped()) {
		result->entity()->add(CreateSkipWidget(result));
	}

	auto membersShown = rpl::combine(
		MembersCountValue(channel),
		Data::PeerFlagValue(
			channel,
			ChannelDataFlag::CanViewParticipants),
			(_1 > 0) && _2);
	auto membersText = tr::lng_chat_status_subscribers(
		lt_count_decimal,
		MembersCountValue(channel) | tr::to_count());
	auto membersCallback = [=] {
		controller->showSection(std::make_shared<Info::Memento>(
			channel,
			Info::Section::Type::Members));
	};

	const auto membersWrap = AddActionButton(
		result->entity(),
		std::move(membersText),
		rpl::duplicate(membersShown),
		std::move(membersCallback),
		nullptr);
	const auto membersButton = membersWrap->entity();
	SetupAddChannelMember(controller, membersButton, channel);
	object_ptr<FloatingIcon>(
		membersWrap,
		st::infoIconMembers,
		st::infoChannelMembersIconPosition);

	auto adminsShown = peer->session().changes().peerFlagsValue(
		channel,
		Data::PeerUpdate::Flag::Rights
	) | rpl::map([=] { return channel->canViewAdmins(); });
	auto adminsText = tr::lng_profile_administrators(
		lt_count_decimal,
		Info::Profile::MigratedOrMeValue(
			channel
		) | rpl::map(
			Info::Profile::AdminsCountValue
		) | rpl::flatten_latest() | tr::to_count());
	auto adminsCallback = [=] {
		ParticipantsBoxController::Start(
			controller,
			channel,
			ParticipantsBoxController::Role::Admins);
	};

	const auto adminsWrap = AddActionButton(
		result->entity(),
		std::move(adminsText),
		rpl::duplicate(adminsShown),
		std::move(adminsCallback),
		nullptr);
	const auto adminsButton = adminsWrap->entity();
	rpl::merge(
		membersWrap->heightValue() | rpl::to_empty,
		adminsWrap->heightValue() | rpl::to_empty
	) | rpl::on_next([=] {
		membersButton->update();
		adminsButton->update();
	}, adminsButton->lifetime());
	object_ptr<FloatingIcon>(
		adminsWrap,
		st::menuIconAdmin,
		st::infoChannelAdminsIconPosition);

	const auto canViewBalance = false
		|| (channel->flags() & ChannelDataFlag::CanViewRevenue)
		|| (channel->flags() & ChannelDataFlag::CanViewCreditsRevenue)
		|| (channel->loadedStatus() != ChannelData::LoadedStatus::Full);
	if (canViewBalance) {
		const auto balanceWrap = result->entity()->add(
			object_ptr<Ui::SlideWrap<Ui::VerticalLayout>>(
				result->entity(),
				object_ptr<Ui::VerticalLayout>(result->entity())));
		auto refreshed = channel->session().credits().refreshedByPeerId(
			channel->id);
		auto creditsValue = rpl::single(
			rpl::empty_value()
		) | rpl::then(rpl::duplicate(refreshed)) | rpl::map([=] {
			return channel->session().credits().balance(channel->id);
		});
		auto currencyValue = rpl::single(
			rpl::empty_value()
		) | rpl::then(rpl::duplicate(refreshed)) | rpl::map([=] {
			return channel->session().credits().balanceCurrency(channel->id);
		});
		const auto emptyAmount = CreditsAmount(0);
		balanceWrap->toggleOn(
			rpl::combine(
				rpl::duplicate(creditsValue),
				rpl::duplicate(currencyValue)
			) | rpl::map(rpl::mappers::_1 > emptyAmount
				|| rpl::mappers::_2 > emptyAmount),
			anim::type::normal);
		balanceWrap->finishAnimating();

		const auto &st = st::infoSharedMediaButton;

		auto customEmojiFactory = [height = st.style.font->height,
				font = st.rightLabel.style.font,
				color = st.rightLabel.textFg->c](
			QStringView data,
			const Ui::Text::MarkedContext &context
		) -> std::unique_ptr<Ui::Text::CustomEmoji> {
			return (data == Ui::kCreditsCurrency)
				? Ui::MakeCreditsIconEmoji(height, 1)
				: MakeWrappedEmoji<Ui::Text::ShiftedEmoji>(
					Ui::Earn::MakeCurrencyIconEmoji(font, color),
					QPoint(0, st::channelEarnCurrencyCommonMargins.top()));
		};
		const auto context = Ui::Text::MarkedContext{
			.customEmojiFactory = std::move(customEmojiFactory),
		};

		const auto balance = balanceWrap->entity();
		const auto button = AddActionButton(
			balance,
			tr::lng_manage_peer_bot_balance(),
			rpl::single(true),
			[=] { controller->showSection(Info::ChannelEarn::Make(peer)); },
			nullptr);

		::Settings::CreateRightLabel(
			button->entity(),
			rpl::combine(
				std::move(creditsValue),
				std::move(currencyValue)
			) | rpl::map([](CreditsAmount credits, CreditsAmount currency) {
				auto creditsText = (credits > CreditsAmount(0))
					? Ui::MakeCreditsIconEntity()
						.append(QChar(' '))
						.append(Info::ChannelEarn::MajorPart(credits))
						.append(credits.nano()
							? Info::ChannelEarn::MinorPart(credits)
							: QString())
					: TextWithEntities();
				auto currencyText = (currency > CreditsAmount(0))
					? Ui::Text::SingleCustomEmoji("_")
						.append(QChar(' '))
						.append(Info::ChannelEarn::MajorPart(currency))
						.append(Info::ChannelEarn::MinorPart(currency))
					: TextWithEntities();
				return currencyText
					.append(QChar(' '))
					.append(std::move(creditsText));
			}),
			st,
			tr::lng_manage_peer_bot_balance(),
			context);

		object_ptr<FloatingIcon>(
			balance,
			st::menuIconEarn,
			st::infoChannelAdminsIconPosition);
	}

	result->setDuration(st::infoSlideDuration)->toggleOn(
		rpl::combine(
			std::move(membersShown),
			std::move(adminsShown)
		) | rpl::map(rpl::mappers::_1 || rpl::mappers::_2));

	if (!style::Md3Grouped()) {
		result->entity()->add(CreateSkipWidget(result));
	}

	return result;
}

void AddDetailsBlocks(
		Ui::VerticalBlocks blocks,
		not_null<Controller*> controller,
		not_null<PeerData*> peer,
		Data::ForumTopic *topic,
		Data::SavedSublist *sublist,
		Origin origin) {
	if (topic) {
		DetailsFiller filler(controller, blocks, topic);
		filler.buildBlocks();
	} else if (sublist) {
		DetailsFiller filler(controller, blocks, sublist);
		filler.buildBlocks();
	} else {
		DetailsFiller filler(controller, blocks, peer, origin);
		filler.buildBlocks();
	}
}

} // namespace Profile
} // namespace Info
