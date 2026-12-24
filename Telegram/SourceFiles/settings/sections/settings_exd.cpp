#include "settings/sections/settings_exd.h"
#include "core/deep_links/deep_links_settings.h"
#include "ui/widgets/shadow.h"
#include "styles/style_chat_style.h"

#include <QtCore/QRegularExpression>

#include "ui/search_field_controller.h"

#include "core/application.h"
#include "core/click_handler_types.h"
#include "core/file_utilities.h"
#include "core/version.h"
#include "window/notifications_manager.h"
#include "exd/exd_chat_rules.h"
#include "exd/exd_app_icon.h"
#include "exd/exd_md3.h"
#include "ui/new_badges.h"
#include "ui/widgets/popup_menu.h"
#include "base/event_filter.h"
#include "exd/exd_ws_proxy.h"
#include "ui/style/style_core_font.h"
#include "core/core_settings.h"
#include "ui/boxes/choose_language_box.h"
#include "boxes/translate_box.h"
#include "boxes/download_path_box.h"
#include "exd/exd_config.h"
#include "exd/exd_inline_results.h"
#include "exd/exd_grouped_row.h"
#include "exd/exd_plugin_trust.h"
#include "exd/exd_badges.h"
#include "data/data_channel.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "api/api_common.h"
#include "apiwrap.h"
#include "base/call_delayed.h"
#include "history/history.h"
#include "info/profile/info_profile_emoji_status_panel.h"
#include "exd/exd_menu.h"
#include "history/view/media/history_view_sticker.h"
#include "ui/filter_icons.h"
#include "exd/exd_navigation.h"
#include "exd/exd_streamer.h"
#include "exd/exd_ai_chat.h"
#include "exd/exd_ai_topics.h"
#include "exd/exd_plugin_porter.h"
#include "base/timer.h"
#include "exd/exd_wide_box.h"
#include "exd/exd_wide_settings.h"
#include "exd/exd_icon_packs_ui.h"
#include "exd/exd_welcome.h"
#include "exd/exd_changelog.h"
#include "exd/exd_plugins_ui.h"
#include "window/window_controller.h"
#include "boxes/reactions_settings_box.h"
#include "exd/exd_plugins.h"
#include "exd/exd_update.h"
#include "lang/lang_keys.h"
#include "exd/exd_settings_sync.h"
#include "exd/exd_update_box.h"
#include "base/unixtime.h"
#include "main/main_session.h"
#include "main/main_session_settings.h"
#include "settings/sections/settings_main.h"
#include "settings/settings_builder.h"
#include "settings/settings_faq_suggestions.h"
#include "spellcheck/spellcheck_types.h"
#include "settings/settings_common.h"
#include "settings/settings_common_session.h"
#include "ui/basic_click_handlers.h"
#include "ui/boxes/confirm_box.h"
#include "ui/boxes/single_choice_box.h"
#include "ui/layers/generic_box.h"
#include "core/ui_integration.h"
#include "data/stickers/data_custom_emoji.h"
#include "ui/userpic_view.h"
#include "ui/painter.h"
#include "ui/effects/animations.h"
#include <QtGui/QClipboard>
#include <QtGui/QGuiApplication>
#include <QtSvg/QSvgRenderer>
#include "ui/widgets/fields/input_field.h"
#include "ui/wrap/vertical_layout_reorder.h"
#include "ui/painter.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/checkbox.h"
#include "ui/widgets/continuous_sliders.h"
#include "ui/widgets/labels.h"
#include "ui/wrap/padding_wrap.h"
#include "ui/wrap/slide_wrap.h"
#include "ui/wrap/vertical_layout.h"
#include "ui/text/text_utilities.h"
#include "ui/vertical_list.h"
#include "window/main_window.h"
#include "window/window_session_controller.h"
#include "styles/style_layers.h"
#include "ui/chat/chat_style_radius.h"
#include "styles/style_menu_icons.h"
#include "styles/style_settings.h"

#include <QtGui/QMouseEvent>
#include <QtGui/QPainterPath>
#include "styles/style_edit_peer_members.h"
#include "styles/style_boxes.h"
#include "styles/style_chat.h"

not_null<Ui::RpWidget*> AddInnerToggle(
	not_null<Ui::VerticalLayout*> container,
	const style::SettingsButton &st,
	std::vector<not_null<Ui::AbstractCheckView*>> innerCheckViews,
	not_null<Ui::SlideWrap<>*> wrap,
	rpl::producer<QString> buttonLabel,
	std::optional<QString> locked,
	Settings::IconDescriptor &&icon);

namespace Settings {
namespace {

void OpenPluginsEntry(
		not_null<Window::SessionController*> controller,
		Type section,
		const QString &id) {
	if (section == ExdPluginsEngineId()) {
		qApp->setProperty("exd_open_engine", true);
		controller->window().setHighlightControlId(id);
	}
	Exd::Plugins::ShowPluginsWindow(controller);
}

using namespace Builder;

using Phrase = tr::phrase<>;

[[nodiscard]] Exd::Config &Config() {
	return Exd::Config::Instance();
}

void AddToggle(
		SectionBuilder &builder,
		const QString &key,
		rpl::producer<QString> title,
		QStringList keywords = {},
		rpl::producer<QString> subtitle = nullptr,
		bool longSubtitle = false,
		const style::icon *icon = nullptr) {
	const auto wideHelp = subtitle
		&& builder.controller()
		&& Exd::WideSettings::Enabled(builder.controller());
	auto help = wideHelp ? base::take(subtitle) : nullptr;
	const auto withSubtitle = bool(subtitle);
	const auto &subtitleSt = icon
		? st::exdButtonWithSubtitleIcon
		: st::exdButtonWithSubtitle;
	const auto button = builder.addButton({
		.id = u"exd/"_q + key,
		.title = std::move(title),
		.st = (withSubtitle
			? &subtitleSt
			: icon
			? nullptr
			: &st::settingsButtonNoIcon),
		.icon = { icon },
		.toggled = rpl::single(Exd::Bool(key)),
		.keywords = std::move(keywords),
	});
	if (button && wideHelp) {
		Exd::WideSettings::AddHelp(button, std::move(help));
	}
	if (button && withSubtitle) {
		const auto label = Ui::CreateChild<Ui::FlatLabel>(
			button,
			std::move(subtitle),
			st::exdSubtitle);
		label->setAttribute(Qt::WA_TransparentForMouseEvents);
		const auto &st = subtitleSt;
		button->widthValue(
		) | rpl::on_next([=, &st](int width) {
			label->resizeToWidth(width
				- st.padding.left()
				- st.padding.right()
				- st.toggleSkip
				- st.toggle.diameter * 2);
			label->moveToLeft(
				st.padding.left(),
				st.padding.top() + st.height + st::exdSubtitleSkip);
			const auto extra = std::max(
				label->height() - st::exdSubtitle.style.font->height,
				0);
			auto padding = st.padding;
			padding.setBottom(padding.bottom() + extra);
			button->setPaddingOverride(padding);
		}, label->lifetime());
	}
	if (button) {
		const auto controller = builder.controller();
		button->toggledValue(
		) | rpl::on_next([=](bool value) {
			const auto changed = (Exd::Bool(key) != value);
			Config().setBool(key, value);
			static const auto restart = QStringList{
				u"hide_stories"_q,
				u"sender_mini_avatars"_q,
				u"local_premium"_q,
			};
			if (changed && controller && restart.contains(key)) {
				controller->show(Ui::MakeConfirmBox({
					.text = tr::lng_exd_restart_required(),
					.confirmed = [] { Core::Restart(); },
					.confirmText = tr::lng_exd_restart(),
				}));
			}
		}, button->lifetime());
	}
}

void AddIconToggle(
		SectionBuilder &builder,
		const QString &key,
		rpl::producer<QString> title,
		const style::icon &icon,
		QStringList keywords = {}) {
	AddToggle(
		builder,
		key,
		std::move(title),
		std::move(keywords),
		nullptr,
		false,
		&icon);
}

void AddChoice(
		SectionBuilder &builder,
		const QString &key,
		const Phrase &title,
		std::vector<const Phrase*> options,
		QStringList keywords = {},
		Fn<void(QPainter&, QRect, int)> paintOption = nullptr,
		const style::icon *icon = nullptr,
		rpl::producer<bool> shown = nullptr) {
	const auto controller = builder.controller();
	const auto optionText = [=](int index) {
		return (index >= 0 && index < int(options.size()))
			? (*options[index])(tr::now)
			: QString();
	};
	builder.addButton({
		.id = u"exd/"_q + key,
		.title = title(),
		.st = icon ? nullptr : &st::settingsButtonNoIcon,
		.icon = { icon },
		.label = Config().intChanges(key) | rpl::map(optionText),
		.onClick = [=] {
			auto texts = std::vector<QString>();
			for (auto i = 0; i != int(options.size()); ++i) {
				texts.push_back(optionText(i));
			}
			Exd::Plugins::ShowBoxInPluginsWindow(controller, Box([=](not_null<Ui::GenericBox*> box) {
				SingleChoiceBox(box, {
					.title = title(),
					.options = texts,
					.initialSelection = Exd::Int(key),
					.callback = [=](int index) {
						const auto tail = u"_llm_provider"_q;
						if (key.endsWith(tail) && Exd::Int(key) != index) {
							Config().setString(
								key.chopped(tail.size()) + u"_llm_endpoint"_q,
								QString());
						}
						Config().setInt(key, index);
					},
				});
				if (!paintOption) {
					return;
				}
				const auto layout = box->verticalLayout();
				auto index = 0;
				for (auto i = 0; i != layout->count(); ++i) {
					const auto radio = dynamic_cast<Ui::Radiobutton*>(
						layout->widgetAt(i).get());
					if (!radio) {
						continue;
					}
					const auto value = index++;
					const auto preview = Ui::CreateChild<Ui::RpWidget>(
						layout.get());
					preview->setAttribute(Qt::WA_TransparentForMouseEvents);
					rpl::combine(
						radio->geometryValue(),
						layout->widthValue()
					) | rpl::on_next([=](QRect geometry, int outer) {
						const auto width = style::ConvertScale(120);
						preview->setGeometry(
							outer - st::boxPadding.right() - width,
							geometry.y(),
							width,
							geometry.height());
						preview->raise();
					}, preview->lifetime());
					preview->paintRequest(
					) | rpl::on_next([=] {
						auto p = QPainter(preview);
						paintOption(p, preview->rect(), value);
					}, preview->lifetime());
					preview->show();
				}
			}));
		},
		.keywords = std::move(keywords),
		.shown = std::move(shown),
	});
}

void AddValueChoice(
		SectionBuilder &builder,
		const QString &key,
		const Phrase &title,
		std::vector<int> values,
		Fn<QString(int)> text,
		QStringList keywords = {}) {
	const auto controller = builder.controller();
	builder.addButton({
		.id = u"exd/"_q + key,
		.title = title(),
		.st = &st::settingsButtonNoIcon,
		.label = Config().intChanges(key) | rpl::map(text),
		.onClick = [=] {
			auto texts = std::vector<QString>();
			auto selected = 0;
			const auto current = Exd::Int(key);
			for (auto i = 0; i != int(values.size()); ++i) {
				texts.push_back(text(values[i]));
				if (values[i] == current) {
					selected = i;
				}
			}
			controller->show(Box([=](not_null<Ui::GenericBox*> box) {
				SingleChoiceBox(box, {
					.title = title(),
					.options = texts,
					.initialSelection = selected,
					.callback = [=](int index) {
						Config().setInt(key, values[index]);
					},
				});
			}));
		},
		.keywords = std::move(keywords),
	});
}

void AddLink(
		SectionBuilder &builder,
		const QString &id,
		rpl::producer<QString> title,
		const QString &label,
		const QString &url,
		IconDescriptor icon) {
	builder.addButton({
		.id = u"exd/"_q + id,
		.title = std::move(title),
		.icon = std::move(icon),
		.label = rpl::single(label),
		.onClick = [=] { UrlClickHandler::Open(url); },
	});
}

class SliderPopup final {
public:
	SliderPopup(
		not_null<QWidget*> slider,
		std::vector<int> values,
		Fn<QSize(int)> size,
		Fn<void(QPainter&, QRect, int)> paint)
	: _slider(slider)
	, _size(std::move(size))
	, _paint(std::move(paint)) {
		for (const auto value : values) {
			_maxSize = _maxSize.expandedTo(_size(value));
		}
	}

	void show(int value) {
		_value = value;
		ensureWidget();
		const auto target = outerFor(_size(value));
		if (!_shown) {
			_from = _to = target;
			_resize.stop();
		} else if (target != _to) {
			_from = currentOuter();
			_to = target;
			_resize.start(
				[=] { reposition(); _widget->update(); },
				0.,
				1.,
				st::slideWrapDuration,
				anim::easeOutCubic);
		}
		reposition();
		_widget->show();
		_widget->raise();
		_widget->update();
		if (!_shown) {
			_shown = true;
			_animation.start(
				[=] { _widget->update(); },
				0.,
				1.,
				st::slideWrapDuration);
		}
	}

	void hide() {
		if (!_shown || !_widget) {
			return;
		}
		_shown = false;
		_animation.start([=] {
			_widget->update();
			if (!_shown && !_animation.animating()) {
				_widget->hide();
			}
		}, 1., 0., st::slideWrapDuration);
	}

private:
	void ensureWidget() {
		if (_widget && _widget->parentWidget() == _slider->window()) {
			return;
		}
		_widget = std::make_unique<Ui::RpWidget>(_slider->window());
		_widget->setAttribute(Qt::WA_TransparentForMouseEvents);
		_widget->paintRequest() | rpl::on_next([=] {
			paintPopup();
		}, _widget->lifetime());
	}

	[[nodiscard]] QSize outerFor(QSize content) const {
		const auto shadow = st::boxRoundShadow.extend;
		const auto pad = style::ConvertScale(12);
		return QSize(
			content.width() + 2 * pad + shadow.left() + shadow.right(),
			content.height() + 2 * pad + shadow.top() + shadow.bottom());
	}

	[[nodiscard]] QSize currentOuter() const {
		const auto progress = _resize.value(1.);
		return QSize(
			anim::interpolate(_from.width(), _to.width(), progress),
			anim::interpolate(_from.height(), _to.height(), progress));
	}

	void reposition() {
		const auto outer = currentOuter();
		const auto window = _widget->parentWidget();
		const auto anchor = _slider->mapTo(
			window,
			QPoint(_slider->width() / 2, 0));
		const auto gap = style::ConvertScale(8);
		const auto left = std::clamp(
			anchor.x() - outer.width() / 2,
			0,
			std::max(window->width() - outer.width(), 0));
		auto top = anchor.y() - outer.height() - gap;
		if (top < 0) {
			top = anchor.y() + _slider->height() + gap;
		}
		top = std::clamp(
			top,
			0,
			std::max(window->height() - outer.height(), 0));
		_widget->setGeometry(left, top, outer.width(), outer.height());
	}

	void paintPopup() {
		auto p = QPainter(_widget.get());
		p.setOpacity(_animation.value(_shown ? 1. : 0.));
		const auto inner = _widget->rect().marginsRemoved(
			st::boxRoundShadow.extend);
		Ui::Shadow::paint(p, inner, _widget->width(), st::boxRoundShadow);
		auto hq = PainterHighQualityEnabler(p);
		p.setPen(Qt::NoPen);
		p.setBrush(st::boxBg);
		p.drawRoundedRect(inner, st::boxRadius, st::boxRadius);
		const auto size = _size(_value);
		const auto content = QRect(
			inner.x() + (inner.width() - size.width()) / 2,
			inner.y() + (inner.height() - size.height()) / 2,
			size.width(),
			size.height());
		auto clip = QPainterPath();
		clip.addRoundedRect(QRectF(inner), st::boxRadius, st::boxRadius);
		p.setClipPath(clip);
		_paint(p, content, _value);
	}

