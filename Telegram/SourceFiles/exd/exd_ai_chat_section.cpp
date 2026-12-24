#include "exd/exd_ai_chat_section.h"
#include "exd/exd_loading_skeleton.h"

#include "exd/exd_ai_chat.h"
#include "exd/exd_ai_topics.h"
#include "dialogs/ui/dialogs_layout.h"
#include "exd/exd_config.h"
#include "exd/exd_grouped_row.h"
#include "exd/exd_menu_check.h"
#include "exd/exd_plugins_ui.h"
#include <QtCore/QLocale>
#include "base/unixtime.h"
#include "lang/lang_keys.h"
#include "settings/sections/settings_exd.h"
#include "ui/chat/chat_style.h"
#include "ui/chat/chat_theme.h"
#include "ui/boxes/confirm_box.h"
#include "ui/empty_userpic.h"
#include "ui/layers/generic_box.h"
#include "ui/painter.h"
#include "ui/style/style_core.h"
#include "ui/toast/toast.h"
#include "ui/text/text_entity.h"
#include "ui/text/text_options.h"
#include "ui/ui_utility.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/fields/input_field.h"
#include "ui/widgets/popup_menu.h"
#include "ui/widgets/scroll_area.h"
#include "ui/widgets/shadow.h"
#include "ui/wrap/padding_wrap.h"
#include "ui/wrap/vertical_layout.h"
#include "window/section_memento.h"
#include "window/section_widget.h"
#include "window/window_adaptive.h"
#include "window/window_session_controller.h"
#include "styles/style_chat.h"
#include "styles/style_chat_helpers.h"
#include "styles/style_dialogs.h"
#include "styles/style_info.h"
#include "styles/style_layers.h"
#include "styles/style_menu_icons.h"
#include "styles/style_settings.h"
#include "styles/style_window.h"

#include <QtGui/QClipboard>
#include <QtGui/QGuiApplication>

namespace Exd {
namespace {

[[nodiscard]] QColor Mix(QColor a, QColor b, float64 k) {
	return QColor(
		anim::interpolate(a.red(), b.red(), k),
		anim::interpolate(a.green(), b.green(), k),
		anim::interpolate(a.blue(), b.blue(), k));
}

[[nodiscard]] QColor CardColor() {
	return Mix(st::windowBg->c, st::windowFg->c, 0.055);
}

[[nodiscard]] QColor TonalColor(float64 amount = 0.22) {
	return Mix(st::windowBg->c, st::windowBgActive->c, amount);
}

// Bubble

class Bubble final : public Ui::RpWidget {
public:
	Bubble(
		QWidget *parent,
		Exd::AiChatMessage message,
		bool typing);

protected:
	int resizeGetHeight(int newWidth) override;
	void paintEvent(QPaintEvent *e) override;
	void mousePressEvent(QMouseEvent *e) override;

private:
	[[nodiscard]] QRect bubbleRect() const;
	[[nodiscard]] QRect copyRect() const;
	[[nodiscard]] QMargins bubblePadding() const;
	[[nodiscard]] QMargins bubbleMargin(int width) const;
	[[nodiscard]] bool hasCopy() const;
	[[nodiscard]] int copyExtra() const;
	void mouseMoveEvent(QMouseEvent *e) override;
	void leaveEventHook(QEvent *e) override;

