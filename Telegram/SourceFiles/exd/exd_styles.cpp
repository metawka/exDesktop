#include "exd/exd_styles.h"

#include "core/application.h"
#include "data/data_session.h"
#include "exd/exd_plugins.h"
#include "history/history.h"
#include "history/history_item.h"
#include "main/main_account.h"
#include "main/main_domain.h"
#include "main/main_session.h"
#include "ui/rp_widget.h"
#include "window/window_controller.h"
#include "window/window_session_controller.h"
#include "ui/style/style_core_palette.h"
#include "styles/palette.h"

#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>
#include <QtCore/QRegularExpression>
#include <QtGui/QResizeEvent>
#include <QtWidgets/QApplication>
#include <QtWidgets/QWidget>

namespace Exd::Styles {
namespace {

struct Place {
	Kind kind = Kind::Int;
	uchar *data = nullptr;
	int nested = -1;
};

struct Override {
	QString path;
	QString owner;
	QByteArray original;
	QByteArray value;
};

struct PaletteOverride {
	QString name;
	QString owner;
	QColor original;
	QColor value;
};

struct RawMask {
	const uchar *data = nullptr;
	int size = 0;
	QSize rendered;
};
static_assert(sizeof(RawMask) == sizeof(style::internal::IconMask));

std::vector<Override> Overrides;
std::vector<PaletteOverride> PaletteOverrides;

// Changed values stay referenced by painted widgets, so keep them alive.
std::vector<std::unique_ptr<style::owned_color>> OwnedColors;
std::vector<std::unique_ptr<QByteArray>> OwnedMasks;
std::vector<std::unique_ptr<RawMask>> OwnedRaw;
std::vector<std::unique_ptr<style::icon>> OwnedIcons;

[[nodiscard]] const base::flat_map<QByteArray, Entry> &Index() {
	static const auto result = [] {
		auto list = base::flat_map<QByteArray, Entry>();
		auto entries = CollectEntries();
		list.reserve(entries.size());
		for (const auto &entry : entries) {
			list.emplace(QByteArray(entry.name), entry);
		}
		return list;
	}();
	return result;
}

[[nodiscard]] std::optional<Place> Find(const QString &path) {
	const auto parts = path.split('.');
	const auto i = Index().find(parts.front().toLatin1());
	if (i == Index().end()) {
		return {};
	}
	auto result = Place{
		i->second.kind,
		static_cast<uchar*>(i->second.data),
		i->second.nested,
	};
	for (const auto &part : parts.mid(1)) {
		if (result.kind != Kind::Struct) {
			return {};
		}
		const auto name = part.toLatin1();
		auto found = false;
		for (auto field = StructAt(result.nested)->fields; field->name; ++field) {
			if (name == field->name) {
				result = {
					field->kind,
					result.data + field->offset,
					field->nested,
				};
				found = true;
				break;
			}
		}
		if (!found) {
			return {};
		}
	}
	return result;
}

[[nodiscard]] int SizeOf(Kind kind) {
	switch (kind) {
	case Kind::Int: return sizeof(int);
	case Kind::Bool: return sizeof(bool);
	case Kind::Double: return sizeof(double);
	case Kind::Color: return sizeof(style::color);
	case Kind::Margins: return sizeof(style::margins);
	case Kind::Point: return sizeof(style::point);
	case Kind::Size: return sizeof(style::size);
	case Kind::Font: return sizeof(style::font);
	case Kind::Icon: return sizeof(style::icon);
	case Kind::Align: return sizeof(style::align);
	case Kind::String:
	case Kind::Struct: return 0;
	}
	return 0;
}

[[nodiscard]] QString KindName(const Place &place) {
	switch (place.kind) {
	case Kind::Int: return u"int"_q;
	case Kind::Bool: return u"bool"_q;
	case Kind::Double: return u"double"_q;
	case Kind::String: return u"string"_q;
	case Kind::Color: return u"color"_q;
	case Kind::Margins: return u"margins"_q;
	case Kind::Point: return u"point"_q;
	case Kind::Size: return u"size"_q;
	case Kind::Font: return u"font"_q;
	case Kind::Icon: return u"icon"_q;
	case Kind::Align: return u"align"_q;
	case Kind::Struct: return QString::fromLatin1(
		StructAt(place.nested)->name);
	}
	return QString();
}

[[nodiscard]] QJsonValue Read(const Place &place) {
	const auto data = place.data;
	switch (place.kind) {
	case Kind::Int: return *reinterpret_cast<int*>(data);
	case Kind::Bool: return *reinterpret_cast<bool*>(data);
	case Kind::Double: return *reinterpret_cast<double*>(data);
	case Kind::String: return *reinterpret_cast<QString*>(data);
	case Kind::Color: {
		const auto &color = *reinterpret_cast<style::color*>(data);
		return color ? color->c.name(QColor::HexArgb) : QString();
	}
	case Kind::Margins: {
		const auto &value = *reinterpret_cast<style::margins*>(data);
		return QJsonArray{
			value.left(),
			value.top(),
			value.right(),
			value.bottom(),
		};
	}
	case Kind::Point: {
		const auto &value = *reinterpret_cast<style::point*>(data);
		return QJsonArray{ value.x(), value.y() };
	}
	case Kind::Size: {
		const auto &value = *reinterpret_cast<style::size*>(data);
		return QJsonArray{ value.width(), value.height() };
	}
	case Kind::Font: {
		const auto &font = *reinterpret_cast<style::font*>(data);
		if (!font) {
			return QJsonValue();
		}
		using Flag = style::FontFlag;
		return QJsonObject{
			{ u"size"_q, font->size() },
			{ u"bold"_q, bool(font->flags() & Flag::Bold) },
			{ u"italic"_q, bool(font->flags() & Flag::Italic) },
			{ u"family"_q, font->f.family() },
		};
	}
	case Kind::Icon: {
		const auto &icon = *reinterpret_cast<style::icon*>(data);
		return icon.empty()
			? QJsonArray{ 0, 0 }
			: QJsonArray{ icon.width(), icon.height() };
	}
	case Kind::Align: return int(*reinterpret_cast<style::align*>(data));
	case Kind::Struct: {
		auto result = QJsonObject();
		for (auto field = StructAt(place.nested)->fields; field->name; ++field) {
			result.insert(QString::fromLatin1(field->name), Read({
				field->kind,
				data + field->offset,
				field->nested,
			}));
		}
		return result;
	}
	}
	return QJsonValue();
}

[[nodiscard]] int PaletteIndex(const QString &name) {
	const auto latin = name.toLatin1();
	return style::internal::GetPaletteIndex(
		QLatin1String(latin.constData(), latin.size()));
}

[[nodiscard]] std::optional<style::color> ParseColor(const QJsonValue &value) {
	const auto text = value.toString();
	if (const auto index = PaletteIndex(text); index >= 0) {
		return style::main_palette::get()->colorAtIndex(index);
	}
	const auto color = QColor(text);
	if (!color.isValid()) {
		return {};
	}
	OwnedColors.push_back(std::make_unique<style::owned_color>(color));
	return OwnedColors.back()->color();
}

template <typename Type>
[[nodiscard]] QByteArray Bytes(const Type &value) {
	return QByteArray(reinterpret_cast<const char*>(&value), sizeof(Type));
}

[[nodiscard]] QByteArray MaskSvg(QString svg) {
	static const auto light = QRegularExpression(
		u"white|#fff(?:fff)?\\b"_q,
		QRegularExpression::CaseInsensitiveOption);
	if (svg.contains(light)) {
		return svg.toUtf8();
	}
	static const auto attribute = QRegularExpression(
		u"\\b(fill|stroke|stop-color)\\s*=\\s*([\"'])(?!none|url)[^\"']*\\2"_q);
	static const auto property = QRegularExpression(
		u"\\b(fill|stroke|stop-color)\\s*:\\s*(?!none|url)[^;\"'}]+"_q);
	svg.replace(attribute, u"\\1=\"#ffffff\""_q);
	svg.replace(property, u"\\1:#ffffff"_q);
	const auto start = svg.indexOf(u"<svg"_q);
	const auto end = svg.indexOf('>', start);
	if (start >= 0
		&& end > start
		&& !svg.mid(start, end - start).contains(u" fill"_q)) {
		svg.insert(start + 4, u" fill=\"#ffffff\""_q);
	}
	return svg.toUtf8();
}

[[nodiscard]] std::optional<QByteArray> ParseIcon(
		const QJsonObject &data,
		const style::icon &was) {
	const auto svg = MaskSvg(data.value(u"svg"_q).toString());
	auto color = ParseColor(data.value(u"color"_q));
	if (svg.isEmpty() || !color) {
		return {};
	}
	const auto fallback = was.empty() ? QSize(24, 24) : was.size();
	const auto size = QSize(
		data.value(u"width"_q).toInt(fallback.width()),
		data.value(u"height"_q).toInt(fallback.height()));
	OwnedMasks.push_back(std::make_unique<QByteArray>("SVG:" + svg));
	const auto &bytes = *OwnedMasks.back();
	OwnedRaw.push_back(std::make_unique<RawMask>(RawMask{
		reinterpret_cast<const uchar*>(bytes.constData()),
		int(bytes.size()),
		size / style::DevicePixelRatio(),
	}));
	const auto mask = reinterpret_cast<const style::internal::IconMask*>(
		OwnedRaw.back().get());
	OwnedIcons.push_back(std::make_unique<style::icon>(
		std::in_place,
		style::internal::MonoIcon(mask, *color, QMargins())));
	return Bytes(style::icon(*OwnedIcons.back()));
}

[[nodiscard]] std::optional<QByteArray> Parse(
		const Place &place,
		const QJsonValue &value) {
	const auto list = value.toArray();
	switch (place.kind) {
	case Kind::Int: return value.isDouble()
		? std::make_optional(Bytes(value.toInt()))
		: std::nullopt;
	case Kind::Bool: return value.isBool()
		? std::make_optional(Bytes(value.toBool()))
		: std::nullopt;
	case Kind::Double: return value.isDouble()
		? std::make_optional(Bytes(value.toDouble()))
		: std::nullopt;
	case Kind::Color: {
		const auto color = ParseColor(value);
		return color ? std::make_optional(Bytes(*color)) : std::nullopt;
	}
	case Kind::Margins: return (list.size() == 4)
		? std::make_optional(Bytes(style::margins(
			list[0].toInt(),
			list[1].toInt(),
			list[2].toInt(),
			list[3].toInt())))
		: std::nullopt;
	case Kind::Point: return (list.size() == 2)
		? std::make_optional(Bytes(style::point(
			list[0].toInt(),
			list[1].toInt())))
		: std::nullopt;
	case Kind::Size: return (list.size() == 2)
		? std::make_optional(Bytes(style::size(
			list[0].toInt(),
			list[1].toInt())))
		: std::nullopt;
	case Kind::Font: {
		const auto &was = *reinterpret_cast<style::font*>(place.data);
		const auto data = value.toObject();
		if (!was || data.isEmpty()) {
			return {};
		}
		using Flag = style::FontFlag;
		auto flags = was->flags();
		const auto apply = [&](const QString &key, Flag flag) {
			if (const auto set = data.value(key); set.isBool()) {
				flags = set.toBool() ? (flags | flag) : (flags & ~flag);
			}
		};
		apply(u"bold"_q, Flag::Bold);
		apply(u"italic"_q, Flag::Italic);
		const auto size = std::clamp(
			data.value(u"size"_q).toInt(was->size()),
			4,
			200);
		const auto family = data.value(u"family"_q).toString();
		return Bytes(family.isEmpty()
			? style::font(size, flags, was->family())
			: style::font(size, flags, family));
	}
	case Kind::Icon: return ParseIcon(
		value.toObject(),
		*reinterpret_cast<style::icon*>(place.data));
	case Kind::Align: return value.isDouble()
		? std::make_optional(Bytes(style::align(value.toInt())))
		: std::nullopt;
	case Kind::String:
	case Kind::Struct: return {};
	}
	return {};
}

void WriteTop(const QString &path, const QByteArray &fallback) {
	const auto place = Find(path);
	if (!place) {
		return;
	}
	const auto i = ranges::find(
		ranges::views::reverse(Overrides),
		path,
		&Override::path);
	const auto &bytes = (i != ranges::end(ranges::views::reverse(Overrides)))
		? i->value
		: fallback;
	Assert(bytes.size() == SizeOf(place->kind));
	memcpy(place->data, bytes.constData(), bytes.size());
}

[[nodiscard]] bool RemoveOverride(const QString &path, const QString &owner) {
	const auto i = ranges::find_if(Overrides, [&](const Override &value) {
		return (value.path == path) && (value.owner == owner);
	});
	if (i == end(Overrides)) {
		return false;
	}
	const auto original = i->original;
	Overrides.erase(i);
	WriteTop(path, original);
	return true;
}

void SetPalette(const QString &name, const QColor &color) {
	const auto index = PaletteIndex(name);
	if (index >= 0) {
		style::main_palette::get()->colorAtIndex(index).set(
			color.red(),
			color.green(),
			color.blue(),
			color.alpha());
	}
}

[[nodiscard]] bool RemovePalette(const QString &name, const QString &owner) {
	const auto i = ranges::find_if(
		PaletteOverrides,
		[&](const PaletteOverride &value) {
			return (value.name == name) && (value.owner == owner);
		});
	if (i == end(PaletteOverrides)) {
		return false;
	}
	const auto original = i->original;
	PaletteOverrides.erase(i);
	const auto j = ranges::find(PaletteOverrides, name, &PaletteOverride::name);
	SetPalette(name, (j != end(PaletteOverrides)) ? j->value : original);
	return true;
}

[[nodiscard]] QJsonObject Fail(const QString &text) {
	return { { u"error"_q, text } };
}

} // namespace

QJsonObject Run(const QJsonObject &data) {
	const auto op = data.value(u"op"_q).toString();
	const auto owner = data.value(u"owner"_q).toString();
	const auto path = data.value(u"path"_q).toString();
	const auto palette = path.startsWith(u"palette."_q)
		? path.mid(8)
		: QString();
	if (op == u"style_list"_q) {
		const auto prefix = path.toLatin1();
		auto list = QJsonObject();
		for (const auto &[name, entry] : Index()) {
			if (name.startsWith(prefix)) {
				list.insert(QString::fromLatin1(name), KindName({
					entry.kind,
					static_cast<uchar*>(entry.data),
					entry.nested,
				}));
			}
		}
		return { { u"list"_q, list } };
	} else if (op == u"style_color"_q) {
		const auto wanted = QColor(data.value(u"value"_q).toString());
		auto found = std::vector<std::pair<int, QString>>();
		for (const auto &row : style::main_palette::data()) {
			const auto name = QString(row.name);
			const auto index = PaletteIndex(name);
			if (index < 0) {
				continue;
			}
			const auto color = style::main_palette::get()->colorAtIndex(index)->c;
			const auto distance = std::abs(color.red() - wanted.red())
				+ std::abs(color.green() - wanted.green())
				+ std::abs(color.blue() - wanted.blue());
			if (color.alpha() && distance <= 6) {
				found.emplace_back(distance, u"palette."_q + name);
			}
		}
		ranges::sort(found);
		auto names = QJsonArray();
		for (const auto &[distance, name] : found) {
			names.push_back(name);
		}
		return { { u"list"_q, names } };
	} else if (op == u"style_get"_q) {
		if (!palette.isEmpty()) {
			const auto index = PaletteIndex(palette);
			return (index >= 0)
				? QJsonObject{
					{ u"kind"_q, u"color"_q },
					{ u"value"_q, style::main_palette::get()->colorAtIndex(
						index)->c.name(QColor::HexArgb) } }
				: Fail(u"unknown style"_q);
		}
		const auto place = Find(path);
		return place
			? QJsonObject{
				{ u"kind"_q, KindName(*place) },
				{ u"value"_q, Read(*place) } }
			: Fail(u"unknown style"_q);
	} else if (op == u"style_set"_q) {
		const auto value = data.value(u"value"_q);
		if (!palette.isEmpty()) {
			const auto index = PaletteIndex(palette);
			const auto color = QColor(value.toString());
			if (index < 0 || !color.isValid()) {
				return Fail(u"unknown color"_q);
			}
			const auto was = style::main_palette::get()->colorAtIndex(index)->c;
			const auto i = ranges::find(
				PaletteOverrides,
				palette,
				&PaletteOverride::name);
			const auto original = (i != end(PaletteOverrides))
				? i->original
				: was;
			PaletteOverrides.erase(
				ranges::remove_if(PaletteOverrides, [&](const PaletteOverride &v) {
					return (v.name == palette) && (v.owner == owner);
				}),
				end(PaletteOverrides));
			PaletteOverrides.push_back({ palette, owner, original, color });
			SetPalette(palette, color);
			return {};
		}
		const auto place = Find(path);
		if (!place) {
			return Fail(u"unknown style"_q);
		} else if (place->kind == Kind::Struct || place->kind == Kind::String) {
			return Fail(u"set the fields of this style one by one"_q);
		}
		const auto bytes = Parse(*place, value);
		if (!bytes) {
			return Fail(u"wrong value for "_q + KindName(*place));
		}
		const auto i = ranges::find(Overrides, path, &Override::path);
		const auto original = (i != end(Overrides))
			? i->original
			: QByteArray(
				reinterpret_cast<const char*>(place->data),
				SizeOf(place->kind));
		Overrides.erase(
			ranges::remove_if(Overrides, [&](const Override &v) {
				return (v.path == path) && (v.owner == owner);
			}),
			end(Overrides));
		Overrides.push_back({ path, owner, original, *bytes });
		WriteTop(path, original);
		return {};
	} else if (op == u"style_reset"_q) {
		const auto done = palette.isEmpty()
			? RemoveOverride(path, owner)
			: RemovePalette(palette, owner);
		return { { u"changed"_q, done } };
	} else if (op == u"style_apply"_q) {
		Relayout();
		return {};
	}
	return Fail(u"unknown"_q);
}

bool ForgetOwner(const QString &owner) {
	auto paths = QStringList();
	for (const auto &value : Overrides) {
		if (value.owner == owner) {
			paths.push_back(value.path);
		}
	}
	auto names = QStringList();
	for (const auto &value : PaletteOverrides) {
		if (value.owner == owner) {
			names.push_back(value.name);
		}
	}
	for (const auto &path : paths) {
		[[maybe_unused]] const auto done = RemoveOverride(path, owner);
	}
	for (const auto &name : names) {
		[[maybe_unused]] const auto done = RemovePalette(name, owner);
	}
	if (!paths.isEmpty() || !names.isEmpty()) {
		Relayout();
		return true;
	}
	return false;
}

const style::icon *MakeIcon(const QJsonObject &data) {
	const auto was = style::icon(std::in_place);
	return ParseIcon(data, was) ? OwnedIcons.back().get() : nullptr;
}

void Relayout() {
	style::NotifyPaletteChanged();
	for (const auto &[index, account] : Core::App().domain().accounts()) {
		const auto session = account->maybeSession();
		if (!session) {
			continue;
		}
		const auto owner = &session->data();
		const auto refresh = [&](not_null<Window::Controller*> window) {
			const auto controller = window->sessionController();
			const auto history = controller
				? controller->activeChatCurrent().history()
				: nullptr;
			if (!history || &history->owner() != owner) {
				return;
			}
			for (const auto &item : Exd::Plugins::LoadedItems(history, 500)) {
				owner->requestItemTextRefresh(item);
				owner->requestItemResize(item);
			}
		};
		Core::App().enumerateWindows(refresh);
	}
	for (const auto window : QApplication::topLevelWidgets()) {
		auto list = window->findChildren<QWidget*>();
		list.push_front(window);
		auto guards = std::vector<QPointer<QWidget>>(list.begin(), list.end());
		for (const auto &widget : guards) {
			if (!widget || widget->size().isEmpty()) {
				continue;
			}
			auto event = QResizeEvent(widget->size(), widget->size());
			QCoreApplication::sendEvent(widget.data(), &event);
			if (widget) {
				widget->update();
			}
		}
	}
}

} // namespace Exd::Styles
