import AppKit
import Combine
import CxxStdlib
import LexiPeekCore
import LexiPeekKit
import SwiftUI

// The menu-bar app: menu, hotkeys, the card, Service, URL scheme, settings, memory pressure.
final class AppDelegate: NSObject, NSApplicationDelegate, NSMenuDelegate {
    private static let translateKey: UInt32 = 1, inputKey: UInt32 = 2

    private let prefs = Prefs.shared
    private let client = CoreClient()
    private lazy var model = CardModel(client: client)
    private lazy var card = CardController(model: model)
    private lazy var settings = SettingsModel(client: client)
    private lazy var main: MainModel = {
        let m = MainModel(client: client)
        m.openSettings = { [weak self] in self?.openSettings(nil) }
        m.openAbout = { [weak self] in self?.showAbout() }
        m.openPane = { section, tab in NotificationCenter.default.post(name: .openPane, object: (section, tab)) }
        return m
    }()
    private var mainWindow: NSWindow?
    private var settingsWindow: NSWindow?
    private var aboutWindow: NSWindow?
    private lazy var firstRun = FirstRunModel(client: client)
    private var firstRunWindow: NSWindow?
    private var item: NSStatusItem?
    private let menu = NSMenu()
    private var bag: [AnyCancellable] = []
    private var pressure: DispatchSourceMemoryPressure?
    private var trustTimer: Timer?
    private lazy var icon = SelectionIcon(client: client)
    private var keysOK = true  // both hotkeys registered

    func applicationDidFinishLaunching(_ notification: Notification) {
        Selection.log.info("launched; Accessibility trusted: \(Selection.trusted)")
        if SelectionTest.dir != nil { return SelectionTest.start() }  // as invisible as the snapshots
        // Snapshot mode is invisible: never activated (an accessory app), no menu-bar item, no hotkeys, windows off screen.
        if Snapshot.dir != nil {
            Snapshot.start { [weak self] in self?.application(NSApp, open: [$0]) }
            snapshotSettings()
            return
        }
        NSApp.mainMenu = mainMenu()
        item = NSStatusBar.system.statusItem(withLength: NSStatusItem.squareLength)
        updateItem()
        menu.delegate = self
        item?.menu = menu
        NSApp.servicesProvider = self
        NSUpdateDynamicServices()

        Publishers.CombineLatest(prefs.$translateKey, prefs.$inputKey)
            .sink { [weak self] t, i in self?.registerHotkeys(t, i) }.store(in: &bag)
        prefs.$changed.dropFirst()
            .debounce(for: .milliseconds(300), scheduler: RunLoop.main)
            .sink { [weak self] _ in self?.client.configure() }.store(in: &bag)

        icon.open = { [weak self] s in self?.card.show(text: s.text, source: .hotkey, bounds: s.bounds, focus: false) }
        prefs.$selectionIcon.sink { [weak self] on in self?.icon.setEnabled(on) }.store(in: &bag)

        pressure = DispatchSource.makeMemoryPressureSource(eventMask: [.warning, .critical], queue: .main)
        pressure?.setEventHandler { [weak self] in self?.client.release() }
        pressure?.resume()

        trustTimer = Timer.scheduledTimer(withTimeInterval: 1, repeats: true) { [weak self] _ in
            guard let self else { return }
            let fine = Access.shared.fine
            Access.shared.check()
            if fine != Access.shared.fine { self.updateItem() }
            guard self.settings.trusted != Selection.trusted else { return }
            self.settings.trusted = Selection.trusted
        }
        settings.openFirstRun = { [weak self] in self?.openFirstRun() }
        NotificationCenter.default.addObserver(forName: .openFirstRun, object: nil, queue: .main) { [weak self] _ in self?.openFirstRun() }
        NotificationCenter.default.addObserver(forName: .openPane, object: nil, queue: .main) { [weak self] n in
            guard let self, let (section, tab) = n.object as? (lexipeek.SettingsSection, Int),
                  let s = SettingsSection.allCases.first(where: { $0.core == section }) else { return }
            self.openSettings(s)
            SettingsWindow.select(self.settingsWindow, s, tab: tab, model: self.settings)
        }
        settings.relabel = { [weak self] in
            SettingsWindow.relabel(self?.settingsWindow)
            if Snapshot.dir == nil { NSApp.mainMenu = self?.mainMenu() }
            self?.firstRun.relabel()
            self?.firstRunWindow?.title = L.t("fr_window")
        }
        settings.showSection = { [weak self] s, tab in
            guard let self else { return }
            SettingsWindow.select(self.settingsWindow, s, tab: tab, model: self.settings)
        }
        NotificationCenter.default.addObserver(forName: NSWindow.willCloseNotification, object: nil, queue: .main) { n in
            let shown = NSApp.windows.filter { $0.styleMask.contains(.titled) && ($0.isVisible || $0.isMiniaturized) }
            let closing = (n.object as? NSWindow).map(ObjectIdentifier.init)
            if !Dock.regular(shown: shown.map(ObjectIdentifier.init), closing: closing) { NSApp.setActivationPolicy(.accessory) }
        }
        if lexipeek.app.first_run_at_launch(std.string(), Selection.trusted) { openFirstRun() }
    }

