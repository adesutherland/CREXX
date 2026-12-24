// cREXX License (MIT)
// TerminalKeyboard: an invisible first-responder UIView implementing UIKeyInput
// so the soft keyboard and hardware keyboards feed the mobile host. Committed
// text goes to crexx_mobile_host_send_text; named keys to send_key; Ctrl-C to
// interrupt. An input accessory bar supplies keys phones lack.
import SwiftUI
import UIKit

struct TerminalKeyboard: UIViewRepresentable {
    let vm: MobileVM
    @Binding var isFocused: Bool

    func makeUIView(context: Context) -> TerminalInputView {
        let view = TerminalInputView()
        view.vm = vm
        view.onFocusChange = { focused in
            DispatchQueue.main.async {
                if isFocused != focused { isFocused = focused }
            }
        }
        return view
    }

    func updateUIView(_ view: TerminalInputView, context: Context) {
        view.vm = vm
        if isFocused && !view.isFirstResponder {
            DispatchQueue.main.async { _ = view.becomeFirstResponder() }
        } else if !isFocused && view.isFirstResponder {
            DispatchQueue.main.async { _ = view.resignFirstResponder() }
        }
    }
}

final class TerminalInputView: UIView, UIKeyInput {
    weak var vm: MobileVM?
    var onFocusChange: ((Bool) -> Void)?

    // MARK: UITextInputTraits — a terminal wants literal keystrokes.
    var autocorrectionType: UITextAutocorrectionType = .no
    var autocapitalizationType: UITextAutocapitalizationType = .none
    var spellCheckingType: UITextSpellCheckingType = .no
    var smartQuotesType: UITextSmartQuotesType = .no
    var smartDashesType: UITextSmartDashesType = .no
    var smartInsertDeleteType: UITextSmartInsertDeleteType = .no
    var keyboardType: UIKeyboardType = .default
    var keyboardAppearance: UIKeyboardAppearance = .dark
    var returnKeyType: UIReturnKeyType = .default
    var enablesReturnKeyAutomatically: Bool = false
    var textContentType: UITextContentType! = nil
    @available(iOS 17.0, *)
    var inlinePredictionType: UITextInlinePredictionType {
        get { .no }
        set { }
    }

    private var repeatTimer: Timer?
    private var repeatKey: UIKeyboardHIDUsage?
    private var repeatName: String?
    private var repeatModifiers: Int32 = 0

    override init(frame: CGRect) {
        super.init(frame: frame)
        backgroundColor = .clear
        isAccessibilityElement = false
    }

    required init?(coder: NSCoder) { fatalError("init(coder:) is not supported") }

    override var canBecomeFirstResponder: Bool { true }

    override func becomeFirstResponder() -> Bool {
        let ok = super.becomeFirstResponder()
        if ok { onFocusChange?(true) }
        return ok
    }

    override func resignFirstResponder() -> Bool {
        let ok = super.resignFirstResponder()
        if ok { onFocusChange?(false); stopRepeat() }
        return ok
    }

    // MARK: UIKeyInput

    var hasText: Bool { true }   // keep deleteBackward flowing

    func insertText(_ text: String) {
        var pending = ""
        func flush() {
            if !pending.isEmpty { vm?.sendText(pending); pending = "" }
        }
        for ch in text {
            switch ch {
            case "\n", "\r", "\r\n": flush(); vm?.sendKey("Enter")
            case "\t": flush(); vm?.sendKey("Tab")
            default: pending.append(ch)
            }
        }
        flush()
    }

    func deleteBackward() { vm?.sendKey("Backspace") }

    // MARK: Paste

    override func canPerformAction(_ action: Selector, withSender sender: Any?) -> Bool {
        action == #selector(paste(_:)) ? UIPasteboard.general.hasStrings : false
    }

    override func paste(_ sender: Any?) {
        if let text = UIPasteboard.general.string { vm?.sendPaste(text) }
    }

    // MARK: Hardware keys
    // Only keys UIKeyInput never delivers as text are handled here; printable
    // keys, Return, Tab and Backspace continue through insertText/deleteBackward.

