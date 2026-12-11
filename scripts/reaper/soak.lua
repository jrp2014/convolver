-- SPDX-License-Identifier: GPL-2.0-or-later
local sources, returns = {}, {}
local soak = {}

-- REAPER's last audio and media underrun times and its clock, in
-- milliseconds, or nil when this REAPER does not report them.
local function underrun_times()
  if not reaper.GetUnderrunTime then return nil end
  local ok, audio, media, now = pcall(reaper.GetUnderrunTime)
  if not ok or type(audio) ~= "number" or type(media) ~= "number" or type(now) ~= "number" then
    return nil
  end
  return audio, media, now
end

local function record_underrun_times(key)
  local audio, media, now = underrun_times()
  if audio then
    record(key, string.format("%d %d %d", audio, media, now))
  else
    record(key, "unavailable")
  end
  return audio, media
end

local function named_track(index, name)
  reaper.InsertTrackAtIndex(index, false)
  local track = reaper.GetTrack(project, index)
  reaper.GetSetMediaTrackInfo_String(track, "P_NAME", name, true)
  reaper.SetMediaTrackInfo_Value(track, "D_VOL", 1)
  reaper.SetMediaTrackInfo_Value(track, "D_PAN", 0)
  reaper.SetMediaTrackInfo_Value(track, "D_PANLAW", 1)
  reaper.SetMediaTrackInfo_Value(track, "I_NCHAN", 2)
  return track
end

local function add_convolver(track)
  for _, name in ipairs(CONFIG.fx_names) do
    local added = reaper.TrackFX_AddByName(track, name, false, -1)
    if added >= 0 then return added end
  end
  error("REAPER has no VST3 plug-in named Convolver. Rescan in Settings > Plug-ins > VST.", 0)
end

local function all_settled()
  for _, entry in ipairs(returns) do
    if not settled(entry.track, entry.fx)() then return false end
  end
  return true
end

step(function()
  record("stage", "soak")
  record("reaper_version", reaper.GetAppVersion())
  record("os", reaper.GetOS())
  record("device_rate", device_info("SRATE"))
  record("device_block", device_info("BSIZE"))
  record("device_output", device_info("IDENT_OUT"))
  record("underrun_api", reaper.GetUnderrunTime and "yes" or "no")
  -- REAPER's anticipative FX settings, recorded as REAPER gives them: with
  -- anticipative processing, effects on these tracks run ahead of the
  -- device, so its block size is not their deadline.
  for _, name in ipairs({"workrender", "renderaheadlen"}) do
    local value = "(not reported)"
    if reaper.get_config_var_string then
      local ok, text = reaper.get_config_var_string(name)
      if ok then value = text end
    end
    record("config_" .. name, value)
  end
  record_underrun_times("underrun_setup")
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
  reaper.SetMediaTrackInfo_Value(master, "D_PANLAW", 1)
  reaper.SetMediaTrackInfo_Value(master, "I_NCHAN", 2)
  reaper.GetSetProjectInfo(project, "PROJECT_SRATE", CONFIG.rate, true)
  reaper.GetSetProjectInfo(project, "PROJECT_SRATE_USE", 1, true)
  record("project_rate", reaper.GetSetProjectInfo(project, "PROJECT_SRATE", 0, false))
end)

-- The sources: the same short sound for each track, at the times the
-- script outside chose, with silence between (and true silence in the
-- quiet windows). Each source plays dry to the master and sends to its own
-- return at unity.
step(function()
  local items = 0
  for index, sound in ipairs(CONFIG.sounds) do
    local track = named_track(index - 1, "Source " .. index)
    reaper.SetMediaTrackInfo_Value(track, "D_VOL", CONFIG.dry_gain)
    for _, start in ipairs(CONFIG.items[index]) do
      local item = reaper.AddMediaItemToTrack(track)
      local take = reaper.AddTakeToMediaItem(item)
      local source = reaper.PCM_Source_CreateFromFile(sound)
      if not source then error("REAPER could not read " .. sound, 0) end
      reaper.SetMediaItemTake_Source(take, source)
      reaper.SetMediaItemInfo_Value(item, "D_POSITION", start)
      reaper.SetMediaItemInfo_Value(item, "D_LENGTH", (reaper.GetMediaSourceLength(source)))
      reaper.SetMediaItemInfo_Value(item, "D_FADEINLEN", 0)
      reaper.SetMediaItemInfo_Value(item, "D_FADEOUTLEN", 0)
      items = items + 1
    end
    sources[index] = track
  end
  record("items", items)
  reaper.UpdateArrange()
end)

step(function()
  for index, preset in ipairs(CONFIG.presets) do
    local track = named_track(reaper.CountTracks(project), "Reverb " .. index)
    local send = reaper.CreateTrackSend(sources[index], track)
    if send < 0 then error("REAPER made no send from Source " .. index .. " to Reverb " .. index, 0) end
    reaper.SetTrackSendInfo_Value(sources[index], 0, send, "D_VOL", 1)
    reaper.SetTrackSendInfo_Value(sources[index], 0, send, "I_SENDMODE", 0) -- after the fader
    local fx = add_convolver(track)
    local _, name = reaper.TrackFX_GetFXName(track, fx, "")
    returns[index] = {track = track, fx = fx}
    record("fx_name_" .. index, name)
    record("fx_type_" .. index, fx_type(track, fx))
    record("preset_applied_" .. index, reaper.TrackFX_SetPreset(track, fx, preset))
  end
  record("tracks", reaper.CountTracks(project))
  return all_settled, CONFIG.settle_seconds
end)

