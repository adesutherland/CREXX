// cREXX License (MIT)
// AnsiTerminalView: SwiftUI Canvas renderer for the shared CrexxAnsiTerm cell
// model. Colours arrive resolved (0xRRGGBBAA, INVERSE already applied); this
// view only draws them, batches same-style ASCII runs, renders box-drawing and
// block elements geometrically so lines join between cells, spans wide glyphs
// over two cells, and maps touches to cells.
import SwiftUI
import UIKit
import CrexxMobileCore

extension Color {
    /// 0xRRGGBBAA as produced by crexx_ansi_term.
    init(rgba: UInt32, alphaScale: Double = 1) {
        self.init(.sRGB,
                  red: Double((rgba >> 24) & 0xFF) / 255,
                  green: Double((rgba >> 16) & 0xFF) / 255,
                  blue: Double((rgba >> 8) & 0xFF) / 255,
                  opacity: Double(rgba & 0xFF) / 255 * alphaScale)
    }
}

enum CellAttr {
    static let bold = UInt16(CREXX_ANSI_BOLD)
    static let dim = UInt16(CREXX_ANSI_DIM)
    static let italic = UInt16(CREXX_ANSI_ITALIC)
    static let underline = UInt16(CREXX_ANSI_UNDERLINE)
    static let strike = UInt16(CREXX_ANSI_STRIKE)
    static let hidden = UInt16(CREXX_ANSI_HIDDEN)
    static let wide = UInt16(CREXX_ANSI_WIDE)
    static let wideTrailer = UInt16(CREXX_ANSI_WIDE_TRAILER)
    /// Attributes that change how text in a run is drawn.
    static let textStyle: UInt16 = bold | dim | italic | underline | strike | hidden
}

struct TerminalGrid: Equatable {
    var cols: Int
    var rows: Int
}

/// Cell geometry for the monospaced system font (SF Mono) at a point size.
struct TerminalMetrics {
    let fontSize: CGFloat
    let cellWidth: CGFloat
    let cellHeight: CGFloat
    let lineHeight: CGFloat

    private static var cache: [CGFloat: TerminalMetrics] = [:]

    static func forSize(_ size: CGFloat) -> TerminalMetrics {
        if let cached = cache[size] { return cached }
        let metrics = TerminalMetrics(fontSize: size)
        cache[size] = metrics
        return metrics
    }

    private init(fontSize: CGFloat) {
        self.fontSize = fontSize
        let font = UIFont.monospacedSystemFont(ofSize: fontSize, weight: .regular)
        let advance = ("0" as NSString).size(withAttributes: [.font: font]).width
        cellWidth = max(1, advance)
        lineHeight = font.lineHeight
        cellHeight = ceil(font.lineHeight)
    }

    func grid(for size: CGSize) -> TerminalGrid {
        TerminalGrid(cols: max(1, Int(size.width / cellWidth)),
                     rows: max(1, Int(size.height / cellHeight)))
    }

    func font(bold: Bool, italic: Bool) -> Font {
        let font = Font.system(size: fontSize, weight: bold ? .bold : .regular, design: .monospaced)
        return italic ? font.italic() : font
    }
}

struct AnsiTerminalView: View {
    @ObservedObject var vm: MobileVM
    @Binding var keyboardFocused: Bool

    @AppStorage("terminalFontSize") private var storedFontSize: Double = 0
    @State private var pinchBase: CGFloat?
    @State private var liveFontSize: CGFloat?
    @State private var dragConsumed: CGFloat = 0

    static var defaultFontSize: CGFloat {
        UIDevice.current.userInterfaceIdiom == .pad ? 17 : 13
    }

    private var fontSize: CGFloat {
        if let liveFontSize { return liveFontSize }
        return storedFontSize > 0 ? CGFloat(storedFontSize) : Self.defaultFontSize
    }

