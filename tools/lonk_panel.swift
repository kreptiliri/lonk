// lonk_panel: a small floating panel for Lonk, so you don't need a terminal while you play.
// Each game action appends command lines to the survey's commands file (TOTK_INPUT_FILE), the same lines you'd
// type, and the panel shows his newest log lines. It stays on top of the game (also in full screen) and doesn't take
// the keyboard from it: release the mouse from the game's camera first (the ` key), then click.
//
// Build: swiftc -O tools/lonk_panel.swift -o lonk_panel
// Run:   ./lonk_panel <commands file> [log file]   (log default: TOTK_LOG_FILE or ~/Library/Logs/MacNativeGames/totk.log)
//        or with TOTK_INPUT_FILE set, just ./lonk_panel
import AppKit
import Carbon

let args = CommandLine.arguments
let inputPath = args.count > 1 ? args[1] : ProcessInfo.processInfo.environment["TOTK_INPUT_FILE"] ?? ""
if inputPath.isEmpty {
    FileHandle.standardError.write("usage: lonk_panel <commands file> [log file]\n".data(using: .utf8)!)
    exit(2)
}
let logPath = args.count > 2 ? args[2] : ProcessInfo.processInfo.environment["TOTK_LOG_FILE"] ??
    NSString(string: "~/Library/Logs/MacNativeGames/totk.log").expandingTildeInPath

let mint = NSColor(srgbRed: 0.48, green: 0.94, blue: 0.78, alpha: 1)
let duration = "216000000"
let moods = ["stalk", "block", "behind", "wander", "gift", "hide", "race", "spar", "flee", "party"]
let emotes = ["look", "lookup", "eat", "meal", "yuck", "jump", "sulk", "surprise"]
let poses = ["swim", "fastswim", "tread", "climb", "cling", "glide", "swing", "off"]
let outfits = ["hylian", "wild", "zora", "desert", "snowquill", "flamebreaker", "stealth", "climbing",
               "radiant", "soldier", "rubber", "barbarian", "royal", "glide", "froggy", "miner", "ember",
               "charged", "frostbite", "mystic", "zonaite", "awakening", "depths", "yiga"]

final class HUD: NSPanel {
    var keyboardMode = false
    var shortcut: ((UInt16) -> Bool)?
    override var canBecomeKey: Bool { keyboardMode }
    override func resignKey() {
        super.resignKey()
        keyboardMode = false
    }
    override func sendEvent(_ event: NSEvent) {
        if isKeyWindow, event.type == .keyDown,
           event.modifierFlags.intersection([.command, .control, .option, .shift]).isEmpty,
           shortcut?(event.keyCode) == true { return }
        super.sendEvent(event)
    }
    override var canBecomeMain: Bool { false }
}

final class Glass: NSVisualEffectView {
    override var isFlipped: Bool { true }
    override var mouseDownCanMoveWindow: Bool { true }
}

struct Enemy {
    let title: String
    let actor: String

    static let skirmish = [
        Enemy(title: "Red Bokoblin", actor: "Enemy_Bokoblin_Junior"),
        Enemy(title: "Blue Bokoblin", actor: "Enemy_Bokoblin_Middle"),
        Enemy(title: "Black Bokoblin", actor: "Enemy_Bokoblin_Senior"),
        Enemy(title: "Silver Bokoblin", actor: "Enemy_Bokoblin_Dark"),
        Enemy(title: "Moblin", actor: "Enemy_Moriblin_Junior"),
        Enemy(title: "Lizalfos", actor: "Enemy_Lizalfos_Junior"),
        Enemy(title: "Soldier Construct I", actor: "Enemy_Zonau_Robot_Junior"),
        Enemy(title: "Yiga Footsoldier", actor: "Enemy_Assassin_Junior"),
        Enemy(title: "Yiga Blademaster", actor: "Enemy_Assassin_Middle")
    ]
    static let flying = [
        Enemy(title: "Aerocuda", actor: "Enemy_Toby_Junior"),
        Enemy(title: "Keese", actor: "Enemy_Keese")
    ]
    static let heavy = [
        Enemy(title: "Boss Bokoblin", actor: "Enemy_Bokoblin_Boss_Junior"),
        Enemy(title: "Captain Construct I", actor: "Enemy_Zonau_Golem_Junior"),
        Enemy(title: "Red-Maned Lynel", actor: "Enemy_Lynel_Junior"),
        Enemy(title: "Blue-Maned Lynel", actor: "Enemy_Lynel_Middle"),
        Enemy(title: "White-Maned Lynel", actor: "Enemy_Lynel_Senior"),
        Enemy(title: "Silver Lynel", actor: "Enemy_Lynel_Dark"),
        Enemy(title: "Hinox", actor: "Enemy_Giant_Junior"),
        Enemy(title: "Stone Talus", actor: "Enemy_Golem_Junior"),
        Enemy(title: "Flux Construct I", actor: "Enemy_Zonau_BlockMaster_Junior")
    ]
}

