/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "ui/chat/chat_style_radius.h"

#include "base/options.h"
#include "exd/exd_config.h"
#include "ui/chat/message_bubble.h"

#include "styles/style_chat.h"

namespace Ui {
namespace {

base::options::toggle UseSmallMsgBubbleRadius({
	.id = kOptionUseSmallMsgBubbleRadius,
	.name = "Use small message bubble radius",
	.description = "Makes most message bubbles square-ish.",
	.restartRequired = true,
});

} // namespace

const char kOptionUseSmallMsgBubbleRadius[] = "use-small-msg-bubble-radius";

int BubbleRadiusSmall() {
	static const auto result = std::min(
		int(st::bubbleRadiusSmall),
		BubbleRadiusLarge());
	return result;
}

int BubbleRadiusLarge() {
	static const auto result = [] {
		if (UseSmallMsgBubbleRadius.value()) {
			return int(st::bubbleRadiusSmall);
		}
		const auto value = Exd::Int(u"bubble_radius"_q);
		if (value < 0 || value >= kExdBubbleRadiusDefault) {
			return int(st::bubbleRadiusLarge);
		}
		return std::max(1, style::ConvertScale(value));
	}();
	return result;
}

int BubbleCornerRadius(BubbleCornerRounding corner) {
	switch (corner) {
	case BubbleCornerRounding::None:
	case BubbleCornerRounding::Tail: return 0;
	case BubbleCornerRounding::Small: return BubbleRadiusSmall();
	case BubbleCornerRounding::Large: return BubbleRadiusLarge();
	}
	Unexpected("Corner in BubbleCornerRadius.");
}

int MsgFileThumbRadiusSmall() {
	static const auto result = std::min(
		int(st::msgFileThumbRadiusSmall),
		MsgFileThumbRadiusLarge());
	return result;
}

int MsgFileThumbRadiusLarge() {
	static const auto result = [] {
		if (UseSmallMsgBubbleRadius.value()) {
			return int(st::msgFileThumbRadiusSmall);
		}
		const auto large = BubbleRadiusLarge();
		if (large >= st::bubbleRadiusLarge) {
			return int(st::msgFileThumbRadiusLarge);
		}
		return std::max(
			1,
			large - int(st::bubbleRadiusLarge - st::msgFileThumbRadiusLarge));
	}();
	return result;
}

}