    // A window of the app is opening: in the Dock and ⌘Tab until the last one closes (willClose above).
    private func front(_ w: NSWindow?) {
        NSApp.setActivationPolicy(.regular)
        NSApp.activate(ignoringOtherApps: true)
        w?.present()
    }

    func application(_ application: NSApplication, open urls: [URL]) {
        for url in urls {
            if let step = Snapshot.firstRun(url) {
                if firstRunWindow == nil { openFirstRun() }
                Snapshot.firstRun(firstRunWindow, firstRun, step)
                continue
            }
            if let i = Snapshot.icon(url) {
                _ = lexipeek.app.choose(std.string(), "selection_peek", Int32(i.peek), lexipeek.SettingsState())
                _ = lexipeek.app.toggle(std.string(), "selection_peek_grammar", i.grammar)
                client.engine.configure(std.string())
                icon.snap(i.text, pending: i.pending) { view in
                    Snapshot.write(view, "\(i.name).png")
                    Snapshot.mark("\(i.name).done")
                }
                continue
            }
            if let w = Snapshot.window(url) {
                snapshotMain(w.page, w.name, look: w.look)
                continue
            }
            if Snapshot.take(url) {
                card.show(text: nil, source: .input, bounds: nil, focus: false)
                if url.host == "noaccess" { model.noAccess = true } else { model.unread = "Example" }
                continue
            }
            let l = lexipeek.app.link(std.string(url.absoluteString))
            if l.lookup { card.show(text: String(l.text), source: .url, bounds: nil, focus: false) }
            if l.input { card.show(text: nil, source: .input, bounds: nil, focus: true) }
        }
    }

    // The Service "Look up in LexiPeek": the system hands over the text.
    @objc func lookUp(_ pboard: NSPasteboard, userData: String?, error: AutoreleasingUnsafeMutablePointer<NSString?>) {
        guard let t = pboard.string(forType: .string) else { return }
        card.show(text: t, source: .service, bounds: nil, focus: false)
    }

    private func registerHotkeys(_ t: Shortcut, _ i: Shortcut) {
        let ok1 = Hotkeys.shared.register(Self.translateKey, t) { [weak self] in self?.translateSelection() }
        let ok2 = Hotkeys.shared.register(Self.inputKey, i) { [weak self] in self?.typeText() }
        settings.hotkeyErrors = [:]
        if !ok1 { settings.hotkeyErrors["translate"] = L.t("hk_taken") }
        if !ok2 { settings.hotkeyErrors["input"] = L.t("hk_taken") }
        keysOK = ok1 && ok2
        updateItem()
    }

    // A translation or an AI answer still running at quit: no static destructors under it.
    func applicationWillTerminate(_ notification: Notification) {
        if Snapshot.dir == nil { lexipeek.app.leave(0) }
    }

    // Started again (Finder, Spotlight) while it runs: the LexiPeek window.
    func applicationShouldHandleReopen(_ sender: NSApplication, hasVisibleWindows: Bool) -> Bool {
        if Snapshot.dir == nil { openMain(nil) }
        return false
    }

    private var reading = false  // a hotkey's selection read is on its way: another press waits for it

    // With a card open: another selection opens its card at once; the same one or none closes it.
    @objc func translateSelection() {
        guard !reading else { return }
        let app = NSWorkspace.shared.frontmostApplication
        let id = app?.bundleIdentifier ?? ""
        if prefs.offApps.contains(id) { if card.isVisible { card.close() }; return }
        let open = card.isVisible
        reading = true
        AXProbe.write(app: app)
        Task { @MainActor in
            let s = await Selection.read(app: app)
            reading = false
            switch lexipeek.app.hotkey_step(open, s != nil, std.string(s?.text ?? ""), std.string(card.shown)) {
            case .close: card.close()
            case .show: if let s { card.show(text: s.text, source: .hotkey, bounds: s.bounds, focus: false) }
            default:
                // Nothing read: say which app, type meanwhile.
                card.show(text: nil, source: .input, bounds: nil, focus: true)
                if !Selection.trusted { model.noAccess = true }
                else if !id.isEmpty { model.unread = app?.localizedName ?? id }
            }
        }
    }

