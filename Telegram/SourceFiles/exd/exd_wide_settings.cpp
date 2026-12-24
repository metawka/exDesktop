#include "exd/exd_wide_settings.h"

#include "base/event_filter.h"
#include "base/unixtime.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "dialogs/dialogs_widget.h"
#include "exd/exd_config.h"
#include "exd/exd_lang.h"
#include "exd/exd_md3.h"
#include "exd/exd_plugins_ui.h"
#include "exd/exd_update_box.h"
#include "exd/exd_streamer.h"
#include "exd/exd_wide_box.h"
#include "history/admin_log/history_admin_log_item.h"
#include "history/history.h"
#include "history/history_item.h"
#include "history/view/history_view_element.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "mainwidget.h"
#include "mainwindow.h"
#include "settings/sections/settings_advanced.h"
#include "settings/sections/settings_calls.h"
#include "settings/sections/settings_chat.h"
#include "settings/sections/settings_exd.h"
#include "settings/sections/settings_folders.h"
#include "settings/sections/settings_information.h"
#include "settings/sections/settings_main.h"
#include "settings/sections/settings_notifications.h"
#include "settings/sections/settings_privacy_security.h"
#include "settings/settings_faq_suggestions.h"
#include "ui/chat/chat_style.h"
#include "ui/chat/chat_theme.h"
#include "ui/boxes/confirm_box.h"
#include "ui/effects/layer_backdrop.h"
#include "ui/effects/path_shift_gradient.h"
#include "ui/layers/generic_box.h"
#include "ui/layers/layer_widget.h"
#include "ui/painter.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/fields/input_field.h"
#include "ui/widgets/labels.h"
#include "ui/widgets/scroll_area.h"
#include "ui/wrap/vertical_layout.h"
#include "window/section_widget.h"
#include "window/themes/window_theme.h"
#include "window/window_session_controller.h"
#include "styles/style_chat.h"
#include "styles/style_info.h"
#include "styles/style_layers.h"
#include "styles/style_menu_icons.h"
#include "styles/style_settings.h"
#include "styles/style_widgets.h"

#include <QtGui/QtEvents>
#include <QtWidgets/QApplication>

namespace Exd::WideSettings {
namespace {

constexpr auto kRefreshPeriod = crl::time(1500);
constexpr auto kRefreshDelay = crl::time(15);
constexpr auto kRefreshAgain = crl::time(220);
constexpr auto kCoverDuration = crl::time(140);

[[nodiscard]] int Px(int value) {
	return style::ConvertScale(value);
}

[[nodiscard]] QColor Mix(QColor a, QColor b, float64 k) {
	return anim::color(a, b, k);
}

[[nodiscard]] QColor TonalColor(float64 k) {
	return Mix(WideBox::SideFill(), st::windowBgActive->c, k);
}

// Help
class HelpTip final : public Ui::RpWidget {
public:
	HelpTip(QWidget *parent, const QString &text)
	: RpWidget(parent)
	, _label(this, text, st::exdAbout) {
		setAttribute(Qt::WA_TransparentForMouseEvents);
		_label->setTextColorOverride(st::windowFg->c);
		_label->resizeToWidth(
			std::min(_label->textMaxWidth() + 1, Px(270)));
		_label->move(Px(14), Px(11));
		resize(
			_label->width() + 2 * Px(14),
			_label->height() + 2 * Px(11));
	}

protected:
	void paintEvent(QPaintEvent *e) override {
		auto p = QPainter(this);
		auto hq = PainterHighQualityEnabler(p);
		p.setPen(Qt::NoPen);
		p.setBrush(Mix(st::windowBg->c, st::windowFg->c, .13));
		p.drawRoundedRect(rect(), Px(14), Px(14));
	}

private:
	object_ptr<Ui::FlatLabel> _label;

};

class HelpButton final : public Ui::AbstractButton {
public:
	HelpButton(QWidget *parent, rpl::producer<QString> text)
	: AbstractButton(parent)
	, _text(std::move(text)) {
		resize(Px(18), Px(18));
		_text.value() | rpl::on_next([=](const QString &text) {
			setAccessibleName(text);
		}, lifetime());
		setClickedCallback([=] { showTip(); });
	}
	~HelpButton() {
		delete _tip.data();
	}

protected:
	void onStateChanged(State was, StateChangeSource source) override {
		if (isOver()) {
			showTip();
		} else {
			delete _tip.data();
		}
		update();
	}
	void paintEvent(QPaintEvent *e) override {
		auto p = QPainter(this);
		auto hq = PainterHighQualityEnabler(p);
		p.setPen(Qt::NoPen);
		p.setBrush(TonalColor(isOver() ? .4 : .22));
		p.drawEllipse(rect());
		p.setPen(st::windowActiveTextFg);
		p.setFont(st::normalFont->bold());
		p.drawText(rect(), Qt::AlignCenter, u"?"_q);
	}

private:
	void showTip() {
		const auto top = window();
		if (_tip || !top) {
			return;
		}
		_tip = Ui::CreateChild<HelpTip>(top, _text.current());
		const auto at = mapTo(top, QPoint(width() / 2, height()));
		const auto skip = Px(8);
		const auto left = std::clamp(
			at.x() - _tip->width() / 2,
			skip,
			std::max(top->width() - _tip->width() - skip, skip));
		const auto below = at.y() + skip;
		_tip->move(left, (below + _tip->height() + skip > top->height())
			? (at.y() - height() - skip - _tip->height())
			: below);
		_tip->show();
		_tip->raise();
	}

