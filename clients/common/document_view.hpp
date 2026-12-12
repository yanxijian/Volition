#ifndef __VOLITION_CLIENT_DOCUMENT_VIEW_H__
#define __VOLITION_CLIENT_DOCUMENT_VIEW_H__

#include <QByteArray>
#include <QString>
#include <QStringConverter>
#include <QWidget>

namespace volition
{
	/// Strict UTF-8 decode for view-side loads (Phase 1c). QString::fromUtf8
	/// silently replaces invalid sequences with U+FFFD; this helper reports
	/// them instead so the caller can fail the open with the existing "io:"
	/// prefix. No encoding detection, no transcoding — invalid input is a
	/// failure, not a different-codepage document.
	[[nodiscard]] inline QString decodeUtf8Strict(const QByteArray& utf8Bytes, bool* ok)
	{
		QStringDecoder decoder(QStringConverter::Utf8);
		const QString text = decoder.decode(utf8Bytes);
		if (ok)
		{
			*ok = !decoder.hasError();
		}
		return text;
	}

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

	/// Save outcome (Phase 1b). NoPath: unnamed document — never reported as
	/// success again; IoError: a known write failure. Ok clears isModified().
	enum class SaveResult
	{
		Ok,
		NoPath,
		IoError,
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
		/// Persist current content if backed by a path. Default: no-op success
		/// (plain placeholder views). Subclasses with content must return
		/// NoPath when filePath() is empty — an unnamed document is never a
		/// successful save (Phase 1b).
		virtual SaveResult save()
		{
			return SaveResult::Ok;
		}
		/// True when the view holds unsaved user edits (Phase 1b). Default
		/// false; set on edit, cleared on a successful save and on a fresh load.
		[[nodiscard]] virtual bool isModified() const
		{
			return false;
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
