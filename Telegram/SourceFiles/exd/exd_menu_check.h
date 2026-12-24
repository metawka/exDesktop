#pragma once

#include "ui/painter.h"
#include "ui/widgets/menu/menu_action.h"
#include "ui/widgets/popup_menu.h"
#include "styles/style_media_player.h"
#include "styles/style_widgets.h"

namespace Exd {

class CheckItem final : public Ui::Menu::Action {
public:
	CheckItem(
		not_null<Ui::Menu::Menu*> parent,
		const style::Menu &st,
		const QString &text,
		Fn<void()> callback,
		bool checked)
	: Action(
		parent,
		st,
		text + '\t' + QString(6, QChar(0xA0)),
		std::move(callback),
		nullptr,
		nullptr)
	, _checked(checked) {
	}

protected:
	void paintEvent(QPaintEvent *e) override {
		Action::paintEvent(e);
		if (!_checked) {
			return;
		}
		auto p = QPainter(this);
		const auto &icon = st::mediaPlayerMenuCheck;
		icon.paint(
			p,
			width() - icon.width() - style::ConvertScale(16),
			(height() - icon.height()) / 2,
			width());
	}

private:
	const bool _checked = false;

};

inline void AddCheck(
		not_null<Ui::PopupMenu*> menu,
		const QString &text,
		Fn<void()> callback,
		bool checked) {
	menu->addAction(base::make_unique_q<CheckItem>(
		menu->menu(),
		menu->st().menu,
		text,
		std::move(callback),
		checked));
}

} // namespace Exd