    var body: some View {
        GeometryReader { geo in
            let metrics = TerminalMetrics.forSize(fontSize)
            let grid = metrics.grid(for: geo.size)
            let origin = CGPoint(
                x: floor((geo.size.width - CGFloat(grid.cols) * metrics.cellWidth) / 2),
                y: 0)
            let cells = vm.cells
            let info = vm.info
            Canvas(opaque: false, rendersAsynchronously: false) { context, size in
                TerminalRenderer(cells: cells, info: info, metrics: metrics, origin: origin)
                    .draw(in: &context, size: size)
            }
            .contentShape(Rectangle())
            .gesture(SpatialTapGesture().onEnded { value in
                let cell = cellAt(value.location, metrics: metrics, origin: origin, info: info)
                vm.sendTap(col: cell.col, row: cell.row)
                keyboardFocused = true
            })
            .simultaneousGesture(DragGesture(minimumDistance: 8).onChanged { value in
                let pending = value.translation.height - dragConsumed
                let steps = Int(pending / metrics.cellHeight)
                guard steps != 0 else { return }
                dragConsumed += CGFloat(steps) * metrics.cellHeight
                let cell = cellAt(value.startLocation, metrics: metrics, origin: origin, info: info)
                // Finger moving up reveals later lines: wheel down (positive).
                vm.sendWheel(col: cell.col, row: cell.row, dx: 0, dy: -steps)
            }.onEnded { _ in
                dragConsumed = 0
            })
            .simultaneousGesture(MagnificationGesture().onChanged { scale in
                let base = pinchBase ?? fontSize
                pinchBase = base
                liveFontSize = Self.clampFont(base * scale)
            }.onEnded { _ in
                if let liveFontSize { storedFontSize = Double(liveFontSize) }
                liveFontSize = nil
                pinchBase = nil
            })
            .onAppear {
                if geo.size.width >= metrics.cellWidth && geo.size.height >= metrics.cellHeight {
                    vm.applyLayout(cols: grid.cols, rows: grid.rows)
                }
            }
            .onChange(of: geo.size) { newSize in
                let m = TerminalMetrics.forSize(fontSize)
                if newSize.width >= m.cellWidth && newSize.height >= m.cellHeight {
                    let g = m.grid(for: newSize)
                    vm.applyLayout(cols: g.cols, rows: g.rows)
                }
            }
            .onChange(of: fontSize) { newFont in
                let m = TerminalMetrics.forSize(newFont)
                if geo.size.width >= m.cellWidth && geo.size.height >= m.cellHeight {
                    let g = m.grid(for: geo.size)
                    vm.applyLayout(cols: g.cols, rows: g.rows)
                }
            }
            .accessibilityElement()
            .accessibilityLabel("Terminal")
            .accessibilityValue(Self.plainText(cells: cells, info: info))
            .accessibilityAddTraits(.allowsDirectInteraction)
        }
    }

    static func clampFont(_ size: CGFloat) -> CGFloat {
        (min(max(size, 7), 40) * 2).rounded() / 2
    }

    private func cellAt(_ point: CGPoint, metrics: TerminalMetrics, origin: CGPoint,
                        info: CrexxAnsiInfo) -> (col: Int, row: Int) {
        let col = Int(floor((point.x - origin.x) / metrics.cellWidth))
        let row = Int(floor((point.y - origin.y) / metrics.cellHeight))
        return (min(max(col, 0), max(Int(info.cols) - 1, 0)),
                min(max(row, 0), max(Int(info.rows) - 1, 0)))
    }

    static func plainText(cells: [CrexxAnsiCell], info: CrexxAnsiInfo) -> String {
        let cols = Int(info.cols), rows = Int(info.rows)
        guard cols > 0, rows > 0, cells.count >= cols * rows else { return "" }
        var lines: [String] = []
        lines.reserveCapacity(rows)
        for row in 0..<rows {
            var line = String.UnicodeScalarView()
            for col in 0..<cols {
                let cell = cells[row * cols + col]
                if cell.attrs & CellAttr.wideTrailer != 0 { continue }
                line.append(Unicode.Scalar(cell.codepoint == 0 ? 32 : cell.codepoint) ?? " ")
            }
            lines.append(String(line).replacingOccurrences(of: "\\s+$", with: "", options: .regularExpression))
        }
        while let last = lines.last, last.isEmpty { lines.removeLast() }
        return lines.joined(separator: "\n")
    }
}

/// Draws one snapshot. Pure value type so the Canvas closure owns its data.
struct TerminalRenderer {
    let cells: [CrexxAnsiCell]
    let info: CrexxAnsiInfo
    let metrics: TerminalMetrics
    let origin: CGPoint

    private var cols: Int { Int(info.cols) }
    private var rows: Int { Int(info.rows) }

    func draw(in context: inout GraphicsContext, size: CGSize) {
        let defaultBg = info.default_bg == 0 ? 0x000000FF : info.default_bg
        context.fill(Path(CGRect(origin: .zero, size: size)), with: .color(Color(rgba: defaultBg)))
        guard cols > 0, rows > 0, cells.count >= cols * rows else { return }
        for row in 0..<rows {
            drawBackgrounds(row: row, defaultBg: defaultBg, in: &context)
        }
        for row in 0..<rows {
            drawText(row: row, in: &context)
        }
        drawCursor(in: &context)
        if info.view_offset > 0 { drawScrollIndicator(in: &context, size: size) }
    }

