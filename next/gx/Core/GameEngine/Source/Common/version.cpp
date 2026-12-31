// SPDX-License-Identifier: GPL-3.0-or-later
#include "PreRTS.h"
#include "Common/version.h"
#include "GameClient/GameText.h"
#include "gitinfo.h"
#include <cctype>
#include <string>

#define COLDWAKE_VERSION "0.6.0" // the release tag must be v and this

Version *TheVersion = nullptr;

static UnicodeString wide(const std::string &s) { UnicodeString u; u.translate(s.c_str()); return u; }

UnicodeString Version::getUnicodeVersion() const
{
	UnicodeString s;
	if (m_full) s.format(TheGameText->fetch("Version:Format3").str(), m_major, m_minor, 0);
	else s.format(TheGameText->fetch("Version:Format2").str(), m_major, m_minor);
	return s;
}

UnicodeString Version::getUnicodeBuildTime() const
{
	UnicodeString s;
	s.format(TheGameText->fetch("Version:BuildTime").str(), L"", L"");
	return s;
}

UnicodeString Version::getUnicodeProductString() const
{
	const std::string changed = GitUncommittedChanges ? "~" : "";
	std::string version = changed + std::to_string(GitRevision);
	if (m_full) version += " " + changed + (GitTag[0] ? GitTag : GitShortSHA1);
	UnicodeString author;
	if (GitCommitAuthorName[0]) author.format(TheGameText->fetch("Version:BuildUser").str(), wide(GitCommitAuthorName).str());

	UnicodeString s = TheGameText->FETCH_OR_SUBSTITUTE("Version:ProductTitle", L"GeneralsX");
	if (s.isEmpty()) return s;
	for (const UnicodeString &part : {TheGameText->FETCH_OR_SUBSTITUTE("Version:ProductVersion", wide(version).str()), TheGameText->FETCH_OR_SUBSTITUTE("Version:ProductAuthor", author.str())})
		if (!part.isEmpty()) { s.concat(L" "); s.concat(part); }
	return s;
}

UnicodeString Version::getUnicodeProductVersionHashString() const
{
	UnicodeString s = getUnicodeProductString(), sums;
	if (!s.isEmpty()) s.concat(L" | ");
	sums.format(L"exe:%08X ini:%08X ", TheGlobalData->m_exeCRC, TheGlobalData->m_iniCRC);
	s.concat(sums);
	s.concat(getUnicodeVersion());
	return s;
}

UnicodeString Version::getUnicodeProjectWatermark() const
{
	std::string tag = GitTag; // v1.0.0, GeneralsX-Beta-12
	if (tag.rfind("generalsx-", 0) == 0 || tag.rfind("GeneralsX-", 0) == 0) tag.erase(0, 10);
	if (!tag.empty()) tag[0] = tag.size() > 1 && tolower((unsigned char)tag[0]) == 'v' && isdigit((unsigned char)tag[1]) ? 'v' : (char)toupper((unsigned char)tag[0]);
	return wide("Coldwake " COLDWAKE_VERSION " - unofficial, built on GeneralsX" + (tag.empty() ? tag : " - " + tag));
}
