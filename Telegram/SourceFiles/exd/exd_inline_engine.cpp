#include "exd/exd_inline_engine.h"

#include <QtCore/QHash>
#include <QtCore/QRegularExpression>
#include <QtCore/QSet>
#include <QtCore/QStringList>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace Exd::InlineEngine {
namespace {

using namespace details;
using namespace Qt::StringLiterals;

constexpr auto kPi = std::numbers::pi;

[[nodiscard]] QString Str(const char16_t *text) {
	return QString::fromUtf16(text);
}

// Characters
[[nodiscard]] bool IsBlank(QChar c) {
	return (c == ' ') || (c == '\t') || (c == QChar(0xA0));
}

[[nodiscard]] bool IsMinus(QChar c) {
	return (c == '-') || (c == QChar(0x2212));
}

[[nodiscard]] QString Operators() {
	return QString::fromUtf16(u"+-\u2212*\u00D7/\u00F7^");
}

[[nodiscard]] int DigitOf(QChar c, int radix) {
	const auto code = c.toLower().unicode();
	const auto value = (code >= '0' && code <= '9')
		? (code - '0')
		: (code >= 'a' && code <= 'z')
		? (code - 'a' + 10)
		: -1;
	return (value < radix) ? value : -1;
}

[[nodiscard]] bool IsDigit(QChar c) {
	return (c >= '0') && (c <= '9');
}

// Units
struct UnitTable {
	QHash<QString, const Unit*> units;
	QHash<QString, const Unit*> words;
	QHash<QString, const Unit*> compounds;
	QHash<QString, const Unit*> counterparts;
};

[[nodiscard]] const UnitTable &Units() {
	static const auto result = [] {
		auto table = UnitTable();
		for (const auto &row : UnitRows()) {
			table.units.insert(Str(row.unit.code), &row.unit);
			for (const auto word : row.words) {
				table.words.insert(Str(word), &row.unit);
			}
		}
		for (const auto &row : UnitRows()) {
			if (row.counterpart) {
				table.counterparts.insert(
					Str(row.unit.code),
					table.units.value(Str(row.counterpart)));
			}
		}
		const auto compound = [&](const char16_t *text, const char16_t *code) {
			table.compounds.insert(Str(text), table.units.value(Str(code)));
		};
		compound(u"km/h", u"kmh");
		compound(u"км/ч", u"kmh");
		compound(u"км/год", u"kmh");
		compound(u"m/s", u"ms");
		compound(u"м/с", u"ms");
		compound(u"fl oz", u"floz");
		return table;
	}();
	return result;
}

[[nodiscard]] const Unit *UnitByCode(const QString &code) {
	return Units().units.value(code);
}

[[nodiscard]] const Unit *UnitWord(const QString &word) {
	return Units().words.value(word.toLower());
}

[[nodiscard]] const Unit *UnitTemperature(QChar scale) {
	const auto c = scale.toLower().unicode();
	return (c == u'c' || c == u'с')
		? UnitByCode(u"C"_s)
		: (c == u'f' || c == u'ф')
		? UnitByCode(u"F"_s)
		: (c == u'k' || c == u'к')
		? UnitByCode(u"K"_s)
		: nullptr;
}

[[nodiscard]] const Unit *UnitSymbol(QChar c) {
	return (c == QChar(0x2103))
		? UnitByCode(u"C"_s)
		: (c == QChar(0x2109))
		? UnitByCode(u"F"_s)
		: nullptr;
}

[[nodiscard]] double ToBase(const Unit *unit, double value) {
	return value * unit->scale + unit->offset;
}

[[nodiscard]] double FromBase(const Unit *unit, double value) {
	return (value - unit->offset) / unit->scale;
}

[[nodiscard]] QString UnitLabel(const Unit *unit, bool cyrillic) {
	return Str(cyrillic ? unit->cyrillic : unit->label);
}

struct Ladder {
	bool imperial = false;
	QStringList codes;
};

[[nodiscard]] const Ladder *LadderFor(const QString &code) {
	static const auto list = std::vector<Ladder>{
		{ false, { u"mm"_s, u"cm"_s, u"m"_s, u"km"_s } },
		{ false, { u"mg"_s, u"g"_s, u"kg"_s, u"t"_s } },
		{ false, { u"ml"_s, u"l"_s } },
		{ false, { u"m2"_s, u"ha"_s, u"km2"_s } },
		{ true, { u"in"_s, u"ft"_s, u"mi"_s } },
		{ true, { u"oz"_s, u"lb"_s } },
		{ true, { u"floz"_s, u"gal"_s } },
		{ true, { u"ft2"_s, u"acre"_s, u"mi2"_s } },
	};
	const auto wanted = (code == u"yd"_s) ? u"ft"_s : code;
	for (const auto &ladder : list) {
		if (ladder.codes.contains(wanted)) {
			return &ladder;
		}
	}
	return nullptr;
}

[[nodiscard]] const Unit *Rescale(
		const Ladder &ladder,
		const Unit *unit,
		double base) {
	const auto code = Str(unit->code);
	for (auto i = ladder.codes.size(); i > 0; --i) {
		const auto &next = ladder.codes[i - 1];
		const auto value = FromBase(UnitByCode(next), base);
		if (next != code && value >= 0.1 && value < 1000) {
			return UnitByCode(next);
		}
	}
	const auto index = ladder.codes.indexOf(code);
	if (index <= 0) {
		return nullptr;
	}
	const auto lower = UnitByCode(ladder.codes[index - 1]);
	const auto value = FromBase(lower, base);
	return (value >= 1 && value < 100000) ? lower : nullptr;
}

[[nodiscard]] const Unit *ImplicitTarget(
		const Unit *unit,
		double value,
		bool imperial) {
	const auto code = Str(unit->code);
	const auto ladder = LadderFor(code);
	if (ladder && ladder->imperial == imperial) {
		const auto base = std::abs(ToBase(unit, value));
		if (const auto rescaled = Rescale(*ladder, unit, base)) {
			return rescaled;
		}
	}
	return Units().counterparts.value(code);
}

// Currencies
struct CurrencyTable {
	QHash<QChar, QString> symbols;
	QHash<QString, QString> labels;
	QHash<QString, QString> words;
};

[[nodiscard]] const CurrencyTable &Currencies() {
	static const auto result = [] {
		auto table = CurrencyTable();
		for (const auto &row : SymbolRows()) {
			table.symbols.insert(row.symbol, Str(row.code));
			if (row.label) {
				table.labels.insert(Str(row.code), QString(row.symbol));
			}
		}
		for (const auto &row : CurrencyRows()) {
			const auto code = Str(row.code);
			table.words.insert(code.toLower(), code);
			for (const auto word : row.words) {
				table.words.insert(Str(word), code);
			}
		}
		return table;
	}();
	return result;
}

[[nodiscard]] QString CurrencyWord(const QString &raw) {
	static const auto upperOnly = QSet<QString>{
		u"TRY"_s,
		u"NOT"_s,
		u"SOL"_s,
		u"TON"_s,
	};
	const auto upper = raw.toUpper();
	if (upperOnly.contains(upper) && raw != upper) {
		return QString();
	}
	const auto lower = raw.toLower();
	const auto &words = Currencies().words;
	const auto code = words.value(lower);
	return code.isEmpty()
		? words.value(QString(lower).replace(QChar(u'ё'), QChar(u'е')))
		: code;
}

[[nodiscard]] QString CurrencyLabel(const QString &code) {
	return Currencies().labels.value(code, code);
}

[[nodiscard]] int CurrencyDigits(const QString &code) {
	return (code == u"BTC"_s || code == u"ETH"_s || code == u"SOL"_s)
		? -1
		: (code == u"XTR"_s)
		? 0
		: 2;
}

// Numbers
struct Decimal {
	QByteArray digits;
	int point = 0;
	bool negative = false;

