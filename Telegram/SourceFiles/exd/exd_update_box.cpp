#include "exd/exd_update_box.h"
#include "exd/exd_loading_skeleton.h"

#include "apiwrap.h"
#include "exd/exd_app_icon.h"
#include "exd/exd_config.h"
#include "exd/exd_grouped_row.h"
#include "exd/exd_update.h"
#include "exd/exd_settings_sync.h"
#include "exd/exd_wide_box.h"
#include "base/unixtime.h"
#include "lang/lang_keys.h"
#include "lang/lang_instance.h"
#include "main/main_session.h"
#include "mainwindow.h"
#include "settings/settings_common.h"
#include "ui/layers/generic_box.h"
#include "ui/painter.h"
#include "ui/vertical_list.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/labels.h"
#include "ui/wrap/slide_wrap.h"
#include "ui/wrap/vertical_layout.h"
#include "window/window_session_controller.h"
#include "styles/style_boxes.h"
#include "styles/style_layers.h"
#include "styles/style_settings.h"

namespace Exd {
namespace {

enum class Status {
	Checking,
	Latest,
	Available,
	Failed,
};

struct BoxState {
	Status status = Status::Checking;
	QString translated;
	QString translatedFor;
	bool showOriginal = false;
	bool translating = false;
	rpl::variable<QString> version;
	rpl::variable<QString> about;
	rpl::variable<QString> action;
	bool syncing = false;
	bool updated = false;
	float64 progress = -1.;
	Fn<void()> render;
};

[[nodiscard]] QString FormatNotes(const QString &markdown) {
	auto lines = QStringList();
	for (auto line : markdown.split('\n')) {
		line = line.trimmed();
		if (line.startsWith(u"Installation:"_q)) {
			break;
		}
		line.replace('`', QString());
		line.replace(u"**"_q, QString());
		line.replace(u"__"_q, QString());
		while (line.startsWith('#')) {
			line = line.mid(1);
		}
		line = line.trimmed();
		if (line.startsWith(u"- "_q) || line.startsWith(u"* "_q)) {
			line = QString::fromUtf8("\xE2\x80\xA2 ") + line.mid(2).trimmed();
		}
		lines.push_back(line);
	}
	while (!lines.isEmpty() && lines.back().isEmpty()) {
		lines.pop_back();
	}
	return lines.join('\n');
}

[[nodiscard]] QString LanguageCode() {
	return Lang::LanguageIdOrDefault(Lang::Id()).left(2).toLower();
}

class ModeSelector final : public Ui::RpWidget {
public:
	ModeSelector(
		QWidget *parent,
		std::vector<QString> labels,
		int selected,
		Fn<void(int)> changed)
	: RpWidget(parent)
	, _labels(std::move(labels))
	, _selected(selected)
	, _changed(std::move(changed))
	, _hovers(_labels.size()) {
		setMouseTracking(true);
		setCursor(style::cur_pointer);
		resize(width(), st::exdUpdateModeHeight);
	}

protected:
	void paintEvent(QPaintEvent *e) override {
		auto p = QPainter(this);
		auto hq = PainterHighQualityEnabler(p);
		const auto count = int(_labels.size());
		if (!count) {
			return;
		}
		const auto full = QRectF(rect());
		const auto radius = full.height() / 2.;
		p.setPen(Qt::NoPen);
		p.setBrush(WideBox::SideFill());
		p.drawRoundedRect(full, radius, radius);

		const auto inner = full.marginsRemoved({ 4., 4., 4., 4. });
		const auto each = inner.width() / count;
		const auto position = _move.value(_selected);
		const auto pill = QRectF(
			inner.x() + each * position,
			inner.y(),
			each,
			inner.height());
		for (auto i = 0; i != count; ++i) {
			const auto hover = _hovers[i].value((i == _over) ? 1. : 0.);
			if (hover > 0. && i != _selected) {
				auto color = st::windowFg->c;
				color.setAlphaF(0.06 * hover);
				p.setBrush(color);
				p.drawRoundedRect(
					QRectF(inner.x() + each * i, inner.y(), each, inner.height()),
					inner.height() / 2.,
					inner.height() / 2.);
			}
		}
		p.setBrush(st::activeButtonBg);
		p.drawRoundedRect(pill, inner.height() / 2., inner.height() / 2.);
		p.setFont(st::normalFont);
		for (auto i = 0; i != count; ++i) {
			const auto segment = QRectF(
				inner.x() + each * i,
				inner.y(),
				each,
				inner.height());
			const auto active = 1. - std::min(std::abs(position - i), 1.);
			p.setPen(anim::color(
				st::windowFg,
				st::activeButtonFg,
				active));
			p.drawText(
				segment,
				st::normalFont->elided(_labels[i], int(each) - 8),
				style::al_center);
		}
	}

