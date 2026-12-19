#pragma once

#include <QtGui/QImage>

namespace Exd::PdfViewer {

class MacPdf final {
public:
	explicit MacPdf(const QString &path);
	~MacPdf();

	[[nodiscard]] int count() const;
	[[nodiscard]] QImage render(int index, int width) const;

private:
	void *_document = nullptr;

};

} // namespace Exd::PdfViewer
