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

// Server-side document protection.
//
// Documents are stored encrypted. The keys never reach this computer: a server decrypts a
// document when it is opened and encrypts it when it is saved. If the server cannot do it, the
// operation fails and the original file is left as it was. Plain text is only ever written to the
// application's own working folders.
//
// The server and the signature of protected files are read from protect.ini next to the program.

#ifndef ASC_PROTECT_H
#define ASC_PROTECT_H

#include <functional>
#include <string>

namespace NSProtect
{
	// Folders the application itself works in. Must be called before any document is opened.
	void Init(const std::wstring& sDataDir, const std::wstring& sRecoverDir);

	bool IsProtected(const std::wstring& sFile);

	// Format of a protected file, by its extension. 0 if it can not be opened.
	int GetFormat(const std::wstring& sFile);

	// Replacement for NSFile::CFileBinary::Copy: decrypts what comes into the working folders,
	// encrypts what leaves them.
	bool Copy(const std::wstring& sFrom, const std::wstring& sTo);

	// sName is only used by the server to recognise the format.
	bool Encrypt(const std::wstring& sFrom, const std::wstring& sTo, const std::wstring& sName);
	bool Decrypt(const std::wstring& sFrom, const std::wstring& sTo, const std::wstring& sName);

	// Encrypts, unless the file is already protected
	bool Save(const std::wstring& sFrom, const std::wstring& sTo);

	bool IsWorkFile(const std::wstring& sFile);

	// Runs the converter. A file produced for the user (bIsUserFile, or any destination outside the
	// working folders) is encrypted before it reaches its destination, a protected source is decrypted.
	// fRun starts the converter with the given parameters file and returns its code.
	int Convert(const std::wstring& sParamsFile, bool bIsUserFile, const std::function<int(const std::wstring&)>& fRun);

	// A document that was opened from a protected file is only saved in its own format or as PDF
	// (doc, xls and ppt also as docx, xlsx and pptx). sSource is the opened file, sWorkDir its working
	// folder, which remembers the format when the opened file is gone. Always true for other documents.
	bool IsAllowedFormat(const std::wstring& sSource, const std::wstring& sWorkDir, int nFormat);
	void ReportFormatBlocked(const std::wstring& sSource);

	// Images have no protected form, so they are not saved.
	void ReportImageBlocked();
	void ReportDownloadBlocked();

	// A file in its own temporary folder, readable by this user only. Removed with the object.
	class CTempFile
	{
		std::wstring m_sDir, m_sFile;
	public:
		CTempFile();
		~CTempFile();
		CTempFile(const CTempFile&) = delete;
		CTempFile& operator=(const CTempFile&) = delete;
		const std::wstring& Path() const { return m_sFile; } // empty if the folder could not be created
	};
}

#endif // ASC_PROTECT_H
