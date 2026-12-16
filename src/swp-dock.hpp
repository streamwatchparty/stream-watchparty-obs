/*
Stream Watchparty OBS Plugin
Copyright (C) 2026 Stream Watchparty <support@streamwatchparty.com>

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#pragma once

#include "swp-api.hpp"
#include "swp-stream-output.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTimer>
#include <QWidget>

class SwpDock : public QWidget {
	Q_OBJECT

public:
	explicit SwpDock(QWidget *parent = nullptr);
	~SwpDock() override;

	void onObsStreamingStarted();
	void onObsStreamingStopped();
	void shutdown();

private slots:
	void onConnectClicked();
	void onCancelLinkClicked();
	void onPollLinkTick();
	void onToggleManualClicked();
	void onSaveManualClicked();
	void onDisconnectClicked();
	void onRefreshClicked();
	void onRoomComboChanged(int index);
	void onSharePolicyComboChanged(int index);
	void onQualityComboChanged(int index);
	void onAutoSyncToggled(bool checked);
	void onStartStopClicked();
	void onCopyRoomLinkClicked();
	void onOpenRoomClicked();
	void onOpenStudioClicked();

	void onLinkStarted(const QString &code, const QString &verifyUrl);
	void onLinkPollResult(const QString &status, const QString &pluginToken);
	void onStatusLoaded(const SwpStatusPayload &payload);
	void onAuthInvalid(const QString &message);
	void onConfigSaved();
	void onApiError(const QString &message);

	void onStreamStarted();
	void onStreamStopped(int code, const QString &lastError);
	void onStreamReconnecting();
	void onStreamReconnected();
	void onStatsUpdated(int bitrateKbps);
	void onLiveRefreshTick();

private:
	SwpApi *api_ = nullptr;
	SwpStreamOutput *output_ = nullptr;

	QTimer *pollTimer_ = nullptr;
	QTimer *liveRefreshTimer_ = nullptr;

	QString pluginToken_;
	QString pendingLinkCode_;
	int pollAttempts_ = 0;

	QString manualRtmpUrl_;
	QString manualStreamKey_;
	QString targetRoomId_;
	QString sharePolicy_ = QStringLiteral("all_rooms_ok");
	bool autoSync_ = true;
	bool fps60_ = false;
	bool pendingAutoStart_ = false;
	bool startedByAutoSync_ = false;
	bool updatingCombos_ = false;
	SwpStatusPayload lastStatus_;

	QLabel *statusPill_ = nullptr;
	QWidget *disconnectedView_ = nullptr;
	QWidget *connectedView_ = nullptr;

	QPushButton *connectBtn_ = nullptr;
	QPushButton *cancelLinkBtn_ = nullptr;
	QLabel *linkHintLabel_ = nullptr;
	QPushButton *toggleManualBtn_ = nullptr;
	QWidget *manualBox_ = nullptr;
	QLineEdit *manualUrlEdit_ = nullptr;
	QLineEdit *manualKeyEdit_ = nullptr;
	QPushButton *saveManualBtn_ = nullptr;

	QLabel *accountLabel_ = nullptr;
	QLabel *eligLabel_ = nullptr;
	QLabel *killReasonBanner_ = nullptr;
	QPushButton *openStudioBtn_ = nullptr;
	QPushButton *disconnectBtn_ = nullptr;

	QComboBox *roomCombo_ = nullptr;
	QPushButton *refreshRoomsBtn_ = nullptr;
	QComboBox *sharePolicyCombo_ = nullptr;
	QComboBox *qualityCombo_ = nullptr;
	QCheckBox *autoSyncCheck_ = nullptr;
	QLabel *autoReadyBanner_ = nullptr;
	QPushButton *startStopBtn_ = nullptr;
	QPushButton *copyLinkBtn_ = nullptr;
	QPushButton *openRoomBtn_ = nullptr;
	QLabel *footerStatsLabel_ = nullptr;

	void buildUi();
	QString configFilePath() const;
	void loadSettings();
	void saveSettings() const;
	void refreshUiState();
	void syncSharePolicyCombo();
	void setStatusBadge(const QString &text, const QString &bgHex);
	void startBroadcast(bool fromAutoSync = false);
	void stopBroadcast();
	QString activeRoomUrl() const;
};
