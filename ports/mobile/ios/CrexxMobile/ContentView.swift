// cREXX License (MIT)
// Main screen: terminal, toolbar (Open / Stop / Run-Restart / Keyboard),
// .rxbin import, and the DEBUG-only reproducible auto-drive.
import GameController
import SwiftUI
import UniformTypeIdentifiers

extension UTType {
    static let crexxRXBIN = UTType(importedAs: "org.crexx.rxbin", conformingTo: .data)
}

struct ContentView: View {
    @StateObject private var vm = MobileVM()
    @State private var keyboardFocused = false
    @State private var showImporter = false
    @State private var alertMessage: String?
    @State private var didLaunch = false

    var body: some View {
        NavigationStack {
            ZStack {
                backgroundColor.ignoresSafeArea()
                VStack(spacing: 0) {
                    AnsiTerminalView(vm: vm, keyboardFocused: $keyboardFocused)
                        .padding(.horizontal, 2)
                    if case .failed(let message) = vm.runState {
                        failureBanner(message)
                    }
                }
                TerminalKeyboard(vm: vm, isFocused: $keyboardFocused)
                    .frame(width: 1, height: 1)
                    .opacity(0.01)
                    .allowsHitTesting(false)
                    .accessibilityHidden(true)
            }
            .navigationBarTitleDisplayMode(.inline)
            .toolbar { toolbarContent }
            .toolbarBackground(.visible, for: .navigationBar)
            .toolbarBackground(Color(white: 0.08), for: .navigationBar)
            .toolbarColorScheme(.dark, for: .navigationBar)
        }
        .preferredColorScheme(.dark)
        .fileImporter(isPresented: $showImporter,
                      allowedContentTypes: [.crexxRXBIN],
                      allowsMultipleSelection: true) { result in
            switch result {
            case .success(let urls): open(urls)
            case .failure(let error): alertMessage = error.localizedDescription
            }
        }
        .onOpenURL { url in open([url]) }
        .alert("cREXX", isPresented: Binding(get: { alertMessage != nil },
                                            set: { if !$0 { alertMessage = nil } })) {
            Button("OK", role: .cancel) { alertMessage = nil }
        } message: {
            Text(alertMessage ?? "")
        }
        .onAppear(perform: launch)
    }

    private var backgroundColor: Color {
        vm.info.default_bg == 0 ? .black : Color(rgba: vm.info.default_bg)
    }

    private var displayTitle: String {
        vm.title.isEmpty ? "cREXX · \(vm.program.displayName)" : vm.title
    }

    @ToolbarContentBuilder
    private var toolbarContent: some ToolbarContent {
        ToolbarItem(placement: .navigationBarLeading) {
            Button { showImporter = true } label: {
                Label("Open .rxbin", systemImage: "folder")
            }
        }
        ToolbarItem(placement: .principal) {
            VStack(spacing: 0) {
                Text(displayTitle)
                    .font(.subheadline.weight(.semibold))
                    .lineLimit(1)
                    .minimumScaleFactor(0.72)
                Text(stateLine)
                    .font(.caption2)
                    .foregroundColor(stateColor)
                    .lineLimit(1)
                    .minimumScaleFactor(0.8)
            }
            .accessibilityElement(children: .combine)
        }
        ToolbarItemGroup(placement: .navigationBarTrailing) {
            Button { vm.stop() } label: {
                Label("Stop", systemImage: "stop.fill")
            }
            .disabled(!vm.isRunning)
            Button { vm.restart() } label: {
                Label(vm.isRunning ? "Restart" : "Run",
                      systemImage: vm.isRunning ? "arrow.clockwise" : "play.fill")
            }
            Button { keyboardFocused.toggle() } label: {
                Label("Keyboard", systemImage: keyboardFocused ? "keyboard.chevron.compact.down" : "keyboard")
            }
        }
    }

    private var stateLine: String {
        var line = vm.runState.label
        if vm.consoleOpen { line += " · console" }
        if vm.info.cols > 0 { line += " · \(vm.info.cols)×\(vm.info.rows)" }
        return line
    }

    private var stateColor: Color {
        switch vm.runState {
        case .running: return .green
        case .finished(let rc): return rc == 0 ? .secondary : .orange
        case .failed: return .red
        case .idle: return .secondary
        }
    }

