#include "exd/exd_inline_results.h"

#include "core/application.h"
#include "exd/exd_config.h"
#include "exd/exd_inline_engine.h"
#include "lang/lang_instance.h"
#include "lang/lang_keys.h"
#include "main/main_app_config.h"
#include "main/main_domain.h"
#include "main/main_session.h"
#include "main/main_account.h"
#include "ui/widgets/fields/input_field.h"

#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QLocale>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>

namespace Exd::InlineResults {
namespace {

constexpr auto kRefresh = crl::time(6 * 3600 * 1000);
constexpr auto kRetry = crl::time(30 * 1000);
constexpr auto kDefaultStarRate = 1300;

// Rates
class RatesCache final {
public:
	[[nodiscard]] std::optional<double> usd(const QString &code) {
		if (code == u"USD"_q) {
			return 1.;
		} else if (code == u"XTR"_q) {
			const auto &domain = Core::App().domain();
			const auto session = domain.started()
				? domain.active().maybeSession()
				: nullptr;
			const auto rate = session
				? session->appConfig().get<int>(
					u"stars_usd_sell_rate_x1000"_q,
					kDefaultStarRate)
				: kDefaultStarRate;
			return (rate > 0) ? std::make_optional(rate / 100000.) : std::nullopt;
		}
		request();
		const auto i = _prices.find(code);
		return (i != end(_prices))
			? std::make_optional(i->second)
			: std::nullopt;
	}

	[[nodiscard]] rpl::producer<> updates() const {
		return _updates.events();
	}

private:
	void request() {
		const auto now = crl::now();
		if (_requests > 0
			|| (_requested
				&& now - _requested < (_prices.empty() ? kRetry : kRefresh))) {
			return;
		}
		_requested = now;
		load(
			u"https://cdn.jsdelivr.net/npm/@fawazahmed0/currency-api@latest"
			"/v1/currencies/usd.min.json"_q,
			[=](const QJsonObject &object) {
				const auto list = object.value(u"usd"_q).toObject();
				for (auto i = list.begin(); i != list.end(); ++i) {
					if (const auto value = i.value().toDouble(); value > 0.) {
						_prices[i.key().toUpper()] = 1. / value;
					}
				}
			});
		load(
			u"https://api.coingecko.com/api/v3/simple/price"
			"?ids=the-open-network&vs_currencies=usd"_q,
			[=](const QJsonObject &object) {
				const auto price = object.value(
					u"the-open-network"_q).toObject().value(u"usd"_q).toDouble();
				if (price > 0.) {
					_prices[u"GRAM"_q] = price;
				}
			});
	}

	void load(const QString &url, Fn<void(const QJsonObject&)> done) {
		if (!_network) {
			_network = std::make_unique<QNetworkAccessManager>();
		}
		auto request = QNetworkRequest(QUrl(url));
		request.setTransferTimeout(15000);
		request.setAttribute(
			QNetworkRequest::RedirectPolicyAttribute,
			QNetworkRequest::NoLessSafeRedirectPolicy);
		++_requests;
		const auto reply = _network->get(request);
		QObject::connect(reply, &QNetworkReply::finished, [=] {
			--_requests;
			reply->deleteLater();
			if (reply->error() != QNetworkReply::NoError) {
				return;
			}
			done(QJsonDocument::fromJson(reply->readAll()).object());
			_updates.fire({});
		});
	}

