#include "home.hpp"
#include "core/clipboard.hpp"
#include "serialization/datamine.hpp"
#include "serialization/manifest.hpp"
#include "util/update.hpp"
#include "serialization/zod/IZOD.hpp"
#include "theme.hpp"
#include "ui/exportSettings.hpp"
#include "util/debug.hpp"
#include "widgets/box.hpp"
#include "widgets/button.hpp"
#include "widgets/card.hpp"
#include "widgets/column.hpp"
#include "widgets/dropdownButton.hpp"
#include "widgets/expander.hpp"
#include "widgets/fontIcon.hpp"
#include "widgets/row.hpp"
#include "widgets/scrollview.hpp"
#include "widgets/text.hpp"
#include "widgets/toggleSwitch.hpp"
#include "widgets/topNav.hpp"
#include <filesystem>


namespace ui {
	void Home::State::initState() {
		settings = appsettings::load();
		pcap.keepRawPackets = settings.rawCapture;
		exportSettings = settings.exportFilters;
		auto task = std::thread([this]() { guarded([&]() {
			std::filesystem::path assetsPath = "assets";
			if (!std::filesystem::exists(assetsPath)) {
				std::filesystem::create_directory(assetsPath);
			}

			auto localManifest = serialization::Manifest::get();
			dataOffer = update::newestData();// this fork's data and upstream's; the newest wins
			if (dataOffer && update::newer(dataOffer->manifest, localManifest)) {
				if (settings.autoUpdateData) {
					autoUpdatePending = true;
				} else {
					manifestUpdateAvailable = true;
				}
			} else {
				serialization::NanokaData::get();
				serialization::Datamine::get();
				serialization::Proto::get();
			}

			// crypto::xorpad::initialSeed = std::stoull(serialization::Datamine::get().xorSeeds.at("Europe"), nullptr, 16);
			// pcap.loadCapturePacketsFromFile();
			onEventUpdate = pcap.onEventUpdate.observe([this]() {
				handleCaptureEvent();
				setState();
			});
			auto app = update::newestApp();
			setState([&]() {
				isLoading = false;
				appOffer = app;
			});
			if (autoUpdatePending) {
				autoUpdatePending = false;
				updateData();
			} else if (!manifestUpdateAvailable) {
				applySavedRegionAndAutoStart();
			}
		}); });
		task.detach();
	}

	// Background loading must never take the whole program down: report the problem on screen instead.
	void Home::State::guarded(const std::function<void()> &fn) {
		try {
			fn();
		} catch (const std::exception &e) {
			debug::log("Startup error: {}", e.what());
			std::string message = e.what();
			setState([&]() {
				loadError = message;
				isLoading = false;
			});
		} catch (...) {
			debug::log("Startup error: unknown exception");
			setState([&]() {
				loadError = "Unknown error";
				isLoading = false;
			});
		}
	}

	// Capture starts as soon as the program is ready. The region no longer has to be picked: the login packet is
	// decrypted with each region's key until one works (see Pcap::detectRegionAndServerKey). A remembered region is
	// only tried first.
	void Home::State::applySavedRegionAndAutoStart() {
		auto &datamine = serialization::Datamine::get();
		if (!settings.region.empty() && !crypto::xorpad::initialSeed) {
			if (auto it = datamine.xorSeeds.find(settings.region); it != datamine.xorSeeds.end()) {
				crypto::xorpad::initialSeed = std::stoull(it->second, nullptr, 16);
			}
		}
		if (settings.autoStart && !isCapturing) {
			pcap.listen();
			setState([&]() {
				isCapturing = true;
			});
		} else {
			setState();
		}
	}

