#pragma once

#include <QtCore/QObject>
#include <QtGui/QMouseEvent>
#include <QtGui/QContextMenuEvent>
#include <QtWidgets/QApplication>

namespace Extera {

class RightDouble final : public QObject {
public:
	~RightDouble() {
		uninstall();
	}

	void arm(QPoint global, Fn<void()> action, Fn<void()> close) {
		_pos = global;
		_action = std::move(action);
		_close = std::move(close);
		_until = crl::now() + std::clamp(
			QApplication::doubleClickInterval(),
			300,
			600);
		_swallowUntil = 0;
		install();
	}

	void disarm() {
		_action = nullptr;
		_close = nullptr;
		_until = 0;
	}

protected:
	bool eventFilter(QObject *object, QEvent *e) override {
		const auto now = crl::now();
		if (now > _until && now > _swallowUntil) {
			disarm();
			_swallowUntil = 0;
			uninstall();
			return false;
		}
		switch (e->type()) {
		case QEvent::MouseButtonPress:
		case QEvent::MouseButtonDblClick: {
			const auto m = static_cast<QMouseEvent*>(e);
			if (m->button() != Qt::RightButton) {
				disarm();
				return false;
			}
			if (!_action) {
				return (now <= _swallowUntil);
			}
			const auto delta = m->globalPosition().toPoint() - _pos;
			if (now > _until
				|| delta.manhattanLength() > style::ConvertScale(24)) {
				disarm();
				return false;
			}
			auto action = base::take(_action);
			auto close = base::take(_close);
			_until = 0;
			_swallowUntil = now + 1500;
			crl::on_main(this, [=] {
				if (close) {
					close();
				}
				if (action) {
					action();
				}
			});
			return true;
		}
		case QEvent::MouseButtonRelease: {
			const auto m = static_cast<QMouseEvent*>(e);
			return !_action
				&& (now <= _swallowUntil)
				&& (m->button() == Qt::RightButton);
		}
		case QEvent::ContextMenu: {
			const auto c = static_cast<QContextMenuEvent*>(e);
			if (!_action
				&& (now <= _swallowUntil)
				&& (c->reason() == QContextMenuEvent::Mouse)) {
				_swallowUntil = 0;
				return true;
			}
			return false;
		}
		default:
			return false;
		}
	}

private:
	void install() {
		if (!_installed) {
			_installed = true;
			qApp->installEventFilter(this);
		}
	}

	void uninstall() {
		if (_installed) {
			_installed = false;
			qApp->removeEventFilter(this);
		}
	}

	QPoint _pos;
	Fn<void()> _action;
	Fn<void()> _close;
	crl::time _until = 0;
	crl::time _swallowUntil = 0;
	bool _installed = false;

};

} // namespace Extera
