#include "exd/exd_views.h"

#include "exd/exd_crash_log.h"

#include "ui/image/image_prepare.h"
#include "core/application.h"
#include "exd/exd_plugins.h"
#include "ui/layers/generic_box.h"
#include "ui/rp_widget.h"
#include "ui/widgets/scroll_area.h"
#include "ui/widgets/labels.h"
#include "ui/wrap/vertical_layout.h"
#include "window/window_controller.h"
#include "window/window_session_controller.h"
#include "mainwindow.h"
#include "ui/ui_utility.h"
#include "ui/style/style_core_palette.h"
#include "styles/palette.h"
#include "styles/style_layers.h"
#include "styles/style_window.h"

#include <QtWidgets/QScrollBar>

#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QTimer>
#include <QtGui/QFontMetrics>
#include <QtGui/QGuiApplication>
#include <QtGui/QPainter>
#include <QtGui/QMouseEvent>
#include <QtGui/QKeyEvent>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QSlider>
#include <QtWidgets/QProgressBar>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QVBoxLayout>

#include <QGraphicsEffect>
#include <QParallelAnimationGroup>
#include <QPropertyAnimation>
#include <QVariantAnimation>

namespace Exd::Views {
namespace {

[[nodiscard]] QPoint Translation(QWidget *widget) {
	return QPoint(
		int(widget->property("exdTx").toDouble()),
		int(widget->property("exdTy").toDouble()));
}

class FrameBoxLayout final : public QVBoxLayout {
public:
	using QVBoxLayout::QVBoxLayout;

	QSize sizeHint() const override {
		return accumulate(false);
	}
	QSize minimumSize() const override {
		return accumulate(true);
	}
	void setGeometry(const QRect &rect) override {
		QLayout::setGeometry(rect);
		const auto area = contentsRect();
		for (auto i = 0; i != count(); ++i) {
			const auto item = itemAt(i);
			if (!item || item->isEmpty()) {
				continue;
			}
			const auto align = item->alignment();
			const auto hint = item->sizeHint();
			const auto min = item->minimumSize();
			const auto max = item->maximumSize();
			const auto dirs = item->expandingDirections();
			auto w = ((dirs & Qt::Horizontal)
				&& !(align & Qt::AlignHorizontal_Mask))
				? area.width()
				: std::min(area.width(), hint.width());
			auto h = ((dirs & Qt::Vertical)
				&& !(align & Qt::AlignVertical_Mask))
				? area.height()
				: std::min(area.height(), hint.height());
			w = std::clamp(w, min.width(), std::max(min.width(), max.width()));
			h = std::clamp(h, min.height(), std::max(min.height(), max.height()));
			auto x = area.x();
			if (align & Qt::AlignRight) {
				x = area.x() + area.width() - w;
			} else if (align & Qt::AlignHCenter) {
				x = area.x() + (area.width() - w) / 2;
			}
			auto y = area.y();
			if (align & Qt::AlignBottom) {
				y = area.y() + area.height() - h;
			} else if (align & Qt::AlignVCenter) {
				y = area.y() + (area.height() - h) / 2;
			}
			auto target = QRect(x, y, w, h);
			if (const auto widget = item->widget()) {
				target.translate(Translation(widget));
			}
			item->setGeometry(target);
		}
	}

private:
	[[nodiscard]] QSize accumulate(bool minimum) const {
		auto result = QSize();
		for (auto i = 0; i != count(); ++i) {
			const auto item = itemAt(i);
			if (!item || item->isEmpty()) {
				continue;
			}
			result = result.expandedTo(minimum
				? item->minimumSize()
				: item->sizeHint());
		}
		const auto margins = contentsMargins();
		return result + QSize(
			margins.left() + margins.right(),
			margins.top() + margins.bottom());
	}

};

void SetTranslation(
		QWidget *widget,
		std::optional<double> tx,
		std::optional<double> ty,
		int duration,
		QAnimationGroup *group) {
	if (const auto holder = widget->parentWidget()
		; holder && holder->property("exdHolder").toBool()) {
		widget = holder;
	}
	const auto old = Translation(widget);
	if (tx) {
		widget->setProperty("exdTx", *tx);
	}
	if (ty) {
		widget->setProperty("exdTy", *ty);
	}
	const auto target = widget->pos() - old + Translation(widget);
	if (!group || duration <= 0) {
		widget->move(target);
		return;
	}
	auto shift = new QPropertyAnimation(widget, "pos", group);
	shift->setDuration(duration);
	shift->setStartValue(widget->pos());
	shift->setEndValue(target);
	shift->setEasingCurve(QEasingCurve(QEasingCurve::OutQuad));
	group->addAnimation(shift);
}

class SheetHolder : public Ui::RpWidget {
public:
	using Ui::RpWidget::RpWidget;

	void setContent(not_null<QWidget*> widget) {
		content = widget;
		widget->setParent(this);
		widget->show();
	}

	void remeasure() {
		resizeToWidth(widthNoMargins());
	}

	[[nodiscard]] int naturalWidth(int maxWidth = 0) const {
		if (!content) {
			return 0;
		}
		const auto hint = content->sizeHint().width();
		if (maxWidth <= 0 || !content->hasHeightForWidth()) {
			return hint;
		}
		const auto target = content->heightForWidth(maxWidth);
		auto low = std::clamp(hint, 1, maxWidth);
		if (content->heightForWidth(low) <= target) {
			return low;
		}
		auto high = maxWidth;
		while (low + 1 < high) {
			const auto middle = (low + high) / 2;
			if (content->heightForWidth(middle) <= target) {
				high = middle;
			} else {
				low = middle;
			}
		}
		return high;
	}

protected:
	int resizeGetHeight(int newWidth) override {
		if (!content) {
			return heightNoMargins();
		}
		const auto height = content->hasHeightForWidth()
			? int(content->heightForWidth(newWidth))
			: content->sizeHint().height();
		content->resize(newWidth, std::max(height, 0));
		LOG(("PluginViews: sheet size %1x%2").arg(newWidth).arg(content->height()));
		return content->height();
	}

private:
	QPointer<QWidget> content;

};

struct SheetEntry {
	QPointer<QWidget> root;
	QPointer<SheetHolder> holder;
	Fn<void()> close;
};

std::map<int64, SheetEntry> Sheets;

struct OverlayEntry {
	QPointer<Ui::RpWidget> frame;
	QPointer<SheetHolder> holder;
	int x = 0;
	int y = 0;
	int width = -2;
	int height = -2;
	int gravity = 0;
};

std::map<int64, OverlayEntry> Overlays;
std::map<int64, QPointer<QWidget>> Widgets;
QMutex CanvasMutex;
std::map<int64, QImage> Canvases;
QMutex MetricsMutex;
double DpScale = 0.;
int WidthPx = 0;
int HeightPx = 0;

[[nodiscard]] Window::SessionController *ActiveController() {
	if (const auto window = Core::App().activePrimaryWindow()) {
		return window->sessionController();
	}
	return nullptr;
}

class TextLabel : public QLabel {
public:
	using QLabel::QLabel;

	void setSource(const QString &text) {
		_source = text;
		refresh();
	}
	void refresh() {
		const auto caps = property("exdCaps").toBool()
			? _source.toUpper()
			: _source;
		const auto mode = property("exdEllipsize").toInt();
		if (!mode || wordWrap()) {
			QLabel::setText(caps);
			return;
		}
		const auto available = contentsRect().width();
		QLabel::setText((available > 0)
			? fontMetrics().elidedText(
				caps,
				(mode == 1)
					? Qt::ElideLeft
					: (mode == 2)
					? Qt::ElideMiddle
					: Qt::ElideRight,
				available)
			: caps);
	}
	QSize sizeHint() const override {
		if (!property("exdEllipsize").toInt() || wordWrap()) {
			return QLabel::sizeHint();
		}
		const auto margins = contentsMargins();
		return QSize(
			fontMetrics().horizontalAdvance(_source)
				+ margins.left()
				+ margins.right(),
			QLabel::sizeHint().height());
	}
	QSize minimumSizeHint() const override {
		return (!property("exdEllipsize").toInt() || wordWrap())
			? QLabel::minimumSizeHint()
			: QSize(0, QLabel::minimumSizeHint().height());
	}

protected:
	void resizeEvent(QResizeEvent *event) override {
		QLabel::resizeEvent(event);
		if (property("exdEllipsize").toInt()) {
			refresh();
		}
	}

private:
	QString _source;

};

class ImageLabel : public QLabel {
public:
	using QLabel::QLabel;

