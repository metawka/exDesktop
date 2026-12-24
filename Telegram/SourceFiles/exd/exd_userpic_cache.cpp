#include "exd/exd_userpic_cache.h"

#include <list>

namespace Exd {
namespace {

constexpr auto kMaxCount = 512;
constexpr auto kMaxBytes = int64(48 * 1024 * 1024);
constexpr auto kCheckEach = 32;

struct Cache {
	std::list<std::shared_ptr<QImage>> list;
	std::unordered_map<
		const QImage*,
		std::list<std::shared_ptr<QImage>>::iterator> map;
	int added = 0;
};

[[nodiscard]] Cache &Instance() {
	static const auto result = new Cache();
	return *result;
}

void RemoveOldest(Cache &cache) {
	cache.map.erase(cache.list.back().get());
	cache.list.pop_back();
}

} // namespace

void KeepUserpic(const std::shared_ptr<QImage> &image) {
	if (!image) {
		return;
	}
	auto &cache = Instance();
	if (const auto i = cache.map.find(image.get()); i != end(cache.map)) {
		cache.list.splice(begin(cache.list), cache.list, i->second);
		return;
	}
	cache.list.push_front(image);
	cache.map.emplace(image.get(), begin(cache.list));
	while (int(cache.list.size()) > kMaxCount) {
		RemoveOldest(cache);
	}
	if (++cache.added % kCheckEach) {
		return;
	}
	auto bytes = int64();
	for (const auto &item : cache.list) {
		bytes += item->sizeInBytes();
	}
	while (bytes > kMaxBytes && cache.list.size() > 1) {
		bytes -= cache.list.back()->sizeInBytes();
		RemoveOldest(cache);
	}
}

void ClearKeptUserpics() {
	auto &cache = Instance();
	cache.map.clear();
	cache.list.clear();
}

} // namespace Exd