    @objc func typeText() {
        if card.isVisible && model.showInput { card.close(); return }
        card.show(text: nil, source: .input, bounds: nil, focus: true)
    }

    @objc private func openRecent(_ sender: NSMenuItem) {
        guard let t = sender.representedObject as? String else { return }
        card.show(text: t, source: .input, bounds: nil, focus: false)
    }

    @objc private func showSettings() { openSettings(nil) }

    @objc private func unload() { client.release() }
    @objc private func unloadSpeech() { client.releaseSpeech() }

    @objc private func showAbout() {
        if aboutWindow == nil { aboutWindow = AboutWindow.make(model: settings) }
        aboutWindow?.title = L.t("menu_about")
        front(aboutWindow)
    }

    @objc private func showMain() { openMain(nil) }

    @objc private func showHelp() { openMain(.help) }

    // The LexiPeek window (nil: the page shown last).
    private func openMain(_ page: MainPage?) {
        if mainWindow == nil {
            let w = MainWindow.make(model: main)
            NotificationCenter.default.addObserver(forName: NSWindow.willCloseNotification, object: w, queue: .main) { [weak self] _ in
                self?.main.card.cancel()  // closed: its card's work stops
            }
            mainWindow = w
        }
        if let page { main.show(page) }
        main.notes.refresh()
        if Snapshot.dir != nil, let w = mainWindow {
            Snapshot.hide(w)
            w.orderBack(nil)
            return
        }
        front(mainWindow)
    }

    // The window on a page, off screen: <name>.png, <name>-end.png when it scrolls, then <name>.done (look: a text looked
    // up there).
    private func snapshotMain(_ page: MainPage, _ name: String, look: String?) {
        openMain(page)
        if let look { main.look(look) }
        DispatchQueue.main.asyncAfter(deadline: .now() + 4) {
            Snapshot.write(self.mainWindow?.contentView?.superview, "\(name).png")
            Snapshot.writeEnd(self.mainWindow?.contentView?.superview, "\(name)-end.png")
            Snapshot.mark("\(name).done")
        }
    }

    // nil: the section shown last.
    private func openSettings(_ section: SettingsSection?) {
        if settingsWindow == nil { settingsWindow = SettingsWindow.make(model: settings) }
        settings.refresh()
        if let section { SettingsWindow.select(settingsWindow, section, model: settings) }
        front(settingsWindow)
    }

    // Accessibility, the first pair and its download, the hotkey; closed, it opens at launch only while no pair is installed.
    private func openFirstRun() {
        if firstRunWindow == nil {
            let w = FirstRunWindow.make(model: firstRun)
            firstRun.close = { [weak w] in w?.close() }
            NotificationCenter.default.addObserver(forName: NSWindow.willCloseNotification, object: w, queue: .main) { [weak self] _ in
                self?.firstRun.stop()
                self?.prefs.reload(String(lexipeek.app.finish_first_run(std.string())))
            }
            firstRunWindow = w
        }
        firstRun.state.hotkey = std.string(prefs.translateKey.label)
        firstRun.state.input = std.string(prefs.inputKey.label)
        firstRun.refresh()
        if let w = firstRunWindow, Snapshot.dir != nil {
            Snapshot.hide(w)
            w.orderBack(nil)
            return
        }
        firstRun.start()
        front(firstRunWindow)
    }

