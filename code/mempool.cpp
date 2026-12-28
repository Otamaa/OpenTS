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

#include "mempool.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>


//----------------------------------------------------------------------------
// Pool sizes. Raise an entry when the usage log shows a peak above it.
//----------------------------------------------------------------------------
struct PoolInitRec
{
	char const * Name;
	int InitialCount;
	int OverflowCount;
};

static constexpr PoolInitRec DefaultPoolSize = {nullptr, 32, 32};

static constexpr PoolInitRec PoolSizes[] = {
	{"CellClass",           16384, 4096},

	{"AnimClass",            1024,  256},
	{"ParticleClass",        1024,  256},
	{"OverlayClass",          512,  256},
	{"SmudgeClass",           512,  256},
	{"TerrainClass",         1024,  256},
	{"BuildingClass",         512,  128},
	{"InfantryClass",         512,  128},
	{"UnitClass",             512,  128},
	{"AircraftClass",         128,   64},
	{"BulletClass",           256,  128},
	{"ParticleSystemClass",   128,   64},
	{"VoxelAnimClass",        128,   64},

	{"TagClass",              256,  128},
	{"TriggerClass",          256,  128},
	{"TEventClass",           512,  256},
	{"TActionClass",          512,  256},
	{"FoggedObjectClass",     512,  256},
	{"LightSourceClass",      128,   64},

	{"AnimTypeClass",         512,  128},
	{"BuildingTypeClass",     256,   64},
	{"WeaponTypeClass",       128,   64},
	{"WarheadTypeClass",      128,   64},
	{"OverlayTypeClass",      256,   64},
	{"IsometricTileTypeClass",1024, 256},
};


//----------------------------------------------------------------------------
// Block layout: [header, padded to the alignment][object]
//----------------------------------------------------------------------------
struct MemoryBlockHeader
{
	static constexpr unsigned int LIVE_TAG = 0x4C495645;
	static constexpr unsigned int FREE_TAG = 0x46524545;

	MemoryPoolBlob * Blob;
	MemoryBlockHeader * NextFree;
	unsigned int Tag;
};


static std::size_t Round_Up(std::size_t value, std::size_t boundary)
{
	return((value + boundary - 1) / boundary * boundary);
}


static PoolInitRec const & Pool_Size_Of(char const * name)
{
	for (PoolInitRec const & record : PoolSizes) {
		if (std::strcmp(record.Name, name) == 0) {
			return(record);
		}
	}
	return(DefaultPoolSize);
}


//----------------------------------------------------------------------------
// One contiguous run of blocks and the free list threaded through it.
//----------------------------------------------------------------------------
class MemoryPoolBlob
{
	public:
		MemoryPoolBlob(MemoryPool const & owner, std::size_t stride, std::size_t alignment, int count);
		~MemoryPoolBlob(void);

		MemoryPoolBlob(MemoryPoolBlob const &) = delete;
		MemoryPoolBlob & operator = (MemoryPoolBlob const &) = delete;

		MemoryBlockHeader * Take(void);
		void Give_Back(MemoryBlockHeader * header);

		bool Has_Room(void) const {return(FirstFree != nullptr);}
		bool Is_Empty(void) const {return(Used == 0);}

		MemoryPool const & Owner;
		MemoryPoolBlob * Next;
		int const Count;

	private:
		std::align_val_t const Alignment;
		unsigned char * Storage;
		MemoryBlockHeader * FirstFree;
		int Used;
};


MemoryPoolBlob::MemoryPoolBlob(MemoryPool const & owner, std::size_t stride, std::size_t alignment, int count) :
	Owner(owner),
	Next(nullptr),
	Count(count),
	Alignment(static_cast<std::align_val_t>(alignment)),
	Storage(static_cast<unsigned char *>(::operator new(stride * count, Alignment))),
	FirstFree(nullptr),
	Used(0)
{
	// Threaded back to front so that blocks are handed out in address order.
	for (int index = count - 1; index >= 0; index--) {
		FirstFree = ::new (Storage + stride * index) MemoryBlockHeader{this, FirstFree, MemoryBlockHeader::FREE_TAG};
	}
}


MemoryPoolBlob::~MemoryPoolBlob(void)
{
	::operator delete(Storage, Alignment);
}


MemoryBlockHeader * MemoryPoolBlob::Take(void)
{
	MemoryBlockHeader * const header = FirstFree;
	FirstFree = header->NextFree;
	header->NextFree = nullptr;
	header->Tag = MemoryBlockHeader::LIVE_TAG;
	Used++;
	return(header);
}


void MemoryPoolBlob::Give_Back(MemoryBlockHeader * header)
{
	header->NextFree = FirstFree;
	header->Tag = MemoryBlockHeader::FREE_TAG;
	FirstFree = header;
	Used--;
}