	not_null<QWidget*> _slider;
	Fn<QSize(int)> _size;
	Fn<void(QPainter&, QRect, int)> _paint;
	std::unique_ptr<Ui::RpWidget> _widget;
	Ui::Animations::Simple _animation;
	Ui::Animations::Simple _resize;
	QSize _from;
	QSize _to;
	QSize _maxSize;
	int _value = 0;
	bool _shown = false;

};

void AddSlider(
		SectionBuilder &builder,
		const QString &key,
		const Phrase &title,
		std::vector<int> values,
		std::vector<const Phrase*> captions,
		Fn<QString(int)> text,
		bool withTitle = true,
		Fn<QSize(int)> previewSize = nullptr,
		Fn<void(QPainter&, QRect, int)> previewPaint = nullptr) {
	const auto controller = builder.controller();
	if (withTitle) {
		builder.add([=](const WidgetContext &ctx) {
			return SectionBuilder::WidgetToAdd{
				.widget = object_ptr<Ui::FlatLabel>(
					ctx.container,
					title(),
					st::defaultSubsectionTitle),
				.margin = st::defaultSubsectionTitlePadding,
			};
		});
	}
	builder.addControl({
		.factory = [=](not_null<Ui::VerticalLayout*> container) {
			auto result = object_ptr<Ui::VerticalLayout>(container);
			const auto raw = result.data();
			Ui::SetupGroupedRowBackground(raw);
			auto labelWidth = 0;
			for (const auto value : values) {
				labelWidth = std::max(
					labelWidth,
					st::settingsScaleLabel.style.font->width(text(value)));
			}
			const auto skip = st::normalFont->spacew * 2;
			auto sliderWithLabel = MakeSliderWithLabel(
				raw,
				st::settingsScale,
				st::settingsScaleLabel,
				skip,
				labelWidth,
				true);
			raw->add(
				std::move(sliderWithLabel.widget),
				st::settingsBigScalePadding);
			const auto slider = sliderWithLabel.slider;
			const auto label = sliderWithLabel.label;
			slider->setMaterialStyle(Exd::Bool(u"md3_sliders"_q));

			const auto current = Exd::Int(key);
			auto index = 0;
			for (auto i = 0; i != int(values.size()); ++i) {
				if (std::abs(values[i] - current)
					< std::abs(values[index] - current)) {
					index = i;
				}
			}
			label->setText(text(values[index]));
			const auto applied = raw->lifetime().make_state<int>(current);
			const auto popup = previewPaint
				? raw->lifetime().make_state<SliderPopup>(
					slider,
					values,
					previewSize,
					previewPaint)
				: nullptr;
			slider->setPseudoDiscrete(
				int(values.size()),
				[=](int i) { return values[i]; },
				values[index],
				[=](int value) {
					label->setText(text(value));
					if (popup) {
						popup->show(value);
					} else {
						Config().setInt(key, value);
					}
				},
				[=](int value) {
					label->setText(text(value));
					Config().setInt(key, value);
					if (popup) {
						popup->hide();
					}
					static const auto restart = QStringList{
						u"bubble_radius"_q,
						u"download_boost"_q,
					};
					if (value != *applied
						&& controller
						&& restart.contains(key)) {
						*applied = value;
						controller->show(Ui::MakeConfirmBox({
							.text = tr::lng_exd_restart_required(),
							.confirmed = [] { Core::Restart(); },
							.confirmText = tr::lng_exd_restart(),
						}));
					}
				});

			const auto padding = st::settingsBigScalePadding;
			const auto row = raw->add(
				object_ptr<Ui::FixedHeightWidget>(
					raw,
					st::slowmodeLabel.font->height),
				QMargins(
					padding.left(),
					0,
					padding.right() + labelWidth + skip,
					padding.bottom()));
			const auto count = int(captions.size());
			for (auto i = 0; i != count; ++i) {
				const auto caption = Ui::CreateChild<Ui::LabelSimple>(
					row,
					st::slowmodeLabel,
					(*captions[i])(tr::now));
				rpl::combine(
					row->widthValue(),
					caption->widthValue()
				) | rpl::on_next([=](int outer, int inner) {
					const auto seek = st::settingsScale.seekSize.width();
					const auto available = outer - seek;
					const auto center = (count > 1)
						? (seek / 2 + available * i / (count - 1))
						: (outer / 2);
					const auto left = (i == 0)
						? 0
						: (i == count - 1)
						? (outer - inner)
						: (center - inner / 2);
					caption->moveToLeft(left, 0, outer);
				}, caption->lifetime());
			}
			return result;
		},
		.id = u"exd/"_q + key,
		.title = title(),
	});
}

struct GroupEntry {
	QString key;
	const Phrase *title = nullptr;
};

void AddSwitchGroup(
		SectionBuilder &builder,
		const QString &id,
		const Phrase &title,
		std::vector<GroupEntry> entries) {
	builder.addControl({
		.factory = [=](not_null<Ui::VerticalLayout*> container) {
			auto result = object_ptr<Ui::VerticalLayout>(container);
			const auto raw = result.data();
			auto wrap = object_ptr<Ui::SlideWrap<Ui::VerticalLayout>>(
				raw,
				object_ptr<Ui::VerticalLayout>(raw));
			const auto inner = wrap->entity();
			auto checks = std::vector<not_null<Ui::AbstractCheckView*>>();
			for (const auto &entry : entries) {
				const auto checkbox = inner->add(
					object_ptr<Ui::Checkbox>(
						inner,
						(*entry.title)(tr::now),
						Exd::Bool(entry.key),
						st::settingsCheckbox),
					st::settingsButtonNoIcon.padding);
				Ui::SetupGroupedRowBackground(
					checkbox,
					st::settingsButtonNoIcon.padding);
				const auto button = Ui::CreateChild<Ui::RippleButton>(
					inner,
					st::defaultRippleAnimation);
				button->stackUnder(checkbox);
				rpl::combine(
					inner->widthValue(),
					checkbox->geometryValue()
				) | rpl::on_next([=](int w, const QRect &r) {
					button->setGeometry(0, r.y(), w, r.height());
				}, button->lifetime());
				checkbox->setAttribute(Qt::WA_TransparentForMouseEvents);
				const auto view = checkbox->checkView();
				button->setClickedCallback([=] {
					view->setChecked(!view->checked(), anim::type::normal);
				});
				const auto key = entry.key;
				view->checkedChanges(
				) | rpl::on_next([=](bool checked) {
					Config().setBool(key, checked);
				}, checkbox->lifetime());
				checks.push_back(view);
			}
			const auto wrapRaw = wrap.data();
			wrapRaw->hide(anim::type::instant);
			AddInnerToggle(
				raw,
				st::settingsButtonNoIcon,
				std::move(checks),
				wrapRaw,
				title(),
				std::nullopt,
				{});
			raw->add(std::move(wrap));
			return result;
		},
		.id = u"exd/"_q + id,
		.title = title(),
	});
}

[[nodiscard]] style::margins PreviewMargin() {
	return style::Md3Grouped()
		? style::margins()
		: st::exdPreviewPadding;
}

QRect PaintPreviewCard(QPainter &p, not_null<Ui::RpWidget*> widget) {
	if (style::Md3Grouped()) {
		widget->setProperty("md3GroupedRow", true);
		Ui::PaintGroupedRow(p, widget, st::windowBg->c, false);
		const auto inset = style::ConvertScale(10);
		return widget->rect().marginsRemoved({ inset, 0, inset, 0 });
	}
	const auto frame = widget->rect();
	p.setBrush(st::boxDividerBg);
	const auto radius = st::exdCardRadius;
	p.drawRoundedRect(frame, radius, radius);
	return frame;
}

void AddPreview(
		SectionBuilder &builder,
		const QString &key,
		int height,
		Fn<void(QPainter&, QRect, int)> paint,
		Fn<int()> heightValue = nullptr) {
	builder.add([=](const WidgetContext &ctx) {
		auto result = object_ptr<Ui::FixedHeightWidget>(
			ctx.container,
			heightValue ? heightValue() : height);
		const auto raw = result.data();
		if (style::Md3Grouped()) {
			raw->setProperty("md3GroupedRow", true);
		}
		raw->paintRequest(
		) | rpl::on_next([=] {
			auto p = QPainter(raw);
			auto hq = PainterHighQualityEnabler(p);
			p.setPen(Qt::NoPen);
			const auto frame = PaintPreviewCard(p, raw);
			paint(p, frame, Exd::Int(key));
		}, raw->lifetime());
		Config().intChanges(
			key
		) | rpl::on_next([=] {
			if (heightValue) {
				raw->resize(raw->width(), heightValue());
			}
			raw->update();
		}, raw->lifetime());
		return SectionBuilder::WidgetToAdd{
			.widget = std::move(result),
			.margin = PreviewMargin(),
		};
	});
}

void PaintAvatarPreview(QPainter &p, QRect frame, int corners) {
	const auto size = st::exdPreviewAvatar;
	const auto left = frame.x() + st::exdPreviewSkip;
	const auto top = frame.y() + (frame.height() - size) / 2;
	const auto radius = size * std::clamp(corners, 0, 28) / 56.;
	p.setBrush(st::windowSubTextFg);
	p.setOpacity(0.5);
	p.drawRoundedRect(QRectF(left, top, size, size), radius, radius);
	const auto line = st::exdPreviewLine;
	const auto textLeft = left + size + st::exdPreviewSkip;
	const auto available = frame.right() - textLeft - st::exdPreviewSkip;
	p.setOpacity(0.3);
	p.drawRoundedRect(
		QRectF(textLeft, top + size / 4. - line / 2., available * 0.45, line),
		line / 2.,
		line / 2.);
	p.drawRoundedRect(
		QRectF(textLeft, top + size * 3 / 4. - line / 2., available * 0.8, line),
		line / 2.,
		line / 2.);
	p.setOpacity(1.);
}

void AddLivePreview(
		SectionBuilder &builder,
		Fn<int()> height,
		Fn<void(QPainter&, QRect)> paint,
		std::vector<QString> keys) {
	builder.add([=](const WidgetContext &ctx) {
		auto result = object_ptr<Ui::FixedHeightWidget>(
			ctx.container,
			height());
		const auto raw = result.data();
		if (style::Md3Grouped()) {
			raw->setProperty("md3GroupedRow", true);
		}
		raw->paintRequest(
		) | rpl::on_next([=] {
			auto p = QPainter(raw);
			auto hq = PainterHighQualityEnabler(p);
			p.setPen(Qt::NoPen);
			const auto frame = PaintPreviewCard(p, raw);
			paint(p, frame);
		}, raw->lifetime());
		Config().changes(
		) | rpl::filter([=](const QString &key) {
			return ranges::contains(keys, key);
		}) | rpl::on_next([=] {
			raw->resize(raw->width(), height());
			raw->update();
		}, raw->lifetime());
		return SectionBuilder::WidgetToAdd{
			.widget = std::move(result),
			.margin = PreviewMargin(),
		};
	});
}

void PaintTextBars(
		QPainter &p,
		QRectF rect,
		const style::color &color,
		int lines) {
	const auto line = st::exdPreviewLine / 2.;
	const auto gap = (rect.height() - lines * line) / (lines + 1);
	p.setBrush(color);
	for (auto i = 0; i != lines; ++i) {
		const auto width = rect.width() * ((i + 1 == lines) ? 0.55 : 0.9);
		p.drawRoundedRect(
			QRectF(rect.x(), rect.y() + gap + i * (line + gap), width, line),
			line / 2.,
			line / 2.);
	}
}

void PaintBubbleRadiusPreview(QPainter &p, QRect frame, int value) {
	const auto large = (value >= Ui::kExdBubbleRadiusDefault)
		? double(st::bubbleRadiusLarge)
		: double(std::max(1, style::ConvertScale(std::max(value, 0))));
	const auto small = std::min(double(st::bubbleRadiusSmall), large);
	const auto skip = st::exdPreviewSkip;
	const auto gap = double(st::msgMargin.bottom() + st::msgMarginTopAttached);
	const auto height = (frame.height() - skip * 2 - gap) / 2.;
	const auto paint = [&](
			QRectF rect,
			double tl,
			double tr,
			double br,
			double bl,
			const style::color &color,
			double opacity) {
		auto path = QPainterPath();
		path.moveTo(rect.left() + tl, rect.top());
		path.lineTo(rect.right() - tr, rect.top());
		path.arcTo(
			QRectF(rect.right() - 2 * tr, rect.top(), 2 * tr, 2 * tr),
			90.,
			-90.);
		path.lineTo(rect.right(), rect.bottom() - br);
		path.arcTo(
			QRectF(rect.right() - 2 * br, rect.bottom() - 2 * br, 2 * br, 2 * br),
			0.,
			-90.);
		path.lineTo(rect.left() + bl, rect.bottom());
		path.arcTo(
			QRectF(rect.left(), rect.bottom() - 2 * bl, 2 * bl, 2 * bl),
			270.,
			-90.);
		path.lineTo(rect.left(), rect.top() + tl);
		path.arcTo(
			QRectF(rect.left(), rect.top(), 2 * tl, 2 * tl),
			180.,
			-90.);
		path.closeSubpath();
		p.setPen(Qt::NoPen);
		p.setBrush(color);
		p.setOpacity(opacity);
		p.drawPath(path);
		p.setOpacity(0.5);
		PaintTextBars(
			p,
			rect.marginsRemoved({ 12., 6., 12., 6. }),
			st::windowFg,
			1);
		p.setOpacity(1.);
	};
	const auto top = frame.y() + skip;
	const auto inLeft = frame.x() + skip;
	paint(
		QRectF(inLeft, top, frame.width() * 0.5, height),
		large,
		large,
		large,
		small,
		st::windowSubTextFg,
		0.3);
	paint(
		QRectF(inLeft, top + height + gap, frame.width() * 0.36, height),
		small,
		large,
		large,
		large,
		st::windowSubTextFg,
		0.3);
	const auto outWidth = frame.width() * 0.42;
	paint(
		QRectF(
			frame.x() + frame.width() - skip - outWidth,
			top + (height + gap) / 2.,
			outWidth,
			height),
		large,
		large,
		large,
		large,
		st::windowActiveTextFg,
		0.45);
}

void PaintLastSeenPreview(QPainter &p, QRect frame) {
	const auto skip = st::exdPreviewSkip;
	const auto size = st::exdPreviewAvatar;
	const auto top = frame.y() + (frame.height() - size) / 2;
	p.setPen(Qt::NoPen);
	p.setBrush(st::activeButtonBg);
	p.drawEllipse(QRect(frame.x() + skip, top, size, size));
	const auto left = frame.x() + skip * 2 + size;
	PaintTextBars(
		p,
		QRectF(left, top, frame.width() * 0.3, size / 2.),
		st::windowFg,
		1);
	const auto text = Exd::Bool(u"relative_last_seen"_q)
		? tr::lng_status_lastseen_minutes(tr::now, lt_count, 5)
		: tr::lng_status_lastseen_today(
			tr::now,
			lt_time,
			QLocale().toString(
				QTime::currentTime().addSecs(-300),
				QLocale::ShortFormat));
	p.setPen(st::windowSubTextFg);
	p.setFont(st::normalFont);
	p.drawText(
		QRect(left, top + size / 2, frame.width() - left, size / 2),
		Qt::AlignLeft | Qt::AlignVCenter,
		text);
}

void PaintFolderTabsPreview(QPainter &p, QRect frame) {
	const auto style = Exd::Int(u"folder_title_style"_q);
	struct Tab {
		Ui::FilterIcon icon;
		QString title;
	};
	const auto tabs = std::vector<Tab>{
		{ Ui::FilterIcon::All, tr::lng_filters_all(tr::now) },
		{ Ui::FilterIcon::Groups, tr::lng_filters_type_groups(tr::now) },
		{ Ui::FilterIcon::Channels, tr::lng_filters_type_channels(tr::now) },
	};
	const auto skip = st::exdPreviewSkip;
	const auto &font = st::semiboldFont;
	const auto count = int(tabs.size());
	const auto column = (frame.width() - 2 * skip) / count;
	const auto center = frame.y() + frame.height() / 2;
	const auto showIcon = (style != 1);
	const auto showText = (style != 2);
	for (auto i = 0; i != count; ++i) {
		const auto &tab = tabs[i];
		const auto active = (i == 0);
		const auto &icons = Ui::LookupFilterIcon(tab.icon);
		const auto icon = active ? icons.active : icons.normal;
		const auto iconWidth = showIcon ? icon->width() : 0;
		const auto gap = (showIcon && showText) ? skip / 2 : 0;
		const auto room = std::max(column - iconWidth - gap - skip, 0);
		const auto title = showText
			? font->elided(tab.title, room)
			: QString();
		const auto textWidth = showText ? font->width(title) : 0;
		const auto width = iconWidth + gap + textWidth;
		const auto left = frame.x() + skip + column * i + (column - width) / 2;
		auto x = left;
		if (showIcon) {
			icon->paint(
				p,
				x,
				center - icon->height() / 2,
				frame.width(),
				active ? st::activeButtonBg->c : st::windowSubTextFg->c);
			x += iconWidth + gap;
		}
		if (showText) {
			p.setFont(font);
			p.setPen(active ? st::activeButtonBg : st::windowSubTextFg);
			p.drawText(
				QRect(x, frame.y(), textWidth, frame.height()),
				Qt::AlignVCenter,
				title);
		}
		if (active) {
			p.setPen(Qt::NoPen);
			p.setBrush(st::activeButtonBg);
			const auto line = st::lineWidth * 3;
			p.drawRoundedRect(
				QRect(left, frame.bottom() - line - skip / 2, width, line),
				line / 2.,
				line / 2.);
		}
	}
}


[[nodiscard]] int RoundPreviewSide(int mode) {
	return (mode == 1)
		? style::ConvertScale(320)
		: (mode == 2)
		? style::ConvertScale(400)
		: int(st::maxVideoMessageSize);
}

[[nodiscard]] QSize RoundPopupSize(int mode) {
	const auto skip = st::exdPreviewSkip;
	const auto side = RoundPreviewSide(mode);
	const auto &font = st::msgDateFont;
	const auto time = QLocale().toString(QTime(12, 30), QLocale::ShortFormat);
	const auto timeWidth = font->width(time) + style::ConvertScale(7) * 2;
	return QSize(
		skip + timeWidth + skip / 2 + side + skip,
		side + skip * 2);
}

[[nodiscard]] int StickerPreviewSide(int value) {
	return std::clamp(
		int(st::maxStickerSize) * value / 14,
		style::ConvertScale(50),
		style::ConvertScale(512));
}

[[nodiscard]] QSize StickerPopupSize(int value) {
	const auto skip = st::exdPreviewSkip;
	const auto side = StickerPreviewSide(value);
	return QSize(
		std::max(side * 2 + skip * 3, style::ConvertScale(260)),
		side + st::exdPreviewBubble + skip * 3);
}


void PaintRoundPreview(QPainter &p, QRect frame, int mode) {
	static const auto image = QImage(u":/gui/art/exd_round_preview.jpg"_q);
	const auto skip = st::exdPreviewSkip;
	const auto side = RoundPreviewSide(mode);
	const auto circle = QRect(
		frame.x() + frame.width() - skip - side,
		frame.y() + skip,
		side,
		side);
	auto hq = PainterHighQualityEnabler(p);
	{
		auto path = QPainterPath();
		path.addEllipse(circle);
		p.save();
		p.setClipPath(path);
		p.drawImage(circle, image);
		p.restore();
	}
	const auto line = std::max(style::ConvertScale(3), 2);
	auto pen = QPen(QColor(255, 255, 255, 220), line);
	pen.setCapStyle(Qt::RoundCap);
	p.setPen(pen);
	p.setBrush(Qt::NoBrush);
	const auto arc = QRectF(circle).marginsRemoved(
		{ line * 1.5, line * 1.5, line * 1.5, line * 1.5 });
	p.drawArc(arc, 90 * 16, -130 * 16);
	p.setPen(Qt::NoPen);

	const auto &font = st::msgDateFont;
	const auto padding = style::ConvertScale(7);
	const auto gap = style::ConvertScale(4);
	const auto &mute = st::historyVideoMessageMute;
	const auto label = u"0:12"_q;
	const auto dot = style::ConvertScale(4);
	const auto height = std::max(font->height, mute.height()) + 4;
	const auto width = padding
		+ font->width(label)
		+ gap + dot
		+ gap + mute.width()
		+ padding;
	const auto pill = QRect(
		circle.x(),
		circle.y() + circle.height() - height,
		width,
		height);
	p.setBrush(st::msgServiceBg);
	p.drawRoundedRect(pill, height / 2., height / 2.);
	p.setPen(st::msgServiceFg);
	p.setFont(font);
	auto x = pill.x() + padding;
	p.drawText(
		QRect(x, pill.y(), font->width(label), pill.height()),
		Qt::AlignCenter,
		label);
	x += font->width(label) + gap;
	p.setPen(Qt::NoPen);
	p.setBrush(st::msgServiceFg);
	p.drawEllipse(QRect(x, pill.y() + (pill.height() - dot) / 2, dot, dot));
	x += dot + gap;
	mute.paint(
		p,
		x,
		pill.y() + (pill.height() - mute.height()) / 2,
		frame.width(),
		st::msgServiceFg->c);

	const auto time = QLocale().toString(QTime(12, 30), QLocale::ShortFormat);
	const auto timeWidth = font->width(time) + padding * 2;
	const auto timeRect = QRect(
		circle.x() - timeWidth - skip / 2,
		circle.y() + circle.height() - height,
		timeWidth,
		height);
	p.setBrush(st::msgServiceBg);
	p.drawRoundedRect(timeRect, height / 2., height / 2.);
	p.setPen(st::msgServiceFg);
	p.drawText(timeRect, Qt::AlignCenter, time);
	p.setPen(Qt::NoPen);
}

void PaintStickerPreview(QPainter &p, QRect frame, int value) {
	static const auto image = QImage(u":/gui/art/exdesktop.png"_q);
	const auto skip = st::exdPreviewSkip;
	const auto side = StickerPreviewSide(value);
	const auto bubble = QRectF(
		frame.x() + skip,
		frame.y() + skip,
		frame.width() * 0.5,
		st::exdPreviewBubble);
	p.setPen(Qt::NoPen);
	p.setBrush(st::msgInBg);
	p.drawRoundedRect(bubble, st::bubbleRadiusLarge, st::bubbleRadiusLarge);
	PaintTextBars(
		p,
		bubble.marginsRemoved({ 12., 6., 12., 6. }),
		st::msgInDateFg,
		2);
	const auto sticker = QRect(
		frame.x() + frame.width() - skip - side,
		frame.y() + frame.height() - skip - side,
		side,
		side);
	p.drawImage(sticker, image);
	const auto timeMode = Exd::Int(u"sticker_time"_q);
	if (timeMode != 2) {
		const auto time = QLocale().toString(
			QTime::currentTime(),
			QLocale::ShortFormat);
		const auto &font = st::msgDateFont;
		const auto width = font->width(time) + skip;
		const auto height = font->height + 4;
		const auto rect = (timeMode == 1)
			? QRect(
				sticker.x() - width - skip / 2,
				sticker.bottom() - height,
				width,
				height)
			: QRect(
				sticker.right() - width - 4,
				sticker.bottom() - height - 4,
				width,
				height);
		p.setBrush(st::msgServiceBg);
		p.drawRoundedRect(rect, height / 2., height / 2.);
		p.setPen(st::msgServiceFg);
		p.setFont(font);
		p.drawText(rect, Qt::AlignCenter, time);
		p.setPen(Qt::NoPen);
	}
}

void PaintGesturesPreview(
		QPainter &p,
		QRect frame,
		const std::vector<const Phrase*> &actions) {
	const auto skip = st::exdPreviewSkip;
	const auto height = st::exdPreviewBubble;
	const auto width = frame.width() * 0.5;
	const auto &font = st::normalFont;
	const auto paintBubble = [&](bool out, int top, int action) {
		const auto x = out
			? (frame.x() + frame.width() - skip - width)
			: (frame.x() + skip);
		const auto bubble = QRectF(x, top, width, height);
		p.setPen(Qt::NoPen);
		p.setBrush(out ? st::msgOutBg : st::msgInBg);
		p.drawRoundedRect(
			bubble,
			st::bubbleRadiusLarge,
			st::bubbleRadiusLarge);
		PaintTextBars(
			p,
			bubble.marginsRemoved({ 12., 6., 12., 6. }),
			out ? st::msgOutDateFg : st::msgInDateFg,
			2);
		const auto index = std::clamp(action, 0, int(actions.size()) - 1);
		const auto label = (*actions[index])(tr::now);
		const auto labelWidth = font->width(label) + skip;
		const auto labelHeight = font->height + 6;
		const auto labelRect = QRect(
			out
				? int(bubble.x() - labelWidth - skip / 2)
				: int(bubble.right() + skip / 2),
			int(bubble.y() + (height - labelHeight) / 2),
			labelWidth,
			labelHeight);
		p.setBrush(st::activeButtonBg);
		p.drawRoundedRect(labelRect, labelHeight / 2., labelHeight / 2.);
		p.setPen(st::activeButtonFg);
		p.setFont(font);
		p.drawText(labelRect, Qt::AlignCenter, label);
	};
	paintBubble(
		false,
		frame.y() + skip,
		Exd::Int(u"double_click_incoming"_q));
	paintBubble(
		true,
		frame.y() + skip * 2 + height,
		Exd::Int(u"double_click_outgoing"_q));
}

void AddBetaBadge(
		not_null<Ui::RpWidget*> button,
		rpl::producer<QString> text,
		const style::SettingsButton &st) {
	const auto badge = Ui::NewBadge::CreateNewBadge(
		button,
		tr::lng_exd_beta());
	rpl::combine(
		std::move(text),
		button->widthValue()
	) | rpl::on_next([=, &st](const QString &text, int width) {
		const auto left = st.padding.left()
			+ st.style.font->width(text)
			+ st.style.font->spacew;
		badge->setVisible(width - left - st.padding.right() >= badge->width());
		badge->moveToLeft(
			left,
			st.padding.top()
				+ st.style.font->ascent
				- st::settingsPremiumNewBadge.style.font->ascent
				- st::settingsPremiumNewBadgePadding.top(),
			width);
	}, badge->lifetime());
}

[[nodiscard]] not_null<Ui::RpWidget*> CreateMarqueeLabel(
		not_null<QWidget*> parent,
		not_null<Main::Session*> session,
		const style::FlatLabel &st,
		TextWithEntities text) {
	struct State {
		Ui::Text::String text;
		Ui::Animations::Basic animation;
		crl::time started = 0;
	};
	const auto result = Ui::CreateChild<Ui::RpWidget>(parent.get());
	const auto state = result->lifetime().make_state<State>();
	state->text.setMarkedText(
		st.style,
		text,
		kMarkupTextOptions,
		Core::TextContext({
			.session = session,
			.repaint = [=] { result->update(); },
		}));
	result->resize(result->width(), st.style.font->height);
	state->animation.init([=](crl::time) {
		result->update();
	});
	result->setAttribute(Qt::WA_TransparentForMouseEvents);
	result->paintRequest() | rpl::on_next([=] {
		auto p = Painter(result);
		const auto width = result->width();
		const auto full = state->text.maxWidth();
		const auto now = crl::now();
		p.setPen(st.textFg);
		if (full <= width) {
			state->animation.stop();
			state->text.draw(p, {
				.position = QPoint(0, 0),
				.availableWidth = width,
				.now = now,
			});
			return;
		}
		if (!state->animation.animating()) {
			state->started = now;
			state->animation.start();
		}
		const auto gap = style::ConvertScale(40);
		const auto period = full + gap;
		const auto speed = style::ConvertScale(36);
		const auto pause = crl::time(1600);
		const auto travel = crl::time(period) * 1000 / std::max(speed, 1);
		const auto elapsed = (now - state->started) % (pause + travel);
		const auto offset = (elapsed < pause)
			? 0
			: int((elapsed - pause) * speed / 1000);
		p.setClipRect(result->rect());
		for (const auto shift : { -offset, period - offset }) {
			if (shift >= width || shift + full <= 0) {
				continue;
			}
			state->text.draw(p, {
				.position = QPoint(shift, 0),
				.availableWidth = full,
				.now = now,
			});
		}
		const auto fade = std::min(style::ConvertScale(18), width / 4);
		auto gradient = QLinearGradient(0, 0, width, 0);
		const auto bg = st::windowBgOver->c;
		auto transparent = bg;
		transparent.setAlpha(0);
		const auto edge = fade / float64(std::max(width, 1));
		gradient.setColorAt(0., (offset > 0) ? bg : transparent);
		gradient.setColorAt(edge, transparent);
		gradient.setColorAt(1. - edge, transparent);
		gradient.setColorAt(1., bg);
		p.fillRect(result->rect(), gradient);
	}, result->lifetime());
	return result;
}

void AddSupportSteps(not_null<Ui::GenericBox*> box) {
	const auto step = [&](
			const style::icon *icon,
			rpl::producer<QString> title,
			rpl::producer<TextWithEntities> text) {
		const auto row = box->addRow(
			object_ptr<Ui::VerticalLayout>(box),
			st::exdBadgeStepPadding);
		const auto titleLabel = row->add(
			object_ptr<Ui::FlatLabel>(
				row,
				std::move(title),
				st::exdBadgeStepTitle),
			st::exdBadgeStepLabelPadding);
		const auto textLabel = row->add(
			object_ptr<Ui::FlatLabel>(
				row,
				std::move(text),
				st::exdBadgeStepText),
			st::exdBadgeStepLabelPadding);
		textLabel->setClickHandlerFilter([=](const auto &...) {
			crl::on_main(box, [=] { box->closeBox(); });
			return true;
		});
		const auto iconWidget = Ui::CreateChild<Ui::RpWidget>(row);
		iconWidget->resize(icon->width(), icon->height());
		iconWidget->paintRequest() | rpl::on_next([=] {
			auto p = QPainter(iconWidget);
			icon->paint(p, 0, 0, iconWidget->width(), st::windowFg->c);
		}, iconWidget->lifetime());
		titleLabel->topValue() | rpl::on_next([=](int top) {
			iconWidget->moveToLeft(0, top);
		}, iconWidget->lifetime());
	};
	step(
		&st::menuIconEarn,
		tr::lng_exd_support_step1_title(),
		tr::lng_exd_support_step1_text(
			lt_link,
			rpl::single(Ui::Text::Link(
				u"@exDesktop_bot"_q,
				u"https://t.me/exDesktop_bot?start=support"_q)),
			tr::marked));
	step(
		&st::menuIconPhoto,
		tr::lng_exd_support_step2_title(),
		tr::lng_exd_support_step2_text(
			lt_user,
			rpl::single(Ui::Text::Link(
				u"@exDesktop_bot"_q,
				u"https://t.me/exDesktop_bot?start=support"_q)),
			tr::marked));
	step(
		&st::menuIconPremium,
		tr::lng_exd_support_step3_title(),
		tr::lng_exd_support_step3_text(tr::rich));
}

void ShowBadgeInfoBox(not_null<Window::SessionController*> controller) {
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setWidth(st::exdInstallWidth);
		box->setNoContentMargin(true);
		box->addTopButton(st::boxTitleClose, [=] { box->closeBox(); });
		const auto session = &controller->session();

		const auto logoSize = st::exdBadgeLogoSize;
		const auto logo = box->addRow(
			object_ptr<Ui::FixedHeightWidget>(box, logoSize),
			st::exdBadgeLogoPadding);
		logo->paintRequest() | rpl::on_next([=] {
			static const auto image = QImage(u":/gui/art/logo_256.png"_q);
			auto p = QPainter(logo);
			auto hq = PainterHighQualityEnabler(p);
			p.drawImage(
				QRect((logo->width() - logoSize) / 2, 0, logoSize, logoSize),
				image);
		}, logo->lifetime());

		box->addRow(
			object_ptr<Ui::FlatLabel>(
				box,
				tr::lng_exd_support_title(),
				st::exdBadgeTitle),
			st::exdBadgeTitlePadding,
			style::al_top);
		box->addRow(
			object_ptr<Ui::FlatLabel>(
				box,
				tr::lng_exd_support_text(),
				st::exdBadgeText),
			st::exdBadgeTextPadding,
			style::al_top);

		AddSupportSteps(box);

		const auto preview = box->addRow(
			object_ptr<Ui::FixedHeightWidget>(box, st::exdBadgePreviewHeight),
			st::exdBadgePreviewPadding);
		const auto user = session->user();
		const auto view = preview->lifetime().make_state<
			Ui::PeerUserpicView>();
		const auto badgeId = [&] {
			if (const auto own = Exd::BadgeEmoji(user)) {
				return own;
			} else if (const auto donor = Exd::BadgeTypeEmoji(u"donor"_q)) {
				return donor;
			}
			return Exd::BadgeTypeEmoji(u"default"_q);
		}();
		auto nameText = TextWithEntities{ user->name() };
		if (badgeId) {
			nameText.append(' ').append(Data::SingleCustomEmoji(badgeId));
		} else {
			nameText.append(QString::fromUtf8(" \xE2\x9D\xA4\xEF\xB8\x8F"));
		}
		const auto name = CreateMarqueeLabel(
			preview,
			session,
			st::exdBadgePreviewName,
			nameText);
		const auto message = Ui::CreateChild<Ui::FlatLabel>(
			preview,
			tr::lng_exd_support_preview(),
			st::exdBadgePreviewText);
		preview->widthValue() | rpl::on_next([=](int width) {
			const auto left = st::exdBadgePreviewUserpic
				+ st::exdBadgePreviewSkip * 3;
			name->resize(
				width - left - st::exdBadgePreviewSkip,
				name->height());
			message->resizeToWidth(width - left - st::exdBadgePreviewSkip);
			name->moveToLeft(left, st::exdBadgePreviewSkip);
			message->moveToLeft(
				left,
				st::exdBadgePreviewSkip + name->height());
		}, preview->lifetime());
		preview->paintRequest() | rpl::on_next([=] {
			auto p = Painter(preview);
			auto hq = PainterHighQualityEnabler(p);
			const auto size = st::exdBadgePreviewUserpic;
			const auto skip = st::exdBadgePreviewSkip;
			user->paintUserpic(
				p,
				*view,
				skip,
				(preview->height() - size) / 2,
				size);
			p.setPen(Qt::NoPen);
			p.setBrush(st::windowBgOver);
			const auto left = size + skip * 2;
			p.drawRoundedRect(
				QRect(left, 0, preview->width() - left, preview->height()),
				st::bubbleRadiusLarge,
				st::bubbleRadiusLarge);
		}, preview->lifetime());

		box->addButton(tr::lng_exd_badge_contact(), [=] {
			UrlClickHandler::Open(
				u"https://t.me/exDesktop_bot?start=support"_q);
			box->closeBox();
		});
	}));
}

void ShowAppIconBox(not_null<Window::SessionController*> controller) {
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(tr::lng_exd_app_icon());
		box->setWidth(st::exdAppIconBoxWidth);
		box->addTopButton(st::boxTitleClose, [=] { box->closeBox(); });
		const auto variants = Exd::AppIcon::Variants();
		const auto count = int(variants.size());
		const auto titles = [&] {
			auto result = std::vector<QString>();
			for (const auto &variant : variants) {
				result.push_back(Exd::AppIcon::Title(variant.id));
			}
			return result;
		}();
		const auto currentId = Exd::String(u"app_icon"_q);
		const auto currentSquare = Exd::Bool(u"app_icon_square"_q);
		const auto current = [&] {
			for (auto i = 0; i != count; ++i) {
				if (variants[i].id == currentId) {
					return i;
				}
			}
			return 0;
		}();
		struct State {
			int selected = 0;
			bool square = false;
			std::vector<QImage> images;
		};
		const auto state = box->lifetime().make_state<State>();
		state->selected = current;
		state->square = currentSquare;
		const auto ratio = style::DevicePixelRatio();
		const auto size = st::exdAppIconSize;
		const auto render = [=] {
			state->images.clear();
			for (const auto &variant : variants) {
				auto image = Exd::AppIcon::Render(
					size * ratio,
					variant.id,
					state->square);
				image.setDevicePixelRatio(ratio);
				state->images.push_back(std::move(image));
			}
		};
		render();

		const auto columns = 3;
		const auto cell = st::exdAppIconCellWidth;
		const auto cellHeight = st::exdAppIconCellHeight;
		const auto rows = (count + columns - 1) / columns;
		const auto grid = box->addRow(
			object_ptr<Ui::FixedHeightWidget>(box, rows * cellHeight),
			st::exdAppIconGridPadding);
		const auto skip = [=] {
			return (grid->width() - columns * cell) / 2;
		};
		grid->paintRequest() | rpl::on_next([=] {
			auto p = QPainter(grid);
			auto hq = PainterHighQualityEnabler(p);
			const auto left = skip();
			for (auto i = 0; i != count; ++i) {
				const auto x = left + (i % columns) * cell;
				const auto y = (i / columns) * cellHeight + 4;
				const auto rect = QRect(x + (cell - size) / 2, y, size, size);
				p.drawImage(rect, state->images[i]);
				if (i == state->selected) {
					p.setBrush(Qt::NoBrush);
					p.setPen(QPen(st::windowActiveTextFg, st::lineWidth * 2));
					const auto outer = rect.marginsAdded({ 4, 4, 4, 4 });
					if (state->square) {
						const auto radius = outer.width() * 0.25;
						p.drawRoundedRect(outer, radius, radius);
					} else {
						p.drawEllipse(outer);
					}
				}
				p.setPen(st::windowFg);
				p.setFont(st::exdAppIconCaptionFont);
				p.drawText(
					QRect(
						x,
						y + size + st::exdAppIconCaptionSkip,
						cell,
						st::exdAppIconCaptionFont->height),
					Qt::AlignHCenter | Qt::AlignTop,
					st::exdAppIconCaptionFont->elided(
						titles[i],
						cell - 4));
			}
		}, grid->lifetime());
		grid->setCursor(style::cur_pointer);
		grid->events(
		) | rpl::filter([](not_null<QEvent*> e) {
			return e->type() == QEvent::MouseButtonRelease;
		}) | rpl::on_next([=](not_null<QEvent*> e) {
			const auto point = static_cast<QMouseEvent*>(e.get())->pos();
			const auto column = (point.x() - skip()) / cell;
			const auto row = point.y() / cellHeight;
			const auto index = row * columns + column;
			if (point.x() < skip()
				|| column >= columns
				|| index < 0
				|| index >= count) {
				return;
			}
			state->selected = index;
			grid->update();
		}, grid->lifetime());

		const auto square = box->addRow(
			object_ptr<Ui::Checkbox>(
				box,
				tr::lng_exd_app_icon_square(tr::now),
				currentSquare,
				st::defaultBoxCheckbox),
			st::exdAppIconGridPadding);
		square->checkedChanges() | rpl::on_next([=](bool checked) {
			state->square = checked;
			render();
			grid->update();
		}, square->lifetime());

		box->addButton(tr::lng_exd_app_icon_apply(), [=] {
			const auto index = state->selected;
			const auto square = state->square;
			const auto changed = (index != current)
				|| (square != currentSquare);
			const auto id = (index >= 0 && index < int(variants.size()))
				? variants[index].id
				: QString();
			box->closeBox();
			if (!changed || id.isEmpty()) {
				return;
			}
			Config().setString(u"app_icon"_q, id);
			Config().setBool(u"app_icon_square"_q, square);
			Exd::AppIcon::Apply();
		});
		box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
	}));
}

void ShowGifBotBox(not_null<Window::SessionController*> controller) {
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(tr::lng_exd_gif_bot());
		const auto field = box->addRow(object_ptr<Ui::InputField>(
			box,
			st::defaultInputField,
			rpl::single(u"@gif"_q),
			Exd::String(u"gif_bot"_q)));
		box->addRow(
			object_ptr<Ui::FlatLabel>(
				box,
				tr::lng_exd_gif_bot_about(),
				st::boxDividerLabel),
			st::exdQuickAboutPadding);
		const auto save = [=] {
			Config().setString(
				u"gif_bot"_q,
				field->getLastText().trimmed().remove('@'));
			box->closeBox();
		};
		field->submits() | rpl::on_next(save, field->lifetime());
		box->setFocusCallback([=] { field->setFocusFast(); });
		box->addButton(tr::lng_settings_save(), save);
		box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
	}));
}

void ShowQuickActionsBox(not_null<Window::SessionController*> controller) {
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		constexpr auto kLimit = 5;
		box->setTitle(tr::lng_exd_quick_actions_buttons());
		box->addButton(tr::lng_box_done(), [=] { box->closeBox(); });

		auto chosen = Exd::String(u"menu_quick_items"_q).split(
			',',
			Qt::SkipEmptyParts);
		auto order = chosen;
		for (const auto &id : Exd::QuickActionIds()) {
			if (!order.contains(id)) {
				order.push_back(id);
			}
		}
		const auto state = box->lifetime().make_state<QStringList>(chosen);
		const auto list = box->addRow(
			object_ptr<Ui::VerticalLayout>(box),
			style::margins());
		const auto dragging = list->lifetime().make_state<bool>(false);
		const auto save = [=] {
			auto result = QStringList();
			for (auto i = 0; i != list->count(); ++i) {
				const auto id = list->widgetAt(i)->property(
					"exd_quick_id").toString();
				if (state->contains(id)) {
					result.push_back(id);
				}
			}
			*state = result;
			Config().setString(u"menu_quick_items"_q, result.join(','));
		};
		for (const auto &id : order) {
			const auto button = list->add(Settings::CreateButtonWithIcon(
				list,
				rpl::single(Exd::QuickActionTitle(id)),
				st::settingsButton,
				{ Exd::QuickActionIcon(id) }));
			button->setProperty("exd_quick_id", id);
			const auto forced = button->lifetime().make_state<
				rpl::event_stream<bool>>();
			button->toggleOn(rpl::single(
				chosen.contains(id)
			) | rpl::then(forced->events()), true);
			button->setClickedCallback([=] {
				if (!*dragging) {
					forced->fire(!button->toggled());
				}
			});
			button->toggledValue(
			) | rpl::skip(1) | rpl::on_next([=](bool on) {
				if (on && !state->contains(id)) {
					if (state->size() >= kLimit) {
						controller->showToast(
							tr::lng_exd_quick_actions_limit(tr::now));
						crl::on_main(button, [=] {
							forced->fire(false);
						});
						return;
					}
					state->push_back(id);
				} else if (!on) {
					state->removeAll(id);
				}
				save();
			}, button->lifetime());
		}
		const auto reorder = list->lifetime().make_state<
			Ui::VerticalLayoutReorder>(list);
		reorder->updates(
		) | rpl::on_next([=](Ui::VerticalLayoutReorder::Single data) {
			using State = Ui::VerticalLayoutReorder::State;
			if (data.state == State::Started) {
				*dragging = true;
				return;
			}
			crl::on_main(list, [=] {
				*dragging = false;
			});
			if (data.state == State::Applied) {
				save();
			}
		}, list->lifetime());
		reorder->start();
		box->addRow(
			object_ptr<Ui::FlatLabel>(
				box,
				tr::lng_exd_quick_actions_about(),
				st::boxDividerLabel),
			st::exdQuickAboutPadding);
	}));
}

