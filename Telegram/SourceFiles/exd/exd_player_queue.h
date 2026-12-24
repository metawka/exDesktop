#pragma once

#include "data/data_audio_msg_id.h"

class DocumentData;
class HistoryItem;

namespace Main {
class Session;
} // namespace Main

namespace Exd::PlayerQueue {

struct Track {
	DocumentData *document = nullptr;
	FullMsgId id;

	friend inline bool operator==(const Track &, const Track &) = default;
};

[[nodiscard]] std::optional<Track> FromItem(HistoryItem *item);

// State
[[nodiscard]] bool Active();
[[nodiscard]] std::vector<Track> List();
[[nodiscard]] int CurrentIndex(const std::vector<Track> &list);
[[nodiscard]] QString Source();
[[nodiscard]] rpl::producer<> Changes();

// Actions
void Prepare();
void Play(std::vector<Track> list, int index, const QString &source);
void PlayAt(int index);
void Add(const Track &track, bool next);
void Remove(int index);
void Move(int from, int to);
void ClearNext();
void ToggleShuffle();

// Timer
[[nodiscard]] int SleepMinutes();
void SetSleep(int minutes);

// Instance
[[nodiscard]] std::optional<AudioMsgId> Neighbor(
	const AudioMsgId &current,
	int delta,
	bool repeatAll);

} // namespace Exd::PlayerQueue
