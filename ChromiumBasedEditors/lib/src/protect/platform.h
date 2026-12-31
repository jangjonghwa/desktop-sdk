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

// Platform part of protect.cpp. All paths are full paths.

#ifndef ASC_PROTECT_PLATFORM_H
#define ASC_PROTECT_PLATFORM_H

#include <string>
#include <vector>

namespace NSProtect
{
	struct CConfig
	{
		std::string Server;    // https://host[:port]
		std::string Api;       // path of session, encrypt and decrypt
		std::string Login;     // path of the login form
		std::string Cookie;    // beginning of the name of the session cookie
		std::string Magic;     // first bytes of a protected file
		std::wstring Name;     // name shown in messages
		bool IsValid() const { return !Server.empty() && !Magic.empty(); }
	};

	struct CResponse
	{
		int Status = 0;        // 0: no connection
		std::string Body;
		std::string Cookie;
	};

	namespace Platform
	{
		std::wstring ConfigPath();
		std::wstring TempDir();
		// One spelling for one folder: separators, prefixes, short names, letter case
		std::wstring Normalize(const std::wstring& sPath);
		std::wstring MakePrivateDir();
		void RemoveDir(const std::wstring& sDir);
		void RemoveFile(const std::wstring& sFile);

		bool Read(const std::wstring& sFile, std::string& sData, size_t nMax = 0);
		// Written next to the destination and renamed, so a half-written file is never left
		bool Write(const std::wstring& sFile, const std::string& sData);
		bool CopyFile(const std::wstring& sFrom, const std::wstring& sTo);

		CResponse Request(const CConfig& oConfig, const char* sMethod, const std::string& sPath, const std::string& sType,
						  const std::string& sBody, const std::string& sCookie, int nTimeoutSec);

		// Kept for the current user only
		std::string LoadSession(const CConfig& oConfig);
		void SaveSession(const CConfig& oConfig, const std::string& sCookie);

		void ShowError(const std::wstring& sTitle, const std::wstring& sText);
		// Asks until fLogin returns an empty text (success) or the user cancels
		struct ILogin { virtual std::wstring Try(const std::string& sUser, const std::string& sPassword) = 0; virtual ~ILogin() {} };
		bool AskLogin(const CConfig& oConfig, ILogin* pLogin);
	}
}

#endif // ASC_PROTECT_PLATFORM_H
