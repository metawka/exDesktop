#include "exd/exd_crash_log.h"

#include "exd/exd_tl_names.h"
#include "exd/exd_update.h"

#include "core/version.h"
#include "settings.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QCoreApplication>
#include <QtCore/QRegularExpression>

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>

#ifdef Q_OS_WIN
#include <windows.h>
#include <dbghelp.h>
#include <csignal>
#include <exception>
#include <cwctype>
#pragma comment(lib, "dbghelp.lib")
#else
#include <csignal>
#include <ctime>
#include <dlfcn.h>
#include <exception>
#include <execinfo.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace Exd::CrashLog {
namespace {

char ExdVersion[32] = "unknown";

// Notes

constexpr auto kNotes = 48;
constexpr auto kNoteSize = 192;

char Notes[kNotes][kNoteSize] = { { 0 } };
long long NoteTimes[kNotes] = { 0 };
std::atomic<unsigned> NoteIndex = 0;

char PluginMethod[64] = { 0 };
char PluginId[128] = { 0 };
char PluginUiId[128] = { 0 };
std::atomic<int> PluginUiDepth = 0;
std::atomic<int> PythonDepth = 0;

[[nodiscard]] long long NowMs() {
	return crl::now();
}

void CopyText(char *to, size_t size, const QString &text) {
	const auto utf8 = text.toUtf8();
	const auto length = std::min(size_t(utf8.size()), size - 1);
	memcpy(to, utf8.constData(), length);
	to[length] = 0;
}

#ifdef Q_OS_WIN

// Report

wchar_t FolderPath[MAX_PATH] = { 0 };
wchar_t ProfileName[MAX_PATH] = { 0 };
char Buffer[96 * 1024] = { 0 };
int BufferSize = 0;
volatile LONG Handling = 0;
bool PythonFrames = false;

void Append(const char *format, ...) {
	if (BufferSize >= int(sizeof(Buffer)) - 1) {
		return;
	}
	va_list args;
	va_start(args, format);
	const auto written = _vsnprintf_s(
		Buffer + BufferSize,
		sizeof(Buffer) - BufferSize,
		_TRUNCATE,
		format,
		args);
	va_end(args);
	BufferSize = (written < 0)
		? int(sizeof(Buffer)) - 1
		: (BufferSize + written);
}

[[nodiscard]] bool IsPythonModule(const wchar_t *name) {
	return !_wcsnicmp(name, L"python", 6)
		|| wcsstr(name, L".pyd")
		|| !_wcsnicmp(name, L"_extera", 7);
}

void AppendAddress(DWORD64 address) {
	HMODULE module = nullptr;
	wchar_t path[MAX_PATH] = { 0 };
	if (GetModuleHandleExW(
			GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS
				| GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
			reinterpret_cast<LPCWSTR>(address),
			&module)
		&& module
		&& GetModuleFileNameW(module, path, MAX_PATH)) {
		const wchar_t *name = path;
		for (auto i = path; *i; ++i) {
			if (*i == L'\\' || *i == L'/') {
				name = i + 1;
			}
		}
		if (IsPythonModule(name)) {
			PythonFrames = true;
		}
		auto symbol = 0;
		char storage[sizeof(SYMBOL_INFO) + 256] = { 0 };
		const auto info = reinterpret_cast<SYMBOL_INFO*>(storage);
		info->SizeOfStruct = sizeof(SYMBOL_INFO);
		info->MaxNameLen = 255;
		auto displacement = DWORD64();
		if (SymFromAddr(GetCurrentProcess(), address, &displacement, info)
			&& info->Name[0]
			&& displacement < 0x10000) {
			symbol = 1;
		}
		if (symbol) {
			Append(
				"%ls+0x%llx %s+0x%llx\n",
				name,
				address - reinterpret_cast<DWORD64>(module),
				info->Name,
				displacement);
		} else {
			Append(
				"%ls+0x%llx\n",
				name,
				address - reinterpret_cast<DWORD64>(module));
		}
	} else {
		Append("0x%llx\n", address);
	}
}

void AppendHeader(const char *reason) {
	const auto base = reinterpret_cast<const char*>(GetModuleHandleW(nullptr));
	const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
	const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(
		base + dos->e_lfanew);
	SYSTEMTIME time;
	GetLocalTime(&time);
	Append(
		"exDesktop crash report\n"
		"======================\n"
		"Version: %s (base %s), Windows, build %08lx\n"
		"Time: %04d-%02d-%02d %02d:%02d:%02d, thread %lu\n"
		"Reason: %s\n",
		ExdVersion,
		AppVersionStr,
		nt->FileHeader.TimeDateStamp,
		int(time.wYear),
		int(time.wMonth),
		int(time.wDay),
		int(time.wHour),
		int(time.wMinute),
		int(time.wSecond),
		GetCurrentThreadId(),
		reason);
}

void AppendWalk(CONTEXT context) {
	const auto process = GetCurrentProcess();
	const auto thread = GetCurrentThread();
	auto frame = STACKFRAME64();
	frame.AddrPC.Offset = context.Rip;
	frame.AddrPC.Mode = AddrModeFlat;
	frame.AddrFrame.Offset = context.Rbp;
	frame.AddrFrame.Mode = AddrModeFlat;
	frame.AddrStack.Offset = context.Rsp;
	frame.AddrStack.Mode = AddrModeFlat;
	Append("\nFull stack (newest call first):\n");
	for (auto i = 0; i != 96; ++i) {
		if (!StackWalk64(
				IMAGE_FILE_MACHINE_AMD64,
				process,
				thread,
				&frame,
				&context,
				nullptr,
				SymFunctionTableAccess64,
				SymGetModuleBase64,
				nullptr)
			|| !frame.AddrPC.Offset) {
			break;
		}
		AppendAddress(frame.AddrPC.Offset);
	}
}

void AppendCaptured() {
	void *frames[96] = { nullptr };
	const auto count = RtlCaptureStackBackTrace(0, 96, frames, nullptr);
	Append("\nFull stack (newest call first):\n");
	for (auto i = 0; i != int(count); ++i) {
		AppendAddress(reinterpret_cast<DWORD64>(frames[i]));
	}
}

void AppendSourceLine() {
	const auto inPython = (PythonDepth.load() > 0) || PythonFrames;
	if (inPython) {
		Append(
			"Source: plugin %s, method %s\n",
			PluginId[0] ? PluginId : "unknown",
			PluginMethod[0] ? PluginMethod : "callback");
	} else if (PluginUiDepth.load() > 0) {
		Append(
			"Source: plugin %s, method ui\n",
			PluginUiId[0] ? PluginUiId : "unknown");
	} else {
		Append("Source: client\n");
	}
}

void AppendSource() {
	Append("\nLast actions (oldest first):\n");
	const auto now = NowMs();
	const auto last = NoteIndex.load();
	auto previous = -1;
	auto repeats = 0;
	const auto flush = [&] {
		if (previous < 0) {
			return;
		}
		const auto ago = now - NoteTimes[previous];
		if (repeats > 1) {
			Append(
				"  %lld.%03lld s before: %s (x%d)\n",
				ago / 1000,
				ago % 1000,
				Notes[previous],
				repeats);
		} else {
			Append(
				"  %lld.%03lld s before: %s\n",
				ago / 1000,
				ago % 1000,
				Notes[previous]);
		}
	};
	for (auto i = 0; i != kNotes; ++i) {
		const auto index = int((last + unsigned(i)) % kNotes);
		if (!Notes[index][0]) {
			continue;
		}
		if (previous >= 0 && !strcmp(Notes[previous], Notes[index])) {
			++repeats;
			continue;
		}
		flush();
		previous = index;
		repeats = 1;
	}
	flush();
}

void ScrubProfile(const wchar_t *path) {
	const auto length = wcslen(ProfileName);
	if (length < 2) {
		return;
	}
	const auto file = CreateFileW(
		path,
		GENERIC_READ | GENERIC_WRITE,
		0,
		nullptr,
		OPEN_EXISTING,
		FILE_ATTRIBUTE_NORMAL,
		nullptr);
	if (file == INVALID_HANDLE_VALUE) {
		return;
	}
	const auto size = GetFileSize(file, nullptr);
	const auto mapping = (size && size != INVALID_FILE_SIZE)
		? CreateFileMappingW(file, nullptr, PAGE_READWRITE, 0, 0, nullptr)
		: nullptr;
	if (mapping) {
		const auto view = static_cast<unsigned char*>(
			MapViewOfFile(mapping, FILE_MAP_WRITE, 0, 0, 0));
		if (view) {
			const auto bytes = length * 2;
			for (DWORD i = 0; i + bytes <= size; i += 2) {
				auto match = true;
				for (size_t j = 0; j != length; ++j) {
					const auto a = towlower(wchar_t(
						view[i + j * 2] | (view[i + j * 2 + 1] << 8)));
					if (a != towlower(ProfileName[j])) {
						match = false;
						break;
					}
				}
				if (match) {
					for (size_t j = 0; j != length; ++j) {
						view[i + j * 2] = 'x';
						view[i + j * 2 + 1] = 0;
					}
					i += DWORD(bytes) - 2;
				}
			}
			UnmapViewOfFile(view);
		}
		CloseHandle(mapping);
	}
	CloseHandle(file);
}

DWORD FaultThread = 0;

void Flush(EXCEPTION_POINTERS *pointers) {
	SYSTEMTIME time;
	GetLocalTime(&time);
	wchar_t name[MAX_PATH] = { 0 };
	CreateDirectoryW(FolderPath, nullptr);
	swprintf_s(
		name,
		L"%ls\\crash-%04d%02d%02d-%02d%02d%02d",
		FolderPath,
		int(time.wYear),
		int(time.wMonth),
		int(time.wDay),
		int(time.wHour),
		int(time.wMinute),
		int(time.wSecond));
	wchar_t text[MAX_PATH] = { 0 };
	swprintf_s(text, L"%ls.txt", name);
	const auto file = CreateFileW(
		text,
		GENERIC_WRITE,
		0,
		nullptr,
		CREATE_ALWAYS,
		FILE_ATTRIBUTE_NORMAL,
		nullptr);
	if (file != INVALID_HANDLE_VALUE) {
		auto written = DWORD();
		WriteFile(file, Buffer, DWORD(BufferSize), &written, nullptr);
		CloseHandle(file);
	}
	if (!pointers) {
		return;
	}
	wchar_t dumpPath[MAX_PATH] = { 0 };
	swprintf_s(dumpPath, L"%ls.dmp", name);
	const auto dump = CreateFileW(
		dumpPath,
		GENERIC_WRITE,
		0,
		nullptr,
		CREATE_ALWAYS,
		FILE_ATTRIBUTE_NORMAL,
		nullptr);
	if (dump != INVALID_HANDLE_VALUE) {
		auto info = MINIDUMP_EXCEPTION_INFORMATION();
		info.ThreadId = FaultThread ? FaultThread : GetCurrentThreadId();
		info.ExceptionPointers = pointers;
		info.ClientPointers = FALSE;
		MiniDumpWriteDump(
			GetCurrentProcess(),
			GetCurrentProcessId(),
			dump,
			MiniDumpNormal,
			&info,
			nullptr,
			nullptr);
		CloseHandle(dump);
		ScrubProfile(dumpPath);
	}
}

void InitSymbols() {
	static auto done = false;
	if (!done) {
		done = true;
		SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
		SymInitialize(GetCurrentProcess(), nullptr, TRUE);
	}
}

[[nodiscard]] const char *ExceptionText(DWORD code) {
	switch (code) {
	case EXCEPTION_ACCESS_VIOLATION: return "invalid memory access";
	case EXCEPTION_STACK_OVERFLOW: return "stack overflow, endless recursion";
	case EXCEPTION_INT_DIVIDE_BY_ZERO: return "division by zero";
	case EXCEPTION_ILLEGAL_INSTRUCTION: return "illegal instruction";
	case EXCEPTION_BREAKPOINT: return "failed check in the client code";
	case EXCEPTION_ARRAY_BOUNDS_EXCEEDED: return "array index out of range";
	case EXCEPTION_IN_PAGE_ERROR: return "file or disk read error";
	case 0xC0000409: return "stack buffer overrun";
	case 0xC0000374: return "heap corruption";
	case 0xE06D7363: return "unhandled C++ exception";
	}
	return "unknown exception";
}

void ReportException(EXCEPTION_POINTERS *pointers) {
	InitSymbols();
	const auto code = pointers->ExceptionRecord->ExceptionCode;
	char reason[160] = { 0 };
	if (code == EXCEPTION_ACCESS_VIOLATION
		&& pointers->ExceptionRecord->NumberParameters >= 2) {
		const auto target = DWORD64(
			pointers->ExceptionRecord->ExceptionInformation[1]);
		const auto kind = pointers->ExceptionRecord->ExceptionInformation[0];
		sprintf_s(
			reason,
			"%s 0x%llx%s (code 0x%08lx)",
			(kind == 8)
				? "jump to invalid code address"
				: (kind == 1)
				? "invalid memory write at address"
				: "invalid memory read at address",
			target,
			(target < 0x10000) ? ", null pointer" : "",
			code);
	} else {
		sprintf_s(reason, "%s (code 0x%08lx)", ExceptionText(code), code);
	}
	AppendHeader(reason);
	AppendSourceLine();
	Append("\nWhere it crashed:\n  ");
	AppendAddress(reinterpret_cast<DWORD64>(
		pointers->ExceptionRecord->ExceptionAddress));
	Append("\n");
	AppendWalk(*pointers->ContextRecord);
	AppendSource();
	Flush(pointers);
}

DWORD WINAPI ReportThread(LPVOID pointers) {
	ReportException(static_cast<EXCEPTION_POINTERS*>(pointers));
	return 0;
}

LONG WINAPI Filter(EXCEPTION_POINTERS *pointers) {
	if (InterlockedExchange(&Handling, 1)) {
		return EXCEPTION_CONTINUE_SEARCH;
	}
	FaultThread = GetCurrentThreadId();
	const auto thread = CreateThread(
		nullptr,
		4 * 1024 * 1024,
		ReportThread,
		pointers,
		0,
		nullptr);
	if (thread) {
		WaitForSingleObject(thread, 60 * 1000);
		CloseHandle(thread);
	} else {
		ReportException(pointers);
	}
	return EXCEPTION_CONTINUE_SEARCH;
}

void Abort(const char *reason) {
	if (InterlockedExchange(&Handling, 1)) {
		return;
	}
	InitSymbols();
	AppendHeader(reason);
	AppendSourceLine();
	Append("\n");
	AppendCaptured();
	AppendSource();
	Flush(nullptr);
}

void SignalHandler(int) {
	Abort("abort, the client stopped itself after a failed check");
}

void TerminateHandler() {
	Abort("unhandled C++ exception (terminate)");
	TerminateProcess(GetCurrentProcess(), 3);
}

void PureCallHandler() {
	Abort("pure virtual function call");
	TerminateProcess(GetCurrentProcess(), 3);
}

#else // Q_OS_WIN

// Report

char FolderPath[4096] = { 0 };
char Buffer[96 * 1024] = { 0 };
int BufferSize = 0;
std::atomic<int> Handling = 0;
bool PythonFrames = false;
char AltStack[64 * 1024];

void Append(const char *format, ...) {
	if (BufferSize >= int(sizeof(Buffer)) - 1) {
		return;
	}
	va_list args;
	va_start(args, format);
	const auto written = vsnprintf(
		Buffer + BufferSize,
		sizeof(Buffer) - BufferSize,
		format,
		args);
	va_end(args);
	BufferSize = (written < 0)
		? int(sizeof(Buffer)) - 1
		: std::min(int(sizeof(Buffer)) - 1, BufferSize + written);
}

[[nodiscard]] const char *BaseName(const char *path) {
	auto result = path;
	for (auto i = path; *i; ++i) {
		if (*i == '/') {
			result = i + 1;
		}
	}
	return result;
}

void AppendAddress(void *address) {
	auto info = Dl_info();
	if (dladdr(address, &info) && info.dli_fname) {
		const auto name = BaseName(info.dli_fname);
		if (strstr(name, "python") || strstr(name, "_extera")) {
			PythonFrames = true;
		}
		const auto offset = static_cast<const char*>(address)
			- static_cast<const char*>(info.dli_fbase);
		if (info.dli_sname && info.dli_saddr) {
			Append(
				"%s+0x%llx %s+0x%llx\n",
				name,
				(unsigned long long)offset,
				info.dli_sname,
				(unsigned long long)(static_cast<const char*>(address)
					- static_cast<const char*>(info.dli_saddr)));
		} else {
			Append("%s+0x%llx\n", name, (unsigned long long)offset);
		}
	} else {
		Append("%p\n", address);
	}
}

void AppendHeader(const char *reason) {
	const auto now = time(nullptr);
	auto parts = tm();
	localtime_r(&now, &parts);
	Append(
		"exDesktop crash report\n"
		"======================\n"
		"Version: %s (base %s), %s, build %s\n"
		"Time: %04d-%02d-%02d %02d:%02d:%02d\n"
		"Reason: %s\n",
		ExdVersion,
		AppVersionStr,
#ifdef Q_OS_MAC
		"macOS",
#else
		"Linux",
#endif
		ExdVersion,
		parts.tm_year + 1900,
		parts.tm_mon + 1,
		parts.tm_mday,
		parts.tm_hour,
		parts.tm_min,
		parts.tm_sec,
		reason);
}

void AppendStack() {
	void *frames[96] = { nullptr };
	const auto count = backtrace(frames, 96);
	Append("\nFull stack (newest call first):\n");
	for (auto i = 0; i < count; ++i) {
		AppendAddress(frames[i]);
	}
}

void AppendSourceLine() {
	const auto inPython = (PythonDepth.load() > 0) || PythonFrames;
	if (inPython) {
		Append(
			"Source: plugin %s, method %s\n",
			PluginId[0] ? PluginId : "unknown",
			PluginMethod[0] ? PluginMethod : "callback");
	} else if (PluginUiDepth.load() > 0) {
		Append(
			"Source: plugin %s, method ui\n",
			PluginUiId[0] ? PluginUiId : "unknown");
	} else {
		Append("Source: client\n");
	}
}

void AppendSource() {
	Append("\nLast actions (oldest first):\n");
	const auto now = NowMs();
	const auto last = NoteIndex.load();
	auto previous = -1;
	auto repeats = 0;
	const auto flush = [&] {
		if (previous < 0) {
			return;
		}
		const auto ago = now - NoteTimes[previous];
		if (repeats > 1) {
			Append(
				"  %lld.%03lld s before: %s (x%d)\n",
				ago / 1000,
				ago % 1000,
				Notes[previous],
				repeats);
		} else {
			Append(
				"  %lld.%03lld s before: %s\n",
				ago / 1000,
				ago % 1000,
				Notes[previous]);
		}
	};
	for (auto i = 0; i != kNotes; ++i) {
		const auto index = int((last + unsigned(i)) % kNotes);
		if (!Notes[index][0]) {
			continue;
		}
		if (previous >= 0 && !strcmp(Notes[previous], Notes[index])) {
			++repeats;
			continue;
		}
		flush();
		previous = index;
		repeats = 1;
	}
	flush();
}

void Flush() {
	mkdir(FolderPath, 0700);
	const auto now = time(nullptr);
	auto parts = tm();
	localtime_r(&now, &parts);
	char name[4096 + 64] = { 0 };
	snprintf(
		name,
		sizeof(name),
		"%s/crash-%04d%02d%02d-%02d%02d%02d.txt",
		FolderPath,
		parts.tm_year + 1900,
		parts.tm_mon + 1,
		parts.tm_mday,
		parts.tm_hour,
		parts.tm_min,
		parts.tm_sec);
	const auto file = open(name, O_WRONLY | O_CREAT | O_TRUNC, 0600);
	if (file >= 0) {
		auto left = BufferSize;
		auto from = Buffer;
		while (left > 0) {
			const auto written = write(file, from, left);
			if (written <= 0) {
				break;
			}
			left -= int(written);
			from += written;
		}
		close(file);
	}
}

[[nodiscard]] const char *SignalName(int signal) {
	switch (signal) {
	case SIGSEGV: return "invalid memory access (SIGSEGV)";
	case SIGBUS: return "invalid memory alignment or mapped file error (SIGBUS)";
	case SIGILL: return "illegal instruction (SIGILL)";
	case SIGFPE: return "arithmetic error, for example division by zero (SIGFPE)";
	case SIGABRT: return "abort, the client stopped itself after a failed check (SIGABRT)";
	}
	return "fatal signal";
}

void Write(const char *reason, void *address) {
	AppendHeader(reason);
	AppendSourceLine();
	if (address) {
		Append("Memory address: %p%s\n", address,
			(reinterpret_cast<uintptr_t>(address) < 0x10000)
				? ", null pointer"
				: "");
	}
	AppendStack();
	AppendSource();
	Flush();
}

void Handler(int signal, siginfo_t *info, void *) {
	if (!Handling.exchange(1)) {
		Write(SignalName(signal), info ? info->si_addr : nullptr);
	}
	::signal(signal, SIG_DFL);
	raise(signal);
}

void TerminateHandler() {
	if (!Handling.exchange(1)) {
		Write("unhandled C++ exception (terminate)", nullptr);
	}
	::signal(SIGABRT, SIG_DFL);
	abort();
}

#endif // Q_OS_WIN

[[nodiscard]] QString LegacyFolder() {
	return cWorkingDir() + u"exd_crashes"_q;
}

} // namespace