	void setSource(const QPixmap &pixmap) {
		_source = pixmap;
		updateGeometry();
		update();
	}
	void setMode(const QString &mode) {
		_mode = mode;
		update();
	}
	void setTint(std::optional<QColor> color) {
		_tint = color;
		update();
	}
	QSize sizeHint() const override {
		const auto margins = contentsMargins();
		return _source.size() + QSize(
			margins.left() + margins.right(),
			margins.top() + margins.bottom());
	}
	QSize minimumSizeHint() const override {
		return QSize();
	}

protected:
	void paintEvent(QPaintEvent *event) override {
		QLabel::paintEvent(event);
		const auto area = contentsRect();
		if (_source.isNull() || area.isEmpty()) {
			return;
		}
		auto size = QSizeF(_source.size());
		if (_mode == u"FIT_XY"_q) {
			size = area.size();
		} else if (_mode == u"CENTER_CROP"_q) {
			size.scale(area.size(), Qt::KeepAspectRatioByExpanding);
		} else if (_mode == u"CENTER_INSIDE"_q) {
			if (size.width() > area.width()
				|| size.height() > area.height()) {
				size.scale(area.size(), Qt::KeepAspectRatio);
			}
		} else if (_mode != u"CENTER"_q && _mode != u"MATRIX"_q) {
			size.scale(area.size(), Qt::KeepAspectRatio);
		}
		auto target = QRectF(QPointF(), size);
		target.moveCenter(QRectF(area).center());
		if (_mode == u"MATRIX"_q) {
			target.moveTopLeft(area.topLeft());
		}
		auto pixmap = _source;
		if (_tint) {
			QPainter q(&pixmap);
			q.setCompositionMode(QPainter::CompositionMode_SourceIn);
			q.fillRect(pixmap.rect(), *_tint);
		}
		QPainter p(this);
		p.setClipRect(area);
		p.setRenderHint(QPainter::SmoothPixmapTransform);
		p.drawPixmap(target, pixmap, QRectF(pixmap.rect()));
	}

private:
	QPixmap _source;
	QString _mode;
	std::optional<QColor> _tint;

};

// Effects

class ViewEffect final : public QGraphicsEffect {
public:
	explicit ViewEffect(QObject *parent) : QGraphicsEffect(parent) {
	}

	double alpha = 1.;
	double scaleX = 1.;
	double scaleY = 1.;
	double rotation = 0.;
	double blur = 0.;
	double shadow = 0.;

	void changed() {
		updateBoundingRect();
		update();
	}
	[[nodiscard]] double *field(const QString &name) {
		return (name == u"alpha"_q)
			? &alpha
			: (name == u"scale_x"_q)
			? &scaleX
			: (name == u"scale_y"_q)
			? &scaleY
			: (name == u"rotation"_q)
			? &rotation
			: (name == u"blur"_q)
			? &blur
			: (name == u"shadow"_q)
			? &shadow
			: nullptr;
	}
	QRectF boundingRectFor(const QRectF &rect) const override {
		const auto extend = shadow * 2.;
		return rect.united(transform(rect).mapRect(rect)).adjusted(
			-extend,
			-extend,
			extend,
			extend * 1.5);
	}

protected:
	void draw(QPainter *p) override {
		if (alpha <= 0. || !p || !p->isActive()) {
			return;
		}
		auto offset = QPoint();
		auto pixmap = sourcePixmap(
			Qt::LogicalCoordinates,
			&offset,
			QGraphicsEffect::NoPad);
		if (pixmap.isNull() || !p->isActive()) {
			return;
		}
		const auto plain = (scaleX == 1.)
			&& (scaleY == 1.)
			&& (rotation == 0.)
			&& (blur <= 0.)
			&& (shadow <= 0.);
		if (plain && alpha >= 1.) {
			p->drawPixmap(offset, pixmap);
			return;
		}
		const auto ratio = pixmap.devicePixelRatio();
		if (blur > 0.) {
			auto image = Images::BlurLargeImage(
				pixmap.toImage(),
				std::clamp(int(blur * ratio), 1, 64));
			image.setDevicePixelRatio(ratio);
			pixmap = QPixmap::fromImage(std::move(image));
		}
		const auto size = QSizeF(pixmap.size()) / ratio;
		const auto source = QRectF(QPointF(offset), size);
		const auto matrix = plain
			? QTransform()
			: transform(sourceBoundingRect());
		const auto extend = shadow * 2.;
		const auto outer = matrix.mapRect(source).adjusted(
			-extend,
			-extend,
			extend,
			extend * 1.5).toAlignedRect();
		if (outer.isEmpty()
			|| outer.width() > 8192
			|| outer.height() > 8192) {
			return;
		}
		auto canvas = QImage(
			outer.size() * ratio,
			QImage::Format_ARGB32_Premultiplied);
		canvas.setDevicePixelRatio(ratio);
		canvas.fill(Qt::transparent);
		{
			auto q = QPainter(&canvas);
			q.setRenderHint(QPainter::SmoothPixmapTransform);
			q.setRenderHint(QPainter::Antialiasing);
			q.translate(-outer.topLeft());
			q.setTransform(matrix, true);
			q.setOpacity(std::min(alpha, 1.));
			if (shadow > 0.) {
				const auto pad = int(std::ceil(extend));
				auto image = QImage(
					(size.toSize() + QSize(pad, pad) * 2) * ratio,
					QImage::Format_ARGB32_Premultiplied);
				image.setDevicePixelRatio(ratio);
				image.fill(Qt::transparent);
				{
					auto r = QPainter(&image);
					r.drawPixmap(pad, pad, pixmap);
					r.setCompositionMode(QPainter::CompositionMode_SourceIn);
					r.fillRect(
						QRect(QPoint(), size.toSize() + QSize(pad, pad) * 2),
						QColor(0, 0, 0, 72));
				}
				image = Images::BlurLargeImage(
					std::move(image),
					std::clamp(int(shadow * ratio), 1, 32));
				image.setDevicePixelRatio(ratio);
				q.drawImage(
					QPointF(offset) + QPointF(-pad, -pad + shadow / 2.),
					image);
			}
			q.drawPixmap(offset, pixmap);
		}
		p->drawImage(outer.topLeft(), canvas);
	}

private:
	[[nodiscard]] QTransform transform(const QRectF &rect) const {
		const auto center = rect.center();
		auto result = QTransform();
		result.translate(center.x(), center.y());
		result.rotate(rotation);
		result.scale(scaleX, scaleY);
		result.translate(-center.x(), -center.y());
		return result;
	}

};

[[nodiscard]] ViewEffect *EffectFor(QWidget *widget) {
	if (const auto now = dynamic_cast<ViewEffect*>(widget->graphicsEffect())) {
		return now;
	}
	const auto result = new ViewEffect(widget);
	widget->setGraphicsEffect(result);
	return result;
}

// Geometry

QMutex GeometryMutex;
std::map<int64, std::array<int, 6>> Geometries;

void RememberGeometry(int64 id, QWidget *widget) {
	const auto global = widget->mapTo(widget->window(), QPoint());
	QMutexLocker lock(&GeometryMutex);
	Geometries[id] = {
		widget->x(),
		widget->y(),
		widget->width(),
		widget->height(),
		global.x(),
		global.y(),
	};
}

// Events

class ViewFilter final : public QObject {
public:
	ViewFilter(QWidget *widget, int64 id) : QObject(widget), _id(id) {
		_hold.setSingleShot(true);
		_hold.setInterval(500);
		connect(&_hold, &QTimer::timeout, this, [=] {
			_held = fire(u"long_click"_q);
		});
		widget->installEventFilter(this);
	}

	bool click = false;
	bool hold = false;
	bool touch = false;
	bool focus = false;
	bool layout = false;
	bool keys = false;

protected:
	bool eventFilter(QObject *object, QEvent *event) override {
		const auto widget = static_cast<QWidget*>(object);
		const auto type = event->type();
		switch (type) {
		case QEvent::Resize:
		case QEvent::Move:
		case QEvent::Show: {
			RememberGeometry(_id, widget);
			if (layout && !_layoutQueued) {
				_layoutQueued = true;
				crl::on_main(this, [=] {
					_layoutQueued = false;
					fire(u"layout"_q);
				});
			}
		} break;
		case QEvent::FocusIn:
		case QEvent::FocusOut:
			if (focus) {
				fire(u"focus"_q, {
					{ u"value"_q, type == QEvent::FocusIn },
				});
			}
			break;
		case QEvent::KeyPress:
			if (keys) {
				const auto key = static_cast<QKeyEvent*>(event)->key();
				if ((key == Qt::Key_Return || key == Qt::Key_Enter)
					&& fire(u"editor"_q)) {
					return true;
				}
			}
			break;
		case QEvent::MouseButtonPress: {
			const auto mouse = static_cast<QMouseEvent*>(event);
			if (mouse->button() != Qt::LeftButton || !active()) {
				break;
			}
			_held = false;
			_pressed = true;
			if (hold) {
				_hold.start();
			}
			const auto taken = touch && sendTouch(0, mouse);
			return taken || click || (hold && !ownClick(widget));
		}
		case QEvent::MouseMove: {
			const auto mouse = static_cast<QMouseEvent*>(event);
			if (_pressed && !widget->rect().contains(mouse->pos())) {
				_hold.stop();
			}
			if (_pressed && touch) {
				return sendTouch(2, mouse);
			}
		} break;
		case QEvent::MouseButtonRelease: {
			const auto mouse = static_cast<QMouseEvent*>(event);
			if (!_pressed) {
				break;
			}
			_pressed = false;
			_hold.stop();
			if (touch && sendTouch(1, mouse)) {
				return true;
			}
			if (click && !_held && widget->rect().contains(mouse->pos())) {
				Exd::Plugins::Call(u"view_click"_q, QJsonObject{
					{ u"id"_q, double(_id) },
				});
				return true;
			}
			return click || _held || (hold && !ownClick(widget));
		}
		default: break;
		}
		return false;
	}

private:
	[[nodiscard]] bool active() const {
		return click || hold || touch;
	}
	[[nodiscard]] bool ownClick(QWidget *widget) const {
		return qobject_cast<QAbstractButton*>(widget)
			|| qobject_cast<QLineEdit*>(widget);
	}
	bool fire(const QString &kind, QJsonObject data = {}) {
		data.insert(u"id"_q, double(_id));
		data.insert(u"kind"_q, kind);
		return Exd::Plugins::Call(u"view_event"_q, data).toBool();
	}
	bool sendTouch(int action, QMouseEvent *event) {
		const auto global = event->globalPosition();
		return fire(u"touch"_q, {
			{ u"action"_q, action },
			{ u"x"_q, event->position().x() },
			{ u"y"_q, event->position().y() },
			{ u"raw_x"_q, global.x() },
			{ u"raw_y"_q, global.y() },
		});
	}

