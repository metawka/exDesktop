#pragma once

#include "base/debug_log.h"
#include <crl/crl_time.h>

namespace Exd {

// Never log text, peer IDs, or draft contents.
class ComposeTiming final {
public:
	void finishStage(const char *name) {
		const auto now = crl::now();
		const auto elapsed = now - _last;
		_last = now;
		if (elapsed > _longest) {
			_longest = elapsed;
			_stage = name;
		}
	}

	~ComposeTiming() {
		finishStage("draft");
		const auto total = _last - _start;
		if (total < 100) {
			return;
		}
		static auto nextLog = crl::time(0);
		if (_last >= nextLog) {
			nextLog = _last + 5000;
			LOG(("Slow compose change: %1 ms, longest stage %2 (%3 ms)")
				.arg(total).arg(QString::fromLatin1(_stage)).arg(_longest));
		}
	}

private:
	const crl::time _start = crl::now();
	crl::time _last = _start;
	crl::time _longest = 0;
	const char *_stage = "";
};

} // namespace Exd
