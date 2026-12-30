/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

// Copyright (C) Electronic Arts Canada Inc. 1995-2002.  All rights reserved.

#ifndef __REFREAD
#define __REFREAD 1

#include <string.h>
#include "codex.h"
#include "refcodex.h"

/****************************************************************/
/*  Information Functions                                       */
/****************************************************************/

/* check for reasonable header: */
/* 10fb header */

/****************************************************************/
/*  Decode Functions                                            */
/****************************************************************/

// GeneralsX @bugfix Meeseeks 15/12/2026 Bounds-checked RefPack decoder to reject truncated/corrupt streams without OOB reads or writes.
int GCALL REF_decode_bounded(void *dest, int destLen, const void *compresseddata, int srcLen, int *compressedsize)
{
    if (!dest || !compresseddata || srcLen < 2 || destLen < 0)
        return 0;

    const unsigned char *sStart = static_cast<const unsigned char *>(compresseddata);
    const unsigned char *s = sStart;
    const unsigned char *sEnd = sStart + srcLen;
    unsigned char *dStart = static_cast<unsigned char *>(dest);
    unsigned char *d = dStart;
    unsigned char *dEnd = dStart + destLen;

    unsigned int type = static_cast<unsigned int>(*s++) << 8;
    type += static_cast<unsigned int>(*s++);

    int ulen = 0;
    const size_t fieldBytes = (type & 0x8000u) ? 4u : 3u;
    if (type & 0x100u)
    {
        if (static_cast<size_t>(sEnd - s) < fieldBytes)
            return 0;
        s += fieldBytes;
    }
    if (static_cast<size_t>(sEnd - s) < fieldBytes)
        return 0;
    for (size_t i = 0; i < fieldBytes; ++i)
        ulen = (ulen << 8) + *s++;

    if (ulen < 0 || ulen > destLen)
        return 0;

    for (;;)
    {
        if (s >= sEnd)
            return 0;
        const unsigned char first = *s++;

        if (!(first & 0x80u)) /* short form */
        {
            if (s >= sEnd)
                return 0;
            const unsigned char second = *s++;
            const unsigned int litRun = first & 3u;
            if (static_cast<size_t>(sEnd - s) < litRun || static_cast<size_t>(dEnd - d) < litRun)
                return 0;
            for (unsigned int i = 0; i < litRun; ++i)
                *d++ = *s++;

            const size_t offset = static_cast<size_t>(((first & 0x60u) << 3) + second) + 1u;
            const unsigned int matchRun = ((first & 0x1cu) >> 2) + 3u;
            if (offset > static_cast<size_t>(d - dStart) || static_cast<size_t>(dEnd - d) < matchRun)
                return 0;
            const unsigned char *ref = d - offset;
            for (unsigned int i = 0; i < matchRun; ++i)
                *d++ = *ref++;
            continue;
        }
        if (!(first & 0x40u)) /* int form */
        {
            if (static_cast<size_t>(sEnd - s) < 2u)
                return 0;
            const unsigned char second = *s++;
            const unsigned char third = *s++;
            const unsigned int litRun = second >> 6;
            if (static_cast<size_t>(sEnd - s) < litRun || static_cast<size_t>(dEnd - d) < litRun)
                return 0;
            for (unsigned int i = 0; i < litRun; ++i)
                *d++ = *s++;

            const size_t offset = static_cast<size_t>(((second & 0x3fu) << 8) + third) + 1u;
            const unsigned int matchRun = (first & 0x3fu) + 4u;
            if (offset > static_cast<size_t>(d - dStart) || static_cast<size_t>(dEnd - d) < matchRun)
                return 0;
            const unsigned char *ref = d - offset;
            for (unsigned int i = 0; i < matchRun; ++i)
                *d++ = *ref++;
            continue;
        }
        if (!(first & 0x20u)) /* very int form */
        {
            if (static_cast<size_t>(sEnd - s) < 3u)
                return 0;
            const unsigned char second = *s++;
            const unsigned char third = *s++;
            const unsigned char forth = *s++;
            const unsigned int litRun = first & 3u;
            if (static_cast<size_t>(sEnd - s) < litRun || static_cast<size_t>(dEnd - d) < litRun)
                return 0;
            for (unsigned int i = 0; i < litRun; ++i)
                *d++ = *s++;

            const size_t offset = static_cast<size_t>((((first & 0x10u) >> 4) << 16) + (static_cast<size_t>(second) << 8) + third) + 1u;
            const unsigned int matchRun = (((first & 0x0cu) >> 2) << 8) + forth + 5u;
            if (offset > static_cast<size_t>(d - dStart) || static_cast<size_t>(dEnd - d) < matchRun)
                return 0;
            const unsigned char *ref = d - offset;
            for (unsigned int i = 0; i < matchRun; ++i)
                *d++ = *ref++;
            continue;
        }
        unsigned int litRun = ((first & 0x1fu) << 2) + 4u; /* literal */
        if (litRun <= 112u)
        {
            if (static_cast<size_t>(sEnd - s) < litRun || static_cast<size_t>(dEnd - d) < litRun)
                return 0;
            for (unsigned int i = 0; i < litRun; ++i)
                *d++ = *s++;
            continue;
        }
        litRun = first & 3u; /* eof (+0..3 literal) */
        if (static_cast<size_t>(sEnd - s) < litRun || static_cast<size_t>(dEnd - d) < litRun)
            return 0;
        for (unsigned int i = 0; i < litRun; ++i)
            *d++ = *s++;
        break;
    }

    if (static_cast<int>(d - dStart) != ulen)
        return 0;
    if (compressedsize)
        *compressedsize = static_cast<int>(s - sStart);
    return ulen;
}

#endif