struct Spawn {
    let enemy: Enemy
    let offset: String
    var line: String { "survey spawn prop \(enemy.actor) \(offset)" }

    static func wave() -> [Spawn] {
        zip(Enemy.skirmish.shuffled(), ["10 -2.5 0.5", "12 0 0.5", "10 2.5 0.5"]).map(Spawn.init)
    }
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
    var brain = false
    var fire = ""
    var sound = ""
    var observation = ""
    var nemesis = false
    var freshness = "Offline"
    var logID: UInt64?
    let dot = NSTextField(labelWithString: "●")
    let badge = NSTextField(labelWithString: "")
    let settings = NSTextField(labelWithString: "")
    weak var expand: Pill?
    var choices: [String: Pill] = [:]
    let status = NSTextField(labelWithString: "Release the camera with ` to click")
    var logOffset: UInt64 = 0
    var recent: [String] = []
    var fade: Timer?
    var spawns: [Spawn] = []
    var spawnTimer: Timer?
    var spawnDeadline = Date.distantPast
    var retrySpawn = false
    var spawnPending = false
    var spawnFrame: String?
    var spawnPreactor: String?
    var spawnIssues = 0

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
        panel.shortcut = { [weak self] key in
            guard let self else { return false }
            switch Int(key) {
            case kVK_Escape: self.collapse()
            case kVK_ANSI_S: self.more.toggle(); self.layoutHUD()
            default: return false
            }
            return true
        }
        readLog()
        let timer = Timer.scheduledTimer(withTimeInterval: 1.5, repeats: true) { [weak self] _ in self?.readLog() }
        timer.tolerance = 0.25
    }

    func collapse() {
        if panel.isKeyWindow { panel.resignKey() }
        compact = true
        layoutHUD()
    }

    @objc func clicked(_ sender: Pill) { sender.performClickAction?() }

    func layoutHUD() {
        let first = panel.contentView as? Glass == nil
        let screen = (first ? NSScreen.main : panel.screen ?? NSScreen.main)?.visibleFrame ?? panel.frame
        let right = first ? screen.maxX - 16 : panel.frame.maxX
        let top = first ? screen.maxY - 16 : panel.frame.maxY
        let width: CGFloat = compact ? 146 : 322
        let height: CGFloat = compact ? 40 : more ? 448 : 314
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

        dot.frame = NSMakeRect(12, 12, 16, 17)
        glass.addSubview(dot)
        label("LONK", 29, 11, header: true)
        if compact {
            expand = pill("Expand", 80, 7, 59, "Expand HUD") { [weak self] in self?.compact = false; self?.layoutHUD() }
        } else {
            pill(hotKey == nil ? "⌨  Keys" : "⌨   ⌥L", 91, 7, 88,
                 (hotKey == nil ? "⌥L unavailable." : "⌥L shows or hides the HUD.") +
                 " Click here first for S (Style & more) or Esc (Mini).") { [weak self] in
                self?.panel.keyboardMode = true
                self?.panel.makeKey()
                self?.toast("Keyboard  ·  S for style  ·  Esc for Mini")
            }
            pill("Mini", 191, 7, 52, "Fold up the HUD. Esc with keyboard focus. Hover over Expand for status.") { [weak self] in self?.collapse() }
            pill(hotKey == nil ? "Quit" : "Hide", 249, 7, 59, "Hide HUD with ⌥L if available") { [weak self] in
                if self?.hotKey == nil { NSApp.terminate(nil) } else { self?.panel.orderOut(nil) }
            }
            badge.frame = NSMakeRect(14, 38, 80, 18)
            badge.font = .systemFont(ofSize: 11, weight: .semibold)
            badge.alignment = .center
            badge.textColor = mint
            badge.wantsLayer = true
            badge.layer?.cornerRadius = 9
            badge.layer?.backgroundColor = mint.withAlphaComponent(0.10).cgColor
            glass.addSubview(badge)
            settings.frame = NSMakeRect(98, 40, 210, 17)
            settings.font = .systemFont(ofSize: 10.5, weight: .medium)
            settings.textColor = .secondaryLabelColor
            settings.alignment = .right
            glass.addSubview(settings)
            row(61, [("Buddy", "buddy \(duration)"), ("Fight", "fight \(duration)"), ("Duel · 1v1", "duel \(duration)"), ("Nemesis", "nemesis on")])
            row(93, [("Brain", "brain \(duration)"), ("Guard", "stay \(duration)"), ("Call Buddy", "start buddy")])
            choices["buddy \(duration)"]?.toolTip = "Stay close and help in fights. Whistle to call him back."
            choices["fight \(duration)"]?.toolTip = "Hunt monsters out to 32 m. Whistle for a 15 s break."
            choices["duel \(duration)"]?.toolTip = "Fight Lonk. Hold ZL to target him. Auto allows damage. Whistle to stop."
            choices["nemesis on"]?.toolTip = "Let Lonk hide and hunt you. Auto allows damage. Whistle to call it off."
            choices["start buddy"]?.toolTip = "Call or spawn Buddy. Medic brings food after low-health hits with friendly fire inactive."
            choices["brain \(duration)"]?.toolTip = "Let Lonk pick his next mood. Stand still to give him time to play."
            label("FRIENDLY FIRE", 14, 135)
            for (i, mode) in ["auto", "on", "off"].enumerated() {
                choices["ff " + mode] = pill(mode.capitalized, 116 + CGFloat(i) * 66, 128, 60,
                    mode == "auto" ? "Damage in duels only" : "Friendly fire " + mode) { [weak self] in self?.send("ff " + mode) }
            }
            label("ENEMIES", 14, 169)
            pill("Random Foe", 70, 162, 94, "Spawn one random ground enemy 10 m ahead. Face open ground.") { [weak self] in
                guard let enemy = Enemy.skirmish.randomElement() else { return }
                self?.enqueue([Spawn(enemy: enemy, offset: "10 0 0.5")])
            }
            pill("Wave ×3", 170, 162, 68, "Spawn three different foes, one at a time, 10–12 m ahead.") { [weak self] in
                self?.enqueue(Spawn.wave())
            }
            let spawn = pill("Spawn  ▾", 244, 162, 64, "Choose an enemy") {}
            spawn.performClickAction = { [weak self, weak spawn] in
                if let spawn { self?.showEnemies(at: spawn) }
            }
            row(198, [("Spawn twin", "twin\nstart"), ("Stop", "stop"), ("Save 15s", "mark")])
            choices["mark"]?.toolTip = "Save the last 15 seconds of both Links’ movement beside the game log."
            pill(more ? "Style & more   ▴" : "Style & more   ▾", 14, 231, 294, "Outfits, emotes and settings. S with keyboard focus.") { [weak self] in
                self?.more.toggle()
                self?.layoutHUD()
            }
            if more {
                row(265, [("Twins", "twin"), ("Yiga", "outfit yiga"), ("Wild", "outfit wild"), ("Random", "outfit random")])
                func menu(_ name: String, _ x: CGFloat, _ y: CGFloat, _ items: [(String, String)]) {
                    let w: CGFloat = ["Surf": 78, "Elemental VFX": 126, "Obs": 78][name] ?? 144
                    let hint = [
                        "Surf": "Try a 5 s ride or stop it. Use Buddy with a copied shield on clear ground.",
                        "Elemental VFX": "Show or hide effects on dragon-part fuses. Damage stays the same.",
                        "Obs": "Record the session. Lite skips automatic terrain scans. Off stops recording."
                    ][name] ?? name
                    let b = pill(name + "  ▾", x, y, w, hint) {}
                    b.performClickAction = { [weak self, weak b] in
                        guard let b else { return }
                        let menu = NSMenu()
                        for (title, command) in items {
                            let item = menu.addItem(withTitle: title, action: #selector(Panel.pick(_:)), keyEquivalent: "")
                            item.target = self
                            item.representedObject = command
                            if !command.isEmpty && self?.isSelected(command) == true { item.state = .on }
                        }
                        menu.popUp(positioning: nil, at: NSPoint(x: 0, y: b.bounds.maxY), in: b)
                    }
                }
                menu("Outfits", 14, 297, outfits.map { ($0.capitalized, "outfit " + $0) } + [("Underwear", "naked")])
                menu("Emotes", 164, 297, emotes.map { ($0.capitalized, "emote " + $0) } + [("Hit him", "hit")])
                menu("More moods", 14, 329, moods.map { ($0.capitalized, $0 + " " + duration) })
                menu("Poses & options", 164, 329, poses.map { ("Pose · " + $0, "pose " + $0) } + [
                    ("Nemesis off", "nemesis off"), ("Nemesis status", "nemesis status"), ("Friendly fire status", "ff status"),
                    ("SFX on", "sfx on"), ("SFX off", "sfx off"), ("SFX status", "sfx status"), ("VFX status", "vfx"),
                    ("Disable Buddy", "nobuddy"), ("Allow Buddy", "buddyok"), ("Disable Stalk", "nostalk"),
                    ("Allow Stalk", "stalkok"), ("Quit HUD", "")])
                menu("Surf", 14, 361, [("Run", "surf run"), ("Off", "surf off")])
                menu("Elemental VFX", 98, 361, [("On", "vfx elemental on"), ("Off", "vfx elemental off")])
                menu("Obs", 230, 361, [("Observatory on", "obs on"), ("Lite", "obs lite"), ("Off", "obs off")])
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
                                  max(screen.minY, min(top, screen.maxY) - height), width, height), display: true, animate: !first && !NSWorkspace.shared.accessibilityDisplayShouldReduceMotion)
        panel.contentView = glass
        panel.invalidateShadow()
    }

    @objc func pick(_ sender: NSMenuItem) {
        guard let command = sender.representedObject as? String else { return }
        if command.isEmpty { NSApp.terminate(nil) } else { send(command) }
    }

    func showEnemies(at button: Pill) {
        let menu = NSMenu()
        for (heading, enemies, offset) in [("Skirmish", Enemy.skirmish, "10 0 0.5"),
                                           ("Flying", Enemy.flying, "10 0 4.5"),
                                           ("Bosses & Heavy", Enemy.heavy, "14 0 0.5")] {
            if menu.numberOfItems > 0 { menu.addItem(.separator()) }
            if #available(macOS 14, *) {
                menu.addItem(.sectionHeader(title: heading))
            } else {
                menu.addItem(withTitle: heading, action: nil, keyEquivalent: "")
            }
            for enemy in enemies {
                let item = menu.addItem(withTitle: enemy.title, action: #selector(pickEnemy(_:)), keyEquivalent: "")
                item.target = self
                item.representedObject = Spawn(enemy: enemy, offset: offset)
            }
        }
        menu.popUp(positioning: nil, at: NSPoint(x: 0, y: button.bounds.maxY), in: button)
    }

    @objc func pickEnemy(_ sender: NSMenuItem) {
        if let spawn = sender.representedObject as? Spawn { enqueue([spawn]) }
    }

    // The survey has one spawn slot. Wait for its acknowledgement before advancing a wave.
    func enqueue(_ batch: [Spawn]) {
        if !spawns.isEmpty {
            spawns += batch
            return
        }
        readLog() // Drain any older prop results before submitting.
        spawns = batch
        spawnIssues = 0
        spawnTimer = Timer.scheduledTimer(withTimeInterval: 0.15, repeats: true) { [weak self] _ in
            guard let self else { return }
            self.readLog()
            guard let spawn = self.spawns.first else { return }
            if self.spawnPending && Date() >= self.spawnDeadline {
                self.advanceSpawn("Unconfirmed · " + spawn.enemy.title, failed: true)
            }
            if !self.spawnPending || self.retrySpawn {
                self.submitSpawn()
            }
        }
        if let first = batch.first { toast("Requested " + first.enemy.title) }
        submitSpawn()
    }

    func submitSpawn() {
        guard let spawn = spawns.first else { return }
        if !retrySpawn {
            spawnDeadline = Date().addingTimeInterval(freshness == "Live" ? 12 : 0.9)
        }
        retrySpawn = false
        spawnPending = true
        if !appendLines([spawn.line]) {
            advanceSpawn("Couldn’t send · " + spawn.enemy.title, failed: true)
        }
    }

    func advanceSpawn(_ message: String, failed: Bool = false) {
        spawns.removeFirst()
        spawnPending = false
        spawnFrame = nil
        spawnPreactor = nil
        retrySpawn = false
        if spawns.isEmpty {
            spawnTimer?.invalidate()
            spawnTimer = nil
        }
        if failed { spawnIssues += 1 }
        let summary = spawnIssues == 0 ? "" : " · \(spawnIssues) failed or unconfirmed"
        toast(message + summary, failed: spawnIssues > 0)
        // Submit from the timer only after draining this poll's older replies.
    }

    func consumeSpawn(_ result: Substring) {
        guard spawnPending, let spawn = spawns.first else { return }
        let fields = result.split(separator: " ")
        func field(_ prefix: String) -> String? {
            fields.first { $0.hasPrefix(prefix) }.map { String($0.dropFirst(prefix.count)) }
        }
        guard let status = fields.first else { return }
        switch status {
        case "busy":
            if spawnFrame == nil { retrySpawn = true }
            return
        case "spawn_call":
            guard spawnFrame == nil, field("name=") == spawn.enemy.actor else { return }
            spawnFrame = field("frame=")
            retrySpawn = false
            return
        case "spawn_requested":
            guard let spawnFrame, field("frame=") == spawnFrame, spawnPreactor == nil else { return }
            if field("ok=") == "1", let pre = field("preactor="), !["0", "0x0", "(nil)"].contains(pre) {
                spawnPreactor = pre
                return
            }
        case "spawned", "spawn_no_actor":
            guard let spawnPreactor, field("preactor=") == spawnPreactor else { return }
            if status == "spawned" {
                guard field("name=") == spawn.enemy.actor else { return }
                advanceSpawn("Spawned " + spawn.enemy.title)
                return
            }
        case "disabled", "no_player", "spawn_unavailable":
            guard spawnFrame == nil else { return }
        default: return
        }
        advanceSpawn("Couldn’t spawn " + spawn.enemy.title, failed: true)
    }

    func isSelected(_ command: String) -> Bool {
        command == (nemesis ? "nemesis on" : brain ? "brain " + duration : mood) ||
            command == fire || command == sound || command == "obs " + observation
    }

    func highlight() {
        for (key, button) in choices { button.selected = isSelected(key) }
        let name = mood.split(separator: " ").first.map(String.init) ?? ""
        let mode = nemesis ? "Nemesis" : brain ? "Brain" : ["stay": "Guard", "stop": "Off", "": "—"][name] ?? name.capitalized
        let ff = fire.split(separator: " ").last?.capitalized ?? "—"
        let sfx = sound.split(separator: " ").last?.capitalized ?? "—"
        badge.stringValue = mode
        let obs = observation.isEmpty ? "—" : observation.capitalized
        settings.stringValue = "FF \(ff) · SFX \(sfx) · Obs: \(obs) · \(freshness)"
        dot.textColor = freshness == "Live" ? mint : freshness == "Stale" ? .systemOrange : .secondaryLabelColor
        let summary = mode + "  ·  " + settings.stringValue
        dot.toolTip = summary
        expand?.toolTip = "Expand HUD  ·  " + summary
    }

    func appendLines(_ lines: [String]) -> Bool {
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
            return true
        } catch {
            toast("Couldn’t write to the commands file", failed: true)
            return false
        }
    }

    func send(_ command: String) {
        let lines = command.components(separatedBy: "\n").map { "survey lonk " + $0 }
        guard appendLines(lines) else { return }
        if command.hasSuffix(" " + duration) || command == "stop" || command == "start buddy" || command == "twin\nstart" {
            nemesis = false
            mood = command
            brain = command == "brain " + duration || command == "twin\nstart"
        }
        if command == "nemesis on" || command == "nemesis off" { nemesis = command == "nemesis on" }
        if command == "start buddy" { mood = "buddy " + duration }
        if command == "twin\nstart" { mood = "brain " + duration }
        if command == "sfx on" || command == "sfx off" { sound = command }
        if command.hasPrefix("ff ") && command != "ff status" { fire = command }
        highlight()
        toast("Sent  ·  " + lines.joined(separator: "\n"))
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

    func resetLog() {
        logOffset = 0
        logID = nil
        mood = ""
        brain = false
        fire = ""
        sound = ""
        observation = ""
        nemesis = false
        recent.removeAll()
    }

    func readLog() {
        let previous = freshness
        var changed = false
        defer { if changed || freshness != previous { highlight() } }
        guard let attrs = try? FileManager.default.attributesOfItem(atPath: logPath),
              let modified = attrs[.modificationDate] as? Date,
              let end = attrs[.size] as? UInt64,
              let id = attrs[.systemFileNumber] as? UInt64 else {
            if logID != nil { resetLog(); changed = true }
            freshness = "Offline"
            return
        }
        let attaching = id != logID || end < logOffset
        if attaching {
            resetLog()
            changed = true
            logID = id
        }
        freshness = end == 0 ? "Offline" : modified.timeIntervalSinceNow > -8 ? "Live" : "Stale"
        guard end > logOffset else { return }
        let start = attaching && logOffset == 0 ? end - min(end, 16384) : logOffset
        do {
            let file = try FileHandle(forReadingFrom: URL(fileURLWithPath: logPath))
            defer { try? file.close() }
            try file.seek(toOffset: start)
            logOffset = start
            var cursor = start
            var pending = Data()
            while cursor < end, let chunk = try file.read(upToCount: Int(min(65536, end - cursor))), !chunk.isEmpty {
                cursor += UInt64(chunk.count)
                guard let newline = chunk.lastIndex(of: 10) else {
                    pending.append(chunk)
                    continue
                }
                pending.append(chunk[...newline])
                for line in String(decoding: pending, as: UTF8.self).split(separator: "\n") {
                    consume(line)
                }
                // Carry split lines across chunks. Re-read the final partial line on the next poll.
                pending = chunk.suffix(from: newline + 1)
                logOffset = cursor - UInt64(pending.count)
                recent = Array(recent.suffix(2))
                changed = true
            }
            showRecent()
        } catch {
            freshness = "Offline"
        }
    }

    func consume(_ line: Substring) {
        if line.hasPrefix("[obs] session ") {
            switch line {
            case "[obs] session recording lite": observation = "lite"
            case "[obs] session recording on": observation = "on"
            case "[obs] session recording off": observation = "off"
            default:
                if line.hasPrefix("[obs] session lite:") { observation = "lite" }
                else if line.hasPrefix("[obs] session on:") { observation = "on" }
                else if line.hasPrefix("[obs] session OFF:") { observation = "off" }
            }
            return
        }
        if line.hasPrefix("[mark] wrote ") {
            recent.append("Saved the last 15 seconds")
            return
        }
        guard line.hasPrefix("[survey] ") else { return }
        let message = String(line.dropFirst(9))
        let prop = "tag=prop status="
        if message.hasPrefix(prop) {
            consumeSpawn(message.dropFirst(prop.count))
            return
        }
        if message.hasPrefix("medic: ") || message.hasPrefix("twins: ") {
            recent.append(message)
            return
        }
        guard message.hasPrefix("lonk: ") || message.hasPrefix("trace: f=") else { return }
        let words = message.split(separator: " ", maxSplits: 4)
        if message.hasPrefix("lonk: frame=") || message.hasPrefix("trace: f=") || message.hasPrefix("lonk: -> ") {
            if message.hasPrefix("lonk: frame=") {
                let fields = message.split(separator: " ")
                if fields.contains("brain=1") { brain = true }
                if fields.contains("brain=0") { brain = false }
            }
            if words.count >= 3 { mood = String(words[2]) + " " + duration }
            return
        }
        if message.hasPrefix("lonk: friendly fire ") {
            fire = message.contains("(auto in duel)") ? "ff auto" : message.contains("fire on") ? "ff on" : "ff off"
        } else if message.hasPrefix("lonk: sfx "), words.count >= 3 {
            sound = "sfx " + words[2]
        } else if message.hasPrefix("lonk: nemesis: ") {
            nemesis = message.hasPrefix("lonk: nemesis: on")
        } else if message.hasPrefix("lonk: rival: hide ") || message.hasPrefix("lonk: rival: peek ") {
            nemesis = true
        } else if message == "lonk: rival: end" {
            nemesis = false
        } else if message.hasPrefix("lonk: starting: body + ") || message.hasPrefix("lonk: already here, now: ") {
            nemesis = false
            mood = String(message.split(separator: " ").last ?? "") + " " + duration
            brain = mood == "brain " + duration
        } else if message == "lonk: stopped" {
            nemesis = false
            brain = false
            mood = "stop"
        } else if message.hasPrefix("lonk: rival: unavailable") || message.hasPrefix("lonk: start rejected") {
            mood = ""
            brain = false
        } else if words.count == 5, words[2] == "for", words[4].hasPrefix("frames,") {
            nemesis = false
            mood = words[3] == "0" ? "stop" : String(words[1]) + " " + duration
            brain = mood == "brain " + duration
        }
        recent.append(message)
    }
}

let app = NSApplication.shared
app.setActivationPolicy(.accessory)
let delegate = Panel()
app.delegate = delegate
app.run()
