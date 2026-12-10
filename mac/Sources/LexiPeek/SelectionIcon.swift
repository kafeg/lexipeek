import AppKit
import CxxStdlib
import LexiPeekCore

// The icon at a new selection (an option): after a drag or a double / triple click in another app, the selection is
// read by Accessibility (never Cmd+C) and a small icon appears by the cursor; a click opens the card. Beside it, by
// the setting, the core's line (spec M12): a word's first translation or a phrase's offline translation.
final class SelectionIcon {
    private static let side: CGFloat = 28, maxLine: CGFloat = 320
    private let panel: NSPanel
    private let label = NSTextField(labelWithString: "")
    private var peeker: lexipeek.app.Peeker
    private var polling: Timer?
    private var monitors: [Any] = []
    private var downAt = NSPoint.zero
    private var hide: DispatchWorkItem?
    private var found: Selection.Result?
    private var reading: Task<Void, Never>?
    var open: ((Selection.Result) -> Void)?

    init(client: CoreClient) {
        peeker = lexipeek.app.Peeker.make(client.engine)
        panel = NSPanel(contentRect: NSRect(x: 0, y: 0, width: Self.side, height: Self.side),
                        styleMask: [.nonactivatingPanel, .borderless], backing: .buffered, defer: true)
        panel.level = .popUpMenu
        panel.isOpaque = false
        panel.backgroundColor = .clear
        panel.hasShadow = true
        panel.collectionBehavior = [.canJoinAllSpaces, .fullScreenAuxiliary, .transient]
        let effect = NSVisualEffectView(frame: panel.contentRect(forFrameRect: panel.frame))
        effect.material = .popover
        effect.state = .active
        effect.autoresizingMask = [.width, .height]
        let mask = NSImage(size: NSSize(width: 15, height: 15), flipped: false) { r in
            NSColor.black.setFill()
            NSBezierPath(roundedRect: r, xRadius: 7, yRadius: 7).fill()
            return true
        }
        mask.capInsets = NSEdgeInsets(top: 7, left: 7, bottom: 7, right: 7)
        mask.resizingMode = .stretch
        effect.maskImage = mask
        let glyph = NSImageView(frame: effect.bounds)
        glyph.image = NSImage(named: "MenuBarIcon")
        glyph.imageScaling = .scaleNone
        glyph.autoresizingMask = [.maxXMargin]
        effect.addSubview(glyph)
        label.font = .systemFont(ofSize: NSFont.systemFontSize)
        label.lineBreakMode = .byTruncatingTail
        label.maximumNumberOfLines = 1
        label.isHidden = true
        effect.addSubview(label)
        // The whole frame is the button: the icon and its line open the card.
        let button = NSButton(title: "", target: self, action: #selector(clicked))
        button.isBordered = false
        button.isTransparent = true
        button.frame = effect.bounds
        button.autoresizingMask = [.width, .height]
        button.toolTip = L.t("lookup_service")
        effect.addSubview(button)
        panel.contentView = effect
    }

    func setEnabled(_ on: Bool) {
        monitors.forEach(NSEvent.removeMonitor)
        monitors = []
        close()
        guard on else { return }
        if let m = NSEvent.addGlobalMonitorForEvents(matching: .leftMouseDown, handler: { [weak self] _ in
            self?.downAt = NSEvent.mouseLocation
            self?.close()
        }) { monitors.append(m) }
        // A press on our own windows (the card) does not reach the global monitor: noted here.
        if let m = NSEvent.addLocalMonitorForEvents(matching: .leftMouseDown, handler: { [weak self] e in
            self?.downAt = NSEvent.mouseLocation
            return e
        }) { monitors.append(m) }
        if let m = NSEvent.addGlobalMonitorForEvents(matching: .leftMouseUp, handler: { [weak self] e in self?.mouseUp(e) }) {
            monitors.append(m)
        }
        if let m = NSEvent.addGlobalMonitorForEvents(matching: [.keyDown, .scrollWheel], handler: { [weak self] _ in
            self?.close()
        }) { monitors.append(m) }
    }

    private func mouseUp(_ e: NSEvent) {
        let at = NSEvent.mouseLocation
        // A drag on a window of ours (moving the card) is not a selection in another app; checked at both ends (the card moved by a drag: the system takes its mouse-down, so downAt is an old one).
        if NSApp.windows.contains(where: { $0.isVisible && ($0.frame.contains(downAt) || $0.frame.contains(at)) }) { return }
        let dragged = hypot(at.x - downAt.x, at.y - downAt.y) > 6
        guard dragged || e.clickCount >= 2 else { return }
        let app = NSWorkspace.shared.frontmostApplication
        guard app?.bundleIdentifier != Bundle.main.bundleIdentifier,
              !Prefs.shared.offApps.contains(app?.bundleIdentifier ?? "") else { return }
        reading?.cancel()
        reading = Task { @MainActor in
            try? await Task.sleep(nanoseconds: 60_000_000)  // the app updates its selection after the mouse-up
            guard !Task.isCancelled, let s = await Selection.read(app: app) else { return }
            guard !Task.isCancelled else { return }
            self.show(s, at: at)
        }
    }

    private func show(_ s: Selection.Result, at: NSPoint) {
        found = s
        let p = String(lexipeek.app.ai_provider(std.string()))
        peeker.set_key(std.string(!p.isEmpty && Keychain.has(p) ? Keychain.current : ""))
        peeker.ask(std.string(s.text))
        let v = lexipeek.app.PeekView()
        draw(v, at: NSPoint(x: at.x + 8, y: at.y + 10))
        panel.orderFrontRegardless()
        live(v)
        poll()
    }

    // The icon alone, or with its line: the panel grows to the right, kept on the screen.
    private func draw(_ v: lexipeek.app.PeekView, at: NSPoint? = nil) {
        let text = v.pending ? "…" : String(v.line)
        label.stringValue = text
        label.toolTip = v.pending ? nil : text
        label.textColor = v.pending ? .secondaryLabelColor : .labelColor
        label.isHidden = text.isEmpty
        let fit = label.cell?.cellSize(forBounds: NSRect(x: 0, y: 0, width: CGFloat.greatestFiniteMagnitude, height: Self.side)) ?? .zero
        let width = text.isEmpty ? Self.side : Self.side + min(ceil(fit.width), Self.maxLine) + 8
        var origin = at ?? panel.frame.origin
        if let screen = NSScreen.screens.first(where: { $0.frame.contains(origin) })?.visibleFrame {
            origin = NSPoint(x: max(screen.minX, min(origin.x, screen.maxX - width)), y: min(origin.y, screen.maxY - Self.side))
        }
        panel.setFrame(NSRect(origin: origin, size: NSSize(width: width, height: Self.side)), display: true)
        let h = ceil(fit.height)
        label.frame = NSRect(x: Self.side, y: (Self.side - h) / 2, width: width - Self.side - 8, height: h)
    }

    private func poll() {
        if peeker.poll() {
            let v = peeker.view()
            draw(v)
            live(v)
        }
        if !peeker.busy() {
            polling?.invalidate()
            polling = nil
            return
        }
        guard polling == nil else { return }
        let t = Timer(timeInterval: 0.04, repeats: true) { [weak self] _ in self?.poll() }
        RunLoop.main.add(t, forMode: .common)
        polling = t
    }

    // The core's life of this view: its seconds from now, none while the line runs (spec M12).
    private func live(_ v: lexipeek.app.PeekView) {
        hide?.cancel()
        guard v.life > 0 else { return }
        let h = DispatchWorkItem { [weak self] in self?.close() }
        hide = h
        DispatchQueue.main.asyncAfter(deadline: .now() + Double(v.life), execute: h)
    }

    func close() {
        reading?.cancel()
        hide?.cancel()
        peeker.cancel()
        polling?.invalidate()
        polling = nil
        panel.orderOut(nil)
    }

    // Snapshot mode: the icon for a selection of text, off every screen; then its view once the line is final.
    func snap(_ text: String, pending: Bool, then: @escaping (NSView?) -> Void) {
        found = Selection.Result(text: text, bounds: nil)
        var v = lexipeek.app.PeekView()
        v.pending = pending
        if !pending { peeker.ask(std.string(text)) }
        draw(v, at: Snapshot.away)
        panel.orderFrontRegardless()
        Timer.scheduledTimer(withTimeInterval: 0.05, repeats: true) { [weak self] t in
            guard let self else { return t.invalidate() }
            if !pending {
                if self.peeker.poll() { self.draw(self.peeker.view()) }
                if self.peeker.busy() { return }
            }
            t.invalidate()
            DispatchQueue.main.asyncAfter(deadline: .now() + 0.3) {
                then(self.panel.contentView)
                self.panel.orderOut(nil)
            }
        }
    }

    @objc private func clicked() {
        guard let s = found else { return }
        close()
        open?(s)
    }
}
