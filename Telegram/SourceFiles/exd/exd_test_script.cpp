#include "exd/exd_icon_packs_ui.h"
#include "exd/exd_plugins_ui.h"
#include "exd/exd_test_script.h"
#include "exd/exd_wide_settings.h"

#include "api/api_common.h"
#include "base/call_delayed.h"
#include "boxes/send_files_box.h"
#include "core/application.h"
#include "core/click_handler_types.h"
#include "core/core_settings.h"
#include "data/data_chat_filters.h"
#include "data/data_document.h"
#include "data/data_media_types.h"
#include "data/data_peer.h"
#include "data/data_photo.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "history/history.h"
#include "history/history_item.h"
#include "history/view/history_view_element.h"
#include "main/main_session.h"
#include "media/audio/media_audio.h"
#include "menu/menu_send.h"
#include "settings.h"
#include "storage/storage_media_prepare.h"
#include "ui/toast/toast.h"
#include "ui/widgets/elastic_scroll.h"
#include "ui/widgets/fields/input_field.h"
#include "ui/widgets/scroll_area.h"
#include "styles/style_boxes.h"
#include "styles/style_chat.h"
#include "mainwindow.h"
#include "window/window_session_controller.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QPointer>
#include <QtGui/QMouseEvent>
#include <QtGui/QWheelEvent>
#include <QtWidgets/QApplication>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QTextEdit>

