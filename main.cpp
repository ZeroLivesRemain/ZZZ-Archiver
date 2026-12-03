#include "src/serialization/nanoka/manifest.hpp"
#include "core/app.hpp"
#include "src/dispatch/dispatch.hpp"
#include "ui/home.hpp"
#include "util/debug.hpp"
#include "util/update.hpp"

#ifdef _WIN32
#include <windows.h>
#endif

int main(int argc, char **argv) {
	using namespace squi;

#ifdef _WIN32
	// Attach console to the parent process for debugging
	if (AttachConsole(ATTACH_PARENT_PROCESS)) {
		FILE *stream = nullptr;
		freopen_s(&stream, "CONOUT$", "w", stdout);
		freopen_s(&stream, "CONOUT$", "w", stderr);
	}
#endif

	if (argc > 1 && std::string_view{argv[1]} == "--refresh-seed") {
		try {
			// Optional second argument: the client version, e.g. OSPRODWin3.4.0 (default: the live version)
			std::string gameVersion = argc > 2 ? std::string{argv[2]} : std::string{};
			if (gameVersion.empty()) {
				std::string live = serialization::NanokaManifest::get().zzz.live;
				if (std::ranges::count(live, '.') < 2) live += ".0";
				gameVersion = "OSPRODWin" + live;
			}
			auto seeds = dispatch::deriveInitialSeeds(gameVersion);
			for (const auto &[title, seed]: seeds) {
				debug::log("New seed for {}: {:016X}", title, seed);
			}
		} catch (const std::exception &e) {
			debug::log(stderr, "dispatch error: {}", e.what());
			return 1;
		}
		return 0;
	}

	update::cleanupOldFiles();// files left by a previous self-update

	auto systemTheme = Theme::getSystemAccentColor();

	core::App app{
		.windowOptions{
			.name = "ZZZ Disc Archiver",
		},
		.child = ui::Home{},
		.theme = Theme{
			.accent = systemTheme.value_or(Theme{}.accent),
		},
	};
	app.initialize();
	App::runAllWindows();
}