	const int64 _id = 0;
	QTimer _hold;
	bool _pressed = false;
	bool _held = false;
	bool _layoutQueued = false;

};

[[nodiscard]] ViewFilter *FilterFor(QWidget *widget, int64 id) {
	const auto found = widget->findChildren<QObject*>(
		u"exdFilter"_q,
		Qt::FindDirectChildrenOnly);
	for (const auto object : found) {
		if (const auto filter = dynamic_cast<ViewFilter*>(object)) {
			return filter;
		}
	}
	const auto result = new ViewFilter(widget, id);
	result->setObjectName(u"exdFilter"_q);
	return result;
}

[[nodiscard]] QColor FromArgb(int64 value) {
	const auto argb = uint32(int32(value));
	return QColor(
		int((argb >> 16) & 0xFF),
		int((argb >> 8) & 0xFF),
		int(argb & 0xFF),
		int((argb >> 24) & 0xFF));
}

[[nodiscard]] int SheetWidth() {
	return std::clamp(
		WidthPx - int(st::boxPadding.left() + st::boxPadding.right()),
		360,
		840);
}

[[nodiscard]] Qt::Alignment AlignmentFromGravity(int gravity) {
	auto result = Qt::Alignment();
	if (gravity & 0x1) result |= Qt::AlignHCenter;
	if (gravity & 0x2) result |= Qt::AlignLeft;
	if (gravity & 0x4) result |= Qt::AlignRight;
	if (gravity & 0x10) result |= Qt::AlignVCenter;
	if (gravity & 0x20) result |= Qt::AlignTop;
	if (gravity & 0x40) result |= Qt::AlignBottom;
	if (gravity & 0x200) result |= Qt::AlignRight;
	if (!result) result = Qt::AlignLeft | Qt::AlignVCenter;
	return result;
}

void ApplySize(QWidget *widget, const QJsonObject &params) {
	const auto w = params.contains(u"w"_q) ? params.value(u"w"_q).toInt() : -2;
	const auto h = params.contains(u"h"_q) ? params.value(u"h"_q).toInt() : -2;
	if (w > 0) {
		widget->setFixedWidth(std::min(w, SheetWidth()));
	} else if (w == -1) {
		widget->setSizePolicy(QSizePolicy::Expanding, widget->sizePolicy().verticalPolicy());
	}
	if (h > 0) {
		widget->setFixedHeight(h);
	} else if (h == -1) {
		widget->setSizePolicy(widget->sizePolicy().horizontalPolicy(), QSizePolicy::Expanding);
	}
}

[[nodiscard]] QString ColorText(int64 value) {
	const auto color = FromArgb(value);
	return u"rgba(%1, %2, %3, %4)"_q
		.arg(color.red())
		.arg(color.green())
		.arg(color.blue())
		.arg(color.alpha());
}

[[nodiscard]] QString GradientText(const QJsonObject &data) {
	const auto colors = data.value(u"gradient"_q).toArray();
	const auto name = data.value(u"orientation"_q).toString();
	const auto point = (name == u"LEFT_RIGHT"_q)
		? QRect(0, 0, 1, 0)
		: (name == u"RIGHT_LEFT"_q)
		? QRect(1, 0, 0, 0)
		: (name == u"BOTTOM_TOP"_q)
		? QRect(0, 1, 0, 0)
		: (name == u"TL_BR"_q)
		? QRect(0, 0, 1, 1)
		: (name == u"BR_TL"_q)
		? QRect(1, 1, 0, 0)
		: (name == u"TR_BL"_q)
		? QRect(1, 0, 0, 1)
		: (name == u"BL_TR"_q)
		? QRect(0, 1, 1, 0)
		: QRect(0, 0, 0, 1);
	auto result = u"qlineargradient(x1:%1, y1:%2, x2:%3, y2:%4"_q
		.arg(point.x())
		.arg(point.y())
		.arg(point.width())
		.arg(point.height());
	for (auto i = 0; i != colors.size(); ++i) {
		result += u", stop:%1 %2"_q
			.arg((colors.size() > 1) ? (i / double(colors.size() - 1)) : 0.)
			.arg(ColorText(colors[i].toInteger()));
	}
	return result + ')';
}

void RefreshStyle(QWidget *widget) {
	if (widget->objectName().isEmpty()) {
		return;
	}
	const auto data = widget->property("exdBg").toJsonObject();
	const auto color = widget->property("exdColor");
	const auto button = qobject_cast<QPushButton*>(widget) != nullptr;
	auto parts = QStringList();
	if (button) {
		parts << u"border: none; padding: 8px 16px"_q;
	}
	const auto kind = data.value(u"kind"_q).toString();
	if (!data.value(u"gradient"_q).toArray().isEmpty()) {
		parts << u"background: "_q + GradientText(data);
	} else if (data.contains(u"color"_q)) {
		parts << u"background-color: "_q
			+ ColorText(data.value(u"color"_q).toInteger());
	} else if (button && kind.isEmpty()) {
		parts << u"background-color: %1; border-radius: 8px"_q.arg(
			st::activeButtonBg->c.name(QColor::HexArgb));
	}
	const auto radii = data.value(u"radii"_q).toArray();
	if (radii.size() == 4) {
		const auto names = {
			u"top-left"_q,
			u"top-right"_q,
			u"bottom-right"_q,
			u"bottom-left"_q,
		};
		auto i = 0;
		for (const auto &name : names) {
			parts << u"border-%1-radius: %2px"_q.arg(name).arg(
				int(radii[i++].toDouble()));
		}
	} else if (data.value(u"radius"_q).toDouble() > 0.) {
		parts << u"border-radius: %1px"_q.arg(
			int(data.value(u"radius"_q).toDouble()));
	}
	const auto stroke = data.value(u"stroke"_q).toArray();
	if (stroke.size() == 2) {
		parts << u"border: %1px solid %2"_q
			.arg(int(stroke[0].toDouble()))
			.arg(ColorText(stroke[1].toInteger()));
	}
	if (color.isValid()) {
		parts << u"color: "_q + ColorText(color.toLongLong());
	} else if (button) {
		parts << u"color: "_q + st::activeButtonFg->c.name(QColor::HexArgb);
	} else if (qobject_cast<QLabel*>(widget)
		|| qobject_cast<QLineEdit*>(widget)
		|| qobject_cast<QAbstractButton*>(widget)) {
		parts << u"color: "_q + st::windowFg->c.name(QColor::HexArgb);
	}
	widget->setStyleSheet(u"#%1 { %2 }"_q.arg(
		widget->objectName(),
		parts.join(u"; "_q)));
}

void ApplyBackground(QWidget *widget, const QJsonObject &data) {
	widget->setProperty("exdBg", data);
	RefreshStyle(widget);
}

void ApplyFont(QWidget *widget, Fn<void(QFont&)> change) {
	auto font = widget->font();
	change(font);
	widget->setFont(font);
	if (const auto label = dynamic_cast<TextLabel*>(widget)) {
		label->refresh();
	}
}

[[nodiscard]] bool ApplyProp(
		QWidget *widget,
		int64 id,
		const QString &name,
		const QJsonValue &value) {
	const auto label = dynamic_cast<TextLabel*>(widget);
	const auto image = dynamic_cast<ImageLabel*>(widget);
	const auto edit = qobject_cast<QLineEdit*>(widget);
	if (name == u"alpha"_q
		|| name == u"scale_x"_q
		|| name == u"scale_y"_q
		|| name == u"rotation"_q
		|| name == u"blur"_q
		|| name == u"shadow"_q) {
		const auto effect = EffectFor(widget);
		*effect->field(name) = value.toDouble();
		effect->changed();
	} else if (name == u"translation_x"_q) {
		SetTranslation(widget, value.toDouble(), std::nullopt, 0, nullptr);
	} else if (name == u"translation_y"_q) {
		SetTranslation(widget, std::nullopt, value.toDouble(), 0, nullptr);
	} else if (name == u"clickable"_q) {
		if (!qobject_cast<QAbstractButton*>(widget)) {
			FilterFor(widget, id)->click = value.toBool();
			widget->setCursor(value.toBool()
				? Qt::PointingHandCursor
				: Qt::ArrowCursor);
		}
	} else if (name == u"long_clickable"_q) {
		FilterFor(widget, id)->hold = value.toBool();
	} else if (name == u"touchable"_q) {
		FilterFor(widget, id)->touch = value.toBool();
	} else if (name == u"focus_watch"_q) {
		FilterFor(widget, id)->focus = value.toBool();
	} else if (name == u"layout_watch"_q) {
		FilterFor(widget, id)->layout = value.toBool();
	} else if (name == u"editor_watch"_q) {
		FilterFor(widget, id)->keys = value.toBool();
	} else if (name == u"enabled"_q) {
		widget->setEnabled(value.toBool(true));
	} else if (name == u"tooltip"_q) {
		widget->setToolTip(value.toString());
		widget->setAccessibleName(value.toString());
	} else if (name == u"all_caps"_q) {
		widget->setProperty("exdCaps", value.toBool());
		if (label) {
			label->refresh();
		} else {
			ApplyFont(widget, [&](QFont &font) {
				font.setCapitalization(value.toBool()
					? QFont::AllUppercase
					: QFont::MixedCase);
			});
		}
	} else if (name == u"ellipsize"_q) {
		widget->setProperty("exdEllipsize", value.toInt());
		if (label) {
			label->refresh();
			label->updateGeometry();
		}
	} else if (name == u"letter_spacing"_q) {
		ApplyFont(widget, [&](QFont &font) {
			font.setLetterSpacing(
				QFont::PercentageSpacing,
				100. + value.toDouble() * 100.);
		});
	} else if (name == u"italic"_q) {
		ApplyFont(widget, [&](QFont &font) {
			font.setItalic(value.toBool());
		});
	} else if (name == u"underline"_q) {
		ApplyFont(widget, [&](QFont &font) {
			font.setUnderline(value.toBool());
		});
	} else if (name == u"strike"_q) {
		ApplyFont(widget, [&](QFont &font) {
			font.setStrikeOut(value.toBool());
		});
	} else if (name == u"hint_color"_q) {
		auto palette = widget->palette();
		palette.setColor(
			QPalette::PlaceholderText,
			FromArgb(value.toInteger()));
		widget->setPalette(palette);
	} else if (name == u"selectable"_q) {
		if (label) {
			label->setTextInteractionFlags(value.toBool()
				? Qt::TextSelectableByMouse
				: Qt::NoTextInteraction);
		}
	} else if (name == u"min_width"_q) {
		widget->setMinimumWidth(value.toInt());
	} else if (name == u"min_height"_q) {
		widget->setMinimumHeight(value.toInt());
	} else if (name == u"max_width"_q) {
		widget->setMaximumWidth((value.toInt() > 0)
			? value.toInt()
			: QWIDGETSIZE_MAX);
	} else if (name == u"scale_type"_q) {
		if (image) {
			image->setMode(value.toString());
		}
	} else if (name == u"tint"_q) {
		if (image) {
			image->setTint(value.isDouble()
				? std::make_optional(FromArgb(value.toInteger()))
				: std::nullopt);
		}
	} else if (name == u"password"_q) {
		if (edit) {
			edit->setEchoMode(value.toBool()
				? QLineEdit::Password
				: QLineEdit::Normal);
		}
	} else if (name == u"max_length"_q) {
		if (edit) {
			edit->setMaxLength(value.toInt(32767));
		}
	} else if (name == u"selection"_q) {
		const auto range = value.toArray();
		if (edit && range.size() == 2) {
			const auto from = range[0].toInt();
			const auto till = range[1].toInt();
			if (from == till) {
				edit->setCursorPosition(from);
			} else {
				edit->setSelection(from, till - from);
			}
		}
	} else if (name == u"focus"_q) {
		if (value.toBool()) {
			widget->setFocusPolicy(Qt::StrongFocus);
			widget->setFocus();
		} else {
			widget->clearFocus();
		}
	} else {
		return false;
	}
	return true;
}

void ApplyState(QWidget *widget, const QJsonObject &node) {
	const auto id = int64(node.value(u"id"_q).toDouble());
	if (id > 0) {
		[[maybe_unused]] const auto filter = FilterFor(widget, id);
	}
	const auto state = node.value(u"state"_q).toObject();
	for (auto i = state.begin(); i != state.end(); ++i) {
		[[maybe_unused]] const auto known = ApplyProp(
			widget,
			id,
			i.key(),
			i.value());
	}
	const auto visibility = node.value(u"visibility"_q).toInt(0);
	if (visibility != 0) {
		auto policy = widget->sizePolicy();
		policy.setRetainSizeWhenHidden(visibility == 4);
		widget->setSizePolicy(policy);
		widget->hide();
	}
}

[[nodiscard]] QWidget *BuildNode(
	const QJsonObject &node,
	QWidget *parent);

void AddChild(
		const QJsonObject &entry,
		not_null<QBoxLayout*> layout,
		not_null<QWidget*> parent,
		bool frame,
		int index) {
	{
		const auto params = entry.value(u"params"_q).toObject();
		auto child = BuildNode(entry.value(u"view"_q).toObject(), parent);
		if (!child) {
			return;
		}
		ApplySize(child, params);
		const auto gravity = params.value(u"gravity"_q);
		const auto margins = params.value(u"margins"_q).toArray();
		auto wrapped = child;
		if (margins.size() == 4
			&& (margins[0].toInt() || margins[1].toInt()
				|| margins[2].toInt() || margins[3].toInt())) {
			auto holder = new QWidget(parent);
			holder->setProperty("exdHolder", true);
			auto inner = new QVBoxLayout(holder);
			inner->setContentsMargins(
				margins[0].toInt(), margins[1].toInt(),
				margins[2].toInt(), margins[3].toInt());
			inner->setSpacing(0);
			inner->addWidget(child);
			child->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
			ApplySize(holder, params);
			wrapped = holder;
		}
		if (wrapped != child) {
			for (const auto name : { "exdTx", "exdTy" }) {
				if (child->property(name).isValid()) {
					wrapped->setProperty(name, child->property(name));
					child->setProperty(name, QVariant());
				}
			}
			wrapped->show();
		}
		auto stretch = 0;
		const auto weight = params.value(u"weight"_q).toDouble();
		if (!frame && weight > 0.) {
			stretch = std::max(1, int(std::round(weight * 100.)));
			const auto horizontal
				= (layout->direction() == QBoxLayout::LeftToRight)
				|| (layout->direction() == QBoxLayout::RightToLeft);
			const auto policy = wrapped->sizePolicy();
			if (horizontal && params.value(u"w"_q).toInt(-2) == 0) {
				wrapped->setSizePolicy(
					QSizePolicy::Ignored,
					policy.verticalPolicy());
			} else if (!horizontal && params.value(u"h"_q).toInt(-2) == 0) {
				wrapped->setSizePolicy(
					policy.horizontalPolicy(),
					QSizePolicy::Ignored);
			}
		}
		const auto at = (index < 0 || index > layout->count())
			? layout->count()
			: index;
		if (frame && gravity.isDouble()) {
			layout->insertWidget(at, wrapped, 0, AlignmentFromGravity(gravity.toInt()));
		} else if (!frame && parent->property("exdChildGravity").isValid()) {
			layout->insertWidget(at, wrapped, stretch, AlignmentFromGravity(
				parent->property("exdChildGravity").toInt()));
		} else {
			layout->insertWidget(at, wrapped, stretch);
		}
	}
}

void BuildChildren(
		const QJsonObject &node,
		not_null<QBoxLayout*> layout,
		not_null<QWidget*> parent,
		bool frame) {
	if (node.contains(u"child_gravity"_q)) {
		parent->setProperty(
			"exdChildGravity",
			node.value(u"child_gravity"_q).toInt());
	}
	for (const auto &value : node.value(u"children"_q).toArray()) {
		AddChild(value.toObject(), layout, parent, frame, -1);
	}
}

[[nodiscard]] QBoxLayout *MakeLayout(const QJsonObject &node) {
	const auto type = node.value(u"type"_q).toString();
	const auto vertical = (type != u"linearlayout"_q)
		|| (node.value(u"orientation"_q).toInt(0) == 1);
	auto layout = (type == u"framelayout"_q)
		? static_cast<QBoxLayout*>(new FrameBoxLayout())
		: vertical
		? static_cast<QBoxLayout*>(new QVBoxLayout())
		: static_cast<QBoxLayout*>(new QHBoxLayout());
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);
	return layout;
}

void ApplyCommon(QWidget *widget, const QJsonObject &node) {
	Widgets[int64(node.value(u"id"_q).toDouble())] = widget;
	const auto padding = node.value(u"padding"_q).toArray();
	if (padding.size() == 4 && widget->layout()) {
		widget->layout()->setContentsMargins(
			padding[0].toInt(), padding[1].toInt(),
			padding[2].toInt(), padding[3].toInt());
	}
	ApplyBackground(widget, node.value(u"bg"_q).toObject());
	const auto visibility = node.value(u"visibility"_q).toInt(0);
	if (widget->parentWidget()) {
		widget->setVisible(visibility == 0);
	} else if (visibility != 0) {
		widget->hide();
	}
}

[[nodiscard]] QPixmap CanvasPixmap(int64 id) {
	{
		QMutexLocker lock(&CanvasMutex);
		const auto it = Canvases.find(id);
		if (it != Canvases.end()) {
			return QPixmap::fromImage(it->second);
		}
	}
	return QPixmap();
}

[[nodiscard]] QWidget *BuildWidget(
		const QJsonObject &node,
		QWidget *parent) {
	const auto id = int64(node.value(u"id"_q).toDouble());
	const auto type = node.value(u"type"_q).toString();
	LOG(("PluginViews: build type=%1 id=%2 children=%3").arg(
		type).arg(id).arg(node.value(u"children"_q).toArray().size()));
	if (type == u"scrollview"_q) {
		auto area = new Ui::ScrollArea(parent);
		const auto inner = BuildNode(
			node.value(u"children"_q).toArray().at(0)
				.toObject().value(u"view"_q).toObject(),
			nullptr);
		if (inner) {
			area->setWidget(inner);
			area->setWidgetResizable(true);
			inner->setAutoFillBackground(false);
		}
		area->setAutoFillBackground(false);
		area->viewport()->setAutoFillBackground(false);
		area->setFrameShape(QFrame::NoFrame);
		area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
		ApplyCommon(area, node);
		Widgets[id] = area;
		return area;
	}
	if (type == u"textview"_q || type == u"edittext"_q) {
		if (type == u"edittext"_q) {
			auto edit = new QLineEdit(parent);
			edit->setText(node.value(u"text"_q).toString());
			edit->setPlaceholderText(node.value(u"hint"_q).toString());
			edit->setObjectName(u"exd%1"_q.arg(id));
			if (const auto size = node.value(u"size"_q); size.isDouble()) {
				ApplyFont(edit, [&](QFont &font) {
					font.setPixelSize(std::max(size.toInt(), 1));
				});
			}
			if (const auto color = node.value(u"color"_q); color.isDouble()) {
				edit->setProperty("exdColor", color.toInteger());
			}
		QObject::connect(edit, &QLineEdit::textChanged, [=](const QString &text) {
			Exd::Plugins::Call(u"text_changed"_q, QJsonObject{
				{ u"id"_q, double(id) },
				{ u"text"_q, text },
			});
		});
			ApplySize(edit, QJsonObject());
			ApplyBackground(edit, node.value(u"bg"_q).toObject());
			Widgets[id] = edit;
			return edit;
		}
		auto label = new TextLabel(parent);
		label->setObjectName(u"exd%1"_q.arg(id));
		label->setTextFormat(Qt::PlainText);
		const auto single = node.value(u"single_line"_q).toBool(false)
			|| (node.value(u"max_lines"_q).toInt(0) == 1);
		label->setWordWrap(!single);
		auto font = label->font();
		const auto size = node.value(u"size"_q);
		if (size.isDouble()) {
			font.setPixelSize(std::max(size.toInt(), 1));
		}
		font.setBold(node.value(u"bold"_q).toBool(false));
		label->setFont(font);
		label->setSource(node.value(u"text"_q).toString());
		const auto color = node.value(u"color"_q);
		if (color.isDouble()) {
			label->setProperty("exdColor", color.toInteger());
		}
		const auto gravity = node.value(u"gravity"_q);
		if (gravity.isDouble()) {
			label->setAlignment(AlignmentFromGravity(gravity.toInt()));
		}
		const auto padding = node.value(u"padding"_q).toArray();
		if (padding.size() == 4) {
			label->setContentsMargins(
				padding[0].toInt(), padding[1].toInt(),
				padding[2].toInt(), padding[3].toInt());
		}
		ApplySize(label, QJsonObject());
		ApplyBackground(label, node.value(u"bg"_q).toObject());
		Widgets[id] = label;
		return label;
	}
	if (type == u"button"_q) {
		auto button = new QPushButton(node.value(u"text"_q).toString(), parent);
		button->setObjectName(u"exd%1"_q.arg(id));
		button->setCursor(Qt::PointingHandCursor);
		const auto color = node.value(u"color"_q);
		if (color.isDouble()) {
			button->setProperty("exdColor", color.toInteger());
		}
		if (const auto size = node.value(u"size"_q); size.isDouble()) {
			ApplyFont(button, [&](QFont &font) {
				font.setPixelSize(std::max(size.toInt(), 1));
			});
		}
		QObject::connect(button, &QPushButton::clicked, [=] {
			Exd::Plugins::Call(u"view_click"_q, QJsonObject{
				{ u"id"_q, double(id) },
			});
		});
		ApplySize(button, QJsonObject());
		ApplyBackground(button, node.value(u"bg"_q).toObject());
		Widgets[id] = button;
		return button;
	}
	if (type == u"checkbox"_q || type == u"switch"_q) {
		auto box = new QCheckBox(node.value(u"text"_q).toString(), parent);
		box->setChecked(node.value(u"checked"_q).toBool());
		box->setCursor(Qt::PointingHandCursor);
		const auto color = node.value(u"color"_q);
		if (color.isDouble()) {
			box->setProperty("exdColor", color.toInteger());
		}
		box->setObjectName(u"exd%1"_q.arg(id));
		RefreshStyle(box);
		QObject::connect(box, &QCheckBox::toggled, [=](bool checked) {
			Exd::Plugins::Call(u"view_checked"_q, QJsonObject{
				{ u"id"_q, double(id) },
				{ u"checked"_q, checked },
			});
		});
		ApplySize(box, QJsonObject());
		Widgets[id] = box;
		return box;
	}
	if (type == u"seekbar"_q) {
		auto slider = new QSlider(Qt::Horizontal, parent);
		slider->setRange(
			node.value(u"min"_q).toInt(0),
			node.value(u"max"_q).toInt(100));
		slider->setValue(node.value(u"progress"_q).toInt(0));
		QObject::connect(slider, &QSlider::valueChanged, [=](int value) {
			Exd::Plugins::Call(u"view_progress"_q, QJsonObject{
				{ u"id"_q, double(id) },
				{ u"progress"_q, value },
			});
		});
		QObject::connect(slider, &QSlider::sliderPressed, [=] {
			Exd::Plugins::Call(u"view_progress"_q, QJsonObject{
				{ u"id"_q, double(id) },
				{ u"progress"_q, slider->value() },
				{ u"phase"_q, u"start"_q },
			});
		});
		QObject::connect(slider, &QSlider::sliderReleased, [=] {
			Exd::Plugins::Call(u"view_progress"_q, QJsonObject{
				{ u"id"_q, double(id) },
				{ u"progress"_q, slider->value() },
				{ u"phase"_q, u"stop"_q },
			});
		});
		ApplySize(slider, QJsonObject());
		Widgets[id] = slider;
		return slider;
	}
	if (type == u"progressbar"_q) {
		auto bar = new QProgressBar(parent);
		bar->setTextVisible(false);
		bar->setFixedHeight(4);
		if (node.value(u"indeterminate"_q).toBool()) {
			bar->setRange(0, 0);
		} else {
			bar->setRange(node.value(u"min"_q).toInt(0), node.value(u"max"_q).toInt(100));
			bar->setValue(node.value(u"progress"_q).toInt(0));
		}
		bar->setStyleSheet(u"QProgressBar { border: none; border-radius: 2px; background: %1; }"
			" QProgressBar::chunk { border-radius: 2px; background: %2; }"_q.arg(
				st::windowBgOver->c.name(QColor::HexArgb),
				st::windowActiveTextFg->c.name(QColor::HexArgb)));
		ApplySize(bar, QJsonObject());
		Widgets[id] = bar;
		return bar;
	}
	if (type == u"imageview"_q) {
		auto label = new ImageLabel(parent);
		label->setObjectName(u"exd%1"_q.arg(id));
		const auto bitmap = node.value(u"bitmap"_q);
		if (bitmap.isDouble()) {
			label->setSource(CanvasPixmap(int64(bitmap.toDouble())));
		}
		const auto padding = node.value(u"padding"_q).toArray();
		if (padding.size() == 4) {
			label->setContentsMargins(
				padding[0].toInt(), padding[1].toInt(),
				padding[2].toInt(), padding[3].toInt());
		}
		ApplySize(label, QJsonObject());
		ApplyBackground(label, node.value(u"bg"_q).toObject());
		Widgets[id] = label;
		return label;
	}
	auto widget = new QWidget(parent);
	widget->setObjectName(u"exd%1"_q.arg(id));
	widget->setAttribute(Qt::WA_StyledBackground);
	auto layout = MakeLayout(node);
	const auto frame = type == u"framelayout"_q;
	widget->setProperty("exdFrame", frame);
	widget->setProperty(
		"exdVertical",
		(type != u"linearlayout"_q)
			|| (node.value(u"orientation"_q).toInt(0) == 1));
	BuildChildren(node, layout, widget, frame);
	widget->setLayout(layout);
	ApplyCommon(widget, node);
	Widgets[id] = widget;
	return widget;
}

[[nodiscard]] QWidget *BuildNode(
		const QJsonObject &node,
		QWidget *parent) {
	const auto result = BuildWidget(node, parent);
	if (result) {
		ApplyState(result, node);
	}
	return result;
}

void RebuildChildren(QWidget *widget, const QJsonObject &payload) {
	const auto children = payload.value(u"children"_q).toArray();
	for (const auto &value : children) {
		const auto view = value.toObject().value(u"view"_q).toObject();
		const auto id = int64(view.value(u"id"_q).toDouble());
		const auto it = Widgets.find(id);
		if (it != Widgets.end() && it->second) {
			it->second->deleteLater();
			Widgets.erase(it);
		}
	}
	const auto padding = widget->layout()
		? widget->layout()->contentsMargins()
		: QMargins();
	delete widget->layout();
	const auto leftovers = widget->findChildren<QWidget*>(
		QString(),
		Qt::FindDirectChildrenOnly);
	for (auto child : leftovers) {
		child->deleteLater();
	}
	const auto frame = widget->property("exdFrame").toBool();
	const auto vertical = !widget->property("exdVertical").isValid()
		|| widget->property("exdVertical").toBool();
	auto layout = frame
		? static_cast<QBoxLayout*>(new FrameBoxLayout())
		: vertical
		? static_cast<QBoxLayout*>(new QVBoxLayout())
		: static_cast<QBoxLayout*>(new QHBoxLayout());
	layout->setContentsMargins(padding);
	layout->setSpacing(0);
	BuildChildren(payload, layout, widget, frame);
	widget->setLayout(layout);
}

void RunAnimation(QWidget *widget, const QJsonObject &op) {
	auto group = new QParallelAnimationGroup(widget);
	group->setObjectName(u"exdAnimation"_q);
	const auto duration = int(op.value(u"duration"_q).toInt());
	const auto names = {
		u"alpha"_q, u"scale_x"_q, u"scale_y"_q, u"rotation"_q,
	};
	for (const auto &name : names) {
		const auto value = op.value(name);
		if (!value.isDouble()) {
			continue;
		}
		const auto effect = EffectFor(widget);
		const auto field = QString(name);
		auto change = new QVariantAnimation(group);
		change->setDuration(duration);
		change->setStartValue(*effect->field(field));
		change->setEndValue(value.toDouble());
		change->setEasingCurve(QEasingCurve(QEasingCurve::OutQuad));
		QObject::connect(
			change,
			&QVariantAnimation::valueChanged,
			effect,
			[=](const QVariant &now) {
				*effect->field(field) = now.toDouble();
				effect->changed();
			});
		group->addAnimation(change);
	}
	const auto tx = op.value(u"tx"_q);
	const auto ty = op.value(u"ty"_q);
	if (tx.isDouble() || ty.isDouble()) {
		SetTranslation(
			widget,
			tx.isDouble() ? std::make_optional(tx.toDouble()) : std::nullopt,
			ty.isDouble() ? std::make_optional(ty.toDouble()) : std::nullopt,
			duration,
			group);
	}
	group->start(QAbstractAnimation::DeleteWhenStopped);
}

void ApplyUpdate(const QJsonObject &payload) {
	const auto id = int64(payload.value(u"id"_q).toDouble());
	LOG(("PluginViews: op=%1 id=%2").arg(
		payload.value(u"op"_q).toString()).arg(id));
	const auto op = payload.value(u"op"_q).toString();
	if (op == u"add_view"_q) {
		const auto parentIt = Widgets.find(
			int64(payload.value(u"parent"_q).toDouble()));
		if (parentIt == Widgets.end() || !parentIt->second) {
			return;
		}
		const auto parentWidget = parentIt->second;
		if (auto layout = qobject_cast<QBoxLayout*>(parentWidget->layout())) {
			AddChild(
				payload,
				layout,
				parentWidget,
				parentWidget->property("exdFrame").toBool(),
				payload.value(u"index"_q).toInt(layout->count()));
			layout->activate();
		}
		return;
	}
	auto it = Widgets.find(id);
	if (it == Widgets.end() || !it->second) {
		return;
	}
	auto widget = it->second;
	if (op == u"checked"_q) {
		if (const auto box = qobject_cast<QCheckBox*>(widget.data())) {
			const auto blocker = QSignalBlocker(box);
			box->setChecked(payload.value(u"value"_q).toBool());
		}
		return;
	} else if (op == u"progress"_q || op == u"max"_q || op == u"min"_q
		|| op == u"indeterminate"_q) {
		const auto value = payload.value(u"value"_q).toInt();
		if (const auto slider = qobject_cast<QSlider*>(widget.data())) {
			const auto blocker = QSignalBlocker(slider);
			if (op == u"progress"_q) {
				slider->setValue(value);
			} else if (op == u"max"_q) {
				slider->setMaximum(value);
			} else if (op == u"min"_q) {
				slider->setMinimum(value);
			}
		} else if (const auto bar = qobject_cast<QProgressBar*>(widget.data())) {
			if (op == u"progress"_q) {
				bar->setValue(value);
			} else if (op == u"max"_q) {
				bar->setMaximum(value);
			} else if (op == u"min"_q) {
				bar->setMinimum(value);
			} else {
				bar->setRange(0, payload.value(u"value"_q).toBool() ? 0 : 100);
			}
		}
		return;
	}
	if (ApplyProp(widget, id, op, payload.value(u"value"_q))) {
		return;
	}
	if (op == u"visibility"_q) {
		const auto value = payload.value(u"value"_q).toInt();
		auto policy = widget->sizePolicy();
		policy.setRetainSizeWhenHidden(value == 4);
		widget->setSizePolicy(policy);
		widget->setVisible(value == 0);
	} else if (op == u"child_gravity"_q) {
		if (auto layout = widget->layout()) {
			const auto alignment = AlignmentFromGravity(
				payload.value(u"value"_q).toInt());
			for (auto i = 0; i != layout->count(); ++i) {
				layout->itemAt(i)->setAlignment(alignment);
			}
		}
	} else if (op == u"params"_q) {
		ApplySize(widget, payload);
		if (auto layout = widget->layout()) {
			const auto gravity = payload.value(u"gravity"_q);
			if (gravity.isDouble() && layout->count()) {
				layout->itemAt(0)->setAlignment(
					AlignmentFromGravity(gravity.toInt()));
			}
		}
	} else if (op == u"text"_q) {
		if (const auto label = dynamic_cast<TextLabel*>(widget.data())) {
			label->setSource(payload.value(u"value"_q).toString());
		} else if (auto edit = qobject_cast<QLineEdit*>(widget)) {
			edit->setText(payload.value(u"value"_q).toString());
		} else if (auto button = qobject_cast<QAbstractButton*>(widget)) {
			button->setText(payload.value(u"value"_q).toString());
		}
	} else if (op == u"color"_q) {
		widget->setProperty("exdColor", payload.value(u"value"_q).toInteger());
		RefreshStyle(widget);
	} else if (op == u"size"_q) {
		ApplyFont(widget, [&](QFont &font) {
			font.setPixelSize(std::max(payload.value(u"value"_q).toInt(), 1));
		});
	} else if (op == u"bold"_q) {
		ApplyFont(widget, [&](QFont &font) {
			font.setBold(payload.value(u"value"_q).toBool());
		});
	} else if (op == u"gravity"_q) {
		if (auto label = qobject_cast<QLabel*>(widget)) {
			label->setAlignment(AlignmentFromGravity(payload.value(u"value"_q).toInt()));
		}
	} else if (op == u"single_line"_q) {
		if (auto label = qobject_cast<QLabel*>(widget)) {
			label->setWordWrap(!payload.value(u"value"_q).toBool());
		}
	} else if (op == u"max_lines"_q) {
		if (auto label = qobject_cast<QLabel*>(widget)) {
			const auto lines = payload.value(u"value"_q).toInt();
			const auto margins = label->contentsMargins();
			label->setWordWrap(lines != 1);
			label->setMaximumHeight((lines > 1)
				? (label->fontMetrics().lineSpacing() * lines
					+ margins.top()
					+ margins.bottom())
				: QWIDGETSIZE_MAX);
		}
	} else if (op == u"hint"_q) {
		if (auto edit = qobject_cast<QLineEdit*>(widget)) {
			edit->setPlaceholderText(payload.value(u"value"_q).toString());
		}
	} else if (op == u"bitmap"_q) {
		if (const auto image = dynamic_cast<ImageLabel*>(widget.data())) {
			image->setSource(CanvasPixmap(
				int64(payload.value(u"value"_q).toDouble())));
		}
	} else if (op == u"bg"_q) {
		ApplyBackground(widget, payload.value(u"value"_q).toObject());
	} else if (op == u"padding"_q) {
		const auto padding = payload.value(u"value"_q).toArray();
		if (padding.size() == 4 && widget->layout()) {
			widget->layout()->setContentsMargins(
				padding[0].toInt(), padding[1].toInt(),
				padding[2].toInt(), padding[3].toInt());
		} else if (padding.size() == 4) {
			widget->setContentsMargins(
				padding[0].toInt(), padding[1].toInt(),
				padding[2].toInt(), padding[3].toInt());
		}
	} else if (op == u"orientation"_q) {
		const auto vertical = payload.value(u"value"_q).toInt(0) == 1;
		const auto old = widget->layout();
		const auto padding = old ? old->contentsMargins() : QMargins();
		auto items = std::vector<QPair<QWidget*, QMargins>>();
		if (old) {
			for (auto i = 0; i != old->count(); ++i) {
				const auto item = old->takeAt(0);
				if (item->widget()) {
					items.emplace_back(item->widget(), item->widget()->contentsMargins());
				}
			}
			delete old;
		}
		widget->setProperty("exdVertical", vertical);
		auto layout = widget->property("exdFrame").toBool()
			? static_cast<QBoxLayout*>(new FrameBoxLayout(widget))
			: vertical
			? static_cast<QBoxLayout*>(new QVBoxLayout(widget))
			: static_cast<QBoxLayout*>(new QHBoxLayout(widget));
		layout->setContentsMargins(padding);
		layout->setSpacing(0);
		for (auto &[child, margins] : items) {
			layout->addWidget(child);
		}
		widget->setLayout(layout);
	} else if (op == u"children"_q) {
		RebuildChildren(widget, payload);
	} else if (op == u"animate"_q) {
		RunAnimation(widget, payload);
	} else if (op == u"animate_cancel"_q) {
		const auto groups = widget->findChildren<QParallelAnimationGroup*>(
			u"exdAnimation"_q,
			Qt::FindDirectChildrenOnly);
		for (const auto group : groups) {
			group->stop();
		}
	} else if (op == u"bring_to_front"_q) {
		widget->raise();
	} else if (op == u"scroll_to"_q) {
		if (auto area = qobject_cast<QScrollArea*>(widget)) {
			area->verticalScrollBar()->setValue(payload.value(u"y"_q).toInt());
		}
	}
}

void EnsureMetrics() {
	QMutexLocker lock(&MetricsMutex);
	if (DpScale > 0.) {
		return;
	}
	const auto window = Core::App().activePrimaryWindow();
	const auto screen = QGuiApplication::primaryScreen();
	const auto size = screen ? screen->availableSize() : QSize(1080, 1920);
	const auto usable = window ? window->widget()->size() : size;
	DpScale = style::ConvertScale(100) / 100.;
	WidthPx = std::min(usable.width(), size.width());
	HeightPx = std::min(usable.height(), size.height());
}

void PaintOps(QPainter &p, const QJsonArray &ops) {
	for (const auto &value : ops) {
		const auto op = value.toObject();
		const auto paint = op.value(u"paint"_q).toObject();
		const auto color = FromArgb(paint.value(u"color"_q).toInteger(0xFF000000));
		const auto style = paint.value(u"style"_q).toInt(0);
		QPen pen(color);
		if (style == 1) {
			pen.setWidthF(paint.value(u"stroke_width"_q).toDouble(1.));
			p.setPen(pen);
			p.setBrush(Qt::NoBrush);
		} else {
			p.setPen(Qt::NoPen);
			p.setBrush(color);
		}
		const auto name = op.value(u"op"_q).toString();
		if (name == u"blur"_q) {
			if (const auto image = dynamic_cast<QImage*>(p.device())) {
				const auto radius = std::clamp(op.value(u"radius"_q).toInt(8), 1, 64);
				auto blurred = Images::BlurLargeImage(image->copy(), radius);
				p.save();
				p.setCompositionMode(QPainter::CompositionMode_Source);
				p.drawImage(QPoint(), blurred);
				p.restore();
			}
			continue;
		}
		if (name == u"rrect"_q) {
			const auto rect = op.value(u"rect"_q).toArray();
			p.drawRoundedRect(
				QRectF(
					rect[0].toDouble(), rect[1].toDouble(),
					rect[2].toDouble() - rect[0].toDouble(),
					rect[3].toDouble() - rect[1].toDouble()),
				op.value(u"rx"_q).toDouble(),
				op.value(u"ry"_q).toDouble());
		} else if (name == u"rect"_q) {
			const auto rect = op.value(u"rect"_q).toArray();
			p.drawRect(QRectF(
				rect[0].toDouble(), rect[1].toDouble(),
				rect[2].toDouble() - rect[0].toDouble(),
				rect[3].toDouble() - rect[1].toDouble()));
		} else if (name == u"circle"_q) {
			p.drawEllipse(
				QPointF(op.value(u"cx"_q).toDouble(), op.value(u"cy"_q).toDouble()),
				op.value(u"radius"_q).toDouble(),
				op.value(u"radius"_q).toDouble());
		} else if (name == u"line"_q) {
			const auto from = op.value(u"from"_q).toArray();
			const auto to = op.value(u"to"_q).toArray();
			p.drawLine(
				QPointF(from[0].toDouble(), from[1].toDouble()),
				QPointF(to[0].toDouble(), to[1].toDouble()));
		} else if (name == u"arc"_q) {
			const auto rect = op.value(u"rect"_q).toArray();
			p.drawArc(
				QRectF(
					rect[0].toDouble(), rect[1].toDouble(),
					rect[2].toDouble() - rect[0].toDouble(),
					rect[3].toDouble() - rect[1].toDouble()),
				int(op.value(u"start"_q).toDouble() * 16.),
				int(op.value(u"sweep"_q).toDouble() * 16.));
		} else if (name == u"text"_q) {
			auto font = QGuiApplication::font();
			font.setPixelSize(int(paint.value(u"text_size"_q).toDouble(16.)));
			font.setBold(paint.value(u"bold"_q).toBool(false));
			p.setFont(font);
			p.setPen(color);
			const auto text = op.value(u"text"_q).toString();
			const auto x = op.value(u"x"_q).toDouble();
			const auto y = op.value(u"y"_q).toDouble();
			const auto align = paint.value(u"text_align"_q).toInt(0);
			const auto width = QFontMetricsF(font).horizontalAdvance(text);
			auto point = QPointF(x, y);
			if (align == 1) {
				point.setX(x - width / 2.);
			} else if (align == 2) {
				point.setX(x - width);
			}
			p.drawText(point, text);
		} else if (name == u"bitmap"_q) {
			QMutexLocker lock(&CanvasMutex);
			const auto it = Canvases.find(op.value(u"bitmap"_q).toInteger());
			if (it != Canvases.end()) {
				p.drawImage(
					QPointF(op.value(u"x"_q).toDouble(), op.value(u"y"_q).toDouble()),
					it->second);
			}
		}
	}
}

[[nodiscard]] int64 ColorByName(const QString &name) {
	const auto latin = name.toLatin1();
	const auto index = style::internal::GetPaletteIndex(
		QLatin1String(latin.constData(), latin.size()));
	const auto c = (index >= 0)
		? style::main_palette::get()->colorAtIndex(index)->c
		: st::windowFg->c;
	return int64((uint32(c.alpha()) << 24)
		| (uint32(c.red()) << 16)
		| (uint32(c.green()) << 8)
		| uint32(c.blue()));
}

void PlaceOverlay(OverlayEntry &entry) {
	const auto frame = entry.frame.data();
	const auto holder = entry.holder.data();
	if (!frame || !holder || !frame->parentWidget()) {
		return;
	}
	const auto outer = frame->parentWidget()->size();
	const auto width = (entry.width > 0)
		? std::min(entry.width, outer.width())
		: (entry.width == -1)
		? outer.width()
		: std::min(
			outer.width(),
			std::max(holder->naturalWidth(outer.width()), 1));
	holder->resizeToWidth(width);
	const auto height = (entry.height > 0)
		? std::min(entry.height, outer.height())
		: (entry.height == -1)
		? outer.height()
		: std::min(holder->height(), outer.height());
	const auto horizontal = entry.gravity & 0x07;
	const auto vertical = entry.gravity & 0x70;
	const auto left = (horizontal == 0x03)
		? entry.x
		: (horizontal == 0x05)
		? (outer.width() - width - entry.x)
		: ((outer.width() - width) / 2 + entry.x);
	const auto top = (vertical == 0x30)
		? entry.y
		: (vertical == 0x50)
		? (outer.height() - height - entry.y)
		: ((outer.height() - height) / 2 + entry.y);
	frame->setGeometry(
		std::clamp(left, 0, std::max(outer.width() - width, 0)),
		std::clamp(top, 0, std::max(outer.height() - height, 0)),
		width,
		height);
	holder->setGeometry(0, 0, width, std::max(holder->height(), height));
	frame->raise();
}

void ReadOverlayGeometry(OverlayEntry &entry, const QJsonObject &data) {
	entry.x = int(data.value(u"x"_q).toDouble());
	entry.y = int(data.value(u"y"_q).toDouble());
	entry.width = int(data.value(u"width"_q).toDouble(-2));
	entry.height = int(data.value(u"height"_q).toDouble(-2));
	entry.gravity = int(data.value(u"gravity"_q).toDouble());
}

} // namespace

