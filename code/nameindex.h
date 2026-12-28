/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Design follows EA's Command & Conquer Generals Zero Hour source.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

#pragma once

#include <string>
#include <unordered_map>


//----------------------------------------------------------------------------
// A case-blind name lookup over one type heap, after NameKeyGenerator in Zero
// Hour. It returns what a linear scan would: the first entry with the name.
//
// Appended entries are picked up on the next lookup. Anything that removes or
// renames a type must call Invalidate.
//----------------------------------------------------------------------------
class NameIndexClass
{
	public:
		static void Invalidate(void) {Generation++;}

		// Returns the position in the heap, or -1.
		template<typename List>
		int Find(List const & list, char const * name)
		{
			if (name == nullptr) {
				return(-1);
			}

			int const count = Count_Of(list);
			if (Seen != Generation || Indexed > count) {
				Reset();
			}

			for (; Indexed < count; Indexed++) {
				Table.try_emplace(Folded(list[Indexed]->Name()), Indexed);
			}

			auto const found = Table.find(Folded(name));
			return(found != Table.end() ? found->second : -1);
		}

	private:
		template<typename List>
		static int Count_Of(List const & list)
		{
			return(static_cast<int>(list.Count()));
		}

		// ASCII only, which is how stricmp folds in the C locale.
		static std::string Folded(char const * name)
		{
			std::string folded(name);
			for (char & letter : folded) {
				if (letter >= 'A' && letter <= 'Z') {
					letter = static_cast<char>(letter - 'A' + 'a');
				}
			}
			return(folded);
		}

		void Reset(void)
		{
			Table.clear();
			Indexed = 0;
			Seen = Generation;
		}

		std::unordered_map<std::string, int> Table;
		int Indexed = 0;
		unsigned int Seen = 0;

		inline static unsigned int Generation = 0;
};
