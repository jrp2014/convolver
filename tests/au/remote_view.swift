// SPDX-License-Identifier: GPL-2.0-or-later
// AU-26: opens the installed Convolver Audio Unit's window as GarageBand
// does, through Apple's own hosting stack: the unit instantiated with
// AUAudioUnit (out of process unless --in-process) and its window asked for
// with requestViewController, which hosts a version 2 unit's Cocoa view in
// a view controller (for an out-of-process unit, a remote one whose view
// runs in AUHostingService). The controller's view goes into a window of its
// own (NSWindow(contentViewController:)), which takes its size from the
// controller as a host's plug-in window does.
//
// Usage: remote_view CODES [--in-process]
//   CODES  the unit's type, subtype and manufacturer, as "aufx,Conv,CONV"
// Before opening the window it remembers a size of 1200 by 900 in
// Convolver's Response preferences, as a user who made the window large
// in another host (AU-28), and puts back what was there when it ends.
// Prints the sizes it sees, in points, then checks them:
//   opened   the window's content once it has settled: out of process
//            (where the window keeps its size, AU-28) 560 by 640, never the
//            remembered size, which ran off a laptop's screen in 1.4.71's
//            GarageBand; in process the remembered size, within the
//            screen. Never less than 560 by 400 (the 1.4.68 candidate's
//            view showed only its top line in GarageBand).
//   content  AU-27: Choose Filter, the workspace bar (Show) and playback
//            (Gain and Latency) in the window, found through accessibility
//            (the view's own, or the system's), else read from a capture
//            of the window (Vision's text recognition): each word must be
//            found, however it is found
//   resized  the content after the window is given 700 by 600, as a user
//            drags its edge: in process, the window and the view take that
//            size; out of process, Apple's remote view keeps the size the
//            view opened at (macOS 26 on CI, 23 December 2026), and must
//            neither collapse nor chase another size
// Each waits for the window to settle by polling, up to a time limit, and
// the resized size must then hold for 2 seconds.
// Prints each stage as it begins, with the seconds since the start, and names
// the one it was waiting in when nothing comes of it within 90 seconds
// (TEST-33), so that a log tells macOS not making the unit from macOS not
// giving its view.
// Exits 0 when they hold, 1 when one does not, 2 when the window cannot be
// opened at all.

import AppKit
import ApplicationServices
import AudioToolbox
import CoreAudioKit
import Darwin
import Foundation
import ScreenCaptureKit
import Vision

func fail(_ message: String, code: Int32 = 2) -> Never {
    FileHandle.standardError.write(Data(("remote_view: " + message + "\n").utf8))
    Preferences.restore()
    exit(code)
}

// TEST-33: what the probe is waiting for. Written on the main thread and on
// the one Audio Toolbox answers on, read by the time limits.
enum Stage {
    static let lock = NSLock()
    static let start = Date()
    nonisolated(unsafe) static var name = "starting"
    nonisolated(unsafe) static var since = Date()

    static func begin(_ next: String) {
        lock.lock()
        name = next
        since = Date()
        lock.unlock()
        print(String(format: "[%.1f s] ", Date().timeIntervalSince(start)) + next)
    }

    static func waiting() -> String {
        lock.lock()
        defer { lock.unlock() }
        return String(format: "waiting %.1f s at: ", Date().timeIntervalSince(since)) + name
    }
}

func fourCharacterCode(_ text: String) -> OSType {
    text.utf8.reduce(0) { ($0 << 8) | OSType($1) }
}

// AU-28: Convolver's Response preferences, where the window's last size is
// remembered (portable/response_view.cpp, beside the Recent Filters list).
enum Preferences {
    static let file = FileManager.default.homeDirectoryForCurrentUser
        .appendingPathComponent("Library/Application Support/Convolver/response-view.txt")
    static let backup = file.appendingPathExtension("remote-view-" + UUID().uuidString)
    nonisolated(unsafe) static var saved = false
    nonisolated(unsafe) static var changed = false