bool FillBox(not_null<Ui::GenericBox*> box, int64 id, const QJsonObject &rootJson) {
	EnsureMetrics();
	auto root = BuildNode(rootJson, nullptr);
	if (!root) {
		return false;
	}
	Sheets[id].root = root;
	auto holder = object_ptr<SheetHolder>(new SheetHolder(box));
	const auto holderRaw = holder.data();
	holderRaw->setContent(root);
	box->addRow(std::move(holder), QMargins());
	Sheets[id].holder = holderRaw;
	Sheets[id].close = crl::guard(holderRaw, [=] {
		box->closeBox();
	});
	QObject::connect(holderRaw, &QObject::destroyed, [=] {
		Exd::Plugins::Call(u"event"_q, QJsonObject{
			{ u"type"_q, u"sheet_closed"_q },
			{ u"id"_q, double(id) },
		});
		Sheets.erase(id);
	});
	return true;
}

void ShowOverlay(const QString &payload) {
	const auto data = QJsonDocument::fromJson(payload.toUtf8()).object();
	const auto id = int64(data.value(u"id"_q).toDouble());
	const auto rootJson = data.value(u"root"_q).toObject();
	const auto plugin = Exd::CrashLog::CurrentPluginId();
	crl::on_main([=] {
		const auto controller = ActiveController();
		if (!controller) {
			return;
		}
		const auto body = controller->widget()->bodyWidget();
		if (!body) {
			return;
		}
		EnsureMetrics();
		Exd::CrashLog::EnterPluginUi(plugin);
		auto root = BuildNode(rootJson, nullptr);
		if (!root) {
			Exd::CrashLog::LeavePluginUi();
			return;
		}
		if (const auto old = Overlays.find(id); old != Overlays.end()) {
			delete old->second.frame.data();
			Overlays.erase(old);
		}
		const auto frame = Ui::CreateChild<Ui::RpWidget>(body);
		const auto holder = Ui::CreateChild<SheetHolder>(frame);
		holder->setContent(root);
		auto &entry = Overlays[id];
		entry.frame = frame;
		entry.holder = holder;
		ReadOverlayGeometry(entry, data);
		body->sizeValue() | rpl::on_next([=] {
			if (const auto i = Overlays.find(id); i != Overlays.end()) {
				PlaceOverlay(i->second);
			}
		}, frame->lifetime());
		QObject::connect(frame, &QObject::destroyed, [=] {
			Exd::CrashLog::LeavePluginUi();
			Overlays.erase(id);
			Exd::Plugins::Call(u"event"_q, QJsonObject{
				{ u"type"_q, u"sheet_closed"_q },
				{ u"id"_q, double(id) },
			});
		});
		frame->show();
		holder->show();
		PlaceOverlay(entry);
	});
}