	[[nodiscard]] bool zero() const {
		return digits.isEmpty();
	}
};

[[nodiscard]] Decimal ToDecimal(double value) {
	auto result = Decimal();
	if (value == 0.) {
		return result;
	}
	result.negative = (value < 0);
	const auto text = QByteArray::number(
		std::abs(value),
		'e',
		QLocale::FloatingPointShortest);
	const auto e = text.indexOf('e');
	result.digits = text.left(e);
	result.digits.replace(".", "");
	result.point = text.mid(e + 1).toInt() + 1;
	return result;
}

void Strip(Decimal &value) {
	while (value.digits.endsWith('0')) {
		value.digits.chop(1);
	}
	while (value.digits.startsWith('0')) {
		value.digits.remove(0, 1);
		--value.point;
	}
}

void Keep(Decimal &value, int count) {
	if (count < 0) {
		value.digits.clear();
		return;
	} else if (value.digits.size() <= count) {
		return;
	}
	const auto up = (value.digits[count] >= '5');
	value.digits.truncate(count);
	if (up) {
		auto i = count - 1;
		while (i >= 0 && value.digits[i] == '9') {
			value.digits[i] = '0';
			--i;
		}
		if (i >= 0) {
			value.digits[i] = char(value.digits[i] + 1);
		} else {
			value.digits.prepend('1');
			++value.point;
		}
	}
}

[[nodiscard]] Decimal Significant(Decimal value, int count) {
	Keep(value, count);
	Strip(value);
	return value;
}

[[nodiscard]] Decimal Fraction(Decimal value, int count) {
	Keep(value, value.point + count);
	Strip(value);
	return value;
}

[[nodiscard]] QString Group(const QString &plain) {
	const auto start = plain.startsWith('-') ? 1 : 0;
	const auto dot = plain.indexOf('.');
	const auto end = (dot < 0) ? plain.size() : dot;
	if (end - start <= 3) {
		return plain;
	}
	auto result = plain.left(start);
	for (auto i = qsizetype(start); i < end; ++i) {
		if (i > start && (end - i) % 3 == 0) {
			result.append(QChar(0xA0));
		}
		result.append(plain[i]);
	}
	return result + plain.mid(end);
}

[[nodiscard]] std::optional<QString> Finish(
		const Decimal &value,
		QChar separator,
		bool grouping) {
	auto text = QString();
	if (value.zero()) {
		text = u"0"_s;
	} else {
		const auto digits = QString::fromLatin1(value.digits);
		if (value.point <= 0) {
			text = u"0."_s + QString(-value.point, '0') + digits;
		} else if (digits.size() <= value.point) {
			text = digits + QString(value.point - digits.size(), '0');
		} else {
			text = digits.left(value.point) + '.' + digits.mid(value.point);
		}
		if (value.negative) {
			text.prepend('-');
		}
	}
	if (text.size() > 24) {
		return std::nullopt;
	}
	if (grouping) {
		text = Group(text);
	}
	return (separator == '.') ? text : text.replace('.', separator);
}

[[nodiscard]] bool OutOfRange(double value) {
	const auto absolute = std::abs(value);
	return !std::isfinite(value)
		|| (absolute >= 1e12)
		|| (absolute != 0. && absolute < 1e-9);
}

[[nodiscard]] std::optional<QString> Format(
		double value,
		QChar separator,
		bool grouping) {
	return OutOfRange(value)
		? std::nullopt
		: Finish(Significant(ToDecimal(value), 12), separator, grouping);
}

[[nodiscard]] std::optional<QString> FormatMeasure(
		double value,
		QChar separator,
		bool grouping) {
	if (OutOfRange(value)) {
		return std::nullopt;
	}
	const auto decimal = ToDecimal(value);
	return Finish(
		(std::abs(value) >= 1)
			? Fraction(decimal, 2)
			: Significant(decimal, 3),
		separator,
		grouping);
}

[[nodiscard]] std::optional<QString> FormatMoney(
		double value,
		int fraction,
		QChar separator,
		bool grouping) {
	if (OutOfRange(value)) {
		return std::nullopt;
	}
	const auto decimal = ToDecimal(value);
	if (fraction >= 0) {
		const auto scaled = Fraction(decimal, fraction);
		if (!scaled.zero()) {
			return Finish(scaled, separator, grouping);
		}
	}
	return Finish(Significant(decimal, 6), separator, grouping);
}

[[nodiscard]] std::optional<QString> FormatBase(double value, int radix) {
	if (!std::isfinite(value)
		|| value != std::floor(value)
		|| std::abs(value) > 9007199254740992.) {
		return std::nullopt;
	}
	const auto number = qlonglong(value);
	return QString(number < 0 ? u"-"_s : QString())
		+ ((radix == 2) ? u"0b"_s : (radix == 8) ? u"0o"_s : u"0x"_s)
		+ QString::number(std::abs(number), radix).toUpper();
}

[[nodiscard]] std::optional<QString> FormatDuration(
		double value,
		const Unit *unit,
		const Options &options) {
	const auto seconds = value * unit->scale;
	const auto absolute = std::abs(seconds);
	if (!std::isfinite(absolute) || absolute >= 1e12) {
		return std::nullopt;
	}
	auto parts = QStringList();
	auto only = QString();
	if (absolute < 60) {
		const auto text = Format(absolute, options.decimalSeparator, false);
		if (!text) {
			return std::nullopt;
		}
		only = u"s"_s;
		parts.push_back(*text
			+ ' '
			+ UnitLabel(UnitByCode(only), options.cyrillicLabels));
	} else {
		auto left = qlonglong(std::floor(absolute + 0.5));
		for (const auto &code : { u"d"_s, u"h"_s, u"min"_s, u"s"_s }) {
			const auto part = UnitByCode(code);
			const auto scale = qlonglong(part->scale);
			if (const auto count = left / scale; count > 0) {
				left -= count * scale;
				only = code;
				parts.push_back(QString::number(count)
					+ ' '
					+ UnitLabel(part, options.cyrillicLabels));
			}
		}
	}
	if (parts.isEmpty() || (parts.size() == 1 && Str(unit->code) == only)) {
		return std::nullopt;
	}
	return (seconds < 0 ? u"-"_s : QString()) + parts.join(' ');
}

// Parser
struct ParseError {
};

struct Measure {
	const Unit *unit = nullptr;
	QString code;

