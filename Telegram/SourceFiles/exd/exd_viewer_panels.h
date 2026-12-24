#pragma once

#include "ui/abstract_button.h"
#include "ui/effects/animations.h"
#include "ui/rp_widget.h"
#include "ui/style/style_core_types.h"

class PeerData;

namespace Exd::Viewer {

enum class Action {
	ZoomOut,
	ZoomReset,
	ZoomIn,
	Rotate,
	Recognize,
	Draw,
	Forward,
	Save,
	More,
	Back,
	Ahead,
	Profile,
	Message,
	Overview,
};

struct State {
	PeerData *peer = nullptr;
	QString name;
	QString date;
	QString counter;
	QString zoom;
	bool nameLink = false;
	bool dateLink = false;
	bool counterLink = false;
	bool tools = false;
	bool recognized = false;
	base::flat_set<Action> actions;
};

[[nodiscard]] bool Enabled();
[[nodiscard]] QColor PanelBg();
[[nodiscard]] int DockWidth();
[[nodiscard]] QString ActionText(Action action);
[[nodiscard]] const style::icon &ActionIcon(Action action);

class Button final : public Ui::AbstractButton {
public:
	Button(QWidget *parent, Action action, QSize size);

	void setAlpha(float64 alpha);
	void setText(const QString &text);
	void setChecked(bool checked);
	[[nodiscard]] Action action() const;

protected:
	void paintEvent(QPaintEvent *e) override;
	void onStateChanged(State was, StateChangeSource source) override;

private:
	const Action _action;
	QString _text;
	float64 _alpha = 1.;
	bool _checked = false;
	Ui::Animations::Simple _over;

};

class PlayButton final : public Ui::AbstractButton {
public:
	explicit PlayButton(QWidget *parent);

	void setPlaying(bool playing);

protected:
	void paintEvent(QPaintEvent *e) override;
	void onStateChanged(State was, StateChangeSource source) override;

private:
	bool _playing = false;
	Ui::Animations::Simple _shape;
	Ui::Animations::Simple _over;

};

class Panels final {
public:
	Panels(
		not_null<QWidget*> parent,
		Fn<void(Action)> callback,
		Fn<void()> activity);
	~Panels();

	void setState(State state);
	void clear();
	void setAlpha(float64 alpha);
	void setZoom(const QString &text);
	void setNav(bool left, bool right);
	void setNavOver(int side);
	void setGeometry(QSize outer, int top, bool titleOnRight);
	void raise();

	[[nodiscard]] int toolsTop() const;
	[[nodiscard]] int headerBottom() const;
	[[nodiscard]] bool hovered() const;
	[[nodiscard]] bool contains(QPoint point) const;
	[[nodiscard]] QRect geometryFor(Action action) const;

private:
	class Author;
	class Counter;
	class Tools;
	class Nav;

	void refresh();

	State _state;
	QSize _outer;
	int _top = 0;
	bool _titleOnRight = true;
	float64 _alpha = 1.;
	bool _shown = false;

	std::unique_ptr<Author> _author;
	std::unique_ptr<Counter> _counter;
	std::unique_ptr<Tools> _tools;
	std::unique_ptr<Nav> _left;
	std::unique_ptr<Nav> _right;
	bool _leftShown = false;
	bool _rightShown = false;

};

} // namespace Exd::Viewer
