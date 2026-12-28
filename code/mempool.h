/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Design follows GameMemory in EA's Command & Conquer Generals Zero Hour source.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

#pragma once

#include <cstddef>
#include <new>

class MemoryPool;
class MemoryPoolBlob;
struct MemoryBlockHeader;


//----------------------------------------------------------------------------
// One pool hands out blocks of a single size. Blocks never move, so a slot the
// swizzle manager has to patch stays where it was registered.
//
// Pools are not locked. Create and destroy pooled objects on the game thread.
//----------------------------------------------------------------------------
class MemoryPool
{
	public:
		MemoryPool(char const * name, std::size_t blocksize, std::size_t alignment, int initialcount, int overflowcount);

		MemoryPool(MemoryPool const &) = delete;
		MemoryPool & operator = (MemoryPool const &) = delete;

		// The block is zero filled. Throws std::bad_alloc.
		void * Allocate(void);

		// Aborts on a block that is already free or that another pool owns.
		void Free(void * block);

		// Returns the number of blocks handed back to the system.
		int Release_Empties(void);

		char const * Name(void) const {return(PoolName);}
		std::size_t Block_Size(void) const {return(BlockSize);}
		int Used_Count(void) const {return(Used);}
		int Peak_Count(void) const {return(Peak);}
		int Capacity(void) const {return(Total);}

		MemoryPool * Next_Pool(void) const {return(Next);}

	private:
		friend class MemoryPoolFactory;

		MemoryPoolBlob * Blob_With_Room(void);
		MemoryPoolBlob * Create_Blob(void);
		MemoryBlockHeader * Header_Of(void * block) const;

		char const * PoolName;
		std::size_t BlockSize;
		std::size_t Alignment;
		std::size_t HeaderSize;
		std::size_t Stride;
		int InitialCount;
		int OverflowCount;
		int Used;
		int Peak;
		int Total;
		MemoryPoolBlob * FirstBlob;
		MemoryPoolBlob * RoomyBlob;
		MemoryPool * Next;
};


//----------------------------------------------------------------------------
// Owns the list of pools. A pool lasts until the process ends, so an object
// destroyed during static destruction still has somewhere to go back to.
//----------------------------------------------------------------------------
class MemoryPoolFactory
{
	public:
		static MemoryPool & Create_Pool(char const * name, std::size_t blocksize, std::size_t alignment);
		static MemoryPool * Find_Pool(char const * name);
		static MemoryPool * First_Pool(void) {return(Head);}
		static int Release_Empties(void);

	private:
		static MemoryPool * Head;
};


//----------------------------------------------------------------------------
// The typed front end that MEMORY_POOL_GLUE forwards to.
//----------------------------------------------------------------------------
struct MemoryPoolGlue
{
	template<typename T>
	static MemoryPool & Pool_Of(char const * name)
	{
		static MemoryPool & pool = MemoryPoolFactory::Create_Pool(name, sizeof(T), alignof(T));
		return(pool);
	}

	// A subclass of another size has no block that fits, so it uses the heap.
	template<typename T>
	static void * Allocate(std::size_t size, char const * name)
	{
		if (size != sizeof(T)) {
			return(::operator new(size));
		}
		return(Pool_Of<T>(name).Allocate());
	}

	template<typename T>
	static void Free(void * block, std::size_t size, char const * name)
	{
		if (size != sizeof(T)) {
			::operator delete(block);
			return;
		}
		Pool_Of<T>(name).Free(block);
	}
};


//----------------------------------------------------------------------------
// Put this first in the body of a concrete class. It leaves the access level
// private, which is the default at that point.
//
// The sized delete receives the size of the dynamic type when the destructor is
// virtual, so deleting through IPersistent or AbstractClass finds the pool.
// The placement forms are declared because a class operator new hides them.
//----------------------------------------------------------------------------
#define MEMORY_POOL_GLUE(CLASS) \
	public: \
		static void * operator new(std::size_t size) {return(MemoryPoolGlue::Allocate<CLASS>(size, #CLASS));} \
		static void operator delete(void * block, std::size_t size) {MemoryPoolGlue::Free<CLASS>(block, size, #CLASS);} \
		static void * operator new(std::size_t, void * where) noexcept {return(where);} \
		static void operator delete(void *, void *) noexcept {} \
	private:
