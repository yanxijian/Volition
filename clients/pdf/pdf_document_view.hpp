#ifndef __VOLITION_PDF_LIB_PDF_DOCUMENT_VIEW_H__
#define __VOLITION_PDF_LIB_PDF_DOCUMENT_VIEW_H__

#include "document_view.hpp"

#include <QLabel>
#include <QScrollArea>
#include <QStringList>
#include <QToolBar>

namespace volition
{
	/// In-process PDF viewer (pdfium linked into volition_pdf.dll; shared AbseilPin).
	class PdfDocumentView final : public DocumentView
	{
		Q_OBJECT
	public:
		explicit PdfDocumentView(QWidget* parent = nullptr);
		~PdfDocumentView() override;

		OpenResult openPath(const QString& path, QString* error = nullptr) override;
		[[nodiscard]] bool isBlank() const override;

	private slots:
		void goPrevPage();
		void goNextPage();
		void zoomIn();
		void zoomOut();

	private:
		bool queryPageCount();
		void closeDocument();
		void renderCurrentPage();
		void updateStatus();

		QLabel* m_pageLabel = nullptr;
		QLabel* m_status = nullptr;
		QScrollArea* m_scroll = nullptr;
		void* m_doc = nullptr; // FPDF_DOCUMENT
		int m_pageCount = 0;
		int m_pageIndex = 0;
		double m_zoom = 1.25;

#if defined(VOLITION_PDF_OOP_RENDER)
		[[nodiscard]] QString renderExePath() const;
		QByteArray runRenderHelper(const QStringList& args, int timeoutMs, const QString& failStatus);
#endif
	};
} // namespace volition

#endif // __VOLITION_PDF_LIB_PDF_DOCUMENT_VIEW_H__
