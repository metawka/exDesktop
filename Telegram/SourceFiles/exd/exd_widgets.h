#pragma once

class QJsonArray;
class QJsonObject;
class QPainter;
class QWidget;
class QRect;

namespace HistoryView {
class Element;
} // namespace HistoryView

namespace Exd::Widgets {

[[nodiscard]] QByteArray Command(const QByteArray &payload);
void ForgetOwner(const QString &owner);
void Protect(not_null<QWidget*> widget);
[[nodiscard]] int64 WidgetId(not_null<QWidget*> widget);
[[nodiscard]] QWidget *WidgetById(int64 id);
[[nodiscard]] bool IsProtected(not_null<QWidget*> widget);

struct PartLook {
	QString text;
	QColor color;
	QColor background;
	bool hidden = false;
	bool changed = false;
};
[[nodiscard]] bool PartsActive(const char *name);
[[nodiscard]] PartLook Part(
	const char *name,
	const QString &text,
	const QJsonObject &key);
[[nodiscard]] QRect LayoutDocks(not_null<QWidget*> body, QRect rect);

[[nodiscard]] bool RowsActive(const char *kind);
[[nodiscard]] bool PaintRowBefore(
	const char *kind,
	const QJsonObject &key,
	QPainter &p,
	QRect rect);
void PaintRowAfter(
	const char *kind,
	const QJsonObject &key,
	QPainter &p,
	QRect rect);

void PaintMessage(
	QPainter &p,
	not_null<HistoryView::Element*> view,
	Fn<void()> draw);
void PaintPeerRow(
	const char *kind,
	int64 dialogId,
	QPainter &p,
	QRect rect,
	Fn<void()> draw);

class RowScope final {
public:
	RowScope(
		const char *kind,
		QPainter &p,
		QRect rect,
		Fn<QJsonObject()> key);
	RowScope(const RowScope &other) = delete;
	RowScope &operator=(const RowScope &other) = delete;
	~RowScope();

	[[nodiscard]] bool replaced() const;

private:
	const char *_kind = nullptr;
	QPainter &_p;
	const QRect _rect;
	std::unique_ptr<QJsonObject> _key;
	bool _replaced = false;

};

void PaintKeyRow(
	const char *kind,
	const QJsonObject &key,
	QPainter &p,
	QRect rect,
	Fn<void()> draw);

} // namespace Exd::Widgets
