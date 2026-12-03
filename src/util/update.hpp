#pragma once

// Updates without re-downloading the program.
//
// Data: the decoding data (assets/manifest.json, datamine.json, nap.json) is published by this fork and by upstream
// (AleXu224). Both are checked and the newest is installed; on a tie this fork wins.
//
// Program: GitHub releases of this fork carry update.json (file names, sizes, SHA-256) signed with the key in
// updateKey.hpp, plus the program files themselves. A newer build is installed only if the signature and every
// file's hash check out. Running files are renamed to *.old (Windows allows that), the new ones moved into place,
// and the program restarts. Leftover *.old files are removed at the next start.

#include "debug.hpp"
#include "http.hpp"
#include "serializable.hpp"
#include "updateKey.hpp"
#include "version.hpp"
#include "serialization/datamine.hpp"
#include "serialization/manifest.hpp"
#include "serialization/proto.hpp"

#include <mbedtls/pk.h>
#include <mbedtls/sha256.h>
#include <psa/crypto.h>

#include <array>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

#ifndef ARCHIVER_BUILD
#define ARCHIVER_BUILD 0// local builds: never self-update
#endif

namespace update {
	inline constexpr uint32_t currentBuild = ARCHIVER_BUILD;
	inline constexpr std::string_view repo = "ZeroLivesRemain/ZZZ-Archiver";

	// ---------- data ----------
	struct DataSource {
		std::string_view name;
		std::string_view base;
	};
	inline constexpr std::array<DataSource, 2> dataSources{{
		{"ZZZ Disc Archiver", "https://raw.githubusercontent.com/ZeroLivesRemain/ZZZ-Archiver/master/assets/"},
		{"ZZZ Packet Capture (AleXu224)", "https://raw.githubusercontent.com/AleXu224/zzz_packet_capture/master/assets/"},
	}};

	struct DataOffer {
		DataSource source;
		serialization::Manifest manifest;
	};

	// a newer than b: higher version, or the same version with a higher revision (fixes within one game version)
	inline bool newer(const serialization::Manifest &a, const serialization::Manifest &b) {
		const auto va = util::Version::parse(a.version), vb = util::Version::parse(b.version);
		if (vb < va) return true;
		if (va < vb) return false;
		return a.revision > b.revision;
	}

	inline std::optional<DataOffer> newestData() {
		std::optional<DataOffer> best;
		for (const auto &src: dataSources) {
			auto res = util::http::get(std::string{src.base} + "manifest.json");
			if (!res.success()) {
				debug::log("update: {} manifest: {}", src.name, res.error);
				continue;
			}
			auto m = util::serializable::fromJson<serialization::Manifest>(res.body);
			if (!m) continue;
			if (!best || newer(*m, best->manifest)) best = DataOffer{src, *m};
		}
		return best;
	}

	// Downloads and checks all three files before writing any of them. Returns an error message, or "" on success.
	inline std::string installData(const DataOffer &offer) {
		const std::string base{offer.source.base};
		auto dm = util::http::get(base + "datamine.json");
		auto nap = util::http::get(base + "nap.json");
		if (!dm.success() || !nap.success()) return "the download failed (" + (dm.success() ? nap.error : dm.error) + ")";
		auto datamine = util::serializable::fromJson<serialization::Datamine>(dm.body);
		auto proto = util::serializable::fromJson<std::vector<serialization::ProtoEntry>>(nap.body);
		if (!datamine || !proto || proto->empty()) return "the downloaded files couldn't be read";
		util::serializable::toFile(offer.manifest, serialization::manifestPath);
		util::serializable::toFile(*datamine, serialization::dataminePath);
		util::serializable::toFile(*proto, serialization::protoPath);
		debug::log("update: installed data {} (revision {}) from {}", offer.manifest.version, offer.manifest.revision, offer.source.name);
		return {};
	}

	// ---------- program ----------
	struct AppOffer {
		uint32_t build = 0;
		std::string tag;
	};

	struct ReleaseInfo {
		std::string tag_name;
	};

	inline std::optional<AppOffer> newestApp() {
		if (currentBuild == 0) return std::nullopt;
		auto res = util::http::get(std::format("https://api.github.com/repos/{}/releases/latest", repo), L"Accept: application/vnd.github+json\r\n");
		if (!res.success()) {
			debug::log("update: release check: {}", res.error);
			return std::nullopt;
		}
		auto rel = util::serializable::fromJson<ReleaseInfo>(res.body);
		if (!rel || !rel->tag_name.starts_with("build-")) return std::nullopt;
		uint32_t build = 0;
		std::from_chars(rel->tag_name.data() + 6, rel->tag_name.data() + rel->tag_name.size(), build);
		if (build <= currentBuild) return std::nullopt;
		return AppOffer{build, rel->tag_name};
	}

	struct UpdateFile {
		std::string name;
		std::string sha256;
		uint64_t size = 0;
	};
	struct UpdateManifest {
		uint32_t build = 0;
		std::vector<UpdateFile> files;
	};

