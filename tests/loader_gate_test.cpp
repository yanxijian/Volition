// Phase 4 automated regression for the plugin startup gate. The manual e2e
// (legacy stub exit 5 / real volition_text exit 2) is now locked in ctest:
//   - stub without any entry          -> loader exit 4
//   - stub with only the legacy
//     unversioned VolitionClientRun   -> loader exit 5 (DLL never called)
//   - stub with VolitionClientRunV1   -> entry IS called; its return value
//     passes through as the process exit code
//   - missing library                 -> loader exit 3
#include "volition_client_loader.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QTest>

class LoaderGateTest : public QObject
{
	Q_OBJECT

private slots:
	void loadFailureReturnsThree();
	void noEntryReturnsFour();
	void legacyOnlyReturnsFiveWithoutCalling();
	void v1EntryIsCalledAndReturnPassesThrough();

private:
	[[nodiscard]] static QString stub(const char* name)
	{
		return QDir(QCoreApplication::applicationDirPath()).filePath(QString::fromLatin1(name));
	}
};

void LoaderGateTest::loadFailureReturnsThree()
{
	QCOMPARE(volition::loadAndRunClientLibrary(QStringLiteral("no_such_stub_dll"), 0, nullptr), 3);
}

void LoaderGateTest::noEntryReturnsFour()
{
	QCOMPARE(volition::loadAndRunClientLibrary(stub("volition_stub_none"), 0, nullptr), 4);
}

void LoaderGateTest::legacyOnlyReturnsFiveWithoutCalling()
{
	// The legacy stub's VolitionClientRun returns 0; if the loader ever
	// CALLED it, this test would see 0 instead of the gate code 5.
	QCOMPARE(volition::loadAndRunClientLibrary(stub("volition_stub_legacy"), 0, nullptr), 5);
}

void LoaderGateTest::v1EntryIsCalledAndReturnPassesThrough()
{
	// The V1 stub returns 42: proves the entry was resolved AND invoked,
	// and that the client's own exit code is forwarded.
	QCOMPARE(volition::loadAndRunClientLibrary(stub("volition_stub_v1"), 0, nullptr), 42);
}

QTEST_MAIN(LoaderGateTest)
#include "loader_gate_test.moc"
