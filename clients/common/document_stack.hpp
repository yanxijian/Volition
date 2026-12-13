#ifndef __VOLITION_CLIENT_DOCUMENT_STACK_H__
#define __VOLITION_CLIENT_DOCUMENT_STACK_H__

#include "document_view.hpp"

#include <QTabWidget>

#include <functional>
#include <memory>

namespace volition
{
	/// Client center-pane document surface container.
	/// One WorkspaceWindow maps to one document in the UI
	/// (`multiDocumentUiEnabled()`). Worksheet-like surfaces belong inside a
	/// DocumentView.
	class DocumentStack final : public QTabWidget
	{
		Q_OBJECT
	public:
		using DocumentFactory = std::function<DocumentView*(QWidget* parent)>;

		/// When false: hide tab chrome / "+" ; open/new reuse a single view.
		[[nodiscard]] static constexpr bool multiDocumentUiEnabled()
		{
			return false;
		}

		explicit DocumentStack(QWidget* parent = nullptr);

		void setDocumentFactory(DocumentFactory factory);
		void setNameFilters(QString filters);
		DocumentView* addNewDocument(const QString& title = QString());
		/// Open path into the current view (reuse blank when possible; create if
		/// empty). Returns the tri-state outcome; on Failed writes a stable error
		/// prefix (not-found: / io:) to *error. The filename title is published only
		/// for Loaded, or later via documentLoadFinished for a successful Pending.
		OpenResult openDocument(const QString& path, QString* error = nullptr);
		/// Show the Open file dialog (this stack's name filters) and return the
		/// chosen path, or an empty string. Does NOT open the document — the
		/// caller decides whether to hand it to the Host or open it locally.
		QString chooseOpenPath(QWidget* parent = nullptr);
		/// Save the current document (Phase 1b). NoPath: no current view (or an
		/// unnamed document) — nothing was written. IoError already surfaced a
		/// warning box here; Ok clears the view's modified flag.
		SaveResult saveCurrentDocument();
		void showFindBar();
		void activateCurrentDocument();

	signals:
		void documentCountChanged(int count);
		/// Current document label for the Host tab (typically the filename).
		void currentDocumentTitleChanged(const QString& title);
		/// Emitted once for a Pending open when its async load finishes. Synchronous
		/// Loaded / Failed never emit it. The Host-bound Invoke completes from this.
		void documentLoadFinished(bool ok, const QString& error);

	private:
		DocumentFactory m_factory;
		QString m_nameFilters = QStringLiteral("All files (*.*)");
		int m_nextDocIndex = 1;
	};
} // namespace volition

#endif // __VOLITION_CLIENT_DOCUMENT_STACK_H__
