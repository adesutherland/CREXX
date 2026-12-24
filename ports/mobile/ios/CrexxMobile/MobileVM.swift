// cREXX License (MIT)
// MobileVM: SwiftUI-facing wrapper of the C mobile host (crexx_mobile_host.h).
//
// The VM runs on the host's own pthread. This class only calls the C API
// (create/add/start/input/resize/snapshot/reset/destroy), all from the main
// thread, and polls crexx_mobile_host_generation() from a CADisplayLink; it
// never enters the VM directly.
import Foundation
import QuartzCore
import UIKit
import CrexxMobileCore

@MainActor
final class MobileVM: ObservableObject {
    enum Program: Equatable {
        case showcase
        case modules(name: String, images: [Data])

        var displayName: String {
            switch self {
            case .showcase: return "showcase"
            case .modules(let name, _): return name
            }
        }
    }

    enum RunState: Equatable {
        case idle, running, finished(Int32), failed(String)

        var label: String {
            switch self {
            case .idle: return "Idle"
            case .running: return "Running"
            case .finished(let rc): return "Finished rc=\(rc)"
            case .failed: return "Failed"
            }
        }
    }

    /// Visible cells, row-major, `info.cols * info.rows` entries.
    @Published private(set) var cells: [CrexxAnsiCell] = []
    @Published private(set) var info = CrexxAnsiInfo()
    @Published private(set) var runState: RunState = .idle
    @Published private(set) var title = ""
    @Published private(set) var consoleOpen = false
    @Published private(set) var program: Program = .showcase

    var isRunning: Bool { runState == .running }

    private var host: OpaquePointer?
    private var cols: Int32 = 48
    private var rows: Int32 = 24
    private var buffer: [CrexxAnsiCell] = []
    private var lastGeneration: UInt64 = .max
    private var lastStateCode = -1
    private var lastBell: UInt32 = 0
    private var displayLink: CADisplayLink?
    private var pendingRestart = false
    private var pendingInitialStart = false
    private var hasLayout = false
    private var stopRequestedAt: CFTimeInterval = 0
    private var arguments: [String] = []
    private let haptics = UINotificationFeedbackGenerator()