	rpl::variable<QString> _text;
	QPointer<HelpTip> _tip;

};

// Row
class SideRow final : public Ui::AbstractButton {
public:
	SideRow(
		QWidget *parent,
		rpl::producer<QString> title,
		const style::icon &icon)
	: AbstractButton(parent)
	, _icon(icon) {
		std::move(title) | rpl::on_next([=](const QString &text) {
			_title = text;
			setAccessibleName(text);
			update();
		}, lifetime());
	}

	void setGroup(bool first, bool last) {
		_first = first;
		_last = last;
		update();
	}
	void setCurrent(bool current) {
		if (_current != current) {
			_current = current;
			update();
		}
	}

protected:
	int resizeGetHeight(int width) override {
		return Px(38);
	}
	void onStateChanged(State was, StateChangeSource source) override {
		update();
	}
	void paintEvent(QPaintEvent *e) override {
		auto p = QPainter(this);
		auto hq = PainterHighQualityEnabler(p);
		const auto shape = Md3::RowShape(rect(), _first, _last);
		p.fillPath(shape, Mix(
			WideBox::SideFill(),
			st::windowFg->c,
			(isOver() && !_current) ? .05 : 0.));
		if (_current) {
			auto bg = st::windowActiveTextFg->c;
			bg.setAlphaF(.16);
			p.fillPath(shape, bg);
		}
		const auto box = QRect(Px(10), 0, Px(26), height());
		_icon.paintInCenter(
			p,
			box,
			_current ? st::windowActiveTextFg->c : st::windowBoldFg->c);
		const auto left = box.x() + box.width() + Px(9);
		const auto &font = st::normalFont;
		p.setFont(font);
		p.setPen(_current ? st::windowActiveTextFg : st::windowBoldFg);
		p.drawText(
			left,
			(height() - font->height) / 2 + font->ascent,
			font->elided(_title, width() - left - Px(8)));
	}

private:
	const style::icon &_icon;
	QString _title;
	bool _current = false;
	bool _first = false;
	bool _last = false;

};

class SideHeader final : public Ui::AbstractButton {
public:
	SideHeader(QWidget *parent, not_null<UserData*> user)
	: AbstractButton(parent)
	, _user(user) {
		resize(width(), Px(56));
		setAccessibleName(user->name());
		user->session().downloaderTaskFinished(
		) | rpl::on_next([=] { update(); }, lifetime());
	}

protected:
	void onStateChanged(State was, StateChangeSource source) override {
		update();
	}
	void paintEvent(QPaintEvent *e) override {
		auto p = Painter(this);
		auto hq = PainterHighQualityEnabler(p);
		p.fillPath(Md3::RowShape(rect(), true, false), Mix(
			WideBox::SideFill(),
			st::windowFg->c,
			isOver() ? .05 : 0.));
		const auto size = Px(40);
		const auto top = (height() - size) / 2;
		_user->paintUserpicLeft(p, _view, Px(10), top, width(), size);
		const auto left = Px(10) + size + Px(10);
		const auto available = width() - left - Px(10);
		const auto username = Streamer::Active()
			? QString()
			: _user->username();
		const auto &bold = st::semiboldFont;
		const auto &font = st::normalFont;
		const auto block = bold->height
			+ (username.isEmpty() ? 0 : font->height);
		const auto y = (height() - block) / 2;
		p.setPen(st::windowBoldFg);
		p.setFont(bold);
		p.drawText(
			left,
			y + bold->ascent,
			bold->elided(_user->name(), available));
		if (!username.isEmpty()) {
			p.setPen(st::windowSubTextFg);
			p.setFont(font);
			p.drawText(
				left,
				y + bold->height + font->ascent,
				font->elided('@' + username, available));
		}
	}

private:
	const not_null<UserData*> _user;
	Ui::PeerUserpicView _view;

};

class FoundRow final : public Ui::AbstractButton {
public:
	FoundRow(
		QWidget *parent,
		const TextWithEntities &title,
		bool first,
		bool last)
	: AbstractButton(parent)
	, _title(st::defaultTextStyle, title, kMarkupTextOptions, Px(80))
	, _first(first)
	, _last(last) {
		setAccessibleName(title.text);
	}

protected:
	int resizeGetHeight(int width) override {
		const auto lines = std::min(
			_title.countHeight(width - 2 * Px(14)),
			2 * st::defaultTextStyle.font->height);
		return std::max(lines + 2 * Px(9), Px(38));
	}
	void onStateChanged(State was, StateChangeSource source) override {
		update();
	}
	void paintEvent(QPaintEvent *e) override {
		auto p = Painter(this);
		{
			auto hq = PainterHighQualityEnabler(p);
			p.fillPath(Md3::RowShape(rect(), _first, _last), Mix(
				WideBox::SideFill(),
				st::windowFg->c,
				isOver() ? .05 : 0.));
		}
		const auto available = width() - 2 * Px(14);
		const auto lines = std::min(
			_title.countHeight(available),
			2 * st::defaultTextStyle.font->height);
		p.setPen(st::windowBoldFg);
		_title.drawElided(
			p,
			Px(14),
			(height() - lines) / 2,
			available,
			2);
	}

private:
	Ui::Text::String _title;
	const bool _first = false;
	const bool _last = false;

};

class SideSearch final : public Ui::RpWidget {
public:
	explicit SideSearch(QWidget *parent)
	: RpWidget(parent)
	, _field(Ui::CreateChild<Ui::InputField>(
		this,
		st::defaultMultiSelectSearchField,
		tr::lng_dlg_filter()))
	, _clear(Ui::CreateChild<Ui::CrossButton>(
		this,
		st::defaultMultiSelectSearchCancel)) {
		resize(width(), Px(42));
		setCursor(style::cur_text);
		_field->changes() | rpl::on_next([=] {
			_query = _field->getLastText().trimmed();
			_clear->toggle(
				!_field->getLastText().isEmpty(),
				anim::type::normal);
		}, lifetime());
		_clear->setClickedCallback([=] {
			_field->setText(QString());
			_query = QString();
			_clear->hide(anim::type::normal);
			_field->setFocus();
		});
		_clear->hide(anim::type::instant);
		sizeValue() | rpl::on_next([=](QSize size) {
			_clear->move(
				size.width() - _clear->width() + Px(2),
				(size.height() - _clear->height()) / 2);
			_field->resizeToWidth(_clear->x() - Px(43));
			_field->move(Px(43), (size.height() - _field->height()) / 2);
		}, lifetime());
	}