	void mouseMoveEvent(QMouseEvent *e) override {
		setOver(indexAt(e->pos()));
	}

	void leaveEventHook(QEvent *e) override {
		setOver(-1);
	}

	void mousePressEvent(QMouseEvent *e) override {
		const auto index = indexAt(e->pos());
		if (index < 0 || index == _selected) {
			return;
		}
		_move.start(
			[=] { update(); },
			_selected,
			index,
			st::exdUpdateModeDuration,
			anim::easeOutCubic);
		_selected = index;
		update();
		if (_changed) {
			_changed(index);
		}
	}

private:
	[[nodiscard]] int indexAt(QPoint point) const {
		const auto count = int(_labels.size());
		if (!count || !rect().contains(point)) {
			return -1;
		}
		return std::clamp(point.x() * count / std::max(width(), 1), 0, count - 1);
	}

	void setOver(int index) {
		if (_over == index) {
			return;
		}
		const auto was = _over;
		_over = index;
		for (const auto i : { was, index }) {
			if (i >= 0) {
				_hovers[i].start(
					[=] { update(); },
					(i == index) ? 0. : 1.,
					(i == index) ? 1. : 0.,
					st::exdUpdateModeDuration);
			}
		}
	}

	std::vector<QString> _labels;
	int _selected = 0;
	int _over = -1;
	Fn<void(int)> _changed;
	Ui::Animations::Simple _move;
	std::vector<Ui::Animations::Simple> _hovers;

};

// Notes
struct NotesGroup {
	QString title;
	QStringList lines;
};

[[nodiscard]] std::vector<NotesGroup> SplitNotes(const QString &notes) {
	const auto bullet = QString::fromUtf8("\xE2\x80\xA2");
	auto result = std::vector<NotesGroup>();
	for (auto line : notes.split('\n')) {
		line = line.trimmed();
		if (line.isEmpty()) {
			continue;
		}
		if (line.startsWith(bullet)) {
			if (result.empty()) {
				result.push_back({});
			}
			result.back().lines.push_back(line.mid(bullet.size()).trimmed());
		} else if (line.endsWith(':')) {
			result.push_back({ line.chopped(1) });
		} else if (result.empty() || result.back().lines.isEmpty()) {
			result.push_back({ line });
		} else {
			result.back().lines.push_back(line);
		}
	}
	return result;
}

[[nodiscard]] QString SizeText(double bytes) {
	return QString::number(int(base::SafeRound(bytes / (1024. * 1024.))));
}

class NotesList final : public Ui::RpWidget {
public:
	NotesList(QWidget *parent, const QStringList &lines) : RpWidget(parent) {
		for (const auto &line : lines) {
			const auto label = Ui::CreateChild<Ui::FlatLabel>(
				this,
				line,
				st::boxLabel);
			label->setSelectable(true);
			_labels.push_back(label);
		}
	}

protected:
	int resizeGetHeight(int width) override {
		const auto left = WideBox::Px(18);
		auto top = 0;
		for (const auto label : _labels) {
			label->resizeToWidth(std::max(width - left, 1));
			label->moveToLeft(left, top, width);
			top += label->height() + WideBox::Px(5);
		}
		return std::max(top - WideBox::Px(5), 0);
	}
	void paintEvent(QPaintEvent *e) override {
		auto p = QPainter(this);
		auto hq = PainterHighQualityEnabler(p);
		p.setPen(Qt::NoPen);
		p.setBrush(st::windowSubTextFg);
		const auto size = style::ConvertScaleExact(5.);
		const auto line = st::boxLabel.style.lineHeight
			? st::boxLabel.style.lineHeight
			: st::boxLabel.style.font->height;
		for (const auto label : _labels) {
			p.drawEllipse(QRectF(
				WideBox::Px(4),
				label->y() + (line - size) / 2.,
				size,
				size));
		}
	}

private:
	std::vector<Ui::FlatLabel*> _labels;

};

void Translate(
		not_null<Main::Session*> session,
		const QString &text,
		Fn<void(QString)> done) {
	using Flag = MTPmessages_TranslateText::Flag;
	session->api().request(MTPmessages_TranslateText(
		MTP_flags(Flag::f_text),
		MTP_inputPeerEmpty(),
		MTPVector<MTPint>(),
		MTP_vector<MTPTextWithEntities>(1, MTP_textWithEntities(
			MTP_string(text),
			MTP_vector<MTPMessageEntity>())),
		MTP_string(LanguageCode()),
		MTPstring()
	)).done([=](const MTPmessages_TranslatedText &result) {
		const auto &list = result.data().vresult().v;
		done(list.isEmpty()
			? QString()
			: qs(list.front().data().vtext()));
	}).fail([=] {
		done(QString());
	}).send();
}

} // namespace

void ShowUpdateBox(
		not_null<Window::SessionController*> controller,
		bool updated) {
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		const auto px = [](int value) { return WideBox::Px(value); };
		const auto wide = WideBox::Setup(
			box,
			not_null<QWidget*>(controller->widget().get()));
		box->addTopButton(st::boxTitleClose, [=] { box->closeBox(); });

		const auto session = &controller->session();
		const auto state = box->lifetime().make_state<BoxState>();
		state->updated = updated;

		// Side
		const auto side = wide.side;
		const auto logoSize = px(72);
		const auto logo = side->add(
			object_ptr<Ui::FixedHeightWidget>(side, logoSize),
			style::margins(px(24), px(28), px(24), 0));
		logo->paintRequest() | rpl::on_next([=] {
			auto p = QPainter(logo);
			auto image = Exd::AppIcon::Render(
				logoSize * style::DevicePixelRatio(),
				Exd::String(u"app_icon"_q),
				true);
			image.setDevicePixelRatio(style::DevicePixelRatio());
			p.drawImage(0, 0, image);
		}, logo->lifetime());
		side->add(
			object_ptr<Ui::FlatLabel>(
				side,
				state->version.value(),
				st::exdWideTitle),
			style::margins(px(24), px(18), px(24), 0));
		side->add(
			object_ptr<Ui::FlatLabel>(
				side,
				state->about.value(),
				st::exdWideSubtitle),
			style::margins(px(24), px(6), px(24), 0));
		const auto progress = side->add(
			object_ptr<Ui::SlideWrap<Ui::FixedHeightWidget>>(
				side,
				object_ptr<Ui::FixedHeightWidget>(side, px(8)),
				style::margins(px(24), px(14), px(24), px(6))));
		progress->hide(anim::type::instant);
		const auto line = progress->entity();
		line->paintRequest() | rpl::on_next([=] {
			auto p = QPainter(line);
			auto hq = PainterHighQualityEnabler(p);
			const auto radius = line->height() / 2.;
			p.setPen(Qt::NoPen);
			p.setBrush(st::windowBgOver);
			p.drawRoundedRect(line->rect(), radius, radius);
			const auto value = std::clamp(state->progress, 0., 1.);
			if (value > 0.) {
				p.setBrush(st::windowBgActive);
				p.drawRoundedRect(
					QRectF(
						0,
						0,
						std::max(line->width() * value, 2. * radius),
						line->height()),
					radius,
					radius);
			}
		}, line->lifetime());

		const auto main = WideBox::AddButton(
			wide.foot,
			state->action.value(),
			true);
		const auto skip = wide.foot->add(
			object_ptr<Ui::SlideWrap<Ui::VerticalLayout>>(
				wide.foot,
				object_ptr<Ui::VerticalLayout>(wide.foot)));
		WideBox::AddButton(
			skip->entity(),
			tr::lng_exd_update_skip(),
			false
		)->setClickedCallback([=] {
			const auto version = Exd::Update::LatestRelease().version;
			Exd::Update::Skip();
			controller->showToast(tr::lng_exd_update_skipped(
				tr::now,
				lt_version,
				version));
			box->closeBox();
		});
		skip->hide(anim::type::instant);
		WideBox::AddButton(
			wide.foot,
			tr::lng_exd_update_all(),
			false
		)->setClickedCallback([] { Exd::Update::OpenAllReleases(); });
		WideBox::FinishFoot(wide.foot);

		// Body
		const auto body = wide.body;
		const auto header = [=](
				not_null<Ui::VerticalLayout*> to,
				rpl::producer<QString> text,
				bool first) {
			to->add(
				object_ptr<Ui::FlatLabel>(
					to,
					std::move(text),
					st::exdWideHeader),
				style::margins(px(16), first ? 0 : px(18), px(16), px(8)));
		};
		const auto notes = body->add(
			object_ptr<Ui::VerticalLayout>(body),
			style::margins(),
			style::al_justify);
		header(body, tr::lng_exd_auto_update(), false);
		body->add(
			object_ptr<ModeSelector>(
				body,
				std::vector<QString>{
					tr::lng_exd_auto_update_install(tr::now),
					tr::lng_exd_auto_update_download(tr::now),
					tr::lng_exd_auto_update_off(tr::now),
				},
				std::clamp(Exd::Int(u"auto_update"_q), 0, 2),
				[](int mode) {
					Exd::Config::Instance().setInt(u"auto_update"_q, mode);
				}),
			style::margins(),
			style::al_justify);
		header(body, tr::lng_exd_update_more(), false);
		const auto check = std::make_shared<Fn<void()>>();
		const auto beta = body->add(
			object_ptr<WideBox::ToggleRow>(
				body,
				tr::lng_exd_update_beta(tr::now),
				tr::lng_exd_update_beta_about(tr::now),
				Exd::Bool(u"exd_update_beta"_q),
				true,
				false),
			style::margins(),
			style::al_justify);
		beta->setChanged([=](bool value) {
			Exd::Config::Instance().setBool(u"exd_update_beta"_q, value);
			(*check)();
		});
		const auto syncText = [=] {
			const auto date = Exd::SettingsSync::LocalDate();
			return state->syncing
				? tr::lng_exd_sync_running(tr::now)
				: (date > 0)
				? tr::lng_exd_sync_last(
					tr::now,
					lt_date,
					langDateTime(base::unixtime::parse(date)))
				: tr::lng_exd_sync_never_done(tr::now);
		};
		const auto sync = body->add(
			object_ptr<WideBox::ToggleRow>(
				body,
				tr::lng_exd_sync_title(tr::now),
				syncText(),
				Exd::Bool(u"exd_sync_auto"_q),
				false,
				true),
			style::margins(0, Md3::RowGap(), 0, 0),
			style::al_justify);
		sync->setChanged([=](bool value) {
			Exd::Config::Instance().setBool(u"exd_sync_auto"_q, value);
			if (!value || state->syncing) {
				return;
			}
			state->syncing = true;
			sync->setAbout(syncText());
			const auto weak = base::make_weak(box.get());
			const auto weakController = base::make_weak(controller);
			Exd::SettingsSync::Upload(session, [=](QString error) {
				if (weakController && !error.isEmpty()) {
					weakController->showToast(
						tr::lng_exd_sync_failed(tr::now, lt_error, error));
				}
				if (weak) {
					state->syncing = false;
					sync->setAbout(syncText());
				}
			});
		});

		// Render
		const auto renderSide = [=] {
			const auto release = Exd::Update::LatestRelease();
			const auto available = (state->status == Status::Available);
			const auto downloading = available
				&& (state->progress >= 0.)
				&& (state->progress < 1.);
			auto version = available
				? release.version
				: Exd::Update::VersionText();
			if (version.startsWith('v')) {
				version = version.mid(1);
			}
			state->version = version;
			state->about = downloading
				? (release.size > 0
					? tr::lng_exd_update_loading_size(
						tr::now,
						lt_ready,
						SizeText(release.size * state->progress),
						lt_total,
						SizeText(release.size))
					: tr::lng_exd_update_downloading(
						tr::now,
						lt_percent,
						QString::number(int(state->progress * 100))))
				: available
				? ((release.size > 0)
					? tr::lng_exd_update_ready_size(
						tr::now,
						lt_total,
						SizeText(release.size))
					: tr::lng_exd_update_ready(tr::now))
				: (state->status == Status::Checking)
				? tr::lng_exd_update_checking(tr::now)
				: (state->status == Status::Failed)
				? tr::lng_exd_update_failed(tr::now)
				: tr::lng_exd_update_latest(tr::now);
			state->action = (available && release.installable)
				? tr::lng_exd_update_button(tr::now)
				: available
				? tr::lng_exd_update_open(tr::now)
				: tr::lng_exd_update_check(tr::now);
			main->setDisabled(downloading
				|| (state->status == Status::Checking));
			progress->toggle(downloading, anim::type::instant);
			skip->toggle(available && !downloading, anim::type::instant);
			line->update();
		};
		state->render = [=] {
			while (notes->count()) {
				delete notes->widgetAt(0);
			}
			const auto release = Exd::Update::LatestRelease();
			const auto original = FormatNotes(release.notes);
			header(notes, tr::lng_exd_update_notes(), true);
			if (state->status == Status::Checking && original.isEmpty()) {
				const auto card = Md3::AddGroupedCard(notes, {});
				LoadingSkeleton::Add(card, LoadingSkeleton::Shape::Text, 5);
			} else if (original.isEmpty()) {
				const auto card = Md3::AddGroupedCard(notes, {});
				card->add(
					object_ptr<Ui::FlatLabel>(
						card,
						tr::lng_exd_update_failed_about(),
						st::exdUpdateCardText),
					style::margins(px(16), px(14), px(16), px(14)));
			} else {
				const auto translated = !state->translated.isEmpty()
					&& (state->translatedFor == release.version);
				const auto shown = (translated && !state->showOriginal)
					? state->translated
					: original;
				for (const auto &group : SplitNotes(shown)) {
					const auto card = Md3::AddGroupedCard(notes, {});
					if (!group.title.isEmpty()) {
						card->add(
							object_ptr<Ui::FlatLabel>(
								card,
								group.title,
								st::exdUpdateCardTitle),
							style::margins(
								px(16),
								px(14),
								px(16),
								group.lines.isEmpty() ? px(14) : px(6)));
					}
					if (!group.lines.isEmpty()) {
						card->add(
							object_ptr<NotesList>(card, group.lines),
							style::margins(
								px(16),
								group.title.isEmpty() ? px(14) : 0,
								px(16),
								px(14)),
							style::al_justify);
					}
				}
				if (translated) {
					const auto toggle = notes->add(
						object_ptr<Ui::LinkButton>(
							notes,
							state->showOriginal
								? tr::lng_exd_update_show_translation(tr::now)
								: tr::lng_exd_update_show_original(tr::now)),
						style::margins(px(16), px(10), px(16), 0));
					toggle->setClickedCallback([=] {
						state->showOriginal = !state->showOriginal;
						crl::on_main(box, [=] { state->render(); });
					});
				}
			}
			notes->resizeToWidth(notes->width());
			renderSide();
		};
		const auto translateIfNeeded = [=] {
			const auto release = Exd::Update::LatestRelease();
			const auto text = FormatNotes(release.notes);
			if (text.isEmpty()
				|| LanguageCode() == u"en"_q
				|| state->translating
				|| state->translatedFor == release.version) {
				return;
			}
			state->translating = true;
			const auto weak = base::make_weak(box.get());
			Translate(session, text, [=](QString result) {
				if (!weak) {
					return;
				}
				state->translating = false;
				state->translatedFor = release.version;
				state->translated = result;
				state->render();
			});
		};
		*check = [=] {
			state->status = Status::Checking;
			state->render();
			const auto weak = base::make_weak(box.get());
			Exd::Update::CheckNow([=](Exd::Update::CheckResult result) {
				if (!weak) {
					return;
				}
				using Result = Exd::Update::CheckResult;
				state->status = (result == Result::Available)
					? Status::Available
					: (result == Result::Latest)
					? Status::Latest
					: Status::Failed;
				state->render();
				translateIfNeeded();
			});
		};
		main->setClickedCallback([=] {
			if (main->isDisabled()) {
				return;
			}
			const auto release = Exd::Update::LatestRelease();
			if (state->status != Status::Available) {
				(*check)();
			} else if (release.installable) {
				Exd::Update::Install();
			} else {
				Exd::Update::OpenRelease();
			}
		});
		Exd::Update::ProgressValue(
		) | rpl::on_next([=](float64 value) {
			state->progress = value;
			renderSide();
		}, box->lifetime());

		(*check)();
	}));
}

} // namespace Exd