    private static let namedKeys: [UIKeyboardHIDUsage: String] = [
        .keyboardUpArrow: "Up", .keyboardDownArrow: "Down",
        .keyboardLeftArrow: "Left", .keyboardRightArrow: "Right",
        .keyboardEscape: "Escape", .keyboardHome: "Home", .keyboardEnd: "End",
        .keyboardPageUp: "PageUp", .keyboardPageDown: "PageDown",
        .keyboardDeleteForward: "Delete", .keyboardInsert: "Insert",
        .keyboardF1: "F1", .keyboardF2: "F2", .keyboardF3: "F3", .keyboardF4: "F4",
        .keyboardF5: "F5", .keyboardF6: "F6", .keyboardF7: "F7", .keyboardF8: "F8",
        .keyboardF9: "F9", .keyboardF10: "F10", .keyboardF11: "F11", .keyboardF12: "F12",
    ]

    private static let repeatable: Set<UIKeyboardHIDUsage> = [
        .keyboardUpArrow, .keyboardDownArrow, .keyboardLeftArrow, .keyboardRightArrow,
        .keyboardPageUp, .keyboardPageDown, .keyboardDeleteForward,
    ]

    private static func modifiers(_ flags: UIKeyModifierFlags) -> Int32 {
        var bits: Int32 = 0
        if flags.contains(.shift) { bits |= 1 }
        if flags.contains(.alternate) { bits |= 2 }
        if flags.contains(.control) { bits |= 4 }
        return bits
    }

    override func pressesBegan(_ presses: Set<UIPress>, with event: UIPressesEvent?) {
        var unhandled = Set<UIPress>()
        for press in presses {
            guard let key = press.key, handle(key) else {
                unhandled.insert(press)
                continue
            }
        }
        if !unhandled.isEmpty { super.pressesBegan(unhandled, with: event) }
    }

    override func pressesEnded(_ presses: Set<UIPress>, with event: UIPressesEvent?) {
        if presses.contains(where: { $0.key?.keyCode == repeatKey }) { stopRepeat() }
        super.pressesEnded(presses, with: event)
    }

    override func pressesCancelled(_ presses: Set<UIPress>, with event: UIPressesEvent?) {
        stopRepeat()
        super.pressesCancelled(presses, with: event)
    }

    private func handle(_ key: UIKey) -> Bool {
        let mods = Self.modifiers(key.modifierFlags)
        if key.modifierFlags.contains(.command) { return false }   // leave system shortcuts alone
        if key.modifierFlags.contains(.control) {
            let base = key.charactersIgnoringModifiers.lowercased()
            if base == "c" {
                vm?.interrupt()
                return true
            }
            if base.count == 1, let scalar = base.unicodeScalars.first,
               CharacterSet.lowercaseLetters.contains(scalar) {
                vm?.sendKey(base, modifiers: mods)
                return true
            }
        }
        guard let name = Self.namedKeys[key.keyCode] else { return false }
        vm?.sendKey(name, modifiers: mods)
        if Self.repeatable.contains(key.keyCode) { startRepeat(key.keyCode, name: name, modifiers: mods) }
        return true
    }

    // Selector-based timers fire on the main run loop, keeping input on the
    // main actor.
    private func startRepeat(_ code: UIKeyboardHIDUsage, name: String, modifiers: Int32) {
        stopRepeat()
        repeatKey = code
        repeatName = name
        repeatModifiers = modifiers
        repeatTimer = Timer.scheduledTimer(timeInterval: 0.45, target: self,
                                           selector: #selector(beginRepeating),
                                           userInfo: nil, repeats: false)
    }

    @objc private func beginRepeating() {
        repeatTimer = Timer.scheduledTimer(timeInterval: 0.05, target: self,
                                           selector: #selector(repeatTick),
                                           userInfo: nil, repeats: true)
    }

    @objc private func repeatTick() {
        guard let repeatName else { return stopRepeat() }
        vm?.sendKey(repeatName, modifiers: repeatModifiers)
    }

    private func stopRepeat() {
        repeatTimer?.invalidate()
        repeatTimer = nil
        repeatKey = nil
        repeatName = nil
    }

