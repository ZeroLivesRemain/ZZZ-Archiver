#pragma once

#include "../pcap/pcap.hpp"
#include "core/core.hpp"
#include "data/exportSettings.hpp"
#include "util/appSettings.hpp"
#include "util/autoExport.hpp"
#include "util/update.hpp"
#include <atomic>
#include <memory>
#include <functional>
#include <mutex>

namespace ui {
	using namespace squi;

	struct Home : StatefulWidget {
		// Args
		Key key;
		Args widget{};

		struct State : WidgetState<Home> {
			bool isLoading = true;
			bool isCapturing = false;
			bool manifestUpdateAvailable = false;
			data::ExportSettings exportSettings;
			Pcap pcap;
			VoidObserver onEventUpdate{};

			// Auto-export additions
			appsettings::AppSettings settings{};
			autoexport::Session exportSession{};
			bool autoUpdatePending = false;
			std::shared_ptr<std::mutex> statusMutex = std::make_shared<std::mutex>();
			std::string savedPath{};
			std::string savedSummary{};      // "737 discs · 46 agents · 271 W-Engines"
			std::string savedTime{};
			uint32_t autoSavedLogin = 0;     // loginSerial of the last login that was auto-saved
			uint32_t pendingChanges = 0;     // copy of pcap.pendingChanges for the UI
			bool loginComplete = false;      // copy of pcap.loginComplete() for the UI
			Pcap::DecodeIssue decodeIssue = Pcap::DecodeIssue::none;// copy of pcap.decodeIssue() for the UI
			bool checkingData = false;
			std::string dataCheckMessage{};  // result of Check for updated data
			std::string rawCaptureMessage{}; // result of Save raw capture
			void saveUpdatedExport();

			std::string loadError{};
			void guarded(const std::function<void()> &fn);
			void applySavedRegionAndAutoStart();
			void handleCaptureEvent();
			std::string statusHeadline();
			std::string statusDetail();
			Child statusCard(const Element &element);
			Child settingsSection();

			void initState() override;

			void updateData();
			void checkForDataUpdate();       // mid-session: download newer data files; they're used after a restart

			// Updates (see util/update.hpp)
			std::optional<update::DataOffer> dataOffer{}; // newer data found at startup
			std::optional<update::AppOffer> appOffer{};   // newer program build available
			bool updating = false;                        // installing right now
			std::string updateMessage{};                  // result / progress of an update
			bool waitingForUpdate = false;                // this game version can't be read and no update exists yet
			bool autoRecoverStarted = false;              // the automatic update after a failed decode ran this session
			std::shared_ptr<std::atomic<bool>> recheckRunning = std::make_shared<std::atomic<bool>>(false);
			// automatic: started because the game couldn't be read. severe: login seen but unreadable (pause capture if nothing to install).
			void checkForUpdates(bool automatic, bool severe);
			void installAppUpdate();
			void startRecheckLoop();
			void initializeData();

			void dispose() override {
				pcap.stop();
			}

			std::optional<std::string> getSelectedRegion();

			Child build(const Element &element) override;
		};
	};
}// namespace ui