	[[nodiscard]] bool money() const {
		return !code.isEmpty();
	}
	explicit operator bool() const {
		return unit || money();
	}
	friend bool operator==(const Measure &a, const Measure &b) {
		return (a.unit == b.unit) && (a.code == b.code);
	}
};

struct Token {
	enum class Type {
		Number,
		Symbol,
		Open,
		Close,
		Identifier,
		Separator,
		End,
		Measure,
	};
	Type type = Type::End;
	double number = 0.;
	QString text;
	QString raw;
	bool glued = false;
	InlineEngine::Measure measure;
};

struct Operand {
	double value = 0.;
	bool percent = false;
	Measure measure;
};

struct Result {
	double value = 0.;
	bool hasOperation = false;
	QChar separator;
	std::optional<QString> display;
};

[[nodiscard]] double Factorial(double value) {
	if (value < 0 || value != std::floor(value) || value > 170) {
		return std::numeric_limits<double>::quiet_NaN();
	}
	auto result = 1.;
	for (auto i = 2; i <= int(value); ++i) {
		result *= i;
	}
	return result;
}

[[nodiscard]] int InfixPrecedence(const QString &symbol) {
	if (symbol.isEmpty()) {
		return -1;
	}
	switch (symbol[0].unicode()) {
	case '+':
	case '-':
	case 0x2212: return 10;
	case '*':
	case 0xD7:
	case '/':
	case 0xF7: return 20;
	case '^': return 40;
	}
	return -1;
}

[[nodiscard]] char InfixKind(const QString &symbol) {
	switch (symbol[0].unicode()) {
	case 0x2212: return '-';
	case 0xD7: return '*';
	case 0xF7: return '/';
	}
	return char(symbol[0].unicode());
}

[[nodiscard]] double ApplyInfix(char kind, double a, double b, bool percent) {
	switch (kind) {
	case '+': return percent ? (a + b * a) : (a + b);
	case '-': return percent ? (a - b * a) : (a - b);
	case '*': return a * b;
	case '/': return a / b;
	}
	return std::pow(a, b);
}

[[nodiscard]] const QHash<QString, double> &Multipliers() {
	static const auto result = [] {
		auto map = QHash<QString, double>();
		const auto add = [&](double value, std::vector<const char16_t*> names) {
			for (const auto name : names) {
				map.insert(Str(name), value);
			}
		};
		add(1e3, { u"к", u"k", u"тыс", u"тысяча", u"тысячи", u"тысяч", u"тис", u"тисяча", u"тисячі", u"тисяч", u"thousand", u"thousands" });
		add(1e6, { u"кк", u"kk", u"млн", u"миллион", u"миллиона", u"миллионов", u"мільйон", u"мільйона", u"мільйонів", u"million", u"millions" });
		add(1e9, { u"ккк", u"kkk", u"млрд", u"миллиард", u"миллиарда", u"миллиардов", u"мільярд", u"мільярда", u"мільярдів", u"billion", u"billions" });
		return map;
	}();
	return result;
}

[[nodiscard]] bool OneOf(
		const QString &text,
		std::initializer_list<const char16_t*> list) {
	return std::any_of(list.begin(), list.end(), [&](const char16_t *item) {
		return text == QStringView(item);
	});
}

class Parser final {
public:
	Parser(const QString &source, const Options &options)
	: _source(source)
	, _options(options) {
	}

	[[nodiscard]] Result parse() {
		tokenize();
		if (_tokens.size() > 2
			&& _tokens[0].type == Token::Type::Identifier
			&& _tokens[1].type == Token::Type::Open
			&& OneOf(_tokens[0].text, { u"bin", u"oct", u"hex" })) {
			return parseBase();
		}
		const auto operand = parseExpression(0);
		auto target = Measure();
		if (peek().type == Token::Type::Identifier
			&& OneOf(peek().text, { u"в", u"во", u"у", u"to", u"in" })) {
			next();
			target = readTarget(operand.measure);
		}
		expect(Token::Type::End);
		if (!operand.measure) {
			if (!_options.arithmetic) {
				throw ParseError();
			}
			return { operand.value, _hasOperation, separator(), {} };
		}
		const auto display = operand.measure.money()
			? moneyResult(operand.value, operand.measure.code, target.code)
			: unitResult(operand.value, operand.measure.unit, target.unit);
		return {
			operand.value,
			display.has_value(),
			separator(),
			display,
		};
	}

private:
	using Type = Token::Type;

