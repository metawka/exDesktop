#include "exd/exd_utils.h"

#include "exd/exd_config.h"
#include "ui/text/text_entity.h"

#include <QtCore/QLocale>
#include <QtCore/QTime>

#include <algorithm>
#include <cmath>
#include <QtCore/QRegularExpression>

namespace Exd {
namespace {


[[nodiscard]] QString FormatWithSeconds(QString format) {
	if (format.contains(u"ss"_q)) {
		return format;
	}
	const auto minutes = format.indexOf(u"mm"_q);
	if (minutes < 0) {
		return format;
	}
	format.insert(minutes + 2, u":ss"_q);
	return format;
}

} // namespace

QString FormatTime(const QTime &time) {
	const auto locale = QLocale();
	if (!Bool(u"time_with_seconds"_q)) {
		return locale.toString(time, QLocale::ShortFormat);
	}
	return locale.toString(
		time,
		FormatWithSeconds(locale.timeFormat(QLocale::ShortFormat)));
}

const QRegularExpression &ZalgoPattern() {
	static const auto result = QRegularExpression(
		u"\\p{Mn}{3,}|[\\x{202A}-\\x{202E}\\x{2066}-\\x{2069}"
		"\\x{200E}\\x{200F}\\x{061C}]"_q,
		QRegularExpression::UseUnicodePropertiesOption);
	return result;
}

bool HasZalgo(const QString &text) {
	return Bool(u"filter_zalgo"_q) && ZalgoPattern().match(text).hasMatch();
}

QString FilterZalgo(QString text) {
	if (HasZalgo(text)) {
		text.remove(ZalgoPattern());
	}
	return text;
}

void DetectPeerIds(TextWithEntities &text) {
	if (text.text.size() < 6) {
		return;
	}
	static const auto pattern = QRegularExpression(
		u"(?<![\\w@/#.,:+\\-])-?\\d{6,16}(?![\\w.,:/])"_q,
		QRegularExpression::UseUnicodePropertiesOption);
	auto added = EntitiesInText();
	auto matches = pattern.globalMatch(text.text);
	while (matches.hasNext()) {
		const auto match = matches.next();
		const auto from = int(match.capturedStart());
		const auto till = int(match.capturedEnd());
		const auto overlaps = std::any_of(
			text.entities.begin(),
			text.entities.end(),
			[&](const EntityInText &entity) {
			return (entity.offset() < till)
				&& (entity.offset() + entity.length() > from);
		});
		if (!overlaps) {
			added.push_back(EntityInText(
				EntityType::Phone,
				from,
				till - from));
		}
	}
	if (added.isEmpty()) {
		return;
	}
	text.entities.append(added);
	std::stable_sort(
		text.entities.begin(),
		text.entities.end(),
		[](const EntityInText &a, const EntityInText &b) {
			return a.offset() < b.offset();
		});
}

QString NormalizePeerId(QString id) {
	id = id.trimmed();
	if (id.startsWith(u"-100"_q) && id.size() > 8) {
		return id.mid(4);
	} else if (id.startsWith('-')) {
		return id.mid(1);
	}
	return id;
}

void FilterZalgo(TextWithEntities &text) {
	if (!HasZalgo(text.text)) {
		return;
	}
	const auto size = int(text.text.size());
	auto marks = std::vector<bool>(size, false);
	auto matches = ZalgoPattern().globalMatch(text.text);
	while (matches.hasNext()) {
		const auto match = matches.next();
		for (auto i = match.capturedStart(); i != match.capturedEnd(); ++i) {
			marks[i] = true;
		}
	}
	auto shift = std::vector<int>(size + 1, 0);
	auto result = QString();
	result.reserve(size);
	for (auto i = 0; i != size; ++i) {
		shift[i] = int(result.size());
		if (!marks[i]) {
			result.append(text.text[i]);
		}
	}
	shift[size] = int(result.size());
	auto entities = EntitiesInText();
	entities.reserve(text.entities.size());
	for (const auto &entity : text.entities) {
		const auto from = std::clamp(entity.offset(), 0, size);
		const auto till = std::clamp(entity.offset() + entity.length(), from, size);
		const auto length = shift[till] - shift[from];
		if (length > 0) {
			entities.push_back(EntityInText(
				entity.type(),
				shift[from],
				length,
				entity.data()));
		}
	}
	text.text = std::move(result);
	text.entities = std::move(entities);
}

} // namespace Exd
