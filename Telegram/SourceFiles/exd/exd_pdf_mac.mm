#include "exd/exd_pdf_mac.h"

#import <AppKit/AppKit.h>
#import <PDFKit/PDFKit.h>

namespace Exd::PdfViewer {

MacPdf::MacPdf(const QString &path) {
	@autoreleasepool {
		NSString *string = path.toNSString();
		NSURL *url = [NSURL fileURLWithPath:string];
		PDFDocument *document = [[PDFDocument alloc] initWithURL:url];
		_document = static_cast<void*>(document);
	}
}

MacPdf::~MacPdf() {
	if (_document) {
		[static_cast<PDFDocument*>(_document) release];
		_document = nullptr;
	}
}

int MacPdf::count() const {
	if (!_document) {
		return 0;
	}
	PDFDocument *document = static_cast<PDFDocument*>(_document);
	return int([document pageCount]);
}

QImage MacPdf::render(int index, int width) const {
	if (!_document || width <= 0) {
		return QImage();
	}
	@autoreleasepool {
		PDFDocument *document = static_cast<PDFDocument*>(_document);
		PDFPage *page = [document pageAtIndex:NSUInteger(index)];
		if (!page) {
			return QImage();
		}
		const auto bounds = [page boundsForBox:kPDFDisplayBoxCropBox];
		if (bounds.size.width <= 0 || bounds.size.height <= 0) {
			return QImage();
		}
		const auto rotation = [page rotation];
		const auto rotated = (rotation == 90 || rotation == 270);
		const auto sourceWidth = rotated
			? bounds.size.height
			: bounds.size.width;
		const auto sourceHeight = rotated
			? bounds.size.width
			: bounds.size.height;
		const auto height = std::max(
			int(width * sourceHeight / sourceWidth),
			1);
		auto result = QImage(width, height, QImage::Format_ARGB32_Premultiplied);
		result.fill(Qt::white);
		CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
		CGContextRef context = CGBitmapContextCreate(
			result.bits(),
			width,
			height,
			8,
			result.bytesPerLine(),
			space,
			kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Host);
		CGColorSpaceRelease(space);
		if (!context) {
			return QImage();
		}
		CGContextScaleCTM(
			context,
			width / sourceWidth,
			height / sourceHeight);
		[page drawWithBox:kPDFDisplayBoxCropBox toContext:context];
		CGContextRelease(context);
		return result;
	}
}

} // namespace Exd::PdfViewer
