#include "exd/exd_functions.h"

#include "exd/exd_plugins.h"
#include "exd/exd_widgets.h"
#include "data/data_channel.h"
#include "data/data_chat.h"
#include "data/data_peer.h"
#include "data/data_user.h"
#include "history/history.h"
#include "history/history_item.h"
#include "history/view/history_view_element.h"
#include "history/view/history_view_message.h"
#include "history/view/history_view_service_message.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>
#include <QtCore/QThread>
#include <QtWidgets/QApplication>
#include <QtWidgets/QWidget>


#if defined Q_OS_WIN && defined _M_X64
#define EXD_FUNCTIONS_SUPPORTED
#include <private/qwidget_p.h>
#include <windows.h>
#include <dbghelp.h>
#endif // Q_OS_WIN && _M_X64

namespace Exd::Functions {
namespace {

[[nodiscard]] QJsonObject Fail(const QString &text) {
	return { { u"error"_q, text } };
}

#ifdef EXD_FUNCTIONS_SUPPORTED

constexpr auto kStackSlots = 12;
constexpr auto kMaxStolen = 32;

struct Context {
	uint64 regs[4] = {};
	double floats[8] = {};
	uint64 hook = 0;
	uint64 stack = 0;
	uint64 original = 0;
	uint64 result = 0;
	double resultFloat[2] = {};
};

struct Listener {
	QString owner;
	int64 token = 0;
	bool before = false;
	bool after = false;
	bool replace = false;
};

enum class ValueKind {
	Void,
	Int,
	Bool,
	Float,
	String,
	Object,
};

struct ValueType {
	ValueKind kind = ValueKind::Object;
	int size = 8;
	bool isSigned = true;
	bool reference = false;
	bool constant = false;
	bool wrapped = false;
	QString name;
};

struct Signature {
	QString name;
	QString text;
	bool member = false;
	bool hiddenResult = false;
	ValueType result;
	std::vector<ValueType> args;
};

struct Hook {
	uint32 rva = 0;
	Signature signature;
	std::vector<Listener> listeners;
	uchar *target = nullptr;
	uchar *trampoline = nullptr;
	uchar *entry = nullptr;
	QByteArray stolen;
	int depth = 0;
	std::vector<std::unique_ptr<QString>> strings;
	bool skipped = false;
};

struct Symbol {
	uint32 rva = 0;
	QByteArray decorated;
};

base::flat_map<uint32, std::unique_ptr<Hook>> Hooks;
QByteArray SymbolsData;
std::vector<uint32> SymbolLines;
bool SymbolsReady = false;
uchar *Memory = nullptr;
int MemoryUsed = 0;
constexpr auto kMemorySize = 1024 * 1024;
uchar *Common = nullptr;

// Decoder

struct Instruction {
	int length = 0;
	int relative = -1;
	int relativeSize = 0;
	bool ends = false;
};

[[nodiscard]] Instruction Decode(const uchar *code) {
	auto at = code;
	auto operand16 = false;
	auto rexW = false;
	while (*at == 0x66 || *at == 0xF2 || *at == 0xF3 || *at == 0x2E
		|| *at == 0x36 || *at == 0x3E || *at == 0x26 || *at == 0x64
		|| *at == 0x65 || *at == 0xF0) {
		operand16 = operand16 || (*at == 0x66);
		if (++at - code > 4) {
			return {};
		}
	}
	if ((*at & 0xF0) == 0x40) {
		rexW = (*at & 0x08);
		++at;
	}
	auto result = Instruction();
	auto modrm = false;
	auto immediate = 0;
	auto opcode = int(*at++);
	const auto wide = operand16 ? 2 : 4;
	if (opcode == 0xC5 || opcode == 0xC4) {
		const auto map = (opcode == 0xC4) ? (*at & 0x1F) : 1;
		at += (opcode == 0xC4) ? 2 : 1;
		opcode = *at++;
		modrm = !(map == 1 && opcode == 0x77);
		immediate = (map == 3
			|| (map == 1 && ((opcode >= 0x70 && opcode <= 0x73)
				|| opcode == 0xC2 || (opcode >= 0xC4 && opcode <= 0xC6))))
			? 1
			: 0;
	} else if (opcode == 0x0F) {
		opcode = *at++;
		if (opcode == 0x38) {
			++at;
			modrm = true;
		} else if (opcode == 0x3A) {
			++at;
			modrm = true;
			immediate = 1;
		} else if (opcode >= 0x80 && opcode <= 0x8F) {
			result.relative = int(at - code);
			result.relativeSize = 4;
			at += 4;
		} else if (opcode == 0x05 || opcode == 0x0B || opcode == 0x31
			|| opcode == 0xA2 || (opcode >= 0xC8 && opcode <= 0xCF)
			|| opcode == 0x77) {
			result.ends = (opcode == 0x0B);
		} else {
			modrm = true;
			immediate = ((opcode >= 0x70 && opcode <= 0x73)
				|| opcode == 0xA4 || opcode == 0xAC || opcode == 0xBA
				|| opcode == 0xC2 || (opcode >= 0xC4 && opcode <= 0xC6))
				? 1
				: 0;
		}
	} else if (opcode < 0x40) {
		const auto low = opcode & 7;
		if (low < 4) {
			modrm = true;
		} else if (low == 4) {
			immediate = 1;
		} else if (low == 5) {
			immediate = wide;
		} else {
			return {};
		}
	} else if (opcode >= 0x50 && opcode <= 0x5F) {
	} else if (opcode == 0x63) {
		modrm = true;
	} else if (opcode == 0x68) {
		immediate = wide;
	} else if (opcode == 0x69) {
		modrm = true;
		immediate = wide;
	} else if (opcode == 0x6A) {
		immediate = 1;
	} else if (opcode == 0x6B) {
		modrm = true;
		immediate = 1;
	} else if (opcode >= 0x70 && opcode <= 0x7F) {
		result.relative = int(at - code);
		result.relativeSize = 1;
		++at;
	} else if (opcode == 0x80 || opcode == 0x83) {
		modrm = true;
		immediate = 1;
	} else if (opcode == 0x81) {
		modrm = true;
		immediate = wide;
	} else if (opcode >= 0x84 && opcode <= 0x8F) {
		modrm = true;
	} else if (opcode >= 0x90 && opcode <= 0x99) {
	} else if (opcode == 0xA8) {
		immediate = 1;
	} else if (opcode == 0xA9) {
		immediate = wide;
	} else if ((opcode >= 0xA4 && opcode <= 0xA7)
		|| (opcode >= 0xAA && opcode <= 0xAF)) {
	} else if (opcode >= 0xB0 && opcode <= 0xB7) {
		immediate = 1;
	} else if (opcode >= 0xB8 && opcode <= 0xBF) {
		immediate = rexW ? 8 : wide;
	} else if (opcode == 0xC0 || opcode == 0xC1 || opcode == 0xC6) {
		modrm = true;
		immediate = 1;
	} else if (opcode == 0xC7) {
		modrm = true;
		immediate = wide;
	} else if (opcode == 0xC2) {
		immediate = 2;
		result.ends = true;
	} else if (opcode == 0xC3 || opcode == 0xCC) {
		result.ends = true;
	} else if (opcode >= 0xD0 && opcode <= 0xD3) {
		modrm = true;
	} else if (opcode >= 0xD8 && opcode <= 0xDF) {
		modrm = true;
	} else if (opcode == 0xE8 || opcode == 0xE9) {
		result.relative = int(at - code);
		result.relativeSize = 4;
		result.ends = (opcode == 0xE9);
		at += 4;
	} else if (opcode == 0xEB) {
		result.relative = int(at - code);
		result.relativeSize = 1;
		result.ends = true;
		++at;
	} else if (opcode == 0xF6 || opcode == 0xF7) {
		modrm = true;
		immediate = ((*at >> 3 & 7) < 2) ? (opcode == 0xF6 ? 1 : wide) : 0;
	} else if (opcode == 0xFE || opcode == 0xFF) {
		modrm = true;
		result.ends = (opcode == 0xFF)
			&& ((*at >> 3 & 7) == 4 || (*at >> 3 & 7) == 5);
	} else {
		return {};
	}
	if (modrm) {
		const auto value = *at++;
		const auto mod = value >> 6;
		const auto rm = value & 7;
		if (mod != 3) {
			auto displacement = (mod == 1) ? 1 : (mod == 2) ? 4 : 0;
			if (rm == 4) {
				const auto sib = *at++;
				if (mod == 0 && (sib & 7) == 5) {
					displacement = 4;
				}
			} else if (mod == 0 && rm == 5) {
				result.relative = int(at - code);
				result.relativeSize = 4;
				displacement = 4;
			}
			at += displacement;
		}
	}
	at += immediate;
	result.length = int(at - code);
	return result;
}

// Memory

[[nodiscard]] uchar *ModuleBase() {
	static const auto result = reinterpret_cast<uchar*>(
		GetModuleHandleW(nullptr));
	return result;
}

[[nodiscard]] uint64 ModuleSize() {
	const auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(ModuleBase());
	return reinterpret_cast<IMAGE_NT_HEADERS*>(
		ModuleBase() + dos->e_lfanew)->OptionalHeader.SizeOfImage;
}

[[nodiscard]] bool EnsureMemory() {
	if (Memory) {
		return true;
	}
	const auto start = (uint64(ModuleBase()) + ModuleSize() + 0xFFFF)
		& ~uint64(0xFFFF);
	for (auto at = start; at < start + 0x60000000ULL; at += 0x100000) {
		if (const auto result = VirtualAlloc(
				reinterpret_cast<void*>(at),
				kMemorySize,
				MEM_RESERVE | MEM_COMMIT,
				PAGE_EXECUTE_READ)) {
			Memory = static_cast<uchar*>(result);
			return true;
		}
	}
	return false;
}

struct Writable {
	Writable(void *data, SIZE_T size) : data(data), size(size) {
		ok = VirtualProtect(data, size, PAGE_EXECUTE_READWRITE, &was);
	}
	~Writable() {
		if (ok) {
			auto ignored = DWORD();
			VirtualProtect(data, size, was, &ignored);
			FlushInstructionCache(GetCurrentProcess(), data, size);
		}
	}

