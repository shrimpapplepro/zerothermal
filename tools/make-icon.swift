// Draws assets/zerothermal.png (256x256): a "t" seen through a thermal camera --
// yellow where it is hottest, orange around it, fading into a dark (cold) tile.
//   swift tools/make-icon.swift assets/zerothermal.png
import AppKit
import CoreText

let out = CommandLine.arguments.count > 1 ? CommandLine.arguments[1] : "zerothermal.png"
let size = 256
let rep = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: size, pixelsHigh: size, bitsPerSample: 8,
                           samplesPerPixel: 4, hasAlpha: true, isPlanar: false, colorSpaceName: .deviceRGB,
                           bytesPerRow: 0, bitsPerPixel: 0)!
NSGraphicsContext.saveGraphicsState()
let ns = NSGraphicsContext(bitmapImageRep: rep)!
NSGraphicsContext.current = ns
let ctx = ns.cgContext
func c(_ h: UInt32, _ a: CGFloat = 1) -> CGColor {
    CGColor(srgbRed: CGFloat((h >> 16) & 255) / 255, green: CGFloat((h >> 8) & 255) / 255, blue: CGFloat(h & 255) / 255, alpha: a)
}

// Cold background
let tile = CGPath(roundedRect: CGRect(x: 8, y: 8, width: 240, height: 240), cornerWidth: 52, cornerHeight: 52, transform: nil)
ctx.addPath(tile)
ctx.clip()
let bg = CGGradient(colorsSpace: CGColorSpace(name: CGColorSpace.sRGB), colors: [c(0x1A0E2E), c(0x07050C)] as CFArray, locations: [0, 1])!
ctx.drawLinearGradient(bg, start: CGPoint(x: 0, y: 248), end: CGPoint(x: 0, y: 8), options: [])

// The "t" as a path, centred
var font = CTFontCreateWithName("SF Pro Rounded" as CFString, 200, nil)
if let desc = NSFont.systemFont(ofSize: 200, weight: .heavy).fontDescriptor.withDesign(.rounded),
   let f = NSFont(descriptor: desc, size: 200) {
    font = f as CTFont
}
var ch: [UniChar] = Array("t".utf16)
var glyph = CGGlyph()
CTFontGetGlyphsForCharacters(font, &ch, &glyph, 1)
let gp = CTFontCreatePathForGlyph(font, glyph, nil)!
let gb = gp.boundingBoxOfPath
var move = CGAffineTransform(translationX: 128 - gb.midX, y: 128 - gb.midY)
let tPath = gp.copy(using: &move)!

// Heat bleeding out of the letter: blurred copies, wide and dim to tight and bright.
let blooms: [(CGFloat, UInt32, CGFloat)] = [(56, 0x7A1E6E, 1), (34, 0xC2402A, 1), (16, 0xF07A18, 1)]
for (blur, col, a) in blooms {
    ctx.saveGState()
    ctx.setShadow(offset: .zero, blur: blur, color: c(col, a))
    ctx.addPath(tPath)
    ctx.setFillColor(c(col, a))
    ctx.fillPath()
    ctx.restoreGState()
}

// The letter itself: orange at the rim, yellow towards the centre line.
ctx.saveGState()
ctx.addPath(tPath)
ctx.clip()
ctx.setFillColor(c(0xF5891C))
ctx.fill(CGRect(x: 0, y: 0, width: size, height: size))
ctx.restoreGState()

// A hot core: yellow in the middle, out to the orange rim.
ctx.saveGState()
ctx.addPath(tPath)
ctx.clip()
let hot = CGGradient(colorsSpace: CGColorSpace(name: CGColorSpace.sRGB),
                     colors: [c(0xFFF3A0), c(0xFFD23C), c(0xF5891C, 0)] as CFArray, locations: [0, 0.45, 1])!
ctx.drawRadialGradient(hot, startCenter: CGPoint(x: 128, y: 138), startRadius: 0,
                       endCenter: CGPoint(x: 128, y: 138), endRadius: 92, options: [])
ctx.restoreGState()

NSGraphicsContext.restoreGraphicsState()
try! rep.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: out))
