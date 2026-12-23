// lonk_panel: a small floating panel for Lonk, so you don't need a terminal while you play.
// Each game action appends one or two command lines to the survey's commands file (TOTK_INPUT_FILE), the same lines you'd
// type, and the panel shows his newest log lines. It stays on top of the game (also in full screen) and doesn't take
// the keyboard from it: release the mouse from the game's camera first (the ` key), then click.
//
// Build: swiftc -O tools/lonk_panel.swift -o lonk_panel
// Run:   ./lonk_panel <commands file> [log file]   (log default: ~/Library/Logs/MacNativeGames/totk.log)
//        or with TOTK_INPUT_FILE set, just ./lonk_panel
import AppKit
import Carbon

let args = CommandLine.arguments
let inputPath = args.count > 1 ? args[1] : ProcessInfo.processInfo.environment["TOTK_INPUT_FILE"] ?? ""
if inputPath.isEmpty {
    FileHandle.standardError.write("usage: lonk_panel <commands file> [log file]\n".data(using: .utf8)!)
    exit(2)
}
let logPath = args.count > 2 ? args[2] : NSString(string: "~/Library/Logs/MacNativeGames/totk.log").expandingTildeInPath

let mint = NSColor(srgbRed: 0.48, green: 0.94, blue: 0.78, alpha: 1)
let duration = "216000000"
let moods = ["stalk", "block", "behind", "wander", "gift", "hide", "race", "fight", "flee", "party"]
let emotes = ["look", "lookup", "eat", "meal", "yuck", "jump", "sulk", "surprise"]
let poses = ["swim", "fastswim", "tread", "climb", "cling", "glide", "swing", "off"]
let outfits = ["hylian", "wild", "zora", "desert", "snowquill", "flamebreaker", "stealth", "climbing",
               "radiant", "soldier", "rubber", "barbarian", "royal", "glide", "froggy", "miner", "ember",
               "charged", "frostbite", "mystic", "zonaite", "awakening", "depths", "yiga"]

final class HUD: NSPanel {
    override var canBecomeKey: Bool { false }
    override var canBecomeMain: Bool { false }
}

final class Glass: NSVisualEffectView {
    override var isFlipped: Bool { true }
    override var mouseDownCanMoveWindow: Bool { true }
}

final class Pill: NSButton {
    var selected = false { didSet { needsDisplay = true } }
    var performClickAction: (() -> Void)?
    override func acceptsFirstMouse(for event: NSEvent?) -> Bool { true }
    override func draw(_ dirtyRect: NSRect) {
        let shape = NSBezierPath(roundedRect: bounds, xRadius: bounds.height / 2, yRadius: bounds.height / 2)
        (selected ? mint : NSColor.white.withAlphaComponent(isHighlighted ? 0.24 : 0.095)).setFill()
        shape.fill()
        let text = NSAttributedString(string: title, attributes: [
            .font: NSFont.systemFont(ofSize: 12, weight: .semibold),
            .foregroundColor: selected ? NSColor.black : NSColor.white
        ])
        let size = text.size()
        text.draw(at: NSPoint(x: (bounds.width - size.width) / 2, y: (bounds.height - size.height) / 2))
    }
}

final class Panel: NSObject, NSApplicationDelegate {
    let panel = HUD(contentRect: .zero, styleMask: [.borderless, .nonactivatingPanel], backing: .buffered, defer: false)
    var hotKey: EventHotKeyRef?
    var handler: EventHandlerRef?
    var compact = false
    var more = false
    var mood = ""
    var fire = ""
    var choices: [String: Pill] = [:]
    let status = NSTextField(labelWithString: "Release the camera with ` to click")
    var logOffset: UInt64 = 0
    var recent: [String] = []
    var fade: Timer?