	void *data = nullptr;
	SIZE_T size = 0;
	DWORD was = 0;
	bool ok = false;
};

[[nodiscard]] uchar *Take(const QByteArray &code) {
	const auto aligned = (code.size() + 15) & ~15;
	if (!EnsureMemory() || MemoryUsed + aligned > kMemorySize) {
		return nullptr;
	}
	const auto result = Memory + MemoryUsed;
	const auto guard = Writable(result, aligned);
	if (!guard.ok) {
		return nullptr;
	}
	memcpy(result, code.constData(), code.size());
	MemoryUsed += aligned;
	return result;
}

class Freeze final {
public:
	Freeze(const uchar *from, int size) {
		using Next = LONG(NTAPI*)(
			HANDLE, HANDLE, ACCESS_MASK, ULONG, ULONG, PHANDLE);
		static const auto next = reinterpret_cast<Next>(GetProcAddress(
			GetModuleHandleW(L"ntdll.dll"),
			"NtGetNextThread"));
		if (!next) {
			return;
		}
		_threads.reserve(256);
		auto found = std::vector<HANDLE>();
		found.reserve(256);
		const auto process = GetCurrentProcess();
		auto last = HANDLE();
		auto current = HANDLE();
		while (next(
				process,
				last,
				THREAD_SUSPEND_RESUME
					| THREAD_GET_CONTEXT
					| THREAD_QUERY_LIMITED_INFORMATION,
				0,
				0,
				&current) >= 0) {
			found.push_back(current);
			last = current;
		}
		for (const auto thread : found) {
			if (GetThreadId(thread) == GetCurrentThreadId()) {
				CloseHandle(thread);
				continue;
			}
			for (auto attempt = 0; attempt != 20; ++attempt) {
				SuspendThread(thread);
				alignas(16) CONTEXT context;
				context.ContextFlags = CONTEXT_CONTROL;
				if (!GetThreadContext(thread, &context)
					|| context.Rip < uint64(from)
					|| context.Rip >= uint64(from) + size) {
					break;
				}
				ResumeThread(thread);
				Sleep(0);
			}
			_threads.push_back(thread);
		}
	}
	~Freeze() {
		for (const auto thread : _threads) {
			ResumeThread(thread);
			CloseHandle(thread);
		}
	}

private:
	std::vector<HANDLE> _threads;

};

// Values

[[nodiscard]] QWidget *LiveWidget(uint64 value) {
	const auto widget = reinterpret_cast<QWidget*>(value);
	return (QWidgetPrivate::allWidgets
		&& QWidgetPrivate::allWidgets->contains(widget))
		? widget
		: nullptr;
}

[[nodiscard]] QJsonValue ToJson(const ValueType &type, uint64 value, double real) {
	switch (type.kind) {
	case ValueKind::Void: return QJsonValue();
	case ValueKind::Bool: return bool(value & 0xFF);
	case ValueKind::Float: return real;
	case ValueKind::Int: {
		if (type.reference) {
			if (!value) {
				return QJsonValue();
			}
			auto copy = uint64();
			memcpy(&copy, reinterpret_cast<const void*>(value), type.size);
			value = copy;
		}
		const auto shift = (8 - type.size) * 8;
		return QJsonObject{ { u"number"_q, type.isSigned
			? QString::number(int64(value << shift) >> shift)
			: QString::number((value << shift) >> shift) } };
	}
	case ValueKind::String: return value
		? QJsonValue(*reinterpret_cast<const QString*>(value))
		: QJsonValue();
	case ValueKind::Object: {
		auto result = QJsonObject{
			{ u"pointer"_q, QString::number(value, 16) },
			{ u"class"_q, type.name },
		};
		if (const auto widget = LiveWidget(value)) {
			if (!Exd::Widgets::IsProtected(widget)) {
				result.insert(u"element"_q, double(
					Exd::Widgets::WidgetId(widget)));
			}
		} else if (value) {
			const auto item = (type.name == u"HistoryItem"_q)
				? reinterpret_cast<HistoryItem*>(value)
				: (type.name == u"HistoryView::Element"_q)
				? reinterpret_cast<HistoryView::Element*>(value)->data().get()
				: (type.name == u"HistoryView::Message"_q)
				? static_cast<HistoryView::Element*>(
					reinterpret_cast<HistoryView::Message*>(value))->data().get()
				: (type.name == u"HistoryView::Service"_q)
				? static_cast<HistoryView::Element*>(
					reinterpret_cast<HistoryView::Service*>(value))->data().get()
				: nullptr;
			const auto peer = item
				? item->history()->peer.get()
				: (type.name == u"PeerData"_q)
				? reinterpret_cast<PeerData*>(value)
				: (type.name == u"UserData"_q)
				? static_cast<PeerData*>(reinterpret_cast<UserData*>(value))
				: (type.name == u"ChannelData"_q)
				? static_cast<PeerData*>(reinterpret_cast<ChannelData*>(value))
				: (type.name == u"ChatData"_q)
				? static_cast<PeerData*>(reinterpret_cast<ChatData*>(value))
				: (type.name == u"History"_q)
				? reinterpret_cast<History*>(value)->peer.get()
				: nullptr;
			if (type.name == u"QByteArray"_q) {
				result.insert(u"text"_q, QString::fromUtf8(
					reinterpret_cast<const QByteArray*>(value)->left(65536)));
			} else if (type.name == u"TextWithEntities"_q) {
				result.insert(
					u"text"_q,
					reinterpret_cast<const TextWithEntities*>(value)->text);
			} else if (type.name == u"TextWithTags"_q) {
				result.insert(
					u"text"_q,
					reinterpret_cast<const TextWithTags*>(value)->text);
			}
			if (item) {
				result.insert(
					u"message"_q,
					QString::number(item->id.bare));
			}
			if (peer) {
				result.insert(
					u"peer"_q,
					QString::number(Exd::Plugins::DialogId(peer)));
			}
		}
		return result;
	}
	}
	return QJsonValue();
}

[[nodiscard]] bool FromJson(
		const ValueType &type,
		const QJsonValue &json,
		uint64 &value,
		double &real,
		std::vector<std::unique_ptr<QString>> &strings,
		const std::vector<uint64> &known) {
	switch (type.kind) {
	case ValueKind::Void: return true;
	case ValueKind::Bool: value = json.toBool() ? 1 : 0; return true;
	case ValueKind::Float: real = json.toDouble(); return true;
	case ValueKind::Int: {
		auto ok = json.isDouble();
		const auto parsed = ok
			? qlonglong(json.toDouble())
			: json.toString().toLongLong(&ok);
		if (!ok) {
			return false;
		} else if (type.reference) {
			if (!value || type.constant) {
				return false;
			}
			memcpy(reinterpret_cast<void*>(value), &parsed, type.size);
		} else {
			value = uint64(parsed);
		}
		return true;
	}
	case ValueKind::String: {
		if (!json.isString()) {
			return false;
		}
		if (value && !(type.reference && type.constant)) {
			*reinterpret_cast<QString*>(value) = json.toString();
			return true;
		}
		strings.push_back(std::make_unique<QString>(json.toString()));
		value = uint64(strings.back().get());
		return true;
	}
	case ValueKind::Object: {
		const auto object = json.toObject();
		if (const auto id = object.value(u"element"_q).toInteger()) {
			value = uint64(Exd::Widgets::WidgetById(id));
			return value != 0;
		} else if (json.isNull()) {
			value = 0;
			return !type.reference;
		}
		auto ok = false;
		const auto pointer = object.value(
			u"pointer"_q).toString().toULongLong(&ok, 16);
		if (!ok || !ranges::contains(known, pointer)) {
			return false;
		}
		value = pointer;
		return true;
	}
	}
	return false;
}

// Dispatch

[[nodiscard]] uint64 &IntArg(Context *context, int index) {
	return (index < 4)
		? context->regs[index]
		: reinterpret_cast<uint64*>(context->stack)[index - 4];
}

[[nodiscard]] double FloatArg(Context *context, int index, int size) {
	const auto data = (index < 4)
		? static_cast<const void*>(&context->floats[index * 2])
		: static_cast<const void*>(
			&reinterpret_cast<uint64*>(context->stack)[index - 4]);
	if (size == 4) {
		return *static_cast<const float*>(data);
	}
	return *static_cast<const double*>(data);
}

void SetFloatArg(Context *context, int index, int size, double value) {
	const auto data = (index < 4)
		? static_cast<void*>(&context->floats[index * 2])
		: static_cast<void*>(
			&reinterpret_cast<uint64*>(context->stack)[index - 4]);
	if (size == 4) {
		*static_cast<float*>(data) = float(value);
	} else {
		*static_cast<double*>(data) = value;
	}
}

[[nodiscard]] int FirstArg(const Signature &signature) {
	return (signature.member ? 1 : 0) + (signature.hiddenResult ? 1 : 0);
}

[[nodiscard]] QJsonObject Describe(Hook *hook, Context *context) {
	const auto &signature = hook->signature;
	auto args = QJsonArray();
	const auto first = FirstArg(signature);
	for (auto i = 0; i != int(signature.args.size()); ++i) {
		const auto &type = signature.args[i];
		args.push_back(ToJson(
			type,
			IntArg(context, first + i),
			(type.kind == ValueKind::Float)
				? FloatArg(context, first + i, type.size)
				: 0.));
	}
	auto result = QJsonObject{
		{ u"type"_q, u"function_event"_q },
		{ u"function"_q, signature.name },
		{ u"args"_q, args },
	};
	if (signature.member) {
		result.insert(u"this"_q, ToJson(
			{ .name = signature.name.section(u"::"_q, 0, -2) },
			context->regs[0],
			0.));
	}
	return result;
}

[[nodiscard]] uint64 HiddenResult(const Signature &signature, Context *context) {
	return context->regs[signature.member ? 1 : 0];
}

[[nodiscard]] std::vector<uint64> Known(
		const Signature &signature,
		Context *context) {
	auto result = std::vector<uint64>();
	if (signature.member) {
		result.push_back(context->regs[0]);
	}
	const auto first = FirstArg(signature);
	for (auto i = 0; i != int(signature.args.size()); ++i) {
		if (signature.args[i].kind == ValueKind::Object) {
			result.push_back(IntArg(context, first + i));
		}
	}
	return result;
}

[[nodiscard]] bool Hidden(Hook *hook, Context *context) {
	if (!hook->signature.member) {
		return false;
	}
	const auto widget = LiveWidget(context->regs[0]);
	return widget && Exd::Widgets::IsProtected(widget);
}

[[nodiscard]] bool SetResult(
		Hook *hook,
		Context *context,
		const QJsonValue &json,
		bool constructed) {
	const auto &type = hook->signature.result;
	if (type.kind == ValueKind::Void) {
		return true;
	} else if (hook->signature.hiddenResult) {
		if (type.kind != ValueKind::String || !json.isString()) {
			return false;
		}
		const auto place = reinterpret_cast<QString*>(
			HiddenResult(hook->signature, context));
		if (constructed) {
			*place = json.toString();
		} else {
			new (place) QString(json.toString());
		}
		context->result = uint64(place);
		return true;
	}
	auto real = 0.;
	auto known = Known(hook->signature, context);
	if (constructed) {
		known.push_back(context->result);
	} else if (type.reference && type.kind != ValueKind::String) {
		return false;
	}
	auto value = constructed ? context->result : uint64();
	if (!FromJson(type, json, value, real, hook->strings, known)) {
		return false;
	}
	context->result = value;
	if (type.kind == ValueKind::Float) {
		if (type.size == 4) {
			*reinterpret_cast<float*>(context->resultFloat) = float(real);
		} else {
			context->resultFloat[0] = real;
		}
	}
	return true;
}

[[nodiscard]] QJsonObject Ask(
		const Listener &listener,
		QJsonObject data,
		const QString &phase) {
	data.insert(u"phase"_q, phase);
	data.insert(u"token"_q, double(listener.token));
	return Exd::Plugins::Call(u"event"_q, data).toObject();
}

[[nodiscard]] bool OnMain() {
	const auto app = QCoreApplication::instance();
	return app && (QThread::currentThread() == app->thread());
}

int __stdcall Before(Context *context) {
	const auto hook = reinterpret_cast<Hook*>(context->hook);
	context->original = uint64(hook->trampoline);
	if (!OnMain()
		|| hook->depth > 0
		|| hook->listeners.empty()
		|| Hidden(hook, context)) {
		return 0;
	}
	++hook->depth;
	const auto guard = gsl::finally([&] { --hook->depth; });
	const auto listeners = hook->listeners;
	const auto known = Known(hook->signature, context);
	const auto first = FirstArg(hook->signature);
	auto skip = false;
	for (const auto &listener : listeners) {
		if (!listener.before && !listener.replace) {
			continue;
		}
		const auto answer = Ask(
			listener,
			Describe(hook, context),
			listener.replace ? u"replace"_q : u"before"_q);
		const auto changed = answer.value(u"args"_q).toArray();
		const auto count = std::min(
			int(changed.size()),
			int(hook->signature.args.size()));
		for (auto i = 0; i != count; ++i) {
			const auto &type = hook->signature.args[i];
			if (changed[i].isUndefined()
				|| (type.kind == ValueKind::Object && !changed[i].isObject())) {
				continue;
			}
			auto real = 0.;
			auto value = IntArg(context, first + i);
			if (!FromJson(type, changed[i], value, real, hook->strings, known)) {
				continue;
			} else if (type.kind == ValueKind::Float) {
				SetFloatArg(context, first + i, type.size, real);
			} else {
				IntArg(context, first + i) = value;
			}
		}
		if (answer.contains(u"result"_q)) {
			if (SetResult(hook, context, answer.value(u"result"_q), false)) {
				skip = true;
				for (auto i = 0; i != int(hook->signature.args.size()); ++i) {
					const auto &type = hook->signature.args[i];
					if (type.kind == ValueKind::String && !type.reference) {
						std::destroy_at(reinterpret_cast<QString*>(
							IntArg(context, first + i)));
					}
				}
				break;
			}
		}
	}
	return skip ? 1 : 0;
}

void __stdcall After(Context *context) {
	const auto hook = reinterpret_cast<Hook*>(context->hook);
	if (!OnMain()
		|| hook->depth > 0
		|| hook->listeners.empty()
		|| Hidden(hook, context)) {
		return;
	}
	++hook->depth;
	const auto guard = gsl::finally([&] { --hook->depth; });
	const auto &type = hook->signature.result;
	for (const auto &listener : base::duplicate(hook->listeners)) {
		if (!listener.after) {
			continue;
		}
		auto data = Describe(hook, context);
		const auto real = (type.size == 4)
			? double(*reinterpret_cast<float*>(context->resultFloat))
			: context->resultFloat[0];
		const auto value = hook->signature.hiddenResult
			? HiddenResult(hook->signature, context)
			: context->result;
		data.insert(u"result"_q, (hook->signature.hiddenResult
			&& type.wrapped
			&& value)
			? ToJson(type, *reinterpret_cast<const uint64*>(value), real)
			: (hook->signature.hiddenResult
				&& type.kind != ValueKind::String)
			? QJsonValue()
			: ToJson(type, value, real));
		const auto answer = Ask(listener, data, u"after"_q);
		if (answer.contains(u"result"_q)) {
			[[maybe_unused]] const auto done = SetResult(
				hook,
				context,
				answer.value(u"result"_q),
				true);
		}
	}
	if (hook->strings.size() > 256) {
		hook->strings.erase(begin(hook->strings), begin(hook->strings) + 128);
	}
}

// Assembly

class Code final {
public:
	Code &operator<<(std::initializer_list<int> bytes) {
		for (const auto byte : bytes) {
			_data.push_back(char(byte));
		}
		return *this;
	}
	Code &dword(int32 value) {
		_data.append(reinterpret_cast<const char*>(&value), 4);
		return *this;
	}
	Code &qword(uint64 value) {
		_data.append(reinterpret_cast<const char*>(&value), 8);
		return *this;
	}
	[[nodiscard]] const QByteArray &data() const {
		return _data;
	}
	[[nodiscard]] int size() const {
		return int(_data.size());
	}
	void patch(int at, int32 value) {
		memcpy(_data.data() + at, &value, 4);
	}

private:
	QByteArray _data;

};

constexpr auto kContextAt = 0x20 + kStackSlots * 8;
constexpr auto kFrame = ((kContextAt + int(sizeof(Context)) + 15) & ~15) + 8;

[[nodiscard]] int Slot(size_t offset) {
	return kContextAt + int(offset);
}

void AddUnwind(uchar *function, int size) {
	auto info = Code();
	info << std::initializer_list<int>{
		0x01, 0x07, 0x02, 0x00,
		0x07, 0x01 };
	const auto units = uint16(kFrame / 8);
	info << std::initializer_list<int>{ units & 0xFF, units >> 8 };
	const auto place = Take(info.data());
	auto table = Code();
	table.dword(int32(function - Memory));
	table.dword(int32(function - Memory) + size);
	table.dword(int32(place - Memory));
	if (const auto entry = place ? Take(table.data()) : nullptr) {
		RtlAddFunctionTable(
			reinterpret_cast<PRUNTIME_FUNCTION>(entry),
			1,
			DWORD64(Memory));
	}
}

[[nodiscard]] bool EnsureCommon() {
	if (Common) {
		return true;
	}
	using C = Context;
	auto c = Code();
	const auto store = [&](int prefix, int reg, size_t offset) {
		c << std::initializer_list<int>{ prefix, 0x89, 0x84 | (reg << 3), 0x24 };
		c.dword(Slot(offset));
	};
	const auto load = [&](int prefix, int reg, size_t offset) {
		c << std::initializer_list<int>{ prefix, 0x8B, 0x84 | (reg << 3), 0x24 };
		c.dword(Slot(offset));
	};
	const auto movups = [&](int opcode, int reg, size_t offset) {
		c << std::initializer_list<int>{ 0x0F, opcode, 0x84 | (reg << 3), 0x24 };
		c.dword(Slot(offset));
	};
	c << std::initializer_list<int>{ 0x48, 0x81, 0xEC };
	c.dword(kFrame);
	store(0x48, 0, offsetof(C, hook));
	store(0x48, 1, offsetof(C, regs));
	store(0x48, 2, offsetof(C, regs) + 8);
	store(0x4C, 0, offsetof(C, regs) + 16);
	store(0x4C, 1, offsetof(C, regs) + 24);
	for (auto i = 0; i != 4; ++i) {
		movups(0x11, i, offsetof(C, floats) + i * 16);
	}
	c << std::initializer_list<int>{ 0x48, 0x8D, 0x84, 0x24 };
	c.dword(kFrame + 8 + 0x20);
	store(0x48, 0, offsetof(C, stack));
	const auto context = [&] {
		c << std::initializer_list<int>{ 0x48, 0x8D, 0x8C, 0x24 };
		c.dword(kContextAt);
	};
	const auto call = [&](uint64 address) {
		c << std::initializer_list<int>{ 0x48, 0xB8 };
		c.qword(address);
		c << std::initializer_list<int>{ 0xFF, 0xD0 };
	};
	context();
	call(uint64(&Before));
	c << std::initializer_list<int>{ 0x85, 0xC0, 0x0F, 0x85 };
	const auto jump = c.size();
	c.dword(0);
	load(0x4C, 2, offsetof(C, stack));
	for (auto i = 0; i != kStackSlots; ++i) {
		c << std::initializer_list<int>{ 0x49, 0x8B, 0x82 };
		c.dword(i * 8);
		c << std::initializer_list<int>{ 0x48, 0x89, 0x84, 0x24 };
		c.dword(0x20 + i * 8);
	}
	load(0x48, 1, offsetof(C, regs));
	load(0x48, 2, offsetof(C, regs) + 8);
	load(0x4C, 0, offsetof(C, regs) + 16);
	load(0x4C, 1, offsetof(C, regs) + 24);
	for (auto i = 0; i != 4; ++i) {
		movups(0x10, i, offsetof(C, floats) + i * 16);
	}
	load(0x48, 0, offsetof(C, original));
	c << std::initializer_list<int>{ 0xFF, 0xD0 };
	store(0x48, 0, offsetof(C, result));
	movups(0x11, 0, offsetof(C, resultFloat));
	context();
	call(uint64(&After));
	c.patch(jump, c.size() - jump - 4);
	load(0x48, 0, offsetof(C, result));
	movups(0x10, 0, offsetof(C, resultFloat));
	c << std::initializer_list<int>{ 0x48, 0x81, 0xC4 };
	c.dword(kFrame);
	c << std::initializer_list<int>{ 0xC3 };
	Common = Take(c.data());
	if (Common) {
		AddUnwind(Common, c.size());
	}
	return Common != nullptr;
}

[[nodiscard]] QString Patch(not_null<Hook*> hook, int taken);

[[nodiscard]] QString Install(not_null<Hook*> hook) {
	if (!EnsureMemory() || !EnsureCommon()) {
		return u"no memory near the client"_q;
	}
	const auto target = hook->target;
	auto taken = 0;
	auto pieces = std::vector<std::pair<int, Instruction>>();
	while (taken < 5) {
		const auto piece = Decode(target + taken);
		if (!piece.length || taken + piece.length > kMaxStolen) {
			return u"unknown instruction at the start"_q;
		} else if (piece.relativeSize == 1) {
			return u"short jump at the start"_q;
		} else if (piece.ends && taken + piece.length < 5) {
			return u"the function is shorter than a jump"_q;
		}
		pieces.emplace_back(taken, piece);
		taken += piece.length;
	}
	auto trampoline = Code();
	for (auto i = 0; i != taken; ++i) {
		trampoline << std::initializer_list<int>{ target[i] };
	}
	trampoline << std::initializer_list<int>{ 0xFF, 0x25 };
	trampoline.dword(0);
	trampoline.qword(uint64(target + taken));
	const auto future = Memory + MemoryUsed;
	for (const auto &[at, piece] : pieces) {
		if (piece.relativeSize != 4) {
			continue;
		}
		auto value = int32();
		memcpy(&value, target + at + piece.relative, 4);
		const auto moved = int64(value) + (target - future);
		if (moved != int32(moved)) {
			return u"the data is too far"_q;
		}
		trampoline.patch(at + piece.relative, int32(moved));
	}
	hook->trampoline = Take(trampoline.data());
	auto entry = Code();
	entry << std::initializer_list<int>{ 0x48, 0xB8 };
	entry.qword(uint64(hook.get()));
	entry << std::initializer_list<int>{ 0xFF, 0x25 };
	entry.dword(0);
	entry.qword(uint64(Common));
	hook->entry = Take(entry.data());
	if (!hook->trampoline || !hook->entry) {
		return u"no memory near the client"_q;
	}
	return Patch(hook, taken);
}

QString Patch(not_null<Hook*> hook, int taken) {
	const auto target = hook->target;
	hook->stolen = QByteArray(reinterpret_cast<const char*>(target), 5);
	auto jump = QByteArray(5, char(0xE9));
	const auto distance = int32(hook->entry - (target + 5));
	memcpy(jump.data() + 1, &distance, 4);
	const auto freeze = Freeze(target, taken);
	const auto guard = Writable(target, 5);
	if (!guard.ok) {
		return u"the code cannot be changed"_q;
	}
	memcpy(target, jump.constData(), 5);
	return QString();
}

void Uninstall(not_null<Hook*> hook) {
	if (hook->stolen.isEmpty()) {
		return;
	}
	const auto freeze = Freeze(hook->target, 5);
	const auto guard = Writable(hook->target, 5);
	if (guard.ok) {
		memcpy(hook->target, hook->stolen.constData(), 5);
		hook->stolen.clear();
	}
}

// Symbols

[[nodiscard]] QByteArray NameOf(QByteArrayView decorated) {
	const auto end = decorated.indexOf("@@");
	if (end < 0) {
		return QByteArray();
	}
	auto parts = decorated.mid(1, end - 1).toByteArray().split('@');
	std::reverse(parts.begin(), parts.end());
	return parts.join("::");
}

[[nodiscard]] QByteArray PrefixOf(const QByteArray &name) {
	auto parts = name.split(':');
	parts.removeAll(QByteArray());
	std::reverse(parts.begin(), parts.end());
	return '?' + parts.join('@') + "@@";
}

[[nodiscard]] QString Undecorate(const QByteArray &decorated) {
	using Method = DWORD(WINAPI*)(PCSTR, PSTR, DWORD, DWORD);
	static const auto method = [] {
		const auto library = LoadLibraryExW(
			L"dbghelp.dll",
			nullptr,
			LOAD_LIBRARY_SEARCH_SYSTEM32);
		return library
			? reinterpret_cast<Method>(
				GetProcAddress(library, "UnDecorateSymbolName"))
			: nullptr;
	}();
	auto buffer = std::array<char, 2048>();
	const auto size = method
		? method(decorated.constData(), buffer.data(), DWORD(buffer.size()), 0)
		: 0;
	return QString::fromLatin1(buffer.data(), int(size));
}

[[nodiscard]] QString LoadSymbols() {
	if (SymbolsReady) {
		return QString();
	}
	auto file = QFile(QCoreApplication::applicationDirPath() + u"/exd.sig"_q);
	if (!file.open(QIODevice::ReadOnly)) {
		return u"exd.sig is missing"_q;
	}
	SymbolsData = qUncompress(file.readAll());
	const auto first = SymbolsData.left(8);
	const auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(ModuleBase());
	const auto stamp = reinterpret_cast<IMAGE_NT_HEADERS*>(
		ModuleBase() + dos->e_lfanew)->FileHeader.TimeDateStamp;
	if (first != QByteArray::number(uint(stamp), 16).rightJustified(8, '0')) {
		return u"exd.sig belongs to another build"_q;
	}
	auto at = SymbolsData.indexOf('\n');
	while (at >= 0) {
		SymbolLines.push_back(uint32(at + 1));
		at = SymbolsData.indexOf('\n', at + 1);
	}
	SymbolsReady = true;
	return QString();
}

[[nodiscard]] Symbol SymbolAt(uint32 offset) {
	auto end = SymbolsData.indexOf('\n', offset);
	if (end < 0) {
		end = SymbolsData.size();
	}
	const auto space = SymbolsData.indexOf(' ', offset);
	return {
		uint32(SymbolsData.mid(offset, space - offset).toUInt(nullptr, 16)),
		SymbolsData.mid(space + 1, end - space - 1),
	};
}

[[nodiscard]] std::vector<Symbol> SymbolsByName(const QByteArray &name) {
	const auto prefix = PrefixOf(name);
	const auto tail = [](uint32 offset) {
		const auto space = SymbolsData.indexOf(' ', offset);
		return QByteArrayView(SymbolsData).sliced(space + 1);
	};
	auto i = std::partition_point(
		begin(SymbolLines),
		end(SymbolLines),
		[&](uint32 offset) {
			const auto view = tail(offset);
			return view.first(std::min(view.size(), prefix.size()))
				< QByteArrayView(prefix);
		});
	auto result = std::vector<Symbol>();
	for (; i != end(SymbolLines) && tail(*i).startsWith(prefix); ++i) {
		result.push_back(SymbolAt(*i));
	}
	return result;
}

[[nodiscard]] bool Forbidden(const QString &name) {
	static const auto parts = std::array{
		u"Exd::"_q, u"Storage::"_q, u"MTP::"_q, u"Main::"_q, u"Wallet"_q,
		u"Payments::"_q, u"Passcode"_q, u"passcode"_q, u"AuthKey"_q,
		u"Password"_q, u"password"_q, u"Core::Launcher"_q, u"Crypt"_q,
		u"Passport::"_q, u"Local::"_q, u"Intro::"_q, u"Python"_q,
	};
	return ranges::any_of(parts, [&](const QString &part) {
		return name.contains(part);
	});
}

[[nodiscard]] bool System(const QString &name) {
	static const auto starts = std::array{
		u"File::"_q, u"Platform::"_q, u"base::"_q, u"Core::"_q, u"psa"_q,
		u"QProcess"_q, u"QFile"_q, u"QDir"_q, u"QSaveFile"_q, u"QTemporary"_q,
		u"QNetwork"_q, u"QLibrary"_q, u"QPlugin"_q, u"QSettings"_q,
		u"QCoreApplication"_q, u"QDesktopServices"_q, u"QStorage"_q,
		u"QTcp"_q, u"QUdp"_q, u"QSsl"_q, u"QLocal"_q, u"QAbstractSocket"_q,
		u"QMeta"_q, u"QObject"_q, u"QThread"_q, u"QClipboard"_q,
		u"Webview::"_q, u"Api"_q, u"Window::Theme"_q, u"Updater"_q,
		u"Export::"_q, u"Media::Encode"_q, u"ApiWrap"_q, u"Calls::"_q,
	};
	return ranges::any_of(starts, [&](const QString &start) {
		return name.startsWith(start);
	});
}

[[nodiscard]] ValueType ParseType(QString text) {
	text = text.trimmed();
	auto result = ValueType{ .name = text };
	result.constant = text.contains(u"const"_q);
	auto plain = text;
	plain.remove(u"class "_q).remove(u"struct "_q);
	if (plain.startsWith(u"gsl::not_null<"_q) && !plain.contains('&')) {
		const auto end = plain.lastIndexOf('>');
		result.name = plain.mid(14, end - 14);
		result.name.remove(u"const"_q).remove(u"__ptr64"_q).remove('*');
		result.name = result.name.trimmed();
		result.wrapped = true;
		return result;
	}
	plain.remove(u"class "_q).remove(u"struct "_q).remove(u"__ptr64"_q);
	plain.remove(u"const"_q);
	const auto pointer = plain.contains('*');
	result.reference = plain.contains('&');
	plain = plain.remove('&').remove('*').trimmed();
	result.name = plain;
	if (pointer) {
		return result;
	}
	const auto number = [&](int size, bool isSigned) {
		result.kind = ValueKind::Int;
		result.size = size;
		result.isSigned = isSigned;
	};
	if (plain == u"void"_q) {
		result.kind = ValueKind::Void;
	} else if (plain == u"bool"_q && !result.reference) {
		result.kind = ValueKind::Bool;
		result.size = 1;
	} else if (plain == u"QString"_q) {
		result.kind = ValueKind::String;
	} else if (plain == u"int"_q || plain == u"long"_q) {
		number(4, true);
	} else if (plain == u"unsigned int"_q || plain == u"unsigned long"_q) {
		number(4, false);
	} else if (plain == u"__int64"_q) {
		number(8, true);
	} else if (plain == u"unsigned __int64"_q) {
		number(8, false);
	} else if (plain == u"short"_q) {
		number(2, true);
	} else if (plain == u"unsigned short"_q || plain == u"wchar_t"_q) {
		number(2, false);
	} else if (plain == u"char"_q || plain == u"signed char"_q) {
		number(1, true);
	} else if (plain == u"unsigned char"_q) {
		number(1, false);
	} else if (plain.startsWith(u"enum "_q)) {
		number(4, true);
	} else if (plain == u"double"_q && !result.reference) {
		result.kind = ValueKind::Float;
	} else if (plain == u"float"_q && !result.reference) {
		result.kind = ValueKind::Float;
		result.size = 4;
	}
	return result;
}

[[nodiscard]] std::optional<Signature> ParseSignature(
		const QString &name,
		const QByteArray &decorated) {
	auto result = Signature{ .name = name, .text = Undecorate(decorated) };
	auto text = result.text;
	const auto convention = text.indexOf(u" __cdecl "_q);
	const auto open = text.indexOf('(', convention);
	const auto close = text.lastIndexOf(')');
	if (convention < 0 || open < 0 || close < open) {
		return {};
	}
	auto head = text.left(convention);
	const auto access = head.indexOf(u": "_q);
	const auto isStatic = head.contains(u"static "_q);
	result.member = (access >= 0) && !isStatic;
	if (access >= 0) {
		head = head.mid(access + 2);
	}
	head.remove(u"static "_q).remove(u"virtual "_q);
	result.result = ParseType(head);
	const auto &returned = result.result;
	result.hiddenResult = !returned.reference
		&& (returned.wrapped || !head.contains('*'))
		&& (returned.kind == ValueKind::String
			|| (returned.kind == ValueKind::Object
				&& (head.contains(u"class "_q)
					|| head.contains(u"struct "_q))));
	auto depth = 0;
	auto current = QString();
	const auto flush = [&] {
		if (!current.trimmed().isEmpty() && current.trimmed() != u"void"_q) {
			result.args.push_back(ParseType(current));
		}
		current.clear();
	};
	for (const auto ch : text.mid(open + 1, close - open - 1)) {
		if (ch == '<' || ch == '(') {
			++depth;
		} else if (ch == '>' || ch == ')') {
			--depth;
		}
		if (ch == ',' && !depth) {
			flush();
		} else {
			current += ch;
		}
	}
	flush();
	const auto unclear = result.hiddenResult
		&& !returned.wrapped
		&& !result.member
		&& (returned.kind != ValueKind::String);
	if (unclear || int(result.args.size()) + FirstArg(result) > 4 + kStackSlots) {
		return {};
	}
	return result;
}

[[nodiscard]] std::optional<Symbol> FindSymbol(
		const QString &name,
		int variant,
		QString &error) {
	error = LoadSymbols();
	if (!error.isEmpty()) {
		return {};
	} else if (Forbidden(name)) {
		error = u"this function is protected"_q;
		return {};
	}
	const auto found = SymbolsByName(name.toLatin1());
	if (found.empty()) {
		error = u"no such function in this build"_q;
		return {};
	} else if (found.size() > 1 && variant < 0) {
		error = u"several functions with this name, pass variant"_q;
		return {};
	}
	const auto index = std::max(variant, 0);
	if (index >= int(found.size())) {
		error = u"no such variant"_q;
		return {};
	}
	return found[index];
}

uint64 Invoke(
		uint64 function,
		const std::array<uint64, 8> &a,
		const std::array<bool, 4> &real,
		double &outFloat,
		bool &crashed) {
	using Ints = uint64(*)(uint64, uint64, uint64, uint64, uint64, uint64, uint64, uint64);
	using Floats = double(*)(uint64, uint64, uint64, uint64, uint64, uint64, uint64, uint64);
	__try {
		if (outFloat != 0.) {
			outFloat = reinterpret_cast<Floats>(function)(
				a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7]);
			return 0;
		}
		return reinterpret_cast<Ints>(function)(
			a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7]);
	} __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION
			? EXCEPTION_EXECUTE_HANDLER
			: EXCEPTION_CONTINUE_SEARCH) {
		crashed = true;
	}
	return 0;
}

