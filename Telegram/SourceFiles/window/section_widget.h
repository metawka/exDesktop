/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include "base/object_ptr.h"
#include "chat_helpers/bot_command.h"
#include "dialogs/dialogs_key.h"
#include "media/player/media_player_float.h" // FloatSectionDelegate
#include "base/unique_qptr.h"
#include "ui/rp_widget.h"
#include "window/window_section_common.h"

#include <optional>

class History;
class PeerData;
class UserData;

namespace ChatHelpers {
struct FileChosen;
class Show;
} // namespace ChatHelpers

namespace SendMenu {
struct Details;
} // namespace SendMenu

namespace Data {
struct ReactionId;
struct ReportInput;
class ForumTopic;
class WallPaper;
class Session;
} // namespace Data

namespace Main {
class Session;
} // namespace Main

namespace Ui {
class LayerWidget;
class ChatTheme;
} // namespace Ui

namespace Window {

class SessionController;
class SlideAnimation;
struct SectionShow;
enum class SlideDirection;

enum class Column {
	First,
	Second,
	Third,
};

class AbstractSectionWidget
	: public Ui::RpWidget
	, public Media::Player::FloatSectionDelegate {
public:
	[[nodiscard]] virtual bool exdTopOverlaySupported() const {
		return false;
	}
	[[nodiscard]] virtual bool exdPlainBackground() const {
		return false;
	}
	[[nodiscard]] virtual bool exdTopOverlayGlass() const {
		return false;
	}
	void exdSetTopOverlay(int height, Fn<std::vector<QRect>()> bubbles) {
		_exdTopOverlay = height;
		_exdTopBubbles = std::move(bubbles);
	}
	[[nodiscard]] int exdTopOverlay() const {
		return _exdTopOverlay;
	}

	AbstractSectionWidget(
		QWidget *parent,
		not_null<SessionController*> controller,
		rpl::producer<PeerData*> peerForBackground);

	[[nodiscard]] Main::Session &session() const;
	[[nodiscard]] not_null<SessionController*> controller() const {
		return _controller;
	}

	// Tabbed selector management.
	virtual bool pushTabbedSelectorToThirdSection(
			not_null<Data::Thread*> thread,
			const SectionShow &params) {
		return false;
	}
	virtual bool returnTabbedSelector() {
		return false;
	}
	[[nodiscard]] virtual SendMenu::Details sendMenuDetails() const;
	virtual bool processChosenSticker(ChatHelpers::FileChosen &&chosen);

private:
	const not_null<SessionController*> _controller;


protected:
	int _exdTopOverlay = 0;
	Fn<std::vector<QRect>()> _exdTopBubbles;

};

class SectionMemento;

struct SectionSlideParams {
	QPixmap oldContentCache;
	int topSkip = 0;
	QPixmap topMask;
	bool withTopBarShadow = false;
	bool withTabs = false;
	bool withFade = false;
	bool fromBottom = false;

	explicit operator bool() const {
		return !oldContentCache.isNull();
	}
};

class SectionWidget : public AbstractSectionWidget {
public:
	SectionWidget(
		QWidget *parent,
		not_null<SessionController*> controller,
		rpl::producer<PeerData*> peerForBackground = nullptr);
	SectionWidget(
		QWidget *parent,
		not_null<SessionController*> controller,
		not_null<PeerData*> peerForBackground);

	virtual Dialogs::RowDescriptor activeChat() const {
		return {};
	}

	// When resizing the widget with top edge moved up or down and we
	// want to add this top movement to the scroll position, so inner
	// content will not move.
	void setGeometryWithTopMoved(const QRect &newGeometry, int topDelta);

	virtual bool hasTopBarShadow() const {
		return false;
	}
	virtual bool forceAnimateBack() const {
		return false;
	}
	void showAnimated(
		SlideDirection direction,
		const SectionSlideParams &params);
	void showFast();
	[[nodiscard]] bool animatingShow() const;
	[[nodiscard]] rpl::producer<> exdShownEvents() const {
		return _exdShown.events();
	}

	// This can be used to grab with or without top bar shadow.
	// This will be protected when animation preparation will be done inside.
	virtual QPixmap grabForShowAnimation(const SectionSlideParams &params);

	// Attempt to show the required section inside the existing one.
	// For example if this section already shows exactly the required
	// memento it can simply return true - it is shown already.
	//
	// If this method returns false it is not supposed to modify the memento.
	// If this method returns true it may modify the memento ("take" heavy items).
	virtual bool showInternal(
		not_null<SectionMemento*> memento,
		const SectionShow &params) = 0;
	virtual bool showBackInternal() {
		return false;
	}
	virtual bool sameTypeAs(not_null<SectionMemento*> memento) {
		return false;
	}

	virtual bool showMessage(
			PeerId peerId,
			const SectionShow &params,
			MsgId messageId) {
		return false;
	}
	virtual bool searchInChatEmbedded(
			QString query,
			Dialogs::Key chat,
			PeerData *searchFrom = nullptr) {
		return false;
	}

	virtual bool showChooseReportMessages(
			not_null<PeerData*> peer,
			Data::ReportInput &&reportInput,
			Fn<void(std::vector<MsgId>)> &&done) {
		return false;
	}
	virtual bool clearChooseReportMessages() {
		return false;
	}
	virtual bool toggleChooseChatTheme(
			not_null<PeerData*> peer,
			std::optional<bool> show = std::nullopt) {
		return false;
	}
	[[nodiscard]] virtual Ui::ChatTheme *customChatTheme() const {
		return nullptr;
	}

