// SPDX-License-Identifier: GPL-2.0-or-later
// HOST-31: works another program's windows from a script, for the release
// smoke test's trial: lists and names a host's windows so that
// screencapture can take one, prints what accessibility says of them, and
// does what a person does with the pointer and the keys. It reaches
// Convolver's window in whatever hosts it (REAPER, or au_host.swift's
// window with the Audio Unit's view out of process), since the system's
// accessibility crosses into a plug-in's view.
//
// Usage: window_tool COMMAND ...
//   permissions [ask]         "screen=yes|no accessibility=yes|no" for the
//                             program this runs under (Terminal); with ask,
//                             macOS shows its request for each one missing
//   windows PID               the program's windows, one a line:
//                             NUMBER<TAB>LAYER<TAB>ON-SCREEN<TAB>X,Y,W,H<TAB>NAME
//                             (NUMBER is what screencapture -l takes)
//   tree PID [TITLE]          every accessibility element of the windows
//                             whose title contains TITLE (all without it, or
//                             when none does)
//   choose PID LABEL ITEM...  in the control named LABEL (a menu button or
//                             a row of segments), the first ITEM it has
//   press PID LABEL           the button named LABEL
//   answer PID TEXT BUTTON    when a window of the program has TEXT in its
//                             title or in a line of its text, the button
//                             named BUTTON in that window; exits 3 when no
//                             window has
//   focus PID LABEL           puts the keys in the text box named LABEL and
//                             selects its text
//   value PID LABEL           the value of the element named LABEL
//   type PID TEXT             TEXT as key presses to the program
//   key PID NAME [MODIFIERS]  one key: return, escape, tab, space, delete or
//                             a letter; MODIFIERS as "cmd,shift"
//   path PID PATH             in an open file dialog: Go to Folder
//                             (Command-Shift-G), PATH typed, Return twice
//   resize PID TITLE W H      gives the window whose title contains TITLE
//                             that size, in points
//   sound                     the Mac's default sound output and input, one
//                             a line: ROLE<TAB>DEVICE<TAB>RATE<TAB>NAME<TAB>RATES
//                             (the sample rate it is at, and those it has)
//   sound-rate DEVICE RATE    sets that device's sample rate, as Audio MIDI
//                             Setup does
// The key commands bring the program to the front first and post real key
// events, which reach whichever window has the keys, as typing does. So
// each key is pressed only while the program is the one in front: when
// another is (someone clicked elsewhere, or a dialog of another program or
// of the system came up), no key is pressed and the command exits 4.
// Reading and working another program needs the Accessibility permission,
// window names and pictures the Screen Recording permission.
// Exits 0 when the command did its work, 1 when it could not (the reason on
// standard error), 2 for a wrong command line, 3 when answer found no
// window with its text, 4 when a key was not pressed because another
// program was in front.

import AppKit
import ApplicationServices
import CoreAudio
import Foundation

func fail(_ message: String, code: Int32 = 1) -> Never {
    FileHandle.standardError.write(Data(("window_tool: " + message + "\n").utf8))
    exit(code)
}

func attribute(_ element: AXUIElement, _ name: String) -> AnyObject? {
    var value: AnyObject?
    return AXUIElementCopyAttributeValue(element, name as CFString, &value) == .success ? value : nil
}

// An attribute as text: a string, a number or a truth value; empty otherwise.
func word(_ element: AXUIElement, _ name: String) -> String {
    guard let value = attribute(element, name) else { return "" }
    if let text = value as? String { return text }
    if let number = value as? NSNumber { return number.stringValue }
    return ""
}

func kids(_ element: AXUIElement) -> [AXUIElement] {
    (attribute(element, kAXChildrenAttribute) as? [AXUIElement]) ?? []
}

// In screen points from the main screen's top left, as the system gives it.
func frame(_ element: AXUIElement) -> CGRect {
    var position = CGPoint.zero
    var extent = CGSize.zero
    if let value = attribute(element, kAXPositionAttribute) {
        AXValueGetValue(value as! AXValue, .cgPoint, &position)
    }
    if let value = attribute(element, kAXSizeAttribute) {
        AXValueGetValue(value as! AXValue, .cgSize, &extent)
    }
    return CGRect(origin: position, size: extent)
}

func application(_ pid: pid_t) -> AXUIElement {
    guard AXIsProcessTrusted() else {
        fail(
            "the program this runs under has no Accessibility permission: allow it in System Settings > "
                + "Privacy & Security > Accessibility, then run this again")
    }
    let app = AXUIElementCreateApplication(pid)
    AXUIElementSetMessagingTimeout(app, 5)
    return app
}

