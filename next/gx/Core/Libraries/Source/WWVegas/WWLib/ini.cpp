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

/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                     $Archive:: /Commando/Code/wwlib/ini.cpp                                $*
 *                                                                                             *
 *                      $Author:: Steve_t                                                     $*
 *                                                                                             *
 *                     $Modtime:: 11/14/01 1:33a                                              $*
 *                                                                                             *
 *                    $Revision:: 22                                                          $*
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                     $Archive:: /Commando/Code/wwlib/ini.cpp                                $*
 *                                                                                             *
 *                      $Author:: Steve_t                                                     $*
 *                                                                                             *
 *                     $Modtime:: 11/14/01 1:33a                                              $*
 *                                                                                             *
 *                    $Revision:: 22                                                          $*
 *                                                                                             *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include	"always.h"
#include	"b64pipe.h"
#include	"b64straw.h"
#include	"cstraw.h"
#include "INI.h"
#include	"readline.h"
#include	"trim.h"
#include	"win.h"
#include "XPIPE.h"
#include "XSTRAW.h"

// GeneralsX @bugfix BenderAI 24/02/2026 Phase 5 - macOS compat: malloc.h not available on Apple
// Linux has malloc.h natively; only macOS needs stdlib.h as a replacement
#ifdef __APPLE__
#include <stdlib.h>
#else
#include <malloc.h>
#endif

#ifdef _UNIX
#include <ctype.h>
#endif
#include "RAWFILE.h"
#include "ffactory.h"

// recently transferred from ini.h
#include "inisup.h"
#include	"trect.h"
#include "WWFILE.h"
#include "PIPE.h"
#include	"wwstring.h"
#include "widestring.h"
#include "nstrdup.h"

// Instance of the static variables.
bool INIClass::KeepBlankEntries = false;
const int INIClass::MAX_LINE_LENGTH = 4096;

INIEntry::~INIEntry()
{
	free(Entry);
	Entry = nullptr;
	free(Value);
	Value = nullptr;
}

INISection::~INISection()
{
	free(Section);
	Section = nullptr;
	EntryList.Delete();
}

void INIClass::Initialize()
{
	SectionList = W3DNEW List<INISection *> ();
	SectionIndex = W3DNEW IndexClass<int, INISection *> ();
	Filename = nstrdup("<unknown>");
}

void INIClass::Shutdown()
{
	delete SectionList;
	delete SectionIndex;
	delete[] Filename;
}

INIClass::INIClass()
:	Filename(nullptr)
{
	Initialize();
}

INIClass::~INIClass()
{
	Clear();
	Shutdown();
}

// Clears out a section (or all sections) of the INI data. If no section is specified, then the
// entire INI data is cleared out. If an entry is specified, then only this specific entry (if
// found) will be cleared.
bool INIClass::Clear(char const * section, char const * entry)
{
	if (section == nullptr) {
		SectionList->Delete();
		SectionIndex->Clear();

		delete[] Filename;
		Filename = nstrdup("<unknown>");
	} else {
		INISection * secptr = Find_Section(section);
		if (secptr != nullptr) {
			if (entry != nullptr) {
				INIEntry * entptr = secptr->Find_Entry(entry);
				if (entptr != nullptr) {
					/*
					**	Remove the entry from the entry index list.
					*/
					secptr->EntryIndex.Remove_Index(entptr->Index_ID());

					delete entptr;
				}
			} else {
				/*
				**	Remove this section index from the section index list.
				*/
				SectionIndex->Remove_Index(secptr->Index_ID());

				delete secptr;
			}
		}
	}

	return(true);
}

// WARNING: This routine allocates memory.
int INIClass::Load(FileClass & file)
{
	FileStraw fs(file);
	delete[] Filename;
	Filename = nstrdup(file.File_Name());
	return(Load(fs));
}

// WARNING: This routine allocates memory.
int INIClass::Load(const char *filename)
{
	file_auto_ptr file(_TheFileFactory, filename);
	int retval=Load(*file);
	delete[] Filename;
	Filename = nstrdup(filename);

	return(retval);
}

