-- SPDX-License-Identifier: GPL-2.0-or-later
-- Appended to reaper_check.LUA_COMMON by compare_reaverb.py. All files are in the run directory.
local r = reaper
local source, first_fx
local function unity(track, channels)
  r.SetMediaTrackInfo_Value(track, "D_VOL", 1)
  r.SetMediaTrackInfo_Value(track, "D_PANLAW", 1)
  r.SetMediaTrackInfo_Value(track, "I_NCHAN", channels)
end

local function add_fx(track, name)
  local fx = r.TrackFX_AddByName(track, name, false, -1)
  assert(fx >= 0, "could not instantiate " .. name)
  local _, ident = r.TrackFX_GetNamedConfigParm(track, fx, "fx_ident")
  record("ident_" .. name, ident)
  return fx
end

local function file_fx(track, path)
  local fx = add_fx(track, "ReaVerb (Cockos)")
  local function item(index, value)
    assert(r.TrackFX_SetNamedConfigParm(track, fx, "ITEM" .. index, value), value)
    local ok, actual = r.TrackFX_GetNamedConfigParm(track, fx, "ITEM" .. index)
    assert(ok, value)
    record("module_" .. tostring(r.GetMediaTrackInfo_Value(track, "IP_TRACKNUMBER")) .. "_" .. index, actual)
  end
  assert(not path:find('"', 1, true), "unsupported quote in IR path")
  item(0, 'FILELDR "' .. path .. '" 60')
  if CONFIG.edit == "reverse" then item(1, "REVERSE 1 0 0") end
  if CONFIG.edit == "trim" then item(1, "BASICEDIT 1 0 1000 1 0 1 0") end
  assert(r.TrackFX_SetNamedConfigParm(track, fx, "DONE", ""))
  assert(r.TrackFX_SetParam(track, fx, assert(find_parameter(track, fx, "Wet")), 1))
  assert(r.TrackFX_SetParam(track, fx, assert(find_parameter(track, fx, "Dry")), 0))
  for _, name in ipairs({"ZL mode", "LL mode", "Max FFT size"}) do
    local p = assert(find_parameter(track, fx, name))
    if CONFIG.live and name == "ZL mode" then r.TrackFX_SetParam(track, fx, p, 1) end
    record(name, select(2, r.TrackFX_GetFormattedParamValue(track, fx, p, "")))
  end
  return fx
end

local function setup()
  r.Main_openProject("noprompt:" .. CONFIG.project)
  assert(r.CountTracks(0) == 0, "expected an empty benchmark project")
  r.GetSetProjectInfo(0, "PROJECT_SRATE", 48000, true)
  r.GetSetProjectInfo(0, "PROJECT_SRATE_USE", 1, true)
  unity(r.GetMasterTrack(0), CONFIG.channels)
  r.InsertMedia(CONFIG.input, 1)
  source = assert(r.GetTrack(0, 0))
  unity(source, CONFIG.channels)
  if CONFIG.live then
    r.SetMediaTrackInfo_Value(source, "I_PERFFLAGS", 2) -- disable anticipative FX
    r.SetMediaTrackInfo_Value(source, "I_RECINPUT", -1)
    r.SetMediaTrackInfo_Value(source, "I_RECARM", 1)
    r.SetMediaTrackInfo_Value(source, "I_RECMON", 1)
    local item = assert(r.GetTrackMediaItem(source, 0))
    r.SetMediaItemInfo_Value(item, "B_LOOPSRC", 1)
    r.SetMediaItemInfo_Value(item, "D_LENGTH", CONFIG.seconds + 6)
    add_fx(source, "JS: EDGE5 source")
  end
  if CONFIG.product == "Convolver" then
    first_fx = add_fx(source, "VST3: Convolver")
    assert(r.TrackFX_SetPreset(source, first_fx, CONFIG.preset), "preset load failed")
  elseif CONFIG.product == "ReaVerb" and CONFIG.channels == 6 then
    r.SetMediaTrackInfo_Value(source, "B_MAINSEND", 0)
    for channel = 0, 5 do
      local idx = r.CountTracks(0)
      r.InsertTrackAtIndex(idx, true)
      local t = r.GetTrack(0, idx)
      unity(t, 2)
      r.SetMediaTrackInfo_Value(t, "C_MAINSEND_NCH", 1)
      r.SetMediaTrackInfo_Value(t, "C_MAINSEND_OFFS", channel)
      local send = r.CreateTrackSend(source, t)
      r.SetTrackSendInfo_Value(source, 0, send, "I_SRCCHAN", 1024 + math.floor(channel / 3))
      r.SetTrackSendInfo_Value(source, 0, send, "I_DSTCHAN", 1024)
      file_fx(t, CONFIG.paths[channel + 1])
      if CONFIG.edit == "crossover-revised" and channel == 1 then
        r.SetTrackSendInfo_Value(source, 0, send, "D_VOL", 0.5)
      elseif CONFIG.edit == "crossover-revised" and channel == 4 then
        local delay = add_fx(t, "JS: Time Adjustment Delay")
        local p = assert(find_parameter(t, delay, "Delay Amount (ms)"))
        assert(r.TrackFX_SetParam(t, delay, p, 1))
      end
    end
  elseif CONFIG.product == "ReaVerb" then
    first_fx = file_fx(source, CONFIG.paths[1])
  end
  if CONFIG.live then
    if CONFIG.product == "Delayed control" then
      local delay = add_fx(source, "JS: Time Adjustment Delay")
      assert(r.TrackFX_SetParam(source, delay, assert(find_parameter(source, delay, "Additional Delay Amount (spls)")), 137))
    end
    local receiver = add_fx(source, "JS: EDGE5 receiver")
    for slot = 1, CONFIG.copies-1 do
      local index = r.CountTracks(0)
      r.InsertTrackAtIndex(index, true)
      local t = r.GetTrack(0,index)
      r.SetMediaTrackInfo_Value(t, "I_PERFFLAGS", 2)
      r.SetMediaTrackInfo_Value(t, "I_RECINPUT", -1)
      r.SetMediaTrackInfo_Value(t, "I_RECARM", 1)
      r.SetMediaTrackInfo_Value(t, "I_RECMON", 1)
      for fx = 0, receiver do r.TrackFX_CopyToTrack(source,fx,t,fx,false) end
      assert(r.TrackFX_GetCount(t) == receiver+1, "could not duplicate the live chain")
      for _, fx in ipairs({0,receiver}) do assert(r.TrackFX_SetParam(t,fx,0,slot)) end
    end
  end
  return 1
