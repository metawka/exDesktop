#pragma once

namespace Window {
class SessionController;
} // namespace Window

namespace Exd {

struct AiChatMessage {
	bool user = false;
	bool error = false;
	QString text;
	TimeId date = 0;
};

void ShowAiChat(not_null<Window::SessionController*> controller);
[[nodiscard]] std::vector<AiChatMessage> AiChatHistory(const QString &topic);
[[nodiscard]] QString AiChatPartial(const QString &topic);
[[nodiscard]] bool AiChatWaiting(const QString &topic);
[[nodiscard]] QString AiChatModel();
[[nodiscard]] rpl::producer<QString> AiChatUpdates();
void AiChatClear(const QString &topic);
bool AiChatSend(
	not_null<Window::SessionController*> controller,
	const QString &topic,
	const QString &text);
void ShowKeyBox(not_null<Window::SessionController*> controller);

[[nodiscard]] bool CanTranscribe();
void Transcribe(
	const QByteArray &data,
	const QString &mime,
	Fn<void(QString text, bool ok)> done);

} // namespace Exd
