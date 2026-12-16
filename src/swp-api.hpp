/*
Stream Watchparty OBS Plugin
Copyright (C) 2026 Stream Watchparty <support@streamwatchparty.com>

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#pragma once

#include <QByteArray>
#include <QList>
#if !defined(_WIN32) && !defined(__APPLE__)
#include <QNetworkAccessManager>
#endif
#include <QObject>
#include <QString>
#include <functional>

struct SwpRoomInfo {
	QString id;
	QString title;
	bool isPrivate = false;
	QString url;
};

struct SwpStatusPayload {
	QString username;
	bool eligible = false;
	QString eligibilityReason;
	QString rtmpServerUrl;
	QString streamKey;
	QString targetRoomId;
	QString sharePolicy = QStringLiteral("all_rooms_ok");
	QString liveRoomUrl;
	bool isLive = false;
	QString lastKillReason;
	int viewerCount = 0;
	QString studioUrl;
	QList<SwpRoomInfo> hostedRooms;
};

struct SwpHttpRequest {
	QString method;
	QString path;
	QByteArray body;
	QString pluginToken;
	int timeoutMs = 10000;
};

struct SwpHttpResponse {
	int statusCode = 0;
	QByteArray body;
	QString transportError;
};

using SwpHttpCallback = std::function<void(const SwpHttpResponse &)>;

class SwpApi : public QObject {
	Q_OBJECT

public:
	explicit SwpApi(QObject *parent = nullptr);

	void startPluginLink(const QString &deviceName);
	void pollPluginLink(const QString &code);
	void fetchMe(const QString &pluginToken);
	void saveConfig(const QString &pluginToken, const QString &targetRoomId,
			const QString &sharePolicy = QString());
	void disconnectToken(const QString &pluginToken);

signals:
	void linkStarted(const QString &code, const QString &verifyUrl);
	void linkPollResult(const QString &status, const QString &pluginToken);
	void statusLoaded(const SwpStatusPayload &payload);
	void authInvalid(const QString &message);
	void configSaved();
	void apiError(const QString &message);

private:
#if !defined(_WIN32) && !defined(__APPLE__)
	QNetworkAccessManager *nam_ = nullptr;
#endif

	void sendRequest(const SwpHttpRequest &req, SwpHttpCallback cb);
	QString parseErrorDetail(const QByteArray &raw, const QString &fallback) const;
};
