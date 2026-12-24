#include "exd/exd_config.h"

#include "exd/exd_secure.h"

#include <QtCore/QJsonDocument>

#include <map>
#include <set>
#include <QtCore/QFile>
#include <QtCore/QSaveFile>
#include <QtCore/QDir>
#ifdef Q_OS_WIN
#include <windows.h>
#include <DbgHelp.h>
#endif
#include <rpl/combine.h>
#include <crl/crl_time.h>

namespace Exd {
namespace {

constexpr auto kSaveDelay = crl::time(1000);

[[nodiscard]] const QJsonObject &Defaults() {
	static const auto result = QJsonObject{
		{ u"translate_button"_q, true },
		{ u"translate_chats"_q, false },
		{ u"translate_provider"_q, 0 },
		{ u"smooth_scroll_speed"_q, 1 },
		{ u"translate_follow_app"_q, false },
		{ u"exd_hidden_topics"_q, QString() },
		{ u"exd_shot_background"_q, true },
		{ u"exd_shot_date"_q, true },
		{ u"exd_shot_reactions"_q, true },
		{ u"exd_shot_header"_q, true },
		{ u"exd_shot_colorful_replies"_q, true },
		{ u"exd_shot_spoilers"_q, false },
		{ u"exd_shot_blur_names"_q, false },
		{ u"exd_shot_blur_userpics"_q, false },
		{ u"exd_shot_embedded_type"_q, -1 },
		{ u"exd_shot_embedded_accent"_q, QString() },
		{ u"exd_shot_cloud_account"_q, QString() },
		{ u"exd_shot_cloud_id"_q, QString() },
		{ u"exd_shot_cloud_hash"_q, QString() },
		{ u"exd_shot_cloud_document"_q, QString() },
		{ u"exd_shot_cloud_title"_q, QString() },
		{ u"disable_number_rounding"_q, false },
		{ u"time_with_seconds"_q, true },
		{ u"filter_zalgo"_q, true },
		{ u"download_boost"_q, 0 },
		{ u"upload_boost"_q, false },
		{ u"relative_last_seen"_q, false },
		{ u"hide_phone"_q, true },
		{ u"hide_phone_mode"_q, 0 },
		{ u"ayu_features"_q, false },
		{ u"ayu_ghost"_q, false },
		{ u"ayu_ghost_read"_q, true },
		{ u"ayu_ghost_stories"_q, true },
		{ u"ayu_ghost_online"_q, true },
		{ u"ayu_ghost_typing"_q, true },
		{ u"ayu_ghost_offline"_q, true },
		{ u"ayu_ghost_read_after"_q, true },
		{ u"ayu_save_deleted"_q, true },
		{ u"ghost_read"_q, false },
		{ u"ghost_stories"_q, false },
		{ u"ghost_online"_q, false },
		{ u"ghost_typing"_q, false },
		{ u"ghost_offline"_q, false },
		{ u"ayu_keep_deleted"_q, false },
		{ u"plugins_guard"_q, 0 },
		{ u"ai_chat_main"_q, true },
		{ u"ayu_edit_history"_q, true },
		{ u"guard_llm_provider"_q, 0 },
		{ u"guard_llm_key"_q, QString() },
		{ u"guard_llm_model"_q, QString() },
		{ u"guard_llm_endpoint"_q, QString() },
		{ u"port_llm_provider"_q, 0 },
		{ u"port_llm_key"_q, QString() },
		{ u"port_llm_model"_q, QString() },
		{ u"port_llm_endpoint"_q, QString() },
		{ u"port_llm_mode"_q, 0 },
		{ u"port_check_mode"_q, 0 },
		{ u"port_check_seen"_q, false },
		{ u"guard_model_check"_q, 0 },
		{ u"guard_model_version"_q, QString() },
		{ u"plugins_guard_blocked"_q, QString() },
		{ u"ayu_save_bots"_q, true },
		{ u"ayu_bypass_protection"_q, true },
		{ u"deleted_mark"_q, 2 },
		{ u"translucent_deleted"_q, false },
		{ u"disable_colorful_replies"_q, false },
		{ u"install_conf"_q, QString() },
		{ u"show_id_dc"_q, 1 },

		{ u"avatar_corners"_q, 28 },
		{ u"bubble_radius"_q, 16 },
		{ u"single_corner_radius"_q, true },
		{ u"hide_status"_q, false },
		{ u"hide_stories"_q, false },
		{ u"sender_mini_avatars"_q, false },
		{ u"folder_title_style"_q, 0 },
		{ u"folder_counter"_q, 0 },
		{ u"hide_all_chats"_q, false },
		{ u"streamer_mode"_q, false },
		{ u"streamer_full"_q, false },
		{ u"streamer_capture"_q, 0 },
		{ u"menu_order"_q, QString() },
		{ u"menu_hidden"_q, QString() },
		{ u"streamer_name"_q, true },
		{ u"streamer_avatar"_q, true },
		{ u"streamer_profile"_q, true },
		{ u"streamer_phone"_q, 0 },
		{ u"streamer_username"_q, 0 },
		{ u"streamer_id"_q, 0 },
		{ u"streamer_private_avatar"_q, true },
		{ u"streamer_private_name"_q, true },
		{ u"streamer_private_text"_q, true },
		{ u"streamer_bots_avatar"_q, true },
		{ u"streamer_bots_name"_q, true },
		{ u"streamer_bots_text"_q, true },
		{ u"streamer_groups_avatar"_q, true },
		{ u"streamer_groups_name"_q, true },
		{ u"streamer_groups_text"_q, true },
		{ u"streamer_channels_avatar"_q, false },
		{ u"streamer_channels_name"_q, false },
		{ u"streamer_channels_text"_q, true },
		{ u"streamer_shown"_q, QString() },
		{ u"streamer_hidden"_q, QString() },
		{ u"streamer_notifications_off"_q, true },
		{ u"streamer_everywhere"_q, false },
		{ u"streamer_presets"_q, QString() },
		{ u"streamer_hotkey"_q, QString() },
		{ u"streamer_hotkey_shot"_q, QString() },
		{ u"feed_in_menu"_q, true },
		{ u"feed_wide_posts"_q, true },
		{ u"wide_posts_group"_q, true },
		{ u"feed_unread_counter"_q, true },
		{ u"feed_include_archived"_q, true },
		{ u"feed_hidden"_q, QString() },
		{ u"feed_categories"_q, QString() },
		{ u"feed_category"_q, 0 },
		{ u"system_emoji"_q, false },

		{ u"sticker_size"_q, 14 },
		{ u"sticker_time"_q, 0 },
		{ u"unlimited_recent_stickers"_q, true },
		{ u"hide_reactions_private"_q, false },
		{ u"hide_reactions_groups"_q, false },
		{ u"hide_reactions_channels"_q, false },
		{ u"double_click_incoming"_q, 0 },
		{ u"double_click_outgoing"_q, 0 },
		{ u"right_click_incoming"_q, 5 },
		{ u"right_click_outgoing"_q, 5 },
		{ u"disable_notification_delay"_q, false },
		{ u"disable_telegram_ai"_q, false },
		{ u"disable_greeting_sticker"_q, false },
		{ u"comma_after_mention"_q, false },
		{ u"hide_copy_toast"_q, false },
		{ u"capture_protection"_q, false },
		{ u"hide_spam_emoji_status"_q, false },
		{ u"kpm_notice_ack"_q, false },
		{ u"md3_home"_q, true },
		{ u"md3_home_clock"_q, true },
		{ u"md3_home_summary"_q, true },
		{ u"md3_home_waiting"_q, true },
		{ u"md3_home_recommendations"_q, true },
		{ u"md3_home_reveal"_q, false },
		{ u"sbx_leak_tokens"_q, false },
		{ u"exd_profile_music_card"_q, true },
		{ u"player_lyrics"_q, true },
		{ u"player_side_hidden"_q, false },
		{ u"keep_locally_peers"_q, QString() },
		{ u"chars_counter"_q, true },
		{ u"select_service"_q, true },
		{ u"gif_bot"_q, QString() },
		{ u"favorite_emoji"_q, QString() },
		{ u"auto_update"_q, 1 },
		{ u"plugins_no_auto_safe"_q, false },
		{ u"quote_reply"_q, false },
		{ u"name_accent"_q, false },
		{ u"inline_math"_q, true },
		{ u"inline_calc"_q, true },
		{ u"inline_currency"_q, true },
		{ u"inline_units"_q, true },
		{ u"inline_time"_q, true },
		{ u"inline_grouping"_q, false },
		{ u"inline_radians"_q, false },
		{ u"inline_measure"_q, 0 },
		{ u"inline_money"_q, QString() },
		{ u"hide_send_as"_q, false },
		{ u"remove_message_tail"_q, false },
		{ u"edited_icon"_q, true },
		{ u"online_indicator"_q, true },
		{ u"forward_count"_q, true },
		{ u"hide_share_button"_q, false },
		{ u"menu_copy_photo"_q, true },
		{ u"menu_save"_q, true },
		{ u"menu_repeat"_q, false },
		{ u"menu_quick_row"_q, true },
		{ u"menu_quick_items"_q, u"reply,delete,copy,forward,pin"_q },
		{ u"menu_history"_q, true },
		{ u"menu_details"_q, true },
		{ u"always_send_hd"_q, true },
		{ u"video_seek_step"_q, 5 },
		{ u"prefer_original_quality"_q, true },
		{ u"pause_on_minimize_video"_q, false },
		{ u"pause_on_minimize_voice"_q, false },
		{ u"pause_on_minimize_round"_q, false },

		{ u"md3_switches"_q, true },
		{ u"md3_switches_muted"_q, false },
		{ u"md3_sliders"_q, true },
		{ u"md3"_q, true },
		{ u"md3_google_sans"_q, true },
		{ u"md3_grouped"_q, true },
		{ u"md3_icons"_q, true },
		{ u"icon_pack"_q, -1 },
		{ u"icon_base"_q, u""_q },
		{ u"icon_layers"_q, u""_q },
		{ u"winter_mode"_q, 0 },
		{ u"chat_rules"_q, u""_q },
		{ u"editor_sound"_q, false },
		{ u"winter_snow"_q, true },
		{ u"winter_hat"_q, true },
		{ u"winter_density"_q, 1 },
		{ u"exd_update_attempt"_q, u""_q },
		{ u"exd_update_attempts"_q, 0 },
		{ u"smooth_scroll"_q, true },
		{ u"exd_text_preview"_q, true },
		{ u"md3_intro_shown"_q, false },
		{ u"md3_rounded_selection"_q, true },
		{ u"md3_floating_field"_q, true },
		{ u"md3_drawer_corners"_q, true },
		{ u"md3_expressive"_q, true },
		{ u"exd_sync_auto"_q, false },
		{ u"exd_sync_keys"_q, false },
		{ u"exd_sync_date"_q, 0 },
		{ u"exd_presets_changed"_q, 0 },
		{ u"exd_update_beta"_q, false },
		{ u"exd_update_skip"_q, QString() },
		{ u"custom_chat_themes"_q, true },
		{ u"app_icon"_q, QString() },
		{ u"app_icon_square"_q, false },
		{ u"full_members"_q, true },
		{ u"ws_proxy"_q, true },
		{ u"ws_proxy_secret"_q, QString() },
		{ u"ws_proxy_port"_q, 0 },
		{ u"ws_proxy_dc_ip"_q, QString() },
		{ u"ws_proxy_buf_kb"_q, 256 },
		{ u"ws_proxy_pool"_q, 4 },
		{ u"ws_proxy_cf"_q, true },
		{ u"ws_proxy_cf_domain"_q, QString() },
		{ u"ws_proxy_cf_worker"_q, QString() },
		{ u"ws_proxy_h2"_q, true },
		{ u"ws_proxy_secure"_q, true },
		{ u"ws_proxy_fake_tls"_q, QString() },
		{ u"ws_proxy_log"_q, false },
		{ u"wizard_shown"_q, false },
		{ u"changelog_seen"_q, 0 },
		{ u"notify_sound"_q, QString() },
		{ u"local_premium_emoji"_q, true },
		{ u"local_premium"_q, false },
		{ u"local_folder_tags"_q, false },
		{ u"premium_no_ads"_q, true },
		{ u"transcribe_provider"_q, 0 },
		{ u"premium_wizard_shown"_q, false },
		{ u"poll_results_before_voting"_q, true },
		{ u"bottom_button"_q, 0 },
		{ u"exd_round_size"_q, 0 },
		{ u"wide_posts"_q, false },
		{ u"ai_chat_key"_q, QString() },
		{ u"ai_chat_model"_q, 0 },
		{ u"ai_chat_role"_q, 0 },
		{ u"ai_chat_history"_q, 3 },
		{ u"ai_chat_streaming"_q, true },
		{ u"ai_chat_temperature"_q, 10 },
		{ u"plugins_enabled"_q, true },
		{ u"plugins_pinned"_q, QString() },
		{ u"plugins_developer_mode"_q, false },
		{ u"plugins_compact_view"_q, false },
		{ u"plugins_window_sort"_q, 0 },
		{ u"exd_paste_guard"_q, true },
		{ u"exd_link_hint"_q, true },
		{ u"exd_keyword_radar"_q, false },
		{ u"exd_noise_collapse"_q, false },
		{ u"exd_save_ttl"_q, false },
		{ u"exd_radar_name"_q, true },
		{ u"exd_radar_words"_q, QString() },
		{ u"ai_chat_llm_provider"_q, 0 },
		{ u"ai_chat_llm_key"_q, QString() },
		{ u"ai_chat_llm_model"_q, QString() },
		{ u"ai_chat_llm_endpoint"_q, QString() },
		{ u"plugins_unknown_sources"_q, false },
		{ u"settings_wide"_q, true },
		{ u"settings_wide_intro_shown"_q, false },
		{ u"plugins_safe_mode"_q, false },
		{ u"plugins_guard_level"_q, 0 },
	};
	return result;
}

} // namespace

Config &Config::Instance() {
	static const auto result = new Config();
	return *result;
}

Config::Config()
: _saveTimer([=] { saveNow(); }) {
}

void Config::setWorkingDir(const QString &path) {
	const auto old = path + u"tdata/extera.json"_q;
	_path = path + u"tdata/exd.json"_q;
	if (!QFile::exists(_path)
		&& QFile::exists(old)
		&& !QFile::copy(old, _path)) {
		_path = old;
	}
	_loaded = false;
	_values = QJsonObject();
	load();
}

QString Config::path() const {
	return _path;
}

void Config::load() {
	if (_loaded) {
		return;
	}
	if (_path.isEmpty()) {
		return;
	}
	_loaded = true;
	auto file = QFile(path());
	if (!file.open(QIODevice::ReadOnly)) {
		return;
	}
	const auto document = QJsonDocument::fromJson(file.readAll());
	if (document.isObject()) {
		_values = document.object();
		_values.remove(u"local_premium_emoji"_q);
	}
	const auto old = [&](const QString &key, bool fallback) {
		return _values.contains(key)
			? _values.value(key).toBool()
			: fallback;
	};
	if (!_values.contains(u"migrated_local_premium"_q)) {
		_values.insert(u"local_premium"_q, false);
		_values.insert(u"migrated_local_premium"_q, true);
	}
	const auto features = old(u"ayu_features"_q, false);
	if (!_values.contains(u"ayu_keep_deleted"_q)) {
		_values.insert(
			u"ayu_keep_deleted"_q,
			features && old(u"ayu_save_deleted"_q, true));
	}
	if (!_values.contains(u"ghost_read"_q)) {
		const auto ghost = features && old(u"ayu_ghost"_q, false);
		for (const auto &key : {
				u"read"_q,
				u"stories"_q,
				u"online"_q,
				u"typing"_q,
				u"offline"_q }) {
			_values.insert(
				u"ghost_"_q + key,
				ghost && old(u"ayu_ghost_"_q + key, true));
		}
	}
}

void Config::applyInstallChoice(const QStringList &paths) {
	load();
	for (const auto &path : paths) {
		auto file = QFile(path);
		if (!file.open(QIODevice::ReadOnly)) {
			continue;
		}
		const auto content = QString::fromUtf8(file.readAll()).trimmed();
		const auto stored = _values.value(u"install_conf"_q).toString();
		if (content.isEmpty() || stored == content) {
			return;
		} else if (stored.isEmpty() && !_values.isEmpty()) {
			setString(u"install_conf"_q, content);
			return;
		}
		for (const auto &line : content.split('\n')) {
			const auto parts = line.trimmed().split('=');
			if (parts.size() != 2) {
				continue;
			} else if (parts[0] == u"ayu"_q) {
				setBool(u"ayu_features"_q, parts[1] == u"1"_q);
				setBool(u"ayu_keep_deleted"_q, parts[1] == u"1"_q);
			}
		}
		setString(u"install_conf"_q, content);
		return;
	}
}

QJsonValue Config::valueOf(const QString &key) const {
	return value(key);
}

void Config::setValue(const QString &key, QJsonValue value) {
	set(key, std::move(value));
}

QJsonValue Config::value(const QString &key) const {
	const_cast<Config*>(this)->load();
	const auto i = _values.constFind(key);
	if (i != _values.constEnd()) {
		if (Secure::IsSecretConfigKey(key)
			&& Secure::IsSealed(i->toString())) {
			const auto plain = Secure::Unseal(i->toString());
			if (!plain) {
				return QString();
			}
			return *plain;
		}
		return *i;
	}
	return Defaults().value(key);
}

void Config::set(const QString &key, QJsonValue value) {
	if (key == u"local_premium_emoji"_q) {
		return;
	}
	load();
	if (value == Defaults().value(key)) {
		if (!_values.contains(key)) {
			return;
		}
		_values.remove(key);
	} else if (_values.value(key) == value) {
		return;
	} else {
		_values.insert(key, value);
	}
	const auto mode = (key == u"streamer_mode"_q)
		|| key.startsWith(u"ghost_"_q);
	_saveTimer.callOnce(mode ? crl::time(50) : kSaveDelay);
	_changes.fire_copy(key);
}

bool Config::boolValue(const QString &key) const {
	return value(key).toBool();
}

int Config::intValue(const QString &key) const {
	return value(key).toInt();
}

QString Config::stringValue(const QString &key) const {
	return value(key).toString();
}

void Config::setBool(const QString &key, bool value) {
	set(key, value);
}

void Config::setInt(const QString &key, int value) {
	set(key, value);
}

void Config::setString(const QString &key, const QString &value) {
	set(key, value);
}

rpl::producer<bool> Config::boolChanges(const QString &key) const {
	return rpl::single(
		boolValue(key)
	) | rpl::then(_changes.events(
	) | rpl::filter(
		rpl::mappers::_1 == key
	) | rpl::map([=] {
		return boolValue(key);
	})) | rpl::distinct_until_changed();
}

rpl::producer<QString> Config::stringChanges(const QString &key) const {
	return rpl::single(
		stringValue(key)
	) | rpl::then(_changes.events(
	) | rpl::filter(
		rpl::mappers::_1 == key
	) | rpl::map([=] {
		return stringValue(key);
	})) | rpl::distinct_until_changed();
}

rpl::producer<int> Config::intChanges(const QString &key) const {
	return rpl::single(
		intValue(key)
	) | rpl::then(_changes.events(
	) | rpl::filter(
		rpl::mappers::_1 == key
	) | rpl::map([=] {
		return intValue(key);
	})) | rpl::distinct_until_changed();
}

rpl::producer<QString> Config::changes() const {
	return _changes.events();
}

QByteArray Config::exportJson() const {
	const_cast<Config*>(this)->load();
	auto values = _values;
	for (const auto &key : _values.keys()) {
		if (Secure::IsSecretConfigKey(key)) {
			values.remove(key);
		}
	}
	return QJsonDocument(values).toJson(QJsonDocument::Indented);
}

bool Config::importJson(const QByteArray &data) {
	const auto document = QJsonDocument::fromJson(data);
	if (!document.isObject()) {
		return false;
	}
	load();
	const auto imported = document.object();
	for (auto i = imported.begin(); i != imported.end(); ++i) {
		if (Defaults().contains(i.key())) {
			set(i.key(), i.value());
		}
	}
	return true;
}

void Config::reset() {
	load();
	const auto keys = _values.keys();
	for (const auto &key : keys) {
		set(key, Defaults().value(key));
	}
}

void Config::saveNow() {
	_saveTimer.cancel();
	if (_path.isEmpty()) {
		return;
	}
	auto file = QSaveFile(path());
	if (!file.open(QIODevice::WriteOnly)) {
		return;
	}
	auto values = _values;
	for (auto i = values.begin(); i != values.end(); ++i) {
		if (Secure::IsSecretConfigKey(i.key()) && i.value().isString()) {
			const auto sealed = Secure::Seal(i.value().toString());
			if (!sealed.isEmpty() && !Secure::IsSealed(sealed)) {
				return;
			}
			*i = sealed;
		}
	}
	file.write(QJsonDocument(values).toJson(QJsonDocument::Indented));
	file.commit();
}

bool IsBoolKey(const QString &key) {
	return Defaults().value(key).isBool();
}

#ifdef Q_OS_WIN
namespace {

using MiniDumpWriteDumpType = BOOL(WINAPI*)(
	HANDLE,
	DWORD,
	HANDLE,
	MINIDUMP_TYPE,
	PMINIDUMP_EXCEPTION_INFORMATION,
	PMINIDUMP_USER_STREAM_INFORMATION,
	PMINIDUMP_CALLBACK_INFORMATION);

wchar_t DumpFolder[MAX_PATH] = { 0 };
MiniDumpWriteDumpType DumpWriter = nullptr;
LPTOP_LEVEL_EXCEPTION_FILTER PreviousFilter = nullptr;

LONG WINAPI WriteCrashDump(EXCEPTION_POINTERS *info) {
	static volatile LONG entered = 0;
	if (DumpWriter && !InterlockedExchange(&entered, 1)) {
		SYSTEMTIME time;
		GetLocalTime(&time);
		wchar_t path[MAX_PATH + 64] = { 0 };
		swprintf_s(
			path,
			L"%sexd-%04d%02d%02d-%02d%02d%02d.dmp",
			DumpFolder,
			time.wYear,
			time.wMonth,
			time.wDay,
			time.wHour,
			time.wMinute,
			time.wSecond);
		const auto file = CreateFileW(
			path,
			GENERIC_WRITE,
			0,
			nullptr,
			CREATE_ALWAYS,
			FILE_ATTRIBUTE_NORMAL,
			nullptr);
		if (file != INVALID_HANDLE_VALUE) {
			auto exception = MINIDUMP_EXCEPTION_INFORMATION();
			exception.ThreadId = GetCurrentThreadId();
			exception.ExceptionPointers = info;
			exception.ClientPointers = FALSE;
			DumpWriter(
				GetCurrentProcess(),
				GetCurrentProcessId(),
				file,
				MINIDUMP_TYPE(MiniDumpWithIndirectlyReferencedMemory
					| MiniDumpWithThreadInfo
					| MiniDumpWithUnloadedModules),
				info ? &exception : nullptr,
				nullptr,
				nullptr);
			CloseHandle(file);
		}
	}
	return PreviousFilter
		? PreviousFilter(info)
		: EXCEPTION_CONTINUE_SEARCH;
}

} // namespace

void InstallCrashDumps(const QString &folder) {
	QDir().mkpath(folder);
	const auto native = QDir::toNativeSeparators(folder).toStdWString();
	if (native.size() + 1 >= MAX_PATH) {
		return;
	}
	wcscpy_s(DumpFolder, native.c_str());
	if (const auto library = LoadLibraryW(L"dbghelp.dll")) {
		DumpWriter = reinterpret_cast<MiniDumpWriteDumpType>(
			GetProcAddress(library, "MiniDumpWriteDump"));
	}
	if (DumpWriter) {
		PreviousFilter = SetUnhandledExceptionFilter(WriteCrashDump);
	}
}
#else
void InstallCrashDumps(const QString &folder) {
}
#endif

bool Bool(const QString &key) {
	return Config::Instance().boolValue(key);
}

int Int(const QString &key) {
	return Config::Instance().intValue(key);
}

QString String(const QString &key) {
	return Config::Instance().stringValue(key);
}

bool AyuEnabled(const QString &key) {
	return Bool(key);
}

const QStringList &GhostKeys() {
	static const auto result = QStringList{
		u"ghost_read"_q,
		u"ghost_stories"_q,
		u"ghost_online"_q,
		u"ghost_typing"_q,
		u"ghost_offline"_q,
	};
	return result;
}

void SetGhostAll(bool enabled) {
	for (const auto &key : GhostKeys()) {
		Config::Instance().setBool(key, enabled);
	}
}

rpl::producer<bool> GhostActiveValue() {
	auto list = std::vector<rpl::producer<bool>>();
	for (const auto &key : GhostKeys()) {
		list.push_back(Config::Instance().boolChanges(key));
	}
	return rpl::combine(
		std::move(list)
	) | rpl::map([](const std::vector<bool> &values) {
		return std::any_of(values.begin(), values.end(), [](bool v) { return v; });
	}) | rpl::distinct_until_changed();
}

[[nodiscard]] std::map<uint64, crl::time> &GhostReadAllowed() {
	static auto result = std::map<uint64, crl::time>();
	return result;
}

void DropExpiredGhostReads() {
	const auto now = crl::now();
	auto &allowed = GhostReadAllowed();
	for (auto i = allowed.begin(); i != allowed.end();) {
		if (i->second < now) {
			i = allowed.erase(i);
		} else {
			++i;
		}
	}
}

void AllowGhostRead(uint64 peerId) {
	DropExpiredGhostReads();
	GhostReadAllowed()[peerId] = crl::now() + 10 * crl::time(1000);
}

bool ConsumeGhostRead(uint64 peerId) {
	DropExpiredGhostReads();
	return GhostReadAllowed().erase(peerId) > 0;
}

bool GhostActive() {
	for (const auto &key : GhostKeys()) {
		if (Bool(key)) {
			return true;
		}
	}
	return false;
}

[[nodiscard]] bool GhostOption(const QString &key) {
	return Bool(key);
}

bool GhostRead() {
	return GhostOption(u"ghost_read"_q);
}

bool GhostStories() {
	return GhostOption(u"ghost_stories"_q);
}

bool KeepLocallyFor(uint64 peerId) {
	return String(u"keep_locally_peers"_q).split(
		',',
		Qt::SkipEmptyParts).contains(QString::number(peerId));
}

void SetKeepLocallyFor(uint64 peerId, bool value) {
	auto list = String(u"keep_locally_peers"_q).split(
		',',
		Qt::SkipEmptyParts);
	const auto key = QString::number(peerId);
	if (value == list.contains(key)) {
		return;
	}
	if (value) {
		list.push_back(key);
	} else {
		list.removeAll(key);
	}
	Config::Instance().setString(u"keep_locally_peers"_q, list.join(','));
}

bool GhostOnline() {
	return GhostOption(u"ghost_online"_q);
}

bool GhostTyping() {
	return GhostOption(u"ghost_typing"_q);
}

bool GhostOffline() {
	return GhostOption(u"ghost_offline"_q);
}

bool GhostReadAfterAction() {
	return Bool(u"ayu_ghost_read_after"_q);
}

bool SaveDeleted() {
	return Bool(u"ayu_keep_deleted"_q);
}

int RecentStickersLimit(int serverLimit) {
	return Bool(u"unlimited_recent_stickers"_q)
		? std::max(serverLimit, 200)
		: serverLimit;
}

} // namespace Exd