// Merges with any existing INI data. Fails on duplicate entry CRCs. Treats "foobar=" as a valid
// entry with value " " if KeepBlankEntries is set.
int INIClass::Load(Straw & ffile)
{
	bool end_of_file = false;
	char buffer[MAX_LINE_LENGTH];

	/*
	**	Determine if the INI database has preexisting entries. If it does,
	**	then the slower merging method of loading is required.
	*/
	bool merge = false;
	if (Section_Count() > 0) {
		merge = true;
	}

	CacheStraw file;
	file.Get_From(ffile);

	/*
	**	Prescan until the first section is found.
	*/
	while (!end_of_file) {
		Read_Line(file, buffer, sizeof(buffer), end_of_file);
		if (end_of_file) return(false);
		if (buffer[0] == '[' && strchr(buffer, ']') != nullptr) break;
	}

	if (merge) {

		/*
		**	Process a section. The buffer is prefilled with the section name line.
		*/
		while (!end_of_file) {

			/*
			**	Fetch the section name. Preserve it while the section's entries are
			**	being parsed.
			*/
			buffer[0] = ' ';
			char * ptr = strchr(buffer, ']');
			if (ptr != nullptr) *ptr = '\0';
			strtrim(buffer);
			char section[64];
			strlcpy(section, buffer, ARRAY_SIZE(section));

			/*
			**	Read in the entries of this section.
			*/
			while (!end_of_file) {

				/*
				**	If this line is the start of another section, then bail out
				**	of the entry loop and let the outer section loop take
				**	care of it.
				*/
				int len = Read_Line(file, buffer, sizeof(buffer), end_of_file);
				if (buffer[0] == '[' && strchr(buffer, ']') != nullptr) break;

				/*
				**	Determine if this line is a comment or blank line. Throw it out if it is.
				*/
				Strip_Comments(buffer);
				if (len == 0 || buffer[0] == ';' || buffer[0] == '=') continue;

				/*
				**	The line isn't an obvious comment. Make sure that there is the "=" character
				**	at an appropriate spot.
				*/
				char * divider = strchr(buffer, '=');
				if (!divider) continue;

				/*
				**	Split the line into entry and value sections. Be sure to catch the
				**	"=foobar" and "foobar=" cases. "=foobar" lines are ignored, while
				** "foobar=" lines are might be stored as has having " " as their value,
				** depending on the value of KeepBlankEntries.
				*/
				*divider++ = '\0';
				strtrim(buffer);
				if (!strlen(buffer)) continue;

				strtrim(divider);
				char space[] = " ";
				if (!strlen(divider)) {
					if (KeepBlankEntries)
						divider = space;
					else
						continue;
				}

				if (Put_String(section, buffer, divider) == false) {
					return(false);
				}
			}
		}

	} else {
		/*
		**	Process a section. The buffer is prefilled with the section name line.
		*/
		while (!end_of_file) {

			buffer[0] = ' ';
			char * ptr = strchr(buffer, ']');
			if (ptr != nullptr) *ptr = '\0';
			strtrim(buffer);
			INISection * secptr = W3DNEW INISection(strdup(buffer));
			if (secptr == nullptr) {
				Clear();
				return(false);
			}

			/*
			**	Read in the entries of this section.
			*/
			while (!end_of_file) {

				/*
				**	If this line is the start of another section, then bail out
				**	of the entry loop and let the outer section loop take
				**	care of it.
				*/
				int len = Read_Line(file, buffer, sizeof(buffer), end_of_file);
				if (buffer[0] == '[' && strchr(buffer, ']') != nullptr) break;

				/*
				**	Determine if this line is a comment or blank line. Throw it out if it is.
				*/
				Strip_Comments(buffer);
				if (len == 0 || buffer[0] == ';' || buffer[0] == '=') continue;

				/*
				**	The line isn't an obvious comment. Make sure that there is the "=" character
				**	at an appropriate spot.
				*/
				char * divider = strchr(buffer, '=');
				if (!divider) continue;

				/*
				**	Split the line into entry and value sections. Be sure to catch the
				**	"=foobar" and "foobar=" cases. "=foobar" lines are ignored, while
				** "foobar=" lines are might be stored as has having " " as their value,
				** depending on the value of KeepBlankEntries.
				*/
				*divider++ = '\0';
				strtrim(buffer);
				if (!strlen(buffer)) continue;

				strtrim(divider);
				char space[] = " ";
				if (!strlen(divider)) {
					if (KeepBlankEntries)
						divider = space;
					else
						continue;
				}

				INIEntry * entryptr = W3DNEW INIEntry(strdup(buffer), strdup(divider));
				if (entryptr == nullptr) {
					delete secptr;
					Clear();
					return(false);
				}

				// 12/09/97 EHC - check to see if an entry with this ID already exists
				if (secptr->EntryIndex.Is_Present(entryptr->Index_ID())) {
					DuplicateCRCError("INIClass::Load", secptr->Section, buffer);
					delete entryptr;
					continue;
				}

				secptr->EntryIndex.Add_Index(entryptr->Index_ID(), entryptr);
				secptr->EntryList.Add_Tail(entryptr);
			}

			/*
			**	All the entries for this section have been parsed. If this section is blank, then
			**	don't bother storing it.
			*/
			if (secptr->EntryList.Is_Empty()) {
				delete secptr;
			} else {
				SectionIndex->Add_Index(secptr->Index_ID(), secptr);
				SectionList->Add_Tail(secptr);
			}
		}
	}
	return(true);
}