	std::unique_ptr<QNetworkAccessManager> _network;
	base::flat_map<QString, double> _prices;
	rpl::event_stream<> _updates;
	crl::time _requested = 0;
	int _requests = 0;

};

[[nodiscard]] RatesCache &Cache() {
	static const auto result = new RatesCache();
	return *result;
}

[[nodiscard]] bool Supported(const QString &code) {
	static const auto list = [] {
		const auto codes = CurrencyCodes();
		return base::flat_set<QString>(begin(codes), end(codes));
	}();
	return list.contains(code);
}

// Options
[[nodiscard]] InlineEngine::Options CollectOptions() {
	const auto language = QString(
		Lang::LanguageIdOrDefault(Lang::Id())).left(2).toLower();
	const auto system = QLocale::system();
	const auto measure = Int(u"inline_measure"_q);
	auto result = InlineEngine::Options();
	result.decimalSeparator = QLocale(language).decimalPoint().at(0);
	result.arithmetic = Bool(u"inline_calc"_q);
	result.units = Bool(u"inline_units"_q);
	result.degrees = !Bool(u"inline_radians"_q);
	result.grouping = Bool(u"inline_grouping"_q);
	result.imperial = !measure
		? (system.measurementSystem() == QLocale::ImperialUSSystem)
		: (measure == 2);
	result.cyrillicLabels = (language == u"ru"_q)
		|| (language == u"uk"_q)
		|| (language == u"be"_q);
	if (Bool(u"inline_currency"_q)) {
		result.rates = InlineEngine::Rates{
			.supports = Supported,
			.rate = [](const QString &from, const QString &to) {
				const auto a = Cache().usd(from);
				const auto b = Cache().usd(to);
				return (a && b && *b > 0.)
					? std::make_optional(*a / *b)
					: std::nullopt;
			},
		};
		const auto chosen = String(u"inline_money"_q);
		const auto local = system.currencySymbol(QLocale::CurrencyIsoCode);
		result.localCurrency = Supported(chosen)
			? chosen
			: Supported(local)
			? local
			: u"USD"_q;
	}
	if (Bool(u"inline_time"_q)) {
		result.localZone = QTimeZone::systemTimeZone();
	}
	return result;
}

struct Place {
	QString text;
	int caret = 0;
	int position = 0;
};

[[nodiscard]] Place PlaceFor(not_null<Ui::InputField*> field) {
	const auto position = field->textCursor().position();
	return {
		.text = field->getLastText(),
		.caret = int(field->getTextWithTagsPart(0, position).text.size()),
		.position = position,
	};
}

[[nodiscard]] bool Spaced(const QString &text, int equals) {
	return (equals > 0) && (text[equals - 1] == ' ');
}

[[nodiscard]] std::optional<QString> Value(const QString &text, int caret) {
	if (!Bool(u"inline_math"_q)
		|| caret <= 0
		|| caret > text.size()
		|| text[caret - 1] != '=') {
		return std::nullopt;
	}
	return InlineEngine::ValueAt(text, caret, CollectOptions());
}

} // namespace

std::optional<QString> Ghost(not_null<Ui::InputField*> field) {
	const auto place = PlaceFor(field);
	if (place.caret < place.text.size() && place.text[place.caret] != '\n') {
		return std::nullopt;
	}
	auto result = Value(place.text, place.caret);
	if (result && Spaced(place.text, place.caret - 1)) {
		result->prepend(' ');
	}
	return result;
}

bool Insert(not_null<Ui::InputField*> field, int &size) {
	const auto place = PlaceFor(field);
	const auto was = std::exchange(size, int(place.text.size()));
	const auto caret = place.caret;
	if (place.text.size() != was + 1
		|| caret < 2
		|| place.text[caret - 1] != ' '
		|| place.text[caret - 2] != '=') {
		return false;
	}
	const auto text = place.text.left(caret - 1) + place.text.mid(caret);
	const auto value = Value(text, caret - 1);
	if (!value) {
		return false;
	}
	const auto spaced = Spaced(text, caret - 2);
	auto cursor = field->textCursor();
	cursor.setPosition(spaced ? place.position : (place.position - 1));
	cursor.insertText(spaced ? (*value + ' ') : *value);
	cursor.setPosition(place.position
		+ int(value->size())
		+ (spaced ? 1 : 0));
	field->setTextCursor(cursor);
	return true;
}

void Complete(not_null<Ui::InputField*> field) {
	const auto text = field->getLastText();
	const auto value = Value(text, int(text.size()));
	if (!value) {
		return;
	}
	auto cursor = field->textCursor();
	cursor.movePosition(QTextCursor::End);
	cursor.insertText(Spaced(text, int(text.size()) - 1)
		? (' ' + *value)
		: *value);
}

rpl::producer<> Updates() {
	return Cache().updates();
}

std::vector<QString> CurrencyCodes() {
	auto result = std::vector<QString>();
	const auto add = [&](const char16_t *code) {
		const auto text = QString::fromUtf16(code);
		if (!ranges::contains(result, text)) {
			result.push_back(text);
		}
	};
	for (const auto &row : InlineEngine::details::CurrencyRows()) {
		add(row.code);
	}
	for (const auto &row : InlineEngine::details::SymbolRows()) {
		add(row.code);
	}
	return result;
}

} // namespace Exd::InlineResults