	[[nodiscard]] not_null<Ui::InputField*> field() const {
		return _field;
	}
	[[nodiscard]] rpl::producer<QString> query() const {
		return _query.value();
	}
	[[nodiscard]] bool clear() {
		if (_field->getLastText().isEmpty()) {
			return false;
		}
		_clear->clicked(Qt::NoModifier, Qt::LeftButton);
		return true;
	}

protected:
	void mousePressEvent(QMouseEvent *e) override {
		_field->setFocus();
	}
	void paintEvent(QPaintEvent *e) override {
		auto p = QPainter(this);
		auto hq = PainterHighQualityEnabler(p);
		p.fillPath(
			Md3::RowShape(rect(), false, true),
			WideBox::SideFill());
		st::menuIconSearch.paintInCenter(
			p,
			QRect(Px(10), 0, Px(26), height()),
			st::windowSubTextFg->c);
	}

private:
	const not_null<Ui::InputField*> _field;
	const not_null<Ui::CrossButton*> _clear;
	rpl::variable<QString> _query;

};

// Regions
enum class Region {
	None,
	Folders,
	List,
	Messages,
	Field,
};

[[nodiscard]] Region RegionFor(const QString &id) {
	static const auto map = base::flat_map<QString, Region>{
		{ u"exd/folder_title_style"_q, Region::Folders },
		{ u"exd/folder_counter"_q, Region::Folders },
		{ u"exd/hide_all_chats"_q, Region::Folders },
		{ u"exd/hide_status"_q, Region::List },
		{ u"exd/hide_stories"_q, Region::List },
		{ u"exd/sender_mini_avatars"_q, Region::List },
		{ u"exd/avatar_corners"_q, Region::List },
		{ u"exd/single_corner_radius"_q, Region::List },
		{ u"exd/bubble_radius"_q, Region::Messages },
		{ u"exd/remove_message_tail"_q, Region::Messages },
		{ u"exd/edited_icon"_q, Region::Messages },
		{ u"exd/disable_colorful_replies"_q, Region::Messages },
		{ u"exd/forward_count"_q, Region::Messages },
		{ u"exd/hide_share_button"_q, Region::Messages },
		{ u"exd/exd_noise_collapse"_q, Region::Messages },
		{ u"exd/poll_results_before_voting"_q, Region::Messages },
		{ u"exd/time_with_seconds"_q, Region::Messages },
		{ u"exd/name_accent"_q, Region::Messages },
		{ u"exd/sticker_size"_q, Region::Messages },
		{ u"exd/sticker_time"_q, Region::Messages },
		{ u"exd/exd_round_size"_q, Region::Messages },
		{ u"exd/custom_chat_themes"_q, Region::Messages },
		{ u"exd/chars_counter"_q, Region::Field },
		{ u"exd/bottom_button"_q, Region::Field },
		{ u"exd/quote_reply"_q, Region::Field },
		{ u"exd/hide_send_as"_q, Region::Field },
		{ u"exd/comma_after_mention"_q, Region::Field },
	};
	const auto i = map.find(id);
	return (i != end(map)) ? i->second : Region::None;
}

// Sample
class SampleDelegate final : public HistoryView::DefaultElementDelegate {
public:
	SampleDelegate(not_null<Ui::ChatStyle*> st, Fn<void()> update)
	: _gradient(HistoryView::MakePathShiftGradient(st, std::move(update))) {
	}

