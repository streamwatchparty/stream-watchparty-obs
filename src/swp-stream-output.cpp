/*
Stream Watchparty OBS Plugin
Copyright (C) 2026 Stream Watchparty <support@streamwatchparty.com>

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#include "swp-stream-output.hpp"

#include <QMetaObject>
#include <QStringList>
#include <obs-module.h>
#include <plugin-support.h>

namespace {
struct EncoderCandidate {
	const char *id;
	const char *label;
	bool hardware;
};

EncoderCandidate pickBestH264Encoder(bool forceSoftware)
{
	static const EncoderCandidate kCandidates[] = {
		{"obs_nvenc_h264_tex", "NVENC", true},
		{"jim_nvenc", "NVENC", true},
		{"ffmpeg_nvenc", "NVENC", true},
		{"h264_texture_amf", "AMD AMF", true},
		{"obs_qsv11_v2", "QuickSync", true},
		{"obs_qsv11", "QuickSync", true},
		{"com.apple.videotoolbox.videoencoder.ave.avc", "VideoToolbox", true},
		{"com.apple.videotoolbox.videoencoder.h264.gva", "VideoToolbox", true},
		{"obs_x264", "x264", false},
	};

	if (forceSoftware) {
		return {"obs_x264", "x264", false};
	}

	QStringList available;
	size_t idx = 0;
	const char *encId = nullptr;
	while (obs_enum_encoder_types(idx++, &encId)) {
		if (encId) {
			available.append(QString::fromUtf8(encId));
		}
	}

	for (const EncoderCandidate &cand : kCandidates) {
		if (available.contains(QString::fromUtf8(cand.id))) {
			return cand;
		}
	}
	return {"obs_x264", "x264", false};
}

const char *pickAudioEncoder()
{
	size_t idx = 0;
	const char *encId = nullptr;
	QStringList available;
	while (obs_enum_encoder_types(idx++, &encId)) {
		if (encId) {
			available.append(QString::fromUtf8(encId));
		}
	}
	if (available.contains(QStringLiteral("ffmpeg_aac"))) {
		return "ffmpeg_aac";
	}
	if (available.contains(QStringLiteral("CoreAudio_AAC"))) {
		return "CoreAudio_AAC";
	}
	for (const QString &name : available) {
		if (name.contains(QStringLiteral("aac"), Qt::CaseInsensitive)) {
			if (name == QStringLiteral("libfdk_aac")) {
				return "libfdk_aac";
			}
		}
	}
	return "ffmpeg_aac";
}

bool hasInvalidControlOrSpace(const QString &s)
{
	for (QChar ch : s) {
		unsigned int u = ch.unicode();
		if (u <= 0x20 || u == 0x7F) {
			return true;
		}
	}
	return false;
}

bool isSafeRtmpUrl(const QString &url)
{
	if (url.isEmpty() || hasInvalidControlOrSpace(url)) {
		return false;
	}
	bool isRtmp = url.startsWith(QStringLiteral("rtmp://"), Qt::CaseInsensitive);
	bool isRtmps = url.startsWith(QStringLiteral("rtmps://"), Qt::CaseInsensitive);
	if (!isRtmp && !isRtmps) {
		return false;
	}
	int schemeLen = isRtmps ? 8 : 7;
	return url.size() > schemeLen;
}
} // namespace

SwpStreamOutput::SwpStreamOutput(QObject *parent) : QObject(parent), statsTimer_(new QTimer(this))
{
	statsTimer_->setInterval(1000);
	connect(statsTimer_, &QTimer::timeout, this, &SwpStreamOutput::sampleBitrate);
}

SwpStreamOutput::~SwpStreamOutput()
{
	shutdown();
}

bool SwpStreamOutput::isActive() const
{
	return active_ || (output_ && obs_output_active(output_));
}

bool SwpStreamOutput::start(const QString &rtmpServerUrl, const QString &streamKey, bool fps60,
			    bool preferSoftwareFallback)
{
	QString server = rtmpServerUrl.trimmed();
	QString key = streamKey.trimmed();
	if (shuttingDown_ || server.isEmpty() || key.isEmpty()) {
		return false;
	}
	if (!isSafeRtmpUrl(server) || hasInvalidControlOrSpace(key)) {
		obs_log(LOG_WARNING, "Rejected invalid RTMP server URL or stream key");
		return false;
	}
	if (isActive()) {
		return true;
	}

	releaseHandles();

	lastServer_ = server;
	lastKey_ = key;
	lastFps60_ = fps60;

	EncoderCandidate vCand = pickBestH264Encoder(preferSoftwareFallback);
	usedHardware_ = vCand.hardware;
	encoderLabel_ = QString::fromUtf8(vCand.label);

	obs_data_t *vSettings = obs_data_create();
	obs_data_set_string(vSettings, "rate_control", "CBR");
	obs_data_set_int(vSettings, "bitrate", fps60 ? 2500 : 2200);
	obs_data_set_int(vSettings, "keyint_sec", 2);
	obs_data_set_string(vSettings, "profile", "main");
	obs_data_set_int(vSettings, "bf", 0);
	obs_data_set_int(vSettings, "bframe_ref_mode", 0);
	bool isVideoToolbox = QString::fromUtf8(vCand.id).startsWith(QStringLiteral("com.apple.videotoolbox."));
	if (isVideoToolbox) {
		obs_data_set_bool(vSettings, "bframes", false);
	} else {
		obs_data_set_int(vSettings, "bframes", 0);
	}
	if (!vCand.hardware) {
		obs_data_set_string(vSettings, "preset", "veryfast");
		obs_data_set_string(vSettings, "tune", "zerolatency");
	}

	videoEncoder_ = obs_video_encoder_create(vCand.id, "swp_video_720p", vSettings, nullptr);
	obs_data_release(vSettings);

	if (!videoEncoder_ && vCand.hardware) {
		obs_log(LOG_WARNING, "Hardware encoder %s failed to create; falling back to obs_x264", vCand.id);
		return start(lastServer_, lastKey_, fps60, true);
	}
	if (!videoEncoder_) {
		obs_log(LOG_ERROR, "Failed to create video encoder for 720p Watchparty output");
		releaseHandles();
		return false;
	}

	obs_encoder_set_scaled_size(videoEncoder_, 1280, 720);
	obs_encoder_set_video(videoEncoder_, obs_get_video());

	if (!fps60) {
		struct obs_video_info ovi = {};
		if (obs_get_video_info(&ovi) && ovi.fps_den > 0) {
			double fps = static_cast<double>(ovi.fps_num) / static_cast<double>(ovi.fps_den);
			if (fps >= 50.0) {
				obs_encoder_set_frame_rate_divisor(videoEncoder_, 2);
			}
		}
	}

	obs_data_t *aSettings = obs_data_create();
	obs_data_set_int(aSettings, "bitrate", 128);
	audioEncoder_ = obs_audio_encoder_create(pickAudioEncoder(), "swp_audio_128k", aSettings, 0, nullptr);
	obs_data_release(aSettings);

	if (!audioEncoder_) {
		obs_log(LOG_ERROR, "Failed to create audio encoder for Watchparty output");
		releaseHandles();
		return false;
	}
	obs_encoder_set_audio(audioEncoder_, obs_get_audio());

	obs_data_t *sSettings = obs_data_create();
	obs_data_set_string(sSettings, "server", lastServer_.toUtf8().constData());
	obs_data_set_string(sSettings, "key", lastKey_.toUtf8().constData());
	service_ = obs_service_create("rtmp_custom", "swp_rtmp_service", sSettings, nullptr);
	obs_data_release(sSettings);

	output_ = obs_output_create("rtmp_output", "swp_rtmp_output", nullptr, nullptr);
	if (!service_ || !output_) {
		obs_log(LOG_ERROR, "Failed to create RTMP output or service");
		releaseHandles();
		return false;
	}

	obs_output_set_video_encoder(output_, videoEncoder_);
	obs_output_set_audio_encoder(output_, audioEncoder_, 0);
	obs_output_set_service(output_, service_);

	signal_handler_t *sh = obs_output_get_signal_handler(output_);
	if (sh) {
		signal_handler_connect(sh, "start", onOutputStart, this);
		signal_handler_connect(sh, "stop", onOutputStop, this);
		signal_handler_connect(sh, "reconnect", onOutputReconnect, this);
		signal_handler_connect(sh, "reconnect_success", onOutputReconnectSuccess, this);
	}

	if (!obs_output_start(output_)) {
		const char *err = obs_output_get_last_error(output_);
		obs_log(LOG_WARNING, "obs_output_start failed (%s): %s", vCand.id, err ? err : "unknown error");
		releaseHandles();
		if (usedHardware_ && !preferSoftwareFallback) {
			return start(lastServer_, lastKey_, fps60, true);
		}
		return false;
	}

	active_ = true;
	prevBytes_ = 0;
	bitrateKbps_ = 0;
	statsTimer_->start();
	return true;
}

void SwpStreamOutput::stop()
{
	statsTimer_->stop();
	bitrateKbps_ = 0;
	if (output_ && obs_output_active(output_)) {
		obs_output_stop(output_);
	} else {
		active_ = false;
		releaseHandles();
	}
}

void SwpStreamOutput::shutdown()
{
	shuttingDown_ = true;
	statsTimer_->stop();
	active_ = false;
	if (output_) {
		signal_handler_t *sh = obs_output_get_signal_handler(output_);
		if (sh) {
			signal_handler_disconnect(sh, "start", onOutputStart, this);
			signal_handler_disconnect(sh, "stop", onOutputStop, this);
			signal_handler_disconnect(sh, "reconnect", onOutputReconnect, this);
			signal_handler_disconnect(sh, "reconnect_success", onOutputReconnectSuccess, this);
		}
		if (obs_output_active(output_)) {
			obs_output_force_stop(output_);
		}
	}
	releaseHandles();
}

void SwpStreamOutput::releaseHandles()
{
	if (output_) {
		signal_handler_t *sh = obs_output_get_signal_handler(output_);
		if (sh) {
			signal_handler_disconnect(sh, "start", onOutputStart, this);
			signal_handler_disconnect(sh, "stop", onOutputStop, this);
			signal_handler_disconnect(sh, "reconnect", onOutputReconnect, this);
			signal_handler_disconnect(sh, "reconnect_success", onOutputReconnectSuccess, this);
		}
		obs_output_release(output_);
		output_ = nullptr;
	}
	if (videoEncoder_) {
		obs_encoder_release(videoEncoder_);
		videoEncoder_ = nullptr;
	}
	if (audioEncoder_) {
		obs_encoder_release(audioEncoder_);
		audioEncoder_ = nullptr;
	}
	if (service_) {
		obs_service_release(service_);
		service_ = nullptr;
	}
}

void SwpStreamOutput::sampleBitrate()
{
	if (!output_ || !obs_output_active(output_)) {
		return;
	}
	uint64_t total = obs_output_get_total_bytes(output_);
	if (prevBytes_ > 0 && total >= prevBytes_) {
		uint64_t diff = total - prevBytes_;
		bitrateKbps_ = static_cast<int>((diff * 8ULL) / 1000ULL);
	}
	prevBytes_ = total;
	emit statsUpdated(bitrateKbps_);
}

void SwpStreamOutput::handleStartedSignal()
{
	active_ = true;
	emit started();
}

void SwpStreamOutput::handleStoppedSignal(int code, const QString &lastError)
{
	active_ = false;
	statsTimer_->stop();
	bitrateKbps_ = 0;
	releaseHandles();
	emit stopped(code, lastError);
}

void SwpStreamOutput::handleReconnectSignal()
{
	emit reconnecting();
}

void SwpStreamOutput::handleReconnectSuccessSignal()
{
	emit reconnected();
}

void SwpStreamOutput::onOutputStart(void *data, calldata_t *cd)
{
	(void)cd;
	auto *self = static_cast<SwpStreamOutput *>(data);
	QMetaObject::invokeMethod(self, "handleStartedSignal", Qt::QueuedConnection);
}

void SwpStreamOutput::onOutputStop(void *data, calldata_t *cd)
{
	auto *self = static_cast<SwpStreamOutput *>(data);
	int code = static_cast<int>(calldata_int(cd, "code"));
	const char *err = self->output_ ? obs_output_get_last_error(self->output_) : nullptr;
	QString errStr = err ? QString::fromUtf8(err) : QString();
	QMetaObject::invokeMethod(self, "handleStoppedSignal", Qt::QueuedConnection, Q_ARG(int, code),
				  Q_ARG(QString, errStr));
}

void SwpStreamOutput::onOutputReconnect(void *data, calldata_t *cd)
{
	(void)cd;
	auto *self = static_cast<SwpStreamOutput *>(data);
	QMetaObject::invokeMethod(self, "handleReconnectSignal", Qt::QueuedConnection);
}

void SwpStreamOutput::onOutputReconnectSuccess(void *data, calldata_t *cd)
{
	(void)cd;
	auto *self = static_cast<SwpStreamOutput *>(data);
	QMetaObject::invokeMethod(self, "handleReconnectSuccessSignal", Qt::QueuedConnection);
}
