// SPDX-License-Identifier: GPL-2.0-or-later
// HOST-31: keeps the installed Convolver Audio Unit's window open as
// GarageBand hosts it, for a script to work (window_tool.swift): the unit
// made through Apple's own hosting stack in another process (AUAudioUnit
// with loadOutOfProcess, so its code and its window's run in
// AUHostingService) and its window asked for with requestViewController,
// as tests/au/remote_view.swift does for its size checks. The unit is
// started as a host starts one before playing (allocateRenderResources).
//
// Usage: au_host CODES [--in-process] [--seconds N]
//   CODES       the unit's type, subtype and manufacturer, as "aufx,Conv,CONV"
//   --seconds   how long the window stays (default 600); SIGTERM ends it sooner
// Prints "READY pid=N" once the window is up, with the window's title
// "Convolver trial host". Exits 0 when its time is up, 2 when the unit or
// its window cannot be made.

import AppKit
import AudioToolbox
import CoreAudioKit
import Darwin
import Foundation

func fail(_ message: String) -> Never {
    FileHandle.standardError.write(Data(("au_host: " + message + "\n").utf8))
    exit(2)
}

func fourCharacterCode(_ text: String) -> OSType {
    text.utf8.reduce(0) { ($0 << 8) | OSType($1) }
}

let arguments = CommandLine.arguments
guard arguments.count >= 2 else {
    fail("usage: au_host CODES [--in-process] [--seconds N]")
}
let codes = arguments[1].split(separator: ",").map(String.init)
guard codes.count == 3 else {
    fail("CODES is type,subtype,manufacturer")
}
let inProcess = arguments.dropFirst(2).contains("--in-process")
let seconds: Double = {
    guard let index = arguments.firstIndex(of: "--seconds") else { return 600 }
    guard arguments.count > index + 1, let given = Double(arguments[index + 1]), given > 0 else {
        fail("--seconds takes a number of seconds")
    }
    return given
}()
let description = AudioComponentDescription(
    componentType: fourCharacterCode(codes[0]), componentSubType: fourCharacterCode(codes[1]),
    componentManufacturer: fourCharacterCode(codes[2]), componentFlags: 0, componentFlagsMask: 0)

// The unit and its window, kept for the program's life, on the main thread.
@MainActor
final class Host {
    var unit: AUAudioUnit?
    var window: NSWindow?

    func show(_ made: AUAudioUnit, _ controller: NSViewController) {
        unit = made
        let shown = NSWindow(contentViewController: controller)
        shown.styleMask.insert(.resizable)
        shown.title = "Convolver trial host"
        shown.makeKeyAndOrderFront(nil)
        NSApplication.shared.activate(ignoringOtherApps: true)
        window = shown
        do {
            try made.allocateRenderResources()
            let format = made.outputBusses[0].format
            print("started: \(Int(format.sampleRate)) Hz, \(format.channelCount) output channels")
        } catch {
            print("not started: allocateRenderResources failed: \(error)")
        }
        // The remote view sizes itself after the window shows.
        after(1.5) {
            let content = shown.contentLayoutRect.size
            print(String(format: "window: content %.0f x %.0f", content.width, content.height))
            print("READY pid=\(getpid())")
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
    setvbuf(stdout, nil, _IOLBF, 0)
    let host = Host()
    NSApplication.shared.setActivationPolicy(.regular)
    let options: AudioComponentInstantiationOptions = inProcess ? [] : [.loadOutOfProcess]
    print("making the unit \(arguments[1]) " + (inProcess ? "in process" : "out of process"))
    AUAudioUnit.instantiate(with: description, options: options) { made, error in
        guard let made = made else {
            fail("cannot instantiate the unit: \(String(describing: error))")
        }
        made.requestViewController { controller in
            DispatchQueue.main.async {
                MainActor.assumeIsolated {
                    guard let controller = controller else {
                        fail("the unit gave no view controller")
                    }
                    host.show(made, controller)
                }
            }
        }
    }
    after(seconds) {
        print("au_host: its \(Int(seconds)) seconds are up")
        exit(0)
    }
    NSApplication.shared.run()
}