[[nodiscard]] QString Unavailable(const Symbol &symbol) {
	const auto target = ModuleBase() + symbol.rva;
	for (const auto &[rva, hook] : Hooks) {
		if (rva == symbol.rva) {
			return QString();
		}
	}
	auto taken = 0;
	while (taken < 5) {
		const auto piece = Decode(target + taken);
		if (!piece.length) {
			return u"unknown instruction at the start"_q;
		} else if (piece.relativeSize == 1) {
			return u"short jump at the start"_q;
		} else if (piece.ends && taken + piece.length < 5) {
			return u"the function is shorter than a jump"_q;
		}
		taken += piece.length;
	}
	return QString();
}

[[nodiscard]] QJsonObject Audit() {
	if (const auto error = LoadSymbols(); !error.isEmpty()) {
		return Fail(error);
	}
	auto available = 0;
	auto reasons = base::flat_map<QString, QJsonArray>();
	for (const auto offset : SymbolLines) {
		const auto symbol = SymbolAt(offset);
		const auto name = QString::fromLatin1(NameOf(symbol.decorated));
		const auto closed = Forbidden(name);
		{
			const auto reason = closed
				? u"this function is protected"_q
				: !ParseSignature(name, symbol.decorated)
				? u"the arguments of this function are not supported"_q
				: Unavailable(symbol);
			if (reason.isEmpty()) {
				++available;
				continue;
			}
			reasons[reason].push_back(name);
		}
	}
	auto closed = QJsonObject();
	for (const auto &[reason, list] : reasons) {
		closed.insert(reason, list);
	}
	return {
		{ u"available"_q, available },
		{ u"unavailable"_q, closed },
	};
}

