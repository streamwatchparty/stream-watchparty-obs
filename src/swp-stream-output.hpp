/*
Stream Watchparty OBS Plugin
Copyright (C) 2026 Stream Watchparty <support@streamwatchparty.com>

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#pragma once

#include <QObject>
#include <QString>
#include <QTimer>

#include <cstdint>
#include <obs.h>

class SwpStreamOutput : public QObject {
	Q_OBJECT

public:
	explicit SwpStreamOutput(QObject *parent = nullptr);
	~SwpStreamOutput() override;

	bool start(const QString &rtmpServerUrl, const QString &streamKey, bool fps60,
		   bool preferSoftwareFallback = false);
	void stop();
	void shutdown();

	bool isActive() const;
	int currentBitrateKbps() const { return bitrateKbps_; }
	QString encoderLabel() const { return encoderLabel_; }

signals:
	void started();
	void stopped(int code, const QString &lastError);
	void reconnecting();
	void reconnected();
	void statsUpdated(int bitrateKbps);

private slots:
	void handleStartedSignal();
	void handleStoppedSignal(int code, const QString &lastError);
	void handleReconnectSignal();
	void handleReconnectSuccessSignal();
	void sampleBitrate();

private:
	obs_output_t *output_ = nullptr;
	obs_service_t *service_ = nullptr;
	obs_encoder_t *videoEncoder_ = nullptr;
	obs_encoder_t *audioEncoder_ = nullptr;
	QTimer *statsTimer_ = nullptr;

	bool shuttingDown_ = false;
	bool active_ = false;
	bool usedHardware_ = false;
	bool lastFps60_ = false;
	QString lastServer_;
	QString lastKey_;
	QString encoderLabel_;
	uint64_t prevBytes_ = 0;
	int bitrateKbps_ = 0;

	void releaseHandles();
	static void onOutputStart(void *data, calldata_t *cd);
	static void onOutputStop(void *data, calldata_t *cd);
	static void onOutputReconnect(void *data, calldata_t *cd);
	static void onOutputReconnectSuccess(void *data, calldata_t *cd);
};
