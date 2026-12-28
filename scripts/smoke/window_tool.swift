// SPDX-License-Identifier: GPL-2.0-or-later
// HOST-31: what the release smoke test's trial asks of macOS about other
// programs, none of which needs a permission to control them: a host's
// windows listed so that screencapture can take one, and the Mac's sound
// devices, whose sample rate a host changes and the trial puts back.
// Convolver's window is worked in trial_host.m, a host of the trial's own,
// from inside that program.
//
// Usage: window_tool COMMAND ...
//   permissions               "screen=yes|no": whether the program this
//                             runs under (Terminal) may take pictures of
//                             other programs' windows (Screen & System
//                             Audio Recording). It asks macOS for nothing.
//   windows PID               the program's windows, one a line:
//                             NUMBER<TAB>LAYER<TAB>ON-SCREEN<TAB>X,Y,W,H<TAB>NAME
//                             (NUMBER is what screencapture -l takes; NAME
//                             is empty without the permission above)
//   sound                     the Mac's default sound output and input, one
//                             a line: ROLE<TAB>DEVICE<TAB>RATE<TAB>NAME<TAB>RATES
//                             (the sample rate it is at, and those it has)
//   sound-rate DEVICE RATE    sets that device's sample rate, as Audio MIDI
//                             Setup does
// Exits 0 when the command did its work, 1 when it could not (the reason on
// standard error), 2 for a wrong command line.

import AppKit
import CoreAudio
import Foundation

func fail(_ message: String, code: Int32 = 1) -> Never {
    FileHandle.standardError.write(Data(("window_tool: " + message + "\n").utf8))
    exit(code)
}

// The Mac's default sound output or input device.
func soundDevice(_ selector: AudioObjectPropertySelector) -> AudioDeviceID? {
    var address = AudioObjectPropertyAddress(
        mSelector: selector, mScope: kAudioObjectPropertyScopeGlobal, mElement: kAudioObjectPropertyElementMain)
    var device = AudioDeviceID(0)
    var size = UInt32(MemoryLayout<AudioDeviceID>.size)
    let status = AudioObjectGetPropertyData(AudioObjectID(kAudioObjectSystemObject), &address, 0, nil, &size, &device)
    return status == noErr && device != 0 ? device : nil
}

func soundAddress(_ selector: AudioObjectPropertySelector) -> AudioObjectPropertyAddress {
    AudioObjectPropertyAddress(
        mSelector: selector, mScope: kAudioObjectPropertyScopeGlobal, mElement: kAudioObjectPropertyElementMain)
}

// The sample rate a sound device is at.
func soundRate(_ device: AudioDeviceID) -> Double? {
    var address = soundAddress(kAudioDevicePropertyNominalSampleRate)
    var rate = Float64(0)
    var size = UInt32(MemoryLayout<Float64>.size)
    return AudioObjectGetPropertyData(device, &address, 0, nil, &size, &rate) == noErr ? rate : nil
}

func soundName(_ device: AudioDeviceID) -> String {
    var address = soundAddress(kAudioObjectPropertyName)
    var name: Unmanaged<CFString>?
    var size = UInt32(MemoryLayout<Unmanaged<CFString>?>.size)
    guard AudioObjectGetPropertyData(device, &address, 0, nil, &size, &name) == noErr, let found = name else {
        return "device \(device)"
    }
    return found.takeRetainedValue() as String
}

// The sample rates a sound device has, a range as "LOW-HIGH".
func soundRates(_ device: AudioDeviceID) -> [String] {
    var address = soundAddress(kAudioDevicePropertyAvailableNominalSampleRates)
    var size = UInt32(0)
    guard AudioObjectGetPropertyDataSize(device, &address, 0, nil, &size) == noErr, size > 0 else { return [] }
    var ranges = [AudioValueRange](repeating: AudioValueRange(), count: Int(size) / MemoryLayout<AudioValueRange>.size)
    guard AudioObjectGetPropertyData(device, &address, 0, nil, &size, &ranges) == noErr else { return [] }
    return ranges.map { (range: AudioValueRange) -> String in
        let (low, high) = (Int(range.mMinimum.rounded()), Int(range.mMaximum.rounded()))
        return low == high ? String(low) : "\(low)-\(high)"
    }
}

let arguments = Array(CommandLine.arguments.dropFirst())
guard let command = arguments.first else {
    fail("usage: window_tool COMMAND ... (the commands are at the top of window_tool.swift)", code: 2)
}

func argument(_ index: Int, _ what: String) -> String {
    guard arguments.count > index else { fail("\(command) needs \(what)", code: 2) }
    return arguments[index]
}

func process() -> pid_t {
    guard let pid = pid_t(argument(1, "a process number")) else { fail("\(arguments[1]) is not a process number", code: 2) }
    return pid
}

setvbuf(stdout, nil, _IOLBF, 0)
switch command {
case "permissions":
    print("screen=\(CGPreflightScreenCaptureAccess() ? "yes" : "no")")

case "windows":
    let pid = process()
    let all = (CGWindowListCopyWindowInfo([.optionAll], kCGNullWindowID) as? [[String: Any]]) ?? []
    for window in all where (window[kCGWindowOwnerPID as String] as? NSNumber)?.int32Value == pid {
        let bounds = (window[kCGWindowBounds as String] as? [String: Any]) ?? [:]
        func number(_ key: String) -> Int { (bounds[key] as? NSNumber)?.intValue ?? 0 }
        let fields: [String] = [
            String((window[kCGWindowNumber as String] as? NSNumber)?.intValue ?? 0),
            String((window[kCGWindowLayer as String] as? NSNumber)?.intValue ?? 0),
            ((window[kCGWindowIsOnscreen as String] as? NSNumber)?.boolValue ?? false) ? "on-screen" : "hidden",
            "\(number("X")),\(number("Y")),\(number("Width")),\(number("Height"))",
            (window[kCGWindowName as String] as? String) ?? "",
        ]
        print(fields.joined(separator: "\t"))
    }

case "sound":
    let roles: [(String, AudioObjectPropertySelector)] = [
        ("output", kAudioHardwarePropertyDefaultOutputDevice), ("input", kAudioHardwarePropertyDefaultInputDevice),
    ]
    for (role, selector) in roles {
        guard let device = soundDevice(selector), let rate = soundRate(device) else { continue }
        let fields: [String] = [
            role, String(device), String(Int(rate.rounded())), soundName(device),
            soundRates(device).joined(separator: ","),
        ]
        print(fields.joined(separator: "\t"))
    }

case "sound-rate":
    guard let device = AudioDeviceID(argument(1, "a sound device's number")),
        let wanted = Double(argument(2, "a sample rate"))
    else { fail("sound-rate takes a device's number and a sample rate", code: 2) }
    guard let was = soundRate(device) else { fail("device \(device) gives no sample rate") }
    var address = soundAddress(kAudioDevicePropertyNominalSampleRate)
    var rate = Float64(wanted)
    let status = AudioObjectSetPropertyData(device, &address, 0, nil, UInt32(MemoryLayout<Float64>.size), &rate)
    // The device takes a moment to change.
    let end = Date().addingTimeInterval(3)
    while abs((soundRate(device) ?? 0) - wanted) >= 1 && Date() < end { usleep(100_000) }
    let now = soundRate(device) ?? 0
    print("device \(device): was \(Int(was.rounded())) Hz, now \(Int(now.rounded())) Hz (status \(status))")
    exit(abs(now - wanted) < 1 ? 0 : 1)

default:
    fail("no command named \(command) (the commands are at the top of window_tool.swift)", code: 2)
}