    // Keep the original file beside the probe's copy so that even a failed
    // restore leaves it recoverable. Never interpret a failed read as empty.
    static func remember(width: Int, height: Int) {
        let before: Data?
        do {
            before = try Data(contentsOf: file)
        } catch let error as CocoaError where error.code == .fileReadNoSuchFile {
            before = nil
        } catch {
            fail("cannot read \(file.path): \(error)")
        }
        guard let original = String(data: before ?? Data(), encoding: .utf8) else {
            fail("invalid UTF-8 in \(file.path)")
        }
        let kept = original.split(separator: "\n")
            .filter { !$0.hasPrefix("width=") && !$0.hasPrefix("height=") }
        let text = (kept + ["width=\(width)", "height=\(height)"]).joined(separator: "\n") + "\n"
        do {
            try FileManager.default.createDirectory(
                at: file.deletingLastPathComponent(), withIntermediateDirectories: true)
            if before != nil {
                try FileManager.default.moveItem(at: file, to: backup)
                saved = true
            }
            try Data(text.utf8).write(to: file, options: .withoutOverwriting)
            changed = true
        } catch {
            fail("cannot prepare \(file.path): \(error)")
        }
    }

    static func restore() {
        if saved {
            saved = false
            changed = false
            if rename(backup.path, file.path) != 0 {
                fail("cannot restore \(file.path) from \(backup.path): \(String(cString: strerror(errno)))")
            }
        } else if changed {
            changed = false
            do {
                try FileManager.default.removeItem(at: file)
            } catch {
                fail("cannot remove \(file.path): \(error)")
            }
        }
    }
}

let arguments = CommandLine.arguments
guard arguments.count >= 2 else {
    fail("usage: remote_view CODES [--in-process]")
}
let inProcess = arguments.dropFirst(2).contains("--in-process")
let codes = arguments[1].split(separator: ",").map(String.init)
guard codes.count == 3 else {
    fail("CODES is type,subtype,manufacturer")
}
let description = AudioComponentDescription(
    componentType: fourCharacterCode(codes[0]), componentSubType: fourCharacterCode(codes[1]),
    componentManufacturer: fourCharacterCode(codes[2]), componentFlags: 0, componentFlagsMask: 0)
let remembered = NSSize(width: 1200, height: 900)

// AU-27: a word an accessibility element carries, and the element's frame
// in screen points (AppKit's: origin at the bottom left of the main screen).
struct Seen {
    let word: String
    let frame: NSRect
}

// Whether `text` is the label `wanted`, alone or with punctuation or a value
// after it ("Show:", "Choose Filter…", "Gain -3.0 dB"), never prose that
// only contains it ("Show Log in Finder", "the current Gain and Mix").
func names(_ text: String, _ wanted: String) -> Bool {
    guard text.hasPrefix(wanted) else { return false }
    let rest = text.dropFirst(wanted.count)
    guard let first = rest.first else { return true }
    if first.isLetter { return false }
    if first == " ", let second = rest.dropFirst().first, second.isLetter { return false }
    return true
}

func children(_ element: Any) -> [Any] {
    (element as? NSAccessibilityProtocol)?.accessibilityChildren() ?? []
}

// Every word in the tree under `root`, through the view's own accessibility.
func ownWords(_ root: Any) -> [Seen] {
    var found: [Seen] = []
    var stack: [(Any, Int)] = [(root, 0)]
    while let next = stack.popLast() {
        let (element, depth) = next
        if let e = element as? NSAccessibilityProtocol {
            let frame = e.accessibilityFrame()
            for word in [e.accessibilityLabel(), e.accessibilityTitle(), e.accessibilityValue() as? String] {
                if let word = word, !word.isEmpty { found.append(Seen(word: word, frame: frame)) }
            }
        }
        if depth < 40 { stack += children(element).map { ($0, depth + 1) } }
    }
    return found
}