[[nodiscard]] bool WideLayout(SectionBuilder &builder) {
	const auto controller = builder.controller();
	return controller && Exd::WideSettings::Enabled(controller);
}

void AddAbout(SectionBuilder &builder, rpl::producer<QString> text) {
	const auto controller = builder.controller();
	const auto list = builder.container();
	if (controller && list && Exd::WideSettings::Enabled(controller)) {
		const auto title = qobject_cast<QWidget*>(
			list->property("exdLastTitle").value<QObject*>());
		const auto control = qobject_cast<QWidget*>(
			list->property("exdLastControl").value<QObject*>());
		list->setProperty("exdLastTitle", QVariant());
		list->setProperty("exdLastControl", QVariant());
		if (const auto label = dynamic_cast<Ui::FlatLabel*>(title)) {
			Exd::WideSettings::AddHelp(label, std::move(text));
			builder.addSkip();
			return;
		} else if (const auto button = dynamic_cast<Ui::SettingsButton*>(
				control)) {
			Exd::WideSettings::AddHelp(button, std::move(text));
			builder.addSkip();
			return;
		}
	}
	builder.addAbout(std::move(text));
}

void AddHeader(SectionBuilder &builder) {
	const auto controller = builder.controller();
	builder.addControl({
		.factory = [=](not_null<Ui::VerticalLayout*> container) {
			auto result = object_ptr<Ui::VerticalLayout>(container);
			const auto raw = result.data();
			Ui::VerticalLayout::SetColumnRole(
				raw,
				Ui::VerticalLayout::ColumnRole::Full);
			if (controller) {
				raw->setCursor(style::cur_pointer);
				raw->events() | rpl::filter([](not_null<QEvent*> e) {
					return (e->type() == QEvent::MouseButtonRelease)
						&& (static_cast<QMouseEvent*>(e.get())->button()
							== Qt::LeftButton);
				}) | rpl::on_next([=] {
					Exd::ShowUpdateBox(controller);
				}, raw->lifetime());
			}
			const auto size = st::exdHeaderLogoSize;
			const auto logo = raw->add(
				object_ptr<Ui::FixedHeightWidget>(raw, size),
				st::exdHeaderLogoPadding);
			logo->paintRequest(
			) | rpl::on_next([=] {
				auto p = QPainter(logo);
				auto hq = PainterHighQualityEnabler(p);
				const auto left = (logo->width() - size) / 2;
				p.drawImage(
					QRect(left, 0, size, size),
					Window::Logo());
			}, logo->lifetime());
			logo->setAttribute(Qt::WA_TransparentForMouseEvents);
			raw->add(
				object_ptr<Ui::FlatLabel>(
					raw,
					rpl::single(AppName.utf16()),
					st::exdHeaderTitle),
				st::exdHeaderTitlePadding,
				style::al_top
			)->setAttribute(Qt::WA_TransparentForMouseEvents);
			raw->add(
				object_ptr<Ui::FlatLabel>(
					raw,
					rpl::single(Exd::Update::VersionText()),
					st::exdHeaderVersion),
				st::exdHeaderVersionPadding,
				style::al_top
			)->setAttribute(Qt::WA_TransparentForMouseEvents);
			return result;
		},
	});
}

// General

void AddCoreToggle(
		SectionBuilder &builder,
		const QString &id,
		rpl::producer<QString> title,
		Fn<bool()> get,
		Fn<void(bool)> set) {
	const auto button = builder.addButton({
		.id = u"exd/"_q + id,
		.title = std::move(title),
		.st = &st::settingsButtonNoIcon,
		.toggled = rpl::single(get()),
	});
	if (button) {
		button->toggledValue(
		) | rpl::filter([=](bool value) {
			return value != get();
		}) | rpl::on_next([=](bool value) {
			set(value);
			Core::App().saveSettingsDelayed();
		}, button->lifetime());
	}
}

void AddStreamerRow(SectionBuilder &builder) {
	const auto controller = builder.controller();
	const auto &st = st::exdButtonWithSubtitle;
	const auto button = builder.addButton({
		.id = u"exd/streamer_mode"_q,
		.title = tr::lng_exd_streamer_mode(),
		.st = &st,
		.onClick = [=] {
			if (controller) {
				Exd::Streamer::ShowSettings(controller);
			}
		},
		.keywords = { u"streamer"_q, u"privacy"_q },
	});
	if (!button) {
		return;
	}
	const auto label = Ui::CreateChild<Ui::FlatLabel>(
		button,
		tr::lng_exd_streamer_mode_about(),
		st::exdSubtitle);
	label->setAttribute(Qt::WA_TransparentForMouseEvents);
	const auto toggle = Ui::CreateChild<Ui::AbstractButton>(button);
	const auto view = toggle->lifetime().make_state<Ui::ToggleView>(
		st.toggle,
		Exd::Streamer::Active(),
		[=] { toggle->update(); });
	const auto size = view->getSize();
	const auto skip = st::exdStreamerToggleSkip;
	toggle->resize(size.width() + 2 * skip, button->height());
	toggle->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(toggle);
		p.fillRect(
			QRect(0, (toggle->height() - st::exdStreamerSplit) / 2, st::lineWidth, st::exdStreamerSplit),
			st::windowBgRipple);
		view->paint(
			p,
			skip,
			(toggle->height() - size.height()) / 2,
			toggle->width());
	}, toggle->lifetime());
	toggle->setClickedCallback([=] {
		Config().setBool(
			u"streamer_mode"_q,
			!Exd::Streamer::Active());
	});
	Config().boolChanges(
		u"streamer_mode"_q
	) | rpl::on_next([=](bool value) {
		view->setChecked(value, anim::type::normal);
	}, toggle->lifetime());
	button->sizeValue() | rpl::on_next([=](QSize outer) {
		toggle->resize(toggle->width(), outer.height());
		toggle->moveToRight(st.padding.right() - skip, 0, outer.width());
		label->resizeToWidth(outer.width()
			- st.padding.left()
			- st.padding.right()
			- toggle->width());
		label->moveToLeft(
			st.padding.left(),
			st.padding.top() + st.height + st::exdSubtitleSkip);
		const auto extra = std::max(
			label->height() - st::exdSubtitle.style.font->height,
			0);
		auto padding = st.padding;
		padding.setBottom(padding.bottom() + extra);
		if (button->height() != padding.top() + st.height + padding.bottom()) {
			button->setPaddingOverride(padding);
		}
	}, toggle->lifetime());
}

void PartGeneral0(SectionBuilder &builder) {
	[[maybe_unused]] const auto controller = builder.controller();
	[[maybe_unused]] const auto settings = &Core::App().settings();

	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_group_streaming());
	builder.card([&] {
		AddStreamerRow(builder);
	});
	builder.addDivider();
	if (controller
		&& controller->highlightControlId().startsWith(
			u"exd/streamer/"_q)) {
		crl::on_main(controller, [=] {
			Exd::Streamer::ShowSettings(controller);
		});
	}
}

void ShowWsProxySettings(not_null<Window::SessionController*> controller) {
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(tr::lng_exd_ws_settings());
		box->setWidth(st::boxWideWidth);
		const auto field = [&](
				const QString &key,
				rpl::producer<QString> placeholder,
				bool number) {
			const auto value = number
				? QString::number(Exd::Int(key))
				: Exd::String(key);
			const auto result = box->addRow(object_ptr<Ui::InputField>(
				box,
				st::defaultInputField,
				std::move(placeholder),
				value));
			return std::make_pair(key, result);
		};
		const auto check = [&](const QString &key, rpl::producer<QString> text) {
			const auto result = box->addRow(
				object_ptr<Ui::Checkbox>(
					box,
					std::move(text),
					Exd::Bool(key),
					st::defaultBoxCheckbox),
				st::boxRowPadding + QMargins(0, st::boxLittleSkip, 0, 0));
			return std::make_pair(key, result);
		};
		const auto numbers = std::vector{
			field(u"ws_proxy_port"_q, tr::lng_exd_ws_port(), true),
			field(u"ws_proxy_pool"_q, tr::lng_exd_ws_pool(), true),
			field(u"ws_proxy_buf_kb"_q, tr::lng_exd_ws_buffer(), true),
		};
		const auto strings = std::vector{
			field(u"ws_proxy_dc_ip"_q, tr::lng_exd_ws_dc_ip(), false),
			field(u"ws_proxy_cf_domain"_q, tr::lng_exd_ws_cf_domain(), false),
			field(u"ws_proxy_cf_worker"_q, tr::lng_exd_ws_cf_worker(), false),
			field(u"ws_proxy_fake_tls"_q, tr::lng_exd_ws_fake_tls(), false),
		};
		const auto checks = std::vector{
			check(u"ws_proxy_cf"_q, tr::lng_exd_ws_cf()),
			check(u"ws_proxy_h2"_q, tr::lng_exd_ws_h2()),
			check(u"ws_proxy_secure"_q, tr::lng_exd_ws_secure()),
			check(u"ws_proxy_log"_q, tr::lng_exd_ws_log()),
		};
		Ui::AddSkip(box->verticalLayout());
		box->addRow(object_ptr<Ui::FlatLabel>(
			box,
			tr::lng_exd_ws_settings_about(),
			st::boxDividerLabel));
		box->addButton(tr::lng_settings_save(), [=] {
			for (const auto &[key, input] : numbers) {
				auto ok = false;
				const auto value = input->getLastText().trimmed().toInt(&ok);
				if (ok && value >= 0) {
					Config().setInt(key, value);
				}
			}
			for (const auto &[key, input] : strings) {
				Config().setString(key, input->getLastText().trimmed());
			}
			for (const auto &[key, checkbox] : checks) {
				Config().setBool(key, checkbox->checked());
			}
			Exd::WsProxy::Restart();
			box->closeBox();
		});
		box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
	}));
}

void PartGeneral1(SectionBuilder &builder) {
	[[maybe_unused]] const auto controller = builder.controller();
	[[maybe_unused]] const auto settings = &Core::App().settings();

	if (Exd::WsProxy::Available()) {
		builder.addSkip();
		builder.addSubsectionTitle(tr::lng_exd_group_proxy());
		builder.card([&] {
			AddCoreToggle(
				builder,
				u"ws_proxy"_q,
				tr::lng_exd_ws_proxy(),
				[] { return Exd::WsProxy::Enabled(); },
				[](bool v) { Exd::WsProxy::SetEnabled(v); });
			builder.addButton({
				.id = u"exd/ws_proxy_settings"_q,
				.title = tr::lng_exd_ws_settings(),
				.st = &st::settingsButtonNoIcon,
				.onClick = [=] {
					if (controller) {
						ShowWsProxySettings(controller);
					}
				},
				.keywords = { u"proxy"_q, u"websocket"_q },
			});
		});
		builder.addAbout(tr::lng_exd_ws_proxy_about());
	}
}

void PartGeneral2(SectionBuilder &builder) {
	[[maybe_unused]] const auto controller = builder.controller();
	[[maybe_unused]] const auto settings = &Core::App().settings();

	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_translate_messages());
	builder.card([&] {
		AddCoreToggle(
			builder,
			u"translate_button"_q,
			tr::lng_exd_translate_button(),
			[=] { return settings->translateButtonEnabled(); },
			[=](bool v) { settings->setTranslateButtonEnabled(v); });
		AddCoreToggle(
			builder,
			u"translate_chats"_q,
			tr::lng_exd_translate_chats(),
			[=] { return settings->translateChatEnabled(); },
			[=](bool v) { settings->setTranslateChatEnabled(v); });
		AddChoice(
			builder,
			u"translate_provider"_q,
			tr::lng_exd_translate_provider,
			{
				&tr::lng_exd_provider_telegram,
				&tr::lng_exd_provider_google,
			});
		builder.addButton({
			.id = u"exd/translate_target"_q,
			.title = tr::lng_exd_translate_target(),
			.st = &st::settingsButtonNoIcon,
			.label = settings->translateToValue(
			) | rpl::map([](LanguageId id) {
				return Exd::Bool(u"translate_follow_app"_q)
					? tr::lng_exd_translate_follow_app(tr::now)
					: Ui::LanguageName(id);
			}),
			.onClick = [=] {
				controller->show(Box([=](not_null<Ui::GenericBox*> box) {
					const auto &core = Core::App().settings();
					auto selected = std::vector<LanguageId>{
						core.translateTo(),
					};
					for (const auto &id : core.skipTranslationLanguages()) {
						if (id != selected.front()) {
							selected.push_back(id);
						}
					}
					Ui::ChooseLanguageBox(
						box,
						tr::lng_languages(),
						[=](const std::vector<LanguageId> &ids) {
							Config().setBool(
								u"translate_follow_app"_q,
								false);
							settings->setTranslateTo(ids.front());
							Core::App().saveSettingsDelayed();
						},
						selected,
						false,
						nullptr);
					const auto follow = Exd::Bool(u"translate_follow_app"_q);
					auto text = tr::lng_exd_translate_follow_app(
						tr::now);
					const auto button = box->verticalLayout()->insert(
						0,
						object_ptr<Ui::SettingsButton>(
							box->verticalLayout(),
							rpl::single(follow
								? Ui::Text::Bold(text)
								: TextWithEntities{ text }),
							st::settingsButtonNoIcon));
					button->setClickedCallback([=] {
						Config().setBool(u"translate_follow_app"_q, true);
						settings->setTranslateTo(LanguageId());
						Core::App().saveSettingsDelayed();
						box->closeBox();
					});
				}));
			},
		});
		builder.addButton({
			.id = u"exd/translate_skip"_q,
			.title = tr::lng_exd_translate_skip(),
			.st = &st::settingsButtonNoIcon,
			.label = settings->skipTranslationLanguagesValue(
			) | rpl::map([](const std::vector<LanguageId> &list) {
				auto names = QStringList();
				for (const auto &id : list) {
					names.push_back(Ui::LanguageName(id));
				}
				return names.join(u", "_q);
			}),
			.onClick = [=] {
				controller->show(Ui::EditSkipTranslationLanguages());
			},
		});
	});
	AddAbout(builder, tr::lng_exd_translate_about());
}

void PartGeneral3(SectionBuilder &builder) {
	[[maybe_unused]] const auto controller = builder.controller();
	[[maybe_unused]] const auto settings = &Core::App().settings();

	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_general());
	builder.card([&] {
		AddToggle(
			builder,
			u"disable_number_rounding"_q,
			tr::lng_exd_number_rounding(),
			{},
			rpl::single(QString::fromUtf8("1.23K \xE2\x86\x92 1,234")));
		AddToggle(
			builder,
			u"time_with_seconds"_q,
			tr::lng_exd_time_seconds(),
			{},
			rpl::single(QString::fromUtf8("12:34 \xE2\x86\x92 12:34:56")));
		AddToggle(
			builder,
			u"filter_zalgo"_q,
			tr::lng_exd_filter_zalgo());
	});
	AddAbout(builder, tr::lng_exd_filter_zalgo_about());
}

void PartGeneral4(SectionBuilder &builder) {
	[[maybe_unused]] const auto controller = builder.controller();
	[[maybe_unused]] const auto settings = &Core::App().settings();

	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_speed_boost());
	builder.card([&] {
		const auto speeds = std::vector<const Phrase*>{
			&tr::lng_exd_speed_off,
			&tr::lng_exd_speed_fast,
			&tr::lng_exd_speed_ultra,
		};
		AddSlider(
			builder,
			u"download_boost"_q,
			tr::lng_exd_speed_boost,
			{ 0, 1, 2 },
			speeds,
			[=](int value) { return (*speeds[value])(tr::now); },
			false);
		AddToggle(
			builder,
			u"upload_boost"_q,
			tr::lng_exd_upload_boost());
	});
	AddAbout(builder, tr::lng_exd_speed_about());
}

void PartGeneral5(SectionBuilder &builder) {
	[[maybe_unused]] const auto controller = builder.controller();
	[[maybe_unused]] const auto settings = &Core::App().settings();

	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_storage());
	builder.card([&] {
		builder.addButton({
			.id = u"exd/save_folder"_q,
			.title = tr::lng_exd_save_folder(),
			.st = &st::settingsButtonNoIcon,
			.onClick = [=] {
				controller->show(Box<DownloadPathBox>(controller));
			},
		});
	});
	AddAbout(builder, tr::lng_exd_save_folder_about());
}

void PartGeneral6(SectionBuilder &builder) {
	[[maybe_unused]] const auto controller = builder.controller();
	[[maybe_unused]] const auto settings = &Core::App().settings();

	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_profile());
	builder.card([&] {
		AddToggle(
			builder,
			u"relative_last_seen"_q,
			tr::lng_exd_relative_last_seen(),
			{},
			tr::lng_exd_lastseen_days(lt_count, rpl::single(2.)));
		AddLivePreview(
			builder,
			[] { return st::exdPreviewAvatarHeight; },
			PaintLastSeenPreview,
			{ u"relative_last_seen"_q });
		AddToggle(
			builder,
			u"hide_phone"_q,
			tr::lng_exd_hide_phone());
		AddChoice(
			builder,
			u"hide_phone_mode"_q,
			tr::lng_exd_hide_phone_mode,
			{
				&tr::lng_exd_hide_phone_blur,
				&tr::lng_exd_hide_phone_unknown,
			});
		AddChoice(
			builder,
			u"show_id_dc"_q,
			tr::lng_exd_show_id_dc,
			{
				&tr::lng_exd_id_hidden,
				&tr::lng_exd_id_telegram,
				&tr::lng_exd_id_bot,
			});
		AddToggle(
			builder,
			u"hide_spam_emoji_status"_q,
			tr::lng_exd_hide_spam_emoji_status(),
			{ u"emoji"_q, u"status"_q, u"spam"_q });
	});
	AddAbout(builder, rpl::combine(
		tr::lng_exd_show_id_about(),
		tr::lng_exd_hide_spam_emoji_status_about()
	) | rpl::map([](const QString &a, const QString &b) {
		return a + u"\n\n"_q + b;
	}));
}

void PartGeneral7(SectionBuilder &builder) {
	[[maybe_unused]] const auto controller = builder.controller();
	[[maybe_unused]] const auto settings = &Core::App().settings();

	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_archive());
	builder.card([&] {
		const auto session = builder.session();
		const auto hideArchive = builder.addButton({
			.id = u"exd/hide_archive"_q,
			.title = tr::lng_exd_hide_archive(),
			.st = &st::settingsButtonNoIcon,
			.toggled = rpl::single(session->settings().archiveInMainMenu()),
			.keywords = { u"archive"_q },
		});
		if (hideArchive) {
			hideArchive->toggledValue(
			) | rpl::filter([=](bool value) {
				return (value != session->settings().archiveInMainMenu());
			}) | rpl::on_next([=](bool value) {
				session->settings().setArchiveInMainMenu(value);
				session->saveSettingsDelayed();
			}, hideArchive->lifetime());
		}
		AddToggle(
			builder,
			u"capture_protection"_q,
			tr::lng_exd_capture_protection(),
			{ u"screenshot"_q, u"capture"_q });
	});
	AddAbout(builder, rpl::combine(
		tr::lng_exd_hide_archive_about(),
		tr::lng_exd_capture_protection_about()
	) | rpl::map([](const QString &a, const QString &b) {
		return a + u"\n\n"_q + b;
	}));
}

void PartAppearance0(SectionBuilder &builder) {
	[[maybe_unused]] const auto controller = builder.controller();

	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_group_style());
	builder.card([&] {
		const auto md3 = builder.addButton({
			.id = u"exd/md3"_q,
			.title = tr::lng_exd_md3_title(),
			.icon = { &st::exdIconAppearance },
			.onClick = [=] { Exd::Md3::ShowSettingsBox(controller); },
			.keywords = { u"material"_q, u"md3"_q, u"design"_q },
		});
		if (md3 && WideLayout(builder)) {
			Exd::WideSettings::AddHelp(md3, tr::lng_exd_md3_about());
		}
		if (Exd::Md3::Enabled()) {
			const auto layout = builder.addButton({
				.id = u"exd/settings_wide"_q,
				.title = tr::lng_exd_settings_layout(),
				.icon = { &st::menuIconSettings },
				.toggled = rpl::single(Exd::Bool(u"settings_wide"_q)),
				.keywords = { u"settings"_q, u"wide"_q, u"beta"_q },
			});
			if (layout) {
				AddBetaBadge(
					layout,
					tr::lng_exd_settings_layout(),
					st::settingsButton);
				layout->toggledChanges(
				) | rpl::on_next([=](bool value) {
					Config().setBool(u"settings_wide"_q, value);
					crl::on_main(controller, [=] {
						controller->hideSpecialLayer(anim::type::instant);
						controller->showSettings(ExdAppearanceId());
					});
				}, layout->lifetime());
			}
		}
		const auto showOther = builder.showOther();
		builder.addButton({
			.id = u"exd/icon_packs"_q,
			.title = tr::lng_exd_icons_title(),
			.icon = { &st::menuIconStickers },
			.onClick = [=] { showOther(ExdIconsId()); },
			.keywords = {
				u"icons"_q,
				u"solar"_q,
				u"remix"_q,
				u"phosphor"_q,
				u"tabler"_q,
				u"lucide"_q,
			},
		});
		builder.addButton({
			.id = u"exd/app_icon"_q,
			.title = tr::lng_exd_app_icon(),
			.icon = { &st::exdIconLogo },
			.onClick = [=] { ShowAppIconBox(controller); },
		});
		builder.addButton({
			.id = u"exd/md3_home"_q,
			.title = tr::lng_exd_md3_home(),
			.icon = { &st::exdIconGeneral },
			.onClick = [=] { Exd::Md3::ShowHomeSettingsBox(controller); },
			.keywords = { u"home"_q, u"welcome"_q, u"start"_q, u"recommendations"_q },
		});
	});
	if (controller
		&& controller->highlightControlId().startsWith(u"exd/md3/"_q)) {
		const auto home = controller->highlightControlId().startsWith(u"exd/md3/home"_q);
		crl::on_main(controller, [=] {
			if (home) {
				Exd::Md3::ShowHomeSettingsBox(controller);
			} else {
				Exd::Md3::ShowSettingsBox(controller);
			}
		});
	}
	if (!WideLayout(builder)) {
		AddAbout(builder, tr::lng_exd_md3_about());
	}

	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_group_scrolling());
	builder.card([&] {
		AddToggle(
			builder,
			u"smooth_scroll"_q,
			tr::lng_exd_smooth_scroll(),
			{ u"scroll"_q, u"smooth"_q });
		AddChoice(
			builder,
			u"smooth_scroll_speed"_q,
			tr::lng_exd_scroll_speed,
			{
				&tr::lng_exd_scroll_speed_slow,
				&tr::lng_exd_scroll_speed_normal,
				&tr::lng_exd_scroll_speed_fast,
				&tr::lng_exd_scroll_speed_faster,
			},
			{ u"scroll"_q, u"speed"_q });
	});

	builder.addSkip();
	builder.card([&] {
		auto corners = std::vector<int>();
		for (auto i = 0; i <= 28; ++i) {
			corners.push_back(i);
		}
		AddSlider(
			builder,
			u"avatar_corners"_q,
			tr::lng_exd_avatar_corners,
			std::move(corners),
			{ &tr::lng_exd_corners_square, &tr::lng_exd_corners_circle },
			[](int value) { return QString::number(value); });
		AddPreview(
			builder,
			u"avatar_corners"_q,
			st::exdPreviewAvatarHeight,
			PaintAvatarPreview);
		AddToggle(
			builder,
			u"single_corner_radius"_q,
			tr::lng_exd_single_corner());
	});
	AddAbout(builder, tr::lng_exd_single_corner_about());

	builder.addSkip();
	builder.card([&] {
		auto radii = std::vector<int>();
		for (auto i = 0; i <= Ui::kExdBubbleRadiusDefault; ++i) {
			radii.push_back(i);
		}
		AddSlider(
			builder,
			u"bubble_radius"_q,
			tr::lng_exd_bubble_radius,
			std::move(radii),
			{ &tr::lng_exd_corners_square, &tr::lng_exd_bubble_rounded },
			[](int value) { return QString::number(value); });
		AddPreview(
			builder,
			u"bubble_radius"_q,
			st::exdPreviewBubblesHeight,
			PaintBubbleRadiusPreview);
	});
}

void PartWinter(SectionBuilder &builder) {
	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_winter_title());
	builder.card([&] {
		AddChoice(
			builder,
			u"winter_mode"_q,
			tr::lng_exd_winter_mode,
			{
				&tr::lng_exd_winter_auto,
				&tr::lng_exd_winter_always,
				&tr::lng_exd_winter_off,
			},
			{ u"winter"_q, u"new year"_q, u"christmas"_q });
		AddToggle(
			builder,
			u"winter_snow"_q,
			tr::lng_exd_winter_snow(),
			{ u"snow"_q, u"winter"_q });
		AddChoice(
			builder,
			u"winter_density"_q,
			tr::lng_exd_winter_density,
			{
				&tr::lng_exd_winter_density_low,
				&tr::lng_exd_winter_density_medium,
				&tr::lng_exd_winter_density_high,
			},
			{ u"snow"_q, u"winter"_q });
		AddToggle(
			builder,
			u"winter_hat"_q,
			tr::lng_exd_winter_hat(),
			{ u"hat"_q, u"winter"_q });
	});
	AddAbout(builder, tr::lng_exd_winter_about());
}

void PartAppearance1(SectionBuilder &builder) {
	[[maybe_unused]] const auto controller = builder.controller();

	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_chat_list());
	builder.card([&] {
		AddToggle(
			builder,
			u"hide_status"_q,
			tr::lng_exd_hide_status());
		AddToggle(
			builder,
			u"hide_stories"_q,
			tr::lng_exd_hide_stories());
		AddToggle(
			builder,
			u"sender_mini_avatars"_q,
			tr::lng_exd_mini_avatars());
	});
	AddAbout(builder, tr::lng_exd_chat_list_about());
}

void PartAppearance2(SectionBuilder &builder) {
	[[maybe_unused]] const auto controller = builder.controller();

	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_folders());
	builder.card([&] {
		AddChoice(
			builder,
			u"folder_title_style"_q,
			tr::lng_exd_folder_title,
			{
				&tr::lng_exd_folder_title_both,
				&tr::lng_exd_folder_title_text,
				&tr::lng_exd_folder_title_icons,
			});
		AddLivePreview(
			builder,
			[] { return st::exdPreviewAvatarHeight; },
			PaintFolderTabsPreview,
			{ u"folder_title_style"_q });
		AddChoice(
			builder,
			u"folder_counter"_q,
			tr::lng_exd_folder_counter,
			{
				&tr::lng_exd_counter_all,
				&tr::lng_exd_counter_unmuted,
			});
		AddToggle(
			builder,
			u"hide_all_chats"_q,
			tr::lng_exd_hide_all_chats());
	});
}

void PartAppearance4(SectionBuilder &builder) {
	[[maybe_unused]] const auto controller = builder.controller();

	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_appearance());
	builder.card([&] {
		const auto settings = &Core::App().settings();
		AddCoreToggle(
			builder,
			u"system_fonts"_q,
			tr::lng_exd_system_fonts(),
			[=] {
				return settings->customFontFamily() == style::SystemFontTag();
			},
			[=](bool v) {
				settings->setCustomFontFamily(v
					? style::SystemFontTag()
					: QString());
				Core::App().saveSettings();
				controller->show(Ui::MakeConfirmBox({
					.text = tr::lng_exd_restart_required(),
					.confirmed = [] { Core::Restart(); },
					.confirmText = tr::lng_exd_restart(),
				}));
			});
		AddToggle(
			builder,
			u"system_emoji"_q,
			tr::lng_exd_system_emoji());
		AddToggle(
			builder,
			u"custom_chat_themes"_q,
			tr::lng_exd_custom_themes());
		AddToggle(
			builder,
			u"exd_profile_music_card"_q,
			tr::lng_exd_profile_music_card(),
			{ u"music"_q, u"profile"_q, u"player"_q });
		AddToggle(
			builder,
			u"player_lyrics"_q,
			tr::lng_exd_player_lyrics_online(),
			{ u"lyrics"_q, u"music"_q, u"player"_q });
	});
	AddAbout(builder, tr::lng_exd_custom_themes_about());
}

void PartChats0(SectionBuilder &builder) {
	[[maybe_unused]] const auto actions = std::vector<const Phrase*>{
		&tr::lng_exd_action_reply,
		&tr::lng_exd_action_reaction,
		&tr::lng_exd_action_edit,
		&tr::lng_exd_action_copy,
		&tr::lng_exd_action_forward,
		&tr::lng_exd_action_none,
	};

	builder.addSkip();
	builder.card([&] {
		const auto rounds = std::vector<const Phrase*>{
			&tr::lng_exd_round_size_small,
			&tr::lng_exd_round_size_medium,
			&tr::lng_exd_round_size_large,
		};
		AddSlider(
			builder,
			u"exd_round_size"_q,
			tr::lng_exd_round_size,
			{ 0, 1, 2 },
			{ &tr::lng_exd_round_size_small, &tr::lng_exd_round_size_large },
			[=](int value) { return (*rounds[value])(tr::now); },
			true,
			RoundPopupSize,
			[](QPainter &p, QRect frame, int value) {
				PaintRoundPreview(p, frame, value);
			});
		auto sizes = std::vector<int>();
		for (auto i = 4; i <= 20; ++i) {
			sizes.push_back(i);
		}
		AddSlider(
			builder,
			u"sticker_size"_q,
			tr::lng_exd_sticker_size,
			std::move(sizes),
			{ &tr::lng_exd_sticker_small, &tr::lng_exd_sticker_large },
			[](int value) { return QString::number(value); },
			true,
			StickerPopupSize,
			[](QPainter &p, QRect frame, int value) {
				PaintStickerPreview(p, frame, value);
			});
		AddChoice(
			builder,
			u"sticker_time"_q,
			tr::lng_exd_sticker_time,
			{
				&tr::lng_exd_sticker_time_default,
				&tr::lng_exd_sticker_time_side,
				&tr::lng_exd_sticker_time_hidden,
			});
	});
	builder.addDivider();
}

