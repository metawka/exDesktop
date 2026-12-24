#include "exd/exd_icon_packs_ui.h"

#include "base/event_filter.h"
#include "core/application.h"
#include "core/file_utilities.h"
#include "exd/exd_icon_packs.h"
#include "exd/exd_md3.h"
#include "exd/exd_plugins_ui.h"
#include "exd/exd_wide_box.h"
#include "exd/exd_wide_settings.h"
#include "lang/lang_keys.h"
#include "mainwindow.h"
#include "settings/settings_common.h"
#include "ui/boxes/confirm_box.h"
#include "ui/layers/generic_box.h"
#include "ui/painter.h"
#include "ui/vertical_list.h"
#include "exd/exd_grouped_row.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/checkbox.h"
#include "ui/widgets/fields/input_field.h"
#include "ui/widgets/labels.h"
#include "ui/widgets/popup_menu.h"
#include "ui/wrap/vertical_layout.h"
#include "window/window_session_controller.h"
#include "styles/style_boxes.h"
#include "styles/style_info.h"
#include "styles/style_layers.h"
#include "styles/style_menu_icons.h"
#include "styles/style_settings.h"
#include "styles/style_widgets.h"

#include <QtCore/QFile>
#include <QtCore/QMimeData>
#include <QtGui/QtEvents>

namespace Exd::IconPacks {
namespace {

using WideBox::Px;

[[nodiscard]] QColor Mix(QColor a, QColor b, float64 k) {
	return anim::color(a, b, k);
}

[[nodiscard]] const std::vector<QString> &SampleKeys() {
	static const auto result = std::vector<QString>{
		u"menu/archive"_q,
		u"top_bar_call"_q,
		u"calls/calls_settings"_q,
		u"chat/input_like"_q,
		u"menu/send"_q,
	};
	return result;
}

[[nodiscard]] int GlyphCount(const Pack &pack) {
	return ranges::count_if(Glyphs(), [&](const Glyph &glyph) {
		return ranges::any_of(glyph.keys, [&](const QString &key) {
			return pack.files.contains(key);
		});
	});
}

// Row
class PackRow final : public Ui::AbstractButton {
public:
	PackRow(QWidget *parent, Pack pack, QString about, bool layer)
	: AbstractButton(parent)
	, _pack(std::move(pack))
	, _about(std::move(about))
	, _toggle(st::infoProfileToggle, false, [=] { update(); })
	, _layer(layer) {
		setAccessibleName(_pack.name);
		style::PaletteChanged() | rpl::on_next([=] {
			_samples.clear();
			update();
		}, lifetime());
	}

