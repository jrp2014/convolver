-- SPDX-License-Identifier: GPL-2.0-or-later
-- Written by scripts/reaper_check.py (HOST-11). It runs inside REAPER and
-- records what it sees in CONFIG.results, one "key<TAB>value" line each.
local project = 0
local results = {}

local function escape(text)
  return (tostring(text):gsub("\\", "\\\\"):gsub("\t", "\\t"):gsub("\r", "\\r"):gsub("\n", "\\n"))
end

-- Puts the finished file PARTIAL in the place of PATH. Where a rename
-- replaces a file, as on macOS and Linux, the script outside never finds
-- PATH missing or half written. Windows refuses to rename onto a file
-- that exists, and to remove one that the script outside is reading at
-- that moment: there the old file is removed first, and both are tried
-- again for two seconds.
local function replace(partial, path)
  local stop = os.clock() + 2
  local renamed, problem
  repeat
    renamed, problem = os.rename(partial, path)
    if renamed then return end
    os.remove(path)
  until os.clock() > stop
  error("could not put " .. partial .. " in the place of " .. path .. ": " .. tostring(problem))
end

-- Rewrites the whole file each time, through a rename, so that the script
-- outside REAPER never reads half a line and keeps everything up to a crash.
-- A key recorded again keeps its place and takes the new value.
local function record(key, value)
  if value == nil then value = "" end
  local found = false
  for _, entry in ipairs(results) do
    if entry[1] == key then
      entry[2], found = tostring(value), true
    end
  end
  if not found then results[#results + 1] = {key, tostring(value)} end
  local partial = CONFIG.results .. ".partial"
  local file = assert(io.open(partial, "w"))
  for _, entry in ipairs(results) do
    file:write(entry[1], "\t", escape(entry[2]), "\n")
  end
  file:close()
  replace(partial, CONFIG.results)
end

local function exists(path)
  local file = io.open(path, "rb")
  if file then
    file:close()
    return true
  end
  return false
end

local function device_info(name)
  local ok, value = reaper.GetAudioDeviceInfo(name, "")
  if ok then return value end
  return "(not reported)"
end

-- The plug-in type ("VST3"), which REAPER's naming preferences can hide
-- from the displayed name.
local function fx_type(track, fx)
  if not reaper.TrackFX_GetNamedConfigParm then return "" end
  local ok, value = reaper.TrackFX_GetNamedConfigParm(track, fx, "fx_type")
  if ok then return value end
  return ""
end

local function find_convolver(track)
  for fx = 0, reaper.TrackFX_GetCount(track) - 1 do
    local _, name = reaper.TrackFX_GetFXName(track, fx, "")
    if name:find("Convolver", 1, true) then return fx, name end
  end
end

local function find_parameter(track, fx, wanted)
  for index = 0, reaper.TrackFX_GetNumParams(track, fx) - 1 do
    local _, name = reaper.TrackFX_GetParamName(track, fx, index, "")
    if name == wanted then return index end
  end
end

-- The full text of Convolver's read-only Status parameter.
local function status(track, fx)
  local index = find_parameter(track, fx, "Status")
  if not index then return "(no Status parameter)" end
  local _, text = reaper.TrackFX_GetFormattedParamValue(track, fx, index, "")
  return text
end

-- Waits past "No filter" and past any waiting text ("Filter selected.
-- Waiting..." or "...; waiting for audio settings"), so that a brief
-- waiting state is not what the check reads.
local function settled(track, fx)
  return function()
    local text = status(track, fx)
    return text:find("^No filter") == nil and text:find("aiting", 1, true) == nil
  end
end

local function prepare_render(name)
  reaper.GetSetProjectInfo_String(project, "RENDER_FILE", CONFIG.output, true)
  reaper.GetSetProjectInfo_String(project, "RENDER_PATTERN", name, true)
  reaper.GetSetProjectInfo_String(project, "RENDER_FORMAT", "evaw", true) -- WAV, default settings
  reaper.GetSetProjectInfo_String(project, "RENDER_FORMAT2", "", true)
  reaper.GetSetProjectInfo(project, "RENDER_SETTINGS", 0, true) -- the master mix
  reaper.GetSetProjectInfo(project, "RENDER_BOUNDSFLAG", 1, true) -- the entire project
  reaper.GetSetProjectInfo(project, "RENDER_CHANNELS", 2, true)
  reaper.GetSetProjectInfo(project, "RENDER_SRATE", CONFIG.rate, true)
  reaper.GetSetProjectInfo(project, "RENDER_TAILFLAG", 127, true) -- a tail for every bound
  reaper.GetSetProjectInfo(project, "RENDER_TAILMS", 1000, true)
  reaper.GetSetProjectInfo(project, "RENDER_NORMALIZE", 0, true)
  reaper.GetSetProjectInfo(project, "RENDER_DITHER", 0, true)
  reaper.GetSetProjectInfo(project, "RENDER_ADDTOPROJ", 0, true)
end

local function render(name)
  prepare_render(name)
  record(name .. "_started", "yes")
  -- File: Render project, using the most recent render settings, auto-close
  -- render dialog. It returns once the file is written.
  reaper.Main_OnCommand(42230, 0)
  record(name .. "_written", exists(CONFIG.output .. "/" .. name .. ".wav") and "yes" or "no")
  record(name .. "_tracks", reaper.CountTracks(project))
end

-- REAPER runs a script's code between its own work, so each step returns:
-- nothing (go on), a number of seconds to wait, or a test and a timeout to
-- wait for. An error ends the run, and the script outside reports it.
local steps, position, resume_at, waiting = {}, 1, 0, nil
local function step(action) steps[#steps + 1] = action end

local function finish(message)
  if message then record("error", message) end
  if CONFIG.stage_finished then
    CONFIG.stage_finished()
    record("done", "yes")
    return
  end
  -- A project with unsaved changes would stop the quit at "Save changes?".
  -- Opening the copy just saved, without that prompt, leaves nothing to ask.
  if reaper.IsProjectDirty(project) ~= 0 and exists(CONFIG.project) then
    record("dirty_at_quit", "yes")
    reaper.Main_openProject("noprompt:" .. CONFIG.project)
  end
  record("done", "yes")
  reaper.Main_OnCommand(40004, 0) -- File: Quit REAPER
end

local function tick()
  local now = reaper.time_precise()
  if waiting then
    local ok, ready = pcall(waiting.test)
    if not ok then
      finish("while waiting: " .. tostring(ready))
      return
    end
    if not ready and now < waiting.deadline then
      reaper.defer(tick)
      return
    end
    waiting = nil
  elseif now < resume_at then
    reaper.defer(tick)
    return
  end
  local action = steps[position]
  if not action then
    finish()
    return
  end
  position = position + 1
  local ok, result, timeout = pcall(action)
  if not ok then
    finish("step " .. (position - 1) .. ": " .. tostring(result))
    return
  end
  if type(result) == "number" then
    resume_at = now + result
  elseif type(result) == "function" then
    waiting = {test = result, deadline = now + (timeout or 10)}
  end
  reaper.defer(tick)
end

-- REAPER stops at the end of a project, and the example lasts 85 ms, so
-- Status would be read after the transport stopped (jrp's first run, 21
-- November 2026). Repeat over the first seconds keeps it running until the
-- reading; the project's own loop and repeat come back afterwards.
-- ROBUST-16: the track's and the master's peak meters are read on every
-- tick while it plays, so a silent reopened render can be told apart from
-- silent playback.
local function play_briefly(track, fx)
  local loop_start, loop_end, repeat_before
  local peaks = {track = 0, master = 0}
  step(function()
    loop_start, loop_end = reaper.GetSet_LoopTimeRange2(project, false, true, 0, 0, false)
    repeat_before = reaper.GetSetRepeatEx(project, -1)
    reaper.GetSet_LoopTimeRange2(project, true, true, 0, CONFIG.play_seconds + 1, false)
    reaper.GetSetRepeatEx(project, 1)
    reaper.SetEditCurPos(0, false, false)
    reaper.OnPlayButton()
    return function() return reaper.GetPlayState() % 2 == 1 end, 10
  end)
  step(function()
    record("play_started", reaper.GetPlayState() % 2 == 1 and "yes" or "no")
    local master = reaper.GetMasterTrack(project)
    local stop_at = reaper.time_precise() + CONFIG.play_seconds
    return function()
      local playing = track()
      for channel = 0, 1 do
        if playing then peaks.track = math.max(peaks.track, reaper.Track_GetPeakInfo(playing, channel)) end
        peaks.master = math.max(peaks.master, reaper.Track_GetPeakInfo(master, channel))
      end
      return reaper.time_precise() >= stop_at
    end, CONFIG.play_seconds + 5
  end)
  step(function()
    record("peak_track_playing", string.format("%.6f", peaks.track))
    record("peak_master_playing", string.format("%.6f", peaks.master))
    record("play_state", reaper.GetPlayState())
    record("play_position", string.format("%.3f", reaper.GetPlayPosition()))
    record("device_rate_playing", device_info("SRATE"))
    record("device_block_playing", device_info("BSIZE"))
    record("status_playing", status(track(), fx()))
    reaper.OnStopButton()
    reaper.GetSet_LoopTimeRange2(project, true, true, loop_start, loop_end, false)
    reaper.GetSetRepeatEx(project, repeat_before)
    return 0.5
  end)
end
