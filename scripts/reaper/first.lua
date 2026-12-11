-- SPDX-License-Identifier: GPL-2.0-or-later
local track, fx

step(function()
  record("stage", "first")
  record("reaper_version", reaper.GetAppVersion())
  record("os", reaper.GetOS())
  record("device_rate", device_info("SRATE"))
  record("device_block", device_info("BSIZE"))
  record("device_output", device_info("IDENT_OUT"))
  -- A default template can add tracks or master effects; this project
  -- starts empty, with the master at unity.
  record("template_tracks", reaper.CountTracks(project))
  for index = reaper.CountTracks(project) - 1, 0, -1 do
    reaper.DeleteTrack(reaper.GetTrack(project, index))
  end
  local master = reaper.GetMasterTrack(project)
  record("template_master_fx", reaper.TrackFX_GetCount(master))
  for index = reaper.TrackFX_GetCount(master) - 1, 0, -1 do
    reaper.TrackFX_Delete(master, index)
  end
  reaper.SetMediaTrackInfo_Value(master, "D_VOL", 1)
  reaper.SetMediaTrackInfo_Value(master, "D_PAN", 0)
  -- A gain of 1 at the centre, whatever the project's default pan law
  -- (taken from REAPER's preferences or template), which -1 would follow.
  reaper.SetMediaTrackInfo_Value(master, "D_PANLAW", 1)
  reaper.SetMediaTrackInfo_Value(master, "I_NCHAN", 2)
  reaper.GetSetProjectInfo(project, "PROJECT_SRATE", CONFIG.rate, true)
  reaper.GetSetProjectInfo(project, "PROJECT_SRATE_USE", 1, true)
  record("project_rate", reaper.GetSetProjectInfo(project, "PROJECT_SRATE", 0, false))
end)

step(function()
  reaper.SetEditCurPos(0, false, false)
  reaper.InsertMedia(CONFIG.input, 1) -- on a new track, at the start
  track = reaper.GetTrack(project, 0)
  if not track then error("REAPER did not insert " .. CONFIG.input, 0) end
  local item = reaper.GetTrackMediaItem(track, 0)
  if not item then error("REAPER made a track but put no item on it", 0) end
  reaper.SetMediaTrackInfo_Value(track, "D_VOL", 1)
  reaper.SetMediaTrackInfo_Value(track, "D_PAN", 0)
  reaper.SetMediaTrackInfo_Value(track, "D_PANLAW", 1)
  reaper.SetMediaTrackInfo_Value(track, "I_NCHAN", 2)
  reaper.SetMediaItemInfo_Value(item, "D_POSITION", 0)
  reaper.SetMediaItemInfo_Value(item, "D_VOL", 1)
  for _, name in ipairs({"D_FADEINLEN", "D_FADEOUTLEN", "D_FADEINLEN_AUTO", "D_FADEOUTLEN_AUTO"}) do
    reaper.SetMediaItemInfo_Value(item, name, 0)
  end
  record("tracks", reaper.CountTracks(project))
  record("item_position", reaper.GetMediaItemInfo_Value(item, "D_POSITION"))
  record("item_length", reaper.GetMediaItemInfo_Value(item, "D_LENGTH"))
  reaper.UpdateArrange()
end)

step(function()
  local added = -1
  for _, name in ipairs(CONFIG.fx_names) do
    added = reaper.TrackFX_AddByName(track, name, false, -1)
    if added >= 0 then break end
  end
  if added < 0 then
    error("REAPER has no VST3 plug-in named Convolver. Rescan in Settings > Plug-ins > VST.", 0)
  end
  fx = added
  local _, name = reaper.TrackFX_GetFXName(track, fx, "")
  record("fx_name", name)
  record("fx_type", fx_type(track, fx))
  record("fx_parameters", reaper.TrackFX_GetNumParams(track, fx))
  return 1
end)

step(function()
  record("status_initial", status(track, fx))
  record("preset_applied", reaper.TrackFX_SetPreset(track, fx, CONFIG.preset))
  return settled(track, fx), 15
end)

step(function()
  record("status_after_preset", status(track, fx))
end)

play_briefly(function() return track end, function() return fx end)

step(function()
  render(CONFIG.render)
  return 1
end)

step(function()
  record("status_after_render", status(track, fx))
  if not reaper.Main_SaveProjectEx then error("This REAPER cannot save a project from a script; update it.", 0) end
  reaper.Main_SaveProjectEx(project, CONFIG.project, 0)
  record("project_saved", exists(CONFIG.project) and "yes" or "no")
  record("dirty_after_save", reaper.IsProjectDirty(project))
end)

reaper.defer(tick)