    private func cellRect(col: Int, row: Int, span: Int = 1) -> CGRect {
        CGRect(x: origin.x + CGFloat(col) * metrics.cellWidth,
               y: origin.y + CGFloat(row) * metrics.cellHeight,
               width: CGFloat(span) * metrics.cellWidth,
               height: metrics.cellHeight)
    }

    private func drawBackgrounds(row: Int, defaultBg: UInt32, in context: inout GraphicsContext) {
        let base = row * cols
        var col = 0
        while col < cols {
            let bg = cells[base + col].bg
            var end = col + 1
            while end < cols && cells[base + end].bg == bg { end += 1 }
            if bg != defaultBg && (bg & 0xFF) != 0 {
                // Slight overdraw avoids hairline seams between rows/runs.
                let rect = cellRect(col: col, row: row, span: end - col).insetBy(dx: -0.25, dy: -0.25)
                context.fill(Path(rect), with: .color(Color(rgba: bg)))
            }
            col = end
        }
    }

    private func isRunScalar(_ cp: UInt32) -> Bool { cp >= 0x20 && cp < 0x7F }

    private func drawText(row: Int, in context: inout GraphicsContext) {
        let base = row * cols
        var col = 0
        while col < cols {
            let cell = cells[base + col]
            let cp = cell.codepoint
            if cell.attrs & CellAttr.wideTrailer != 0 || cell.attrs & CellAttr.hidden != 0 {
                col += 1
                continue
            }
            if cp == 0 || cp == 0x20 {
                if cell.attrs & (CellAttr.underline | CellAttr.strike) == 0 { col += 1; continue }
            }
            if BoxDrawing.draw(cp, in: cellRect(col: col, row: row), color: fgColor(cell), context: &context) {
                col += 1
                continue
            }
            if isRunScalar(cp) || cp == 0 {
                // Batch same-style ASCII cells into one Text run.
                let style = cell.attrs & CellAttr.textStyle
                var scalars = String.UnicodeScalarView()
                var end = col
                while end < cols {
                    let next = cells[base + end]
                    let ncp = next.codepoint
                    guard (isRunScalar(ncp) || ncp == 0),
                          next.fg == cell.fg,
                          next.attrs & CellAttr.textStyle == style,
                          next.attrs & (CellAttr.wide | CellAttr.wideTrailer) == 0 else { break }
                    scalars.append(Unicode.Scalar(ncp == 0 ? 0x20 : ncp)!)
                    end += 1
                }
                var text = String(scalars)
                if style & (CellAttr.underline | CellAttr.strike) == 0 {
                    while text.hasSuffix(" ") { text.removeLast() }
                }
                if !text.isEmpty {
                    let rect = cellRect(col: col, row: row)
                    let point = CGPoint(x: rect.minX, y: rect.minY + (metrics.cellHeight - metrics.lineHeight) / 2)
                    context.draw(styledText(text, cell: cell), at: point, anchor: .topLeading)
                }
                col = max(end, col + 1)
                continue
            }
            // Any other scalar: draw alone, centred in its 1- or 2-cell span.
            let span = (cell.attrs & CellAttr.wide != 0 && col + 1 < cols) ? 2 : 1
            drawGlyph(cp, cell: cell, rect: cellRect(col: col, row: row, span: span), in: &context)
            col += span
        }
    }

    private func fgColor(_ cell: CrexxAnsiCell) -> Color {
        Color(rgba: cell.fg, alphaScale: cell.attrs & CellAttr.dim != 0 ? 0.55 : 1)
    }

    private func styledText(_ string: String, cell: CrexxAnsiCell, color: Color? = nil) -> Text {
        var text = Text(verbatim: string)
            .font(metrics.font(bold: cell.attrs & CellAttr.bold != 0,
                               italic: cell.attrs & CellAttr.italic != 0))
            .foregroundColor(color ?? fgColor(cell))
        if cell.attrs & CellAttr.underline != 0 { text = text.underline() }
        if cell.attrs & CellAttr.strike != 0 { text = text.strikethrough() }
        return text
    }