    func registerShortcut() {
        var type = EventTypeSpec(eventClass: OSType(kEventClassKeyboard), eventKind: UInt32(kEventHotKeyPressed))
        let installed = InstallEventHandler(GetApplicationEventTarget(), { _, _, context in
            guard let context else { return OSStatus(eventNotHandledErr) }
            let hud = Unmanaged<Panel>.fromOpaque(context).takeUnretainedValue().panel
            if hud.isVisible { hud.orderOut(nil) } else { hud.orderFrontRegardless() }
            return noErr
        }, 1, &type, Unmanaged.passUnretained(self).toOpaque(), &handler)
        guard installed == noErr else { return }
        let id = EventHotKeyID(signature: 0x4C4F4E4B, id: 1)
        if RegisterEventHotKey(UInt32(kVK_ANSI_L), UInt32(optionKey), id, GetApplicationEventTarget(), 0, &hotKey) != noErr {
            hotKey = nil
        }
    }

    func applicationWillTerminate(_ notification: Notification) {
        if let hotKey { UnregisterEventHotKey(hotKey) }
        if let handler { RemoveEventHandler(handler) }
    }

    func applicationDidFinishLaunching(_ note: Notification) {
        registerShortcut()
        panel.title = "Lonk"
        panel.level = .floating
        panel.collectionBehavior = [.canJoinAllSpaces, .fullScreenAuxiliary]
        panel.hidesOnDeactivate = false
        panel.becomesKeyOnlyIfNeeded = true
        panel.isMovableByWindowBackground = true
        panel.isOpaque = false
        panel.backgroundColor = .clear
        panel.hasShadow = true
        panel.appearance = NSAppearance(named: .darkAqua)
        layoutHUD()
        panel.orderFrontRegardless()
        let attributes = try? FileManager.default.attributesOfItem(atPath: logPath)
        logOffset = attributes?[.size] as? UInt64 ?? 0
        Timer.scheduledTimer(withTimeInterval: 0.5, repeats: true) { [weak self] _ in self?.readLog() }
    }

    @objc func clicked(_ sender: Pill) { sender.performClickAction?() }