	bool elementAnimationsPaused() override {
		return true;
	}
	auto elementPathShiftGradient()
	-> not_null<Ui::PathShiftGradient*> override {
		return _gradient.get();
	}
	HistoryView::Context elementContext() override {
		return HistoryView::Context::AdminLog;
	}

private:
	const std::unique_ptr<Ui::PathShiftGradient> _gradient;

};

struct PageHandler {
	QPointer<QWidget> owner;
	Window::SessionController *controller = nullptr;
	Fn<void(Page)> callback;
};

PageHandler Handler;
Page PendingPage = Page::None;

} // namespace

// Layout
bool Enabled(not_null<Window::SessionController*> controller) {
	return Md3::Enabled()
		&& Bool(u"settings_wide"_q)
		&& !LayerSize(controller->widget()->bodyWidget()->size()).isEmpty();
}

QSize LayerSize(QSize parent) {
	const auto skip = 2 * Px(24);
	const auto width = std::min({
		parent.width() - skip,
		(parent.height() - skip) * 16 / 9,
		Px(1120),
	});
	return (width < Px(880)) ? QSize() : QSize(width, width * 9 / 16);
}

int SideWidth() {
	return Px(224);
}

int ListWidth() {
	return Px(388);
}

bool HasPreview(::Settings::Type type) {
	return (type == ::Settings::ExdAppearanceId())
		|| (type == ::Settings::ExdGeneralId())
		|| (type == ::Settings::ExdNavigationId())
		|| (type == ::Settings::ExdIconsId())
		|| (type == ::Settings::ChatId())
		|| (type == ::Settings::FoldersId());
}

// Pages
Page TakePendingPage() {
	return base::take(PendingPage);
}

void OpenPage(not_null<Window::SessionController*> controller, Page page) {
	if (Handler.owner && Handler.controller == controller) {
		controller->hideLayer();
		Handler.callback(page);
		return;
	}
	PendingPage = page;
	controller->showSettings(::Settings::ExdId());
}

void SetPageHandler(
		not_null<QWidget*> owner,
		not_null<Window::SessionController*> controller,
		Fn<void(Page)> handler) {
	Handler = { owner.get(), controller.get(), std::move(handler) };
}

void FillPage(
		not_null<Ui::RpWidget*> root,
		not_null<Window::SessionController*> controller,
		Fn<void()> back) {
	Plugins::FillPluginsPage(root, controller, std::move(back));
}

// Intro
void ShowIntro(
		not_null<Window::SessionController*> controller,
		Fn<void()> done) {
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		const auto opened = box->lifetime().make_state<bool>(false);
		Ui::ConfirmBox(box, {
			.text = tr::lng_exd_settings_intro_text(),
			.confirmed = [=](Fn<void()> close) {
				*opened = true;
				close();
				crl::on_main(controller, [=] {
					controller->showSettings(::Settings::ExdAppearanceId());
				});
			},
			.cancelled = [=](Fn<void()> close) {
				Config::Instance().setBool(u"settings_wide"_q, false);
				close();
			},
			.confirmText = tr::lng_exd_settings_intro_open(),
			.cancelText = tr::lng_exd_settings_intro_revert(),
			.title = tr::lng_exd_settings_intro_title(),
			.strictCancel = true,
		});
		box->boxClosing() | rpl::on_next([=] {
			if (!*opened && done) {
				crl::on_main(controller, done);
			}
		}, box->lifetime());
	}));
}

bool ShowIntroIfNeeded(
		not_null<Window::SessionController*> controller,
		Fn<void()> done) {
	if (Bool(u"settings_wide_intro_shown"_q)
		|| !Md3::Enabled()
		|| !Bool(u"settings_wide"_q)) {
		return false;
	}
	Config::Instance().setBool(u"settings_wide_intro_shown"_q, true);
	ShowIntro(controller, std::move(done));
	return true;
}

// Help
void AddHelp(not_null<Ui::FlatLabel*> title, rpl::producer<QString> text) {
	const auto button = Ui::CreateChild<HelpButton>(
		title->parentWidget(),
		std::move(text));
	title->geometryValue() | rpl::on_next([=](QRect geometry) {
		button->move(
			geometry.x() + title->textMaxWidth() + Px(8),
			geometry.y() + (geometry.height() - button->height()) / 2);
		button->raise();
	}, button->lifetime());
	button->show();
}

void AddHelp(
		not_null<Ui::SettingsButton*> button,
		rpl::producer<QString> text) {
	const auto help = Ui::CreateChild<HelpButton>(
		button.get(),
		std::move(text));
	button->sizeValue() | rpl::on_next([=](QSize size) {
		const auto &st = button->st();
		help->move(
			std::min(
				st.padding.left() + button->fullTextWidth() + Px(8),
				size.width() - Px(80)),
			(size.height() - help->height()) / 2);
		help->raise();
	}, help->lifetime());
	help->show();
}

// Side
Side::Side(
	QWidget *parent,
	not_null<Window::SessionController*> controller,
	Fn<void(::Settings::Type)> show)