func windows(_ pid: pid_t) -> [AXUIElement] {
    (attribute(application(pid), kAXWindowsAttribute) as? [AXUIElement]) ?? []
}

// Every element under `roots`, parents before children, with its depth.
func walk(_ roots: [AXUIElement], depth limit: Int = 60, count: Int = 20000) -> [(AXUIElement, Int)] {
    var found: [(AXUIElement, Int)] = []
    var stack: [(AXUIElement, Int)] = roots.reversed().map { ($0, 0) }
    while let next = stack.popLast(), found.count < count {
        found.append(next)
        let (element, depth) = next
        if depth < limit { stack += kids(element).reversed().map { ($0, depth + 1) } }
    }
    return found
}

func named(_ element: AXUIElement, _ wanted: String) -> Bool {
    word(element, kAXDescriptionAttribute) == wanted || word(element, kAXTitleAttribute) == wanted
}

// The element named `wanted` in the program's windows, a control before a
// line of text with the same words, waiting up to `seconds` for it. The
// windows with Convolver in their title are searched first, since a host's
// own windows can hold the same words.
func find(_ pid: pid_t, _ wanted: String, within seconds: Double = 5) -> AXUIElement {
    let end = Date().addingTimeInterval(seconds)
    repeat {
        let all = windows(pid)
        let own = all.filter { word($0, kAXTitleAttribute).contains("Convolver") }
        let rest = all.filter { !word($0, kAXTitleAttribute).contains("Convolver") }
        for group in [own, rest] {
            let matches = walk(group).map { $0.0 }.filter { named($0, wanted) }
            if let control = matches.first(where: { word($0, kAXRoleAttribute) != "AXStaticText" }) ?? matches.first {
                return control
            }
        }
        usleep(200_000)
    } while Date() < end
    fail("no element named \"\(wanted)\" in the windows of process \(pid)")
}

func describe(_ element: AXUIElement) -> String {
    var parts = [word(element, kAXRoleAttribute)]
    let subrole = word(element, kAXSubroleAttribute)
    if !subrole.isEmpty { parts[0] += "/" + subrole }
    for (label, name) in [
        ("title", kAXTitleAttribute), ("desc", kAXDescriptionAttribute), ("value", kAXValueAttribute),
        ("id", kAXIdentifierAttribute), ("help", kAXHelpAttribute),
    ] {
        var text = word(element, name)
        if text.isEmpty { continue }
        if text.count > 300 { text = String(text.prefix(300)) + "…" }
        text = text.replacingOccurrences(of: "\n", with: "\\n").replacingOccurrences(of: "\t", with: " ")
        parts.append("\(label)=\"\(text)\"")
    }
    let box = frame(element)
    parts.append(String(format: "at %.0f,%.0f,%.0f,%.0f", box.minX, box.minY, box.width, box.height))
    if word(element, kAXFocusedAttribute) == "1" { parts.append("focused") }
    if word(element, kAXEnabledAttribute) == "0" { parts.append("disabled") }
    if word(element, kAXSelectedAttribute) == "1" { parts.append("selected") }
    return parts.joined(separator: " ")
}

// The process that owns the frontmost ordinary window on screen.
func frontWindowOwner() -> pid_t? {
    let options: CGWindowListOption = [.optionOnScreenOnly, .excludeDesktopElements]
    guard let list = CGWindowListCopyWindowInfo(options, kCGNullWindowID) as? [[String: Any]] else { return nil }
    for window in list where (window[kCGWindowLayer as String] as? NSNumber)?.intValue == 0 {
        return (window[kCGWindowOwnerPID as String] as? NSNumber)?.int32Value
    }
    return nil
}

// Whether `process` shows a window of its own on screen, at any level.
func showsWindow(_ process: pid_t) -> Bool {
    guard let list = CGWindowListCopyWindowInfo([.optionOnScreenOnly], kCGNullWindowID) as? [[String: Any]] else {
        return true
    }
    return list.contains { ($0[kCGWindowOwnerPID as String] as? NSNumber)?.int32Value == process }
}

// The system's helpers that draw part of a program's window from a process
// of their own, by the start of their identifier or name: its open and save
// dialogs, and an Audio Unit's view hosted out of process. The window is
// the program's; the keys can be the helper's.
let windowHelpers = ["com.apple.appkit.xpc.openAndSavePanelService", "com.apple.audio.", "AUHostingService"]