QString Folder() {
	return cWorkingDir() + u"crashes"_q;
}

void Note(const char *format, ...) {
	char text[kNoteSize] = { 0 };
	va_list args;
	va_start(args, format);
	vsnprintf(text, kNoteSize, format, args);
	va_end(args);
	char clean[kNoteSize] = { 0 };
	auto to = 0;
	for (auto from = 0; text[from] && to < kNoteSize - 1;) {
		if (!strncmp(text + from, "class ", 6)) {
			from += 6;
		} else if (!strncmp(text + from, "struct ", 7)) {
			from += 7;
		} else {
			clean[to++] = text[from++];
		}
	}
	const auto index = NoteIndex.fetch_add(1) % kNotes;
	memcpy(Notes[index], clean, kNoteSize);
	NoteTimes[index] = NowMs();
}

void NoteRequest(unsigned id) {
	auto from = std::begin(kTlNames);
	auto till = std::end(kTlNames);
	const auto i = std::lower_bound(from, till, id, [](
			const TlName &entry,
			unsigned value) {
		return entry.id < value;
	});
	if (i != till && i->id == id) {
		Note("server request %s", i->name);
	} else {
		Note("server request 0x%08x", id);
	}
}

void SetPluginContext(const QString &method, const QString &plugin) {
	CopyText(PluginMethod, sizeof(PluginMethod), method);
	CopyText(PluginId, sizeof(PluginId), plugin);
}