	[[nodiscard]] QChar separator() const {
		return _separator.isNull() ? _options.decimalSeparator : _separator;
	}

	[[nodiscard]] QChar at(int index) const {
		if (index < 0 || index >= _source.size()) {
			throw ParseError();
		}
		return _source[index];
	}

	[[nodiscard]] Result parseBase() {
		const auto name = next().text;
		const auto radix = (name == u"bin"_s)
			? 2
			: (name == u"oct"_s)
			? 8
			: 16;
		expect(Type::Open);
		const auto operand = parseExpression(0);
		expect(Type::Close);
		expect(Type::End);
		if (operand.measure || !_options.arithmetic) {
			throw ParseError();
		}
		const auto display = FormatBase(operand.value, radix);
		if (!display) {
			throw ParseError();
		}
		return { operand.value, true, separator(), display };
	}

	[[nodiscard]] bool supports(const QString &code) const {
		return !code.isEmpty()
			&& _options.rates
			&& _options.rates->supports(code);
	}

	[[nodiscard]] Measure readTarget(const Measure &source) {
		const auto token = next();
		auto target = Measure();
		if (token.type == Type::Measure) {
			target = token.measure;
		} else if (token.type == Type::Identifier) {
			if (source.money()) {
				auto code = CurrencyWord(token.raw);
				if (code.isEmpty()) {
					const auto unit = UnitWord(token.raw);
					if (unit && Str(unit->code) == u"lb"_s) {
						code = u"GBP"_s;
					}
				}
				if (supports(code)) {
					target.code = code;
				}
			} else if (_options.units) {
				target.unit = UnitWord(token.raw);
			}
		}
		if (!target || !source || (target.money() != source.money())) {
			throw ParseError();
		}
		return target;
	}

	[[nodiscard]] Measure measureWord(const Token &token) const {
		if (_options.units) {
			if (const auto unit = UnitWord(token.raw)) {
				return { unit, {} };
			}
		}
		const auto code = CurrencyWord(token.raw);
		return supports(code) ? Measure{ nullptr, code } : Measure();
	}

	[[nodiscard]] double convert(
			double value,
			const Measure &from,
			const Measure &to) const {
		if (from == to) {
			return value;
		} else if (from.money() && to.money()) {
			const auto rate = _options.rates
				? _options.rates->rate(from.code, to.code)
				: std::nullopt;
			if (!rate) {
				throw ParseError();
			}
			return value * *rate;
		} else if (from.unit && to.unit && from.unit->kind == to.unit->kind) {
			return FromBase(to.unit, ToBase(from.unit, value));
		}
		throw ParseError();
	}

	[[nodiscard]] QString withLabel(
			const std::optional<QString> &number,
			const QString &label) const {
		if (!number) {
			throw ParseError();
		}
		return *number + QChar(0xA0) + label;
	}

	[[nodiscard]] std::optional<QString> unitResult(
			double value,
			const Unit *unit,
			const Unit *target) const {
		const auto mark = separator();
		const auto cyrillic = _options.cyrillicLabels;
		const auto full = [&](double value, const Unit *unit) {
			return withLabel(
				FormatMeasure(value, mark, _options.grouping),
				UnitLabel(unit, cyrillic));
		};
		const auto to = [&](const Unit *target) {
			return full(convert(value, { unit, {} }, { target, {} }), target);
		};
		if (target) {
			return (target == unit && !_hasOperation)
				? std::nullopt
				: std::make_optional(to(target));
		}
		if (OneOf(Str(unit->code), { u"d", u"h", u"min", u"s" })) {
			if (const auto text = FormatDuration(value, unit, _options)) {
				return text;
			}
		}
		if (_hasOperation) {
			return full(value, unit);
		}
		const auto implicit = ImplicitTarget(unit, value, _options.imperial);
		return implicit ? std::make_optional(to(implicit)) : std::nullopt;
	}

	[[nodiscard]] std::optional<QString> moneyResult(
			double value,
			const QString &code,
			const QString &target) const {
		const auto to = target.isEmpty() ? _options.localCurrency : target;
		if (to.isEmpty() || (to == code && !_hasOperation)) {
			return std::nullopt;
		}
		return withLabel(
			FormatMoney(
				convert(value, { nullptr, code }, { nullptr, to }),
				CurrencyDigits(to),
				separator(),
				_options.grouping),
			CurrencyLabel(to));
	}

	[[nodiscard]] Operand combine(
			char kind,
			const Operand &left,
			const Operand &right) const {
		if (!left.measure && !right.measure) {
			return {
				ApplyInfix(kind, left.value, right.value, right.percent),
			};
		} else if (kind == '^') {
			throw ParseError();
		} else if (kind == '+' || kind == '-') {
			if (right.percent && !right.measure) {
				return {
					ApplyInfix(kind, left.value, right.value, true),
					false,
					left.measure,
				};
			} else if (!left.measure || !right.measure) {
				throw ParseError();
			}
			return {
				ApplyInfix(
					kind,
					left.value,
					convert(right.value, right.measure, left.measure),
					false),
				false,
				left.measure,
			};
		} else if (kind == '*') {
			if (left.measure && right.measure) {
				throw ParseError();
			}
			return {
				left.value * right.value,
				false,
				left.measure ? left.measure : right.measure,
			};
		} else if (!left.measure) {
			throw ParseError();
		} else if (!right.measure) {
			return { left.value / right.value, false, left.measure };
		}
		return {
			left.value / convert(right.value, right.measure, left.measure),
		};
	}

	[[nodiscard]] const Token &peek() const {
		if (_position >= int(_tokens.size())) {
			throw ParseError();
		}
		return _tokens[_position];
	}

	Token next() {
		auto result = peek();
		++_position;
		return result;
	}

	void expect(Type type) {
		if (next().type != type) {
			throw ParseError();
		}
	}

	void push(Type type, const QString &text = QString()) {
		_tokens.push_back({ .type = type, .text = text, .raw = text });
	}

	void pushNumber(double value) {
		_tokens.push_back({ .type = Type::Number, .number = value });
	}

	void pushMeasure(const Measure &measure) {
		_tokens.push_back({ .type = Type::Measure, .measure = measure });
	}

