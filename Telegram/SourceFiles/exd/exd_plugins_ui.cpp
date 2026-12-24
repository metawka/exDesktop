#include "exd/exd_plugins_ui.h"
#include "exd/exd_loading_skeleton.h"
#include "base/event_filter.h"

#include "base/unixtime.h"

#include "apiwrap.h"
#include "boxes/sticker_set_box.h"
#include "data/data_document.h"
#include "data/data_document_media.h"
#include "data/data_media_types.h"
#include "data/data_file_origin.h"
#include "data/data_session.h"
#include "data/stickers/data_stickers.h"
#include "data/stickers/data_stickers_set.h"
#include "main/main_session.h"
#include "ui/image/image.h"
#include "ui/text/text_entity.h"
#include "core/application.h"
#include "styles/style_chat_helpers.h"
#include "exd/exd_grouped_row.h"
#include "exd/exd_view_kit.h"
#include "styles/style_boxes.h"
#include "ui/chat/attach/attach_prepare.h"
#include "api/api_common.h"
#include "window/window_peer_menu.h"
#include "ui/layers/layer_manager.h"
#include "ui/layers/show.h"
#include "storage/storage_media_prepare.h"
#include "storage/localimageloader.h"
#include "ui/effects/animations.h"
#include "core/ui_integration.h"
#include "core/file_utilities.h"
#include "exd/exd_plugins.h"
#include "exd/exd_widgets.h"
#include "ui/painter.h"
#include "exd/exd_config.h"
#include "history/history.h"
#include "history/history_item.h"
#include "lang/lang_keys.h"
#include "lang/lang_instance.h"
#include "settings/settings_common.h"
#include "exd/exd_update.h"
#include "ui/boxes/confirm_box.h"
#include "ui/boxes/single_choice_box.h"
#include "ui/layers/generic_box.h"
#include "ui/vertical_list.h"
#include "settings/sections/settings_exd.h"
#include "mainwindow.h"
#include "ui/text/text_options.h"
#include "ui/widgets/checkbox.h"
#include "ui/widgets/scroll_area.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/continuous_sliders.h"
#include "ui/widgets/fields/input_field.h"
#include "ui/text/text_utilities.h"
#include "ui/widgets/labels.h"
#include "ui/widgets/popup_menu.h"
#include "ui/wrap/vertical_layout.h"
#include "window/window_controller.h"
#include "window/window_session_controller.h"
#include "exd/exd_plugin_trust.h"
#include "exd/exd_plugin_guard.h"
#include "exd/exd_ai_chat_section.h"
#include "exd/exd_ai_topics.h"
#include "exd/exd_plugin_porter.h"
#include "exd/exd_wide_box.h"
#include "exd/exd_wide_settings.h"
#include "data/data_channel.h"
#include "data/data_peer_values.h"
#include "boxes/translate_box.h"
#include "data/data_user.h"
#include "ui/wrap/slide_wrap.h"
#include "exd/exd_config.h"
#include "base/timer.h"
#include "base/call_delayed.h"
#include "settings.h"
#include "core/click_handler_types.h"
#include "ui/effects/animations.h"
#include "ui/boxes/confirm_box.h"
#include "styles/style_layers.h"
#include "data/stickers/data_custom_emoji.h"
#include "ui/emoji_config.h"
#include "styles/style_menu_icons.h"
#include "styles/style_settings.h"
#include "styles/style_info.h"

#include <QtWidgets/QMenu>
#include <QtCore/QUrlQuery>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QFile>
#include <QtGui/QGuiApplication>
#include <QtGui/QClipboard>
#include <QtGui/QCursor>
#include <QtSvg/QSvgRenderer>
#include <QtCore/QFileInfo>
#include <QtCore/QDir>
#include <QtCore/QRegularExpression>
#include <QtCore/QCryptographicHash>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>
#include <QtCore/QJsonObject>

namespace Exd::Plugins {
namespace {

std::weak_ptr<Ui::Show> PwShowOverride;
QPointer<QWidget> PwShowRoot;
Fn<void(QString)> PwOpenPort;

void NotePortInstalled(const QString &path);

[[nodiscard]] not_null<QWidget*> PwOuter(
		not_null<Window::SessionController*> controller) {
	return PwShowRoot
		? not_null<QWidget*>(PwShowRoot.data())
		: not_null<QWidget*>(controller->widget().get());
}

void PwShowBox(
		not_null<Window::SessionController*> controller,
		object_ptr<Ui::BoxContent> box,
		Ui::LayerOptions options = Ui::LayerOption::KeepOther) {
	const auto show = PwShowOverride.lock();
	const auto main = controller->widget();
	if (show
		&& !(main->isActiveWindow()
			&& show->toastParent()->window() != main->window())) {
		show->showBox(std::move(box), options);
	} else {
		controller->show(std::move(box), options);
	}
}

[[nodiscard]] QString Subtitle(const QJsonObject &info) {
	auto parts = QStringList();
	const auto version = info.value(u"version"_q).toString();
	const auto author = info.value(u"author"_q).toString();
	if (!version.isEmpty()) {
		parts.push_back(u"v"_q + version);
	}
	if (!author.isEmpty()) {
		parts.push_back(author);
	}
	return parts.join(QString::fromUtf8(" \xE2\x80\xA2 "));
}

void ShowInput(
		not_null<Window::SessionController*> controller,
		const QString &title,
		const QString &value,
		bool multiline,
		Fn<void(QString)> done,
		const QString &placeholder = QString()) {
	PwShowBox(controller, Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(title));
		const auto field = box->addRow(object_ptr<Ui::InputField>(
			box,
			multiline
				? st::defaultInputField
				: st::defaultInputField,
			multiline
				? Ui::InputField::Mode::MultiLine
				: Ui::InputField::Mode::SingleLine,
			rpl::single(placeholder),
			value));
		box->setFocusCallback([=] { field->setFocusFast(); });
		const auto submit = [=] {
			done(field->getLastText().trimmed());
			box->closeBox();
		};
		field->submits() | rpl::on_next(submit, field->lifetime());
		box->addButton(tr::lng_settings_save(), submit);
		box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
	}));
}

// Plugin settings
class KitHolder final : public Ui::RpWidget {
public:
	KitHolder(QWidget *parent, not_null<QWidget*> content)
	: RpWidget(parent)
	, _content(content) {
		content->setParent(this);
		content->show();
	}

protected:
	int resizeGetHeight(int newWidth) override {
		const auto height = _content->hasHeightForWidth()
			? _content->heightForWidth(newWidth)
			: _content->sizeHint().height();
		_content->setGeometry(0, 0, newWidth, height);
		return height;
	}

private:
	const not_null<QWidget*> _content;

};

using SettingUpdates = base::flat_map<int, Fn<void(const QJsonObject&)>>;

[[nodiscard]] QJsonArray SettingItems(const QString &id) {
	return Call(u"settings"_q, QJsonObject{ { u"id"_q, id } }).toArray();
}

[[nodiscard]] QJsonArray SettingShape(QJsonArray items) {
	for (auto i = 0; i != items.size(); ++i) {
		auto item = items[i].toObject();
		item.remove(u"value"_q);
		items[i] = item;
	}
	return items;
}

[[nodiscard]] QString SettingNumber(double value) {
	const auto rounded = std::round(value);
	return (std::abs(value - rounded) < 0.001)
		? QString::number(int64(rounded))
		: QString::number(value, 'f', 1);
}

void AddSettingSlider(
		not_null<Ui::VerticalLayout*> container,
		const QJsonObject &item,
		int group,
		Fn<void(QJsonValue)> changed,
		SettingUpdates &updates) {
	const auto min = item.value(u"min"_q).toDouble();
	const auto max = item.value(u"max"_q).toDouble();
	const auto step = std::max(item.value(u"step"_q).toDouble(), 0.001);
	if (max <= min) {
		return;
	}
	const auto count = std::clamp(
		int(std::round((max - min) / step)) + 1,
		2,
		2000);
	const auto valueAt = [=](int i) {
		return (i >= count - 1) ? max : (min + std::max(i, 0) * step);
	};
	const auto indexOf = [=](double value) {
		return std::clamp(
			int(std::round((value - min) / step)),
			0,
			count - 1);
	};
	auto current = item.value(u"value"_q).toDouble();
	if (current < min || current > max) {
		current = item.value(u"default"_q).toDouble(min);
	}
	const auto px = [](int value) { return style::ConvertScale(value); };
	const auto card = container->add(object_ptr<Ui::RpWidget>(container));
	card->setProperty("exdGroup", group);
	const auto title = Ui::CreateChild<Ui::FlatLabel>(
		card,
		item.value(u"text"_q).toString(),
		st::boxLabel);
	const auto label = Ui::CreateChild<Ui::FlatLabel>(
		card,
		SettingNumber(current),
		st::boxLabel);
	const auto slider = Ui::CreateChild<Ui::MediaSlider>(
		card,
		st::settingsScale);
	slider->resize(slider->width(), px(28));
	slider->setPseudoDiscrete(
		count,
		[=](int i) { return valueAt(i); },
		valueAt(indexOf(current)),
		[=](double value) { label->setText(SettingNumber(value)); },
		[=](double value) {
			label->setText(SettingNumber(value));
			changed(value);
		});
	rpl::combine(
		card->widthValue(),
		label->widthValue()
	) | rpl::on_next([=](int width, int labelWidth) {
		if (width <= 0) {
			return;
		}
		const auto left = px(22);
		title->resizeToWidth(
			std::max(width - 2 * left - labelWidth - px(12), px(60)));
		title->moveToLeft(left, px(12), width);
		label->moveToRight(left, px(12), width);
		slider->resize(width - 2 * left, px(28));
		slider->moveToLeft(
			left,
			px(12) + title->height() + px(6),
			width);
		card->resize(width, slider->y() + slider->height() + px(12));
	}, card->lifetime());
	card->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(card);
		p.setRenderHint(QPainter::Antialiasing);
		p.fillPath(Kit::GroupShape(card), Kit::RowFill());
	}, card->lifetime());
	updates[item.value(u"index"_q).toInt()] = [=](const QJsonObject &now) {
		const auto value = now.value(u"value"_q).toDouble();
		if (!slider->isChanging()) {
			slider->setValue(indexOf(value) / double(count - 1));
			label->setText(SettingNumber(value));
		}
	};
}

void FillSettingRows(
		not_null<Ui::VerticalLayout*> container,
		not_null<Window::SessionController*> controller,
		const QString &id,
		const QJsonArray &items,
		SettingUpdates &updates) {
	updates.clear();
	if (items.isEmpty()) {
		auto enabled = false;
		for (const auto &entry : Call(u"list"_q).toArray()) {
			const auto info = entry.toObject();
			if (info.value(u"id"_q).toString() == id) {
				enabled = info.value(u"enabled"_q).toBool();
			}
		}
		Ui::AddSkip(container);
		container->add(
			object_ptr<Ui::FlatLabel>(
				container,
				(enabled
					? tr::lng_exd_plugin_no_settings()
					: tr::lng_exd_plugin_settings_off()),
				st::exdAbout),
			st::exdAboutPadding);
		return;
	}
	const auto kindAt = [&](int i) {
		return (i >= 0 && i < items.size())
			? items[i].toObject().value(u"kind"_q).toString()
			: QString();
	};
	const auto grouped = [&](int i) {
		const auto kind = kindAt(i);
		return (kind == u"switch"_q)
			|| (kind == u"selector"_q)
			|| (kind == u"input"_q)
			|| (kind == u"edit_text"_q)
			|| (kind == u"edittext"_q)
			|| (kind == u"slider"_q)
			|| (kind == u"text"_q);
	};
	Ui::AddSkip(container);
	for (auto i = 0; i != items.size(); ++i) {
		const auto item = items[i].toObject();
		const auto kind = kindAt(i);
		const auto index = item.value(u"index"_q).toInt();
		const auto text = item.value(u"text"_q).toString();
		const auto subtext = item.value(u"subtext"_q).toString();
		const auto group = (grouped(i - 1) ? 1 : 0)
			| (grouped(i + 1) ? 2 : 0);
		const auto changed = [=](QJsonValue value) {
			Call(u"setting_changed"_q, QJsonObject{
				{ u"id"_q, id },
				{ u"index"_q, index },
				{ u"value"_q, value },
			});
		};
		const auto addRow = [&](QJsonObject data) {
			if (!subtext.isEmpty()) {
				data.insert(u"subtitle"_q, subtext);
			}
			data.insert(u"icon"_q, item.value(u"icon"_q));
			const auto row = new Kit::Row(nullptr, data);
			row->setProperty("exdGroup", group);
			container->add(object_ptr<KitHolder>(container, row));
			return row;
		};
		if (kind == u"header"_q) {
			container->add(object_ptr<KitHolder>(
				container,
				new Kit::Header(nullptr, text)));
		} else if (kind == u"divider"_q) {
			if (text.isEmpty()) {
				Ui::AddSkip(container);
			} else {
				container->add(
					object_ptr<Ui::FlatLabel>(
						container,
						text,
						st::exdSubtitle),
					style::margins(
						style::ConvertScale(22),
						style::ConvertScale(8),
						style::ConvertScale(22),
						style::ConvertScale(8)));
			}
		} else if (kind == u"switch"_q) {
			const auto row = addRow({
				{ u"title"_q, text },
				{ u"checked"_q, item.value(u"value"_q).toBool() },
			});
			QObject::connect(row, &QAbstractButton::clicked, row, [=] {
				row->setToggled(!row->toggled());
				changed(row->toggled());
			});
			updates[index] = [=](const QJsonObject &now) {
				const auto value = now.value(u"value"_q).toBool();
				if (row->toggled() != value) {
					row->setToggled(value);
				}
			};
		} else if (kind == u"selector"_q) {
			auto options = std::vector<QString>();
			for (const auto &option : item.value(u"items"_q).toArray()) {
				options.push_back(option.toString());
			}
			const auto current = std::make_shared<int>(
				item.value(u"value"_q).toInt());
			const auto name = [=](int value) {
				return (value >= 0 && value < int(options.size()))
					? options[value]
					: QString();
			};
			const auto row = addRow({
				{ u"title"_q, text },
				{ u"value"_q, name(*current) },
				{ u"link"_q, true },
			});
			const auto apply = crl::guard(row, [=](int value) {
				*current = value;
				row->apply({ { u"value"_q, name(value) } });
				if (const auto holder = dynamic_cast<Ui::RpWidget*>(
						row->parentWidget())) {
					holder->resizeToWidth(holder->width());
				}
			});
			QObject::connect(row, &QAbstractButton::clicked, row, [=] {
				PwShowBox(controller, Box([=](not_null<Ui::GenericBox*> box) {
					SingleChoiceBox(box, {
						.title = rpl::single(text),
						.options = options,
						.initialSelection = *current,
						.callback = [=](int value) {
							apply(value);
							changed(value);
						},
					});
				}));
			});
			updates[index] = [=](const QJsonObject &now) {
				const auto value = now.value(u"value"_q).toInt();
				if (*current != value) {
					apply(value);
				}
			};
		} else if (kind == u"input"_q
			|| kind == u"edit_text"_q
			|| kind == u"edittext"_q) {
			const auto title = (kind == u"input"_q || !text.isEmpty())
				? text
				: item.value(u"hint"_q).toString();
			const auto current = std::make_shared<QString>(
				item.value(u"value"_q).toString());
			const auto secret = item.value(u"key"_q).toString().contains(
				u"key"_q,
				Qt::CaseInsensitive);
			const auto shown = [=](const QString &value) {
				return (secret && !value.isEmpty())
					? QString(std::min(int(value.size()), 12), QChar(0x2022))
					: value.left(40).simplified();
			};
			const auto row = addRow({
				{ u"title"_q, title },
				{ u"value"_q, shown(*current) },
				{ u"link"_q, true },
			});
			const auto apply = crl::guard(row, [=](QString value) {
				*current = value;
				row->apply({ { u"value"_q, shown(value) } });
				if (const auto holder = dynamic_cast<Ui::RpWidget*>(
						row->parentWidget())) {
					holder->resizeToWidth(holder->width());
				}
			});
			const auto multiline = item.value(u"multiline"_q).toBool();
			QObject::connect(row, &QAbstractButton::clicked, row, [=] {
				ShowInput(controller, title, *current, multiline, [=](
						QString value) {
					apply(value);
					changed(value);
				});
			});
			updates[index] = [=](const QJsonObject &now) {
				const auto value = now.value(u"value"_q).toString();
				if (*current != value) {
					apply(value);
				}
			};
		} else if (kind == u"slider"_q) {
			AddSettingSlider(container, item, group, changed, updates);
		} else if (kind == u"text"_q) {
			const auto clickable = item.value(u"clickable"_q).toBool()
				|| !item.contains(u"clickable"_q);
			const auto row = addRow({
				{ u"title"_q, text },
				{ u"danger"_q, item.value(u"red"_q).toBool() },
				{ u"link"_q, clickable },
			});
			if (item.value(u"accent"_q).toBool()) {
				row->setProperty(
					"exdColor",
					qlonglong(st::windowActiveTextFg->c.rgba()));
			}
			if (clickable) {
				QObject::connect(row, &QAbstractButton::clicked, row, [=] {
					Call(u"setting_click"_q, QJsonObject{
						{ u"id"_q, id },
						{ u"index"_q, index },
					});
				});
			}
		}
	}
	Ui::AddSkip(container);
}

void SetupSettings(
		not_null<Ui::VerticalLayout*> container,
		not_null<Window::SessionController*> controller,
		const QString &id,
		Fn<void()> refilled) {
	struct State {
		QJsonArray shape;
		SettingUpdates updates;
	};
	const auto state = container->lifetime().make_state<State>();
	const auto fill = [=](const QJsonArray &items) {
		state->shape = SettingShape(items);
		FillSettingRows(container, controller, id, items, state->updates);
	};
	fill(SettingItems(id));
	settingsChanges(
	) | rpl::filter([=](const QString &changed) {
		return changed == id;
	}) | rpl::on_next([=] {
		crl::on_main(container, [=] {
			const auto items = SettingItems(id);
			if (SettingShape(items) != state->shape) {
				container->clear();
				fill(items);
				refilled();
				return;
			}
			for (const auto &value : items) {
				const auto item = value.toObject();
				const auto i = state->updates.find(
					item.value(u"index"_q).toInt());
				if (i != end(state->updates)) {
					i->second(item);
				}
			}
		});
	}, container->lifetime());
}

[[nodiscard]] QString DesktopOsName(QString os) {
	if (os.isEmpty()) {
#if defined Q_OS_WIN
		os = u"windows"_q;
#elif defined Q_OS_MAC
		os = u"macos"_q;
#else
		os = u"linux"_q;
#endif
	}
	if (os == u"windows"_q) {
		return u"Windows"_q;
	} else if (os == u"macos"_q) {
		return u"macOS"_q;
	} else if (os == u"linux"_q) {
		return u"Linux"_q;
	}
	return os;
}

[[nodiscard]] QString PortedLabel(const QJsonObject &meta) {
	const auto os = meta.value(u"desktop_os"_q).toString();
	return os.isEmpty()
		? tr::lng_exd_plugin_ported(tr::now)
		: tr::lng_exd_plugin_ported_os(tr::now, lt_os, DesktopOsName(os));
}

[[nodiscard]] QJsonObject PluginPermissions(const QString &id) {
	return SandboxQuery(u"permissions"_q, id).toObject();
}

[[nodiscard]] bool HasPermissions(const QJsonObject &permissions) {
	return !permissions.value(u"net"_q).toArray().isEmpty()
		|| !permissions.value(u"paths"_q).toArray().isEmpty();
}

void ShowPartialStyled(
	not_null<Window::SessionController*> controller,
	const QJsonObject &info,
	const QStringList &items);
void AddColorPill(
	not_null<Ui::GenericBox*> box,
	const QString &text,
	const style::icon &icon,
	Fn<QColor()> color);
[[nodiscard]] not_null<Ui::RoundButton*> AddPortButton(
	not_null<Ui::GenericBox*> box,
	rpl::producer<QString> text,
	bool primary,
	bool last);

void ShowPartialBox(
		not_null<Window::SessionController*> controller,
		const QJsonObject &info,
		const QStringList &items) {
	ShowPartialStyled(controller, info, items);
}

[[nodiscard]] QString LeakCategoryTitle(const QString &category) {
	if (category == u"session"_q) {
		return tr::lng_exd_leak_session(tr::now);
	} else if (category == u"code"_q) {
		return tr::lng_exd_leak_code(tr::now);
	} else if (category == u"phone"_q) {
		return tr::lng_exd_leak_phone(tr::now);
	} else if (category == u"contacts"_q) {
		return tr::lng_exd_leak_contacts(tr::now);
	} else if (category == u"keys"_q) {
		return tr::lng_exd_leak_keys(tr::now);
	} else if (category == u"seed"_q) {
		return tr::lng_exd_leak_seed(tr::now);
	} else if (category == u"browser"_q) {
		return tr::lng_exd_leak_browser(tr::now);
	} else if (category == u"device"_q) {
		return tr::lng_exd_leak_device(tr::now);
	} else if (category == u"tokens"_q) {
		return tr::lng_exd_leak_tokens(tr::now);
	}
	return category;
}

void AddPermissionToggle(
		not_null<Ui::VerticalLayout*> container,
		rpl::producer<QString> title,
		bool value,
		Fn<void(bool)> changed) {
	const auto button = container->add(object_ptr<Ui::SettingsButton>(
		container,
		std::move(title),
		st::settingsButtonNoIcon));
	button->toggleOn(rpl::single(value));
	button->toggledChanges(
	) | rpl::on_next([=](bool enabled) {
		changed(enabled);
	}, button->lifetime());
}

[[nodiscard]] QString JournalTime(int64 stamp) {
	const auto parsed = base::unixtime::parse(TimeId(stamp));
	const auto time = QLocale().toString(parsed.time(), QLocale::ShortFormat);
	return (parsed.date() == QDate::currentDate())
		? time
		: (QLocale().toString(parsed.date(), u"dd.MM"_q) + ' ' + time);
}

[[nodiscard]] std::vector<QJsonObject> JournalSorted(const QJsonArray &list) {
	auto result = std::vector<QJsonObject>();
	for (const auto &entry : list) {
		result.push_back(entry.toObject());
	}
	ranges::sort(result, ranges::greater(), [](const QJsonObject &o) {
		return o.value(u"last"_q).toDouble();
	});
	if (result.size() > 20) {
		result.resize(20);
	}
	return result;
}

void FillJournal(
		not_null<Ui::VerticalLayout*> container,
		not_null<Window::SessionController*> controller,
		const QString &id,
		Fn<void()> refresh) {
	const auto journal = SandboxQuery(u"journal"_q, id).toObject();
	const auto net = JournalSorted(journal.value(u"net"_q).toArray());
	const auto files = JournalSorted(journal.value(u"files"_q).toArray());
	const auto blocked = JournalSorted(
		journal.value(u"blocked"_q).toArray());
	Ui::AddSkip(container);
	Ui::AddSubsectionTitle(container, tr::lng_exd_plugin_journal());
	if (net.empty() && files.empty() && blocked.empty()) {
		container->add(
			object_ptr<Ui::FlatLabel>(
				container,
				tr::lng_exd_plugin_journal_empty(),
				st::exdAbout),
			st::exdAboutPadding);
	}
	for (const auto &item : net) {
		const auto key = item.value(u"key"_q).toString();
		const auto count = int(item.value(u"count"_q).toDouble());
		const auto last = int64(item.value(u"last"_q).toDouble());
		const auto button = Settings::AddButtonWithLabel(
			container,
			rpl::single(key),
			rpl::single(QString::number(count)
				+ QString::fromUtf8(" \xC2\xB7 ")
				+ JournalTime(last)),
			st::settingsButtonNoIcon);
		button->setClickedCallback([=] {
			PwShowBox(controller, Ui::MakeConfirmBox({
				.text = tr::lng_exd_plugin_journal_block_sure(
					tr::now,
					lt_target,
					key),
				.confirmed = [=](Fn<void()> close) {
					SandboxQuery(
						u"set_rule"_q,
						id,
						u"net"_q,
						key + u"=deny"_q);
					close();
					refresh();
				},
				.confirmText = tr::lng_exd_plugin_journal_block(),
				.confirmStyle = &st::attentionBoxButton,
			}));
		});
	}
	for (const auto &item : files) {
		const auto key = item.value(u"key"_q).toString();
		Settings::AddButtonWithLabel(
			container,
			rpl::single(QDir::toNativeSeparators(key)),
			rpl::single(JournalTime(int64(item.value(u"last"_q).toDouble()))),
			st::settingsButtonNoIcon);
	}
	for (const auto &item : blocked) {
		const auto key = item.value(u"key"_q).toString();
		auto text = key;
		if (key.startsWith(u"leak:"_q)) {
			text = LeakCategoryTitle(key.section(':', 1, 1))
				+ u": "_q
				+ key.section(':', 2);
		} else if (key.startsWith(u"path:"_q)) {
			text = tr::lng_exd_plugin_journal_path(
				tr::now,
				lt_target,
				QDir::toNativeSeparators(key.mid(5)));
		} else if (key.startsWith(u"net:"_q)) {
			text = tr::lng_exd_plugin_journal_conn(
				tr::now,
				lt_target,
				key.mid(4));
		} else if (key.startsWith(u"registry:"_q)) {
			text = tr::lng_exd_plugin_journal_registry(
				tr::now,
				lt_target,
				key.mid(9));
		} else if (key.startsWith(u"native:"_q)) {
			text = tr::lng_exd_plugin_journal_native(tr::now);
		} else if (key.startsWith(u"process:"_q)) {
			text = tr::lng_exd_plugin_journal_process(tr::now);
		} else if (key == u"msg_send"_q) {
			text = tr::lng_exd_plugin_perm_msg_send(tr::now);
		} else if (key == u"msg_edit"_q) {
			text = tr::lng_exd_plugin_perm_msg_edit(tr::now);
		} else if (key == u"msg_delete"_q) {
			text = tr::lng_exd_plugin_perm_msg_delete(tr::now);
		}
		Settings::AddButtonWithLabel(
			container,
			rpl::single(text),
			rpl::single(JournalTime(int64(item.value(u"last"_q).toDouble()))),
			st::settingsAttentionButton);
	}
	Ui::AddSkip(container);
	Ui::AddDividerText(container, tr::lng_exd_plugin_journal_about());
}

[[nodiscard]] QString PermKeyTitle(const QString &key) {
	return (key == u"messages.read"_q)
		? tr::lng_exd_perm_key_messages_read(tr::now)
		: (key == u"messages.send"_q)
		? tr::lng_exd_perm_key_messages_send(tr::now)
		: (key == u"network"_q)
		? tr::lng_exd_perm_key_network(tr::now)
		: (key == u"files"_q)
		? tr::lng_exd_perm_key_files(tr::now)
		: (key == u"intents"_q)
		? tr::lng_exd_perm_key_intents(tr::now)
		: (key == u"settings"_q)
		? tr::lng_exd_perm_key_settings(tr::now)
		: (key == u"hooks"_q)
		? tr::lng_exd_perm_key_hooks(tr::now)
		: (key == u"hooks.look"_q)
		? tr::lng_exd_perm_hooks_look(tr::now)
		: (key == u"hooks.menu"_q)
		? tr::lng_exd_perm_hooks_menu(tr::now)
		: (key == u"hooks.read"_q)
		? tr::lng_exd_perm_hooks_read(tr::now)
		: (key == u"hooks.write"_q)
		? tr::lng_exd_perm_hooks_write(tr::now)
		: (key == u"hooks.profile"_q)
		? tr::lng_exd_perm_hooks_profile(tr::now)
		: (key == u"hooks.player"_q)
		? tr::lng_exd_perm_hooks_player(tr::now)
		: (key == u"hooks.notify"_q)
		? tr::lng_exd_perm_hooks_notify(tr::now)
		: (key == u"hooks.system"_q)
		? tr::lng_exd_perm_hooks_system(tr::now)
		: tr::lng_exd_perm_key_native(tr::now);
}

void AddHookGroup(
		not_null<Ui::VerticalLayout*> container,
		const QJsonObject &group,
		int level,
		int neighbours,
		Fn<void(QString, bool)> changed) {
	const auto key = group.value(u"key"_q).toString();
	const auto allowed = (group.value(u"state"_q).toString() == u"allow"_q);
	auto hooks = QStringList();
	for (const auto &value : group.value(u"hooks"_q).toArray()) {
		hooks.push_back(value.toString());
	}
	auto data = QJsonObject{ { u"title"_q, PermKeyTitle(key) } };
	if (!hooks.isEmpty()) {
		data.insert(u"subtitle"_q, tr::lng_exd_perm_hooks_show(
			tr::now,
			lt_amount,
			QString::number(hooks.size())));
	}
	if (level == 1) {
		data.insert(u"checked"_q, allowed);
	} else {
		data.insert(u"value"_q, allowed
			? tr::lng_exd_plugin_perm_allowed(tr::now)
			: tr::lng_exd_plugin_perm_denied(tr::now));
	}
	const auto row = new Kit::Row(nullptr, data);
	row->setProperty("exdGroup", neighbours);
	container->add(object_ptr<KitHolder>(container, row));
	if (level == 1) {
		QObject::connect(row, &QAbstractButton::clicked, row, [=] {
			row->setToggled(!row->toggled());
			changed(key, row->toggled());
		});
	}
	if (hooks.isEmpty()) {
		return;
	}
	const auto wrap = container->add(
		object_ptr<Ui::SlideWrap<Ui::VerticalLayout>>(
			container,
			object_ptr<Ui::VerticalLayout>(container)),
		style::margins(),
		style::al_justify);
	const auto list = wrap->entity();
	list->setProperty("exdGroup", 1 | (neighbours & 2));
	list->add(
		object_ptr<Ui::FlatLabel>(
			list,
			rpl::single(hooks.join('\n')),
			st::exdSubtitle),
		style::margins(
			style::ConvertScale(22),
			style::ConvertScale(12),
			style::ConvertScale(22),
			style::ConvertScale(12)),
		style::al_justify)->setSelectable(true);
	list->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(list);
		p.setRenderHint(QPainter::Antialiasing);
		p.fillPath(Kit::GroupShape(list), Kit::RowFill());
	}, list->lifetime());
	wrap->toggle(false, anim::type::instant);
	row->setExpand([=] {
		const auto shown = !wrap->toggled();
		wrap->toggle(shown, anim::type::normal);
		row->setProperty("exdGroup", neighbours | (shown ? 2 : 0));
		row->setExpanded(shown);
	});
}

void FillPermissions(
		not_null<Ui::VerticalLayout*> container,
		not_null<Window::SessionController*> controller,
		const QString &id,
		Fn<void()> refresh) {
	const auto permissions = PluginPermissions(id);
	Ui::AddSkip(container);
	auto extra = std::map<QString, QString>();
	for (const auto &entry : permissions.value(u"extra"_q).toArray()) {
		const auto item = entry.toObject();
		extra[item.value(u"key"_q).toString()]
			= item.value(u"rule"_q).toString();
	}
	const auto setExtra = [=](const QString &key, const QString &value) {
		SandboxQuery(u"set_rule"_q, id, u"extra"_q, key + '=' + value);
	};
	const auto info = SandboxQuery(u"perm_info"_q, id).toObject();
	const auto pluginLevel = std::clamp(info.value(u"level"_q).toInt(1), 0, 2);
	const auto levelTitle = [](int value) {
		return (value == 0)
			? tr::lng_exd_perm_level_isolated(tr::now)
			: (value == 2)
			? tr::lng_exd_perm_level_trusted(tr::now)
			: tr::lng_exd_perm_level_gated(tr::now);
	};
	const auto levelButton = Settings::AddButtonWithLabel(
		container,
		tr::lng_exd_perm_level_title(),
		rpl::single(levelTitle(pluginLevel)),
		st::settingsButtonNoIcon);
	levelButton->setClickedCallback([=] {
		PwShowBox(controller, Box([=](not_null<Ui::GenericBox*> box) {
			SingleChoiceBox(box, {
				.title = tr::lng_exd_perm_level_title(),
				.options = {
					tr::lng_exd_perm_level_isolated(tr::now),
					tr::lng_exd_perm_level_gated(tr::now),
					tr::lng_exd_perm_level_trusted(tr::now),
				},
				.initialSelection = pluginLevel,
				.callback = [=](int index) {
					SandboxQuery(
						u"set_plugin_level"_q,
						id,
						QString::number(index));
					Call(u"reload"_q, QJsonObject{ { u"id"_q, id } });
					crl::on_main(container, refresh);
				},
			});
			box->addRow(
				object_ptr<Ui::FlatLabel>(
					box,
					rpl::single(tr::lng_exd_perm_level_isolated(tr::now)
						+ u": "_q
						+ tr::lng_exd_perm_level_isolated_about(tr::now)
						+ u"\n"_q
						+ tr::lng_exd_perm_level_gated(tr::now)
						+ u": "_q
						+ tr::lng_exd_perm_level_gated_about(tr::now)
						+ u"\n"_q
						+ tr::lng_exd_perm_level_trusted(tr::now)
						+ u": "_q
						+ tr::lng_exd_perm_level_trusted_about(tr::now)),
					st::exdAbout),
				st::boxRowPadding);
		}));
	});
	const auto legacy = [](const QString &key) {
		return (key == u"messages.send"_q)
			? QStringList{ u"msg_send"_q, u"msg_edit"_q, u"msg_delete"_q }
			: (key == u"files"_q)
			? QStringList{ u"files_read"_q, u"files_write"_q }
			: (key == u"intents"_q)
			? QStringList{ u"links"_q }
			: QStringList();
	};
	Ui::AddSkip(container);
	Ui::AddSubsectionTitle(container, tr::lng_exd_perm_keys_title());
	for (const auto &entry : info.value(u"perms"_q).toArray()) {
		const auto item = entry.toObject();
		const auto key = item.value(u"key"_q).toString();
		const auto state = item.value(u"state"_q).toString();
		if (key.startsWith(u"hooks"_q)) {
			continue;
		}
		if (pluginLevel != 1 || key == u"native"_q) {
			Settings::AddButtonWithLabel(
				container,
				rpl::single(PermKeyTitle(key)),
				((pluginLevel == 1)
					? tr::lng_exd_perm_trusted_only()
					: (state == u"allow"_q)
					? tr::lng_exd_plugin_perm_allowed()
					: tr::lng_exd_plugin_perm_denied()),
				st::settingsButtonNoIcon);
			continue;
		}
		AddPermissionToggle(
			container,
			rpl::single(PermKeyTitle(key)),
			(state == u"allow"_q),
			[=](bool enabled) {
				setExtra(u"p:"_q + key, enabled ? u"allow"_q : u"deny"_q);
				if (enabled) {
					for (const auto &old : legacy(key)) {
						setExtra(old, QString());
					}
					if (key == u"network"_q) {
						SandboxQuery(u"set_rule"_q, id, u"net"_q, u"*="_q);
					}
				}
				Call(u"reload"_q, QJsonObject{ { u"id"_q, id } });
			});
	}
	const auto groups = SandboxQuery(u"hook_groups"_q, id).toArray();
	if (!groups.isEmpty()) {
		Ui::AddSkip(container);
		Ui::AddDivider(container);
		Ui::AddSkip(container);
		Ui::AddSubsectionTitle(container, tr::lng_exd_perm_key_hooks());
		for (auto i = 0; i != groups.size(); ++i) {
			const auto neighbours = (i ? 1 : 0)
				| ((i + 1 < groups.size()) ? 2 : 0);
			AddHookGroup(container, groups[i].toObject(), pluginLevel, neighbours, [=](
					const QString &key,
					bool enabled) {
				setExtra(u"p:"_q + key, enabled ? u"allow"_q : u"deny"_q);
				Call(u"reload"_q, QJsonObject{ { u"id"_q, id } });
			});
		}
	}
	Ui::AddSkip(container);
	Ui::AddDividerText(container, tr::lng_exd_perm_keys_about());
	Ui::AddSkip(container);
	Ui::AddSubsectionTitle(container, tr::lng_exd_perm_extra_title());
	const auto level = Exd::Int(u"plugins_guard_level"_q);
	if (level < 1) {
		Settings::AddButtonWithLabel(
			container,
			tr::lng_exd_plugin_perm_process(),
			tr::lng_exd_plugin_perm_level_locked(),
			st::settingsButtonNoIcon);
	} else {
		AddPermissionToggle(
			container,
			tr::lng_exd_plugin_perm_process(),
			extra[u"process"_q] == u"allow"_q,
			[=](bool enabled) {
				setExtra(u"process"_q, enabled ? u"allow"_q : u"deny"_q);
			});
	}
	AddPermissionToggle(
		container,
		tr::lng_exd_plugin_perm_clipboard(),
		extra[u"clipboard"_q] != u"deny"_q,
		[=](bool enabled) {
			setExtra(u"clipboard"_q, enabled ? QString() : u"deny"_q);
		});
	AddPermissionToggle(
		container,
		tr::lng_exd_plugin_perm_notify(),
		extra[u"notify"_q] != u"deny"_q,
		[=](bool enabled) {
			setExtra(u"notify"_q, enabled ? QString() : u"deny"_q);
		});
	const auto revoke = [=](QString kind, QString key, QString target) {
		PwShowBox(controller, Ui::MakeConfirmBox({
			.text = tr::lng_exd_plugin_perm_revoke_sure(
				tr::now,
				lt_target,
				target),
			.confirmed = [=](Fn<void()> close) {
				SandboxQuery(u"revoke"_q, id, kind, key);
				close();
				refresh();
				notifyListChanged();
			},
			.confirmText = tr::lng_exd_plugin_perm_reset(),
		}));
	};
	for (const auto &entry : permissions.value(u"net"_q).toArray()) {
		const auto item = entry.toObject();
		const auto key = item.value(u"key"_q).toString();
		if (key == u"*"_q) {
			continue;
		}
		const auto allowed = (item.value(u"rule"_q).toString() == u"allow"_q);
		const auto shown = key.startsWith(u"udp:"_q)
			? tr::lng_exd_plugin_perm_udp(tr::now, lt_target, key.mid(4))
			: key.startsWith(u"leak:"_q)
			? tr::lng_exd_plugin_perm_leak(
				tr::now,
				lt_what,
				LeakCategoryTitle(key.mid(5).section('|', 0, 0)),
				lt_target,
				key.mid(5).section('|', 1))
			: key;
		const auto button = Settings::AddButtonWithLabel(
			container,
			rpl::single(shown),
			(allowed
				? tr::lng_exd_plugin_perm_allowed()
				: tr::lng_exd_plugin_perm_denied()),
			st::settingsButtonNoIcon);
		button->setClickedCallback([=] {
			revoke(u"net"_q, key, shown);
		});
	}
	for (const auto &entry : permissions.value(u"paths"_q).toArray()) {
		const auto key = entry.toObject().value(u"key"_q).toString();
		const auto shown = QDir::toNativeSeparators(key);
		const auto button = Settings::AddButtonWithLabel(
			container,
			rpl::single(QFileInfo(key).fileName().isEmpty()
				? shown
				: QFileInfo(key).fileName()),
			tr::lng_exd_plugin_perm_folder(),
			st::settingsButtonNoIcon);
		button->setClickedCallback([=] {
			revoke(u"path"_q, key, shown);
		});
	}
	if (HasPermissions(permissions)
		|| !permissions.value(u"extra"_q).toArray().isEmpty()) {
		const auto all = container->add(object_ptr<Ui::SettingsButton>(
			container,
			tr::lng_exd_plugin_perm_reset_all(),
			st::settingsAttentionButton));
		all->setClickedCallback([=] {
			PwShowBox(controller, Ui::MakeConfirmBox({
				.text = tr::lng_exd_plugin_perm_reset_all_sure(),
				.confirmed = [=](Fn<void()> close) {
					SandboxQuery(u"revoke"_q, id, u"all"_q);
					close();
					refresh();
					notifyListChanged();
				},
				.confirmText = tr::lng_exd_plugin_perm_reset(),
				.confirmStyle = &st::attentionBoxButton,
			}));
		});
	}
	Ui::AddSkip(container);
	Ui::AddDividerText(container, tr::lng_exd_plugin_perm_about());
	FillJournal(container, controller, id, refresh);
}

[[nodiscard]] QStringList PinnedPlugins() {
	return String(u"plugins_pinned"_q).split(',', Qt::SkipEmptyParts);
}

void SetPluginPinned(const QString &id, bool pinned) {
	auto list = PinnedPlugins();
	list.removeAll(id);
	if (pinned) {
		list.push_front(id);
	}
	Config::Instance().setString(u"plugins_pinned"_q, list.join(','));
}

} // namespace

void SharePluginFile(
		not_null<Window::SessionController*> controller,
		const QString &path) {
	if (path.isEmpty() || !QFile::exists(path)) {
		controller->showToast(tr::lng_exd_plugins_bad_file(tr::now));
		return;
	}
	const auto session = &controller->session();
	PwShowBox(controller, Window::PrepareChooseRecipientBox(session, [=](
			not_null<Data::Thread*> thread) {
		auto list = Storage::PrepareMediaList(
			QStringList{ path },
			st::sendMediaPreviewSize,
			session->premium());
		if (list.error != Ui::PreparedList::Error::None
			|| list.files.empty()) {
			controller->showToast(tr::lng_exd_plugins_bad_file(tr::now));
			return true;
		}
		session->api().sendFiles(
			std::move(list),
			SendMediaType::File,
			nullptr,
			Api::SendAction(thread));
		controller->showToast(tr::lng_exd_plugins_shared(tr::now));
		return true;
	}));
}

namespace {

void SharePlugin(
		not_null<Window::SessionController*> controller,
		const QString &id,
		const QString &path) {
	if (!InterceptClientEvent(
			u"share_plugin"_q,
			nullptr,
			QJsonObject{ { u"plugin"_q, id } })) {
		SharePluginFile(controller, path);
	}
}

void OpenCodeInEditor(const QString &name, const QString &code) {
	auto safe = name;
	safe.replace(QRegularExpression(u"[^A-Za-z0-9_\\-]+"_q), u"_"_q);
	const auto folder = QDir::tempPath() + u"/exd_code"_q;
	QDir().mkpath(folder);
	const auto target = folder + u"/"_q + (safe.isEmpty() ? u"plugin"_q : safe) + u".txt"_q;
	auto file = QFile(target);
	if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		return;
	}
	file.write(code.toUtf8());
	file.close();
	File::Launch(target);
}

void ShowPluginCode(
		not_null<Window::SessionController*> controller,
		const QString &name,
		const QString &path) {
	auto code = Call(u"source"_q, QJsonObject{
		{ u"path"_q, path },
	}).toString();
	if (code.isEmpty()) {
		auto file = QFile(path);
		if (!file.open(QIODevice::ReadOnly)) {
			controller->showToast(tr::lng_exd_plugins_bad_file(tr::now));
			return;
		}
		code = QString::fromUtf8(file.readAll());
	}
	PwShowBox(controller, Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(name));
		box->setWidth(st::exdPluginCodeWidth);
		constexpr auto kHighlightLimit = 30000;
		auto text = TextWithEntities{ code };
		text.entities.push_back(EntityInText(
			EntityType::Pre,
			0,
			code.size(),
			(code.size() > kHighlightLimit) ? QString() : u"python"_q));
		const auto label = box->addRow(
			object_ptr<Ui::FlatLabel>(box, st::exdPluginCode));
		label->setMarkedText(text);
		label->setSelectable(true);
		box->addButton(tr::lng_exd_plugins_copy_code(), [=] {
			QGuiApplication::clipboard()->setText(code);
			controller->showToast(tr::lng_text_copied(tr::now));
		});
		box->addLeftButton(tr::lng_exd_plugin_code_open(), [=] {
			OpenCodeInEditor(name, code);
		});
		box->addButton(tr::lng_close(), [=] { box->closeBox(); });
	}));
}

constexpr auto kPuzzleSvg = "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'><path fill='#ffffff' d='M20.5 11H19V7c0-1.1-.9-2-2-2h-4V3.5C13 2.12 11.88 1 10.5 1S8 2.12 8 3.5V5H4c-1.1 0-1.99.9-1.99 2v3.8H3.5c1.49 0 2.7 1.21 2.7 2.7s-1.21 2.7-2.7 2.7H2V20c0 1.1.9 2 2 2h3.8v-1.5c0-1.49 1.21-2.7 2.7-2.7 1.49 0 2.7 1.21 2.7 2.7V22H17c1.1 0 2-.9 2-2v-4h1.5c1.38 0 2.5-1.12 2.5-2.5S21.88 11 20.5 11z'/></svg>";

[[nodiscard]] QImage PuzzleImage(int size, QColor color) {
	const auto ratio = style::DevicePixelRatio();
	auto result = QImage(
		QSize(size, size) * ratio,
		QImage::Format_ARGB32_Premultiplied);
	result.fill(Qt::transparent);
	{
		auto p = QPainter(&result);
		QSvgRenderer(QByteArray(kPuzzleSvg)).render(
			&p,
			QRectF(0, 0, size * ratio, size * ratio));
	}
	result = style::colorizeImage(result, color);
	result.setDevicePixelRatio(ratio);
	return result;
}

[[nodiscard]] TextWithEntities WithLinks(const QString &text) {
	auto result = TextUtilities::ParseEntities(
		text,
		TextParseLinks
			| TextParseMentions
			| TextParseHashtags
			| TextParseMarkdown);
	static const auto kLink = QRegularExpression(
		u"\\[([^\\]\\n]+)\\]\\(((?:https?://|tg://)[^\\s)]+)\\)"_q);
	auto matches = std::vector<QRegularExpressionMatch>();
	auto iterator = kLink.globalMatch(result.text);
	while (iterator.hasNext()) {
		matches.push_back(iterator.next());
	}
	for (auto i = int(matches.size()) - 1; i >= 0; --i) {
		const auto &match = matches[i];
		const auto start = int(match.capturedStart());
		const auto end = int(match.capturedEnd());
		const auto label = match.captured(1);
		const auto url = match.captured(2);
		const auto delta = int(label.size()) - (end - start);
		auto entities = EntitiesInText();
		for (const auto &entity : result.entities) {
			const auto from = entity.offset();
			const auto till = from + entity.length();
			if (from >= start && till <= end) {
				continue;
			} else if (from >= end) {
				entities.push_back(EntityInText(
					entity.type(),
					from + delta,
					entity.length(),
					entity.data()));
			} else if (from <= start && till >= end) {
				entities.push_back(EntityInText(
					entity.type(),
					from,
					entity.length() + delta,
					entity.data()));
			} else if (till <= start) {
				entities.push_back(entity);
			}
		}
		result.text.replace(start, end - start, label);
		entities.push_back(EntityInText(
			EntityType::CustomUrl,
			start,
			int(label.size()),
			url));
		std::sort(entities.begin(), entities.end(), [](
				const EntityInText &a,
				const EntityInText &b) {
			return a.offset() < b.offset();
		});
		result.entities = std::move(entities);
	}
	for (auto &entity : result.entities) {
		if (entity.type() == EntityType::Mention) {
			const auto name = result.text.mid(
				entity.offset(),
				entity.length()).mid(1);
			entity = EntityInText(
				EntityType::CustomUrl,
				entity.offset(),
				entity.length(),
				u"https://t.me/"_q + name);
		}
	}
	return result;
}

[[nodiscard]] bool VersionLess(const QString &a, const QString &b) {
	const auto parse = [](const QString &text) {
		auto result = std::vector<int>();
		for (const auto &part : text.trimmed().split('.')) {
			auto digits = QString();
			for (const auto ch : part) {
				if (!ch.isDigit()) {
					break;
				}
				digits.append(ch);
			}
			if (digits.isEmpty()) {
				break;
			}
			result.push_back(digits.toInt());
		}
		return result;
	};
	auto x = parse(a);
	auto y = parse(b);
	if (x.empty() || y.empty()) {
		return false;
	}
	const auto size = std::max(x.size(), y.size());
	x.resize(size, 0);
	y.resize(size, 0);
	return x < y;
}

[[nodiscard]] TextWithEntities MetaWithLinks(
		const QString &version,
		const QString &author) {
	auto result = TextWithEntities();
	if (!version.isEmpty()) {
		result.append(u"v"_q + version);
	}
	if (!author.isEmpty()) {
		if (!result.empty()) {
			result.append(QString::fromUtf8(" \xE2\x80\xA2 "));
		}
		result.append(WithLinks(author));
	}
	return result;
}

void PlaceMetaLabel(
		not_null<Ui::FlatLabel*> label,
		int left,
		int top,
		int width) {
	const auto geometry = QRect(
		left,
		top,
		std::max(width, 1),
		st::normalFont->height + 2);
	if (label->geometry() != geometry) {
		label->resizeToWidth(geometry.width());
		label->setGeometry(geometry);
	}
	label->show();
}

void ActivatePluginLink(
		not_null<Window::SessionController*> controller,
		const ClickHandlerPtr &handler,
		Qt::MouseButton button) {
	if (!handler) {
		return;
	}
	const auto weak = base::make_weak(controller);
	handler->onClick({
		button,
		QVariant::fromValue(ClickHandlerContext{
			.sessionWindow = weak,
		}),
	});
	if (const auto strong = weak.get()) {
		strong->window().activate();
	}
}

void SetupPluginLinks(
		not_null<Ui::FlatLabel*> label,
		not_null<Window::SessionController*> controller) {
	label->setClickHandlerFilter([=](
			const ClickHandlerPtr &handler,
			Qt::MouseButton button) {
		ActivatePluginLink(controller, handler, button);
		return false;
	});
}

void SetupLinks(
		not_null<Ui::FlatLabel*> label,
		not_null<Ui::GenericBox*> box,
		not_null<Window::SessionController*> controller) {
	const auto weak = base::make_weak(controller);
	label->setClickHandlerFilter([=](
			const ClickHandlerPtr &handler,
			Qt::MouseButton button) {
		crl::on_main([=] {
			if (const auto strong = weak.get()) {
				ActivatePluginLink(strong, handler, button);
			}
		});
		box->closeBox();
		return false;
	});
}

[[nodiscard]] QString ExdIconFramePath(const QString &key) {
	const auto hash = QCryptographicHash::hash(
		key.toUtf8(),
		QCryptographicHash::Md5).toHex();
	return cWorkingDir()
		+ u"tdata/exd_plugin_icons/"_q
		+ QString::fromLatin1(hash)
		+ u".png"_q;
}

[[nodiscard]] base::flat_map<QString, QImage> &ExdIconFrames() {
	static auto result = base::flat_map<QString, QImage>();
	return result;
}

[[nodiscard]] QImage ExdLoadIconFrame(const QString &key) {
	auto &frames = ExdIconFrames();
	if (const auto i = frames.find(key); i != end(frames)) {
		return i->second;
	}
	auto image = QImage(ExdIconFramePath(key));
	if (!image.isNull()) {
		image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
		image.setDevicePixelRatio(style::DevicePixelRatio());
		frames.emplace(key, image);
	}
	return image;
}

void ExdStoreIconFrame(const QString &key, QImage image) {
	ExdIconFrames()[key] = image;
	const auto path = ExdIconFramePath(key);
	crl::async([=] {
		QDir().mkpath(QFileInfo(path).absolutePath());
		image.save(path, "PNG");
	});
}

void SetupPluginIcon(
		not_null<Ui::AbstractButton*> widget,
		not_null<Window::SessionController*> controller,
		const QString &icon,
		int size,
		int badge,
		Fn<QColor()> ring = nullptr) {
	struct State {
		std::unique_ptr<Ui::Text::CustomEmoji> emoji;
		StickerSetIdentifier set;
		QImage image;
		QImage puzzle;
		Ui::Animations::Simple appear;
		bool failed = false;
		bool shown = false;
		bool captured = false;
	};
	widget->resize(size + badge / 3, size + badge / 3);
	const auto state = widget->lifetime().make_state<State>();
	const auto slash = icon.lastIndexOf('/');
	state->failed = (slash <= 0);
	const auto frameKey = icon + u"@"_q + QString::number(size);
	if (!state->failed) {
		state->image = ExdLoadIconFrame(frameKey);
		if (!state->image.isNull()) {
			state->shown = true;
			state->captured = true;
		}
	}
	const auto startAppear = [=] {
		if (state->shown) {
			return;
		}
		state->shown = true;
		state->appear.start(
			[=] { widget->update(); },
			0.,
			1.,
			st::exdInstallIconDuration,
			anim::easeOutCirc);
	};
	if (state->failed) {
		auto length = 0;
		const auto trimmed = icon.trimmed();
		const auto emoji = Ui::Emoji::Find(trimmed, &length);
		if (emoji && length == trimmed.size()) {
			const auto ratio = style::DevicePixelRatio();
			auto image = QImage(
				QSize(size, size) * ratio,
				QImage::Format_ARGB32_Premultiplied);
			image.setDevicePixelRatio(ratio);
			image.fill(Qt::transparent);
			{
				auto q = QPainter(&image);
				const auto large = Ui::Emoji::GetSizeLarge();
				const auto drawn = large / ratio;
				const auto scale = size * 0.8 / drawn;
				q.setRenderHint(QPainter::SmoothPixmapTransform);
				q.translate(size / 2., size / 2.);
				q.scale(scale, scale);
				Ui::Emoji::Draw(q, emoji, large, -drawn / 2, -drawn / 2);
			}
			state->image = std::move(image);
			state->failed = false;
			state->shown = true;
		}
	}
	widget->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(widget);
		auto hq = PainterHighQualityEnabler(p);
		const auto left = (widget->width() - size - badge / 3) / 2;
		const auto rect = QRect(left, 0, size, size);
		const auto radius = st::exdInstallIconRadius;
		p.setPen(Qt::NoPen);
		const auto emojiReady = state->emoji && state->emoji->ready();
		if (emojiReady) {
			startAppear();
			if (!state->captured) {
				state->captured = true;
				const auto ratio = style::DevicePixelRatio();
				auto frame = QImage(
					QSize(size, size) * ratio,
					QImage::Format_ARGB32_Premultiplied);
				frame.setDevicePixelRatio(ratio);
				frame.fill(Qt::transparent);
				{
					auto q = QPainter(&frame);
					auto fhq = PainterHighQualityEnabler(q);
					const auto real = std::max(
						size,
						int(st::exdInstallIcon));
					q.translate(size / 2., size / 2.);
					if (real != size) {
						q.scale(size / float64(real), size / float64(real));
					}
					state->emoji->paint(q, {
						.textColor = st::windowFg->c,
						.now = crl::now(),
						.position = QPoint(-real / 2, -real / 2),
					});
				}
				ExdStoreIconFrame(frameKey, frame);
			}
		}
		const auto fallback = state->failed
			&& state->image.isNull()
			&& !emojiReady;
		if (fallback) {
			p.setBrush(st::windowBgOver);
			p.drawRoundedRect(rect, radius, radius);
			st::exdIconPlugins.paintInCenter(
				p,
				rect,
				st::windowFg->c);
		} else {
			const auto shown = (state->image.isNull() && !emojiReady)
				? 0.
				: state->appear.value(1.);
			if (shown < 1.) {
				p.setOpacity(1. - shown);
				Exd::PaintLoading(p, rect, radius);
				p.setOpacity(1.);
			}
			if (shown > 0.) {
				const auto scale = 0.85 + 0.15 * shown;
				p.setOpacity(shown);
				p.translate(rect.center());
				p.scale(scale, scale);
				if (emojiReady) {
					const auto real = std::max(size, int(st::exdInstallIcon));
					if (real != size) {
						p.scale(size / float64(real), size / float64(real));
					}
					state->emoji->paint(p, {
						.textColor = st::windowFg->c,
						.now = crl::now(),
						.position = QPoint(-real / 2, -real / 2),
					});
				} else {
					const auto real = state->image.size()
						/ state->image.devicePixelRatio();
					p.drawImage(
						QPoint(-real.width() / 2, -real.height() / 2),
						state->image);
				}
				p.resetTransform();
				p.setOpacity(1.);
			}
		}
		if (badge > 0 && !fallback) {
			const auto side = badge * 3 / 4;
			const auto stroke = std::max(st::exdInstallBadgeStroke / 2, 1);
			const auto chip = QRect(
				std::min(rect.x() + rect.width() - side + stroke, widget->width() - side),
				std::min(rect.y() + rect.height() - side + stroke, widget->height() - side),
				side,
				side);
			const auto radius = side / 3.;
			p.setPen(Qt::NoPen);
			p.setBrush(ring ? ring() : st::boxBg->c);
			p.drawRoundedRect(chip, radius, radius);
			const auto inner = chip.marginsRemoved(
				{ stroke, stroke, stroke, stroke });
			p.setBrush(st::windowBgOver);
			p.drawRoundedRect(inner, radius - stroke, radius - stroke);
			const auto glyph = std::max(inner.width() * 2 / 3, 1);
			if (state->puzzle.isNull()
				|| state->puzzle.width() != glyph * style::DevicePixelRatio()) {
				state->puzzle = PuzzleImage(glyph, st::windowFg->c);
			}
			p.drawImage(
				QRect(
					inner.x() + (inner.width() - glyph) / 2,
					inner.y() + (inner.height() - glyph) / 2,
					glyph,
					glyph),
				state->puzzle);
		}
	}, widget->lifetime());
	widget->setClickedCallback([=] {
		if (state->set.shortName.isEmpty() && !state->set.id) {
			return;
		}
		PwShowBox(controller, Box<StickerSetBox>(
			controller->uiShow(),
			state->set,
			Data::StickersType::Stickers));
	});

	if (state->failed) {
		return;
	}
	const auto name = icon.left(slash);
	const auto index = icon.mid(slash + 1).toInt();
	const auto session = &controller->session();
	const auto weak = base::make_weak(widget);
	static auto Cache = base::flat_map<QString, DocumentId>();
	const auto useDocument = [=](not_null<DocumentData*> document) {
		state->emoji = session->data().customEmojiManager().create(
			document,
			[=] { widget->update(); },
			Data::CustomEmojiManager::SizeTag::Isolated,
			std::max(size, int(st::exdInstallIcon)));
		widget->update();
	};
	if (const auto i = Cache.find(icon); i != end(Cache)) {
		const auto document = session->data().document(i->second);
		if (document->sticker()) {
			state->set = document->sticker()->set;
			useDocument(document);
			return;
		}
	}
	session->api().request(MTPmessages_GetStickerSet(
		MTP_inputStickerSetShortName(MTP_string(name)),
		MTP_int(0)
	)).done([=](const MTPmessages_StickerSet &result) {
		if (!weak) {
			return;
		}
		result.match([&](const MTPDmessages_stickerSet &data) {
			const auto set = session->data().stickers().feedSetFull(data);
			state->set = set->identifier();
			if (index < 0 || index >= set->stickers.size()) {
				state->failed = true;
				widget->update();
				return;
			}
			const auto document = set->stickers[index];
			Cache[icon] = document->id;
			useDocument(document);
		}, [&](const MTPDmessages_stickerSetNotModified &) {
			state->failed = true;
			widget->update();
		});
	}).fail([=] {
		if (weak) {
			state->failed = true;
			widget->update();
		}
	}).send();
}

void AddInstallIconTo(
		not_null<Ui::VerticalLayout*> container,
		not_null<Window::SessionController*> controller,
		const QString &icon) {
	const auto widget = container->add(
		object_ptr<Ui::AbstractButton>(container),
		st::exdInstallIconPadding);
	SetupPluginIcon(
		widget,
		controller,
		icon,
		st::exdInstallIcon,
		st::exdInstallBadge);
}

void AddInstallIcon(
		not_null<Ui::GenericBox*> box,
		not_null<Window::SessionController*> controller,
		const QString &icon) {
	const auto widget = box->addRow(
		object_ptr<Ui::AbstractButton>(box),
		st::exdInstallIconPadding);
	SetupPluginIcon(
		widget,
		controller,
		icon,
		st::exdInstallIcon,
		st::exdInstallBadge);
}

} // namespace

void ShowPluginSettings(
		not_null<Window::SessionController*> controller,
		const QString &id) {
	NotifySite(u"screen_plugin_settings"_q, { { u"plugin"_q, id } });
	PwShowBox(controller, Box([=](not_null<Ui::GenericBox*> box) {
		box->boxClosing() | rpl::on_next([=] {
			NotifySite(
				u"screen_plugin_settings_close"_q,
				{ { u"plugin"_q, id } });
		}, box->lifetime());
		auto title = id;
		for (const auto &entry : Call(u"list"_q).toArray()) {
			const auto info = entry.toObject();
			if (info.value(u"id"_q).toString() == id) {
				title = info.value(u"name"_q).toString();
			}
		}
		box->setTitle(rpl::single(title));
		WideBox::Fix(box, PwOuter(controller), true);
		const auto content = box->verticalLayout();
		const auto list = content->add(
			object_ptr<Ui::VerticalLayout>(content));
		SetupSettings(list, controller, id, [=] {
			list->resizeToWidth(content->width());
		});
		box->addButton(tr::lng_close(), [=] { box->closeBox(); });
	}));
}

void ShowPluginPermissions(
		not_null<Window::SessionController*> controller,
		const QString &id,
		const QString &name) {
	PwShowBox(controller, Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(name));
		WideBox::Fix(box, PwOuter(controller), true);
		const auto content = box->verticalLayout();
		const auto perms = content->add(
			object_ptr<Ui::VerticalLayout>(content));
		const auto refreshPerms = box->lifetime().make_state<Fn<void()>>();
		*refreshPerms = [=] {
			perms->clear();
			FillPermissions(perms, controller, id, [=] {
				(*refreshPerms)();
			});
			perms->resizeToWidth(content->width());
		};
		FillPermissions(perms, controller, id, [=] {
			(*refreshPerms)();
		});
		box->addButton(tr::lng_close(), [=] { box->closeBox(); });
	}));
}

void RunGuard(
	not_null<Window::SessionController*> controller,
	const QString &path,
	const QString &id);

void FillPluginsList(
		not_null<Ui::VerticalLayout*> container,
		not_null<Window::SessionController*> controller) {
	const auto fill = [=] {
		container->clear();
		auto list = Call(u"list"_q).toArray().toVariantList();
		const auto pinned = PinnedPlugins();
		std::stable_sort(list.begin(), list.end(), [&](
				const QVariant &a,
				const QVariant &b) {
			const auto idA = a.toMap().value(u"id"_q).toString();
			const auto idB = b.toMap().value(u"id"_q).toString();
			const auto indexA = pinned.indexOf(idA);
			const auto indexB = pinned.indexOf(idB);
			if (indexA >= 0 && indexB >= 0) {
				return indexA < indexB;
			}
			return (indexA >= 0) && (indexB < 0);
		});
		if (list.isEmpty()) {
			container->add(
				object_ptr<Ui::FlatLabel>(
					container,
					tr::lng_exd_plugins_empty(),
					st::exdAbout),
				st::exdAboutPadding);
		}
		for (const auto &entry : list) {
			const auto info = QJsonObject::fromVariantMap(entry.toMap());
			const auto id = info.value(u"id"_q).toString();
			const auto card = container->add(
				object_ptr<Ui::VerticalLayout>(container),
				st::exdPluginCardMargin);
			card->paintRequest() | rpl::on_next([=] {
				auto p = QPainter(card);
				auto hq = PainterHighQualityEnabler(p);
				p.setPen(Qt::NoPen);
				p.setBrush(st::windowBgOver);
				p.drawRoundedRect(
					card->rect(),
					st::exdPluginCardRadius,
					st::exdPluginCardRadius);
			}, card->lifetime());
			Ui::AddSkip(card, st::exdPluginCardSkip);
			const auto button = card->add(
				object_ptr<Ui::SettingsButton>(
					card,
					rpl::single(info.value(u"name"_q).toString()),
					st::exdPluginNameButton));
			const auto iconSize = st::exdPluginIcon;
			const auto iconLeft = st::settingsButtonNoIcon.padding.left();
			const auto shift = iconSize + st::exdPluginIconSkip;
			auto namePadding = st::settingsButtonNoIcon.padding;
			namePadding.setLeft(namePadding.left() + shift);
			button->setPaddingOverride(namePadding);
			const auto toggled = button->lifetime().make_state<
				rpl::variable<bool>>(info.value(u"enabled"_q).toBool()
					&& !Exd::Bool(u"plugins_safe_mode"_q));
			button->toggleOn(toggled->value());
			button->toggledChanges(
			) | rpl::on_next([=](bool enabled) {
				if (enabled && Exd::Bool(u"plugins_safe_mode"_q)) {
					controller->showToast(
						tr::lng_exd_safe_mode_blocked(tr::now));
					crl::on_main(button, [=] {
						toggled->force_assign(false);
					});
					return;
				}
				Call(u"set_enabled"_q, QJsonObject{
					{ u"id"_q, id },
					{ u"enabled"_q, enabled },
				});
			}, button->lifetime());
			const auto meta = card->add(
				object_ptr<Ui::FlatLabel>(card, st::exdSubtitle),
				st::exdPluginMetaPadding + style::margins(shift, 0, 0, 0));
			meta->setMarkedText(MetaWithLinks(
				info.value(u"version"_q).toString(),
				info.value(u"author"_q).toString()));
			const auto icon = Ui::CreateChild<Ui::AbstractButton>(card);
			SetupPluginIcon(
				icon,
				controller,
				info.value(u"icon"_q).toString(),
				iconSize,
				0);
			rpl::combine(
				button->geometryValue(),
				meta->geometryValue()
			) | rpl::on_next([=](QRect name, QRect line) {
				const auto top = name.y();
				const auto bottom = line.y() + line.height();
				icon->moveToLeft(
					iconLeft,
					top + (bottom - top - iconSize) / 2);
				icon->raise();
			}, icon->lifetime());
			const auto description = info.value(u"description"_q).toString();
			if (!description.isEmpty() && !Bool(u"plugins_compact_view"_q)) {
				const auto about = card->add(
					object_ptr<Ui::FlatLabel>(card, st::boxLabel),
					st::exdPluginDescriptionPadding);
				about->setMarkedText(WithLinks(description));
				SetupPluginLinks(about, controller);
			}
			const auto unsupported = info.value(u"unsupported"_q).toArray();
			const auto desktopMark = info.value(u"desktop"_q).toBool();
			if (desktopMark || !unsupported.isEmpty()) {
				auto items = QStringList();
				for (const auto &value : unsupported) {
					items.push_back(value.toString());
				}
				auto text = TextWithEntities();
				if (desktopMark) {
					text.append(info.value(u"ported_from"_q).toString().isEmpty()
						? tr::lng_exd_plugin_desktop(tr::now)
						: PortedLabel(info));
				} else {
					text.append(Ui::Text::Link(
						tr::lng_exd_plugin_partial(tr::now)));
				}
				const auto marks = card->add(
					object_ptr<Ui::FlatLabel>(
						card,
						rpl::single(text),
						st::exdSubtitle),
					st::exdPluginDescriptionPadding);
				marks->setClickHandlerFilter([=](
						const ClickHandlerPtr &,
						Qt::MouseButton) {
					ShowPartialBox(controller, info, items);
					return false;
				});
			}
			const auto error = info.value(u"error"_q).toString();
			const auto developer = Bool(u"plugins_developer_mode"_q);
			if (info.value(u"installing"_q).toBool()) {
				card->add(
					object_ptr<Ui::FlatLabel>(
						card,
						tr::lng_exd_plugin_installing_deps(),
						st::exdAbout),
					st::exdPluginDescriptionPadding);
			} else if (!error.isEmpty()) {
				const auto label = card->add(
					object_ptr<Ui::FlatLabel>(
						card,
						rpl::single(developer
							? error.trimmed()
							: error.trimmed().split('\n').last()),
						st::exdAbout),
					st::exdPluginDescriptionPadding);
				label->setSelectable(developer);
			}
			const auto path = info.value(u"path"_q).toString();
			const auto name = info.value(u"name"_q).toString();
			const auto actions = card->add(
				object_ptr<Ui::FixedHeightWidget>(
					card,
					st::exdPluginAction.height),
				st::exdPluginActionsPadding);
			auto buttons = std::vector<not_null<Ui::IconButton*>>();
			const auto addAction = [&](
					const style::icon &icon,
					Fn<void()> callback) {
				const auto button = Ui::CreateChild<Ui::IconButton>(
					actions,
					st::exdPluginAction);
				button->setIconOverride(&icon, &icon);
				button->setClickedCallback(std::move(callback));
				buttons.push_back(button);
				return button;
			};
			addAction(st::menuIconSettings, [=] {
				ShowPluginSettings(controller, id);
			});
			const auto isPinned = pinned.contains(id);
			addAction(
				isPinned ? st::menuIconUnpin : st::menuIconPin,
				[=] {
					SetPluginPinned(id, !isPinned);
					notifyListChanged();
				});
			const auto guard = (Exd::PluginGuard::Mode() != 2);
			const auto suggested = Exd::PluginPorter::Suggested(info);
			const auto menu = card->lifetime().make_state<
				base::unique_qptr<Ui::PopupMenu>>();
			const auto more = Ui::CreateChild<Ui::IconButton>(
				actions,
				st::exdPluginAction);
			more->setIconOverride(&st::exdIconMore, &st::exdIconMore);
			more->setClickedCallback([=] {
				*menu = base::make_unique_q<Ui::PopupMenu>(
					more,
					st::popupMenuWithIcons);
				const auto raw = menu->get();
				raw->addAction(tr::lng_exd_plugin_share(tr::now), [=] {
					SharePlugin(controller, id, path);
				}, &st::menuIconShare);
				raw->addAction(tr::lng_exd_plugin_view_code(tr::now), [=] {
					ShowPluginCode(controller, name, path);
				}, &st::exdIconOpenCode);
				raw->addAction(
					tr::lng_exd_plugin_permissions_menu(tr::now),
					[=] { ShowPluginPermissions(controller, id, name); },
					&st::menuIconLock);
				if (guard) {
					raw->addAction(tr::lng_exd_guard_run(tr::now), [=] {
						RunGuard(controller, path, id);
					}, &st::menuIconAntispam);
				}
				if (suggested) {
					raw->addAction(tr::lng_exd_plugin_port(tr::now), [=] {
						Exd::PluginPorter::Start(controller, path);
					}, &st::exdMenuIconAi);
				}
				if (developer) {
					raw->addAction(tr::lng_exd_plugin_reload(tr::now), [=] {
						crl::on_main(controller, [=] {
							Call(u"reload"_q, QJsonObject{ { u"id"_q, id } });
							notifyListChanged();
							controller->showToast(tr::lng_exd_plugin_reloaded(
								tr::now,
								lt_name,
								name));
						});
					}, &st::menuIconRestore);
				}
				raw->popup(QCursor::pos());
			});
			const auto remove = Ui::CreateChild<Ui::IconButton>(
				actions,
				st::exdPluginAction);
			remove->setIconOverride(
				&st::menuIconDeleteAttention,
				&st::menuIconDeleteAttention);
			remove->setClickedCallback([=] {
				PwShowBox(controller, Ui::MakeConfirmBox({
					.text = tr::lng_exd_plugins_delete_sure(),
					.confirmed = [=](Fn<void()> close) {
						Call(u"delete"_q, QJsonObject{ { u"id"_q, id } });
						SetPluginPinned(id, false);
						notifyListChanged();
						close();
					},
					.confirmText = tr::lng_exd_plugins_delete(),
					.confirmStyle = &st::attentionBoxButton,
				}));
			});
			actions->widthValue() | rpl::on_next([=](int width) {
				auto left = 0;
				for (const auto button : buttons) {
					button->moveToLeft(left, 0, width);
					left += button->width();
				}
				remove->moveToRight(0, 0, width);
				more->moveToRight(remove->width(), 0, width);
			}, actions->lifetime());
			Ui::AddSkip(card, st::exdPluginCardSkip);
		}
		container->showChildren();
		for (const auto child : container->findChildren<QWidget*>()) {
			if (!child->testAttribute(Qt::WA_WState_ExplicitShowHide)) {
				child->show();
			}
		}
		container->resizeToWidth(container->width());
	};
	fill();
	listChanges(
	) | rpl::on_next(fill, container->lifetime());
}

namespace {

// Threats

enum class ThreatLevel {
	Danger,
	Attention,
	Other,
};

enum class Chevron {
	None,
	Right,
	Down,
	Up,
};

struct Threat {
	QString key;
	ThreatLevel level = ThreatLevel::Other;
	const style::icon *icon = nullptr;
	const style::icon *chip = nullptr;
	QString chipText;
	QString title;
	QString about;
};

[[nodiscard]] QColor ThreatColor(ThreatLevel level) {
	switch (level) {
	case ThreatLevel::Danger: return st::historyPeer1UserpicBg->c;
	case ThreatLevel::Attention: return st::historyPeer3UserpicBg->c;
	case ThreatLevel::Other: break;
	}
	return st::windowSubTextFg->c;
}

[[nodiscard]] std::vector<Threat> CollectThreats(
		const QJsonObject &capabilities) {
	auto result = std::vector<Threat>();
	const auto add = [&](
			const QString &key,
			ThreatLevel level,
			const style::icon &icon,
			const style::icon &chip,
			QString chipText,
			QString title,
			QString about) {
		if (capabilities.contains(key)) {
			result.push_back({
				.key = key,
				.level = level,
				.icon = &icon,
				.chip = &chip,
				.chipText = std::move(chipText),
				.title = std::move(title),
				.about = std::move(about),
			});
		}
	};
	using Level = ThreatLevel;
	add(
		u"unsupported"_q,
		Level::Other,
		st::exdThreatCode,
		st::exdChipCode,
		tr::lng_exd_threat_chip_android(tr::now),
		tr::lng_exd_threat_unsupported(tr::now),
		tr::lng_exd_threat_unsupported_about(
			tr::now,
			lt_list,
			capabilities.value(u"unsupported"_q).toVariant().toStringList().mid(0, 12).join(u", "_q)));
	add(
		u"native"_q,
		Level::Danger,
		st::exdThreatCode,
		st::exdChipCode,
		tr::lng_exd_threat_chip_code(tr::now),
		tr::lng_exd_threat_native(tr::now),
		tr::lng_exd_threat_native_about(tr::now));
	auto hookNames = QStringList();
	auto hookKey = QString();
	auto hookLevel = Level::Other;
	for (const auto &key : {
			u"hooks.read"_q, u"hooks.write"_q, u"hooks.system"_q,
			u"hooks.profile"_q, u"hooks.player"_q, u"hooks.notify"_q,
			u"hooks.menu"_q, u"hooks.look"_q }) {
		if (capabilities.contains(key)) {
			hookNames.push_back(PermKeyTitle(key).toLower());
			if (hookKey.isEmpty()) {
				hookKey = key;
			}
			if (key == u"hooks.read"_q
				|| key == u"hooks.write"_q
				|| key == u"hooks.system"_q) {
				hookLevel = Level::Attention;
			}
		}
	}
	add(
		hookKey,
		hookLevel,
		st::exdThreatCode,
		st::exdChipCode,
		tr::lng_exd_threat_chip_code(tr::now),
		tr::lng_exd_threat_hooks(tr::now),
		tr::lng_exd_threat_hooks_groups(
			tr::now,
			lt_list,
			hookNames.join(u", "_q)));
	add(
		u"files"_q,
		Level::Attention,
		st::exdThreatFile,
		st::exdChipFile,
		tr::lng_exd_threat_chip_files(tr::now),
		tr::lng_exd_threat_files(tr::now),
		tr::lng_exd_threat_files_about(tr::now));
	add(
		u"network"_q,
		Level::Attention,
		st::exdThreatGlobe,
		st::exdChipGlobe,
		tr::lng_exd_threat_chip_network(tr::now),
		tr::lng_exd_threat_network(tr::now),
		tr::lng_exd_threat_network_about(tr::now));
	add(
		u"messages.send"_q,
		Level::Attention,
		st::exdThreatChat,
		st::exdChipChat,
		tr::lng_exd_threat_chip_messages(tr::now),
		tr::lng_exd_threat_send(tr::now),
		tr::lng_exd_threat_send_about(tr::now));
	add(
		u"messages.read"_q,
		Level::Other,
		st::exdThreatChat,
		st::exdChipChat,
		tr::lng_exd_threat_chip_messages(tr::now),
		tr::lng_exd_threat_read(tr::now),
		tr::lng_exd_threat_read_about(tr::now));
	add(
		u"intents"_q,
		Level::Other,
		st::exdThreatLink,
		st::exdChipLink,
		tr::lng_exd_threat_chip_links(tr::now),
		tr::lng_exd_threat_intents(tr::now),
		tr::lng_exd_threat_intents_about(tr::now));
	add(
		u"settings"_q,
		Level::Other,
		st::exdThreatTune,
		st::exdChipTune,
		tr::lng_exd_threat_chip_settings(tr::now),
		tr::lng_exd_threat_settings(tr::now),
		tr::lng_exd_threat_settings_about(tr::now));
	add(
		u"dex"_q,
		Level::Other,
		st::exdThreatCode,
		st::exdChipCode,
		tr::lng_exd_threat_chip_code(tr::now),
		tr::lng_exd_threat_dex(tr::now),
		tr::lng_exd_threat_dex_about(tr::now));
	return result;
}

void PaintTile(
		QPainter &p,
		QRect rect,
		QColor color,
		const style::icon &icon) {
	auto hq = PainterHighQualityEnabler(p);
	auto bg = color;
	bg.setAlphaF(0.18);
	p.setPen(Qt::NoPen);
	p.setBrush(bg);
	p.drawRoundedRect(
		rect,
		st::exdThreatTileRadius,
		st::exdThreatTileRadius);
	icon.paint(
		p,
		QPoint(
			rect.x() + (rect.width() - icon.width()) / 2,
			rect.y() + (rect.height() - icon.height()) / 2),
		rect.x() * 2 + rect.width(),
		color);
}

void PaintChevron(QPainter &p, QPoint center, Chevron direction) {
	if (direction == Chevron::None) {
		return;
	}
	auto hq = PainterHighQualityEnabler(p);
	auto pen = QPen(st::windowSubTextFg);
	pen.setWidthF(style::ConvertScaleExact(1.8));
	pen.setCapStyle(Qt::RoundCap);
	pen.setJoinStyle(Qt::RoundJoin);
	p.setPen(pen);
	p.setBrush(Qt::NoBrush);
	const auto a = style::ConvertScaleExact(4.);
	const auto b = style::ConvertScaleExact(2.);
	const auto c = QPointF(center);
	auto points = std::array<QPointF, 3>();
	switch (direction) {
	case Chevron::Right:
		points = { c + QPointF(-b, -a), c + QPointF(b, 0), c + QPointF(-b, a) };
		break;
	case Chevron::Down:
		points = { c + QPointF(-a, -b), c + QPointF(0, b), c + QPointF(a, -b) };
		break;
	case Chevron::Up:
		points = { c + QPointF(-a, b), c + QPointF(0, -b), c + QPointF(a, b) };
		break;
	case Chevron::None:
		break;
	}
	p.drawPolyline(points.data(), int(points.size()));
}

void PaintCardBackground(not_null<Ui::RpWidget*> card) {
	card->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(card);
		auto hq = PainterHighQualityEnabler(p);
		if (style::Md3Grouped()) {
			p.fillPath(Md3::RowShape(card->rect(), true, true),
				Ui::Md3PlaqueBg(st::windowBg->c));
			return;
		}
		p.setPen(Qt::NoPen);
		p.setBrush(st::windowBgOver);
		p.drawRoundedRect(
			card->rect(),
			st::exdInstallCardRadius,
			st::exdInstallCardRadius);
	}, card->lifetime());
}

[[nodiscard]] not_null<Ui::VerticalLayout*> AddCardTo(
	not_null<Ui::VerticalLayout*> container);

[[nodiscard]] not_null<Ui::VerticalLayout*> AddCard(
		not_null<Ui::GenericBox*> box) {
	const auto target = dynamic_cast<Ui::VerticalLayout*>(
		qvariant_cast<QObject*>(box->property("exdCardTarget")));
	if (target) {
		return AddCardTo(target);
	}
	auto margins = st::exdInstallCardMargin;
	if (style::Md3Grouped()) {
		margins.setTop(style::ConvertScale(6));
		return Md3::AddGroupedCard(box->verticalLayout(), margins);
	}
	const auto card = box->addRow(object_ptr<Ui::VerticalLayout>(box), margins);
	PaintCardBackground(card);
	return card;
}

[[nodiscard]] not_null<Ui::VerticalLayout*> AddCardTo(
		not_null<Ui::VerticalLayout*> container) {
	if (style::Md3Grouped()) {
		return Md3::AddGroupedCard(container, st::exdInstallColumnCardMargin);
	}
	const auto card = container->add(
		object_ptr<Ui::VerticalLayout>(container),
		st::exdInstallColumnCardMargin,
		style::al_justify);
	PaintCardBackground(card);
	return card;
}

struct Chip {
	const style::icon *icon = nullptr;
	QString text;
	QColor color;
};

[[nodiscard]] int ChipWidth(const Chip &chip) {
	const auto &padding = st::exdThreatChipPadding;
	return padding.left()
		+ (chip.icon ? (chip.icon->width() + st::exdThreatChipSkip) : 0)
		+ st::exdThreatChipFont->width(chip.text)
		+ padding.right();
}

void PaintChip(QPainter &p, QRect rect, const Chip &chip, int outer) {
	const auto &padding = st::exdThreatChipPadding;
	const auto &font = st::exdThreatChipFont;
	auto bg = chip.color;
	bg.setAlphaF(0.18);
	p.setPen(Qt::NoPen);
	p.setBrush(bg);
	p.drawRoundedRect(
		rect,
		st::exdThreatChipRadius,
		st::exdThreatChipRadius);
	auto x = rect.x() + padding.left();
	if (const auto icon = chip.icon) {
		icon->paint(
			p,
			QPoint(x, rect.y() + (rect.height() - icon->height()) / 2),
			outer,
			chip.color);
		x += icon->width() + st::exdThreatChipSkip;
	}
	p.setPen(chip.color);
	p.setFont(font);
	p.drawText(
		x,
		rect.y() + (rect.height() - font->height) / 2 + font->ascent,
		chip.text);
}

class ThreatRow final : public Ui::AbstractButton {
public:
	ThreatRow(
		QWidget *parent,
		QColor color,
		const style::icon &icon,
		const QString &title,
		const QString &about,
		Chevron chevron)
	: AbstractButton(parent)
	, _color(color)
	, _icon(icon)
	, _chevron(chevron)
	, _title(this, title, st::exdThreatRowTitle)
	, _about(this, about, st::exdThreatAbout) {
		_title->setAttribute(Qt::WA_TransparentForMouseEvents);
		_about->setAttribute(Qt::WA_TransparentForMouseEvents);
	}

	void setChevron(Chevron chevron) {
		_chevron = chevron;
		update();
	}

	void setChips(std::vector<Chip> chips) {
		_chips = std::move(chips);
		resizeToWidth(width());
		update();
	}

protected:
	int resizeGetHeight(int newWidth) override {
		const auto &padding = st::exdThreatRowPadding;
		const auto tile = st::exdThreatTile;
		const auto left = padding.left() + tile + st::exdThreatTextSkip;
		auto right = padding.right()
			+ (_chevron == Chevron::None ? 0 : st::exdThreatTile / 2);
		_chipRects.clear();
		_chipsShown = 0;
		if (!_chips.empty()) {
			const auto gap = st::exdThreatChipsGap;
			const auto limit = (newWidth - left - right) / 2;
			auto used = 0;
			for (const auto &chip : _chips) {
				const auto w = ChipWidth(chip);
				if (used + w + (used ? gap : 0) > limit) {
					break;
				}
				used += w + (used ? gap : 0);
				++_chipsShown;
			}
			if (used > 0) {
				right += used + st::exdThreatTextSkip;
			}
			auto x = newWidth - right + st::exdThreatTextSkip;
			for (auto i = 0; i != _chipsShown; ++i) {
				const auto w = ChipWidth(_chips[i]);
				_chipRects.push_back(QRect(x, 0, w, st::exdThreatChipHeight));
				x += w + gap;
			}
		}
		const auto available = std::max(newWidth - left - right, 1);
		_title->resizeToWidth(available);
		_about->resizeToWidth(available);
		const auto text = _title->height() + _about->height();
		const auto inner = std::max(tile, text);
		const auto top = padding.top() + (inner - text) / 2;
		_title->moveToLeft(left, top, newWidth);
		_about->moveToLeft(left, top + _title->height(), newWidth);
		_tileTop = padding.top() + (inner - tile) / 2;
		const auto full = padding.top() + inner + padding.bottom();
		for (auto &rect : _chipRects) {
			rect.moveTop((full - rect.height()) / 2);
		}
		return full;
	}

	void paintEvent(QPaintEvent *e) override {
		auto p = QPainter(this);
		if (isOver() || isDown()) {
			auto hq = PainterHighQualityEnabler(p);
			if (style::Md3Grouped()) {
				const auto parent = parentWidget();
				const auto first = (y() == 0)
					&& !parent->property("exdJoined").toBool();
				const auto last = (y() + height() == parent->height())
					&& !parent->property("exdNextRow").toBool();
				p.fillPath(Md3::RowShape(rect(), first, last), st::windowBgRipple);
			} else {
				p.setPen(Qt::NoPen);
				p.setBrush(st::windowBgRipple);
				p.drawRoundedRect(
					rect(),
					st::exdInstallCardRadius,
					st::exdInstallCardRadius);
			}
		}
		const auto &padding = st::exdThreatRowPadding;
		const auto tile = st::exdThreatTile;
		PaintTile(
			p,
			QRect(padding.left(), _tileTop, tile, tile),
			_color,
			_icon);
		if (!_chipRects.empty()) {
			auto hq = PainterHighQualityEnabler(p);
			for (auto i = 0; i != int(_chipRects.size()); ++i) {
				PaintChip(p, _chipRects[i], _chips[i], width());
			}
		}
		PaintChevron(
			p,
			QPoint(
				width() - padding.right() - st::exdThreatTile / 4,
				height() / 2),
			_chevron);
	}

	void onStateChanged(State was, StateChangeSource source) override {
		update();
	}

private:
	const QColor _color;
	const style::icon &_icon;
	Chevron _chevron = Chevron::None;
	object_ptr<Ui::FlatLabel> _title;
	object_ptr<Ui::FlatLabel> _about;
	std::vector<Chip> _chips;
	std::vector<QRect> _chipRects;
	int _chipsShown = 0;
	int _tileTop = 0;

};

class ChipsRow final : public Ui::RpWidget {
public:
	ChipsRow(QWidget *parent, std::vector<Chip> chips)
	: RpWidget(parent)
	, _chips(std::move(chips)) {
		setAttribute(Qt::WA_TransparentForMouseEvents);
	}

protected:
	int resizeGetHeight(int newWidth) override {
		_rects.clear();
		const auto &padding = st::exdThreatChipsPadding;
		const auto gap = st::exdThreatChipsGap;
		const auto height = st::exdThreatChipHeight;
		const auto available = newWidth - padding.left() - padding.right();
		auto x = 0;
		auto y = 0;
		for (const auto &chip : _chips) {
			const auto width = chipWidth(chip);
			if (x > 0 && x + width > available) {
				x = 0;
				y += height + gap;
			}
			_rects.push_back(QRect(padding.left() + x, y, width, height));
			x += width + gap;
		}
		return _chips.empty()
			? 0
			: (y + height + padding.bottom());
	}

	void paintEvent(QPaintEvent *e) override {
		auto p = QPainter(this);
		auto hq = PainterHighQualityEnabler(p);
		for (auto i = 0; i != int(_chips.size()); ++i) {
			PaintChip(p, _rects[i], _chips[i], width());
		}
	}

private:
	[[nodiscard]] int chipWidth(const Chip &chip) const {
		return ChipWidth(chip);
	}

	std::vector<Chip> _chips;
	std::vector<QRect> _rects;

};

[[nodiscard]] const style::FlatLabel &CodeLabelStyle() {
	static const auto result = [] {
		auto copy = st::exdThreatAbout;
		copy.textFg = st::windowFg;
		copy.style.font = st::exdThreatAbout.style.font->monospace();
		return copy;
	}();
	return result;
}

[[nodiscard]] const style::FlatLabel &CodeNumberStyle() {
	static const auto result = [] {
		auto copy = st::exdThreatAbout;
		copy.style.font = st::exdThreatAbout.style.font->monospace();
		return copy;
	}();
	return result;
}

class CodeLines final : public Ui::RpWidget {
public:
	CodeLines(QWidget *parent, const QJsonObject &data)
	: RpWidget(parent) {
		for (const auto &value : data.value(u"lines"_q).toArray()) {
			const auto line = value.toArray();
			auto number = object_ptr<Ui::FlatLabel>(
				this,
				QString::number(line.at(0).toInt()),
				CodeNumberStyle());
			auto text = object_ptr<Ui::FlatLabel>(
				this,
				line.at(1).toString(),
				CodeLabelStyle());
			text->setSelectable(true);
			_lines.push_back({ std::move(number), std::move(text) });
		}
		const auto shown = int(_lines.size());
		const auto total = data.value(u"total"_q).toInt();
		if (total > shown) {
			_more.create(
				this,
				tr::lng_exd_threats_more(
					tr::now,
					lt_amount,
					QString::number(total - shown)),
				CodeNumberStyle());
		}
	}

protected:
	int resizeGetHeight(int newWidth) override {
		const auto &margin = st::exdThreatCodeMargin;
		const auto &padding = st::exdThreatCodePadding;
		const auto left = margin.left() + padding.left();
		const auto number = st::exdThreatCodeNumber;
		const auto available = std::max(
			newWidth
				- margin.left()
				- margin.right()
				- padding.left()
				- padding.right()
				- number,
			1);
		auto top = padding.top();
		for (auto &[label, text] : _lines) {
			label->resizeToWidth(number);
			label->moveToLeft(left, top, newWidth);
			text->resizeToWidth(available);
			text->moveToLeft(left + number, top, newWidth);
			top += text->height() + st::exdThreatCodeLineSkip;
		}
		if (_more) {
			_more->resizeToWidth(available + number);
			_more->moveToLeft(left, top, newWidth);
			top += _more->height() + st::exdThreatCodeLineSkip;
		}
		top += padding.bottom() - st::exdThreatCodeLineSkip;
		_block = QRect(
			margin.left(),
			0,
			newWidth - margin.left() - margin.right(),
			top);
		return top + margin.bottom();
	}

	void paintEvent(QPaintEvent *e) override {
		auto p = QPainter(this);
		auto hq = PainterHighQualityEnabler(p);
		p.setPen(Qt::NoPen);
		p.setBrush(st::windowBgRipple);
		p.drawRoundedRect(
			_block,
			st::exdThreatChipRadius,
			st::exdThreatChipRadius);
	}

private:
	struct Line {
		object_ptr<Ui::FlatLabel> number;
		object_ptr<Ui::FlatLabel> text;
	};
	std::vector<Line> _lines;
	object_ptr<Ui::FlatLabel> _more = { nullptr };
	QRect _block;

};

class ClampedText final : public Ui::RpWidget {
public:
	ClampedText(QWidget *parent, const style::FlatLabel &st)
	: RpWidget(parent)
	, _label(this, st)
	, _limit(st::exdDescriptionLines
		* (st.style.lineHeight
			? st.style.lineHeight
			: st.style.font->height)) {
	}

	[[nodiscard]] not_null<Ui::FlatLabel*> label() const {
		return _label.data();
	}
	[[nodiscard]] rpl::producer<bool> clampedValue() const {
		return _clamped.value();
	}
	void expand() {
		_expanded = true;
		resizeToWidth(width());
	}

protected:
	int resizeGetHeight(int newWidth) override {
		_label->resizeToWidth(newWidth);
		_label->moveToLeft(0, 0, newWidth);
		const auto full = _label->height();
		_clamped = !_expanded && (full > _limit + _limit / 5);
		return _clamped.current() ? _limit : full;
	}

private:
	object_ptr<Ui::FlatLabel> _label;
	const int _limit = 0;
	bool _expanded = false;
	rpl::variable<bool> _clamped = false;

};

void ShowThreatsBox(
		not_null<Window::SessionController*> controller,
		const QString &path,
		std::vector<Threat> threats) {
	const auto locations = Call(u"capability_lines"_q, QJsonObject{
		{ u"path"_q, path },
	}).toObject();
	PwShowBox(controller, Box([=](not_null<Ui::GenericBox*> box) {
		box->setStyle(st::exdInstallBox);
		Exd::Widgets::Protect(box);
		WideBox::Fix(box, PwOuter(controller), false);
		box->setNoContentMargin(true);
		const auto sections = std::array{
			std::pair{ ThreatLevel::Danger, tr::lng_exd_threats_section_danger(tr::now) },
			std::pair{ ThreatLevel::Attention, tr::lng_exd_threats_section_attention(tr::now) },
			std::pair{ ThreatLevel::Other, tr::lng_exd_threats_section_other(tr::now) },
		};
		for (const auto &[level, title] : sections) {
			auto list = std::vector<Threat>();
			for (const auto &threat : threats) {
				if (threat.level == level) {
					list.push_back(threat);
				}
			}
			if (list.empty()) {
				continue;
			}
			box->addRow(
				object_ptr<Ui::FlatLabel>(
					box,
					title,
					st::exdThreatSectionTitle),
				st::exdThreatSectionPadding);
			const auto margins = style::margins(
				st::exdInstallCardMargin.left(), 0,
				st::exdInstallCardMargin.right(), 0);
			auto shared = (Ui::VerticalLayout*)nullptr;
			if (!style::Md3Grouped()) {
				shared = box->addRow(object_ptr<Ui::VerticalLayout>(box), margins);
				PaintCardBackground(shared);
			}
			for (const auto &threat : list) {
				const auto card = shared ? shared
					: Md3::AddGroupedCard(box->verticalLayout(), margins).get();
				const auto data = locations.value(threat.key).toObject();
				const auto expandable = !data.value(u"lines"_q)
					.toArray()
					.isEmpty();
				const auto row = card->add(object_ptr<ThreatRow>(
					card,
					ThreatColor(threat.level),
					*threat.icon,
					threat.title,
					threat.about,
					expandable ? Chevron::Down : Chevron::None));
				if (!expandable) {
					row->setAttribute(Qt::WA_TransparentForMouseEvents);
					continue;
				}
				const auto lines = card->add(
					object_ptr<Ui::SlideWrap<CodeLines>>(
						card,
						object_ptr<CodeLines>(card, data)));
				lines->hide(anim::type::instant);
				const auto opened = (threat.level == ThreatLevel::Danger);
				if (opened) {
					lines->show(anim::type::instant);
					row->setChevron(Chevron::Up);
				}
				row->setClickedCallback([=] {
					const auto shown = !lines->toggled();
					lines->toggle(shown, anim::type::normal);
					row->setChevron(shown ? Chevron::Up : Chevron::Down);
				});
			}
		}
		Ui::AddSkip(box->verticalLayout(), st::exdInstallCancelMargin.bottom());
		const auto foot = box->setPinnedToBottomContent(
			object_ptr<Ui::VerticalLayout>(box));
		WideBox::AddButton(foot, tr::lng_close(), false)->setClickedCallback([=] {
			box->closeBox();
		});
		WideBox::FinishFoot(foot);
	}), Ui::LayerOption::KeepOther);
}

void AddThreatsSummary(
		not_null<Ui::GenericBox*> box,
		not_null<Window::SessionController*> controller,
		const QString &path,
		std::vector<Threat> threats,
		Ui::VerticalLayout *container = nullptr) {
	auto danger = 0;
	auto attention = 0;
	for (const auto &threat : threats) {
		if (threat.level == ThreatLevel::Danger) {
			++danger;
		} else if (threat.level == ThreatLevel::Attention) {
			++attention;
		}
	}
	const auto color = danger
		? st::attentionButtonFg->c
		: attention
		? st::historyPeer3UserpicBg->c
		: st::historyPeer2UserpicBg->c;
	const auto title = danger
		? tr::lng_exd_threats_found(tr::now)
		: attention
		? tr::lng_exd_threats_attention(tr::now)
		: tr::lng_exd_threats_none(tr::now);
	const auto about = danger
		? tr::lng_exd_threats_dangerous_amount(
			tr::now,
			lt_amount,
			QString::number(danger))
		: attention
		? tr::lng_exd_threats_attention_amount(
			tr::now,
			lt_amount,
			QString::number(attention))
		: threats.empty()
		? tr::lng_exd_threats_nothing(tr::now)
		: tr::lng_exd_threats_other_amount(
			tr::now,
			lt_amount,
			QString::number(threats.size()));
	const auto card = container ? AddCardTo(container) : AddCard(box);
	const auto row = card->add(object_ptr<ThreatRow>(
		card,
		color,
		(danger || attention) ? st::exdThreatAlert : st::exdThreatOk,
		title,
		about,
		threats.empty() ? Chevron::None : Chevron::Right));
	if (threats.empty()) {
		row->setAttribute(Qt::WA_TransparentForMouseEvents);
		return;
	}
	auto chips = std::vector<Chip>();
	for (const auto &threat : threats) {
		const auto i = ranges::find(chips, threat.chipText, &Chip::text);
		if (i == end(chips)) {
			chips.push_back({
				.icon = threat.chip,
				.text = threat.chipText,
				.color = ThreatColor(threat.level),
			});
		}
	}
	auto total = 0;
	for (const auto &chip : chips) {
		total += ChipWidth(chip) + st::exdThreatChipsGap;
	}
	if (total <= st::exdInstallInlineChipsMax) {
		row->setChips(std::move(chips));
	} else {
		card->add(object_ptr<ChipsRow>(card, std::move(chips)));
	}
	const auto weak = base::make_weak(controller);
	row->setClickedCallback([=] {
		if (const auto strong = weak.get()) {
			ShowThreatsBox(strong, path, threats);
		}
	});
}

struct ConsentState {
	QStringList shown;
	base::flat_set<QString> granted;
};

[[nodiscard]] std::shared_ptr<ConsentState> AddConsentCard(
		not_null<Ui::VerticalLayout*> container,
		const QJsonObject &meta) {
	static const auto keys = std::array{
		u"messages.read"_q,
		u"messages.send"_q,
		u"network"_q,
		u"files"_q,
		u"intents"_q,
		u"settings"_q,
		u"hooks.look"_q,
		u"hooks.menu"_q,
		u"hooks.read"_q,
		u"hooks.write"_q,
		u"hooks.profile"_q,
		u"hooks.player"_q,
		u"hooks.notify"_q,
		u"hooks.system"_q,
		u"native"_q,
	};
	auto state = std::make_shared<ConsentState>();
	const auto capabilities = meta.value(u"capabilities"_q).toObject();
	auto declared = base::flat_set<QString>();
	for (const auto &value : meta.value(u"permissions"_q).toArray()) {
		declared.emplace(value.toString());
	}
	auto allowed = base::flat_set<QString>();
	auto fresh = true;
	const auto id = meta.value(u"id"_q).toString();
	if (!id.isEmpty()) {
		const auto info = SandboxQuery(u"perm_info"_q, id).toObject();
		for (const auto &value : info.value(u"perms"_q).toArray()) {
			const auto item = value.toObject();
			if (!item.value(u"rule"_q).toString().isEmpty()) {
				fresh = false;
			}
			if (item.value(u"rule"_q).toString() == u"allow"_q) {
				allowed.emplace(item.value(u"key"_q).toString());
			}
		}
	}
	for (const auto &key : keys) {
		if (declared.contains(key)
			|| capabilities.contains(key)
			|| allowed.contains(key)) {
			state->shown.push_back(key);
		}
	}
	if (state->shown.isEmpty()) {
		return state;
	}
	const auto card = AddCardTo(container);
	const auto padding = st::exdInstallCardPadding;
	card->add(
		object_ptr<Ui::FlatLabel>(
			card,
			tr::lng_exd_install_perms_title(),
			st::exdThreatTitle),
		QMargins(padding.left(), padding.left(), padding.left(), 4));
	for (const auto &key : state->shown) {
		const auto locked = (key == u"native"_q) && !allowed.contains(key);
		const auto hook = key.startsWith(u"hooks."_q);
		const auto on = allowed.contains(key)
			|| (declared.contains(key) && !locked)
			|| (hook && (declared.contains(u"hooks"_q)
				|| allowed.contains(u"hooks"_q)))
			|| (fresh && (key == u"hooks.look"_q || key == u"hooks.menu"_q));
		if (on) {
			state->granted.emplace(key);
		}
		static const auto groupedButton = [] {
			auto result = st::settingsButtonNoIcon;
			result.textBg = st::transparent;
			result.textBgOver = st::transparent;
			return result;
		}();
		const auto grouped = style::Md3Grouped();
		const auto group = card->add(object_ptr<Ui::VerticalLayout>(card));
		const auto button = group->add(object_ptr<Ui::SettingsButton>(
			group,
			rpl::single(PermKeyTitle(key)),
			grouped ? groupedButton : st::settingsButtonNoIcon));
		button->toggleOn(rpl::single(on));
		if (locked) {
			button->setDisabled(true);
		}
		button->toggledValue() | rpl::on_next([=](bool value) {
			if (value) {
				state->granted.emplace(key);
			} else {
				state->granted.remove(key);
			}
		}, button->lifetime());
		auto evidence = QStringList();
		for (const auto &item : capabilities.value(key).toArray()) {
			if (evidence.size() < 3) {
				evidence.push_back(item.toString());
			}
		}
		const auto about = locked
			? tr::lng_exd_install_perms_native_locked(tr::now)
			: !evidence.isEmpty()
			? tr::lng_exd_install_perms_found(
				tr::now,
				lt_list,
				evidence.join(u", "_q))
			: tr::lng_exd_install_perms_declared(tr::now);
		const auto label = group->add(
			object_ptr<Ui::FlatLabel>(
				group,
				rpl::single(about),
				st::exdAbout),
			QMargins(
				st::settingsButtonNoIcon.padding.left(),
				0,
				padding.left() + (grouped ? st::settingsButtonNoIcon.padding.left() : 0),
				grouped ? 12 : 6));
		label->setSelectable(true);
		if (grouped) {
			Ui::SetupGroupedRowBackground(group);
		}
	}
	card->add(
		object_ptr<Ui::FlatLabel>(
			card,
			tr::lng_exd_install_perms_about(),
			st::exdAbout),
		QMargins(padding.left(), 4, padding.left(), padding.left()));
	return state;
}

void AddDescription(
		not_null<Ui::GenericBox*> box,
		not_null<Window::SessionController*> controller,
		const TextWithEntities &text,
		const Ui::Text::MarkedContext &context,
		Ui::VerticalLayout *container = nullptr) {
	const auto card = container ? AddCardTo(container) : AddCard(box);
	const auto clamped = card->add(
		object_ptr<ClampedText>(card, st::exdInstallDescription),
		st::exdInstallCardPadding);
	clamped->label()->setMarkedText(text, context);
	SetupLinks(clamped->label(), box, controller);
	const auto more = card->add(
		object_ptr<Ui::SlideWrap<Ui::LinkButton>>(
			card,
			object_ptr<Ui::LinkButton>(
				card,
				tr::lng_exd_description_more(tr::now))),
		st::exdDescriptionMore);
	more->toggleOn(clamped->clampedValue(), anim::type::instant);
	more->entity()->setClickedCallback([=] {
		clamped->expand();
	});
}

Fn<void(Fn<void()>)> AddTopActions(
		not_null<Ui::GenericBox*> box,
		not_null<Window::SessionController*> controller,
		const QString &path,
		const QString &description,
		Ui::VerticalLayout *container = nullptr) {
	const auto size = st::exdTopActionSize;
	const auto count = description.isEmpty() ? 1 : 2;
	const auto row = container
		? container->add(
			object_ptr<Ui::RpWidget>(container),
			st::exdInstallActionsMargin)
		: nullptr;
	if (row) {
		row->resize(row->width(), size);
	}
	const auto actions = row
		? Ui::CreateChild<Ui::RpWidget>(row)
		: Ui::CreateChild<Ui::RpWidget>(box.get());
	actions->resize(size * count, size);
	actions->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(actions);
		auto hq = PainterHighQualityEnabler(p);
		p.setPen(Qt::NoPen);
		p.setBrush(st::windowBgOver);
		p.drawRoundedRect(actions->rect(), size / 2., size / 2.);
	}, actions->lifetime());
	const auto addButton = [=](int index, const style::icon &icon, Fn<void()> callback) {
		const auto button = Ui::CreateChild<Ui::AbstractButton>(actions);
		button->setGeometry(index * size, 0, size, size);
		button->paintRequest() | rpl::on_next([=, &icon] {
			auto p = QPainter(button);
			icon.paintInCenter(p, button->rect());
		}, button->lifetime());
		button->setClickedCallback(std::move(callback));
		button->show();
	};
	auto index = 0;
	if (!description.isEmpty()) {
		addButton(index++, st::exdTopActionTranslate, [=] {
			PwShowBox(controller, 
				Box(
					Ui::TranslateBox,
					controller->session().user(),
					MsgId(),
					TextWithEntities{ description },
					false),
				Ui::LayerOption::KeepOther);
		});
	}
	addButton(index, st::exdTopActionCode, [=] {
		ShowSourceBox(controller, path);
	});
	if (row) {
		row->widthValue() | rpl::on_next([=](int width) {
			actions->moveToLeft((width - actions->width()) / 2, 0, width);
		}, actions->lifetime());
	} else {
		box->widthValue() | rpl::on_next([=](int width) {
			const auto &margin = st::exdTopActionsMargin;
			actions->moveToLeft(
				width - margin.right() - actions->width(),
				margin.top(),
				width);
			actions->raise();
		}, actions->lifetime());
	}
	crl::on_main(actions, [=] { actions->raise(); });
	const auto reported = actions->lifetime().make_state<bool>(false);
	const auto weak = base::make_weak(actions);
	return [=](Fn<void()> report) {
		if (!weak || *reported) {
			return;
		}
		*reported = true;
		actions->resize(size * (count + 1), size);
		addButton(count, st::exdTopActionReport, std::move(report));
		if (row) {
			const auto width = row->width();
			actions->moveToLeft((width - actions->width()) / 2, 0, width);
		} else {
			const auto width = box->width();
			const auto &margin = st::exdTopActionsMargin;
			actions->moveToLeft(
				width - margin.right() - actions->width(),
				margin.top(),
				width);
		}
		actions->update();
		actions->raise();
	};
}

} // namespace

void AddCompatPillTo(
		not_null<Ui::VerticalLayout*> container,
		const QJsonObject &compat) {
	const auto level = compat.value(u"level"_q).toString();
	const auto percent = compat.value(u"percent"_q).toInt();
	const auto text = (level == u"full"_q)
		? tr::lng_exd_compat_full(tr::now)
		: (level == u"partial"_q)
		? tr::lng_exd_compat_partial(tr::now, lt_percent, QString::number(percent))
		: tr::lng_exd_compat_none(tr::now, lt_percent, QString::number(percent));
	const auto good = QColor(0x5f, 0xbf, 0x7f);
	const auto warn = QColor(0xe0, 0xa8, 0x4a);
	const auto &font = st::exdInstallPillFont;
	const auto &icon = st::exdInstallPuzzle;
	const auto padding = st::exdInstallPillPadding;
	const auto width = padding.left()
		+ icon.width()
		+ st::exdInstallPillSkip
		+ font->width(text)
		+ padding.right();
	const auto widget = container->add(
		object_ptr<Ui::RpWidget>(container),
		st::exdInstallPillMargin);
	widget->resize(width, st::exdInstallPillHeight);
	widget->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(widget);
		auto hq = PainterHighQualityEnabler(p);
		const auto color = (level == u"full"_q)
			? good
			: (level == u"partial"_q)
			? warn
			: st::attentionButtonFg->c;
		auto bg = color;
		bg.setAlphaF(0.16);
		const auto chrome = padding.left()
			+ icon.width()
			+ st::exdInstallPillSkip
			+ padding.right();
		const auto available = widget->width();
		const auto shortText = (level == u"full"_q)
			? tr::lng_exd_compat_full_short(tr::now)
			: tr::lng_exd_compat_short(
				tr::now,
				lt_percent,
				QString::number(percent));
		const auto shown = (width <= available)
			? text
			: (chrome + font->width(shortText) <= available)
			? shortText
			: font->elided(shortText, std::max(available - chrome, 0));
		const auto pill = std::min(chrome + font->width(shown), available);
		const auto left = (available - pill) / 2;
		const auto rect = QRect(left, 0, pill, widget->height());
		p.setPen(Qt::NoPen);
		p.setBrush(bg);
		p.drawRoundedRect(rect, rect.height() / 2., rect.height() / 2.);
		const auto iconLeft = left + padding.left();
		icon.paint(
			p,
			QPoint(iconLeft, (rect.height() - icon.height()) / 2),
			widget->width(),
			color);
		p.setPen(color);
		p.setFont(font);
		p.drawText(
			iconLeft + icon.width() + st::exdInstallPillSkip,
			(rect.height() - font->height) / 2 + font->ascent,
			shown);
	}, widget->lifetime());
}

void AddDesktopPillTo(
		not_null<Ui::VerticalLayout*> container,
		QString ported) {
	const auto text = tr::lng_exd_plugin_desktop(tr::now);
	const auto &font = st::exdInstallPillFont;
	const auto &icon = st::exdInstallPuzzle;
	const auto padding = st::exdInstallPillPadding;
	const auto width = padding.left()
		+ icon.width()
		+ st::exdInstallPillSkip
		+ font->width(text)
		+ padding.right();
	const auto widget = container->add(
		object_ptr<Ui::RpWidget>(container),
		st::exdInstallPillMargin);
	widget->resize(width, st::exdInstallPillHeight);
	widget->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(widget);
		auto hq = PainterHighQualityEnabler(p);
		const auto color = st::boxTextFgGood->c;
		auto bg = color;
		bg.setAlphaF(0.16);
		const auto chrome = padding.left()
			+ icon.width()
			+ st::exdInstallPillSkip
			+ padding.right();
		const auto available = widget->width();
		const auto shortText = tr::lng_exd_plugin_desktop_short(tr::now);
		const auto shown = (width <= available)
			? text
			: (chrome + font->width(shortText) <= available)
			? shortText
			: font->elided(shortText, std::max(available - chrome, 0));
		const auto pill = std::min(chrome + font->width(shown), available);
		const auto left = (available - pill) / 2;
		const auto rect = QRect(left, 0, pill, widget->height());
		p.setPen(Qt::NoPen);
		p.setBrush(bg);
		p.drawRoundedRect(rect, rect.height() / 2., rect.height() / 2.);
		const auto iconLeft = left + padding.left();
		icon.paint(
			p,
			QPoint(iconLeft, (rect.height() - icon.height()) / 2),
			widget->width(),
			color);
		p.setPen(color);
		p.setFont(font);
		p.drawText(
			iconLeft + icon.width() + st::exdInstallPillSkip,
			(rect.height() - font->height) / 2 + font->ascent,
			shown);
	}, widget->lifetime());
	if (!ported.isEmpty()) {
		container->add(
			object_ptr<Ui::FlatLabel>(
				container,
				rpl::single(ported),
				st::exdInstallVersion),
			st::exdInstallVersionPadding,
			style::al_top);
	}
}

void AddDesktopPill(not_null<Ui::GenericBox*> box, QString ported) {
	const auto text = tr::lng_exd_plugin_desktop(tr::now);
	const auto &font = st::exdInstallPillFont;
	const auto &icon = st::exdInstallPuzzle;
	const auto padding = st::exdInstallPillPadding;
	const auto width = padding.left()
		+ icon.width()
		+ st::exdInstallPillSkip
		+ font->width(text)
		+ padding.right();
	const auto widget = box->addRow(
		object_ptr<Ui::RpWidget>(box),
		st::exdInstallPillMargin);
	widget->resize(width, st::exdInstallPillHeight);
	widget->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(widget);
		auto hq = PainterHighQualityEnabler(p);
		const auto color = st::boxTextFgGood->c;
		auto bg = color;
		bg.setAlphaF(0.16);
		const auto chrome = padding.left()
			+ icon.width()
			+ st::exdInstallPillSkip
			+ padding.right();
		const auto available = widget->width();
		const auto shortText = tr::lng_exd_plugin_desktop_short(tr::now);
		const auto shown = (width <= available)
			? text
			: (chrome + font->width(shortText) <= available)
			? shortText
			: font->elided(shortText, std::max(available - chrome, 0));
		const auto pill = std::min(chrome + font->width(shown), available);
		const auto left = (available - pill) / 2;
		const auto rect = QRect(left, 0, pill, widget->height());
		p.setPen(Qt::NoPen);
		p.setBrush(bg);
		p.drawRoundedRect(rect, rect.height() / 2., rect.height() / 2.);
		const auto iconLeft = left + padding.left();
		icon.paint(
			p,
			QPoint(iconLeft, (rect.height() - icon.height()) / 2),
			widget->width(),
			color);
		p.setPen(color);
		p.setFont(font);
		p.drawText(
			iconLeft + icon.width() + st::exdInstallPillSkip,
			(rect.height() - font->height) / 2 + font->ascent,
			shown);
	}, widget->lifetime());
	if (!ported.isEmpty()) {
		box->addRow(
			object_ptr<Ui::FlatLabel>(
				box,
				rpl::single(ported),
				st::exdInstallVersion),
			st::exdInstallVersionPadding,
			style::al_top);
	}
}

void AddSourcePill(
		not_null<Ui::GenericBox*> box,
		not_null<Window::SessionController*> controller,
		bool trusted,
		Ui::VerticalLayout *container = nullptr) {
	const auto text = trusted
		? tr::lng_exd_plugins_trusted_source(tr::now)
		: tr::lng_exd_plugins_unknown_source(tr::now);
	const auto &font = st::exdInstallPillFont;
	const auto &icon = trusted
		? st::exdInstallPuzzle
		: st::exdInstallShield;
	const auto padding = st::exdInstallPillPadding;
	const auto width = padding.left()
		+ icon.width()
		+ st::exdInstallPillSkip
		+ font->width(text)
		+ padding.right();
	const auto widget = container
		? container->add(
			object_ptr<Ui::AbstractButton>(container),
			st::exdInstallPillMargin)
		: box->addRow(
			object_ptr<Ui::AbstractButton>(box),
			st::exdInstallPillMargin);
	widget->resize(width, st::exdInstallPillHeight);
	widget->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(widget);
		auto hq = PainterHighQualityEnabler(p);
		const auto color = trusted
			? st::windowActiveTextFg->c
			: st::attentionButtonFg->c;
		auto bg = color;
		bg.setAlphaF(0.16);
		const auto left = (widget->width() - width) / 2;
		const auto rect = QRect(left, 0, width, widget->height());
		p.setPen(Qt::NoPen);
		p.setBrush(bg);
		p.drawRoundedRect(rect, rect.height() / 2., rect.height() / 2.);
		const auto iconLeft = left + padding.left();
		icon.paint(
			p,
			QPoint(iconLeft, (rect.height() - icon.height()) / 2),
			widget->width(),
			color);
		p.setPen(color);
		p.setFont(font);
		p.drawText(
			iconLeft + icon.width() + st::exdInstallPillSkip,
			(rect.height() - font->height) / 2 + font->ascent,
			text);
	}, widget->lifetime());
	widget->setClickedCallback([=] {
		controller->showToast(trusted
			? tr::lng_exd_plugins_trusted_info(tr::now)
			: tr::lng_exd_plugins_unknown_info(tr::now));
	});
}

void SendGuardReport(
		not_null<Window::SessionController*> controller,
		const QString &path,
		const Exd::PluginGuard::Report &report) {
	const auto meta = Call(u"metadata"_q, QJsonObject{
		{ u"path"_q, path },
	}).toObject();
	auto text = QStringList{
		tr::lng_exd_guard_report_header(tr::now),
		tr::lng_exd_guard_report_name(tr::now)
			+ u": "_q + meta.value(u"name"_q).toString(),
		tr::lng_exd_guard_report_version(tr::now)
			+ u": "_q + meta.value(u"version"_q).toString(),
		tr::lng_exd_guard_report_author(tr::now)
			+ u": "_q + meta.value(u"author"_q).toString(),
		u"SHA-256: "_q + report.sha256,
		tr::lng_exd_guard_report_score(tr::now)
			+ u": "_q + QString::number(report.score) + u"/100"_q,
		QString(),
		Exd::PluginGuard::Summary(report),
	};
	const auto message = text.join('\n');
	const auto session = &controller->session();
	const auto weak = base::make_weak(controller);
	const auto send = [=](not_null<PeerData*> peer) {
		const auto strong = weak.get();
		if (!strong) {
			return;
		}
		const auto history = session->data().history(peer);
		auto list = Storage::PrepareMediaList(
			QStringList{ path },
			st::sendMediaPreviewSize,
			session->premium());
		if (list.error == Ui::PreparedList::Error::None
			&& !list.files.empty()) {
			session->api().sendFiles(
				std::move(list),
				SendMediaType::File,
				nullptr,
				Api::SendAction(history));
		}
		auto action = Api::SendAction(history);
		auto toSend = Api::MessageToSend(action);
		toSend.textWithTags = TextWithTags{ message };
		session->api().sendMessage(std::move(toSend));
		strong->showToast(tr::lng_exd_guard_report_sent(tr::now));
	};
	session->api().request(MTPcontacts_ResolveUsername(
		MTP_flags(0),
		MTP_string(u"exDesktopPlugins"_q),
		MTP_string()
	)).done([=](const MTPcontacts_ResolvedPeer &result) {
		const auto &data = result.data();
		session->data().processUsers(data.vusers());
		session->data().processChats(data.vchats());
		const auto peer = session->data().peerLoaded(peerFromMTP(data.vpeer()));
		const auto channel = peer ? peer->asChannel() : nullptr;
		const auto monoforum = channel ? channel->monoforumLink() : nullptr;
		if (monoforum && monoforum->amMonoforumAdmin()) {
			if (const auto strong = weak.get()) {
				QGuiApplication::clipboard()->setText(message);
				strong->showToast(tr::lng_exd_guard_report_admin(tr::now));
			}
		} else if (monoforum && monoforum->isLoaded()) {
			send(monoforum);
		} else if (const auto strong = weak.get()) {
			QGuiApplication::clipboard()->setText(message);
			strong->showToast(tr::lng_exd_guard_report_copied(tr::now));
			if (channel) {
				strong->showPeerHistory(channel);
			}
		}
	}).fail([=] {
		if (const auto strong = weak.get()) {
			strong->showToast(tr::lng_exd_guard_report_failed(tr::now));
		}
	}).send();
}

[[nodiscard]] QColor GuardLevelColor(const QString &level) {
	if (level == u"high"_q) {
		return ThreatColor(ThreatLevel::Danger);
	} else if (level == u"medium"_q) {
		return ThreatColor(ThreatLevel::Attention);
	} else if (level == u"low"_q) {
		return st::historyPeer6UserpicBg->c;
	}
	return st::historyPeer2UserpicBg->c;
}

[[nodiscard]] QString FindingLevelTitle(const QString &level) {
	if (level == u"CRITICAL"_q) {
		return tr::lng_exd_guard_finding_critical(tr::now);
	} else if (level == u"HIGH"_q) {
		return tr::lng_exd_guard_finding_high(tr::now);
	}
	return tr::lng_exd_guard_finding_warning(tr::now);
}

[[nodiscard]] QColor FindingColor(const QString &level) {
	return (level == u"CRITICAL"_q)
		? ThreatColor(ThreatLevel::Danger)
		: (level == u"HIGH"_q)
		? ThreatColor(ThreatLevel::Attention)
		: st::windowSubTextFg->c;
}

[[nodiscard]] QString VectorTitle(const QString &verdict) {
	if (verdict == u"MALICIOUS"_q) {
		return tr::lng_exd_guard_vector_malicious(tr::now);
	} else if (verdict == u"ANOMALY"_q) {
		return tr::lng_exd_guard_vector_anomaly(tr::now);
	} else if (verdict == u"CLEAN"_q) {
		return tr::lng_exd_guard_vector_clean(tr::now);
	}
	return tr::lng_exd_guard_vector_unavailable(tr::now);
}

[[nodiscard]] QString LlmTitle(const Exd::PluginGuard::Report &report) {
	if (!report.llmUsed) {
		return report.llmError.isEmpty()
			? tr::lng_exd_guard_llm_off(tr::now)
			: tr::lng_exd_guard_llm_error(tr::now);
	} else if (report.llmVerdict == u"MALICIOUS"_q) {
		return tr::lng_exd_guard_llm_malicious(tr::now);
	} else if (report.llmVerdict == u"SUSPICIOUS"_q) {
		return tr::lng_exd_guard_llm_suspicious(tr::now);
	}
	return tr::lng_exd_guard_llm_safe(tr::now);
}

class GuardChip final : public Ui::RpWidget {
public:
	GuardChip(QWidget *parent, QString text, QColor color)
	: RpWidget(parent)
	, _text(std::move(text))
	, _color(color) {
		const auto &font = st::normalFont;
		resize(
			font->width(_text) + style::ConvertScale(16),
			font->height + style::ConvertScale(6));
	}

	void setContent(QString text, QColor color) {
		if (_text == text && _color == color) {
			return;
		}
		_text = std::move(text);
		_color = color;
		const auto &font = st::normalFont;
		resize(
			font->width(_text) + style::ConvertScale(16),
			font->height + style::ConvertScale(6));
		update();
	}

protected:
	void paintEvent(QPaintEvent *e) override {
		auto p = QPainter(this);
		auto hq = PainterHighQualityEnabler(p);
		auto bg = _color;
		bg.setAlphaF(0.16);
		p.setPen(Qt::NoPen);
		p.setBrush(bg);
		p.drawRoundedRect(rect(), height() / 2., height() / 2.);
		p.setPen(_color);
		p.setFont(st::normalFont);
		p.drawText(rect(), Qt::AlignCenter, _text);
	}

private:
	QString _text;
	QColor _color;

};

void AddGuardCard(
		not_null<Ui::GenericBox*> box,
		const QString &title,
		const QString &chip,
		QColor color,
		QStringList lines,
		const style::icon *icon = nullptr) {
	const auto card = AddCard(box);
	const auto grouped = style::Md3Grouped();
	const auto inset = st::exdInstallCardPadding.left();
	const auto start = inset + (grouped ? style::ConvertScale(32) : 0);
	if (grouped) {
		const auto glyph = icon ? icon : &st::menuIconInfo;
		card->paintRequest() | rpl::on_next([=] {
			auto p = QPainter(card);
			const auto side = style::ConvertScale(22);
			glyph->paintInCenter(p, QRect(inset, style::ConvertScale(13), side, side),
				color.isValid() ? color : st::windowSubTextFg->c);
		}, card->lifetime());
	}
	const auto head = card->add(
		object_ptr<Ui::FixedHeightWidget>(card, style::ConvertScale(36)),
		QMargins(start, style::ConvertScale(6), inset, 0));
	const auto label = Ui::CreateChild<Ui::FlatLabel>(
		head,
		title,
		st::exdThreatTitle);
	const auto badge = chip.isEmpty()
		? nullptr
		: Ui::CreateChild<GuardChip>(head, chip, color);
	head->widthValue() | rpl::on_next([=](int width) {
		const auto chipWidth = badge ? (badge->width() + 8) : 0;
		label->resizeToWidth(std::max(1, width - chipWidth));
		head->resize(width, std::max(style::ConvertScale(36), label->height() + 4));
		label->moveToLeft(0, (head->height() - label->height()) / 2, width);
		if (badge) {
			badge->moveToRight(0, (head->height() - badge->height()) / 2, width);
		}
	}, head->lifetime());
	for (const auto &line : lines) {
		const auto text = card->add(
			object_ptr<Ui::FlatLabel>(
				card,
				rpl::single(line),
				st::exdThreatAbout),
			QMargins(start, 2, inset, 2));
		text->setSelectable(true);
	}
	Ui::AddSkip(card, 8);
}

void ShowGuardAnalysis(
		not_null<Window::SessionController*> controller,
		const QString &path,
		Exd::PluginGuard::Report report) {
	using namespace Exd::PluginGuard;
	const auto meta = Call(u"metadata"_q, QJsonObject{
		{ u"path"_q, path },
	}).toObject();
	PwShowBox(controller, Box([=](not_null<Ui::GenericBox*> box) {
		const auto wide = WideBox::Setup(box, PwOuter(controller));
		box->setProperty(
			"exdCardTarget",
			QVariant::fromValue(static_cast<QObject*>(wide.body)));
		const auto color = GuardLevelColor(report.level);
		const auto side = style::ConvertScale(120);
		const auto score = wide.side->add(
			object_ptr<Ui::FixedHeightWidget>(wide.side, side),
			style::margins(
				style::ConvertScale(24),
				style::ConvertScale(28),
				style::ConvertScale(24),
				0));
		const auto name = meta.value(u"name"_q).toString();
		const auto level = LevelTitle(report.level);
		score->paintRequest() | rpl::on_next([=] {
			auto p = QPainter(score);
			auto hq = PainterHighQualityEnabler(p);
			const auto circle = QRectF(
				(score->width() - side) / 2.,
				0,
				side,
				side);
			auto pen = QPen(color);
			pen.setCapStyle(Qt::RoundCap);
			pen.setWidthF(style::ConvertScale(8.));
			auto back = color;
			back.setAlphaF(0.18);
			p.setPen(QPen(back, pen.widthF()));
			const auto ring = circle.marginsRemoved(QMarginsF(5, 5, 5, 5));
			p.drawEllipse(ring);
			p.setPen(pen);
			p.drawArc(
				ring,
				90 * 16,
				-int(360 * 16 * report.score / 100.));
			p.setFont(st::semiboldFont->f);
			auto big = st::semiboldFont->f;
			big.setPixelSize(style::ConvertScale(32));
			p.setFont(big);
			p.drawText(circle, Qt::AlignCenter, QString::number(report.score));
		}, score->lifetime());
		wide.side->add(
			object_ptr<Ui::FlatLabel>(
				wide.side,
				rpl::single(name),
				st::exdInstallSideName),
			st::exdInstallNamePadding,
			style::al_top);
		wide.side->add(
			object_ptr<Ui::FlatLabel>(
				wide.side,
				tr::lng_exd_guard_analysis(),
				st::exdInstallSideVersion),
			st::exdInstallVersionPadding,
			style::al_top);
		box->setProperty(
			"exdPillTarget",
			QVariant::fromValue(static_cast<QObject*>(wide.side)));
		box->setProperty("exdPillCenter", true);
		AddColorPill(box, level, st::exdInstallShield, [=] { return color; });

		auto vectorLines = QStringList();
		if (report.modelUsed) {
			vectorLines.push_back(tr::lng_exd_guard_vector_similarity(
				tr::now,
				lt_mean,
				QString::number(report.meanSimilarity, 'f', 3),
				lt_min,
				QString::number(report.minSimilarity, 'f', 3)));
			vectorLines.push_back(tr::lng_exd_guard_vector_malware_sim(
				tr::now,
				lt_amount,
				QString::number(report.maxMalwareSimilarity, 'f', 3)));
			vectorLines.push_back(tr::lng_exd_guard_vector_chunks(
				tr::now,
				lt_amount,
				QString::number(report.scannedChunks),
				lt_count_malware,
				QString::number(report.malwareChunks),
				lt_count_suspicious,
				QString::number(report.suspiciousChunks)));
			vectorLines.push_back(tr::lng_exd_guard_vector_base(
				tr::now,
				lt_clean,
				QString::number(report.cleanVectors),
				lt_malware,
				QString::number(report.malwareVectors)));
		} else {
			vectorLines.push_back(tr::lng_exd_guard_no_model(tr::now));
		}
		AddGuardCard(
			box,
			tr::lng_exd_guard_vector_title(tr::now)
				+ (report.modelVersion.isEmpty()
					? QString()
					: (u" v"_q + report.modelVersion)),
			VectorTitle(report.vectorVerdict),
			(report.vectorVerdict == u"MALICIOUS"_q)
				? ThreatColor(ThreatLevel::Danger)
				: (report.vectorVerdict == u"ANOMALY"_q)
				? ThreatColor(ThreatLevel::Attention)
				: (report.vectorVerdict == u"CLEAN"_q)
				? st::historyPeer2UserpicBg->c
				: st::windowSubTextFg->c,
			vectorLines, &st::menuIconSearch);

		auto llmLines = QStringList();
		if (report.llmUsed) {
			llmLines.push_back(tr::lng_exd_guard_llm_confidence(
				tr::now,
				lt_amount,
				QString::number(int(std::round(report.llmConfidence * 100)))));
			if (!report.llmReason.isEmpty()) {
				llmLines.push_back(report.llmReason);
			}
		} else if (!report.llmError.isEmpty()) {
			llmLines.push_back(report.llmError.left(300));
		} else {
			llmLines.push_back(tr::lng_exd_guard_llm_off_about(tr::now));
		}
		AddGuardCard(
			box,
			tr::lng_exd_guard_llm(tr::now),
			LlmTitle(report),
			!report.llmUsed
				? st::windowSubTextFg->c
				: (report.llmVerdict == u"MALICIOUS"_q)
				? ThreatColor(ThreatLevel::Danger)
				: (report.llmVerdict == u"SUSPICIOUS"_q)
				? ThreatColor(ThreatLevel::Attention)
				: st::historyPeer2UserpicBg->c,
			llmLines, &st::menuIconBot);

		if (style::Md3Grouped() && report.findings.empty()) {
			AddGuardCard(box,
				tr::lng_exd_guard_threats(tr::now, lt_amount, u"0"_q),
				QString(), st::boxTextFgGood->c,
				{ tr::lng_exd_guard_threats_none(tr::now) }, &st::exdInstallShield);
		} else {
			const auto threats = AddCard(box);
			const auto threatsTitle = threats->add(
				object_ptr<Ui::FlatLabel>(
					threats,
					tr::lng_exd_guard_threats(
						tr::now,
						lt_amount,
						QString::number(report.findings.size())),
					st::exdThreatTitle),
				QMargins(st::exdInstallCardPadding.left(), 12, st::exdInstallCardPadding.left(), 4));
			(void)threatsTitle;
			if (report.findings.empty()) {
				threats->add(
					object_ptr<Ui::FlatLabel>(
						threats,
						tr::lng_exd_guard_threats_none(),
						st::exdThreatAbout),
					QMargins(st::exdInstallCardPadding.left(), 0, st::exdInstallCardPadding.left(), 0));
			}
			for (const auto &finding : report.findings) {
				const auto row = threats->add(
					object_ptr<Ui::VerticalLayout>(threats),
					QMargins(st::exdInstallCardPadding.left(), 6, st::exdInstallCardPadding.left(), 0));
				const auto base = style::ConvertScale(26);
				const auto head = row->add(object_ptr<Ui::RpWidget>(row));
				head->resize(head->width(), base);
				const auto chip = Ui::CreateChild<GuardChip>(
					head,
					FindingLevelTitle(finding.level),
					FindingColor(finding.level));
				const auto title = Ui::CreateChild<Ui::FlatLabel>(
					head,
					RuleTitle(finding.rule),
					st::exdThreatTitle);
				head->widthValue() | rpl::on_next([=](int width) {
					const auto left = chip->width() + 8;
					title->resizeToWidth(std::max(width - left, 1));
					const auto line = st::exdThreatTitle.style.font->height;
					const auto top = (base - line) / 2;
					chip->moveToLeft(0, (base - chip->height()) / 2, width);
					title->moveToLeft(left, top, width);
					const auto height = std::max(base, top + title->height() + top);
					if (head->height() != height) {
						head->resize(width, height);
					}
				}, head->lifetime());
				auto details = finding.detail;
				if (finding.line > 0) {
					details += u" \u00B7 "_q + tr::lng_exd_guard_line(
						tr::now,
						lt_amount,
						QString::number(finding.line));
				}
				if (!details.trimmed().isEmpty()) {
					const auto label = row->add(object_ptr<Ui::FlatLabel>(
						row,
						rpl::single(details),
						st::exdThreatAbout));
					label->setSelectable(true);
				}
			}
			Ui::AddSkip(threats, 10);

		}
		if (!report.endpoints.isEmpty()) {
			AddGuardCard(
				box,
				tr::lng_exd_guard_network(tr::now),
				QString::number(report.endpoints.size()),
				st::windowSubTextFg->c,
				report.endpoints, &st::menuIconLink);
		}
		auto capabilities = QStringList();
		for (const auto &threat : CollectThreats(
				meta.value(u"capabilities"_q).toObject())) {
			capabilities.push_back(threat.title);
		}
		if (!capabilities.isEmpty()) {
			AddGuardCard(
				box,
				tr::lng_exd_guard_capabilities(tr::now),
				QString::number(capabilities.size()),
				st::windowSubTextFg->c,
				capabilities, &st::menuIconPermissions);
		}
		AddGuardCard(
			box,
			u"SHA-256"_q,
			QString(),
			QColor(),
			{ report.sha256 }, &st::menuIconLock);

		if (report.level != u"clean"_q) {
			WideBox::AddButton(
				wide.foot,
				tr::lng_exd_guard_report(),
				true
			)->setClickedCallback([=] {
				SendGuardReport(controller, path, report);
				box->closeBox();
			});
		}
		WideBox::AddButton(
			wide.foot,
			tr::lng_close(),
			false
		)->setClickedCallback([=] { box->closeBox(); });
		WideBox::FinishFoot(wide.foot);
	}));
}

void FillGuardSummary(
		not_null<Ui::VerticalLayout*> container,
		not_null<Window::SessionController*> controller,
		const QString &path,
		const Exd::PluginGuard::Report *report,
		Fn<void()> startManual) {
	using namespace Exd::PluginGuard;
	container->clear();
	const auto column = container->property("exdColumn").toBool();
	const auto joined = column && style::Md3Grouped();
	const auto card = joined
		? container
		: not_null<Ui::VerticalLayout*>(container->add(
			object_ptr<Ui::VerticalLayout>(container),
			(column
				? st::exdInstallColumnCardMargin
				: st::exdInstallCardMargin),
			column ? style::al_justify : style::al_left));
	if (!joined) {
		PaintCardBackground(card);
	}
	if (!report) {
		const auto row = card->add(object_ptr<ThreatRow>(
			card,
			st::windowSubTextFg->c,
			st::exdThreatOk,
			startManual
				? tr::lng_exd_guard_run(tr::now)
				: tr::lng_exd_guard_checking(tr::now),
			tr::lng_exd_guard_checking_about(tr::now),
			startManual ? Chevron::Right : Chevron::None));
		if (startManual) {
			row->setClickedCallback(startManual);
		} else {
			row->setAttribute(Qt::WA_TransparentForMouseEvents);
			LoadingSkeleton::Add(card, LoadingSkeleton::Shape::Text, 2);
		}
	} else if (!report->ok) {
		const auto row = card->add(object_ptr<ThreatRow>(
			card,
			st::windowSubTextFg->c,
			st::exdThreatAlert,
			tr::lng_exd_guard_failed(tr::now),
			report->error,
			Chevron::None));
		row->setAttribute(Qt::WA_TransparentForMouseEvents);
	} else {
		const auto about = LevelTitle(report->level);
		const auto row = card->add(object_ptr<ThreatRow>(
			card,
			GuardLevelColor(report->level),
			(report->level == u"clean"_q || report->level == u"low"_q)
				? st::exdThreatOk
				: st::exdThreatAlert,
			tr::lng_exd_guard_result(
				tr::now,
				lt_level,
				tr::lng_exd_guard_name(tr::now),
				lt_score,
				QString::number(report->score)),
			about,
			Chevron::Right));
		const auto levelColor = GuardLevelColor(report->level);
		row->setChips({
			Chip{
				.text = tr::lng_exd_guard_vector_short(tr::now)
					+ u": "_q
					+ VectorTitle(report->vectorVerdict).toLower(),
				.color = levelColor,
			},
			Chip{
				.text = tr::lng_exd_guard_llm_short(tr::now)
					+ u": "_q
					+ LlmTitle(*report).toLower(),
				.color = levelColor,
			},
		});
		const auto copy = *report;
		const auto weak = base::make_weak(controller);
		row->setClickedCallback([=] {
			if (const auto strong = weak.get()) {
				ShowGuardAnalysis(strong, path, copy);
			}
		});
	}
	container->resizeToWidth(container->width());
	container->showChildren();
	for (const auto child : container->findChildren<QWidget*>()) {
		if (!child->testAttribute(Qt::WA_WState_ExplicitShowHide)) {
			child->show();
		}
	}
}

void ShowInstallBoxResolved(
		not_null<Window::SessionController*> controller,
		const QString &path,
		bool trusted,
		std::optional<QString> blocked = std::nullopt,
		bool runGuard = false) {
	const auto meta = Call(u"metadata"_q, QJsonObject{
		{ u"path"_q, path },
	}).toObject();
	if (meta.isEmpty()) {
		controller->showToast(tr::lng_exd_plugins_bad_file(tr::now));
		return;
	}
	const auto id = meta.value(u"id"_q).toString();
	auto installed = QString();
	auto exists = false;
	for (const auto &entry : Call(u"list"_q, QJsonObject()).toArray()) {
		const auto info = entry.toObject();
		if (info.value(u"id"_q).toString() == id) {
			exists = true;
			installed = info.value(u"version"_q).toString();
		}
	}
	PwShowBox(controller, Box([=](not_null<Ui::GenericBox*> box) {
		box->boxClosing() | rpl::on_next([] {
			NotifySite(u"install_closed"_q);
		}, box->lifetime());
		const auto wide = WideBox::Setup(box, PwOuter(controller));
		Exd::Widgets::Protect(box);
		const auto left = wide.side;
		const auto right = wide.body;
		const auto context = Core::TextContext({
			.session = &controller->session(),
		});
		AddInstallIconTo(left, controller, meta.value(u"icon"_q).toString());
		left->add(
			object_ptr<Ui::FlatLabel>(
				left,
				rpl::single(meta.value(u"name"_q).toString()),
				st::exdInstallSideName),
			st::exdInstallNamePadding,
			style::al_top);

		const auto version = meta.value(u"version"_q).toString();
		const auto author = meta.value(u"author"_q).toString();
		auto line = TextWithEntities();
		if (!version.isEmpty()) {
			line.append(tr::lng_exd_plugins_version(tr::now) + ' ');
			if (exists && !installed.isEmpty()) {
				line.append(TextWithEntities{
					installed,
					{ EntityInText(EntityType::StrikeOut, 0, installed.size()) },
				});
				line.append(QString::fromUtf8(" \xE2\x86\x92 "));
			}
			line.append(version);
		}
		if (!author.isEmpty()) {
			if (!line.empty()) {
				line.append(QString::fromUtf8(" \xE2\x80\xA2 "));
			}
			line.append(WithLinks(author));
		}
		if (!line.empty()) {
			const auto label = left->add(
				object_ptr<Ui::FlatLabel>(left, st::exdInstallSideVersion),
				st::exdInstallVersionPadding,
				style::al_top);
			label->setMarkedText(line, context);
			SetupLinks(label, box, controller);
		}
		AddSourcePill(box, controller, trusted, left);
		const auto minVersion = meta.value(
			u"desktop_min_version"_q).toString().trimmed();
		const auto noMinVersion = meta.value(u"desktop"_q).toBool()
			&& minVersion.isEmpty();
		const auto tooOld = !minVersion.isEmpty()
			&& VersionLess(Exd::Update::VersionText(), minVersion);
		const auto compat = meta.value(u"compat"_q).toObject();
		if (noMinVersion || tooOld) {
			left->add(
				object_ptr<Ui::FlatLabel>(
					left,
					noMinVersion
						? tr::lng_exd_min_version_missing()
						: tr::lng_exd_min_version_old(
							lt_version,
							rpl::single(minVersion)),
					st::exdInstallWarning),
				st::exdInstallVersionPadding,
				style::al_top);
		}
		if (!compat.isEmpty() && compat.value(u"parsed"_q).toBool()) {
			AddCompatPillTo(left, compat);
		} else if (meta.value(u"desktop"_q).toBool()) {
			AddDesktopPillTo(
				left,
				meta.value(u"ported_from"_q).toString().isEmpty()
					? QString()
					: PortedLabel(meta));
		}

		const auto description = meta.value(u"description"_q).toString();
		const auto addReport = AddTopActions(
			box,
			controller,
			path,
			description,
			left);
		if (!description.isEmpty()) {
			AddDescription(
				box,
				controller,
				WithLinks(description),
				context,
				right);
		}
		AddThreatsSummary(
			box,
			controller,
			path,
			CollectThreats(meta.value(u"capabilities"_q).toObject()),
			right);
		const auto consent = AddConsentCard(right, meta);
		const auto guardMode = Exd::PluginGuard::Mode();
		const auto guardBox = (guardMode == 2)
			? nullptr
			: style::Md3Grouped()
			? AddCardTo(right).get()
			: right->add(
				object_ptr<Ui::VerticalLayout>(right),
				style::margins(),
				style::al_justify);
		if (guardBox) {
			guardBox->setProperty("exdColumn", true);
		}
		const auto installText = box->lifetime().make_state<
			rpl::variable<QString>>(exists
				? tr::lng_exd_plugins_update(tr::now)
				: tr::lng_exd_plugins_install(tr::now));
		const auto installButton = box->lifetime().make_state<
			QPointer<Ui::RoundButton>>();
		const auto reportSlot = box->lifetime().make_state<
			QPointer<Ui::VerticalLayout>>();
		const auto startGuard = std::make_shared<Fn<void()>>();
		*startGuard = [=] {
			if (!guardBox) {
				return;
			}
			FillGuardSummary(guardBox, controller, path, nullptr, nullptr);
			if (*installButton) {
				(*installButton)->setDisabled(true);
				*installText = tr::lng_exd_guard_checking(tr::now);
			}
			const auto weakBox = base::make_weak(box.get());
			Exd::PluginGuard::Scan(path, [=](Exd::PluginGuard::Report report) {
				if (!weakBox) {
					return;
				}
				FillGuardSummary(guardBox, controller, path, &report, nullptr);
				const auto high = report.ok && (report.level == u"high"_q);
				if (high) {
					Exd::PluginGuard::MarkBlocked(report.sha256);
				} else if (report.ok) {
					Exd::PluginGuard::Unblock(report.sha256);
				}
				if (*installButton) {
					(*installButton)->setDisabled(high || noMinVersion);
					*installText = noMinVersion
						? tr::lng_exd_min_version_blocked(tr::now)
						: high
						? tr::lng_exd_guard_install_blocked(tr::now)
						: exists
						? tr::lng_exd_plugins_update(tr::now)
						: tr::lng_exd_plugins_install(tr::now);
				}
				if (high || report.level == u"medium"_q) {
					addReport([=] {
						SendGuardReport(controller, path, report);
						box->closeBox();
					});
				}
			});
		};
		if (guardBox) {
			if (runGuard) {
				FillGuardSummary(guardBox, controller, path, nullptr, nullptr);
			} else {
				FillGuardSummary(
					guardBox,
					controller,
					path,
					nullptr,
					[=] { (*startGuard)(); });
			}
		}
		(void)reportSlot;

		if (blocked) {
			const auto card = AddCardTo(right);
			const auto padding = st::exdInstallCardPadding;
			card->add(
				object_ptr<Ui::FlatLabel>(
					card,
					tr::lng_exd_plugin_danger_title(),
					st::exdBlockedTitle),
				QMargins(padding.left(), padding.top(), padding.right(), 0),
				style::al_top);
			card->add(
				object_ptr<Ui::FlatLabel>(
					card,
					rpl::single(*blocked),
					st::exdBlockedText),
				QMargins(padding.left(), 4, padding.right(), padding.bottom()),
				style::al_top);
			const auto close = WideBox::AddButton(
				wide.foot,
				tr::lng_close(),
				false);
			WideBox::FinishFoot(wide.foot);
			close->setClickedCallback([=] { box->closeBox(); });
			if (guardBox && runGuard) {
				(*startGuard)();
			}
			return;
		}
		const auto install = WideBox::AddButton(
			wide.foot,
			installText->value(),
			true);
		const auto port = Exd::PluginPorter::Suggested(meta)
			? WideBox::AddButton(
				wide.foot,
				tr::lng_exd_port_action(),
				false).get()
			: nullptr;
		const auto cancel = WideBox::AddButton(
			wide.foot,
			tr::lng_cancel(),
			false);
		WideBox::FinishFoot(wide.foot);
		*installButton = install;
		if (noMinVersion) {
			install->setDisabled(true);
			install->setBrushOverride(st::windowBgOver->b);
			install->setTextFgOverride(st::windowSubTextFg->c);
			*installText = tr::lng_exd_min_version_blocked(tr::now);
		}
		if (port) {
			port->setClickedCallback([=] {
				const auto target = path;
				const auto weakController = base::make_weak(controller);
				crl::on_main([=] {
					if (const auto strong = weakController.get()) {
						Exd::PluginPorter::Start(strong, target);
					}
				});
				box->closeBox();
			});
		}
		cancel->setClickedCallback([=] { box->closeBox(); });
		if (guardBox && runGuard) {
			(*startGuard)();
		}
		install->setClickedCallback([=] {
			if (install->isDisabled()) {
				return;
			}
			const auto name = meta.value(u"name"_q).toString();
			auto granted = QJsonArray();
			for (const auto &key : consent->granted) {
				granted.push_back(key);
			}
			const auto info = Call(u"install"_q, QJsonObject{
				{ u"path"_q, path },
				{ u"granted"_q, granted },
				{ u"shown"_q, QJsonArray::fromStringList(consent->shown) },
			}).toObject();
			if (info.value(u"error"_q).toString().isEmpty()) {
				NotePortInstalled(path);
			}
			const auto window = controller;
			const auto updated = exists;
			box->closeBox();
			notifyListChanged();
			window->showToast(info.value(u"installing"_q).toBool()
				? tr::lng_exd_plugin_installing_deps_toast(tr::now, lt_name, name)
				: info.value(u"error"_q).toString().isEmpty()
				? (updated
					? tr::lng_exd_plugins_updated(tr::now, lt_name, name)
					: tr::lng_exd_plugins_installed_name(
						tr::now,
						lt_name,
						name))
				: tr::lng_exd_plugins_install_failed(tr::now));
		});
	}));
}

void PaintPuzzle(QPainter &p, QRectF rect, QColor color) {
	static const auto renderer = std::make_shared<QSvgRenderer>(
		QByteArray(R"exd(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 512 512"><path d="M21.60,9.52 C21.60,9.52 21.61,9.52 21.61,9.52 C22.27,10.20 23.00,10.97 23.00,12.00 C23.00,13.03 22.27,13.80 21.61,14.48 C21.24,14.87 20.87,15.27 20.72,15.61 C20.59,15.93 20.57,16.45 20.56,16.97 C20.56,16.98 20.56,16.98 20.56,16.99 C20.55,17.93 20.53,19.03 19.77,19.77 C19.03,20.53 17.93,20.55 16.99,20.56 C16.98,20.56 16.98,20.56 16.97,20.56 C16.45,20.57 15.93,20.59 15.61,20.72 C15.27,20.87 14.87,21.23 14.48,21.60 C14.48,21.60 14.48,21.61 14.48,21.61 C13.80,22.27 13.03,23.00 12.00,23.00 C10.97,23.00 10.20,22.27 9.52,21.61 C9.13,21.24 8.73,20.87 8.39,20.72 C8.07,20.59 7.55,20.57 7.03,20.56 C7.02,20.56 7.02,20.56 7.01,20.56 C6.07,20.55 4.97,20.53 4.23,19.77 C3.47,19.03 3.45,17.93 3.44,16.99 C3.44,16.98 3.44,16.98 3.44,16.97 C3.43,16.45 3.41,15.93 3.28,15.61 C3.13,15.27 2.77,14.87 2.40,14.48 C2.40,14.48 2.39,14.48 2.39,14.48 C1.73,13.80 1.00,13.03 1.00,12.00 C1.00,10.97 1.73,10.20 2.39,9.52 C2.76,9.13 3.13,8.73 3.28,8.39 C3.41,8.07 3.43,7.55 3.44,7.03 C3.44,7.01 3.44,6.99 3.44,6.97 C3.47,6.03 3.48,4.96 4.23,4.23 C4.97,3.47 6.07,3.45 7.01,3.44 C7.02,3.44 7.02,3.44 7.03,3.44 C7.55,3.43 8.07,3.41 8.39,3.28 C8.73,3.13 9.13,2.77 9.52,2.40 C9.52,2.40 9.52,2.39 9.52,2.39 C10.20,1.73 10.97,1.00 12.00,1.00 C13.03,1.00 13.80,1.73 14.48,2.39 C14.87,2.76 15.27,3.13 15.61,3.28 C15.93,3.41 16.45,3.43 16.97,3.44 C16.98,3.44 16.98,3.44 16.99,3.44 C17.93,3.45 19.03,3.47 19.77,4.23 C20.53,4.97 20.55,6.07 20.56,7.01 C20.56,7.02 20.56,7.02 20.56,7.03 C20.57,7.55 20.59,8.07 20.72,8.39 C20.87,8.73 21.23,9.13 21.60,9.52 Z" fill="#ffffff" fill-opacity="0.3" transform="translate(256 256) scale(21.33) translate(-12 -12)"/><path d="M14.52,12.66 C14.52,14.80 17.00,14.49 17.00,14.49 C17.00,14.52 17.00,14.55 17.00,14.58 C17.00,15.84 17.00,16.47 16.61,16.86 C16.22,17.25 15.59,17.25 14.33,17.25 C12.78,17.25 11.22,17.25 9.67,17.25 C8.41,17.25 7.78,17.25 7.39,16.86 C7.00,16.47 7.00,15.84 7.00,14.58 C7.00,13.30 7.00,12.01 7.00,10.72 C7.00,9.47 7.00,8.83 7.39,8.44 C7.78,8.06 8.41,8.06 9.67,8.06 C9.82,8.06 9.98,8.06 10.13,8.06 C10.13,8.06 9.82,5.58 12.01,5.58 C14.21,5.58 13.89,8.06 13.89,8.06 C14.04,8.06 14.19,8.06 14.33,8.06 C15.59,8.06 16.22,8.06 16.61,8.44 C17.00,8.83 17.00,9.47 17.00,10.72 C17.00,10.75 17.00,10.79 17.00,10.82 C17.00,10.82 14.52,10.51 14.52,12.65 C14.52,12.65 14.52,12.65 14.52,12.66 Z" fill="none" stroke="#ffffff" stroke-width="1.322" stroke-linecap="round" stroke-linejoin="round" transform="translate(256 256) scale(14.5) translate(-12 -11.415)"/></svg>)exd"));
	static auto cache = base::flat_map<
		std::tuple<int, int, int, QRgb>,
		QImage>();
	const auto ratio = style::DevicePixelRatio();
	const auto pixels = (rect.size() * ratio).toSize();
	const auto key = std::make_tuple(
		pixels.width(),
		pixels.height(),
		ratio,
		color.rgba());
	auto i = cache.find(key);
	if (i == end(cache)) {
		if (cache.size() > 32) {
			cache.clear();
		}
		auto image = QImage(pixels, QImage::Format_ARGB32_Premultiplied);
		image.fill(Qt::transparent);
		{
			auto q = QPainter(&image);
			auto hq = PainterHighQualityEnabler(q);
			renderer->render(&q, QRectF(QPointF(), QSizeF(pixels)));
			q.setCompositionMode(QPainter::CompositionMode_SourceIn);
			q.fillRect(image.rect(), color);
		}
		image.setDevicePixelRatio(ratio);
		i = cache.emplace(key, std::move(image)).first;
	}
	p.drawImage(rect.topLeft(), i->second);
}

void ShowSourceBox(
		not_null<Window::SessionController*> controller,
		const QString &path) {
	auto source = Call(u"guard_preview"_q, QJsonObject{
		{ u"path"_q, path },
	}).toString();
	if (source.isEmpty()) {
		source = Call(u"source"_q, QJsonObject{
			{ u"path"_q, path },
		}).toString();
	}
	PwShowBox(controller, Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(QFileInfo(path).fileName()));
		WideBox::Fix(box, PwOuter(controller), true);
		const auto label = box->addRow(
			object_ptr<Ui::FlatLabel>(box, st::exdSourceText),
			st::boxRowPadding);
		if (source.isEmpty()) {
			label->setText(tr::lng_exd_plugin_code_empty(tr::now));
		} else {
			label->setMarkedText(TextWithEntities{
				source,
				{ EntityInText(EntityType::Code, 0, int(source.size())) },
			});
		}
		label->setSelectable(true);
		box->addButton(tr::lng_exd_plugin_code_copy(), [=] {
			QGuiApplication::clipboard()->setText(source);
			controller->showToast(tr::lng_exd_plugin_code_copied(tr::now));
		});
		box->addButton(tr::lng_close(), [=] { box->closeBox(); });
	}));
}

void ShowUnknownSourcesWarning(
		not_null<Window::SessionController*> controller,
		Fn<void(bool)> done) {
	PwShowBox(controller, Box([=](not_null<Ui::GenericBox*> box) {
		struct State {
			rpl::variable<int> left = 30;
			base::Timer timer;
			Ui::Animations::Simple shake;
			bool confirmed = false;
			int baseX = 0;
		};
		const auto state = box->lifetime().make_state<State>();
		box->setStyle(st::exdInstallBox);
		Exd::Widgets::Protect(box);
		box->setWidth(style::Md3Grouped() ? style::ConvertScale(500) : st::exdInstallWidth);
		box->setNoContentMargin(true);
		box->addRow(
			object_ptr<Ui::FlatLabel>(
				box,
				tr::lng_exd_plugins_unknown(),
				st::exdInstallName),
			QMargins(22, style::ConvertScale(20), 22, 0),
			style::al_top);
		AddColorPill(
			box,
			tr::lng_exd_plugins_unknown_source(tr::now),
			st::exdInstallShield,
			[] { return st::historyPeer1UserpicBg->c; });
		AddGuardCard(
			box,
			tr::lng_exd_unknown_risk_title(tr::now),
			QString(),
			st::historyPeer1UserpicBg->c,
			{
				tr::lng_exd_unknown_risk_account(tr::now),
				tr::lng_exd_unknown_risk_check(tr::now),
			}, &st::menuIconReport);
		AddGuardCard(
			box,
			tr::lng_exd_unknown_protect_title(tr::now),
			QString(),
			st::boxTextFgGood->c,
			{
				QString::fromUtf8("\xE2\x80\xA2 ") + tr::lng_exd_unknown_protect_guard(tr::now),
				QString::fromUtf8("\xE2\x80\xA2 ") + tr::lng_exd_unknown_protect_sandbox(tr::now),
				QString::fromUtf8("\xE2\x80\xA2 ") + tr::lng_exd_unknown_protect_permissions(tr::now),
			}, &st::menuIconLock);
		if (style::Md3Grouped()) {
			const auto line = box->addRow(object_ptr<Ui::FixedHeightWidget>(
				box, style::ConvertScale(4)), QMargins(
					st::exdInstallCardMargin.left(), style::ConvertScale(14),
					st::exdInstallCardMargin.right(), 0));
			state->left.value() | rpl::on_next([=] { line->update(); }, line->lifetime());
			line->paintRequest() | rpl::on_next([=] {
				auto p = QPainter(line);
				auto hq = PainterHighQualityEnabler(p);
				const auto radius = line->height() / 2.;
				p.setPen(Qt::NoPen);
				p.setBrush(st::windowBgOver);
				p.drawRoundedRect(line->rect(), radius, radius);
				p.setBrush(st::windowBgActive);
				p.drawRoundedRect(QRectF(0, 0,
					line->width() * (30 - state->left.current()) / 30., line->height()),
					radius, radius);
			}, line->lifetime());
		}
		const auto confirm = AddPortButton(
			box,
			state->left.value() | rpl::map([](int left) {
				return (left > 0)
					? tr::lng_exd_unknown_allow_wait(
						tr::now,
						lt_seconds,
						QString::number(left))
					: tr::lng_exd_plugins_unknown_allow(tr::now);
			}),
			true,
			false);
		confirm->setClickedCallback([=] {
			if (state->left.current() > 0) {
				if (!state->shake.animating()) {
					state->baseX = confirm->x();
					state->shake.start([=] {
						const auto progress = state->shake.value(1.);
						const auto offset = std::sin(progress * 3.14159265 * 6.)
							* (1. - progress)
							* style::ConvertScale(10);
						confirm->move(
							state->baseX + int(offset),
							confirm->y());
					}, 0., 1., 500);
				}
				return;
			}
			state->confirmed = true;
			done(true);
			box->closeBox();
		});
		AddPortButton(box, tr::lng_cancel(), false, true)->setClickedCallback([=] {
			box->closeBox();
		});
		state->timer.setCallback([=] {
			const auto left = state->left.current() - 1;
			state->left = std::max(left, 0);
			if (left <= 0) {
				state->timer.cancel();
			}
		});
		state->timer.callEach(1000);
		box->boxClosing() | rpl::on_next([=] {
			if (!state->confirmed) {
				done(false);
			}
		}, box->lifetime());
	}));
}

void ShowGuardLevelConfirm(
		not_null<Window::SessionController*> controller,
		int level) {
	PwShowBox(controller, Box([=](not_null<Ui::GenericBox*> box) {
		struct State {
			rpl::variable<int> left = 30;
			base::Timer timer;
			Ui::Animations::Simple shake;
			int baseX = 0;
		};
		const auto state = box->lifetime().make_state<State>();
		const auto bullet = QString::fromUtf8("\xE2\x80\xA2 ");
		box->setStyle(st::exdInstallBox);
		Exd::Widgets::Protect(box);
		box->setWidth(st::exdInstallWidth);
		box->setNoContentMargin(true);
		const auto circle = st::exdGuardLevelCircle;
		const auto icon = box->addRow(
			object_ptr<Ui::FixedHeightWidget>(box, circle),
			QMargins(22, 28, 22, 0));
		icon->paintRequest() | rpl::on_next([=] {
			auto p = QPainter(icon);
			PainterHighQualityEnabler hq(p);
			auto color = st::attentionButtonFg->c;
			const auto rect = QRect(
				(icon->width() - circle) / 2,
				0,
				circle,
				circle);
			color.setAlphaF(0.16);
			p.setPen(Qt::NoPen);
			p.setBrush(color);
			p.drawEllipse(rect);
			const auto &glyph = st::exdGuardLevelIcon;
			glyph.paint(
				p,
				rect.x() + (circle - glyph.width()) / 2,
				rect.y() + (circle - glyph.height()) / 2,
				icon->width(),
				st::attentionButtonFg->c);
		}, icon->lifetime());
		box->addRow(
			object_ptr<Ui::FlatLabel>(
				box,
				tr::lng_exd_guard_lower_title(),
				st::exdInstallName),
			QMargins(22, 14, 22, 0),
			style::al_top);
		AddColorPill(
			box,
			(level == 2)
				? tr::lng_exd_guard_level_optimal(tr::now)
				: tr::lng_exd_guard_level_standard(tr::now),
			st::exdInstallShield,
			[] { return st::historyPeer1UserpicBg->c; });
		auto allowed = QStringList{
			bullet + tr::lng_exd_guard_item_process_ask(tr::now),
		};
		const auto same = QStringList{
			bullet + tr::lng_exd_guard_item_telegram(tr::now),
			bullet + tr::lng_exd_guard_item_own_files(tr::now),
			bullet + tr::lng_exd_guard_item_folders(tr::now),
		};
		auto denied = QStringList();
		if (level == 2) {
			allowed.push_back(bullet + tr::lng_exd_guard_item_native_ask(tr::now));
		} else {
			denied.push_back(bullet + tr::lng_exd_guard_item_native_off(tr::now));
		}
		denied.push_back(bullet + tr::lng_exd_guard_item_secrets(tr::now));
		denied.push_back(bullet + tr::lng_exd_guard_item_malware(tr::now));
		auto risks = QStringList{ tr::lng_exd_guard_risk_process(tr::now) };
		if (level == 2) {
			risks.push_back(tr::lng_exd_guard_risk_native(tr::now));
		}
		risks.push_back(tr::lng_exd_guard_risk_prompt(tr::now));
		AddGuardCard(
			box,
			tr::lng_exd_guard_lower_allowed(tr::now),
			QString(),
			st::boxTextFgGood->c,
			allowed);
		AddGuardCard(
			box,
			tr::lng_exd_guard_lower_denied(tr::now),
			QString(),
			st::attentionButtonFg->c,
			denied);
		AddGuardCard(
			box,
			tr::lng_exd_guard_lower_same(tr::now),
			QString(),
			st::windowSubTextFg->c,
			same);
		AddGuardCard(
			box,
			tr::lng_exd_guard_lower_risk(tr::now),
			QString(),
			st::historyPeer1UserpicBg->c,
			risks);
		const auto confirm = AddPortButton(
			box,
			state->left.value() | rpl::map([](int left) {
				return (left > 0)
					? tr::lng_exd_guard_lower_wait(
						tr::now,
						lt_seconds,
						QString::number(left))
					: tr::lng_exd_guard_lower_confirm(tr::now);
			}),
			true,
			false);
		confirm->setClickedCallback([=] {
			if (state->left.current() > 0) {
				if (!state->shake.animating()) {
					state->baseX = confirm->x();
					state->shake.start([=] {
						const auto progress = state->shake.value(1.);
						const auto offset = std::sin(progress * 3.14159265 * 6.)
							* (1. - progress)
							* style::ConvertScale(10);
						confirm->move(
							state->baseX + int(offset),
							confirm->y());
					}, 0., 1., 500);
				}
				return;
			}
			Exd::Config::Instance().setInt(u"plugins_guard_level"_q, level);
			box->closeBox();
		});
		AddPortButton(box, tr::lng_cancel(), false, true)->setClickedCallback([=] {
			box->closeBox();
		});
		state->timer.setCallback([=] {
			const auto left = state->left.current() - 1;
			state->left = std::max(left, 0);
			if (left <= 0) {
				state->timer.cancel();
			}
		});
		state->timer.callEach(1000);
	}));
}

void ShowBoxInPluginsWindow(
		not_null<Window::SessionController*> controller,
		object_ptr<Ui::BoxContent> box) {
	PwShowBox(controller, std::move(box));
}

void ShowGuardLevelBox(not_null<Window::SessionController*> controller) {
	PwShowBox(controller, Box([=](not_null<Ui::GenericBox*> box) {
		const auto current = Exd::Int(u"plugins_guard_level"_q);
		SingleChoiceBox(box, {
			.title = tr::lng_exd_guard_level_title(),
			.options = {
				tr::lng_exd_guard_level_max(tr::now),
				tr::lng_exd_guard_level_standard(tr::now),
				tr::lng_exd_guard_level_optimal(tr::now),
			},
			.initialSelection = std::clamp(current, 0, 2),
			.callback = [=](int index) {
				if (index <= Exd::Int(u"plugins_guard_level"_q)) {
					Exd::Config::Instance().setInt(
						u"plugins_guard_level"_q,
						index);
					return;
				}
				crl::on_main(controller, [=] {
					ShowGuardLevelConfirm(controller, index);
				});
			},
		});
		box->addRow(
			object_ptr<Ui::FlatLabel>(
				box,
				rpl::single(tr::lng_exd_guard_level_max(tr::now)
					+ u": "_q
					+ tr::lng_exd_guard_level_max_about(tr::now)
					+ u"\n"_q
					+ tr::lng_exd_guard_level_standard(tr::now)
					+ u": "_q
					+ tr::lng_exd_guard_level_standard_about(tr::now)
					+ u"\n"_q
					+ tr::lng_exd_guard_level_optimal(tr::now)
					+ u": "_q
					+ tr::lng_exd_guard_level_optimal_about(tr::now)
					+ u"\n\n"_q
					+ tr::lng_exd_guard_level_about(tr::now)),
				st::exdAbout),
			st::boxRowPadding);
	}));
}

void ShowGuarded(
		not_null<Window::SessionController*> controller,
		const QString &path,
		bool trusted) {
	ShowInstallBoxResolved(
		controller,
		path,
		trusted,
		std::nullopt,
		Exd::PluginGuard::AutoOnInstall());
}

void RunGuard(
		not_null<Window::SessionController*> controller,
		const QString &path,
		const QString &id) {
	controller->showToast(tr::lng_exd_guard_checking(tr::now));
	const auto weak = base::make_weak(controller);
	Exd::PluginGuard::Scan(path, [=](Exd::PluginGuard::Report report) {
		const auto strong = weak.get();
		if (!strong) {
			return;
		}
		if (!report.ok) {
			strong->showToast(tr::lng_exd_guard_failed(tr::now));
			return;
		}
		if (report.level == u"high"_q) {
			Exd::PluginGuard::MarkBlocked(report.sha256);
			Call(u"set_enabled"_q, QJsonObject{
				{ u"id"_q, id },
				{ u"enabled"_q, false },
			});
			notifyListChanged();
			strong->showToast(tr::lng_exd_guard_disabled(tr::now));
		} else {
			Exd::PluginGuard::Unblock(report.sha256);
		}
		ShowGuardAnalysis(strong, path, report);
	});
}

void ShowInstallBoxReady(
	not_null<Window::SessionController*> controller,
	const QString &path,
	bool trusted,
	const QJsonObject &meta);

void ShowInstallBox(
		not_null<Window::SessionController*> controller,
		const QString &path,
		bool trusted) {
	static auto Pending = base::flat_set<QString>();
	if (!Pending.emplace(path).second) {
		return;
	}
	controller->showToast(tr::lng_exd_plugin_checking_source(tr::now));
	const auto weak = base::make_weak(controller);
	CallAsync(u"metadata"_q, QJsonObject{
		{ u"path"_q, path },
	}, [=](QJsonValue value) {
		Pending.remove(path);
		if (const auto strong = weak.get()) {
			ShowInstallBoxReady(strong, path, trusted, value.toObject());
		}
	});
}

void ShowInstallBoxReady(
		not_null<Window::SessionController*> controller,
		const QString &path,
		bool trusted,
		const QJsonObject &meta) {
	if (const auto hash = Exd::PluginGuard::FileHash(path);
		Exd::PluginGuard::IsBlocked(hash)) {
		const auto weak = base::make_weak(controller);
		Exd::PluginGuard::Scan(path, [=](Exd::PluginGuard::Report report) {
			const auto strong = weak.get();
			if (!strong) {
				return;
			}
			if (report.ok && report.level != u"high"_q) {
				Exd::PluginGuard::Unblock(hash);
				ShowInstallBox(strong, path, trusted);
				return;
			}
			ShowInstallBoxResolved(
				strong,
				path,
				trusted,
				tr::lng_exd_guard_blocked_before(tr::now));
		});
		return;
	}
	if (meta.isEmpty()) {
		controller->showToast(tr::lng_exd_plugins_bad_file(tr::now));
		return;
	}
	NotifySite(u"install_opened"_q);
	const auto capabilities = meta.value(u"capabilities"_q).toObject();
	if (!capabilities.value(u"obfuscation"_q).toArray().isEmpty()) {
		ShowInstallBoxResolved(
			controller,
			path,
			trusted,
			tr::lng_exd_plugin_danger_text(tr::now),
			true);
		return;
	}
	if (trusted) {
		Call(u"trust"_q, QJsonObject{ { u"path"_q, path } });
		ShowGuarded(controller, path, true);
		return;
	}
	if (Call(u"is_trusted"_q, QJsonObject{ { u"path"_q, path } }).toBool()) {
		ShowGuarded(controller, path, true);
		return;
	}
	const auto weak = base::make_weak(controller);
	Exd::PluginTrust::Verify(&controller->session(), path, [=](bool ok) {
		const auto strong = weak.get();
		if (!strong) {
			return;
		}
		if (ok) {
			Call(u"trust"_q, QJsonObject{ { u"path"_q, path } });
			ShowGuarded(strong, path, true);
		} else if (Exd::Bool(u"plugins_unknown_sources"_q)) {
			ShowGuarded(strong, path, false);
		} else {
			const auto again = base::make_weak(strong);
			ShowUnknownSourcesWarning(strong, [=](bool allowed) {
				const auto controller = again.get();
				if (!allowed || !controller) {
					return;
				}
				Config::Instance().setBool(u"plugins_unknown_sources"_q, true);
				Call(u"unknown_sources"_q, QJsonObject{
					{ u"enabled"_q, true },
				});
				ShowGuarded(controller, path, false);
			});
		}
	});
}

void ChooseAndInstall(not_null<Window::SessionController*> controller) {
	FileDialog::GetOpenPath(
		Core::App().getFileDialogParent(),
		tr::lng_exd_plugins_install(tr::now),
		u"exDesktop Plugin (*.plugin *.elyx *.eaf);;Python (*.py)"_q,
		[=](FileDialog::OpenResult &&result) {
			if (!result.paths.isEmpty()) {
				ShowInstallBox(controller, result.paths.front(), false);
			}
		});
}

const style::icon *PluginMenuIcon(const QString &name) {
	static const auto map = base::flat_map<QString, const style::icon*>{
		{ u"2sv"_q, &st::menuIcon2SV },
		{ u"about"_q, &st::menuIconInfo },
		{ u"above"_q, &st::menuIconAbove },
		{ u"add"_q, &st::menuIconAdd },
		{ u"addaccount"_q, &st::menuIconAddAccount },
		{ u"addcontact"_q, &st::menuIconInvite },
		{ u"address"_q, &st::menuIconAddress },
		{ u"addtofolder"_q, &st::menuIconAddToFolder },
		{ u"adduser"_q, &st::menuIconInvite },
		{ u"admin"_q, &st::menuIconAdmin },
		{ u"ai"_q, &st::menuIconExdAi },
		{ u"antispam"_q, &st::menuIconAntispam },
		{ u"applewatch"_q, &st::menuIconAppleWatch },
		{ u"archive"_q, &st::menuIconArchive },
		{ u"archiveopen"_q, &st::menuIconArchiveOpen },
		{ u"article"_q, &st::menuIconArticle },
		{ u"asmessages"_q, &st::menuIconAsMessages },
		{ u"astopics"_q, &st::menuIconAsTopics },
		{ u"auctiondrop"_q, &st::menuIconAuctionDrop },
		{ u"audio"_q, &st::menuIconSoundOn },
		{ u"autodelete"_q, &st::menuIconTimer },
		{ u"below"_q, &st::menuIconBelow },
		{ u"block"_q, &st::menuIconBlock },
		{ u"blockattention"_q, &st::menuIconBlockAttention },
		{ u"blocksettings"_q, &st::menuIconBlockSettings },
		{ u"bookmark"_q, &st::menuIconFave },
		{ u"boosts"_q, &st::menuIconBoosts },
		{ u"bot"_q, &st::menuIconBot },
		{ u"botcommands"_q, &st::menuIconBotCommands },
		{ u"bots"_q, &st::menuIconBot },
		{ u"call"_q, &st::menuIconCallsReceive },
		{ u"calls"_q, &st::menuIconCallsReceive },
		{ u"callsreceive"_q, &st::menuIconCallsReceive },
		{ u"camera"_q, &st::menuIconVideoChat },
		{ u"cancel"_q, &st::menuIconCancel },
		{ u"cancelattention"_q, &st::menuIconCancelAttention },
		{ u"cancelfee"_q, &st::menuIconCancelFee },
		{ u"captionhide"_q, &st::menuIconCaptionHide },
		{ u"captionshow"_q, &st::menuIconCaptionShow },
		{ u"changecolors"_q, &st::menuIconChangeColors },
		{ u"changeorder"_q, &st::menuIconChangeOrder },
		{ u"channel"_q, &st::menuIconChannel },
		{ u"chart"_q, &st::menuIconStats },
		{ u"chatbubble"_q, &st::menuIconChatBubble },
		{ u"chatdiscuss"_q, &st::menuIconChatDiscuss },
		{ u"chats"_q, &st::menuIconChats },
		{ u"chatsadd"_q, &st::menuIconChatsAdd },
		{ u"chatsremoveattention"_q, &st::menuIconChatsRemoveAttention },
		{ u"clear"_q, &st::menuIconClear },
		{ u"clearcache"_q, &st::menuIconClear },
		{ u"clock"_q, &st::menuIconTimer },
		{ u"code"_q, &st::menuIconExdCode },
		{ u"collapse"_q, &st::menuIconCollapse },
		{ u"color"_q, &st::menuIconPalette },
		{ u"colors"_q, &st::menuIconPalette },
		{ u"comments"_q, &st::menuIconDiscussion },
		{ u"community"_q, &st::menuIconCommunity },
		{ u"communityremoveattention"_q, &st::menuIconCommunityRemoveAttention },
		{ u"contacts"_q, &st::menuIconProfile },
		{ u"copy"_q, &st::menuIconCopy },
		{ u"copyright"_q, &st::menuIconCopyright },
		{ u"craft"_q, &st::menuIconCraft },
		{ u"craftchance"_q, &st::menuIconCraftChance },
		{ u"crafttraits"_q, &st::menuIconCraftTraits },
		{ u"createpoll"_q, &st::menuIconCreatePoll },
		{ u"createtodolist"_q, &st::menuIconCreateTodoList },
		{ u"customize"_q, &st::menuIconCustomize },
		{ u"delete"_q, &st::menuIconDelete },
		{ u"deleteattention"_q, &st::menuIconDeleteAttention },
		{ u"devices"_q, &st::menuIconDevices },
		{ u"disableattention"_q, &st::menuIconDisableAttention },
		{ u"discussion"_q, &st::menuIconDiscussion },
		{ u"dislike"_q, &st::menuIconDislike },
		{ u"dockbounce"_q, &st::menuIconDockBounce },
		{ u"document"_q, &st::menuIconFile },
		{ u"download"_q, &st::menuIconDownload },
		{ u"downloadoff"_q, &st::menuIconDownloadOff },
		{ u"draw"_q, &st::menuIconDraw },
		{ u"drugs"_q, &st::menuIconDrugs },
		{ u"earn"_q, &st::menuIconEarn },
		{ u"edit"_q, &st::menuIconEdit },
		{ u"emoji"_q, &st::menuIconEmoji },
		{ u"emojiobjects"_q, &st::menuIconEmojiObjects },
		{ u"emojis"_q, &st::menuIconEmoji },
		{ u"enlarge"_q, &st::menuIconEnlarge },
		{ u"exdai"_q, &st::menuIconExdAi },
		{ u"exdcode"_q, &st::menuIconExdCode },
		{ u"exddisable"_q, &st::menuIconExdDisable },
		{ u"exdpuzzle"_q, &st::menuIconExdPuzzle },
		{ u"exdshield"_q, &st::menuIconExdShield },
		{ u"exdtune"_q, &st::menuIconExdTune },
		{ u"exdwarning"_q, &st::menuIconExdWarning },
		{ u"exit"_q, &st::menuIconLeave },
		{ u"expand"_q, &st::menuIconExpand },
		{ u"experimental"_q, &st::menuIconExperimental },
		{ u"export"_q, &st::menuIconExport },
		{ u"exporttheme"_q, &st::menuIconExportTheme },
		{ u"extension"_q, &st::menuIconExdPuzzle },
		{ u"eye"_q, &st::menuIconUserShow },
		{ u"eyecrossed"_q, &st::menuIconUserHide },
		{ u"factcheck"_q, &st::menuIconFactcheck },
		{ u"fake"_q, &st::menuIconFake },
		{ u"faq"_q, &st::menuIconFaq },
		{ u"fave"_q, &st::menuIconFave },
		{ u"favorites"_q, &st::menuIconFave },
		{ u"file"_q, &st::menuIconFile },
		{ u"files"_q, &st::menuIconFile },
		{ u"filter"_q, &st::menuIconAddToFolder },
		{ u"folder"_q, &st::menuIconAddToFolder },
		{ u"font"_q, &st::menuIconFont },
		{ u"forward"_q, &st::menuIconForward },
		{ u"fragment"_q, &st::menuIconFragment },
		{ u"frommainmenu"_q, &st::menuIconFromMainMenu },
		{ u"gallery"_q, &st::menuIconPhoto },
		{ u"ghost"_q, &st::menuIconStealth },
		{ u"gif"_q, &st::menuIconGif },
		{ u"gift"_q, &st::menuIconGiftPremium },
		{ u"giftpremium"_q, &st::menuIconGiftPremium },
		{ u"grams"_q, &st::menuIconGrams },
		{ u"group"_q, &st::menuIconGroups },
		{ u"grouplog"_q, &st::menuIconGroupLog },
		{ u"groupreactions"_q, &st::menuIconGroupReactions },
		{ u"groups"_q, &st::menuIconGroups },
		{ u"groupshide"_q, &st::menuIconGroupsHide },
		{ u"heart"_q, &st::menuIconLike },
		{ u"help"_q, &st::menuIconFaq },
		{ u"hide"_q, &st::menuIconUserHide },
		{ u"hourglass"_q, &st::menuIconHourglass },
		{ u"image"_q, &st::menuIconPhoto },
		{ u"importtheme"_q, &st::menuIconImportTheme },
		{ u"info"_q, &st::menuIconInfo },
		{ u"invite"_q, &st::menuIconInvite },
		{ u"invitesettings"_q, &st::menuIconInviteSettings },
		{ u"ipaddress"_q, &st::menuIconIpAddress },
		{ u"keyslegend"_q, &st::menuIconKeysLegend },
		{ u"language"_q, &st::menuIconTranslate },
		{ u"leave"_q, &st::menuIconLeave },
		{ u"leaveattention"_q, &st::menuIconLeaveAttention },
		{ u"like"_q, &st::menuIconLike },
		{ u"link"_q, &st::menuIconLink },
		{ u"links"_q, &st::menuIconLinks },
		{ u"location"_q, &st::menuIconAddress },
		{ u"lock"_q, &st::menuIconLock },
		{ u"manage"_q, &st::menuIconManage },
		{ u"markread"_q, &st::menuIconMarkRead },
		{ u"markunread"_q, &st::menuIconMarkUnread },
		{ u"media"_q, &st::menuIconPhoto },
		{ u"mention"_q, &st::menuIconUsername },
		{ u"moon"_q, &st::menuIconNightMode },
		{ u"music"_q, &st::menuIconSoundOn },
		{ u"mute"_q, &st::menuIconMute },
		{ u"mutefor"_q, &st::menuIconMuteFor },
		{ u"muteforany"_q, &st::menuIconMuteForAny },
		{ u"network"_q, &st::menuIconNetwork },
		{ u"news"_q, &st::menuIconNews },
		{ u"newsremoveattention"_q, &st::menuIconNewsRemoveAttention },
		{ u"newwindow"_q, &st::menuIconNewWindow },
		{ u"nfttakeoff"_q, &st::menuIconNftTakeOff },
		{ u"nftwear"_q, &st::menuIconNftWear },
		{ u"night"_q, &st::menuIconNightMode },
		{ u"nightmode"_q, &st::menuIconNightMode },
		{ u"notification"_q, &st::menuIconNotifications },
		{ u"notifications"_q, &st::menuIconNotifications },
		{ u"openinnew"_q, &st::menuIconNewWindow },
		{ u"openprofile"_q, &st::menuIconProfile },
		{ u"orderdate"_q, &st::menuIconOrderDate },
		{ u"ordernumber"_q, &st::menuIconOrderNumber },
		{ u"orderprice"_q, &st::menuIconOrderPrice },
		{ u"palette"_q, &st::menuIconPalette },
		{ u"payment"_q, &st::menuIconPayment },
		{ u"pendingrequests"_q, &st::menuIconPendingRequests },
		{ u"permissions"_q, &st::menuIconPermissions },
		{ u"personal"_q, &st::menuIconPersonal },
		{ u"phone"_q, &st::menuIconPhone },
		{ u"photo"_q, &st::menuIconPhoto },
		{ u"photos"_q, &st::menuIconPhoto },
		{ u"photoset"_q, &st::menuIconPhotoSet },
		{ u"photosuggest"_q, &st::menuIconPhotoSuggest },
		{ u"pin"_q, &st::menuIconPin },
		{ u"played"_q, &st::menuIconSoundOn },
		{ u"plugin"_q, &st::menuIconExdPuzzle },
		{ u"plugins"_q, &st::menuIconExdPuzzle },
		{ u"poll"_q, &st::menuIconCreatePoll },
		{ u"porn"_q, &st::menuIconPorn },
		{ u"powerusage"_q, &st::menuIconPowerUsage },
		{ u"premium"_q, &st::menuIconPremium },
		{ u"premiumstar"_q, &st::menuIconPremium },
		{ u"privacy"_q, &st::menuIconLock },
		{ u"profile"_q, &st::menuIconProfile },
		{ u"promote"_q, &st::menuIconPromote },
		{ u"proxy"_q, &st::menuIconNetwork },
		{ u"qr"_q, &st::menuIconQrCode },
		{ u"qrcode"_q, &st::menuIconQrCode },
		{ u"qualityhigh"_q, &st::menuIconQualityHigh },
		{ u"ratinggifts"_q, &st::menuIconRatingGifts },
		{ u"ratingrefund"_q, &st::menuIconRatingRefund },
		{ u"ratingusers"_q, &st::menuIconRatingUsers },
		{ u"reactions"_q, &st::menuIconReactions },
		{ u"read"_q, &st::menuIconMarkRead },
		{ u"recoveryemail"_q, &st::menuIconRecoveryEmail },
		{ u"refresh"_q, &st::menuIconRestore },
		{ u"remove"_q, &st::menuIconRemove },
		{ u"removeattention"_q, &st::menuIconRemoveAttention },
		{ u"removedusers"_q, &st::menuIconRemovedUsers },
		{ u"rename"_q, &st::menuIconEdit },
		{ u"reorder"_q, &st::menuIconReorder },
		{ u"replace"_q, &st::menuIconReplace },
		{ u"reply"_q, &st::menuIconReply },
		{ u"report"_q, &st::menuIconReport },
		{ u"reportantispam"_q, &st::menuIconReportAntiSpam },
		{ u"reportattention"_q, &st::menuIconReportAttention },
		{ u"reschedule"_q, &st::menuIconReschedule },
		{ u"reset"_q, &st::menuIconRestore },
		{ u"restartbot"_q, &st::menuIconRestartBot },
		{ u"restore"_q, &st::menuIconRestore },
		{ u"restoreattention"_q, &st::menuIconRestoreAttention },
		{ u"retractvote"_q, &st::menuIconRetractVote },
		{ u"retry"_q, &st::menuIconRestore },
		{ u"saved"_q, &st::menuIconSavedMessages },
		{ u"savedmessages"_q, &st::menuIconSavedMessages },
		{ u"saveimage"_q, &st::menuIconSaveImage },
		{ u"savetogallery"_q, &st::menuIconSaveImage },
		{ u"schedule"_q, &st::menuIconSchedule },
		{ u"search"_q, &st::menuIconSearch },
		{ u"secret"_q, &st::menuIconLock },
		{ u"security"_q, &st::menuIconExdShield },
		{ u"select"_q, &st::menuIconSelect },
		{ u"selectall"_q, &st::menuIconSelect },
		{ u"send"_q, &st::menuIconSend },
		{ u"sendmessage"_q, &st::menuIconSend },
		{ u"settings"_q, &st::menuIconSettings },
		{ u"share"_q, &st::menuIconShare },
		{ u"shareoff"_q, &st::menuIconShareOff },
		{ u"shareon"_q, &st::menuIconShareOn },
		{ u"sharing"_q, &st::menuIconSharing },
		{ u"shield"_q, &st::menuIconExdShield },
		{ u"shop"_q, &st::menuIconShop },
		{ u"shortcut"_q, &st::menuIconShortcut },
		{ u"show"_q, &st::menuIconUserShow },
		{ u"showall"_q, &st::menuIconShowAll },
		{ u"showinchat"_q, &st::menuIconShowInChat },
		{ u"showinfolder"_q, &st::menuIconShowInFolder },
		{ u"shrink"_q, &st::menuIconShrink },
		{ u"signed"_q, &st::menuIconSigned },
		{ u"silent"_q, &st::menuIconSilent },
		{ u"smile"_q, &st::menuIconEmoji },
		{ u"soundadd"_q, &st::menuIconSoundAdd },
		{ u"soundoff"_q, &st::menuIconSoundOff },
		{ u"soundon"_q, &st::menuIconSoundOn },
		{ u"soundselect"_q, &st::menuIconSoundSelect },
		{ u"spoiler"_q, &st::menuIconSpoiler },
		{ u"star"_q, &st::menuIconStar },
		{ u"starreflink"_q, &st::menuIconStarRefLink },
		{ u"starrefshare"_q, &st::menuIconStarRefShare },
		{ u"starscarryover"_q, &st::menuIconStarsCarryover },
		{ u"starsrefund"_q, &st::menuIconStarsRefund },
		{ u"startstream"_q, &st::menuIconStartStream },
		{ u"startstreamwith"_q, &st::menuIconStartStreamWith },
		{ u"statistics"_q, &st::menuIconStats },
		{ u"stats"_q, &st::menuIconStats },
		{ u"stealth"_q, &st::menuIconStealth },
		{ u"stealthlocked"_q, &st::menuIconStealthLocked },
		{ u"sticker"_q, &st::menuIconStickers },
		{ u"stickeradd"_q, &st::menuIconStickerAdd },
		{ u"stickercreate"_q, &st::menuIconStickerCreate },
		{ u"stickers"_q, &st::menuIconStickers },
		{ u"storage"_q, &st::menuIconStorage },
		{ u"storiesarchive"_q, &st::menuIconStoriesArchive },
		{ u"storiesarchived"_q, &st::menuIconStoriesArchived },
		{ u"storiesarchivesection"_q, &st::menuIconStoriesArchiveSection },
		{ u"storiesposted"_q, &st::menuIconStoriesPosted },
		{ u"storiessave"_q, &st::menuIconStoriesSave },
		{ u"storiessavedsection"_q, &st::menuIconStoriesSavedSection },
		{ u"storypost"_q, &st::menuIconStoryPost },
		{ u"tag"_q, &st::menuIconTagAdd },
		{ u"tagadd"_q, &st::menuIconTagAdd },
		{ u"tagedit"_q, &st::menuIconTagEdit },
		{ u"tagfilter"_q, &st::menuIconTagFilter },
		{ u"tagremove"_q, &st::menuIconTagRemove },
		{ u"tagremoveattention"_q, &st::menuIconTagRemoveAttention },
		{ u"tagrename"_q, &st::menuIconTagRename },
		{ u"tagsell"_q, &st::menuIconTagSell },
		{ u"theme"_q, &st::menuIconPalette },
		{ u"timer"_q, &st::menuIconTimer },
		{ u"tomainmenu"_q, &st::menuIconToMainMenu },
		{ u"ton"_q, &st::menuIconTon },
		{ u"topics"_q, &st::menuIconTopics },
		{ u"touchid"_q, &st::menuIconTouchID },
		{ u"tradable"_q, &st::menuIconTradable },
		{ u"translate"_q, &st::menuIconTranslate },
		{ u"transparent"_q, &st::menuIconTransparent },
		{ u"ttl"_q, &st::menuIconTTL },
		{ u"tune"_q, &st::menuIconCustomize },
		{ u"unarchive"_q, &st::menuIconUnarchive },
		{ u"unblock"_q, &st::menuIconUnblock },
		{ u"unfave"_q, &st::menuIconUnfave },
		{ u"unique"_q, &st::menuIconUnique },
		{ u"uniqueprofile"_q, &st::menuIconUniqueProfile },
		{ u"unmute"_q, &st::menuIconUnmute },
		{ u"unpin"_q, &st::menuIconUnpin },
		{ u"user"_q, &st::menuIconProfile },
		{ u"userhide"_q, &st::menuIconUserHide },
		{ u"userhidedisabled"_q, &st::menuIconUserHideDisabled },
		{ u"username"_q, &st::menuIconUsername },
		{ u"usershow"_q, &st::menuIconUserShow },
		{ u"video"_q, &st::menuIconVideoChat },
		{ u"videochat"_q, &st::menuIconVideoChat },
		{ u"viewreplies"_q, &st::menuIconViewReplies },
		{ u"violence"_q, &st::menuIconViolence },
		{ u"voice"_q, &st::menuIconSoundSelect },
		{ u"wallet"_q, &st::menuIconPayment },
		{ u"warning"_q, &st::menuIconExdWarning },
		{ u"welcomemessage"_q, &st::menuIconWelcomeMessage },
		{ u"whenonline"_q, &st::menuIconWhenOnline },
		{ u"winhello"_q, &st::menuIconWinHello },
		{ u"zoomin"_q, &st::menuIconZoomIn },
		{ u"zoomout"_q, &st::menuIconZoomOut },
	};
	auto key = name.toLower();
	for (const auto &prefix : { u"msg_"_q, u"menu_"_q, u"ic_"_q, u"filled_"_q }) {
		if (key.startsWith(prefix)) {
			key = key.mid(prefix.size());
		}
	}
	for (const auto &suffix : { u"_outline"_q, u"_filled"_q, u"_solar"_q, u"_24"_q, u"_28"_q }) {
		if (key.endsWith(suffix)) {
			key.chop(suffix.size());
		}
	}
	key.remove('_');
	while (!key.isEmpty() && key.back().isDigit()) {
		key.chop(1);
	}
	const auto i = map.find(key);
	return (i != map.end()) ? i->second : nullptr;
}

void AddChatMenuItems(
		const Fn<void(QString, Fn<void()>, const style::icon*)> &add,
		not_null<PeerData*> peer) {
	if (!Started()) {
		return;
	}
	const auto dialog = DialogId(peer);
	for (const auto &item : MenuItems(u"chat_action_menu"_q)) {
		const auto id = item.id;
		add(item.text, [=] {
			ClickMenuItem(id, QJsonObject{
				{ u"peer"_q, double(dialog) },
			});
		}, PluginMenuIcon(item.icon));
	}
}

void AddProfileMenuItems(
		const Fn<void(QString, Fn<void()>, const style::icon*)> &add,
		not_null<PeerData*> peer) {
	if (!Started()) {
		return;
	}
	const auto dialog = DialogId(peer);
	for (const auto &item : MenuItems(u"profile_action_menu"_q)) {
		const auto id = item.id;
		add(item.text, [=] {
			ClickMenuItem(id, QJsonObject{
				{ u"peer"_q, double(dialog) },
			});
		}, PluginMenuIcon(item.icon));
	}
}

void FillFieldMenu(not_null<QMenu*> menu, int64 dialogId) {
	if (!HasUiHook(u"field_menu"_q)) {
		return;
	}
	const auto actions = menu->actions();
	auto native = QJsonArray();
	for (auto i = 0; i != int(actions.size()); ++i) {
		const auto action = actions[i];
		if (!action->isSeparator()) {
			native.push_back(QJsonObject{
				{ u"native"_q, i },
				{ u"text"_q, action->text().section('\t', 0, 0).remove('&') },
				{ u"enabled"_q, action->isEnabled() },
			});
		}
	}
	const auto result = RunSite(u"field_menu"_q, {
		{ u"dialog_id"_q, double(dialogId) },
		{ u"native"_q, native },
	});
	if (!result.value(u"changed"_q).toBool()) {
		return;
	}
	const auto items = result.value(u"value"_q).toArray();
	for (const auto action : actions) {
		menu->removeAction(action);
		if (action->isSeparator()) {
			action->deleteLater();
		} else {
			action->setParent(menu);
		}
	}
	const auto separated = [&](int from, int till) {
		for (auto i = from + 1; i < till; ++i) {
			if (actions[i]->isSeparator()) {
				return true;
			}
		}
		return false;
	};
	auto last = -1;
	for (const auto &value : items) {
		const auto item = value.toObject();
		const auto was = item.value(u"native"_q).toInt(-1);
		if (!menu->isEmpty()
			&& ((was < 0 && last != -2)
				|| (was >= 0 && (last == -2 || separated(last, was))))) {
			menu->addSeparator();
		}
		last = (was < 0) ? -2 : was;
		if (was >= 0 && was < int(actions.size())) {
			const auto action = actions[was];
			const auto shortcut = action->text().section('\t', 1);
			const auto text = item.value(u"text"_q).toString();
			if (action->text().section('\t', 0, 0).remove('&') != text) {
				action->setText(shortcut.isEmpty()
					? text
					: (text + '\t' + shortcut));
			}
			menu->addAction(action);
			continue;
		}
		const auto index = item.value(u"index"_q).toInt();
		QObject::connect(
			menu->addAction(item.value(u"text"_q).toString()),
			&QAction::triggered,
			[=] {
				Call(u"field_menu_click"_q, QJsonObject{
					{ u"index"_q, index },
					{ u"dialog_id"_q, double(dialogId) },
				});
			});
	}
}

bool SettingsRowMenuCancelled(const QString &title, const QString &link) {
	return SiteCancelled(u"settings_row_menu"_q, {
		{ u"title"_q, title },
		{ u"link"_q, link },
		{ u"exd"_q, link.contains(u"/exd"_q) },
		{ u"plugin"_q, link.contains(u"/plugin"_q) },
	});
}

void AddSettingsMenuItems(
		const QString &type,
		const Fn<void(QString, Fn<void()>, const style::icon*)> &add) {
	if (!Started() || !HasUiHook(type)) {
		return;
	}
	for (const auto &item : MenuItems(type)) {
		const auto id = item.id;
		const auto icon = PluginMenuIcon(item.icon);
		add(item.text, [=] {
			ClickMenuItem(id, QJsonObject());
		}, icon ? icon : &st::menuIconBotCommands);
	}
}

void AddDrawerMenuItems(const Fn<void(QString, Fn<void()>, const style::icon*)> &add) {
	if (!Started()) {
		return;
	}
	for (const auto type : { u"drawer_menu"_q, u"main_menu"_q }) {
		for (const auto &item : MenuItems(type)) {
			const auto id = item.id;
			add(item.text, [=] {
				ClickMenuItem(id, QJsonObject());
			}, PluginMenuIcon(item.icon));
		}
	}
}

void AddMessageMenuItems(
		not_null<Ui::PopupMenu*> menu,
		not_null<HistoryItem*> item) {
	if (!Started()) {
		return;
	}
	const auto dialog = DialogId(item->history()->peer);
	const auto messageId = item->id.bare;
	const auto text = item->originalText().text;
	const auto entries = MenuItems(u"message_context_menu"_q, {
		{ u"dialog_id"_q, double(dialog) },
		{ u"message_id"_q, double(messageId) },
	});
	for (const auto &entry : entries) {
		const auto id = entry.id;
		menu->addAction(entry.text, [=] {
			ClickMenuItem(id, QJsonObject{
				{ u"peer"_q, double(dialog) },
				{ u"message_id"_q, double(messageId) },
				{ u"message_text"_q, text },
			});
		}, &st::menuIconBotCommands);
	}
}

namespace {

// Port

[[nodiscard]] QString PortServiceName(int provider) {
	using Phrase = tr::phrase<>;
	static const auto names = std::array<const Phrase*, 10>{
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
	};
	return (provider >= 0 && provider < int(names.size()))
		? (*names[provider])(tr::now)
		: QString();
}

void AddColorPill(
		not_null<Ui::GenericBox*> box,
		const QString &text,
		const style::icon &icon,
		Fn<QColor()> color) {
	const auto &font = st::exdInstallPillFont;
	const auto padding = st::exdInstallPillPadding;
	const auto width = padding.left()
		+ icon.width()
		+ st::exdInstallPillSkip
		+ font->width(text)
		+ padding.right();
	const auto target = dynamic_cast<Ui::VerticalLayout*>(
		qvariant_cast<QObject*>(box->property("exdPillTarget")));
	const auto center = box->property("exdPillCenter").toBool();
	box->setProperty("exdPillTarget", QVariant());
	const auto widget = (target && center)
		? target->add(
			object_ptr<Ui::RpWidget>(target),
			st::exdInstallPillMargin)
		: target
		? target->add(
			object_ptr<Ui::RpWidget>(target),
			style::margins(0, st::exdPortHeaderPillSkip, 0, 0))
		: box->addRow(
			object_ptr<Ui::RpWidget>(box),
			st::exdInstallPillMargin);
	if (target && !center) {
		widget->setNaturalWidth(width);
	}
	widget->resize(width, st::exdInstallPillHeight);
	widget->paintRequest() | rpl::on_next([=, &icon] {
		auto p = QPainter(widget);
		auto hq = PainterHighQualityEnabler(p);
		const auto fg = color();
		auto bg = fg;
		bg.setAlphaF(0.16);
		const auto left = (widget->width() - width) / 2;
		const auto rect = QRect(left, 0, width, widget->height());
		p.setPen(Qt::NoPen);
		p.setBrush(bg);
		p.drawRoundedRect(rect, rect.height() / 2., rect.height() / 2.);
		const auto iconLeft = left + padding.left();
		icon.paint(
			p,
			QPoint(iconLeft, (rect.height() - icon.height()) / 2),
			widget->width(),
			fg);
		p.setPen(fg);
		p.setFont(font);
		p.drawText(
			iconLeft + icon.width() + st::exdInstallPillSkip,
			(rect.height() - font->height) / 2 + font->ascent,
			text);
	}, widget->lifetime());
}

void AddSideHeader(
		not_null<Ui::VerticalLayout*> side,
		not_null<Window::SessionController*> controller,
		const QJsonObject &meta) {
	AddInstallIconTo(side, controller, meta.value(u"icon"_q).toString());
	side->add(
		object_ptr<Ui::FlatLabel>(
			side,
			rpl::single(meta.value(u"name"_q).toString()),
			st::exdInstallSideName),
		st::exdInstallNamePadding,
		style::al_top);
	const auto version = meta.value(u"version"_q).toString();
	const auto author = meta.value(u"author"_q).toString();
	if (version.isEmpty() && author.isEmpty()) {
		return;
	}
	const auto label = side->add(
		object_ptr<Ui::FlatLabel>(side, st::exdInstallSideVersion),
		st::exdInstallVersionPadding,
		style::al_top);
	label->setMarkedText(MetaWithLinks(version, author));
	SetupPluginLinks(label, controller);
}

[[nodiscard]] not_null<Ui::RoundButton*> AddPortButton(
		not_null<Ui::GenericBox*> box,
		rpl::producer<QString> text,
		bool primary,
		bool last) {
	const auto button = box->addRow(
		object_ptr<Ui::RoundButton>(
			box,
			std::move(text),
			primary ? st::exdInstallButton : st::exdInstallCancel),
		primary
			? st::exdInstallButtonMargin
			: last
			? st::exdInstallCancelMargin
			: style::margins(
				st::exdInstallCancelMargin.left(),
				st::exdInstallCancelMargin.top(),
				st::exdInstallCancelMargin.right(),
				0));
	button->setFullRadius(true);
	button->setTextTransform(Ui::RoundButtonTextTransform::NoTransform);
	box->widthValue() | rpl::on_next([=](int width) {
		const auto margin = st::exdInstallButtonMargin;
		button->setFullWidth(width - margin.left() - margin.right());
	}, button->lifetime());
	return button;
}

void AddPortStep(
		not_null<Ui::VerticalLayout*> card,
		const QString &title,
		const QString &status,
		QColor color,
		const QStringList &details) {
	const auto head = card->add(
		object_ptr<Ui::FixedHeightWidget>(card, style::ConvertScale(34)),
		QMargins(st::exdInstallCardPadding.left(), 4, st::exdInstallCardPadding.left(), 0));
	const auto label = Ui::CreateChild<Ui::FlatLabel>(
		head,
		title,
		st::exdThreatTitle);
	const auto chip = status.isEmpty()
		? nullptr
		: Ui::CreateChild<GuardChip>(head, status, color);
	head->widthValue() | rpl::on_next([=](int width) {
		const auto chipWidth = chip ? (chip->width() + 8) : 0;
		label->resizeToWidth(width - chipWidth);
		label->moveToLeft(0, (head->height() - label->height()) / 2, width);
		if (chip) {
			chip->moveToRight(0, (head->height() - chip->height()) / 2, width);
		}
	}, head->lifetime());
	label->show();
	if (chip) {
		chip->show();
	}
	head->show();
	for (const auto &line : details) {
		const auto text = card->add(
			object_ptr<Ui::FlatLabel>(
				card,
				rpl::single(line),
				st::exdThreatAbout),
			QMargins(st::exdInstallCardPadding.left(), 0, st::exdInstallCardPadding.left(), 4));
		text->setSelectable(true);
		text->show();
	}
}

[[nodiscard]] QString PartialArea(const QString &hook) {
	const auto cls = hook.section('.', 0, 0);
	const auto has = [&](std::initializer_list<const char*> names) {
		for (const auto name : names) {
			if (cls.contains(QString::fromLatin1(name))) {
				return true;
			}
		}
		return false;
	};
	if (has({ "ChatMessageCell", "ChatActionCell", "Cell" })) {
		return tr::lng_exd_partial_area_cells(tr::now);
	} else if (has({ "ChatActivityEnterView", "EditText" })) {
		return tr::lng_exd_partial_area_input(tr::now);
	} else if (has({ "ChatActivity", "ChatAvatarContainer" })) {
		return tr::lng_exd_partial_area_chat(tr::now);
	} else if (has({ "DialogsActivity", "Dialog" })) {
		return tr::lng_exd_partial_area_dialogs(tr::now);
	} else if (has({ "Profile" })) {
		return tr::lng_exd_partial_area_profile(tr::now);
	} else if (has({ "PhotoViewer", "Camera", "ChatAttachAlert", "Story", "Stories" })) {
		return tr::lng_exd_partial_area_media(tr::now);
	} else if (has({ "ActionBar", "Theme", "View", "Layout", "Drawer", "Launch" })) {
		return tr::lng_exd_partial_area_ui(tr::now);
	} else if (has({ "UserConfig", "MessagesController", "Controller", "Premium" })) {
		return tr::lng_exd_partial_area_data(tr::now);
	}
	return tr::lng_exd_partial_area_other(tr::now);
}

void ShowPartialStyled(
		not_null<Window::SessionController*> controller,
		const QJsonObject &info,
		const QStringList &items) {
	PwShowBox(controller, Box([=](not_null<Ui::GenericBox*> box) {
		const auto wide = WideBox::Setup(box, PwOuter(controller));
		Exd::Widgets::Protect(box);
		box->setProperty(
			"exdCardTarget",
			QVariant::fromValue(static_cast<QObject*>(wide.body)));
		box->setProperty(
			"exdPillTarget",
			QVariant::fromValue(static_cast<QObject*>(wide.side)));
		box->setProperty("exdPillCenter", true);
		AddSideHeader(wide.side, controller, info);
		const auto attention = st::historyPeer3UserpicBg->c;
		AddColorPill(
			box,
			tr::lng_exd_plugin_partial(tr::now),
			st::exdInstallShield,
			[] { return st::historyPeer3UserpicBg->c; });
		AddGuardCard(
			box,
			tr::lng_exd_partial_why(tr::now),
			QString(),
			st::windowActiveTextFg->c,
			{ tr::lng_exd_plugin_partial_about(tr::now) });
		auto groups = std::vector<std::pair<QString, QStringList>>();
		for (const auto &item : items) {
			const auto area = PartialArea(item);
			auto found = ranges::find(groups, area, &std::pair<QString, QStringList>::first);
			if (found == groups.end()) {
				groups.push_back({ area, {} });
				found = groups.end() - 1;
			}
			found->second.push_back(QString::fromUtf8("\xE2\x80\xA2 ") + item);
		}
		for (const auto &[area, lines] : groups) {
			AddGuardCard(
				box,
				area,
				QString::number(lines.size()),
				attention,
				lines);
		}
		auto works = QStringList();
		if (info.value(u"has_settings"_q).toBool()) {
			works.push_back(QString::fromUtf8("\xE2\x80\xA2 ") + tr::lng_exd_partial_works_settings(tr::now));
		}
		works.push_back(QString::fromUtf8("\xE2\x80\xA2 ") + tr::lng_exd_partial_works_api(tr::now));
		AddGuardCard(
			box,
			tr::lng_exd_partial_works(tr::now),
			QString(),
			st::boxTextFgGood->c,
			works);
		const auto path = info.value(u"path"_q).toString();
		if (Exd::PluginPorter::Suggested(info)) {
			WideBox::AddButton(
				wide.foot,
				tr::lng_exd_port_action(),
				true
			)->setClickedCallback([=] {
				const auto target = path;
				const auto weakController = base::make_weak(controller);
				crl::on_main([=] {
					if (const auto strong = weakController.get()) {
						Exd::PluginPorter::Start(strong, target);
					}
				});
				box->closeBox();
			});
		}
		WideBox::AddButton(
			wide.foot,
			tr::lng_close(),
			false
		)->setClickedCallback([=] {
			box->closeBox();
		});
		WideBox::FinishFoot(wide.foot);
	}));
}

// Port feed
class PortRow final : public Ui::RpWidget {
public:
	using State = Exd::PluginPorter::Event::State;

	struct Data {
		State state = State::Plain;
		QString title;
		QString about;
		QString value;
		QString body;
		const style::icon *icon = nullptr;
		bool first = true;
		bool last = true;
		bool link = false;
		bool open = false;
		bool indent = false;
	};

	PortRow(QWidget *parent, Data data)
	: RpWidget(parent)
	, _data(std::move(data))
	, _open(_data.open)
	, _spin([=] { update(); }) {
		if (clickable()) {
			setCursor(style::cur_pointer);
		}
		if (_data.state == State::Run && !anim::Disabled()) {
			_spin.start();
		}
	}

	void setData(Data data) {
		const auto spinning = (_data.state == State::Run);
		if (_data.body.isEmpty()) {
			_open = data.open;
		}
		_data = std::move(data);
		if (_data.state != State::Run) {
			_spin.stop();
		} else if (!spinning && !anim::Disabled()) {
			_spin.start();
		}
		setCursor(clickable() ? style::cur_pointer : style::cur_default);
		resizeToWidth(width());
		update();
	}

	[[nodiscard]] rpl::producer<> clicks() const {
		return _clicks.events();
	}
	void setLast(bool last) {
		if (_data.last != last) {
			_data.last = last;
			resizeToWidth(width());
			update();
		}
	}

protected:
	int resizeGetHeight(int newWidth) override {
		const auto inner = textWidth(newWidth);
		auto result = height(_data.title, st::boxTextFont->f, inner);
		if (!_data.about.isEmpty()) {
			result += px(3) + height(_data.about, st::normalFont->f, inner);
		}
		_head = std::max(result + px(20), px(44));
		result = _head;
		if (_open && !_data.body.isEmpty()) {
			result += height(
				_data.body,
				st::normalFont->f,
				bodyWidth(newWidth)) + px(12);
		}
		return result + (_data.last ? 0 : Md3::RowGap());
	}
	void enterEventHook(QEnterEvent *e) override {
		_over = clickable();
		update();
	}
	void leaveEventHook(QEvent *e) override {
		_over = false;
		update();
	}
	void mousePressEvent(QMouseEvent *e) override {
		_pressed = (e->button() == Qt::LeftButton) && clickable();
	}
	void mouseReleaseEvent(QMouseEvent *e) override {
		if (!std::exchange(_pressed, false) || !rect().contains(e->pos())) {
			return;
		}
		if (_data.body.isEmpty()) {
			_clicks.fire({});
			return;
		}
		_open = !_open;
		resizeToWidth(width());
		update();
	}
	void paintEvent(QPaintEvent *e) override {
		auto p = QPainter(this);
		p.setRenderHint(QPainter::Antialiasing);
		const auto card = QRectF(
			px(10),
			0,
			width() - 2 * px(10),
			QWidget::height() - (_data.last ? 0 : Md3::RowGap()));
		p.fillPath(
			Md3::RowShape(card, _data.first, _data.last),
			anim::color(
				st::windowBg->c,
				st::windowFg->c,
				_over ? .09 : .055));
		const auto hasIcon = (_data.state != State::Plain) || _data.icon;
		if (hasIcon) {
			paintState(p, QRectF(px(24), (_head - px(20)) / 2., px(20), px(20)));
		}
		const auto inner = textWidth(width());
		const auto title = height(_data.title, st::boxTextFont->f, inner);
		const auto about = _data.about.isEmpty()
			? 0
			: height(_data.about, st::normalFont->f, inner);
		auto top = (_head - title - (about ? (about + px(3)) : 0)) / 2;
		p.setFont(st::boxTextFont->f);
		p.setPen(st::windowFg);
		p.drawText(QRect(textLeft(), top, inner, title), Flags(), _data.title);
		if (about) {
			top += title + px(3);
			p.setFont(st::normalFont->f);
			p.setPen(st::windowSubTextFg);
			p.drawText(
				QRect(textLeft(), top, inner, about),
				Flags(),
				_data.about);
		}
		auto right = width() - px(24);
		if (!_data.body.isEmpty()) {
			const auto x = right - px(7);
			const auto y = _head / 2.;
			const auto up = _open ? -1. : 1.;
			auto pen = QPen(
				st::windowSubTextFg->c,
				style::ConvertScaleExact(1.6),
				Qt::SolidLine,
				Qt::RoundCap,
				Qt::RoundJoin);
			p.setPen(pen);
			p.setBrush(Qt::NoBrush);
			p.drawPolyline(QPolygonF{
				QPointF(x - px(4), y - up * px(2)),
				QPointF(x, y + up * px(2)),
				QPointF(x + px(4), y - up * px(2)) });
			right -= px(20);
		}
		if (!_data.value.isEmpty()) {
			p.setFont(st::normalFont->f);
			p.setPen((_data.state == State::Bad)
				? st::attentionButtonFg->c
				: st::windowSubTextFg->c);
			p.drawText(
				QRect(right - valueWidth(), 0, valueWidth(), _head),
				Qt::AlignRight | Qt::AlignVCenter | Qt::TextSingleLine,
				_data.value);
		}
		if (_open && !_data.body.isEmpty()) {
			p.setFont(st::normalFont->f);
			p.setPen(st::windowSubTextFg);
			p.drawText(
				QRect(
					px(24),
					_head,
					bodyWidth(width()),
					QWidget::height() - _head),
				Flags(),
				_data.body);
		}
	}

private:
	[[nodiscard]] static int px(int value) {
		return style::ConvertScale(value);
	}
	[[nodiscard]] static int Flags() {
		return Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap;
	}
	[[nodiscard]] static int height(
			const QString &text,
			const QFont &font,
			int width) {
		return QFontMetrics(font).boundingRect(
			QRect(0, 0, std::max(width, 1), 1 << 20),
			Flags(),
			text).height();
	}
	[[nodiscard]] bool clickable() const {
		return _data.link || !_data.body.isEmpty();
	}
	[[nodiscard]] int textLeft() const {
		return ((_data.state != State::Plain) || _data.icon || _data.indent)
			? px(56)
			: px(24);
	}
	[[nodiscard]] int valueWidth() const {
		return _data.value.isEmpty()
			? 0
			: (st::normalFont->width(_data.value) + px(2));
	}
	[[nodiscard]] int textWidth(int width) const {
		return std::max(
			width
				- textLeft()
				- px(24)
				- (_data.value.isEmpty() ? 0 : (valueWidth() + px(12)))
				- (_data.body.isEmpty() ? 0 : px(20)),
			px(60));
	}
	[[nodiscard]] int bodyWidth(int width) const {
		return width - 2 * px(24);
	}
	void paintState(QPainter &p, QRectF area) {
		if (_data.icon) {
			_data.icon->paint(
				p,
				int(area.center().x() - _data.icon->width() / 2.),
				int(area.center().y() - _data.icon->height() / 2.),
				width(),
				st::menuIconFg->c);
			return;
		}
		const auto color = (_data.state == State::Good)
			? st::boxTextFgGood->c
			: (_data.state == State::Warning)
			? st::historyPeer3UserpicBg->c
			: (_data.state == State::Bad)
			? st::attentionButtonFg->c
			: st::windowActiveTextFg->c;
		const auto circle = area.marginsRemoved(
			{ px(2) * 1., px(2) * 1., px(2) * 1., px(2) * 1. });
		auto pen = QPen(
			color,
			style::ConvertScaleExact(1.8),
			Qt::SolidLine,
			Qt::RoundCap,
			Qt::RoundJoin);
		const auto center = circle.center();
		const auto unit = circle.width() / 16.;
		if (_data.state == State::Run) {
			p.setPen(pen);
			p.setBrush(Qt::NoBrush);
			const auto angle = int((crl::now() % 1000) * 360 * 16 / 1000);
			p.drawArc(circle, -angle, 270 * 16);
			return;
		}
		p.setPen(Qt::NoPen);
		p.setBrush(anim::with_alpha(color, .18));
		p.drawEllipse(circle.marginsAdded(
			{ px(2) * 1., px(2) * 1., px(2) * 1., px(2) * 1. }));
		p.setPen(pen);
		p.setBrush(Qt::NoBrush);
		if (_data.state == State::Good) {
			p.drawPolyline(QPolygonF{
				center + QPointF(-3.6, .2) * unit,
				center + QPointF(-1., 2.8) * unit,
				center + QPointF(3.8, -2.6) * unit });
		} else if (_data.state == State::Bad) {
			p.drawLine(
				center + QPointF(-2.8, -2.8) * unit,
				center + QPointF(2.8, 2.8) * unit);
			p.drawLine(
				center + QPointF(2.8, -2.8) * unit,
				center + QPointF(-2.8, 2.8) * unit);
		} else {
			p.drawLine(
				center + QPointF(0., -4.) * unit,
				center + QPointF(0., .8) * unit);
			p.drawPoint(center + QPointF(0., 4.) * unit);
		}
	}

	Data _data;
	bool _open = false;
	bool _over = false;
	bool _pressed = false;
	int _head = 0;
	Ui::Animations::Basic _spin;
	rpl::event_stream<> _clicks;

};

struct PortTask {
	QString topic;
	QString path;
	QJsonObject meta;
	std::shared_ptr<Exd::PluginPorter::Job> job;
	base::weak_ptr<Window::SessionController> controller;
	bool boxOpen = false;
	int views = 0;
	bool running = false;
	bool hidden = false;
	bool installed = false;
	int visit = 0;
	int saved = 0;
	rpl::lifetime lifetime;
};

[[nodiscard]] std::shared_ptr<PortTask> &CurrentPort() {
	static auto &result = *new std::shared_ptr<PortTask>();
	return result;
}

[[nodiscard]] rpl::variable<PortBarState> &PortBarVariable() {
	static auto &result = *new rpl::variable<PortBarState>();
	return result;
}

[[nodiscard]] QString PortTaskName(const std::shared_ptr<PortTask> &task) {
	const auto name = task->meta.value(u"name"_q).toString();
	return name.isEmpty() ? QFileInfo(task->path).completeBaseName() : name;
}

void RefreshPortBar() {
	const auto task = CurrentPort();
	if (!task || Exd::PluginPorter::Feed(task->job).empty()) {
		PortBarVariable() = PortBarState();
		return;
	}
	const auto &progress = Exd::PluginPorter::State(task->job);
	PortBarVariable() = PortBarState{
		.name = PortTaskName(task),
		.status = progress.status,
		.progress = progress.running
			? std::clamp(
				(progress.attempt - .5) / std::max(progress.attempts, 1),
				.05,
				.95)
			: 1.,
		.active = !task->hidden && (progress.running || !task->boxOpen),
		.finished = !progress.running,
		.failed = !progress.running && progress.failed,
	};
}

void ClearPort() {
	CurrentPort() = nullptr;
	RefreshPortBar();
}

[[nodiscard]] base::flat_map<QString, std::weak_ptr<PortTask>> &PortTasks() {
	static auto &result = *new base::flat_map<QString, std::weak_ptr<PortTask>>();
	return result;
}

void SavePortTopic(const std::shared_ptr<PortTask> &task) {
	const auto &feed = Exd::PluginPorter::Feed(task->job);
	const auto &progress = Exd::PluginPorter::State(task->job);
	auto data = Exd::PluginPorter::Save(task->job);
	data.insert(u"meta"_q, task->meta);
	task->saved = int(feed.size());
	Exd::AiTopicSavePort({
		.id = task->topic,
		.title = PortTaskName(task),
		.preview = progress.status,
		.icon = task->meta.value(u"icon"_q).toString(),
		.path = !progress.path.isEmpty() ? progress.path : task->path,
	}, data);
}

void WatchPort(const std::shared_ptr<PortTask> &task) {
	PortTasks()[task->topic] = task;
	task->saved = int(Exd::PluginPorter::Feed(task->job).size());
	const auto weak = std::weak_ptr<PortTask>(task);
	Exd::PluginPorter::Updates(task->job) | rpl::on_next([=] {
		const auto strong = weak.lock();
		if (!strong) {
			return;
		}
		const auto running = Exd::PluginPorter::State(strong->job).running;
		const auto changed = (std::exchange(strong->running, running)
			!= running);
		if (changed
			|| strong->saved
				!= int(Exd::PluginPorter::Feed(strong->job).size())) {
			SavePortTopic(strong);
		}
		if (changed && !running && !strong->boxOpen) {
			strong->hidden = false;
			if (const auto window = strong->controller.get()) {
				window->showToast(tr::lng_exd_port_finished_toast(
					tr::now,
					lt_name,
					PortTaskName(strong)));
			}
		}
		if (CurrentPort() == strong) {
			RefreshPortBar();
		}
	}, task->lifetime);
}

[[nodiscard]] bool ActivatePort(const std::shared_ptr<PortTask> &task) {
	const auto current = CurrentPort();
	if (current == task) {
		return true;
	} else if (current
		&& Exd::PluginPorter::State(current->job).running) {
		return false;
	}
	CurrentPort() = task;
	task->hidden = false;
	RefreshPortBar();
	return true;
}

[[nodiscard]] std::shared_ptr<PortTask> FindPort(
		not_null<Window::SessionController*> controller,
		const QString &topic) {
	const auto i = PortTasks().find(topic);
	if (i != end(PortTasks())) {
		if (auto live = i->second.lock()) {
			live->controller = base::make_weak(controller);
			return live;
		}
	}
	const auto data = Exd::AiTopicLoadPort(topic);
	const auto job = Exd::PluginPorter::Restore(data);
	if (!job) {
		return nullptr;
	}
	auto task = std::make_shared<PortTask>();
	task->topic = topic;
	task->path = data.value(u"source"_q).toString();
	task->meta = data.value(u"meta"_q).toObject();
	task->controller = base::make_weak(controller);
	task->job = job;
	WatchPort(task);
	return task;
}

void SchedulePortHide() {
	const auto task = CurrentPort();
	if (!task || !task->installed || task->boxOpen) {
		return;
	}
	const auto visit = ++task->visit;
	const auto weak = std::weak_ptr<PortTask>(task);
	base::call_delayed(15 * crl::time(1000), [=] {
		const auto strong = weak.lock();
		if (strong
			&& CurrentPort() == strong
			&& strong->visit == visit
			&& !strong->boxOpen
			&& !Exd::PluginPorter::State(strong->job).running) {
			ClearPort();
		}
	});
}

void NotePortInstalled(const QString &path) {
	const auto task = CurrentPort();
	if (task && Exd::PluginPorter::State(task->job).path == path) {
		task->installed = true;
		SchedulePortHide();
	}
}

void PortGap(not_null<Ui::VerticalLayout*> to, int height) {
	to->add(object_ptr<Ui::FixedHeightWidget>(
		to,
		style::ConvertScale(height)));
}

PortRow *AddPortRow(not_null<Ui::VerticalLayout*> to, PortRow::Data data) {
	return to->add(object_ptr<PortRow>(to, std::move(data)));
}

void AddPortText(
		not_null<Ui::VerticalLayout*> to,
		const QString &text,
		const style::FlatLabel &st,
		style::margins margins) {
	const auto label = to->add(
		object_ptr<Ui::FlatLabel>(to, text, st),
		style::margins(
			style::ConvertScale(margins.left()),
			style::ConvertScale(margins.top()),
			style::ConvertScale(margins.right()),
			style::ConvertScale(margins.bottom())));
	label->setSelectable(true);
}

void AddPortMine(not_null<Ui::VerticalLayout*> to, const QString &text) {
	const auto wrap = to->add(object_ptr<Ui::RpWidget>(to));
	const auto label = Ui::CreateChild<Ui::FlatLabel>(
		wrap,
		text,
		st::boxLabel);
	label->setSelectable(true);
	label->show();
	const auto px = [](int value) { return style::ConvertScale(value); };
	wrap->widthValue() | rpl::on_next([=](int width) {
		if (width <= 0) {
			return;
		}
		const auto limit = (width - px(20)) * 3 / 4 - px(28);
		label->resizeToWidth(std::min(label->textMaxWidth(), limit));
		label->moveToLeft(
			width - px(24) - label->width(),
			px(14),
			width);
		wrap->resize(width, label->height() + px(28));
	}, wrap->lifetime());
	wrap->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(wrap);
		p.setRenderHint(QPainter::Antialiasing);
		p.setPen(Qt::NoPen);
		p.setBrush(anim::color(
			st::windowBg->c,
			st::windowBgActive->c,
			.18));
		p.drawRoundedRect(
			label->geometry().marginsAdded(
				{ px(14), px(9), px(14), px(9) }),
			px(18),
			px(18));
	}, wrap->lifetime());
}

void AddPortShots(
		not_null<Window::SessionController*> controller,
		not_null<Ui::VerticalLayout*> to,
		const std::vector<std::pair<QString, QImage>> &shots) {
	const auto px = [](int value) { return style::ConvertScale(value); };
	const auto wrap = to->add(object_ptr<Ui::RpWidget>(to));
	const auto side = px(150);
	auto left = px(10);
	for (const auto &[title, image] : shots) {
		const auto button = Ui::CreateChild<Ui::AbstractButton>(wrap);
		const auto name = title;
		const auto full = image;
		const auto ratio = style::DevicePixelRatio();
		const auto scaled = image.scaledToWidth(
			side * ratio,
			Qt::SmoothTransformation);
		button->setGeometry(left, px(6), side, px(150));
		button->setAccessibleName(name);
		button->show();
		left += side + px(8);
		button->paintRequest() | rpl::on_next([=] {
			auto p = QPainter(button);
			p.setRenderHint(QPainter::Antialiasing);
			const auto rect = QRectF(0, 0, side, px(124));
			auto path = QPainterPath();
			path.addRoundedRect(rect, px(12), px(12));
			p.setClipPath(path);
			p.fillRect(rect, st::windowBgOver);
			auto copy = scaled;
			copy.setDevicePixelRatio(ratio);
			p.drawImage(0, 0, copy);
			p.setClipping(false);
			p.setPen(QPen(
				anim::color(st::windowBg->c, st::windowFg->c, .16),
				1.));
			p.setBrush(Qt::NoBrush);
			p.drawPath(path);
			p.setFont(st::normalFont->f);
			p.setPen(st::windowSubTextFg);
			p.drawText(
				QRect(px(4), px(128), side - px(8), px(20)),
				Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
				st::normalFont->elided(name, side - px(8)));
		}, button->lifetime());
		button->setClickedCallback([=] {
			PwShowBox(controller, Box([=](not_null<Ui::GenericBox*> box) {
				box->setTitle(rpl::single(name));
				const auto size = full.size() / ratio;
				box->setWidth(size.width() + 2 * px(22));
				const auto view = box->addRow(
					object_ptr<Ui::FixedHeightWidget>(box, size.height()),
					QMargins(px(22), 0, px(22), 0));
				view->paintRequest() | rpl::on_next([=] {
					auto p = QPainter(view);
					p.drawImage(0, 0, full);
				}, view->lifetime());
				box->addButton(tr::lng_close(), [=] { box->closeBox(); });
			}));
		});
	}
	wrap->resize(wrap->width(), px(160));
}

void ShowPortServiceBox(
	not_null<Window::SessionController*> controller,
	Fn<void()> done);

// Port result
[[nodiscard]] not_null<Ui::RoundButton*> AddPortPlugin(
		not_null<Window::SessionController*> controller,
		not_null<Ui::VerticalLayout*> to,
		const QString &path,
		Fn<void()> download = nullptr,
		const QString &label = QString()) {
	const auto px = [](int value) { return style::ConvertScale(value); };
	const auto meta = Call(u"metadata"_q, QJsonObject{
		{ u"path"_q, path },
	}).toObject();
	const auto card = to->add(
		object_ptr<Ui::RpWidget>(to),
		style::margins(px(10), px(4), px(10), px(4)));
	const auto icon = Ui::CreateChild<Ui::AbstractButton>(card);
	icon->setAttribute(Qt::WA_TransparentForMouseEvents);
	SetupPluginIcon(
		icon,
		controller,
		meta.value(u"icon"_q).toString(),
		px(72),
		0,
		[] { return Ui::Md3PlaqueBg(st::windowBg->c); });
	const auto name = Ui::CreateChild<Ui::FlatLabel>(
		card,
		meta.value(u"name"_q).toString(),
		st::exdThreatSectionTitle);
	const auto line = Ui::CreateChild<Ui::FlatLabel>(card, st::exdSubtitle);
	line->setMarkedText(MetaWithLinks(
		meta.value(u"version"_q).toString(),
		meta.value(u"author"_q).toString()));
	SetupPluginLinks(line, controller);
	const auto description = Ui::CreateChild<Ui::FlatLabel>(
		card,
		st::exdPortDescription);
	description->setMarkedText(
		WithLinks(meta.value(u"description"_q).toString()));
	SetupPluginLinks(description, controller);
	const auto small = [=](
			const style::icon &icon,
			const QString &title,
			Fn<void()> callback) {
		const auto button = Ui::CreateChild<Ui::AbstractButton>(card);
		button->resize(px(36), px(36));
		button->setAccessibleName(title);
		button->paintRequest() | rpl::on_next([=, &icon] {
			auto p = QPainter(button);
			p.setRenderHint(QPainter::Antialiasing);
			p.setPen(Qt::NoPen);
			p.setBrush(anim::color(
				st::windowBg->c,
				st::windowFg->c,
				button->isOver() ? .16 : .11));
			p.drawRoundedRect(button->rect(), px(12), px(12));
			icon.paintInCenter(p, button->rect(), st::windowFg->c);
		}, button->lifetime());
		button->setClickedCallback(std::move(callback));
		return not_null<Ui::AbstractButton*>(button);
	};
	const auto code = small(
		st::menuIconExdCode,
		tr::lng_exd_plugin_view_code(tr::now),
		[=] { ShowSourceBox(controller, path); });
	const auto folder = small(
		st::menuIconShowInFolder,
		tr::lng_context_show_in_folder(tr::now),
		[=] { File::ShowInFolder(path); });
	const auto extra = download
		? small(
			st::menuIconDownload,
			tr::lng_exd_port_open_plugin(tr::now),
			download).get()
		: nullptr;
	const auto install = Ui::CreateChild<Ui::RoundButton>(
		card,
		rpl::single(label.isEmpty()
			? tr::lng_exd_port_open_plugin(tr::now)
			: label),
		st::defaultActiveButton);
	install->setFullRadius(true);
	install->setTextTransform(Ui::RoundButtonTextTransform::NoTransform);
	rpl::combine(
		card->widthValue(),
		install->widthValue()
	) | rpl::on_next([=](int width, int) {
		if (width <= 0) {
			return;
		}
		const auto pad = px(16);
		const auto left = pad + px(72) + px(16);
		const auto actions = (extra ? 3 : 2) * px(44) - px(8);
		icon->moveToLeft(pad, pad, width);
		folder->moveToRight(pad, pad, width);
		code->moveToRight(pad + px(44), pad, width);
		if (extra) {
			extra->moveToRight(pad + px(88), pad, width);
		}
		const auto textWidth = std::max(
			width - left - pad - actions - px(12),
			px(40));
		name->resizeToWidth(textWidth);
		name->moveToLeft(left, pad, width);
		line->resizeToWidth(textWidth);
		line->moveToLeft(left, name->y() + name->height() + px(2), width);
		const auto top = line->y() + line->height() + px(8);
		const auto narrow = (width < px(440));
		description->resizeToWidth(std::max(
			width - left - pad - (narrow ? 0 : (install->width() + px(16))),
			px(40)));
		description->moveToLeft(left, top, width);
		const auto text = top + description->height();
		const auto button = narrow
			? (text + px(12))
			: std::max(
				text - install->height(),
				pad + px(36) + px(12));
		install->moveToRight(pad, button, width);
		const auto height = std::max({
			pad + px(72),
			text,
			button + install->height() }) + pad;
		if (card->height() != height) {
			card->resize(width, height);
		}
	}, card->lifetime());
	card->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(card);
		p.setRenderHint(QPainter::Antialiasing);
		p.setPen(Qt::NoPen);
		p.setBrush(Ui::Md3PlaqueBg(st::windowBg->c));
		p.drawRoundedRect(card->rect(), px(18), px(18));
	}, card->lifetime());
	card->showChildren();
	return install;
}

[[nodiscard]] bool PortEventIsRow(const Exd::PluginPorter::Event &event) {
	using Type = Exd::PluginPorter::Event::Type;
	return (event.type == Type::Thoughts) || (event.type == Type::Row);
}

[[nodiscard]] PortRow::Data PortEventData(
		const Exd::PluginPorter::Event &event) {
	using Type = Exd::PluginPorter::Event::Type;
	using State = Exd::PluginPorter::Event::State;
	return {
		.state = event.state,
		.title = event.title,
		.about = event.about,
		.value = event.value,
		.body = event.body,
		.icon = (event.type == Type::Thoughts
			&& event.state == State::Plain)
			? &st::menuIconInfo
			: nullptr,
		.open = (event.type == Type::Thoughts)
			&& !event.body.isEmpty(),
	};
}

PortRow *FillPortEvent(
		not_null<Window::SessionController*> controller,
		not_null<Ui::VerticalLayout*> to,
		const std::shared_ptr<PortTask> &task,
		const Exd::PluginPorter::Event &event,
		Fn<void()> close,
		Fn<void()> refresh) {
	using Type = Exd::PluginPorter::Event::Type;
	using State = Exd::PluginPorter::Event::State;
	switch (event.type) {
	case Type::User:
		AddPortMine(to, event.body);
		break;
	case Type::Say:
		AddPortText(to, event.body, st::boxLabel, { 24, 8, 24, 8 });
		break;
	case Type::Note:
		if (!event.body.isEmpty()) {
			AddPortText(to, event.body, st::exdSubtitle, { 24, 6, 24, 8 });
		}
		break;
	case Type::Thoughts:
	case Type::Row:
	{
		PortGap(to, 4);
		const auto row = AddPortRow(to, PortEventData(event));
		PortGap(to, 4);
		return row;
	}
	case Type::Check: {
		PortGap(to, 4);
		const auto opened = !event.rows.isEmpty()
			&& (event.state != State::Good);
		const auto head = AddPortRow(to, {
			.state = event.state,
			.title = event.title,
			.about = event.about,
			.value = event.value,
			.last = !opened,
			.link = !event.rows.isEmpty(),
		});
		const auto wrap = to->add(
			object_ptr<Ui::SlideWrap<Ui::VerticalLayout>>(
				to,
				object_ptr<Ui::VerticalLayout>(to)));
		wrap->toggle(opened, anim::type::instant);
		head->clicks() | rpl::on_next([=] {
			wrap->toggle(!wrap->toggled(), anim::type::normal);
			head->setLast(!wrap->toggled());
		}, head->lifetime());
		for (auto i = 0; i != event.rows.size(); ++i) {
			const auto row = event.rows[i].toObject();
			AddPortRow(wrap->entity(), {
				.state = State(row.value(u"state"_q).toInt()),
				.title = row.value(u"title"_q).toString(),
				.about = row.value(u"about"_q).toString(),
				.value = row.value(u"value"_q).toString(),
				.first = false,
				.last = (i + 1 == event.rows.size()),
			});
		}
		if (!event.shots.empty()) {
			AddPortShots(controller, to, event.shots);
		}
		PortGap(to, 4);
	} break;
	case Type::Report: {
		const auto report = event.rows.at(0).toObject();
		struct Part {
			QString key;
			QString title;
			State state;
			const style::icon *icon = nullptr;
		};
		auto rows = std::vector<PortRow::Data>();
		for (const auto &part : {
				Part{ u"kept"_q, tr::lng_exd_port_kept(tr::now), State::Good },
				Part{ u"changed"_q, tr::lng_exd_port_changed(tr::now), State::Plain, &st::menuIconEdit },
				Part{ u"dropped"_q, tr::lng_exd_port_dropped(tr::now), State::Warning } }) {
			const auto list = report.value(part.key).toArray();
			if (list.isEmpty()) {
				continue;
			}
			auto lines = QStringList();
			for (const auto &line : list) {
				lines.push_back(line.toString());
			}
			rows.push_back({
				.state = part.state,
				.title = part.title,
				.value = QString::number(lines.size()),
				.body = lines.join('\n'),
				.icon = part.icon,
			});
		}
		PortGap(to, 4);
		for (auto i = 0; i != int(rows.size()); ++i) {
			rows[i].first = !i;
			rows[i].last = (i + 1 == int(rows.size()));
			AddPortRow(to, rows[i]);
		}
		PortGap(to, 4);
	} break;
	case Type::Actions: {
		const auto install = AddPortPlugin(
			controller,
			to,
			Exd::PluginPorter::State(task->job).path);
		const auto trusted = Call(u"is_trusted"_q, QJsonObject{
			{ u"path"_q, task->path },
		}).toBool();
		install->setClickedCallback([=] {
			const auto target = Exd::PluginPorter::State(task->job).path;
			if (target.isEmpty()) {
				return;
			}
			if (trusted) {
				Call(u"trust"_q, QJsonObject{ { u"path"_q, target } });
			}
			const auto weak = base::make_weak(controller);
			close();
			crl::on_main([=] {
				if (const auto strong = weak.get()) {
					ShowInstallBox(strong, target, false);
				}
			});
		});
	} break;
	}
	return nullptr;
}

// Port modes
[[nodiscard]] QString PortModeName(Exd::PluginPorter::Mode mode) {
	using Mode = Exd::PluginPorter::Mode;
	return (mode == Mode::Deep)
		? tr::lng_exd_port_mode_deep(tr::now)
		: (mode == Mode::Code)
		? tr::lng_exd_port_mode_code(tr::now)
		: tr::lng_exd_port_mode_none(tr::now);
}

void ShowPortModeConfirm(
		not_null<Window::SessionController*> controller,
		Exd::PluginPorter::Mode mode,
		Fn<void()> done) {
	const auto code = (mode == Exd::PluginPorter::Mode::Code);
	PwShowBox(controller, Box([=](not_null<Ui::GenericBox*> box) {
		struct State {
			rpl::variable<int> left;
			base::Timer timer;
		};
		const auto state = box->lifetime().make_state<State>();
		state->left = code ? 30 : 60;
		box->setTitle(code
			? tr::lng_exd_port_mode_code_warning()
			: tr::lng_exd_port_mode_none_warning());
		box->addRow(object_ptr<Ui::FlatLabel>(
			box,
			code
				? tr::lng_exd_port_mode_code_text()
				: tr::lng_exd_port_mode_none_text(),
			st::boxLabel));
		box->addButton(tr::lng_exd_port_mode_keep(), [=] { box->closeBox(); });
		const auto off = box->addLeftButton(
			state->left.value() | rpl::map([](int left) {
				return left
					? tr::lng_exd_port_mode_wait(
						tr::now,
						lt_seconds,
						QString::number(left))
					: tr::lng_exd_port_mode_off(tr::now);
			}),
			[=] {
				if (!state->left.current()) {
					Exd::PluginPorter::SetMode(mode);
					done();
					box->closeBox();
				}
			},
			st::attentionBoxButton);
		state->left.value() | rpl::on_next([=](int left) {
			off->setDisabled(left > 0);
			off->setAttribute(Qt::WA_TransparentForMouseEvents, left > 0);
			off->setTextFgOverride(left
				? std::make_optional(st::windowSubTextFg->c)
				: std::nullopt);
		}, off->lifetime());
		state->timer.setCallback([=] {
			const auto left = std::max(state->left.current() - 1, 0);
			state->left = left;
			if (!left) {
				state->timer.cancel();
			}
		});
		state->timer.callEach(1000);
	}));
}

void ShowPortModeBox(
		not_null<Window::SessionController*> controller,
		Fn<void()> done) {
	using Mode = Exd::PluginPorter::Mode;
	PwShowBox(controller, Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(tr::lng_exd_port_mode_title());
		const auto current = Exd::PluginPorter::CurrentMode();
		const auto list = box->verticalLayout();
		const auto modes = std::array{ Mode::Deep, Mode::Code, Mode::None };
		for (auto i = 0; i != 3; ++i) {
			const auto mode = modes[i];
			const auto row = AddPortRow(list, {
				.state = (mode == current)
					? PortRow::State::Good
					: PortRow::State::Plain,
				.title = PortModeName(mode),
				.about = (mode == Mode::Deep)
					? tr::lng_exd_port_mode_deep_about(tr::now)
					: (mode == Mode::Code)
					? tr::lng_exd_port_mode_code_about(tr::now)
					: tr::lng_exd_port_mode_none_about(tr::now),
				.first = !i,
				.last = (i == 2),
				.link = true,
				.indent = true,
			});
			row->clicks() | rpl::on_next([=] {
				if (mode == Mode::Deep) {
					Exd::PluginPorter::SetMode(mode);
					done();
				} else if (mode != current) {
					ShowPortModeConfirm(controller, mode, done);
				}
				box->closeBox();
			}, row->lifetime());
		}
		box->addButton(tr::lng_close(), [=] { box->closeBox(); });
	}));
}

void ShowPortServiceBox(
		not_null<Window::SessionController*> controller,
		Fn<void()> done) {
	PwShowBox(controller, Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(tr::lng_exd_port_setup_service());
		const auto service = style::Md3Grouped()
			? box->addRow(object_ptr<Ui::VerticalLayout>(box), QMargins(
				style::ConvertScale(6), 0, style::ConvertScale(6), 0))
			: AddCard(box).get();
		const auto &rowStyle = style::Md3Grouped()
			? st::settingsButtonNoIcon
			: st::exdCardSettingsButton;
		const auto provider = std::make_shared<rpl::variable<int>>(
			std::max(Int(u"port_llm_provider"_q), 0));
		const auto model = std::make_shared<rpl::variable<QString>>(
			String(u"port_llm_model"_q));
		const auto key = std::make_shared<rpl::variable<QString>>(
			String(u"port_llm_key"_q));
		const auto endpoint = std::make_shared<rpl::variable<QString>>(
			String(u"port_llm_endpoint"_q));
		const auto editEndpoint = [=] {
			ShowInput(
				controller,
				tr::lng_exd_port_endpoint(tr::now),
				endpoint->current(),
				false,
				[=](QString value) { *endpoint = value; },
				tr::lng_exd_port_endpoint_placeholder(tr::now));
		};
		auto options = std::vector<QString>();
		for (auto i = 1; i < Exd::PluginPorter::ProvidersCount(); ++i) {
			options.push_back(PortServiceName(i));
		}
		const auto serviceButton = Settings::AddButtonWithLabel(
			service,
			tr::lng_exd_port_setup_provider(),
			provider->value() | rpl::map([](int value) {
				return value ? PortServiceName(value) : tr::lng_exd_port_provider_none(tr::now);
			}),
			rowStyle);
		serviceButton->setClickedCallback([=] {
			PwShowBox(controller, Box([=](not_null<Ui::GenericBox*> inner) {
				SingleChoiceBox(inner, {
					.title = tr::lng_exd_port_setup_provider(),
					.options = options,
					.initialSelection = std::max(provider->current() - 1, 0),
					.callback = [=](int value) {
						if (provider->current() != value + 1) {
							*provider = value + 1;
							*model = QString();
							*endpoint = QString();
						}
					},
				});
			}));
		});
		const auto modelButton = Settings::AddButtonWithLabel(
			service,
			tr::lng_exd_port_setup_model(),
			rpl::combine(
				provider->value(),
				model->value()
			) | rpl::map([](int value, const QString &name) {
				const auto fallback = Exd::PluginPorter::DefaultModel(value);
				return !name.isEmpty()
					? name
					: !fallback.isEmpty()
					? fallback
					: tr::lng_exd_port_setup_model_none(tr::now);
			}),
			rowStyle);
		modelButton->setClickedCallback([=] {
			const auto current = model->current().isEmpty()
				? Exd::PluginPorter::DefaultModel(provider->current())
				: model->current();
			ShowInput(
				controller,
				tr::lng_exd_port_setup_model(tr::now),
				current,
				false,
				[=](QString value) { *model = value; });
		});
		const auto endpointButton = Settings::AddButtonWithLabel(
			service,
			tr::lng_exd_port_endpoint(),
			rpl::combine(
				provider->value(),
				endpoint->value()
			) | rpl::map([](int value, const QString &text) {
				return !text.isEmpty()
					? text
					: Exd::PluginPorter::EndpointRequired(value)
					? tr::lng_exd_port_setup_key_empty(tr::now)
					: tr::lng_exd_guard_llm_model_default(tr::now);
			}),
			rowStyle);
		endpointButton->setClickedCallback(editEndpoint);
		const auto keyButton = Settings::AddButtonWithLabel(
			service,
			tr::lng_exd_port_setup_key(),
			rpl::combine(
				provider->value(),
				key->value()
			) | rpl::map([](int value, const QString &text) {
				return (value > 0
					&& text.isEmpty()
					&& Exd::PluginPorter::ProviderLocal(value))
					? tr::lng_exd_port_setup_key_local(tr::now)
					: text.isEmpty()
					? tr::lng_exd_port_setup_key_empty(tr::now)
					: tr::lng_exd_port_setup_key_set(tr::now);
			}),
			rowStyle);
		keyButton->setClickedCallback([=] {
			ShowInput(
				controller,
				tr::lng_exd_port_setup_key(tr::now),
				key->current(),
				false,
				[=](QString value) { *key = value; });
		});
		box->addRow(
			object_ptr<Ui::FlatLabel>(
				box,
				tr::lng_exd_port_setup_about(),
				st::exdSubtitle),
			QMargins(
				style::ConvertScale(24),
				style::ConvertScale(10),
				style::ConvertScale(24),
				style::ConvertScale(4)));
		box->addButton(tr::lng_exd_port_save(), [=] {
			const auto address = endpoint->current().trimmed();
			if (address.isEmpty()
				&& Exd::PluginPorter::EndpointRequired(provider->current())) {
				editEndpoint();
				return;
			}
			auto &config = Config::Instance();
			config.setInt(u"port_llm_provider"_q, provider->current());
			config.setString(u"port_llm_endpoint"_q, address);
			config.setString(
				u"port_llm_model"_q,
				model->current().trimmed());
			config.setString(u"port_llm_key"_q, key->current().trimmed());
			done();
			box->closeBox();
		});
		box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
	}));
}

[[nodiscard]] QString PortServiceLabel() {
	if (!Exd::PluginPorter::Configured()) {
		return tr::lng_exd_port_service_none(tr::now);
	}
	const auto info = Exd::PluginPorter::CurrentInfo();
	return PortServiceName(info.provider)
		+ (info.model.isEmpty() ? QString() : (u", "_q + info.model));
}

struct PortHost {
	not_null<Ui::RpWidget*> guard;
	not_null<Ui::VerticalLayout*> feed;
	not_null<Ui::RpWidget*> bottom;
	Fn<int()> scrollTop;
	Fn<int()> scrollHeight;
	Fn<void(int)> scrollTo;
	Fn<void(QString)> status;
	Fn<void()> close;
};

not_null<Ui::InputField*> FillPortChat(
		not_null<Window::SessionController*> controller,
		std::shared_ptr<PortTask> task,
		PortHost host) {
	namespace Porter = Exd::PluginPorter;
	struct Slot {
		Ui::VerticalLayout *widget = nullptr;
		PortRow *row = nullptr;
		int revision = 0;
	};
	struct State {
		std::vector<Slot> slots;
		Ui::VerticalLayout *intro = nullptr;
		rpl::variable<QString> mode;
		rpl::variable<QString> service;
		rpl::variable<QString> action;
		bool scrollQueued = false;
	};
	const auto px = [](int value) { return style::ConvertScale(value); };
	const auto guard = host.guard;
	const auto state = guard->lifetime().make_state<State>();
	const auto job = task->job;
	++task->views;
	++task->visit;
	task->boxOpen = true;
	task->hidden = false;
	guard->lifetime().add([=] {
		if (--task->views > 0) {
			return;
		}
		task->boxOpen = false;
		crl::on_main([=] {
			if (task->boxOpen || CurrentPort() != task) {
				return;
			} else if (Exd::PluginPorter::Feed(task->job).empty()) {
				ClearPort();
				return;
			}
			RefreshPortBar();
			SchedulePortHide();
			const auto window = task->controller.get();
			if (window && Exd::PluginPorter::State(task->job).running) {
				window->showToast(tr::lng_exd_port_background(tr::now));
			}
		});
	});

	// Feed
	const auto feed = host.feed;
	PortGap(feed, 4);
	const auto scroll = [=] {
		if (!state->scrollQueued) {
			state->scrollQueued = true;
			crl::on_main(guard, [=] {
				state->scrollQueued = false;
				host.scrollTo(std::max(feed->height() - 1, 0));
			});
		}
	};

	// Bottom
	const auto bottom = host.bottom;
	const auto field = Ui::CreateChild<Ui::InputField>(
		bottom,
		st::exdPortField,
		Ui::InputField::Mode::MultiLine,
		Porter::Feed(job).empty()
			? tr::lng_exd_port_placeholder_start()
			: tr::lng_exd_port_placeholder());
	field->setMaxLength(2000);
	field->setSubmitSettings(Ui::InputSubmitSettings::Enter);
	const auto chip = [=](rpl::producer<QString> text) {
		const auto result = Ui::CreateChild<Ui::RoundButton>(
			bottom,
			std::move(text),
			st::defaultLightButton);
		result->setFullRadius(true);
		result->setTextTransform(
			Ui::RoundButtonTextTransform::NoTransform);
		return result;
	};
	const auto mode = chip(state->mode.value());
	const auto service = chip(state->service.value());
	const auto action = Ui::CreateChild<Ui::RoundButton>(
		bottom,
		state->action.value(),
		st::defaultActiveButton);
	action->setFullRadius(true);
	action->setTextTransform(Ui::RoundButtonTextTransform::NoTransform);
	const auto place = [=] {
		const auto width = bottom->width();
		if (width <= 0) {
			return;
		}
		const auto inset = px(10);
		field->resizeToWidth(width - 2 * inset - 2 * px(10));
		field->moveToLeft(inset + px(10), px(14), width);
		const auto line = field->y() + field->height() + px(6);
		mode->moveToLeft(inset + px(8), line, width);
		service->moveToLeft(
			inset + px(8) + mode->width() + px(6),
			line,
			width);
		action->moveToRight(inset + px(8), line, width);
		const auto height = line + mode->height() + px(8) + inset;
		if (bottom->height() != height) {
			bottom->resize(width, height);
		}
		bottom->update();
	};
	rpl::merge(
		bottom->widthValue() | rpl::to_empty,
		field->heightValue() | rpl::to_empty,
		mode->widthValue() | rpl::to_empty,
		service->widthValue() | rpl::to_empty,
		action->widthValue() | rpl::to_empty
	) | rpl::on_next(place, bottom->lifetime());
	bottom->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(bottom);
		p.setRenderHint(QPainter::Antialiasing);
		p.setPen(Qt::NoPen);
		p.setBrush(Ui::Md3PlaqueBg(st::windowBg->c));
		p.drawRoundedRect(
			bottom->rect().marginsRemoved(
				{ px(10), px(6), px(10), px(10) }),
			px(22),
			px(22));
	}, bottom->lifetime());

	// State
	const auto labels = [=] {
		state->mode = PortModeName(Porter::CurrentMode());
		state->service = PortServiceLabel();
	};
	labels();
	const auto close = host.close;
	const auto refresh = std::make_shared<Fn<void()>>();
	*refresh = [=] {
		const auto &events = Porter::Feed(job);
		const auto &progress = Porter::State(job);
		host.status(progress.status);
		state->action = progress.running
			? tr::lng_exd_port_stop(tr::now)
			: events.empty()
			? tr::lng_exd_port_start(tr::now)
			: tr::lng_exd_port_send(tr::now);
		field->setEnabled(!progress.running);
		mode->setDisabled(progress.running);
		service->setDisabled(progress.running);
		if (state->intro && !events.empty()) {
			delete base::take(state->intro);
			field->setPlaceholder(tr::lng_exd_port_placeholder());
		}
		const auto was = host.scrollTop();
		const auto height = feed->height();
		const auto atBottom = (was + host.scrollHeight() + px(2)
			>= height);
		auto changed = false;
		for (auto i = 0; i != int(events.size()); ++i) {
			if (i == int(state->slots.size())) {
				state->slots.push_back({
					.widget = feed->add(
						object_ptr<Ui::VerticalLayout>(feed)),
				});
			}
			auto &slot = state->slots[i];
			if (slot.revision == events[i].revision) {
				continue;
			}
			slot.revision = events[i].revision;
			changed = true;
			if (slot.row && PortEventIsRow(events[i])) {
				slot.row->setData(PortEventData(events[i]));
				continue;
			}
			slot.row = nullptr;
			slot.widget->clear();
			slot.row = FillPortEvent(
				controller,
				slot.widget,
				task,
				events[i],
				close,
				labels);
			slot.widget->resizeToWidth(feed->width());
		}
		if (changed && atBottom && feed->height() != height) {
			scroll();
		} else if (changed && host.scrollTop() != was) {
			host.scrollTo(was);
		}
	};

	// Intro
	if (Porter::Feed(job).empty()) {
		const auto intro = feed->add(
			object_ptr<Ui::VerticalLayout>(feed));
		state->intro = intro;
		const auto &prepared = Porter::Prepared(job);
		const auto hints = prepared.value(u"hints"_q).toArray();
		auto lines = QStringList();
		for (const auto &hint : hints) {
			lines.push_back(hint.toString());
		}
		AddPortText(
			intro,
			tr::lng_exd_port_before(tr::now),
			st::exdThreatSectionTitle,
			{ 24, 8, 24, 8 });
		AddPortRow(intro, {
			.title = tr::lng_exd_port_source(tr::now),
			.value = tr::lng_exd_port_source_lines(
				tr::now,
				lt_value,
				QString::number(prepared.value(u"lines"_q).toInt())),
			.icon = &st::menuIconExdCode,
			.last = false,
		});
		AddPortRow(intro, {
			.state = PortRow::State::Good,
			.title = tr::lng_exd_port_one_file(tr::now),
			.about = tr::lng_exd_port_one_file_about(tr::now),
			.first = false,
			.last = lines.isEmpty(),
		});
		if (!lines.isEmpty()) {
			AddPortRow(intro, {
				.state = PortRow::State::Warning,
				.title = tr::lng_exd_port_attention(tr::now),
				.value = QString::number(lines.size()),
				.body = lines.join('\n'),
				.first = false,
			});
		}
		AddPortText(
			intro,
			tr::lng_exd_port_request_note(
				tr::now,
				lt_value,
				QString::number(std::max(
					prepared.value(u"size"_q).toInt() / 3500,
					1))),
			st::exdSubtitle,
			{ 24, 12, 24, 8 });
	}

	// Actions
	const auto send = [=] {
		if (!ActivatePort(task)) {
			controller->showToast(tr::lng_exd_port_busy(tr::now));
			return;
		}
		const auto text = field->getLastText();
		field->clear();
		Porter::Send(job, text);
		scroll();
	};
	const auto submit = [=] {
		if (Porter::State(job).running) {
			Porter::Stop(job);
			return;
		}
		if (!Porter::Configured()) {
			ShowPortServiceBox(controller, crl::guard(guard, labels));
			return;
		}
		const auto first = Porter::Feed(job).empty();
		if (!first && field->getLastText().trimmed().isEmpty()) {
			field->setFocusFast();
			return;
		}
		if (first
			&& Porter::CurrentMode() == Porter::Mode::Deep
			&& !Bool(u"port_check_seen"_q)) {
			PwShowBox(controller, Ui::MakeConfirmBox({
				.text = tr::lng_exd_port_deep_intro(),
				.confirmed = crl::guard(guard, [=](Fn<void()> hide) {
					Config::Instance().setBool(
						u"port_check_seen"_q,
						true);
					hide();
					send();
				}),
				.confirmText = tr::lng_exd_port_start(),
				.title = tr::lng_exd_port_mode_deep(),
			}));
			return;
		}
		send();
	};
	action->setClickedCallback(submit);
	field->submits() | rpl::on_next(submit, field->lifetime());
	mode->setClickedCallback([=] {
		ShowPortModeBox(controller, crl::guard(guard, labels));
	});
	service->setClickedCallback([=] {
		ShowPortServiceBox(controller, crl::guard(guard, labels));
	});
	Porter::Updates(job) | rpl::on_next([=] {
		(*refresh)();
	}, guard->lifetime());
	(*refresh)();
	RefreshPortBar();
	return field;
}

void ShowPortTaskBox(
		not_null<Window::SessionController*> controller,
		const std::shared_ptr<PortTask> &task) {
	PwShowBox(controller, Box([=](not_null<Ui::GenericBox*> box) {
		const auto px = [](int value) { return style::ConvertScale(value); };
		const auto root = WideBox::SetupRoot(box, PwOuter(controller));
		Exd::Widgets::Protect(box);

		// Top
		const auto top = Ui::CreateChild<Ui::RpWidget>(root.get());
		const auto icon = Ui::CreateChild<Ui::AbstractButton>(top);
		SetupPluginIcon(
			icon,
			controller,
			task->meta.value(u"icon"_q).toString(),
			px(44),
			px(18));
		icon->setAttribute(Qt::WA_TransparentForMouseEvents);
		const auto name = Ui::CreateChild<Ui::FlatLabel>(
			top,
			PortTaskName(task),
			st::exdThreatSectionTitle);
		const auto status = Ui::CreateChild<Ui::FlatLabel>(
			top,
			QString(),
			st::exdSubtitle);
		const auto closing = Ui::CreateChild<Ui::IconButton>(
			top,
			st::boxTitleClose);
		closing->setAccessibleName(tr::lng_close(tr::now));
		closing->setClickedCallback([=] { box->closeBox(); });
		top->widthValue() | rpl::on_next([=](int width) {
			if (width <= 0) {
				return;
			}
			const auto left = px(20) + px(44) + px(16);
			const auto inner = width - left - closing->width() - px(16);
			icon->moveToLeft(px(20), px(14), width);
			name->resizeToWidth(inner);
			status->resizeToWidth(inner);
			name->moveToLeft(left, px(16), width);
			status->moveToLeft(left, px(38), width);
			closing->moveToRight(px(8), px(8), width);
		}, top->lifetime());

		// Chat
		auto view = CreatePortView(
			root,
			controller,
			task->topic,
			crl::guard(status, [=](QString text) { status->setText(text); }),
			crl::guard(box, [=] { box->closeBox(); }));
		const auto chat = view.release();
		if (!chat) {
			return;
		}
		root->sizeValue() | rpl::on_next([=](QSize size) {
			const auto header = px(72);
			top->setGeometry(0, 0, size.width(), header);
			chat->setGeometry(
				0,
				header,
				size.width(),
				std::max(size.height() - header, 0));
		}, root->lifetime());
		top->show();
		chat->show();
		box->setFocusCallback([=] { chat->setFocus(); });
	}));
}

void OpenPort(
		not_null<Window::SessionController*> controller,
		const std::shared_ptr<PortTask> &task) {
	if (PwOpenPort) {
		PwOpenPort(task->topic);
		return;
	}
	ShowPortTaskBox(controller, task);
}

} // namespace

rpl::producer<PortBarState> PortBarValue() {
	return PortBarVariable().value();
}

[[nodiscard]] QFileInfoList PortedFiles() {
	return QDir(cWorkingDir() + u"tdata/plugins/ai_ports"_q).entryInfoList(
		{ u"*.plugin"_q },
		QDir::Files,
		QDir::Time);
}

void FillPortedPlugins(
		not_null<Ui::VerticalLayout*> list,
		not_null<Window::SessionController*> controller) {
	const auto files = PortedFiles();
	auto known = base::flat_set<QString>();
	for (const auto &file : files) {
		known.emplace(file.absoluteFilePath());
	}
	auto count = 0;
	const auto weak = base::make_weak(controller);
	for (const auto &topic : Exd::AiTopics()) {
		const auto path = topic.port
			? QFileInfo(topic.path).absoluteFilePath()
			: QString();
		if (path.isEmpty()
			|| known.contains(path)
			|| !QFileInfo::exists(path)) {
			continue;
		}
		++count;
		const auto id = topic.id;
		AddPortPlugin(
			controller,
			list,
			path,
			nullptr,
			tr::lng_exd_port_open_chat(tr::now)
		)->setClickedCallback([=] {
			const auto strong = weak.get();
			if (const auto task = strong ? FindPort(strong, id) : nullptr) {
				OpenPort(strong, task);
			}
		});
	}
	for (const auto &file : files) {
		++count;
		const auto path = file.absoluteFilePath();
		AddPortPlugin(
			controller,
			list,
			path,
			[=] {
				if (const auto strong = weak.get()) {
					ShowInstallBox(strong, path, false);
				}
			},
			tr::lng_exd_port_open_chat(tr::now)
		)->setClickedCallback([=] {
			if (const auto strong = weak.get()) {
				OpenPortChat(strong, path);
			}
		});
	}
	if (!count) {
		AddPortText(
			list,
			tr::lng_exd_port_list_empty(tr::now),
			st::exdSubtitle,
			{ 24, 8, 24, 8 });
	}
}

void ShowPortedPlugins(not_null<Window::SessionController*> controller) {
	if (PwOpenPort) {
		PwOpenPort(QString());
		return;
	}
	qApp->setProperty("exd_open_ports", true);
	ShowPluginsWindow(controller);
}

void OpenPortChat(
		not_null<Window::SessionController*> controller,
		const QString &path) {
	if (const auto current = CurrentPort()
		; current && Exd::PluginPorter::State(current->job).path == path) {
		OpenPort(controller, current);
		return;
	}
	const auto known = Exd::AiTopicByPath(path);
	if (!known.isEmpty()) {
		if (const auto task = FindPort(controller, known)) {
			OpenPort(controller, task);
			return;
		}
	}
	const auto prepared = Call(u"port_prepare"_q, QJsonObject{
		{ u"path"_q, path },
		{ u"language"_q, Lang::GetInstance().name() },
		{ u"again"_q, true },
	}).toObject();
	const auto error = prepared.value(u"error"_q).toString();
	if (prepared.isEmpty() || !error.isEmpty()) {
		controller->showToast((error == u"size"_q)
			? tr::lng_exd_port_error_size(tr::now)
			: tr::lng_exd_plugins_bad_file(tr::now));
		return;
	}
	auto task = std::make_shared<PortTask>();
	task->topic = Exd::AiTopicNewPort();
	task->path = path;
	task->meta = Call(u"metadata"_q, QJsonObject{
		{ u"path"_q, path },
	}).toObject();
	task->controller = base::make_weak(controller);
	task->job = Exd::PluginPorter::Create(path, prepared);
	WatchPort(task);
	Exd::PluginPorter::Greet(
		task->job,
		tr::lng_exd_port_no_history(tr::now),
		path);
	OpenPort(controller, task);
}

object_ptr<Ui::RpWidget> CreatePortView(
		QWidget *parent,
		not_null<Window::SessionController*> controller,
		const QString &topic,
		Fn<void(QString)> status,
		Fn<void()> close) {
	const auto task = FindPort(controller, topic);
	if (!task) {
		return nullptr;
	}
	auto result = object_ptr<Ui::RpWidget>(parent);
	const auto raw = result.data();
	const auto scroll = Ui::CreateChild<Ui::ScrollArea>(raw, st::boxScroll);
	const auto column = scroll->setOwnedWidget(
		object_ptr<Ui::VerticalLayout>(scroll));
	const auto filler = column->add(
		object_ptr<Ui::FixedHeightWidget>(column, 0));
	const auto feed = column->add(object_ptr<Ui::VerticalLayout>(column));
	rpl::combine(
		scroll->heightValue(),
		feed->heightValue()
	) | rpl::on_next([=](int height, int content) {
		filler->resize(filler->width(), std::max(height - content, 0));
	}, raw->lifetime());
	const auto bottom = Ui::CreateChild<Ui::RpWidget>(raw);
	const auto field = FillPortChat(controller, task, {
		.guard = raw,
		.feed = feed,
		.bottom = bottom,
		.scrollTop = [=] { return scroll->scrollTop(); },
		.scrollHeight = [=] { return scroll->height(); },
		.scrollTo = [=](int top) { scroll->scrollToY(top); },
		.status = std::move(status),
		.close = close ? std::move(close) : Fn<void()>([] {}),
	});
	rpl::combine(
		raw->sizeValue(),
		bottom->heightValue()
	) | rpl::on_next([=](QSize size, int) {
		if (size.width() <= 0) {
			return;
		}
		const auto limit = style::ConvertScale(760);
		const auto width = std::min(size.width(), limit);
		const auto left = (size.width() - width) / 2;
		bottom->resizeToWidth(width);
		bottom->moveToLeft(
			left,
			size.height() - bottom->height(),
			size.width());
		const auto was = scroll->scrollTop();
		const auto end = (was >= scroll->scrollTopMax());
		scroll->setGeometry(
			left,
			0,
			width,
			std::max(size.height() - bottom->height(), 0));
		column->resizeToWidth(width);
		scroll->scrollToY(end ? scroll->scrollTopMax() : was);
	}, raw->lifetime());
	raw->setFocusProxy(field->rawTextEdit());
	bottom->show();
	scroll->show();
	crl::on_main(raw, [=] {
		scroll->scrollToY(scroll->scrollTopMax());
	});
	return result;
}

void StopPortTopic(const QString &topic) {
	const auto i = PortTasks().find(topic);
	if (i == end(PortTasks())) {
		return;
	}
	if (const auto task = i->second.lock()) {
		task->lifetime.destroy();
		Exd::PluginPorter::Stop(task->job);
		if (CurrentPort() == task) {
			ClearPort();
		}
	}
	PortTasks().remove(topic);
}

void SetupTopicIcon(
		not_null<Ui::AbstractButton*> widget,
		not_null<Window::SessionController*> controller,
		const QString &icon,
		int size) {
	SetupPluginIcon(widget, controller, icon, size, 0);
}

void HidePortTask() {
	if (const auto task = CurrentPort()) {
		if (Exd::PluginPorter::State(task->job).running) {
			task->hidden = true;
			RefreshPortBar();
		} else {
			ClearPort();
		}
	}
}

void OpenPortTask(not_null<Window::SessionController*> controller) {
	if (const auto task = CurrentPort()) {
		OpenPort(controller, task);
	}
}

void ShowPortSetupBox(
		not_null<Window::SessionController*> controller,
		const QString &path) {
	if (const auto task = CurrentPort()) {
		if (task->path == path || Exd::PluginPorter::State(task->job).running) {
			if (task->path != path) {
				controller->showToast(tr::lng_exd_port_busy(tr::now));
			}
			OpenPort(controller, task);
			return;
		}
		ClearPort();
	}
	const auto known = Exd::AiTopicByPath(path);
	if (!known.isEmpty()) {
		const auto task = FindPort(controller, known);
		if (task && !Exd::PluginPorter::Feed(task->job).empty()) {
			OpenPort(controller, task);
			return;
		}
		StopPortTopic(known);
		Exd::AiTopicRemove(known);
	}
	const auto prepared = Call(u"port_prepare"_q, QJsonObject{
		{ u"path"_q, path },
		{ u"language"_q, Lang::GetInstance().name() },
	}).toObject();
	const auto error = prepared.value(u"error"_q).toString();
	if (prepared.isEmpty() || !error.isEmpty()) {
		controller->showToast((error == u"format"_q)
			? tr::lng_exd_port_error_format(tr::now)
			: (error == u"size"_q)
			? tr::lng_exd_port_error_size(tr::now)
			: tr::lng_exd_plugins_bad_file(tr::now));
		return;
	}
	auto task = std::make_shared<PortTask>();
	task->topic = Exd::AiTopicNewPort();
	task->path = path;
	task->meta = Call(u"metadata"_q, QJsonObject{
		{ u"path"_q, path },
	}).toObject();
	task->controller = base::make_weak(controller);
	task->job = Exd::PluginPorter::Create(path, prepared);
	WatchPort(task);
	SavePortTopic(task);
	CurrentPort() = task;
	OpenPort(controller, task);
}

void ShowPermissionAlert(
		not_null<Window::SessionController*> controller,
		const QJsonObject &data,
		Fn<void(QJsonValue)> answer) {
	const auto extra = data.value(u"exd"_q).toObject();
	const auto kind = extra.value(u"kind"_q).toString();
	const auto net = (kind == u"net"_q)
		|| (kind == u"lan"_q)
		|| (kind == u"udp"_q);
	const auto leak = (kind == u"leak"_q);
	const auto process = (kind == u"process"_q);
	const auto perm = (kind == u"perm"_q);
	const auto system = process || perm || (kind == u"native"_q);
	const auto plugin = extra.value(u"plugin"_q).toString();
	const auto target = extra.value(u"target"_q).toString();
	const auto leakCategory = target.section('|', 0, 0);
	const auto leakTarget = target.section('|', 1);
	const auto full = data.value(u"message"_q).toString();
	const auto separator = full.indexOf(QChar(0x1F));
	const auto code = (separator >= 0) ? full.mid(separator + 1) : QString();
	const auto message = leak
		? tr::lng_exd_perm_leak_text(tr::now, lt_target, leakTarget)
		: (separator >= 0)
		? full.left(separator)
		: full;
	auto meta = QJsonObject();
	for (const auto &entry : Call(u"list"_q).toArray()) {
		const auto info = entry.toObject();
		if (info.value(u"id"_q).toString() == plugin) {
			meta = info;
			break;
		}
	}
	if (meta.value(u"name"_q).toString().isEmpty()) {
		meta.insert(u"name"_q, plugin);
	}
	auto ordered = std::vector<std::pair<int, QString>>();
	const auto buttons = data.value(u"buttons"_q).toArray();
	for (const auto which : { -1, -3, -4, -2 }) {
		for (const auto &value : buttons) {
			const auto entry = value.toObject();
			if (entry.value(u"which"_q).toInt() == which) {
				ordered.emplace_back(which, entry.value(u"text"_q).toString());
			}
		}
	}
	PwShowBox(controller, Box([=](not_null<Ui::GenericBox*> box) {
		const auto wide = WideBox::Setup(box, PwOuter(controller));
		Exd::Widgets::Protect(box);
		box->setProperty(
			"exdCardTarget",
			QVariant::fromValue(static_cast<QObject*>(wide.body)));
		box->setProperty(
			"exdPillTarget",
			QVariant::fromValue(static_cast<QObject*>(wide.side)));
		box->setProperty("exdPillCenter", true);
		AddSideHeader(wide.side, controller, meta);
		const auto color = [=] {
			return perm
				? st::windowActiveTextFg->c
				: (leak || system)
				? st::attentionButtonFg->c
				: net
				? st::windowActiveTextFg->c
				: st::historyPeer3UserpicBg->c;
		};
		AddColorPill(
			box,
			leak
				? tr::lng_exd_perm_request_leak(tr::now)
				: process
				? tr::lng_exd_perm_request_process(tr::now)
				: perm
				? tr::lng_exd_perm_request_perm(tr::now)
				: system
				? tr::lng_exd_perm_request_native(tr::now)
				: (kind == u"udp"_q)
				? tr::lng_exd_perm_request_udp(tr::now)
				: (kind == u"net"_q)
				? tr::lng_exd_perm_request_net(tr::now)
				: net
				? tr::lng_exd_perm_request_lan(tr::now)
				: tr::lng_exd_perm_request_files(tr::now),
			st::exdInstallPuzzle,
			color);
		const auto card = AddCard(box);
		Ui::AddSkip(card, 6);
		AddPortStep(
			card,
			leak
				? LeakCategoryTitle(leakCategory)
				: process
				? tr::lng_exd_plugin_perm_process(tr::now)
				: perm
				? PermKeyTitle(target)
				: system
				? tr::lng_exd_plugin_perm_native(tr::now)
				: (kind == u"net"_q)
				? tr::lng_exd_perm_domain(tr::now)
				: net
				? tr::lng_exd_perm_device(tr::now)
				: tr::lng_exd_perm_folder(tr::now),
			leak
				? tr::lng_exd_perm_leak_chip(tr::now)
				: tr::lng_exd_perm_chip(tr::now),
			color(),
			perm
				? QStringList{ target }
				: system
				? QStringList{ tr::lng_exd_perm_request_system_short(tr::now) }
				: QStringList{
				leak
					? leakTarget
					: net
					? (target.startsWith(u"udp:"_q) ? target.mid(4) : target)
					: QDir::toNativeSeparators(target),
			});
		Ui::AddSkip(card, 8);
		const auto details = AddCard(box);
		details->add(object_ptr<Ui::RpWidget>(details));
		details->add(
			object_ptr<Ui::FlatLabel>(
				details,
				tr::lng_exd_perm_details_title(),
				st::exdThreatTitle),
			QMargins(
				st::exdInstallCardPadding.left(),
				st::exdInstallCardPadding.left(),
				st::exdInstallCardPadding.left(),
				0));
		const auto what = details->add(
			object_ptr<Ui::FlatLabel>(
				details,
				rpl::single(message),
				st::boxLabel),
			QMargins(
				st::exdInstallCardPadding.left(),
				6,
				st::exdInstallCardPadding.left(),
				code.isEmpty() ? st::exdInstallCardPadding.left() : 0));
		what->setSelectable(true);
		if (!code.isEmpty()) {
			const auto shown = tr::lng_exd_perm_details_code(tr::now)
				+ u"\n"_q
				+ code;
			auto text = TextWithEntities{ shown };
			const auto offset = shown.size() - code.size();
			text.entities.push_back(
				EntityInText(EntityType::Pre, offset, code.size(), u"python"_q));
			const auto block = details->add(
				object_ptr<Ui::FlatLabel>(details, st::exdPluginCode),
				QMargins(
					st::exdInstallCardPadding.left(),
					8,
					st::exdInstallCardPadding.left(),
					st::exdInstallCardPadding.left()));
			block->setMarkedText(text);
			block->setSelectable(true);
		}
		wide.side->add(
			object_ptr<Ui::FlatLabel>(
				wide.side,
				tr::lng_exd_perm_request_about(),
				st::exdInstallSideVersion),
			style::margins(
				st::exdInstallVersionPadding.left(),
				style::ConvertScale(14),
				st::exdInstallVersionPadding.right(),
				style::ConvertScale(8)),
			style::al_top);
		for (auto i = 0; i != int(ordered.size()); ++i) {
			const auto which = ordered[i].first;
			WideBox::AddButton(
				wide.foot,
				rpl::single(ordered[i].second),
				(i == 0)
			)->setClickedCallback([=] {
				answer(which);
				box->closeBox();
			});
		}
		WideBox::FinishFoot(wide.foot);
		box->boxClosing() | rpl::on_next([=] {
			answer(u"dismiss"_q);
		}, box->lifetime());
	}));
}

namespace {

// Window

enum class PwSection {
	All,
	Enabled,
	Disabled,
	Errors,
	Pinned,
};

enum class PwSource {
	None,
	Trusted,
	Ported,
	Other,
};

enum class PwSort {
	Pinned,
	Name,
	Enabled,
	Date,
};

struct PwEntry {
	QJsonObject info;
	QString id;
	QString name;
	QString meta;
	QString description;
	QString error;
	QString path;
	bool enabled = false;
	bool trusted = false;
	bool desktop = false;
	bool ported = false;
	bool partial = false;
	bool settings = false;
	bool pinned = false;
	int pinIndex = -1;
	QDateTime installed;
	qint64 size = 0;
};

struct PwState {
	std::vector<PwEntry> entries;
	PwSection section = PwSection::All;
	PwSource source = PwSource::None;
	PwSort sort = PwSort::Pinned;
	bool grid = true;
	bool chipDesktop = false;
	bool chipPartial = false;
	bool chipSettings = false;
	QString query;
	QString selected;
	int page = 0;
	bool engineOpen = false;
	bool catalogOpen = false;
	bool exdCatalog = false;
	bool portsOpen = false;
	QString portTopic;
	rpl::event_stream<> changes;
};

[[nodiscard]] QColor PwMix(QColor a, QColor b, float64 ratio) {
	return anim::color(a, b, ratio);
}

[[nodiscard]] QColor PwSurface(float64 level = 0.) {
	return PwMix(st::windowBg->c, st::windowFg->c, 0.05 + level);
}

[[nodiscard]] int Px(int value) {
	return style::ConvertScale(value);
}

[[nodiscard]] QColor PwGroupFill(bool over) {
	return PwMix(st::boxBg->c, st::windowFg->c, over ? 0.09 : 0.055);
}

[[nodiscard]] QPainterPath PwGroupPath(QRectF r, bool first, bool last) {
	const auto t = first ? float64(Px(18)) : float64(Px(4));
	const auto b = last ? float64(Px(18)) : float64(Px(4));
	auto path = QPainterPath();
	path.moveTo(r.left() + t, r.top());
	path.lineTo(r.right() - t, r.top());
	path.arcTo(QRectF(r.right() - 2 * t, r.top(), 2 * t, 2 * t), 90, -90);
	path.lineTo(r.right(), r.bottom() - b);
	path.arcTo(
		QRectF(r.right() - 2 * b, r.bottom() - 2 * b, 2 * b, 2 * b),
		0,
		-90);
	path.lineTo(r.left() + b, r.bottom());
	path.arcTo(QRectF(r.left(), r.bottom() - 2 * b, 2 * b, 2 * b), 270, -90);
	path.lineTo(r.left(), r.top() + t);
	path.arcTo(QRectF(r.left(), r.top(), 2 * t, 2 * t), 180, -90);
	path.closeSubpath();
	return path;
}

[[nodiscard]] std::vector<PwEntry> PwLoad() {
	auto result = std::vector<PwEntry>();
	const auto pinned = PinnedPlugins();
	for (const auto &value : Call(u"list"_q).toArray()) {
		const auto info = value.toObject();
		auto entry = PwEntry();
		entry.info = info;
		entry.id = info.value(u"id"_q).toString();
		entry.name = info.value(u"name"_q).toString();
		entry.meta = Subtitle(info);
		entry.description = info.value(u"description"_q).toString();
		entry.error = info.value(u"error"_q).toString().trimmed();
		entry.path = info.value(u"path"_q).toString();
		entry.enabled = info.value(u"enabled"_q).toBool()
			&& !Exd::Bool(u"plugins_safe_mode"_q);
		entry.trusted = info.value(u"trusted"_q).toBool();
		entry.desktop = info.value(u"desktop"_q).toBool();
		entry.ported = !info.value(u"ported_from"_q).toString().isEmpty();
		entry.partial = !info.value(u"unsupported"_q).toArray().isEmpty();
		entry.settings = info.value(u"has_settings"_q).toBool();
		entry.pinIndex = pinned.indexOf(entry.id);
		entry.pinned = (entry.pinIndex >= 0);
		const auto file = QFileInfo(entry.path);
		entry.installed = file.lastModified();
		entry.size = file.size();
		result.push_back(std::move(entry));
	}
	return result;
}

[[nodiscard]] bool PwMatchSection(const PwEntry &entry, PwSection section) {
	switch (section) {
	case PwSection::All: return true;
	case PwSection::Enabled: return entry.enabled;
	case PwSection::Disabled: return !entry.enabled;
	case PwSection::Errors: return !entry.error.isEmpty();
	case PwSection::Pinned: return entry.pinned;
	}
	return true;
}

[[nodiscard]] bool PwMatchSource(const PwEntry &entry, PwSource source) {
	switch (source) {
	case PwSource::None: return true;
	case PwSource::Trusted: return entry.trusted;
	case PwSource::Ported: return entry.ported;
	case PwSource::Other: return !entry.trusted;
	}
	return true;
}

[[nodiscard]] std::vector<const PwEntry*> PwFiltered(
		const PwState &state) {
	auto result = std::vector<const PwEntry*>();
	const auto query = state.query.trimmed().toLower();
	for (const auto &entry : state.entries) {
		if (!PwMatchSection(entry, state.section)
			|| !PwMatchSource(entry, state.source)
			|| (state.chipDesktop && !entry.desktop)
			|| (state.chipPartial && !entry.partial)
			|| (state.chipSettings && !entry.settings)) {
			continue;
		}
		if (!query.isEmpty()) {
			const auto haystack = (entry.name
				+ ' '
				+ entry.meta
				+ ' '
				+ entry.description).toLower();
			if (!haystack.contains(query)) {
				continue;
			}
		}
		result.push_back(&entry);
	}
	const auto byName = [](const PwEntry *a, const PwEntry *b) {
		return a->name.compare(b->name, Qt::CaseInsensitive) < 0;
	};
	switch (state.sort) {
	case PwSort::Pinned:
		ranges::stable_sort(result, [&](const PwEntry *a, const PwEntry *b) {
			if (a->pinned != b->pinned) {
				return a->pinned;
			} else if (a->pinned) {
				return a->pinIndex < b->pinIndex;
			} else if (a->error.isEmpty() != b->error.isEmpty()) {
				return !a->error.isEmpty();
			}
			return byName(a, b);
		});
		break;
	case PwSort::Name:
		ranges::stable_sort(result, byName);
		break;
	case PwSort::Enabled:
		ranges::stable_sort(result, [&](const PwEntry *a, const PwEntry *b) {
			if (a->enabled != b->enabled) {
				return a->enabled;
			}
			return byName(a, b);
		});
		break;
	case PwSort::Date:
		ranges::stable_sort(result, [&](const PwEntry *a, const PwEntry *b) {
			return a->installed > b->installed;
		});
		break;
	}
	return result;
}

struct PwTag {
	QString text;
	QColor fg;
	QColor bg;
};

[[nodiscard]] std::vector<PwTag> PwTags(const PwEntry &entry) {
	auto result = std::vector<PwTag>();
	const auto sub = st::windowSubTextFg->c;
	const auto neutral = PwSurface(0.06);
	if (!entry.error.isEmpty()) {
		auto bg = st::attentionButtonFg->c;
		bg.setAlphaF(0.16);
		result.push_back({
			tr::lng_exd_pw_tag_error(tr::now),
			st::attentionButtonFg->c,
			bg,
		});
	}
	if (entry.desktop) {
		auto fg = QColor(0x5f, 0xbf, 0x7f);
		auto bg = fg;
		bg.setAlphaF(0.16);
		result.push_back({ tr::lng_exd_pw_tag_desktop(tr::now), fg, bg });
	}
	if (entry.ported) {
		result.push_back({ tr::lng_exd_pw_tag_ported(tr::now), sub, neutral });
	}
	if (entry.partial) {
		auto fg = QColor(0xe0, 0xa8, 0x4a);
		auto bg = fg;
		bg.setAlphaF(0.16);
		result.push_back({ tr::lng_exd_pw_tag_partial(tr::now), fg, bg });
	}
	return result;
}

int PwPaintTags(
		QPainter &p,
		const std::vector<PwTag> &tags,
		int left,
		int top,
		int right) {
	const auto &font = st::normalFont;
	const auto height = font->height + Px(4);
	const auto padding = Px(8);
	auto x = left;
	for (const auto &tag : tags) {
		const auto width = font->width(tag.text) + padding * 2;
		if (x + width > right) {
			break;
		}
		p.setPen(Qt::NoPen);
		p.setBrush(tag.bg);
		p.drawRoundedRect(
			QRect(x, top, width, height),
			height / 2.,
			height / 2.);
		p.setPen(tag.fg);
		p.setFont(font);
		p.drawText(
			QRect(x, top, width, height),
			Qt::AlignCenter,
			tag.text);
		x += width + Px(6);
	}
	return height;
}

class PwToggle final : public Ui::AbstractButton {
public:
	PwToggle(QWidget *parent, bool checked)
	: AbstractButton(parent)
	, _view(st::defaultToggle, checked, [=] { update(); }) {
		const auto size = _view.getSize();
		resize(size.width() + Px(8), size.height() + Px(8));
		setClickedCallback([=] {
			_view.setChecked(!_view.checked(), anim::type::normal);
			_changes.fire_copy(_view.checked());
		});
	}

	[[nodiscard]] rpl::producer<bool> changes() const {
		return _changes.events();
	}

private:
	void paintEvent(QPaintEvent *e) override {
		auto p = QPainter(this);
		_view.paint(p, Px(4), Px(4), width());
	}

	Ui::ToggleView _view;
	rpl::event_stream<bool> _changes;

};

class PwNavButton final : public Ui::AbstractButton {
public:
	PwNavButton(
		QWidget *parent,
		const style::icon &icon,
		QString text,
		int count,
		Fn<bool()> active)
	: AbstractButton(parent)
	, _icon(icon)
	, _text(std::move(text))
	, _count(count)
	, _active(std::move(active)) {
		resize(width(), Px(44));
	}

	void setCount(int count) {
		_count = count;
		update();
	}
	void setGroup(bool first, bool last) {
		_first = first;
		_last = last;
		update();
	}

private:
	void paintEvent(QPaintEvent *e) override {
		auto p = QPainter(this);
		auto hq = PainterHighQualityEnabler(p);
		const auto active = _active();
		const auto path = PwGroupPath(QRectF(this->rect()), _first, _last);
		p.fillPath(path, PwGroupFill(isOver() && !active));
		if (active) {
			auto bg = st::windowActiveTextFg->c;
			bg.setAlphaF(0.16);
			p.fillPath(path, bg);
		}
		const auto fg = active ? st::windowActiveTextFg->c : st::windowFg->c;
		_icon.paint(
			p,
			Px(12),
			(height() - _icon.height()) / 2,
			width(),
			active ? fg : st::menuIconColor->c);
		p.setPen(fg);
		p.setFont(st::normalFont);
		const auto textLeft = Px(12) + _icon.width() + Px(10);
		const auto count = (_count >= 0) ? QString::number(_count) : QString();
		const auto countWidth = st::normalFont->width(count);
		p.drawText(
			QRect(
				textLeft,
				0,
				width() - textLeft - countWidth - Px(24),
				height()),
			Qt::AlignVCenter | Qt::AlignLeft,
			st::normalFont->elided(
				_text,
				width() - textLeft - countWidth - Px(24)));
		p.setPen(active ? fg : st::windowSubTextFg->c);
		p.drawText(
			QRect(0, 0, width() - Px(14), height()),
			Qt::AlignVCenter | Qt::AlignRight,
			count);
	}

	const style::icon &_icon;
	QString _text;
	int _count = 0;
	Fn<bool()> _active;
	bool _first = true;
	bool _last = true;

};

class PwChip final : public Ui::AbstractButton {
public:
	PwChip(QWidget *parent, QString text, Fn<bool()> active)
	: AbstractButton(parent)
	, _text(std::move(text))
	, _active(std::move(active)) {
		resize(
			st::normalFont->width(_text) + Px(24),
			st::normalFont->height + Px(12));
	}

private:
	void paintEvent(QPaintEvent *e) override {
		auto p = QPainter(this);
		auto hq = PainterHighQualityEnabler(p);
		const auto active = _active();
		const auto rect = QRectF(this->rect()).marginsRemoved(
			{ 0.5, 0.5, 0.5, 0.5 });
		if (active) {
			p.setPen(Qt::NoPen);
			p.setBrush(PwSurface(0.1));
		} else {
			p.setPen(QPen(PwSurface(0.12), 1.));
			p.setBrush(isOver() ? PwSurface(0.02) : Qt::transparent);
		}
		p.drawRoundedRect(rect, rect.height() / 2., rect.height() / 2.);
		p.setPen(active ? st::windowFg->c : st::windowSubTextFg->c);
		p.setFont(st::normalFont);
		p.drawText(this->rect(), Qt::AlignCenter, _text);
	}

	QString _text;
	Fn<bool()> _active;

};

class PwPillButton final : public Ui::AbstractButton {
public:
	PwPillButton(
		QWidget *parent,
		rpl::producer<QString> text,
		const style::icon *icon,
		bool primary)
	: AbstractButton(parent)
	, _icon(icon)
	, _primary(primary) {
		std::move(text) | rpl::on_next([=](QString value) {
			_text = std::move(value);
			const auto iconWidth = _icon ? (_icon->width() + Px(6)) : 0;
			resize(
				st::semiboldFont->width(_text) + iconWidth + Px(32),
				Px(38));
			update();
		}, lifetime());
	}

private:
	void paintEvent(QPaintEvent *e) override {
		auto p = QPainter(this);
		auto hq = PainterHighQualityEnabler(p);
		auto bg = _primary ? st::windowActiveTextFg->c : PwSurface(0.08);
		if (isOver()) {
			bg = _primary
				? PwMix(bg, st::windowFg->c, 0.1)
				: PwSurface(0.12);
		}
		p.setPen(Qt::NoPen);
		p.setBrush(bg);
		p.drawRoundedRect(rect(), height() / 2., height() / 2.);
		const auto fg = _primary ? st::windowBg->c : st::windowFg->c;
		const auto iconWidth = _icon ? (_icon->width() + Px(6)) : 0;
		const auto textWidth = st::semiboldFont->width(_text);
		auto x = (width() - textWidth - iconWidth) / 2;
		if (_icon) {
			_icon->paint(
				p,
				x,
				(height() - _icon->height()) / 2,
				width(),
				fg);
			x += iconWidth;
		}
		p.setPen(fg);
		p.setFont(st::semiboldFont);
		p.drawText(
			QRect(x, 0, textWidth + 1, height()),
			Qt::AlignVCenter | Qt::AlignLeft,
			_text);
	}

	QString _text;
	const style::icon *_icon = nullptr;
	bool _primary = false;

};

class PwIconButton final : public Ui::AbstractButton {
public:
	PwIconButton(QWidget *parent, const style::icon &icon, int size = 34)
	: AbstractButton(parent)
	, _icon(&icon) {
		resize(Px(size), Px(size));
	}

	void setIcon(const style::icon &icon) {
		_icon = &icon;
		update();
	}

	void setActiveColor(std::optional<QColor> color) {
		_color = color;
		update();
	}

private:
	void paintEvent(QPaintEvent *e) override {
		auto p = QPainter(this);
		auto hq = PainterHighQualityEnabler(p);
		if (isOver()) {
			p.setPen(Qt::NoPen);
			p.setBrush(PwSurface(0.1));
			p.drawEllipse(rect());
		}
		const auto color = _color.value_or(st::menuIconColor->c);
		_icon->paint(
			p,
			(width() - _icon->width()) / 2,
			(height() - _icon->height()) / 2,
			width(),
			color);
	}

	const style::icon *_icon = nullptr;
	std::optional<QColor> _color;

};

class PwViewButton final : public Ui::AbstractButton {
public:
	PwViewButton(QWidget *parent, bool grid)
	: AbstractButton(parent)
	, _grid(grid) {
		resize(Px(38), Px(38));
	}

	void setActiveColor(std::optional<QColor> color) {
		_color = color;
		update();
	}

private:
	void paintEvent(QPaintEvent *e) override {
		auto p = QPainter(this);
		auto hq = PainterHighQualityEnabler(p);
		if (_color) {
			p.setPen(Qt::NoPen);
			p.setBrush(PwSurface(0.14));
			p.drawRoundedRect(rect(), height() / 2., height() / 2.);
		}
		const auto color = _color
			? st::windowFg->c
			: isOver()
			? st::windowFg->c
			: st::windowSubTextFg->c;
		const auto size = Px(16);
		const auto left = (width() - size) / 2.;
		const auto top = (height() - size) / 2.;
		if (_grid) {
			p.setPen(Qt::NoPen);
			p.setBrush(color);
			const auto cell = (size - Px(2)) / 2.;
			for (auto i = 0; i != 4; ++i) {
				p.drawRoundedRect(
					QRectF(
						left + (i % 2) * (cell + Px(2)),
						top + (i / 2) * (cell + Px(2)),
						cell,
						cell),
					Px(2),
					Px(2));
			}
		} else {
			auto pen = QPen(color, Px(2));
			pen.setCapStyle(Qt::RoundCap);
			p.setPen(pen);
			for (auto i = 0; i != 3; ++i) {
				const auto y = top + Px(2) + i * (size - Px(4)) / 2.;
				p.drawLine(QPointF(left + Px(1), y), QPointF(left + size - Px(1), y));
			}
		}
	}

	const bool _grid = true;
	std::optional<QColor> _color;

};

class PwCard final : public Ui::AbstractButton {
public:
	PwCard(
		QWidget *parent,
		not_null<Window::SessionController*> controller,
		const PwEntry &entry,
		bool grid,
		bool selected,
		Fn<void(QString)> select,
		Fn<void(QString, bool)> setEnabled,
		Fn<void(QString)> togglePin,
		Fn<void(QWidget*, QString)> showMenu,
		Fn<void(QString)> openSettings)
	: AbstractButton(parent)
	, _controller(controller)
	, _id(entry.id)
	, _grid(grid)
	, _selected(selected)
	, _enabled(entry.enabled)
	, _name(entry.name)
	, _meta(entry.meta)
	, _error(entry.error.split('\n').last())
	, _tags(PwTags(entry)) {
		_metaLabel = Ui::CreateChild<Ui::FlatLabel>(this, st::exdPwMeta);
		_metaLabel->setMarkedText(MetaWithLinks(
			entry.info.value(u"version"_q).toString(),
			entry.info.value(u"author"_q).toString()));
		SetupPluginLinks(_metaLabel, controller);
		_metaLabel->hide();
		_description.setMarkedText(
			st::defaultTextStyle,
			WithLinks(entry.description),
			Ui::ItemTextDefaultOptions());
		const auto iconSize = _grid ? Px(44) : Px(36);
		_iconSize = iconSize;
		_icon = Ui::CreateChild<Ui::AbstractButton>(this);
		_icon->setAttribute(Qt::WA_TransparentForMouseEvents);
		SetupPluginIcon(
			_icon,
			controller,
			entry.info.value(u"icon"_q).toString(),
			iconSize,
			entry.trusted ? (iconSize * 4 / 10) : 0,
			[=] { return isOver() ? PwSurface(0.08) : PwSurface(0.04); });
		_toggle = Ui::CreateChild<PwToggle>(this, entry.enabled);
		_toggle->changes(
		) | rpl::on_next([=](bool value) {
			setEnabled(_id, value);
		}, _toggle->lifetime());
		if (_grid) {
			_settings = Ui::CreateChild<PwIconButton>(
				this,
				st::menuIconSettings);
			_settings->setClickedCallback([=] {
				openSettings(_id);
			});
			_pin = Ui::CreateChild<PwIconButton>(
				this,
				entry.pinned ? st::menuIconUnpin : st::menuIconPin);
			if (entry.pinned) {
				_pin->setActiveColor(st::windowActiveTextFg->c);
			}
			_pin->setClickedCallback([=] { togglePin(_id); });
			_more = Ui::CreateChild<PwIconButton>(this, st::exdIconMore);
			_more->setClickedCallback([=] { showMenu(_more, _id); });
		}
		setClickedCallback([=] { select(_id); });
		setAcceptBoth(true);
		clicks(
		) | rpl::filter([](Qt::MouseButton button) {
			return (button == Qt::RightButton);
		}) | rpl::on_next([=] {
			showMenu(this, _id);
		}, lifetime());
		resize(width(), _grid ? Px(180) : Px(58));
	}

	void layout() {
		const auto padding = _grid ? Px(14) : Px(12);
		const auto iconSize = _iconSize;
		if (_grid) {
			_icon->moveToLeft(padding, padding);
			_toggle->moveToLeft(
				width() - padding - _toggle->width() + Px(4),
				padding + (iconSize - _toggle->height()) / 2);
			const auto bottom = height() - padding + Px(4) - _settings->height();
			_settings->moveToLeft(padding - Px(6), bottom);
			_pin->moveToLeft(padding - Px(6) + _settings->width(), bottom);
			_more->moveToLeft(
				width() - padding + Px(6) - _more->width(),
				bottom);
		} else {
			_icon->moveToLeft(padding, (height() - iconSize) / 2);
			_toggle->moveToLeft(
				width() - padding - _toggle->width() + Px(4),
				(height() - _toggle->height()) / 2);
		}
	}

	[[nodiscard]] const QString &id() const {
		return _id;
	}

protected:
	void mouseMoveEvent(QMouseEvent *e) override {
		setLink(findLink(e->pos()));
		AbstractButton::mouseMoveEvent(e);
	}

	void leaveEventHook(QEvent *e) override {
		setLink(nullptr);
		AbstractButton::leaveEventHook(e);
	}

	void mousePressEvent(QMouseEvent *e) override {
		_pressedLink = (e->button() == Qt::LeftButton)
			? findLink(e->pos())
			: nullptr;
		if (!_pressedLink) {
			AbstractButton::mousePressEvent(e);
		}
	}

	void mouseReleaseEvent(QMouseEvent *e) override {
		if (const auto link = base::take(_pressedLink)) {
			if (link == findLink(e->pos())) {
				ActivatePluginLink(_controller, link, e->button());
			}
			return;
		}
		AbstractButton::mouseReleaseEvent(e);
	}

	void resizeEvent(QResizeEvent *e) override {
		layout();
	}

	void paintEvent(QPaintEvent *e) override {
		auto p = Painter(this);
		auto hq = PainterHighQualityEnabler(p);
		const auto radius = _grid ? Px(18) : Px(14);
		p.setPen(Qt::NoPen);
		p.setBrush(isOver() ? PwSurface(0.08) : PwSurface(0.04));
		p.drawRoundedRect(rect(), radius, radius);
		if (_selected) {
			p.setPen(QPen(st::windowActiveTextFg->c, Px(2)));
			p.setBrush(Qt::NoBrush);
			p.drawRoundedRect(
				QRectF(rect()).marginsRemoved({ 1., 1., 1., 1. }),
				radius,
				radius);
		}
		const auto padding = _grid ? Px(14) : Px(12);
		const auto iconSize = _iconSize;
		const auto textLeft = padding + iconSize + Px(12);
		const auto textRight = _toggle->x() - Px(8);
		const auto nameWidth = std::max(textRight - textLeft, 0);
		if (!_enabled) {
			p.setOpacity(0.75);
		}
		const auto nameTop = _grid
			? (padding + (iconSize - st::semiboldFont->height - st::normalFont->height) / 2)
			: ((height() - st::semiboldFont->height - st::normalFont->height) / 2);
		if (_grid) {
			p.setPen(st::windowFg);
			p.setFont(st::semiboldFont);
			p.drawText(
				textLeft,
				nameTop + st::semiboldFont->ascent,
				st::semiboldFont->elided(_name, nameWidth));
			PlaceMetaLabel(
				_metaLabel,
				textLeft,
				nameTop + st::semiboldFont->height,
				nameWidth);
			const auto descTop = padding + iconSize + Px(10);
			const auto descWidth = width() - padding * 2;
			auto lines = _tags.empty() ? 3 : 2;
			auto textTop = descTop;
			if (!_error.isEmpty()) {
				p.setPen(st::attentionButtonFg);
				p.setFont(st::normalFont);
				p.drawText(
					padding,
					textTop + st::normalFont->ascent,
					st::normalFont->elided(_error, descWidth));
				textTop += st::defaultTextStyle.font->height;
				--lines;
			}
			p.setPen(st::windowFg);
			_description.draw(p, {
				.position = { padding, textTop },
				.availableWidth = descWidth,
				.palette = &st::defaultTextPalette,
				.now = crl::now(),
				.elisionLines = lines,
			});
			PwPaintTags(
				p,
				_tags,
				padding,
				descTop + st::defaultTextStyle.font->height * 2 + Px(10),
				width() - padding);
		} else {
			const auto nameColumn = std::min(nameWidth, Px(220));
			p.setPen(st::windowFg);
			p.setFont(st::semiboldFont);
			p.drawText(
				textLeft,
				nameTop + st::semiboldFont->ascent,
				st::semiboldFont->elided(_name, nameColumn));
			PlaceMetaLabel(
				_metaLabel,
				textLeft,
				nameTop + st::semiboldFont->height,
				nameColumn);
			const auto descLeft = textLeft + nameColumn + Px(16);
			auto tagsWidth = 0;
			for (const auto &tag : _tags) {
				tagsWidth += st::normalFont->width(tag.text) + Px(22);
			}
			const auto descRight = textRight - tagsWidth;
			if (descRight - descLeft > Px(60)) {
				const auto line = _error.isEmpty()
					? _description.toString()
					: _error;
				p.setPen(_error.isEmpty()
					? st::windowSubTextFg
					: st::attentionButtonFg);
				p.setFont(st::normalFont);
				p.drawText(
					QRect(descLeft, 0, descRight - descLeft, height()),
					Qt::AlignVCenter | Qt::AlignLeft,
					st::normalFont->elided(
						line.simplified(),
						descRight - descLeft));
			}
			PwPaintTags(
				p,
				_tags,
				std::max(descRight, descLeft),
				(height() - st::normalFont->height - Px(4)) / 2,
				textRight);
		}
		p.setOpacity(1.);
	}

private:
	[[nodiscard]] ClickHandlerPtr findLink(QPoint point) const {
		if (!_grid) {
			return nullptr;
		}
		const auto padding = Px(14);
		const auto lineHeight = st::defaultTextStyle.font->height;
		const auto shift = _error.isEmpty() ? 0 : 1;
		auto request = Ui::Text::StateRequestElided();
		request.lines = (_tags.empty() ? 3 : 2) - shift;
		return _description.getStateElided(
			point - QPoint(
				padding,
				padding + _iconSize + Px(10) + shift * lineHeight),
			width() - padding * 2,
			request).link;
	}
	void setLink(ClickHandlerPtr link) {
		if (_overLink != link) {
			_overLink = link;
			update();
		}
	}

	const not_null<Window::SessionController*> _controller;
	ClickHandlerPtr _overLink;
	ClickHandlerPtr _pressedLink;
	const QString _id;
	const bool _grid = true;
	const bool _selected = false;
	const bool _enabled = false;
	QString _name;
	QString _meta;
	Ui::FlatLabel *_metaLabel = nullptr;
	QString _error;
	std::vector<PwTag> _tags;
	Ui::Text::String _description;
	Ui::AbstractButton *_icon = nullptr;
	int _iconSize = 0;
	PwToggle *_toggle = nullptr;
	PwIconButton *_settings = nullptr;
	PwIconButton *_pin = nullptr;
	PwIconButton *_more = nullptr;

};

class PwGrid final : public Ui::RpWidget {
public:
	PwGrid(QWidget *parent, bool grid)
	: RpWidget(parent)
	, _grid(grid) {
	}

	void add(not_null<PwCard*> card) {
		_cards.push_back(card);
	}
	void setLayoutWidth(int width) {
		_layoutWidth = width;
	}
	void collect(base::flat_map<QString, QPoint> &result) const {
		for (const auto &card : _cards) {
			result[card->id()] = pos() + card->pos();
		}
	}
	void slide(
			const base::flat_map<QString, QPoint> &from,
			float64 progress) {
		for (auto i = 0; i != int(_targets.size()); ++i) {
			const auto card = _cards[i];
			const auto was = from.find(card->id());
			const auto to = _targets[i];
			if (progress >= 1. || was == from.end()) {
				card->move(to);
				continue;
			}
			const auto start = was->second - pos();
			card->move(
				anim::interpolate(start.x(), to.x(), progress),
				anim::interpolate(start.y(), to.y(), progress));
		}
	}

protected:
	int resizeGetHeight(int newWidth) override {
		if (_cards.empty()) {
			return 0;
		}
		if (_layoutWidth > 0) {
			newWidth = std::min(newWidth, _layoutWidth);
		}
		_targets.clear();
		const auto gap = _grid ? Px(10) : Px(3);
		const auto columns = _grid
			? std::max(1, (newWidth + gap) / (Px(250) + gap))
			: 1;
		const auto cardWidth = (newWidth - gap * (columns - 1)) / columns;
		auto top = 0;
		auto rowHeight = 0;
		for (auto i = 0; i != int(_cards.size()); ++i) {
			const auto column = i % columns;
			if (column == 0 && i > 0) {
				top += rowHeight + gap;
			}
			const auto card = _cards[i];
			card->resize(cardWidth, card->height());
			_targets.push_back({ column * (cardWidth + gap), top });
			card->move(_targets.back());
			rowHeight = card->height();
		}
		return top + rowHeight;
	}

private:
	const bool _grid = true;
	std::vector<not_null<PwCard*>> _cards;
	std::vector<QPoint> _targets;
	int _layoutWidth = 0;

};

[[nodiscard]] QString PwSize(qint64 size) {
	if (size < 1024 * 1024) {
		return QString::number(std::max<qint64>(size / 1024, 1)) + u" KB"_q;
	}
	return QString::number(size / (1024. * 1024.), 'f', 1) + u" MB"_q;
}

// KPM

constexpr auto kKpmPageSize = 60;

[[nodiscard]] QStringList KpmBases() {
	return {
		u"https://git.kangel.xyz/KangelPlugins/Plugins-Store/raw/branch/main/"_q,
		u"https://raw.githubusercontent.com/Kangel-Plugins/Plugins-Store/main/"_q,
		u"https://codeberg.org/Kangel/Plugins-Store/raw/branch/main/"_q,
		u"https://gitverse.ru/api/repos/bigfishtheory/Plugins-Store/raw/branch/main/"_q,
	};
}

[[nodiscard]] QStringList KpmCandidates(const QString &url) {
	auto result = QStringList{ url };
	for (const auto &base : KpmBases()) {
		if (url.startsWith(base)) {
			const auto tail = url.mid(base.size());
			result.clear();
			for (const auto &other : KpmBases()) {
				result.push_back(other + tail);
			}
			break;
		}
	}
	return result;
}

struct KpmItem {
	QString id;
	QString name;
	QString version;
	QString author;
	QString description;
	QString changelog;
	QString icon;
	QString status;
	QString url;
	QString hash;
	QString signature;
	QString minVersion;
	QStringList dependencies;
	QStringList requirements;
	std::vector<std::pair<QString, QJsonObject>> legacy;
	MsgId post = 0;
	QString download;
	bool exd = false;
};

[[nodiscard]] bool KpmVerify(const KpmItem &item) {
	if (item.exd) {
		return false;
	}
	return Exd::PluginTrust::KpmValid(
		item.id,
		item.version,
		item.hash,
		item.signature);
}

void KpmFetch(
		not_null<QNetworkAccessManager*> manager,
		QStringList urls,
		Fn<void(QByteArray)> done,
		Fn<void()> fail) {
	if (urls.isEmpty()) {
		fail();
		return;
	}
	const auto url = urls.takeFirst();
	auto request = QNetworkRequest(QUrl(url));
	request.setRawHeader("User-Agent", "Mozilla/5.0");
	request.setTransferTimeout(15000);
	const auto reply = manager->get(request);
	QObject::connect(reply, &QNetworkReply::finished, [=] {
		reply->deleteLater();
		const auto status = reply->attribute(
			QNetworkRequest::HttpStatusCodeAttribute).toInt();
		if (reply->error() == QNetworkReply::NoError
			&& (status == 0 || status == 200)) {
			done(reply->readAll());
		} else {
			KpmFetch(manager, urls, done, fail);
		}
	});
}

[[nodiscard]] std::vector<KpmItem> KpmParse(const QByteArray &data) {
	auto result = std::vector<KpmItem>();
	const auto object = QJsonDocument::fromJson(data).object();
	for (auto i = object.begin(); i != object.end(); ++i) {
		const auto info = i.value().toObject();
		const auto url = info.value(u"url"_q).toString();
		if (url.isEmpty()) {
			continue;
		}
		const auto language = Lang::LanguageIdOrDefault(
			Lang::GetInstance().id()).left(2).toLower();
		const auto localized = info.value(
			u"description_"_q + language).toString();
		auto dependencies = QStringList();
		for (const auto &value : info.value(u"dependencies"_q).toArray()) {
			if (!value.toString().isEmpty()) {
				dependencies.push_back(value.toString());
			}
		}
		auto requirements = QStringList();
		for (const auto &value : info.value(u"requirements"_q).toArray()) {
			if (!value.toString().isEmpty()) {
				requirements.push_back(value.toString());
			}
		}
		auto legacy = std::vector<std::pair<QString, QJsonObject>>();
		const auto versions = info.value(u"legacy_version"_q).toObject();
		for (auto j = versions.begin(); j != versions.end(); ++j) {
			const auto entry = j.value().toObject();
			if (!entry.value(u"url"_q).toString().isEmpty()) {
				legacy.emplace_back(j.key(), entry);
			}
		}
		ranges::sort(legacy, [](const auto &a, const auto &b) {
			return a.first > b.first;
		});
		result.push_back({
			.id = i.key(),
			.name = info.value(u"name"_q).toString(i.key()),
			.version = info.value(u"version"_q).toString(),
			.author = info.value(u"author"_q).toString(),
			.description = localized.isEmpty()
				? info.value(u"description"_q).toString()
				: localized,
			.changelog = info.value(u"changelog"_q).toString(),
			.icon = info.value(u"icon"_q).toString(),
			.status = info.value(u"status"_q).toString(u"plugin"_q),
			.url = url,
			.hash = info.value(u"hash"_q).toString().toLower(),
			.signature = info.value(u"signature"_q).toString(),
			.minVersion = info.value(u"min_version"_q).toString(),
			.dependencies = dependencies,
			.requirements = requirements,
			.legacy = std::move(legacy),
		});
	}
	ranges::sort(result, [](const KpmItem &a, const KpmItem &b) {
		return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
	});
	return result;
}

[[nodiscard]] QString KpmStatusTitle(const QString &original) {
	const auto status = original.toLower();
	static const auto known = QStringList{
		u"utilities"_q,
		u"customization"_q,
		u"fun"_q,
		u"informational"_q,
		u"messages"_q,
		u"library"_q,
		u"plugin"_q,
	};
	if (!status.isEmpty() && !known.contains(status)) {
		return original;
	}
	return (status == u"utilities"_q)
		? tr::lng_exd_kpm_status_utilities(tr::now)
		: (status == u"customization"_q)
		? tr::lng_exd_kpm_status_customization(tr::now)
		: (status == u"fun"_q)
		? tr::lng_exd_kpm_status_fun(tr::now)
		: (status == u"informational"_q)
		? tr::lng_exd_kpm_status_informational(tr::now)
		: (status == u"messages"_q)
		? tr::lng_exd_kpm_status_messages(tr::now)
		: (status == u"library"_q)
		? tr::lng_exd_kpm_status_library(tr::now)
		: tr::lng_exd_kpm_status_plugin(tr::now);
}

[[nodiscard]] std::map<QString, QString> KpmInstalled() {
	auto result = std::map<QString, QString>();
	for (const auto &entry : Call(u"list"_q).toArray()) {
		const auto info = entry.toObject();
		result[info.value(u"id"_q).toString()]
			= info.value(u"version"_q).toString();
	}
	return result;
}

[[nodiscard]] int KpmCompareVersions(const QString &a, const QString &b) {
	static const auto split = QRegularExpression(u"[^0-9]+"_q);
	const auto left = a.split(split, Qt::SkipEmptyParts);
	const auto right = b.split(split, Qt::SkipEmptyParts);
	for (auto i = 0; i < std::max(left.size(), right.size()); ++i) {
		const auto x = (i < left.size()) ? left[i].toLongLong() : 0LL;
		const auto y = (i < right.size()) ? right[i].toLongLong() : 0LL;
		if (x != y) {
			return (x < y) ? -1 : 1;
		}
	}
	return 0;
}

[[nodiscard]] std::map<QString, QString>::const_iterator KpmFindInstalled(
		const std::map<QString, QString> &installed,
		const QString &id) {
	const auto i = installed.find(id);
	return (i != end(installed)) ? i : installed.find(id + u"_exd"_q);
}

[[nodiscard]] QString KpmInstallText(
		const KpmItem &item,
		const std::map<QString, QString> &installed) {
	const auto i = KpmFindInstalled(installed, item.id);
	return (i == end(installed))
		? tr::lng_exd_kpm_install(tr::now)
		: (KpmCompareVersions(i->second, item.version) < 0)
		? tr::lng_exd_kpm_update(tr::now)
		: tr::lng_exd_kpm_installed(tr::now);
}

[[nodiscard]] std::vector<KpmItem> &KpmCatalog() {
	static auto result = std::vector<KpmItem>();
	return result;
}

[[nodiscard]] KpmItem KpmLegacyItem(
		const KpmItem &item,
		const QString &version,
		const QJsonObject &entry) {
	auto result = item;
	result.version = version;
	result.url = entry.value(u"url"_q).toString();
	result.hash = entry.value(u"hash"_q).toString().toLower();
	result.signature = entry.value(u"signature"_q).toString();
	result.legacy.clear();
	return result;
}

void KpmInstallOne(
		not_null<Window::SessionController*> controller,
		not_null<QNetworkAccessManager*> manager,
		const KpmItem &item);

void KpmInstallTree(
		not_null<Window::SessionController*> controller,
		not_null<QNetworkAccessManager*> manager,
		const KpmItem &item,
		const std::map<QString, QString> &installed,
		base::flat_set<QString> &visited) {
	if (visited.contains(item.id)) {
		return;
	}
	visited.emplace(item.id);
	for (const auto &dependency : item.dependencies) {
		if (KpmFindInstalled(installed, dependency) != end(installed)) {
			continue;
		}
		const auto &catalog = KpmCatalog();
		const auto i = ranges::find(catalog, dependency, &KpmItem::id);
		if (i != end(catalog)) {
			KpmInstallTree(controller, manager, *i, installed, visited);
		}
	}
	KpmInstallOne(controller, manager, item);
}

void KpmInstall(
		not_null<Window::SessionController*> controller,
		not_null<QNetworkAccessManager*> manager,
		const KpmItem &item) {
	auto visited = base::flat_set<QString>();
	KpmInstallTree(controller, manager, item, KpmInstalled(), visited);
}

void ExdCatalogInstall(
		not_null<Window::SessionController*> controller,
		const KpmItem &item);

void KpmInstallOne(
		not_null<Window::SessionController*> controller,
		not_null<QNetworkAccessManager*> manager,
		const KpmItem &item) {
	if (item.exd) {
		ExdCatalogInstall(controller, item);
		return;
	}
	controller->showToast(tr::lng_exd_kpm_downloading(tr::now));
	const auto weak = base::make_weak(controller);
	KpmFetch(manager, KpmCandidates(item.url), [=](QByteArray data) {
		const auto strong = weak.get();
		if (!strong) {
			return;
		}
		const auto hash = QString::fromLatin1(QCryptographicHash::hash(
			data,
			QCryptographicHash::Sha256).toHex());
		if (hash != item.hash || !KpmVerify(item)) {
			strong->showToast(tr::lng_exd_kpm_bad_signature(tr::now));
			return;
		}
		auto name = QUrl(item.url).fileName();
		if (name.isEmpty()) {
			name = item.id + u".plugin"_q;
		}
		const auto folder = QDir(QDir::tempPath()).filePath(u"exd_kpm"_q);
		QDir().mkpath(folder);
		const auto path = QDir(folder).filePath(name);
		auto file = QFile(path);
		if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size()) {
			strong->showToast(tr::lng_exd_kpm_download_failed(tr::now));
			return;
		}
		file.close();
		ShowInstallBox(strong, path, true);
	}, [=] {
		if (const auto strong = weak.get()) {
			strong->showToast(tr::lng_exd_kpm_download_failed(tr::now));
		}
	});
}


constexpr auto kExdCatalogUrl
	= "https://exdesktop-badges-bot.vercel.app/api/client?m=catalog";
constexpr auto kExdCatalogChannel = "exDesktopPlugins";

[[nodiscard]] QStringList ExdCatalogCategories() {
	return {
		u"Utilities"_q,
		u"Chats"_q,
		u"Customization"_q,
		u"Media"_q,
		u"Privacy"_q,
		u"Fun"_q,
		u"Integrations"_q,
		u"Other"_q,
	};
}

[[nodiscard]] QString ExdCategoryTitle(const QString &category) {
	const auto ru = Lang::LanguageIdOrDefault(
		Lang::GetInstance().id()).startsWith(u"ru"_q);
	if (!ru) {
		return category;
	}
	static const auto map = std::map<QString, QString>{
		{ u"Utilities"_q, QString::fromUtf8("\xD0\xA3\xD1\x82\xD0\xB8\xD0\xBB\xD0\xB8\xD1\x82\xD1\x8B") },
		{ u"Chats"_q, QString::fromUtf8("\xD0\xA7\xD0\xB0\xD1\x82\xD1\x8B") },
		{ u"Customization"_q, QString::fromUtf8("\xD0\x9A\xD0\xB0\xD1\x81\xD1\x82\xD0\xBE\xD0\xBC\xD0\xB8\xD0\xB7\xD0\xB0\xD1\x86\xD0\xB8\xD1\x8F") },
		{ u"Media"_q, QString::fromUtf8("\xD0\x9C\xD0\xB5\xD0\xB4\xD0\xB8\xD0\xB0") },
		{ u"Privacy"_q, QString::fromUtf8("\xD0\x9A\xD0\xBE\xD0\xBD\xD1\x84\xD0\xB8\xD0\xB4\xD0\xB5\xD0\xBD\xD1\x86\xD0\xB8\xD0\xB0\xD0\xBB\xD1\x8C\xD0\xBD\xD0\xBE\xD1\x81\xD1\x82\xD1\x8C") },
		{ u"Fun"_q, QString::fromUtf8("\xD0\xA0\xD0\xB0\xD0\xB7\xD0\xB2\xD0\xBB\xD0\xB5\xD1\x87\xD0\xB5\xD0\xBD\xD0\xB8\xD1\x8F") },
		{ u"Integrations"_q, QString::fromUtf8("\xD0\x98\xD0\xBD\xD1\x82\xD0\xB5\xD0\xB3\xD1\x80\xD0\xB0\xD1\x86\xD0\xB8\xD0\xB8") },
		{ u"Other"_q, QString::fromUtf8("\xD0\x94\xD1\x80\xD1\x83\xD0\xB3\xD0\xBE\xD0\xB5") },
	};
	const auto i = map.find(category);
	return (i != end(map)) ? i->second : category;
}

[[nodiscard]] std::vector<KpmItem> ExdCatalogParse(const QByteArray &data) {
	auto result = std::vector<KpmItem>();
	const auto plugins = QJsonDocument::fromJson(data).object().value(
		u"plugins"_q).toArray();
	for (const auto &value : plugins) {
		const auto info = value.toObject();
		const auto id = info.value(u"id"_q).toString();
		const auto url = info.value(u"url"_q).toString();
		const auto post = url.section(u'/', -1).toLongLong();
		if (id.isEmpty() || post <= 0) {
			continue;
		}
		auto description = info.value(u"description"_q).toString();
		const auto usage = info.value(u"usage"_q).toString();
		if (!usage.isEmpty()) {
			description += u"\n\n"_q + usage;
		}
		result.push_back({
			.id = id,
			.name = info.value(u"name"_q).toString(id),
			.version = info.value(u"version"_q).toString(),
			.author = info.value(u"author"_q).toString(),
			.description = description,
			.icon = info.value(u"icon"_q).toString(),
			.status = info.value(u"category"_q).toString(u"Other"_q),
			.url = url,
			.hash = info.value(u"hash"_q).toString().toLower(),
			.minVersion = info.value(u"min_version"_q).toString(),
			.post = MsgId(post),
			.download = info.value(u"download"_q).toString(),
			.exd = true,
		});
	}
	ranges::sort(result, [](const KpmItem &a, const KpmItem &b) {
		return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
	});
	return result;
}

void ExdCatalogFinish(
		base::weak_ptr<Window::SessionController> weak,
		const KpmItem &item,
		const QString &name,
		const QByteArray &data) {
	const auto strong = weak.get();
	if (!strong) {
		return;
	}
	const auto hash = QString::fromLatin1(QCryptographicHash::hash(
		data,
		QCryptographicHash::Sha256).toHex());
	if (!item.hash.isEmpty() && hash != item.hash) {
		LOG(("Exd Catalog: hash mismatch %1, %2 bytes").arg(item.id).arg(data.size()));
		strong->showToast(tr::lng_exd_kpm_bad_signature(tr::now));
		return;
	}
	LOG(("Exd Catalog: verified %1, %2 bytes").arg(item.id).arg(data.size()));
	const auto folder = QDir(QDir::tempPath()).filePath(u"exd_catalog"_q);
	QDir().mkpath(folder);
	const auto path = QDir(folder).filePath(name);
	auto file = QFile(path);
	if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size()) {
		strong->showToast(tr::lng_exd_kpm_download_failed(tr::now));
		return;
	}
	file.close();
	ShowInstallBox(strong, path, true);
}

void ExdCatalogDownload(
		not_null<Window::SessionController*> controller,
		FullMsgId itemId,
		not_null<DocumentData*> document,
		const KpmItem &item) {
	const auto weak = base::make_weak(controller);
	auto name = document->filename();
	if (name.isEmpty()) {
		name = item.id + u".plugin"_q;
	}
	const auto media = document->createMediaView();
	const auto take = [=]() -> QByteArray {
		auto bytes = media->bytes();
		if (bytes.isEmpty()) {
			const auto path = document->filepath(true);
			auto file = QFile(path);
			if (!path.isEmpty() && file.open(QIODevice::ReadOnly)) {
				bytes = file.readAll();
			}
		}
		return bytes;
	};
	if (const auto bytes = take(); !bytes.isEmpty()) {
		ExdCatalogFinish(weak, item, name, bytes);
		return;
	}
	const auto session = &controller->session();
	const auto done = std::make_shared<bool>(false);
	session->downloaderTaskFinished(
	) | rpl::filter([=] {
		return !*done;
	}) | rpl::on_next([=] {
		if (const auto bytes = take(); !bytes.isEmpty()) {
			*done = true;
			ExdCatalogFinish(weak, item, name, bytes);
		} else if (!document->loading()
			&& document->status == FileDownloadFailed) {
			*done = true;
			if (const auto strong = weak.get()) {
				strong->showToast(tr::lng_exd_kpm_download_failed(tr::now));
			}
		}
	}, media->owner()->session().lifetime());
	document->save(
		Data::FileOrigin(itemId),
		QString(),
		LoadFromCloudOrLocal,
		false);
}

void ExdCatalogInstall(
		not_null<Window::SessionController*> controller,
		const KpmItem &item) {
	if (!item.post) {
		controller->showToast(tr::lng_exd_kpm_download_failed(tr::now));
		return;
	}
	controller->showToast(tr::lng_exd_kpm_downloading(tr::now));
	const auto session = &controller->session();
	const auto weak = base::make_weak(controller);
	LOG(("Exd Catalog: install %1 post %2").arg(item.id).arg(item.post.bare));
	if (!item.download.isEmpty()) {
		static auto manager = (QNetworkAccessManager*)nullptr;
		if (!manager) {
			manager = new QNetworkAccessManager(qApp);
		}
		auto name = QUrl(item.download).fileName();
		if (name.isEmpty() || !name.contains('.')) {
			name = item.id + u".plugin"_q;
		}
		KpmFetch(manager, { item.download }, [=](QByteArray data) {
			LOG(("Exd Catalog: http done %1 bytes").arg(data.size()));
			ExdCatalogFinish(weak, item, name, data);
		}, [=] {
			LOG(("Exd Catalog: http failed, trying channel"));
			if (const auto strong = weak.get()) {
				auto copy = item;
				copy.download = QString();
				ExdCatalogInstall(strong, copy);
			}
		});
		return;
	}
	const auto fail = [=] {
		if (const auto strong = weak.get()) {
			strong->showToast(tr::lng_exd_kpm_download_failed(tr::now));
		}
	};
	const auto withChannel = [=](not_null<ChannelData*> channel) {
		const auto withMessage = [=] {
			const auto strong = weak.get();
			if (!strong) {
				return;
			}
			const auto message = session->data().message(
				channel->id,
				item.post);
			const auto media = message ? message->media() : nullptr;
			const auto document = media ? media->document() : nullptr;
			if (!document) {
				LOG(("Exd Catalog: no file in post %1, %2").arg(item.post.bare).arg(!message
					? u"no message"_q
					: media
					? u"unsupported media"_q
					: u"no media"_q));
				fail();
				return;
			}
			LOG(("Exd Catalog: channel file %1 bytes").arg(document->size));
			ExdCatalogDownload(strong, message->fullId(), document, item);
		};
		if (session->data().message(channel->id, item.post)) {
			withMessage();
		} else {
			session->api().requestMessageData(
				channel,
				item.post,
				crl::guard(session, withMessage));
		}
	};
	const auto username = QString::fromLatin1(kExdCatalogChannel);
	if (const auto peer = session->data().peerByUsername(username)) {
		if (const auto channel = peer->asChannel()) {
			withChannel(channel);
			return;
		}
	}
	session->api().request(MTPcontacts_ResolveUsername(
		MTP_flags(0),
		MTP_string(username),
		MTP_string()
	)).done(crl::guard(session, [=](const MTPcontacts_ResolvedPeer &result) {
		session->data().processUsers(result.data().vusers());
		session->data().processChats(result.data().vchats());
		const auto peer = session->data().peerLoaded(
			peerFromMTP(result.data().vpeer()));
		const auto channel = peer ? peer->asChannel() : nullptr;
		if (channel) {
			withChannel(channel);
		} else {
			fail();
		}
	})).fail(crl::guard(session, [=] { fail(); })).send();
}

void ShowKpmNotice(
		not_null<Window::SessionController*> controller,
		Fn<void()> refused) {
	if (Exd::Bool(u"kpm_notice_ack"_q)) {
		return;
	}
	PwShowBox(controller, Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(tr::lng_exd_kpm_notice_title());
		box->setCloseByOutsideClick(true);
		box->setCloseByEscape(true);
		box->addRow(
			object_ptr<Ui::FlatLabel>(
				box,
				tr::lng_exd_kpm_notice_text(),
				st::boxLabel),
			st::boxRowPadding);
		struct State {
			int left = 10;
			bool accepted = false;
			rpl::variable<QString> text;
			base::Timer timer;
		};
		const auto state = box->lifetime().make_state<State>();
		const auto label = [=] {
			return (state->left > 0)
				? (tr::lng_exd_kpm_notice_ok(tr::now)
					+ u" ("_q
					+ QString::number(state->left)
					+ ')')
				: tr::lng_exd_kpm_notice_ok(tr::now);
		};
		state->text = label();
		state->timer.setCallback([=] {
			--state->left;
			state->text = label();
			if (state->left <= 0) {
				state->timer.cancel();
			}
		});
		state->timer.callEach(1000);
		box->boxClosing() | rpl::on_next([=] {
			if (!state->accepted && refused) {
				refused();
			}
		}, box->lifetime());
		box->addButton(state->text.value(), [=] {
			if (state->left <= 0) {
				state->accepted = true;
				Exd::Config::Instance().setBool(u"kpm_notice_ack"_q, true);
				box->closeBox();
			}
		});
	}));
}

void ShowKpmDetails(
		not_null<Window::SessionController*> controller,
		not_null<QNetworkAccessManager*> manager,
		const KpmItem &item) {
	const auto installed = KpmInstalled();
	PwShowBox(controller, Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(item.name));
		box->setWidth(st::boxWideWidth);
		const auto top = box->addRow(
			object_ptr<Ui::RpWidget>(box),
			st::boxRowPadding);
		top->resize(top->width(), Px(56));
		const auto icon = Ui::CreateChild<Ui::AbstractButton>(top);
		icon->setAttribute(Qt::WA_TransparentForMouseEvents);
		SetupPluginIcon(icon, controller, item.icon, Px(56), 0);
		icon->moveToLeft(0, 0);
		const auto meta = Ui::CreateChild<Ui::FlatLabel>(
			top,
			st::exdUpdateCardText);
		auto metaText = TextWithEntities{ u"v"_q + item.version };
		if (!item.author.isEmpty()) {
			metaText.append(u" · "_q).append(WithLinks(item.author));
		}
		metaText.append(u"\n"_q).append(item.exd
			? ExdCategoryTitle(item.status)
			: KpmStatusTitle(item.status));
		meta->setMarkedText(metaText);
		SetupLinks(meta, box, controller);
		top->widthValue() | rpl::on_next([=](int width) {
			meta->resizeToWidth(std::max(width - Px(70), 1));
			meta->moveToLeft(Px(70), (Px(56) - meta->height()) / 2);
		}, meta->lifetime());
		if (!item.description.isEmpty()) {
			const auto about = box->addRow(
				object_ptr<Ui::FlatLabel>(box, st::boxLabel),
				st::boxRowPadding);
			about->setMarkedText(WithLinks(item.description));
			SetupPluginLinks(about, controller);
			about->setSelectable(true);
		}
		if (!item.changelog.isEmpty()) {
			Ui::AddSkip(box->verticalLayout());
			Ui::AddSubsectionTitle(
				box->verticalLayout(),
				tr::lng_exd_kpm_changelog());
			const auto changelog = box->addRow(
				object_ptr<Ui::FlatLabel>(
					box,
					rpl::single(item.changelog),
					st::boxLabel),
				st::boxRowPadding);
			changelog->setSelectable(true);
		}
		if (!item.dependencies.isEmpty()) {
			box->addRow(
				object_ptr<Ui::FlatLabel>(
					box,
					tr::lng_exd_kpm_dependencies(
						tr::now,
						lt_list,
						item.dependencies.join(u", "_q)),
					st::exdAbout),
				st::boxRowPadding);
		}
		if (!item.requirements.isEmpty()) {
			box->addRow(
				object_ptr<Ui::FlatLabel>(
					box,
					tr::lng_exd_kpm_requirements(
						tr::now,
						lt_list,
						item.requirements.join(u", "_q)),
					st::exdAbout),
				st::boxRowPadding);
		}
		if (!item.legacy.empty()) {
			Ui::AddSkip(box->verticalLayout());
			Ui::AddSubsectionTitle(
				box->verticalLayout(),
				tr::lng_exd_kpm_other_versions());
			for (const auto &[version, entry] : item.legacy) {
				const auto old = KpmLegacyItem(item, version, entry);
				const auto button = box->verticalLayout()->add(
					object_ptr<Ui::SettingsButton>(
						box->verticalLayout(),
						rpl::single(u"v"_q + version),
						st::settingsButtonNoIcon));
				button->setClickedCallback([=] {
					box->closeBox();
					KpmInstall(controller, manager, old);
				});
			}
		}
		box->addRow(
			object_ptr<Ui::FlatLabel>(
				box,
				(item.exd
					? tr::lng_exd_catalog_moderated()
					: tr::lng_exd_kpm_moderated()),
				st::exdAbout),
			st::boxRowPadding);
		const auto text = KpmInstallText(item, installed);
		const auto same = (text == tr::lng_exd_kpm_installed(tr::now));
		if (!same) {
			box->addButton(rpl::single(text), [=] {
				box->closeBox();
				KpmInstall(controller, manager, item);
			});
		}
		box->addButton(tr::lng_close(), [=] { box->closeBox(); });
	}));
}

class KpmCard final : public Ui::AbstractButton {
public:
	KpmCard(
		QWidget *parent,
		not_null<Window::SessionController*> controller,
		const KpmItem &item,
		QString installText,
		bool primary,
		Fn<void()> open,
		Fn<void()> install)
	: AbstractButton(parent)
	, _controller(controller)
	, _name(item.name)
	, _meta(u"v"_q
		+ item.version
		+ (item.author.isEmpty() ? QString() : (u" · "_q + item.author)))
	, _tags({ PwTag{
		(item.exd ? ExdCategoryTitle(item.status) : KpmStatusTitle(item.status)),
		st::windowSubTextFg->c,
		PwSurface(0.08) } }) {
		_metaLabel = Ui::CreateChild<Ui::FlatLabel>(this, st::exdPwMeta);
		_metaLabel->setMarkedText(MetaWithLinks(item.version, item.author));
		SetupPluginLinks(_metaLabel, controller);
		_metaLabel->hide();
		if (KpmVerify(item)) {
			_tags.insert(_tags.begin(), PwTag{
				tr::lng_exd_kpm_signed(tr::now),
				st::boxTextFgGood->c,
				PwSurface(0.08) });
		}
		if (!item.minVersion.isEmpty()
			&& KpmCompareVersions(u"13.2.2"_q, item.minVersion) < 0) {
			_tags.push_back(PwTag{
				tr::lng_exd_kpm_needs_newer(tr::now, lt_version, item.minVersion),
				st::attentionButtonFg->c,
				PwSurface(0.08) });
		}
		if (!item.dependencies.isEmpty()) {
			_tags.push_back(PwTag{
				tr::lng_exd_kpm_needs_library(tr::now),
				st::windowSubTextFg->c,
				PwSurface(0.08) });
		}
		_description.setMarkedText(
			st::defaultTextStyle,
			WithLinks(item.description),
			Ui::ItemTextDefaultOptions());
		_icon = Ui::CreateChild<Ui::AbstractButton>(this);
		_icon->setAttribute(Qt::WA_TransparentForMouseEvents);
		SetupPluginIcon(
			_icon,
			controller,
			item.icon,
			Px(44),
			0,
			[=] { return isOver() ? PwSurface(0.08) : PwSurface(0.04); });
		_install = Ui::CreateChild<PwPillButton>(
			this,
			rpl::single(installText),
			nullptr,
			primary);
		_install->setClickedCallback(std::move(install));
		setClickedCallback(std::move(open));
		resize(width(), Px(180));
	}

protected:
	void mouseMoveEvent(QMouseEvent *e) override {
		setLink(findLink(e->pos()));
		AbstractButton::mouseMoveEvent(e);
	}

	void leaveEventHook(QEvent *e) override {
		setLink(nullptr);
		AbstractButton::leaveEventHook(e);
	}

	void mousePressEvent(QMouseEvent *e) override {
		_pressedLink = (e->button() == Qt::LeftButton)
			? findLink(e->pos())
			: nullptr;
		if (!_pressedLink) {
			AbstractButton::mousePressEvent(e);
		}
	}

	void mouseReleaseEvent(QMouseEvent *e) override {
		if (const auto link = base::take(_pressedLink)) {
			if (link == findLink(e->pos())) {
				ActivatePluginLink(_controller, link, e->button());
			}
			return;
		}
		AbstractButton::mouseReleaseEvent(e);
	}

	void resizeEvent(QResizeEvent *e) override {
		const auto padding = Px(14);
		_icon->moveToLeft(padding, padding);
		_install->moveToLeft(
			width() - padding - _install->width(),
			height() - padding - _install->height());
	}

	void paintEvent(QPaintEvent *e) override {
		auto p = Painter(this);
		auto hq = PainterHighQualityEnabler(p);
		const auto radius = Px(18);
		p.setPen(Qt::NoPen);
		p.setBrush(isOver() ? PwSurface(0.08) : PwSurface(0.04));
		p.drawRoundedRect(rect(), radius, radius);
		auto tags = _tags;
		if (isOver()) {
			for (auto &tag : tags) {
				tag.bg = PwSurface(0.14);
			}
		}
		const auto padding = Px(14);
		const auto iconSize = Px(44);
		const auto textLeft = padding + iconSize + Px(12);
		const auto nameWidth = std::max(width() - textLeft - padding, 0);
		const auto nameTop = padding
			+ (iconSize - st::semiboldFont->height - st::normalFont->height) / 2;
		p.setPen(st::windowFg);
		p.setFont(st::semiboldFont);
		p.drawText(
			textLeft,
			nameTop + st::semiboldFont->ascent,
			st::semiboldFont->elided(_name, nameWidth));
		PlaceMetaLabel(
			_metaLabel,
			textLeft,
			nameTop + st::semiboldFont->height,
			nameWidth);
		const auto descTop = padding + iconSize + Px(10);
		p.setPen(st::windowFg);
		_description.draw(p, {
			.position = { padding, descTop },
			.availableWidth = width() - padding * 2,
			.palette = &st::defaultTextPalette,
			.now = crl::now(),
			.elisionLines = 2,
		});
		PwPaintTags(
			p,
			tags,
			padding,
			height() - padding - (_install->height() + st::normalFont->height + Px(4)) / 2,
			_install->x() - Px(8));
	}

private:
	[[nodiscard]] ClickHandlerPtr findLink(QPoint point) const {
		const auto padding = Px(14);
		auto request = Ui::Text::StateRequestElided();
		request.lines = 2;
		return _description.getStateElided(
			point - QPoint(padding, padding + Px(44) + Px(10)),
			width() - padding * 2,
			request).link;
	}
	void setLink(ClickHandlerPtr link) {
		if (_overLink != link) {
			_overLink = link;
			update();
		}
	}

	const not_null<Window::SessionController*> _controller;
	ClickHandlerPtr _overLink;
	ClickHandlerPtr _pressedLink;
	QString _name;
	QString _meta;
	Ui::FlatLabel *_metaLabel = nullptr;
	std::vector<PwTag> _tags;
	Ui::Text::String _description;
	Ui::AbstractButton *_icon = nullptr;
	PwPillButton *_install = nullptr;

};

class KpmGrid final : public Ui::RpWidget {
public:
	using RpWidget::RpWidget;

	void clear() {
		for (const auto card : _cards) {
			delete card.get();
		}
		_cards.clear();
	}

	void add(not_null<Ui::RpWidget*> card) {
		_cards.push_back(card);
		card->show();
	}

protected:
	int resizeGetHeight(int newWidth) override {
		if (_cards.empty()) {
			return 0;
		}
		const auto gap = Px(10);
		const auto columns = std::max(1, (newWidth + gap) / (Px(250) + gap));
		const auto cardWidth = (newWidth - gap * (columns - 1)) / columns;
		auto top = 0;
		auto rowHeight = 0;
		for (auto i = 0; i != int(_cards.size()); ++i) {
			const auto column = i % columns;
			if (column == 0 && i > 0) {
				top += rowHeight + gap;
			}
			const auto card = _cards[i];
			card->resize(cardWidth, card->height());
			card->moveToLeft(column * (cardWidth + gap), top);
			rowHeight = card->height();
		}
		return top + rowHeight;
	}

private:
	std::vector<not_null<Ui::RpWidget*>> _cards;

};

void SetupKpmCatalog(
		not_null<Ui::RpWidget*> page,
		not_null<Window::SessionController*> controller,
		Fn<void()> back,
		bool exd = false) {
	struct State {
		std::vector<KpmItem> items;
		std::map<QString, QString> installed;
		QString query;
		QString status;
		int shown = kKpmPageSize;
		bool loading = false;
		bool failed = false;
		rpl::event_stream<> changes;
	};
	const auto state = page->lifetime().make_state<State>();
	const auto manager = page->lifetime().make_state<QNetworkAccessManager>();
	page->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(page);
		p.fillRect(page->rect(), st::boxBg);
	}, page->lifetime());

	const auto header = Ui::CreateChild<Ui::RpWidget>(page);
	const auto backButton = Ui::CreateChild<PwIconButton>(
		header,
		st::infoTopBarBackIcon,
		40);
	backButton->setClickedCallback(back);
	const auto title = Ui::CreateChild<Ui::FlatLabel>(
		header,
		exd ? tr::lng_exd_catalog_title() : tr::lng_exd_kpm_title(),
		st::exdUpdateCardTitle);
	title->setTextColorOverride(st::windowFg->c);

	const auto searchWrap = Ui::CreateChild<Ui::RpWidget>(page);
	searchWrap->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(searchWrap);
		auto hq = PainterHighQualityEnabler(p);
		p.setPen(Qt::NoPen);
		p.setBrush(PwSurface(0.05));
		p.drawRoundedRect(
			searchWrap->rect(),
			searchWrap->height() / 2.,
			searchWrap->height() / 2.);
		st::menuIconSearch.paint(
			p,
			Px(10),
			(searchWrap->height() - st::menuIconSearch.height()) / 2,
			searchWrap->width(),
			st::windowSubTextFg->c);
	}, searchWrap->lifetime());
	const auto search = Ui::CreateChild<Ui::InputField>(
		searchWrap,
		st::defaultMultiSelectSearchField,
		tr::lng_exd_kpm_search());
	search->changes() | rpl::on_next([=] {
		state->query = search->getLastText().trimmed();
		state->shown = kKpmPageSize;
		state->changes.fire({});
	}, search->lifetime());

	const auto chips = Ui::CreateChild<Ui::RpWidget>(page);
	auto chipList = std::vector<not_null<PwChip*>>();
	const auto addChip = [&](QString text, QString status) {
		const auto chip = Ui::CreateChild<PwChip>(
			chips,
			std::move(text),
			[=] { return state->status == status; });
		chip->setClickedCallback([=] {
			state->status = status;
			state->shown = kKpmPageSize;
			state->changes.fire({});
		});
		chipList.push_back(chip);
	};
	addChip(tr::lng_exd_kpm_all(tr::now), QString());
	if (exd) {
		for (const auto &category : ExdCatalogCategories()) {
			addChip(ExdCategoryTitle(category), category);
		}
	} else {
		for (const auto &status : {
				u"utilities"_q,
				u"customization"_q,
				u"fun"_q,
				u"informational"_q,
				u"messages"_q,
				u"library"_q }) {
			addChip(KpmStatusTitle(status), status);
		}
	}
	const auto chipsOrder = page->lifetime().make_state<
		std::vector<not_null<PwChip*>>>(std::move(chipList));
	chips->widthValue() | rpl::on_next([=](int width) {
		auto left = 0;
		auto top = 0;
		for (const auto chip : *chipsOrder) {
			if (left > 0 && left + chip->width() > width) {
				left = 0;
				top += chip->height() + Px(6);
			}
			chip->moveToLeft(left, top);
			left += chip->width() + Px(6);
		}
		const auto last = chipsOrder->back();
		chips->resize(width, top + last->height());
	}, chips->lifetime());

	const auto scroll = Ui::CreateChild<Ui::ScrollArea>(
		page,
		st::defaultScrollArea);
	const auto inner = scroll->setOwnedWidget(
		object_ptr<Ui::VerticalLayout>(scroll));
	if (exd) {
		const auto actions = inner->add(
			object_ptr<Ui::RpWidget>(inner),
			style::margins(0, Px(4), 0, Px(6)));
		actions->resize(actions->width(), Px(38));
		const auto publish = Ui::CreateChild<PwPillButton>(
			actions,
			tr::lng_exd_catalog_publish(),
			nullptr,
			true);
		const auto port = Ui::CreateChild<PwPillButton>(
			actions,
			tr::lng_exd_catalog_port(),
			nullptr,
			false);
		actions->widthValue() | rpl::on_next([=] {
			publish->moveToLeft(0, 0);
			port->moveToLeft(publish->width() + Px(8), 0);
		}, actions->lifetime());
		const auto openBot = [](QString start) {
			UrlClickHandler::Open(
				u"tg://resolve?domain=exDesktop_bot&start="_q + start);
		};
		publish->setClickedCallback([=] { openBot(u"suggest"_q); });
		port->setClickedCallback([=] { openBot(u"port"_q); });
	} else {
		inner->add(
			object_ptr<Ui::FlatLabel>(
				inner,
				tr::lng_exd_kpm_optimize_about(),
				st::exdUpdateCardText),
			style::margins(0, Px(4), 0, Px(8)));
	}
	const auto status = inner->add(
		object_ptr<Ui::FlatLabel>(
			inner,
			QString(),
			st::exdUpdateCardText),
		style::margins(0, Px(4), 0, Px(10)));
	const auto grid = inner->add(object_ptr<KpmGrid>(inner));
	const auto more = inner->add(
		object_ptr<Ui::RpWidget>(inner),
		style::margins(0, Px(12), 0, Px(20)));
	more->resize(more->width(), Px(38));
	const auto moreButton = Ui::CreateChild<PwPillButton>(
		more,
		tr::lng_exd_kpm_more(),
		nullptr,
		false);
	more->widthValue() | rpl::on_next([=](int width) {
		moreButton->moveToLeft((width - moreButton->width()) / 2, 0);
	}, moreButton->lifetime());
	moreButton->setClickedCallback([=] {
		state->shown += kKpmPageSize;
		state->changes.fire({});
	});

	const auto relayout = [=] {
		const auto size = page->size();
		header->setGeometry(0, 0, size.width(), Px(56));
		backButton->moveToLeft(Px(8), Px(8));
		title->resizeToWidth(std::max(size.width() - Px(64), 1));
		title->moveToLeft(Px(56), (Px(56) - title->height()) / 2);
		const auto content = std::min(size.width() - Px(32), Px(1100));
		const auto left = (size.width() - content) / 2;
		searchWrap->setGeometry(left, Px(60), content, Px(40));
		search->setGeometry(
			Px(34),
			(Px(40) - search->height()) / 2,
			content - Px(44),
			search->height());
		chips->resizeToWidth(content);
		chips->moveToLeft(left, Px(112));
		const auto top = Px(112) + chips->height() + Px(12);
		scroll->setGeometry(left, top, content, size.height() - top);
		inner->resizeToWidth(content);
	};
	page->sizeValue() | rpl::on_next(relayout, page->lifetime());
	chips->heightValue() | rpl::on_next(relayout, chips->lifetime());

	const auto fill = [=] {
		grid->clear();
		for (const auto chip : *chipsOrder) {
			chip->update();
		}
		if (state->loading) {
			for (auto i = 0; i != 6; ++i) {
				const auto card = Ui::CreateChild<LoadingSkeleton>(
					grid,
					LoadingSkeleton::Shape::Rows);
				card->setRows(1);
				grid->add(card);
			}
		}
		if (state->loading || state->failed) {
			status->setText(state->loading
				? tr::lng_exd_kpm_loading(tr::now)
				: tr::lng_exd_kpm_failed(tr::now));
			more->hide();
			inner->resizeToWidth(inner->width());
			return;
		}
		auto matched = std::vector<const KpmItem*>();
		const auto query = state->query.toLower();
		for (const auto &item : state->items) {
			if (!state->status.isEmpty() && item.status != state->status) {
				continue;
			}
			if (!query.isEmpty()
				&& !item.name.toLower().contains(query)
				&& !item.id.toLower().contains(query)
				&& !item.author.toLower().contains(query)
				&& !item.description.toLower().contains(query)) {
				continue;
			}
			matched.push_back(&item);
		}
		auto updates = std::vector<KpmItem>();
		for (const auto &item : state->items) {
			if (KpmInstallText(item, state->installed)
				== tr::lng_exd_kpm_update(tr::now)) {
				updates.push_back(item);
			}
		}
		auto line = TextWithEntities{ matched.empty()
			? tr::lng_exd_kpm_empty(tr::now)
			: (tr::lng_exd_kpm_count(tr::now)
				+ u": "_q
				+ QString::number(matched.size())) };
		if (!updates.empty()) {
			line.append(u" \u00B7 "_q).append(Ui::Text::Link(
				tr::lng_exd_kpm_update_all(
					tr::now,
					lt_amount,
					QString::number(updates.size())),
				u"internal:exd_kpm_update_all"_q));
		}
		status->setMarkedText(line);
		status->setClickHandlerFilter([=](const auto &...) {
			for (const auto &item : updates) {
				KpmInstall(controller, manager, item);
			}
			return false;
		});
		const auto count = std::min(int(matched.size()), state->shown);
		for (auto i = 0; i != count; ++i) {
			const auto item = *matched[i];
			const auto text = KpmInstallText(item, state->installed);
			const auto same = (text == tr::lng_exd_kpm_installed(tr::now));
			grid->add(Ui::CreateChild<KpmCard>(
				grid,
				controller,
				item,
				text,
				!same,
				[=] { ShowKpmDetails(controller, manager, item); },
				[=] {
					if (same) {
						ShowKpmDetails(controller, manager, item);
					} else {
						KpmInstall(controller, manager, item);
					}
				}));
		}
		more->setVisible(int(matched.size()) > count);
		inner->resizeToWidth(inner->width());
	};
	state->changes.events() | rpl::on_next(fill, page->lifetime());

	const auto load = [=] {
		state->loading = true;
		state->failed = false;
		state->installed = KpmInstalled();
		state->changes.fire({});
		auto urls = QStringList();
		if (exd) {
			urls.push_back(QString::fromLatin1(kExdCatalogUrl));
		} else {
			for (const auto &base : KpmBases()) {
				urls.push_back(base + u"store.json"_q);
			}
		}
		const auto weak = base::make_weak(page);
		KpmFetch(manager, urls, [=](QByteArray data) {
			if (!weak) {
				return;
			}
			if (exd) {
				state->items = ExdCatalogParse(data);
			} else {
				Exd::PluginTrust::KpmRemember(data);
				state->items = KpmParse(data);
				KpmCatalog() = state->items;
			}
			state->loading = false;
			state->failed = state->items.empty();
			state->changes.fire({});
		}, [=] {
			if (!weak) {
				return;
			}
			state->loading = false;
			state->failed = true;
			state->changes.fire({});
		});
	};
	listChanges(
	) | rpl::on_next([=] {
		crl::on_main(page, [=] {
			state->installed = KpmInstalled();
			state->changes.fire({});
		});
	}, page->lifetime());
	page->shownValue(
	) | rpl::filter([](bool shown) {
		return shown;
	}) | rpl::on_next([=] {
		if (state->items.empty() && !state->loading) {
			load();
		}
	}, page->lifetime());
}

// Collection
struct KpmCollection {
	QString name;
	QString author;
	QString description;
	QStringList plugins;
};

[[nodiscard]] std::optional<KpmCollection> KpmCollectionRead(
		const QString &path) {
	constexpr auto kMaxSize = 1024 * 1024;
	constexpr auto kMaxPlugins = 200;
	auto file = QFile(path);
	if (file.size() > kMaxSize || !file.open(QIODevice::ReadOnly)) {
		return std::nullopt;
	}
	const auto object = QJsonDocument::fromJson(file.readAll()).object();
	const auto metadata = object.value(u"metadata"_q).toObject();
	auto result = KpmCollection{
		.name = metadata.value(u"name"_q).toString().simplified().left(64),
		.author = metadata.value(u"author"_q).toString().simplified().left(64),
		.description = metadata.value(
			u"description"_q).toString().trimmed().left(500),
	};
	const auto list = object.contains(u"plugins"_q)
		? object.value(u"plugins"_q).toArray()
		: object.value(u"links"_q).toArray();
	for (const auto &value : list) {
		auto id = value.isObject()
			? value.toObject().value(u"id"_q).toString(
				value.toObject().value(u"plugin_id"_q).toString())
			: value.toString();
		const auto prefix = u"tg://kpm_install?"_q;
		if (id.startsWith(prefix)) {
			id = QUrlQuery(id.mid(prefix.size())).queryItemValue(
				u"plugin"_q,
				QUrl::FullyDecoded);
		}
		id = id.trimmed();
		if (!id.isEmpty()
			&& id != u"kangel_plugins_manager"_q
			&& !result.plugins.contains(id)
			&& result.plugins.size() < kMaxPlugins) {
			result.plugins.push_back(id);
		}
	}
	if (result.plugins.isEmpty()) {
		return std::nullopt;
	}
	return result;
}

void ShowKpmCollectionBox(
		not_null<Window::SessionController*> controller,
		not_null<QNetworkAccessManager*> manager,
		const KpmCollection &data) {
	PwShowBox(controller, Box([=](not_null<Ui::GenericBox*> box) {
		struct State {
			base::flat_set<QString> chosen;
			rpl::variable<QString> action;
		};
		const auto state = box->lifetime().make_state<State>();
		const auto installed = KpmInstalled();
		const auto &catalog = KpmCatalog();
		box->setTitle(rpl::single(data.name.isEmpty()
			? tr::lng_exd_kpm_collection(tr::now)
			: data.name));
		box->setWidth(st::boxWideWidth);
		const auto content = box->verticalLayout();
		const auto side = st::boxRowPadding.left();
		auto about = tr::lng_exd_kpm_collection_count(
			tr::now,
			lt_amount,
			QString::number(data.plugins.size()));
		if (!data.author.isEmpty()) {
			about = data.author + u" \xB7 "_q + about;
		}
		content->add(
			object_ptr<Ui::FlatLabel>(content, about, st::exdWideSubtitle),
			style::margins(side, 0, side, Px(8)));
		if (!data.description.isEmpty()) {
			content->add(
				object_ptr<Ui::FlatLabel>(
					content,
					data.description,
					st::boxLabel),
				style::margins(side, 0, side, Px(8)));
		}
		const auto refresh = [=] {
			state->action = state->chosen.empty()
				? tr::lng_exd_kpm_install(tr::now)
				: (tr::lng_exd_kpm_install(tr::now)
					+ u" ("_q
					+ QString::number(state->chosen.size())
					+ ')');
		};
		const auto count = int(data.plugins.size());
		for (auto i = 0; i != count; ++i) {
			const auto id = data.plugins[i];
			const auto item = ranges::find(catalog, id, &KpmItem::id);
			const auto found = (item != end(catalog));
			const auto text = !found
				? tr::lng_exd_kpm_collection_missing(tr::now)
				: (KpmFindInstalled(installed, id) != end(installed))
				? tr::lng_exd_kpm_installed(tr::now)
				: item->version;
			const auto can = found
				&& (KpmFindInstalled(installed, id) == end(installed));
			if (can) {
				state->chosen.emplace(id);
			}
			const auto row = content->add(
				object_ptr<WideBox::ToggleRow>(
					content,
					found ? item->name : id,
					text,
					can,
					!i,
					i + 1 == count),
				style::margins(
					side - Px(8),
					i ? Md3::RowGap() : 0,
					side - Px(8),
					0),
				style::al_justify);
			if (!found) {
				row->setAttribute(Qt::WA_TransparentForMouseEvents);
			}
			row->setChanged([=](bool value) {
				if (value) {
					state->chosen.emplace(id);
				} else {
					state->chosen.remove(id);
				}
				refresh();
			});
		}
		content->add(
			object_ptr<Ui::FixedHeightWidget>(content, Px(8)));
		refresh();
		box->addButton(state->action.value(), [=] {
			const auto chosen = state->chosen;
			box->closeBox();
			const auto installed = KpmInstalled();
			auto visited = base::flat_set<QString>();
			const auto catalog = KpmCatalog();
			for (const auto &id : data.plugins) {
				const auto i = ranges::find(catalog, id, &KpmItem::id);
				if (chosen.contains(id) && i != end(catalog)) {
					KpmInstallTree(
						controller,
						manager,
						*i,
						installed,
						visited);
				}
			}
		});
		box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
	}));
	ShowKpmNotice(controller, nullptr);
}

} // namespace

bool IsKpmFile(const QString &path) {
	return path.endsWith(u".kpm"_q, Qt::CaseInsensitive);
}

void ShowKpmCollection(
		not_null<Window::SessionController*> controller,
		const QString &path) {
	const auto data = KpmCollectionRead(path);
	if (!data) {
		controller->showToast(tr::lng_exd_kpm_collection_bad(tr::now));
		return;
	} else if (!Started()) {
		controller->showToast(tr::lng_exd_plugins_engine_off(tr::now));
		return;
	}
	static const auto manager = new QNetworkAccessManager(qApp);
	if (!KpmCatalog().empty()) {
		ShowKpmCollectionBox(controller, manager, *data);
		return;
	}
	controller->showToast(tr::lng_exd_kpm_collection_loading(tr::now));
	auto urls = QStringList();
	for (const auto &base : KpmBases()) {
		urls.push_back(base + u"store.json"_q);
	}
	const auto weak = base::make_weak(controller);
	const auto collection = *data;
	KpmFetch(manager, urls, [=](QByteArray bytes) {
		Exd::PluginTrust::KpmRemember(bytes);
		KpmCatalog() = KpmParse(bytes);
		if (const auto strong = weak.get()) {
			ShowKpmCollectionBox(strong, manager, collection);
		}
	}, [=] {
		if (const auto strong = weak.get()) {
			strong->showToast(tr::lng_exd_kpm_download_failed(tr::now));
		}
	});
}

void FillPluginsPage(
		not_null<Ui::RpWidget*> root,
		not_null<Window::SessionController*> controller,
		Fn<void()> back) {
	const auto page = (back != nullptr);
	const auto state = root->lifetime().make_state<PwState>();
	state->entries = PwLoad();
	state->sort = PwSort(std::clamp(
		Exd::Int(u"plugins_window_sort"_q),
		0,
		3));
	state->grid = !Exd::Bool(u"plugins_compact_view"_q);

	const auto layers = root->lifetime().make_state<Ui::LayerManager>(
		root);
	layers->setHideByBackgroundClick(true);
	if (!page) {
		PwShowOverride = layers->uiShow();
		PwShowRoot = root.get();
		root->lifetime().add([] {
			PwShowOverride.reset();
			PwShowRoot = nullptr;
		});
	}

	const auto detailWidthValue = root->lifetime().make_state<int>(Px(330));

	// Side
	const auto side = Ui::CreateChild<Ui::RpWidget>(root);
	side->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(side);
		p.fillRect(side->rect(), st::boxBg);
	}, side->lifetime());
	const auto sideScroll = Ui::CreateChild<Ui::ScrollArea>(
		side,
		st::defaultScrollArea);
	const auto sideInner = sideScroll->setOwnedWidget(
		object_ptr<Ui::VerticalLayout>(sideScroll));

	const auto title = sideInner->add(
		object_ptr<Ui::FlatLabel>(
			sideInner,
			tr::lng_exd_plugins(),
			st::exdUpdateCardTitle),
		page
			? style::margins(Px(56), Px(16), Px(20), Px(16))
			: style::margins(Px(20), Px(22), Px(20), Px(14)));
	title->setTextColorOverride(st::windowFg->c);
	if (page) {
		const auto button = Ui::CreateChild<PwIconButton>(
			sideInner,
			st::infoTopBarBackIcon,
			40);
		title->geometryValue() | rpl::on_next([=](QRect geometry) {
			button->moveToLeft(
				Px(8),
				geometry.y() + (geometry.height() - button->height()) / 2);
			button->raise();
		}, button->lifetime());
		button->setClickedCallback([=] {
			crl::on_main(root, back);
		});
		button->show();
	}

	const auto engine = sideInner->add(
		object_ptr<Ui::RpWidget>(sideInner),
		style::margins(Px(12), 0, Px(12), Px(2)));
	engine->resize(engine->width(), Px(60));
	const auto engineOn = Exd::Bool(u"plugins_enabled"_q);
	const auto engineToggle = Ui::CreateChild<PwToggle>(engine, engineOn);
	engine->widthValue() | rpl::on_next([=](int w) {
		engineToggle->moveToLeft(
			w - engineToggle->width() - Px(10),
			(engine->height() - engineToggle->height()) / 2);
	}, engine->lifetime());
	engine->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(engine);
		auto hq = PainterHighQualityEnabler(p);
		p.fillPath(
			PwGroupPath(QRectF(engine->rect()), true, false),
			PwGroupFill(false));
		const auto status = !Exd::Plugins::Available()
			? tr::lng_exd_pw_engine_missing(tr::now)
			: (Exd::Bool(u"plugins_enabled"_q)
				&& Exd::Plugins::Started())
			? tr::lng_exd_pw_engine_on(tr::now)
			: tr::lng_exd_pw_engine_off(tr::now);
		const auto textWidth = engineToggle->x() - Px(22);
		p.setPen(st::windowFg);
		p.setFont(st::semiboldFont);
		p.drawText(
			Px(14),
			Px(10) + st::semiboldFont->ascent,
			st::semiboldFont->elided(
				tr::lng_exd_pw_engine(tr::now),
				textWidth));
		p.setPen(st::windowSubTextFg);
		p.setFont(st::normalFont);
		p.drawText(
			Px(14),
			Px(12) + st::semiboldFont->height + st::normalFont->ascent,
			st::normalFont->elided(status, textWidth));
	}, engine->lifetime());
	engineToggle->changes(
	) | rpl::on_next([=](bool value) {
		Exd::Config::Instance().setBool(u"plugins_enabled"_q, value);
		PwShowBox(controller, Ui::MakeConfirmBox({
			.text = tr::lng_exd_restart_required(),
			.confirmed = [] { Core::Restart(); },
			.confirmText = tr::lng_exd_restart(),
		}));
	}, engineToggle->lifetime());

	const auto engineSettings = sideInner->add(
		object_ptr<PwNavButton>(
			sideInner,
			st::menuIconSettings,
			tr::lng_exd_pw_engine_settings(tr::now),
			-1,
			[=] { return state->engineOpen; }),
		style::margins(Px(12), 0, Px(12), Px(2)));
	engineSettings->setGroup(false, false);
	const auto exdCatalogNav = sideInner->add(
		object_ptr<PwNavButton>(
			sideInner,
			st::menuIconDownload,
			tr::lng_exd_catalog_nav(tr::now),
			-1,
			[=] { return state->catalogOpen && state->exdCatalog; }),
		style::margins(Px(12), 0, Px(12), Px(2)));
	exdCatalogNav->setGroup(false, false);
	const auto catalogNav = sideInner->add(
		object_ptr<PwNavButton>(
			sideInner,
			st::menuIconStoriesSavedSection,
			tr::lng_exd_kpm_nav(tr::now),
			-1,
			[=] { return state->catalogOpen && !state->exdCatalog; }),
		style::margins(Px(12), 0, Px(12), Px(2)));
	catalogNav->setGroup(false, false);
	const auto portsNav = sideInner->add(
		object_ptr<PwNavButton>(
			sideInner,
			st::menuIconExdAi,
			tr::lng_exd_port_list(tr::now),
			int(PortedFiles().size()),
			[=] { return state->portsOpen; }),
		style::margins(Px(12), 0, Px(12), Px(4)));
	portsNav->setGroup(false, true);
	sideInner->add(
		object_ptr<Ui::FlatLabel>(
			sideInner,
			tr::lng_exd_pw_filters(),
			st::defaultSubsectionTitle),
		style::margins(Px(22), Px(14), Px(22), Px(6)));
	const auto catalogPage = Ui::CreateChild<Ui::RpWidget>(root);
	catalogPage->hide();
	const auto exdCatalogPage = Ui::CreateChild<Ui::RpWidget>(root);
	exdCatalogPage->hide();
	const auto enginePage = Ui::CreateChild<Ui::RpWidget>(root);
	enginePage->hide();
	enginePage->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(enginePage);
		p.fillRect(enginePage->rect(), st::boxBg);
	}, enginePage->lifetime());
	const auto engineHeader = Ui::CreateChild<Ui::RpWidget>(enginePage);
	engineHeader->resize(engineHeader->width(), Px(56));
	const auto engineBack = Ui::CreateChild<PwIconButton>(
		engineHeader,
		st::infoTopBarBackIcon,
		40);
	const auto engineTitle = Ui::CreateChild<Ui::FlatLabel>(
		engineHeader,
		tr::lng_exd_pw_engine_settings(),
		st::exdUpdateCardTitle);
	engineTitle->setTextColorOverride(st::windowFg->c);
	const auto engineScroll = Ui::CreateChild<Ui::ScrollArea>(
		enginePage,
		st::defaultScrollArea);
	const auto engineInner = engineScroll->setOwnedWidget(
		object_ptr<Ui::VerticalLayout>(engineScroll));
	const auto engineFilled = root->lifetime().make_state<bool>(false);
	enginePage->sizeValue() | rpl::on_next([=](QSize size) {
		engineHeader->setGeometry(0, 0, size.width(), Px(56));
		engineBack->moveToLeft(Px(8), Px(8));
		engineTitle->resizeToWidth(std::max(size.width() - Px(64), 1));
		engineTitle->moveToLeft(
			Px(56),
			(Px(56) - engineTitle->height()) / 2);
		engineScroll->setGeometry(
			0,
			Px(56),
			size.width(),
			size.height() - Px(56));
		const auto inner = std::min(size.width() - Px(32), Px(1100));
		engineInner->resizeToWidth(inner);
		engineInner->moveToLeft((size.width() - inner) / 2, 0);
	}, enginePage->lifetime());
	const auto crossfade = [=]() -> Ui::RpWidget* {
		if (anim::Disabled() || enginePage->width() <= 0) {
			return nullptr;
		}
		const auto rect = enginePage->geometry();
		const auto shot = Ui::GrabWidget(root, rect);
		const auto cover = Ui::CreateChild<Ui::RpWidget>(root);
		cover->setAttribute(Qt::WA_TransparentForMouseEvents);
		cover->setGeometry(rect);
		const auto animation = cover->lifetime().make_state<
			Ui::Animations::Simple>();
		cover->paintRequest() | rpl::on_next([=] {
			const auto progress = animation->value(1.);
			auto p = QPainter(cover);
			p.setOpacity(1. - progress);
			p.drawPixmap(
				int(base::SafeRound(Px(16) * progress)),
				0,
				shot);
		}, cover->lifetime());
		cover->show();
		cover->raise();
		animation->start([=] {
			cover->update();
			if (!animation->animating()) {
				crl::on_main(cover, [=] { delete cover; });
			}
		}, 0., 1., st::slideDuration, anim::easeOutCubic);
		return cover;
	};
	const auto showEngine = [=](bool show) {
		if (state->engineOpen == show) {
			return;
		}
		const auto cover = crossfade();
		if (show && !*engineFilled) {
			*engineFilled = true;
			::Settings::FillExdPluginsEngine(engineInner, controller);
			for (const auto child : engineInner->findChildren<QWidget*>()) {
				if (!child->testAttribute(Qt::WA_WState_ExplicitShowHide)) {
					child->show();
				}
			}
			engineInner->resizeToWidth(engineInner->width());
		}
		state->engineOpen = show;
		if (show) {
			state->catalogOpen = false;
			state->portsOpen = false;
		}
		state->changes.fire({});
		if (cover) {
			cover->raise();
		}
	};
	engineBack->setClickedCallback([=] { showEngine(false); });
	engineSettings->setClickedCallback([=] { showEngine(true); });
	if (qApp->property("exd_open_engine").toBool()) {
		qApp->setProperty("exd_open_engine", false);
		crl::on_main(root, [=] { showEngine(true); });
	}
	// Ports
	const auto portsPage = Ui::CreateChild<Ui::RpWidget>(root);
	portsPage->hide();
	portsPage->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(portsPage);
		p.fillRect(portsPage->rect(), st::boxBg);
	}, portsPage->lifetime());
	const auto portsHeader = Ui::CreateChild<Ui::RpWidget>(portsPage);
	const auto portsBack = Ui::CreateChild<PwIconButton>(
		portsHeader,
		st::infoTopBarBackIcon,
		40);
	const auto portsBody = Ui::CreateChild<Ui::RpWidget>(portsPage);
	const auto portsTitle = portsPage->lifetime().make_state<QString>();
	const auto portsStatus = portsPage->lifetime().make_state<QString>();
	const auto portsContent = portsPage->lifetime().make_state<
		object_ptr<Ui::RpWidget>>(nullptr);
	portsHeader->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(portsHeader);
		const auto left = Px(56);
		const auto width = std::max(portsHeader->width() - left - Px(16), 1);
		const auto &font = portsStatus->isEmpty()
			? st::exdUpdateCardTitle.style.font
			: st::semiboldFont;
		const auto &sub = st::normalFont;
		const auto block = font->height
			+ (portsStatus->isEmpty() ? 0 : sub->height);
		const auto top = (portsHeader->height() - block) / 2;
		p.setPen(st::windowFg);
		p.setFont(font);
		p.drawText(
			left,
			top + font->ascent,
			font->elided(*portsTitle, width));
		if (!portsStatus->isEmpty()) {
			p.setPen(st::windowSubTextFg);
			p.setFont(sub);
			p.drawText(
				left,
				top + font->height + sub->ascent,
				sub->elided(*portsStatus, width));
		}
	}, portsHeader->lifetime());
	const auto placePorts = [=] {
		const auto size = portsPage->size();
		if (size.width() <= 0) {
			return;
		}
		portsHeader->setGeometry(0, 0, size.width(), Px(56));
		portsBack->moveToLeft(Px(8), Px(8));
		portsBody->setGeometry(
			0,
			Px(56),
			size.width(),
			std::max(size.height() - Px(56), 0));
		if (*portsContent) {
			(*portsContent)->setGeometry(portsBody->rect());
		}
	};
	portsPage->sizeValue() | rpl::on_next(
		placePorts,
		portsPage->lifetime());
	const auto fillPorts = [=] {
		portsContent->destroy();
		*portsStatus = QString();
		if (!state->portTopic.isEmpty()) {
			const auto topic = Exd::AiTopicFind(state->portTopic);
			*portsTitle = topic
				? Exd::AiTopicTitle(*topic)
				: tr::lng_exd_port_list(tr::now);
			*portsContent = CreatePortView(
				portsBody,
				controller,
				state->portTopic,
				crl::guard(portsPage, [=](QString text) {
					*portsStatus = text;
					portsHeader->update();
				}));
		}
		if (!*portsContent) {
			state->portTopic = QString();
			*portsTitle = tr::lng_exd_port_list(tr::now);
			auto content = object_ptr<Ui::RpWidget>(portsBody);
			const auto raw = content.data();
			const auto scroll = Ui::CreateChild<Ui::ScrollArea>(
				raw,
				st::defaultScrollArea);
			const auto list = scroll->setOwnedWidget(
				object_ptr<Ui::VerticalLayout>(scroll));
			FillPortedPlugins(list, controller);
			PortGap(list, 12);
			raw->sizeValue() | rpl::on_next([=](QSize size) {
				if (size.width() <= 0) {
					return;
				}
				scroll->setGeometry(QRect(QPoint(), size));
				const auto inner = std::min(
					size.width() - Px(12),
					Px(1100));
				list->resizeToWidth(inner);
				list->moveToLeft((size.width() - inner) / 2, 0);
			}, raw->lifetime());
			scroll->show();
			list->showChildren();
			*portsContent = std::move(content);
		}
		placePorts();
		(*portsContent)->show();
		portsHeader->update();
	};
	const auto showPorts = [=](bool show, const QString &topic) {
		if (state->portsOpen == show && (!show || state->portTopic == topic)) {
			return;
		}
		const auto cover = crossfade();
		state->portsOpen = show;
		state->portTopic = topic;
		if (show) {
			state->engineOpen = false;
			state->catalogOpen = false;
			fillPorts();
		}
		state->changes.fire({});
		if (show && !topic.isEmpty() && *portsContent) {
			(*portsContent)->setFocus();
		}
		if (cover) {
			cover->raise();
		}
		layers->raise();
	};
	portsBack->setClickedCallback([=] {
		crl::on_main(portsPage, [=] {
			showPorts(!state->portTopic.isEmpty(), QString());
		});
	});
	portsNav->setClickedCallback([=] { showPorts(true, QString()); });
	PwOpenPort = [=](QString topic) {
		crl::on_main(root, [=] { showPorts(true, topic); });
	};
	root->lifetime().add([] { PwOpenPort = nullptr; });
	if (qApp->property("exd_open_ports").toBool()) {
		qApp->setProperty("exd_open_ports", false);
		crl::on_main(root, [=] { showPorts(true, QString()); });
	}
	const auto showCatalogPtr = root->lifetime().make_state<
		Fn<void(bool, bool)>>();
	const auto showCatalog = [=](bool show, bool exd) {
		if (state->catalogOpen == show
			&& (!show || state->exdCatalog == exd)) {
			return;
		}
		const auto cover = crossfade();
		state->catalogOpen = show;
		if (show) {
			state->exdCatalog = exd;
		}
		if (show) {
			state->engineOpen = false;
			state->portsOpen = false;
		}
		state->changes.fire({});
		if (cover) {
			cover->raise();
		}
		layers->raise();
		if (show && !exd) {
			crl::on_main(root, [=] {
				ShowKpmNotice(controller, crl::guard(root, [=] {
					showCatalogPtr->operator()(false, false);
				}));
				layers->raise();
			});
		}
	};
	*showCatalogPtr = showCatalog;
	SetupKpmCatalog(catalogPage, controller, [=] {
		showCatalog(false, false);
	});
	SetupKpmCatalog(exdCatalogPage, controller, [=] {
		showCatalog(false, true);
	}, true);
	catalogNav->setClickedCallback([=] { showCatalog(true, false); });
	exdCatalogNav->setClickedCallback([=] { showCatalog(true, true); });
	if (qApp->property("exd_open_exd_catalog").toBool()) {
		qApp->setProperty("exd_open_exd_catalog", false);
		crl::on_main(root, [=] { showCatalog(true, true); });
	}
	if (qApp->property("exd_open_kpm").toBool()) {
		qApp->setProperty("exd_open_kpm", false);
		crl::on_main(root, [=] { showCatalog(true, false); });
	}
	root->sizeValue() | rpl::on_next([=](QSize size) {
		const auto left = (size.width() < Px(640))
			? 0
			: (size.width() < Px(900))
			? Px(196)
			: Px(232);
		enginePage->setGeometry(
			left,
			0,
			size.width() - left,
			size.height());
		portsPage->setGeometry(
			left,
			0,
			size.width() - left,
			size.height());
		catalogPage->setGeometry(
			left,
			0,
			size.width() - left,
			size.height());
		exdCatalogPage->setGeometry(
			left,
			0,
			size.width() - left,
			size.height());
	}, enginePage->lifetime());

	auto navButtons = std::vector<std::pair<
		not_null<PwNavButton*>,
		Fn<int()>>>();
	const auto addNav = [&](
			const style::icon &icon,
			QString text,
			Fn<int()> count,
			Fn<bool()> active,
			Fn<void()> click) {
		const auto button = sideInner->add(
			object_ptr<PwNavButton>(
				sideInner,
				icon,
				std::move(text),
				count(),
				std::move(active)),
			style::margins(Px(12), 0, Px(12), Px(2)));
		button->setClickedCallback(std::move(click));
		navButtons.push_back({ button, std::move(count) });
	};
	const auto countIf = [=](auto predicate) {
		return [=] {
			return int(ranges::count_if(state->entries, predicate));
		};
	};
	const auto addSection = [&](
			const style::icon &icon,
			QString text,
			PwSection section) {
		addNav(
			icon,
			std::move(text),
			countIf([=](const PwEntry &e) {
				return PwMatchSection(e, section);
			}),
			[=] {
				return !state->engineOpen
					&& !state->catalogOpen
					&& !state->portsOpen
					&& (state->source == PwSource::None)
					&& (state->section == section);
			},
			[=] {
				if (!state->engineOpen
					&& !state->catalogOpen
					&& !state->portsOpen
					&& state->section == section
					&& state->source == PwSource::None) {
					return;
				}
				const auto cover = crossfade();
				state->engineOpen = false;
				state->catalogOpen = false;
				state->portsOpen = false;
				state->section = section;
				state->source = PwSource::None;
				state->changes.fire({});
				if (cover) {
					cover->raise();
				}
			});
	};
	const auto addSource = [&](
			const style::icon &icon,
			QString text,
			PwSource source) {
		addNav(
			icon,
			std::move(text),
			countIf([=](const PwEntry &e) {
				return PwMatchSource(e, source);
			}),
			[=] {
				return !state->engineOpen
					&& !state->catalogOpen
					&& !state->portsOpen
					&& (state->source == source);
			},
			[=] {
				const auto cover = crossfade();
				state->source = (state->source == source)
					? PwSource::None
					: source;
				state->section = PwSection::All;
				state->engineOpen = false;
				state->catalogOpen = false;
				state->portsOpen = false;
				state->changes.fire({});
				if (cover) {
					cover->raise();
				}
			});
	};
	addSection(
		st::exdIconPlugins,
		tr::lng_exd_pw_all(tr::now),
		PwSection::All);
	addSection(
		st::menuIconSelect,
		tr::lng_exd_pw_enabled(tr::now),
		PwSection::Enabled);
	addSection(
		st::menuIconBlock,
		tr::lng_exd_pw_disabled(tr::now),
		PwSection::Disabled);
	addSection(
		st::menuIconReport,
		tr::lng_exd_pw_errors(tr::now),
		PwSection::Errors);
	addSection(
		st::menuIconPin,
		tr::lng_exd_pw_pinned(tr::now),
		PwSection::Pinned);
	sideInner->add(
		object_ptr<Ui::FlatLabel>(
			sideInner,
			tr::lng_exd_pw_sources(),
			st::defaultSubsectionTitle),
		style::margins(Px(22), Px(14), Px(22), Px(6)));
	addSource(
		st::menuIconAntispam,
		tr::lng_exd_pw_trusted(tr::now),
		PwSource::Trusted);
	addSource(
		st::menuIconTranslate,
		tr::lng_exd_pw_ported(tr::now),
		PwSource::Ported);
	addSource(
		st::menuIconDownload,
		tr::lng_exd_pw_other(tr::now),
		PwSource::Other);
	for (auto i = 0; i != int(navButtons.size()); ++i) {
		const auto first = (i == 0) || (i == 5);
		const auto last = (i == 4) || (i + 1 == int(navButtons.size()));
		navButtons[i].first->setGroup(first, last);
	}
	const auto navList = root->lifetime().make_state<std::vector<
		std::pair<not_null<PwNavButton*>, Fn<int()>>>>(
			std::move(navButtons));

	// Main
	const auto main = Ui::CreateChild<Ui::RpWidget>(root);
	const auto toolbar = Ui::CreateChild<Ui::RpWidget>(main);
	toolbar->resize(toolbar->width(), Px(62));
	const auto searchWrap = Ui::CreateChild<Ui::RpWidget>(toolbar);
	searchWrap->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(searchWrap);
		auto hq = PainterHighQualityEnabler(p);
		p.setPen(Qt::NoPen);
		p.setBrush(PwSurface(0.05));
		p.drawRoundedRect(
			searchWrap->rect(),
			searchWrap->height() / 2.,
			searchWrap->height() / 2.);
		st::menuIconSearch.paint(
			p,
			Px(10),
			(searchWrap->height() - st::menuIconSearch.height()) / 2,
			searchWrap->width(),
			st::windowSubTextFg->c);
	}, searchWrap->lifetime());
	const auto search = Ui::CreateChild<Ui::InputField>(
		searchWrap,
		st::defaultMultiSelectSearchField,
		tr::lng_exd_pw_search());
	search->changes() | rpl::on_next([=] {
		state->query = search->getLastText();
		state->changes.fire({});
	}, search->lifetime());

	const auto sortLabel = [=] {
		switch (state->sort) {
		case PwSort::Name: return tr::lng_exd_pw_sort_name(tr::now);
		case PwSort::Enabled: return tr::lng_exd_pw_sort_enabled(tr::now);
		case PwSort::Date: return tr::lng_exd_pw_sort_date(tr::now);
		default: return tr::lng_exd_pw_sort_pinned(tr::now);
		}
	};
	const auto sortText = root->lifetime().make_state<
		rpl::variable<QString>>(sortLabel());
	const auto sort = Ui::CreateChild<PwPillButton>(
		toolbar,
		sortText->value(),
		nullptr,
		false);
	const auto sortMenu = root->lifetime().make_state<
		base::unique_qptr<Ui::PopupMenu>>();
	sort->setClickedCallback([=] {
		*sortMenu = base::make_unique_q<Ui::PopupMenu>(
			sort,
			st::popupMenuWithIcons);
		const auto add = [&](PwSort value, QString text) {
			(*sortMenu)->addAction(text, [=] {
				state->sort = value;
				Exd::Config::Instance().setInt(
					u"plugins_window_sort"_q,
					int(value));
				*sortText = sortLabel();
				state->changes.fire({});
			}, (state->sort == value) ? &st::menuIconSelect : nullptr);
		};
		add(PwSort::Pinned, tr::lng_exd_pw_sort_pinned(tr::now));
		add(PwSort::Name, tr::lng_exd_pw_sort_name(tr::now));
		add(PwSort::Enabled, tr::lng_exd_pw_sort_enabled(tr::now));
		add(PwSort::Date, tr::lng_exd_pw_sort_date(tr::now));
		(*sortMenu)->popup(QCursor::pos());
	});

	const auto viewSwitch = Ui::CreateChild<Ui::RpWidget>(toolbar);
	viewSwitch->resize(Px(38) * 2 + Px(6), Px(38));
	viewSwitch->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(viewSwitch);
		auto hq = PainterHighQualityEnabler(p);
		p.setPen(Qt::NoPen);
		p.setBrush(PwSurface(0.05));
		p.drawRoundedRect(
			viewSwitch->rect(),
			viewSwitch->height() / 2.,
			viewSwitch->height() / 2.);
	}, viewSwitch->lifetime());
	const auto gridButton = Ui::CreateChild<PwViewButton>(viewSwitch, true);
	const auto listButton = Ui::CreateChild<PwViewButton>(viewSwitch, false);
	gridButton->resize(Px(36), Px(32));
	listButton->resize(Px(36), Px(32));
	gridButton->moveToLeft(Px(3), Px(3));
	listButton->moveToLeft(Px(3) + Px(36) + Px(4), Px(3));
	const auto viewAnimate = root->lifetime().make_state<Fn<void()>>();
	const auto refreshView = [=] {
		gridButton->setActiveColor(state->grid
			? std::make_optional(st::windowActiveTextFg->c)
			: std::nullopt);
		listButton->setActiveColor(!state->grid
			? std::make_optional(st::windowActiveTextFg->c)
			: std::nullopt);
	};
	refreshView();
	gridButton->setClickedCallback([=] {
		if (state->grid) {
			return;
		}
		if (*viewAnimate) {
			(*viewAnimate)();
		}
		state->grid = true;
		Exd::Config::Instance().setBool(
			u"plugins_compact_view"_q,
			false);
		refreshView();
		state->changes.fire({});
	});
	listButton->setClickedCallback([=] {
		if (!state->grid) {
			return;
		}
		if (*viewAnimate) {
			(*viewAnimate)();
		}
		state->grid = false;
		Exd::Config::Instance().setBool(
			u"plugins_compact_view"_q,
			true);
		refreshView();
		state->changes.fire({});
	});
	const auto install = Ui::CreateChild<PwPillButton>(
		toolbar,
		tr::lng_exd_pw_install(),
		&st::menuIconDownload,
		true);
	install->setClickedCallback([=] {
		if (Exd::Plugins::Started()) {
			ChooseAndInstall(controller);
		} else {
			controller->showToast(
				tr::lng_exd_plugins_not_running(tr::now));
		}
	});
	toolbar->widthValue() | rpl::on_next([=](int w) {
		const auto top = Px(18);
		const auto h = Px(38);
		auto right = w - Px(20);
		install->moveToLeft(right - install->width(), top);
		right = install->x() - Px(10);
		viewSwitch->moveToLeft(right - viewSwitch->width(), top);
		right = viewSwitch->x() - Px(10);
		sort->moveToLeft(right - sort->width(), top);
		right = sort->x() - Px(10);
		const auto compact = (right - Px(20) < Px(120));
		if (compact) {
			searchWrap->setGeometry(
				Px(20),
				top + h + Px(10),
				w - Px(40),
				h);
		} else {
			searchWrap->setGeometry(Px(20), top, right - Px(20), h);
		}
		const auto wanted = compact ? (Px(62) + h + Px(10)) : Px(62);
		if (toolbar->height() != wanted) {
			toolbar->resize(w, wanted);
		}
		search->setGeometry(
			Px(36),
			(h - search->height()) / 2,
			searchWrap->width() - Px(44),
			search->height());
	}, toolbar->lifetime());
	sortText->value() | rpl::on_next([=] {
		toolbar->resize(toolbar->width() + 1, toolbar->height());
		toolbar->resize(toolbar->width() - 1, toolbar->height());
	}, toolbar->lifetime());

	const auto chips = Ui::CreateChild<Ui::RpWidget>(main);
	chips->resize(chips->width(), Px(40));
	auto chipList = std::vector<not_null<PwChip*>>();
	const auto addChip = [&](QString text, bool PwState::*field) {
		const auto chip = Ui::CreateChild<PwChip>(
			chips,
			std::move(text),
			[=] { return state->*field; });
		chip->setClickedCallback([=] {
			state->*field = !(state->*field);
			chip->update();
			state->changes.fire({});
		});
		chipList.push_back(chip);
	};
	addChip(tr::lng_exd_pw_chip_desktop(tr::now), &PwState::chipDesktop);
	addChip(tr::lng_exd_pw_chip_partial(tr::now), &PwState::chipPartial);
	addChip(tr::lng_exd_pw_chip_settings(tr::now), &PwState::chipSettings);
	chips->widthValue() | rpl::on_next([=](int) {
		auto left = Px(20);
		for (const auto chip : chipList) {
			chip->moveToLeft(left, 0);
			left += chip->width() + Px(8);
		}
	}, chips->lifetime());

	const auto scroll = Ui::CreateChild<Ui::ScrollArea>(
		main,
		st::defaultScrollArea);
	const auto list = scroll->setOwnedWidget(
		object_ptr<Ui::VerticalLayout>(scroll));
	*viewAnimate = [=] {
		if (anim::Disabled() || scroll->width() <= 0) {
			return;
		}
		const auto shot = Ui::GrabWidget(main, scroll->geometry());
		const auto cover = Ui::CreateChild<Ui::RpWidget>(main);
		cover->setAttribute(Qt::WA_TransparentForMouseEvents);
		cover->setGeometry(scroll->geometry());
		const auto animation = cover->lifetime().make_state<
			Ui::Animations::Simple>();
		cover->paintRequest() | rpl::on_next([=] {
			const auto progress = animation->value(1.);
			auto p = QPainter(cover);
			p.setOpacity(1. - progress);
			p.drawPixmap(0, -int(base::SafeRound(Px(12) * progress)), shot);
		}, cover->lifetime());
		cover->show();
		cover->raise();
		animation->start([=] {
			cover->update();
			if (!animation->animating()) {
				crl::on_main(cover, [=] { delete cover; });
			}
		}, 0., 1., st::slideDuration, anim::easeOutCubic);
	};

	// Detail
	const auto detail = Ui::CreateChild<Ui::RpWidget>(root);
	detail->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(detail);
		p.fillRect(detail->rect(), st::windowBg);
	}, detail->lifetime());
	const auto detailScroll = Ui::CreateChild<Ui::ScrollArea>(
		detail,
		st::defaultScrollArea);
	const auto detailInner = detailScroll->setOwnedWidget(
		object_ptr<Ui::VerticalLayout>(detailScroll));
	const auto detailShown = root->lifetime().make_state<
		Ui::Animations::Simple>();
	const auto detailOpen = root->lifetime().make_state<bool>(false);
	const auto grids = root->lifetime().make_state<
		std::vector<QPointer<PwGrid>>>();
	const auto cardsFrom = root->lifetime().make_state<
		base::flat_map<QString, QPoint>>();

	const auto relayout = [=] {
		const auto w = root->width();
		const auto h = root->height();
		const auto sideWidth = (w < Px(640))
			? 0
			: (w < Px(900))
			? Px(196)
			: Px(232);
		const auto detailWidth = std::min(Px(330), w - sideWidth);
		*detailWidthValue = detailWidth - Px(6);
		const auto overlay = (w - sideWidth - detailWidth < Px(420));
		const auto shown = detailShown->value(*detailOpen ? 1. : 0.);
		const auto dw = int(base::SafeRound(detailWidth * shown));
		side->setVisible(sideWidth > 0);
		side->setGeometry(0, 0, sideWidth, h);
		sideScroll->setGeometry(0, 0, sideWidth, h);
		if (sideWidth > 0) {
			sideInner->resizeToWidth(sideWidth);
		}
		const auto moving = detailShown->animating();
		const auto wide = w - sideWidth;
		const auto settled = wide
			- ((overlay || !*detailOpen) ? 0 : detailWidth);
		main->setGeometry(sideWidth, 0, moving ? wide : settled, h);
		detail->setGeometry(w - dw, 0, detailWidth, h);
		detail->setVisible(dw > 0);
		detail->raise();
		detailScroll->setGeometry(0, 0, detailWidth, h);
		detailInner->resizeToWidth(*detailWidthValue);
		toolbar->setGeometry(
			0,
			0,
			wide - (overlay ? 0 : dw),
			toolbar->height());
		chips->setGeometry(0, toolbar->height(), main->width(), chips->height());
		const auto top = toolbar->height() + chips->height();
		scroll->setGeometry(0, top, main->width(), h - top);
		for (const auto &grid : *grids) {
			if (grid) {
				grid->setLayoutWidth(moving ? (settled - Px(40)) : 0);
			}
		}
		list->resizeToWidth(main->width());
		if (moving) {
			const auto progress = *detailOpen ? shown : (1. - shown);
			for (const auto &grid : *grids) {
				if (grid) {
					grid->slide(*cardsFrom, progress);
				}
			}
		}
	};

	toolbar->heightValue(
	) | rpl::skip(1) | rpl::on_next([=] {
		relayout();
	}, toolbar->lifetime());

	const auto entryById = [=](const QString &id) -> const PwEntry* {
		for (const auto &entry : state->entries) {
			if (entry.id == id) {
				return &entry;
			}
		}
		return nullptr;
	};
	const auto reload = [=] {
		state->entries = PwLoad();
		if (!state->selected.isEmpty() && !entryById(state->selected)) {
			state->selected = QString();
		}
		state->changes.fire({});
	};
	const auto setEnabled = [=](QString id, bool enabled) {
		if (enabled && Exd::Bool(u"plugins_safe_mode"_q)) {
			controller->showToast(tr::lng_exd_safe_mode_blocked(tr::now));
			crl::on_main(root, reload);
			return;
		}
		Call(u"set_enabled"_q, QJsonObject{
			{ u"id"_q, id },
			{ u"enabled"_q, enabled },
		});
		crl::on_main(root, reload);
	};
	const auto togglePin = [=](QString id) {
		if (const auto entry = entryById(id)) {
			SetPluginPinned(id, !entry->pinned);
			notifyListChanged();
		}
	};
	const auto removePlugin = [=](QString id) {
		PwShowBox(controller, Ui::MakeConfirmBox({
			.text = tr::lng_exd_plugins_delete_sure(),
			.confirmed = [=](Fn<void()> close) {
				Call(u"delete"_q, QJsonObject{ { u"id"_q, id } });
				SetPluginPinned(id, false);
				notifyListChanged();
				close();
			},
			.confirmText = tr::lng_exd_plugins_delete(),
			.confirmStyle = &st::attentionBoxButton,
		}));
	};
	const auto openPage = [=](QString id, int page) {
		state->selected = id;
		state->page = page;
		state->changes.fire({});
	};
	const auto menu = root->lifetime().make_state<
		base::unique_qptr<Ui::PopupMenu>>();
	const auto showMenu = [=](QWidget *parent, QString id) {
		const auto entry = entryById(id);
		if (!entry) {
			return;
		}
		const auto info = entry->info;
		const auto name = entry->name;
		const auto path = entry->path;
		const auto pinned = entry->pinned;
		*menu = base::make_unique_q<Ui::PopupMenu>(
			parent,
			st::popupMenuWithIcons);
		const auto raw = menu->get();
		if (entry->settings) {
			raw->addAction(tr::lng_exd_pw_settings(tr::now), [=] {
				openPage(id, 1);
			}, &st::menuIconSettings);
		}
		raw->addAction(
			(pinned
				? tr::lng_context_unpin_from_top
				: tr::lng_context_pin_to_top)(tr::now),
			[=] { togglePin(id); },
			pinned ? &st::menuIconUnpin : &st::menuIconPin);
		raw->addAction(
			tr::lng_exd_plugin_permissions_menu(tr::now),
			[=] { openPage(id, 2); },
			&st::menuIconLock);
		raw->addAction(tr::lng_exd_plugin_view_code(tr::now), [=] {
			ShowPluginCode(controller, name, path);
		}, &st::exdIconOpenCode);
		raw->addAction(tr::lng_exd_plugin_share(tr::now), [=] {
			SharePlugin(controller, id, path);
		}, &st::menuIconShare);
		if (Exd::PluginGuard::Mode() != 2) {
			raw->addAction(tr::lng_exd_guard_run(tr::now), [=] {
				RunGuard(controller, path, id);
			}, &st::menuIconAntispam);
		}
		if (Exd::PluginPorter::Suggested(info)) {
			raw->addAction(tr::lng_exd_plugin_port(tr::now), [=] {
				Exd::PluginPorter::Start(controller, path);
			}, &st::exdMenuIconAi);
		}
		raw->addSeparator();
		raw->addAction(
			tr::lng_exd_pw_delete(tr::now),
			[=] { removePlugin(id); },
			&st::menuIconDeleteAttention);
		raw->popup(QCursor::pos());
	};

	const auto showAllChildren = [](not_null<QWidget*> parent) {
		for (const auto child : parent->findChildren<QWidget*>()) {
			if (!child->testAttribute(Qt::WA_WState_ExplicitShowHide)) {
				child->show();
			}
		}
	};
	const auto fillDetail = root->lifetime().make_state<Fn<void()>>();
	const auto fillPage = root->lifetime().make_state<
		Fn<void(const PwEntry*)>>();
	*fillPage = [=](const PwEntry *entry) {
		const auto id = entry->id;
		const auto header = detailInner->add(
			object_ptr<Ui::RpWidget>(detailInner),
			style::margins(Px(8), Px(12), Px(12), Px(4)));
		header->resize(header->width(), Px(40));
		const auto back = Ui::CreateChild<PwIconButton>(
			header,
			st::infoTopBarBackIcon,
			40);
		back->moveToLeft(0, 0);
		back->setClickedCallback([=] {
			state->page = 0;
			state->changes.fire({});
		});
		const auto title = Ui::CreateChild<Ui::FlatLabel>(
			header,
			(state->page == 1)
				? tr::lng_exd_pw_settings()
				: tr::lng_exd_pw_permissions(),
			st::exdUpdateCardTitle);
		title->setTextColorOverride(st::windowFg->c);
		header->widthValue() | rpl::on_next([=](int w) {
			title->resizeToWidth(std::max(w - Px(48), 1));
			title->moveToLeft(Px(48), (Px(40) - title->height()) / 2);
		}, title->lifetime());
		detailInner->add(
			object_ptr<Ui::FlatLabel>(
				detailInner,
				rpl::single(entry->name),
				st::exdUpdateCardText),
			style::margins(Px(20), 0, Px(20), Px(8)));
		const auto content = detailInner->add(
			object_ptr<Ui::VerticalLayout>(detailInner));
		const auto refill = [=] {
			if (state->page == 1) {
				SetupSettings(content, controller, id, [=] {
					content->resizeToWidth(*detailWidthValue);
					showAllChildren(content);
				});
			} else {
				FillPermissions(content, controller, id, [=] {
					crl::on_main(content, [=] { (*fillDetail)(); });
				});
			}
			content->resizeToWidth(*detailWidthValue);
			showAllChildren(content);
		};
		refill();
		Ui::AddSkip(detailInner, Px(20));
		detailInner->resizeToWidth(*detailWidthValue);
		showAllChildren(detailInner);
	};
	*fillDetail = [=] {
		detailInner->clear();
		const auto entry = entryById(state->selected);
		if (!entry) {
			return;
		}
		if (state->page != 0) {
			(*fillPage)(entry);
			return;
		}
		const auto id = entry->id;
		const auto name = entry->name;
		const auto path = entry->path;
		const auto padding = style::margins(Px(20), 0, Px(20), 0);
		const auto header = detailInner->add(
			object_ptr<Ui::RpWidget>(detailInner),
			style::margins(Px(20), Px(20), Px(20), Px(12)));
		header->resize(header->width(), Px(72));
		const auto bigIcon = Ui::CreateChild<Ui::AbstractButton>(header);
		bigIcon->setAttribute(Qt::WA_TransparentForMouseEvents);
		SetupPluginIcon(
			bigIcon,
			controller,
			entry->info.value(u"icon"_q).toString(),
			Px(72),
			entry->trusted ? Px(24) : 0);
		bigIcon->moveToLeft(0, 0);
		const auto close = Ui::CreateChild<PwIconButton>(
			header,
			st::boxTitleClose.icon);
		header->widthValue() | rpl::on_next([=](int w) {
			close->moveToLeft(w - close->width(), 0);
		}, close->lifetime());
		close->setClickedCallback([=] {
			state->selected = QString();
			state->changes.fire({});
		});
		const auto nameLabel = detailInner->add(
			object_ptr<Ui::FlatLabel>(
				detailInner,
				rpl::single(name),
				st::exdUpdateCardTitle),
			padding);
		nameLabel->setTextColorOverride(st::windowFg->c);
		const auto metaLabel = detailInner->add(
			object_ptr<Ui::FlatLabel>(
				detailInner,
				st::exdUpdateCardText),
			padding);
		metaLabel->setMarkedText(MetaWithLinks(
			entry->info.value(u"version"_q).toString(),
			entry->info.value(u"author"_q).toString()));
		SetupPluginLinks(metaLabel, controller);
		const auto tags = PwTags(*entry);
		if (!tags.empty()) {
			const auto row = detailInner->add(
				object_ptr<Ui::RpWidget>(detailInner),
				style::margins(Px(20), Px(10), Px(20), 0));
			row->resize(row->width(), st::normalFont->height + Px(4));
			row->paintRequest() | rpl::on_next([=] {
				auto p = QPainter(row);
				auto hq = PainterHighQualityEnabler(p);
				PwPaintTags(p, tags, 0, 0, row->width());
			}, row->lifetime());
		}
		if (!entry->description.isEmpty()) {
			const auto about = detailInner->add(
				object_ptr<Ui::FlatLabel>(detailInner, st::boxLabel),
				style::margins(Px(20), Px(12), Px(20), 0));
			about->setMarkedText(WithLinks(entry->description));
			SetupPluginLinks(about, controller);
		}
		if (!entry->error.isEmpty()) {
			const auto developer = Exd::Bool(
				u"plugins_developer_mode"_q);
			const auto error = detailInner->add(
				object_ptr<Ui::FlatLabel>(
					detailInner,
					rpl::single(developer
						? entry->error
						: entry->error.split('\n').last()),
					st::exdAbout),
				style::margins(Px(20), Px(12), Px(20), 0));
			error->setTextColorOverride(st::attentionButtonFg->c);
			error->setSelectable(true);
		}
		const auto addBlock = [&] {
			return detailInner->add(
				object_ptr<Ui::VerticalLayout>(detailInner),
				style::margins(Px(2), Px(14), Px(2), 0));
		};
		const auto addRow = [&](
				not_null<Ui::VerticalLayout*> block,
				rpl::producer<QString> text,
				const style::icon *icon,
				QString value,
				Fn<void()> click) {
			const auto button = block->add(
				object_ptr<Ui::SettingsButton>(
					block,
					std::move(text),
					st::settingsButtonNoIcon));
			if (icon) {
				auto padding = st::settingsButtonNoIcon.padding;
				padding.setLeft(Px(50));
				button->setPaddingOverride(padding);
				const auto iconWidget = Ui::CreateChild<Ui::RpWidget>(button);
				iconWidget->setAttribute(Qt::WA_TransparentForMouseEvents);
				iconWidget->resize(icon->size());
				button->heightValue() | rpl::on_next([=](int h) {
					iconWidget->moveToLeft(
						Px(16),
						(h - icon->height()) / 2);
				}, iconWidget->lifetime());
				iconWidget->paintRequest() | rpl::on_next([=] {
					auto p = QPainter(iconWidget);
					icon->paint(p, 0, 0, iconWidget->width());
				}, iconWidget->lifetime());
			}
			if (!value.isEmpty()) {
				const auto label = Ui::CreateChild<Ui::FlatLabel>(
					button,
					value,
					st::exdUpdateCardText);
				label->setAttribute(Qt::WA_TransparentForMouseEvents);
				rpl::combine(
					button->sizeValue(),
					label->sizeValue()
				) | rpl::on_next([=](QSize outer, QSize inner) {
					label->moveToLeft(
						outer.width() - inner.width() - Px(16),
						(outer.height() - inner.height()) / 2);
				}, label->lifetime());
			}
			if (click) {
				button->setClickedCallback(std::move(click));
			} else {
				button->setAttribute(Qt::WA_TransparentForMouseEvents);
			}
			return button;
		};

		const auto main = addBlock();
		const auto enabledRow = main->add(
			object_ptr<Ui::SettingsButton>(
				main,
				tr::lng_exd_pw_enabled_row(),
				st::settingsButtonNoIcon));
		enabledRow->toggleOn(rpl::single(entry->enabled));
		enabledRow->toggledChanges(
		) | rpl::on_next([=](bool value) {
			setEnabled(id, value);
		}, enabledRow->lifetime());
		if (entry->settings) {
			addRow(
				main,
				tr::lng_exd_pw_settings(),
				&st::menuIconSettings,
				QString(),
				[=] { openPage(id, 1); });
		}
		const auto permissions = entry->info.value(
			u"permissions"_q).toArray().size();
		addRow(
			main,
			tr::lng_exd_pw_permissions(),
			&st::menuIconLock,
			permissions
				? QString::number(permissions)
				: tr::lng_exd_pw_permissions_none(tr::now),
			[=] { openPage(id, 2); });

		detailInner->add(
			object_ptr<Ui::FlatLabel>(
				detailInner,
				tr::lng_exd_pw_info(),
				st::defaultSubsectionTitle),
			style::margins(Px(24), Px(20), Px(24), Px(2)));
		const auto info = addBlock();
		addRow(
			info,
			tr::lng_exd_pw_source(),
			&st::menuIconAntispam,
			entry->trusted
				? tr::lng_exd_pw_source_trusted(tr::now)
				: tr::lng_exd_pw_source_other(tr::now),
			nullptr);
		if (entry->size > 0) {
			addRow(
				info,
				tr::lng_exd_pw_size(),
				&st::menuIconDownload,
				PwSize(entry->size),
				nullptr);
		}
		const auto load = Call(u"plugin_load"_q).toObject().value(
			id).toObject();
		if (entry->enabled && !load.isEmpty()) {
			addRow(
				info,
				tr::lng_exd_pw_load(),
				&st::menuIconStats,
				tr::lng_exd_pw_load_value(
					tr::now,
					lt_value,
					QString::number(
						load.value(u"rate"_q).toDouble(),
						'f',
						1),
					lt_peak,
					QString::number(
						load.value(u"peak"_q).toDouble(),
						'f',
						1)),
				nullptr);
		}
		if (entry->installed.isValid()) {
			addRow(
				info,
				tr::lng_exd_pw_installed(),
				&st::menuIconInfo,
				QLocale().toString(
					entry->installed.date(),
					QLocale::ShortFormat),
				nullptr);
		}

		const auto actions = addBlock();
		addRow(
			actions,
			tr::lng_exd_plugin_view_code(),
			&st::exdIconOpenCode,
			QString(),
			[=] { ShowPluginCode(controller, name, path); });
		addRow(
			actions,
			tr::lng_exd_plugin_share(),
			&st::menuIconShare,
			QString(),
			[=] { SharePlugin(controller, id, path); });
		if (Exd::PluginGuard::Mode() != 2) {
			addRow(
				actions,
				tr::lng_exd_guard_run(),
				&st::menuIconAntispam,
				QString(),
				[=] { RunGuard(controller, path, id); });
		}
		if (Exd::PluginPorter::Suggested(entry->info)) {
			addRow(
				actions,
				tr::lng_exd_plugin_port(),
				&st::exdMenuIconAi,
				QString(),
				[=] { Exd::PluginPorter::Start(controller, path); });
		}
		const auto remove = addRow(
			actions,
			tr::lng_exd_pw_delete(),
			&st::menuIconDeleteAttention,
			QString(),
			[=] { removePlugin(id); });
		remove->setColorOverride(st::attentionButtonFg->c);
		Ui::AddSkip(detailInner, Px(20));
		detailInner->resizeToWidth(*detailWidthValue);
		showAllChildren(detailInner);
	};

	const auto fillList = [=] {
		cardsFrom->clear();
		for (const auto &grid : base::take(*grids)) {
			if (grid) {
				grid->collect(*cardsFrom);
			}
		}
		list->clear();
		const auto engineEnabled = Exd::Bool(u"plugins_enabled"_q);
		const auto addText = [&](rpl::producer<QString> text) {
			const auto label = list->add(
				object_ptr<Ui::FlatLabel>(
					list,
					std::move(text),
					st::exdAbout),
				style::margins(Px(20), Px(60), Px(20), Px(20)),
				style::al_top);
			label->setTextColorOverride(st::windowSubTextFg->c);
		};
		if (!engineEnabled) {
			addText(tr::lng_exd_pw_engine_disabled());
		} else if (!Exd::Plugins::Available()) {
			addText(tr::lng_exd_plugins_runtime_missing());
		} else if (!Exd::Plugins::RuntimeError().isEmpty()) {
			addText(rpl::single(Exd::Plugins::RuntimeError()));
		}
		const auto filtered = PwFiltered(*state);
		if (filtered.empty()) {
			if (engineEnabled) {
				addText(state->entries.empty()
					? tr::lng_exd_plugins_empty()
					: tr::lng_exd_pw_empty());
			}
		} else {
			const auto split = (state->sort == PwSort::Pinned);
			auto pinnedList = std::vector<const PwEntry*>();
			auto restList = std::vector<const PwEntry*>();
			for (const auto entry : filtered) {
				((split && entry->pinned) ? pinnedList : restList)
					.push_back(entry);
			}
			const auto addGroup = [&](
					const std::vector<const PwEntry*> &items,
					QString title) {
				if (items.empty()) {
					return;
				}
				if (!title.isEmpty()) {
					const auto label = list->add(
						object_ptr<Ui::FlatLabel>(
							list,
							rpl::single(title),
							st::exdUpdateCardText),
						style::margins(Px(24), Px(4), Px(20), Px(8)));
					label->setTextColorOverride(st::windowSubTextFg->c);
				}
				const auto grid = list->add(
					object_ptr<PwGrid>(list, state->grid),
					style::margins(Px(20), 0, Px(20), Px(14)));
				grids->push_back(grid);
				for (const auto entry : items) {
					grid->add(Ui::CreateChild<PwCard>(
						grid,
						controller,
						*entry,
						state->grid,
						(state->selected == entry->id),
						[=](QString id) {
							state->selected = (state->selected == id
									&& !state->page)
								? QString()
								: id;
							state->page = 0;
							state->changes.fire({});
						},
						setEnabled,
						togglePin,
						showMenu,
						[=](QString id) { openPage(id, 1); }));
				}
			};
			if (!pinnedList.empty()) {
				addGroup(pinnedList, tr::lng_exd_pw_pinned(tr::now));
				addGroup(restList, tr::lng_exd_pw_section_other(tr::now));
			} else {
				addGroup(restList, QString());
			}
		}
		list->resizeToWidth(main->width());
		list->showChildren();
		for (const auto child : list->findChildren<QWidget*>()) {
			if (!child->testAttribute(Qt::WA_WState_ExplicitShowHide)) {
				child->show();
			}
		}
	};

	const auto refresh = [=] {
		for (const auto &[button, count] : *navList) {
			button->setCount(count());
			button->update();
		}
		engine->update();
		const auto open = !state->selected.isEmpty();
		if (*detailOpen != open) {
			*detailOpen = open;
			detailShown->start(
				relayout,
				open ? 0. : 1.,
				open ? 1. : 0.,
				st::slideDuration,
				anim::easeOutCubic);
		}
		fillList();
		(*fillDetail)();
		relayout();
		enginePage->setVisible(state->engineOpen);
		if (state->engineOpen) {
			enginePage->raise();
		}
		const auto kpmShown = state->catalogOpen && !state->exdCatalog;
		const auto exdShown = state->catalogOpen && state->exdCatalog;
		catalogPage->setVisible(kpmShown);
		exdCatalogPage->setVisible(exdShown);
		if (kpmShown) {
			catalogPage->raise();
		} else if (exdShown) {
			exdCatalogPage->raise();
		}
		portsPage->setVisible(state->portsOpen);
		if (state->portsOpen) {
			portsPage->raise();
		} else if (*portsContent) {
			portsContent->destroy();
			state->portTopic = QString();
		}
		portsNav->update();
		layers->raise();
		engineSettings->update();
		catalogNav->update();
		exdCatalogNav->update();
	};
	state->changes.events(
	) | rpl::on_next(refresh, root->lifetime());
	listChanges(
	) | rpl::on_next([=] {
		crl::on_main(root, reload);
	}, root->lifetime());
	root->sizeValue() | rpl::on_next([=] {
		relayout();
	}, root->lifetime());
	refresh();
	search->setFocusFast();
}

void ShowPluginsWindow(
		not_null<Window::SessionController*> controller,
		bool engine) {
	[[maybe_unused]] const auto screenHook
		= Exd::Plugins::InterceptClientEvent(
			u"screen_open"_q,
			nullptr,
			QJsonObject{ { u"screen"_q, u"plugins"_q } });
	if (Exd::WideSettings::Enabled(controller)) {
		Exd::WideSettings::OpenPage(
			controller,
			Exd::WideSettings::Page::Plugins);
		return;
	}
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		const auto computeSize = [=] {
			const auto outer = controller->widget()->size();
			const auto width = std::max(
				std::min({
					outer.width() * 92 / 100,
					outer.width() - Px(24),
					Px(1180) }),
				Px(320));
			const auto height = std::max(
				std::min(
					std::max(width * 9 / 16, Px(520)),
					outer.height() * 90 / 100),
				Px(300));
			return QSize(width, height);
		};
		const auto width = computeSize().width();
		const auto height = computeSize().height();
		box->setStyle(st::exdInstallBox);
		Exd::Widgets::Protect(box);
		box->setWidth(width);
		box->setNoContentMargin(true);
		box->setMaxHeight(height);

		const auto root = box->addRow(
			object_ptr<Ui::RpWidget>(box),
			style::margins());
		root->resize(width, height);
		root->setObjectName(u"exd_plugins_root"_q);
		const auto applySize = [=] {
			const auto size = computeSize();
			if (root->size() == size) {
				return;
			}
			root->resize(size);
			box->exdResize(size.width(), size.height());
			for (auto w = root->parentWidget(); w; w = w->parentWidget()) {
				const auto viewport = w->parentWidget();
				const auto scroll = viewport
					? dynamic_cast<Ui::ScrollArea*>(viewport->parentWidget())
					: nullptr;
				if (scroll && scroll->widget() == w) {
					if (const auto inner = dynamic_cast<Ui::RpWidget*>(w)) {
						inner->resizeToWidth(size.width());
					}
					break;
				}
			}
			root->resize(size);
		};
		base::install_event_filter(
			root,
			controller->widget()->window(),
			[=](not_null<QEvent*> e) {
				if (e->type() == QEvent::Resize
					|| e->type() == QEvent::WindowStateChange) {
					crl::on_main(root, applySize);
				}
				return base::EventFilterResult::Continue;
			});
		FillPluginsPage(root, controller, nullptr);
	}));
}

} // namespace Exd::Plugins
