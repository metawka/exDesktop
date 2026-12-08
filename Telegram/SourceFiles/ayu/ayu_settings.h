// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#pragma once

#include "exd/exd_config.h"

class MessageShotSettings final {
public:
	[[nodiscard]] bool showBackground() const { return Exd::Bool(u"exd_shot_background"_q); }
	void setShowBackground(bool v) { Set(u"exd_shot_background"_q, v); }
	[[nodiscard]] bool showDate() const { return Exd::Bool(u"exd_shot_date"_q); }
	void setShowDate(bool v) { Set(u"exd_shot_date"_q, v); }
	[[nodiscard]] bool showReactions() const { return Exd::Bool(u"exd_shot_reactions"_q); }
	void setShowReactions(bool v) { Set(u"exd_shot_reactions"_q, v); }
	[[nodiscard]] bool showHeaderDecorations() const { return Exd::Bool(u"exd_shot_header"_q); }
	void setShowHeaderDecorations(bool v) { Set(u"exd_shot_header"_q, v); }
	[[nodiscard]] bool showColorfulReplies() const { return Exd::Bool(u"exd_shot_colorful_replies"_q); }
	void setShowColorfulReplies(bool v) { Set(u"exd_shot_colorful_replies"_q, v); }
	[[nodiscard]] bool revealSpoilers() const { return Exd::Bool(u"exd_shot_spoilers"_q); }
	void setRevealSpoilers(bool v) { Set(u"exd_shot_spoilers"_q, v); }
	[[nodiscard]] bool blurNames() const { return Exd::Bool(u"exd_shot_blur_names"_q); }
	void setBlurNames(bool v) { Set(u"exd_shot_blur_names"_q, v); }
	[[nodiscard]] bool blurUserpics() const { return Exd::Bool(u"exd_shot_blur_userpics"_q); }
	void setBlurUserpics(bool v) { Set(u"exd_shot_blur_userpics"_q, v); }

	[[nodiscard]] int embeddedThemeType() const { return Exd::Int(u"exd_shot_embedded_type"_q); }
	[[nodiscard]] uint32 embeddedThemeAccentColor() const { return uint32(Exd::String(u"exd_shot_embedded_accent"_q).toULongLong()); }
	[[nodiscard]] uint64 cloudThemeId() const { return Exd::String(u"exd_shot_cloud_id"_q).toULongLong(); }
	[[nodiscard]] uint64 cloudThemeAccessHash() const { return Exd::String(u"exd_shot_cloud_hash"_q).toULongLong(); }
	[[nodiscard]] uint64 cloudThemeDocumentId() const { return Exd::String(u"exd_shot_cloud_document"_q).toULongLong(); }
	[[nodiscard]] QString cloudThemeTitle() const { return Exd::String(u"exd_shot_cloud_title"_q); }
	[[nodiscard]] uint64 cloudThemeAccountId() const { return Exd::String(u"exd_shot_cloud_account"_q).toULongLong(); }

	void setEmbeddedTheme(int type, uint32 accent) {
		clearTheme();
		Exd::Config::Instance().setInt(u"exd_shot_embedded_type"_q, type);
		Exd::Config::Instance().setString(u"exd_shot_embedded_accent"_q, QString::number(accent));
	}
	void setCloudTheme(uint64 accountId, uint64 id, uint64 accessHash, uint64 documentId, const QString &title) {
		clearTheme();
		auto &config = Exd::Config::Instance();
		config.setString(u"exd_shot_cloud_account"_q, QString::number(accountId));
		config.setString(u"exd_shot_cloud_id"_q, QString::number(id));
		config.setString(u"exd_shot_cloud_hash"_q, QString::number(accessHash));
		config.setString(u"exd_shot_cloud_document"_q, QString::number(documentId));
		config.setString(u"exd_shot_cloud_title"_q, title);
	}
	void clearTheme() {
		auto &config = Exd::Config::Instance();
		config.setInt(u"exd_shot_embedded_type"_q, -1);
		config.setString(u"exd_shot_embedded_accent"_q, QString());
		for (const auto &key : { u"exd_shot_cloud_account"_q, u"exd_shot_cloud_id"_q, u"exd_shot_cloud_hash"_q, u"exd_shot_cloud_document"_q, u"exd_shot_cloud_title"_q }) {
			config.setString(key, QString());
		}
	}

private:
	static void Set(const QString &key, bool value) {
		Exd::Config::Instance().setBool(key, value);
	}

};

class AyuSettings final {
public:
	[[nodiscard]] static AyuSettings &getInstance() {
		static auto result = AyuSettings();
		return result;
	}
	[[nodiscard]] MessageShotSettings &messageShotSettings() {
		return _shot;
	}
	[[nodiscard]] bool simpleQuotesAndReplies() const {
		return Exd::Bool(u"disable_colorful_replies"_q);
	}
	void setSimpleQuotesAndReplies(bool value) {
		Exd::Config::Instance().setBool(u"disable_colorful_replies"_q, value);
	}

private:
	MessageShotSettings _shot;

};