: RpWidget(parent) {
	const auto header = Ui::CreateChild<SideHeader>(
		this,
		controller->session().user());
	header->setClickedCallback([=] { show(::Settings::InformationId()); });
	const auto search = Ui::CreateChild<SideSearch>(this);
	const auto scroll = Ui::CreateChild<Ui::ScrollArea>(
		this,
		st::defaultScrollArea);
	const auto list = scroll->setOwnedWidget(
		object_ptr<Ui::VerticalLayout>(scroll));
	auto group = std::vector<SideRow*>();
	const auto finish = [&] {
		for (const auto row : group) {
			row->setGroup(row == group.front(), row == group.back());
		}
		group.clear();
	};
	const auto title = [&](rpl::producer<QString> text) {
		finish();
		list->add(
			object_ptr<Ui::FlatLabel>(
				list,
				std::move(text),
				st::defaultSubsectionTitle),
			style::margins(Px(12), Px(12), Px(8), Px(5)));
	};
	const auto row = [&](
			rpl::producer<QString> text,
			const style::icon &icon,
			::Settings::Type type) {
		const auto result = list->add(
			object_ptr<SideRow>(list, std::move(text), icon),
			style::margins(0, group.empty() ? 0 : Md3::RowGap(), 0, 0));
		group.push_back(result);
		result->setClickedCallback([=] {
			crl::on_main(this, [=] {
				if (type == ::Settings::ExdPluginsId()) {
					OpenPage(controller, Page::Plugins);
				} else if (type == ::Settings::ExdUpdatesId()) {
					ShowUpdateBox(controller);
				} else {
					show(type);
				}
			});
		});
		_current.value() | rpl::on_next([=](::Settings::Type current) {
			result->setCurrent(current == type);
			if (current == type) {
				crl::on_main(result, [=] {
					const auto from = scroll->scrollTop();
					const auto till = from + scroll->height();
					if (result->y() < from
						|| result->y() + result->height() + Px(12) > till) {
						scroll->scrollToY(result->y()
							- (scroll->height() - result->height()) / 2);
					}
				});
			}
		}, result->lifetime());
	};
	title(rpl::single(u"Telegram"_q));
	row(
		tr::lng_exd_settings_general(),
		st::menuIconSettings,
		::Settings::MainId());
	row(
		tr::lng_settings_section_notify(),
		st::menuIconNotifications,
		::Settings::NotificationsId());
	row(
		tr::lng_settings_section_privacy(),
		st::menuIconLock,
		::Settings::PrivacySecurityId());
	row(
		tr::lng_settings_section_chat_settings(),
		st::menuIconChatBubble,
		::Settings::ChatId());
	row(
		tr::lng_settings_section_filters(),
		st::menuIconShowInFolder,
		::Settings::FoldersId());
	row(
		tr::lng_settings_advanced(),
		st::menuIconManage,
		::Settings::AdvancedId());
	row(
		tr::lng_settings_section_devices(),
		st::menuIconUnmute,
		::Settings::CallsId());
	title(rpl::single(u"exDesktop"_q));
	row(
		tr::lng_exd_settings_general(),
		st::exdIconLogo,
		::Settings::ExdId());
	row(
		tr::lng_exd_appearance(),
		st::menuIconPalette,
		::Settings::ExdAppearanceId());
	row(
		tr::lng_exd_cat_messages(),
		st::exdIconChats,
		::Settings::ExdGeneralId());
	row(
		tr::lng_exd_cat_translate(),
		st::exdIconTranslate,
		::Settings::ExdChatsId());
	row(
		tr::lng_exd_cat_privacy(),
		st::menuIconLock,
		::Settings::ExdPrivacyId());
	row(
		tr::lng_exd_cat_network(),
		st::menuIconNetwork,
		::Settings::ExdNetworkId());
	row(
		tr::lng_exd_cat_plugins(),
		st::exdIconPlugins,
		::Settings::ExdPluginsId());
	row(
		tr::lng_exd_ai_chat(),
		st::exdMenuIconAi,
		::Settings::ExdAiChatId());
	row(
		tr::lng_exd_cat_updates(),
		st::menuIconRestore,
		::Settings::ExdUpdatesId());
	row(
		tr::lng_exd_cat_support(),
		st::menuIconLike,
		::Settings::ExdSupportId());
	finish();
	list->add(object_ptr<Ui::FixedHeightWidget>(list, Px(12)));

	// Results
	struct Found {
		std::vector<FoundRow*> rows;
		int selected = -1;
	};
	const auto state = lifetime().make_state<Found>();
	const auto results = Ui::CreateChild<Ui::ScrollArea>(
		this,
		st::defaultScrollArea);
	const auto found = results->setOwnedWidget(
		object_ptr<Ui::VerticalLayout>(results));
	results->hide();
	controller->session().faqSuggestions().request();
	search->query() | rpl::on_next([=](const QString &query) {
		state->rows.clear();
		state->selected = -1;
		found->clear();
		const auto searching = !query.isEmpty();
		if (searching) {
			const auto groups = ::Settings::ExdSearchAll(controller, query);
			for (const auto &group : groups) {
				found->add(
					object_ptr<Ui::FlatLabel>(
						found,
						group.title,
						st::defaultSubsectionTitle),
					style::margins(Px(12), Px(12), Px(8), Px(5)));
				const auto count = int(group.list.size());
				for (auto i = 0; i != count; ++i) {
					const auto &item = group.list[i];
					const auto added = found->add(
						object_ptr<FoundRow>(
							found,
							item.title,
							!i,
							i + 1 == count),
						style::margins(0, i ? Md3::RowGap() : 0, 0, 0));
					added->setClickedCallback([=] {
						crl::on_main(this, [=] {
							::Settings::OpenExdFound(controller, item, show);
						});
					});
					state->rows.push_back(added);
				}
			}
			if (groups.empty()) {
				found->add(
					object_ptr<Ui::FlatLabel>(
						found,
						tr::lng_search_tab_no_results(),
						st::settingsSearchNoResults),
					style::margins(Px(12), Px(24), Px(12), 0));
			}
			found->add(object_ptr<Ui::FixedHeightWidget>(found, Px(12)));
			found->resizeToWidth(width() - 2 * Px(10));
		}
		results->scrollToY(0);
		results->setVisible(searching);
		scroll->setVisible(!searching);
	}, lifetime());

	// Keys
	const auto field = search->field();
	field->customUpDown(true);
	const auto select = [=](int index) {
		const auto count = int(state->rows.size());
		if (!count) {
			return;
		}
		if (state->selected >= 0) {
			state->rows[state->selected]->setSynteticOver(false);
		}
		state->selected = std::clamp(index, 0, count - 1);
		const auto row = state->rows[state->selected];
		row->setSynteticOver(true);
		results->scrollToY(
			row->y() - Px(48),
			row->y() + row->height() + Px(12));
	};
	field->submits() | rpl::on_next([=] {
		if (!state->rows.empty()) {
			state->rows[std::max(state->selected, 0)]->clicked(
				Qt::NoModifier,
				Qt::LeftButton);
		}
	}, lifetime());
	base::install_event_filter(field, [=](not_null<QEvent*> e) {
		if (e->type() == QEvent::KeyPress) {
			const auto key = static_cast<QKeyEvent*>(e.get())->key();
			if (key == Qt::Key_Down || key == Qt::Key_Up) {
				select(state->selected + (key == Qt::Key_Down ? 1 : -1));
				return base::EventFilterResult::Cancel;
			} else if (key == Qt::Key_Escape && search->clear()) {
				return base::EventFilterResult::Cancel;
			}
		}
		return base::EventFilterResult::Continue;
	}, lifetime());

	sizeValue() | rpl::on_next([=](QSize size) {
		if (size.width() <= 0) {
			return;
		}
		const auto side = Px(10);
		const auto inner = size.width() - 2 * side;
		header->setGeometry(side, Px(12), inner, header->height());
		search->setGeometry(
			side,
			header->y() + header->height() + Md3::RowGap(),
			inner,
			search->height());
		const auto top = search->y() + search->height() + Px(4);
		scroll->setGeometry(
			side,
			top,
			size.width() - side,
			std::max(size.height() - top, 0));
		list->resizeToWidth(inner);
		results->setGeometry(scroll->geometry());
		found->resizeToWidth(inner);
	}, lifetime());
	RpWidget::show();
}