    // Each section × tab in the real window (with its toolbar), off screen: settings-<section>[-<tab>].png; settings.done
    // when all are written.
    private func snapshotSettings() {
        let w = SettingsWindow.make(model: settings)
        Snapshot.hide(w)
        w.orderBack(nil)
        let shots = SettingsSection.allCases.flatMap { s in
            s.tabKeys.isEmpty ? [(s, 0, "settings-\(s.key)")] : s.tabKeys.enumerated().map { (s, $0.offset, "settings-\(s.key)-\($0.element)") }
        }
        func shot(_ i: Int) {
            guard i < shots.count else {
                w.orderOut(nil)
                let about = AboutWindow.make(model: settings)
                Snapshot.hide(about)
                about.orderBack(nil)
                // The catalog of other dictionaries (its listings from LEXIPEEK_CATALOG: no network).
                let catalog = NSWindow(contentViewController: NSHostingController(rootView: CatalogSheet(model: CatalogModel())))
                catalog.styleMask = [.titled]
                catalog.titleVisibility = .hidden
                Snapshot.hide(catalog)
                catalog.orderBack(nil)
                DispatchQueue.main.asyncAfter(deadline: .now() + 1.5) {
                    Snapshot.write(about.contentView?.superview, "about.png")
                    about.orderOut(nil)
                    Snapshot.write(catalog.contentView?.superview, "catalog.png")
                    catalog.orderOut(nil)
                    Snapshot.mark("settings.done")
                }
                return
            }
            let (section, tab, name) = shots[i]
            SettingsWindow.select(w, section, tab: tab, model: settings)
            DispatchQueue.main.asyncAfter(deadline: .now() + 1.5) {
                Snapshot.write(w.contentView?.superview, "\(name).png")
                Snapshot.writeEnd(w.contentView?.superview, "\(name)-end.png")
                shot(i + 1)
            }
        }
        shot(0)
    }

