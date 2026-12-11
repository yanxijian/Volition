#ifndef __VOLITION_CLIENT_DOCUMENT_VIEW_H__
#define __VOLITION_CLIENT_DOCUMENT_VIEW_H__

#include <QString>
#include <QWidget>

namespace volition
{
	/// Tri-state load outcome (Volition-internal; never crosses the MPS boundary).
	/// Failed: known failure (missing file, or a sub-threshold read error).
	/// Loaded: content is already in the view (PDF, or a sub-threshold success).
	/// Pending: a >= threshold text/markdown read has started but not finished.
	enum class OpenResult
	{
		Failed,
		Loaded,
		Pending,
	};

	/// One document surface in the Client center pane.
	/// Intra-document sheets (workbook tabs, etc.) live inside a subclass.
	class DocumentView : public QWidget
	{
		Q_OBJECT
	public:
		explicit DocumentView(QWidget* parent = nullptr)
			: QWidget(parent)
		{
		}

		void setDocumentTitle(QString title)
		{
			m_title = std::move(title);
		}
		[[nodiscard]] QString documentTitle() const
		{
			return m_title;
		}
		[[nodiscard]] QString filePath() const
		{
			return m_filePath;
		}
		/// Load path into this view. Default: unsupported (Failed). On Failed the
		/// stable error prefix (not-found: / io:) is written to *error when given.
		virtual OpenResult openPath(const QString& /*path*/, QString* error = nullptr)
		{
			if (error)
			{
				*error = QStringLiteral("io: unsupported document view");
			}
			return OpenResult::Failed;
		}
		/// Persist current content if backed by a path. Default: no-op success.
		virtual bool save()
		{
			return true;
		}
		virtual void showFindBar()
		{
		}
		virtual void activate()
		{
		}
		[[nodiscard]] virtual bool isBlank() const
		{
			return m_filePath.isEmpty();
		}

	signals:
		/// Emitted only for a Pending load, once, when the async read finishes.
		/// Synchronous Failed / Loaded never emit it (avoids completing twice).
		void loadFinished(bool ok, const QString& error);

	protected:
		void setFilePath(QString path)
		{
			m_filePath = std::move(path);
		}

	private:
		QString m_title;
		QString m_filePath;
	};
} // namespace volition

#endif // __VOLITION_CLIENT_DOCUMENT_VIEW_H__
