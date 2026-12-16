/*
Stream Watchparty OBS Plugin
Copyright (C) 2026 Stream Watchparty <support@streamwatchparty.com>

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#include "swp-api.hpp"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QPointer>
#include <QUrl>
#include <string>
#include <thread>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <vector>
#include <windows.h>
#include <winhttp.h>
#elif defined(__APPLE__)
#include <curl/curl.h>
#else
#include <QNetworkReply>
#include <QNetworkRequest>
#endif

namespace {
#ifdef _WIN32
const char *kApiHost = "streamwatchparty.com";
#else
const char *kApiBase = "https://streamwatchparty.com";
const char *kUserAgent = "StreamWatchparty-OBS/1.0.6";
#endif

QString sanitizeHeaderToken(const QString &raw)
{
	QString out;
	out.reserve(raw.size());
	for (QChar ch : raw) {
		unsigned int u = ch.unicode();
		if (u >= 0x21 && u <= 0x7E) {
			out.append(ch);
		}
	}
	return out;
}

#if defined(_WIN32) || defined(__APPLE__)
constexpr qsizetype kMaxRespBytes = 2 * 1024 * 1024;

void dispatchResponse(QPointer<SwpApi> self, SwpHttpCallback cb, SwpHttpResponse resp)
{
	QCoreApplication *app = QCoreApplication::instance();
	if (!app || !self) {
		return;
	}
	auto fn = [self, cb, resp]() {
		if (self && cb) {
			cb(resp);
		}
	};
	QMetaObject::invokeMethod(app, fn, Qt::QueuedConnection);
}
#endif

#ifdef _WIN32
struct WinHttpHandle {
	HINTERNET h = nullptr;
	explicit WinHttpHandle(HINTERNET handle) : h(handle) {}
	~WinHttpHandle()
	{
		if (h) {
			WinHttpCloseHandle(h);
		}
	}
	WinHttpHandle(const WinHttpHandle &) = delete;
	WinHttpHandle &operator=(const WinHttpHandle &) = delete;
};

QString winHttpErrMsg(const QString &prefix)
{
	DWORD err = GetLastError();
	return QStringLiteral("%1 (%2)").arg(prefix).arg(err);
}

SwpHttpResponse runWinHttpRequest(const SwpHttpRequest &req)
{
	SwpHttpResponse resp;
	LPCWSTR ua = L"StreamWatchparty-OBS/1.0.6";
	DWORD autoAccess = WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY;
	WinHttpHandle session(WinHttpOpen(ua, autoAccess, nullptr, nullptr, 0));
	if (!session.h) {
		DWORD defAccess = WINHTTP_ACCESS_TYPE_DEFAULT_PROXY;
		session.h = WinHttpOpen(ua, defAccess, nullptr, nullptr, 0);
	}
	if (!session.h) {
		resp.transportError = winHttpErrMsg(QStringLiteral("HTTP open failed"));
		return resp;
	}

	int ms = req.timeoutMs;
	WinHttpSetTimeouts(session.h, ms, ms, ms, ms);

	std::wstring wHost = QString::fromUtf8(kApiHost).toStdWString();
	INTERNET_PORT port = INTERNET_DEFAULT_HTTPS_PORT;
	WinHttpHandle conn(WinHttpConnect(session.h, wHost.c_str(), port, 0));
	if (!conn.h) {
		resp.transportError = winHttpErrMsg(QStringLiteral("Connect failed"));
		return resp;
	}

	std::wstring wMeth = req.method.toStdWString();
	std::wstring wPath = req.path.toStdWString();
	DWORD reqFlags = WINHTTP_FLAG_SECURE;
	LPCWSTR mPtr = wMeth.c_str();
	LPCWSTR pPtr = wPath.c_str();
	WinHttpHandle reqH(WinHttpOpenRequest(conn.h, mPtr, pPtr, nullptr, nullptr, nullptr, reqFlags));
	if (!reqH.h) {
		resp.transportError = winHttpErrMsg(QStringLiteral("OpenRequest failed"));
		return resp;
	}

	DWORD redirPolicy = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
	WinHttpSetOption(reqH.h, WINHTTP_OPTION_REDIRECT_POLICY, &redirPolicy, sizeof(redirPolicy));

	std::wstring wHeaders;
	if (req.method == QStringLiteral("POST")) {
		wHeaders += L"Content-Type: application/json\r\n";
	}
	QString safeTok = sanitizeHeaderToken(req.pluginToken);
	if (!safeTok.isEmpty()) {
		wHeaders += L"X-SWP-Plugin-Token: ";
		wHeaders += safeTok.toStdWString();
		wHeaders += L"\r\n";
	}

	LPCWSTR hdrPtr = wHeaders.empty() ? nullptr : wHeaders.c_str();
	DWORD hdrLen = static_cast<DWORD>(wHeaders.size());
	DWORD bodyLen = static_cast<DWORD>(req.body.size());
	LPVOID bodyPtr = bodyLen > 0 ? const_cast<char *>(req.body.constData()) : nullptr;

	if (!WinHttpSendRequest(reqH.h, hdrPtr, hdrLen, bodyPtr, bodyLen, bodyLen, 0)) {
		resp.transportError = winHttpErrMsg(QStringLiteral("HTTPS request failed"));
		return resp;
	}
	if (!WinHttpReceiveResponse(reqH.h, nullptr)) {
		resp.transportError = winHttpErrMsg(QStringLiteral("HTTPS response failed"));
		return resp;
	}

	DWORD statusFlags = WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER;
	DWORD status = 0;
	DWORD statusSize = sizeof(status);
	if (!WinHttpQueryHeaders(reqH.h, statusFlags, nullptr, &status, &statusSize, nullptr)) {
		resp.transportError = winHttpErrMsg(QStringLiteral("HTTP status failed"));
		return resp;
	}
	resp.statusCode = static_cast<int>(status);

	for (;;) {
		DWORD avail = 0;
		if (!WinHttpQueryDataAvailable(reqH.h, &avail)) {
			resp.transportError = winHttpErrMsg(QStringLiteral("HTTP read failed"));
			return resp;
		}
		if (avail == 0) {
			break;
		}
		if (resp.body.size() + static_cast<qsizetype>(avail) > kMaxRespBytes) {
			resp.transportError = QStringLiteral("Response too large.");
			return resp;
		}
		std::vector<char> chunk(avail);
		DWORD readBytes = 0;
		if (!WinHttpReadData(reqH.h, chunk.data(), avail, &readBytes)) {
			resp.transportError = winHttpErrMsg(QStringLiteral("HTTP read failed"));
			return resp;
		}
		if (readBytes == 0) {
			break;
		}
		resp.body.append(chunk.data(), static_cast<qsizetype>(readBytes));
	}
	return resp;
}
#elif defined(__APPLE__)
size_t curlWriteCb(char *ptr, size_t size, size_t nmemb, void *userdata)
{
	size_t total = size * nmemb;
	auto *out = static_cast<QByteArray *>(userdata);
	if (!out || total == 0) {
		return 0;
	}
	if (out->size() + static_cast<qsizetype>(total) > kMaxRespBytes) {
		return 0;
	}
	out->append(ptr, static_cast<qsizetype>(total));
	return total;
}

SwpHttpResponse runCurlRequest(const SwpHttpRequest &req)
{
	SwpHttpResponse resp;
	CURL *curl = curl_easy_init();
	if (!curl) {
		resp.transportError = QStringLiteral("Could not initialize HTTP client.");
		return resp;
	}

	std::string urlStr = (QString::fromUtf8(kApiBase) + req.path).toStdString();
	curl_easy_setopt(curl, CURLOPT_URL, urlStr.c_str());
	curl_easy_setopt(curl, CURLOPT_USERAGENT, kUserAgent);
	curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, static_cast<long>(req.timeoutMs));
	curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, static_cast<long>(req.timeoutMs));
	curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L);
	curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
	curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
#ifdef CURLOPT_PROTOCOLS_STR
	curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "https");
#endif
	curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curlWriteCb);
	curl_easy_setopt(curl, CURLOPT_WRITEDATA, &resp.body);

	struct curl_slist *hdrs = nullptr;
	if (req.method == QStringLiteral("POST")) {
		hdrs = curl_slist_append(hdrs, "Content-Type: application/json");
	}
	std::string tokHdr;
	QString safeTok = sanitizeHeaderToken(req.pluginToken);
	if (!safeTok.isEmpty()) {
		tokHdr = "X-SWP-Plugin-Token: " + safeTok.toStdString();
		hdrs = curl_slist_append(hdrs, tokHdr.c_str());
	}
	if (hdrs) {
		curl_easy_setopt(curl, CURLOPT_HTTPHEADER, hdrs);
	}

	std::string bodyStr(req.body.constData(), static_cast<size_t>(req.body.size()));
	if (req.method == QStringLiteral("POST")) {
		curl_easy_setopt(curl, CURLOPT_POST, 1L);
		curl_easy_setopt(curl, CURLOPT_POSTFIELDS, bodyStr.c_str());
		curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, static_cast<long>(bodyStr.size()));
	}

	CURLcode res = curl_easy_perform(curl);
	long httpCode = 0;
	curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &httpCode);
	resp.statusCode = static_cast<int>(httpCode);
	if (res != CURLE_OK) {
		resp.transportError = QString::fromUtf8(curl_easy_strerror(res));
	}
	if (hdrs) {
		curl_slist_free_all(hdrs);
	}
	curl_easy_cleanup(curl);
	return resp;
}
#endif
} // namespace

#if defined(_WIN32) || defined(__APPLE__)
SwpApi::SwpApi(QObject *parent) : QObject(parent) {}
#else
SwpApi::SwpApi(QObject *parent) : QObject(parent), nam_(new QNetworkAccessManager(this)) {}
#endif

void SwpApi::sendRequest(const SwpHttpRequest &req, SwpHttpCallback cb)
{
#ifdef _WIN32
	QPointer<SwpApi> self(this);
	std::thread([self, req, cb]() {
		SwpHttpResponse resp = runWinHttpRequest(req);
		dispatchResponse(self, cb, resp);
	}).detach();
#elif defined(__APPLE__)
	QPointer<SwpApi> self(this);
	std::thread([self, req, cb]() {
		SwpHttpResponse resp = runCurlRequest(req);
		dispatchResponse(self, cb, resp);
	}).detach();
#else
	QUrl url(QString::fromUtf8(kApiBase) + req.path);
	QNetworkRequest netReq(url);
	netReq.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
	if (req.method == QStringLiteral("POST")) {
		netReq.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
	}
	netReq.setRawHeader("User-Agent", kUserAgent);
	QString safeTok = sanitizeHeaderToken(req.pluginToken);
	if (!safeTok.isEmpty()) {
		netReq.setRawHeader("X-SWP-Plugin-Token", safeTok.toUtf8());
	}
	netReq.setTransferTimeout(req.timeoutMs);

	QNetworkReply *reply = nullptr;
	if (req.method == QStringLiteral("POST")) {
		reply = nam_->post(netReq, req.body);
	} else {
		reply = nam_->get(netReq);
	}
	QPointer<SwpApi> self(this);
	connect(reply, &QNetworkReply::finished, this, [self, reply, cb]() {
		reply->deleteLater();
		if (!self || !cb) {
			return;
		}
		SwpHttpResponse resp;
		resp.statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		resp.body = reply->readAll();
		if (reply->error() != QNetworkReply::NoError) {
			resp.transportError = reply->errorString();
		}
		cb(resp);
	});
#endif
}

QString SwpApi::parseErrorDetail(const QByteArray &raw, const QString &fallback) const
{
	QJsonParseError perr{};
	QJsonDocument doc = QJsonDocument::fromJson(raw, &perr);
	if (perr.error == QJsonParseError::NoError && doc.isObject()) {
		QString detail = doc.object().value(QStringLiteral("detail")).toString().trimmed();
		if (!detail.isEmpty()) {
			return detail;
		}
	}
	return fallback;
}

void SwpApi::startPluginLink(const QString &deviceName)
{
	QJsonObject body;
	QString dev = deviceName.isEmpty() ? QStringLiteral("OBS Studio") : deviceName;
	body.insert(QStringLiteral("device_name"), dev);

	SwpHttpRequest req;
	req.method = QStringLiteral("POST");
	req.path = QStringLiteral("/api/studio/plugin-link/start");
	req.body = QJsonDocument(body).toJson(QJsonDocument::Compact);
	req.timeoutMs = 10000;

	sendRequest(req, [this](const SwpHttpResponse &resp) {
		if (!resp.transportError.isEmpty() || resp.statusCode < 200 || resp.statusCode >= 300) {
			QString fallback = resp.transportError;
			if (fallback.isEmpty()) {
				fallback = QStringLiteral("HTTP error %1").arg(resp.statusCode);
			}
			emit apiError(parseErrorDetail(resp.body, fallback));
			return;
		}
		QJsonDocument doc = QJsonDocument::fromJson(resp.body);
		if (!doc.isObject()) {
			emit apiError(QStringLiteral("Unexpected response starting plugin link."));
			return;
		}
		QJsonObject obj = doc.object();
		QString code = obj.value(QStringLiteral("code")).toString().trimmed();
		QString verifyUrl = obj.value(QStringLiteral("verify_url")).toString().trimmed();
		if (code.isEmpty() || verifyUrl.isEmpty()) {
			emit apiError(QStringLiteral("Server did not return a link code."));
			return;
		}
		emit linkStarted(code, verifyUrl);
	});
}

void SwpApi::pollPluginLink(const QString &code)
{
	QString enc = QString::fromUtf8(QUrl::toPercentEncoding(code));
	SwpHttpRequest req;
	req.method = QStringLiteral("GET");
	req.path = QStringLiteral("/api/studio/plugin-link/poll?code=") + enc;
	req.timeoutMs = 10000;

	sendRequest(req, [this](const SwpHttpResponse &resp) {
		if (!resp.transportError.isEmpty() || resp.statusCode < 200 || resp.statusCode >= 300) {
			return;
		}
		QJsonDocument doc = QJsonDocument::fromJson(resp.body);
		if (!doc.isObject()) {
			return;
		}
		QJsonObject obj = doc.object();
		QString st = obj.value(QStringLiteral("status")).toString().trimmed();
		QString tok = obj.value(QStringLiteral("plugin_token")).toString().trimmed();
		if (!st.isEmpty()) {
			emit linkPollResult(st, tok);
		}
	});
}

void SwpApi::fetchMe(const QString &pluginToken)
{
	SwpHttpRequest req;
	req.method = QStringLiteral("GET");
	req.path = QStringLiteral("/api/studio/plugin/me");
	req.pluginToken = pluginToken;
	req.timeoutMs = 10000;

	sendRequest(req, [this](const SwpHttpResponse &resp) {
		if (resp.statusCode == 401 || resp.statusCode == 403) {
			QString fallback = QStringLiteral("Plugin session expired. Please reconnect.");
			emit authInvalid(parseErrorDetail(resp.body, fallback));
			return;
		}
		if (!resp.transportError.isEmpty() || resp.statusCode < 200 || resp.statusCode >= 300) {
			QString fallback = resp.transportError;
			if (fallback.isEmpty()) {
				fallback = QStringLiteral("HTTP error %1").arg(resp.statusCode);
			}
			emit apiError(parseErrorDetail(resp.body, fallback));
			return;
		}
		QJsonDocument doc = QJsonDocument::fromJson(resp.body);
		if (!doc.isObject()) {
			emit apiError(QStringLiteral("Unexpected response loading Studio status."));
			return;
		}
		QJsonObject obj = doc.object();
		QJsonObject userObj = obj.value(QStringLiteral("user")).toObject();
		QJsonObject eligObj = obj.value(QStringLiteral("eligibility")).toObject();

		SwpStatusPayload p;
		p.username = userObj.value(QStringLiteral("username")).toString().trimmed();
		p.eligible = eligObj.value(QStringLiteral("eligible")).toBool(false);
		p.eligibilityReason = eligObj.value(QStringLiteral("reason")).toString().trimmed();
		p.rtmpServerUrl = obj.value(QStringLiteral("rtmp_server_url")).toString().trimmed();
		p.streamKey = obj.value(QStringLiteral("stream_key")).toString().trimmed();
		p.targetRoomId = obj.value(QStringLiteral("target_room_id")).toString().trimmed();
		QString policy = obj.value(QStringLiteral("share_policy")).toString().trimmed();
		p.sharePolicy = policy.isEmpty() ? QStringLiteral("all_rooms_ok") : policy;
		p.liveRoomUrl = obj.value(QStringLiteral("live_room_url")).toString().trimmed();
		p.isLive = obj.value(QStringLiteral("is_live")).toBool(false);
		p.lastKillReason = obj.value(QStringLiteral("last_kill_reason")).toString().trimmed();
		p.viewerCount = obj.value(QStringLiteral("viewer_count")).toInt(0);
		p.studioUrl = obj.value(QStringLiteral("studio_url")).toString().trimmed();

		QJsonArray roomsArr = obj.value(QStringLiteral("hosted_rooms")).toArray();
		for (const QJsonValue val : roomsArr) {
			QJsonObject rObj = val.toObject();
			SwpRoomInfo rm;
			rm.id = rObj.value(QStringLiteral("id")).toString().trimmed();
			rm.title = rObj.value(QStringLiteral("title")).toString().trimmed();
			rm.isPrivate = rObj.value(QStringLiteral("is_private")).toBool(false);
			rm.url = rObj.value(QStringLiteral("url")).toString().trimmed();
			if (!rm.id.isEmpty()) {
				p.hostedRooms.append(rm);
			}
		}
		emit statusLoaded(p);
	});
}

void SwpApi::saveConfig(const QString &pluginToken, const QString &targetRoomId, const QString &sharePolicy)
{
	QJsonObject body;
	body.insert(QStringLiteral("target_room_id"), targetRoomId);
	if (!sharePolicy.isEmpty()) {
		body.insert(QStringLiteral("share_policy"), sharePolicy);
	}

	SwpHttpRequest req;
	req.method = QStringLiteral("POST");
	req.path = QStringLiteral("/api/studio/plugin/config");
	req.body = QJsonDocument(body).toJson(QJsonDocument::Compact);
	req.pluginToken = pluginToken;
	req.timeoutMs = 10000;

	sendRequest(req, [this](const SwpHttpResponse &resp) {
		if (!resp.transportError.isEmpty() || resp.statusCode < 200 || resp.statusCode >= 300) {
			QString fallback = resp.transportError;
			if (fallback.isEmpty()) {
				fallback = QStringLiteral("HTTP error %1").arg(resp.statusCode);
			}
			emit apiError(parseErrorDetail(resp.body, fallback));
			return;
		}
		emit configSaved();
	});
}

void SwpApi::disconnectToken(const QString &pluginToken)
{
	if (pluginToken.isEmpty()) {
		return;
	}
	SwpHttpRequest req;
	req.method = QStringLiteral("POST");
	req.path = QStringLiteral("/api/studio/plugin/disconnect");
	req.body = QByteArrayLiteral("{}");
	req.pluginToken = pluginToken;
	req.timeoutMs = 6000;

	sendRequest(req, SwpHttpCallback{});
}