// A window of another program above the ordinary ones, which could hold
// the keys while the system names no process with them: a floating panel,
// a request of the system's, a launcher. The Dock, the menu bar and what
// sits in it (levels 20 to 25), the system's own drawing, the helpers above
// and small things do not count.
func windowAbove(_ pid: pid_t) -> String? {
    guard let list = CGWindowListCopyWindowInfo([.optionOnScreenOnly], kCGNullWindowID) as? [[String: Any]] else {
        return "the windows on screen could not be listed"
    }
    for window in list {
        let owner = (window[kCGWindowOwnerPID as String] as? NSNumber)?.int32Value ?? 0
        let level = (window[kCGWindowLayer as String] as? NSNumber)?.intValue ?? 0
        let bounds = (window[kCGWindowBounds as String] as? [String: Any]) ?? [:]
        let width = (bounds["Width"] as? NSNumber)?.intValue ?? 0
        let height = (bounds["Height"] as? NSNumber)?.intValue ?? 0
        let name = (window[kCGWindowOwnerName as String] as? String) ?? "process \(owner)"
        let furniture = level <= 0 || (level >= 20 && level <= 25) || name == "Window Server"
        if owner == pid || furniture || width < 100 || height < 50 { continue }
        let identifier = NSRunningApplication(processIdentifier: owner)?.bundleIdentifier ?? ""
        if windowHelpers.contains(where: { identifier.hasPrefix($0) || name.hasPrefix($0) }) { continue }
        return "a window of \(name) is above the ordinary ones (level \(level), \(width) by \(height))"
    }
    return nil
}

// Whether `pid` is the program in front, and how that was told. The
// system says which process has the keys. When that is `pid`, it is. When
// it is another program, or a helper that shows a window of its own (a
// password or permission request, a launcher), it is not. Only when the
// system names no process, one of windowHelpers, or a helper with no window
// of its own does the owner of the frontmost ordinary window decide; and
// when the system names no process at all, no other program may have a
// window above the ordinary ones either.
func inFront(_ pid: pid_t) -> (Bool, String) {
    var focused: pid_t = 0
    var keys = "the system names no process with the keys"
    if let app = attribute(AXUIElementCreateSystemWide(), kAXFocusedApplicationAttribute),
        AXUIElementGetPid(app as! AXUIElement, &focused) == .success
    {
        if focused == pid { return (true, "it has the keys") }
        let other = NSRunningApplication(processIdentifier: focused)
        let name = other?.localizedName ?? "process \(focused)"
        let identifier = other?.bundleIdentifier ?? "no identifier"
        if other?.activationPolicy == .regular { return (false, "\(name) has the keys") }
        let known = windowHelpers.contains { identifier.hasPrefix($0) || name.hasPrefix($0) }
        if !known && showsWindow(focused) {
            return (false, "\(name) (\(identifier)) has the keys and shows a window of its own")
        }
        keys = "the keys are with its helper \(name) (\(identifier))"
    }
    guard let owner = frontWindowOwner() else { return (false, "no window is in front; \(keys)") }
    if owner == pid && focused == 0, let above = windowAbove(pid) { return (false, "\(above); \(keys)") }
    if owner == pid { return (true, "its window is in front; \(keys)") }
    let name = NSRunningApplication(processIdentifier: owner)?.localizedName ?? "process \(owner)"
    return (false, "a window of \(name) is in front; \(keys)")
}

// Checked before each key: `pid` must be the program in front.
func requireFront(_ pid: pid_t) {
    let (yes, how) = inFront(pid)
    if !yes { fail("process \(pid) is not in front (\(how)): no key was pressed", code: 4) }
}

