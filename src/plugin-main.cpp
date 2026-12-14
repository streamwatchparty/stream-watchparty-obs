/*
Stream Watchparty OBS Plugin
Copyright (C) 2026 Stream Watchparty <support@streamwatchparty.com>

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#include "swp-dock.hpp"

#include <QWidget>
#include <obs-frontend-api.h>
#include <obs-module.h>
#include <plugin-support.h>

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE(PLUGIN_NAME, "en-US")

namespace {
SwpDock *g_dock = nullptr;

void onFrontendEvent(enum obs_frontend_event event, void *private_data)
{
	(void)private_data;
	switch (event) {
	case OBS_FRONTEND_EVENT_FINISHED_LOADING: {
		if (!g_dock) {
			auto *mainWin = static_cast<QWidget *>(obs_frontend_get_main_window());
			g_dock = new SwpDock(mainWin);
			obs_frontend_add_dock_by_id("stream_watchparty_dock",
						    obs_module_text("StreamWatchparty.DockTitle"), g_dock);
		}
		break;
	}
	case OBS_FRONTEND_EVENT_STREAMING_STARTED:
		if (g_dock) {
			g_dock->onObsStreamingStarted();
		}
		break;
	case OBS_FRONTEND_EVENT_STREAMING_STOPPING:
	case OBS_FRONTEND_EVENT_STREAMING_STOPPED:
		if (g_dock) {
			g_dock->onObsStreamingStopped();
		}
		break;
	case OBS_FRONTEND_EVENT_EXIT:
		if (g_dock) {
			g_dock->shutdown();
			g_dock = nullptr;
		}
		break;
	default:
		break;
	}
}
} // namespace

bool obs_module_load(void)
{
	obs_frontend_add_event_callback(onFrontendEvent, nullptr);
	obs_log(LOG_INFO, "Stream Watchparty plugin loaded (version %s)", PLUGIN_VERSION);
	return true;
}

void obs_module_unload(void)
{
	obs_frontend_remove_event_callback(onFrontendEvent, nullptr);
	if (g_dock) {
		g_dock->shutdown();
		g_dock = nullptr;
	}
	obs_log(LOG_INFO, "Stream Watchparty plugin unloaded");
}