    init() {
        host = crexx_mobile_host_create(cols, rows)
        let link = CADisplayLink(target: DisplayLinkProxy(self), selector: #selector(DisplayLinkProxy.tick))
        link.preferredFrameRateRange = CAFrameRateRange(minimum: 30, maximum: 60, preferred: 60)
        link.add(to: .main, forMode: .common)
        displayLink = link
    }

    deinit {
        displayLink?.invalidate()
        if let host { _ = crexx_mobile_host_destroy(host, 2000) }
    }

    static var version: String { String(cString: crexx_mobile_version()) }

    // MARK: Lifecycle

    /// Select what the next run executes; starts once terminal layout is known,
    /// or restarts immediately if already laid out.
    func load(_ program: Program, arguments: [String] = []) {
        self.program = program
        self.arguments = arguments
        if hasLayout {
            pendingInitialStart = false
            restart()
        } else {
            pendingInitialStart = true
        }
    }

    /// Start the current program (from IDLE, FINISHED or FAILED), or schedule
    /// a restart after stopping a running one.
    func restart() {
        guard let host else { return }
        if Int(crexx_mobile_host_state(host)) == Int(CREXX_MOBILE_RUNNING) {
            pendingRestart = true
            stop()
            return
        }
        startNow()
    }

    func stop() {
        guard let host else { return }
        stopRequestedAt = CACurrentMediaTime()
        crexx_mobile_host_interrupt(host)
    }

    private func startNow() {
        guard let host else { return }
        pendingRestart = false
        if Int(crexx_mobile_host_state(host)) != Int(CREXX_MOBILE_IDLE) {
            _ = crexx_mobile_host_reset(host)
        }
        var ok = true
        switch program {
        case .showcase:
            ok = crexx_mobile_host_add_demo(host) == 0
        case .modules(_, let images):
            for image in images where ok {
                ok = image.withUnsafeBytes { raw in
                    crexx_mobile_host_add_module(host, raw.baseAddress, raw.count) == 0
                }
            }
        }
        if !ok {
            runState = .failed("Could not add the RXBIN image(s)")
            return
        }
        let rc: Int32
        if arguments.isEmpty {
            rc = crexx_mobile_host_start(host, 0, nil)
        } else {
            let cStrings = arguments.map { strdup($0) }
            defer { cStrings.forEach { free($0) } }
            var pointers: [UnsafePointer<CChar>?] = cStrings.map { UnsafePointer($0) }
            rc = pointers.withUnsafeMutableBufferPointer { buf in
                crexx_mobile_host_start(host, Int32(buf.count), buf.baseAddress)
            }
        }
        if rc != 0 { runState = .failed("crexx_mobile_host_start failed") }
        lastGeneration = .max
        poll()
    }

    /// Replace a wedged host (a tight loop that never reaches a safe point).
    /// crexx_mobile_host_destroy leaks the old host deliberately if its VM
    /// thread is still alive.
    private func replaceHost() {
        if let host { _ = crexx_mobile_host_destroy(host, 0) }
        host = crexx_mobile_host_create(cols, rows)
        lastBell = 0
        startNow()
    }

    // MARK: Input

    func sendText(_ text: String) {
        guard let host, !text.isEmpty else { return }
        text.withCString { crexx_mobile_host_send_text(host, $0) }
    }

    func sendPaste(_ text: String) {
        guard let host else { return }
        text.withCString { crexx_mobile_host_send_paste(host, $0) }
    }

    func sendKey(_ name: String, modifiers: Int32 = 0) {
        guard let host else { return }
        name.withCString { crexx_mobile_host_send_key(host, $0, modifiers) }
    }

    func sendTap(col: Int, row: Int) {
        guard let host else { return }
        crexx_mobile_host_send_tap(host, Int32(col), Int32(row))
    }

    /// Wheel in cell units (positive = down). Outside rxconsole the host maps
    /// it to scrollback.
    func sendWheel(col: Int, row: Int, dx: Int, dy: Int) {
        guard let host, dx != 0 || dy != 0 else { return }
        crexx_mobile_host_send_wheel(host, Int32(col), Int32(row), Int32(dx), Int32(dy))
    }

    func interrupt() {
        guard let host else { return }
        crexx_mobile_host_interrupt(host)
    }

    func applyLayout(cols newCols: Int, rows newRows: Int) {
        hasLayout = true
        resize(cols: newCols, rows: newRows)
        if pendingInitialStart {
            pendingInitialStart = false
            restart()
        }
    }

    func resize(cols newCols: Int, rows newRows: Int) {
        let c = Int32(max(1, min(newCols, 1024)))
        let r = Int32(max(1, min(newRows, 1024)))
        guard c != cols || r != rows else { return }
        cols = c
        rows = r
        if let host { crexx_mobile_host_resize(host, c, r) }
        poll()
    }

    func rowText(_ row: Int) -> String {
        guard let host else { return "" }
        var out = [CChar](repeating: 0, count: 4096)
        let n = crexx_mobile_host_row_text(host, Int32(row), &out, out.count)
        return n > 0 ? String(cString: out) : ""
    }

    func screenText() -> String {
        (0..<Int(info.rows)).map(rowText).joined(separator: "\n")
    }

    // MARK: Polling

    fileprivate func poll() {
        guard let host else { return }
        let state = Int(crexx_mobile_host_state(host))
        let generation = crexx_mobile_host_generation(host)
        if generation != lastGeneration || state != lastStateCode {
            lastGeneration = generation
            snapshot(host)
            updateState(host, code: state)
            consoleOpen = crexx_mobile_host_console_open(host) != 0
        }
        if pendingRestart {
            if state != Int(CREXX_MOBILE_RUNNING) {
                startNow()
            } else if CACurrentMediaTime() - stopRequestedAt > 2.5 {
                replaceHost()
            }
        }
    }

    private func snapshot(_ host: OpaquePointer) {
        var newInfo = CrexxAnsiInfo()
        var count = buffer.withUnsafeMutableBufferPointer { buf in
            crexx_mobile_host_snapshot(host, buf.baseAddress, buf.count, &newInfo)
        }
        if count < 0 || buffer.count < Int(newInfo.cols) * Int(newInfo.rows) {
            buffer = Array(repeating: CrexxAnsiCell(), count: max(1, Int(newInfo.cols) * Int(newInfo.rows)))
            count = buffer.withUnsafeMutableBufferPointer { buf in
                crexx_mobile_host_snapshot(host, buf.baseAddress, buf.count, &newInfo)
            }
        }
        guard count >= 0 else { return }
        cells = Array(buffer.prefix(Int(count)))
        info = newInfo
        let newTitle = withUnsafeBytes(of: newInfo.title) { raw -> String in
            let bytes = raw.bindMemory(to: UInt8.self)
            let end = bytes.firstIndex(of: 0) ?? bytes.count
            return String(decoding: bytes[..<end], as: UTF8.self)
        }
        if newTitle != title { title = newTitle }
        if newInfo.bell_count != lastBell {
            if newInfo.bell_count > lastBell { haptics.notificationOccurred(.warning) }
            lastBell = newInfo.bell_count
        }
    }

    private func updateState(_ host: OpaquePointer, code: Int) {
        lastStateCode = code
        let next: RunState
        switch code {
        case Int(CREXX_MOBILE_RUNNING): next = .running
        case Int(CREXX_MOBILE_FINISHED): next = .finished(crexx_mobile_host_exit_code(host))
        case Int(CREXX_MOBILE_FAILED):
            var text = [CChar](repeating: 0, count: 1024)
            _ = crexx_mobile_host_error(host, &text, text.count)
            next = .failed(String(cString: text))
        default: next = .idle
        }
        if next != runState { runState = next }
    }
}

/// Breaks the CADisplayLink -> target retain cycle.
private final class DisplayLinkProxy: NSObject {
    weak var vm: MobileVM?
    init(_ vm: MobileVM) { self.vm = vm }
    @MainActor @objc func tick() { vm?.poll() }
}
