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
//   opened   the window's content once it has settled; at least 560 wide
//            and 400 high (Convolver opens at the user's last size, else
//            560 by 640; 1.4.68 opened at the view's least height in
//            GarageBand, about 40 points, everything below the top line
//            hidden)
//   resized  the content after the window is given 800 by 700, as a user
//            drags its edge: it keeps that size, the view not answering
//            with another
// Exits 0 when both hold, 1 when either does not, 2 when the window cannot
// be opened at all.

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

let application = NSApplication.shared
application.setActivationPolicy(.accessory)

var unit: AUAudioUnit?  // Kept for the window's life.
var window: NSWindow?
var failures = 0

func size(_ s: NSSize) -> String {
    String(format: "%.0f x %.0f", s.width, s.height)
}

// What the host sees of the controller and its view, for the log.
func describe(_ label: String, _ controller: NSViewController) {
    let content = window?.contentLayoutRect.size ?? .zero
    print("\(label): content \(size(content)), preferred \(size(controller.preferredContentSize)), "
        + "fitting \(size(controller.view.fittingSize)), view \(size(controller.view.frame.size)) "
        + "(\(type(of: controller)), \(type(of: controller.view)))")
    for sub in controller.view.subviews {
        print("  subview \(type(of: sub)) \(size(sub.frame.size)) mask \(sub.autoresizingMask.rawValue) "
            + "constraints-from-mask \(sub.translatesAutoresizingMaskIntoConstraints)")
    }
}

func check(_ holds: Bool, _ message: String) {
    if !holds {
        failures += 1
        print("FAIL: " + message)
    }
}

// Runs `then` once the run loop has turned for `seconds`: the remote view
// sizes itself asynchronously.
func after(_ seconds: Double, _ then: @escaping () -> Void) {
    DispatchQueue.main.asyncAfter(deadline: .now() + seconds, execute: then)
}

func show(_ controller: NSViewController) {
    let shown = NSWindow(contentViewController: controller)
    shown.styleMask.insert(.resizable)
    shown.title = "Convolver"
    shown.makeKeyAndOrderFront(nil)
    window = shown
    describe("shown", controller)
    after(3) {
        describe("opened", controller)
        let opened = shown.contentLayoutRect.size
        check(opened.width >= 560 && opened.height >= 400,
              "the window opened at \(size(opened)), not the view's own size (560 by 640, or the user's)")
        shown.setContentSize(NSSize(width: 800, height: 700))
        after(2) {
            describe("resized", controller)
            let resized = shown.contentLayoutRect.size
            check(resized.width == 800 && resized.height == 700,
                  "given 800 x 700, the window became \(size(resized))")
            print(failures == 0 ? "PASS" : "\(failures) failed")
            exit(failures == 0 ? 0 : 1)
        }
    }
}

let options: AudioComponentInstantiationOptions = inProcess ? [] : [.loadOutOfProcess]
print("instantiating \(arguments[1]) " + (inProcess ? "in process" : "out of process"))
AUAudioUnit.instantiate(with: description, options: options) { made, error in
    guard let made = made else {
        fail("cannot instantiate the unit: \(String(describing: error))")
    }
    unit = made
    made.requestViewController { controller in
        DispatchQueue.main.async {
            guard let controller = controller else {
                fail("the unit gave no view controller")
            }
            show(controller)
        }
    }
}
// Nothing may wait for ever: a remote view that never arrives fails.
after(60) {
    fail("no window within 60 seconds")
}
application.run()
