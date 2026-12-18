// Draws assets/zerothermal.png (256x256): a dark tile with an iron-palette heat blob and a crosshair.
//   swift tools/make-icon.swift assets/zerothermal.png
import AppKit

let out = CommandLine.arguments.count > 1 ? CommandLine.arguments[1] : "zerothermal.png"
let rep = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: 256, pixelsHigh: 256, bitsPerSample: 8,
                           samplesPerPixel: 4, hasAlpha: true, isPlanar: false, colorSpaceName: .deviceRGB,
                           bytesPerRow: 0, bitsPerPixel: 0)!
NSGraphicsContext.saveGraphicsState()
NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: rep)
func c(_ h: UInt32, _ a: CGFloat = 1) -> NSColor {
    NSColor(srgbRed: CGFloat((h >> 16) & 255) / 255, green: CGFloat((h >> 8) & 255) / 255, blue: CGFloat(h & 255) / 255, alpha: a)
}
let tile = NSBezierPath(roundedRect: NSRect(x: 8, y: 8, width: 240, height: 240), xRadius: 52, yRadius: 52)
c(0x12083A).setFill()
tile.fill()
tile.addClip()
let iron = NSGradient(colors: [c(0xFFFFFF), c(0xFBD23F), c(0xF4901A), c(0xDB4C3E), c(0xA3238C), c(0x5B0F8C), c(0x12083A, 0)],
                      atLocations: [0, 0.12, 0.28, 0.45, 0.62, 0.8, 1], colorSpace: .sRGB)!
iron.draw(fromCenter: NSPoint(x: 118, y: 120), radius: 0, toCenter: NSPoint(x: 128, y: 128), radius: 118, options: [])
// depth dots along the bottom, a hint of the 3D sensor
for i in 0..<9 {
    for j in 0..<3 {
        c(0x6FB6FF, 0.25 + 0.2 * CGFloat(j)).setFill()
        let x = 36 + CGFloat(i) * 23, y = 30 + CGFloat(j) * 12
        NSBezierPath(ovalIn: NSRect(x: x, y: y, width: 6, height: 6)).fill()
    }
}
c(0xFFFFFF, 0.95).setStroke()
let ch = NSBezierPath()
ch.lineWidth = 9
ch.lineCapStyle = .round
for (a, b) in [((128, 168), (128, 146)), ((128, 110), (128, 88)), ((88, 128), (110, 128)), ((146, 128), (168, 128))] {
    ch.move(to: NSPoint(x: a.0, y: a.1))
    ch.line(to: NSPoint(x: b.0, y: b.1))
}
ch.stroke()
NSGraphicsContext.restoreGraphicsState()
try! rep.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: out))