	void tokenize() {
		auto i = 0;
		const auto length = int(_source.size());
		while (i < length) {
			const auto c = _source[i];
			if (IsBlank(c)) {
				++i;
			} else if (const auto measure = measureSymbol(i)) {
				pushMeasure(measure);
				i += (c == QChar(0xB0)) ? 2 : 1;
			} else if (c == ','
				&& (i + 1 >= length || IsBlank(_source[i + 1]))) {
				push(Type::Separator);
				++i;
			} else if (c == '0' && radixPrefix(i)) {
				i = readPrefixedNumber(i);
			} else if (IsDigit(c)
				|| ((c == '.' || c == ',')
					&& i + 1 < length
					&& IsDigit(_source[i + 1]))) {
				i = readNumber(i);
			} else if (c == '(') {
				push(Type::Open);
				++i;
			} else if (c == ')') {
				push(Type::Close);
				++i;
			} else if (c == ';') {
				push(Type::Separator);
				++i;
			} else if (c.isLetter()) {
				i = readWord(i);
			} else if (Operators().contains(c)
				|| c == QChar(0x221A)
				|| c == '%'
				|| c == '!') {
				push(Type::Symbol, QString(c));
				++i;
			} else {
				throw ParseError();
			}
		}
		push(Type::End);
	}

	[[nodiscard]] int readWord(int from) {
		const auto length = int(_source.size());
		auto end = from;
		while (end < length
			&& (_source[end].isLetter()
				|| IsDigit(_source[end])
				|| _source[end] == QChar(0xB2))) {
			++end;
		}
		const auto raw = _source.mid(from, end - from);
		const auto name = raw.toLower();
		if (name == u"dec"_s) {
			if (const auto till = readDec(end)) {
				return *till;
			}
		}
		if (_options.units) {
			if (const auto till = readCompound(raw, end)) {
				return *till;
			}
		}
		_tokens.push_back({
			.type = Type::Identifier,
			.text = name,
			.raw = raw,
			.glued = (from > 0 && !IsBlank(_source[from - 1])),
		});
		return end;
	}

	[[nodiscard]] Measure measureSymbol(int index) const {
		const auto c = _source[index];
		if (c == QChar(0xB0)) {
			return (!_options.units || index + 1 >= _source.size())
				? Measure()
				: Measure{ UnitTemperature(_source[index + 1]), {} };
		} else if (const auto unit = UnitSymbol(c)) {
			return _options.units ? Measure{ unit, {} } : Measure();
		}
		const auto code = Currencies().symbols.value(c);
		return supports(code) ? Measure{ nullptr, code } : Measure();
	}

	[[nodiscard]] int radixPrefix(int index) const {
		if (index + 2 >= _source.size()) {
			return 0;
		}
		const auto c = _source[index + 1].toLower();
		const auto radix = (c == 'x')
			? 16
			: (c == 'o')
			? 8
			: (c == 'b')
			? 2
			: 0;
		return (radix && DigitOf(_source[index + 2], radix) >= 0) ? radix : 0;
	}

	[[nodiscard]] int readPrefixedNumber(int from) {
		const auto radix = radixPrefix(from);
		auto i = from + 2;
		while (i < _source.size() && DigitOf(_source[i], radix) >= 0) {
			++i;
		}
		pushNumber(parseDigits(_source.mid(from + 2, i - from - 2), radix));
		_hasOperation = true;
		return i;
	}

	[[nodiscard]] double parseDigits(const QString &digits, int radix) const {
		auto ok = false;
		const auto value = digits.toLongLong(&ok, radix);
		if (!ok) {
			throw ParseError();
		}
		return double(value);
	}

	[[nodiscard]] std::optional<int> readDec(int from) {
		auto open = from;
		while (open < _source.size() && IsBlank(_source[open])) {
			++open;
		}
		if (open >= _source.size() || _source[open] != '(') {
			return std::nullopt;
		}
		const auto close = int(_source.indexOf(')', open));
		if (close < 0) {
			throw ParseError();
		}
		static const auto marks = QRegularExpression(u"[;,]"_s);
		const auto parts = _source.mid(
			open + 1,
			close - open - 1).trimmed().split(marks);
		if (parts.size() > 2) {
			throw ParseError();
		}
		auto digits = parts[0].trimmed();
		auto radix = 10;
		if (parts.size() == 2) {
			auto ok = false;
			radix = parts[1].trimmed().toInt(&ok);
			if (!ok || radix < 2 || radix > 36) {
				throw ParseError();
			}
		} else if (digits.size() > 2 && digits[0] == '0') {
			const auto mark = digits[1].toLower();
			radix = (mark == 'x')
				? 16
				: (mark == 'o')
				? 8
				: (mark == 'b')
				? 2
				: 10;
		}
		if (digits.size() > 2
			&& digits[0] == '0'
			&& DigitOf(digits[1], radix) < 0) {
			digits = digits.mid(2);
		}
		if (digits.isEmpty()
			|| DigitOf(digits[digits.startsWith('-') ? 1 : 0], radix) < 0) {
			throw ParseError();
		}
		pushNumber(parseDigits(digits, radix));
		_hasOperation = true;
		return close + 1;
	}

	[[nodiscard]] std::optional<int> readCompound(
			const QString &first,
			int end) {
		if (end >= _source.size()
			|| (_source[end] != '/' && !IsBlank(_source[end]))) {
			return std::nullopt;
		}
		auto stop = end + 1;
		while (stop < _source.size() && _source[stop].isLetter()) {
			++stop;
		}
		if (stop == end + 1) {
			return std::nullopt;
		}
		const auto name = first
			+ ((_source[end] == '/') ? '/' : ' ')
			+ _source.mid(end + 1, stop - end - 1);
		const auto unit = Units().compounds.value(name.toLower());
		if (!unit) {
			return std::nullopt;
		}
		pushMeasure({ unit, {} });
		return stop;
	}