void Side::setCurrent(::Settings::Type type) {
	_current = (type == ::Settings::ExdIconsId()
		|| type == ::Settings::ExdNavigationId())
		? ::Settings::ExdAppearanceId()
		: type;
}

// Preview
struct Preview::Sample {
	std::unique_ptr<Ui::ChatStyle> style;
	std::shared_ptr<Ui::ChatTheme> theme;
	std::unique_ptr<SampleDelegate> delegate;
};

Preview::Preview(
	not_null<Ui::LayerWidget*> parent,
	not_null<Window::SessionController*> controller)
: RpWidget(parent)
, _layer(parent)
, _controller(controller)
, _timer([=] { capture(); })
, _soon([=] {
	capture();
	if (base::take(_again)) {
		_soon.callOnce(kRefreshAgain);
	}
}) {
	Config::Instance().changes() | rpl::on_next([=] {
		refresh();
	}, lifetime());
	style::PaletteChanged() | rpl::on_next([=] {
		_stale = true;
		update();
		crl::on_main(this, [=] {
			capture();
			refresh();
		});
	}, lifetime());
	shownValue() | rpl::on_next([=](bool shown) {
		if (shown) {
			qApp->installEventFilter(this);
			_timer.callEach(kRefreshPeriod);
			refresh();
		} else {
			qApp->removeEventFilter(this);
			_timer.cancel();
			_soon.cancel();
		}
	}, lifetime());
}

Preview::~Preview() {
	qApp->removeEventFilter(this);
}

void Preview::watch(not_null<QWidget*> content) {
	_content = content.get();
}

void Preview::refresh() {
	if (!isHidden()) {
		_again = true;
		_soon.callOnce(kRefreshDelay);
	}
}

void Preview::refreshNow() {
	capture();
	refresh();
}

void Preview::resizeEvent(QResizeEvent *e) {
	refresh();
}

bool Preview::eventFilter(QObject *object, QEvent *e) {
	const auto type = e->type();
	if (type != QEvent::Enter
		&& type != QEvent::MouseMove
		&& type != QEvent::MouseButtonRelease
		&& type != QEvent::KeyRelease) {
		return false;
	}
	if (!object->isWidgetType() || !_content) {
		return false;
	}
	const auto widget = static_cast<QWidget*>(object);
	if (widget != _content && !_content->isAncestorOf(widget)) {
		return false;
	}
	if (type == QEvent::MouseButtonRelease || type == QEvent::KeyRelease) {
		refresh();
		return false;
	}
	for (auto w = widget; w && w != _content; w = w->parentWidget()) {
		const auto id = w->property("exdId").toString();
		if (!id.isEmpty()) {
			highlight(id);
			return false;
		}
	}
	highlight(QString());
	return false;
}