    func layoutHUD() {
        let first = panel.contentView as? Glass == nil
        let screen = (first ? NSScreen.main : panel.screen ?? NSScreen.main)?.visibleFrame ?? panel.frame
        let right = first ? screen.maxX - 16 : panel.frame.maxX
        let top = first ? screen.maxY - 16 : panel.frame.maxY
        let width: CGFloat = compact ? 146 : 322
        let height: CGFloat = compact ? 40 : more ? 384 : 282
        let glass = Glass(frame: NSMakeRect(0, 0, width, height))
        glass.material = .hudWindow
        glass.blendingMode = .behindWindow
        glass.state = .active
        glass.wantsLayer = true
        glass.layer?.cornerRadius = compact ? 20 : 17
        glass.layer?.masksToBounds = true
        glass.layer?.borderWidth = 1
        glass.layer?.borderColor = NSColor.white.withAlphaComponent(0.17).cgColor
        choices.removeAll()

        func label(_ text: String, _ x: CGFloat, _ y: CGFloat, header: Bool = false) {
            let field = NSTextField(labelWithString: text)
            field.font = .systemFont(ofSize: header ? 14 : 10, weight: .bold)
            field.textColor = header ? mint : .secondaryLabelColor
            field.sizeToFit()
            field.setFrameOrigin(NSPoint(x: x, y: y))
            glass.addSubview(field)
        }
        @discardableResult
        func pill(_ title: String, _ x: CGFloat, _ y: CGFloat, _ w: CGFloat, _ hint: String,
                  _ action: @escaping () -> Void) -> Pill {
            let b = Pill(title: title, target: self, action: #selector(clicked(_:)))
            b.frame = NSMakeRect(x, y, w, 26)
            b.isBordered = false
            b.toolTip = hint
            b.performClickAction = action
            glass.addSubview(b)
            return b
        }
        func row(_ y: CGFloat, _ items: [(String, String)]) {
            let w = (width - 28 - CGFloat(items.count - 1) * 6) / CGFloat(items.count)
            for (i, item) in items.enumerated() {
                let (title, command) = item
                let b = pill(title, 14 + CGFloat(i) * (w + 6), y, w, command) { [weak self] in
                    self?.send(command)
                }
                choices[command] = b
            }
        }

        label("◆  LONK", 14, 11, header: true)
        if compact {
            pill("Expand", 80, 7, 59, "Expand HUD") { [weak self] in self?.compact = false; self?.layoutHUD() }
        } else {
            label(hotKey == nil ? "⌥L busy" : "⌥L  Show / hide", 99, 14)
            pill("Mini", 191, 7, 52, "Collapse HUD") { [weak self] in self?.compact = true; self?.layoutHUD() }
            pill(hotKey == nil ? "Quit" : "Hide", 249, 7, 59, "Hide HUD with ⌥L if available") { [weak self] in
                if self?.hotKey == nil { NSApp.terminate(nil) } else { self?.panel.orderOut(nil) }
            }
            label("MOOD", 14, 43)
            row(61, [("Buddy", "buddy \(duration)"), ("Brain", "brain \(duration)"), ("Stay", "stay \(duration)")])
            row(93, [("Duel  ·  1v1", "duel \(duration)"), ("Nemesis", "nemesis on"), ("Call Buddy", "start buddy")])
            choices["start buddy"]?.toolTip = "Disengage and call Buddy. Spawns him if absent."
            choices["brain \(duration)"]?.toolTip = "Let Lonk choose his own mood"
            label("FRIENDLY FIRE", 14, 135)
            for (i, mode) in ["auto", "on", "off"].enumerated() {
                choices["ff " + mode] = pill(mode.capitalized, 116 + CGFloat(i) * 66, 128, 60,
                    mode == "auto" ? "Damage in duels only" : "Friendly fire " + mode) { [weak self] in self?.send("ff " + mode) }
            }
            row(166, [("Spawn twin", "twin\nstart"), ("Stop", "stop"), ("Save 15s", "mark")])
            choices["mark"]?.toolTip = "That was weird! Save the last 15 seconds of movement."
            pill(more ? "Style & more   ▴" : "Style & more   ▾", 14, 199, 294, "Outfits, emotes and settings") { [weak self] in
                self?.more.toggle()
                self?.layoutHUD()
            }
            if more {
                row(233, [("Twins", "twin"), ("Yiga", "outfit yiga"), ("Wild", "outfit wild"), ("Random", "outfit random")])
                func menu(_ name: String, _ x: CGFloat, _ y: CGFloat, _ items: [(String, String)]) {
                    let b = pill(name + "  ▾", x, y, 144, name) {}
                    b.performClickAction = { [weak self, weak b] in
                        guard let b else { return }
                        let menu = NSMenu()
                        for (title, command) in items {
                            let item = menu.addItem(withTitle: title, action: #selector(Panel.pick(_:)), keyEquivalent: "")
                            item.target = self
                            item.representedObject = command
                        }
                        menu.popUp(positioning: nil, at: NSPoint(x: 0, y: b.bounds.maxY), in: b)
                    }
                }
                menu("Outfits", 14, 265, outfits.map { ($0.capitalized, "outfit " + $0) } + [("Underwear", "naked")])
                menu("Emotes", 164, 265, emotes.map { ($0.capitalized, "emote " + $0) } + [("Hit him", "hit")])
                menu("More moods", 14, 297, moods.map { ($0.capitalized, $0 + " " + duration) })
                menu("Poses & options", 164, 297, poses.map { ("Pose · " + $0, "pose " + $0) } + [
                    ("Nemesis off", "nemesis off"), ("Nemesis status", "nemesis status"), ("Friendly fire status", "ff status"),
                    ("SFX on", "sfx on"), ("SFX off", "sfx off"), ("SFX status", "sfx status"),
                    ("Disable Buddy", "nobuddy"), ("Allow Buddy", "buddyok"), ("Disable Stalk", "nostalk"),
                    ("Allow Stalk", "stalkok"), ("Quit HUD", "")])
            }
            status.frame = NSMakeRect(14, height - 46, 294, 36)
            status.font = .systemFont(ofSize: 11, weight: .medium)
            status.maximumNumberOfLines = 2
            status.cell?.usesSingleLineMode = false
            status.lineBreakMode = .byTruncatingTail
            glass.addSubview(status)
        }
        highlight()
        panel.setFrame(NSMakeRect(max(screen.minX, min(right, screen.maxX) - width),
                                  max(screen.minY, min(top, screen.maxY) - height), width, height), display: false)
        panel.contentView = glass
        panel.invalidateShadow()
    }

    @objc func pick(_ sender: NSMenuItem) {
        guard let command = sender.representedObject as? String else { return }
        if command.isEmpty { NSApp.terminate(nil) } else { send(command) }
    }

    func highlight() {
        for (key, button) in choices { button.selected = key == mood || key == fire }
    }

    func send(_ command: String) {
        let lines = command.components(separatedBy: "\n").map { "survey lonk " + $0 }
        let data = Data((lines.joined(separator: "\n") + "\n").utf8)
        do {
            if !FileManager.default.fileExists(atPath: inputPath) {
                try data.write(to: URL(fileURLWithPath: inputPath), options: .withoutOverwriting)
            } else {
                let file = try FileHandle(forWritingTo: URL(fileURLWithPath: inputPath))
                defer { try? file.close() }
                try file.seekToEnd()
                try file.write(contentsOf: data)
            }
            if command.hasSuffix(" " + duration) || command == "nemesis on" { mood = command }
            if command == "start buddy" { mood = "buddy " + duration }
            if command == "twin\nstart" { mood = "brain " + duration }
            if command == "stop" || command == "nemesis off" { mood = "" }
            if command.hasPrefix("ff ") && command != "ff status" { fire = command }
            highlight()
            toast("Sent  ·  " + lines.joined(separator: "\n"))
        } catch {
            toast("Couldn’t write to the commands file", failed: true)
        }
    }

    func toast(_ message: String, failed: Bool = false) {
        fade?.invalidate()
        status.layer?.removeAllAnimations()
        status.alphaValue = 1
        status.textColor = failed ? .systemOrange : mint
        status.stringValue = message
        status.toolTip = message
        fade = Timer.scheduledTimer(withTimeInterval: 2.5, repeats: false) { [weak self] _ in
            guard let self else { return }
            self.fade = nil
            NSAnimationContext.runAnimationGroup { context in
                context.duration = 0.45
                self.status.animator().alphaValue = 0.72
            }
            self.showRecent()
        }
    }

    func showRecent() {
        guard fade == nil, !recent.isEmpty else { return }
        status.textColor = .white
        status.stringValue = recent.joined(separator: "\n")
        status.toolTip = status.stringValue
    }

    func readLog() {
        guard let file = FileHandle(forReadingAtPath: logPath) else { return }
        defer { try? file.close() }
        let end = file.seekToEndOfFile()
        if end < logOffset { logOffset = 0 }
        guard end > logOffset else { return }
        file.seek(toFileOffset: max(logOffset, end - min(end, 65536)))
        let data = file.readDataToEndOfFile()
        guard let newline = data.lastIndex(of: 10) else { return }
        logOffset = file.offsetInFile - UInt64(data.count - newline - 1)
        for line in String(decoding: data[...newline], as: UTF8.self).split(separator: "\n") {
            if line.hasPrefix("[mark] wrote ") {
                recent.append("Saved the last 15 seconds")
                continue
            }
            guard line.hasPrefix("[survey] lonk: ") || line.hasPrefix("[survey] twins: ") else { continue }
            let message = String(line.dropFirst("[survey] ".count))
            if message.hasPrefix("lonk: frame=") { continue }
            if message.hasPrefix("lonk: friendly fire ") {
                fire = message.contains("(auto in duel)") ? "ff auto" : message.contains("fire on") ? "ff on" : "ff off"
            } else if message.hasPrefix("lonk: nemesis: on") {
                mood = "nemesis on"
            } else if message.hasPrefix("lonk: starting: body + ") || message.hasPrefix("lonk: already here, now: ") {
                mood = String(message.split(separator: " ").last ?? "") + " " + duration
            } else if (message.hasPrefix("lonk: nemesis: off") && mood == "nemesis on") ||
                        message.hasPrefix("lonk: rival: unavailable") || message.hasPrefix("lonk: start rejected") ||
                        message == "lonk: stopped" {
                mood = ""
            } else if message.contains(" for " + duration + " frames,") {
                mood = String(message.dropFirst(6).prefix { $0 != " " }) + " " + duration
            }
            recent.append(message)
        }
        recent = Array(recent.suffix(2))
        highlight()
        showRecent()
    }
}

let app = NSApplication.shared
app.setActivationPolicy(.accessory)
let delegate = Panel()
app.delegate = delegate
app.run()
