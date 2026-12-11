-- SPDX-License-Identifier: GPL-2.0-or-later
local track, fx

step(function()
  record("stage", "reopen")
  record("reaper_version", reaper.GetAppVersion())
  return function() return reaper.CountTracks(project) > 0 end, 30
end)

step(function()
  local _, opened = reaper.EnumProjects(-1, "")
  record("project_opened", opened)
  record("tracks", reaper.CountTracks(project))
  track = reaper.GetTrack(project, 0)
  if not track then error("The reopened project has no track.", 0) end
  fx = find_convolver(track)
  if not fx then error("The reopened project's track has no Convolver.", 0) end
  local _, name = reaper.TrackFX_GetFXName(track, fx, "")
  record("fx_name", name)
  record("fx_type", fx_type(track, fx))
  return settled(track, fx), 15
end)

-- ROBUST-16: what could leave the reopened render silent besides the
-- plug-in: the device, a muted or offline effect, track or item, or a
-- missing source.
step(function()
  record("status_reopened", status(track, fx))
  record("device_rate", device_info("SRATE"))
  record("device_block", device_info("BSIZE"))
  record("device_output", device_info("IDENT_OUT"))
  record("project_rate", reaper.GetSetProjectInfo(project, "PROJECT_SRATE", 0, false))
  record("fx_enabled", tostring(reaper.TrackFX_GetEnabled(track, fx)))
  record("fx_offline", tostring(reaper.TrackFX_GetOffline(track, fx)))
  record("track_mute", reaper.GetMediaTrackInfo_Value(track, "B_MUTE"))
  record("track_channels", reaper.GetMediaTrackInfo_Value(track, "I_NCHAN"))
  local item = reaper.GetTrackMediaItem(track, 0)
  if not item then
    record("item", "none")
    return
  end
  record("item_mute", reaper.GetMediaItemInfo_Value(item, "B_MUTE"))
  record("item_length", reaper.GetMediaItemInfo_Value(item, "D_LENGTH"))
  local take = reaper.GetActiveTake(item)
  local source = take and reaper.GetMediaItemTake_Source(take)
  if not source then
    record("item_source", "none")
    return
  end
  record("item_source", reaper.GetMediaSourceFileName(source, ""))
  local length = reaper.GetMediaSourceLength(source)
  record("item_source_length", string.format("%.3f", length))
end)

play_briefly(function() return track end, function() return fx end)

step(function()
  render(CONFIG.render)
  return 1
end)

step(function()
  record("status_after_render", status(track, fx))
  if reaper.Main_SaveProjectEx then
    -- A copy, so that quitting does not stop to ask about changes.
    reaper.Main_SaveProjectEx(project, CONFIG.project, 0)
    record("project_saved", exists(CONFIG.project) and "yes" or "no")
  end
end)

reaper.defer(tick)