    private func failureBanner(_ message: String) -> some View {
        HStack(alignment: .top, spacing: 8) {
            Image(systemName: "exclamationmark.triangle.fill")
            Text(message.isEmpty ? "The program failed to load or run." : message)
                .font(.system(.footnote, design: .monospaced))
                .frame(maxWidth: .infinity, alignment: .leading)
        }
        .foregroundColor(.white)
        .padding(10)
        .background(Color.red.opacity(0.75))
    }

    private func launch() {
        guard !didLaunch else { return }
        didLaunch = true
        vm.load(.showcase)
        #if DEBUG
        if AutoDrive.enabled {
            Task { await AutoDrive.run(vm) }
            return
        }
        #endif
        // With a hardware keyboard attached, take focus so keys work at once.
        if GCKeyboard.coalesced != nil { keyboardFocused = true }
    }

    private func open(_ urls: [URL]) {
        guard !urls.isEmpty else { return }
        var images: [Data] = []
        for url in urls {
            let scoped = url.startAccessingSecurityScopedResource()
            defer { if scoped { url.stopAccessingSecurityScopedResource() } }
            do {
                images.append(try Data(contentsOf: url))
            } catch {
                alertMessage = "Cannot read \(url.lastPathComponent): \(error.localizedDescription)"
                return
            }
        }
        let name = urls[0].deletingPathExtension().lastPathComponent
        vm.load(.modules(name: name, images: images))
    }
}

#if DEBUG
/// `-CrexxAutoDrive`: reproducible showcase run through the same input API a
/// user drives: name + Enter, Decimal tap, Quit tap. Stage markers are printed
/// (CREXX_AUTODRIVE|stage=...) and each stage is held so screenshots can be taken.
enum AutoDrive {
    static var enabled: Bool { ProcessInfo.processInfo.arguments.contains("-CrexxAutoDrive") }

    private static var holdSeconds: Double {
        let args = ProcessInfo.processInfo.arguments
        if let i = args.firstIndex(of: "-CrexxAutoDriveHold"), i + 1 < args.count,
           let value = Double(args[i + 1]) { return value }
        return 4
    }

    private static func log(_ message: String) {
        print("CREXX_AUTODRIVE|\(message)")
        fflush(stdout)
        NSLog("CREXX_AUTODRIVE|%@", message)
    }

    private static func sleep(_ seconds: Double) async {
        try? await Task.sleep(nanoseconds: UInt64(seconds * 1_000_000_000))
    }

    @MainActor
    private static func waitFor(_ timeout: Double, _ condition: () -> Bool) async -> Bool {
        let deadline = Date().addingTimeInterval(timeout)
        while Date() < deadline {
            if condition() { return true }
            await sleep(0.1)
        }
        return condition()
    }

    @MainActor
    private static func dump(_ vm: MobileVM, _ stage: String) {
        for (i, line) in vm.screenText().split(separator: "\n", omittingEmptySubsequences: false).enumerated()
        where !line.isEmpty {
            log("screen=\(stage)|\(i)|\(line)")
        }
    }

    @MainActor
    static func run(_ vm: MobileVM) async {
        let hold = holdSeconds
        log("start|version=\(MobileVM.version)")
        guard await waitFor(30, { vm.screenText().contains("Type your name") }) else {
            log("timeout=prompt"); dump(vm, "timeout"); return
        }
        dump(vm, "selftests")
        log("stage=selftests|grid=\(vm.info.cols)x\(vm.info.rows)")
        await sleep(hold)

        vm.sendText("Adrian")
        await sleep(0.4)
        vm.sendKey("Enter")
        guard await waitFor(15, { vm.consoleOpen && vm.screenText().contains("Decimal") }) else {
            log("timeout=console"); dump(vm, "timeout"); return
        }
        await sleep(0.5)
        dump(vm, "console")
        log("stage=console")
        await sleep(hold)

        vm.sendTap(col: 16, row: 13)   // " Decimal " occupies cols 12-20 on row 13
        guard await waitFor(10, { vm.screenText().contains("e =") }) else {
            log("timeout=decimal"); dump(vm, "timeout"); return
        }
        await sleep(0.3)
        dump(vm, "decimal")
        log("stage=decimal")
        await sleep(hold)

        vm.sendTap(col: 27, row: 13)   // " Quit " occupies cols 25-30 on row 13
        guard await waitFor(10, { if case .finished = vm.runState { return true } else { return false } }) else {
            log("timeout=finished"); dump(vm, "timeout"); return
        }
        await sleep(0.3)
        dump(vm, "finished")
        if case .finished(let rc) = vm.runState { log("stage=finished|rc=\(rc)") }
    }
}
#endif
