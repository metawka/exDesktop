#pragma once

class QJsonArray;
class QJsonObject;
class QPainter;
class QWidget;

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

} // namespace Exd::Widgets