	[[nodiscard]] int readNumber(int from) {
		const auto length = int(_source.size());
		auto i = from;
		while (i < length && IsDigit(_source[i])) {
			++i;
		}
		const auto integer = i - from;
		auto fraction = 0;
		const auto mark = (i < length) ? _source[i] : QChar(' ');
		if ((mark == '.' || mark == ',')
			&& i + 1 < length
			&& IsDigit(_source[i + 1])) {
			const auto start = i + 1;
			i = start;
			while (i < length && IsDigit(_source[i])) {
				++i;
			}
			fraction = i - start;
			if (mark == ','
				&& fraction == 3
				&& integer >= 1
				&& integer <= 3
				&& _source[from] != '0') {
				throw ParseError();
			}
			if (_separator.isNull()) {
				_separator = mark;
			}
		}
		if (!integer && !fraction) {
			throw ParseError();
		}
		auto ok = false;
		const auto value = _source.mid(from, i - from).replace(
			',',
			'.').toDouble(&ok);
		if (!ok) {
			throw ParseError();
		}
		pushNumber(value);
		return i;
	}

	[[nodiscard]] Operand parseExpression(int minimal) {
		if (++_depth > 64) {
			throw ParseError();
		}
		auto left = parseUnary();
		while (true) {
			const auto &token = peek();
			const auto precedence = (token.type == Type::Symbol)
				? InfixPrecedence(token.text)
				: -1;
			if (precedence < 0 || precedence < minimal) {
				break;
			}
			const auto kind = InfixKind(next().text);
			const auto right = parseExpression((kind == '^')
				? precedence
				: (precedence + 1));
			_hasOperation = true;
			left = combine(kind, left, right);
		}
		--_depth;
		return left;
	}

	[[nodiscard]] Operand parseUnary() {
		const auto &token = peek();
		const auto symbol = (token.type == Type::Symbol)
			? token.text[0]
			: QChar();
		const auto root = (symbol == QChar(0x221A));
		if (!root && symbol != '+' && !IsMinus(symbol)) {
			return parsePostfix();
		}
		next();
		auto operand = parseExpression(root ? 40 : 30);
		if (root) {
			_hasOperation = true;
			if (operand.measure) {
				throw ParseError();
			}
			operand.value = std::sqrt(operand.value);
		} else if (IsMinus(symbol)) {
			operand.value = -operand.value;
		}
		return operand;
	}

	[[nodiscard]] Operand parsePostfix() {
		auto prefix = Measure();
		if (peek().type == Type::Measure && peek().measure.money()) {
			prefix = next().measure;
		}
		const auto primary = parsePrimary();
		auto measure = primary.measure ? primary.measure : prefix;
		auto value = applyMultipliers(primary.value);
		auto percent = false;
		while (peek().type == Type::Symbol
			&& (peek().text[0] == '%' || peek().text[0] == '!')) {
			if (measure) {
				throw ParseError();
			}
			percent = (next().text[0] == '%');
			value = percent ? (value / 100.) : Factorial(value);
			_hasOperation = true;
		}
		if (percent
			&& peek().type == Type::Identifier
			&& OneOf(peek().text, { u"от", u"of", u"від" })) {
			next();
			const auto whole = parseExpression(30);
			return { value * whole.value, false, whole.measure };
		}
		if (!measure && !percent) {
			if (peek().type == Type::Measure) {
				measure = next().measure;
			} else if (peek().type == Type::Identifier) {
				if (const auto word = measureWord(peek())) {
					next();
					measure = word;
				}
			}
		}
		return { value, percent, measure };
	}

	[[nodiscard]] double applyMultipliers(double value) {
		while (peek().type == Type::Identifier) {
			const auto &token = peek();
			const auto i = Multipliers().constFind(token.text);
			if (i == Multipliers().cend()
				|| (!token.glued
					&& OneOf(
						token.text,
						{ u"к", u"k", u"кк", u"kk", u"ккк", u"kkk" }))) {
				break;
			}
			next();
			value *= *i;
			_hasOperation = true;
		}
		return value;
	}

	[[nodiscard]] Operand parsePrimary() {
		const auto token = next();
		if (token.type == Type::Number) {
			return { token.number };
		} else if (token.type == Type::Open) {
			const auto operand = parseExpression(0);
			expect(Type::Close);
			return { operand.value, false, operand.measure };
		} else if (token.type == Type::Identifier) {
			return { parseIdentifier(token.text) };
		}
		throw ParseError();
	}

	[[nodiscard]] double parseIdentifier(const QString &name) {
		if (name == u"pi"_s || name == u"π"_s) {
			_hasOperation = true;
			return kPi;
		} else if (name == u"e"_s) {
			_hasOperation = true;
			return std::numbers::e;
		}
		static const auto known = QSet<QString>{
			u"sqrt"_s, u"cbrt"_s, u"abs"_s, u"sign"_s, u"round"_s,
			u"floor"_s, u"ceil"_s, u"fact"_s, u"min"_s, u"max"_s,
			u"log"_s, u"lg"_s, u"ln"_s, u"exp"_s, u"sin"_s,
			u"cos"_s, u"tan"_s, u"asin"_s, u"acos"_s, u"atan"_s,
			u"atan2"_s, u"sinh"_s, u"cosh"_s, u"tanh"_s,
		};
		static const auto logarithm = QRegularExpression(
			u"^log(\\d{1,6})$"_s);
		const auto match = logarithm.match(name);
		if (!known.contains(name) && !match.hasMatch()) {
			throw ParseError();
		}
		expect(Type::Open);
		auto args = std::vector<double>();
		if (peek().type != Type::Close) {
			args.push_back(plainArgument());
			while (peek().type == Type::Separator) {
				next();
				args.push_back(plainArgument());
			}
		}
		expect(Type::Close);
		const auto variadic = (name == u"min"_s || name == u"max"_s);
		const auto wanted = (name == u"atan2"_s) ? 2 : 1;
		if (variadic ? args.empty() : (int(args.size()) != wanted)) {
			throw ParseError();
		}
		_hasOperation = true;
		if (match.hasMatch()) {
			const auto base = match.captured(1).toDouble();
			return (base <= 0 || base == 1)
				? std::numeric_limits<double>::quiet_NaN()
				: (base == 10)
				? std::log10(args[0])
				: (std::log(args[0]) / std::log(base));
		}
		return call(name, args);
	}

