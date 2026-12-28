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

#include <algorithm>
#include <vector>


// Where an item sits in its grid. An item carries one of these as SpatialNode.
struct SpatialLinkStruct
{
	unsigned int Sequence = 0;
	int Bucket = -1;
	int Slot = -1;
};


//----------------------------------------------------------------------------
// Buckets items by their flat position so a radius search visits only the
// neighbourhood, after PartitionManager in Zero Hour.
//
// A query returns a superset of the items in range, in the order they were
// added. The caller keeps its own distance test, so a loop over the grid finds
// what the same loop over an append-only list would, in the same order.
//
// The grid is derived state. It is never saved.
//----------------------------------------------------------------------------
template<typename T>
class SpatialGridClass
{
	public:
		static constexpr int BUCKET_SIZE = 8 * 256;		// Eight cells of 256 leptons.
		static constexpr int WIDTH = 64;				// Covers 512 cells a side.

		SpatialGridClass(void) : Buckets(WIDTH * WIDTH), NextSequence(0) {}

		void Add(T * item, int x, int y)
		{
			item->SpatialNode.Sequence = NextSequence++;
			Insert(item, Bucket_Of(x, y));
		}

		void Move(T * item, int x, int y)
		{
			int const bucket = Bucket_Of(x, y);
			if (item->SpatialNode.Bucket < 0 || item->SpatialNode.Bucket == bucket) {
				return;
			}
			Extract(item);
			Insert(item, bucket);
		}

		void Remove(T * item)
		{
			if (item->SpatialNode.Bucket < 0) {
				return;
			}
			Extract(item);
			item->SpatialNode.Bucket = -1;
		}

		// The result is a copy, so it stays valid while items move. It does not
		// survive the destruction of an item it names.
		void Query(int x, int y, int radius, std::vector<T *> & found) const
		{
			found.clear();

			int const left = Axis_Of(x - radius);
			int const right = Axis_Of(x + radius);
			int const top = Axis_Of(y - radius);
			int const bottom = Axis_Of(y + radius);

			for (int row = top; row <= bottom; row++) {
				for (int column = left; column <= right; column++) {
					std::vector<T *> const & bucket = Buckets[row * WIDTH + column];
					found.insert(found.end(), bucket.begin(), bucket.end());
				}
			}

			std::sort(found.begin(), found.end(), Is_Older);
		}

	private:
		static bool Is_Older(T const * left, T const * right)
		{
			return(left->SpatialNode.Sequence < right->SpatialNode.Sequence);
		}

		// Positions off the map share the edge buckets.
		static int Axis_Of(int value)
		{
			return(std::clamp(value / BUCKET_SIZE, 0, WIDTH - 1));
		}

		static int Bucket_Of(int x, int y)
		{
			return(Axis_Of(y) * WIDTH + Axis_Of(x));
		}

		void Insert(T * item, int bucket)
		{
			item->SpatialNode.Bucket = bucket;
			item->SpatialNode.Slot = static_cast<int>(Buckets[bucket].size());
			Buckets[bucket].push_back(item);
		}

		void Extract(T * item)
		{
			std::vector<T *> & bucket = Buckets[item->SpatialNode.Bucket];
			T * const last = bucket.back();

			bucket[item->SpatialNode.Slot] = last;
			last->SpatialNode.Slot = item->SpatialNode.Slot;
			bucket.pop_back();
		}

		std::vector<std::vector<T *>> Buckets;
		unsigned int NextSequence;
};
