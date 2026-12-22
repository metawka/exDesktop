#pragma once

#include "ui/rp_widget.h"

namespace Window {
class SessionController;
} // namespace Window

namespace Exd {

class HomeScreen final : public Ui::RpWidget {
public:
	HomeScreen(
		QWidget *parent,
		not_null<Window::SessionController*> controller);
	~HomeScreen();

	[[nodiscard]] static bool Enabled();

	void resetPrivacy();

protected:
	void wheelEvent(QWheelEvent *e) override;
	void paintEvent(QPaintEvent *e) override;
	void mouseMoveEvent(QMouseEvent *e) override;
	void mousePressEvent(QMouseEvent *e) override;
	void mouseReleaseEvent(QMouseEvent *e) override;
	void leaveEventHook(QEvent *e) override;
	void contextMenuEvent(QContextMenuEvent *e) override;

private:
	struct Area;
	struct Waiting;
	struct Pill {
		QString id;
		QString text;
	};

	void refresh();
	void refreshPills();
	void collect();
	[[nodiscard]] int areaAt(QPoint point) const;

	const not_null<Window::SessionController*> _controller;
	std::vector<Area> _areas;
	std::vector<Waiting> _waiting;
	std::vector<Pill> _pills;
	int _unread = 0;
	int _mentions = 0;
	int _suggestion = 0;
	int _offset = 0;
	int _maxOffset = 0;
	int _over = -1;
	int _pressed = -1;
	bool _revealed = false;
	rpl::lifetime _timerLifetime;

};

} // namespace Exd