    private func drawGlyph(_ cp: UInt32, cell: CrexxAnsiCell, rect: CGRect, color: Color? = nil,
                           in context: inout GraphicsContext) {
        guard let scalar = Unicode.Scalar(cp) else { return }
        let resolved = context.resolve(styledText(String(Character(scalar)), cell: cell, color: color))
        let measured = resolved.measure(in: CGSize(width: CGFloat.greatestFiniteMagnitude,
                                                   height: CGFloat.greatestFiniteMagnitude))
        let center = CGPoint(x: rect.midX, y: rect.midY)
        if measured.width > rect.width + 0.5 {
            var scaled = context
            let factor = rect.width / measured.width
            scaled.translateBy(x: center.x, y: center.y)
            scaled.scaleBy(x: factor, y: factor)
            scaled.draw(resolved, at: .zero, anchor: .center)
        } else {
            context.draw(resolved, at: center, anchor: .center)
        }
    }

    private func drawCursor(in context: inout GraphicsContext) {
        guard info.cursor_visible != 0, info.view_offset == 0 else { return }
        let col = Int(info.cursor_col), row = Int(info.cursor_row)
        guard col >= 0, col < cols, row >= 0, row < rows else { return }
        let cell = cells[row * cols + col]
        let wide = cell.attrs & CellAttr.wide != 0 && col + 1 < cols
        let rect = cellRect(col: col, row: row, span: wide ? 2 : 1)
        let cursorColor = cell.fg == 0 ? info.default_fg : cell.fg
        context.fill(Path(rect), with: .color(Color(rgba: cursorColor, alphaScale: 0.85)))
        let cp = cell.codepoint
        if cp > 0x20 && cell.attrs & CellAttr.hidden == 0 {
            let under = Color(rgba: cell.bg == 0 ? info.default_bg : cell.bg)
            if !BoxDrawing.draw(cp, in: rect, color: under, context: &context) {
                drawGlyph(cp, cell: cell, rect: rect, color: under, in: &context)
            }
        }
    }

    private func drawScrollIndicator(in context: inout GraphicsContext, size: CGSize) {
        let label = Text("↑ \(info.view_offset) / \(info.scrollback_lines)")
            .font(.system(size: 11, weight: .semibold, design: .monospaced))
            .foregroundColor(.black)
        let resolved = context.resolve(label)
        let measured = resolved.measure(in: size)
        let rect = CGRect(x: size.width - measured.width - 14, y: 6,
                          width: measured.width + 8, height: measured.height + 4)
        context.fill(Path(roundedRect: rect, cornerRadius: 5), with: .color(.yellow.opacity(0.85)))
        context.draw(resolved, at: CGPoint(x: rect.midX, y: rect.midY), anchor: .center)
    }
}

/// Geometric rendering of common box-drawing (U+2500 block) and block
/// elements (U+2580 block), so frames join seamlessly across cells.
enum BoxDrawing {
    /// Arm weights: 0 none, 1 light, 2 heavy, 3 double. (left, right, up, down)
    private typealias Arms = (l: UInt8, r: UInt8, u: UInt8, d: UInt8)

    private static let table: [UInt32: Arms] = [
        // light
        0x2500: (1, 1, 0, 0), 0x2502: (0, 0, 1, 1), 0x250C: (0, 1, 0, 1), 0x2510: (1, 0, 0, 1),
        0x2514: (0, 1, 1, 0), 0x2518: (1, 0, 1, 0), 0x251C: (0, 1, 1, 1), 0x2524: (1, 0, 1, 1),
        0x252C: (1, 1, 0, 1), 0x2534: (1, 1, 1, 0), 0x253C: (1, 1, 1, 1),
        0x256D: (0, 1, 0, 1), 0x256E: (1, 0, 0, 1), 0x256F: (1, 0, 1, 0), 0x2570: (0, 1, 1, 0),
        0x2574: (1, 0, 0, 0), 0x2575: (0, 0, 1, 0), 0x2576: (0, 1, 0, 0), 0x2577: (0, 0, 0, 1),
        // heavy
        0x2501: (2, 2, 0, 0), 0x2503: (0, 0, 2, 2), 0x250F: (0, 2, 0, 2), 0x2513: (2, 0, 0, 2),
        0x2517: (0, 2, 2, 0), 0x251B: (2, 0, 2, 0), 0x2523: (0, 2, 2, 2), 0x252B: (2, 0, 2, 2),
        0x2533: (2, 2, 0, 2), 0x253B: (2, 2, 2, 0), 0x254B: (2, 2, 2, 2),
        // double
        0x2550: (3, 3, 0, 0), 0x2551: (0, 0, 3, 3), 0x2554: (0, 3, 0, 3), 0x2557: (3, 0, 0, 3),
        0x255A: (0, 3, 3, 0), 0x255D: (3, 0, 3, 0), 0x2560: (0, 3, 3, 3), 0x2563: (3, 0, 3, 3),
        0x2566: (3, 3, 0, 3), 0x2569: (3, 3, 3, 0), 0x256C: (3, 3, 3, 3),
    ]