	const Exd::AiChatMessage _message;
	bool _copyOver = false;
	const bool _typing = false;
	Ui::Text::String _text;
	Ui::Text::String _author;
	QString _time;
	int _textWidth = 0;
	int _textHeight = 0;
	int _lastLineWidth = 0;
	int _timeExtra = 0;
	base::unique_qptr<Ui::PopupMenu> _menu;

};

Bubble::Bubble(
	QWidget *parent,
	Exd::AiChatMessage message,
	bool typing)
: RpWidget(parent)
, _message(std::move(message))
, _typing(typing) {
	setMouseTracking(true);
	auto text = TextUtilities::ParseEntities(
		_message.text,
		TextParseLinks | TextParseMarkdown);
	_text.setMarkedText(
		st::messageTextStyle,
		text,
		Ui::ItemTextDefaultOptions());
	if (_message.error) {
		_author.setText(
			st::semiboldTextStyle,
			tr::lng_exd_ai_error(tr::now));
	}
	if (_message.date && !_typing && !style::Md3Enabled()) {
		_time = QLocale().toString(
			base::unixtime::parse(_message.date).time(),
			QLocale::ShortFormat);
	}
}

QRect Bubble::bubbleRect() const {
	const auto padding = bubblePadding();
	const auto author = _author.isEmpty() ? 0 : st::msgNameFont->height;
	const auto timeWidth = _time.isEmpty()
		? 0
		: (st::msgDateFont->width(_time) + style::ConvertScale(10));
	const auto last = _lastLineWidth;
	const auto inner = _timeExtra
		? std::max(_textWidth, timeWidth)
		: std::max(_textWidth, last + timeWidth);
	const auto copyWidth = hasCopy() ? copyRect().width() : 0;
	const auto w = std::max({ inner, _author.maxWidth(), copyWidth })
		+ padding.left()
		+ padding.right();
	const auto h = _textHeight
		+ _timeExtra
		+ author
		+ copyExtra()
		+ padding.top()
		+ padding.bottom();
	const auto margin = bubbleMargin(width());
	const auto left = _message.user
		? (width() - margin.right() - w)
		: margin.left();
	return QRect(left, margin.top() / 2, w, h);
}

QMargins Bubble::bubblePadding() const {
	if (!style::Md3Enabled()) {
		return st::msgPadding;
	}
	return _message.user
		? st::exdAiUserPadding
		: st::exdAiAnswerPadding;
}

QMargins Bubble::bubbleMargin(int width) const {
	if (!style::Md3Enabled()) {
		return st::msgMargin;
	}
	const auto side = std::max(
		st::exdAiColumnMinSide,
		(width - st::exdAiColumnMax) / 2);
	return QMargins(side, st::exdAiBubbleSkip, side, 0);
}

bool Bubble::hasCopy() const {
	return style::Md3Enabled()
		&& !_message.user
		&& !_typing
		&& !_message.error
		&& !_message.text.isEmpty();
}

int Bubble::copyExtra() const {
	return hasCopy()
		? (st::exdAiCopyHeight + st::exdAiCopySkip)
		: 0;
}

QRect Bubble::copyRect() const {
	const auto &font = st::normalFont;
	const auto &icon = st::menuIconCopy;
	const auto padding = st::exdAiCopyPadding;
	const auto copyWidth = padding
		+ icon.width()
		+ st::exdAiCopyIconSkip
		+ font->width(tr::lng_context_copy_text(tr::now))
		+ padding;
	const auto author = _author.isEmpty() ? 0 : st::msgNameFont->height;
	const auto msg = bubblePadding();
	const auto margin = bubbleMargin(width());
	return QRect(
		margin.left() + msg.left(),
		margin.top() / 2
			+ msg.top()
			+ author
			+ _textHeight
			+ _timeExtra
			+ st::exdAiCopySkip,
		copyWidth,
		st::exdAiCopyHeight);
}

void Bubble::mouseMoveEvent(QMouseEvent *e) {
	const auto over = hasCopy() && copyRect().contains(e->pos());
	if (_copyOver != over) {
		_copyOver = over;
		setCursor(over ? style::cur_pointer : style::cur_default);
		update();
	}
}

void Bubble::leaveEventHook(QEvent *e) {
	if (_copyOver) {
		_copyOver = false;
		setCursor(style::cur_default);
		update();
	}
}

int Bubble::resizeGetHeight(int newWidth) {
	const auto padding = bubblePadding();
	const auto margin = bubbleMargin(newWidth);
	const auto column = newWidth - margin.left() - margin.right();
	const auto available = style::Md3Enabled()
		? (int(column * (_message.user ? 0.7 : 0.8))
			- padding.left()
			- padding.right())
		: (std::min(
			int(newWidth * 0.78),
			st::msgMaxWidth) - padding.left() - padding.right()
			- margin.left());
	const auto timeWidth = _time.isEmpty()
		? 0
		: (st::msgDateFont->width(_time) + style::ConvertScale(10));
	_textWidth = std::max(std::min(_text.maxWidth(), available), 1);
	const auto dimensions = _text.countDimensions(
		Ui::Text::SimpleGeometry(_textWidth, 0, 0, false),
		{ .lineWidths = true });
	_textHeight = dimensions.height;
	const auto last = dimensions.lineWidths.empty()
		? 0
		: dimensions.lineWidths.back();
	_lastLineWidth = last;
	_timeExtra = (timeWidth && (last + timeWidth > available))
		? st::msgDateFont->height
		: 0;
	const auto author = _author.isEmpty() ? 0 : st::msgNameFont->height;
	return _textHeight
		+ _timeExtra
		+ author
		+ copyExtra()
		+ padding.top()
		+ padding.bottom()
		+ margin.top();
}

void Bubble::paintEvent(QPaintEvent *e) {
	auto p = Painter(this);
	auto hq = PainterHighQualityEnabler(p);
	const auto rect = bubbleRect();
	const auto out = _message.user;
	const auto md3 = style::Md3Enabled();
	p.setPen(Qt::NoPen);
	if (md3) {
		p.setBrush(out ? TonalColor() : CardColor());
		p.drawRoundedRect(rect, st::exdAiBubbleRadius, st::exdAiBubbleRadius);
	} else {
		p.setBrush(out ? st::msgOutBg : st::msgInBg);
		p.drawRoundedRect(rect, st::bubbleRadiusLarge, st::bubbleRadiusLarge);
	}
	const auto padding = bubblePadding();
	auto top = rect.y() + padding.top();
	if (!_author.isEmpty()) {
		p.setPen(st::attentionButtonFg);
		_author.draw(p, {
			.position = QPoint(rect.x() + padding.left(), top),
			.availableWidth = rect.width() - padding.left() - padding.right(),
		});
		top += st::msgNameFont->height;
	}
	if (md3) {
		p.setPen(_typing ? st::windowSubTextFg : st::windowFg);
	} else {
		p.setPen(_typing
			? (out ? st::msgOutDateFg : st::msgInDateFg)
			: (out ? st::historyTextOutFg : st::historyTextInFg));
	}
	_text.draw(p, {
		.position = QPoint(rect.x() + padding.left(), top),
		.availableWidth = _textWidth,
		.palette = (out && !md3) ? &st::outTextPalette : &st::inTextPalette,
	});
	if (hasCopy()) {
		const auto copy = copyRect();
		p.setPen(Qt::NoPen);
		p.setBrush(TonalColor(_copyOver ? 0.3 : 0.22));
		p.drawRoundedRect(copy, copy.height() / 2., copy.height() / 2.);
		const auto &icon = st::menuIconCopy;
		icon.paint(
			p,
			copy.x() + st::exdAiCopyPadding,
			copy.y() + (copy.height() - icon.height()) / 2,
			width(),
			st::windowFg->c);
		p.setPen(st::windowFg);
		p.setFont(st::normalFont);
		p.drawText(
			copy.x() + st::exdAiCopyPadding + icon.width() + st::exdAiCopyIconSkip,
			copy.y() + (copy.height() - st::normalFont->height) / 2
				+ st::normalFont->ascent,
			tr::lng_context_copy_text(tr::now));
	}
	if (!_time.isEmpty()) {
		p.setFont(st::msgDateFont);
		if (md3) {
			p.setPen(st::windowSubTextFg);
		} else {
			p.setPen(out ? st::msgOutDateFg : st::msgInDateFg);
		}
		const auto timeWidth = st::msgDateFont->width(_time);
		p.drawText(
			rect.x() + rect.width() - padding.right() - timeWidth,
			rect.y() + rect.height() - padding.bottom()
				+ st::msgDateFont->ascent
				- st::msgDateFont->height
				+ style::ConvertScale(2),
			_time);
	}
}

void Bubble::mousePressEvent(QMouseEvent *e) {
	if (e->button() == Qt::LeftButton
		&& hasCopy()
		&& copyRect().contains(e->pos())) {
		QGuiApplication::clipboard()->setText(_message.text);
		Ui::Toast::Show(window(), tr::lng_text_copied(tr::now));
		return;
	}
	if (e->button() != Qt::RightButton || _typing) {
		return;
	}
	_menu = base::make_unique_q<Ui::PopupMenu>(
		this,
		st::popupMenuWithIcons);
	const auto text = _message.text;
	_menu->addAction(tr::lng_context_copy_text(tr::now), [=] {
		QGuiApplication::clipboard()->setText(text);
	}, &st::menuIconCopy);
	_menu->popup(e->globalPos());
}

// Widget

class AiChatMemento;

// Card
class TopicCard : public Ui::AbstractButton {
public:
	TopicCard(QWidget *parent, bool active, bool first, bool last)
	: AbstractButton(parent)
	, _isActive(active)
	, _first(first)
	, _last(last) {
	}

protected:
	void onStateChanged(State was, StateChangeSource source) override {
		const auto over = isOver();
		if (_overShown != over) {
			_overShown = over;
			_hover.start(
				[=] { update(); },
				over ? 0. : 1.,
				over ? 1. : 0.,
				st::universalDuration);
		}
	}
	void paintCard(QPainter &p) {
		const auto hover = _hover.value(_overShown ? 1. : 0.);
		if (Dialogs::Ui::ExdGroupedList()) {
			Dialogs::Ui::PaintExdGroupBackground(p, rect(), {
				.st = &st::defaultDialogRow,
				.currentBg = st::dialogsBg,
				.width = width(),
				.active = _isActive,
				.exdHover = hover,
				.exdGrouped = true,
				.exdGroupFirst = _first,
				.exdGroupLast = _last,
			});
			return;
		}
		p.fillRect(rect(), _isActive
			? st::dialogsBgActive->c
			: anim::color(st::dialogsBg, st::dialogsBgOver, hover));
	}

