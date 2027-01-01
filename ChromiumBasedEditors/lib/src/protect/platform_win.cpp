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

#ifdef _WIN32
#include "platform.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dpapi.h>
#include <winhttp.h>

#ifdef _MSC_VER
#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "crypt32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "advapi32.lib")
#endif
#undef CopyFile

namespace NSProtect { namespace Platform
{
	static std::wstring Slashes(std::wstring s) { for (wchar_t& c : s) if (c == L'/') c = L'\\'; return s; }
	// Long paths need the \\?\ prefix
	static std::wstring Full(const std::wstring& p)
	{
		std::wstring s = Slashes(p);
		if (s.size() < 240 || 0 == s.compare(0, 4, L"\\\\?\\")) return s;
		return 0 == s.compare(0, 2, L"\\\\") ? L"\\\\?\\UNC\\" + s.substr(2) : L"\\\\?\\" + s;
	}
	static std::wstring Env(const wchar_t* k) { std::wstring b(32768, 0); DWORD n = GetEnvironmentVariableW(k, &b[0], 32768); b.resize(n < 32768 ? n : 0); return b; }
	static std::wstring Wide(const std::string& s) { int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0); std::wstring w(n, 0); if (n) MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n); return w; }
	static std::string Utf8(const std::wstring& w) { int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr); std::string s(n, 0); if (n) WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr); return s; }
	static HMODULE Module() { HMODULE m = nullptr; GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&Module, &m); return m; }

	std::wstring ConfigPath() { wchar_t b[32768]; DWORD n = GetModuleFileNameW(Module(), b, 32768); std::wstring s(b, n); return s.substr(0, s.rfind(L'\\') + 1) + L"protect.ini"; }
	std::wstring TempDir() { wchar_t b[MAX_PATH + 1]; DWORD n = GetTempPathW(MAX_PATH + 1, b); return n && n <= MAX_PATH ? std::wstring(b, n) : L""; }
	std::wstring Normalize(const std::wstring& p)
	{
		std::wstring s = Slashes(p);
		if (0 == s.compare(0, 8, L"\\\\?\\UNC\\")) s = L"\\\\" + s.substr(8); else if (0 == s.compare(0, 4, L"\\\\?\\")) s = s.substr(4);
		wchar_t b[32768]; DWORD n = GetFullPathNameW(s.c_str(), 32768, b, nullptr); if (n && n < 32768) s.assign(b, n);
		n = GetLongPathNameW(s.c_str(), b, 32768); if (n && n < 32768) s.assign(b, n);
		while (!s.empty() && s.back() == L'\\') s.pop_back();
		if (!s.empty()) CharLowerBuffW(&s[0], (DWORD)s.size());
		return s;
	}
	// The temporary folder of a user can be read only by that user and by administrators
	std::wstring MakePrivateDir()
	{
		static LONG n = 0; LARGE_INTEGER t; QueryPerformanceCounter(&t);
		std::wstring d = TempDir() + L"koffice." + std::to_wstring(GetCurrentProcessId()) + L"." + std::to_wstring(t.QuadPart) + L"." + std::to_wstring(InterlockedIncrement(&n));
		return CreateDirectoryW(Full(d).c_str(), nullptr) ? d : L"";
	}
	void RemoveDir(const std::wstring& s) { RemoveDirectoryW(Full(s).c_str()); }
	void RemoveFile(const std::wstring& s) { DeleteFileW(Full(s).c_str()); }

	bool Read(const std::wstring& sFile, std::string& s, size_t nMax)
	{
		HANDLE f = CreateFileW(Full(sFile).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
		if (f == INVALID_HANDLE_VALUE) return false;
		LARGE_INTEGER z; bool ok = GetFileSizeEx(f, &z) && z.QuadPart < 0x7FFFFFFF; size_t n = ok ? (size_t)z.QuadPart : 0, i = 0;
		if (nMax && n > nMax) n = nMax;
		s.resize(n);
		while (ok && i < n) { DWORD k = 0; ok = ReadFile(f, &s[i], (DWORD)(n - i), &k, nullptr) && k; i += k; }
		CloseHandle(f); return ok;
	}
	bool Write(const std::wstring& sFile, const std::string& s)
	{
		static LONG c = 0;
		std::wstring to = Full(sFile), t = to + L"." + std::to_wstring(GetCurrentProcessId()) + L"." + std::to_wstring(InterlockedIncrement(&c)) + L".tmp";
		HANDLE f = CreateFileW(t.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (f == INVALID_HANDLE_VALUE) return false;
		bool ok = true; size_t i = 0;
		while (ok && i < s.size()) { DWORD k = 0; ok = WriteFile(f, &s[i], (DWORD)(s.size() - i), &k, nullptr) && k; i += k; }
		ok = FlushFileBuffers(f) && ok; CloseHandle(f);
		ok = ok && MoveFileExW(t.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING);
		if (!ok) DeleteFileW(t.c_str());
		return ok;
	}
	bool CopyFile(const std::wstring& a, const std::wstring& b) { return CopyFileW(Full(a).c_str(), Full(b).c_str(), FALSE) != 0; }

	// ---------------------------------------------------------------- network

	struct CHandle { HINTERNET h; CHandle(HINTERNET _h) : h(_h) {} ~CHandle() { if (h) WinHttpCloseHandle(h); } operator HINTERNET() const { return h; } };

	CResponse Request(const CConfig& c, const char* sMethod, const std::string& sPath, const std::string& sType, const std::string& sBody, const std::string& sCookie, int nSec)
	{
		CResponse r; URL_COMPONENTS u{}; u.dwStructSize = sizeof u; u.dwHostNameLength = u.dwSchemeLength = (DWORD)-1;
		std::wstring sUrl = Wide(c.Server); if (!WinHttpCrackUrl(sUrl.c_str(), 0, 0, &u)) return r;
		// An internal server: neither the proxy nor its discovery is needed
		CHandle s(WinHttpOpen(L"K-Office Desktop", WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0)); if (!s) return r;
		WinHttpSetTimeouts(s, 10000, 10000, nSec * 1000, nSec * 1000);
		CHandle n(WinHttpConnect(s, std::wstring(u.lpszHostName, u.dwHostNameLength).c_str(), u.nPort, 0)); if (!n) return r;
		CHandle q(WinHttpOpenRequest(n, Wide(sMethod).c_str(), Wide(sPath).c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, u.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0)); if (!q) return r;
		// The session must not follow a redirect to another address
		DWORD off = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES; WinHttpSetOption(q, WINHTTP_OPTION_DISABLE_FEATURE, &off, sizeof off);
		std::wstring h = L"X-KOffice-Desktop: 1\r\n"; if (!sType.empty()) h += L"Content-Type: " + Wide(sType) + L"\r\n"; if (!sCookie.empty()) h += L"Cookie: " + Wide(sCookie) + L"\r\n";
		if (!WinHttpSendRequest(q, h.c_str(), (DWORD)-1, (LPVOID)sBody.data(), (DWORD)sBody.size(), (DWORD)sBody.size(), 0) || !WinHttpReceiveResponse(q, nullptr)) return r;
		DWORD st = 0, z = sizeof st; if (!WinHttpQueryHeaders(q, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &st, &z, WINHTTP_NO_HEADER_INDEX)) return r;
		for (DWORD i = 0;;)
		{
			wchar_t b[4096]; z = sizeof b; if (!WinHttpQueryHeaders(q, WINHTTP_QUERY_SET_COOKIE, WINHTTP_HEADER_NAME_BY_INDEX, b, &z, &i)) break;
			std::string v = Utf8(std::wstring(b, z / sizeof(wchar_t))); v = v.substr(0, v.find(';')); if (0 == v.compare(0, c.Cookie.size(), c.Cookie)) r.Cookie = v;
		}
		for (DWORD k;;)
		{
			char b[65536]; if (!WinHttpReadData(q, b, sizeof b, &k)) { r.Body.clear(); return r; }   // broken off: no answer
			if (!k) break;
			r.Body.append(b, k);
		}
		// A connection closed early looks like the end of the data
		wchar_t l[32]; z = sizeof l; if (WinHttpQueryHeaders(q, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX, l, &z, WINHTTP_NO_HEADER_INDEX) && _wcstoui64(l, nullptr, 10) != r.Body.size()) return r;
		r.Status = (int)st; return r;
	}

	// ---------------------------------------------------------------- session

	static const wchar_t* const KEY = L"Software\\K-Office Desktop";
	static std::wstring SessionFile() { return Env(L"LOCALAPPDATA") + L"\\K-Office Desktop\\session"; }
	// The address is part of the key, so a session is never sent to another server
	static bool Crypt(bool bProtect, const CConfig& c, const std::string& in, std::string& out)
	{
		DATA_BLOB a{(DWORD)in.size(), (BYTE*)in.data()}, e{(DWORD)c.Server.size(), (BYTE*)c.Server.data()}, b{};
		if (!(bProtect ? CryptProtectData(&a, nullptr, &e, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &b) : CryptUnprotectData(&a, nullptr, &e, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &b))) return false;
		out.assign((char*)b.pbData, b.cbData); LocalFree(b.pbData); return true;
	}
	std::string LoadSession(const CConfig& c) { std::string s, o; return Read(SessionFile(), s) && Crypt(false, c, s, o) ? o : ""; }
	void SaveSession(const CConfig& c, const std::string& v)
	{
		std::string o; std::wstring f = SessionFile(); CreateDirectoryW(f.substr(0, f.rfind(L'\\')).c_str(), nullptr);
		if (Crypt(true, c, v, o)) Write(f, o);
	}

	// ---------------------------------------------------------------- windows

	void ShowError(const std::wstring& sTitle, const std::wstring& sText) { MessageBoxW(nullptr, sText.c_str(), sTitle.c_str(), MB_OK | MB_ICONWARNING | MB_TOPMOST | MB_SETFOREGROUND); }

	enum { ID_USER = 101, ID_PASS, ID_NOTE, ID_TEXT, ID_L1, ID_L2 };
	struct CLoginWindow
	{
		const CConfig& Config; ILogin* Login; HWND Wnd = nullptr, Focus = nullptr; HFONT Font = nullptr; int Dpi = 96; bool Ok = false, Busy = false; std::string User, Pass; std::wstring Error;
		CLoginWindow(const CConfig& c, ILogin* l) : Config(c), Login(l) {}
		int S(int v) const { return MulDiv(v, Dpi, 96); }
		HWND Add(const wchar_t* sClass, const wchar_t* sText, DWORD nStyle, DWORD nEx, int nId) { HWND h = CreateWindowExW(nEx, sClass, sText, WS_CHILD | WS_VISIBLE | nStyle, 0, 0, 0, 0, Wnd, (HMENU)(INT_PTR)nId, Module(), nullptr); SendMessageW(h, WM_SETFONT, (WPARAM)Font, FALSE); return h; }
		int Place(int nId, int y, int h) { SetWindowPos(GetDlgItem(Wnd, nId), nullptr, S(20), y, S(300), h, SWP_NOZORDER); return y + h; }
		int Height(int nId)
		{
			wchar_t b[1024]; int n = GetDlgItemTextW(Wnd, nId, b, 1024); RECT r{0, 0, S(300), 0}; HDC d = GetDC(Wnd); HGDIOBJ o = SelectObject(d, Font);
			DrawTextW(d, b, n, &r, DT_CALCRECT | DT_WORDBREAK); SelectObject(d, o); ReleaseDC(Wnd, d); return n ? r.bottom + 2 : 0;
		}
		void Layout()
		{
			int y = Place(ID_TEXT, S(16), Height(ID_TEXT)) + S(10), e = Height(ID_NOTE); if (e) y = Place(ID_NOTE, y, e) + S(8); else Place(ID_NOTE, y, 0);
			y = Place(ID_L1, y, S(18)); y = Place(ID_USER, y, S(25)) + S(8); y = Place(ID_L2, y, S(18)); y = Place(ID_PASS, y, S(25)) + S(16);
			SetWindowPos(GetDlgItem(Wnd, IDOK), nullptr, S(136), y, S(88), S(28), SWP_NOZORDER); SetWindowPos(GetDlgItem(Wnd, IDCANCEL), nullptr, S(232), y, S(88), S(28), SWP_NOZORDER);
			RECT r{0, 0, S(340), y + S(44)}; AdjustWindowRectEx(&r, (DWORD)GetWindowLongPtrW(Wnd, GWL_STYLE), FALSE, (DWORD)GetWindowLongPtrW(Wnd, GWL_EXSTYLE));
			int w = r.right - r.left, h = r.bottom - r.top; SetWindowPos(Wnd, HWND_TOPMOST, (GetSystemMetrics(SM_CXSCREEN) - w) / 2, (GetSystemMetrics(SM_CYSCREEN) - h) / 2, w, h, 0); InvalidateRect(Wnd, nullptr, TRUE);
		}
		std::string Text(int nId) { wchar_t b[512]; int n = GetDlgItemTextW(Wnd, nId, b, 512); std::string s = Utf8(std::wstring(b, n)); SecureZeroMemory(b, sizeof b); return s; }
		void Enable(bool b) { Busy = !b; for (int i : {(int)ID_USER, (int)ID_PASS, (int)IDOK, (int)IDCANCEL}) EnableWindow(GetDlgItem(Wnd, i), b); }
		static DWORD WINAPI Work(LPVOID p) { CLoginWindow* t = (CLoginWindow*)p; t->Error = t->Login->Try(t->User, t->Pass); PostMessageW(t->Wnd, WM_APP, 0, 0); return 0; }
		void Start()
		{
			User = Text(ID_USER); Pass = Text(ID_PASS); size_t a = User.find_first_not_of(' '), b = User.find_last_not_of(' '); User = a == std::string::npos ? "" : User.substr(a, b - a + 1);
			Enable(false); HANDLE h = CreateThread(nullptr, 0, Work, this, 0, nullptr); if (h) CloseHandle(h); else Enable(true);
		}
		void Done()
		{
			if (!Pass.empty()) SecureZeroMemory(&Pass[0], Pass.size());
			Pass.clear(); Enable(true);
			if (Error.empty()) { std::wstring u = Wide(User); RegSetKeyValueW(HKEY_CURRENT_USER, KEY, L"Uid", REG_SZ, u.c_str(), (DWORD)((u.size() + 1) * sizeof(wchar_t))); Ok = true; DestroyWindow(Wnd); return; }
			SetDlgItemTextW(Wnd, ID_NOTE, Error.c_str()); SetDlgItemTextW(Wnd, ID_PASS, L""); Layout(); Focus = GetDlgItem(Wnd, ID_PASS); SetFocus(Focus);
		}
		static LRESULT CALLBACK Proc(HWND w, UINT m, WPARAM a, LPARAM b)
		{
			CLoginWindow* t = (CLoginWindow*)GetWindowLongPtrW(w, GWLP_USERDATA);
			if (t) switch (m)
			{
			case WM_COMMAND: if (LOWORD(a) == IDOK && !t->Busy) t->Start(); else if (LOWORD(a) == IDCANCEL && !t->Busy) DestroyWindow(w); return 0;
			// DefWindowProc would leave the focus on the window itself after switching back from another program
			case WM_ACTIVATE: if (LOWORD(a) == WA_INACTIVE) { HWND f = GetFocus(); if (f && IsChild(w, f)) t->Focus = f; } else if (t->Focus) SetFocus(t->Focus); return 0;
			case WM_CLOSE: if (!t->Busy) DestroyWindow(w); return 0;
			case WM_APP: t->Done(); return 0;
			case WM_CTLCOLORSTATIC: SetTextColor((HDC)a, (HWND)b == GetDlgItem(w, ID_NOTE) ? RGB(178, 34, 34) : GetSysColor(COLOR_WINDOWTEXT)); SetBkMode((HDC)a, TRANSPARENT); return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
			case WM_DESTROY: t->Wnd = nullptr; return 0;
			}
			return DefWindowProcW(w, m, a, b);
		}
	};
	bool AskLogin(const CConfig& c, ILogin* pLogin)
	{
		CLoginWindow t(c, pLogin); HMODULE m = Module(); WNDCLASSEXW k{}; k.cbSize = sizeof k; k.lpfnWndProc = CLoginWindow::Proc; k.hInstance = m; k.lpszClassName = L"KOfficeLogin"; k.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
		k.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW); wchar_t e[MAX_PATH]; GetModuleFileNameW(nullptr, e, MAX_PATH); WORD z = 0; k.hIcon = ExtractAssociatedIconW(m, e, &z); RegisterClassExW(&k);
		HDC d = GetDC(nullptr); t.Dpi = GetDeviceCaps(d, LOGPIXELSX); ReleaseDC(nullptr, d);
		NONCLIENTMETRICSW n{}; n.cbSize = sizeof n; SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof n, &n, 0); t.Font = CreateFontIndirectW(&n.lfMessageFont);
		t.Wnd = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_TOPMOST | WS_EX_APPWINDOW | WS_EX_CONTROLPARENT, k.lpszClassName, (c.Name + L" 로그인").c_str(), WS_POPUP | WS_CAPTION | WS_SYSMENU, 0, 0, 0, 0, nullptr, nullptr, m, nullptr);
		if (!t.Wnd) { DeleteObject(t.Font); return false; }
		SetWindowLongPtrW(t.Wnd, GWLP_USERDATA, (LONG_PTR)&t);
		std::wstring sText = L"암호화된 문서를 열고 저장하려면 로그인해야 합니다."; if (0 == c.Server.compare(0, 5, "http:")) sText += L"\n시험용 주소입니다. 실제 비밀번호는 넣지 마세요.";
		t.Add(L"STATIC", sText.c_str(), SS_NOPREFIX, 0, ID_TEXT); t.Add(L"STATIC", L"", SS_NOPREFIX, 0, ID_NOTE);
		t.Add(L"STATIC", L"아이디", 0, 0, ID_L1); HWND u = t.Add(L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE, ID_USER); t.Add(L"STATIC", L"비밀번호", 0, 0, ID_L2); HWND p = t.Add(L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL | ES_PASSWORD, WS_EX_CLIENTEDGE, ID_PASS);
		t.Add(L"BUTTON", L"로그인", WS_TABSTOP | BS_DEFPUSHBUTTON, 0, IDOK); t.Add(L"BUTTON", L"취소", WS_TABSTOP, 0, IDCANCEL);
		wchar_t b[128] = L""; DWORD s = sizeof b; RegGetValueW(HKEY_CURRENT_USER, KEY, L"Uid", RRF_RT_REG_SZ, nullptr, b, &s); SetWindowTextW(u, b);
		t.Layout(); ShowWindow(t.Wnd, SW_SHOW); SetForegroundWindow(t.Wnd); t.Focus = b[0] ? p : u; SetFocus(t.Focus);
		MSG g; while (t.Wnd && GetMessageW(&g, nullptr, 0, 0) > 0) if (!t.Wnd || !IsDialogMessageW(t.Wnd, &g)) { TranslateMessage(&g); DispatchMessageW(&g); }
		DeleteObject(t.Font); return t.Ok;
	}
}}
#endif // _WIN32