	[[nodiscard]] double call(
			const QString &name,
			const std::vector<double> &args) const {
		const auto a = args[0];
		const auto degrees = _options.degrees;
		const auto trigonometry = [&](double (*method)(double)) {
			const auto result = method(degrees ? (a * kPi / 180.) : a);
			return (degrees && std::abs(result) < 1e-12) ? 0. : result;
		};
		const auto inverse = [&](double result) {
			return degrees ? (result * 180. / kPi) : result;
		};
		if (name == u"min"_s) {
			return *std::min_element(args.begin(), args.end());
		} else if (name == u"max"_s) {
			return *std::max_element(args.begin(), args.end());
		} else if (name == u"sqrt"_s) {
			return std::sqrt(a);
		} else if (name == u"cbrt"_s) {
			return std::cbrt(a);
		} else if (name == u"abs"_s) {
			return std::abs(a);
		} else if (name == u"sign"_s) {
			return (a > 0) ? 1. : (a < 0) ? -1. : a;
		} else if (name == u"round"_s) {
			return std::floor(a + 0.5);
		} else if (name == u"floor"_s) {
			return std::floor(a);
		} else if (name == u"ceil"_s) {
			return std::ceil(a);
		} else if (name == u"fact"_s) {
			return Factorial(a);
		} else if (name == u"log"_s || name == u"lg"_s) {
			return std::log10(a);
		} else if (name == u"ln"_s) {
			return std::log(a);
		} else if (name == u"exp"_s) {
			return std::exp(a);
		} else if (name == u"sin"_s) {
			return trigonometry([](double v) { return std::sin(v); });
		} else if (name == u"cos"_s) {
			return trigonometry([](double v) { return std::cos(v); });
		} else if (name == u"tan"_s) {
			return trigonometry([](double v) { return std::tan(v); });
		} else if (name == u"asin"_s) {
			return inverse(std::asin(a));
		} else if (name == u"acos"_s) {
			return inverse(std::acos(a));
		} else if (name == u"atan"_s) {
			return inverse(std::atan(a));
		} else if (name == u"atan2"_s) {
			return inverse(std::atan2(a, args[1]));
		} else if (name == u"sinh"_s) {
			return std::sinh(a);
		} else if (name == u"cosh"_s) {
			return std::cosh(a);
		}
		return std::tanh(a);
	}

	[[nodiscard]] double plainArgument() {
		const auto operand = parseExpression(0);
		if (operand.measure) {
			throw ParseError();
		}
		return operand.value;
	}