QString CurrentPluginId() {
	return QString::fromUtf8(PluginId);
}

void EnterPluginUi(const QString &plugin) {
	if (PluginUiDepth.fetch_add(1) == 0 || !PluginUiId[0]) {
		CopyText(PluginUiId, sizeof(PluginUiId), plugin);
	}
}

void LeavePluginUi() {
	if (PluginUiDepth.fetch_sub(1) <= 1) {
		PluginUiDepth = 0;
		PluginUiId[0] = 0;
	}
}

int PluginCrashCount(const QString &plugin, int days) {
	if (plugin.isEmpty()) {
		return 0;
	}
	const auto since = QDateTime::currentDateTime().addDays(-days);
	const auto needle = u"Source: plugin "_q + plugin + ',';
	auto result = 0;
	const auto list = QDir(Folder()).entryInfoList(
		{ u"crash-*.txt"_q },
		QDir::Files,
		QDir::Time);
	for (const auto &info : list) {
		if (info.lastModified() < since) {
			break;
		}
		auto file = QFile(info.absoluteFilePath());
		if (file.open(QIODevice::ReadOnly)
			&& QString::fromUtf8(file.read(4096)).contains(needle)) {
			++result;
		}
	}
	return result;
}

bool PluginCrashSince(const QDateTime &since) {
	auto list = QDir(Folder()).entryInfoList(
		{ u"crash-*.txt"_q },
		QDir::Files,
		QDir::Time);
	for (const auto &info : list) {
		if (info.lastModified() < since) {
			break;
		}
		auto file = QFile(info.absoluteFilePath());
		if (!file.open(QIODevice::ReadOnly)) {
			continue;
		}
		const auto text = QString::fromUtf8(file.read(4096));
		if (text.contains(u"Source: plugin "_q)) {
			return true;
		} else if (text.contains(u"Source: client"_q)) {
			return false;
		}
	}
	return false;
}