	[[nodiscard]] const Pack &pack() const {
		return _pack;
	}
	void setGroup(bool first, bool last) {
		_first = first;
		_last = last;
		update();
	}
	void setActive(bool active, anim::type animated) {
		if (_active != active) {
			_active = active;
			_samples.clear();
			update();
		}
		_toggle.setChecked(active, animated);
	}

protected:
	int resizeGetHeight(int width) override {
		return Px(56);
	}
	void onStateChanged(State was, StateChangeSource source) override {
		update();
	}
	void paintEvent(QPaintEvent *e) override {
		auto p = QPainter(this);
		auto hq = PainterHighQualityEnabler(p);
		const auto accent = st::windowActiveTextFg->c;
		const auto selected = _active && !_layer;
		const auto base = WideBox::SideFill();
		p.fillPath(
			Md3::RowShape(rect(), _first, _last),
			selected
				? Mix(base, accent, .16)
				: Mix(base, st::windowFg->c, isOver() ? .05 : 0.));
		auto right = width() - Px(14);
		if (_layer) {
			const auto size = _toggle.getSize();
			right -= size.width();
			_toggle.paint(p, right, (height() - size.height()) / 2, width());
			right -= Px(14);
		}
		const auto side = Px(20);
		const auto count = _layer ? 3 : int(SampleKeys().size());
		const auto color = selected ? accent : st::windowSubTextFg->c;
		if (int(_samples.size()) != count) {
			_samples.clear();
			for (auto i = 0; i != count; ++i) {
				const auto &key = SampleKeys()[i];
				const auto file = _pack.files.find(key);
				_samples.push_back(style::IconPackSample(
					key,
					_pack.base,
					(file != end(_pack.files)) ? file->second : QByteArray(),
					side,
					color));
			}
		}
		for (auto i = count; i != 0;) {
			--i;
			right -= side;
			p.drawImage(right, (height() - side) / 2, _samples[i]);
			right -= Px(9);
		}
		const auto left = Px(16);
		const auto available = right - left;
		const auto &title = st::semiboldFont;
		const auto &about = st::normalFont;
		const auto skip = Px(2);
		const auto top = (height() - title->height - skip - about->height) / 2;
		p.setFont(title);
		p.setPen(selected ? accent : st::windowBoldFg->c);
		p.drawText(
			left,
			top + title->ascent,
			title->elided(_pack.name, available));
		p.setFont(about);
		p.setPen(st::windowSubTextFg);
		p.drawText(
			left,
			top + title->height + skip + about->ascent,
			about->elided(_about, available));
	}

private:
	const Pack _pack;
	const QString _about;
	std::vector<QImage> _samples;
	Ui::ToggleView _toggle;
	const bool _layer = false;
	bool _active = false;
	bool _first = false;
	bool _last = false;

};

// Grid
class Grid final : public Ui::RpWidget {
public:
	Grid(QWidget *parent, const Pack &pack, Fn<void(int)> chosen)
	: RpWidget(parent)
	, _pack(pack)
	, _chosen(std::move(chosen)) {
		setMouseTracking(true);
		style::PaletteChanged() | rpl::on_next([=] {
			_cache.clear();
			update();
		}, lifetime());
		filter(QString(), false);
	}

