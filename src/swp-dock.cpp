/*
Stream Watchparty OBS Plugin
Copyright (C) 2026 Stream Watchparty <support@streamwatchparty.com>

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#include "swp-dock.hpp"

#include <QAbstractItemView>
#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDevice>
#include <QFileInfo>
#include <QFontMetrics>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScrollArea>
#include <QSysInfo>
#include <QUrl>
#include <QVBoxLayout>
#include <obs-frontend-api.h>
#include <obs-module.h>
#include <plugin-support.h>
#include <util/bmem.h>

namespace {
bool hasControlOrSpace(const QString &s)
{
	for (QChar ch : s) {
		unsigned int u = ch.unicode();
		if (u <= 0x20 || u == 0x7F) {
			return true;
		}
	}
	return false;
}

bool isSafeSwpHttpsUrl(const QString &urlStr)
{
	QUrl u(urlStr.trimmed());
	if (!u.isValid()) {
		return false;
	}
	if (u.scheme().compare(QStringLiteral("https"), Qt::CaseInsensitive) != 0) {
		return false;
	}
	if (!u.userInfo().isEmpty()) {
		return false;
	}
	QString host = u.host().toLower();
	if (host == QStringLiteral("streamwatchparty.com")) {
		return true;
	}
	return host.endsWith(QStringLiteral(".streamwatchparty.com"));
}

bool isValidManualRtmpUrl(const QString &urlStr)
{
	QString trimmed = urlStr.trimmed();
	if (trimmed.isEmpty() || hasControlOrSpace(trimmed)) {
		return false;
	}
	bool isRtmp = trimmed.startsWith(QStringLiteral("rtmp://"), Qt::CaseInsensitive);
	bool isRtmps = trimmed.startsWith(QStringLiteral("rtmps://"), Qt::CaseInsensitive);
	if (!isRtmp && !isRtmps) {
		return false;
	}
	QUrl u(trimmed);
	return u.isValid() && !u.host().isEmpty();
}

QString normalizeSharePolicy(const QString &raw)
{
	QString val = raw.trimmed().toLower();
	if (val == QStringLiteral("private_rooms_ok") || val == QStringLiteral("own_room_only")) {
		return val;
	}
	return QStringLiteral("all_rooms_ok");
}

void adjustComboPopupWidth(QComboBox *combo)
{
	if (!combo || !combo->view()) {
		return;
	}
	combo->view()->setTextElideMode(Qt::ElideRight);
	int maxW = combo->width();
	QFontMetrics fm = combo->fontMetrics();
	for (int i = 0; i < combo->count(); ++i) {
		int w = fm.horizontalAdvance(combo->itemText(i)) + 36;
		maxW = qMax(maxW, qMin(w, 340));
	}
	combo->view()->setMinimumWidth(maxW);
}
} // namespace

SwpDock::SwpDock(QWidget *parent) : QWidget(parent)
{
	api_ = new SwpApi(this);
	output_ = new SwpStreamOutput(this);
	pollTimer_ = new QTimer(this);
	liveRefreshTimer_ = new QTimer(this);
	manualRtmpUrl_ = QStringLiteral("rtmp://ingest.streamwatchparty.com:1935/live");

	pollTimer_->setInterval(2500);
	liveRefreshTimer_->setInterval(15000);

	buildUi();
	loadSettings();

	connect(pollTimer_, &QTimer::timeout, this, &SwpDock::onPollLinkTick);
	connect(liveRefreshTimer_, &QTimer::timeout, this, &SwpDock::onLiveRefreshTick);

	connect(api_, &SwpApi::linkStarted, this, &SwpDock::onLinkStarted);
	connect(api_, &SwpApi::linkPollResult, this, &SwpDock::onLinkPollResult);
	connect(api_, &SwpApi::statusLoaded, this, &SwpDock::onStatusLoaded);
	connect(api_, &SwpApi::authInvalid, this, &SwpDock::onAuthInvalid);
	connect(api_, &SwpApi::configSaved, this, &SwpDock::onConfigSaved);
	connect(api_, &SwpApi::apiError, this, &SwpDock::onApiError);

	connect(output_, &SwpStreamOutput::started, this, &SwpDock::onStreamStarted);
	connect(output_, &SwpStreamOutput::stopped, this, &SwpDock::onStreamStopped);
	connect(output_, &SwpStreamOutput::reconnecting, this, &SwpDock::onStreamReconnecting);
	connect(output_, &SwpStreamOutput::reconnected, this, &SwpDock::onStreamReconnected);
	connect(output_, &SwpStreamOutput::statsUpdated, this, &SwpDock::onStatsUpdated);

	refreshUiState();
	if (!pluginToken_.isEmpty()) {
		api_->fetchMe(pluginToken_);
	}
}

SwpDock::~SwpDock()
{
	shutdown();
}

void SwpDock::shutdown()
{
	pollTimer_->stop();
	liveRefreshTimer_->stop();
	if (output_) {
		output_->shutdown();
	}
}

void SwpDock::buildUi()
{
	setMinimumWidth(260);
	setMinimumHeight(260);

	auto *outer = new QVBoxLayout(this);
	outer->setContentsMargins(0, 0, 0, 0);
	outer->setSpacing(0);

	auto *scroll = new QScrollArea(this);
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	outer->addWidget(scroll);

	auto *content = new QWidget(scroll);
	scroll->setWidget(content);

	auto *root = new QVBoxLayout(content);
	root->setContentsMargins(10, 10, 10, 10);
	root->setSpacing(8);

	auto *hdr = new QHBoxLayout();
	auto *titleLbl = new QLabel(QStringLiteral("<b>Stream Watchparty</b>"), content);
	statusPill_ = new QLabel(QStringLiteral("Offline"), content);
	statusPill_->setAlignment(Qt::AlignCenter);
	hdr->addWidget(titleLbl, 1);
	hdr->addWidget(statusPill_);
	root->addLayout(hdr);

	disconnectedView_ = new QWidget(content);
	auto *discLayout = new QVBoxLayout(disconnectedView_);
	discLayout->setContentsMargins(0, 4, 0, 0);
	discLayout->setSpacing(6);

	auto *intro = new QLabel(disconnectedView_);
	QString introText = QStringLiteral("Broadcast 720p live video directly inside Discord Activities ");
	introText += QStringLiteral("alongside Twitch or YouTube.");
	intro->setText(introText);
	intro->setWordWrap(true);
	intro->setStyleSheet(QStringLiteral("color: #94a3b8; font-size: 11px;"));
	discLayout->addWidget(intro);

	connectBtn_ = new QPushButton(QStringLiteral("Connect Stream Watchparty"), disconnectedView_);
	QString connStyle = QStringLiteral("QPushButton { background-color: #7c3aed; color: #ffffff; ");
	connStyle += QStringLiteral("font-weight: 600; padding: 7px 10px; border-radius: 5px; border: none; }");
	connStyle += QStringLiteral("QPushButton:hover { background-color: #6d28d9; }");
	connStyle += QStringLiteral("QPushButton:disabled { background-color: #4c1d95; color: #cbd5e1; }");
	connectBtn_->setStyleSheet(connStyle);
	discLayout->addWidget(connectBtn_);

	linkHintLabel_ = new QLabel(disconnectedView_);
	linkHintLabel_->setWordWrap(true);
	linkHintLabel_->setVisible(false);
	linkHintLabel_->setStyleSheet(QStringLiteral("color: #c4b5fd; font-size: 11px;"));
	discLayout->addWidget(linkHintLabel_);

	cancelLinkBtn_ = new QPushButton(QStringLiteral("Cancel Linking"), disconnectedView_);
	cancelLinkBtn_->setVisible(false);
	discLayout->addWidget(cancelLinkBtn_);

	toggleManualBtn_ = new QPushButton(QStringLiteral("Use Manual Stream Key"), disconnectedView_);
	toggleManualBtn_->setFlat(true);
	QString manBtnStyle = QStringLiteral("text-align: left; color: #94a3b8; font-size: 11px; padding: 2px 0;");
	toggleManualBtn_->setStyleSheet(manBtnStyle);
	discLayout->addWidget(toggleManualBtn_);

	manualBox_ = new QWidget(disconnectedView_);
	manualBox_->setVisible(false);
	auto *manLayout = new QVBoxLayout(manualBox_);
	manLayout->setContentsMargins(0, 2, 0, 0);
	manLayout->setSpacing(4);
	manualUrlEdit_ = new QLineEdit(manualBox_);
	manualUrlEdit_->setPlaceholderText(QStringLiteral("rtmp://ingest.streamwatchparty.com:1935/live"));
	manualKeyEdit_ = new QLineEdit(manualBox_);
	manualKeyEdit_->setEchoMode(QLineEdit::Password);
	manualKeyEdit_->setPlaceholderText(QStringLiteral("swp_live_..."));
	saveManualBtn_ = new QPushButton(QStringLiteral("Save Manual Key"), manualBox_);
	manLayout->addWidget(manualUrlEdit_);
	manLayout->addWidget(manualKeyEdit_);
	manLayout->addWidget(saveManualBtn_);
	discLayout->addWidget(manualBox_);

	root->addWidget(disconnectedView_);

	connectedView_ = new QWidget(content);
	auto *connLayout = new QVBoxLayout(connectedView_);
	connLayout->setContentsMargins(0, 4, 0, 0);
	connLayout->setSpacing(7);

	auto *acctRow = new QHBoxLayout();
	accountLabel_ = new QLabel(QStringLiteral("Connected"), connectedView_);
	accountLabel_->setStyleSheet(QStringLiteral("font-weight: 600;"));
	disconnectBtn_ = new QPushButton(QStringLiteral("Disconnect"), connectedView_);
	disconnectBtn_->setStyleSheet(QStringLiteral("padding: 3px 8px; font-size: 11px;"));
	acctRow->addWidget(accountLabel_, 1);
	acctRow->addWidget(disconnectBtn_);
	connLayout->addLayout(acctRow);

	auto *eligRow = new QHBoxLayout();
	eligLabel_ = new QLabel(connectedView_);
	eligLabel_->setWordWrap(true);
	eligLabel_->setStyleSheet(QStringLiteral("font-size: 11px;"));
	openStudioBtn_ = new QPushButton(QStringLiteral("Studio"), connectedView_);
	openStudioBtn_->setStyleSheet(QStringLiteral("padding: 3px 8px; font-size: 11px;"));
	eligRow->addWidget(eligLabel_, 1);
	eligRow->addWidget(openStudioBtn_);
	connLayout->addLayout(eligRow);

	killReasonBanner_ = new QLabel(connectedView_);
	killReasonBanner_->setWordWrap(true);
	killReasonBanner_->setVisible(false);
	QString killStyle = QStringLiteral("background-color: #451a03; color: #fde68a; ");
	killStyle += QStringLiteral("border: 1px solid #92400e; border-radius: 5px; ");
	killStyle += QStringLiteral("padding: 6px 8px; font-size: 11px;");
	killReasonBanner_->setStyleSheet(killStyle);
	connLayout->addWidget(killReasonBanner_);

	auto *shareLbl = new QLabel(QStringLiteral("Discord Watchparty Sharing:"), connectedView_);
	shareLbl->setStyleSheet(QStringLiteral("font-size: 11px; color: #94a3b8;"));
	connLayout->addWidget(shareLbl);

	sharePolicyCombo_ = new QComboBox(connectedView_);
	sharePolicyCombo_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	sharePolicyCombo_->view()->setTextElideMode(Qt::ElideRight);
	QString tipAll = QStringLiteral("Any Watchparty — Public & Private (Recommended)");
	QString tipPriv = QStringLiteral("My Room + Private Friend Watchparties only");
	QString tipOwn = QStringLiteral("Only your own Watchparty room can play your feed");
	sharePolicyCombo_->addItem(QStringLiteral("Public & Private (Rec.)"), QStringLiteral("all_rooms_ok"));
	sharePolicyCombo_->setItemData(0, tipAll, Qt::ToolTipRole);
	sharePolicyCombo_->addItem(QStringLiteral("Private Friend Rooms"), QStringLiteral("private_rooms_ok"));
	sharePolicyCombo_->setItemData(1, tipPriv, Qt::ToolTipRole);
	sharePolicyCombo_->addItem(QStringLiteral("My Room Only"), QStringLiteral("own_room_only"));
	sharePolicyCombo_->setItemData(2, tipOwn, Qt::ToolTipRole);
	adjustComboPopupWidth(sharePolicyCombo_);
	connLayout->addWidget(sharePolicyCombo_);

	auto *roomLbl = new QLabel(QStringLiteral("Target Watchparty Room:"), connectedView_);
	roomLbl->setStyleSheet(QStringLiteral("font-size: 11px; color: #94a3b8;"));
	connLayout->addWidget(roomLbl);

	auto *roomRow = new QHBoxLayout();
	roomCombo_ = new QComboBox(connectedView_);
	roomCombo_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	roomCombo_->view()->setTextElideMode(Qt::ElideRight);
	refreshRoomsBtn_ = new QPushButton(QStringLiteral("↻"), connectedView_);
	refreshRoomsBtn_->setFixedWidth(28);
	refreshRoomsBtn_->setStyleSheet(QStringLiteral("padding: 3px; font-size: 13px;"));
	refreshRoomsBtn_->setToolTip(QStringLiteral("Refresh rooms & creator status"));
	roomRow->addWidget(roomCombo_, 1);
	roomRow->addWidget(refreshRoomsBtn_);
	connLayout->addLayout(roomRow);

	auto *qualLbl = new QLabel(QStringLiteral("Discord Activity Quality:"), connectedView_);
	qualLbl->setStyleSheet(QStringLiteral("font-size: 11px; color: #94a3b8;"));
	connLayout->addWidget(qualLbl);

	qualityCombo_ = new QComboBox(connectedView_);
	qualityCombo_->addItem(QStringLiteral("720p · 30 fps (2,200 kbps)"), false);
	qualityCombo_->addItem(QStringLiteral("720p · 60 fps (2,500 kbps)"), true);
	connLayout->addWidget(qualityCombo_);

	autoSyncCheck_ = new QCheckBox(QStringLiteral("Auto-stream when OBS goes live"), connectedView_);
	autoSyncCheck_->setChecked(true);
	connLayout->addWidget(autoSyncCheck_);

	autoReadyBanner_ = new QLabel(connectedView_);
	autoReadyBanner_->setWordWrap(true);
	connLayout->addWidget(autoReadyBanner_);

	startStopBtn_ = new QPushButton(QStringLiteral("Start Watchparty Stream"), connectedView_);
	connLayout->addWidget(startStopBtn_);

	auto *linkRow = new QHBoxLayout();
	copyLinkBtn_ = new QPushButton(QStringLiteral("Copy Room Link"), connectedView_);
	openRoomBtn_ = new QPushButton(QStringLiteral("Open Room"), connectedView_);
	linkRow->addWidget(copyLinkBtn_);
	linkRow->addWidget(openRoomBtn_);
	connLayout->addLayout(linkRow);

	root->addWidget(connectedView_);

	footerStatsLabel_ = new QLabel(content);
	footerStatsLabel_->setWordWrap(true);
	footerStatsLabel_->setStyleSheet(QStringLiteral("font-size: 11px; color: #94a3b8;"));
	root->addWidget(footerStatsLabel_);

	root->addStretch(1);

	connect(connectBtn_, &QPushButton::clicked, this, &SwpDock::onConnectClicked);
	connect(cancelLinkBtn_, &QPushButton::clicked, this, &SwpDock::onCancelLinkClicked);
	connect(toggleManualBtn_, &QPushButton::clicked, this, &SwpDock::onToggleManualClicked);
	connect(saveManualBtn_, &QPushButton::clicked, this, &SwpDock::onSaveManualClicked);
	connect(disconnectBtn_, &QPushButton::clicked, this, &SwpDock::onDisconnectClicked);
	connect(openStudioBtn_, &QPushButton::clicked, this, &SwpDock::onOpenStudioClicked);
	connect(refreshRoomsBtn_, &QPushButton::clicked, this, &SwpDock::onRefreshClicked);
	connect(roomCombo_, &QComboBox::currentIndexChanged, this, &SwpDock::onRoomComboChanged);
	connect(sharePolicyCombo_, &QComboBox::currentIndexChanged, this, &SwpDock::onSharePolicyComboChanged);
	connect(qualityCombo_, &QComboBox::currentIndexChanged, this, &SwpDock::onQualityComboChanged);
	connect(autoSyncCheck_, &QCheckBox::toggled, this, &SwpDock::onAutoSyncToggled);
	connect(startStopBtn_, &QPushButton::clicked, this, &SwpDock::onStartStopClicked);
	connect(copyLinkBtn_, &QPushButton::clicked, this, &SwpDock::onCopyRoomLinkClicked);
	connect(openRoomBtn_, &QPushButton::clicked, this, &SwpDock::onOpenRoomClicked);
}

QString SwpDock::configFilePath() const
{
	char *rawPath = obs_module_config_path("config.json");
	if (!rawPath) {
		return QString();
	}
	QString res = QString::fromUtf8(rawPath);
	bfree(rawPath);
	return res;
}

void SwpDock::loadSettings()
{
	QString path = configFilePath();
	if (path.isEmpty()) {
		return;
	}
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) {
		return;
	}
	QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
	if (!doc.isObject()) {
		return;
	}
	QJsonObject obj = doc.object();
	pluginToken_ = obj.value(QStringLiteral("plugin_token")).toString().trimmed();
	QString url = obj.value(QStringLiteral("manual_rtmp_url")).toString().trimmed();
	if (!url.isEmpty()) {
		manualRtmpUrl_ = url;
	}
	manualStreamKey_ = obj.value(QStringLiteral("manual_stream_key")).toString().trimmed();
	targetRoomId_ = obj.value(QStringLiteral("target_room_id")).toString().trimmed();
	sharePolicy_ = normalizeSharePolicy(obj.value(QStringLiteral("share_policy")).toString());
	autoSync_ = obj.value(QStringLiteral("auto_sync")).toBool(true);
	fps60_ = obj.value(QStringLiteral("fps_60")).toBool(false);

	updatingCombos_ = true;
	manualUrlEdit_->setText(manualRtmpUrl_);
	manualKeyEdit_->setText(manualStreamKey_);
	autoSyncCheck_->setChecked(autoSync_);
	qualityCombo_->setCurrentIndex(fps60_ ? 1 : 0);
	syncSharePolicyCombo();
	updatingCombos_ = false;
}

void SwpDock::saveSettings() const
{
	QString path = configFilePath();
	if (path.isEmpty()) {
		return;
	}
	QDir().mkpath(QFileInfo(path).absolutePath());
	QFile f(path);
	if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		return;
	}
	f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
	QJsonObject obj;
	obj.insert(QStringLiteral("plugin_token"), pluginToken_);
	obj.insert(QStringLiteral("manual_rtmp_url"), manualRtmpUrl_);
	obj.insert(QStringLiteral("manual_stream_key"), manualStreamKey_);
	obj.insert(QStringLiteral("target_room_id"), targetRoomId_);
	obj.insert(QStringLiteral("share_policy"), sharePolicy_);
	obj.insert(QStringLiteral("auto_sync"), autoSync_);
	obj.insert(QStringLiteral("fps_60"), fps60_);
	f.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
}

void SwpDock::setStatusBadge(const QString &text, const QString &bgHex)
{
	statusPill_->setText(text);
	QString badgeStyle = QStringLiteral("background-color: %1; color: #ffffff; border-radius: 9px; ");
	badgeStyle += QStringLiteral("padding: 2px 8px; font-size: 10px; font-weight: 700;");
	statusPill_->setStyleSheet(badgeStyle.arg(bgHex));
}

void SwpDock::refreshUiState()
{
	bool hasAuth = !pluginToken_.isEmpty();
	bool hasManual = !manualStreamKey_.isEmpty();
	bool isConnected = hasAuth || hasManual;

	disconnectedView_->setVisible(!isConnected);
	connectedView_->setVisible(isConnected);

	bool live = output_ && output_->isActive();
	bool canStream = (hasAuth && lastStatus_.eligible) || hasManual;
	if (live) {
		setStatusBadge(QStringLiteral("● LIVE · 720p"), QStringLiteral("#dc2626"));
		autoReadyBanner_->setVisible(false);
		startStopBtn_->setVisible(true);
		if (autoSync_) {
			startStopBtn_->setText(QStringLiteral("Stop Watchparty Only"));
		} else {
			startStopBtn_->setText(QStringLiteral("Stop Watchparty Stream"));
		}
		QString stopStyle = QStringLiteral("QPushButton { background-color: #dc2626; color: #ffffff; ");
		stopStyle += QStringLiteral("font-weight: 600; padding: 6px 10px; ");
		stopStyle += QStringLiteral("border-radius: 5px; border: none; }");
		stopStyle += QStringLiteral("QPushButton:hover { background-color: #b91c1c; }");
		startStopBtn_->setStyleSheet(stopStyle);
	} else if (autoSync_) {
		setStatusBadge(QStringLiteral("Offline"), QStringLiteral("#334155"));
		startStopBtn_->setVisible(false);
		autoReadyBanner_->setVisible(true);
		if (canStream) {
			QString readyTxt = QStringLiteral("✓ Ready — goes live automatically when you ");
			readyTxt += QStringLiteral("click Start Streaming in OBS");
			autoReadyBanner_->setText(readyTxt);
			QString readyStyle = QStringLiteral("background-color: #052e16; color: #86efac; ");
			readyStyle += QStringLiteral("border: 1px solid #166534; border-radius: 5px; ");
			readyStyle += QStringLiteral("padding: 7px 9px; font-size: 11px;");
			autoReadyBanner_->setStyleSheet(readyStyle);
		} else {
			if (hasAuth && lastStatus_.username.isEmpty()) {
				autoReadyBanner_->setText(QStringLiteral("Checking creator status..."));
			} else {
				QString waitTxt = QStringLiteral("Enable creator access in Studio to ");
				waitTxt += QStringLiteral("auto-stream when OBS goes live.");
				autoReadyBanner_->setText(waitTxt);
			}
			QString waitStyle = QStringLiteral("background-color: #1e293b; color: #94a3b8; ");
			waitStyle += QStringLiteral("border: 1px solid #334155; border-radius: 5px; ");
			waitStyle += QStringLiteral("padding: 7px 9px; font-size: 11px;");
			autoReadyBanner_->setStyleSheet(waitStyle);
		}
	} else {
		setStatusBadge(QStringLiteral("Offline"), QStringLiteral("#334155"));
		autoReadyBanner_->setVisible(false);
		startStopBtn_->setVisible(true);
		startStopBtn_->setText(QStringLiteral("Start Watchparty Stream"));
		QString goStyle = QStringLiteral("QPushButton { background-color: #0284c7; color: #ffffff; ");
		goStyle += QStringLiteral("font-weight: 600; padding: 6px 10px; ");
		goStyle += QStringLiteral("border-radius: 5px; border: none; }");
		goStyle += QStringLiteral("QPushButton:hover { background-color: #0369a1; }");
		goStyle += QStringLiteral("QPushButton:disabled { background-color: #334155; color: #94a3b8; }");
		startStopBtn_->setStyleSheet(goStyle);
	}

	if (hasAuth) {
		if (lastStatus_.username.isEmpty()) {
			accountLabel_->setText(QStringLiteral("Signed in"));
		} else {
			accountLabel_->setText(QStringLiteral("@") + lastStatus_.username);
		}
		if (lastStatus_.username.isEmpty()) {
			eligLabel_->setText(QStringLiteral("Loading creator status..."));
			eligLabel_->setStyleSheet(QStringLiteral("font-size: 11px; color: #94a3b8;"));
		} else if (lastStatus_.eligible) {
			eligLabel_->setText(QStringLiteral("✅ Creator Enabled"));
			QString okStyle = QStringLiteral("font-size: 11px; color: #4ade80; font-weight: 600;");
			eligLabel_->setStyleSheet(okStyle);
		} else {
			eligLabel_->setText(QStringLiteral("🔒 ") + lastStatus_.eligibilityReason);
			eligLabel_->setStyleSheet(QStringLiteral("font-size: 11px; color: #fbbf24;"));
		}
		startStopBtn_->setEnabled(live || canStream);
		roomCombo_->setEnabled(lastStatus_.eligible);
		sharePolicyCombo_->setEnabled(lastStatus_.eligible);
		refreshRoomsBtn_->setEnabled(true);
		openStudioBtn_->setVisible(true);
	} else if (hasManual) {
		accountLabel_->setText(QStringLiteral("Manual RTMP Key"));
		eligLabel_->setText(QStringLiteral("Ready with manual stream key"));
		eligLabel_->setStyleSheet(QStringLiteral("font-size: 11px; color: #4ade80;"));
		startStopBtn_->setEnabled(true);
		roomCombo_->setEnabled(false);
		sharePolicyCombo_->setEnabled(false);
		refreshRoomsBtn_->setEnabled(false);
		openStudioBtn_->setVisible(true);
	}

	syncSharePolicyCombo();

	bool showKill = !live && hasAuth && !lastStatus_.lastKillReason.isEmpty();
	killReasonBanner_->setVisible(showKill);
	if (showKill) {
		QString stopTxt = QStringLiteral("Last stream stopped: ") + lastStatus_.lastKillReason;
		killReasonBanner_->setText(stopTxt);
	}

	QString roomUrl = activeRoomUrl();
	copyLinkBtn_->setEnabled(!roomUrl.isEmpty());
	openRoomBtn_->setEnabled(!roomUrl.isEmpty());
}

void SwpDock::syncSharePolicyCombo()
{
	if (!sharePolicyCombo_) {
		return;
	}
	bool prev = updatingCombos_;
	updatingCombos_ = true;
	sharePolicy_ = normalizeSharePolicy(sharePolicy_);
	int matchedIdx = 0;
	for (int i = 0; i < sharePolicyCombo_->count(); ++i) {
		if (sharePolicyCombo_->itemData(i).toString() == sharePolicy_) {
			matchedIdx = i;
		}
	}
	sharePolicyCombo_->setCurrentIndex(matchedIdx);
	sharePolicyCombo_->setToolTip(sharePolicyCombo_->currentData(Qt::ToolTipRole).toString());
	adjustComboPopupWidth(sharePolicyCombo_);
	updatingCombos_ = prev;
}

QString SwpDock::activeRoomUrl() const
{
	if (targetRoomId_ == QStringLiteral("__relay_only__")) {
		return QString();
	}
	QString studioUrl = QStringLiteral("https://streamwatchparty.com/studio");
	if (!lastStatus_.liveRoomUrl.isEmpty() && lastStatus_.liveRoomUrl != studioUrl) {
		return lastStatus_.liveRoomUrl;
	}
	QString rid = targetRoomId_;
	if (rid.isEmpty() && roomCombo_->currentIndex() > 0) {
		rid = roomCombo_->currentData().toString();
	}
	if (!rid.isEmpty() && rid != QStringLiteral("__relay_only__")) {
		return QStringLiteral("https://streamwatchparty.com/rooms/") + rid;
	}
	return QString();
}

void SwpDock::onConnectClicked()
{
	connectBtn_->setEnabled(false);
	linkHintLabel_->setText(QStringLiteral("Opening browser to link your account..."));
	linkHintLabel_->setVisible(true);
	cancelLinkBtn_->setVisible(true);

	QString hostName = QSysInfo::machineHostName().trimmed();
	QString device = QStringLiteral("OBS Studio");
	if (!hostName.isEmpty()) {
		device = QStringLiteral("OBS Studio (%1)").arg(hostName.left(40));
	}
	api_->startPluginLink(device);
}

void SwpDock::onCancelLinkClicked()
{
	pollTimer_->stop();
	pendingLinkCode_.clear();
	pollAttempts_ = 0;
	connectBtn_->setEnabled(true);
	linkHintLabel_->setVisible(false);
	cancelLinkBtn_->setVisible(false);
}

void SwpDock::onLinkStarted(const QString &code, const QString &verifyUrl)
{
	if (!isSafeSwpHttpsUrl(verifyUrl)) {
		onCancelLinkClicked();
		footerStatsLabel_->setText(QStringLiteral("Server returned an invalid link URL."));
		return;
	}
	pendingLinkCode_ = code;
	pollAttempts_ = 0;
	linkHintLabel_->setText(QStringLiteral("Click \"Approve OBS Studio\" in your browser, then return here."));
	QDesktopServices::openUrl(QUrl(verifyUrl));
	pollTimer_->start();
}

void SwpDock::onPollLinkTick()
{
	if (pendingLinkCode_.isEmpty()) {
		pollTimer_->stop();
		return;
	}
	pollAttempts_ += 1;
	if (pollAttempts_ > 240) {
		onCancelLinkClicked();
		footerStatsLabel_->setText(QStringLiteral("Link timed out. Please try connecting again."));
		return;
	}
	api_->pollPluginLink(pendingLinkCode_);
}

void SwpDock::onLinkPollResult(const QString &status, const QString &pluginToken)
{
	if (status == QStringLiteral("approved") && !pluginToken.isEmpty()) {
		pollTimer_->stop();
		pendingLinkCode_.clear();
		connectBtn_->setEnabled(true);
		linkHintLabel_->setVisible(false);
		cancelLinkBtn_->setVisible(false);

		pluginToken_ = pluginToken;
		saveSettings();
		footerStatsLabel_->setText(QStringLiteral("Account linked!"));
		refreshUiState();
		api_->fetchMe(pluginToken_);
	} else if (status == QStringLiteral("expired")) {
		onCancelLinkClicked();
		footerStatsLabel_->setText(QStringLiteral("Link code expired. Click Connect to try again."));
	}
}

void SwpDock::onToggleManualClicked()
{
	manualBox_->setVisible(!manualBox_->isVisible());
}

void SwpDock::onSaveManualClicked()
{
	QString u = manualUrlEdit_->text().trimmed();
	QString k = manualKeyEdit_->text().trimmed();
	if (k.isEmpty() || hasControlOrSpace(k)) {
		footerStatsLabel_->setText(QStringLiteral("Enter a valid Stream Key."));
		return;
	}
	if (!u.isEmpty()) {
		if (!isValidManualRtmpUrl(u)) {
			footerStatsLabel_->setText(QStringLiteral("Enter a valid rtmp:// or rtmps:// server URL."));
			return;
		}
		manualRtmpUrl_ = u;
	}
	manualStreamKey_ = k;
	saveSettings();
	footerStatsLabel_->setText(QStringLiteral("Manual key saved."));
	refreshUiState();
}

void SwpDock::onDisconnectClicked()
{
	if (output_->isActive()) {
		stopBroadcast();
	}
	if (!pluginToken_.isEmpty()) {
		api_->disconnectToken(pluginToken_);
	}
	pluginToken_.clear();
	manualStreamKey_.clear();
	lastStatus_ = SwpStatusPayload{};
	saveSettings();
	footerStatsLabel_->clear();
	refreshUiState();
}

void SwpDock::onRefreshClicked()
{
	if (!pluginToken_.isEmpty()) {
		api_->fetchMe(pluginToken_);
	}
}

void SwpDock::onRoomComboChanged(int index)
{
	if (updatingCombos_) {
		return;
	}
	targetRoomId_ = (index >= 0) ? roomCombo_->itemData(index).toString() : QString();
	roomCombo_->setToolTip(roomCombo_->currentData(Qt::ToolTipRole).toString());
	saveSettings();
	if (!pluginToken_.isEmpty()) {
		api_->saveConfig(pluginToken_, targetRoomId_, sharePolicy_);
	}
	refreshUiState();
}

void SwpDock::onSharePolicyComboChanged(int index)
{
	if (updatingCombos_ || index < 0) {
		return;
	}
	sharePolicy_ = normalizeSharePolicy(sharePolicyCombo_->itemData(index).toString());
	sharePolicyCombo_->setToolTip(sharePolicyCombo_->currentData(Qt::ToolTipRole).toString());

	int relayIdx = roomCombo_->findData(QStringLiteral("__relay_only__"));
	bool ownOnly = (sharePolicy_ == QStringLiteral("own_room_only"));
	bool prev = updatingCombos_;
	updatingCombos_ = true;
	if (ownOnly) {
		if (targetRoomId_ == QStringLiteral("__relay_only__")) {
			targetRoomId_.clear();
			roomCombo_->setCurrentIndex(0);
		}
		if (relayIdx >= 0) {
			roomCombo_->removeItem(relayIdx);
		}
	} else if (relayIdx >= 0) {
		QString relayLbl = QStringLiteral("None (Private Rooms)");
		if (sharePolicy_ == QStringLiteral("all_rooms_ok")) {
			relayLbl = QStringLiteral("None (Public Discovery)");
		}
		roomCombo_->setItemText(relayIdx, relayLbl);
	}
	roomCombo_->setToolTip(roomCombo_->currentData(Qt::ToolTipRole).toString());
	adjustComboPopupWidth(roomCombo_);
	updatingCombos_ = prev;

	saveSettings();
	if (!pluginToken_.isEmpty()) {
		api_->saveConfig(pluginToken_, targetRoomId_, sharePolicy_);
	}
	refreshUiState();
}

void SwpDock::onConfigSaved()
{
	if (!pluginToken_.isEmpty()) {
		api_->fetchMe(pluginToken_);
	}
}

void SwpDock::onQualityComboChanged(int index)
{
	if (updatingCombos_) {
		return;
	}
	fps60_ = (index == 1);
	saveSettings();
}

void SwpDock::onAutoSyncToggled(bool checked)
{
	if (updatingCombos_) {
		return;
	}
	autoSync_ = checked;
	saveSettings();
	refreshUiState();
}

void SwpDock::onStartStopClicked()
{
	if (output_->isActive()) {
		stopBroadcast();
	} else {
		startBroadcast(false);
	}
}

void SwpDock::onCopyRoomLinkClicked()
{
	QString u = activeRoomUrl();
	if (u.isEmpty()) {
		return;
	}
	if (QClipboard *cb = QApplication::clipboard()) {
		cb->setText(u);
	}
	footerStatsLabel_->setText(QStringLiteral("Copied room link!"));
}

void SwpDock::onOpenRoomClicked()
{
	QString u = activeRoomUrl();
	if (isSafeSwpHttpsUrl(u)) {
		QDesktopServices::openUrl(QUrl(u));
	}
}

void SwpDock::onOpenStudioClicked()
{
	QString u = QStringLiteral("https://streamwatchparty.com/studio");
	if (isSafeSwpHttpsUrl(lastStatus_.studioUrl)) {
		u = lastStatus_.studioUrl.trimmed();
	}
	QDesktopServices::openUrl(QUrl(u));
}

void SwpDock::onStatusLoaded(const SwpStatusPayload &payload)
{
	lastStatus_ = payload;
	if (!payload.targetRoomId.isEmpty() || targetRoomId_.isEmpty()) {
		targetRoomId_ = payload.targetRoomId;
	}
	sharePolicy_ = normalizeSharePolicy(payload.sharePolicy);

	updatingCombos_ = true;
	roomCombo_->clear();
	roomCombo_->addItem(QStringLiteral("Auto-create / Latest Room"), QString());
	QString autoTip = QStringLiteral("Auto-create a Public room or reuse your latest live room");
	roomCombo_->setItemData(0, autoTip, Qt::ToolTipRole);
	QString relayTip = QStringLiteral("Stream in Discord Watchparties without opening your own room");
	int matchedIdx = 0;
	for (const SwpRoomInfo &rm : payload.hostedRooms) {
		QString label = rm.isPrivate ? rm.title + QStringLiteral(" (Private)") : rm.title;
		roomCombo_->addItem(label, rm.id);
		int idx = roomCombo_->count() - 1;
		QString tip = (rm.id == QStringLiteral("__relay_only__")) ? relayTip : label;
		roomCombo_->setItemData(idx, tip, Qt::ToolTipRole);
		if (rm.id == targetRoomId_) {
			matchedIdx = idx;
		}
	}
	roomCombo_->setCurrentIndex(matchedIdx);
	roomCombo_->setToolTip(roomCombo_->currentData(Qt::ToolTipRole).toString());
	adjustComboPopupWidth(roomCombo_);
	syncSharePolicyCombo();
	updatingCombos_ = false;

	refreshUiState();

	if (output_->isActive()) {
		onStatsUpdated(output_->currentBitrateKbps());
	} else if (pendingAutoStart_) {
		pendingAutoStart_ = false;
		if (autoSync_ && obs_frontend_streaming_active()) {
			startBroadcast(true);
		}
	}
}

void SwpDock::onAuthInvalid(const QString &message)
{
	pluginToken_.clear();
	lastStatus_ = SwpStatusPayload{};
	pendingAutoStart_ = false;
	saveSettings();
	footerStatsLabel_->setText(message);
	refreshUiState();
}

void SwpDock::onApiError(const QString &message)
{
	if (!pollTimer_->isActive()) {
		onCancelLinkClicked();
	}
	connectBtn_->setEnabled(true);
	footerStatsLabel_->setText(message);
}

void SwpDock::startBroadcast(bool fromAutoSync)
{
	QString server = !lastStatus_.rtmpServerUrl.isEmpty() ? lastStatus_.rtmpServerUrl : manualRtmpUrl_;
	QString key = !lastStatus_.streamKey.isEmpty() ? lastStatus_.streamKey : manualStreamKey_;
	if (server.isEmpty() || key.isEmpty()) {
		if (!pluginToken_.isEmpty() && lastStatus_.username.isEmpty()) {
			pendingAutoStart_ = fromAutoSync;
			api_->fetchMe(pluginToken_);
			return;
		}
		QString msg = QStringLiteral("Account is not enabled yet.");
		if (lastStatus_.eligible) {
			msg = QStringLiteral("Stream key missing; click Refresh.");
		}
		footerStatsLabel_->setText(msg);
		return;
	}
	setStatusBadge(QStringLiteral("Connecting..."), QStringLiteral("#d97706"));
	startedByAutoSync_ = fromAutoSync;
	if (!output_->start(server, key, fps60_)) {
		startedByAutoSync_ = false;
		setStatusBadge(QStringLiteral("Error"), QStringLiteral("#b91c1c"));
		footerStatsLabel_->setText(QStringLiteral("Could not start 720p RTMP output (check OBS log)."));
	}
}

void SwpDock::stopBroadcast()
{
	startedByAutoSync_ = false;
	liveRefreshTimer_->stop();
	output_->stop();
}

void SwpDock::onObsStreamingStarted()
{
	if (!autoSync_) {
		return;
	}
	if (pluginToken_.isEmpty() && manualStreamKey_.isEmpty()) {
		return;
	}
	if (!output_->isActive()) {
		if (!pluginToken_.isEmpty() && lastStatus_.streamKey.isEmpty()) {
			pendingAutoStart_ = true;
			api_->fetchMe(pluginToken_);
		} else {
			startBroadcast(true);
		}
	}
}

void SwpDock::onObsStreamingStopped()
{
	pendingAutoStart_ = false;
	if (autoSync_ && startedByAutoSync_ && output_->isActive()) {
		stopBroadcast();
	}
}

void SwpDock::onStreamStarted()
{
	lastStatus_.lastKillReason.clear();
	liveRefreshTimer_->start();
	QTimer::singleShot(8000, this, &SwpDock::onLiveRefreshTick);
	refreshUiState();
	QString startMsg = QStringLiteral("Encoder: %1 · Starting 720p...").arg(output_->encoderLabel());
	footerStatsLabel_->setText(startMsg);
}

void SwpDock::onStreamStopped(int code, const QString &lastError)
{
	startedByAutoSync_ = false;
	liveRefreshTimer_->stop();
	refreshUiState();
	if (code != 0 && !lastError.isEmpty()) {
		footerStatsLabel_->setText(QStringLiteral("Stopped: %1").arg(lastError));
	} else {
		footerStatsLabel_->setText(QStringLiteral("Watchparty stream stopped."));
	}
	if (!pluginToken_.isEmpty()) {
		api_->fetchMe(pluginToken_);
		if (code != 0) {
			QTimer::singleShot(2500, this, &SwpDock::onRefreshClicked);
		}
	}
}

void SwpDock::onStreamReconnecting()
{
	setStatusBadge(QStringLiteral("Reconnecting..."), QStringLiteral("#d97706"));
}

void SwpDock::onStreamReconnected()
{
	refreshUiState();
}

void SwpDock::onStatsUpdated(int bitrateKbps)
{
	if (!output_->isActive()) {
		return;
	}
	QString stats = QStringLiteral("Encoder: %1 · %2 kbps").arg(output_->encoderLabel()).arg(bitrateKbps);
	if (lastStatus_.isLive && lastStatus_.viewerCount > 0) {
		stats += QStringLiteral(" · %1 watching").arg(lastStatus_.viewerCount);
	}
	footerStatsLabel_->setText(stats);
}

void SwpDock::onLiveRefreshTick()
{
	if (output_->isActive() && !pluginToken_.isEmpty()) {
		api_->fetchMe(pluginToken_);
	}
}