[[nodiscard]] QJsonObject CallFunction(const QJsonObject &data) {
	auto error = QString();
	const auto name = data.value(u"function"_q).toString();
	const auto symbol = FindSymbol(
		name,
		data.value(u"variant"_q).toInt(-1),
		error);
	if (!symbol) {
		return Fail(error);
	}
	const auto signature = ParseSignature(name, symbol->decorated);
	const auto args = data.value(u"args"_q).toArray();
	if (!signature) {
		return Fail(u"the arguments of this function are not supported"_q);
	} else if (args.size() != signature->args.size()) {
		return Fail(u"wrong count of arguments, expected: "_q + signature->text);
	}
	auto values = std::array<uint64, 8>();
	auto real = std::array<bool, 4>();
	auto strings = std::vector<std::unique_ptr<QString>>();
	auto index = 0;
	if (signature->member) {
		auto ignored = 0.;
		const auto self = data.value(u"this"_q).toObject();
		if (!self.contains(u"element"_q)
			|| !FromJson({}, self, values[0], ignored, strings, {})) {
			return Fail(u"pass a live element as the object"_q);
		}
		++index;
	}
	auto returned = std::optional<QString>();
	if (signature->hiddenResult) {
		if (signature->result.kind != ValueKind::String) {
			return Fail(u"the result of this function is not supported"_q);
		}
		returned.emplace();
		returned->~QString();
		values[index++] = uint64(&*returned);
	}
	for (auto i = 0; i != int(signature->args.size()); ++i, ++index) {
		const auto &type = signature->args[i];
		auto ignored = 0.;
		if (index >= int(values.size())
			|| type.kind == ValueKind::Float
			|| !FromJson(
				type,
				args[i],
				values[index],
				ignored,
				strings,
				{})) {
			if (returned) {
				new (&*returned) QString();
			}
			return Fail(u"argument %1 is not supported"_q.arg(i + 1));
		}
	}
	auto owned = std::vector<QString*>();
	for (auto i = 0; i != int(signature->args.size()); ++i) {
		const auto &type = signature->args[i];
		if (type.kind == ValueKind::String && !type.reference) {
			owned.push_back(reinterpret_cast<QString*>(
				values[FirstArg(*signature) + i]));
		}
	}
	auto real2 = (signature->result.kind == ValueKind::Float) ? 1. : 0.;
	auto crashed = false;
	const auto result = Invoke(
		uint64(ModuleBase() + symbol->rva),
		values,
		real,
		real2,
		crashed);
	if (!crashed) {
		for (const auto string : owned) {
			new (string) QString();
		}
	}
	if (crashed) {
		if (returned) {
			new (&*returned) QString();
		}
		return Fail(u"the function failed with these arguments"_q);
	}
	return { { u"result"_q, returned
		? QJsonValue(*returned)
		: ToJson(signature->result, result, real2) } };
}