	void filter(const QString &query, bool replaced) {
		_query = query.trimmed().toLower();
		_replaced = replaced;
		_shown.clear();
		const auto &list = Glyphs();
		for (auto i = 0; i != int(list.size()); ++i) {
			const auto matches = _query.isEmpty()
				|| list[i].name.contains(_query)
				|| ranges::any_of(list[i].keys, [&](const QString &key) {
					return key.contains(_query);
				});
			if (matches && (!_replaced || changed(i))) {
				_shown.push_back(i);
			}
		}
		_over = _down = -1;
		if (width() > 0) {
			resizeToWidth(width());
		}
		update();
	}
	void refresh() {
		_cache.clear();
		filter(_query, _replaced);
	}
	[[nodiscard]] bool changed(int index) const {
		return ranges::any_of(Glyphs()[index].keys, [&](const QString &key) {
			return _pack.files.contains(key);
		});
	}

protected:
	int resizeGetHeight(int width) override {
		_columns = std::max((width + gap()) / (Px(78) + gap()), 1);
		_cell = (width - (_columns - 1) * gap()) / float64(_columns);
		const auto rows = (int(_shown.size()) + _columns - 1) / _columns;
		return std::max(rows * (cellHeight() + gap()), Px(60));
	}
	void paintEvent(QPaintEvent *e) override {
		auto p = QPainter(this);
		auto hq = PainterHighQualityEnabler(p);
		if (_shown.empty()) {
			p.setFont(st::normalFont);
			p.setPen(st::windowSubTextFg);
			p.drawText(
				rect(),
				Qt::AlignCenter,
				tr::lng_search_tab_no_results(tr::now));
			return;
		}
		const auto side = Px(24);
		const auto radius = Px(14);
		for (auto i = 0; i != int(_shown.size()); ++i) {
			const auto cell = cellRect(i);
			if (!cell.intersects(e->rect())) {
				continue;
			}
			const auto index = _shown[i];
			const auto own = changed(index);
			const auto accent = st::windowActiveTextFg->c;
			const auto base = WideBox::SideFill();
			p.setPen(Qt::NoPen);
			p.setBrush(own
				? Mix(base, accent, (i == _over) ? .24 : .16)
				: Mix(base, st::windowFg->c, (i == _over) ? .05 : 0.));
			p.drawRoundedRect(cell, radius, radius);
			auto &image = _cache[index];
			if (image.isNull()) {
				image = render(index, side, own ? accent : st::windowBoldFg->c);
			}
			p.drawImage(
				cell.x() + (cell.width() - side) / 2,
				cell.y() + Px(12),
				image);
			const auto &font = st::normalFont;
			p.setFont(font);
			p.setPen(own ? st::windowActiveTextFg : st::windowSubTextFg);
			p.drawText(
				QRect(
					cell.x() + Px(6),
					cell.y() + Px(12) + side + Px(6),
					cell.width() - Px(12),
					font->height),
				Qt::AlignHCenter | Qt::AlignTop,
				font->elided(Glyphs()[index].name, cell.width() - Px(12)));
		}
	}
	void mouseMoveEvent(QMouseEvent *e) override {
		setOver(lookup(e->pos()));
	}
	void leaveEventHook(QEvent *e) override {
		setOver(-1);
	}
	void mousePressEvent(QMouseEvent *e) override {
		_down = lookup(e->pos());
	}
	void mouseReleaseEvent(QMouseEvent *e) override {
		const auto down = std::exchange(_down, -1);
		if (down >= 0 && down == lookup(e->pos())) {
			_chosen(_shown[down]);
		}
	}

private:
	[[nodiscard]] static int gap() {
		return Px(6);
	}
	[[nodiscard]] static int cellHeight() {
		return Px(12) + Px(24) + Px(6) + st::normalFont->height + Px(8);
	}
	[[nodiscard]] QRect cellRect(int position) const {
		const auto column = position % _columns;
		const auto row = position / _columns;
		const auto left = int(column * (_cell + gap()));
		return QRect(
			left,
			row * (cellHeight() + gap()),
			int(_cell),
			cellHeight());
	}
	[[nodiscard]] int lookup(QPoint point) const {
		for (auto i = 0; i != int(_shown.size()); ++i) {
			if (cellRect(i).contains(point)) {
				return i;
			}
		}
		return -1;
	}
	void setOver(int over) {
		if (_over != over) {
			_over = over;
			setCursor((over >= 0) ? style::cur_pointer : style::cur_default);
			update();
		}
	}
	[[nodiscard]] QImage render(int index, int side, QColor color) const {
		const auto &keys = Glyphs()[index].keys;
		for (const auto &key : keys) {
			if (const auto i = _pack.files.find(key)
				; i != end(_pack.files)) {
				return style::IconPackSample(key, 1, i->second, side, color);
			}
		}
		return style::IconPackSample(
			keys.front(),
			1,
			QByteArray(),
			side,
			color);
	}

