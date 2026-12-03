#pragma once

// HTTPS downloads through Windows' own web client (WinHTTP). It uses the system's certificate store and proxy
// settings, so updates work on PCs where the bundled TLS library has trouble.

#include <string>
#include <string_view>

#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
#endif

namespace util::http {
	struct Response {
		bool ok = false;        // a response arrived (any status)
		unsigned status = 0;    // HTTP status code
		std::string body;
		std::string error;      // why it failed, when !ok
		[[nodiscard]] bool success() const { return ok && status == 200; }
	};

#ifdef _WIN32
	inline std::wstring widen(std::string_view s) {
		if (s.empty()) return {};
		const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
		std::wstring w(static_cast<size_t>(n), L'\0');
		MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
		return w;
	}

	struct Handle {
		HINTERNET h = nullptr;
		Handle(HINTERNET h) : h(h) {}
		~Handle() {
			if (h) WinHttpCloseHandle(h);
		}
		Handle(const Handle &) = delete;
		Handle &operator=(const Handle &) = delete;
		explicit operator bool() const { return h != nullptr; }
	};

	// GET a URL. Redirects (e.g. GitHub release downloads) are followed. extraHeaders: "Name: value\r\n" lines.
	inline Response get(std::string_view url, std::wstring_view extraHeaders = {}) {
		Response r;
		auto fail = [&](std::string_view what) {
			r.error = std::string{what} + " (error " + std::to_string(GetLastError()) + ")";
			return r;
		};
		Handle session{WinHttpOpen(L"ZZZ-Disc-Archiver", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0)};
		if (!session) session.h = WinHttpOpen(L"ZZZ-Disc-Archiver", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
		if (!session) return fail("WinHttpOpen failed");
		WinHttpSetTimeouts(session.h, 10000, 15000, 30000, 120000);

		std::wstring wurl = widen(url);
		URL_COMPONENTS uc{};
		uc.dwStructSize = sizeof(uc);
		uc.dwHostNameLength = static_cast<DWORD>(-1);
		uc.dwUrlPathLength = static_cast<DWORD>(-1);
		uc.dwExtraInfoLength = static_cast<DWORD>(-1);
		if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &uc)) return fail("Bad URL");
		const std::wstring host(uc.lpszHostName, uc.dwHostNameLength);
		std::wstring path(uc.lpszUrlPath, uc.dwUrlPathLength);
		if (uc.lpszExtraInfo) path.append(uc.lpszExtraInfo, uc.dwExtraInfoLength);
		if (path.empty()) path = L"/";

		Handle connection{WinHttpConnect(session.h, host.c_str(), uc.nPort, 0)};
		if (!connection) return fail("Couldn't connect");
		const DWORD flags = uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0;
		Handle request{WinHttpOpenRequest(connection.h, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags)};
		if (!request) return fail("Couldn't open the request");
		const std::wstring headers{extraHeaders};
		if (!WinHttpSendRequest(request.h, headers.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : headers.c_str(), headers.empty() ? 0 : static_cast<DWORD>(-1), WINHTTP_NO_REQUEST_DATA, 0, 0, 0))
			return fail("Couldn't send the request");
		if (!WinHttpReceiveResponse(request.h, nullptr)) return fail("No response");

		DWORD status = 0, size = sizeof(status);
		WinHttpQueryHeaders(request.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
		r.status = status;
		for (;;) {
			DWORD available = 0;
			if (!WinHttpQueryDataAvailable(request.h, &available)) return fail("Download interrupted");
			if (available == 0) break;
			const size_t old = r.body.size();
			r.body.resize(old + available);
			DWORD read = 0;
			if (!WinHttpReadData(request.h, r.body.data() + old, available, &read)) return fail("Download interrupted");
			r.body.resize(old + read);
		}
		r.ok = true;
		if (status != 200) r.error = "HTTP " + std::to_string(status);
		return r;
	}
#else
	inline Response get(std::string_view, std::wstring_view = {}) {
		return Response{.error = "Downloads are only supported on Windows"};
	}
#endif
}// namespace util::http