	const bool _isActive = false;

private:
	const bool _first = false;
	const bool _last = false;
	bool _overShown = false;
	Ui::Animations::Simple _hover;

};

class NewTopicRow final : public TopicCard {
public:
	explicit NewTopicRow(QWidget *parent)
	: TopicCard(parent, false, true, false) {
		setAccessibleName(tr::lng_exd_ai_topic_new(tr::now));
		resize(width(), st::dialogsImportantBarHeight);
	}

protected:
	void paintEvent(QPaintEvent *e) override {
		auto p = QPainter(this);
		auto hq = PainterHighQualityEnabler(p);
		paintCard(p);
		const auto size = st::exdCollapsedIconSize;
		const auto circle = QRect(
			st::exdDialogsGroupInset + st::exdCollapsedIconLeft,
			(height() - size) / 2,
			size,
			size);
		p.setPen(Qt::NoPen);
		p.setBrush(Dialogs::Ui::ExdTonalBg());
		p.drawEllipse(circle);
		auto pen = QPen(
			st::windowActiveTextFg->c,
			style::ConvertScaleExact(1.8));
		pen.setCapStyle(Qt::RoundCap);
		p.setPen(pen);
		const auto center = QRectF(circle).center();
		const auto half = style::ConvertScaleExact(6.);
		p.drawLine(
			center - QPointF(half, 0),
			center + QPointF(half, 0));
		p.drawLine(
			center - QPointF(0, half),
			center + QPointF(0, half));
		const auto &font = st::normalFont;
		p.setFont(font);
		p.setPen(st::dialogsNameFg);
		p.drawText(
			circle.x() + size + st::exdCollapsedIconSkip,
			(height() - font->height) / 2 + font->ascent,
			tr::lng_exd_ai_topic_new(tr::now));
	}

};

// Topic
class TopicRow final : public TopicCard {
public:
	TopicRow(
		QWidget *parent,
		not_null<Window::SessionController*> controller,
		AiTopic topic,
		bool selected,
		bool last,
		Fn<void()> menu)
	: TopicCard(parent, selected, false, last)
	, _topic(std::move(topic))
	, _title(AiTopicTitle(_topic))
	, _menu(std::move(menu)) {
		const auto waiting = !_topic.port && AiChatWaiting(_topic.id);
		_active = waiting;
		_preview = waiting
			? tr::lng_exd_ai_typing(tr::now)
			: !_topic.preview.isEmpty()
			? _topic.preview
			: _topic.port
			? tr::lng_exd_ai_topic_port(tr::now)
			: tr::lng_exd_ai_topic_empty(tr::now);
		if (_topic.date) {
			const auto when = base::unixtime::parse(_topic.date);
			_date = (when.date() == QDate::currentDate())
				? QLocale().toString(when.time(), QLocale::ShortFormat)
				: when.date().toString(u"dd.MM.yy"_q);
		}
		setAccessibleName(_title);
		const auto &row = st::defaultDialogRow;
		resize(width(), st::dialogsRowHeight);
		if (_topic.port && !_topic.icon.isEmpty()) {
			const auto size = row.photoSize;
			const auto icon = Ui::CreateChild<Ui::AbstractButton>(this);
			icon->setAttribute(Qt::WA_TransparentForMouseEvents);
			Exd::Plugins::SetupTopicIcon(
				icon,
				controller,
				_topic.icon,
				size);
			icon->move(row.padding.left(), row.padding.top());
			icon->show();
		}
	}

protected:
	void contextMenuEvent(QContextMenuEvent *e) override {
		_menu();
	}
	void paintEvent(QPaintEvent *e) override {
		auto p = QPainter(this);
		auto hq = PainterHighQualityEnabler(p);
		paintCard(p);
		const auto &row = st::defaultDialogRow;
		const auto circle = QRect(
			row.padding.left(),
			row.padding.top(),
			row.photoSize,
			row.photoSize);
		if (_topic.general) {
			p.setPen(Qt::NoPen);
			p.setBrush(_isActive
				? anim::with_alpha(st::dialogsNameFgActive->c, .18)
				: Dialogs::Ui::ExdTonalBg());
			p.drawEllipse(circle);
			st::menuIconChats.paintInCenter(
				p,
				circle,
				_isActive
					? st::dialogsNameFgActive->c
					: st::windowActiveTextFg->c);
		} else if (_topic.port && _topic.icon.isEmpty()) {
			p.setPen(Qt::NoPen);
			p.setBrush(_isActive
				? anim::with_alpha(st::dialogsNameFgActive->c, .18)
				: Dialogs::Ui::ExdTonalBg());
			p.drawEllipse(circle);
			st::menuIconExdPuzzle.paintInCenter(
				p,
				circle,
				_isActive
					? st::dialogsNameFgActive->c
					: st::windowActiveTextFg->c);
		} else if (!_topic.port) {
			const auto colors = Ui::EmptyUserpic::UserpicColor(
				uint8(qHash(_topic.id) % 7));
			auto gradient = QLinearGradient(
				circle.topLeft(),
				circle.bottomLeft());
			gradient.setColorAt(0., colors.color1->c);
			gradient.setColorAt(1., colors.color2->c);
			p.setPen(Qt::NoPen);
			p.setBrush(gradient);
			p.drawEllipse(circle);
			p.setPen(st::historyPeerUserpicFg);
			p.setFont(st::exdAiTitleFont);
			p.drawText(circle, Qt::AlignCenter, _title.left(1).toUpper());
		}
		auto right = width() - row.padding.right();
		const auto &font = st::dialogsTextFont;
		const auto &date = st::dialogsDateFont;
		const auto &bold = st::semiboldFont;
		if (!_date.isEmpty()) {
			right -= date->width(_date);
			p.setPen(_isActive
				? st::dialogsDateFgActive
				: st::dialogsDateFg);
			p.setFont(date);
			p.drawText(
				right,
				row.nameTop + bold->ascent,
				_date);
			right -= st::dialogsDateSkip;
		}
		p.setPen(_isActive ? st::dialogsNameFgActive : st::dialogsNameFg);
		p.setFont(bold);
		p.drawText(
			row.nameLeft,
			row.nameTop + bold->ascent,
			bold->elided(_title, std::max(right - row.nameLeft, 0)));
		auto end = width() - row.padding.right();
		if (_topic.pinned) {
			const auto &icon = _isActive
				? st::dialogsPinnedIcon.active
				: st::dialogsPinnedIcon.icon;
			end -= icon.width();
			icon.paint(
				p,
				end,
				row.textTop + (font->height - icon.height()) / 2,
				width());
			end -= st::dialogsDateSkip;
		}
		p.setPen(_isActive
			? st::dialogsTextFgActive
			: _active
			? st::windowActiveTextFg
			: st::dialogsTextFg);
		p.setFont(font);
		p.drawText(
			row.textLeft,
			row.textTop + font->ascent,
			font->elided(_preview, std::max(end - row.textLeft, 0)));
	}

private:
	const AiTopic _topic;
	const QString _title;
	QString _preview;
	QString _date;
	bool _active = false;
	Fn<void()> _menu;

};

[[nodiscard]] QString &LastTopic() {
	static auto &result = *new QString(AiGeneralTopic());
	return result;
}

[[nodiscard]] QString RoleName(int role) {
	switch (role) {
	case 1: return tr::lng_exd_ai_role_translator(tr::now);
	case 2: return tr::lng_exd_ai_role_editor(tr::now);
	case 3: return tr::lng_exd_ai_role_summary(tr::now);
	}
	return tr::lng_exd_ai_role_assistant(tr::now);
}

void PaintBarPlaque(
		QPainter &p,
		not_null<Ui::RpWidget*> bar,
		bool joinLeft,
		bool joinRight) {
	const auto radius = float64(st::exdTopBarPlaqueRadius);
	auto plaque = QRectF(bar->rect().marginsRemoved(
		st::exdTopBarPlaqueMargins));
	if (joinLeft) {
		plaque.setLeft(-2 * radius);
	}
	if (joinRight) {
		plaque.setRight(bar->width() + 2 * radius);
	}
	if (style::Md3Floating()) {
		Ui::PaintMd3StackPlaque(p, bar, plaque, radius, st::topBarBg->c);
	} else {
		auto path = QPainterPath();
		path.addRoundedRect(plaque, radius, radius);
		p.fillPath(path, st::topBarBg);
	}
}

class AiChatWidget final : public Window::SectionWidget {
public:
	AiChatWidget(
		QWidget *parent,
		not_null<Window::SessionController*> controller,
		const QString &topic);

