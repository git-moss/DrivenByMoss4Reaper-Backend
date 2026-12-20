// Copyright (c) 2018-2026 by Jürgen Moßgraber (www.mossgrabers.de)
// Licensed under LGPLv3 - http://www.gnu.org/licenses/lgpl-3.0.txt

#ifndef _DBM_STRINGUTILS_H_
#define _DBM_STRINGUTILS_H_

#include "ReaDebug.h"

std::wstring stringToWs(const std::string& src);

#ifdef _WIN32
/**
 * Convert an UTF-8 string, e.g. a path returned from the Reaper API, to a wide string.
 */
std::wstring utf8ToWs(const std::string& src);
#endif

/**
 * Convert a string to a wide string.
 */
std::string wstringToDefaultPlatformEncoding(const std::wstring& src);

// make_string
class MakeString
{
public:
	template <typename T>
	MakeString& operator<<(T const& val)
	{
		buffer << val;
		return *this;
	}

	operator std::string() const
	{
		return buffer.str();
	}

private:
	std::ostringstream buffer;
};

#endif /* _DBM_STRINGUTILS_H_ */
