#pragma once
//Takes the place of Mednafen's main header, with only what the PlayStation's code needs from it

#include <mednafen/types.h>
#include <mednafen/git.h>
#include <mednafen/state.h>

namespace Mednafen
{
	enum MDFN_NoticeType : uint8
	{
		MDFN_NOTICE_STATUS = 0,
		MDFN_NOTICE_WARNING,
		MDFN_NOTICE_ERROR
	};

	void MDFN_Notify(MDFN_NoticeType t, const char* format, ...) noexcept MDFN_FORMATSTR(gnu_printf, 2, 3);
}

#include <mednafen/string/string.h>
