// Encode a reviewed 1024 x 768 guest window as a 16-bit QuickDraw preview.
// No desktop or menu-bar pixels belong in the delivered preview set.
import Foundation
import CoreGraphics
import ImageIO

let names = CommandLine.arguments
guard names.count == 7, let x = Int(names[2]), let y = Int(names[3]),
      let width = Int(names[4]), let height = Int(names[5]),
      x >= 0, y >= 20, width > 0, height > 0,
      x + width <= 1024, y + height <= 768,
      let source = CGImageSourceCreateWithURL(URL(fileURLWithPath:names[1]) as CFURL, nil),
      let image = CGImageSourceCreateImageAtIndex(source, 0, nil),
      image.width == 1024, image.height == 768,
      let window = image.cropping(to:CGRect(x:x,y:y,width:width,height:height))
else { fatalError("Pass input.png left top width height output.s16") }
let w = 360, h = 216
let canvas = CGContext(data:nil, width:w, height:h, bitsPerComponent:8, bytesPerRow:w*4,
    space:CGColorSpaceCreateDeviceRGB(), bitmapInfo:CGImageAlphaInfo.noneSkipLast.rawValue |
    CGBitmapInfo.byteOrder32Big.rawValue)!
canvas.setFillColor(red:0.87, green:0.89, blue:0.91, alpha:1)
canvas.fill(CGRect(x:0,y:0,width:w,height:h))
let scale = min(Double(w)/Double(width),Double(h)/Double(height))
let a = Int(Double(width)*scale), b = Int(Double(height)*scale)
canvas.interpolationQuality = .high
canvas.draw(window,in:CGRect(x:(w-a)/2,y:(h-b)/2,width:a,height:b))
let rgb = canvas.data!.assumingMemoryBound(to:UInt8.self)
var result = Data()
for i in stride(from:0,to:w*h*4,by:4) {
    let r = UInt16(rgb[i] >> 3), g = UInt16(rgb[i+1] >> 3), b = UInt16(rgb[i+2] >> 3)
    let word = r << 10 | g << 5 | b
    result.append(UInt8(word >> 8))
    result.append(UInt8(word & 255))
}
try result.write(to:URL(fileURLWithPath:names[6]),options:.atomic)