step(function()
  for index, entry in ipairs(returns) do
    record("status_ready_" .. index, status(entry.track, entry.fx))
  end
  record_underrun_times("underrun_before")
  reaper.GetSetRepeatEx(project, 0)
  reaper.SetEditCurPos(0, false, false)
  reaper.OnPlayButton()
  return function() return reaper.GetPlayState() % 2 == 1 end, 10
end)

-- The soak itself: one test that REAPER calls between its own work until
-- the time is up or the transport stops. Each second it reads the underrun
-- times and the transport; every CONFIG.status_every seconds it reads each
-- return's Status, recording a reading only when it changes; halfway it
-- replaces one return's filter while the others play.
step(function()
  record("play_started", reaper.GetPlayState() % 2 == 1 and "yes" or "no")
  record("device_rate_playing", device_info("SRATE"))
  record("device_block_playing", device_info("BSIZE"))
  soak.start = reaper.time_precise()
  soak.next_poll, soak.next_status = 0, 0
  soak.last_audio, soak.last_media = underrun_times()
  record_underrun_times("underrun_playing")
  soak.underruns, soak.readings, soak.other, soak.changes = 0, 0, 0, 0
  -- Only changes from the readings before playing are recorded.
  soak.last_status = {}
  for index, entry in ipairs(returns) do
    soak.last_status[index] = status(entry.track, entry.fx)
  end
  local function read_statuses(elapsed)
    for index, entry in ipairs(returns) do
      local text = status(entry.track, entry.fx)
      soak.readings = soak.readings + 1
      -- Once the replacement is tried, its return is Active with either
      -- filter: whether the new one plays is check 6's question.
      local replaced = index == CONFIG.replace_return and soak.replaced
      if text ~= CONFIG.active[index] and not (replaced and text == CONFIG.replacement_active) then
        soak.other = soak.other + 1
      end
      if text ~= soak.last_status[index] then
        soak.changes = soak.changes + 1
        record("status_change_" .. soak.changes, string.format("%.1f s, Reverb %d: %s", elapsed, index, text))
        soak.last_status[index] = text
      end
    end
    record("status_readings", soak.readings)
    record("status_other", soak.other)
  end
  return function()
    local elapsed = reaper.time_precise() - soak.start
    if elapsed >= soak.next_poll then
      soak.next_poll = soak.next_poll + 1
      local audio, media = underrun_times()
      if audio and (audio ~= soak.last_audio or media ~= soak.last_media) then
        soak.underruns = soak.underruns + 1
        record("underrun_" .. soak.underruns, string.format("%.1f s: audio %d, media %d", elapsed, audio, media))
        soak.last_audio, soak.last_media = audio, media
      end
      if reaper.GetPlayState() % 2 ~= 1 then
        record("transport_stopped_at", string.format("%.1f", elapsed))
        return true
      end
    end
    if elapsed >= soak.next_status then
      soak.next_status = soak.next_status + CONFIG.status_every
      read_statuses(elapsed)
    end
    if not soak.replaced and elapsed >= CONFIG.replace_at then
      soak.replaced = elapsed
      local entry = returns[CONFIG.replace_return]
      record("replacement_at", string.format("%.1f", elapsed))
      record("replacement_applied", reaper.TrackFX_SetPreset(entry.track, entry.fx, CONFIG.replacement))
    end
    if soak.replaced and not soak.replacement_read then
      local entry = returns[CONFIG.replace_return]
      local waited = elapsed - soak.replaced
      -- The old filter reads its own text until the new one plays, so the
      -- reading waits for the replacement's (a stereo filter replaced by a
      -- true-stereo one) or for the settling time.
      local swapped = status(entry.track, entry.fx) == CONFIG.replacement_active
      local tells = CONFIG.active[CONFIG.replace_return] ~= CONFIG.replacement_active
      if (swapped and (tells or waited >= 2)) or waited >= CONFIG.settle_seconds then
        soak.replacement_read = true
        record("replacement_status", status(entry.track, entry.fx))
        record("replacement_settled_after", string.format("%.1f", waited))
      end
    end
    return elapsed >= CONFIG.duration
  end, CONFIG.duration + 60
end)

step(function()
  local elapsed = reaper.time_precise() - soak.start
  record("soak_seconds", string.format("%.1f", elapsed))
  record("play_state", reaper.GetPlayState())
  record("play_position", string.format("%.3f", reaper.GetPlayPosition()))
  record_underrun_times("underrun_after")
  for index, entry in ipairs(returns) do
    record("status_end_" .. index, status(entry.track, entry.fx))
  end
  reaper.OnStopButton()
  -- The size of the replaced return's state, which holds its filter, tells
  -- the replacement from the filter it replaced, as well as its Status.
  local replaced = returns[CONFIG.replace_return]
  local ok, chunk = reaper.TrackFX_GetNamedConfigParm(replaced.track, replaced.fx, "vst_chunk")
  record("state_chars_" .. CONFIG.replace_return, ok and #chunk or "unavailable")
  return 0.5
end)

step(function()
  if reaper.Main_SaveProjectEx then
    reaper.Main_SaveProjectEx(project, CONFIG.project, 0)
    record("project_saved", exists(CONFIG.project) and "yes" or "no")
  end
end)

reaper.defer(tick)
