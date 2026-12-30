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

/* $Header: /VSS_Sync/wwlib/argv.cpp 11    8/29/01 10:25p Vss_sync $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Library                                                      *
 *                                                                                             *
 *                     $Archive:: /VSS_Sync/wwlib/argv.cpp                                    $*
 *                                                                                             *
 *                      $Author:: Vss_sync                                                    $*
 *                                                                                             *
 *                     $Modtime:: 8/29/01 10:24p                                              $*
 *                                                                                             *
 *                    $Revision:: 11                                                          $*
 *                                                                                             *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */
#include "argv.h"

#include <assert.h>
#include <ctype.h>
#include <stdlib.h>
#include "ffactory.h"
#include "RAWFILE.h"
int   	 ArgvClass::Argc = 0;
char 		*ArgvClass::Argv[MAX_ARGC];

ArgvClass::ArgvClass(bool case_sensitive, bool exact_size):
	Flags(0),
	LastArg(nullptr),
	CurrentPos(-1)
{
	Case_Sensitive(case_sensitive);
	Exact_Size(exact_size);
}

// If arg is nullptr, LastArg will be used.
const char *ArgvClass::Find_Again(const char *arg)
{
	if (arg) {
		LastArg = arg;
	} else {
		arg = LastArg;
	}

	// Make sure user has given us something to work with here.
	assert(LastArg);

	CurrentPos++;
	if (CurrentPos < Argc) {
		if (Is_Case_Sensitive()) {
			if (Is_Exact_Size()) {
				// Case Sensitive, Exact Size.
				for (; CurrentPos < Argc; CurrentPos++) {
					if (strcmp(arg, Argv[CurrentPos]) == 0) {
						return Argv[CurrentPos];
					}
				}
			} else {
				// Case Sensitive, Match first strlen(arg).
				int len = strlen(arg);
				for (; CurrentPos < Argc; CurrentPos++) {
					if (strncmp(arg, Argv[CurrentPos], len) == 0) {
						return Argv[CurrentPos];
					}
				}
			}
		} else {
			if (Is_Exact_Size()) {
				// Note case sensitive, Exact Size.
				for (; CurrentPos < Argc; CurrentPos++) {
					if (stricmp(arg, Argv[CurrentPos]) == 0) {
						return Argv[CurrentPos];
					}
				}
			} else {
				// Note case sensitive, Match first strlen(arg).
				int len = strlen(arg);
				for (; CurrentPos < Argc; CurrentPos++) {
					if (strnicmp(arg, Argv[CurrentPos], len) == 0) {
						return Argv[CurrentPos];
					}
				}
			}
		}
	}
	return nullptr;
}

// Quotes force spaces to be ignored. An argument with the file prefix tells the system to load the
// postfixed file name as command line params.
// WARNING: This may be called multiple times with different strings. Once Argc reaches MAX_ARGC, no
// more will be added.
int ArgvClass::Init(char *lpCmdLine, const char *fileprefix)
{
	// Get pointer to command line.
   char	*ptr = lpCmdLine;
	if (!ptr || !*ptr) {
		return 0;
	}

	int fp_cmp_len = (fileprefix) ? strlen(fileprefix) : 0;

	// Save original Argc for return.
	int origargc = Argc;

	while (*ptr) {
		char  *eos;
		char  save;

		// Keep anything within quotes as one string.
		if (*ptr == '"') {
			ptr++;
			eos = ptr;
			// Search for next " or a null.
			while (*eos && (*eos != '"')) {
				eos++;
			}
		} else if (isspace(*ptr)) {
			ptr++;
			continue;
		} else {
			eos = ptr + 1;
			// search for next white space or null.
			while (*eos && !isspace(*eos)) {
				eos++;
			}
		}

		// Null out end of string so string function work.
		// Save the end to restore later.
		save = *eos;
		*eos = 0;

		bool was_file = false;

		// See if we are to load a file with parameters in it.
		if (fp_cmp_len && strncmp(fileprefix, ptr, fp_cmp_len) == 0) {
			ptr += fp_cmp_len;
			if (*ptr) {
				was_file = Load_File(ptr);
			}
		}

		// If it was not the file or the load failed...then add parameter.
		if (!was_file) {
			// Copy string over and continue.
			Argv[Argc] = strdup(ptr);
			Argc++;
		}

		// If save is null, then we are at the end and we can bail out.
		if (!save) break;

		// resore whitespace.
		*eos = save;
		ptr = eos + 1;
	}

	// Return number of params read in.
	return(Argc - origargc);
}

bool ArgvClass::Load_File(const char *fname)
{
	FILE *fp = fopen(fname, "r");

	if (fp)  {
		while (Argc < MAX_ARGC) {
			const int maxstrlen = 255;
			char string[maxstrlen + 1];

			// Get next line in file.
			if (!fgets(string, maxstrlen - 1, fp)) {
				break;
			}

			// Check for comments.
			if ((*string != '#') && (*string != ';'))  {
				// Make sure null terminated.
				string[maxstrlen - 1] = '\0';

				char *ptr = string + (strlen(string) - 1);
				while (*ptr <= ' ')  {
					*ptr = 0;

					// Is it just a blank line?
					if (ptr == string) {
						break;
					}
					ptr--;
				}

				// If there is anyting in the string. (NAK: old code used to fail for 1 char options)
				if (strlen(string)) {
					Argv[Argc] = strdup(string);
					Argc++;
				}
			}
		}
		fclose(fp);
		return(true);
	}
	return(false);
}

void ArgvClass::Free()
{
	for (int lp = 0; lp < Argc; lp++) {
		free(Argv[lp]);
		Argv[lp] = nullptr;
	}
	Argc = -1;
}

