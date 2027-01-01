/*
 * Added in the K-Office fork of ONLYOFFICE desktop-sdk, 2026-12-31.
 *
 * This file is free software: you can redistribute it and/or modify it under
 * the terms of the GNU Affero General Public License version 3, as published
 * by the Free Software Foundation, together with the additional terms provided
 * in the LICENSE file. It is distributed WITHOUT ANY WARRANTY.
 *
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#include "protect.h"
#include "platform.h"

#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <thread>

namespace NSProtect
{
	static const int ERROR_CONVERT = 80; // AVS_FILEUTILS_ERROR_CONVERT
	static const int FORMAT_IMAGE = 0x0400;

	// canOpen is false for formats that are saved in a way that can not be guaranteed to be encrypted
	struct CFormat { int Id; const wchar_t* Ext; bool CanOpen; };
	static const CFormat FORMATS[] = {
		{0x0041, L"docx", true}, {0x0042, L"doc", true}, {0x0043, L"odt", false}, {0x0044, L"rtf", true}, {0x0045, L"txt", true},
		{0x0081, L"pptx", true}, {0x0082, L"ppt", true}, {0x0083, L"odp", false},
		{0x0101, L"xlsx", true}, {0x0102, L"xls", true}, {0x0103, L"ods", false}, {0x0104, L"csv", true}, {0x0201, L"pdf", false},
		// only to name the format to the server
		{0x0124, L"csv", false}, {0x0209, L"pdf", false}, {0x0057, L"pdf", false},
		{0x0046, L"html", false}, {0x0048, L"epub", false}, {0x0049, L"fb2", false}, {0x004b, L"docm", false}, {0x004c, L"dotx", false}, {0x004f, L"ott", false},
		{0x005c, L"md", false}, {0x0084, L"ppsx", false}, {0x0085, L"pptm", false}, {0x0087, L"potx", false}, {0x008a, L"otp", false},
		{0x0105, L"xlsm", false}, {0x0106, L"xltx", false}, {0x0108, L"xlsb", false}, {0x010a, L"ots", false}, {0x0114, L"tsv", false}};

	static std::wstring g_sDataDir, g_sRecoverDir;

	static std::string Trim(const std::string& s)
	{
		size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
		return a == std::string::npos ? "" : s.substr(a, b - a + 1);
	}
	static std::wstring FromUtf8(const std::string& s)
	{
		std::wstring w;
		for (size_t i = 0; i < s.size();)
		{
			unsigned char c = s[i];
			int n = c < 0x80 ? 0 : (c >> 5) == 6 ? 1 : (c >> 4) == 14 ? 2 : (c >> 3) == 30 ? 3 : -1;
			if (n < 0 || i + n >= s.size() + (n == 0 ? 1 : 0)) { ++i; continue; }
			unsigned long u = n == 0 ? c : c & (0x3F >> n);
			for (int k = 1; k <= n; ++k) u = (u << 6) | (s[i + k] & 0x3F);
			i += n + 1;
			if (sizeof(wchar_t) == 2 && u > 0xFFFF) { u -= 0x10000; w += (wchar_t)(0xD800 + (u >> 10)); w += (wchar_t)(0xDC00 + (u & 0x3FF)); }
			else w += (wchar_t)u;
		}
		return w;
	}
	static std::string ToUtf8(const std::wstring& w)
	{
		std::string s;
		for (size_t i = 0; i < w.size(); ++i)
		{
			unsigned long u = (unsigned long)w[i];
			if (sizeof(wchar_t) == 2 && u >= 0xD800 && u < 0xDC00 && i + 1 < w.size()) u = 0x10000 + ((u - 0xD800) << 10) + ((unsigned long)w[++i] - 0xDC00);
			if (u < 0x80) s += (char)u;
			else if (u < 0x800) { s += (char)(0xC0 | (u >> 6)); s += (char)(0x80 | (u & 0x3F)); }
			else if (u < 0x10000) { s += (char)(0xE0 | (u >> 12)); s += (char)(0x80 | ((u >> 6) & 0x3F)); s += (char)(0x80 | (u & 0x3F)); }
			else { s += (char)(0xF0 | (u >> 18)); s += (char)(0x80 | ((u >> 12) & 0x3F)); s += (char)(0x80 | ((u >> 6) & 0x3F)); s += (char)(0x80 | (u & 0x3F)); }
		}
		return s;
	}
	static std::string UrlEncode(const std::string& s)
	{
		std::string o; char b[4];
		for (unsigned char c : s)
			if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-' || c == '_' || c == '.' || c == '~') o += (char)c;
			else { snprintf(b, sizeof b, "%%%02X", c); o += b; }
		return o;
	}

	static const CConfig& Config()
	{
		static const CConfig oConfig = [] {
			CConfig c; c.Api = "/api"; c.Login = "/login"; c.Cookie = "session"; c.Name = L"K-Office";
			std::string s; Platform::Read(Platform::ConfigPath(), s);
			if (0 == s.compare(0, 3, "\xEF\xBB\xBF")) s.erase(0, 3);
			for (size_t i = 0, e; i < s.size(); i = e + 1)
			{
				if ((e = s.find('\n', i)) == std::string::npos) e = s.size();
				std::string l = s.substr(i, e - i); size_t q = l.find('=');
				if (q == std::string::npos || Trim(l)[0] == '#') continue;
				std::string k = Trim(l.substr(0, q)), v = Trim(l.substr(q + 1));
				if (k == "server") { while (!v.empty() && v.back() == '/') v.pop_back(); c.Server = v; }
				else if (k == "api") c.Api = v; else if (k == "login") c.Login = v; else if (k == "cookie") c.Cookie = v;
				else if (k == "magic") c.Magic = v; else if (k == "name") c.Name = FromUtf8(v);
			}
			return c;
		}();
		return oConfig;
	}

	static std::wstring BaseName(const std::wstring& s) { size_t i = s.find_last_of(L"/\\"); return i == std::wstring::npos ? s : s.substr(i + 1); }
	static std::wstring Extension(const std::wstring& s)
	{
		std::wstring n = BaseName(s), e; size_t d = n.rfind(L'.');
		if (d != std::wstring::npos) for (wchar_t c : n.substr(d + 1)) e += (c >= L'A' && c <= L'Z') ? (wchar_t)(c + 32) : c;
		return e;
	}
	static bool Under(const std::wstring& sFile, const std::wstring& sDir)
	{
		size_t i = sFile.find_last_of(L"/\\");
		if (sDir.empty() || i == std::wstring::npos) return false;
		const std::wstring a = Platform::Normalize(sFile.substr(0, i)), b = Platform::Normalize(sDir);
		return !b.empty() && 0 == a.compare(0, b.size(), b) && (a.size() == b.size() || a[b.size()] == L'/' || a[b.size()] == L'\\');
	}
	bool IsWorkFile(const std::wstring& sFile) { return Under(sFile, g_sDataDir) || Under(sFile, g_sRecoverDir) || Under(sFile, Platform::TempDir()); }

	// ---------------------------------------------------------------- server

	// Text shown to the user when an operation fails
	struct CFailure { std::wstring Text; };
	static std::mutex g_oLoginLock, g_oCookieLock;
	static std::string g_sCookie; static bool g_bLoaded = false;

	static std::string GetCookie()
	{
		std::lock_guard<std::mutex> l(g_oCookieLock);
		if (!g_bLoaded) { g_sCookie = Platform::LoadSession(Config()); g_bLoaded = true; }
		return g_sCookie;
	}
	static const wchar_t* const NO_CONNECTION = L"문서 보안 서버에 연결하지 못했습니다. 네트워크를 확인한 뒤 다시 시도하세요.";

	struct CLogin : Platform::ILogin
	{
		std::string Cookie;
		std::wstring Try(const std::string& sUser, const std::string& sPassword) override
		{
			CResponse r = Platform::Request(Config(), "POST", Config().Login, "application/x-www-form-urlencoded",
											"uid=" + UrlEncode(sUser) + "&pw=" + UrlEncode(sPassword), "", 30);
			if (r.Status == 302 && !r.Cookie.empty()) { Cookie = r.Cookie; return L""; }
			switch (r.Status)
			{
			case 0: return NO_CONNECTION;
			case 400: case 401: return L"아이디 또는 비밀번호가 맞지 않습니다.";
			case 429: return L"로그인 실패가 많아 잠시 잠겼습니다. 15분 뒤 다시 시도하세요.";
			case 502: return L"로그인 서버에 연결하지 못했습니다. 잠시 뒤 다시 시도하세요.";
			}
			return L"로그인하지 못했습니다. (오류 " + std::to_wstring(r.Status) + L")";
		}
	};
	// Several operations may ask at once: only one window is shown
	static void Renew(const std::string& sOld)
	{
		std::lock_guard<std::mutex> l(g_oLoginLock);
		std::string sNow = GetCookie();
		if (sNow != sOld && !sNow.empty()) return;
		CLogin oLogin;
		if (!Platform::AskLogin(Config(), &oLogin)) throw CFailure{L"로그인하지 않아 처리하지 못했습니다."};
		Platform::SaveSession(Config(), oLogin.Cookie);
		std::lock_guard<std::mutex> l2(g_oCookieLock); g_sCookie = oLogin.Cookie;
	}
	static bool HasMagic(const std::string& s) { const std::string& m = Config().Magic; return !m.empty() && 0 == s.compare(0, m.size(), m); }

	// {"error":"..."} from the server
	static std::wstring ServerError(const std::string& s)
	{
		size_t i = s.find("\"error\""); if (i == std::string::npos || (i = s.find(':', i)) == std::string::npos || (i = s.find('"', i)) == std::string::npos) return L"";
		std::string o;
		for (++i; i < s.size() && s[i] != '"'; ++i)
		{
			if (s[i] != '\\' || i + 1 >= s.size()) { o += s[i]; continue; }
			char c = s[++i];
			if (c == 'n') o += '\n'; else if (c == 'u' && i + 4 < s.size()) { o += ToUtf8(std::wstring(1, (wchar_t)strtoul(s.substr(i + 1, 4).c_str(), nullptr, 16))); i += 4; } else o += c;
		}
		return FromUtf8(o);
	}
	static std::string Call(const char* sOperation, const std::string& sData, const std::wstring& sName)
	{
		const CConfig& c = Config(); const bool bEncrypt = sOperation[0] == 'e';
		if (!c.IsValid()) throw CFailure{L"문서 보안 설정(protect.ini)을 읽지 못했습니다. 프로그램을 다시 설치하세요."};
		for (int i = 0; i < 3; ++i)
		{
			std::string sCookie = GetCookie();
			CResponse r = Platform::Request(c, "POST", c.Api + "/" + sOperation + "?name=" + UrlEncode(ToUtf8(sName)), "application/octet-stream", sData, sCookie, 150);
			if (r.Status == 401) { Renew(sCookie); continue; }
			if (r.Status == 0) throw CFailure{NO_CONNECTION};
			if (r.Status == 200 && !r.Body.empty() && HasMagic(r.Body) == bEncrypt) return r.Body;
			std::wstring e = r.Status == 200 ? L"" : ServerError(r.Body);
			throw CFailure{!e.empty() ? e : L"서버가 올바른 문서를 돌려주지 않았습니다. (오류 " + std::to_wstring(r.Status) + L")"};
		}
		throw CFailure{L"로그인을 확인하지 못했습니다."};
	}
	static bool Process(const char* sOperation, const std::wstring& sFrom, const std::wstring& sTo, const std::wstring& sName)
	{
		const bool bEncrypt = sOperation[0] == 'e';
		try
		{
			std::string s; const std::wstring sFail = L"파일을 읽거나 쓰지 못했습니다.";
			if (!Platform::Read(sFrom, s)) throw CFailure{sFail};
			if (!Platform::Write(sTo, Call(sOperation, s, sName))) throw CFailure{sFail};
			return true;
		}
		catch (const CFailure& e)
		{
			Platform::ShowError(bEncrypt ? L"저장하지 못했습니다" : L"암호화된 문서를 열지 못했습니다",
								bEncrypt ? e.Text + L"\n\n원래 파일은 바뀌지 않았습니다. 창을 닫지 말고 다시 저장하세요." : e.Text);
			return false;
		}
	}

	// ---------------------------------------------------------------- interface

	void Init(const std::wstring& sDataDir, const std::wstring& sRecoverDir) { g_sDataDir = sDataDir; g_sRecoverDir = sRecoverDir; }

	bool IsProtected(const std::wstring& sFile)
	{
		const std::string& m = Config().Magic; std::string s;
		return !m.empty() && Platform::Read(sFile, s, m.size()) && s == m;
	}
	// The content can not be examined and a guess (xlsx taken for csv) would lose data on saving
	int GetFormat(const std::wstring& sFile)
	{
		std::wstring e = Extension(sFile);
		for (const CFormat& f : FORMATS) if (f.CanOpen && e == f.Ext) return f.Id;
		return 0;
	}
	bool Encrypt(const std::wstring& sFrom, const std::wstring& sTo, const std::wstring& sName) { return Process("encrypt", sFrom, sTo, BaseName(sName)); }
	bool Decrypt(const std::wstring& sFrom, const std::wstring& sTo, const std::wstring& sName) { return Process("decrypt", sFrom, sTo, BaseName(sName)); }

	// ---------------------------------------------------------------- allowed formats

	static const wchar_t* const ORIGIN = L"/protected.info"; // extension of the protected file a working folder belongs to

	static bool IsSameFormat(const std::wstring& sFrom, const std::wstring& sTo)
	{
		return sTo == L"pdf" || sFrom == sTo || (sFrom == L"doc" && sTo == L"docx") || (sFrom == L"xls" && sTo == L"xlsx") || (sFrom == L"ppt" && sTo == L"pptx");
	}
	static std::wstring FormatExtension(int nFormat)
	{
		for (const CFormat& f : FORMATS) if (f.Id == nFormat) return f.Ext;
		return L"";
	}
	static void SetOrigin(const std::wstring& sWorkDir, const std::wstring& sExt) { if (Under(sWorkDir + ORIGIN, g_sRecoverDir)) Platform::Write(sWorkDir + ORIGIN, ToUtf8(sExt)); }

	bool IsAllowedFormat(const std::wstring& sSource, const std::wstring& sWorkDir, int nFormat)
	{
		std::string s; const bool bKnown = !sWorkDir.empty() && Platform::Read(sWorkDir + ORIGIN, s) && !s.empty();
		std::wstring sExt = FromUtf8(s);
		if (IsProtected(sSource))
		{
			// a new document that has been saved since it was opened is protected too
			if (sExt != Extension(sSource)) SetOrigin(sWorkDir, Extension(sSource));
			sExt = Extension(sSource);
		}
		else if (!bKnown) return true;
		return IsSameFormat(sExt, FormatExtension(nFormat));
	}
	void ReportFormatBlocked(const std::wstring& sSource)
	{
		std::wstring e = Extension(sSource); if (e == L"doc" || e == L"ppt") e += L"x";
		const std::wstring sText = L"암호화된 문서는 원래 형식(" + e + L")과 PDF로만 저장할 수 있습니다.";
		std::thread([sText] { Platform::ShowError(L"저장하지 않았습니다", sText); }).detach(); // must not block the thread of the window
	}

	bool Copy(const std::wstring& sFrom, const std::wstring& sTo)
	{
		const bool bToWork = IsWorkFile(sTo);
		if (bToWork && IsProtected(sFrom))
		{
			if (!Decrypt(sFrom, sTo, sFrom)) return false;
			SetOrigin(sTo.substr(0, sTo.find_last_of(L"/\\")), Extension(sFrom));
			return true;
		}
		if (!bToWork && IsWorkFile(sFrom) && !IsProtected(sFrom)) return Encrypt(sFrom, sTo, sTo);
		return Platform::CopyFile(sFrom, sTo);
	}
	void ReportDownloadBlocked()
	{
		std::thread([] { Platform::ShowError(L"저장하지 않았습니다", L"그림이나 웹 페이지 형식은 암호화할 수 없어 저장하지 않았습니다. 원래 형식이나 PDF로 저장하세요."); }).detach(); // must not block the thread of the window
	}
	void ReportImageBlocked()
	{
		Platform::ShowError(L"저장하지 못했습니다", L"그림 형식은 암호화할 수 없어 저장하지 않았습니다. PDF나 Office 형식으로 저장하세요.");
	}
	bool Save(const std::wstring& sFrom, const std::wstring& sTo) { return IsProtected(sFrom) ? Platform::CopyFile(sFrom, sTo) : Encrypt(sFrom, sTo, sTo); }

	CTempFile::CTempFile() : m_sDir(Platform::MakePrivateDir()) { if (!m_sDir.empty()) m_sFile = m_sDir + L"/out"; }
	CTempFile::~CTempFile() { if (!m_sDir.empty()) { Platform::RemoveFile(m_sFile); Platform::RemoveDir(m_sDir); } }

	// ---------------------------------------------------------------- converter

	struct CParams
	{
		std::string x;
		bool Find(const std::string& t, size_t& a, size_t& n) const
		{
			if ((a = x.find("<" + t + ">")) == std::string::npos) return false;
			a += t.size() + 2; size_t b = x.find("</" + t + ">", a); if (b == std::string::npos) return false; n = b - a; return true;
		}
		std::wstring Get(const std::string& t) const
		{
			size_t a, n; if (!Find(t, a, n)) return L"";
			std::string s = x.substr(a, n);
			static const char* const E[][2] = {{"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""}, {"&apos;", "'"}, {"&#39;", "'"}, {"&#xA;", "\n"}, {"&amp;", "&"}};
			for (auto& e : E) for (size_t i = 0; (i = s.find(e[0], i)) != std::string::npos; ++i) s.replace(i, std::string(e[0]).size(), e[1]);
			return FromUtf8(s);
		}
		bool Set(const std::string& t, const std::wstring& v)
		{
			size_t a, n; if (!Find(t, a, n)) return false;
			std::string o; for (char c : ToUtf8(v)) { if (c == '&') o += "&amp;"; else if (c == '<') o += "&lt;"; else if (c == '>') o += "&gt;"; else if (c == '"') o += "&quot;"; else o += c; }
			x.replace(a, n, o); return true;
		}
	};

	int Convert(const std::wstring& sParamsFile, bool bIsUserFile, const std::function<int(const std::wstring&)>& fRun)
	{
		CParams p; if (!Platform::Read(sParamsFile, p.x)) return ERROR_CONVERT;
		const std::wstring sTo = p.Get("m_sFileTo"), sFrom = p.Get("m_sFileFrom"), sToExt = Extension(sTo);
		if (sTo.empty()) return fRun(sParamsFile);

		const bool bUser = bIsUserFile || !IsWorkFile(sTo);
		const bool bLocked = IsProtected(sFrom);
		if (!bUser && !bLocked) return fRun(sParamsFile);

		const int nFormat = (int)wcstol(p.Get("m_nFormatTo").c_str(), nullptr, 10);
		if (bUser && (nFormat & FORMAT_IMAGE)) { ReportImageBlocked(); return ERROR_CONVERT; }
		if (bUser && bLocked && !IsSameFormat(Extension(sFrom), FormatExtension(nFormat))) { ReportFormatBlocked(sFrom); return ERROR_CONVERT; }

		const std::wstring d = Platform::MakePrivateDir(); if (d.empty()) return ERROR_CONVERT;
		const std::wstring sIn = d + L"/in-" + BaseName(sFrom), sOut = d + L"/out", sParams = d + L"/params.xml";
		int nCode = ERROR_CONVERT;
		if ((!bUser || p.Set("m_sFileTo", sOut)) && (!bLocked || (Decrypt(sFrom, sIn, sFrom) && p.Set("m_sFileFrom", sIn))) && Platform::Write(sParams, p.x))
		{
			nCode = fRun(sParams);
			if (0 == nCode && bUser)
			{
				// temporary names have no extension, the format is known by its number
				std::wstring e = sToExt; for (const CFormat& f : FORMATS) if (f.Id == nFormat) { e = f.Ext; break; }
				if (!Encrypt(sOut, sTo, sToExt == e ? sTo : L"document." + e) || !IsProtected(sTo)) nCode = ERROR_CONVERT;
			}
		}
		Platform::RemoveFile(sIn); Platform::RemoveFile(sOut); Platform::RemoveFile(sParams); Platform::RemoveDir(d);
		return nCode;
	}
}