	void selectTopic(const QString &topic, bool open);

	bool hasTopBarShadow() const override {
		return true;
	}
	bool floatPlayerHandleWheelEvent(QEvent *e) override {
		return false;
	}
	QRect floatPlayerAvailableRect() override {
		return mapToGlobal(_scroll->geometry());
	}
	QPixmap grabForShowAnimation(
		const Window::SectionSlideParams &params) override;
	bool showInternal(
		not_null<Window::SectionMemento*> memento,
		const Window::SectionShow &params) override;
	std::shared_ptr<Window::SectionMemento> createMemento() override;

	void setInternalState(const QRect &geometry) {
		setGeometry(geometry);
		Ui::SendPendingMoveResizeEvents(this);
	}

protected:
	void resizeEvent(QResizeEvent *e) override;
	void paintEvent(QPaintEvent *e) override;
	void showFinishedHook() override {
		alignBottom();
		scrollToBottom();
		focusField();
	}
	void doSetInnerFocus() override {
		focusField();
	}

private:
	void setupSide();
	void refreshSide();
	void setupTopBar();
	void setupComposer();
	void showMenu();
	void showTopicMenu(const QString &topic);
	void removeTopic(const QString &topic);
	void renameTopic(const QString &topic);
	void refreshPort();
	void focusField();
	void alignBottom();
	void refreshWelcome();
	void refreshChips();
	void showRoles();
	void showModels();
	void openSettings();
	[[nodiscard]] bool single() const;
	void refresh();
	void send();
	void updateControlsGeometry();
	void scrollToBottom();

	std::shared_ptr<Ui::ChatTheme> _theme;
	object_ptr<Ui::RpWidget> _side;
	object_ptr<Ui::RpWidget> _chat;
	object_ptr<Ui::RpWidget> _topBar;
	object_ptr<Ui::PlainShadow> _topBarShadow;
	object_ptr<Ui::ScrollArea> _scroll;
	QPointer<Ui::VerticalLayout> _list;
	object_ptr<Ui::RpWidget> _composer;
	object_ptr<Ui::PlainShadow> _composerShadow;
	Ui::InputField *_field = nullptr;
	Ui::RoundButton *_send = nullptr;
	Ui::RoundButton *_role = nullptr;
	Ui::RoundButton *_model = nullptr;
	rpl::variable<QString> _roleText;
	rpl::variable<QString> _modelText;
	object_ptr<Ui::RpWidget> _welcome = { nullptr };
	Ui::IconButton *_menuToggle = nullptr;
	Ui::IconButton *_exdBack = nullptr;
	Ui::IconButton *_sideBack = nullptr;
	Ui::IconButton *_sideSettings = nullptr;
	Ui::ScrollArea *_sideScroll = nullptr;
	QPointer<Ui::VerticalLayout> _sideList;
	object_ptr<Ui::RpWidget> _port = { nullptr };
	QString _topic;
	QString _portStatus;
	bool _listShown = false;
	bool _sideQueued = false;
	std::optional<bool> _wasSingle;
	QPointer<Ui::RpWidget> _exdTopSpacer;
	QPointer<Ui::RpWidget> _exdBottomSpacer;
	int _exdTopSkip = 0;
	int _exdBottomSkip = 0;
	base::unique_qptr<Ui::PopupMenu> _menu;
	Ui::Text::String _title;
	Ui::Text::String _beta;

};

class AiChatMemento final : public Window::SectionMemento {
public:
	explicit AiChatMemento(const QString &topic = QString())
	: _topic(topic) {
	}

	[[nodiscard]] QString topic() const {
		return _topic;
	}