	// Called on the capture thread after each decoded event.
	void Home::State::handleCaptureEvent() {
		uint32_t login = 0;
		bool complete = false;
		uint32_t pending = 0;
		std::optional<std::string> detected;
		Pcap::DecodeIssue issue = Pcap::DecodeIssue::none;
		{
			std::scoped_lock lock{*pcap.dataMutex};
			login = pcap.loginSerial;
			complete = pcap.loginComplete();
			issue = pcap.decodeIssue();
			pending = pcap.pendingChanges;
			detected = pcap.detectedRegion;
		}
		if (detected && *detected != settings.region) {
			settings.region = *detected;
			appsettings::save(settings);
		}
		{
			std::scoped_lock lock{*statusMutex};
			loginComplete = complete;
			pendingChanges = pending;
			decodeIssue = issue;
		}
		// The game can't be read (usually right after a patch): install an update by itself if one exists.
		// Only a login that was seen but couldn't be read pauses capture when there's nothing to install;
		// "no login recognised" can also mean capture started after the login, so capture keeps running then.
		if (!complete && issue != Pcap::DecodeIssue::none && !autoRecoverStarted) {
			autoRecoverStarted = true;
			checkForUpdates(true, issue == Pcap::DecodeIssue::badKey || issue == Pcap::DecodeIssue::noLists);
		}

		// The full export is written once per login, as soon as all three lists have arrived.
		// Changes made while playing are saved with the "Save updated export" button.
		if (!complete || !settings.autoSave || autoSavedLogin == login) return;
		autoSavedLogin = login;
		exportSession = {};
		auto path = autoexport::write(pcap, exportSettings, exportSession);
		if (!path) return;
		std::scoped_lock lock{*pcap.dataMutex, *statusMutex};
		pcap.pendingChanges = 0;
		pendingChanges = 0;
		savedPath = path->string();
		savedSummary = std::format("{} discs · {} agents · {} W-Engines", pcap.discs.size(), pcap.agents.size(), pcap.engines.size());
		savedTime = autoexport::timestamp("%H:%M:%S");
	}

	// Writes a new timestamped file (and latest.json) with everything captured so far, including changes made
	// while playing. Earlier files are kept, so each save can be imported or compared on its own.
	void Home::State::saveUpdatedExport() {
		exportSession = {};
		auto path = autoexport::write(pcap, exportSettings, exportSession);
		if (!path) return;
		{
			std::scoped_lock lock{*pcap.dataMutex, *statusMutex};
			pcap.pendingChanges = 0;
			pendingChanges = 0;
			savedPath = path->string();
			savedSummary = std::format("{} discs · {} agents · {} W-Engines", pcap.discs.size(), pcap.agents.size(), pcap.engines.size());
		savedTime = autoexport::timestamp("%H:%M:%S");
		}
		setState();
	}

	// The status card: one short headline, then the details on a wrapped line of their own.
	std::string Home::State::statusHeadline() {
		std::scoped_lock lock{*statusMutex};
		if (waitingForUpdate) return "Waiting for an update";
		if (!isCapturing) return "Capture is off";
		if (!loginComplete && decodeIssue != Pcap::DecodeIssue::none) return "Can't read this game version yet";
		if (!loginComplete) return "Waiting for login";
		if (pendingChanges > 0) return std::format("{} change{} since the last save", pendingChanges, pendingChanges == 1 ? "" : "s");
		if (!savedPath.empty()) return "Export saved";
		return "Data captured";
	}

	std::string Home::State::statusDetail() {
		std::scoped_lock lock{*statusMutex};
		const std::string file = savedPath.empty() ? std::string{} : std::filesystem::path(savedPath).filename().string();
		if (waitingForUpdate) return "Zenless Zone Zero has updated past what this version of the Archiver can read, and no update is out yet. Capture is paused and your last export is unchanged. The Archiver checks every 30 minutes and installs the update by itself.";
		if (!isCapturing) return "Press Start capture, then log in to Zenless Zone Zero.";
		if (!loginComplete && decodeIssue != Pcap::DecodeIssue::none) {
			const std::string version = serialization::Manifest::get().version;
			const std::string what = decodeIssue == Pcap::DecodeIssue::badKey ? "Your login was seen but couldn't be decrypted"
								   : decodeIssue == Pcap::DecodeIssue::noLists ? "You're logged in, but your discs, W-Engines and agents couldn't be read"
																			   : "Game traffic is arriving, but no login has been recognised";
			return std::format("{}. Zenless Zone Zero has probably updated past this data version ({}). The Archiver looks for an update by itself and installs it if there is one. If the game hasn't just updated, log out to the title screen and back in.", what, version);
		}
		if (!loginComplete) return "Launch Zenless Zone Zero and log in. If it's already open, log out to the title screen and back in.";
		if (pendingChanges > 0) return file.empty() ? "Press Save updated export to write the file." : std::format("Press Save updated export to write a new file. Last saved at {}: {}", savedTime, file);
		if (!savedPath.empty()) return std::format("{} · saved at {} as {}. Changes you make in game are tracked while capture runs.", savedSummary, savedTime, file);
		return "Press Save updated export to write the file.";
	}

