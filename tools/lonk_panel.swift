// lonk_panel: a small floating panel for Lonk, so you don't need a terminal while you play.
// Every button appends one or two command lines to the survey's commands file (TOTK_INPUT_FILE), the same lines you'd
// type, and the panel shows his newest log lines. It stays on top of the game (also in full screen) and doesn't take
// the keyboard from it: release the mouse from the game's camera first (the ` key), then click.
//
// Build: swiftc -O tools/lonk_panel.swift -o lonk_panel
// Run:   ./lonk_panel <commands file> [log file]   (log default: ~/Library/Logs/MacNativeGames/totk.log)
//        or with TOTK_INPUT_FILE set, just ./lonk_panel
import AppKit

let args = CommandLine.arguments
let inputPath = args.count > 1 ? args[1] : ProcessInfo.processInfo.environment["TOTK_INPUT_FILE"] ?? ""
if inputPath.isEmpty {
    FileHandle.standardError.write("usage: lonk_panel <commands file> [log file]\n".data(using: .utf8)!)
    exit(2)
}
let logPath = args.count > 2 ? args[2] : NSString(string: "~/Library/Logs/MacNativeGames/totk.log").expandingTildeInPath

func send(_ lines: [String]) {
    guard let data = (lines.joined(separator: "\n") + "\n").data(using: .utf8) else { return }
    if let file = FileHandle(forWritingAtPath: inputPath) {
        file.seekToEndOfFile(); file.write(data); try? file.close()
    } else {
        FileManager.default.createFile(atPath: inputPath, contents: data)
    }
}

let forever = "216000000"   // the longest a mood can be set for (1000 hours of frames)
let moods = ["stalk", "buddy", "duel", "block", "behind", "wander", "gift", "hide", "race", "fight", "flee"]
let emotes = ["look", "lookup", "eat", "yuck", "jump", "sulk", "surprise"]
let poses = ["swim", "fastswim", "tread", "climb", "cling", "glide", "swing", "off"]   // the mod's new loops, where he stands
let outfits = ["hylian", "wild", "zora", "desert", "snowquill", "flamebreaker", "stealth", "climbing", "radiant",
               "soldier", "rubber", "barbarian", "royal", "glide", "froggy", "miner", "ember", "charged", "frostbite",
               "mystic", "zonaite", "awakening", "depths", "yiga"]

final class Panel: NSObject, NSApplicationDelegate {
    var panel: NSPanel!
    let status = NSTextField(wrappingLabelWithString: "")
    var actions: [ObjectIdentifier: () -> Void] = [:]
    var logOffset: UInt64 = 0
    var recent: [String] = []

