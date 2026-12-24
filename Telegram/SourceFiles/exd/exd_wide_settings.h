#pragma once

#include "base/timer.h"
#include "settings/settings_type.h"
#include "ui/effects/animations.h"
#include "ui/rp_widget.h"

class Painter;

namespace Ui {
class FlatLabel;
class LayerWidget;
class SettingsButton;
} // namespace Ui

namespace Window {
class SessionController;
} // namespace Window

namespace Exd::WideSettings {

[[nodiscard]] bool Enabled(not_null<Window::SessionController*> controller);
[[nodiscard]] QSize LayerSize(QSize parent);
[[nodiscard]] int SideWidth();
[[nodiscard]] int ListWidth();
[[nodiscard]] bool HasPreview(::Settings::Type type);

enum class Page {
	None,
	Plugins,
};

[[nodiscard]] Page TakePendingPage();
void OpenPage(not_null<Window::SessionController*> controller, Page page);
void SetPageHandler(
	not_null<QWidget*> owner,
	not_null<Window::SessionController*> controller,
	Fn<void(Page)> handler);
void FillPage(
	not_null<Ui::RpWidget*> root,
	not_null<Window::SessionController*> controller,
	Fn<void()> back);

void AddHelp(not_null<Ui::FlatLabel*> title, rpl::producer<QString> text);
void AddHelp(
	not_null<Ui::SettingsButton*> button,
	rpl::producer<QString> text);

// Intro
void ShowIntro(
	not_null<Window::SessionController*> controller,
	Fn<void()> done);
[[nodiscard]] bool ShowIntroIfNeeded(
	not_null<Window::SessionController*> controller,
	Fn<void()> done);

// Side
class Side final : public Ui::RpWidget {
public:
	Side(
		QWidget *parent,
		not_null<Window::SessionController*> controller,
		Fn<void(::Settings::Type)> show);

	void setCurrent(::Settings::Type type);

private:
	rpl::variable<::Settings::Type> _current;

};

// Preview
class Preview final : public Ui::RpWidget {
public:
	Preview(
		not_null<Ui::LayerWidget*> parent,
		not_null<Window::SessionController*> controller);
	~Preview();

	void watch(not_null<QWidget*> content);
	void refresh();
	void refreshNow();

protected:
	void paintEvent(QPaintEvent *e) override;
	void resizeEvent(QResizeEvent *e) override;
	bool eventFilter(QObject *object, QEvent *e) override;

private:
	struct Sample;

	void capture();
	void highlight(const QString &id);
	void createSample();
	void paintSample(Painter &p, QRect chat, int bottom);

	const not_null<Ui::LayerWidget*> _layer;
	const not_null<Window::SessionController*> _controller;
	QPointer<QWidget> _content;
	std::unique_ptr<Sample> _sample;
	QImage _image;
	QRect _list;
	QRect _chat;
	QRectF _spot;
	QString _id;
	Ui::Animations::Simple _spotShown;
	bool _capturing = false;
	bool _stale = false;
	bool _again = false;
	base::Timer _timer;
	base::Timer _soon;

};

// Cover
class Cover final : public Ui::RpWidget {
public:
	Cover(QWidget *parent, QPixmap image);

	void fade();

protected:
	void paintEvent(QPaintEvent *e) override;

private:
	QPixmap _image;
	Ui::Animations::Simple _shown;

};

} // namespace Exd::WideSettings