// The same through the system's accessibility, which reaches a remote
// view's process; it needs the Accessibility permission.
func systemWords() -> [Seen] {
    guard AXIsProcessTrusted() else { return [] }
    var found: [Seen] = []
    var stack: [(AXUIElement, Int)] = [(AXUIElementCreateApplication(getpid()), 0)]
    func attribute(_ e: AXUIElement, _ name: String) -> AnyObject? {
        var value: AnyObject?
        return AXUIElementCopyAttributeValue(e, name as CFString, &value) == .success ? value : nil
    }
    // The system's frames have their origin at the main screen's top left.
    let top = NSScreen.screens.first?.frame.height ?? 0
    while let next = stack.popLast() {
        let (element, depth) = next
        var position = CGPoint.zero, extent = CGSize.zero
        if let value = attribute(element, kAXPositionAttribute) {
            AXValueGetValue(value as! AXValue, .cgPoint, &position)
        }
        if let value = attribute(element, kAXSizeAttribute) {
            AXValueGetValue(value as! AXValue, .cgSize, &extent)
        }
        let frame = NSRect(x: position.x, y: top - position.y - extent.height, width: extent.width,
                           height: extent.height)
        for name in [kAXTitleAttribute, kAXDescriptionAttribute, kAXValueAttribute] {
            if let word = attribute(element, name) as? String, !word.isEmpty {
                found.append(Seen(word: word, frame: frame))
            }
        }
        if depth < 40, let kids = attribute(element, kAXChildrenAttribute) as? [AXUIElement] {
            stack += kids.map { ($0, depth + 1) }
        }
    }
    return found
}

// The window and its checks, on the main thread, where AppKit runs.
@MainActor
final class Probe {
    var unit: AUAudioUnit?  // Kept for the window's life.
    var window: NSWindow?
    var failures = 0

    func size(_ s: NSSize) -> String {
        String(format: "%.0f x %.0f", s.width, s.height)
    }

    // What the host sees of the controller and its view, for the log.
    func describe(_ label: String, _ controller: NSViewController) {
        let content = window?.contentLayoutRect.size ?? .zero
        print(
            "\(label): content \(size(content)), preferred \(size(controller.preferredContentSize)), "
                + "fitting \(size(controller.view.fittingSize)), view \(size(controller.view.frame.size)) "
                + "(\(type(of: controller)), \(type(of: controller.view)))")
        for sub in controller.view.subviews {
            print(
                "  subview \(type(of: sub)) \(size(sub.frame.size)) mask \(sub.autoresizingMask.rawValue) "
                    + "constraints-from-mask \(sub.translatesAutoresizingMaskIntoConstraints)")
        }
    }

    func check(_ holds: Bool, _ message: String) {
        if !holds {
            failures += 1
            print("FAIL: " + message)
        }
    }

    func finish() -> Never {
        Preferences.restore()
        print(failures == 0 ? "PASS" : "\(failures) failed")
        exit(failures == 0 ? 0 : 1)
    }

    // Waits until the window's content has kept one size, not zero, for half
    // a second (the remote view sizes itself asynchronously), at most
    // `limit` seconds, then calls `then` with it.
    func settled(limit: Double, _ then: @escaping @MainActor (NSSize) -> Void) {
        let start = Date()
        var last = NSSize.zero
        var since = Date()
        func poll() {
            let now = window?.contentLayoutRect.size ?? .zero
            if now != last {
                last = now
                since = Date()
            }
            let waited = Date().timeIntervalSince(start)
            if (now.width > 0 && Date().timeIntervalSince(since) >= 0.5) || waited >= limit {
                then(now)
            } else {
                after(0.1, poll)
            }
        }
        poll()
    }