	object_ptr<Window::SectionWidget> createWidget(
			QWidget *parent,
			not_null<Window::SessionController*> controller,
			Window::Column column,
			const QRect &geometry) override {
		if (column == Window::Column::Third) {
			return nullptr;
		}
		auto result = object_ptr<AiChatWidget>(parent, controller, _topic);
		result->setInternalState(geometry);
		return result;
	}

private:
	const QString _topic;

};

AiChatWidget::AiChatWidget(
	QWidget *parent,
	not_null<Window::SessionController*> controller,
	const QString &topic)
: Window::SectionWidget(parent, controller)
, _theme(controller->defaultChatTheme())
, _side(this)
, _chat(this)
, _topBar(_chat.data())
, _topBarShadow(_chat.data())
, _scroll(_chat.data(), st::defaultSolidScroll)
, _composer(_chat.data())
, _composerShadow(_chat.data()) {
	controller->setChatStyleTheme(_theme);
	crl::on_main(this, [=] {
		controller->closeThirdSection();
	});
	_topic = !topic.isEmpty() ? topic : LastTopic();
	if (!AiTopicFind(_topic)) {
		_topic = AiGeneralTopic();
	}
	LastTopic() = _topic;
	_listShown = topic.isEmpty();
	_list = _scroll->setOwnedWidget(object_ptr<Ui::VerticalLayout>(this));
	setupSide();
	setupTopBar();
	setupComposer();
	refreshPort();
	refresh();
	refreshSide();
	Exd::AiChatUpdates(
	) | rpl::on_next([=](const QString &changed) {
		if (changed == _topic) {
			refresh();
			_topBar->update();
		}
	}, lifetime());
	Config::Instance().changes() | rpl::filter([](const QString &key) {
		return key.startsWith(u"ai_chat_"_q);
	}) | rpl::on_next([=] {
		refreshChips();
		_topBar->update();
	}, lifetime());
	AiTopicsUpdates() | rpl::on_next([=] {
		if (_sideQueued) {
			return;
		}
		_sideQueued = true;
		crl::on_main(this, [=] {
			_sideQueued = false;
			if (!AiTopicFind(_topic)) {
				selectTopic(AiGeneralTopic(), false);
				_listShown = true;
				updateControlsGeometry();
			}
			refreshSide();
			_topBar->update();
		});
	}, lifetime());
}

bool AiChatWidget::single() const {
	return width() < style::ConvertScale(720);
}

void AiChatWidget::focusField() {
	if (_port) {
		_port->setFocus();
	} else {
		_field->setFocusFast();
	}
}

void AiChatWidget::selectTopic(const QString &topic, bool open) {
	if (open) {
		_listShown = false;
	}
	if (_topic != topic) {
		_topic = LastTopic() = topic;
		_field->clear();
		refreshPort();
		refresh();
		scrollToBottom();
	}
	refreshSide();
	updateControlsGeometry();
	_topBar->update();
	if (open) {
		focusField();
	}
}

void AiChatWidget::refreshPort() {
	_port.destroy();
	_portStatus = QString();
	const auto topic = AiTopicFind(_topic);
	if (topic && topic->port) {
		_port = Exd::Plugins::CreatePortView(
			_chat.data(),
			controller(),
			_topic,
			crl::guard(this, [=](QString status) {
				_portStatus = status;
				_topBar->update();
			}));
		if (_port) {
			_port->show();
		}
	}
	const auto chat = !topic || !topic->port;
	if (!chat) {
		_welcome.destroy();
	}
	_scroll->setVisible(chat);
	_composer->setVisible(chat);
	_composerShadow->setVisible(chat && !style::Md3Enabled());
}

// Side
void AiChatWidget::setupSide() {
	const auto bar = Ui::CreateChild<Ui::RpWidget>(_side.data());
	bar->show();
	_sideBack = Ui::CreateChild<Ui::IconButton>(bar, st::historyTopBarBack);
	_sideBack->setAccessibleName(tr::lng_go_back(tr::now));
	_sideBack->setClickedCallback([=] {
		controller()->showBackFromStack();
	});
	controller()->adaptive().value() | rpl::on_next([=] {
		_sideBack->setVisible(controller()->adaptive().isOneColumn());
		bar->update();
	}, bar->lifetime());
	_sideSettings = Ui::CreateChild<Ui::IconButton>(bar, st::exdFeedSettings);
	_sideSettings->setAccessibleName(tr::lng_menu_settings(tr::now));
	_sideSettings->setClickedCallback([=] {
		openSettings();
	});
	_sideSettings->show();
	_sideScroll = Ui::CreateChild<Ui::ScrollArea>(
		_side.data(),
		st::defaultSolidScroll);
	_sideScroll->show();
	_sideList = _sideScroll->setOwnedWidget(
		object_ptr<Ui::VerticalLayout>(_sideScroll));
	_side->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(_side.data());
		p.fillRect(_side->rect(), st::dialogsBg);
		if (!single()) {
			const auto top = style::Md3Enabled() ? st::topBarHeight : 0;
			p.fillRect(
				_side->width() - st::lineWidth,
				top,
				st::lineWidth,
				_side->height() - top,
				st::shadowFg);
		}
	}, _side->lifetime());
	bar->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(bar);
		auto hq = PainterHighQualityEnabler(p);
		if (style::Md3Enabled()) {
			PaintBarPlaque(p, bar, false, !single());
			if (!single()) {
				const auto skip = style::ConvertScale(16);
				p.fillRect(
					bar->width() - st::lineWidth,
					skip,
					st::lineWidth,
					bar->height() - 2 * skip,
					anim::with_alpha(st::windowSubTextFg->c, .3));
			}
		} else {
			p.fillRect(bar->rect(), st::topBarBg);
		}
		const auto &font = st::semiboldFont;
		const auto left = _sideBack->isHidden()
			? (st::exdTopBarPlaqueMargins.left() + st::exdAiTitleLeft)
			: (_sideBack->x() + _sideBack->width());
		const auto top = (bar->height() - font->height) / 2;
		const auto title = tr::lng_exd_ai_chat(tr::now);
		p.setPen(st::windowBoldFg);
		p.setFont(font);
		p.drawText(left, top + font->ascent, title);
		const auto &chipFont = st::exdAiChipFont;
		const auto padding = style::ConvertScale(6);
		const auto text = tr::lng_exd_beta(tr::now);
		const auto chip = QRect(
			left + font->width(title) + style::ConvertScale(8),
			top + (font->height - chipFont->height - 4) / 2,
			chipFont->width(text) + padding * 2,
			chipFont->height + 4);
		p.setPen(Qt::NoPen);
		p.setBrush(st::windowBgActive);
		p.drawRoundedRect(chip, padding, padding);
		p.setPen(st::windowFgActive);
		p.setFont(chipFont);
		p.drawText(chip, Qt::AlignCenter, text);
	}, bar->lifetime());
	_side->sizeValue() | rpl::on_next([=](QSize size) {
		if (size.width() <= 0) {
			return;
		}
		const auto width = size.width();
		bar->setGeometry(0, 0, width, st::topBarHeight);
		_sideBack->moveToLeft(
			style::Md3Enabled() ? st::exdTopBarPlaqueMargins.left() : 0,
			(bar->height() - _sideBack->height()) / 2);
		_sideSettings->moveToRight(
			single() ? st::exdTopBarPlaqueMargins.right() : style::ConvertScale(4),
			(bar->height() - _sideSettings->height()) / 2,
			bar->width());
		const auto top = st::topBarHeight;
		_sideScroll->setGeometry(
			0,
			top,
			width - (single() ? 0 : st::lineWidth),
			std::max(size.height() - top, 0));
		if (_sideList) {
			_sideList->resizeToWidth(_sideScroll->width());
		}
	}, _side->lifetime());
}

void AiChatWidget::openSettings() {
	Settings::ShowExdAiBox(controller());
}

void AiChatWidget::refreshSide() {
	if (!_sideList) {
		return;
	}
	const auto was = _sideScroll->scrollTop();
	_sideList->clear();
	auto topics = AiTopics();
	const auto create = _sideList->add(object_ptr<NewTopicRow>(_sideList));
	create->setClickedCallback([=] {
		crl::on_main(this, [=] { selectTopic(AiTopicCreate(), true); });
	});
	for (auto i = 0; i != int(topics.size()); ++i) {
		auto &topic = topics[i];
		if (topic.general && topic.preview.isEmpty()) {
			const auto history = AiChatHistory(topic.id);
			if (!history.empty()) {
				topic.preview = history.back().text.simplified().left(160);
				topic.date = history.back().date;
			}
		}
		const auto id = topic.id;
		const auto row = _sideList->add(
			object_ptr<TopicRow>(
				_sideList,
				controller(),
				topic,
				(id == _topic) && !single(),
				(i + 1 == int(topics.size())),
				[=] { showTopicMenu(id); }));
		row->setClickedCallback([=] {
			crl::on_main(this, [=] { selectTopic(id, true); });
		});
	}
	_sideList->add(object_ptr<Ui::FixedHeightWidget>(
		_sideList,
		style::ConvertScale(12)));
	_sideList->resizeToWidth(_sideScroll->width());
	_sideList->showChildren();
	_sideScroll->scrollToY(was);
}

void AiChatWidget::renameTopic(const QString &id) {
	const auto topic = AiTopicFind(id);
	if (!topic) {
		return;
	}
	const auto value = AiTopicTitle(*topic);
	controller()->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(tr::lng_exd_ai_topic_rename());
		const auto field = box->addRow(object_ptr<Ui::InputField>(
			box,
			st::defaultInputField,
			tr::lng_exd_ai_topic_name(),
			value));
		field->setMaxLength(64);
		field->selectAll();
		box->setFocusCallback([=] { field->setFocusFast(); });
		const auto save = [=] {
			const auto text = field->getLastText().trimmed();
			if (text.isEmpty()) {
				field->showError();
				return;
			}
			AiTopicRename(id, text);
			box->closeBox();
		};
		field->submits() | rpl::on_next(save, field->lifetime());
		box->addButton(tr::lng_settings_save(), save);
		box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
	}));
}

void AiChatWidget::removeTopic(const QString &id) {
	controller()->show(Ui::MakeConfirmBox({
		.text = tr::lng_exd_ai_topic_delete_sure(),
		.confirmed = [=](Fn<void()> close) {
			close();
			Exd::Plugins::StopPortTopic(id);
			AiTopicRemove(id);
		},
		.confirmText = tr::lng_box_delete(),
		.confirmStyle = &st::attentionBoxButton,
		.title = tr::lng_exd_ai_topic_delete(),
	}));
}