void PartChats1(SectionBuilder &builder) {
	[[maybe_unused]] const auto actions = std::vector<const Phrase*>{
		&tr::lng_exd_action_reply,
		&tr::lng_exd_action_reaction,
		&tr::lng_exd_action_edit,
		&tr::lng_exd_action_copy,
		&tr::lng_exd_action_forward,
		&tr::lng_exd_action_none,
	};

	builder.addSkip();
	builder.card([&] {
		const auto aiController = builder.controller();
		const auto aiButton = builder.addButton({
			.id = u"exd/ai_chat_open"_q,
			.title = tr::lng_exd_ai_chat(),
			.icon = { &st::exdMenuIconAi },
			.onClick = [=] {
				if (aiController) {
					Exd::ShowAiChat(aiController);
				}
			},
			.keywords = { u"ai"_q, u"chat"_q },
		});
		if (aiButton) {
			AddBetaBadge(aiButton, tr::lng_exd_ai_chat(), st::settingsButton);
			const auto controller = builder.controller();
			const auto menu = aiButton->lifetime().make_state<
				base::unique_qptr<Ui::PopupMenu>>();
			base::install_event_filter(aiButton, [=](not_null<QEvent*> e) {
				if (e->type() != QEvent::ContextMenu) {
					return base::EventFilterResult::Continue;
				}
				*menu = base::make_unique_q<Ui::PopupMenu>(
					aiButton,
					st::popupMenuWithIcons);
				(*menu)->addAction(tr::lng_exd_ai_settings(tr::now), [=] {
					if (controller) {
						ShowExdAiBox(controller);
					}
				}, &st::menuIconSettings);
				(*menu)->addAction(tr::lng_exd_ai_show_main(tr::now), [=] {
					Config().setBool(u"ai_chat_main"_q, true);
					aiButton->hide();
					if (controller) {
						controller->showToast(
							tr::lng_exd_ai_returned(tr::now));
					}
				}, &st::menuIconUnarchive);
				(*menu)->popup(QCursor::pos());
				return base::EventFilterResult::Cancel;
			});
		}
	});
	AddAbout(builder, tr::lng_exd_ai_settings_about());
}

void PartChats2(SectionBuilder &builder) {
	[[maybe_unused]] const auto actions = std::vector<const Phrase*>{
		&tr::lng_exd_action_reply,
		&tr::lng_exd_action_reaction,
		&tr::lng_exd_action_edit,
		&tr::lng_exd_action_copy,
		&tr::lng_exd_action_forward,
		&tr::lng_exd_action_none,
	};

	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_stickers());
	builder.card([&] {
		const auto gifController = builder.controller();
		builder.addButton({
			.id = u"exd/gif_bot"_q,
			.title = tr::lng_exd_gif_bot(),
			.st = &st::settingsButtonNoIcon,
			.label = Config().stringChanges(
				u"gif_bot"_q
			) | rpl::map([](const QString &bot) {
				return bot.trimmed().isEmpty()
					? u"@gif"_q
					: (u"@"_q + bot.trimmed());
			}),
			.onClick = [=] { ShowGifBotBox(gifController); },
			.keywords = { u"gif"_q },
		});
		AddToggle(
			builder,
			u"unlimited_recent_stickers"_q,
			tr::lng_exd_unlimited_stickers());
		const auto reactionsController = builder.controller();
		builder.addButton({
			.id = u"exd/pinned_reactions"_q,
			.title = tr::lng_exd_pinned_reactions(),
			.st = &st::settingsButtonNoIcon,
			.onClick = [=] {
				if (reactionsController) {
					reactionsController->show(Box(
						ReactionsSettingsBox,
						reactionsController));
				}
			},
			.keywords = { u"reactions"_q, u"pin"_q, u"favorite"_q },
		});
		AddSwitchGroup(
			builder,
			u"hide_reactions"_q,
			tr::lng_exd_hide_reactions,
			{
				{ u"hide_reactions_channels"_q, &tr::lng_exd_hide_reactions_channels },
				{ u"hide_reactions_groups"_q, &tr::lng_exd_hide_reactions_groups },
				{ u"hide_reactions_private"_q, &tr::lng_exd_hide_reactions_private },
			});
	});
	AddAbout(builder, tr::lng_exd_hide_reactions_about());
}

void PartChats3(SectionBuilder &builder) {
	[[maybe_unused]] const auto actions = std::vector<const Phrase*>{
		&tr::lng_exd_action_reply,
		&tr::lng_exd_action_reaction,
		&tr::lng_exd_action_edit,
		&tr::lng_exd_action_copy,
		&tr::lng_exd_action_forward,
		&tr::lng_exd_action_none,
	};

	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_gestures());
	builder.card([&] {
		AddChoice(
			builder,
			u"double_click_incoming"_q,
			tr::lng_exd_double_click_incoming,
			actions);
		AddChoice(
			builder,
			u"double_click_outgoing"_q,
			tr::lng_exd_double_click_outgoing,
			actions);
		AddChoice(
			builder,
			u"right_click_incoming"_q,
			tr::lng_exd_right_click_incoming,
			actions);
		AddChoice(
			builder,
			u"right_click_outgoing"_q,
			tr::lng_exd_right_click_outgoing,
			actions);
		AddLivePreview(
			builder,
			[] {
				return st::exdPreviewBubble * 2
					+ st::exdPreviewSkip * 3;
			},
			[=](QPainter &p, QRect frame) {
				PaintGesturesPreview(p, frame, actions);
			},
			{ u"double_click_incoming"_q, u"double_click_outgoing"_q });
	});
	AddAbout(builder, tr::lng_exd_double_tap_about());
}

void PartChats4(SectionBuilder &builder) {
	[[maybe_unused]] const auto actions = std::vector<const Phrase*>{
		&tr::lng_exd_action_reply,
		&tr::lng_exd_action_reaction,
		&tr::lng_exd_action_edit,
		&tr::lng_exd_action_copy,
		&tr::lng_exd_action_forward,
		&tr::lng_exd_action_none,
	};

	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_chats_section());
	builder.card([&] {
		AddChoice(
			builder,
			u"bottom_button"_q,
			tr::lng_exd_bottom_button,
			{
				&tr::lng_exd_bottom_mute,
				&tr::lng_exd_bottom_discuss,
				&tr::lng_exd_bottom_hidden,
			});
		AddSwitchGroup(
			builder,
			u"wide_posts_group"_q,
			tr::lng_exd_wide_posts,
			{
				{ u"feed_wide_posts"_q, &tr::lng_exd_wide_feed },
				{ u"wide_posts"_q, &tr::lng_exd_wide_channels },
			});
		AddToggle(
			builder,
			u"disable_telegram_ai"_q,
			tr::lng_exd_disable_ai());
		AddToggle(
			builder,
			u"disable_greeting_sticker"_q,
			tr::lng_exd_disable_greeting());
		AddToggle(
			builder,
			u"exd_text_preview"_q,
			tr::lng_exd_text_preview(),
			{},
			tr::lng_exd_chat_preview_help(),
			true);
		AddToggle(
			builder,
			u"comma_after_mention"_q,
			tr::lng_exd_comma_mention(),
			{},
			tr::lng_exd_chat_mention_help(),
			true);
		AddToggle(
			builder,
			u"select_service"_q,
			tr::lng_exd_select_service(),
			{ u"select"_q, u"service"_q },
			tr::lng_exd_select_service_about(),
			true);
		AddToggle(
			builder,
			u"full_members"_q,
			tr::lng_exd_full_members(),
			{ u"members"_q, u"participants"_q },
			tr::lng_exd_full_members_about(),
			true);
	});
	AddAbout(builder, tr::lng_exd_chat_group_help());
	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_chat_compose_title());
	builder.card([&] {
		AddToggle(
			builder,
			u"quote_reply"_q,
			tr::lng_exd_quote_reply(),
			{ u"quote"_q, u"reply"_q },
			tr::lng_exd_quote_reply_about(),
			true);
		AddToggle(
			builder,
			u"hide_copy_toast"_q,
			tr::lng_exd_hide_copy_toast(),
			{},
			tr::lng_exd_chat_copy_help(),
			true);
		AddToggle(
			builder,
			u"chars_counter"_q,
			tr::lng_exd_chars_counter(),
			{},
			tr::lng_exd_chat_counter_help(),
			true);
		AddToggle(
			builder,
			u"name_accent"_q,
			tr::lng_exd_name_accent(),
			{ u"color"_q, u"name"_q },
			tr::lng_exd_name_accent_about(),
			true);
		AddToggle(
			builder,
			u"hide_send_as"_q,
			tr::lng_exd_hide_send_as());
	});
	AddAbout(builder, tr::lng_exd_hide_send_as_about());
}

void PartInlineResults(SectionBuilder &builder) {
	builder.addDivider();
	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_inline_section());
	const auto controller = builder.controller();
	const auto words = QStringList{
		u"calculator"_q,
		u"currency"_q,
		u"units"_q,
		u"inline"_q,
	};
	builder.card([&] {
		AddToggle(
			builder,
			u"inline_math"_q,
			tr::lng_exd_inline_math(),
			words,
			tr::lng_exd_inline_math_about(),
			true);
		builder.scope([&] {
			AddToggle(builder, u"inline_calc"_q, tr::lng_exd_inline_calc(), words);
			AddToggle(
				builder,
				u"inline_currency"_q,
				tr::lng_exd_inline_currency(),
				words,
				tr::lng_exd_inline_currency_about(),
				true);
			AddToggle(builder, u"inline_units"_q, tr::lng_exd_inline_units(), words);
			AddToggle(builder, u"inline_time"_q, tr::lng_exd_inline_time(), words);
			AddToggle(
				builder,
				u"inline_grouping"_q,
				tr::lng_exd_inline_grouping());
			AddToggle(
				builder,
				u"inline_radians"_q,
				tr::lng_exd_inline_radians());
			AddChoice(
				builder,
				u"inline_measure"_q,
				tr::lng_exd_inline_measure,
				{
					&tr::lng_exd_inline_auto,
					&tr::lng_exd_inline_metric,
					&tr::lng_exd_inline_imperial,
				});
			builder.addButton({
				.id = u"exd/inline_money"_q,
				.title = tr::lng_exd_inline_money(),
				.st = &st::settingsButtonNoIcon,
				.label = rpl::single(
					rpl::empty
				) | rpl::then(Config().changes() | rpl::filter([](const QString &key) {
					return (key == u"inline_money"_q);
				}) | rpl::to_empty) | rpl::map([] {
					const auto code = Exd::String(u"inline_money"_q);
					return code.isEmpty() ? tr::lng_exd_inline_auto(tr::now) : code;
				}),
				.onClick = [=] {
					auto options = Exd::InlineResults::CurrencyCodes();
					options.insert(
						begin(options),
						tr::lng_exd_inline_auto(tr::now));
					const auto i = ranges::find(
						options,
						Exd::String(u"inline_money"_q));
					const auto selected = (i == end(options))
						? 0
						: int(i - begin(options));
					controller->show(Box([=](not_null<Ui::GenericBox*> box) {
						SingleChoiceBox(box, {
							.title = tr::lng_exd_inline_money(),
							.options = options,
							.initialSelection = selected,
							.callback = [=](int index) {
								Config().setString(
									u"inline_money"_q,
									(index > 0) ? options[index] : QString());
							},
						});
					}));
				},
				.keywords = words,
			});
		}, Exd::Config::Instance().boolChanges(u"inline_math"_q));
	});
	AddAbout(builder, tr::lng_exd_inline_examples());
}

void PartChats5(SectionBuilder &builder) {
	[[maybe_unused]] const auto actions = std::vector<const Phrase*>{
		&tr::lng_exd_action_reply,
		&tr::lng_exd_action_reaction,
		&tr::lng_exd_action_edit,
		&tr::lng_exd_action_copy,
		&tr::lng_exd_action_forward,
		&tr::lng_exd_action_none,
	};

	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_messages());
	builder.card([&] {
		AddToggle(
			builder,
			u"remove_message_tail"_q,
			tr::lng_exd_remove_tail());
		AddToggle(
			builder,
			u"edited_icon"_q,
			tr::lng_exd_edited_icon());
		AddToggle(
			builder,
			u"disable_colorful_replies"_q,
			tr::lng_exd_disable_colorful_replies());
	});
	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_chat_info_title());
	builder.card([&] {
		AddToggle(
			builder,
			u"online_indicator"_q,
			tr::lng_exd_online_indicator());
		AddToggle(
			builder,
			u"forward_count"_q,
			tr::lng_exd_forward_count());
		AddToggle(
			builder,
			u"hide_share_button"_q,
			tr::lng_exd_hide_share());
		AddToggle(
			builder,
			u"exd_noise_collapse"_q,
			tr::lng_exd_noise_collapse(),
			{ u"flood"_q, u"collapse"_q, u"stickers"_q });
		AddToggle(
			builder,
			u"poll_results_before_voting"_q,
			tr::lng_exd_poll_results(),
			{ u"poll"_q },
			tr::lng_exd_poll_results_about(),
			true);
	});
	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_chat_menu_title());
	builder.card([&] {
		AddSwitchGroup(
			builder,
			u"message_menu"_q,
			tr::lng_exd_message_menu,
			{
				{ u"menu_copy_photo"_q, &tr::lng_exd_menu_copy_photo },
				{ u"menu_save"_q, &tr::lng_exd_menu_save },
				{ u"menu_repeat"_q, &tr::lng_exd_menu_repeat },
				{ u"menu_history"_q, &tr::lng_exd_menu_history },
				{ u"menu_details"_q, &tr::lng_exd_menu_details },
			});
		AddToggle(
			builder,
			u"menu_quick_row"_q,
			tr::lng_exd_quick_actions(),
			{ u"menu"_q },
			tr::lng_exd_quick_actions_about_toggle(),
			true);
		const auto controller = builder.controller();
		builder.addButton({
			.id = u"exd/menu_quick_items"_q,
			.title = tr::lng_exd_quick_actions_buttons(),
			.st = &st::settingsButtonNoIcon,
			.onClick = [=] { ShowQuickActionsBox(controller); },
			.keywords = { u"menu"_q },
		});
	});
	AddAbout(builder, tr::lng_exd_chat_menu_help());
	builder.addDivider();
}

void ShowStringBox(
	not_null<Window::SessionController*> controller,
	const QString &key,
	rpl::producer<QString> title,
	rpl::producer<QString> placeholder);

void PartChats8(SectionBuilder &builder) {
	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_safety_title());
	builder.card([&] {
		AddToggle(
			builder,
			u"exd_paste_guard"_q,
			tr::lng_exd_paste_guard(),
			{ u"paste"_q, u"token"_q, u"secret"_q });
		AddToggle(
			builder,
			u"exd_link_hint"_q,
			tr::lng_exd_link_hint(),
			{ u"link"_q, u"referral"_q, u"phishing"_q });
	});
	AddAbout(builder, tr::lng_exd_safety_about());

	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_radar_title());
	builder.card([&] {
		AddToggle(
			builder,
			u"exd_keyword_radar"_q,
			tr::lng_exd_radar(),
			{ u"keyword"_q, u"radar"_q, u"mention"_q });
		AddToggle(
			builder,
			u"exd_radar_name"_q,
			tr::lng_exd_radar_name(),
			{ u"keyword"_q, u"name"_q });
		const auto controller = builder.controller();
		builder.addButton({
			.id = u"exd/exd_radar_words"_q,
			.title = tr::lng_exd_radar_words(),
			.icon = { &st::menuIconSearch },
			.label = Config().stringChanges(
				u"exd_radar_words"_q
			) | rpl::map([](const QString &words) {
				return words.trimmed().isEmpty()
					? tr::lng_exd_streamer_hotkey_none(tr::now)
					: words.trimmed();
			}),
			.onClick = [=] {
				if (controller) {
					ShowStringBox(
						controller,
						u"exd_radar_words"_q,
						tr::lng_exd_radar_words(),
						tr::lng_exd_radar_words_placeholder());
				}
			},
		});
	});
	AddAbout(builder, tr::lng_exd_radar_about());
}

void PartChats7(SectionBuilder &builder) {
	[[maybe_unused]] const auto actions = std::vector<const Phrase*>{
		&tr::lng_exd_action_reply,
		&tr::lng_exd_action_reaction,
		&tr::lng_exd_action_edit,
		&tr::lng_exd_action_copy,
		&tr::lng_exd_action_forward,
		&tr::lng_exd_action_none,
	};

	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_photos_videos());
	builder.card([&] {
		AddToggle(builder, u"always_send_hd"_q, tr::lng_exd_send_hd());
		AddValueChoice(
			builder,
			u"video_seek_step"_q,
			tr::lng_exd_seek_step,
			{ 5, 10, 15, 30 },
			[](int value) {
				return tr::lng_exd_seconds(tr::now, lt_count, value);
			});
		AddToggle(
			builder,
			u"prefer_original_quality"_q,
			tr::lng_exd_original_quality());
		AddSwitchGroup(
			builder,
			u"auto_pause"_q,
			tr::lng_exd_auto_pause,
			{
				{ u"pause_on_minimize_video"_q, &tr::lng_exd_pause_video },
				{ u"pause_on_minimize_voice"_q, &tr::lng_exd_pause_voice },
				{ u"pause_on_minimize_round"_q, &tr::lng_exd_pause_round },
			});
	});
	AddAbout(builder, tr::lng_exd_auto_pause_about());
}

void ShowStringBox(
		not_null<Window::SessionController*> controller,
		const QString &key,
		rpl::producer<QString> title,
		rpl::producer<QString> placeholder) {
	Exd::Plugins::ShowBoxInPluginsWindow(controller, Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(std::move(title));
		const auto field = box->addRow(object_ptr<Ui::InputField>(
			box,
			st::defaultInputField,
			std::move(placeholder),
			Exd::String(key)));
		box->setFocusCallback([=] { field->setFocusFast(); });
		const auto save = [=] {
			Config().setString(key, field->getLastText().trimmed());
			box->closeBox();
		};
		field->submits() | rpl::on_next(save, field->lifetime());
		box->addButton(tr::lng_settings_save(), save);
		box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
	}));
}

void PartPluginsSecurity(SectionBuilder &builder) {
	const auto controller = builder.controller();
	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_plugins_security());
	builder.card([&] {
		builder.addButton({
			.id = u"exd/plugins_guard_level"_q,
			.title = tr::lng_exd_guard_level_title(),
			.icon = { &st::menuIconLock },
			.label = Config().intChanges(
				u"plugins_guard_level"_q
			) | rpl::map([](int level) {
				return (level == 2)
					? tr::lng_exd_guard_level_optimal(tr::now)
					: (level == 1)
					? tr::lng_exd_guard_level_standard(tr::now)
					: tr::lng_exd_guard_level_max(tr::now);
			}),
			.onClick = [=] {
				if (controller) {
					Exd::Plugins::ShowGuardLevelBox(controller);
				}
			},
			.keywords = { u"security"_q, u"sandbox"_q, u"protection"_q },
		});
		AddIconToggle(
			builder,
			u"sbx_leak_tokens"_q,
			tr::lng_exd_sbx_leak_tokens(),
			st::menuIconPermissions,
			{ u"token"_q, u"sandbox"_q });
	});
	AddAbout(builder, tr::lng_exd_guard_level_about());
}

void PartPluginsSdk(SectionBuilder &builder) {
	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_plugins_sdk());
	builder.card([&] {
		builder.addButton({
			.id = u"exd/plugins_sdk"_q,
			.title = tr::lng_exd_plugins_sdk_version(),
			.icon = { &st::menuIconInfo },
			.label = rpl::single(QString::fromLatin1(Exd::Plugins::kSdkVersion)),
		});
		builder.addButton({
			.id = u"exd/plugins_runtime"_q,
			.title = tr::lng_exd_plugins_engine(),
			.icon = { &st::menuIconPowerUsage },
			.label = rpl::single(Exd::Plugins::Started()
				? tr::lng_exd_plugins_runtime_running(tr::now)
				: tr::lng_exd_plugins_runtime_stopped(tr::now)),
		});
	});
	AddAbout(builder, tr::lng_exd_plugins_runtime_about());
}

void PartPluginsGuard(SectionBuilder &builder) {
	const auto controller = builder.controller();
	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_guard_title());
	builder.card([&] {
		AddChoice(
			builder,
			u"plugins_guard"_q,
			tr::lng_exd_guard_mode,
			{
				&tr::lng_exd_guard_mode_auto,
				&tr::lng_exd_guard_mode_manual,
				&tr::lng_exd_guard_mode_off,
			},
			{ u"security"_q, u"guard"_q, u"plugins"_q },
			nullptr,
			&st::menuIconFactcheck);
		AddChoice(
			builder,
			u"guard_llm_provider"_q,
			tr::lng_exd_guard_llm,
			{
				&tr::lng_exd_guard_llm_none,
				&tr::lng_exd_guard_llm_groq,
				&tr::lng_exd_guard_llm_openrouter,
				&tr::lng_exd_guard_llm_deepseek,
				&tr::lng_exd_guard_llm_openai,
				&tr::lng_exd_guard_llm_mistral,
				&tr::lng_exd_port_provider_custom,
			},
			{ u"ai"_q, u"llm"_q },
			nullptr,
			&st::menuIconBot);
		builder.addButton({
			.id = u"exd/guard_llm_key"_q,
			.title = tr::lng_exd_guard_llm_key(),
			.icon = { &st::menuIcon2SV },
			.label = Config().stringChanges(
				u"guard_llm_key"_q
			) | rpl::map([](const QString &key) {
				return key.trimmed().isEmpty()
					? tr::lng_exd_streamer_hotkey_none(tr::now)
					: tr::lng_exd_premium_gemini_set(tr::now);
			}),
			.onClick = [=] {
				if (controller) {
					ShowStringBox(
						controller,
						u"guard_llm_key"_q,
						tr::lng_exd_guard_llm_key(),
						tr::lng_exd_guard_llm_key_placeholder());
				}
			},
		});
		builder.addButton({
			.id = u"exd/guard_llm_model"_q,
			.title = tr::lng_exd_guard_llm_model(),
			.icon = { &st::menuIconCustomize },
			.label = Config().stringChanges(
				u"guard_llm_model"_q
			) | rpl::map([](const QString &model) {
				return model.trimmed().isEmpty()
					? tr::lng_exd_guard_llm_model_default(tr::now)
					: model.trimmed();
			}),
			.onClick = [=] {
				if (controller) {
					ShowStringBox(
						controller,
						u"guard_llm_model"_q,
						tr::lng_exd_guard_llm_model(),
						tr::lng_exd_guard_llm_model_placeholder());
				}
			},
		});
		builder.addButton({
			.id = u"exd/guard_llm_endpoint"_q,
			.title = tr::lng_exd_port_endpoint(),
			.icon = { &st::menuIconLink },
			.label = Config().stringChanges(
				u"guard_llm_endpoint"_q
			) | rpl::map([](const QString &endpoint) {
				return endpoint.trimmed().isEmpty()
					? tr::lng_exd_guard_llm_model_default(tr::now)
					: endpoint.trimmed();
			}),
			.onClick = [=] {
				if (controller) {
					ShowStringBox(
						controller,
						u"guard_llm_endpoint"_q,
						tr::lng_exd_port_endpoint(),
						tr::lng_exd_port_endpoint_placeholder());
				}
			},
		});
	});
	AddAbout(builder, tr::lng_exd_guard_about());
}

void PartPluginsPort(SectionBuilder &builder) {
	const auto controller = builder.controller();
	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_port_section());
	builder.card([&] {
		AddChoice(
			builder,
			u"port_llm_provider"_q,
			tr::lng_exd_port_provider,
			{
				&tr::lng_exd_port_provider_none,
				&tr::lng_exd_port_provider_openai,
				&tr::lng_exd_port_provider_anthropic,
				&tr::lng_exd_port_provider_openrouter,
				&tr::lng_exd_port_provider_groq,
				&tr::lng_exd_port_provider_deepseek,
				&tr::lng_exd_port_provider_ollama,
				&tr::lng_exd_port_provider_lmstudio,
				&tr::lng_exd_port_provider_custom,
				&tr::lng_exd_port_provider_gemini,
			},
			{ u"ai"_q, u"port"_q, u"llm"_q },
			nullptr,
			&st::menuIconBot);
		builder.addButton({
			.id = u"exd/port_llm_key"_q,
			.title = tr::lng_exd_port_key(),
			.icon = { &st::menuIcon2SV },
			.label = Config().stringChanges(
				u"port_llm_key"_q
			) | rpl::map([](const QString &key) {
				return key.trimmed().isEmpty()
					? tr::lng_exd_streamer_hotkey_none(tr::now)
					: tr::lng_exd_premium_gemini_set(tr::now);
			}),
			.onClick = [=] {
				if (controller) {
					ShowStringBox(
						controller,
						u"port_llm_key"_q,
						tr::lng_exd_port_key(),
						tr::lng_exd_port_key_placeholder());
				}
			},
		});
		builder.addButton({
			.id = u"exd/port_llm_model"_q,
			.title = tr::lng_exd_port_model(),
			.icon = { &st::menuIconCustomize },
			.label = Config().stringChanges(
				u"port_llm_model"_q
			) | rpl::map([](const QString &model) {
				return model.trimmed().isEmpty()
					? tr::lng_exd_guard_llm_model_default(tr::now)
					: model.trimmed();
			}),
			.onClick = [=] {
				if (controller) {
					ShowStringBox(
						controller,
						u"port_llm_model"_q,
						tr::lng_exd_port_model(),
						tr::lng_exd_guard_llm_model_placeholder());
				}
			},
		});
		builder.addButton({
			.id = u"exd/port_llm_endpoint"_q,
			.title = tr::lng_exd_port_endpoint(),
			.icon = { &st::menuIconLink },
			.label = Config().stringChanges(
				u"port_llm_endpoint"_q
			) | rpl::map([](const QString &endpoint) {
				return endpoint.trimmed().isEmpty()
					? tr::lng_exd_guard_llm_model_default(tr::now)
					: endpoint.trimmed();
			}),
			.onClick = [=] {
				if (controller) {
					ShowStringBox(
						controller,
						u"port_llm_endpoint"_q,
						tr::lng_exd_port_endpoint(),
						tr::lng_exd_port_endpoint_placeholder());
				}
			},
		});
	});
	AddAbout(builder, tr::lng_exd_port_about());
}

void PartOther0(SectionBuilder &builder) {
	[[maybe_unused]] const auto controller = builder.controller();

	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_badge_title());
	builder.card([&] {
		builder.addButton({
			.id = u"exd/badge_buy"_q,
			.title = tr::lng_exd_badge_get(),
			.icon = { &st::menuIconPremium },
			.onClick = [=] { ShowBadgeInfoBox(controller); },
			.keywords = { u"badge"_q, u"verified"_q },
		});
	});
	AddAbout(builder, tr::lng_exd_badge_about());
}

void AddDefaultClient(SectionBuilder &builder) {
	const auto controller = builder.controller();
	const auto button = builder.addButton({
		.id = u"exd/default_client"_q,
		.title = tr::lng_exd_default_client(),
		.icon = { &st::menuIconLink },
		.onClick = [=] {
			Exd::AppIcon::MakeDefaultClient();
			if (controller) {
				controller->showToast(tr::lng_exd_default_client_done(
					tr::now));
			}
		},
		.keywords = { u"default"_q, u"tg"_q, u"links"_q },
	});
	if (button && WideLayout(builder)) {
		Exd::WideSettings::AddHelp(
			button,
			tr::lng_exd_default_client_about());
	}
}

void PartOtherClient(SectionBuilder &builder) {
	builder.addSkip();
	builder.card([&] { AddDefaultClient(builder); });
	if (!WideLayout(builder)) {
		AddAbout(builder, tr::lng_exd_default_client_about());
	}
}

void PartOther1(SectionBuilder &builder) {
	[[maybe_unused]] const auto controller = builder.controller();

	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_donate());
	builder.card([&] {
		const auto wallet = [&](
				const QString &id,
				rpl::producer<QString> title,
				const QString &address) {
			builder.addButton({
				.id = u"exd/donate_"_q + id,
				.title = std::move(title),
				.icon = { &st::menuIconCopy },
				.label = rpl::single((id == u"card"_q)
					? address
					: (address.left(6)
						+ QString::fromUtf8("\xE2\x80\xA6")
						+ address.right(4))),
				.onClick = [=] {
					QGuiApplication::clipboard()->setText(
						QString(address).remove(' '));
					controller->showToast(
						tr::lng_exd_donate_copied(tr::now));
				},
				.keywords = { u"donate"_q, u"crypto"_q },
			});
		};
		wallet(
			u"card"_q,
			tr::lng_exd_donate_card(),
			u"2200 1546 1473 9802"_q);
		wallet(
			u"ton"_q,
			tr::lng_exd_donate_ton(),
			u"UQBBklguWPdtllk0jUozVZm6DLqbEzqsXUZ0lK6tiKGxAS0T"_q);
		wallet(
			u"usdt"_q,
			tr::lng_exd_donate_usdt(),
			u"TPbiCARyfZpUgFtQsuHsKVikphB6viD2jk"_q);
	});
	AddAbout(builder, tr::lng_exd_donate_about());
}