// All existing data in the file, if it was present, is replaced.
int INIClass::Save(FileClass & file) const
{
	FilePipe fp(file);
	delete[] Filename;
	Filename = nstrdup(file.File_Name());
	return(Save(fp));
}

// All existing data in the file, if it was present, is replaced.
int INIClass::Save(const char *filename) const
{
	FileClass *file=_TheWritingFileFactory->Get_File(filename);
	int retval=0;
	if ( file ) {
		retval=Save(*file);
		_TheWritingFileFactory->Return_File(file);
	}
	file=nullptr;

	delete[] Filename;
	Filename = nstrdup(filename);

	return(retval);
}

int INIClass::Save(Pipe & pipe) const
{
	int total = 0;

	#ifdef _UNIX
		const char *EOL="\n";
	#else
		const char *EOL="\r\n";
	#endif

	INISection * secptr = SectionList->First();
	while (secptr && secptr->Is_Valid()) {

		/*
		**	Output the section identifier.
		*/
		total += pipe.Put("[", 1);
		total += pipe.Put(secptr->Section, strlen(secptr->Section));
		total += pipe.Put("]", 1);
		total += pipe.Put(EOL, strlen(EOL));

		/*
		**	Output all the entries and values in this section.
		*/
		INIEntry * entryptr = secptr->EntryList.First();
		while (entryptr && entryptr->Is_Valid()) {
			total += pipe.Put(entryptr->Entry, strlen(entryptr->Entry));
			total += pipe.Put("=", 1);
			total += pipe.Put(entryptr->Value, strlen(entryptr->Value));
			total += pipe.Put(EOL, strlen(EOL));

			entryptr = entryptr->Next();
		}

		/*
		**	After the last entry in this section, output an extra
		**	blank line for readability purposes.
		*/
		total += pipe.Put(EOL, strlen(EOL));

		secptr = secptr->Next();
	}
	total += pipe.End();

	return(total);
}

INISection * INIClass::Find_Section(char const * section) const
{
	if (section != nullptr) {
//		long crc = CRCEngine()(section, strlen(section));
		long crc = CRC(section);

		if (SectionIndex->Is_Present(crc)) {
			return((*SectionIndex)[crc]);
		}
	}
	return(nullptr);
}

int INIClass::Section_Count() const
{
	return(SectionIndex->Count());
}

INIEntry * INIClass::Find_Entry(char const * section, char const * entry) const
{
	INISection * secptr = Find_Section(section);
	if (secptr != nullptr) {
		return(secptr->Find_Entry(entry));
	}
	return(nullptr);
}

// All the formats written by Put_Int are understood.
int INIClass::Get_Int(char const * section, char const * entry, int defvalue) const
{
	/*
	**	Verify that the parameters are nominally correct.
	*/
	if (section == nullptr || entry == nullptr) return(defvalue);

	INIEntry * entryptr = Find_Entry(section, entry);
	if (entryptr && entryptr->Value != nullptr) {

		if (*entryptr->Value == '$') {
			sscanf(entryptr->Value, "$%x", &defvalue);
		} else {
			if (tolower(entryptr->Value[strlen(entryptr->Value)-1]) == 'h') {
				sscanf(entryptr->Value, "%xh", &defvalue);
			} else {
				defvalue = atoi(entryptr->Value);
			}
		}
	}
	return(defvalue);
}

float INIClass::Get_Float(char const * section, char const * entry, float defvalue) const
{
	/*
	**	Verify that the parameters are nominally correct.
	*/
	if (section == nullptr || entry == nullptr) return(defvalue);

	INIEntry * entryptr = Find_Entry(section, entry);
	if (entryptr != nullptr && entryptr->Value != nullptr) {
		float val = defvalue;
		sscanf(entryptr->Value, "%f", &val);
		defvalue = val;
		if (strchr(entryptr->Value, '%') != nullptr) {
			defvalue /= 100.0f;
		}
	}
	return(defvalue);
}

// Any previous matching entry will be replaced. On a duplicate entry CRC, the strings are checked
// for being identical.
bool INIClass::Put_String(char const * section, char const * entry, char const * string)
{
	if (section == nullptr || entry == nullptr) return(false);

	INISection * secptr = Find_Section(section);

	if (secptr == nullptr) {
		secptr = W3DNEW INISection(strdup(section));
		if (secptr == nullptr) return(false);
		SectionList->Add_Tail(secptr);
		SectionIndex->Add_Index(secptr->Index_ID(), secptr);
	}

	/*
	**	Remove the old entry if found and print debug message
	*/
	INIEntry * entryptr = secptr->Find_Entry(entry);
	if (entryptr != nullptr) {
      if (strcmp(entryptr->Entry, entry) != 0) {
         DuplicateCRCError("INIClass::Put_String", section, entry);
      } else {
      }
   	secptr->EntryIndex.Remove_Index(entryptr->Index_ID());
	   delete entryptr;
	}

	/*
	**	Create and add the new entry.
	*/
	if (string != nullptr && strlen(string) > 0) {
		entryptr = W3DNEW INIEntry(strdup(entry), strdup(string));

		// If this assert fires, then the string will be truncated on load, because
		// there will not be enough room in the loading buffer!
		WWASSERT(strlen(string) < MAX_LINE_LENGTH);

		if (entryptr == nullptr) {
			return(false);
		}
		secptr->EntryList.Add_Tail(entryptr);
		secptr->EntryIndex.Add_Index(entryptr->Index_ID(), entryptr);
	}
	return(true);
}