    func button(_ title: String, _ action: @escaping () -> Void) -> NSButton {
        let b = NSButton(title: title, target: self, action: #selector(clicked(_:)))
        b.bezelStyle = .rounded
        b.controlSize = .small
        b.font = .systemFont(ofSize: NSFont.smallSystemFontSize)
        actions[ObjectIdentifier(b)] = action
        return b
    }
    @objc func clicked(_ sender: NSButton) { actions[ObjectIdentifier(sender)]?() }

    func row(_ label: String, _ views: [NSView]) -> NSView {
        let title = NSTextField(labelWithString: label)
        title.font = .boldSystemFont(ofSize: NSFont.smallSystemFontSize)
        title.textColor = .secondaryLabelColor
        let flow = NSStackView(views: views)
        flow.orientation = .horizontal
        flow.spacing = 4
        let stack = NSStackView(views: [title, flow])
        stack.orientation = .vertical
        stack.alignment = .leading
        stack.spacing = 3
        return stack
    }
    func rows(_ label: String, _ views: [NSView], per: Int) -> NSView {   // a long list of buttons, wrapped
        var lines: [NSView] = []
        var i = 0
        while i < views.count {
            let line = NSStackView(views: Array(views[i..<min(i + per, views.count)]))
            line.orientation = .horizontal
            line.spacing = 4
            lines.append(line)
            i += per
        }
        let title = NSTextField(labelWithString: label)
        title.font = .boldSystemFont(ofSize: NSFont.smallSystemFontSize)
        title.textColor = .secondaryLabelColor
        let stack = NSStackView(views: [title] + lines)
        stack.orientation = .vertical
        stack.alignment = .leading
        stack.spacing = 3
        return stack
    }

    // a dropdown: its first item is its name; picking another sends that item's lines, then it shows its name again
    var menus: [ObjectIdentifier: [[String]]] = [:]
    func menu(_ name: String, _ items: [(String, [String])]) -> NSPopUpButton {
        let m = NSPopUpButton(frame: .zero, pullsDown: false)
        m.controlSize = .small
        m.font = .systemFont(ofSize: NSFont.smallSystemFontSize)
        m.addItems(withTitles: [name] + items.map { $0.0 })
        m.target = self
        m.action = #selector(picked(_:))
        menus[ObjectIdentifier(m)] = [[]] + items.map { $0.1 }
        return m
    }
    @objc func picked(_ sender: NSPopUpButton) {
        let i = sender.indexOfSelectedItem
        if i > 0, let lines = menus[ObjectIdentifier(sender)]?[i] { send(lines) }
        sender.selectItem(at: 0)
    }
    func line(_ views: [NSView]) -> NSView {
        let s = NSStackView(views: views)
        s.orientation = .horizontal
        s.spacing = 4
        return s
    }

    func applicationDidFinishLaunching(_ note: Notification) {
        // the flight recorder keeps the last 15 s of both Links; this writes them out to a file (lonk_mark_*.txt)
        let weird = button("that was weird") { send(["survey lonk mark (the panel's button)"]) }
        weird.controlSize = .regular
        weird.font = .boldSystemFont(ofSize: NSFont.systemFontSize)
        let top = line([
            weird,
            button("Spawn") { send(["survey lonk twin", "survey lonk start"]) },
            button("Stop") { send(["survey lonk stop"]) },
        ])
        let picks = line([
            menu("Mood", [("brain (he picks)", ["survey lonk brain \(forever)"]),
                          ("Nemesis on", ["survey lonk nemesis on"]),
                          ("Nemesis off", ["survey lonk nemesis off"]),
                          ("Nemesis status", ["survey lonk nemesis status"])] + moods.map { m in (m, ["survey lonk \(m) \(forever)"]) }),
            menu("Emote", emotes.map { e in (e, ["survey lonk emote \(e)"]) } + [("hit him", ["survey lonk hit"])]),
            menu("Looks", [("twin", ["survey lonk twin"]), ("naked", ["survey lonk naked"]), ("random outfit", ["survey lonk outfit random"])] +
                          outfits.map { o in (o, ["survey lonk outfit \(o)"]) }),
            menu("More", poses.map { p in ("loop: \(p)", ["survey lonk pose \(p)"]) } +
                         [("friendly fire: auto in duel", ["survey lonk ff auto"]),
                          ("friendly fire: on", ["survey lonk ff on"]),
                          ("friendly fire: off", ["survey lonk ff off"]),
                          ("friendly fire: status", ["survey lonk ff status"]),
                          ("no buddy", ["survey lonk nobuddy"]), ("buddy ok", ["survey lonk buddyok"]),
                          ("no stalk", ["survey lonk nostalk"]), ("stalk ok", ["survey lonk stalkok"])]),
        ])
        status.font = .monospacedSystemFont(ofSize: 10, weight: .regular)
        status.textColor = .secondaryLabelColor
        status.preferredMaxLayoutWidth = 280
        status.stringValue = "watching \(logPath)"

        let stack = NSStackView(views: [top, picks, status])
        stack.orientation = .vertical
        stack.alignment = .leading
        stack.spacing = 6
        stack.edgeInsets = NSEdgeInsets(top: 8, left: 10, bottom: 8, right: 10)

        panel = NSPanel(contentRect: NSRect(x: 0, y: 0, width: 320, height: 300),
                        styleMask: [.titled, .closable, .utilityWindow, .nonactivatingPanel], backing: .buffered, defer: false)
        panel.title = "Lonk"
        panel.level = .floating
        panel.collectionBehavior = [.canJoinAllSpaces, .fullScreenAuxiliary]
        panel.hidesOnDeactivate = false
        panel.becomesKeyOnlyIfNeeded = true
        panel.contentView = stack
        panel.setContentSize(stack.fittingSize)
        if let screen = NSScreen.main?.visibleFrame {
            panel.setFrameTopLeftPoint(NSPoint(x: screen.maxX - panel.frame.width - 16, y: screen.maxY - 16))
        }
        panel.orderFrontRegardless()

        // start at the log's end, then show his newest lines twice a second
        if let a = try? FileManager.default.attributesOfItem(atPath: logPath), let size = a[.size] as? UInt64 { logOffset = size }
        Timer.scheduledTimer(withTimeInterval: 0.5, repeats: true) { [weak self] _ in self?.readLog() }
    }

    func readLog() {
        guard let file = FileHandle(forReadingAtPath: logPath) else { return }
        defer { try? file.close() }
        let end = file.seekToEndOfFile()
        if end < logOffset { logOffset = 0 }   // the log started over (a new session)
        file.seek(toFileOffset: logOffset)
        let data = file.readDataToEndOfFile()
        logOffset = end
        guard let text = String(data: data, encoding: .utf8) else { return }
        for line in text.split(separator: "\n") where line.hasPrefix("[survey] lonk: ") || line.hasPrefix("[survey] twins: ") ||
                                                       line.hasPrefix("[mark] ") {
            var s = line.replacingOccurrences(of: "[survey] ", with: "")
            if s.hasPrefix("[mark] wrote ") { s = "saved: the last 15 s (" + (s.split(separator: "/").last.map(String.init) ?? "") + ")" }
            else if s.hasPrefix("[mark] ") { continue }
            if s.hasPrefix("lonk: frame=") { continue }
            recent.append(s)
        }
        if recent.count > 2 { recent.removeFirst(recent.count - 2) }
        if !recent.isEmpty { status.stringValue = recent.joined(separator: "\n") }
    }
}

let app = NSApplication.shared
app.setActivationPolicy(.accessory)   // no Dock icon, no menu bar of its own
let delegate = Panel()
app.delegate = delegate
app.run()