void AiChatWidget::showTopicMenu(const QString &id) {
	const auto topic = AiTopicFind(id);
	if (!topic) {
		return;
	}
	_menu = base::make_unique_q<Ui::PopupMenu>(
		this,
		st::popupMenuWithIcons);
	_menu->addAction(tr::lng_exd_ai_topic_rename(tr::now), [=] {
		renameTopic(id);
	}, &st::menuIconEdit);
	if (!topic->general) {
		const auto pinned = topic->pinned;
		_menu->addAction(pinned
			? tr::lng_exd_ai_topic_unpin(tr::now)
			: tr::lng_exd_ai_topic_pin(tr::now), [=] {
			AiTopicSetPinned(id, !pinned);
		}, pinned ? &st::menuIconUnpin : &st::menuIconPin);
	}
	if (!topic->port) {
		_menu->addAction(tr::lng_exd_ai_clear(tr::now), [=] {
			Exd::AiChatClear(id);
		}, &st::menuIconClear);
	}
	if (!topic->general) {
		_menu->addAction(tr::lng_exd_ai_topic_delete(tr::now), [=] {
			removeTopic(id);
		}, &st::menuIconDelete);
	}
	_menu->popup(QCursor::pos());
}

void AiChatWidget::setupTopBar() {
	_topBar->paintRequest() | rpl::on_next([=](QRect clip) {
		auto p = Painter(_topBar.data());
		auto hq = PainterHighQualityEnabler(p);
		const auto md3 = style::Md3Enabled();
		if (md3) {
			const auto plaque = QRectF(_topBar->rect().marginsRemoved(
				st::exdTopBarPlaqueMargins));
			PaintBarPlaque(p, _topBar.data(), !single(), false);
			const auto textLeft = (_exdBack && !_exdBack->isHidden())
				? (_exdBack->x() + _exdBack->width())
				: ((single() ? int(plaque.x()) : 0) + st::exdAiTitleLeft);
			const auto status = _port
				? _portStatus
				: AiChatWaiting(_topic)
				? tr::lng_exd_ai_typing(tr::now)
				: (AiChatModel()
					+ QString::fromUtf8(" \xC2\xB7 ")
					+ RoleName(Int(u"ai_chat_role"_q)));
			const auto &font = status.isEmpty()
				? st::exdAiTitleFont
				: st::semiboldFont;
			const auto &sub = st::normalFont;
			const auto block = font->height
				+ (status.isEmpty() ? 0 : sub->height);
			const auto nameTop = int(plaque.y())
				+ (int(plaque.height()) - block) / 2;
			const auto available = _menuToggle->x() - textLeft;
			p.setPen(st::windowBoldFg);
			p.setFont(font);
			const auto topic = AiTopicFind(_topic);
			p.drawText(
				textLeft,
				nameTop + font->ascent,
				font->elided(
					topic ? AiTopicTitle(*topic) : QString(),
					available));
			if (!status.isEmpty()) {
				p.setPen(st::windowSubTextFg);
				p.setFont(sub);
				p.drawText(
					textLeft,
					nameTop + font->height + sub->ascent,
					sub->elided(status, available));
			}
			return;
		} else {
			p.fillRect(clip, st::topBarBg);
		}
		const auto height = _topBar->height();
		const auto size = height - style::ConvertScale(md3 ? 20 : 14);
		const auto left = st::historyTopBarBack.width
			+ (md3 ? st::exdTopBarPlaqueMargins.left() : 0);
		const auto circle = QRect(left, (height - size) / 2, size, size);
		auto gradient = QLinearGradient(circle.topLeft(), circle.bottomRight());
		gradient.setColorAt(0., QColor(0x7B, 0x61, 0xFF));
		gradient.setColorAt(1., QColor(0x2F, 0xB8, 0xFF));
		p.setPen(Qt::NoPen);
		if (md3) {
			p.setBrush(TonalColor());
		} else {
			p.setBrush(gradient);
		}
		p.drawEllipse(circle);
		auto letters = st::semiboldFont->f;
		letters.setPixelSize(size * 2 / 5);
		p.setFont(letters);
		p.setPen(md3 ? st::windowBgActive->c : QColor(255, 255, 255));
		p.drawText(circle, Qt::AlignCenter, u"AI"_q);
		const auto textLeft = circle.x() + size + style::ConvertScale(12);
		const auto nameTop = height / 2 - st::semiboldFont->height;
		p.setPen(st::dialogsNameFg);
		const auto current = AiTopicFind(_topic);
		_title.setText(
			st::semiboldTextStyle,
			current ? AiTopicTitle(*current) : QString());
		_title.draw(p, {
			.position = QPoint(textLeft, nameTop),
			.availableWidth = _topBar->width() - textLeft,
		});
		const auto chipLeft = textLeft
			+ _title.maxWidth()
			+ style::ConvertScale(6);
		const auto chipPadding = style::ConvertScale(6);
		const auto &chipFont = st::settingsPremiumNewBadge.style.font;
		const auto chipText = tr::lng_exd_beta(tr::now);
		const auto chip = QRect(
			chipLeft,
			nameTop + (st::semiboldFont->height - chipFont->height) / 2 - 1,
			chipFont->width(chipText) + chipPadding * 2,
			chipFont->height + 2);
		p.setPen(Qt::NoPen);
		p.setBrush(st::windowBgActive);
		if (md3) {
			const auto r = style::ConvertScale(6);
			p.drawRoundedRect(chip, r, r);
			p.setPen(st::windowBg);
		} else {
			p.drawRoundedRect(chip, chip.height() / 2., chip.height() / 2.);
			p.setPen(st::windowFgActive);
		}
		p.setFont(chipFont);
		p.drawText(chip, Qt::AlignCenter, chipText);
		const auto waiting = Exd::AiChatWaiting(_topic);
		p.setFont(st::normalFont);
		p.setPen(waiting ? st::historyStatusFgTyping : st::historyStatusFg);
		p.drawText(
			textLeft,
			height / 2 + st::normalFont->ascent,
			_port
				? _portStatus
				: waiting
				? tr::lng_exd_ai_typing(tr::now)
				: (tr::lng_status_bot(tr::now)
					+ QString::fromUtf8(" \xC2\xB7 ")
					+ Exd::AiChatModel()));
	}, _topBar->lifetime());
	const auto back = Ui::CreateChild<Ui::IconButton>(
		_topBar.data(),
		st::historyTopBarBack);
	back->setAccessibleName(tr::lng_go_back(tr::now));
	back->setClickedCallback([=] {
		_listShown = true;
		refreshSide();
		updateControlsGeometry();
	});
	back->moveToLeft(
		style::Md3Enabled() ? st::exdTopBarPlaqueMargins.left() : 0,
		0);
	_exdBack = back;
	_menuToggle = Ui::CreateChild<Ui::IconButton>(
		_topBar.data(),
		st::topBarMenuToggle);
	_menuToggle->setClickedCallback([=] { showMenu(); });
	_topBar->show();
	_topBarShadow->show();
}