void Preview::highlight(const QString &id) {
	const auto resolved = (RegionFor(id) != Region::None) ? id : QString();
	if (_id == resolved) {
		return;
	}
	const auto was = !_id.isEmpty();
	_id = resolved;
	const auto now = !_id.isEmpty();
	if (now) {
		const auto region = RegionFor(_id);
		const auto field = Px(34);
		const auto rail = _list.x();
		_spot = QRectF((region == Region::Folders && rail > 0)
			? QRect(Px(6), _list.y(), rail - Px(6), _list.height())
			: (region == Region::Messages)
			? _chat.marginsRemoved({ 0, field, 0, field })
			: (region == Region::Field)
			? QRect(
				_chat.x(),
				_chat.y() + _chat.height() - field,
				_chat.width(),
				field)
			: _list);
	}
	if (was != now) {
		_spotShown.start(
			[=] { update(); },
			was ? 1. : 0.,
			now ? 1. : 0.,
			st::universalDuration);
	}
	update();
}

void Preview::createSample() {
	if (_sample) {
		return;
	}
	_sample = std::make_unique<Sample>();
	_sample->style = std::make_unique<Ui::ChatStyle>(
		_controller->session().colorIndicesValue());
	_sample->theme = Window::Theme::DefaultChatThemeOn(lifetime());
	_sample->style->apply(_sample->theme.get());
	_sample->delegate = std::make_unique<SampleDelegate>(
		_sample->style.get(),
		[] {});
}

void Preview::paintSample(Painter &p, QRect chat, int bottom) {
	createSample();
	const auto history = _controller->session().data().history(
		PeerData::kServiceNotificationsId);
	const auto self = _controller->session().userPeerId();
	const auto now = base::unixtime::now();
	const auto make = [&](const QString &text, bool out, TimeId date) {
		return AdminLog::OwnedItem(
			_sample->delegate.get(),
			history->makeMessage({
				.id = history->nextNonHistoryEntryId(),
				.flags = (MessageFlag::FakeHistoryItem
					| MessageFlag::HasFromId
					| (out ? MessageFlag::Outgoing : MessageFlag())),
				.from = out ? self : history->peer->id,
				.date = date,
			}, TextWithEntities{ text }, MTP_messageMediaEmpty()));
	};
	auto items = std::vector<AdminLog::OwnedItem>();
	items.push_back(make(tr::lng_exd_settings_sample_1(tr::now), false, now - 180));
	items.push_back(make(tr::lng_exd_settings_sample_2(tr::now), true, now - 120));
	items.push_back(make(tr::lng_exd_settings_sample_3(tr::now), false, now - 60));

	p.save();
	p.setClipRect(chat, Qt::IntersectClip);
	p.translate(chat.topLeft());
	const auto size = chat.size() - QSize(Px(14), 0);
	Window::SectionWidget::PaintBackground(
		p,
		_sample->theme.get(),
		chat.size(),
		QRect(QPoint(), chat.size()));
	auto top = size.height() - bottom;
	auto heights = std::vector<int>();
	for (const auto &item : items) {
		item->initDimensions();
		heights.push_back(item->resizeGetHeight(size.width()));
		top -= heights.back();
	}
	for (auto i = 0; i != int(items.size()); ++i) {
		const auto local = QRect(0, 0, size.width(), heights[i]);
		auto context = _sample->theme->preparePaintContext(
			_sample->style.get(),
			local,
			local,
			local,
			true);
		context.outbg = items[i]->hasOutLayout();
		p.save();
		const auto inner = items[i]->innerGeometry();
		const auto shift = std::min(
			chat.width() - Px(12) - inner.x() - inner.width(),
			0);
		p.translate(shift, top);
		items[i]->draw(p, context);
		p.restore();
		top += heights[i];
	}
	p.restore();
}