void EnterPython() {
	++PythonDepth;
}

void LeavePython() {
	if (--PythonDepth <= 0) {
		PythonDepth = 0;
		PluginMethod[0] = 0;
		PluginId[0] = 0;
	}
}

void Install() {
	{
		const auto version = Exd::Update::VersionText().toUtf8();
		const auto size = std::min(
			int(version.size()),
			int(sizeof(ExdVersion)) - 1);
		memcpy(ExdVersion, version.constData(), size);
		ExdVersion[size] = 0;
	}
#ifdef Q_OS_WIN
	const auto folder = QDir::toNativeSeparators(Folder()).toStdWString();
	if (folder.size() >= MAX_PATH) {
		return;
	}
	wcscpy_s(FolderPath, folder.c_str());
	const auto profile = QDir(QDir::homePath()).dirName().toStdWString();
	if (!profile.empty() && profile.size() < MAX_PATH) {
		wcscpy_s(ProfileName, profile.c_str());
	}
	SetUnhandledExceptionFilter(Filter);
	signal(SIGABRT, SignalHandler);
	std::set_terminate(TerminateHandler);
	_set_purecall_handler(PureCallHandler);
#else // Q_OS_WIN
	const auto folder = QFile::encodeName(Folder());
	if (folder.size() >= int(sizeof(FolderPath))) {
		return;
	}
	memcpy(FolderPath, folder.constData(), folder.size());
	FolderPath[folder.size()] = 0;
	void *warm[1];
	backtrace(warm, 1);
	auto stack = stack_t();
	stack.ss_sp = AltStack;
	stack.ss_size = sizeof(AltStack);
	stack.ss_flags = 0;
	sigaltstack(&stack, nullptr);
	struct sigaction action;
	memset(&action, 0, sizeof(action));
	action.sa_sigaction = Handler;
	action.sa_flags = SA_SIGINFO | SA_ONSTACK;
	sigemptyset(&action.sa_mask);
	for (const auto signal : { SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT }) {
		sigaction(signal, &action, nullptr);
	}
	std::set_terminate(TerminateHandler);
#endif // Q_OS_WIN
}