	const QString _source;
	const Options &_options;
	std::vector<Token> _tokens;
	int _position = 0;
	int _depth = 0;
	bool _hasOperation = false;
	QChar _separator;

};

[[nodiscard]] std::optional<Result> Evaluate(
		const QString &source,
		const Options &options) {
	try {
		return Parser(source, options).parse();
	} catch (const ParseError &) {
		return std::nullopt;
	}
}

// Time
[[nodiscard]] QString NormalizeZone(QString name) {
	return name.toLower().replace(QChar(u'ё'), QChar(u'е')).replace('-', ' ');
}

[[nodiscard]] std::optional<QTimeZone> ZoneFor(
		const QStringList &words,
		int from,
		int till) {
	static const auto zones = [] {
		auto map = QHash<QString, QString>();
		for (const auto &row : ZoneRows()) {
			for (const auto word : row.words) {
				map.insert(NormalizeZone(Str(word)), Str(row.code));
			}
		}
		return map;
	}();
	const auto joined = words.mid(from, till - from).join(' ');
	const auto id = zones.value(NormalizeZone(joined));
	if (id == u"UTC"_s || id == u"GMT"_s) {
		return QTimeZone::fromSecondsAheadOfUtc(0);
	} else if (!id.isEmpty()) {
		auto zone = QTimeZone(id.toLatin1());
		if (!zone.isValid() && id == u"Europe/Kyiv"_s) {
			zone = QTimeZone("Europe/Kiev");
		}
		return zone.isValid() ? std::make_optional(zone) : std::nullopt;
	}
	static const auto offset = QRegularExpression(
		u"^(utc|gmt|msk|мск) ?([+-]) ?(\\d{1,2})(?::?(\\d{2}))?$"_s);
	const auto match = offset.match(joined);
	if (!match.hasMatch()) {
		return std::nullopt;
	}
	const auto moscow = OneOf(match.captured(1), { u"msk", u"мск" });
	const auto hours = match.captured(3).toInt();
	const auto minutes = match.captured(4).toInt();
	if (hours > 18 || minutes > 59) {
		return std::nullopt;
	}
	const auto total = (moscow ? 180 : 0)
		+ ((match.captured(2) == u"-"_s) ? -1 : 1) * (hours * 60 + minutes);
	return (std::abs(total) > 18 * 60)
		? std::nullopt
		: std::make_optional(QTimeZone::fromSecondsAheadOfUtc(total * 60));
}

[[nodiscard]] QString FormatClock(QTime time, bool meridiem) {
	if (!meridiem) {
		return u"%1:%2"_s
			.arg(time.hour(), 2, 10, QChar('0'))
			.arg(time.minute(), 2, 10, QChar('0'));
	}
	return u"%1:%2 %3"_s
		.arg((time.hour() + 11) % 12 + 1)
		.arg(time.minute(), 2, 10, QChar('0'))
		.arg((time.hour() < 12) ? u"am"_s : u"pm"_s);
}

[[nodiscard]] std::optional<QString> TimeValue(
		const QString &text,
		int equals,
		const Options &options) {
	if (!options.localZone) {
		return std::nullopt;
	}
	auto start = std::max(0, equals - 64);
	for (auto i = equals - 1; i >= start; --i) {
		if (text[i] == '\n' || text[i] == '=') {
			start = i + 1;
			break;
		}
	}
	static const auto blanks = QRegularExpression(u"[ \\t\\x{A0}]+"_s);
	const auto words = text.mid(start, equals - start).toLower().replace(
		QChar(u'ё'),
		QChar(u'е')
	).replace(QChar(0x2212), QChar('-')).split(blanks, Qt::SkipEmptyParts);
	auto size = int(words.size());

	auto target = std::optional<QTimeZone>();
	for (auto count = 3; count > 0 && !target; --count) {
		const auto from = size - count;
		if (from >= 1
			&& OneOf(words[from - 1], { u"в", u"во", u"у", u"to", u"in" })) {
			target = ZoneFor(words, from, size);
			if (target) {
				size = from - 1;
			}
		}
	}
	auto source = std::optional<QTimeZone>();
	for (auto count = 3; count > 0 && !source; --count) {
		const auto from = size - count;
		if (from >= 1) {
			source = ZoneFor(words, from, size);
			if (source) {
				size = (from > 1 && OneOf(words[from - 1], { u"по", u"за" }))
					? (from - 1)
					: from;
			}
		}
	}
	if (size < 1) {
		return std::nullopt;
	}
	auto token = words[size - 1];
	const auto meridiems = { u"am"_s, u"pm"_s, u"a.m."_s, u"p.m."_s };
	if (size >= 2
		&& std::find(meridiems.begin(), meridiems.end(), token)
			!= meridiems.end()) {
		token = words[size - 2] + token;
	}
	const auto now = options.now.isValid()
		? options.now
		: QDateTime::currentDateTimeUtc();
	if (OneOf(token, { u"сейчас", u"зараз", u"now" })) {
		return (!target || source)
			? std::nullopt
			: std::make_optional(
				FormatClock(now.toTimeZone(*target).time(), false));
	}
	static const auto pattern = QRegularExpression(
		u"^(\\d{1,2})(?:[:.](\\d{2}))?(am|pm|a\\.m\\.|p\\.m\\.)?$"_s);
	const auto match = pattern.match(token);
	if (!match.hasMatch()) {
		return std::nullopt;
	}
	const auto mark = match.captured(3);
	const auto meridiem = !mark.isEmpty();
	const auto exact = !match.captured(2).isEmpty();
	if ((!source && !target && !meridiem)
		|| (!exact && !meridiem && !source)) {
		return std::nullopt;
	}
	auto hour = match.captured(1).toInt();
	const auto minute = match.captured(2).toInt();
	if (minute > 59) {
		return std::nullopt;
	}
	if (meridiem) {
		if (hour < 1 || hour > 12) {
			return std::nullopt;
		}
		hour = hour % 12 + (mark.startsWith('p') ? 12 : 0);
	} else if (hour > 23) {
		return std::nullopt;
	}
	if (!source && !target) {
		return FormatClock(QTime(hour, minute), false);
	}
	const auto from = source ? *source : *options.localZone;
	const auto to = target ? *target : *options.localZone;
	const auto before = QDateTime(
		now.toTimeZone(from).date(),
		QTime(hour, minute),
		from);
	const auto after = before.toTimeZone(to);
	if (!before.isValid()
		|| !after.isValid()
		|| before.offsetFromUtc() == after.offsetFromUtc()) {
		return std::nullopt;
	}
	const auto days = before.date().daysTo(after.date());
	const auto value = FormatClock(after.time(), meridiem);
	return !days
		? value
		: (value
			+ u" ("_s
			+ ((days > 0) ? u"+"_s : QString())
			+ QString::number(days)
			+ ')');
}

// Search
[[nodiscard]] int EqualsIndex(const QString &text, int caret) {
	if (caret <= 0 || caret > text.size() || text[caret - 1] != '=') {
		return -1;
	}
	auto i = caret;
	while (i < text.size() && IsBlank(text[i])) {
		++i;
	}
	if (i < text.size()
		&& (IsDigit(text[i]) || text[i] == '.' || text[i] == ',')) {
		return -1;
	}
	return caret - 1;
}

[[nodiscard]] bool IsExpressionChar(QChar c) {
	return c.isLetterOrNumber()
		|| IsBlank(c)
		|| QString::fromUtf16(u".,();%!\u221A\u00B0\u00B2").contains(c)
		|| Operators().contains(c)
		|| UnitSymbol(c)
		|| Currencies().symbols.contains(c);
}

[[nodiscard]] int ExpressionStart(const QString &text, int equals) {
	const auto limit = std::max(0, equals - 512);
	auto i = equals - 1;
	while (i >= limit && IsExpressionChar(text[i])) {
		--i;
	}
	++i;
	while (i < equals && IsBlank(text[i])) {
		++i;
	}
	if (i >= equals) {
		return -1;
	} else if (i > 0
		&& (text[i - 1].isLetterOrNumber() || text[i - 1] == '_')) {
		return -1;
	}
	return i;
}

[[nodiscard]] int NextCandidate(const QString &text, int from, int end) {
	while (from < end) {
		const auto c = text[from++];
		if (c == '(') {
			return from;
		} else if (IsBlank(c)) {
			while (from < end && IsBlank(text[from])) {
				++from;
			}
			if (from < end) {
				return from;
			}
		}
	}
	return -1;
}

[[nodiscard]] bool LooksLikeDate(const QString &text, int from, int till) {
	static const auto years = QRegularExpression(
		u"^\\d{4}-\\d{1,2}-\\d{1,2}$"_s);
	static const auto days = QRegularExpression(
		u"^\\d{1,2}([/.])\\d{1,2}\\1(\\d{2}|\\d{4})$"_s);
	const auto part = text.mid(from, till - from).trimmed();
	return (part.size() >= 6)
		&& (years.match(part).hasMatch() || days.match(part).hasMatch());
}

[[nodiscard]] bool FollowsOperator(const QString &text, int index) {
	auto i = index - 1;
	while (i >= 0 && IsBlank(text[i])) {
		--i;
	}
	return (i >= 0) && Operators().contains(text[i]);
}

} // namespace

std::optional<QString> ValueAt(
		const QString &text,
		int caret,
		const Options &options) {
	const auto equals = EqualsIndex(text, caret);
	if (equals < 0) {
		return std::nullopt;
	} else if (const auto time = TimeValue(text, equals, options)) {
		return time;
	}
	const auto first = ExpressionStart(text, equals);
	auto start = first;
	while (start >= 0) {
		if (start != first
			&& (FollowsOperator(text, start)
				|| Operators().contains(text[start]))) {
			return std::nullopt;
		}
		if (!LooksLikeDate(text, start, equals)) {
			const auto result = Evaluate(
				text.mid(start, equals - start),
				options);
			if (result) {
				return !result->hasOperation
					? std::nullopt
					: result->display
					? result->display
					: Format(
						result->value,
						result->separator,
						options.grouping);
			}
		}
		start = NextCandidate(text, start, equals);
	}
	return std::nullopt;
}

} // namespace Exd::InlineEngine
