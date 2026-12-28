// Dibuja el icono: swift icon.swift SALIDA.iconset && iconutil -c icns SALIDA.iconset -o Akaname.icns
import AppKit

let lights: [(CGFloat, CGFloat, CGFloat)] = [(255, 77, 109), (255, 165, 49), (61, 220, 132), (34, 200, 230), (77, 125, 255), (180, 92, 255)]
func light(_ t: CGFloat) -> NSColor {
    let x = (t - floor(t)) * 6, i = min(Int(x), 5), k = x - CGFloat(i), a = lights[i], b = lights[(i + 1) % 6]
    return NSColor(srgbRed: (a.0 + (b.0 - a.0) * k) / 255, green: (a.1 + (b.1 - a.1) * k) / 255, blue: (a.2 + (b.2 - a.2) * k) / 255, alpha: 1)
}
func gray(_ v: CGFloat) -> NSColor { NSColor(srgbRed: v, green: v, blue: v * 1.02, alpha: 1) }

func draw(_ size: Int) -> Data {
    let rep = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: size, pixelsHigh: size, bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false, colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0)!
    NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: rep)
    let t = NSAffineTransform()
    t.translateX(by: 0, yBy: CGFloat(size)); t.scaleX(by: CGFloat(size) / 1024, yBy: -CGFloat(size) / 1024); t.concat()
    func box(_ x: CGFloat, _ y: CGFloat, _ w: CGFloat, _ h: CGFloat, _ r: CGFloat, _ c: NSColor) { c.setFill(); NSBezierPath(roundedRect: NSRect(x: x, y: y, width: w, height: h), xRadius: r, yRadius: r).fill() }
    func dot(_ x: CGFloat, _ y: CGFloat, _ r: CGFloat, _ c: NSColor) { box(x - r, y - r, 2 * r, 2 * r, r, c) }
    box(100, 100, 824, 824, 186, gray(0.2)); box(104, 104, 816, 816, 182, gray(0.035))
    // El mismo personaje de `creature` en widgets.blood, quieto y con la lengua más corta.
    let k: CGFloat = 3.9, ox: CGFloat = 424, oy: CGFloat = 160
    func at(_ x: CGFloat, _ y: CGFloat) -> NSPoint { NSPoint(x: ox + x * k, y: oy + y * k) }
    func hex(_ c: Int, _ a: CGFloat = 1) -> NSColor { NSColor(srgbRed: CGFloat(c >> 16) / 255, green: CGFloat(c >> 8 & 255) / 255, blue: CGFloat(c & 255) / 255, alpha: a) }
    func stroke(_ w: CGFloat, _ c: NSColor, _ make: (NSBezierPath) -> Void) { let p = NSBezierPath(); p.lineWidth = w * k; p.lineCapStyle = .round; make(p); c.setStroke(); p.stroke() }
    func line(_ a: NSPoint, _ b: NSPoint, _ w: CGFloat, _ c: NSColor) { stroke(w, c) { $0.move(to: a); $0.line(to: b) } }
    func quad(_ a: NSPoint, _ q: NSPoint, _ b: NSPoint, _ w: CGFloat, _ c: NSColor) {
        stroke(w, c) { $0.move(to: a); $0.curve(to: b, controlPoint1: NSPoint(x: a.x + (q.x - a.x) * 2 / 3, y: a.y + (q.y - a.y) * 2 / 3), controlPoint2: NSPoint(x: b.x + (q.x - b.x) * 2 / 3, y: b.y + (q.y - b.y) * 2 / 3)) }
    }
    NSBezierPath(roundedRect: NSRect(x: 104, y: 104, width: 816, height: 816), xRadius: 182, yRadius: 182).addClip()
    let glow = hex(0xf6f6f8)
    for (more, color): (CGFloat, NSColor) in [(2, hex(0x5c5c66)), (0, hex(0x26262c))] {
        for s: CGFloat in [-1, 1] { line(at(s * 24, 136), at(s * 28, 145), 15 + more, color) }
        for t: CGFloat in [-1, 0, 1] { quad(at(t * 7, 54), at(t * 9 - 2, 34), at(8 + t * 17, 27 + 7 * abs(t)), 8 + more, color) }
        line(at(-17, 93), at(17, 93), 94 + more, color)
    }
    line(at(-32, 74), at(-19, 84), 6.5, glow)
    line(at(-19, 84), at(-32, 94), 6.5, glow)
    line(at(17, 93), at(34, 93), 6.5, glow)
    quad(at(-9, 109), at(3, 117), at(15, 109), 4.5, glow)
    func tongue(_ u: CGFloat) -> NSPoint {
        let l = 1 - min(u * 1.7, 1)
        return at(3 + 98 * (0.25 * u + 0.75 * u * u * (3 - 2 * u)), 113 + 40 * (1 - l * l * l * l) + sin(u * 7.5 - 1.6) * 7 * u)
    }
    for i in 0..<90 { let u = CGFloat(i) / 90; line(tongue(u), tongue(u + 1 / 90), 13 - 2 * u, light(u * 0.86)) }
    return rep.representation(using: .png, properties: [:])!
}

let out = CommandLine.arguments[1]
try FileManager.default.createDirectory(atPath: out, withIntermediateDirectories: true)
for n in [16, 32, 128, 256, 512] {
    try draw(n).write(to: URL(fileURLWithPath: "\(out)/icon_\(n)x\(n).png"))
    try draw(n * 2).write(to: URL(fileURLWithPath: "\(out)/icon_\(n)x\(n)@2x.png"))
}