func front(_ pid: pid_t) {
    let app = application(pid)
    _ = AXUIElementSetAttributeValue(app, kAXFrontmostAttribute as CFString, kCFBooleanTrue)
    NSRunningApplication(processIdentifier: pid)?.activate(options: [])
    let end = Date().addingTimeInterval(3)
    usleep(300_000)
    while !inFront(pid).0 && Date() < end { usleep(100_000) }
    requireFront(pid)
    print("in front: \(inFront(pid).1)")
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

// Key codes of the keys as an ANSI keyboard has them; the characters this
// types sit at the same places on a British one.
let keyCodes: [Character: CGKeyCode] = [
    "a": 0, "s": 1, "d": 2, "f": 3, "h": 4, "g": 5, "z": 6, "x": 7, "c": 8, "v": 9, "b": 11, "q": 12,
    "w": 13, "e": 14, "r": 15, "y": 16, "t": 17, "1": 18, "2": 19, "3": 20, "4": 21, "6": 22, "5": 23,
    "=": 24, "9": 25, "7": 26, "-": 27, "8": 28, "0": 29, "]": 30, "o": 31, "u": 32, "[": 33, "i": 34,
    "p": 35, "l": 37, "j": 38, "'": 39, "k": 40, ";": 41, ",": 43, "/": 44, "n": 45, "m": 46, ".": 47,
    " ": 49,
]
let shifted: [Character: Character] = ["_": "-", "+": "="]
let namedKeys: [String: CGKeyCode] = ["return": 36, "tab": 48, "space": 49, "delete": 51, "escape": 53]

// One key down and up, as the keyboard sends it, once `pid` is seen to be
// the program in front. `text` replaces the characters the key would give
// (for one no key code above gives).
func post(_ pid: pid_t, _ code: CGKeyCode, flags: CGEventFlags = [], text: String? = nil) {
    requireFront(pid)
    let source = CGEventSource(stateID: .hidSystemState)
    for down in [true, false] {
        guard let event = CGEvent(keyboardEventSource: source, virtualKey: code, keyDown: down) else {
            fail("macOS made no key event (the Accessibility permission allows them)")
        }
        event.flags = flags
        if let text = text {
            let units = Array(text.utf16)
            event.keyboardSetUnicodeString(stringLength: units.count, unicodeString: units)
        }
        event.post(tap: .cghidEventTap)
        usleep(25_000)
    }
}

func typeText(_ pid: pid_t, _ text: String) {
    for character in text {
        let lower = character.lowercased().first ?? character
        if let code = keyCodes[character] {
            post(pid, code)
        } else if character.isUppercase, let code = keyCodes[lower] {
            post(pid, code, flags: .maskShift)
        } else if let plain = shifted[character], let code = keyCodes[plain] {
            post(pid, code, flags: .maskShift)
        } else {
            post(pid, 0, text: String(character))
        }
    }
}

func modifiers(_ names: String) -> CGEventFlags {
    var flags: CGEventFlags = []
    for name in names.split(separator: ",") {
        switch name {
        case "cmd": flags.insert(.maskCommand)
        case "shift": flags.insert(.maskShift)
        case "option": flags.insert(.maskAlternate)
        case "control": flags.insert(.maskControl)
        default: fail("no modifier named \(name): cmd, shift, option or control", code: 2)
        }
    }
    return flags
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
    let ask = arguments.count > 1 && arguments[1] == "ask"
    var screen = CGPreflightScreenCaptureAccess()
    var accessibility = AXIsProcessTrusted()
    if ask {
        if !screen { screen = CGRequestScreenCaptureAccess() }
        if !accessibility {
            let prompt = [kAXTrustedCheckOptionPrompt.takeUnretainedValue() as String: true] as CFDictionary
            accessibility = AXIsProcessTrustedWithOptions(prompt)
        }
    }
    print("screen=\(screen ? "yes" : "no") accessibility=\(accessibility ? "yes" : "no")")
    exit(screen && accessibility ? 0 : 1)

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

case "tree":
    let all = windows(process())
    let wanted = arguments.count > 2 ? arguments[2] : ""
    let chosen = all.filter { wanted.isEmpty || word($0, kAXTitleAttribute).contains(wanted) }
    if chosen.isEmpty { print("(no window's title contains \"\(wanted)\": all \(all.count) follow)") }
    for (element, depth) in walk(chosen.isEmpty ? all : chosen) {
        print(String(repeating: "  ", count: depth) + describe(element))
    }

case "choose":
    let pid = process()
    let label = argument(2, "the control's name")
    let items = Array(arguments.dropFirst(3))
    guard !items.isEmpty else { fail("choose needs an item's name", code: 2) }
    let control = find(pid, label)
    let role = word(control, kAXRoleAttribute)
    if role == "AXPopUpButton" || role == "AXMenuButton" {
        // The press can wait for the menu to close; the menu is open by then.
        AXUIElementSetMessagingTimeout(control, 1.5)
        let opened = AXUIElementPerformAction(control, kAXPressAction as CFString)
        print("opened \"\(label)\" (\(role)): \(opened.rawValue)")
    }
    func item() -> AXUIElement? {
        for wanted in items {
            for (element, depth) in walk([control], depth: 8) where depth > 0 {
                if named(element, wanted) || word(element, kAXValueAttribute) == wanted { return element }
            }
        }
        return nil
    }
    let end = Date().addingTimeInterval(4)
    var sought = item()
    while sought == nil && Date() < end {
        usleep(200_000)
        sought = item()
    }
    guard let found = sought else {
        let has = walk([control], depth: 8).dropFirst().map { describe($0.0) }.joined(separator: "\n  ")
        // Escape closes the menu, which only a host that is in front still shows.
        if (role == "AXPopUpButton" || role == "AXMenuButton") && inFront(pid).0 { post(pid, 53) }
        fail("\"\(label)\" (\(role)) has none of \(items); it has:\n  \(has)")
    }
    AXUIElementSetMessagingTimeout(found, 3)
    let result = AXUIElementPerformAction(found, kAXPressAction as CFString)
    print("chose \(describe(found)): \(result.rawValue)")
    // A menu item that opens a dialog answers late (-25204, cannot complete).
    exit(result == .success || result == .cannotComplete ? 0 : 1)

case "press":
    let control = find(process(), argument(2, "the button's name"))
    AXUIElementSetMessagingTimeout(control, 3)
    let result = AXUIElementPerformAction(control, kAXPressAction as CFString)
    print("pressed \(describe(control)): \(result.rawValue)")
    exit(result == .success || result == .cannotComplete ? 0 : 1)

case "answer":
    // A question the program asks in a window of its own (a first start's,
    // say): looked for once, and answered only in the window that asks it.
    let (text, button) = (argument(2, "the question's words"), argument(3, "the button's name"))
    for window in windows(process()) {
        let all = walk([window]).map { $0.0 }
        let asks = word(window, kAXTitleAttribute).contains(text) || all.contains {
            word($0, kAXRoleAttribute) == "AXStaticText" && word($0, kAXValueAttribute).contains(text)
        }
        if !asks { continue }
        guard let control = all.first(where: { word($0, kAXRoleAttribute) == "AXButton" && named($0, button) }) else {
            fail("the window with \"\(text)\" has no button named \"\(button)\"")
        }
        let shown = describe(control)
        AXUIElementSetMessagingTimeout(control, 3)
        let result = AXUIElementPerformAction(control, kAXPressAction as CFString)
        print("answered \"\(text)\" with \(shown): \(result.rawValue)")
        exit(result == .success || result == .cannotComplete ? 0 : 1)
    }
    exit(3)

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

case "focus":
    let pid = process()
    front(pid)
    let field = find(pid, argument(2, "the text box's name"))
    if let window = attribute(field, kAXWindowAttribute) {
        _ = AXUIElementPerformAction(window as! AXUIElement, kAXRaiseAction as CFString)
    }
    let result = AXUIElementSetAttributeValue(field, kAXFocusedAttribute as CFString, kCFBooleanTrue)
    usleep(300_000)
    var range = CFRange(location: 0, length: (word(field, kAXValueAttribute) as NSString).length)
    var selected = AXError.failure
    if let value = AXValueCreate(.cfRange, &range) {
        selected = AXUIElementSetAttributeValue(field, kAXSelectedTextRangeAttribute as CFString, value)
    }
    print("focus \(result.rawValue), select \(selected.rawValue): \(describe(field))")
    exit(result == .success ? 0 : 1)

case "value":
    print(word(find(process(), argument(2, "the element's name")), kAXValueAttribute))

case "type":
    let pid = process()
    front(pid)
    typeText(pid, argument(2, "the text"))

case "key":
    let pid = process()
    front(pid)
    let name = argument(2, "the key's name")
    guard let code = namedKeys[name] ?? (name.count == 1 ? keyCodes[Character(name)] : nil) else {
        fail("no key named \(name): return, escape, tab, space, delete or a letter", code: 2)
    }
    post(pid, code, flags: arguments.count > 3 ? modifiers(arguments[3]) : [])

case "path":
    let pid = process()
    front(pid)
    post(pid, 5, flags: [.maskCommand, .maskShift])  // Go to Folder
    usleep(1_200_000)
    typeText(pid, argument(2, "the file's path"))
    usleep(800_000)
    post(pid, 36)  // Return: go to it
    usleep(1_800_000)
    post(pid, 36)  // Return: open it

case "resize":
    let pid = process()
    let wanted = argument(2, "part of the window's title")
    guard let width = Double(argument(3, "a width")), let height = Double(argument(4, "a height")) else {
        fail("the width and height are numbers of points", code: 2)
    }
    guard let window = windows(pid).first(where: { word($0, kAXTitleAttribute).contains(wanted) }) else {
        fail("no window of process \(pid) has \"\(wanted)\" in its title")
    }
    var size = CGSize(width: width, height: height)
    guard let value = AXValueCreate(.cgSize, &size) else { fail("macOS made no size value") }
    let result = AXUIElementSetAttributeValue(window, kAXSizeAttribute as CFString, value)
    usleep(500_000)
    let now = frame(window)
    print(String(format: "resize %d: now %.0f by %.0f", result.rawValue, now.width, now.height))
    exit(result == .success ? 0 : 1)

default:
    fail("no command named \(command) (the commands are at the top of window_tool.swift)", code: 2)
}
