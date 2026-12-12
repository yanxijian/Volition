#include "markdown_document_view.hpp"

#include "async_file_loader.hpp"

#include <QFile>
#include <QFileInfo>
#include <QTimer>
#include <QVBoxLayout>

#include <md4c-html.h>
#include <string>

namespace volition
{
	namespace
	{
		void md4cAppend(const MD_CHAR* text, MD_SIZE size, void* userdata)
		{
			auto* out = static_cast<std::string*>(userdata);
			out->append(text, size);
		}

		QString markdownToHtml(const QString& markdown)
		{
			const QByteArray utf8 = markdown.toUtf8();
			std::string html;
			const int rc = md_html(utf8.constData(), static_cast<MD_SIZE>(utf8.size()), md4cAppend, &html, MD_DIALECT_GITHUB, 0);
			if (rc != 0)
			{
				return QStringLiteral("<pre>Markdown parse error</pre>");
			}
			return QString::fromUtf8(html.data(), static_cast<int>(html.size()));
		}
	} // namespace

	MarkdownDocumentView::MarkdownDocumentView(QWidget* parent)
		: DocumentView(parent)
	{
		auto* lay = new QVBoxLayout(this);
		lay->setContentsMargins(0, 0, 0, 0);
		auto* split = new QSplitter(Qt::Horizontal, this);
		m_editor = new QPlainTextEdit(split);
		m_editor->setPlaceholderText(tr("Markdown…"));
		m_editor->setLineWrapMode(QPlainTextEdit::WidgetWidth);
		m_preview = new QTextBrowser(split);
		m_preview->setOpenExternalLinks(true);
		split->addWidget(m_editor);
		split->addWidget(m_preview);
		split->setStretchFactor(0, 1);
		split->setStretchFactor(1, 1);
		lay->addWidget(split);

		m_previewTimer = new QTimer(this);
		m_previewTimer->setSingleShot(true);
		m_previewTimer->setInterval(280);
		connect(m_previewTimer, &QTimer::timeout, this, &MarkdownDocumentView::refreshPreviewNow);

		// Phase 1b dirty tracking: user edits only (programmatic setPlainText is
		// wrapped with the guard flag).
		connect(m_editor, &QPlainTextEdit::textChanged, this,
				[this]()
				{
					if (!m_programmaticText)
					{
						m_modified = true;
					}
					schedulePreviewRefresh();
				});

		m_loader = new AsyncFileLoader(this);
		connect(m_loader, &AsyncFileLoader::finished, this,
				[this](const QString& path, const QByteArray& utf8Bytes, const QString& error)
				{
					// Phase 1c: detect invalid UTF-8 instead of letting
					// fromUtf8 replace it silently; it maps onto the
					// existing "io:" failure prefix.
					bool utf8Ok = true;
					const QString text = decodeUtf8Strict(utf8Bytes, &utf8Ok);
					const bool ok = error.isEmpty() && utf8Ok;
					m_loading = false;
					m_programmaticText = true;
					if (!ok)
					{
						setFilePath({});
						m_lastLoadError = error.isEmpty() ? QStringLiteral("invalid UTF-8") : error;
						m_editor->setPlainText(tr("Failed to open: %1").arg(m_lastLoadError));
					}
					else
					{
						m_lastLoadError.clear();
						m_editor->setPlainText(text);
						setFilePath(path);
						refreshPreviewNow();
					}
					m_programmaticText = false;
					// Fresh content (or a fresh error page) is not a user edit.
					m_modified = false;
					if (m_pendingLoad)
					{
						m_pendingLoad = false;
						emit loadFinished(ok, ok ? QString() : QStringLiteral("io: ") + m_lastLoadError);
					}
				});

		refreshPreviewNow();
	}

	OpenResult MarkdownDocumentView::openPath(const QString& path, QString* error)
	{
		if (!QFileInfo::exists(path))
		{
			if (error)
			{
				*error = QStringLiteral("not-found: ") + path;
			}
			return OpenResult::Failed;
		}
		setFilePath({});
		m_lastLoadError.clear();
		m_loading = true;
		m_pendingLoad = QFileInfo(path).size() >= AsyncFileLoader::kAsyncThresholdBytes;
		m_previewTimer->stop();
		m_programmaticText = true;
		m_editor->setPlainText(tr("Loading…"));
		m_preview->setHtml(QStringLiteral("<p>%1</p>").arg(tr("Loading…")));
		m_programmaticText = false;
		m_modified = false;
		m_loader->start(path);
		if (m_pendingLoad)
		{
			return OpenResult::Pending;
		}
		// Sub-threshold read completed synchronously inside start().
		if (filePath() == path)
		{
			return OpenResult::Loaded;
		}
		if (error)
		{
			*error = QStringLiteral("io: ") + m_lastLoadError;
		}
		return OpenResult::Failed;
	}

	SaveResult MarkdownDocumentView::save()
	{
		if (filePath().isEmpty())
		{
			// Unnamed document: never a successful save (Phase 1b).
			return SaveResult::NoPath;
		}
		QFile file(filePath());
		if (!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate))
		{
			return SaveResult::IoError;
		}
		const QByteArray bytes = m_editor->toPlainText().toUtf8();
		if (file.write(bytes) != bytes.size())
		{
			return SaveResult::IoError;
		}
		m_modified = false;
		return SaveResult::Ok;
	}

	bool MarkdownDocumentView::isBlank() const
	{
		return filePath().isEmpty() && m_editor && m_editor->toPlainText().isEmpty();
	}

	void MarkdownDocumentView::schedulePreviewRefresh()
	{
		if (m_loading)
		{
			return;
		}
		const int chars = m_editor ? m_editor->document()->characterCount() : 0;
		if (chars > AsyncFileLoader::kAsyncThresholdBytes)
		{
			m_previewTimer->start();
			return;
		}
		refreshPreviewNow();
	}

	void MarkdownDocumentView::refreshPreviewNow()
	{
		if (!m_preview || !m_editor || m_loading)
		{
			return;
		}
		m_preview->setHtml(markdownToHtml(m_editor->toPlainText()));
	}
} // namespace volition