    // MARK: Accessory bar

    override var inputAccessoryView: UIView? { accessoryBar }

    private lazy var accessoryBar: UIView = makeAccessoryBar()

    private func makeAccessoryBar() -> UIView {
        let bar = UIInputView(frame: CGRect(x: 0, y: 0, width: 320, height: 46), inputViewStyle: .keyboard)
        bar.autoresizingMask = [.flexibleWidth]
        bar.allowsSelfSizing = true

        let scroll = UIScrollView()
        scroll.showsHorizontalScrollIndicator = false
        scroll.translatesAutoresizingMaskIntoConstraints = false
        let stack = UIStackView()
        stack.axis = .horizontal
        stack.spacing = 6
        stack.translatesAutoresizingMaskIntoConstraints = false

        let keys: [(String, String?, () -> Void)] = [
            ("Esc", nil, { [weak self] in self?.vm?.sendKey("Escape") }),
            ("Tab", nil, { [weak self] in self?.vm?.sendKey("Tab") }),
            ("^C", nil, { [weak self] in self?.vm?.interrupt() }),
            ("", "arrow.left", { [weak self] in self?.vm?.sendKey("Left") }),
            ("", "arrow.up", { [weak self] in self?.vm?.sendKey("Up") }),
            ("", "arrow.down", { [weak self] in self?.vm?.sendKey("Down") }),
            ("", "arrow.right", { [weak self] in self?.vm?.sendKey("Right") }),
            ("Home", nil, { [weak self] in self?.vm?.sendKey("Home") }),
            ("End", nil, { [weak self] in self?.vm?.sendKey("End") }),
            ("PgUp", nil, { [weak self] in self?.vm?.sendKey("PageUp") }),
            ("PgDn", nil, { [weak self] in self?.vm?.sendKey("PageDown") }),
            ("", "keyboard.chevron.compact.down", { [weak self] in _ = self?.resignFirstResponder() }),
        ]
        for (title, symbol, action) in keys {
            var config = UIButton.Configuration.gray()
            config.cornerStyle = .medium
            config.contentInsets = NSDirectionalEdgeInsets(top: 6, leading: 10, bottom: 6, trailing: 10)
            if let symbol {
                config.image = UIImage(systemName: symbol)
            } else {
                var attributed = AttributedString(title)
                attributed.font = UIFont.monospacedSystemFont(ofSize: 15, weight: .semibold)
                config.attributedTitle = attributed
            }
            let button = UIButton(configuration: config, primaryAction: UIAction { _ in
                UIDevice.current.playInputClick()
                action()
            })
            button.accessibilityLabel = title.isEmpty ? symbol : title
            stack.addArrangedSubview(button)
        }

        scroll.addSubview(stack)
        bar.addSubview(scroll)
        NSLayoutConstraint.activate([
            scroll.leadingAnchor.constraint(equalTo: bar.safeAreaLayoutGuide.leadingAnchor),
            scroll.trailingAnchor.constraint(equalTo: bar.safeAreaLayoutGuide.trailingAnchor),
            scroll.topAnchor.constraint(equalTo: bar.topAnchor),
            scroll.bottomAnchor.constraint(equalTo: bar.bottomAnchor),
            scroll.heightAnchor.constraint(equalToConstant: 46),
            stack.leadingAnchor.constraint(equalTo: scroll.contentLayoutGuide.leadingAnchor, constant: 8),
            stack.trailingAnchor.constraint(equalTo: scroll.contentLayoutGuide.trailingAnchor, constant: -8),
            stack.topAnchor.constraint(equalTo: scroll.contentLayoutGuide.topAnchor, constant: 5),
            stack.bottomAnchor.constraint(equalTo: scroll.contentLayoutGuide.bottomAnchor, constant: -5),
            stack.heightAnchor.constraint(equalTo: scroll.frameLayoutGuide.heightAnchor, constant: -10),
        ])
        return bar
    }
}

extension TerminalInputView: UIInputViewAudioFeedback {
    var enableInputClicksWhenVisible: Bool { true }
}