void PartOther2(SectionBuilder &builder) {
	[[maybe_unused]] const auto controller = builder.controller();

	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_updates());
	builder.card([&] {
		builder.addButton({
			.id = u"exd/check_updates"_q,
			.title = tr::lng_exd_check_updates(),
			.icon = { &st::menuIconRestore },
			.onClick = [=] {
				Exd::ShowUpdateBox(controller);
			},
			.keywords = { u"update"_q, u"version"_q },
		});
		builder.addButton({
			.id = u"exd/refresh_badges"_q,
			.title = tr::lng_exd_refresh_badges(),
			.icon = { &st::menuIconRestore },
			.onClick = [=] {
				Exd::RefreshBadges(crl::guard(controller, [=](bool ok) {
					controller->showToast(ok
						? tr::lng_exd_refresh_badges_done(tr::now)
						: tr::lng_exd_refresh_badges_failed(tr::now));
				}));
			},
			.keywords = { u"badges"_q, u"refresh"_q },
		});
		builder.addButton({
			.id = u"exd/changelog"_q,
			.title = tr::lng_exd_changelog_title(),
			.icon = { &st::menuIconInfo },
			.onClick = [=] {
				if (controller) {
					Exd::Changelog::Show(controller);
				}
			},
			.keywords = { u"changelog"_q, u"release"_q, u"what's new"_q },
		});
		AddChoice(
			builder,
			u"auto_update"_q,
			tr::lng_exd_auto_update,
			{
				&tr::lng_exd_auto_update_install,
				&tr::lng_exd_auto_update_download,
				&tr::lng_exd_auto_update_off,
			});
	});
	builder.addDivider();
}

void PartOther3(SectionBuilder &builder) {
	[[maybe_unused]] const auto controller = builder.controller();

	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_backup());
	builder.card([&] {
		builder.addButton({
			.id = u"exd/export"_q,
			.title = tr::lng_exd_export(),
			.icon = { &st::exdIconExport },
			.onClick = [=] {
				FileDialog::GetWritePath(
					Core::App().getFileDialogParent(),
					tr::lng_exd_export(tr::now),
					u"JSON (*.json)"_q,
					u"exdesktop-settings.json"_q,
					[=](QString &&path) {
						auto file = QFile(path);
						if (file.open(QIODevice::WriteOnly)) {
							file.write(Config().exportJson());
							controller->showToast(
								tr::lng_exd_exported(tr::now));
						}
					});
			},
		});
		builder.addButton({
			.id = u"exd/import"_q,
			.title = tr::lng_exd_import(),
			.icon = { &st::exdIconImport },
			.onClick = [=] {
				FileDialog::GetOpenPath(
					Core::App().getFileDialogParent(),
					tr::lng_exd_import(tr::now),
					u"JSON (*.json)"_q,
					[=](FileDialog::OpenResult &&result) {
						auto data = result.remoteContent;
						if (data.isEmpty() && !result.paths.isEmpty()) {
							auto file = QFile(result.paths.front());
							if (file.open(QIODevice::ReadOnly)) {
								data = file.readAll();
							}
						}
						controller->showToast(Config().importJson(data)
							? tr::lng_exd_imported(tr::now)
							: tr::lng_exd_import_failed(tr::now));
					});
			},
		});
		builder.addButton({
			.id = u"exd/reset"_q,
			.title = tr::lng_exd_reset(),
			.icon = { &st::exdIconReset },
			.onClick = [=] {
				controller->show(Ui::MakeConfirmBox({
					.text = tr::lng_exd_reset_sure(),
					.confirmed = [=](Fn<void()> close) {
						Config().reset();
						close();
					},
					.confirmText = tr::lng_exd_reset(),
					.confirmStyle = &st::attentionBoxButton,
				}));
			},
		});
	});
}

void PartMain2(SectionBuilder &builder) {
	[[maybe_unused]] const auto showOther = builder.showOther();

	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_port());
	builder.card([&] {
		AddLink(
			builder,
			u"developer"_q,
			tr::lng_exd_port_developer(),
			u"@metawka"_q,
			u"https://t.me/metawka"_q,
			{ &st::exdIconDeveloper });
		AddLink(
			builder,
			u"channel"_q,
			tr::lng_exd_channel(),
			u"@exDesktop"_q,
			u"https://t.me/exDesktop"_q,
			{ &st::exdIconChannel });
		AddLink(
			builder,
			u"forum"_q,
			tr::lng_exd_forum(),
			u"@exDesktopChat"_q,
			u"https://t.me/exDesktopChat"_q,
			{ &st::exdIconForum });
		AddLink(
			builder,
			u"website"_q,
			tr::lng_exd_website(),
			u"exdesktop.xyz"_q,
			u"https://exdesktop.xyz"_q,
			{ &st::exdIconWebsite });
	});
}

// Search

[[nodiscard]] QString NormalizeQuery(QString text) {
	text = text.toLower();
	text.replace(QChar(0x0451), QChar(0x0435));
	return text;
}

[[nodiscard]] QStringList QueryWords(const QString &text) {
	static const auto split = QRegularExpression(u"[^\\p{L}\\p{N}]+"_q);
	return NormalizeQuery(text).split(split, Qt::SkipEmptyParts);
}

[[nodiscard]] const std::vector<QStringList> &SynonymGroups() {
	static const auto result = std::vector<QStringList>{
		{ u"скры"_q, u"спрят"_q, u"убра"_q, u"hide"_q, u"hidden"_q },
		{ u"телефон"_q, u"номер"_q, u"phone"_q, u"number"_q },
		{ u"секунд"_q, u"second"_q, u"время"_q, u"time"_q },
		{ u"перев"_q, u"translat"_q, u"язык"_q, u"language"_q },
		{ u"эмодзи"_q, u"emoji"_q, u"смайл"_q },
		{ u"стикер"_q, u"sticker"_q },
		{ u"прокси"_q, u"proxy"_q, u"сеть"_q, u"network"_q, u"соедин"_q },
		{ u"загруз"_q, u"скач"_q, u"выгруз"_q, u"download"_q, u"upload"_q },
		{ u"уведом"_q, u"notif"_q, u"звук"_q, u"sound"_q },
		{ u"тем"_q, u"theme"_q, u"цвет"_q, u"color"_q, u"оформл"_q },
		{ u"иконк"_q, u"значок"_q, u"icon"_q, u"logo"_q },
		{ u"аватар"_q, u"avatar"_q, u"скругл"_q, u"corner"_q, u"round"_q },
		{ u"папк"_q, u"вкладк"_q, u"folder"_q, u"tab"_q },
		{ u"архив"_q, u"archive"_q },
		{ u"стример"_q, u"streamer"_q, u"stream"_q },
		{ u"плагин"_q, u"plugin"_q },
		{ u"нейросет"_q, u"gpt"_q, u"модел"_q, u"model"_q, u"ai"_q, u"ии"_q },
		{ u"обнов"_q, u"update"_q },
		{ u"бейдж"_q, u"галочк"_q, u"badge"_q, u"verif"_q },
		{ u"донат"_q, u"поддерж"_q, u"donat"_q, u"support"_q },
		{ u"сообщен"_q, u"message"_q },
		{ u"участник"_q, u"member"_q, u"participant"_q },
		{ u"ответ"_q, u"цитат"_q, u"reply"_q, u"quote"_q },
		{ u"вычисл"_q, u"калькул"_q, u"формул"_q, u"math"_q, u"calc"_q },
		{ u"счетчик"_q, u"символ"_q, u"counter"_q, u"char"_q },
		{ u"фото"_q, u"изображ"_q, u"photo"_q, u"image"_q },
		{ u"видео"_q, u"video"_q, u"кружок"_q, u"round"_q },
		{ u"качеств"_q, u"quality"_q, u"hd"_q },
		{ u"резерв"_q, u"экспорт"_q, u"импорт"_q, u"сброс"_q,
			u"backup"_q, u"export"_q, u"import"_q, u"reset"_q },
		{ u"жест"_q, u"двойн"_q, u"gesture"_q, u"double"_q },
		{ u"реакц"_q, u"reaction"_q },
		{ u"шрифт"_q, u"font"_q },
		{ u"гиф"_q, u"gif"_q },
	};
	return result;
}

[[nodiscard]] QStringList ExpandWord(const QString &word) {
	auto result = QStringList{ word };
	for (const auto &group : SynonymGroups()) {
		const auto hit = ranges::any_of(group, [&](const QString &stem) {
			return word.startsWith(stem)
				|| (word.size() >= 3 && stem.startsWith(word));
		});
		if (hit) {
			for (const auto &stem : group) {
				if (!result.contains(stem)) {
					result.push_back(stem);
				}
			}
		}
	}
	return result;
}

[[nodiscard]] int EditDistance(const QString &a, const QString &b) {
	const auto n = int(a.size());
	const auto m = int(b.size());
	auto prev2 = std::vector<int>(m + 1);
	auto prev = std::vector<int>(m + 1);
	auto cur = std::vector<int>(m + 1);
	for (auto j = 0; j <= m; ++j) {
		prev[j] = j;
	}
	for (auto i = 1; i <= n; ++i) {
		cur[0] = i;
		for (auto j = 1; j <= m; ++j) {
			const auto cost = (a[i - 1] == b[j - 1]) ? 0 : 1;
			cur[j] = std::min({
				prev[j] + 1,
				cur[j - 1] + 1,
				prev[j - 1] + cost,
			});
			if (i > 1
				&& j > 1
				&& a[i - 1] == b[j - 2]
				&& a[i - 2] == b[j - 1]) {
				cur[j] = std::min(cur[j], prev2[j - 2] + 1);
			}
		}
		prev2 = prev;
		prev = cur;
	}
	return prev[m];
}

[[nodiscard]] bool FuzzyPrefix(const QString &word, const QString &term) {
	if (word.size() < 4) {
		return false;
	}
	const auto allowed = (word.size() >= 7) ? 2 : 1;
	for (auto delta = -1; delta <= 1; ++delta) {
		const auto length = int(word.size()) + delta;
		if (length <= 0 || length > term.size()) {
			continue;
		}
		if (EditDistance(word, term.left(length)) <= allowed) {
			return true;
		}
	}
	return false;
}

struct SearchMatch {
	Builder::SearchEntry entry;
	int score = 0;
	QStringList matched;
};

[[nodiscard]] std::optional<SearchMatch> MatchEntry(
		const Builder::SearchEntry &entry,
		const QStringList &words) {
	auto terms = QueryWords(entry.title);
	for (const auto &keyword : entry.keywords) {
		terms += QueryWords(keyword);
	}
	terms += QueryWords(QString(entry.id).replace('_', ' ').replace('/', ' '));
	auto result = SearchMatch{ .entry = entry };
	for (const auto &word : words) {
		auto best = 0;
		auto stem = QString();
		const auto expanded = ExpandWord(word);
		for (const auto &term : terms) {
			if (term.startsWith(word)) {
				best = 3;
				stem = word;
				break;
			}
			for (const auto &synonym : expanded) {
				if (synonym != word && term.startsWith(synonym)) {
					if (best < 2) {
						best = 2;
						stem = synonym;
					}
				}
			}
			if (best < 1 && FuzzyPrefix(word, term)) {
				best = 1;
				stem = term.left(word.size());
			}
		}
		if (!best) {
			return std::nullopt;
		}
		result.score += best;
		result.matched.push_back(stem);
	}
	return result;
}

[[nodiscard]] TextWithEntities HighlightTitle(
		const QString &title,
		const QStringList &stems) {
	auto result = TextWithEntities{ title };
	const auto normalized = NormalizeQuery(title);
	for (const auto &stem : stems) {
		if (stem.isEmpty()) {
			continue;
		}
		auto from = 0;
		while (true) {
			const auto index = normalized.indexOf(stem, from);
			if (index < 0) {
				break;
			}
			const auto boundary = !index
				|| !normalized[index - 1].isLetterOrNumber();
			if (boundary) {
				result.entities.push_back(EntityInText(
					EntityType::Bold,
					index,
					int(stem.size())));
				break;
			}
			from = index + 1;
		}
	}
	return result;
}

[[nodiscard]] QString EntryPath(Type section) {
	const auto &registry = Builder::SearchRegistry::Instance();
	const auto root = tr::lng_exd_title(tr::now);
	auto parts = registry.sectionPath(section).split(u" > "_q);
	const auto index = parts.indexOf(root);
	if (index >= 0) {
		parts = parts.mid(index + 1);
	}
	return parts.join(u" › "_q);
}

void FillSearchResults(
		not_null<Ui::VerticalLayout*> container,
		not_null<Window::SessionController*> controller,
		Fn<void(Type)> showOther,
		const std::vector<Type> &sections,
		const QString &query) {
	container->clear();
	const auto words = QueryWords(query);
	if (words.isEmpty()) {
		container->resizeToWidth(container->width());
		return;
	}
	auto matches = std::vector<SearchMatch>();
	const auto &registry = Builder::SearchRegistry::Instance();
	for (const auto &entry : registry.collectAll(&controller->session())) {
		if (entry.id.isEmpty() || !ranges::contains(sections, entry.section)) {
			continue;
		}
		if (auto match = MatchEntry(entry, words)) {
			matches.push_back(std::move(*match));
		}
	}
	ranges::stable_sort(matches, ranges::greater(), &SearchMatch::score);
	if (matches.empty()) {
		container->add(
			object_ptr<Ui::FlatLabel>(
				container,
				tr::lng_search_tab_no_results(),
				st::settingsSearchNoResults),
			st::settingsSearchNoResultsPadding);
	}
	const auto &st = st::exdButtonWithSubtitle;
	for (const auto &match : matches | ranges::views::take(40)) {
		const auto entry = match.entry;
		const auto key = entry.id.startsWith(u"exd/"_q)
			? entry.id.mid(u"exd/"_q.size())
			: QString();
		const auto toggle = !key.isEmpty() && Exd::IsBoolKey(key);
		const auto button = container->add(object_ptr<Ui::SettingsButton>(
			container,
			rpl::single(QString()),
			st));
		const auto title = Ui::CreateChild<Ui::FlatLabel>(
			button,
			st::exdSearchTitle);
		title->setMarkedText(HighlightTitle(entry.title, match.matched));
		title->setAttribute(Qt::WA_TransparentForMouseEvents);
		title->show();
		const auto path = Ui::CreateChild<Ui::FlatLabel>(
			button,
			EntryPath(entry.section),
			st::exdSubtitle);
		path->setAttribute(Qt::WA_TransparentForMouseEvents);
		path->show();
		button->widthValue(
		) | rpl::on_next([=, &st](int width) {
			const auto available = width
				- st.padding.left()
				- st.padding.right()
				- (toggle ? (st.toggleSkip + st.toggle.diameter * 2) : 0);
			title->resizeToWidth(available);
			path->resizeToWidth(available);
			title->moveToLeft(st.padding.left(), st.padding.top());
			path->moveToLeft(
				st.padding.left(),
				st.padding.top() + st.height + st::exdSubtitleSkip);
		}, button->lifetime());
		if (toggle) {
			button->toggleOn(rpl::single(Exd::Bool(key)));
			button->toggledChanges(
			) | rpl::on_next([=](bool value) {
				Exd::Config::Instance().setBool(key, value);
			}, button->lifetime());
		} else {
			button->setClickedCallback([=] {
				crl::on_main(controller, [=] {
					if (entry.section == ExdPluginsId()
						|| entry.section == ExdPluginsEngineId()) {
						OpenPluginsEntry(controller, entry.section, entry.id);
						return;
					}
					controller->setHighlightControlId(entry.id);
					showOther(entry.section);
				});
			});
		}
		const auto menu = button->lifetime().make_state<
			base::unique_qptr<Ui::PopupMenu>>();
		base::install_event_filter(button, [=](not_null<QEvent*> e) {
			if (e->type() != QEvent::ContextMenu) {
				return base::EventFilterResult::Continue;
			}
			*menu = base::make_unique_q<Ui::PopupMenu>(
				button,
				st::popupMenuWithIcons);
			(*menu)->addAction(tr::lng_exd_search_go(tr::now), [=] {
				crl::on_main(controller, [=] {
					if (entry.section == ExdPluginsId()
						|| entry.section == ExdPluginsEngineId()) {
						OpenPluginsEntry(controller, entry.section, entry.id);
						return;
					}
					controller->setHighlightControlId(entry.id);
					showOther(entry.section);
				});
			}, &st::menuIconSettings);
			(*menu)->addAction(tr::lng_context_copy_link(tr::now), [=] {
				const auto link = Core::DeepLinks::SettingsDeepLink(
					entry.section,
					entry.id);
				if (!link.isEmpty()) {
					QGuiApplication::clipboard()->setText(link);
					controller->showToast(tr::lng_exd_search_link_copied(
						tr::now));
				}
			}, &st::menuIconLink);
			(*menu)->popup(QCursor::pos());
			return base::EventFilterResult::Cancel;
		});
	}
	container->resizeToWidth(container->width());
}

[[nodiscard]] std::vector<Type> AllCategorySections() {
	return {
		ExdId(),
		ExdGeneralId(),
		ExdAppearanceId(),
		ExdChatsId(),
		ExdPluginsId(),
		ExdPluginsEngineId(),
		ExdNavigationId(),
		ExdAiChatId(),
		ExdPrivacyId(),
		ExdNetworkId(),
		ExdUpdatesId(),
		ExdSupportId(),
	};
}

void AddCategorySearch(
		SectionBuilder &builder,
		std::vector<Type> sections,
		FnMut<void()> content) {
	if (WideLayout(builder)) {
		content();
		return;
	}
	const auto query = std::make_shared<rpl::variable<QString>>();
	if (const auto controller = builder.controller()) {
		const auto showOther = builder.showOther();
		builder.add([=](const WidgetContext &ctx) {
			auto result = object_ptr<Ui::VerticalLayout>(ctx.container);
			const auto container = result.data();
			auto search = CreateSectionSearchRow(container);
			const auto row = search.row;
			container->add(
				object_ptr<Ui::RpWidget>::fromRaw(row.get()),
				st::exdSearchFieldPadding);
			const auto results = container->add(
				object_ptr<Ui::VerticalLayout>(container));
			const auto searchController = container->lifetime().make_state<
				std::unique_ptr<Ui::SearchFieldController>>(
					std::move(search.controller));
			(*searchController)->queryChanges(
			) | rpl::on_next([=](const QString &value) {
				*query = value;
				FillSearchResults(
					results,
					controller,
					showOther,
					sections,
					value);
			}, row->lifetime());
			return SectionBuilder::WidgetToAdd{ .widget = std::move(result) };
		});
	}
	builder.scope(std::move(content), query->value(
	) | rpl::map([](const QString &value) {
		return value.trimmed().isEmpty();
	}));
}

// Grid

const char *kCardSvgs[] = {
	R"exd(<svg xmlns="http://www.w3.org/2000/svg" height="24" viewBox="0 -960 960 960" width="24"><path fill="#ffffff" d="M480-60.78q-85.86 0-162.3-33.2-76.44-33.19-133.48-90.24-57.05-57.04-90.24-133.49-33.2-76.45-33.2-162.32 0-86.93 33.63-163.32 33.63-76.39 91.68-133.22 58.04-56.82 135.39-89.74 77.35-32.91 165.16-32.91 83.62 0 158.3 28.91 74.67 28.92 131.28 79.96 56.61 51.05 89.8 120.77 33.2 69.72 33.2 150.45 0 118.39-70.85 188.37t-178.2 69.98h-60.99q-6.74 0-9.96 3.87-3.22 3.87-3.22 9.3 0 10.87 11.61 26.59t11.61 41.89q0 54.52-33.72 86.43-33.72 31.92-85.5 31.92ZM309.78-457q17-17 17-43t-17-43q-17-17-43-17t-43 17q-17 17-17 43t17 43q17 17 43 17t43-17Zm116.61-154.91q17-17 17-43t-17-43q-17-17-43-17t-43 17q-17 17-17 43t17 43q17 17 43 17t43-17Zm193.22 0q17-17 17-43t-17-43q-17-17-43-17t-43 17q-17 17-17 43t17 43q17 17 43 17t43-17ZM734.52-457q17-17 17-43t-17-43q-17-17-43-17t-43 17q-17 17-17 43t17 43q17 17 43 17t43-17Z"/></svg>)exd",
	R"exd(<svg xmlns="http://www.w3.org/2000/svg" height="24" viewBox="0 -960 960 960" width="24"><path fill="#ffffff" d="m220.78-220.78-69.39 69.39q-25.22 25.22-57.91 11.61-32.7-13.61-32.7-49.09v-604.35q0-44.3 30.85-75.15 30.85-30.85 75.15-30.85h626.44q44.3 0 75.15 30.85 30.85 30.85 30.85 75.15v466.44q0 44.3-30.85 75.15-30.85 30.85-75.15 30.85H220.78ZM280-400h240q17 0 28.5-11.5T560-440q0-17-11.5-28.5T520-480H280q-17 0-28.5 11.5T240-440q0 17 11.5 28.5T280-400Zm0-120h400q17 0 28.5-11.5T720-560q0-17-11.5-28.5T680-600H280q-17 0-28.5 11.5T240-560q0 17 11.5 28.5T280-520Zm0-120h400q17 0 28.5-11.5T720-680q0-17-11.5-28.5T680-720H280q-17 0-28.5 11.5T240-680q0 17 11.5 28.5T280-640Z"/></svg>)exd",
	R"exd(<svg xmlns="http://www.w3.org/2000/svg" height="24" viewBox="0 -960 960 960" width="24"><path fill="#ffffff" d="m600.74-159.04-22.13 63.65q-5.13 15.52-18.81 25.06-13.67 9.55-30.19 9.55-26.78 0-42.96-21.87-16.17-21.87-6.48-48.09l144.09-398.04q6.7-17.22 21.5-27.61t33.02-10.39h41.87q18.22 0 33.02 10.39 14.81 10.39 21.51 27.61l144.08 397.91q9.7 25.78-6.26 47.94-15.96 22.15-43.3 22.15-16.96 0-30.7-9.55-13.74-9.54-19.87-26.06l-21.56-62.65H600.74Zm-252.31-213.7L188-212.74q-15.52 15.52-36.83 15.46-21.3-.07-37.26-16.02-15.52-15.53-15.52-37.33 0-21.8 15.52-37.33l161-161q-40.65-41.78-70.56-87.06-29.92-45.28-51.66-97.2h116.79q15.48 29.96 34.91 56.13 19.44 26.18 45.17 53.48 31.87-34.13 64.83-88.83 32.96-54.69 49.26-100.78H70.39q-22.09 0-37.54-15.45-15.46-15.46-15.46-37.55 0-22.08 15.46-37.54 15.45-15.46 37.54-15.46h227v-27q0-22.08 15.46-37.54 15.45-15.46 37.54-15.46t37.54 15.46q15.46 15.46 15.46 37.54v27h227q22.09 0 37.54 15.46 15.46 15.46 15.46 37.54 0 22.09-15.46 37.55-15.45 15.45-37.54 15.45H575.3q-22.13 69.18-64.97 144.61-42.85 75.44-87.24 121.09l68.87 70.3-39.61 110.83-103.92-106.35Zm285.22 117.7h130.44l-65.22-189.31-65.22 189.31Z"/></svg>)exd",
	R"exd(<svg xmlns="http://www.w3.org/2000/svg" height="24" viewBox="0 -960 960 960" width="24"><path fill="#ffffff" d="M246.78-62.48q-43.72 0-74.86-31.14-31.14-31.13-31.14-74.86v-386.43q0-43.73 31.14-74.87 31.14-31.13 74.86-31.13h24.74v-63.61q0-87.52 60.76-148.85T480-934.7q86.96 0 147.72 61.33 60.76 61.33 60.76 148.85v63.61h24.74q43.72 0 74.86 31.13 31.14 31.14 31.14 74.87v386.43q0 43.73-31.14 74.86-31.14 31.14-74.86 31.14H246.78ZM536.5-305.2q23.5-23.5 23.5-56.5t-23.5-56.5Q513-441.7 480-441.7t-56.5 23.5Q400-394.7 400-361.7t23.5 56.5q23.5 23.5 56.5 23.5t56.5-23.5ZM377.52-660.91h204.96v-63.61q0-43.41-29.63-73.79Q523.22-828.7 480-828.7t-72.85 30.39q-29.63 30.38-29.63 73.79v63.61Z"/></svg>)exd",
	R"exd(<svg xmlns="http://www.w3.org/2000/svg" height="24" viewBox="0 -960 960 960" width="24"><path fill="#ffffff" d="M409-149q-29-29-29-71t29-71q29-29 71-29t71 29q29 29 29 71t-29 71q-29 29-71 29t-71-29Zm209.83-388.13q65.52 22.87 119.95 62.61 22.26 16.13 23.05 44.02.78 27.89-19.48 48.15-19.83 19.83-48.22 21.18-28.39 1.34-51.78-13.79-35.18-22.6-75.81-35.06T480-422.48q-45.35 0-85.7 12.18-40.34 12.17-75.52 34.78-23.95 15.13-52.63 13.85-28.67-1.29-48.5-21.11-19.82-20.26-19.26-47.87.57-27.61 22.83-43.74 54.43-39.74 119.95-62.68Q406.7-560 480-560q73.3 0 138.83 22.87Zm92.43-223q108.52 39.87 195.96 112.04 22.82 18.7 24.39 46.81 1.56 28.11-19.26 48.93-19.83 19.83-48.22 20.61-28.39.78-51.78-16.91-69.74-54.48-153.59-84.15-83.85-29.68-178.76-29.68T301.24-632.8q-83.85 29.67-153.59 84.15-23.39 17.69-51.5 16.91-28.11-.78-47.93-20.61-20.83-20.82-19.55-48.93 1.29-28.11 24.11-46.81 87.44-72.17 195.96-112.04Q357.26-800 480-800t231.26 39.87Z"/></svg>)exd",
	R"exd(<svg xmlns="http://www.w3.org/2000/svg" height="24" viewBox="0 -960 960 960" width="24"><path fill="#ffffff" d="M193.78-100.78q-39.08 0-66.32-27.24-27.24-27.24-27.24-66.33v-121.61q0-15.52 10.54-26.84 10.54-11.33 26.07-15.03 36.73-9.69 61.47-36.78 24.74-27.09 24.74-64.26 0-37.3-24.45-63.89-24.46-26.59-61.2-36.72-14.96-4.13-25.78-15.74-10.83-11.61-10.83-26.56v-124.44q0-38.65 27.18-65.82 27.17-27.18 66.39-27.18h114.08q10.96-51 53.07-87.19 42.11-36.2 97.37-36.2 58.22 0 100.89 36.2 42.68 36.19 50.11 87.19h115.78q38.65 0 66.11 27.18 27.46 27.17 27.46 65.82v131.74q36 20.26 58.85 56.52 22.84 36.26 22.84 79.09 0 44.96-22.84 82.07-22.85 37.1-58.85 53.54v128.91q0 39.09-27.46 66.33-27.46 27.24-66.11 27.24H193.78Z"/></svg>)exd",
	R"exd(<svg xmlns="http://www.w3.org/2000/svg" height="24" viewBox="0 0 24 24" width="24"><path fill="#ffffff" d="M11 3.5c.7 4.4 2.9 6.6 7.3 7.3-4.4.7-6.6 2.9-7.3 7.3-.7-4.4-2.9-6.6-7.3-7.3 4.4-.7 6.6-2.9 7.3-7.3Z"/><path fill="#ffffff" d="M18.2 15c.3 1.7 1 2.4 2.7 2.7-1.7.3-2.4 1-2.7 2.7-.3-1.7-1-2.4-2.7-2.7 1.7-.3 2.4-1 2.7-2.7Z"/></svg>)exd",
	R"exd(<svg xmlns="http://www.w3.org/2000/svg" height="24" viewBox="0 -960 960 960" width="24"><path fill="#ffffff" d="M480.57-100.78q-78.4 0-147.57-29.91-69.17-29.92-120.5-81.24-51.33-51.33-81.24-120.5-29.91-69.18-29.91-147.57 0-78.39 29.91-147.57 29.91-69.17 81.24-120.5 51.33-51.32 120.5-81.24 69.17-29.91 147.57-29.91 83.13 0 157.19 33.87 74.07 33.87 127.89 96.74v-41.56q0-18.7 12.92-31.33 12.91-12.63 31.6-12.63 18.7 0 31.33 12.63 12.63 12.63 12.63 31.33V-613q0 22.09-15.46 37.54Q823.22-560 801.13-560H643.96q-18.7 0-31.89-13.2-13.2-13.19-13.2-31.89 0-18.69 12.91-31.61 12.92-12.91 31.61-12.91h49.65q-39.3-49.22-94.78-76.41-55.48-27.2-117.69-27.2-114.18 0-193.7 79.52-79.52 79.53-79.52 193.7 0 114.17 79.52 193.7 79.52 79.52 193.7 79.52 89.91 0 160.67-52.2 70.76-52.19 97.59-135.41 6.69-19.96 24.5-30.5 17.8-10.54 38.89-7.41 22.08 3.13 35.48 19.3 13.39 16.17 7.69 35.7-32.95 121.26-133.91 198.89-100.96 77.63-230.91 77.63ZM524.52-496l94.91 94.35q12.7 12.69 12.7 31.39 0 18.69-12.7 31.39-12.69 12.7-31.39 12.7-18.69 0-31.39-12.7L451.43-444.09q-7.69-7.69-11.54-17.17-3.85-9.48-3.85-20.31v-154.47q0-18.7 12.92-31.33Q461.87-680 480.57-680q18.69 0 31.32 12.63 12.63 12.63 12.63 31.33V-496Z"/></svg>)exd",
	R"exd(<svg xmlns="http://www.w3.org/2000/svg" height="24" viewBox="0 -960 960 960" width="24"><path fill="#ffffff" d="M441.61-137.02q-18.74-6.98-33.7-21.37l-70.13-64.13Q232.91-317.83 146.85-415.3 60.78-512.78 60.78-634q0-102.48 68.09-171.13 68.09-68.65 170.56-68.65 51.87 0 98.31 19.95 46.43 19.96 81.69 56.7 35.27-36.74 81.7-56.7 46.44-19.95 98.3-19.95 102.48 0 171.42 68.65 68.93 68.65 68.93 171.13 0 121.22-86.41 219.2-86.41 97.97-193.28 193.84l-68.57 63.13q-14.95 14.4-33.98 21.09-19.02 6.7-38.11 6.7-19.08 0-37.82-6.98Z"/></svg>)exd",
};