namespace Exd::TestScript {
namespace {

[[nodiscard]] QString Folder() {
	const auto result = cWorkingDir() + u"tdata/exd_test/"_q;
	QDir().mkpath(result);
	return result;
}

void Report(const QString &text) {
	auto file = QFile(Folder() + u"do.log"_q);
	if (file.open(QIODevice::Append)) {
		file.write(text.toUtf8() + '\n');
	}
}

[[nodiscard]] std::vector<QWidget*> Tops() {
	auto result = std::vector<QWidget*>();
	for (const auto widget : QApplication::topLevelWidgets()) {
		if (widget->isVisible() && widget->width() > 40) {
			result.push_back(widget);
		}
	}
	return result;
}

[[nodiscard]] QWidget *Top(const QString &title) {
	auto result = (QWidget*)nullptr;
	for (const auto widget : Tops()) {
		if (title.isEmpty()
			? (!result || widget->width() * widget->height()
				> result->width() * result->height())
			: widget->windowTitle().contains(title, Qt::CaseInsensitive)) {
			result = widget;
		}
	}
	return result;
}

void SendMouse(QWidget *target, QPoint global, QEvent::Type type, bool down) {
	const auto button = (type == QEvent::MouseMove)
		? Qt::NoButton
		: Qt::LeftButton;
	auto event = QMouseEvent(
		type,
		QPointF(target->mapFromGlobal(global)),
		QPointF(global),
		button,
		down ? Qt::LeftButton : Qt::NoButton,
		Qt::NoModifier);
	QApplication::sendEvent(target, &event);
}

void Mouse(const QJsonObject &step, bool press) {
	const auto title = step.value(u"top"_q).toString();
	const auto top = (title == u"popup"_q)
		? QApplication::activePopupWidget()
		: Top(title);
	if (!top) {
		Report(u"no window"_q);
		return;
	}
	const auto point = QPoint(
		step.value(u"x"_q).toInt(),
		step.value(u"y"_q).toInt());
	const auto global = top->mapToGlobal(point);
	const auto child = top->childAt(point);
	const auto target = QPointer<QWidget>(child ? child : top);
	Report(u"mouse %1 %2 at %3,%4"_q
		.arg(target->metaObject()->className())
		.arg(target->accessibleName())
		.arg(point.x())
		.arg(point.y()));
	auto enter = QEnterEvent(
		QPointF(target->mapFromGlobal(global)),
		QPointF(global),
		QPointF(global));
	QApplication::sendEvent(target, &enter);
	if (target) {
		SendMouse(target, global, QEvent::MouseMove, false);
	}
	if (press && target) {
		for (auto widget = target.data(); widget; widget = widget->parentWidget()) {
			if (widget->focusPolicy() & Qt::ClickFocus) {
				widget->setFocus(Qt::MouseFocusReason);
				break;
			} else if (widget->isWindow()) {
				break;
			}
		}
		SendMouse(target, global, QEvent::MouseButtonPress, true);
		if (target) {
			SendMouse(target, global, QEvent::MouseButtonRelease, false);
		}
	}
}

void Type(const QString &text) {
	auto target = QApplication::focusWidget();
	if (!qobject_cast<QTextEdit*>(target)
		&& !qobject_cast<QLineEdit*>(target)
		&& !qobject_cast<QPlainTextEdit*>(target)) {
		auto best = (Ui::InputField*)nullptr;
		if (const auto top = Top(QString())) {
			for (const auto widget : top->findChildren<QWidget*>()) {
				const auto field = dynamic_cast<Ui::InputField*>(widget);
				if (field
					&& field->isVisible()
					&& (!best
						|| field->mapTo(top, QPoint()).y()
							> best->mapTo(top, QPoint()).y())) {
					best = field;
				}
			}
		}
		target = best ? best->rawTextEdit().get() : nullptr;
	}
	if (!target) {
		Report(u"no field"_q);
		return;
	}
	const auto weak = QPointer<QWidget>(target);
	for (const auto ch : text) {
		const auto erase = (ch == '\b');
		auto press = QKeyEvent(
			QEvent::KeyPress,
			erase ? int(Qt::Key_Backspace) : int(ch.toUpper().unicode()),
			Qt::NoModifier,
			erase ? QString() : QString(ch));
		if (weak) {
			QApplication::sendEvent(weak, &press);
		}
	}
}

void Hidden() {
	auto count = 0;
	for (const auto top : Tops()) {
		for (const auto widget : top->findChildren<QWidget*>()) {
			const auto parent = widget->parentWidget();
			if (widget->isWindow()
				|| !widget->isHidden()
				|| widget->testAttribute(Qt::WA_WState_ExplicitShowHide)
				|| !parent
				|| !parent->isVisible()) {
				continue;
			}
			++count;
			Report(u"hidden %1 '%2' %3x%4 at %5,%6 in %7"_q
				.arg(typeid(*widget).name())
				.arg(widget->accessibleName())
				.arg(widget->width())
				.arg(widget->height())
				.arg(widget->x())
				.arg(widget->y())
				.arg(typeid(*parent).name()));
		}
	}
	Report(u"hidden total %1"_q.arg(count));
}

void Media(
		not_null<Window::SessionController*> controller,
		const QString &kind) {
	const auto history = controller->activeChatCurrent().history();
	if (!history) {
		Report(u"no chat"_q);
		return;
	}
	for (const auto &block : history->blocks) {
		for (const auto &view : block->messages) {
			const auto item = view->data();
			const auto media = item->media();
			const auto photo = media ? media->photo() : nullptr;
			const auto document = media ? media->document() : nullptr;
			if (kind == u"photo"_q && photo && !media->webpage()) {
				controller->openPhoto(photo, { item->fullId() });
				return;
			} else if (kind == u"video"_q
				&& document
				&& document->isVideoFile()) {
				controller->openDocument(document, true, { item->fullId() });
				return;
			}
		}
	}
	Report(u"no media "_q + kind);
}

void Grabs(const QString &prefix) {
	auto index = 0;
	for (const auto top : Tops()) {
		const auto name = prefix + QString::number(index++);
		top->grab().save(Folder() + name + u".png"_q);
		Report(u"grab %1 %2x%3 '%4'"_q
			.arg(name)
			.arg(top->width())
			.arg(top->height())
			.arg(top->windowTitle()));
	}
}

void Step(
		not_null<Window::SessionController*> controller,
		const QJsonObject &step) {
	const auto op = step.value(u"op"_q).toString();
	const auto text = step.value(u"text"_q).toString();
	if (op == u"click"_q || op == u"move"_q) {
		Mouse(step, op == u"click"_q);
	} else if (op == u"type"_q) {
		Type(text);
	} else if (op == u"key"_q) {
		if (const auto target = QApplication::focusWidget()) {
			const auto key = step.value(u"key"_q).toInt();
			const auto modifiers = Qt::KeyboardModifiers(
				step.value(u"mod"_q).toInt());
			auto press = QKeyEvent(QEvent::KeyPress, key, modifiers);
			QApplication::sendEvent(target, &press);
		}
	} else if (op == u"settings_intro"_q) {
		WideSettings::ShowIntro(controller, [=] { Report(u"intro done"_q); });
	} else if (op == u"icon_editor"_q) {
		IconPacks::ShowEditor(controller, text);
	} else if (op == u"scroll"_q) {
		if (const auto top = Top(QString())) {
			auto widget = top->childAt(QPoint(
				step.value(u"x"_q).toInt(),
				step.value(u"y"_q).toInt()));
			const auto value = step.value(u"delta"_q).toInt();
			for (; widget; widget = widget->parentWidget()) {
				if (const auto a = dynamic_cast<Ui::ScrollArea*>(widget)) {
					a->scrollToY(value);
					break;
				} else if (const auto b
					= dynamic_cast<Ui::ElasticScroll*>(widget)) {
					b->scrollToY(value);
					break;
				}
			}
		}
	} else if (op == u"kpm"_q) {
		Plugins::ShowKpmCollection(controller, text);
	} else if (op == u"icons"_q) {
		IconPacks::ShowInstallBox(controller, text);
	} else if (op == u"hidden"_q) {
		Hidden();
	} else if (op == u"files"_q) {
		const auto history = controller->activeChatCurrent().history();
		if (!history) {
			Report(u"no chat"_q);
			return;
		}
		controller->show(Box<SendFilesBox>(
			controller,
			Storage::PrepareMediaList(
				text.split(';'),
				st::sendMediaPreviewSize,
				controller->session().premium()),
			TextWithTags(),
			history->peer,
			Api::SendType::Normal,
			SendMenu::Details()));
	} else if (op == u"tags"_q) {
		auto &filters = controller->session().data().chatsFilters();
		auto list = QVector<MTPDialogFilter>();
		auto index = 0;
		for (const auto &filter : filters.list()) {
			if (filter.id()) {
				list.push_back(filter.withColorIndex(
					uint8(index++ % 7)).tl());
			}
		}
		filters.setPreloaded(list, text != u"off"_q);
		Report(u"tags %1"_q.arg(list.size()));
	} else if (op == u"media"_q) {
		Media(controller, text);
	} else if (op == u"grabs"_q) {
		Grabs(text);
	} else if (op == u"link"_q) {
		Core::App().openLocalUrl(text, QVariant::fromValue(ClickHandlerContext{
			.sessionWindow = base::make_weak(controller),
		}));
	} else if (op == u"info"_q || op == u"chat"_q) {
		const auto id = PeerId(PeerIdHelper(
			step.value(u"peer"_q).toString().toULongLong()));
		if (const auto peer = controller->session().data().peerLoaded(id)) {
			if (op == u"info"_q) {
				controller->showPeerInfo(peer);
			} else {
				controller->showPeerHistory(peer);
			}
		} else {
			Report(u"no peer"_q);
		}
	} else if (op == u"peers"_q) {
		controller->session().data().enumerateUsers([&](
				not_null<UserData*> user) {
			if (user->isBot()) {
				Report(u"bot %1 %2"_q.arg(user->id.value).arg(user->name()));
			}
		});
	} else if (op == u"wheel"_q) {
		if (const auto top = Top(step.value(u"top"_q).toString())) {
			const auto point = QPoint(
				step.value(u"x"_q).toInt(),
				step.value(u"y"_q).toInt());
			const auto child = top->childAt(point);
			const auto target = child ? child : top;
			const auto global = top->mapToGlobal(point);
			auto event = QWheelEvent(
				QPointF(target->mapFromGlobal(global)),
				QPointF(global),
				QPoint(0, step.value(u"delta"_q).toInt()),
				QPoint(0, step.value(u"delta"_q).toInt()),
				Qt::NoButton,
				Qt::NoModifier,
				Qt::NoScrollPhase,
				false);
			QApplication::sendEvent(target, &event);
		}
	} else if (op == u"toast"_q) {
		const auto window = controller->widget();
		for (const auto widget : window->findChildren<QWidget*>()) {
			if (widget->isVisible()
				&& widget->property("exdBottomInset").toInt() > 0) {
				Ui::Toast::Show(widget, Ui::Toast::Config{
					.text = { text },
					.st = &st::historyPremiumToast,
					.attach = RectPart::Bottom,
					.duration = crl::time(4000),
				});
				Report(u"toast"_q);
				return;
			}
		}
		Report(u"no scroll"_q);
	} else if (op == u"volume"_q) {
		auto &settings = Core::App().settings();
		const auto value = step.value(u"x"_q).toDouble();
		Report(u"volume %1 %2"_q
			.arg(settings.videoVolume())
			.arg(settings.songVolume()));
		settings.setVideoVolume(value);
		settings.setSongVolume(value);
		Media::Player::mixer()->setVideoVolume(value);
		Media::Player::mixer()->setSongVolume(value);
	} else if (op == u"log"_q) {
		Report(text);
	}
}

void Next(
		not_null<Window::SessionController*> controller,
		QJsonArray steps,
		int index) {
	if (index >= steps.size()) {
		Report(u"done"_q);
		return;
	}
	const auto step = steps[index].toObject();
	Step(controller, step);
	base::call_delayed(
		step.value(u"wait"_q).toInt(500),
		controller,
		[=] { Next(controller, steps, index + 1); });
}

} // namespace

void Run(not_null<Window::SessionController*> controller) {
	auto file = QFile(Folder() + u"do.json"_q);
	if (!file.open(QIODevice::ReadOnly)) {
		return;
	}
	QFile::remove(Folder() + u"do.log"_q);
	Next(controller, QJsonDocument::fromJson(file.readAll()).array(), 0);
}

} // namespace Exd::TestScript
