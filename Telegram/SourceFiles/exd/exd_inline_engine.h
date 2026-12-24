#pragma once

#include <QtCore/QDateTime>
#include <QtCore/QString>
#include <QtCore/QTimeZone>

#include <functional>
#include <optional>
#include <vector>

namespace Exd::InlineEngine {

struct Rates {
	std::function<bool(const QString &code)> supports;
	std::function<std::optional<double>(
		const QString &from,
		const QString &to)> rate;
};

struct Options {
	QChar decimalSeparator = '.';
	bool arithmetic = true;
	bool units = false;
	bool degrees = false;
	bool grouping = false;
	bool imperial = false;
	bool cyrillicLabels = false;
	std::optional<Rates> rates;
	QString localCurrency;
	std::optional<QTimeZone> localZone;
	QDateTime now;
};

[[nodiscard]] std::optional<QString> ValueAt(
	const QString &text,
	int caret,
	const Options &options);

namespace details {

enum class Kind {
	Length,
	Mass,
	Volume,
	Area,
	Speed,
	Temperature,
	Duration,
};

struct Unit {
	const char16_t *code = nullptr;
	const char16_t *label = nullptr;
	const char16_t *cyrillic = nullptr;
	Kind kind = Kind::Length;
	double scale = 1.;
	double offset = 0.;
};

struct UnitRow {
	Unit unit;
	const char16_t *counterpart = nullptr;
	std::vector<const char16_t*> words;
};

struct SymbolRow {
	QChar symbol;
	const char16_t *code = nullptr;
	bool label = false;
};

struct WordsRow {
	const char16_t *code = nullptr;
	std::vector<const char16_t*> words;
};

[[nodiscard]] const std::vector<UnitRow> &UnitRows();
[[nodiscard]] const std::vector<SymbolRow> &SymbolRows();
[[nodiscard]] const std::vector<WordsRow> &CurrencyRows();
[[nodiscard]] const std::vector<WordsRow> &ZoneRows();

} // namespace details
} // namespace Exd::InlineEngine
