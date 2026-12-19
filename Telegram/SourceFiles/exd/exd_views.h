#pragma once

class QJsonObject;

namespace Ui {
class GenericBox;
} // namespace Ui

namespace Exd::Views {

void ShowSheet(const QString &payload);
bool FillBox(not_null<Ui::GenericBox*> box, int64 id, const QJsonObject &rootJson);
void Update(const QString &payload);
void DismissSheet(int64 id);
void ShowOverlay(const QString &payload);
void UpdateOverlay(const QString &payload);
void RemoveOverlay(int64 id);
void RenderCanvas(int64 id, int width, int height, const QString &ops);
double MeasureText(const QString &text, int sizePx, bool bold);
QString UiMetrics();
QString ViewGeometry(int64 id);
int64 ThemeColor(const QString &name);

} // namespace Exd::Views