	void Home::State::checkForDataUpdate() {
		checkForUpdates(false, false);
	}

	// Looks for newer data (fork or upstream) and a newer program build, and installs what it finds.
	// Data loaded at startup can't be swapped mid-session, so any install ends with a restart.
	// automatic: started because the game couldn't be read (the user's rule: install without asking).
	// severe: the login was seen but couldn't be read; with nothing to install, capture pauses until an update comes out.
	void Home::State::checkForUpdates(bool automatic, bool severe) {
		if (updating) return;
		setState([&]() {
			updating = true;
			checkingData = true;
			dataCheckMessage = "Checking for updates…";
		});
		auto task = std::thread([this, automatic, severe]() { guarded([&]() {
			auto finish = [&](std::string message, bool wait) {
				debug::log("update check: {}", message);
				setState([&]() {
					updating = false;
					checkingData = false;
					dataCheckMessage = std::move(message);
					if (wait) {
						waitingForUpdate = true;
						if (isCapturing) pcap.stop();
						isCapturing = false;
					}
				});
				if (wait) startRecheckLoop();
			};
			auto offer = update::newestData();
			if (offer && update::newer(offer->manifest, serialization::Manifest::get())) {
				setState([&]() { dataCheckMessage = std::format("Installing data for game version {}…", offer->manifest.version); });
				if (auto err = update::installData(*offer); !err.empty()) return finish("Found newer data, but " + err + ". Try again in a moment.", false);
				setState([&]() { dataCheckMessage = "Data updated. Restarting…"; });
				pcap.stop();
				update::restart();
				return;
			}
			auto app = update::newestApp();
			if (app) {
				setState([&]() {
					appOffer = app;
					dataCheckMessage = std::format("Installing program build {}…", app->build);
				});
				if (auto err = update::installApp(*app); !err.empty()) return finish("Found build " + std::to_string(app->build) + ", but " + err + ".", automatic && severe);
				setState([&]() { dataCheckMessage = "Program updated. Restarting…"; });
				pcap.stop();
				update::restart();
				return;
			}
			const std::string version = serialization::Manifest::get().version;
			if (automatic && severe)
				return finish(std::format("No update for this game version is out yet (installed data: {}). Capture is paused; the Archiver checks every 30 minutes and installs the update by itself. Your last export is unchanged.", version), true);
			finish(std::format("You're up to date (data {}{}). Updated data usually follows a game patch within a few days.", version, update::currentBuild ? std::format(", program build {}", update::currentBuild) : std::string{}), false);
		}); });
		task.detach();
	}

	void Home::State::installAppUpdate() {
		if (!appOffer || updating) return;
		const auto offer = *appOffer;
		setState([&]() {
			updating = true;
			updateMessage = std::format("Installing build {}…", offer.build);
		});
		auto task = std::thread([this, offer]() { guarded([&]() {
			if (auto err = update::installApp(offer); !err.empty()) {
				setState([&]() {
					updating = false;
					updateMessage = "Update failed: " + err + ".";
				});
				return;
			}
			setState([&]() { updateMessage = "Updated. Restarting…"; });
			pcap.stop();
			update::restart();
		}); });
		task.detach();
	}

	// While waiting for an update: check again every 30 minutes (installs and restarts when one appears).
	void Home::State::startRecheckLoop() {
		if (recheckRunning->exchange(true)) return;
		auto flag = recheckRunning;
		std::thread([this, flag]() {
			for (;;) {
				for (int i = 0; i < 30 * 60 && waitingForUpdate; ++i) std::this_thread::sleep_for(std::chrono::seconds(1));
				if (!waitingForUpdate) break;
				checkForUpdates(true, true);
			}
			flag->store(false);
		}).detach();
	}

	void Home::State::updateData() {
		setState([&]() {
			isLoading = true;
		});
		auto task = std::thread([this]() { guarded([&]() {
			if (dataOffer) {
				if (auto err = update::installData(*dataOffer); !err.empty()) debug::log("Data update failed: {}", err);
			}
			serialization::NanokaData::get();
			serialization::Datamine::get();
			serialization::Proto::get();

			setState([&]() {
				isLoading = false;
				manifestUpdateAvailable = false;
			});
			applySavedRegionAndAutoStart();
		}); });
		task.detach();
	}