struct CategoryCard {
	rpl::producer<QString> (*title)();
	rpl::producer<QString> (*about)();
	const style::icon *icon = nullptr;
	Type (*target)() = nullptr;
	QColor color;
};

void AddCategoryGrid(SectionBuilder &builder) {
	const auto controller = builder.controller();
	if (!controller) {
		return;
	}
	const auto showOther = builder.showOther();
	builder.add([=](const WidgetContext &ctx) {
		const auto cards = std::make_shared<std::vector<CategoryCard>>(
			std::vector<CategoryCard>{
			{ [] { return tr::lng_exd_appearance(); },
				[] { return tr::lng_exd_cat_appearance_about(); },
				&st::menuIconPalette,
				ExdAppearanceId,
				QColor(0x8E, 0x6C, 0xEF) },
			{ [] { return tr::lng_exd_cat_messages(); },
				[] { return tr::lng_exd_cat_messages_about(); },
				&st::exdIconChats,
				ExdGeneralId,
				QColor(0x3A, 0x9B, 0xF0) },
			{ [] { return tr::lng_exd_cat_translate(); },
				[] { return tr::lng_exd_cat_translate_about(); },
				&st::exdIconTranslate,
				ExdChatsId,
				QColor(0x26, 0xB0, 0xA2) },
			{ [] { return tr::lng_exd_cat_privacy(); },
				[] { return tr::lng_exd_cat_privacy_about(); },
				&st::menuIconLock,
				ExdPrivacyId,
				QColor(0x5B, 0x6B, 0xE8) },
			{ [] { return tr::lng_exd_cat_network(); },
				[] { return tr::lng_exd_cat_network_about(); },
				&st::menuIconNetwork,
				ExdNetworkId,
				QColor(0xF0, 0x8A, 0x3A) },
			{ [] { return tr::lng_exd_cat_plugins(); },
				[] { return tr::lng_exd_cat_plugins_about(); },
				&st::exdIconPlugins,
				ExdPluginsId,
				QColor(0xE2, 0x55, 0x7B) },
			{ [] { return tr::lng_exd_ai_chat(); },
				[] { return tr::lng_exd_cat_ai_about(); },
				&st::exdMenuIconAi,
				ExdAiChatId,
				QColor(0x9B, 0x5C, 0xE6) },
			{ [] { return tr::lng_exd_cat_updates(); },
				[] { return tr::lng_exd_cat_updates_about(); },
				&st::menuIconRestore,
				ExdUpdatesId,
				QColor(0x3C, 0xB3, 0x71) },
			{ [] { return tr::lng_exd_cat_support(); },
				[] { return tr::lng_exd_cat_support_about(); },
				&st::menuIconLike,
				ExdSupportId,
				QColor(0xF2, 0x54, 0x5B) },
		});
		const auto count = int(cards->size());
		const auto rows = (count + 1) / 2;
		const auto cardHeight = std::max(
			st::exdCategoryCardHeight,
			(st::exdCategoryCardPadding * 3 / 2
				+ st::semiboldFont->height
				+ st::exdCategoryAboutSkip
				+ 2 * st::exdCategoryAboutFont->height));
		const auto skip = st::exdCategoryCardSkip;
		const auto joined = style::Md3Grouped();
		auto result = object_ptr<Ui::FixedHeightWidget>(
			ctx.container,
			rows * cardHeight + (rows - 1) * skip + (joined ? skip : 0));
		const auto grid = result.data();
		if (joined) {
			grid->setProperty("md3GroupedRow", true);
		}
		struct State {
			int over = -1;
			int overWas = -1;
			Ui::Animations::Simple overAnimation;
			int pressed = -1;
			std::vector<QString> titles;
			std::vector<QString> abouts;
			std::vector<QImage> icons;
		};
		const auto state = grid->lifetime().make_state<State>();
		for (const auto &card : *cards) {
			state->titles.push_back(QString());
			state->abouts.push_back(QString());
		}
		for (auto i = 0; i != count; ++i) {
			(*cards)[i].title() | rpl::on_next([=](const QString &text) {
				state->titles[i] = text;
				grid->update();
			}, grid->lifetime());
			(*cards)[i].about() | rpl::on_next([=](const QString &text) {
				state->abouts[i] = text;
				grid->update();
			}, grid->lifetime());
		}
		const auto cardRect = [=](int index) {
			const auto width = (grid->width() - skip) / 2;
			const auto wide = (count % 2) && (index == count - 1);
			return QRect(
				wide ? 0 : (index % 2) * (width + skip),
				(index / 2) * (cardHeight + skip),
				wide ? grid->width() : width,
				cardHeight);
		};
		const auto cardAt = [=](QPoint point) {
			for (auto i = 0; i != count; ++i) {
				if (cardRect(i).contains(point)) {
					return i;
				}
			}
			return -1;
		};
		grid->paintRequest() | rpl::on_next([=] {
			auto p = QPainter(grid);
			auto hq = PainterHighQualityEnabler(p);
			const auto radius = st::exdCategoryCardRadius;
			const auto tile = st::exdCategoryTileSize;
			const auto padding = st::exdCategoryCardPadding;
			const auto md3 = style::Md3Enabled();
			const auto mix = [](QColor a, QColor b, float64 k) {
				return QColor(
					int(a.red() + (b.red() - a.red()) * k),
					int(a.green() + (b.green() - a.green()) * k),
					int(a.blue() + (b.blue() - a.blue()) * k));
			};
			const auto md3Card = mix(st::windowBg->c, st::windowFg->c, 0.055);
			const auto md3Tile = mix(md3Card, st::windowBgActive->c, 0.22);
			const auto big = float64(radius);
			const auto small = style::ConvertScale(4.);
			const auto shape = [&](int index) {
				const auto r = QRectF(cardRect(index));
				auto path = QPainterPath();
				if (!joined) {
					path.addRoundedRect(r, big, big);
					return path;
				}
				const auto row = index / 2;
				const auto left = (index % 2) == 0;
				const auto tl = (row == 0 && left) ? big : small;
				const auto tr = (row == 0 && !left) ? big : small;
				const auto br = small;
				const auto bl = small;
				path.moveTo(r.left() + tl, r.top());
				path.lineTo(r.right() - tr, r.top());
				path.quadTo(r.right(), r.top(), r.right(), r.top() + tr);
				path.lineTo(r.right(), r.bottom() - br);
				path.quadTo(r.right(), r.bottom(), r.right() - br, r.bottom());
				path.lineTo(r.left() + bl, r.bottom());
				path.quadTo(r.left(), r.bottom(), r.left(), r.bottom() - bl);
				path.lineTo(r.left(), r.top() + tl);
				path.quadTo(r.left(), r.top(), r.left() + tl, r.top());
				path.closeSubpath();
				return path;
			};
			for (auto i = 0; i != count; ++i) {
				const auto rect = cardRect(i);
				const auto path = shape(i);
				p.setPen(Qt::NoPen);
				p.fillPath(path, md3 ? QBrush(md3Card) : st::windowBgOver->b);
				const auto overProgress = state->overAnimation.value(1.);
				const auto overAlpha = (i == state->over)
					? overProgress
					: (i == state->overWas)
					? (1. - overProgress)
					: 0.;
				if (overAlpha > 0.) {
					auto over = st::windowFg->c;
					over.setAlphaF(0.07 * overAlpha);
					p.fillPath(path, over);
				}
				const auto tileRect = QRect(
					rect.x() + padding,
					rect.y() + (rect.height() - tile) / 2,
					tile,
					tile);
				p.setBrush(md3 ? md3Tile : (*cards)[i].color);
				p.drawRoundedRect(
					tileRect,
					st::exdCategoryTileRadius,
					st::exdCategoryTileRadius);
				const auto iconSize = tile * 3 / 5;
				const auto ratio = style::DevicePixelRatio();
				if (state->icons.size() <= size_t(i)) {
					state->icons.resize(count);
				}
				auto &image = state->icons[i];
				const auto iconColor = md3
					? st::windowBgActive->c
					: QColor(255, 255, 255);
				if (image.width() != iconSize * ratio
					|| image.text(u"exd_color"_q) != iconColor.name()) {
					image = QImage(
						QSize(iconSize, iconSize) * ratio,
						QImage::Format_ARGB32_Premultiplied);
					image.fill(Qt::transparent);
					image.setDevicePixelRatio(ratio);
					{
						auto q = QPainter(&image);
						QSvgRenderer(QByteArray(kCardSvgs[std::min(
							i,
							int(std::size(kCardSvgs)) - 1)])).render(
							&q,
							QRectF(0, 0, iconSize, iconSize));
						if (md3) {
							q.setCompositionMode(
								QPainter::CompositionMode_SourceIn);
							q.fillRect(
								QRect(0, 0, iconSize, iconSize),
								iconColor);
						}
					}
					image.setText(u"exd_color"_q, iconColor.name());
				}
				p.drawImage(
					QRect(
						tileRect.x() + (tile - iconSize) / 2,
						tileRect.y() + (tile - iconSize) / 2,
						iconSize,
						iconSize),
					image);
				const auto textLeft = tileRect.x() + tile + st::exdCategoryTitleSkip;
				const auto textWidth = rect.x() + rect.width() - padding - textLeft;
				const auto &aboutFont = st::exdCategoryAboutFont;
				const auto aboutText = [&] {
					const auto &text = state->abouts[i];
					if (aboutFont->width(text) <= textWidth) {
						return QStringList{ text };
					}
					auto first = QString();
					const auto words = text.split(' ', Qt::SkipEmptyParts);
					auto used = 0;
					for (; used != int(words.size()); ++used) {
						const auto next = first.isEmpty()
							? words[used]
							: (first + ' ' + words[used]);
						if (aboutFont->width(next) > textWidth) {
							break;
						}
						first = next;
					}
					if (first.isEmpty()) {
						return QStringList{ aboutFont->elided(text, textWidth) };
					}
					const auto rest = QStringList(
						words.begin() + used,
						words.end()).join(' ');
					return QStringList{
						first,
						aboutFont->elided(rest, textWidth),
					};
				}();
				const auto aboutLines = int(aboutText.size());
				const auto textHeight = st::semiboldFont->height
					+ st::exdCategoryAboutSkip
					+ aboutLines * aboutFont->height;
				auto top = rect.y() + (rect.height() - textHeight) / 2;
				p.setPen(st::windowBoldFg);
				p.setFont(st::semiboldFont);
				p.drawText(
					QRect(textLeft, top, textWidth, st::semiboldFont->height),
					Qt::AlignLeft | Qt::AlignTop,
					st::semiboldFont->elided(state->titles[i], textWidth));
				top += st::semiboldFont->height + st::exdCategoryAboutSkip;
				p.setPen(st::windowSubTextFg);
				p.setFont(aboutFont);
				p.drawText(
					QRect(
						textLeft,
						top,
						textWidth,
						aboutLines * aboutFont->height),
					Qt::AlignLeft | Qt::AlignTop,
					aboutText.join(QChar('\n')));
			}
		}, grid->lifetime());
		grid->setMouseTracking(true);
		grid->events(
		) | rpl::on_next([=](not_null<QEvent*> e) {
			const auto type = e->type();
			if (type == QEvent::MouseMove) {
				const auto over = cardAt(
					static_cast<QMouseEvent*>(e.get())->pos());
				if (state->over != over) {
					state->overWas = state->over;
					state->over = over;
					state->overAnimation.stop();
					state->overAnimation.start(
						[=] { grid->update(); },
						0.,
						1.,
						st::exdCategoryHoverDuration,
						anim::easeOutCubic);
					grid->setCursor((over >= 0)
						? style::cur_pointer
						: style::cur_default);
					grid->update();
				}
			} else if (type == QEvent::Leave) {
				const auto over = -1;
				if (state->over != over) {
					state->overWas = state->over;
					state->over = over;
					state->overAnimation.stop();
					state->overAnimation.start(
						[=] { grid->update(); },
						0.,
						1.,
						st::exdCategoryHoverDuration,
						anim::easeOutCubic);
				}
				grid->update();
			} else if (type == QEvent::MouseButtonPress) {
				state->pressed = cardAt(
					static_cast<QMouseEvent*>(e.get())->pos());
			} else if (type == QEvent::MouseButtonRelease) {
				const auto index = cardAt(
					static_cast<QMouseEvent*>(e.get())->pos());
				const auto pressed = std::exchange(state->pressed, -1);
				if (index >= 0 && index == pressed) {
					const auto target = (*cards)[index].target();
					crl::on_main(controller, [=] {
						if (target == ExdPluginsId() && controller) {
							Exd::Plugins::ShowPluginsWindow(controller);
						} else {
							if (target == ExdAiChatId()) {
								ShowExdAiBox(controller);
							} else {
								showOther(target);
							}
						}
					});
				}
			}
		}, grid->lifetime());
		return SectionBuilder::WidgetToAdd{
			.widget = std::move(result),
			.margin = st::exdCategoryGridPadding,
		};
	});
}



// Appearance


// Chats


// Plugins


void PartPluginsEngineMain(SectionBuilder &builder) {
	const auto controller = builder.controller();

	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_plugins_settings());
	builder.card([&] {
		AddIconToggle(
			builder,
			u"plugins_developer_mode"_q,
			tr::lng_exd_plugins_developer(),
			st::menuIconExperimental);
		AddIconToggle(
			builder,
			u"plugins_compact_view"_q,
			tr::lng_exd_plugins_compact(),
			st::menuIconCollapse);
		const auto unknownStates = std::make_shared<rpl::event_stream<bool>>();
		const auto unknown = builder.addButton({
			.id = u"exd/plugins_unknown_sources"_q,
			.title = tr::lng_exd_plugins_unknown(),
			.icon = { &st::menuIconDownload },
			.toggled = unknownStates->events_starting_with(
				Exd::Bool(u"plugins_unknown_sources"_q)),
		});
		if (unknown) {
			unknown->toggledChanges(
			) | rpl::filter([](bool value) {
				return value != Exd::Bool(u"plugins_unknown_sources"_q);
			}) | rpl::on_next([=](bool value) {
				if (!value) {
					Config().setBool(u"plugins_unknown_sources"_q, false);
					return;
				}
				Exd::Plugins::ShowUnknownSourcesWarning(
					controller,
					[=](bool allowed) {
						if (allowed) {
							Config().setBool(
								u"plugins_unknown_sources"_q,
								true);
						} else {
							unknownStates->fire(false);
						}
					});
			}, unknown->lifetime());
		}
		AddIconToggle(
			builder,
			u"plugins_safe_mode"_q,
			tr::lng_exd_plugins_safe(),
			st::menuIconExdDisable);
		AddIconToggle(
			builder,
			u"plugins_no_auto_safe"_q,
			tr::lng_exd_no_auto_safe(),
			st::menuIconRestore);
		builder.addButton({
			.id = u"exd/plugins_export"_q,
			.title = tr::lng_exd_plugins_export(),
			.icon = { &st::menuIconExport },
			.onClick = [=] {
				FileDialog::GetFolder(
					Core::App().getFileDialogParent(),
					tr::lng_exd_plugins_export(tr::now),
					QString(),
					[=](QString &&folder) {
						const auto count = Exd::Plugins::ExportAll(folder);
						controller->showToast(tr::lng_exd_plugins_exported(
							tr::now,
							lt_count,
							count));
					});
			},
		});
	});
	AddAbout(builder, tr::lng_exd_plugins_safe_about());
}

void PartPluginsLinks(SectionBuilder &builder) {
	const auto controller = builder.controller();
	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_links());
	builder.card([&] {
		AddLink(
			builder,
			u"plugins_docs"_q,
			tr::lng_exd_plugins_docs(),
			QString(),
			u"https://exdesktop.xyz/docs/"_q,
			{ &st::menuIconFaq });
		for (const auto &source : Exd::PluginTrust::Sources()) {
			if (source.id == 2189715950ULL
				|| source.id == 2562664432ULL
				|| source.username.compare(
					u"exteraPlugins"_q,
					Qt::CaseInsensitive) == 0) {
				continue;
			}
			const auto bare = source.id;
			const auto username = source.username;
			const auto channel = controller
				? controller->session().data().channelLoaded(ChannelId(bare))
				: nullptr;
			builder.addButton({
				.id = u"exd/trusted_"_q + QString::number(bare),
				.title = rpl::single(channel
					? channel->name()
					: !username.isEmpty()
					? (u"@"_q + username)
					: tr::lng_exd_trusted_channel(
						tr::now,
						lt_id,
						QString::number(bare))),
				.icon = { &st::menuIconChannel },
				.onClick = [=] {
					if (channel) {
						controller->showPeerHistory(
							channel,
							Window::SectionShow::Way::Forward);
					} else if (!username.isEmpty()) {
						UrlClickHandler::Open(u"https://t.me/"_q + username);
					}
				},
			});
		}
	});
	builder.addSkip();
}

void BuildPluginsEngine(SectionBuilder &builder) {
	PartPluginsEngineMain(builder);
	PartPluginsSecurity(builder);
	PartPluginsGuard(builder);
	PartPluginsSdk(builder);
	PartPluginsPort(builder);
	PartPluginsLinks(builder);
}

// AI Chat

void PartAiChat(SectionBuilder &builder, bool boxed);

void BuildAiChat(SectionBuilder &builder) {
	if (WideLayout(builder)) {
		PartAiChat(builder, false);
		return;
	}
	builder.add([=](const WidgetContext &ctx) {
		auto header = object_ptr<Ui::VerticalLayout>(ctx.container);
		const auto raw = header.data();
		const auto aiTitle = raw->add(
			object_ptr<Ui::FlatLabel>(
				raw,
				tr::lng_exd_ai_chat(),
				st::exdInstallName),
			st::exdAiHeaderTitlePadding,
			style::al_top);
		{
			const auto badge = Ui::NewBadge::CreateNewBadge(
				raw,
				tr::lng_exd_beta());
			aiTitle->geometryValue(
			) | rpl::on_next([=](QRect geometry) {
				badge->move(
					geometry.x() + geometry.width() + st::normalFont->spacew,
					geometry.y()
						+ (geometry.height() - badge->height()) / 2);
			}, badge->lifetime());
		}
		raw->add(
			object_ptr<Ui::FlatLabel>(
				raw,
				tr::lng_exd_ai_header_about(),
				st::exdAppIconAuthor),
			st::exdAiHeaderAboutPadding,
			style::al_top);
		return SectionBuilder::WidgetToAdd{ .widget = std::move(header) };
	});
	builder.addDivider();
	PartAiChat(builder, false);
}

void PartAiChat(SectionBuilder &builder, bool boxed) {
	const auto controller = builder.controller();
	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_ai_general());
	builder.card([&] {
		if (!boxed) builder.addButton({
			.id = u"exd/ai_open"_q,
			.title = tr::lng_exd_ai_open(),
			.icon = { &st::exdMenuIconAi },
			.onClick = [=] {
				if (controller) {
					Exd::ShowAiChat(controller);
				}
			},
			.keywords = { u"ai"_q, u"gemini"_q },
		});
		AddToggle(
			builder,
			u"ai_chat_main"_q,
			tr::lng_exd_ai_main_button(),
			{ u"ai"_q, u"main"_q, u"button"_q },
			nullptr,
			false,
			&st::menuIconSettings);
		AddChoice(
			builder,
			u"ai_chat_llm_provider"_q,
			tr::lng_exd_ai_service,
			{
				&tr::lng_exd_ai_provider_builtin,
				&tr::lng_exd_port_provider_openai,
				&tr::lng_exd_port_provider_anthropic,
				&tr::lng_exd_port_provider_openrouter,
				&tr::lng_exd_port_provider_groq,
				&tr::lng_exd_port_provider_deepseek,
				&tr::lng_exd_port_provider_ollama,
				&tr::lng_exd_port_provider_lmstudio,
				&tr::lng_exd_port_provider_custom,
				&tr::lng_exd_port_provider_gemini,
			},
			{ u"ai"_q, u"provider"_q, u"openai"_q, u"ollama"_q },
			nullptr,
			&st::exdIconWebsite);
		const auto aiCustom = [] {
			return rpl::single(
				Exd::Int(u"ai_chat_llm_provider"_q)
			) | rpl::then(
				Config().intChanges(u"ai_chat_llm_provider"_q)
			) | rpl::map([](int value) { return value > 0; });
		};
		const auto addLlmField = [&](
				const QString &key,
				const Phrase *title,
				const style::icon &icon,
				const Phrase *placeholder,
				bool secret) {
			builder.addButton({
				.id = u"exd/"_q + key,
				.title = (*title)(),
				.icon = { &icon },
				.label = Config().stringChanges(
					key
				) | rpl::map([=](const QString &value) {
					return value.trimmed().isEmpty()
						? tr::lng_exd_guard_llm_model_default(tr::now)
						: secret
						? tr::lng_exd_premium_gemini_set(tr::now)
						: value.trimmed();
				}),
				.onClick = [=] {
					if (controller) {
						ShowStringBox(
							controller,
							key,
							(*title)(),
							(*placeholder)());
					}
				},
				.shown = aiCustom(),
			});
		};
		addLlmField(
			u"ai_chat_llm_key"_q,
			&tr::lng_exd_port_key,
			st::menuIcon2SV,
			&tr::lng_exd_port_key_placeholder,
			true);
		addLlmField(
			u"ai_chat_llm_model"_q,
			&tr::lng_exd_port_model,
			st::menuIconCustomize,
			&tr::lng_exd_guard_llm_model_placeholder,
			false);
		addLlmField(
			u"ai_chat_llm_endpoint"_q,
			&tr::lng_exd_port_endpoint,
			st::menuIconLink,
			&tr::lng_exd_port_endpoint_placeholder,
			false);
		builder.addButton({
			.id = u"exd/ai_key"_q,
			.title = tr::lng_exd_ai_key(),
			.icon = { &st::menuIconLock },
			.label = Config().stringChanges(
				u"ai_chat_key"_q
			) | rpl::map([](const QString &key) {
				return key.trimmed().isEmpty()
					? tr::lng_exd_ai_key_missing(tr::now)
					: tr::lng_exd_ai_key_set(tr::now);
			}),
			.onClick = [=] {
				if (controller) {
					Exd::ShowKeyBox(controller);
				}
			},
			.shown = aiCustom() | rpl::map([](bool custom) { return !custom; }),
		});
		AddChoice(
			builder,
			u"ai_chat_model"_q,
			tr::lng_exd_ai_model,
			{
				&tr::lng_exd_ai_model_flash,
				&tr::lng_exd_ai_model_pro,
				&tr::lng_exd_ai_model_lite,
			},
			{},
			nullptr,
			&st::menuIconCustomize,
			aiCustom() | rpl::map([](bool custom) { return !custom; }));
		AddChoice(
			builder,
			u"ai_chat_role"_q,
			tr::lng_exd_ai_role,
			{
				&tr::lng_exd_ai_role_assistant,
				&tr::lng_exd_ai_role_translator,
				&tr::lng_exd_ai_role_editor,
				&tr::lng_exd_ai_role_summary,
			},
			{},
			nullptr,
			&st::menuIconProfile);
		AddChoice(
			builder,
			u"ai_chat_history"_q,
			tr::lng_exd_ai_history,
			{
				&tr::lng_exd_ai_history_none,
				&tr::lng_exd_ai_history_10,
				&tr::lng_exd_ai_history_30,
				&tr::lng_exd_ai_history_all,
			},
			{},
			nullptr,
			&st::menuIconRestore);
	});
	AddAbout(builder, tr::lng_exd_ai_history_about());

	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_ai_generation());
	builder.card([&] {
		AddToggle(
			builder,
			u"ai_chat_streaming"_q,
			tr::lng_exd_ai_streaming(),
			{},
			tr::lng_exd_ai_streaming_about(),
			false,
			&st::menuIconEdit);
	});
	builder.addDivider();

	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_ai_temperature());
	builder.card([&] {
		auto values = std::vector<int>();
		for (auto i = 0; i <= 20; ++i) {
			values.push_back(i);
		}
		AddSlider(
			builder,
			u"ai_chat_temperature"_q,
			tr::lng_exd_ai_temperature,
			std::move(values),
			{ &tr::lng_exd_ai_temperature_min, &tr::lng_exd_ai_temperature_max },
			[](int value) {
				return QString::number(value / 10.0, 'f', 1);
			},
			false);
	});
	AddAbout(builder, tr::lng_exd_ai_temperature_about());
	AddAbout(builder, tr::lng_exd_ai_about());
}

// Navigation

void BuildIcons(SectionBuilder &builder) {
	const auto controller = builder.controller();
	builder.add([=](const WidgetContext &ctx) {
		auto list = object_ptr<Ui::VerticalLayout>(ctx.container);
		Exd::IconPacks::FillSection(list.data(), controller);
		return SectionBuilder::WidgetToAdd{ .widget = std::move(list) };
	});
}

void BuildNavigation(SectionBuilder &builder) {
	builder.addSkip();
	builder.add([=](const WidgetContext &ctx) {
		auto list = object_ptr<Ui::VerticalLayout>(ctx.container);
		Exd::Navigation::FillSettings(list.data());
		return SectionBuilder::WidgetToAdd{ .widget = std::move(list) };
	});
}

// Other


// Main


void BuildMessages(SectionBuilder &builder) {
	AddCategorySearch(builder, { ExdGeneralId() }, [&] {
		PartChats4(builder);
		PartInlineResults(builder);
		PartChats5(builder);
		PartChats3(builder);
		PartChats8(builder);
		PartChats2(builder);
		PartChats7(builder);
	});
}

void PartPremium(SectionBuilder &builder);

void BuildAppearance(SectionBuilder &builder) {
	AddCategorySearch(builder, {
		ExdAppearanceId(),
		ExdNavigationId(),
	}, [&] {
		PartAppearance0(builder);
		PartWinter(builder);
		PartAppearance1(builder);
		PartAppearance2(builder);
		PartAppearance4(builder);
		PartGeneral3(builder);
		PartChats0(builder);
		PartPremium(builder);
		builder.addSkip();
		builder.addSubsectionTitle(tr::lng_exd_group_navigation());
		builder.card([&] {
			builder.addSectionButton({
				.title = tr::lng_exd_nav_title(),
				.targetSection = ExdNavigationId(),
				.icon = { &st::menuIconReorder },
			});
		});
	});
}

void BuildTranslate(SectionBuilder &builder) {
	AddCategorySearch(builder, { ExdChatsId() }, [&] {
		PartGeneral2(builder);
	});
}

void BuildPlugins(SectionBuilder &builder) {
	AddCategorySearch(builder, {
		ExdPluginsId(),
		ExdPluginsEngineId(),
		ExdAiChatId(),
	}, [] {
	});
}

void PartAyuInner(SectionBuilder &builder);

void PartAyu(SectionBuilder &builder) {
	builder.addSkip();
	builder.addSubsectionTitle(rpl::single(u"AyuGram"_q));
	builder.card([&] {
		AddToggle(
			builder,
			u"ayu_features"_q,
			tr::lng_exd_ayu_features(),
			{ u"ayugram"_q, u"ghost"_q, u"deleted"_q },
			tr::lng_exd_ayu_features_about(),
			true,
			&st::menuIconStealth);
		builder.scope(
			[&] { PartAyuInner(builder); },
			Exd::Config::Instance().boolChanges(u"ayu_features"_q));
	});
	AddAbout(builder, rpl::combine(
		tr::lng_exd_ayu_ghost_about(),
		tr::lng_exd_ayu_about()
	) | rpl::map([](const QString &a, const QString &b) {
		return a + u"\n\n"_q + b;
	}));
}

