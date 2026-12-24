#include "exd/exd_chat_rules.h"

#include "apiwrap.h"
#include "data/data_channel.h"
#include "data/data_peer.h"
#include "data/data_session.h"
#include "exd/exd_config.h"
#include "exd/exd_grouped_row.h"
#include "exd/exd_wide_box.h"
#include "history/history.h"
#include "history/history_item.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "ui/layers/generic_box.h"
#include "ui/painter.h"
#include "ui/userpic_view.h"
#include "ui/widgets/labels.h"
#include "ui/wrap/vertical_layout.h"
#include "window/window_session_controller.h"
#include "styles/style_boxes.h"
#include "styles/style_layers.h"
#include "styles/style_settings.h"

namespace Exd::ChatRules {
namespace {

using WideBox::Px;

const auto kKey = u"chat_rules"_q;

struct Rules {
	std::array<Rule, 3> list = {
		Rule::Default,
		Rule::Default,
		Rule::Default,
	};

	[[nodiscard]] bool empty() const {
		return ranges::all_of(list, [](Rule rule) {
			return rule == Rule::Default;
		});
	}
};

using Map = base::flat_map<uint64, Rules>;

[[nodiscard]] Map Parse() {
	auto result = Map();
	const auto parts = String(kKey).split(',', Qt::SkipEmptyParts);
	for (const auto &part : parts) {
		const auto peerId = part.section(':', 0, 0).toULongLong();
		const auto values = part.section(':', 1, 1);
		if (!peerId || values.size() != 3) {
			continue;
		}
		auto rules = Rules();
		for (auto i = 0; i != 3; ++i) {
			rules.list[i] = Rule(std::clamp(values[i].digitValue(), 0, 2));
		}
		if (!rules.empty()) {
			result.emplace(peerId, rules);
		}
	}
	return result;
}

[[nodiscard]] rpl::variable<int> &CountVariable() {
	static auto result = rpl::variable<int>(0);
	return result;
}

[[nodiscard]] const Map &Current() {
	static auto map = Map();
	static auto lifetime = rpl::lifetime();
	if (!lifetime) {
		Config::Instance().stringChanges(
			kKey
		) | rpl::on_next([](const QString &) {
			map = Parse();
			CountVariable() = int(map.size());
		}, lifetime);
	}
	return map;
}

void Save(const Map &map) {
	auto parts = QStringList();
	for (const auto &[peerId, rules] : map) {
		auto values = QString();
		for (const auto rule : rules.list) {
			values.append(QString::number(int(rule)));
		}
		parts.push_back(QString::number(peerId) + ':' + values);
	}
	Config::Instance().setString(kKey, parts.join(','));
}

[[nodiscard]] tr::phrase<> Title(Kind kind) {
	switch (kind) {
	case Kind::Read: return tr::lng_exd_rules_read;
	case Kind::Typing: return tr::lng_exd_rules_typing;
	case Kind::Deleted: return tr::lng_exd_rules_deleted;
	}
	Unexpected("Kind in ChatRules::Title.");
}

[[nodiscard]] tr::phrase<> Name(Kind kind, Rule rule) {
	const auto save = (kind == Kind::Deleted);
	switch (rule) {
	case Rule::Default: return tr::lng_exd_rules_default;
	case Rule::Always: return save
		? tr::lng_exd_rules_save
		: tr::lng_exd_rules_send;
	case Rule::Never: return save
		? tr::lng_exd_rules_not_save
		: tr::lng_exd_rules_not_send;
	}
	Unexpected("Rule in ChatRules::Name.");
}

[[nodiscard]] QString Summary(uint64 peerId) {
	auto parts = QStringList();
	for (const auto kind : { Kind::Read, Kind::Typing, Kind::Deleted }) {
		const auto rule = Get(peerId, kind);
		if (rule != Rule::Default) {
			parts.push_back(Title(kind)(tr::now)
				+ u": "_q
				+ Name(kind, rule)(tr::now).toLower());
		}
	}
	return parts.join(u", "_q);
}

class PeerRow final : public Ui::AbstractButton {
public:
	PeerRow(
		QWidget *parent,
		not_null<PeerData*> peer,
		bool first,
		bool last)
	: AbstractButton(parent)
	, _peer(peer)
	, _summary(Summary(peer->id.value))
	, _first(first)
	, _last(last) {
		setAccessibleName(peer->name());
		peer->session().downloaderTaskFinished(
		) | rpl::on_next([=] { update(); }, lifetime());
	}

protected:
	int resizeGetHeight(int width) override {
		return Px(56);
	}
	void onStateChanged(State was, StateChangeSource source) override {
		update();
	}
	void paintEvent(QPaintEvent *e) override {
		auto p = Painter(this);
		auto hq = PainterHighQualityEnabler(p);
		p.fillPath(
			Md3::RowShape(rect(), _first, _last),
			anim::color(
				WideBox::SideFill(),
				st::windowFg->c,
				isOver() ? .05 : 0.));
		const auto size = Px(38);
		const auto left = Px(12);
		_peer->paintUserpicLeft(
			p,
			_view,
			left,
			(height() - size) / 2,
			width(),
			size);
		const auto x = left + size + Px(12);
		const auto available = width() - x - Px(14);
		const auto &title = st::semiboldFont;
		const auto &about = st::normalFont;
		const auto top = (height() - title->height - about->height) / 2;
		p.setFont(title);
		p.setPen(st::windowBoldFg);
		p.drawText(
			x,
			top + title->ascent,
			title->elided(_peer->name(), available));
		p.setFont(about);
		p.setPen(st::windowSubTextFg);
		p.drawText(
			x,
			top + title->height + about->ascent,
			about->elided(_summary, available));
	}

private:
	const not_null<PeerData*> _peer;
	const QString _summary;
	Ui::PeerUserpicView _view;
	const bool _first = false;
	const bool _last = false;

};

} // namespace

Rule Get(uint64 peerId, Kind kind) {
	const auto &map = Current();
	const auto i = map.find(peerId);
	return (i != end(map)) ? i->second.list[int(kind)] : Rule::Default;
}

void Set(uint64 peerId, Kind kind, Rule rule) {
	if (Get(peerId, kind) == rule) {
		return;
	}
	auto map = Current();
	map[peerId].list[int(kind)] = rule;
	if (map[peerId].empty()) {
		map.remove(peerId);
	}
	Save(map);
}

int Count() {
	return int(Current().size());
}

rpl::producer<int> CountValue() {
	(void)Current();
	return CountVariable().value();
}

// Checks
bool HideRead(uint64 peerId) {
	const auto rule = Get(peerId, Kind::Read);
	return (rule == Rule::Default) ? GhostRead() : (rule == Rule::Never);
}

bool HideTyping(uint64 peerId) {
	const auto rule = Get(peerId, Kind::Typing);
	return (rule == Rule::Default) ? GhostTyping() : (rule == Rule::Never);
}

bool SaveDeleted(uint64 peerId) {
	const auto rule = Get(peerId, Kind::Deleted);
	return (rule == Rule::Default)
		? Exd::SaveDeleted()
		: (rule == Rule::Always);
}

bool SaveDeletedAnywhere() {
	return Exd::SaveDeleted()
		|| ranges::any_of(Current(), [](const auto &pair) {
			return pair.second.list[int(Kind::Deleted)] == Rule::Always;
		});
}

// Read
void SendRead(
		not_null<Window::SessionController*> controller,
		not_null<History*> history,
		MsgId rootId,
		MsgId tillId) {
	const auto peer = history->peer;
	if (!tillId) {
		if (const auto item = history->lastServerMessage()) {
			tillId = item->id;
		}
	}
	if (!IsServerMsgId(tillId)) {
		return;
	}
	const auto weak = base::make_weak(controller);
	const auto done = [=] {
		if (const auto strong = weak.get()) {
			strong->showToast(tr::lng_exd_rules_read_sent(tr::now));
		}
	};
	const auto api = &history->session().api();
	if (rootId) {
		api->request(MTPmessages_ReadDiscussion(
			peer->input(),
			MTP_int(rootId),
			MTP_int(tillId)
		)).done(done).send();
	} else if (const auto channel = peer->asChannel()) {
		api->request(MTPchannels_ReadHistory(
			channel->inputChannel(),
			MTP_int(tillId)
		)).done(done).send();
	} else {
		api->request(MTPmessages_ReadHistory(
			peer->input(),
			MTP_int(tillId)
		)).done([=](const MTPmessages_AffectedMessages &result) {
			api->applyAffectedMessages(peer, result);
			done();
		}).send();
	}
}

// Boxes
void ShowBox(
		not_null<Window::SessionController*> controller,
		not_null<PeerData*> peer) {
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		const auto peerId = peer->id.value;
		box->setTitle(tr::lng_exd_rules_title());
		box->setWidth(st::boxWideWidth);
		const auto content = box->verticalLayout();
		const auto side = st::boxRowPadding.left();
		content->add(
			object_ptr<Ui::FlatLabel>(
				content,
				peer->name(),
				st::exdWideSubtitle),
			style::margins(side, 0, side, Px(4)));
		for (const auto kind : { Kind::Read, Kind::Typing, Kind::Deleted }) {
			content->add(
				object_ptr<Ui::FlatLabel>(
					content,
					Title(kind)(),
					st::exdWideHeader),
				style::margins(side, Px(14), side, Px(8)));
			auto names = std::vector<QString>();
			for (const auto rule : {
					Rule::Default,
					Rule::Always,
					Rule::Never }) {
				names.push_back(Name(kind, rule)(tr::now));
			}
			content->add(
				object_ptr<WideBox::ModeSelector>(
					content,
					std::move(names),
					int(Get(peerId, kind)),
					[=](int index) { Set(peerId, kind, Rule(index)); }),
				style::margins(side, 0, side, 0),
				style::al_justify);
		}
		content->add(
			object_ptr<Ui::FlatLabel>(
				content,
				tr::lng_exd_rules_about(),
				st::exdWideSubtitle),
			style::margins(side, Px(16), side, Px(8)));
		box->addButton(tr::lng_box_done(), [=] { box->closeBox(); });
	}));
}