	inline std::string sha256Hex(std::string_view data) {
		unsigned char out[32];
		mbedtls_sha256(reinterpret_cast<const unsigned char *>(data.data()), data.size(), out, 0);
		std::string hex;
		for (unsigned char c: out) hex += std::format("{:02x}", c);
		return hex;
	}

	inline bool signatureValid(std::string_view data, std::string_view sig) {
		psa_crypto_init();
		mbedtls_pk_context pk;
		mbedtls_pk_init(&pk);
		bool ok = false;
		if (mbedtls_pk_parse_public_key(&pk, reinterpret_cast<const unsigned char *>(publicKeyPem), std::strlen(publicKeyPem) + 1) == 0) {
			unsigned char hash[32];
			mbedtls_sha256(reinterpret_cast<const unsigned char *>(data.data()), data.size(), hash, 0);
			ok = mbedtls_pk_verify(&pk, MBEDTLS_MD_SHA256, hash, sizeof(hash), reinterpret_cast<const unsigned char *>(sig.data()), sig.size()) == 0;
		}
		mbedtls_pk_free(&pk);
		return ok;
	}

	// Only plain program files may be replaced: no folders, no other file types.
	inline bool safeName(std::string_view n) {
		if (n.empty() || n.find_first_of("/\\:") != std::string_view::npos || n.find("..") != std::string_view::npos) return false;
		return n.ends_with(".exe") || n.ends_with(".dll");
	}

	inline std::filesystem::path programDir() { return debug::detail::executablePath().parent_path(); }

	// Returns an error message, or "" when the new files are in place (restart to use them).
	inline std::string installApp(const AppOffer &offer) {
		const std::string base = std::format("https://github.com/{}/releases/download/{}/", repo, offer.tag);
		auto man = util::http::get(base + "update.json");
		auto sig = util::http::get(base + "update.json.sig");
		if (!man.success() || !sig.success()) return "this release has no update files (" + (man.success() ? sig.error : man.error) + ")";
		if (!signatureValid(man.body, sig.body)) return "the update's signature didn't match, so it wasn't installed";
		auto list = util::serializable::fromJson<UpdateManifest>(man.body);
		if (!list || list->build != offer.build || list->files.empty()) return "the update's file list couldn't be read";

		const auto dir = programDir();
		std::vector<std::filesystem::path> staged;
		auto cleanup = [&]() {
			std::error_code ec;
			for (auto &p: staged) std::filesystem::remove(p, ec);
		};
		for (const auto &f: list->files) {
			if (!safeName(f.name)) {
				cleanup();
				return "the update lists an unexpected file (" + f.name + ")";
			}
			auto res = util::http::get(base + f.name);
			if (!res.success() || res.body.size() != f.size || sha256Hex(res.body) != f.sha256) {
				cleanup();
				return f.name + " didn't download correctly";
			}
			auto p = dir / (f.name + ".new");
			std::ofstream out(p, std::ios::binary);
			out.write(res.body.data(), static_cast<std::streamsize>(res.body.size()));
			out.close();
			if (!out) {
				cleanup();
				return "couldn't write " + f.name;
			}
			staged.push_back(p);
		}

		// Swap: current -> .old, .new -> current. Undo everything if any step fails.
		std::vector<std::pair<std::filesystem::path, bool>> done;// target, had an original
		std::error_code ec;
		for (const auto &f: list->files) {
			const auto target = dir / f.name, old = dir / (f.name + ".old"), fresh = dir / (f.name + ".new");
			std::filesystem::remove(old, ec);
			const bool had = std::filesystem::exists(target);
			if (had) std::filesystem::rename(target, old, ec);
			if (!ec) std::filesystem::rename(fresh, target, ec);
			if (ec) {
				const std::string why = ec.message();
				if (had && !std::filesystem::exists(target)) std::filesystem::rename(old, target, ec);
				for (auto &[t, h]: done) {
					std::filesystem::remove(t, ec);
					if (h) std::filesystem::rename(t.string() + ".old", t, ec);
				}
				cleanup();
				return "couldn't replace " + f.name + " (" + why + ")";
			}
			done.emplace_back(target, had);
		}
		debug::log("update: installed build {}", offer.build);
		return {};
	}

	// Removes what an earlier update left behind (the old program files, half-finished downloads).
	inline void cleanupOldFiles() {
		std::error_code ec;
		for (const auto &e: std::filesystem::directory_iterator(programDir(), ec)) {
			const auto ext = e.path().extension().string();
			if (ext == ".old" || ext == ".new") std::filesystem::remove(e.path(), ec);
		}
	}

	// Starts a fresh copy of the program, then ends this one.
	inline void restart() {
#ifdef _WIN32
		std::wstring exe = debug::detail::executablePath().wstring();
		std::wstring cmd = L"\"" + exe + L"\"";
		STARTUPINFOW si{};
		si.cb = sizeof(si);
		PROCESS_INFORMATION pi{};
		const auto dir = programDir().wstring();
		if (CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, dir.c_str(), &si, &pi)) {
			CloseHandle(pi.hThread);
			CloseHandle(pi.hProcess);
		} else {
			debug::log("update: restart failed ({})", GetLastError());
		}
		ExitProcess(0);
#endif
	}
}// namespace update