	const Pack &_pack;
	const Fn<void(int)> _chosen;
	std::vector<int> _shown;
	base::flat_map<int, QImage> _cache;
	QString _query;
	bool _replaced = false;
	int _columns = 1;
	float64 _cell = 0.;
	int _over = -1;
	int _down = -1;

};

[[nodiscard]] QString PackAbout(const Pack &pack) {
	const auto count = tr::lng_exd_icons_count(
		tr::now,
		lt_amount,
		QString::number(GlyphCount(pack)));
	return pack.author.isEmpty()
		? count
		: (pack.author + u" \xB7 "_q + count);
}

struct TextField {
	Ui::InputField *field = nullptr;
	Fn<void()> fail;
};

[[nodiscard]] TextField AddTextField(
		not_null<Ui::VerticalLayout*> container,
		rpl::producer<QString> placeholder,
		const QString &value) {
	const auto wrap = container->add(
		object_ptr<Ui::FixedHeightWidget>(container, Px(44)),
		style::margins(Px(24), 0, Px(24), Px(8)));
	const auto field = Ui::CreateChild<Ui::InputField>(
		wrap,
		st::defaultMultiSelectSearchField,
		std::move(placeholder),
		value);
	const auto failed = field->lifetime().make_state<bool>(false);
	wrap->paintRequest() | rpl::on_next([=] {
		auto p = QPainter(wrap);
		auto hq = PainterHighQualityEnabler(p);
		const auto line = 1.5 * style::ConvertScale(1.);
		const auto rect = QRectF(wrap->rect()).adjusted(
			line / 2.,
			line / 2.,
			-line / 2.,
			-line / 2.);
		if (*failed) {
			p.setPen(QPen(st::attentionButtonFg->c, line));
		} else if (field->hasFocus()) {
			p.setPen(QPen(st::windowBgActive->c, line));
		} else {
			p.setPen(Qt::NoPen);
		}
		p.setBrush(st::windowBg);
		p.drawRoundedRect(rect, Px(14), Px(14));
	}, wrap->lifetime());
	wrap->widthValue() | rpl::on_next([=](int width) {
		field->resizeToWidth(width - 2 * Px(14));
		field->move(Px(14), (wrap->height() - field->height()) / 2);
	}, field->lifetime());
	field->focusedChanges() | rpl::on_next([=] {
		*failed = false;
		wrap->update();
	}, field->lifetime());
	field->changes() | rpl::on_next([=] {
		*failed = false;
		wrap->update();
	}, field->lifetime());
	return { field, [=] {
		field->setFocus();
		*failed = true;
		wrap->update();
	} };
}

void ChooseFile(
		not_null<Window::SessionController*> controller,
		not_null<QWidget*> guard) {
	FileDialog::GetOpenPath(
		Core::App().getFileDialogParent(),
		tr::lng_exd_icons_install(tr::now),
		u"Icon packs (*.icons *.zip)"_q,
		crl::guard(controller, [=](FileDialog::OpenResult &&result) {
			if (!result.paths.isEmpty()) {
				ShowInstallBox(controller, result.paths.front());
			}
		}));
}

void SaveToFile(
		not_null<Window::SessionController*> controller,
		const Pack &pack) {
	const auto data = Export(pack);
	if (data.isEmpty()) {
		controller->showToast(tr::lng_exd_icons_error_save(tr::now));
		return;
	}
	FileDialog::GetWritePath(
		Core::App().getFileDialogParent(),
		tr::lng_exd_icons_save_file(tr::now),
		u"Icon packs (*.icons)"_q,
		pack.name + u".icons"_q,
		crl::guard(controller, [=](QString &&path) {
			auto file = QFile(path);
			const auto ok = file.open(QIODevice::WriteOnly)
				&& (file.write(data) == data.size());
			controller->showToast(ok
				? tr::lng_exd_icons_saved(tr::now)
				: tr::lng_exd_icons_error_save(tr::now));
		}));
}

void ShowPackMenu(
		not_null<PackRow*> row,
		not_null<Window::SessionController*> controller,
		std::shared_ptr<base::unique_qptr<Ui::PopupMenu>> menu) {
	const auto id = row->pack().id;
	*menu = base::make_unique_q<Ui::PopupMenu>(
		row,
		st::popupMenuWithIcons);
	const auto raw = menu->get();
	raw->addAction(tr::lng_exd_icons_edit(tr::now), [=] {
		ShowEditor(controller, id);
	}, &st::menuIconEdit);
	raw->addAction(tr::lng_exd_icons_share(tr::now), [=] {
		if (const auto pack = Find(id)) {
			Plugins::SharePluginFile(controller, ExportFile(*pack));
		}
	}, &st::menuIconShare);
	raw->addAction(tr::lng_exd_icons_save_file(tr::now), [=] {
		if (const auto pack = Find(id)) {
			SaveToFile(controller, *pack);
		}
	}, &st::menuIconDownload);
	raw->addAction(tr::lng_exd_icons_delete(tr::now), [=] {
		controller->show(Ui::MakeConfirmBox({
			.text = tr::lng_exd_icons_delete_sure(
				tr::now,
				lt_name,
				Find(id).value_or(Pack()).name),
			.confirmed = [=](Fn<void()> close) {
				Remove(id);
				close();
			},
			.confirmText = tr::lng_exd_icons_delete(),
			.confirmStyle = &st::attentionBoxButton,
		}));
	}, &st::menuIconDelete);
	raw->popup(QCursor::pos());
}

} // namespace

void FillSection(
		not_null<Ui::VerticalLayout*> container,
		not_null<Window::SessionController*> controller) {
	const auto side = style::margins(Px(12), 0, Px(12), 0);
	const auto with = [=](int top) {
		auto result = side;
		result.setTop(top);
		return result;
	};

	// Base
	Ui::AddSkip(container);
	Ui::AddSubsectionTitle(container, tr::lng_exd_icons_base());
	const auto &list = BuiltIn();
	auto rows = std::vector<PackRow*>();
	for (auto i = 0; i != int(list.size()); ++i) {
		const auto row = container->add(
			object_ptr<PackRow>(container, list[i], list[i].author, false),
			with(i ? Md3::RowGap() : 0));
		row->setGroup(!i, i + 1 == int(list.size()));
		row->setActive(list[i].id == BaseId(), anim::type::instant);
		row->setClickedCallback([=, id = list[i].id] {
			crl::on_main(row, [=] { SetBase(id); });
		});
		rows.push_back(row);
	}

	// Installed
	Ui::AddSkip(container);
	const auto title = Ui::AddSubsectionTitle(
		container,
		tr::lng_exd_icons_own());
	WideSettings::AddHelp(title, tr::lng_exd_icons_own_about());
	const auto own = container->add(
		object_ptr<Ui::VerticalLayout>(container));
	const auto menu = std::make_shared<base::unique_qptr<Ui::PopupMenu>>();
	const auto rebuild = [=] {
		own->clear();
		const auto packs = Installed();
		const auto layers = Layers();
		for (auto i = 0; i != int(packs.size()); ++i) {
			const auto id = packs[i].id;
			const auto row = own->add(
				object_ptr<PackRow>(
					own,
					packs[i],
					PackAbout(packs[i]),
					true),
				with(i ? Md3::RowGap() : 0));
			row->setGroup(!i, i + 1 == int(packs.size()));
			row->setActive(layers.contains(id), anim::type::instant);
			row->setAcceptBoth();
			row->addClickHandler([=](Qt::MouseButton button) {
				if (button == Qt::RightButton) {
					ShowPackMenu(row, controller, menu);
				} else {
					crl::on_main(row, [=] {
						SetLayer(id, !Layers().contains(id));
					});
				}
			});
		}
		if (!packs.empty()) {
			Ui::AddSkip(own);
		}
		own->resizeToWidth(container->width());
	};
	rebuild();
	const auto signature = std::make_shared<QStringList>();
	const auto snapshot = [] {
		auto result = QStringList();
		for (const auto &pack : Installed()) {
			result.push_back(pack.id
				+ pack.name
				+ QString::number(pack.files.size()));
		}
		return result + QStringList{ u"|"_q } + Layers();
	};
	*signature = snapshot();
	Changes() | rpl::on_next([=] {
		const auto base = BaseId();
		for (const auto row : rows) {
			row->setActive(row->pack().id == base, anim::type::normal);
		}
		crl::on_main(own, [=] {
			auto now = snapshot();
			if (*signature != now) {
				*signature = std::move(now);
				rebuild();
			}
		});
	}, container->lifetime());

	// Actions
	::Settings::AddButtonWithIcon(
		container,
		tr::lng_exd_icons_install(),
		st::settingsButton,
		{ &st::menuIconDownload }
	)->setClickedCallback([=] { ChooseFile(controller, container); });
	::Settings::AddButtonWithIcon(
		container,
		tr::lng_exd_icons_create(),
		st::settingsButton,
		{ &st::menuIconEdit }
	)->setClickedCallback([=] { ShowEditor(controller, QString()); });
	Ui::AddSkip(container);

	// Drop
	container->setAcceptDrops(true);
	const auto dropped = [](const QMimeData *data) {
		for (const auto &url : data->urls()) {
			const auto path = url.toLocalFile();
			if (IsPackFile(path)
				|| path.endsWith(u".zip"_q, Qt::CaseInsensitive)) {
				return path;
			}
		}
		return QString();
	};
	base::install_event_filter(container, [=](not_null<QEvent*> e) {
		if (e->type() == QEvent::DragEnter) {
			const auto event = static_cast<QDragEnterEvent*>(e.get());
			if (!dropped(event->mimeData()).isEmpty()) {
				event->acceptProposedAction();
				return base::EventFilterResult::Cancel;
			}
		} else if (e->type() == QEvent::Drop) {
			const auto event = static_cast<QDropEvent*>(e.get());
			const auto path = dropped(event->mimeData());
			if (!path.isEmpty()) {
				event->acceptProposedAction();
				crl::on_main(controller, [=] {
					ShowInstallBox(controller, path);
				});
				return base::EventFilterResult::Cancel;
			}
		}
		return base::EventFilterResult::Continue;
	});
}

// Install
void ShowInstallBox(
		not_null<Window::SessionController*> controller,
		const QString &path) {
	const auto weak = base::make_weak(controller);
	crl::async([=] {
		auto result = ReadFile(path);
		crl::on_main([=, result = std::move(result)]() mutable {
			const auto strong = weak.get();
			if (!strong) {
				return;
			} else if (!result.pack) {
				strong->showToast(result.error);
				return;
			}
			const auto pack = std::make_shared<Pack>(
				std::move(*result.pack));
			const auto skipped = result.skipped;
			const auto known = Find(pack->id).has_value();
			strong->show(Box([=](not_null<Ui::GenericBox*> box) {
				box->setTitle(rpl::single(pack->name));
				const auto content = box->verticalLayout();
				content->add(
					object_ptr<Ui::FlatLabel>(
						content,
						PackAbout(*pack),
						st::boxLabel),
					st::boxRowPadding);
				auto part = std::make_shared<Pack>(*pack);
				const auto side = Px(24);
				const auto samples = content->add(
					object_ptr<Ui::FixedHeightWidget>(content, Px(132)),
					style::margins(
						st::boxRowPadding.left(),
						Px(14),
						st::boxRowPadding.right(),
						Px(8)));
				samples->paintRequest() | rpl::on_next([=] {
					auto p = QPainter(samples);
					auto hq = PainterHighQualityEnabler(p);
					p.setPen(Qt::NoPen);
					p.setBrush(WideBox::SideFill());
					p.drawRoundedRect(samples->rect(), Px(16), Px(16));
					constexpr auto kColumns = 7;
					constexpr auto kRows = 3;
					const auto stepX = samples->width() / float64(kColumns);
					const auto stepY = samples->height() / float64(kRows);
					auto shown = 0;
					for (const auto &glyph : Glyphs()) {
						if (shown == kColumns * kRows) {
							break;
						}
						const auto file = part->files.find(glyph.keys.front());
						if (file == end(part->files)) {
							continue;
						}
						const auto column = shown % kColumns;
						const auto row = shown / kColumns;
						p.drawImage(
							int(stepX * column + (stepX - side) / 2),
							int(stepY * row + (stepY - side) / 2),
							style::IconPackSample(
								glyph.keys.front(),
								1,
								file->second,
								side,
								st::windowBoldFg->c));
						++shown;
					}
				}, samples->lifetime());
				if (skipped > 0) {
					content->add(
						object_ptr<Ui::FlatLabel>(
							content,
							tr::lng_exd_icons_skipped(
								lt_amount,
								rpl::single(QString::number(skipped))),
							st::boxDividerLabel),
						st::boxRowPadding);
				}
				box->addButton(known
					? tr::lng_exd_icons_update()
					: tr::lng_exd_icons_install_action(), [=] {
					if (Save(*pack)) {
						SetLayer(pack->id, true);
						controller->showToast(
							tr::lng_exd_icons_installed(tr::now));
					} else {
						controller->showToast(
							tr::lng_exd_icons_error_save(tr::now));
					}
					box->closeBox();
				});
				box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
			}));
		});
	});
}

// Editor
void ShowEditor(
		not_null<Window::SessionController*> controller,
		const QString &id) {
	struct State {
		Pack pack;
		Grid *grid = nullptr;
		rpl::variable<QString> count;
		base::unique_qptr<Ui::PopupMenu> menu;
		QString query;
		bool replaced = false;
		bool changed = false;
	};
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		const auto wide = WideBox::Setup(
			box,
			not_null<QWidget*>(controller->widget().get()));
		box->addTopButton(st::boxTitleClose, [=] { box->closeBox(); });
		const auto state = wide.root->lifetime().make_state<State>();
		if (auto found = Find(id)) {
			state->pack = std::move(*found);
		} else {
			state->pack.version = u"1.0"_q;
		}
		const auto refresh = [=] {
			state->count = tr::lng_exd_icons_replaced(
				tr::now,
				lt_amount,
				QString::number(GlyphCount(state->pack)),
				lt_total,
				QString::number(Glyphs().size()));
		};
		refresh();

		// Side
		const auto side = wide.side;
		side->add(
			object_ptr<Ui::FlatLabel>(
				side,
				id.isEmpty()
					? tr::lng_exd_icons_create()
					: tr::lng_exd_icons_edit(),
				st::exdWideTitle),
			style::margins(Px(24), Px(28), Px(24), 0));
		side->add(
			object_ptr<Ui::FlatLabel>(
				side,
				state->count.value(),
				st::exdWideSubtitle),
			style::margins(Px(24), Px(6), Px(24), Px(14)));
		const auto nameField = AddTextField(
			side,
			tr::lng_exd_icons_name(),
			state->pack.name);
		const auto name = nameField.field;
		name->setMaxLength(64);
		const auto author = AddTextField(
			side,
			tr::lng_exd_icons_author(),
			state->pack.author).field;
		author->setMaxLength(64);
		const auto collect = [=] {
			const auto text = name->getLastText().simplified();
			if (text.isEmpty()) {
				nameField.fail();
				return false;
			}
			state->pack.name = text;
			state->pack.author = author->getLastText().simplified();
			if (state->pack.id.isEmpty()) {
				state->pack.id = NewId(
					text + QString::number(crl::now()));
			}
			return true;
		};
		WideBox::AddButton(
			wide.foot,
			tr::lng_exd_icons_save(),
			true
		)->setClickedCallback([=] {
			if (!collect()) {
				return;
			} else if (state->pack.files.empty()) {
				controller->showToast(tr::lng_exd_icons_nothing(tr::now));
				return;
			} else if (!Save(state->pack)) {
				controller->showToast(
					tr::lng_exd_icons_error_save(tr::now));
				return;
			}
			SetLayer(state->pack.id, true);
			box->closeBox();
		});
		WideBox::AddButton(
			wide.foot,
			tr::lng_exd_icons_save_file(),
			false
		)->setClickedCallback([=] {
			if (state->pack.files.empty()) {
				controller->showToast(tr::lng_exd_icons_nothing(tr::now));
			} else if (collect()) {
				SaveToFile(controller, state->pack);
			}
		});
		WideBox::FinishFoot(wide.foot);

		// Body
		const auto body = wide.body;
		const auto pill = body->add(
			object_ptr<Ui::FixedHeightWidget>(body, Px(40)),
			style::margins(0, 0, Px(44), Px(8)));
		pill->paintRequest() | rpl::on_next([=] {
			auto p = QPainter(pill);
			auto hq = PainterHighQualityEnabler(p);
			const auto radius = pill->height() / 2.;
			p.setPen(Qt::NoPen);
			p.setBrush(WideBox::SideFill());
			p.drawRoundedRect(pill->rect(), radius, radius);
			st::menuIconSearch.paintInCenter(
				p,
				QRect(Px(8), 0, Px(28), pill->height()),
				st::windowSubTextFg->c);
		}, pill->lifetime());
		const auto search = Ui::CreateChild<Ui::InputField>(
			pill,
			st::defaultMultiSelectSearchField,
			tr::lng_dlg_filter());
		pill->widthValue() | rpl::on_next([=](int width) {
			search->resizeToWidth(width - Px(44) - Px(16));
			search->move(Px(44), (pill->height() - search->height()) / 2);
		}, search->lifetime());
		const auto only = body->add(
			object_ptr<WideBox::ToggleRow>(
				body,
				tr::lng_exd_icons_only_replaced(tr::now),
				QString(),
				false,
				true,
				true),
			style::margins(0, 0, 0, Px(10)));

		const auto replace = [=](int index, const QByteArray &bytes) {
			for (const auto &key : Glyphs()[index].keys) {
				if (bytes.isEmpty()) {
					state->pack.files.remove(key);
				} else {
					state->pack.files[key] = bytes;
				}
			}
			state->changed = true;
			state->grid->refresh();
			refresh();
		};
		const auto choose = [=](int index) {
			FileDialog::GetOpenPath(
				wide.root,
				tr::lng_exd_icons_choose(tr::now),
				u"Icons (*.svg *.png *.webp)"_q,
				crl::guard(wide.root, [=](FileDialog::OpenResult &&result) {
					auto bytes = result.remoteContent;
					if (bytes.isEmpty() && !result.paths.isEmpty()) {
						auto file = QFile(result.paths.front());
						if (file.size() <= 1024 * 1024
							&& file.open(QIODevice::ReadOnly)) {
							bytes = file.readAll();
						}
					}
					if (bytes.isEmpty() && result.paths.isEmpty()) {
						return;
					} else if (!style::ValidIconFile(bytes)) {
						controller->showToast(
							tr::lng_exd_icons_error_icon(tr::now));
						return;
					}
					replace(index, bytes);
				}));
		};
		state->grid = body->add(object_ptr<Grid>(
			body,
			state->pack,
			[=](int index) {
				if (!state->grid->changed(index)) {
					choose(index);
					return;
				}
				state->menu = base::make_unique_q<Ui::PopupMenu>(
					wide.root,
					st::popupMenuWithIcons);
				state->menu->addAction(
					tr::lng_exd_icons_choose(tr::now),
					[=] { choose(index); },
					&st::menuIconPhoto);
				state->menu->addAction(
					tr::lng_exd_icons_reset(tr::now),
					[=] { replace(index, QByteArray()); },
					&st::menuIconRestore);
				state->menu->popup(QCursor::pos());
			}));
		const auto apply = [=] {
			state->grid->filter(state->query, state->replaced);
		};
		search->changes() | rpl::on_next([=] {
			state->query = search->getLastText();
			apply();
		}, search->lifetime());
		only->setChanged([=](bool value) {
			state->replaced = value;
			apply();
		});
		box->setFocusCallback([=] {
			if (id.isEmpty()) {
				name->setFocusFast();
			} else {
				search->setFocusFast();
			}
		});
	}));
}

} // namespace Exd::IconPacks