    // Watches the window's content for `seconds` after it settled at `size`
    // and calls `then` with the first other size it takes, if any: a remote
    // view that snaps back late must not pass.
    func held(_ size: NSSize, for seconds: Double, _ then: @escaping @MainActor (NSSize?) -> Void) {
        let start = Date()
        func poll() {
            let now = window?.contentLayoutRect.size ?? .zero
            if now != size { return then(now) }
            if Date().timeIntervalSince(start) >= seconds { return then(nil) }
            after(0.1, poll)
        }
        poll()
    }

    // AU-27: Choose Filter, the workspace bar and playback, found in the
    // window, polling until they are or `limit` seconds pass.
    func content(limit: Double, _ then: @escaping @MainActor () -> Void) {
        let wanted = ["Choose Filter", "Show", "Gain", "Latency"]
        let start = Date()
        func poll() {
            guard let window = window else { return then() }
            let own = ownWords(window)
            let system = systemWords()
            // Each label on an element wholly inside the window's content,
            // so that one clipped or scrolled out of it does not count.
            let content = window.convertToScreen(window.contentLayoutRect).insetBy(dx: -1, dy: -1)
            let missing = wanted.filter { word in
                !(own + system).contains {
                    names($0.word, word) && !$0.frame.isEmpty && content.contains($0.frame)
                }
            }
            if missing.isEmpty {
                print("content: found \(wanted) (\(own.count) words through the view, "
                    + "\(system.count) through the system)")
                return then()
            }
            if Date().timeIntervalSince(start) < limit {
                return after(0.2, poll)
            }
            print("content: \(own.count) words through the view, \(system.count) through the "
                + "system (Accessibility permission: \(AXIsProcessTrusted())); missing \(missing)")
            captured(window, wanted: wanted, then)
        }
        poll()
    }

    // The window captured at twice its size and each wanted word read from
    // it, so that a control missing from the window fails whatever else it
    // draws. Needs the Screen Recording permission.
    func captured(_ shown: NSWindow, wanted: [String], _ then: @escaping @MainActor () -> Void) {
        Stage.begin("capturing the window (ScreenCaptureKit)")
        let number = CGWindowID(shown.windowNumber)
        SCShareableContent.getExcludingDesktopWindows(false, onScreenWindowsOnly: true) { shareable, error in
            DispatchQueue.main.async {
                MainActor.assumeIsolated {
                    guard let window = shareable?.windows.first(where: { $0.windowID == number }) else {
                        self.check(false, "found not all of \(wanted) through accessibility, and "
                            + "cannot capture the window: \(String(describing: error))")
                        return then()
                    }
                    let configuration = SCStreamConfiguration()
                    configuration.width = Int(window.frame.width) * 2
                    configuration.height = Int(window.frame.height) * 2
                    SCScreenshotManager.captureImage(
                        contentFilter: SCContentFilter(desktopIndependentWindow: window),
                        configuration: configuration
                    ) { image, error in
                        DispatchQueue.main.async {
                            MainActor.assumeIsolated {
                                guard let image = image else {
                                    self.check(false, "cannot capture the window: \(String(describing: error))")
                                    return then()
                                }
                                let read = self.words(image)
                                let missing = wanted.filter { word in !read.contains { names($0, word) } }
                                print("content: the capture reads \(read)")
                                self.check(missing.isEmpty, "the window's capture does not show \(missing)")
                                then()
                            }
                        }
                    }
                }
            }
        }
    }

    // The lines of text Vision reads in `image`.
    func words(_ image: CGImage) -> [String] {
        let request = VNRecognizeTextRequest()
        request.recognitionLevel = .accurate
        request.usesLanguageCorrection = false
        do {
            try VNImageRequestHandler(cgImage: image, options: [:]).perform([request])
        } catch {
            print("content: text recognition failed: \(error)")
            return []
        }
        return (request.results ?? []).compactMap { $0.topCandidates(1).first?.string }
    }