	[[nodiscard]] virtual bool preventsClose(
			Fn<void()> &&continueCallback) const {
		return false;
	}

	// Send bot command from peer info or media viewer.
	virtual SectionActionResult sendBotCommand(
			Bot::SendCommandRequest request) {
		return SectionActionResult::Ignore;
	}

	virtual SectionActionResult hideSingleUseKeyboard(FullMsgId replyToId) {
		return SectionActionResult::Fallback;
	}

	virtual bool confirmSendingFiles(const QStringList &files) {
		return false;
	}
	virtual bool confirmSendingFiles(not_null<const QMimeData*> data) {
		return false;
	}
	virtual bool insertTextAtCursor(const QString &text) {
		return true;
	}

	virtual bool notify_switchInlineBotButtonReceived(
			const QString &query,
			UserData *samePeerBot,
			MsgId samePeerReplyTo) {
		return false;
	}

	// Create a memento of that section to store it in the history stack.
	// This method may modify the section ("take" heavy items).
	virtual std::shared_ptr<SectionMemento> createMemento();

	// Create a memento that only identifies the section, without taking
	// anything from it. Unlike createMemento() this doesn't modify the
	// section, so it is safe to call on the one that stays alive, like
	// when saving the opened windows state. Null if not supported.
	[[nodiscard]] virtual auto createIdentityMemento()
	-> std::shared_ptr<SectionMemento> {
		return nullptr;
	}

	void setInnerFocus() {
		if (animatingShow()) {
			setFocus();
			return;
		}
		doSetInnerFocus();
	}
	virtual void checkActivation() {
	}

	[[nodiscard]] virtual rpl::producer<int> desiredHeight() const;
	[[nodiscard]] virtual rpl::producer<> removeRequests() const {
		return rpl::never<>();
	}

	// Some sections convert to layers on some geometry sizes.
	[[nodiscard]] virtual object_ptr<Ui::LayerWidget> moveContentToLayer(
			QRect bodyGeometry) {
		return nullptr;
	}

	virtual void validateSubsectionTabs() {
	}

	[[nodiscard]] virtual bool contentOverlapped(const QRect &globalRect) {
		return false;
	}

	static void PaintBackground(
		not_null<SessionController*> controller,
		not_null<Ui::ChatTheme*> theme,
		not_null<QWidget*> widget,
		QRect clip);
	static void PaintBackground(
		not_null<Ui::ChatTheme*> theme,
		not_null<QWidget*> widget,
		int fillHeight,
		int fromy,
		QRect clip,
		bool paused = false);
	static void PaintBackground(
		QPainter &p,
		not_null<Ui::ChatTheme*> theme,
		QSize fill,
		QRect clip,
		bool paused = false);

protected:
	void paintEvent(QPaintEvent *e) override;

	void showHistoryAfterThreadDestroyed(not_null<History*> history);

	// A size-changing setGeometryWithTopMoved() can deliver the shift to
	// the section twice: Ui::RpWidget fires its geometry stream before
	// QEvent::Resize reaches resizeEvent(), so a section with a consumer
	// of its own sizeValue() relayouts once for each. A relative applier
	// must add the shift only once.
	[[nodiscard]] int takeTopDelta() {
		return base::take(_topDelta);
	}

	// Called after the hideChildren() call in showAnimated().
	virtual void showAnimatedHook(
		const SectionSlideParams &params) {
	}

	// Called after the showChildren() call in showFinished().
	virtual void showFinishedHook() {
	}

	virtual void doSetInnerFocus() {
		setFocus();
	}

	[[nodiscard]] virtual bool exdWaitsBeforeShow() const {
		return false;
	}
	[[nodiscard]] virtual bool exdContentLoaded() const {
		return true;
	}
	[[nodiscard]] virtual bool exdShowReady() const {
		return true;
	}
	void exdShowReadyChanged();
	virtual void exdBeforeShowGrab() {
	}

	~SectionWidget();

private:
	struct ExdPendingShow {
		SlideDirection direction = SlideDirection();
		SectionSlideParams params;
		int id = 0;
		int ticks = 0;
		int warmedTick = 0;
		bool warmed = false;
		bool scheduled = false;
	};

	void showFinished();
	void exdStartShowAnimation(
		SlideDirection direction,
		const SectionSlideParams &params);
	void exdFinishPendingShow(int id);
	void exdCreateCover();

	std::unique_ptr<SlideAnimation> _showAnimation;
	std::unique_ptr<ExdPendingShow> _exdPendingShow;
	base::unique_qptr<Ui::RpWidget> _exdCover;
	int _exdPendingCounter = 0;
	rpl::event_stream<> _exdShown;

	int _topDelta = 0;

};

[[nodiscard]] auto ChatThemeValueFromPeer(
	not_null<SessionController*> controller,
	not_null<PeerData*> peer)
-> rpl::producer<std::shared_ptr<Ui::ChatTheme>>;

[[nodiscard]] bool ShowSendPremiumError(
	not_null<SessionController*> controller,
	not_null<DocumentData*> document);
[[nodiscard]] bool ShowSendPremiumError(
	std::shared_ptr<ChatHelpers::Show> show,
	not_null<DocumentData*> document);

[[nodiscard]] bool ShowReactPremiumError(
	not_null<SessionController*> controller,
	not_null<HistoryItem*> item,
	const Data::ReactionId &id);

[[nodiscard]] rpl::producer<const Data::WallPaper*> WallPaperResolved(
	not_null<Data::Session*> owner,
	const Data::WallPaper *paper);

} // namespace Window