	void Home::State::initializeData() {
		setState([&]() {
			isLoading = true;
		});
		auto task = std::thread([this]() { guarded([&]() {
			serialization::NanokaData::get();
			serialization::Datamine::get();
			serialization::Proto::get();
			setState([&]() {
				isLoading = false;
			});
			applySavedRegionAndAutoStart();
		}); });
		task.detach();
	}

	std::optional<std::string> Home::State::getSelectedRegion() {
		if (!crypto::xorpad::initialSeed) {
			return std::nullopt;
		}

		auto &datamine = serialization::Datamine::get();
		std::string seedHex = std::format("{:016X}", *crypto::xorpad::initialSeed);
		for (const auto &[region, seed]: datamine.xorSeeds) {
			if (seed == seedHex) {
				return region;
			}
		}

		return std::nullopt;
	}


	Child Home::State::statusCard(const Element &element) {
		const bool waiting = isCapturing && !loginComplete;
		const bool attention = loginComplete && pendingChanges > 0;
		return Card{
			.widget{
				.height = Size::Wrap,
				.padding = Padding{16.f},
			},
			.child = Column{
				.widget{.height = Size::Wrap},
				.spacing = 10.f,
				.children{
					Row{
						.widget{.height = Size::Wrap},
						.crossAxisAlignment = Flex::Alignment::center,
						.spacing = 10.f,
						.children{
							FontIcon{
								.size = 22.f,
								.fontSize = 22.f,
								.font = FontStore::defaultIconsFilled,
								.color = !isCapturing ? Color(0xFFFFFF80) : (waiting || attention) ? Color(0xFFC857FF) : Theme::of(element).accent,
								.icon = static_cast<char32_t>(!isCapturing || waiting ? 0xe8b5 : attention ? 0xe627 : 0xe86c),// schedule / sync / check_circle
							},
							Text{
								.text = statusHeadline(),
								.fontSize = 18.f,
							},
						},
					},
					Text{
						.text = statusDetail(),
						.lineWrap = true,
						.color = Color(0xFFFFFFB4),
					},
					Row{
						.widget{.height = Size::Wrap},
						.spacing = 8.f,
						.children{
							// Capture runs continuously; this only appears if it isn't running (start-on-open switched off)
							isCapturing ? Child{} : Child{Button{
								.onClick = [this]() {
									pcap.listen();
									setState([&]() {
										isCapturing = true;
										waitingForUpdate = false;
									});
								},
								.child = waitingForUpdate ? "Resume capture anyway" : "Start capture",
							}},
							Button{
								.disabled = !loginComplete,
								.onClick = [this]() {
									saveUpdatedExport();
								},
								.child = pendingChanges > 0 ? std::format("Save updated export ({})", pendingChanges) : std::string{"Save updated export"},
							},
							Button{
								.onClick = []() {
									autoexport::openFolder();
								},
								.child = "Open exports folder",
							},
							// Only when the capture can't read this game version (usually just after a patch)
							(decodeIssue == Pcap::DecodeIssue::none || loginComplete) && !waitingForUpdate ? Child{} : Child{Button{
								.disabled = checkingData,
								.onClick = [this]() {
									checkForUpdates(false, false);
								},
								.child = waitingForUpdate ? "Check now" : "Check for updates",
							}},
						},
					},
					dataCheckMessage.empty() ? Child{} : Child{Text{
						.text = dataCheckMessage,
						.lineWrap = true,
						.color = Color(0xFFFFFFB4),
					}},
					// A newer program build: offered here; installed automatically only when the game can't be read
					!appOffer || waitingForUpdate ? Child{} : Child{Row{
						.widget{.height = Size::Wrap},
						.crossAxisAlignment = Flex::Alignment::center,
						.spacing = 8.f,
						.children{
							Text{
								.text = updateMessage.empty() ? std::format("Update available: build {} (you have build {}).", appOffer->build, update::currentBuild) : updateMessage,
								.lineWrap = true,
							},
							Button{
								.disabled = updating,
								.onClick = [this]() {
									installAppUpdate();
								},
								.child = "Install and restart",
							},
						},
					}},
				},
			},
		};
	}