    /// Returns false when `cp` is not handled (caller draws the glyph).
    static func draw(_ cp: UInt32, in rect: CGRect, color: Color, context: inout GraphicsContext) -> Bool {
        if cp >= 0x2580 && cp <= 0x259F { return drawBlock(cp, in: rect, color: color, context: &context) }
        guard let arms = table[cp] else { return false }
        let light = max(1, (rect.width * 0.12).rounded())
        let gap = max(1.5, light * 1.25)   // centre-to-line offset for doubles
        let cx = rect.midX, cy = rect.midY
        var path = Path()

        func hline(_ x0: CGFloat, _ x1: CGFloat, _ y: CGFloat, _ w: CGFloat) {
            path.addRect(CGRect(x: min(x0, x1), y: y - w / 2, width: abs(x1 - x0), height: w))
        }
        func vline(_ y0: CGFloat, _ y1: CGFloat, _ x: CGFloat, _ w: CGFloat) {
            path.addRect(CGRect(x: x - w / 2, y: min(y0, y1), width: w, height: abs(y1 - y0)))
        }
        func width(_ weight: UInt8) -> CGFloat { weight == 2 ? light * 2 : light }
        // Single/heavy arms extend past the centre by half the widest
        // crossing line so joints are solid.
        let reachH = max(width(max(arms.u, arms.d)), 0) / 2
        let reachV = max(width(max(arms.l, arms.r)), 0) / 2

        if arms.l == 3 {
            hline(rect.minX, arms.u != 0 ? cx - gap : cx + gap, cy - gap, light)
            hline(rect.minX, arms.d != 0 ? cx - gap : cx + gap, cy + gap, light)
        } else if arms.l != 0 {
            hline(rect.minX, cx + reachH, cy, width(arms.l))
        }
        if arms.r == 3 {
            hline(arms.u != 0 ? cx + gap : cx - gap, rect.maxX, cy - gap, light)
            hline(arms.d != 0 ? cx + gap : cx - gap, rect.maxX, cy + gap, light)
        } else if arms.r != 0 {
            hline(cx - reachH, rect.maxX, cy, width(arms.r))
        }
        if arms.u == 3 {
            vline(rect.minY, arms.l != 0 ? cy - gap : cy + gap, cx - gap, light)
            vline(rect.minY, arms.r != 0 ? cy - gap : cy + gap, cx + gap, light)
        } else if arms.u != 0 {
            vline(rect.minY, cy + reachV, cx, width(arms.u))
        }
        if arms.d == 3 {
            vline(arms.l != 0 ? cy + gap : cy - gap, rect.maxY, cx - gap, light)
            vline(arms.r != 0 ? cy + gap : cy - gap, rect.maxY, cx + gap, light)
        } else if arms.d != 0 {
            vline(cy - reachV, rect.maxY, cx, width(arms.d))
        }
        context.fill(path, with: .color(color))
        return true
    }

    private static func drawBlock(_ cp: UInt32, in rect: CGRect, color: Color,
                                  context: inout GraphicsContext) -> Bool {
        let r = rect.insetBy(dx: -0.25, dy: -0.25)
        var fill: CGRect
        var opacity = 1.0
        switch cp {
        case 0x2580: fill = CGRect(x: r.minX, y: r.minY, width: r.width, height: r.height / 2)
        case 0x2581...0x2588:
            let eighths = CGFloat(cp - 0x2580)
            fill = CGRect(x: r.minX, y: r.maxY - r.height * eighths / 8, width: r.width, height: r.height * eighths / 8)
        case 0x2589...0x258F:
            let eighths = CGFloat(0x2590 - cp)
            fill = CGRect(x: r.minX, y: r.minY, width: r.width * eighths / 8, height: r.height)
        case 0x2590: fill = CGRect(x: r.midX, y: r.minY, width: r.width / 2, height: r.height)
        case 0x2591: fill = r; opacity = 0.25
        case 0x2592: fill = r; opacity = 0.5
        case 0x2593: fill = r; opacity = 0.75
        case 0x2594: fill = CGRect(x: r.minX, y: r.minY, width: r.width, height: r.height / 8)
        case 0x2595: fill = CGRect(x: r.maxX - r.width / 8, y: r.minY, width: r.width / 8, height: r.height)
        default: return false
        }
        context.fill(Path(fill), with: .color(color.opacity(opacity)))
        return true
    }
}
