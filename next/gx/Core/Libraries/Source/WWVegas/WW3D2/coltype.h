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

// Coldwake: kinds of things that a ray can be meant for. Everything has the first one. Cut down from EA's coltype.h.
#pragma once

enum { COLL_TYPE_ALL = 0x01, COLL_TYPE_0 = 0x02, COLL_TYPE_1 = 0x04, COLL_TYPE_2 = 0x08, COLL_TYPE_3 = 0x10, COLL_TYPE_4 = 0x20 };