void UpdateOverlay(const QString &payload) {
	const auto data = QJsonDocument::fromJson(payload.toUtf8()).object();
	const auto id = int64(data.value(u"id"_q).toDouble());
	crl::on_main([=] {
		if (const auto i = Overlays.find(id); i != Overlays.end()) {
			ReadOverlayGeometry(i->second, data);
			PlaceOverlay(i->second);
		}
	});
}

void RemoveOverlay(int64 id) {
	crl::on_main([=] {
		if (const auto i = Overlays.find(id); i != Overlays.end()) {
			delete i->second.frame.data();
		}
	});
}

void ShowSheet(const QString &payload) {
	const auto data = QJsonDocument::fromJson(payload.toUtf8()).object();
	const auto id = int64(data.value(u"id"_q).toDouble());
	const auto rootJson = data.value(u"root"_q).toObject();
	const auto title = data.value(u"title"_q).toString();
	const auto owner = data.value(u"plugin"_q).toString();
	const auto plugin = owner.isEmpty()
		? Exd::CrashLog::CurrentPluginId()
		: owner;
	crl::on_main([=] {
		const auto controller = ActiveController();
		if (!controller) {
			return;
		}
		EnsureMetrics();
		Exd::CrashLog::EnterPluginUi(plugin);
		auto root = BuildNode(rootJson, nullptr);
		if (!root) {
			Exd::CrashLog::LeavePluginUi();
			return;
		}
		Sheets[id].root = root;
		const auto width = SheetWidth();
		controller->show(Box([=](not_null<Ui::GenericBox*> box) {
			box->setNoContentMargin(true);
			box->setWidth(width);
			if (!title.isEmpty()) {
				box->setTitle(rpl::single(title));
			}
			auto holder = object_ptr<SheetHolder>(new SheetHolder(box));
			const auto holderRaw = holder.data();
			holderRaw->setContent(root);
			box->addRow(std::move(holder), QMargins());
			Sheets[id].holder = holderRaw;
			Sheets[id].close = crl::guard(holderRaw, [=] {
				box->closeBox();
			});
			QObject::connect(holderRaw, &QObject::destroyed, [=] {
				Exd::CrashLog::LeavePluginUi();
				LOG(("PluginViews: sheet holder destroyed id=%1").arg(id));
				Exd::Plugins::Call(u"event"_q, QJsonObject{
					{ u"type"_q, u"sheet_closed"_q },
					{ u"id"_q, double(id) },
				});
				Sheets.erase(id);
			});
			for (const auto delay : { 100, 1000, 4000 }) {
				QTimer::singleShot(delay, crl::guard(holderRaw, [=] {
					LOG(("PluginViews: sheet check id=%1 delay=%2"
						" holder=%3x%4 pos=%5,%6 visible=%7 root=%8x%9"
						" window=%10x%11").arg(
							id
						).arg(delay
						).arg(holderRaw->width()
						).arg(holderRaw->height()
						).arg(holderRaw->x()
						).arg(holderRaw->y()
						).arg(holderRaw->isVisible()
						).arg(root->width()
						).arg(root->height()
						).arg(holderRaw->window()->width()
						).arg(holderRaw->window()->height()));
				}));
			}
		}));
	});
}

