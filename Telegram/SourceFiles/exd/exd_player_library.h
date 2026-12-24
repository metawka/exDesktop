#pragma once

#include "exd/exd_player_queue.h"
#include "ui/effects/animations.h"
#include "ui/rp_widget.h"

namespace Ui {
class PopupMenu;
} // namespace Ui

namespace Window {
class SessionController;
} // namespace Window

namespace Exd::PlayerLibrary {

enum class Tab {
	Queue,
	Music,
	Lyrics,
};

struct Colors {
	QColor bg;
	QColor side;
	QColor fg;
	QColor sub;
	QColor accent;
	QColor onAccent;
	QColor link;
	QColor card;
	QColor over;
	QColor raised;
	QColor tonal;
};

struct Callbacks {
	Fn<void()> close;
	Fn<void(QString)> search;
};

[[nodiscard]] Colors Palette();
[[nodiscard]] QString FormatTime(crl::time ms);

void FillTrackMenu(
	not_null<Ui::PopupMenu*> menu,
	not_null<Window::SessionController*> controller,
	PlayerQueue::Track track,
	Callbacks callbacks);

class Tabs final : public Ui::RpWidget {
public:
	Tabs(QWidget *parent, Tab tab, Fn<void(Tab)> changed);

	void setTab(Tab tab);

protected:
	void paintEvent(QPaintEvent *e) override;
	void mouseMoveEvent(QMouseEvent *e) override;
	void mousePressEvent(QMouseEvent *e) override;
	void leaveEventHook(QEvent *e) override;

private:
	[[nodiscard]] int indexAt(QPoint point) const;

	Tab _tab = Tab::Queue;
	int _over = -1;
	Fn<void(Tab)> _changed;
	Ui::Animations::Simple _slide;

};

class Panel final : public Ui::RpWidget {
public:
	Panel(
		QWidget *parent,
		not_null<Window::SessionController*> controller,
		Fn<void()> close);
	~Panel();

	void setTab(Tab tab);
	void search(const QString &query);

protected:
	void resizeEvent(QResizeEvent *e) override;

private:
	struct Private;

	const std::unique_ptr<Private> _private;

};

} // namespace Exd::PlayerLibrary