void Preview::capture() {
	const auto border = Px(6);
	const auto area = size() - QSize(2 * border, 2 * border);
	if (_capturing || isHidden() || area.isEmpty()) {
		return;
	}
	_capturing = true;
	const auto guard = gsl::finally([&] { _capturing = false; });
	const auto full = Ui::CaptureWindowUnder(_layer);
	if (full.isNull()) {
		return;
	}
	const auto stack = _layer->parentWidget();
	const auto target = stack ? stack->parentWidget() : nullptr;
	const auto content = _controller->content();
	if (!target || !target->isAncestorOf(content)) {
		return;
	}
	const auto origin = content->mapTo(target, QPoint());
	auto list = QRect(origin, QSize(content->width() / 3, content->height()));
	for (const auto child : content->children()) {
		if (const auto dialogs = dynamic_cast<Dialogs::Widget*>(child)) {
			if (!dialogs->isHidden()) {
				list = QRect(origin + dialogs->pos(), dialogs->size());
			}
		}
	}
	const auto ratio = full.devicePixelRatio();
	const auto height = content->height();
	const auto left = list.x() + list.width();
	auto section = QRect();
	for (const auto child : content->children()) {
		const auto widget = qobject_cast<QWidget*>(child);
		if (!widget
			|| widget->isHidden()
			|| std::abs(origin.x() + widget->x() - left) > Px(2)
			|| widget->width() < Px(200)
			|| widget->height() <= std::max(section.height(), height / 2)) {
			continue;
		}
		section = QRect(origin + widget->pos(), widget->size());
	}
	const auto wanted = left + Px(320);
	const auto scale = std::clamp(
		std::min(
			area.height() / float64(height),
			area.width() / float64(wanted)),
		.36,
		1.);
	const auto shown = QSize(
		area.width(),
		std::min(area.height(), int(height * scale)));
	auto image = QImage(shown * ratio, QImage::Format_ARGB32_Premultiplied);
	image.setDevicePixelRatio(ratio);
	image.fill(st::windowBg->c);
	const auto visibleWidth = int(std::ceil(area.width() / scale));
	const auto visibleHeight = int(std::ceil(shown.height() / scale));
	{
		auto p = Painter(&image);
		p.setRenderHint(QPainter::SmoothPixmapTransform);
		const auto put = [&](QRect from, QPointF to) {
			const auto source = QRectF(
				QPointF(from.topLeft()) * ratio,
				QSizeF(from.size()) * ratio);
			p.drawImage(
				QRectF(to, QSizeF(from.size()) * scale),
				full,
				source);
		};
		put(QRect(0, origin.y(), left, visibleHeight), QPointF());
		const auto chatWidth = std::min(
			visibleWidth - left,
			target->width() - left);
		const auto bar = std::min(st::topBarHeight, visibleHeight);
		put(
			QRect(
				left,
				origin.y() + height - visibleHeight,
				chatWidth,
				visibleHeight),
			QPointF(left * scale, 0));
		if (visibleHeight < height) {
			put(
				QRect(left, origin.y(), chatWidth, bar),
				QPointF(left * scale, 0));
		}
		if (!_controller->activeChatCurrent()) {
			p.save();
			p.scale(scale, scale);
			paintSample(
				p,
				QRect(left, 0, chatWidth, visibleHeight),
				Px(24));
			p.restore();
		} else if (section.width() > chatWidth) {
			const auto field = Px(50);
			p.save();
			p.scale(scale, scale);
			paintSample(
				p,
				QRect(left, 0, chatWidth, visibleHeight),
				field + Px(10));
			p.restore();
			const auto strip = [&](int from, int to, int stripHeight) {
				const auto half = chatWidth / 2;
				const auto floating = style::Md3Floating();
				const auto inset = floating ? Px(5) : 0;
				const auto skip = floating ? Px(3) : 0;
				const auto radius = floating ? (Px(14) * scale) : 0.;
				auto path = QPainterPath();
				path.addRoundedRect(
					QRectF(
						(left + inset) * scale,
						(to + skip) * scale,
						(chatWidth - 2 * inset) * scale,
						(stripHeight - 2 * skip) * scale),
					radius,
					radius);
				p.save();
				p.setClipPath(path);
				put(
					QRect(left, from, half, stripHeight),
					QPointF(left * scale, to * scale));
				put(
					QRect(
						section.x() + section.width() - (chatWidth - half),
						from,
						chatWidth - half,
						stripHeight),
					QPointF((left + half) * scale, to * scale));
				p.restore();
			};
			strip(origin.y(), 0, bar);
			strip(
				origin.y() + height - field,
				visibleHeight - field,
				field);
		}
	}
	_list = QRect(
		border + int(list.x() * scale),
		border,
		int(list.width() * scale),
		shown.height());
	_chat = QRect(
		border + int(left * scale),
		border,
		area.width() - int(left * scale),
		shown.height());
	_image = std::move(image);
	_stale = false;
	update();
}

void Preview::paintEvent(QPaintEvent *e) {
	if (_image.isNull()) {
		return;
	}
	auto p = QPainter(this);
	auto hq = PainterHighQualityEnabler(p);
	const auto border = Px(6);
	const auto area = QRect(
		QPoint(border, border),
		_image.size() / _image.devicePixelRatio());
	p.setPen(Qt::NoPen);
	p.setBrush(Mix(st::windowBg->c, QColor(0, 0, 0), .32));
	p.drawRoundedRect(
		area.marginsAdded({ border, border, border, border }),
		Px(18),
		Px(18));
	if (_stale) {
		return;
	}
	auto path = QPainterPath();
	path.addRoundedRect(area, Px(13), Px(13));
	p.setClipPath(path);
	p.drawImage(border, border, _image);
	const auto shown = _spotShown.value(_id.isEmpty() ? 0. : 1.);
	if (shown > 0.) {
		auto dim = QPainterPath();
		dim.addRect(area);
		auto spot = QPainterPath();
		spot.addRoundedRect(_spot, Px(12), Px(12));
		auto shade = Mix(st::windowBg->c, QColor(0, 0, 0), .4);
		shade.setAlphaF(.66 * shown);
		p.fillPath(dim.subtracted(spot), shade);
	}
}

// Cover
Cover::Cover(QWidget *parent, QPixmap image)
: RpWidget(parent)
, _image(std::move(image)) {
	setAttribute(Qt::WA_TransparentForMouseEvents);
	setGeometry(parentWidget()->rect());
	show();
	raise();
}

void Cover::fade() {
	raise();
	_shown.start([=] {
		update();
		if (!_shown.animating()) {
			hide();
			deleteLater();
		}
	}, 1., 0., kCoverDuration);
}

void Cover::paintEvent(QPaintEvent *e) {
	auto p = QPainter(this);
	p.setOpacity(_shown.value(_shown.animating() ? 0. : 1.));
	p.drawPixmap(0, 0, _image);
}

} // namespace Exd::WideSettings