void PartAyuInner(SectionBuilder &builder) {
	{
		AddSwitchGroup(
			builder,
			u"ghost_mode"_q,
			tr::lng_exd_ayu_ghost_mode,
			{
				{ u"ghost_read"_q, &tr::lng_exd_ayu_ghost_read },
				{ u"ghost_stories"_q, &tr::lng_exd_ayu_ghost_stories },
				{ u"ghost_online"_q, &tr::lng_exd_ayu_ghost_online },
				{ u"ghost_typing"_q, &tr::lng_exd_ayu_ghost_typing },
				{ u"ghost_offline"_q, &tr::lng_exd_ayu_ghost_offline },
			});
		AddToggle(
			builder,
			u"ayu_ghost_read_after"_q,
			tr::lng_exd_ayu_ghost_read_after());
		const auto rulesController = builder.controller();
		builder.addButton({
			.id = u"exd/chat_rules"_q,
			.title = tr::lng_exd_rules_list(),
			.st = &st::settingsButtonNoIcon,
			.label = Exd::ChatRules::CountValue() | rpl::map([](int count) {
				return count ? QString::number(count) : QString();
			}),
			.onClick = [=] { Exd::ChatRules::ShowList(rulesController); },
			.keywords = { u"chat"_q, u"ghost"_q, u"exceptions"_q, u"read"_q },
		});
		AddToggle(
			builder,
			u"ayu_keep_deleted"_q,
			tr::lng_exd_ayu_save_deleted(),
			{ u"deleted"_q });
		AddToggle(
			builder,
			u"ayu_edit_history"_q,
			tr::lng_exd_ayu_edit_history(),
			{ u"edit"_q, u"history"_q });
		AddToggle(
			builder,
			u"ayu_save_bots"_q,
			tr::lng_exd_ayu_save_bots());
		AddToggle(
			builder,
			u"ayu_bypass_protection"_q,
			tr::lng_exd_ayu_bypass_protection(),
			{ u"protected"_q, u"copy"_q, u"screenshot"_q });
		AddToggle(
			builder,
			u"exd_save_ttl"_q,
			tr::lng_exd_save_ttl(),
			{ u"ttl"_q, u"view once"_q, u"self-destruct"_q },
			tr::lng_exd_save_ttl_about());
		AddToggle(
			builder,
			u"translucent_deleted"_q,
			tr::lng_exd_translucent_deleted());
		AddPreview(
			builder,
			u"deleted_mark"_q,
			st::exdPreviewBubble + st::exdPreviewSkip * 2,
			[](QPainter &p, QRect frame, int mark) {
				const auto skip = st::exdPreviewSkip;
				const auto &font = st::msgDateFont;
				const auto padding = style::ConvertScale(12);
				const auto gap = style::ConvertScale(4);
				const auto time = QLocale().toString(
					QTime(12, 30),
					QLocale::ShortFormat);
				const auto label = tr::lng_exd_message_deleted(tr::now);
				const auto &icon = (mark == 3)
					? st::exdDeletedCrossIconEmoji.icon
					: (mark == 4)
					? st::exdDeletedEyeIconEmoji.icon
					: st::exdDeletedIconEmoji.icon;
				const auto markWidth = (mark == 1)
					? (font->width(label) + font->spacew)
					: (mark >= 2)
					? (icon.width() + gap)
					: 0;
				const auto meta = markWidth + font->width(time);
				const auto bars = int(frame.width() * 0.3);
				const auto width = std::min(
					frame.width() - skip * 2,
					padding + bars + style::ConvertScale(16) + meta + padding);
				const auto bubble = QRectF(
					frame.x() + skip,
					frame.y() + skip,
					width,
					st::exdPreviewBubble);
				p.setPen(Qt::NoPen);
				p.setBrush(st::msgInBg);
				p.drawRoundedRect(
					bubble,
					st::bubbleRadiusLarge,
					st::bubbleRadiusLarge);
				const auto vertical = style::ConvertScale(8);
				PaintTextBars(
					p,
					QRectF(
						bubble.x() + padding,
						bubble.y() + vertical,
						bars,
						bubble.height() - vertical * 2),
					st::msgInDateFg,
					1);
				auto right = int(bubble.right()) - padding;
				const auto baseline = int(bubble.bottom()) - vertical;
				p.setFont(font);
				p.setPen(st::msgInDateFg);
				right -= font->width(time);
				p.drawText(right, baseline, time);
				if (mark == 1) {
					right -= markWidth;
					p.drawText(right, baseline, label);
				} else if (mark >= 2) {
					right -= markWidth;
					icon.paint(
						p,
						right,
						baseline - font->ascent + (font->ascent - icon.height()) / 2 + style::ConvertScale(1),
						frame.width(),
						st::msgInDateFg->c);
				}
			});
		AddChoice(
			builder,
			u"deleted_mark"_q,
			tr::lng_exd_deleted_mark,
			{
				&tr::lng_exd_deleted_mark_none,
				&tr::lng_exd_deleted_mark_text,
				&tr::lng_exd_deleted_mark_trash,
				&tr::lng_exd_deleted_mark_cross,
				&tr::lng_exd_deleted_mark_eye,
			},
			{ u"deleted"_q, u"mark"_q },
			[](QPainter &p, QRect rect, int mark) {
				const auto &font = st::msgDateFont;
				const auto color = st::windowSubTextFg->c;
				if (mark == 1) {
					const auto label = tr::lng_exd_message_deleted(tr::now);
					p.setFont(font);
					p.setPen(color);
					p.drawText(
						rect.x() + rect.width() - font->width(label),
						rect.y() + (rect.height() + font->ascent - font->descent) / 2,
						label);
				} else if (mark >= 2) {
					const auto &icon = (mark == 3)
						? st::exdDeletedCrossIconEmoji.icon
						: (mark == 4)
						? st::exdDeletedEyeIconEmoji.icon
						: st::exdDeletedIconEmoji.icon;
					icon.paint(
						p,
						rect.x() + rect.width() - icon.width(),
						rect.y() + (rect.height() - icon.height()) / 2,
						rect.width(),
						color);
				}
			});
		const auto controller = builder.controller();
		builder.addButton({
			.id = u"exd/ayu_clear_deleted"_q,
			.title = tr::lng_exd_ayu_clear_deleted(),
			.st = &st::settingsAttentionButton,
			.onClick = [=] {
				if (!controller) {
					return;
				}
				controller->show(Ui::MakeConfirmBox({
					.text = tr::lng_exd_ayu_clear_deleted_sure(),
					.confirmed = [=](Fn<void()> close) {
						controller->session().data().exdClearAllDeleted();
						close();
					},
					.confirmText = tr::lng_exd_ayu_clear_deleted_button(),
					.confirmStyle = &st::attentionBoxButton,
				}));
			},
		});
	}
}

void PartPremium(SectionBuilder &builder) {
	const auto controller = builder.controller();
	const auto settings = &Core::App().settings();
	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_premium_title());
	builder.card([&] {
		AddToggle(
			builder,
			u"local_premium"_q,
			tr::lng_exd_premium_limits(),
			{ u"premium"_q },
			tr::lng_exd_premium_limits_about(),
			true);
		AddToggle(
			builder,
			u"premium_no_ads"_q,
			tr::lng_exd_premium_no_ads(),
			{ u"premium"_q, u"ads"_q });
		AddCoreToggle(
			builder,
			u"premium_translate_chats"_q,
			tr::lng_exd_premium_translate(),
			[=] { return settings->translateChatEnabled(); },
			[=](bool v) { settings->setTranslateChatEnabled(v); });
		AddChoice(
			builder,
			u"transcribe_provider"_q,
			tr::lng_exd_premium_transcribe,
			{
				&tr::lng_exd_premium_transcribe_telegram,
				&tr::lng_exd_premium_transcribe_gemini,
			},
			{ u"voice"_q, u"transcribe"_q });
		builder.addButton({
			.id = u"exd/premium_gemini_key"_q,
			.title = tr::lng_exd_premium_gemini_key(),
			.st = &st::settingsButtonNoIcon,
			.label = Config().stringChanges(
				u"ai_chat_key"_q
			) | rpl::map([](const QString &key) {
				return key.trimmed().isEmpty()
					? tr::lng_exd_streamer_hotkey_none(tr::now)
					: tr::lng_exd_premium_gemini_set(tr::now);
			}),
			.onClick = [=] {
				if (controller) {
					Exd::ShowKeyBox(controller);
				}
			},
		});
	});
	AddAbout(builder, tr::lng_exd_premium_about());
}

void BuildPrivacy(SectionBuilder &builder) {
	AddCategorySearch(builder, { ExdPrivacyId() }, [&] {
		PartGeneral0(builder);
		PartGeneral6(builder);
		PartGeneral7(builder);
		PartAyu(builder);
	});
}

void BuildNetwork(SectionBuilder &builder) {
	AddCategorySearch(builder, { ExdNetworkId() }, [&] {
		PartGeneral1(builder);
		PartGeneral4(builder);
		PartGeneral5(builder);
	});
}

void BuildUpdates(SectionBuilder &builder) {
	AddCategorySearch(builder, { ExdUpdatesId() }, [&] {
		PartOther2(builder);
		PartOther3(builder);
	});
}

void BuildSupport(SectionBuilder &builder) {
	AddCategorySearch(builder, { ExdSupportId() }, [&] {
		PartOther0(builder);
		PartOther1(builder);
		PartMain2(builder);
	});
}

[[nodiscard]] QString ExdSyncDateText(TimeId date) {
	return (date > 0)
		? QLocale().toString(
			base::unixtime::parse(date),
			QLocale::ShortFormat)
		: tr::lng_exd_sync_never(tr::now);
}

[[nodiscard]] QString ExdSyncError(const QString &error) {
	return (error == u"NO_BACKUP"_q)
		? tr::lng_exd_sync_empty(tr::now)
		: tr::lng_exd_sync_failed(tr::now, lt_error, error);
}

void ShowPresetSaveBox(
		not_null<Window::SessionController*> controller,
		Fn<void()> saved) {
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(tr::lng_exd_presets_save());
		const auto field = box->addRow(object_ptr<Ui::InputField>(
			box,
			st::defaultInputField,
			tr::lng_exd_presets_name()));
		field->setMaxLength(48);
		box->setFocusCallback([=] { field->setFocusFast(); });
		const auto submit = [=] {
			const auto name = field->getLastText().trimmed();
			if (name.isEmpty()) {
				field->showError();
				return;
			}
			Exd::SettingsSync::SavePreset(name);
			controller->showToast(tr::lng_exd_presets_saved(tr::now));
			box->closeBox();
			if (saved) {
				saved();
			}
		};
		field->submits() | rpl::on_next(submit, field->lifetime());
		box->addButton(tr::lng_settings_save(), submit);
		box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
	}));
}

void ShowPresetsBox(not_null<Window::SessionController*> controller) {
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(tr::lng_exd_presets());
		box->setWidth(st::boxWideWidth);
		const auto list = box->addRow(
			object_ptr<Ui::VerticalLayout>(box),
			style::margins());
		const auto rebuild = std::make_shared<Fn<void()>>();
		*rebuild = [=] {
			while (list->count()) {
				delete list->widgetAt(0);
			}
			const auto presets = Exd::SettingsSync::Presets();
			if (presets.isEmpty()) {
				list->add(
					object_ptr<Ui::FlatLabel>(
						list,
						tr::lng_exd_presets_empty(),
						st::boxLabel),
					st::boxRowPadding);
			}
			for (const auto &name : presets) {
				const auto button = list->add(object_ptr<Ui::SettingsButton>(
					list,
					rpl::single(name),
					st::settingsButtonNoIcon));
				button->setClickedCallback([=] {
					controller->show(Box([=](not_null<Ui::GenericBox*> inner) {
						inner->setTitle(rpl::single(name));
						inner->addRow(
							object_ptr<Ui::FlatLabel>(
								inner,
								tr::lng_exd_presets_apply_about(),
								st::boxLabel),
							st::boxRowPadding);
						inner->addButton(tr::lng_exd_presets_apply(), [=] {
							if (Exd::SettingsSync::ApplyPreset(name)) {
								controller->showToast(
									tr::lng_exd_presets_applied(
										tr::now,
										lt_name,
										name));
							}
							inner->closeBox();
						});
						inner->addLeftButton(tr::lng_exd_presets_delete(), [=] {
							Exd::SettingsSync::DeletePreset(name);
							inner->closeBox();
							(*rebuild)();
						});
						inner->addButton(tr::lng_cancel(), [=] {
							inner->closeBox();
						});
					}));
				});
			}
			list->resizeToWidth(list->width());
		};
		(*rebuild)();
		box->addLeftButton(tr::lng_exd_presets_save(), [=] {
			ShowPresetSaveBox(controller, [=] { (*rebuild)(); });
		});
		box->addButton(tr::lng_close(), [=] { box->closeBox(); });
	}));
}

void PartOtherSync(SectionBuilder &builder) {
	[[maybe_unused]] const auto controller = builder.controller();
	if (!controller) {
		return;
	}
	const auto wide = WideLayout(builder);
	const auto weakController = base::make_weak(controller);
	const auto session = &controller->session();
	const auto local = std::make_shared<rpl::variable<QString>>(
		ExdSyncDateText(Exd::SettingsSync::LocalDate()));
	const auto cloud = std::make_shared<rpl::variable<QString>>(
		tr::lng_exd_sync_checking(tr::now));
	const auto refresh = [=] {
		*local = ExdSyncDateText(Exd::SettingsSync::LocalDate());
		Exd::SettingsSync::FetchCloudDate(session, [=](
				TimeId date,
				QString error) {
			*cloud = error.isEmpty()
				? ExdSyncDateText(date)
				: tr::lng_exd_sync_unavailable(tr::now);
		});
	};
	refresh();

	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_sync_title());
	builder.card([&] {
		builder.addButton({
			.id = u"exd/sync_local"_q,
			.title = tr::lng_exd_sync_local(),
			.st = wide ? nullptr : &st::settingsButtonNoIcon,
			.icon = { wide ? &st::menuIconDevices : nullptr },
			.label = local->value(),
		});
		builder.addButton({
			.id = u"exd/sync_cloud"_q,
			.title = tr::lng_exd_sync_cloud(),
			.st = wide ? nullptr : &st::settingsButtonNoIcon,
			.icon = { wide ? &st::menuIconNetwork : nullptr },
			.label = cloud->value(),
			.onClick = refresh,
		});
	});
	if (!wide) {
		builder.addSkip();
	}
	builder.card([&] {
		builder.addButton({
			.id = u"exd/sync_upload"_q,
			.title = tr::lng_exd_sync_upload(),
			.icon = { &st::exdIconExport },
			.onClick = [=] {
				Exd::SettingsSync::Upload(session, [=](QString error) {
					if (!weakController) {
						return;
					}
					weakController->showToast(error.isEmpty()
						? tr::lng_exd_sync_uploaded(tr::now)
						: ExdSyncError(error));
					refresh();
				});
			},
			.keywords = { u"sync"_q, u"cloud"_q, u"backup"_q },
		});
		builder.addButton({
			.id = u"exd/sync_restore"_q,
			.title = tr::lng_exd_sync_restore(),
			.icon = { &st::exdIconImport },
			.onClick = [=] {
				controller->show(Ui::MakeConfirmBox({
					.text = tr::lng_exd_sync_restore_sure(),
					.confirmed = [=](Fn<void()> close) {
						close();
						Exd::SettingsSync::Restore(session, [=](
								QString error) {
							if (!weakController) {
								return;
							}
							weakController->showToast(error.isEmpty()
								? tr::lng_exd_sync_restored(tr::now)
								: ExdSyncError(error));
							refresh();
						});
					},
					.confirmText = tr::lng_exd_sync_restore(),
				}));
			},
			.keywords = { u"sync"_q, u"cloud"_q, u"restore"_q },
		});
		builder.addButton({
			.id = u"exd/sync_clear"_q,
			.title = tr::lng_exd_sync_clear(),
			.icon = { &st::exdIconReset },
			.onClick = [=] {
				controller->show(Ui::MakeConfirmBox({
					.text = tr::lng_exd_sync_clear_sure(),
					.confirmed = [=](Fn<void()> close) {
						close();
						Exd::SettingsSync::Clear(session, [=](
								QString error) {
							if (!weakController) {
								return;
							}
							weakController->showToast(error.isEmpty()
								? tr::lng_exd_sync_cleared(tr::now)
								: ExdSyncError(error));
							refresh();
						});
					},
					.confirmText = tr::lng_exd_sync_clear(),
					.confirmStyle = &st::attentionBoxButton,
				}));
			},
			.keywords = { u"sync"_q, u"cloud"_q },
		});
	});
	if (!wide) {
		builder.addSkip();
	}
	builder.card([&] {
		AddToggle(
			builder,
			u"exd_sync_auto"_q,
			tr::lng_exd_sync_auto(),
			{ u"sync"_q, u"cloud"_q },
			nullptr,
			false,
			wide ? &st::menuIconRestore : nullptr);
		AddToggle(
			builder,
			u"exd_sync_keys"_q,
			tr::lng_exd_sync_keys(),
			{ u"sync"_q, u"api"_q },
			nullptr,
			false,
			wide ? &st::menuIconLock : nullptr);
	});
	AddAbout(builder, tr::lng_exd_sync_about());

	builder.addSkip();
	builder.addSubsectionTitle(tr::lng_exd_presets());
	builder.card([&] {
		builder.addButton({
			.id = u"exd/presets"_q,
			.title = tr::lng_exd_presets(),
			.icon = { &st::exdIconAppearance },
			.onClick = [=] { ShowPresetsBox(controller); },
			.keywords = { u"preset"_q, u"profile"_q },
		});
		builder.addButton({
			.id = u"exd/presets_save"_q,
			.title = tr::lng_exd_presets_save(),
			.icon = { &st::exdIconExport },
			.onClick = [=] { ShowPresetSaveBox(controller, nullptr); },
			.keywords = { u"preset"_q },
		});
	});
	AddAbout(builder, tr::lng_exd_presets_about());
}

void BuildOther(SectionBuilder &builder) {
	if (!builder.controller()) {
		return;
	}
	PartOtherClient(builder);
	PartOtherSync(builder);
}

void AddPluginItems(SectionBuilder &builder) {
	if (!builder.controller()) {
		return;
	}
	Exd::Plugins::AddSettingsMenuItems(u"prefs_main"_q, [&](
			QString text,
			Fn<void()> click,
			const style::icon *icon) {
		builder.addButton({
			.title = rpl::single(text),
			.icon = { icon },
			.onClick = std::move(click),
		});
	});
}

void BuildMain(SectionBuilder &builder) {
	AddHeader(builder);
	if (WideLayout(builder)) {
		const auto controller = builder.controller();
		builder.addSkip();
		builder.card([&] {
			builder.addButton({
				.id = u"exd/check_updates"_q,
				.title = tr::lng_exd_check_updates(),
				.icon = { &st::menuIconRestore },
				.label = rpl::single(Exd::Update::VersionText()),
				.onClick = [=] { Exd::ShowUpdateBox(controller); },
			});
			builder.addButton({
				.id = u"exd/changelog"_q,
				.title = tr::lng_exd_changelog_title(),
				.icon = { &st::menuIconInfo },
				.onClick = [=] { Exd::Changelog::Show(controller); },
			});
			builder.addButton({
				.id = u"exd/refresh_badges"_q,
				.title = tr::lng_exd_refresh_badges(),
				.icon = { &st::menuIconPremium },
				.onClick = [=] {
					Exd::RefreshBadges(crl::guard(controller, [=](bool ok) {
						controller->showToast(ok
							? tr::lng_exd_refresh_badges_done(tr::now)
							: tr::lng_exd_refresh_badges_failed(tr::now));
					}));
				},
			});
			AddDefaultClient(builder);
			AddPluginItems(builder);
		});
		PartOtherSync(builder);
		PartOther3(builder);
		builder.addSkip();
		return;
	}
	AddCategorySearch(builder, AllCategorySections(), [&] {
		AddCategoryGrid(builder);
		if (!style::Md3Grouped()) {
			builder.addSkip();
		}
		builder.card([&] {
			builder.addSectionButton({
				.title = tr::lng_exd_other(),
				.targetSection = ExdOtherId(),
				.icon = { &st::exdIconOther },
			});
			AddPluginItems(builder);
		});
	});
}

template <int Index>
class ExdSection : public Section<ExdSection<Index>> {
public:
	ExdSection(
		QWidget *parent,
		not_null<Window::SessionController*> controller);

	[[nodiscard]] rpl::producer<QString> title() override;

};

template <int Index>
void NotifyExdScreen() {
	Exd::Plugins::NotifySite(u"screen_exd"_q, { { u"index"_q, Index } });
}

using ExdMain = ExdSection<0>;
using ExdGeneral = ExdSection<1>;
using ExdAppearance = ExdSection<2>;
using ExdChats = ExdSection<3>;
using ExdPlugins = ExdSection<4>;
using ExdOther = ExdSection<5>;
using ExdPluginsEngine = ExdSection<6>;
using ExdNavigation = ExdSection<7>;
using ExdAiChat = ExdSection<8>;
using ExdPrivacy = ExdSection<9>;
using ExdNetwork = ExdSection<10>;
using ExdUpdates = ExdSection<11>;
using ExdSupport = ExdSection<12>;
using ExdIcons = ExdSection<13>;

const auto kMainMeta = BuildHelper({
	.id = ExdMain::Id(),
	.parentId = MainId(),
	.title = &tr::lng_exd_title,
	.icon = &st::exdIconLogo,
}, BuildMain);

const auto kGeneralMeta = BuildHelper({
	.id = ExdGeneral::Id(),
	.parentId = ExdMain::Id(),
	.title = &tr::lng_exd_cat_messages,
	.icon = &st::exdIconChats,
}, BuildMessages);

const auto kAppearanceMeta = BuildHelper({
	.id = ExdAppearance::Id(),
	.parentId = ExdMain::Id(),
	.title = &tr::lng_exd_appearance,
	.icon = &st::exdIconAppearance,
}, BuildAppearance);

const auto kChatsMeta = BuildHelper({
	.id = ExdChats::Id(),
	.parentId = ExdMain::Id(),
	.title = &tr::lng_exd_cat_translate,
	.icon = &st::exdIconTranslate,
}, BuildTranslate);

const auto kPluginsMeta = BuildHelper({
	.id = ExdPlugins::Id(),
	.parentId = ExdMain::Id(),
	.title = &tr::lng_exd_cat_plugins,
	.icon = &st::exdIconPlugins,
}, BuildPlugins);

const auto kOtherMeta = BuildHelper({
	.id = ExdOther::Id(),
	.parentId = ExdMain::Id(),
	.title = &tr::lng_exd_other,
	.icon = &st::exdIconOther,
}, BuildOther);

const auto kPluginsEngineMeta = BuildHelper({
	.id = ExdPluginsEngine::Id(),
	.parentId = ExdPlugins::Id(),
	.title = &tr::lng_exd_plugins_engine_title,
	.icon = &st::menuIconSettings,
}, BuildPluginsEngine);

const auto kNavigationMeta = BuildHelper({
	.id = ExdNavigation::Id(),
	.parentId = ExdAppearance::Id(),
	.title = &tr::lng_exd_nav_title,
	.icon = &st::menuIconReorder,
}, BuildNavigation);

const auto kAiChatMeta = BuildHelper({
	.id = ExdAiChat::Id(),
	.parentId = ExdMain::Id(),
	.title = &tr::lng_exd_ai_chat,
	.icon = &st::exdMenuIconAi,
}, BuildAiChat);

const auto kPrivacyMeta = BuildHelper({
	.id = ExdPrivacy::Id(),
	.parentId = ExdMain::Id(),
	.title = &tr::lng_exd_cat_privacy,
	.icon = &st::menuIconLock,
}, BuildPrivacy);

const auto kNetworkMeta = BuildHelper({
	.id = ExdNetwork::Id(),
	.parentId = ExdMain::Id(),
	.title = &tr::lng_exd_cat_network,
	.icon = &st::menuIconNetwork,
}, BuildNetwork);

const auto kUpdatesMeta = BuildHelper({
	.id = ExdUpdates::Id(),
	.parentId = ExdMain::Id(),
	.title = &tr::lng_exd_cat_updates,
	.icon = &st::menuIconRestore,
}, BuildUpdates);

const auto kSupportMeta = BuildHelper({
	.id = ExdSupport::Id(),
	.parentId = ExdMain::Id(),
	.title = &tr::lng_exd_cat_support,
	.icon = &st::menuIconLike,
}, BuildSupport);

const auto kIconsMeta = BuildHelper({
	.id = ExdIcons::Id(),
	.parentId = ExdAppearance::Id(),
	.title = &tr::lng_exd_icons_title,
	.icon = &st::menuIconStickers,
}, BuildIcons);

[[nodiscard]] const BuildHelper &Meta(int index) {
	switch (index) {
	case 0: return kMainMeta;
	case 1: return kGeneralMeta;
	case 2: return kAppearanceMeta;
	case 3: return kChatsMeta;
	case 4: return kPluginsMeta;
	case 5: return kOtherMeta;
	case 6: return kPluginsEngineMeta;
	case 7: return kNavigationMeta;
	case 8: return kAiChatMeta;
	case 9: return kPrivacyMeta;
	case 10: return kNetworkMeta;
	case 11: return kUpdatesMeta;
	case 12: return kSupportMeta;
	case 13: return kIconsMeta;
	}
	Unexpected("Index in Exd Meta.");
}

[[nodiscard]] rpl::producer<QString> Title(int index) {
	switch (index) {
	case 0: return tr::lng_exd_title();
	case 1: return tr::lng_exd_cat_messages();
	case 2: return tr::lng_exd_appearance();
	case 3: return tr::lng_exd_cat_translate();
	case 4: return tr::lng_exd_cat_plugins();
	case 5: return tr::lng_exd_other();
	case 6: return tr::lng_exd_plugins_engine_title();
	case 7: return tr::lng_exd_nav_title();
	case 8: return tr::lng_exd_ai_chat();
	case 9: return tr::lng_exd_cat_privacy();
	case 10: return tr::lng_exd_cat_network();
	case 11: return tr::lng_exd_cat_updates();
	case 12: return tr::lng_exd_cat_support();
	case 13: return tr::lng_exd_icons_title();
	}
	Unexpected("Index in Exd Title.");
}

template <int Index>
ExdSection<Index>::ExdSection(
	QWidget *parent,
	not_null<Window::SessionController*> controller)
: Section<ExdSection<Index>>(parent, controller) {
	NotifyExdScreen<Index>();
	const auto content = Ui::CreateChild<Ui::VerticalLayout>(this);
	this->build(content, Meta(Index).build);
	Ui::ResizeFitChild(this, content);
	if constexpr (Index == 4 || Index == 6) {
		crl::on_main(controller, [=] {
			if (!Exd::WideSettings::Enabled(controller)) {
				controller->showBackFromStack();
			}
			if constexpr (Index == 6) {
				qApp->setProperty("exd_open_engine", true);
			}
			Exd::Plugins::ShowPluginsWindow(controller);
		});
	}
}

template <int Index>
rpl::producer<QString> ExdSection<Index>::title() {
	return Title(Index);
}

} // namespace

void ShowExdAppIconBox(not_null<Window::SessionController*> controller) {
	ShowAppIconBox(controller);
}

void ShowExdSupportBox(not_null<Window::SessionController*> controller) {
	ShowBadgeInfoBox(controller);
}

void SendBadgeCommand(
		not_null<Main::Session*> session,
		DocumentId emoji,
		const QString &name) {
	auto text = TextWithTags{ u"/set "_q };
	if (emoji) {
		text.text += u"emoji="_q + QString::number(emoji) + ' ';
	}
	text.text += name;
	const auto send = [=](not_null<PeerData*> bot) {
		auto message = Api::MessageToSend(
			Api::SendAction(session->data().history(bot)));
		message.textWithTags = text;
		session->api().sendMessage(std::move(message));
		base::call_delayed(crl::time(90000), session, [] {
			Exd::RefreshBadges();
		});
	};
	const auto username = u"exDesktop_bot"_q;
	if (const auto bot = session->data().peerByUsername(username)) {
		send(bot);
		return;
	}
	session->api().request(MTPcontacts_ResolveUsername(
		MTP_flags(0),
		MTP_string(username),
		MTP_string()
	)).done([=](const MTPcontacts_ResolvedPeer &result) {
		session->data().processUsers(result.data().vusers());
		session->data().processChats(result.data().vchats());
		if (const auto bot = session->data().peerLoaded(
				peerFromMTP(result.data().vpeer()))) {
			send(bot);
		}
	}).send();
}