end

step(function()
  record("version", r.GetAppVersion())
  record("profile", r.GetResourcePath())
  assert(r.GetResourcePath() == CONFIG.profile, "wrong REAPER profile")
  if CONFIG.reopen then
    r.Main_openProject("noprompt:" .. CONFIG.project)
    source = assert(r.GetTrack(0, 0))
    first_fx = 0
    record("reopened_fx", select(2, r.TrackFX_GetFXName(source, first_fx, "")))
    record("reopened_media", r.GetMediaSourceFileName(r.GetMediaItemTake_Source(
      r.GetActiveTake(r.GetTrackMediaItem(source, 0))), ""))
    if CONFIG.product == "Convolver" then return settled(source, first_fx), 4 end
    return 1
  end
  return setup()
end)

step(function()
  if not CONFIG.reopen then r.Main_SaveProject(0, false) end
  if first_fx then
    record("reported_pdc", select(2, r.TrackFX_GetNamedConfigParm(source, first_fx, "pdc")))
    if CONFIG.product == "Convolver" then record("status", status(source, first_fx)) end
  end
  if not CONFIG.live then
    prepare_render("render")
    r.GetSetProjectInfo(0, "RENDER_CHANNELS", CONFIG.channels, true)
    r.GetSetProjectInfo(0, "RENDER_TAILFLAG", 0, true)
    local start = r.time_precise()
    r.Main_OnCommand(42230, 0)
    record("render_seconds", r.time_precise()-start)
    assert(exists(CONFIG.output .. "/render.wav"), "no render")
    return
  end
  -- Silence hardware output downstream of both probes.
  r.SetMediaTrackInfo_Value(r.GetMasterTrack(0), "D_VOL", 0)
  r.gmem_attach("EDGE5_paired_probes")
  for i = 0, 8*CONFIG.copies-1 do r.gmem_write(i, 0) end
  r.SetEditCurPos(0, false, false)
  r.OnPlayButton()
  return 1
end)
if CONFIG.live then
  local function counters(key)
    if r.GetUnderrunTime then
      local a, m, now = r.GetUnderrunTime()
      record(key, string.format("%d %d %d", a, m, now))
    end
  end
  step(function()
    assert((r.GetPlayState() & 1) ~= 0, "transport did not start")
    record("device_rate", device_info("SRATE"))
    record("device_block", device_info("BSIZE"))
    record("device", device_info("IDENT_OUT"))
    record("start_position", r.GetPlayPosition())
    counters("before")
    return CONFIG.seconds
  end)
  step(function()
    assert((r.GetPlayState() & 1) ~= 0, "transport stopped")
    counters("after")
    record("end_position", r.GetPlayPosition())
    for slot=0,CONFIG.copies-1 do
      local prefix = slot==0 and "" or "copy_" .. slot .. "_"
      for i, key in ipairs({"emission", "arrival", "probe_block", "emissions", "arrivals", "left_marker", "right_marker"}) do
        local v = r.gmem_read(8*slot+i)
        record(prefix .. key, i<=5 and math.floor(v) or v)
      end
    end
    r.OnStopButton()
  end)
end
r.defer(tick)