bool ClientCrashSince(const QDateTime &since) {
	auto list = QDir(Folder()).entryInfoList(
		{ u"crash-*.txt"_q },
		QDir::Files,
		QDir::Time);
	for (const auto &info : list) {
		if (info.lastModified() < since) {
			break;
		}
		auto file = QFile(info.absoluteFilePath());
		if (!file.open(QIODevice::ReadOnly)) {
			continue;
		}
		const auto text = QString::fromUtf8(file.read(4096));
		if (text.contains(u"Source: plugin "_q)) {
			return false;
		} else if (text.contains(u"Source: client"_q)) {
			return true;
		}
	}
	return false;
}

[[nodiscard]] QString SymbolMapPath() {
	const auto dir = QCoreApplication::applicationDirPath();
	for (const auto &path : {
			dir + u"/exd.map"_q,
			dir + u"/../Resources/exd.map"_q }) {
		if (QFile::exists(path)) {
			return path;
		}
	}
	return QString();
}

void Symbolize(const QString &path) {
	auto file = QFile(path);
	if (!file.open(QIODevice::ReadOnly)) {
		return;
	}
	auto text = QString::fromUtf8(file.readAll());
	file.close();
	if (text.contains(u"\nSymbols: "_q)) {
		return;
	}
	static const auto buildRe = QRegularExpression(
		u"^Version: .*build (\\S+)\\s*$"_q,
		QRegularExpression::MultilineOption);
	const auto build = buildRe.match(text);
	const auto mapPath = SymbolMapPath();
	if (!build.hasMatch() || mapPath.isEmpty()) {
		return;
	}
	auto mapFile = QFile(mapPath);
	if (!mapFile.open(QIODevice::ReadOnly)) {
		return;
	}
	const auto raw = qUncompress(mapFile.readAll());
	if (raw.size() < 16 || !raw.startsWith("EXD2")) {
		return;
	}
	const auto data = raw.constData();
	const auto size = uint64(raw.size());
	const auto read32 = [&](uint64 offset) {
		auto value = uint32();
		memcpy(&value, data + offset, 4);
		return value;
	};
	const auto idLength = uint64(read32(4));
	if (8 + idLength + 8 > size) {
		return;
	}
	const auto id = QString::fromUtf8(data + 8, int(idLength));
	if (id != build.captured(1)) {
		return;
	}
	const auto header = 8 + idLength;
	const auto count = uint64(read32(header));
	const auto blobSize = uint64(read32(header + 4));
	const auto table = header + 8;
	const auto blob = table + count * 8;
	if (blob + blobSize > size || !count) {
		return;
	}
	const auto module = QFileInfo(
		QCoreApplication::applicationFilePath()).fileName();
	const auto lineRe = QRegularExpression(
		u"^(\\s*)"_q
		+ QRegularExpression::escape(module)
		+ u"\\+0x([0-9a-fA-F]+)\\s*$"_q);
	auto lines = text.split('\n');
	auto changed = false;
	for (auto &line : lines) {
		const auto match = lineRe.match(line);
		if (!match.hasMatch()) {
			continue;
		}
		const auto address = match.captured(2).toULongLong(nullptr, 16);
		auto from = uint64(0);
		auto till = count;
		while (from < till) {
			const auto middle = (from + till) / 2;
			if (read32(table + middle * 8) <= address) {
				from = middle + 1;
			} else {
				till = middle;
			}
		}
		if (!from) {
			continue;
		}
		const auto nameOffset = uint64(read32(table + (from - 1) * 8 + 4));
		if (nameOffset >= blobSize) {
			continue;
		}
		const auto start = data + blob + nameOffset;
		const auto length = qstrnlen(start, int(blobSize - nameOffset));
		line += u"  "_q + QString::fromUtf8(start, int(length));
		changed = true;
	}
	if (!changed) {
		return;
	}
	for (auto i = 0; i != lines.size(); ++i) {
		if (lines[i].startsWith(u"Reason: "_q)) {
			lines.insert(i + 1, u"Symbols: resolved"_q);
			break;
		}
	}
	if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		file.write(lines.join('\n').toUtf8());
	}
}

