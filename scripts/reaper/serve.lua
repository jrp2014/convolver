-- SPDX-License-Identifier: GPL-2.0-or-later
-- HOST-31: does one command at a time for the script outside REAPER, so
-- that one REAPER process serves a whole run of host checks. The script
-- outside writes CONFIG.command, one line "NUMBER<TAB>VERB<TAB>ARGUMENT...",
-- and reads CONFIG.answer, "NUMBER<TAB>ok<TAB>VALUE..." or
-- "NUMBER<TAB>error<TAB>MESSAGE". Tabs, newlines and backslashes inside a
-- field are escaped as common.lua's escape() writes them.
local watched = {}

local function unescape(text)
  local map = {t = "\t", r = "\r", n = "\n", ["\\"] = "\\"}
  return (text:gsub("\\(.)", function(letter) return map[letter] or letter end))
end

local function split(line)
  local fields = {}
  for field in (line .. "\t"):gmatch("(.-)\t") do
    fields[#fields + 1] = unescape(field)
  end
  return fields
end

local function answer(number, state, values)
  local parts = {tostring(number), state}
  for _, value in ipairs(values) do
    parts[#parts + 1] = escape(value)
  end
  local partial = CONFIG.answer .. ".partial"
  local file = assert(io.open(partial, "w"))
  file:write(table.concat(parts, "\t"), "\n")
  file:close()
  assert(os.rename(partial, CONFIG.answer))
end

local function track_at(text)
  local track = reaper.GetTrack(project, tonumber(text) or -1)
  if not track then error("the project has no track " .. tostring(text), 0) end
  return track
end

local function convolver_on(text)
  local track = track_at(text)
  local fx = find_convolver(track)
  if not fx then error("track " .. text .. " has no Convolver", 0) end
  return track, fx
end

local function channels_of(track)
  return math.floor(reaper.GetMediaTrackInfo_Value(track, "I_NCHAN"))
end

-- The largest peak each track's channels and the master's have shown since
-- "play", read on every pass while the transport runs.
local function watch()
  if reaper.GetPlayState() % 2 ~= 1 then return end
  local count = reaper.CountTracks(project)
  for index = -1, count - 1 do
    local track = index < 0 and reaper.GetMasterTrack(project) or reaper.GetTrack(project, index)
    local seen = watched[index] or {}
    for channel = 0, channels_of(track) - 1 do
      seen[channel] = math.max(seen[channel] or 0, reaper.Track_GetPeakInfo(track, channel))
    end
    watched[index] = seen
  end
end

local commands = {}

function commands.info()
  return {
    "reaper=" .. reaper.GetAppVersion(),
    "os=" .. reaper.GetOS(),
    "device_rate=" .. device_info("SRATE"),
    "device_block=" .. device_info("BSIZE"),
    "device_output=" .. device_info("IDENT_OUT"),
    "project_rate=" .. reaper.GetSetProjectInfo(project, "PROJECT_SRATE", 0, false),
    "tracks=" .. reaper.CountTracks(project),
  }
end

-- An empty project at RATE with the master at unity, whatever the default
-- template holds (as first.lua starts).
function commands.new(rate)
  for index = reaper.CountTracks(project) - 1, 0, -1 do
    reaper.DeleteTrack(reaper.GetTrack(project, index))
  end
  local master = reaper.GetMasterTrack(project)
  for index = reaper.TrackFX_GetCount(master) - 1, 0, -1 do
    reaper.TrackFX_Delete(master, index)
  end
  reaper.SetMediaTrackInfo_Value(master, "D_VOL", 1)
  reaper.SetMediaTrackInfo_Value(master, "D_PAN", 0)
  reaper.SetMediaTrackInfo_Value(master, "D_PANLAW", 1)
  reaper.GetSetProjectInfo(project, "PROJECT_SRATE", tonumber(rate), true)
  reaper.GetSetProjectInfo(project, "PROJECT_SRATE_USE", 1, true)
  -- REAPER runs effects at the sound device's rate until it next opens the
  -- device, and a rate set by a script does not always make it do so:
  -- closed and opened here, as Project Settings does, so that the project's
  -- rate is in use from now on. Not on a Mac, where the trial's settings
  -- have REAPER ask the device for that rate from the start, and where
  -- opening a person's sound output again could end in a question.
  local before = device_info("SRATE")
  local opened_again = "no"
  local mac = reaper.GetOS():match("^OSX") or reaper.GetOS():match("^macOS")
  if not mac and tonumber(before) and tonumber(before) ~= tonumber(rate) and reaper.Audio_Quit and reaper.Audio_Init then
    reaper.Audio_Quit()
    reaper.Audio_Init()
    opened_again = "yes"
  end
  return {
    tostring(reaper.GetSetProjectInfo(project, "PROJECT_SRATE", 0, false)),
    "the sound device was at " .. before .. " Hz, opened again: " .. opened_again ..
      ", now at " .. device_info("SRATE") .. " Hz",
  }
end

-- A new track of CHANNELS channels holding the sound file PATH from the
-- project's start, at unity with no fades. Answers the track's number.
function commands.track(path, channels)
  local before = reaper.CountTracks(project)
  reaper.SetEditCurPos(0, false, false)
  reaper.InsertMedia(path, 1) -- on a new track
  local track = reaper.GetTrack(project, before)
  if not track then error("REAPER did not insert " .. path, 0) end
  local item = reaper.GetTrackMediaItem(track, 0)
  if not item then error("REAPER made a track but put no item on it", 0) end
  reaper.SetMediaTrackInfo_Value(track, "D_VOL", 1)
  reaper.SetMediaTrackInfo_Value(track, "D_PAN", 0)
  reaper.SetMediaTrackInfo_Value(track, "D_PANLAW", 1)
  reaper.SetMediaTrackInfo_Value(track, "I_NCHAN", tonumber(channels))
  reaper.SetMediaItemInfo_Value(item, "D_POSITION", 0)
  reaper.SetMediaItemInfo_Value(item, "D_VOL", 1)
  for _, name in ipairs({"D_FADEINLEN", "D_FADEOUTLEN", "D_FADEINLEN_AUTO", "D_FADEOUTLEN_AUTO"}) do
    reaper.SetMediaItemInfo_Value(item, name, 0)
  end
  reaper.UpdateArrange()
  return {tostring(before), string.format("%.6f", reaper.GetMediaItemInfo_Value(item, "D_LENGTH"))}
end

-- Convolver on TRACK by the first of the NAMES REAPER knows ("VST3:Convolver",
-- "AU:Convolver"). Answers the name REAPER shows, its type and parameter count.
function commands.fx(text, ...)
  local track = track_at(text)
  local added = -1
  for _, name in ipairs({...}) do
    added = reaper.TrackFX_AddByName(track, name, false, -1)
    if added >= 0 then break end
  end
  if added < 0 then error("REAPER has no plug-in named " .. table.concat({...}, " or "), 0) end
  local _, name = reaper.TrackFX_GetFXName(track, added, "")
  return {name, fx_type(track, added), tostring(reaper.TrackFX_GetNumParams(track, added))}
end

-- REAPER lists the Audio Units a Mac has when it first shows its own list
-- of effects, and knows none by name before: shown here and closed again.
-- Answers whether the list was open before.
function commands.list_effects()
  local browser = 40271 -- View: Show FX browser window
  local open = reaper.GetToggleCommandState(browser) == 1
  if not open then
    reaper.Main_OnCommand(browser, 0)
    reaper.Main_OnCommand(browser, 0)
  end
  return {tostring(open)}
end

function commands.preset(text, path)
  local track, fx = convolver_on(text)
  return {tostring(reaper.TrackFX_SetPreset(track, fx, path))}
end

-- A track's saved state, as a project file holds it, written to a file and
-- taken back from one. It is the way to give an Audio Unit a preset's
-- state: REAPER 7.86 takes no .aupreset by TrackFX_SetPreset.
function commands.state_to(text, path)
  local track = track_at(text)
  local ok, state = reaper.GetTrackStateChunk(track, "", false)
  if not ok then error("REAPER gave no saved state for track " .. text, 0) end
  local file = assert(io.open(path, "wb"))
  file:write(state)
  file:close()
  return {tostring(#state)}
end

function commands.state_from(text, path)
  local track = track_at(text)
  local file = assert(io.open(path, "rb"))
  local state = file:read("a")
  file:close()
  return {tostring(reaper.SetTrackStateChunk(track, state, false))}
end

function commands.status(text)
  local track, fx = convolver_on(text)
  return {status(track, fx)}
end

-- Every parameter as "NAME=TEXT|NORMALIZED".
function commands.parameters(text)
  local track, fx = convolver_on(text)
  local values = {}
  for index = 0, reaper.TrackFX_GetNumParams(track, fx) - 1 do
    local _, name = reaper.TrackFX_GetParamName(track, fx, index, "")
    local _, shown = reaper.TrackFX_GetFormattedParamValue(track, fx, index, "")
    values[#values + 1] = string.format("%s=%s|%.9f", name, shown, reaper.TrackFX_GetParamNormalized(track, fx, index))
  end
  return values
end

-- Sets the parameter NAME to a normalized VALUE, as REAPER's own controls
-- and automation do. Answers what it then reads.
function commands.set(text, name, value)
  local track, fx = convolver_on(text)
  local index = find_parameter(track, fx, name)
  if not index then error("Convolver has no parameter named " .. name, 0) end
  reaper.TrackFX_SetParamNormalized(track, fx, index, tonumber(value))
  local _, shown = reaper.TrackFX_GetFormattedParamValue(track, fx, index, "")
  return {shown}
end

-- REAPER's own switch for the effect (its bypass), 1 for on.
function commands.enable(text, on)
  local track, fx = convolver_on(text)
  reaper.TrackFX_SetEnabled(track, fx, on == "1")
  return {tostring(reaper.TrackFX_GetEnabled(track, fx))}
end

function commands.mute(text, on)
  local track = track_at(text)
  reaper.SetMediaTrackInfo_Value(track, "B_MUTE", on == "1" and 1 or 0)
  return {tostring(reaper.GetMediaTrackInfo_Value(track, "B_MUTE"))}
end

-- Convolver's window in a floating window of its own, 1 to show it.
function commands.show(text, on)
  local track, fx = convolver_on(text)
  reaper.TrackFX_Show(track, fx, on == "1" and 3 or 2)
  return {}
end

function commands.shown(text)
  local track, fx = convolver_on(text)
  return {
    tostring(reaper.TrackFX_GetOpen(track, fx)),
    tostring(reaper.TrackFX_GetFloatingWindow(track, fx) ~= nil),
  }
end

-- Starts looped playback of the first SECONDS and forgets earlier peaks.
function commands.play(seconds)
  watched = {}
  reaper.GetSet_LoopTimeRange2(project, true, true, 0, tonumber(seconds), false)
  reaper.GetSetRepeatEx(project, 1)
  reaper.SetEditCurPos(0, false, false)
  reaper.OnPlayButton()
  return {}
end

-- Stops, and answers the peaks seen since "play": "master=A,B" and
-- "track0=A,B,...".
function commands.stop()
  local state = reaper.GetPlayState()
  reaper.OnStopButton()
  local values = {"play_state=" .. state, "device_rate=" .. device_info("SRATE")}
  for index = -1, reaper.CountTracks(project) - 1 do
    local seen = watched[index]
    if seen then
      local parts = {}
      for channel = 0, #seen do
        parts[#parts + 1] = string.format("%.6f", seen[channel] or 0)
      end
      values[#values + 1] = (index < 0 and "master" or ("track" .. index)) .. "=" .. table.concat(parts, ",")
    end
  end
  return values
end

-- Renders the whole project's master mix to FOLDER/NAME.wav at RATE with
-- CHANNELS channels and a one-second tail. The project's own rate is set to
-- RATE first: REAPER runs its effects at the project's rate and resamples
-- the result when the render's rate differs. Returns once the file is written.
function commands.render(folder, name, rate, channels)
  reaper.GetSetProjectInfo(project, "PROJECT_SRATE", tonumber(rate), true)
  reaper.GetSetProjectInfo(project, "PROJECT_SRATE_USE", 1, true)
  reaper.GetSetProjectInfo_String(project, "RENDER_FILE", folder, true)
  reaper.GetSetProjectInfo_String(project, "RENDER_PATTERN", name, true)
  reaper.GetSetProjectInfo_String(project, "RENDER_FORMAT", "evaw", true) -- WAV, default settings
  reaper.GetSetProjectInfo_String(project, "RENDER_FORMAT2", "", true)
  reaper.GetSetProjectInfo(project, "RENDER_SETTINGS", 0, true) -- the master mix
  reaper.GetSetProjectInfo(project, "RENDER_BOUNDSFLAG", 1, true) -- the entire project
  reaper.GetSetProjectInfo(project, "RENDER_CHANNELS", tonumber(channels), true)
  reaper.GetSetProjectInfo(project, "RENDER_SRATE", tonumber(rate), true)
  reaper.GetSetProjectInfo(project, "RENDER_TAILFLAG", 127, true)
  reaper.GetSetProjectInfo(project, "RENDER_TAILMS", 1000, true)
  reaper.GetSetProjectInfo(project, "RENDER_NORMALIZE", 0, true)
  reaper.GetSetProjectInfo(project, "RENDER_DITHER", 0, true)
  reaper.GetSetProjectInfo(project, "RENDER_ADDTOPROJ", 0, true)
  reaper.SetMediaTrackInfo_Value(reaper.GetMasterTrack(project), "I_NCHAN", tonumber(channels))
  reaper.Main_OnCommand(42230, 0) -- render with these settings, closing the dialog
  return {exists(folder .. "/" .. name .. ".wav") and "yes" or "no"}
end

function commands.save(path)
  if not reaper.Main_SaveProjectEx then error("This REAPER cannot save a project from a script; update it.", 0) end
  reaper.Main_SaveProjectEx(project, path, 0)
  return {exists(path) and "yes" or "no", tostring(reaper.IsProjectDirty(project))}
end

-- Opens PATH in place of the project, without asking about changes.
function commands.open(path)
  reaper.Main_openProject("noprompt:" .. path)
  local _, opened = reaper.EnumProjects(-1, "")
  return {opened, tostring(reaper.CountTracks(project))}
end

-- The step REAPER's Edit > Undo would take now, empty when there is none.
function commands.undo_name()
  return {reaper.Undo_CanUndo2(project) or "", reaper.Undo_CanRedo2(project) or ""}
end

function commands.undo()
  return {tostring(reaper.Undo_DoUndo2(project))}
end

function commands.redo()
  return {tostring(reaper.Undo_DoRedo2(project))}
end

local quitting = false
function commands.quit()
  quitting = true
  return {}
end

local function serve()
  watch()
  local file = io.open(CONFIG.command, "r")
  if file then
    local line = file:read("*l") or ""
    file:close()
    os.remove(CONFIG.command)
    local fields = split(line)
    local number, verb = fields[1], fields[2]
    local command = commands[verb or ""]
    if not command then
      answer(number, "error", {"no command named " .. tostring(verb)})
    else
      local arguments = {}
      for index = 3, #fields do
        arguments[#arguments + 1] = fields[index]
      end
      local ok, values = pcall(command, table.unpack(arguments))
      if ok then
        answer(number, "ok", values or {})
      else
        answer(number, "error", {tostring(values)})
      end
    end
  end
  if quitting then
    -- A project with unsaved changes would stop the quit at "Save changes?".
    if reaper.IsProjectDirty(project) ~= 0 and CONFIG.project and exists(CONFIG.project) then
      reaper.Main_openProject("noprompt:" .. CONFIG.project)
    end
    reaper.Main_OnCommand(40004, 0) -- File: Quit REAPER
    return
  end
  reaper.defer(serve)
end

answer(0, "ok", {"ready"})
reaper.defer(serve)