	Child Home::State::settingsSection() {
		auto toggle = [this](bool value, std::function<void(bool)> set) {
			return ToggleSwitch{
				.active = value,
				.statePosition = ToggleSwitch::StatePosition::None,
				.onToggle = [this, set](bool val) {
					setState([&]() {
						set(val);
					});
					appsettings::save(settings);
				},
			};
		};
		auto region = getSelectedRegion();
		return Expander{
			.title = "Settings",
			.subtitle = region ? std::format("Region: {} (detected at login)", *region) : std::string{"Region: detected automatically when you log in"},
			.content = Column{
				.spacer = ExpanderItemSpacer{},
				.children{
					ExpanderItem{
						.icon = toggle(settings.autoSave, [this](bool v) { settings.autoSave = v; }),
						.title = "Save automatically when you log in",
						.subtitle = "Writes a dated file and latest.json to the exports folder as soon as your data is captured.",
					},
					ExpanderItem{
						.icon = toggle(settings.autoStart, [this](bool v) { settings.autoStart = v; }),
						.title = "Start capturing when the program opens",
					},
					ExpanderItem{
						.icon = toggle(settings.autoUpdateData, [this](bool v) { settings.autoUpdateData = v; }),
						.title = "Update game data automatically",
						.subtitle = "Downloads new decoding data after a game patch without asking. If the game can't be read at all, updates are installed automatically either way.",
					},
					ExpanderItem{
						.title = update::currentBuild ? std::format("Program version: build {}", update::currentBuild) : std::string{"Program version: local build (doesn't update itself)"},
						.subtitle = std::format("Updates come from github.com/{} and are installed only if their signature checks out. Data: game version {}.", update::repo, serialization::Manifest::get().version),
					},
					ExpanderItem{
						.icon = toggle(settings.rawCapture, [this](bool v) {
							settings.rawCapture = v;
							std::scoped_lock lock{*pcap.dataMutex};
							pcap.keepRawPackets = v;
						}),
						.title = "Record raw capture",
						.subtitle = "Only for working out a new game version's data. Keeps every game packet from this run (turn on, then log in) so Save raw capture can write them to the exports folder. Uses more memory; leave off otherwise.",
					},
					!settings.rawCapture ? Child{} : Child{ExpanderItem{
						.icon = Button{
							.onClick = [this]() {
								const auto file = autoexport::exportDir() / std::format("raw_capture_{}.json", autoexport::timestamp("%Y-%m-%d_%H-%M-%S"));
								const size_t n = pcap.saveRawCapture(file);
								setState([&]() {
									rawCaptureMessage = n ? std::format("Saved {} packets to {}", n, file.filename().string()) : std::string{"Nothing to save yet: log in with Record raw capture on."};
								});
							},
							.child = "Save raw capture",
						},
						.title = rawCaptureMessage.empty() ? std::string{"Save raw capture"} : rawCaptureMessage,
						.subtitle = "Writes the recorded packets to the exports folder. They contain your own game session's traffic.",
					}},
				},
			},
		};
	}