std::optional<Report> TakeNewReport() {
	auto list = QDir(Folder()).entryInfoList(
		{ u"crash-*.txt"_q },
		QDir::Files,
		QDir::Time);
	list += QDir(LegacyFolder()).entryInfoList(
		{ u"crash-*.txt"_q },
		QDir::Files,
		QDir::Time);
	if (list.isEmpty()) {
		return std::nullopt;
	}
	ranges::sort(list, ranges::greater(), [](const QFileInfo &info) {
		return info.lastModified();
	});
	const auto latest = list.front().absoluteFilePath();
	QDir().mkpath(Folder());
	const auto marker = Folder() + u"/.seen"_q;
	auto seen = QFile(marker);
	if (seen.open(QIODevice::ReadOnly)) {
		const auto previous = QString::fromUtf8(seen.readAll());
		seen.close();
		if (previous == latest) {
			return std::nullopt;
		}
	} else {
		auto legacy = QFile(LegacyFolder() + u"/.seen"_q);
		if (legacy.open(QIODevice::ReadOnly)
			&& QString::fromUtf8(legacy.readAll()) == latest) {
			return std::nullopt;
		}
	}
	if (seen.open(QIODevice::WriteOnly)) {
		seen.write(latest.toUtf8());
		seen.close();
	}
	Symbolize(latest);
	auto result = Report{ .path = latest };
	const auto dump = latest.left(latest.size() - 4) + u".dmp"_q;
	if (QFile::exists(dump)) {
		result.dump = dump;
	}
	auto file = QFile(latest);
	if (file.open(QIODevice::ReadOnly)) {
		const auto lines = QString::fromUtf8(file.readAll()).split('\n');
		for (const auto &line : lines) {
			if (line.startsWith(u"Time: "_q)) {
				result.time = line.mid(6).section(',', 0, 0).trimmed();
			} else if (line.startsWith(u"Reason: "_q)) {
				result.reason = line.mid(8).section(" (code", 0, 0).trimmed();
			} else if (line.startsWith(u"Source: plugin "_q)) {
				result.pluginCrash = true;
				result.plugin = line.mid(15).section(',', 0, 0).trimmed();
				result.method = line.section(u", method "_q, 1).trimmed();
			} else if (line.startsWith(u"time "_q)) {
				result.time = line.mid(5).section(',', 0, 0).trimmed();
			} else if (line.startsWith(u"reason "_q)) {
				result.reason = line.mid(7).trimmed();
			} else if (line.startsWith(u"source plugin "_q)) {
				result.pluginCrash = true;
				result.plugin = line.mid(14).trimmed();
			}
		}
	}
	return result;
}

} // namespace Exd::CrashLog
