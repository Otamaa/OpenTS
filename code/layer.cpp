/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Contains material derived from Electronic Arts source code.
 * Modified by OpenTS contributors, 2026.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

/* $Header: /CounterStrike/LAYER.CPP 1     3/03/97 10:25a Joe_bostic $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : LAYER.CPP                                                    *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : May 31, 1994                                                 *
 *                                                                                             *
 *                  Last Update : March 10, 1995 [JLB]                                         *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   LayerClass::Sort -- Perform an incremental sort pass on the layer's objects.              *
 *   LayerClass::Sorted_Add -- Adds object in sorted order to layer.                           *
 *   LayerClass::Submit -- Adds an object to a layer list.                                     *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "always.h"

#include "layer.h"

#include "savestream.h"

#include <span>
#include <algorithm>

/***********************************************************************************************
 * LayerClass::Submit -- Adds an object to a layer list.                                       *
 *                                                                                             *
 *    This routine is used to add an object to the layer list. If the list is full, then the   *
 *    object is not added.                                                                     *
 *                                                                                             *
 * INPUT:   object   -- Pointer to the object to add.                                          *
 *                                                                                             *
 * OUTPUT:  bool; Was the object added successfully?                                           *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/31/1994 JLB : Created.                                                                 *
 *   05/31/1994 JLB : Allows sorted insert.                                                    *
 *   01/02/1995 JLB : Fixed to work with EMSListOf template.                                   *
 *=============================================================================================*/
bool LayerClass::Submit(ObjectClass * object, bool sort)
{
	/*
	**	Add the object to the layer. Either at the end (if "sort" is false) or at the
	**	appropriately sorted position.
	*/
	if (sort) {
		return((Sorted_Add(object)) != false);
	}

	emplace_back((ObjectClass *)object);
	return true;
}


/***********************************************************************************************
 * LayerClass::Sort -- Incrementally sorts the objects in the layer, one slice per frame.      *
 *                                                                                             *
 *    The layer is divided into NUM_SLICES equal chunks. Each call sorts a single chunk,      *
 *    keyed by each object's Sort_Y() value. Over NUM_SLICES consecutive frames every       *
 *    object in the layer is visited once. This spreads the sort cost across frames instead  *
 *    of doing the entire layer in one go.                                                     *
 *                                                                                             *
 *    The sort key is cached in a thread-local buffer before sorting so Sort_Y() is only    *
 *    called once per object per slice — the comparator then works on plain ints.             *
 *                                                                                             *
 *    Note: because each call processes only one slice, the layer is NOT fully sorted after   *
 *    a single invocation. Callers requiring an immediate full sort should use FullSort()     *
 *    below.                                                                                   *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   Sort order is ascending by Sort_Y(). Not thread-safe: the slice range is      *
 *             shared layer state even though the key cache is thread_local. Call from the    *
 *             main logic thread only. Do not call every frame — call once per frame; that's  *
 *             the intended cadence.                                                           *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/17/1994 JLB : Created.                                                                 *
 *   03/10/1995 JLB : Uses comparison operator.                                                *
 *   28/12/2026 Otamaa : Converted to slice-based incremental sort with cached Y keys.         *
 *=============================================================================================*/
void LayerClass::Sort(void)
{
	const std::size_t nCount = this->size();
	if (nCount <= 1) return;

	constexpr std::size_t NUM_SLICES = 15;
	constexpr std::size_t RANGE_TAIL = 1;

	const std::size_t currentFrame = static_cast<std::size_t>(Frame) % NUM_SLICES;
	const std::size_t chunkSize = nCount / NUM_SLICES;

	const std::size_t startIndex = chunkSize * currentFrame;
	const std::size_t endIndex = [&]() noexcept -> std::size_t {
		if (currentFrame >= NUM_SLICES - 1) return nCount;
		const std::size_t sliceSize = chunkSize + (chunkSize >> 2);
		return std::min(startIndex + sliceSize, nCount);
	}();

	const std::size_t rangeSize = endIndex - startIndex;
	if (rangeSize <= 1) return;

	std::span<ObjectClass *> slice {this->data() + startIndex, rangeSize};

	struct SortKey {
			ObjectClass * obj;
			int y;
	};

	thread_local std::vector<SortKey> cache;
	cache.clear();
	cache.reserve(rangeSize + RANGE_TAIL);

	for (std::size_t i = 0; i < slice.size(); ++i) {
		if (slice[i]) cache.emplace_back(slice[i], slice[i]->Sort_Y());
	}

	std::ranges::sort(cache, {}, &SortKey::y);

	auto outIt = slice.begin();
	for (std::size_t i = 0; i < cache.size(); ++i) *outIt++ = cache[i].obj;
}


/***********************************************************************************************
 * DynamicVectorClass<T>::Sorted_Add -- Adds object in sorted order to vector.                 *
 *                                                                                             *
 *    Use this routine to add an object to the vector but it will be inserted in sorted        *
 *    order. This depends on the ">" operator being defined for the vector object.             *
 *                                                                                             *
 * INPUT:   object   -- Reference to the object that will be added to the vector.              *
 *                                                                                             *
 * OUTPUT:  bool; Was the object added to the vector successfully?                             *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/10/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
int LayerClass::Sorted_Add(ObjectClass* object)
{
	if (this->size() == this->capacity()) this->reserve(this->capacity() + 10); // same guard as Grow()
																				// 1. Find insertion index
	std::size_t index = 0;
	for (; index < this->size(); ++index) {
		if (*(*this)[index] > *object) break;
	}

	// 2. Make room (grows size by 1; may reallocate if size()==capacity())
	this->push_back(nullptr); // or emplace_back(nullptr)

	// 3. Shift the tail right by one — identical to the original loop
	for (std::size_t i = this->size() - 1; i > index; --i) (*this)[i] = (*this)[i - 1];

	// 4. Place the new object
	(*this)[index] = static_cast<ObjectClass *>(object);

	return(true);
}


/// <summary>
/// Saves the layer to the data stream.
/// This routine is called as part of the persistent save process. The objects themselves
/// are written by their own owners -- only the layer's object pointers are recorded here,
/// to be swizzled back into real addresses when the game is loaded.
/// </summary>
/// <returns>bool; Was the record written whole?</returns>
bool LayerClass::Save(SaveStreamClass & stream)
{
	stream.Serialize(*this);
	return(!stream.Was_Error());
}


/// <summary>
/// Loads the layer from the data stream.
/// This routine is the counterpart to Save and is called while the save game is being
/// reconstructed. Whatever the layer was holding is discarded and the object pointers are
/// read back, so they do not become usable until the swizzle pass has run.
/// </summary>
/// <returns>bool; Was the record read whole?</returns>
bool LayerClass::Load(SaveStreamClass & stream)
{

	stream.Set_Context("LayerClass");
	stream.Serialize(*this->AsVector());
	return(!stream.Was_Error());
}
