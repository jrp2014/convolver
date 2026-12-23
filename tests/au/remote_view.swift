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
// Prints the sizes it sees, in points, then checks them:
//   opened   the window's content once it has settled: at least 560 wide
//            and 400 high (Convolver opens at the user's last size, else
//            560 by 640; the 1.4.68 candidate's view opened at its top
//            line's height in GarageBand, about 40 points, everything
//            under it hidden)
//   resized  the content after the window is given 700 by 600, as a user
//            drags its edge: in process, the window and the view take that
//            size; out of process, Apple's remote view keeps the size the
//            view opened at (macOS 26 on CI, 23 December 2026), and must
//            neither collapse nor chase another size
// Exits 0 when they hold, 1 when one does not, 2 when the window cannot be
// opened at all.

import AppKit
import AudioToolbox
import CoreAudioKit
import Foundation

func fail(_ message: String, code: Int32 = 2) -> Never {
    FileHandle.standardError.write(Data(("remote_view: " + message + "\n").utf8))
    exit(code)
}

func fourCharacterCode(_ text: String) -> OSType {
    text.utf8.reduce(0) { ($0 << 8) | OSType($1) }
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

    func show(_ controller: NSViewController) {
        let shown = NSWindow(contentViewController: controller)
        shown.styleMask.insert(.resizable)
        shown.title = "Convolver"
        shown.makeKeyAndOrderFront(nil)
        window = shown
        describe("shown", controller)
        // The remote view sizes itself asynchronously: let it settle.
        after(3) {
            self.describe("opened", controller)
            let opened = shown.contentLayoutRect.size
            self.check(
                opened.width >= 560 && opened.height >= 400,
                "the window opened at \(self.size(opened)), not the view's own size (560 by 640, or the user's)")
            let given = NSSize(width: 700, height: 600)
            shown.setContentSize(given)
            after(2) {
                self.describe("resized", controller)
                let resized = shown.contentLayoutRect.size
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
                print(self.failures == 0 ? "PASS" : "\(self.failures) failed")
                exit(self.failures == 0 ? 0 : 1)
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
    let probe = Probe()
    NSApplication.shared.setActivationPolicy(.accessory)
    let options: AudioComponentInstantiationOptions = inProcess ? [] : [.loadOutOfProcess]
    print("instantiating \(arguments[1]) " + (inProcess ? "in process" : "out of process"))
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
                    probe.unit = made
                    probe.show(controller)
                }
            }
        }
    }
    // Nothing may wait for ever: a remote view that never arrives fails.
    after(60) {
        fail("no window within 60 seconds")
    }
    NSApplication.shared.run()
}