void AiChatWidget::setupComposer() {
	_composer->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(_composer.data());
		auto hq = PainterHighQualityEnabler(p);
		const auto side = std::max(
			st::exdAiColumnMinSide,
			(_composer->width() - st::exdAiColumnMax) / 2);
		const auto card = _composer->rect().marginsRemoved(
			{ side, 0, side, st::exdAiComposerBottom });
		const auto radius = style::ConvertScale(22);
		p.setPen(Qt::NoPen);
		p.setBrush(CardColor());
		p.drawRoundedRect(card, radius, radius);
	}, _composer->lifetime());
	_field = Ui::CreateChild<Ui::InputField>(
		_composer.data(),
		st::exdPortField,
		Ui::InputField::Mode::MultiLine,
		tr::lng_exd_ai_placeholder());
	const auto chip = [=](rpl::producer<QString> text, Fn<void()> click) {
		const auto result = Ui::CreateChild<Ui::RoundButton>(
			_composer.data(),
			std::move(text),
			st::defaultLightButton);
		result->setFullRadius(true);
		result->setTextTransform(Ui::RoundButtonTextTransform::NoTransform);
		result->setClickedCallback(std::move(click));
		result->widthValue() | rpl::skip(1) | rpl::on_next([=] {
			updateControlsGeometry();
		}, result->lifetime());
		return result;
	};
	refreshChips();
	_role = chip(_roleText.value(), [=] { showRoles(); });
	_model = chip(_modelText.value(), [=] { showModels(); });
	_send = Ui::CreateChild<Ui::RoundButton>(
		_composer.data(),
		tr::lng_exd_port_send(),
		st::defaultActiveButton);
	_send->setFullRadius(true);
	_send->setTextTransform(Ui::RoundButtonTextTransform::NoTransform);
	_send->setClickedCallback([=] { send(); });
	_field->submits(
	) | rpl::on_next([=] { send(); }, _field->lifetime());
	_field->heightChanges(
	) | rpl::on_next([=] { updateControlsGeometry(); }, _field->lifetime());
	_composer->show();
	_composerShadow->hide();
}

void AiChatWidget::refreshChips() {
	_roleText = RoleName(Int(u"ai_chat_role"_q));
	_modelText = AiChatModel();
}

void AiChatWidget::showRoles() {
	_menu = base::make_unique_q<Ui::PopupMenu>(this, st::defaultPopupMenu);
	const auto now = Int(u"ai_chat_role"_q);
	for (auto i = 0; i != 4; ++i) {
		AddCheck(_menu.get(), RoleName(i), [=] {
			Config::Instance().setInt(u"ai_chat_role"_q, i);
		}, i == now);
	}
	_menu->popup(_role->mapToGlobal(QPoint(0, 0)));
}

void AiChatWidget::showModels() {
	if (Int(u"ai_chat_llm_provider"_q) > 0) {
		openSettings();
		return;
	}
	_menu = base::make_unique_q<Ui::PopupMenu>(this, st::defaultPopupMenu);
	const auto now = Int(u"ai_chat_model"_q);
	const auto names = std::array{
		tr::lng_exd_ai_model_flash(tr::now),
		tr::lng_exd_ai_model_pro(tr::now),
		tr::lng_exd_ai_model_lite(tr::now),
	};
	for (auto i = 0; i != int(names.size()); ++i) {
		AddCheck(_menu.get(), names[i], [=] {
			Config::Instance().setInt(u"ai_chat_model"_q, i);
		}, i == now);
	}
	_menu->popup(_model->mapToGlobal(QPoint(0, 0)));
}

void AiChatWidget::refreshWelcome() {
	const auto needed = !_port
		&& !AiChatWaiting(_topic)
		&& AiChatHistory(_topic).empty();
	if (!needed) {
		_welcome.destroy();
		return;
	} else if (_welcome) {
		return;
	}
	_welcome.create(_chat.data());
	const auto raw = _welcome.data();
	const auto s = [](int value) { return style::ConvertScale(value); };
	raw->resize(s(420), s(262));
	struct Tip {
		QString title;
		QString text;
	};
	const auto tips = std::array{
		Tip{
			tr::lng_exd_ai_tip_translate(tr::now),
			tr::lng_exd_ai_tip_translate_text(tr::now) },
		Tip{
			tr::lng_exd_ai_tip_fix(tr::now),
			tr::lng_exd_ai_tip_fix_text(tr::now) },
		Tip{
			tr::lng_exd_ai_tip_short(tr::now),
			tr::lng_exd_ai_tip_short_text(tr::now) },
		Tip{
			tr::lng_exd_ai_tip_code(tr::now),
			tr::lng_exd_ai_tip_code_text(tr::now) },
	};
	const auto width = (raw->width() - s(8)) / 2;
	for (auto i = 0; i != int(tips.size()); ++i) {
		const auto button = Ui::CreateChild<Ui::RoundButton>(
			raw,
			rpl::single(tips[i].title),
			st::exdWideTonal);
		button->setFullRadius(true);
		button->setTextTransform(Ui::RoundButtonTextTransform::NoTransform);
		button->setBrushOverride(QBrush(CardColor()));
		button->setFullWidth(width);
		button->moveToLeft(
			(i % 2) * (width + s(8)),
			s(152) + (i / 2) * (button->height() + s(8)),
			raw->width());
		const auto text = tips[i].text;
		button->setClickedCallback([=] {
			_field->setText(text);
			_field->setFocusFast();
			auto cursor = _field->textCursor();
			cursor.movePosition(QTextCursor::End);
			_field->setTextCursor(cursor);
		});
		button->show();
	}
	raw->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(raw);
		auto hq = PainterHighQualityEnabler(p);
		const auto size = s(72);
		const auto circle = QRect((raw->width() - size) / 2, 0, size, size);
		p.setPen(Qt::NoPen);
		p.setBrush(TonalColor(.3));
		p.drawEllipse(circle);
		st::exdMenuIconAi.paintInCenter(
			p,
			circle,
			st::windowActiveTextFg->c);
		const auto &font = st::exdAiTitleFont;
		p.setPen(st::windowBoldFg);
		p.setFont(font);
		p.drawText(
			QRect(0, size + s(14), raw->width(), font->height),
			Qt::AlignCenter,
			tr::lng_exd_ai_welcome(tr::now));
		p.setPen(st::windowSubTextFg);
		p.setFont(st::normalFont);
		p.drawText(
			QRect(
				0,
				size + s(18) + font->height,
				raw->width(),
				st::normalFont->height),
			Qt::AlignCenter,
			tr::lng_exd_ai_welcome_about(tr::now));
	}, raw->lifetime());
	raw->show();
	alignBottom();
}

void AiChatWidget::alignBottom() {
	if (_welcome) {
		const auto top = st::topBarHeight;
		const auto free = _composer->y() - top;
		_welcome->move(
			(_chat->width() - _welcome->width()) / 2,
			top + std::max((free - _welcome->height()) / 2, 0));
	}
	if (!_list || !_exdTopSpacer || !_exdBottomSpacer) {
		return;
	}
	Ui::SendPendingMoveResizeEvents(_list.data());
	const auto base = st::msgMargin.top() + _exdTopSkip;
	const auto content = _exdBottomSpacer->y()
		+ _exdBottomSpacer->height()
		- _exdTopSpacer->y()
		- _exdTopSpacer->height();
	const auto height = std::max(base, _scroll->height() - content);
	if (_exdTopSpacer->height() != height) {
		_exdTopSpacer->resize(_exdTopSpacer->width(), height);
		Ui::SendPendingMoveResizeEvents(_list.data());
	}
}