//----------------------------------------------------------------------------
// MemoryPool
//----------------------------------------------------------------------------
MemoryPool::MemoryPool(char const * name, std::size_t blocksize, std::size_t alignment, int initialcount, int overflowcount) :
	PoolName(name),
	BlockSize(blocksize),
	Alignment(alignment > alignof(std::max_align_t) ? alignment : alignof(std::max_align_t)),
	HeaderSize(Round_Up(sizeof(MemoryBlockHeader), Alignment)),
	Stride(HeaderSize + Round_Up(blocksize, Alignment)),
	InitialCount(initialcount > 0 ? initialcount : 1),
	OverflowCount(overflowcount > 0 ? overflowcount : 1),
	Used(0),
	Peak(0),
	Total(0),
	FirstBlob(nullptr),
	RoomyBlob(nullptr),
	Next(nullptr)
{
}


void * MemoryPool::Allocate(void)
{
	MemoryBlockHeader * const header = Blob_With_Room()->Take();

	Used++;
	if (Used > Peak) {
		Peak = Used;
	}

	// A recycled block would otherwise show a new object the last one's members.
	void * const block = reinterpret_cast<unsigned char *>(header) + HeaderSize;
	std::memset(block, 0, BlockSize);
	return(block);
}


void MemoryPool::Free(void * block)
{
	if (block == nullptr) {
		return;
	}

	MemoryBlockHeader * const header = Header_Of(block);
	if (header->Tag != MemoryBlockHeader::LIVE_TAG || &header->Blob->Owner != this) {
		std::fprintf(stderr, "POOL: bad free of %p in the %s pool.\n", block, PoolName);
		std::abort();
	}

#ifdef _DEBUG
	std::memset(block, 0xDD, BlockSize);
#endif

	header->Blob->Give_Back(header);
	Used--;

	if (RoomyBlob == nullptr || !RoomyBlob->Has_Room()) {
		RoomyBlob = header->Blob;
	}
}


int MemoryPool::Release_Empties(void)
{
	int released = 0;
	MemoryPoolBlob ** link = &FirstBlob;

	while (*link != nullptr) {
		MemoryPoolBlob * const blob = *link;
		if (!blob->Is_Empty()) {
			link = &blob->Next;
			continue;
		}

		*link = blob->Next;
		released += blob->Count;
		delete blob;
	}

	Total -= released;
	RoomyBlob = nullptr;
	return(released);
}


MemoryPoolBlob * MemoryPool::Blob_With_Room(void)
{
	if (RoomyBlob != nullptr && RoomyBlob->Has_Room()) {
		return(RoomyBlob);
	}

	for (MemoryPoolBlob * blob = FirstBlob; blob != nullptr; blob = blob->Next) {
		if (blob->Has_Room()) {
			RoomyBlob = blob;
			return(blob);
		}
	}

	RoomyBlob = Create_Blob();
	return(RoomyBlob);
}


MemoryPoolBlob * MemoryPool::Create_Blob(void)
{
	int const count = (FirstBlob == nullptr) ? InitialCount : OverflowCount;
	MemoryPoolBlob * const blob = new MemoryPoolBlob(*this, Stride, Alignment, count);

	blob->Next = FirstBlob;
	FirstBlob = blob;
	Total += count;
	return(blob);
}


MemoryBlockHeader * MemoryPool::Header_Of(void * block) const
{
	return(reinterpret_cast<MemoryBlockHeader *>(static_cast<unsigned char *>(block) - HeaderSize));
}


//----------------------------------------------------------------------------
// MemoryPoolFactory
//----------------------------------------------------------------------------
MemoryPool * MemoryPoolFactory::Head = nullptr;


MemoryPool & MemoryPoolFactory::Create_Pool(char const * name, std::size_t blocksize, std::size_t alignment)
{
	PoolInitRec const & size = Pool_Size_Of(name);
	MemoryPool * const pool = new MemoryPool(name, blocksize, alignment, size.InitialCount, size.OverflowCount);

	pool->Next = Head;
	Head = pool;
	return(*pool);
}


MemoryPool * MemoryPoolFactory::Find_Pool(char const * name)
{
	for (MemoryPool * pool = Head; pool != nullptr; pool = pool->Next) {
		if (std::strcmp(pool->PoolName, name) == 0) {
			return(pool);
		}
	}
	return(nullptr);
}


int MemoryPoolFactory::Release_Empties(void)
{
	int released = 0;
	for (MemoryPool * pool = Head; pool != nullptr; pool = pool->Next) {
		released += pool->Release_Empties();
	}
	return(released);
}