void ShowList(not_null<Window::SessionController*> controller) {
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(tr::lng_exd_rules_list());
		box->setWidth(st::boxWideWidth);
		const auto content = box->verticalLayout();
		const auto side = st::boxRowPadding.left() - Px(8);
		const auto list = content->add(
			object_ptr<Ui::VerticalLayout>(content),
			style::margins(side, 0, side, Px(8)));
		const auto rebuild = [=] {
			list->clear();
			auto peers = std::vector<not_null<PeerData*>>();
			for (const auto &[peerId, rules] : Current()) {
				const auto peer = controller->session().data().peerLoaded(
					PeerId(PeerIdHelper(peerId)));
				if (peer) {
					peers.push_back(peer);
				}
			}
			ranges::sort(peers, [](const auto &a, const auto &b) {
				return a->name().compare(
					b->name(),
					Qt::CaseInsensitive) < 0;
			});
			for (auto i = 0; i != int(peers.size()); ++i) {
				const auto peer = peers[i];
				list->add(
					object_ptr<PeerRow>(
						list,
						peer,
						!i,
						i + 1 == int(peers.size())),
					style::margins(0, i ? Md3::RowGap() : 0, 0, 0)
				)->setClickedCallback([=] { ShowBox(controller, peer); });
			}
			if (peers.empty()) {
				list->add(
					object_ptr<Ui::FlatLabel>(
						list,
						tr::lng_exd_rules_empty(),
						st::exdWideSubtitle),
					style::margins(Px(8), 0, Px(8), Px(8)));
			}
			list->resizeToWidth(list->width());
		};
		Config::Instance().stringChanges(
			kKey
		) | rpl::on_next([=](const QString &) {
			crl::on_main(list, rebuild);
		}, list->lifetime());
		box->addButton(tr::lng_close(), [=] { box->closeBox(); });
	}));
}

} // namespace Exd::ChatRules