	squi::core::Child Home::State::build(const Element &element) {
		if (isLoading) {
			return Text{
				.widget{
					.alignment = squi::core::Alignment::Center,
				},
				.text = "Loading...",
			};
		}

		if (!loadError.empty()) {
			return Column{
				.widget{
					.width = Size::Shrink,
					.height = Size::Shrink,
					.alignment = squi::core::Alignment::Center,
				},
				.crossAxisAlignment = Flex::Alignment::center,
				.spacing = 8.f,
				.children{
					Text{.text = "Could not load the game data: " + loadError},
					Text{.text = "Check your internet connection and start the program again."},
					Text{.text = "Details are in logs\\zzz_disc_archiver.log next to the program."},
				},
			};
		}

		if (manifestUpdateAvailable) {
			return Column{
				.widget{
					.width = Size::Shrink,
					.height = Size::Shrink,
					.alignment = squi::core::Alignment::Center,
				},
				.crossAxisAlignment = Flex::Alignment::center,
				.spacing = 8.f,
				.children{
					Text{
						.widget{
							.alignment = squi::core::Alignment::Center,
						},
						.text = "New data files are available. Would you like to update?",
					},
					Row{
						.widget{
							.width = Size::Shrink,
						},
						.spacing = 8.f,
						.children{
							Button{
								.onClick = [this]() {
									updateData();
								},
								.child = "Yes",
							},
							Button{
								.onClick = [this]() {
									setState([&]() {
										manifestUpdateAvailable = false;
									});
									initializeData();
								},
								.child = "No",
							},
						},
					},
				}
			};
		}

		return TopNav{
			.pages{
				TopNav::Page{
					.name = "Scan",
					.content = ScrollView{
						.key = IndexKey(0),
						.scrollWidget{
							.padding = 8.f,
						},
						.spacing = 4.f,
						.children{
							statusCard(element),
							settingsSection(),
							ui::ExportSettings{
								.exportSettings = exportSettings,
								.expanded = settings.exportExpanded,
								.onExpandedChange = [this](bool open) {
									setState([&]() {
										settings.exportExpanded = open;
									});
									appsettings::save(settings);
								},
								.onChange = [this]() {
									settings.exportFilters = exportSettings;
									appsettings::save(settings);
								},
							},
							Expander{
								.title = "Copy to clipboard instead",
								.subtitle = "For tools that take a pasted export. Uses the export settings above.",
								.action = Button{
									.onClick = [this]() {
										auto json = [&]() {
											std::scoped_lock lock{*pcap.dataMutex};
											auto zod = Serialization::Zod::IZOD::fromPcap(pcap, exportSettings);
											return glz::write_json(zod);
										}();
										if (!json) {
											debug::log("Failed to serialize ZOD: {}", static_cast<int>(json.error()));
											return;
										}
										Clipboard::of(this).set(*json);
									},
									.child = "Copy",
								},
							},
						},
					},
				},
				TopNav::Page{
					.name = pcap.agents.empty() ? std::string{"Agents"} : std::format("Agents {}", pcap.agents.size()),
					.icon = pcap.agents.empty()//
							  ? Child{}
							  : FontIcon{
									.font = FontStore::defaultIconsFilled,
									.color = Theme::of(element).accent,
									.icon = 0xe86c,
								},
					.content = ScrollView{
						.key = IndexKey(1),
						.scrollWidget{.padding = 8.f},
						.spacing = 8.f,
						.children = [&]() {
							Children ret;
							std::scoped_lock lock{*pcap.dataMutex};

							for (const auto &[index, agent]: pcap.agents | std::views::enumerate) {
								ret.emplace_back(
									Expander{
										.title = std::format("Agent {}", index),
										.subtitle = std::format("ID: {} Name: {} Level: {} Promotion: {} Weapon UID: {} Mindscape: {}", agent.id, agent.name(), agent.level, agent.promotion, agent.weaponUid, agent.mindscape),
									}
								);
							}

							return ret;
						}(),
					},
				},
				TopNav::Page{
					.name = pcap.engines.empty() ? std::string{"Engines"} : std::format("Engines {}", pcap.engines.size()),
					.icon = pcap.engines.empty()//
							  ? Child{}
							  : FontIcon{
									.font = FontStore::defaultIconsFilled,
									.color = Theme::of(element).accent,
									.icon = 0xe86c,
								},
					.content = ScrollView{
						.key = IndexKey(2),
						.scrollWidget{.padding = 8.f},
						.spacing = 8.f,
						.children = [&]() {
							Children ret;
							std::scoped_lock lock{*pcap.dataMutex};

							for (const auto &[index, engine]: pcap.engines | std::views::enumerate) {
								ret.emplace_back(
									Expander{
										.title = std::format("Engine {}", index),
										.subtitle = std::format("ID: {} Name: {} UID: {} Level: {} Phase: {} Modification: {}", engine.id, engine.name(), engine.uid, engine.level, engine.phase, engine.modification),
									}
								);
							}

							return ret;
						}(),
					},
				},
				TopNav::Page{
					.name = pcap.discs.empty() ? std::string{"Discs"} : std::format("Discs {}", pcap.discs.size()),
					.icon = pcap.discs.empty()//
							  ? Child{}
							  : FontIcon{
									.font = FontStore::defaultIconsFilled,
									.color = Theme::of(element).accent,
									.icon = 0xe86c,
								},
					.content = ScrollView{
						.key = IndexKey(3),
						.scrollWidget{.padding = 8.f},
						.spacing = 8.f,
						.children = [&]() {
							Children ret;
							std::scoped_lock lock{*pcap.dataMutex};

							for (const auto &[index, disc]: pcap.discs | std::views::enumerate) {
								ret.emplace_back(
									Expander{
										.title = std::format("Disc {}", index),
										.subtitle = std::format("ID: {} Level: {}, Rarity: {}, Slot: {}, Set: {}", disc.id, disc.level, disc.getRarity(), disc.getSlot(), disc.getSetName()),
									}
								);
							}

							return ret;
						}(),
					},
				},
			},
		};
	}
}// namespace ui