void AiChatWidget::send() {
	const auto text = _field->getLastText();
	if (Exd::AiChatSend(controller(), _topic, text)) {
		_field->clear();
	}
}

void AiChatWidget::showMenu() {
	showTopicMenu(_topic);
}

void AiChatWidget::refresh() {
	if (!_list) {
		return;
	}
	const auto atBottom = (_scroll->scrollTop() >= _scroll->scrollTopMax());
	_list->clear();
	const auto history = Exd::AiChatHistory(_topic);
	_exdTopSpacer = _list->add(object_ptr<Ui::FixedHeightWidget>(
		_list,
		st::msgMargin.top() + _exdTopSkip));
	for (const auto &message : history) {
		_list->add(object_ptr<Bubble>(_list, message, false));
	}
	if (Exd::AiChatWaiting(_topic)) {
		const auto partial = Exd::AiChatPartial(_topic);
		if (partial.isEmpty()) {
			const auto pending = LoadingSkeleton::Add(
				_list.data(),
				LoadingSkeleton::Shape::Answer,
				2);
			pending->setColumn(st::exdAiColumnMinSide, st::exdAiColumnMax);
		} else {
			_list->add(object_ptr<Bubble>(
				_list,
				Exd::AiChatMessage{ .text = partial },
				false));
		}
	}
	_exdBottomSpacer = _list->add(object_ptr<Ui::FixedHeightWidget>(
		_list,
		_exdBottomSkip));
	_list->resizeToWidth(_scroll->width());
	_list->showChildren();
	alignBottom();
	refreshWelcome();
	if (atBottom || Exd::AiChatWaiting(_topic)) {
		scrollToBottom();
	}
}

void AiChatWidget::scrollToBottom() {
	crl::on_main(this, [=] {
		_scroll->scrollToY(_scroll->scrollTopMax());
	});
}

QPixmap AiChatWidget::grabForShowAnimation(
		const Window::SectionSlideParams &params) {
	if (params.withTopBarShadow) {
		_topBarShadow->hide();
	}
	auto result = Ui::GrabWidget(this);
	if (params.withTopBarShadow) {
		_topBarShadow->show();
	}
	return result;
}

bool AiChatWidget::showInternal(
		not_null<Window::SectionMemento*> memento,
		const Window::SectionShow &params) {
	const auto chat = dynamic_cast<AiChatMemento*>(memento.get());
	if (!chat) {
		return false;
	}
	if (!chat->topic().isEmpty() && AiTopicFind(chat->topic())) {
		selectTopic(chat->topic(), true);
	}
	return true;
}

std::shared_ptr<Window::SectionMemento> AiChatWidget::createMemento() {
	return std::make_shared<AiChatMemento>(_listShown ? QString() : _topic);
}

void AiChatWidget::resizeEvent(QResizeEvent *e) {
	if (!width() || !height()) {
		return;
	}
	controller()->adaptive().setChatLayout(
		(width() < st::adaptiveChatWideWidth)
			? Window::Adaptive::ChatLayout::Normal
			: Window::Adaptive::ChatLayout::Wide);
	updateControlsGeometry();
}

void AiChatWidget::updateControlsGeometry() {
	const auto md3 = style::Md3Enabled();
	const auto narrow = single();
	const auto pane = narrow ? width() : style::ConvertScale(286);
	if (_wasSingle != narrow) {
		_wasSingle = narrow;
		crl::on_main(this, [=] { refreshSide(); });
	}
	_side->setGeometry(0, 0, pane, QWidget::height());
	_chat->setGeometry(
		narrow ? 0 : pane,
		0,
		narrow ? width() : (width() - pane),
		QWidget::height());
	_side->setVisible(!narrow || _listShown);
	_chat->setVisible(!narrow || !_listShown);
	_exdBack->setVisible(narrow);
	const auto w = _chat->width();
	const auto height = [&] { return _chat->height(); };
	_topBar->setGeometry(0, 0, w, st::topBarHeight);
	_menuToggle->moveToRight(
		md3 ? st::exdTopBarPlaqueMargins.right() : 0,
		0,
		w);
	if (_port) {
		_port->setGeometry(
			0,
			st::topBarHeight,
			w,
			std::max(height() - st::topBarHeight, 0));
	}
	_topBarShadow->setGeometry(
		0,
		st::topBarHeight,
		w,
		md3 ? 0 : st::lineWidth);
	const auto s = [](int value) { return style::ConvertScale(value); };
	const auto side = std::max(
		st::exdAiColumnMinSide,
		(w - st::exdAiColumnMax) / 2);
	const auto inner = side + s(10);
	_field->resizeToWidth(w - 2 * inner - 2 * s(8));
	const auto line = s(8) + _field->height() + s(4);
	const auto composerHeight = line
		+ _role->height()
		+ s(10)
		+ st::exdAiComposerBottom;
	_composer->setGeometry(0, height() - composerHeight, w, composerHeight);
	_field->moveToLeft(inner + s(8), s(8), w);
	_role->moveToLeft(inner, line, w);
	_model->moveToLeft(inner + _role->width() + s(6), line, w);
	_send->moveToRight(inner, line, w);
	_composerShadow->setGeometry(
		0,
		height() - composerHeight - st::lineWidth,
		w,
		md3 ? 0 : st::lineWidth);
	const auto floating = md3 && style::Md3Floating();
	const auto top = floating ? 0 : st::topBarHeight;
	const auto scrollHeight = height()
		- top
		- (floating ? 0 : composerHeight);
	const auto atBottom = (_scroll->scrollTop() >= _scroll->scrollTopMax());
	_exdTopSkip = floating ? st::topBarHeight : 0;
	_exdBottomSkip = (floating ? composerHeight : 0) + s(8);
	if (_exdTopSpacer) {
		_exdTopSpacer->resize(
			_exdTopSpacer->width(),
			st::msgMargin.top() + _exdTopSkip);
	}
	if (_exdBottomSpacer) {
		_exdBottomSpacer->resize(_exdBottomSpacer->width(), _exdBottomSkip);
	}
	_scroll->setGeometry(0, top, w, scrollHeight);
	if (_list) {
		_list->resizeToWidth(w);
	}
	alignBottom();
	_topBar->raise();
	_topBarShadow->raise();
	_composer->raise();
	_composerShadow->raise();
	if (md3) {
		_composerShadow->hide();
	}
	if (_welcome) {
		_welcome->raise();
	}
	if (atBottom) {
		scrollToBottom();
	}
}

void AiChatWidget::paintEvent(QPaintEvent *e) {
	if (animatingShow()) {
		SectionWidget::paintEvent(e);
		return;
	} else if (controller()->contentOverlapped(this, e)) {
		return;
	}
	if (style::Md3Enabled()) {
		auto p = QPainter(this);
		p.fillRect(e->rect(), st::windowBg);
		return;
	}
	SectionWidget::PaintBackground(controller(), _theme.get(), this, e->rect());
}

} // namespace

void ShowAiChatSection(
		not_null<Window::SessionController*> controller,
		const QString &topic) {
	controller->showSection(std::make_shared<AiChatMemento>(topic));
}

} // namespace Exd