void Update(const QString &payload) {
	const auto data = QJsonDocument::fromJson(payload.toUtf8()).object();
	crl::on_main([=] {
		ApplyUpdate(data);
		for (auto &pair : Sheets) {
			if (pair.second.holder && pair.second.root) {
				pair.second.holder->remeasure();
			}
		}
		for (auto &pair : Overlays) {
			PlaceOverlay(pair.second);
		}
	});
}

void DismissSheet(int64 id) {
	crl::on_main([=] {
		const auto it = Sheets.find(id);
		if (it != Sheets.end() && it->second.close) {
			it->second.close();
		}
		Sheets.erase(id);
	});
}

void RenderCanvas(int64 id, int width, int height, const QString &ops) {
	if (width <= 0 || height <= 0 || width > 8192 || height > 8192) {
		return;
	}
	auto image = QImage(width, height, QImage::Format_ARGB32_Premultiplied);
	image.fill(Qt::transparent);
	{
		QPainter p(&image);
		p.setRenderHint(QPainter::Antialiasing);
		PaintOps(p, QJsonDocument::fromJson(ops.toUtf8()).array());
	}
	QMutexLocker lock(&CanvasMutex);
	Canvases[id] = std::move(image);
	if (Canvases.size() > 128) {
		Canvases.erase(Canvases.begin());
	}
}

double MeasureText(const QString &text, int sizePx, bool bold) {
	auto font = QGuiApplication::font();
	font.setPixelSize(std::max(1, sizePx));
	font.setBold(bold);
	return QFontMetricsF(font).horizontalAdvance(text);
}

QString UiMetrics() {
	EnsureMetrics();
	QJsonObject data;
	{
		QMutexLocker lock(&MetricsMutex);
		data = QJsonObject{
			{ u"dp"_q, DpScale },
			{ u"width"_q, SheetWidth() },
			{ u"height"_q, HeightPx },
		};
	}
	return QJsonDocument(data).toJson(QJsonDocument::Compact);
}

QString ViewGeometry(int64 id) {
	QMutexLocker lock(&GeometryMutex);
	const auto i = Geometries.find(id);
	if (i == Geometries.end()) {
		return QString();
	}
	auto values = QStringList();
	for (const auto value : i->second) {
		values.push_back(QString::number(value));
	}
	return values.join(',');
}

int64 ThemeColor(const QString &name) {
	return ColorByName(name);
}

} // namespace Exd::Views