#endif // EXD_FUNCTIONS_SUPPORTED

} // namespace

QJsonObject Run(const QJsonObject &data) {
#ifdef EXD_FUNCTIONS_SUPPORTED
	const auto op = data.value(u"op"_q).toString();
	const auto owner = data.value(u"owner"_q).toString();
	const auto name = data.value(u"function"_q).toString();
	if (op == u"function_find"_q) {
		if (const auto error = LoadSymbols(); !error.isEmpty()) {
			return Fail(error);
		}
		const auto part = name.toLatin1();
		const auto limit = data.value(u"limit"_q).toInt(200);
		auto list = QJsonArray();
		auto variants = base::flat_map<QByteArray, int>();
		for (const auto offset : SymbolLines) {
			if (list.size() >= limit) {
				break;
			}
			const auto symbol = SymbolAt(offset);
			const auto key = NameOf(symbol.decorated);
			if (!key.contains(part) || Forbidden(QString::fromLatin1(key))) {
				continue;
			}
			list.push_back(QJsonObject{
				{ u"name"_q, QString::fromLatin1(key) },
				{ u"variant"_q, variants[key]++ },
				{ u"signature"_q, Undecorate(symbol.decorated) },
			});
		}
		return {
			{ u"list"_q, list },
			{ u"total"_q, int(SymbolLines.size()) },
		};
	} else if (op == u"function_variants"_q) {
		if (const auto error = LoadSymbols(); !error.isEmpty()) {
			return Fail(error);
		} else if (Forbidden(name)) {
			return Fail(u"this function is protected"_q);
		}
		auto list = QJsonArray();
		for (const auto &symbol : SymbolsByName(name.toLatin1())) {
			list.push_back(QJsonObject{
				{ u"name"_q, name },
				{ u"variant"_q, int(list.size()) },
				{ u"signature"_q, Undecorate(symbol.decorated) },
			});
		}
		return { { u"list"_q, list } };
	} else if (op == u"function_hook"_q) {
		auto error = QString();
		const auto symbol = FindSymbol(
			name,
			data.value(u"variant"_q).toInt(-1),
			error);
		if (!symbol) {
			return Fail(error);
		}
		const auto phases = data.value(u"phases"_q).toArray();
		const auto listener = Listener{
			.owner = owner,
			.token = data.value(u"token"_q).toInteger(),
			.before = phases.contains(u"before"_q),
			.after = phases.contains(u"after"_q),
			.replace = phases.contains(u"replace"_q),
		};
		const auto i = Hooks.find(symbol->rva);
		if (i != Hooks.end()) {
			if (i->second->stolen.isEmpty()) {
				const auto failed = Patch(i->second.get(), kMaxStolen);
				if (!failed.isEmpty()) {
					return Fail(failed);
				}
			}
			i->second->listeners.push_back(listener);
			return { { u"signature"_q, i->second->signature.text } };
		}
		auto signature = ParseSignature(name, symbol->decorated);
		if (!signature) {
			return Fail(u"the arguments of this function are not supported"_q);
		}
		auto hook = std::make_unique<Hook>();
		hook->rva = symbol->rva;
		hook->target = ModuleBase() + symbol->rva;
		hook->signature = std::move(*signature);
		hook->listeners.push_back(listener);
		if (const auto failed = Install(hook.get()); !failed.isEmpty()) {
			return Fail(failed);
		}
		const auto text = hook->signature.text;
		Hooks.emplace(symbol->rva, std::move(hook));
		return { { u"signature"_q, text } };
	} else if (op == u"function_unhook"_q) {
		const auto token = data.value(u"token"_q).toInteger();
		for (const auto &[rva, hook] : Hooks) {
			hook->listeners.erase(
				ranges::remove(hook->listeners, token, &Listener::token),
				end(hook->listeners));
			if (hook->listeners.empty() && !hook->depth) {
				Uninstall(hook.get());
			}
		}
		return {};
	} else if (op == u"function_audit"_q) {
		return Audit();
	} else if (op == u"function_info"_q) {
		auto error = QString();
		const auto symbol = FindSymbol(
			name,
			data.value(u"variant"_q).toInt(-1),
			error);
		const auto signature = symbol
			? ParseSignature(name, symbol->decorated)
			: std::nullopt;
		return !symbol
			? Fail(error)
			: !signature
			? Fail(u"the arguments of this function are not supported"_q)
			: QJsonObject{
				{ u"signature"_q, signature->text },
				{ u"system"_q, System(name) },
				{ u"member"_q, signature->member },
			};
	} else if (op == u"function_call"_q) {
		return CallFunction(data);
	} else if (op == u"function_check"_q) {
		auto error = QString();
		const auto symbol = FindSymbol(
			name,
			data.value(u"variant"_q).toInt(-1),
			error);
		if (!symbol) {
			return Fail(error);
		}
		const auto reason = Unavailable(*symbol);
		if (!reason.isEmpty()) {
			return Fail(reason);
		}
		const auto signature = ParseSignature(name, symbol->decorated);
		return signature
			? QJsonObject{
				{ u"signature"_q, signature->text },
				{ u"system"_q, System(name) },
				{ u"member"_q, signature->member },
			}
			: Fail(u"the arguments of this function are not supported"_q);
	}
	return Fail(u"unknown"_q);
#else // EXD_FUNCTIONS_SUPPORTED
	return Fail(u"functions are available only on Windows x64"_q);
#endif // EXD_FUNCTIONS_SUPPORTED
}

bool ForgetOwner(const QString &owner) {
	auto result = false;
#ifdef EXD_FUNCTIONS_SUPPORTED
	for (const auto &[rva, hook] : Hooks) {
		const auto was = hook->listeners.size();
		hook->listeners.erase(
			ranges::remove(hook->listeners, owner, &Listener::owner),
			end(hook->listeners));
		result = result || (was != hook->listeners.size());
		if (hook->listeners.empty() && !hook->depth) {
			Uninstall(hook.get());
		}
	}
#endif // EXD_FUNCTIONS_SUPPORTED
	return result;
}

} // namespace Exd::Functions