    // The app's menus (shown while the window makes it a Dock app): their keys also give text fields ⌘C, ⌘V, ⌘A, ⌘Z
    // in the window and in the card.
    private func mainMenu() -> NSMenu {
        func sub(_ title: String, _ items: [(String, Selector, String)]) -> NSMenuItem {
            let m = NSMenu(title: title)
            for (t, a, k) in items { m.addItem(NSMenuItem(title: t, action: a, keyEquivalent: k)) }
            let i = NSMenuItem(title: title, action: nil, keyEquivalent: "")
            i.submenu = m
            return i
        }
        let main = NSMenu()
        let app = sub("LexiPeek", [(L.t("menu_about"), #selector(showAbout), ""), (L.t("settings_more"), #selector(showSettings), ","),
                                   (L.t("quit"), #selector(NSApplication.terminate), "q")])
        app.submenu?.items[0].target = self
        app.submenu?.items[1].target = self
        main.addItem(app)
        let edit = sub(L.t("m_edit"), [(L.t("m_undo"), Selector(("undo:")), "z"), (L.t("m_redo"), Selector(("redo:")), "Z"),
                                       (L.t("m_cut"), #selector(NSText.cut(_:)), "x"), (L.t("m_copy"), #selector(NSText.copy(_:)), "c"),
                                       (L.t("m_paste"), #selector(NSText.paste(_:)), "v"),
                                       (L.t("m_select_all"), #selector(NSText.selectAll(_:)), "a")])
        main.addItem(edit)
        main.addItem(sub(L.t("m_window"), [(L.t("m_minimize"), #selector(NSWindow.performMiniaturize(_:)), "m"),
                                           (L.t("m_close"), #selector(NSWindow.performClose(_:)), "w")]))
        let help = sub(L.t("help_t"), [(L.t("help_menu"), #selector(showHelp), "?")])
        help.submenu?.items.first?.target = self
        main.addItem(help)
        NSApp.helpMenu = help.submenu
        return main
    }

    // The menu-bar icon; ⚠ while the hotkey cannot work (Accessibility off, no language pack), its tooltip why.
    private func updateItem() {
        let a = Access.shared
        let why = !a.trusted ? L.t("access_off_t") : !a.hasPair ? L.t("nopack_t") : !keysOK ? L.t("hk_taken_t") : "LexiPeek"
        let image = a.fine && keysOK ? NSImage(named: "MenuBarIcon") : NSImage(systemSymbolName: "exclamationmark.triangle", accessibilityDescription: nil)
        image?.isTemplate = true
        image?.accessibilityDescription = why
        item?.button?.image = image
        item?.button?.toolTip = why
    }

    @objc private func setUp() { openFirstRun() }

    @objc private func changeHotkeys() {
        NotificationCenter.default.post(name: .openPane, object: (lexipeek.SettingsSection.general, 1))
    }

    @objc private func askAccess() { Access.ask() }

    // Rebuilt on every open: hotkey labels and Recents stay current.
    func menuNeedsUpdate(_ menu: NSMenu) {
        menu.removeAllItems()
        if !Selection.trusted {
            let a = NSMenuItem(title: L.t("menu_access"), action: #selector(askAccess), keyEquivalent: "")
            a.target = self
            a.image = NSImage(systemSymbolName: "exclamationmark.triangle.fill", accessibilityDescription: nil)
            menu.addItem(a)
            let why = NSMenuItem(title: L.t("access_off_t"), action: nil, keyEquivalent: "")
            why.isEnabled = false
            menu.addItem(why)
            menu.addItem(.separator())
        }
        if !keysOK {
            let k = NSMenuItem(title: L.t("menu_hotkeys"), action: #selector(changeHotkeys), keyEquivalent: "")
            k.target = self
            k.image = NSImage(systemSymbolName: "exclamationmark.triangle.fill", accessibilityDescription: nil)
            menu.addItem(k)
            let why = NSMenuItem(title: L.t("hk_taken_t"), action: nil, keyEquivalent: "")
            why.isEnabled = false
            menu.addItem(why)
            menu.addItem(.separator())
        }
        if !Access.shared.hasPair {
            let s = NSMenuItem(title: L.t("menu_setup"), action: #selector(setUp), keyEquivalent: "")
            s.target = self
            s.image = NSImage(systemSymbolName: "exclamationmark.triangle.fill", accessibilityDescription: nil)
            menu.addItem(s)
            let why = NSMenuItem(title: L.t("nopack_t"), action: nil, keyEquivalent: "")
            why.isEnabled = false
            menu.addItem(why)
            menu.addItem(.separator())
        }
        // The hotkeys (⌥D, ⌥A) are not repeated here: a click in the menu bar is not how a selection is translated.
        let o = NSMenuItem(title: L.t("menu_open"), action: #selector(showMain), keyEquivalent: "o")
        o.target = self
        menu.addItem(o)
        let recents = NSMenuItem(title: L.t("recents"), action: nil, keyEquivalent: "")
        let sub = NSMenu()
        for (t, meaning) in client.recents() {
            let title = meaning.isEmpty ? t : "\(t) — \(meaning)"
            let i = NSMenuItem(title: String(lexipeek.app.menu_line(std.string(title))), action: #selector(openRecent), keyEquivalent: "")
            i.target = self
            i.representedObject = t
            sub.addItem(i)
        }
        if sub.items.isEmpty { sub.addItem(NSMenuItem(title: L.t("nothing_yet"), action: nil, keyEquivalent: "")) }
        recents.submenu = sub
        menu.addItem(recents)
        menu.addItem(.separator())
        // What is in memory now, and a way to free it.
        let mem = client.memory()
        menu.addItem(NSMenuItem(title: String(mem.line), action: nil, keyEquivalent: ""))
        if mem.held {
            menu.addItem(NSMenuItem(title: String(mem.detail), action: nil, keyEquivalent: ""))
            let u = NSMenuItem(title: String(mem.unload), action: #selector(unload), keyEquivalent: "")
            u.target = self
            menu.addItem(u)
        }
        // Read aloud's voice model, when it is loaded: the same lines and its own Unload.
        let speech = client.engine.speech_memory()
        if speech.held {
            menu.addItem(NSMenuItem(title: String(speech.line), action: nil, keyEquivalent: ""))
            menu.addItem(NSMenuItem(title: String(speech.detail), action: nil, keyEquivalent: ""))
            let u = NSMenuItem(title: String(speech.unload), action: #selector(unloadSpeech), keyEquivalent: "")
            u.target = self
            menu.addItem(u)
        }
        menu.addItem(.separator())
        menu.addItem(NSMenuItem(title: L.t("menu_answer", String(lexipeek.app.language(std.string(prefs.answer)))), action: nil, keyEquivalent: ""))
        menu.addItem(.separator())
        let s = NSMenuItem(title: L.t("settings_more"), action: #selector(showSettings), keyEquivalent: ",")
        s.target = self
        menu.addItem(s)
        let about = NSMenuItem(title: L.t("menu_about"), action: #selector(showAbout), keyEquivalent: "")
        about.target = self
        menu.addItem(about)
        menu.addItem(NSMenuItem(title: L.t("quit"), action: #selector(NSApplication.terminate), keyEquivalent: "q"))
    }
}

extension NSWindow {
    // Shown in the middle of the screen with the cursor (where it already is when it is open).
    func present() {
        if !isVisible, let screen = NSScreen.screens.first(where: { $0.frame.contains(NSEvent.mouseLocation) }) ?? NSScreen.main {
            // A SwiftUI window gets its size on its first layout: measured first, else it grows past the screen's top.
            if !styleMask.contains(.resizable), let v = contentView {
                v.layoutSubtreeIfNeeded()
                let size = v.fittingSize
                if size.width > 0 && size.height > 0 { setContentSize(size) }
            }
            let v = screen.visibleFrame
            setFrameOrigin(NSPoint(x: v.midX - frame.width / 2, y: max(v.minY, min(v.maxY - frame.height, v.midY - frame.height / 2))))
        }
        makeKeyAndOrderFront(nil)
    }
}
