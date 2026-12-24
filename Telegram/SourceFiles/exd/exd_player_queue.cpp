#include "exd/exd_player_queue.h"

#include "base/random.h"
#include "base/timer.h"
#include "core/application.h"
#include "core/core_settings.h"
#include "data/data_document.h"
#include "data/data_media_types.h"
#include "data/data_session.h"
#include "exd/exd_plugins.h"
#include "history/history_item.h"
#include "main/main_session.h"
#include "media/media_common.h"
#include "media/player/media_player_instance.h"

namespace Exd::PlayerQueue {
namespace {

using Type = AudioMsgId::Type;

struct State {
	std::vector<Track> list;
	std::vector<Track> original;
	base::flat_set<FullMsgId> known;
	QString source;
	Main::Session *session = nullptr;
	bool active = false;
	bool extend = false;
	int sleep = 0;
	std::unique_ptr<base::Timer> sleepTimer;
	rpl::event_stream<> changes;
	rpl::lifetime sessionLifetime;
	rpl::lifetime lifetime;
};

[[nodiscard]] AudioMsgId Current() {
	return Media::Player::instance()->current(Type::Song);
}

[[nodiscard]] Track CurrentTrack() {
	const auto current = Current();
	return { current.audio(), current.contextId() };
}

[[nodiscard]] bool Shuffled() {
	return Core::App().settings().playerOrderMode()
		== Media::OrderMode::Shuffle;
}

[[nodiscard]] std::vector<Track> Snapshot() {
	const auto current = CurrentTrack();
	if (!current.document) {
		return {};
	}
	const auto owner = &current.document->owner();
	auto result = std::vector<Track>();
	for (const auto &id
		: Media::Player::instance()->loadedPlaylist(Type::Song)) {
		if (id == current.id) {
			result.push_back(current);
		} else if (const auto track = FromItem(owner->message(id))) {
			result.push_back(*track);
		}
	}
	if (Core::App().settings().playerOrderMode()
		== Media::OrderMode::Reverse) {
		ranges::reverse(result);
	}
	return result;
}

void Shuffle(std::vector<Track> &list, int from) {
	for (auto i = int(list.size()) - 1; i > from; --i) {
		const auto j = from + base::RandomIndex(i - from + 1);
		std::swap(list[i], list[j]);
	}
}

[[nodiscard]] State &Get();

void Clear() {
	auto &state = Get();
	state.list.clear();
	state.original.clear();
	state.known.clear();
	state.source = QString();
	state.active = false;
	state.extend = false;
}

void SetSession(Main::Session *session) {
	auto &state = Get();
	if (state.session == session) {
		return;
	}
	state.session = session;
	state.sessionLifetime.destroy();
	if (session) {
		session->lifetime().add([=] {
			if (Get().session == session) {
				Clear();
				Get().session = nullptr;
				Get().changes.fire({});
			}
		});
		session->data().itemRemoved(
		) | rpl::on_next([=](not_null<const HistoryItem*> item) {
			auto &now = Get();
			const auto id = item->fullId();
			if (!now.active || Current().contextId() == id) {
				return;
			}
			const auto drop = [&](std::vector<Track> &list) {
				const auto was = list.size();
				list.erase(
					ranges::remove(list, id, &Track::id),
					end(list));
				return list.size() != was;
			};
			drop(now.original);
			if (drop(now.list)) {
				now.changes.fire({});
			}
		}, state.sessionLifetime);
	}
}

void Remember(const std::vector<Track> &list) {
	auto &known = Get().known;
	for (const auto &track : list) {
		known.emplace(track.id);
	}
}

void Activate() {
	auto &state = Get();
	if (state.active) {
		return;
	}
	auto list = Snapshot();
	if (list.empty()) {
		return;
	}
	SetSession(&list.front().document->session());
	state.known.clear();
	state.list = std::move(list);
	state.original = state.list;
	state.active = true;
	state.extend = true;
	Remember(state.list);
}

void ShuffleRest() {
	auto &state = Get();
	const auto index = CurrentIndex(state.list);
	if (index > 0) {
		std::swap(state.list[0], state.list[index]);
	}
	Shuffle(state.list, (index >= 0) ? 1 : 0);
}

void Extend() {
	auto &state = Get();
	if (!state.active || !state.extend) {
		return;
	}
	for (const auto &track : Snapshot()) {
		if (state.known.emplace(track.id).second) {
			state.list.push_back(track);
			state.original.push_back(track);
		}
	}
}

void Subscribe(State &state) {
	const auto instance = Media::Player::instance();
	instance->trackChanged(
	) | rpl::filter(
		rpl::mappers::_1 == Type::Song
	) | rpl::on_next([] {
		auto &state = Get();
		const auto current = CurrentTrack();
		if (state.active
			&& (!current.document || !ranges::contains(state.list, current))) {
			Clear();
		}
		if (state.sleep < 0 && current.document) {
			SetSleep(0);
			crl::on_main([] {
				Media::Player::instance()->pause(Type::Song);
			});
		}
		state.changes.fire({});
	}, state.lifetime);
	instance->playlistChanges(
		Type::Song
	) | rpl::on_next([] {
		Extend();
		Get().changes.fire({});
	}, state.lifetime);
}

[[nodiscard]] State &Get() {
	static const auto result = [] {
		const auto state = new State();
		return state;
	}();
	static auto subscribed = false;
	if (!subscribed) {
		subscribed = true;
		Subscribe(*result);
	}
	return *result;
}

} // namespace

std::optional<Track> FromItem(HistoryItem *item) {
	const auto media = item ? item->media() : nullptr;
	const auto document = media ? media->document() : nullptr;
	if (!document || !document->isAudioFile() || media->ttlSeconds()) {
		return std::nullopt;
	}
	return Track{ document, item->fullId() };
}

bool Active() {
	return Get().active;
}

std::vector<Track> List() {
	const auto &state = Get();
	return state.active ? state.list : Snapshot();
}

int CurrentIndex(const std::vector<Track> &list) {
	const auto i = ranges::find(list, CurrentTrack());
	return (i != end(list)) ? int(i - begin(list)) : -1;
}

QString Source() {
	return Get().source;
}

rpl::producer<> Changes() {
	return Get().changes.events();
}

void Prepare() {
	auto &state = Get();
	if (!state.active && Shuffled()) {
		Activate();
		if (state.active) {
			ShuffleRest();
			state.changes.fire({});
		}
	}
}

void Play(std::vector<Track> list, int index, const QString &source) {
	if (index < 0 || index >= int(list.size())) {
		return;
	}
	const auto track = list[index];
	auto &state = Get();
	SetSession(&track.document->session());
	state.known.clear();
	state.list = std::move(list);
	state.original = state.list;
	state.source = source;
	state.active = true;
	state.extend = false;
	Remember(state.list);
	if (Shuffled()) {
		std::swap(state.list[0], state.list[index]);
		Shuffle(state.list, 1);
	}
	Media::Player::instance()->play(AudioMsgId(track.document, track.id));
	state.changes.fire({});
}

void PlayAt(int index) {
	const auto list = List();
	if (index >= 0 && index < int(list.size())) {
		const auto &track = list[index];
		Media::Player::instance()->play(
			AudioMsgId(track.document, track.id));
	}
}

void Add(const Track &track, bool next) {
	Activate();
	auto &state = Get();
	if (!state.active) {
		Play({ track }, 0, QString());
		return;
	}
	if (track == CurrentTrack()) {
		return;
	}
	const auto drop = [&](std::vector<Track> &list) {
		list.erase(ranges::remove(list, track), end(list));
	};
	drop(state.list);
	drop(state.original);
	const auto index = CurrentIndex(state.list);
	state.list.insert(
		next ? (begin(state.list) + index + 1) : end(state.list),
		track);
	const auto original = CurrentIndex(state.original);
	state.original.insert(
		next ? (begin(state.original) + original + 1) : end(state.original),
		track);
	state.known.emplace(track.id);
	state.changes.fire({});
}

void Remove(int index) {
	Activate();
	auto &state = Get();
	if (index < 0 || index >= int(state.list.size())) {
		return;
	}
	const auto track = state.list[index];
	if (track == CurrentTrack()) {
		return;
	}
	state.list.erase(begin(state.list) + index);
	state.original.erase(
		ranges::remove(state.original, track),
		end(state.original));
	state.changes.fire({});
}

void Move(int from, int to) {
	Activate();
	auto &state = Get();
	const auto size = int(state.list.size());
	if (from == to || from < 0 || to < 0 || from >= size || to >= size) {
		return;
	}
	base::reorder(state.list, from, to);
	if (!Shuffled()) {
		state.original = state.list;
	}
	state.changes.fire({});
}

void ClearNext() {
	Activate();
	auto &state = Get();
	const auto index = CurrentIndex(state.list);
	if (index < 0) {
		return;
	}
	state.list.erase(begin(state.list) + index + 1, end(state.list));
	state.original = state.list;
	state.extend = false;
	state.changes.fire({});
}

void ToggleShuffle() {
	auto &settings = Core::App().settings();
	auto &state = Get();
	if (Shuffled()) {
		settings.setPlayerOrderMode(Media::OrderMode::Default);
		if (state.active) {
			state.list = state.original;
		}
	} else {
		Activate();
		settings.setPlayerOrderMode(Media::OrderMode::Shuffle);
		if (state.active) {
			ShuffleRest();
		}
	}
	Exd::Plugins::NotifySite(u"player_modes"_q);
	Core::App().saveSettingsDelayed();
	state.changes.fire({});
}

int SleepMinutes() {
	return Get().sleep;
}

void SetSleep(int minutes) {
	auto &state = Get();
	state.sleep = minutes;
	if (!state.sleepTimer) {
		state.sleepTimer = std::make_unique<base::Timer>([] {
			Get().sleep = 0;
			Media::Player::instance()->pause(Type::Song);
			Get().changes.fire({});
		});
	}
	if (minutes > 0) {
		state.sleepTimer->callOnce(minutes * 60 * crl::time(1000));
	} else {
		state.sleepTimer->cancel();
	}
	state.changes.fire({});
}

std::optional<AudioMsgId> Neighbor(
		const AudioMsgId &current,
		int delta,
		bool repeatAll) {
	const auto &state = Get();
	if (!state.active) {
		return std::nullopt;
	}
	const auto i = ranges::find(
		state.list,
		Track{ current.audio(), current.contextId() });
	if (i == end(state.list)) {
		return std::nullopt;
	}
	const auto size = int(state.list.size());
	auto index = int(i - begin(state.list)) + delta;
	if (repeatAll) {
		index = (index + size) % size;
	}
	if (index < 0 || index >= size) {
		return AudioMsgId();
	}
	const auto &track = state.list[index];
	return AudioMsgId(track.document, track.id);
}

} // namespace Exd::PlayerQueue