    func show(_ controller: NSViewController) {
        let shown = NSWindow(contentViewController: controller)
        shown.styleMask.insert(.resizable)
        shown.title = "Convolver"
        shown.makeKeyAndOrderFront(nil)
        window = shown
        describe("shown", controller)
        Stage.begin("the window opens and keeps one size")
        settled(limit: 10) { opened in
            self.describe("opened", controller)
            self.check(
                opened.width >= 560 && opened.height >= 400,
                "the window opened at \(self.size(opened)), not the view's own size (560 by 640, or the user's)")
            let screen = NSScreen.main?.visibleFrame.size ?? remembered
            if inProcess {
                // view::host_frame (portable/window_model.hpp): room for the
                // host's frame on the screen (PLUG-120).
                let expected = NSSize(
                    width: max(560, min(remembered.width, screen.width - 16)),
                    height: min(remembered.height, screen.height - 96))
                self.check(
                    abs(opened.width - expected.width) <= 1 && abs(opened.height - expected.height) <= 1,
                    "the window opened at \(self.size(opened)), not the remembered \(self.size(expected))")
            } else {
                self.check(
                    abs(opened.width - 560) <= 1 && opened.height <= 640 + 1 && opened.height >= 400,
                    "out of process the window opened at \(self.size(opened)), not 560 by 640 (AU-28)")
            }
            Stage.begin("finding the controls in the window")
            self.content(limit: 10) {
                Stage.begin("the window resizes and keeps one size")
                let given = NSSize(width: 700, height: 600)
                shown.setContentSize(given)
                self.settled(limit: 10) { resized in
                    self.describe("resized", controller)
                    if inProcess {
                        self.check(
                            resized == given && controller.view.frame.size == given,
                            "given \(self.size(given)), the window became \(self.size(resized))")
                    } else {
                        self.check(
                            resized == given || resized == opened,
                            "given \(self.size(given)), the window became \(self.size(resized)), "
                                + "neither that nor its opening size")
                    }
                    Stage.begin("watching that size for 2 seconds")
                    self.held(resized, for: 2) { changed in
                        self.check(
                            changed == nil,
                            "the window settled at \(self.size(resized)), then became "
                                + "\(self.size(changed ?? .zero))")
                        self.finish()
                    }
                }
            }
        }
    }
}

// Runs `then` on the main thread once the run loop has turned for `seconds`.
func after(_ seconds: Double, _ then: @escaping @MainActor () -> Void) {
    DispatchQueue.main.asyncAfter(deadline: .now() + seconds) {
        MainActor.assumeIsolated(then)
    }
}

MainActor.assumeIsolated {
    setvbuf(stdout, nil, _IOLBF, 0)  // So that a killed run leaves its stages.
    let probe = Probe()
    NSApplication.shared.setActivationPolicy(.accessory)
    Preferences.remember(width: Int(remembered.width), height: Int(remembered.height))
    let options: AudioComponentInstantiationOptions = inProcess ? [] : [.loadOutOfProcess]
    Stage.begin("macOS makes the unit \(arguments[1]) "
        + (inProcess ? "in process" : "out of process") + " (AUAudioUnit.instantiate)")
    AUAudioUnit.instantiate(with: description, options: options) { made, error in
        guard let made = made else {
            fail("cannot instantiate the unit: \(String(describing: error))")
        }
        Stage.begin("macOS gives the unit's view (requestViewController)")
        made.requestViewController { controller in
            DispatchQueue.main.async {
                MainActor.assumeIsolated {
                    guard let controller = controller else {
                        fail("the unit gave no view controller")
                    }
                    probe.unit = made
                    probe.show(controller)
                }
            }
        }
    }
    // Nothing may wait for ever: a remote view that never arrives fails.
    after(90) {
        fail("no result within 90 seconds, " + Stage.waiting())
    }
    // The limit above needs the main thread, which a call that never returns
    // would hold.
    DispatchQueue.global().asyncAfter(deadline: .now() + 100) {
        fail("no result within 100 seconds and the main thread does not answer, " + Stage.waiting())
    }
    NSApplication.shared.run()
}