void ShowBadgeEditBox(not_null<Window::SessionController*> controller) {
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		const auto session = &controller->session();
		const auto user = session->user();
		box->setTitle(tr::lng_exd_badge_edit_title());
		box->setWidth(st::boxWideWidth);

		struct State {
			DocumentId chosen = 0;
			DocumentId initial = 0;
			std::unique_ptr<Ui::Text::CustomEmoji> emoji;
			Info::Profile::EmojiStatusPanel panel;
		};
		const auto state = box->lifetime().make_state<State>();
		state->initial = state->chosen = Exd::BadgeEmoji(user);

		const auto button = box->addRow(
			object_ptr<Ui::SettingsButton>(
				box,
				tr::lng_exd_badge_edit_emoji(),
				st::settingsButtonNoIcon),
			style::margins());
		const auto preview = Ui::CreateChild<Ui::RpWidget>(button);
		const auto previewSize = Data::FrameSizeFromTag(
			Data::CustomEmojiManager::SizeTag::Large
		) / style::DevicePixelRatio();
		preview->resize(previewSize, previewSize);
		preview->setAttribute(Qt::WA_TransparentForMouseEvents);
		const auto refresh = [=] {
			state->emoji = state->chosen
				? session->data().customEmojiManager().create(
					state->chosen,
					[=] { preview->update(); },
					Data::CustomEmojiManager::SizeTag::Large)
				: nullptr;
			preview->update();
		};
		refresh();
		button->sizeValue() | rpl::on_next([=](QSize outer) {
			preview->moveToRight(
				st::settingsButtonNoIcon.padding.right(),
				(outer.height() - preview->height()) / 2);
		}, preview->lifetime());
		preview->paintRequest() | rpl::on_next([=] {
			if (!state->emoji) {
				return;
			}
			auto p = QPainter(preview);
			state->emoji->paint(p, {
				.textColor = st::windowFg->c,
				.now = crl::now(),
				.position = QPoint(0, 0),
			});
		}, preview->lifetime());
		button->setClickedCallback([=] {
			state->panel.show({
				.controller = controller,
				.button = preview,
				.channelStatusMode = true,
			});
		});
		state->panel.someCustomChosen(
		) | rpl::on_next([=](const Info::Profile::EmojiStatusPanel::CustomChosen &chosen) {
			if (chosen.id.documentId) {
				state->chosen = chosen.id.documentId;
				refresh();
			}
		}, box->lifetime());

		const auto initialName = Exd::BadgeCustomText(user);
		const auto field = box->addRow(
			object_ptr<Ui::InputField>(
				box,
				st::defaultInputField,
				tr::lng_exd_badge_edit_name(),
				initialName),
			st::boxRowPadding + QMargins(0, st::boxLittleSkip, 0, 0));
		field->setMaxLength(40);
		box->addRow(
			object_ptr<Ui::FlatLabel>(
				box,
				tr::lng_exd_badge_edit_about(),
				st::boxDividerLabel),
			st::boxRowPadding + QMargins(0, st::boxLittleSkip, 0, 0));

		const auto save = [=] {
			const auto name = field->getLastText().trimmed();
			const auto emoji = (state->chosen != state->initial)
				? state->chosen
				: DocumentId();
			const auto text = (name != initialName) ? name : QString();
			if (!emoji && text.isEmpty()) {
				box->closeBox();
				return;
			}
			SendBadgeCommand(session, emoji, text);
			controller->showToast(tr::lng_exd_badge_edit_sent(tr::now));
			box->closeBox();
		};
		field->submits() | rpl::on_next(save, field->lifetime());
		box->addButton(tr::lng_settings_save(), save);
		box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
		box->setFocusCallback([=] { field->setFocusFast(); });
	}));
}

void ShowExdBadgeBox(
		not_null<Window::SessionController*> controller,
		not_null<PeerData*> peer,
		const QString &text,
		bool supporter,
		bool second) {
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setStyle(st::exdInstallBox);
		box->setWidth(st::exdInstallWidth);
		box->setNoContentMargin(true);
		const auto session = &controller->session();
		const auto own = peer->isSelf();
		const auto bot = peer->isUser() && peer->asUser()->isBot();
		const auto number = bot ? 0 : Exd::BadgeNumber(peer);
		const auto holders = bot ? 0 : Exd::BadgeHolders(peer);
		const auto emojiId = Exd::BadgeEmoji(peer);

		const auto size = st::exdBadgeLogoSize;
		const auto kind = [&]() -> QString {
			using Kind = Exd::BadgeKind;
			switch (Exd::BadgeKindFor(peer)) {
			case Kind::Porter:
				return tr::lng_exd_badge_kind_porter(tr::now);
			case Kind::PorterChannel:
				return tr::lng_exd_badge_kind_official(tr::now);
			case Kind::Developer:
				return tr::lng_exd_badge_kind_developer(tr::now);
			case Kind::OfficialChannel:
				return tr::lng_exd_badge_kind_official(tr::now);
			case Kind::Supporter:
				return tr::lng_exd_badge_kind_supporter(tr::now);
			case Kind::Custom:
				return tr::lng_exd_badge_kind_custom(tr::now);
			case Kind::Bughunter:
				return tr::lng_exd_badge_kind_bughunter(tr::now);
			case Kind::Helper:
				return tr::lng_exd_badge_kind_helper(tr::now);
			case Kind::Donor:
				return tr::lng_exd_badge_kind_donor(tr::now);
			case Kind::None:
				break;
			}
			return QString();
		}();
		struct Row {
			QString label;
			QString value;
			bool accent = false;
		};
		const auto addSection = [&](
				DocumentId emojiId,
				QString title,
				QString description,
				std::vector<Row> rows,
				bool first) {
			const auto top = box->addRow(
				object_ptr<Ui::FixedHeightWidget>(box, size),
				first
					? st::exdBadgeInfoPadding
					: style::margins(
						st::exdBadgeInfoPadding.left(),
						style::ConvertScale(20),
						st::exdBadgeInfoPadding.right(),
						st::exdBadgeInfoPadding.bottom()));
			const auto badge = Ui::CreateChild<Ui::RpWidget>(top);
			badge->setGeometry(0, 0, size, size);
			struct State {
				std::unique_ptr<Ui::Text::CustomEmoji> emoji;
			};
			const auto state = badge->lifetime().make_state<State>();
			if (emojiId) {
				state->emoji = session->data().customEmojiManager().create(
					emojiId,
					[=] { badge->update(); },
					Data::CustomEmojiManager::SizeTag::Isolated,
					size);
			}
			badge->paintRequest() | rpl::on_next([=] {
				auto p = QPainter(badge);
				auto hq = PainterHighQualityEnabler(p);
				if (state->emoji && state->emoji->ready()) {
					state->emoji->paint(p, {
						.textColor = st::windowFg->c,
						.now = crl::now(),
						.position = QPoint(0, 0),
					});
				} else if (!state->emoji) {
					static const auto image = QImage(
						u":/gui/art/logo_256.png"_q);
					p.drawImage(QRect(0, 0, size, size), image);
				}
			}, badge->lifetime());
			const auto titleLabel = Ui::CreateChild<Ui::FlatLabel>(
				top,
				rpl::single(title),
				st::exdBadgeInfoTitle);
			const auto subLabel = Ui::CreateChild<Ui::FlatLabel>(
				top,
				rpl::single(u"exDesktop"_q),
				st::exdBadgeStepText);
			top->widthValue() | rpl::on_next([=](int width) {
				const auto left = size + style::ConvertScale(18);
				const auto available = std::max(width - left, 1);
				titleLabel->resizeToWidth(available);
				subLabel->resizeToWidth(available);
				const auto total = titleLabel->height()
					+ style::ConvertScale(2)
					+ subLabel->height();
				const auto y = std::max((size - total) / 2, 0);
				titleLabel->moveToLeft(left, y);
				subLabel->moveToLeft(
					left,
					y + titleLabel->height() + style::ConvertScale(2));
			}, top->lifetime());
			if (!description.isEmpty()) {
				box->addRow(
					object_ptr<Ui::FlatLabel>(
						box,
						rpl::single(description),
						st::exdBadgeInfoText),
					style::margins(
						st::exdBadgeInfoPadding.left(),
						style::ConvertScale(4),
						st::exdBadgeInfoPadding.right(),
						style::ConvertScale(4)));
			}
			rows.erase(ranges::remove_if(rows, [](const Row &row) {
				return row.value.isEmpty();
			}), end(rows));
			if (rows.empty()) {
				return;
			}
			const auto rowHeight = style::ConvertScale(46);
			const auto table = box->addRow(
				object_ptr<Ui::FixedHeightWidget>(
					box,
					rowHeight * int(rows.size())),
				style::margins(
					st::exdBadgeInfoPadding.left(),
					style::ConvertScale(10),
					st::exdBadgeInfoPadding.right(),
					style::ConvertScale(4)));
			table->paintRequest() | rpl::on_next([=] {
				auto p = QPainter(table);
				auto hq = PainterHighQualityEnabler(p);
				const auto r = QRectF(table->rect()).marginsRemoved(
					{ 0.5, 0.5, 0.5, 0.5 });
				const auto split = int(table->width() * 0.36);
				const auto grouped = style::Md3Grouped();
				if (!grouped) {
					const auto radius = style::ConvertScale(14.);
					p.setPen(st::shadowFg);
					p.setBrush(st::windowBgOver);
					p.drawRoundedRect(r, radius, radius);
					p.drawLine(QPointF(split, r.top()), QPointF(split, r.bottom()));
				}
				const auto pad = style::ConvertScale(14);
				for (auto i = 0; i != int(rows.size()); ++i) {
					const auto y = i * rowHeight;
					if (grouped) {
						const auto gap = i ? Exd::Md3::RowGap() : 0;
						const auto area = QRect(0, y + gap, table->width(), rowHeight - gap);
						p.fillPath(Exd::Md3::RowShape(area, i == 0, i + 1 == int(rows.size())),
							Ui::Md3PlaqueBg(st::windowBg->c));
					} else if (i) {
						p.setPen(st::shadowFg);
						p.drawLine(
							QPointF(r.left(), y),
							QPointF(r.right(), y));
					}
					const auto &row = rows[i];
					p.setFont(st::semiboldFont);
					p.setPen(st::windowFg);
					p.drawText(
						QRect(pad, y, split - pad * 2, rowHeight),
						Qt::AlignVCenter | Qt::AlignLeft,
						st::semiboldFont->elided(row.label, split - pad * 2));
					p.setFont(st::normalFont);
					p.setPen(row.accent
						? st::windowActiveTextFg->c
						: st::windowFg->c);
					const auto valueWidth = table->width() - split - pad * 2;
					p.drawText(
						QRect(split + pad, y, valueWidth, rowHeight),
						Qt::AlignVCenter | Qt::AlignLeft,
						st::normalFont->elided(row.value, valueWidth));
				}
			}, table->lifetime());
		};
		const auto mainTitle = number
			? tr::lng_exd_badge_box_number(
				tr::now,
				lt_number,
				QString::number(number))
			: tr::lng_exd_badge_box_plain(tr::now);
		const auto secondEmoji = Exd::BadgeSecondEmoji(peer);
		const auto secondText = Exd::BadgeSecondText(peer);
		const auto showSecond = second
			&& (secondEmoji || !secondText.isEmpty());
		if (!showSecond) addSection(
			emojiId,
			mainTitle,
			text,
			{
				{ tr::lng_exd_badge_info_owner(tr::now), peer->name(), true },
				{ tr::lng_exd_badge_info_type(tr::now), kind },
				{
					tr::lng_exd_badge_info_holders(tr::now),
					(holders > 0) ? QString::number(holders) : QString(),
					true,
				},
			},
			true);
		if (showSecond) {
			addSection(
				secondEmoji,
				mainTitle + u" \u00B7 "_q + tr::lng_exd_badge_second_suffix(tr::now),
				secondText,
				{
					{ tr::lng_exd_badge_info_owner(tr::now), peer->name(), true },
					{
						tr::lng_exd_badge_info_type(tr::now),
						tr::lng_exd_badge_kind_second(tr::now),
					},
				},
				true);
		}

		const auto buttons = box->addRow(
			object_ptr<Ui::FixedHeightWidget>(
				box,
				st::exdInstallButton.height),
			style::margins(
				st::exdInstallButtonMargin.left(),
				st::exdInstallButtonMargin.top(),
				st::exdInstallButtonMargin.right(),
				st::exdInstallCancelMargin.bottom()));
		auto list = std::vector<not_null<Ui::RoundButton*>>();
		const auto add = [&](
				rpl::producer<QString> title,
				const style::RoundButton &st,
				Fn<void()> callback) {
			const auto button = Ui::CreateChild<Ui::RoundButton>(
				buttons,
				std::move(title),
				st);
			button->setFullRadius(true);
			button->setTextTransform(
				Ui::RoundButtonTextTransform::NoTransform);
			button->setClickedCallback(std::move(callback));
			list.push_back(button);
		};
		add(
			tr::lng_close(),
			st::exdInstallCancel,
			[=] { box->closeBox(); });
		if (own && Exd::BadgeIsCustom(peer)) {
			add(
				tr::lng_exd_badge_box_change(),
				st::exdInstallButton,
				[=] {
					box->closeBox();
					ShowBadgeEditBox(controller);
				});
		} else if (!own) {
			add(
				((supporter || second)
					? tr::lng_exd_badge_box_support_dev()
					: tr::lng_exd_badge_box_want()),
				st::exdInstallButton,
				[=] {
					box->closeBox();
					ShowExdSupportBox(controller);
				});
		}
		buttons->widthValue() | rpl::on_next([=](int width) {
			const auto gap = st::exdInstallCancelMargin.top();
			const auto height = st::exdInstallButton.height;
			if (list.size() == 1) {
				list.front()->setFullWidth(width);
				list.front()->moveToLeft(0, 0);
				return;
			}
			buttons->resize(width, height * 2 + gap);
			list.back()->setFullWidth(width);
			list.back()->moveToLeft(0, 0);
			list.front()->setFullWidth(width);
			list.front()->moveToLeft(0, height + gap);
		}, buttons->lifetime());
	}));
}

Type ExdId() {
	return ExdMain::Id();
}

Type ExdGeneralId() {
	return ExdGeneral::Id();
}

Type ExdAppearanceId() {
	return ExdAppearance::Id();
}

Type ExdChatsId() {
	return ExdChats::Id();
}

Type ExdPluginsId() {
	return ExdPlugins::Id();
}

Type ExdOtherId() {
	return ExdOther::Id();
}

namespace {

// AI preview
class AiPreview final : public Ui::RpWidget {
public:
	explicit AiPreview(QWidget *parent)
	: RpWidget(parent)
	, _timer([=] { step(); }) {
		resize(width(), style::ConvertScale(162));
		Config().changes() | rpl::filter([](const QString &key) {
			return key.startsWith(u"ai_chat_"_q);
		}) | rpl::on_next([=] { restart(); }, lifetime());
		restart();
	}

protected:
	void paintEvent(QPaintEvent *e) override {
		auto p = QPainter(this);
		auto hq = PainterHighQualityEnabler(p);
		const auto s = [](int value) { return style::ConvertScale(value); };
		const auto card = rect().marginsRemoved({ s(14), 0, s(14), 0 });
		p.setPen(Qt::NoPen);
		p.setBrush(st::windowBg);
		p.drawRoundedRect(card, s(18), s(18));
		const auto max = card.width() - s(52);
		const auto bubble = [&](
				const QString &full,
				const QString &shown,
				int top,
				bool mine) {
			const auto &font = st::normalFont;
			const auto bounds = QFontMetrics(font->f).boundingRect(
				QRect(0, 0, max - s(24), 1 << 16),
				Qt::TextWordWrap,
				full);
			const auto width = bounds.width() + s(25);
			const auto height = bounds.height() + s(16);
			const auto left = mine
				? (card.right() - s(12) - width)
				: (card.left() + s(12));
			const auto area = QRect(left, top, width, height);
			p.setPen(Qt::NoPen);
			p.setBrush(mine
				? st::windowBgActive->c
				: anim::color(st::windowBg->c, st::windowFg->c, .08));
			p.drawRoundedRect(area, s(15), s(15));
			p.setPen(mine ? st::windowFgActive : st::windowFg);
			p.setFont(font);
			p.drawText(
				area.marginsRemoved({ s(12), s(8), s(12), s(8) }),
				Qt::TextWordWrap,
				shown);
			return top + height + s(8);
		};
		const auto top = bubble(_ask, _ask, s(14), true);
		bubble(_answer, _answer.left(_shown), top, false);
	}

private:
	void restart() {
		switch (Exd::Int(u"ai_chat_role"_q)) {
		case 1:
			_ask = tr::lng_exd_ai_example_ask_1(tr::now);
			_answer = tr::lng_exd_ai_example_answer_1(tr::now);
			break;
		case 2:
			_ask = tr::lng_exd_ai_example_ask_2(tr::now);
			_answer = tr::lng_exd_ai_example_answer_2(tr::now);
			break;
		case 3:
			_ask = tr::lng_exd_ai_example_ask_3(tr::now);
			_answer = tr::lng_exd_ai_example_answer_3(tr::now);
			break;
		default:
			_ask = tr::lng_exd_ai_example_ask_0(tr::now);
			_answer = tr::lng_exd_ai_example_answer_0(tr::now);
			break;
		}
		if (Exd::Bool(u"ai_chat_streaming"_q) && !anim::Disabled()) {
			_shown = 0;
			_timer.callEach(35);
		} else {
			_shown = int(_answer.size());
			_timer.cancel();
		}
		update();
	}
	void step() {
		if (++_shown >= int(_answer.size())) {
			_timer.cancel();
		}
		update();
	}

	QString _ask;
	QString _answer;
	int _shown = 0;
	base::Timer _timer;

};

[[nodiscard]] QString AiServiceName() {
	const auto names = std::array{
		tr::lng_exd_ai_provider_builtin(tr::now),
		tr::lng_exd_port_provider_openai(tr::now),
		tr::lng_exd_port_provider_anthropic(tr::now),
		tr::lng_exd_port_provider_openrouter(tr::now),
		tr::lng_exd_port_provider_groq(tr::now),
		tr::lng_exd_port_provider_deepseek(tr::now),
		tr::lng_exd_port_provider_ollama(tr::now),
		tr::lng_exd_port_provider_lmstudio(tr::now),
		tr::lng_exd_port_provider_custom(tr::now),
		tr::lng_exd_port_provider_gemini(tr::now),
	};
	return names[std::clamp(
		Exd::Int(u"ai_chat_llm_provider"_q),
		0,
		int(names.size()) - 1)];
}

void AddAiStatus(not_null<Ui::VerticalLayout*> side) {
	const auto s = [](int value) { return style::ConvertScale(value); };
	const auto rowHeight = s(30);
	const auto status = side->add(
		object_ptr<Ui::FixedHeightWidget>(side, 4 * rowHeight + 3),
		style::margins(s(14), s(10), s(14), s(12)));
	Config().changes() | rpl::filter([](const QString &key) {
		return key.startsWith(u"ai_chat_"_q);
	}) | rpl::on_next([=] { status->update(); }, status->lifetime());
	status->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(status);
		auto hq = PainterHighQualityEnabler(p);
		const auto custom = Exd::Int(u"ai_chat_llm_provider"_q) > 0;
		const auto ready = custom
			? Exd::PluginPorter::ConfiguredFor(u"ai_chat_llm"_q)
			: !Exd::String(u"ai_chat_key"_q).trimmed().isEmpty();
		struct Row {
			QString title;
			QString value;
			bool accent = false;
		};
		const auto rows = std::array{
			Row{ tr::lng_exd_ai_service(tr::now), AiServiceName() },
			Row{ tr::lng_exd_port_model(tr::now), Exd::AiChatModel() },
			Row{
				tr::lng_exd_ai_status_key(tr::now),
				ready
					? tr::lng_exd_ai_key_set(tr::now)
					: tr::lng_exd_ai_key_missing(tr::now),
				true },
			Row{
				tr::lng_exd_ai_status_topics(tr::now),
				QString::number(Exd::AiTopics().size()) },
		};
		const auto &font = st::normalFont;
		for (auto i = 0; i != int(rows.size()); ++i) {
			const auto area = QRect(
				0,
				i * (rowHeight + 1),
				status->width(),
				rowHeight);
			p.fillPath(
				Exd::Md3::RowShape(
					QRectF(area),
					!i,
					i + 1 == int(rows.size())),
				st::windowBg);
			p.setFont(font);
			p.setPen(st::windowSubTextFg);
			p.drawText(
				area.marginsRemoved({ s(14), 0, s(14), 0 }),
				Qt::AlignLeft | Qt::AlignVCenter,
				rows[i].title);
			const auto skip = font->width(rows[i].title) + s(26);
			const auto right = area.marginsRemoved({ skip, 0, s(14), 0 });
			p.setPen(!rows[i].accent
				? st::windowFg
				: ready
				? st::windowActiveTextFg
				: st::attentionButtonFg);
			p.drawText(
				right,
				Qt::AlignRight | Qt::AlignVCenter,
				font->elided(rows[i].value, right.width()));
		}
	}, status->lifetime());
}

} // namespace

void ShowExdAiBox(not_null<Window::SessionController*> controller) {
	const auto outer = controller->widget();
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		namespace Wide = Exd::WideBox;
		const auto s = [](int value) { return style::ConvertScale(value); };
		const auto wide = Wide::Setup(box, outer);

		// Side
		const auto hero = wide.side->add(
			object_ptr<Ui::FixedHeightWidget>(wide.side, s(78)));
		hero->paintRequest() | rpl::on_next([=] {
			auto p = QPainter(hero);
			auto hq = PainterHighQualityEnabler(p);
			const auto size = s(44);
			const auto circle = QRect(s(16), s(18), size, size);
			const auto left = circle.x() + size + s(12);
			const auto width = hero->width() - left - s(12);
			p.setPen(Qt::NoPen);
			p.setBrush(st::windowBgActive);
			p.drawRoundedRect(circle, s(14), s(14));
			st::exdMenuIconAi.paintInCenter(
				p,
				circle,
				st::windowFgActive->c);
			const auto &font = st::exdAiTitleFont;
			p.setPen(st::windowBoldFg);
			p.setFont(font);
			p.drawText(
				QRect(left, s(19), width, font->height),
				Qt::AlignLeft | Qt::AlignVCenter,
				tr::lng_exd_ai_chat(tr::now));
			p.setPen(st::windowSubTextFg);
			p.setFont(st::normalFont);
			p.drawText(
				QRect(
					left,
					s(21) + font->height,
					width,
					st::normalFont->height),
				Qt::AlignLeft | Qt::AlignVCenter,
				st::normalFont->elided(
					tr::lng_exd_ai_header_about(tr::now),
					width));
		}, hero->lifetime());
		wide.side->add(object_ptr<AiPreview>(wide.side));
		AddAiStatus(wide.side);

		// Body
		const auto highlights = box->lifetime().make_state<
			HighlightRegistry>();
		auto builder = SectionBuilder(WidgetContext{
			.container = wide.body,
			.controller = controller,
			.showOther = [=](Type type) { controller->showSettings(type); },
			.isPaused = Window::PausedIn(
				controller,
				Window::GifPauseReason::Layer),
			.highlights = highlights,
		});
		PartAiChat(builder, true);

		// Foot
		Wide::AddButton(
			wide.foot,
			tr::lng_exd_ai_open(),
			true
		)->setClickedCallback([=] {
			controller->hideLayer();
			Exd::ShowAiChat(controller);
		});
		Wide::AddButton(
			wide.foot,
			tr::lng_close(),
			false
		)->setClickedCallback([=] { box->closeBox(); });
		Wide::FinishFoot(wide.foot);
	}));
}

void FillExdPluginsEngine(
		not_null<Ui::VerticalLayout*> container,
		not_null<Window::SessionController*> controller) {
	const auto row = container->add(object_ptr<Ui::RpWidget>(container));
	const auto left = Ui::CreateChild<Ui::VerticalLayout>(row);
	const auto right = Ui::CreateChild<Ui::VerticalLayout>(row);
	const auto isPaused = Window::PausedIn(
		controller,
		Window::GifPauseReason::Layer);
	const auto highlights = row->lifetime().make_state<HighlightRegistry>();
	const auto make = [&](not_null<Ui::VerticalLayout*> column) {
		return SectionBuilder(WidgetContext{
			.container = column,
			.controller = controller,
			.showOther = [=](Type type) { controller->showSettings(type); },
			.isPaused = isPaused,
			.highlights = highlights,
		});
	};
	{
		auto builder = make(left);
		PartPluginsEngineMain(builder);
		PartPluginsSecurity(builder);
		PartPluginsLinks(builder);
	}
	{
		auto builder = make(right);
		PartPluginsGuard(builder);
		PartPluginsSdk(builder);
		PartPluginsPort(builder);
	}
	const auto relayout = [=] {
		const auto width = row->width();
		const auto gap = style::ConvertScale(16);
		const auto twoColumns = (width >= style::ConvertScale(720));
		const auto column = twoColumns ? (width - gap) / 2 : width;
		left->resizeToWidth(column);
		right->resizeToWidth(column);
		left->moveToLeft(0, 0);
		if (twoColumns) {
			right->moveToLeft(column + gap, 0);
		} else {
			right->moveToLeft(0, left->height());
		}
		const auto height = twoColumns
			? std::max(left->height(), right->height())
			: (left->height() + right->height());
		if (row->height() != height) {
			row->resize(width, height);
		}
	};
	rpl::merge(
		row->widthValue() | rpl::to_empty,
		left->heightValue() | rpl::skip(1) | rpl::to_empty,
		right->heightValue() | rpl::skip(1) | rpl::to_empty
	) | rpl::on_next(relayout, row->lifetime());

	const auto wanted = controller->window().highlightControlId();
	if (!wanted.isEmpty()) {
		for (auto &[id, entry] : *highlights) {
			if (id == wanted && entry.widget) {
				const auto widget = entry.widget;
				auto args = entry.args;
				crl::on_main(row, [=]() mutable {
					controller->window().checkHighlightControl(
						wanted,
						widget.data(),
						std::move(args));
				});
				break;
			}
		}
	}
}

Type ExdPluginsEngineId() {
	return ExdPluginsEngine::Id();
}

// Search
std::vector<ExdFoundGroup> ExdSearchAll(
		not_null<Window::SessionController*> controller,
		const QString &query) {
	constexpr auto kLimit = 40;
	const auto words = QueryWords(query);
	if (words.isEmpty()) {
		return {};
	}
	const auto &registry = Builder::SearchRegistry::Instance();
	const auto session = &controller->session();
	auto matches = std::vector<SearchMatch>();
	const auto push = [&](const Builder::SearchEntry &entry) {
		if (auto match = MatchEntry(entry, words)) {
			matches.push_back(std::move(*match));
		}
	};
	for (auto entry : registry.collectAll(session)) {
		if (entry.section == ExdOtherId()
			|| entry.id == u"main/exd"_q
			|| entry.title.isEmpty()) {
			continue;
		} else if (entry.section == ExdUpdatesId() && !entry.id.isEmpty()) {
			entry.section = ExdId();
		}
		push(entry);
	}
	const auto sync = tr::lng_exd_sync_title(tr::now);
	const auto general = [&](const QString &id, const QString &title) {
		push({
			.id = id,
			.title = title,
			.keywords = id.startsWith(u"exd/sync"_q)
				? QStringList{ sync }
				: QStringList(),
			.section = ExdId(),
		});
	};
	general(u"exd/default_client"_q, tr::lng_exd_default_client(tr::now));
	general(u"exd/sync_local"_q, tr::lng_exd_sync_local(tr::now));
	general(u"exd/sync_cloud"_q, tr::lng_exd_sync_cloud(tr::now));
	general(u"exd/sync_upload"_q, tr::lng_exd_sync_upload(tr::now));
	general(u"exd/sync_restore"_q, tr::lng_exd_sync_restore(tr::now));
	general(u"exd/sync_clear"_q, tr::lng_exd_sync_clear(tr::now));
	ranges::stable_sort(matches, ranges::greater(), &SearchMatch::score);

	auto result = std::vector<ExdFoundGroup>();
	const auto add = [&](const QString &group, ExdFound found) {
		auto i = ranges::find(result, group, &ExdFoundGroup::title);
		if (i == end(result)) {
			result.push_back({ .title = group });
			i = end(result) - 1;
		}
		i->list.push_back(std::move(found));
	};
	auto left = kLimit;
	for (const auto &match : matches) {
		if (!left--) {
			break;
		}
		const auto &entry = match.entry;
		add((entry.section == MainId())
			? tr::lng_exd_settings_general(tr::now)
			: registry.sectionTitle(entry.section), {
			.id = entry.id,
			.deeplink = entry.deeplink,
			.title = HighlightTitle(entry.title, match.matched),
			.section = entry.section,
		});
	}
	const auto faq = tr::lng_settings_faq_subtitle(tr::now);
	for (const auto &item : session->faqSuggestions().entries()) {
		if (left <= 0) {
			break;
		}
		const auto match = MatchEntry({ .title = item.title }, words);
		if (match) {
			--left;
			add(faq, {
				.url = item.url,
				.title = HighlightTitle(item.title, match->matched),
			});
		}
	}
	return result;
}

void OpenExdFound(
		not_null<Window::SessionController*> controller,
		const ExdFound &found,
		Fn<void(Type)> show) {
	const auto context = [&] {
		return QVariant::fromValue(ClickHandlerContext{
			.sessionWindow = base::make_weak(controller),
		});
	};
	if (!found.url.isEmpty()) {
		UrlClickHandler::Open(found.url, context());
	} else if (!found.deeplink.isEmpty()) {
		Core::App().openLocalUrl(found.deeplink, context());
	} else if (found.section == ExdPluginsId()
		|| found.section == ExdPluginsEngineId()) {
		OpenPluginsEntry(controller, found.section, found.id);
	} else if (found.section == ExdUpdatesId()) {
		Exd::ShowUpdateBox(controller);
	} else if (found.section) {
		if (!found.id.isEmpty()) {
			controller->setHighlightControlId(found.id);
		}
		show(found.section);
	}
}

Type ExdNavigationId() {
	return ExdNavigation::Id();
}

Type ExdAiChatId() {
	return ExdAiChat::Id();
}

Type ExdPrivacyId() {
	return ExdPrivacy::Id();
}

Type ExdNetworkId() {
	return ExdNetwork::Id();
}

Type ExdUpdatesId() {
	return ExdUpdates::Id();
}

Type ExdSupportId() {
	return ExdSupport::Id();
}

Type ExdIconsId() {
	return ExdIcons::Id();
}

} // namespace Settings