// Retrieves the entire text to the right of the "=" character. The maximum string length that could
// be retrieved will be one less than the buffer size, due to the forced trailing zero.
int INIClass::Get_String(char const * section, char const * entry, char const * defvalue, char * buffer, int size) const
{
	/*
	**	Verify that the parameters are nominally legal.
	*/
//	if (buffer != nullptr && size > 0) {
//		buffer[0] = '\0';
//	}
	if (buffer == nullptr || size < 2 || section == nullptr || entry == nullptr) return(0);

	/*
	**	Fetch the entry string if it is present. If not, then the normal default
	**	value will be used as the entry value.
	*/
	INIEntry * entryptr = Find_Entry(section, entry);
	if (entryptr != nullptr && entryptr->Value != nullptr) {
		defvalue = entryptr->Value;
	}

	/*
	**	Fill in the buffer with the entry value and return with the length of the string.
	*/
	if (defvalue == nullptr) {
		buffer[0] = '\0';
		return(0);
	} else {
		strlcpy(buffer, defvalue, size);
		strtrim(buffer);
		return(strlen(buffer));
	}
}

/*
** GetString
*/
const StringClass& INIClass::Get_String(StringClass& new_string, char const * section, char const * entry, char const * defvalue) const
{
	if (section == nullptr || entry == nullptr) {
		new_string="";
		return new_string;
	}

	/*
	**	Fetch the entry string if it is present. If not, then the normal default
	**	value will be used as the entry value.
	*/
	INIEntry * entryptr = Find_Entry(section, entry);
	if (entryptr != nullptr) {
		defvalue = entryptr->Value;
	}

	if (defvalue == nullptr) {
		new_string="";
		return new_string;
	}
	new_string=defvalue;
	return new_string;
}

// The boolean value is interpreted using the standard boolean conventions. e.g., "Yes", "Y", "1",
// "True", "T" are all considered to be a TRUE boolean value.
bool INIClass::Get_Bool(char const * section, char const * entry, bool defvalue) const
{
	/*
	**	Verify that the parameters are nominally correct.
	*/
	if (section == nullptr || entry == nullptr) return(defvalue);

	INIEntry * entryptr = Find_Entry(section, entry);
	if (entryptr && entryptr->Value != nullptr) {
		switch (toupper(*entryptr->Value)) {
			case 'Y':
			case 'T':
			case '1':
				return(true);

			case 'N':
			case 'F':
			case '0':
				return(false);
		}
	}
	return(defvalue);
}

// This is used for internal database maintenance.
INIEntry * INISection::Find_Entry(char const * entry) const
{
	if (entry != nullptr) {
//		int crc = CRCEngine()(entry, strlen(entry));
		int crc = CRC::String(entry);
		if (EntryIndex.Is_Present(crc)) {
			return(EntryIndex[crc]);
		}
	}
	return(nullptr);
}

// Leading and trailing blanks are also removed.
void INIClass::Strip_Comments(char * buffer)
{
	if (buffer != nullptr) {
		char * comment = strchr(buffer, ';');
		if (comment) {
			*comment = '\0';
			strtrim(buffer);
		}
	}
}

// Returns a (hopefully) unique 32-bit value for a string.
int INIClass::CRC(const char *string)
{
	// simply call the CRC class string evaluator.
	return CRC::String(string);
}

// Displays debug information when a duplicate entry is found in an INI file. In Release mode under
// Windows, a message box will be displayed.
// WARNING: Will assert(0) and exit program. INI errors are considered fatal at this time.
void INIClass::DuplicateCRCError(const char *message, const char *section, const char *entry)
{
	char buffer[512];
	snprintf(buffer, sizeof(buffer), "%s - Duplicate Entry \"%s\" in section \"%s\" (%s)\n", message,
		entry, section, Filename);

	OutputDebugString(buffer);
	assert(0);

#ifdef _WIN32
	MessageBox(nullptr, buffer, "Duplicate CRC in INI file.", MB_ICONSTOP | MB_OK);
#endif
}

