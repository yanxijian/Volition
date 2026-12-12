// Phase B3 manual-gate verification harness (NOT in the default ctest suite).
// Reproduces "System mode, OS high-contrast on -> off -> on": toggles the real OS
// high-contrast flag (SPI_SETHIGHCONTRAST), re-resolves the QTE System pack the same
// way the OS hook does (setColorScheme(System, force)), and checks the Host broadcast
// bytes are hc -> dark/light -> hc while the persisted value stays "system" and the
// Host Engine colorScheme() stays System. Restores the original OS HC state on exit.
// Run explicitly: volition_follow_system_check.exe (offscreen). Settings are isolated
// to this exe's own config/ dir.
#include "app_settings.hpp"
#include "qtheme/engine.hpp"
#include "qtheme/types.hpp"
#include "theme_service.hpp"

#include <QApplication>
#include <QByteArray>
#include <QSettings>
#include <QVector>

#include <cstdio>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace
{
	bool osHighContrast()
	{
		HIGHCONTRASTW hc{};
		hc.cbSize = sizeof(hc);
		SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0);
		return (hc.dwFlags & HCF_HIGHCONTRASTON) != 0;
	}

	void setOsHighContrast(bool on)
	{
		HIGHCONTRASTW hc{};
		hc.cbSize = sizeof(hc);
		hc.dwFlags = on ? HCF_HIGHCONTRASTON : 0;
		SystemParametersInfoW(SPI_SETHIGHCONTRAST, sizeof(hc), &hc, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
	}

	struct HcRestore
	{
		bool original;
		~HcRestore()
		{
			setOsHighContrast(original);
		}
	};
} // namespace

int main(int argc, char** argv)
{
	qputenv("QT_QPA_PLATFORM", "offscreen");
	QApplication app(argc, argv);

	const HcRestore restore{osHighContrast()};

	volition::host::ThemeService theme;
	theme.start(&app);
	QVector<QByteArray> bytes;
	theme.setResolvedBroadcaster(
		[&bytes](mps::theme::Scheme scheme)
		{
			bytes.push_back(mps::theme::toParams(scheme));
		});
	theme.enableFollowSystem();

	auto step = [&](bool hcOn) -> bool
	{
		setOsHighContrast(hcOn);
		// Same re-resolution the OS appearance hook performs in System mode.
		// Phase 2a: setColorScheme returns Error — a failed switch fails the check.
		const qtheme::Error err = theme.engine()->setColorScheme(qtheme::ColorScheme::System, /*force=*/true);
		if (err != qtheme::Error::None)
		{
			qWarning("follow-system check: System re-resolve failed with error %d", static_cast<int>(err));
			return false;
		}
		app.processEvents();
		return true;
	};

	// Normalize to a known start (HC off) so each toggle changes the pack.
	if (!step(false))
	{
		return 4;
	}
	bytes.clear();
	if (!step(true) || !step(false) || !step(true))
	{
		return 4;
	}

	const QSettings settings = volition::host::makeAppSettings();
	const QByteArray raw = settings.value(QStringLiteral("appearance/colorScheme")).toString().toUtf8();
	const bool bytesOk = bytes.size() == 3 && bytes[0] == "hc" && (bytes[1] == "dark" || bytes[1] == "light") && bytes[2] == "hc";
	const bool persistOk = raw == "system" && theme.loadPersistedOrDefault() == mps::theme::Scheme::System;
	const bool engineOk = theme.engine()->colorScheme() == qtheme::ColorScheme::System;

	std::printf("broadcast=%s,%s,%s rawPersist=%s engineColorScheme=%d\n", bytes.value(0).constData(), bytes.value(1).constData(),
				bytes.value(2).constData(), raw.constData(), static_cast<int>(theme.engine()->colorScheme()));
	const bool pass = bytesOk && persistOk && engineOk;
	std::printf("%s\n", pass ? "PASS" : "FAIL");
	return pass ? 0 : 1;
}
