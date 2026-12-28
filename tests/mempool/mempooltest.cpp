#include "mempool.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <set>
#include <stdexcept>
#include <vector>


//----------------------------------------------------------------------------
// Stand-ins for the persistent hierarchy. Each case has its own class, so no
// case sees another's pool.
//----------------------------------------------------------------------------
struct RootStub
{
	virtual ~RootStub(void) = default;
};


#define DECLARE_STUB(NAME) \
	class NAME : public RootStub \
	{ \
		MEMORY_POOL_GLUE(NAME) \
		public: \
			int Value; \
			int Untouched; \
			NAME(void) : Value(7) {} \
	}

DECLARE_STUB(ReuseStub);
DECLARE_STUB(GrowStub);
DECLARE_STUB(BaseDeleteStub);
DECLARE_STUB(PlacementStub);
DECLARE_STUB(ReleaseStub);
DECLARE_STUB(ParentStub);


class LargerStub : public ParentStub
{
	public:
		int Extra[16] = {};
};


class ThrowingStub : public RootStub
{
	MEMORY_POOL_GLUE(ThrowingStub)
	public:
		ThrowingStub(void) {throw std::runtime_error("constructor");}
};


class alignas(64) AlignedStub : public RootStub
{
	MEMORY_POOL_GLUE(AlignedStub)
	public:
		char Data[10];
};


TEST_CASE("a freed block is reused and comes back zeroed")
{
	ReuseStub * first = new ReuseStub;
	first->Untouched = 1234;
	void * const address = first;
	delete first;

	ReuseStub * second = new ReuseStub;
	CHECK(static_cast<void *>(second) == address);
	CHECK(second->Value == 7);
	CHECK(second->Untouched == 0);
	delete second;
}


TEST_CASE("growth keeps every block distinct and in place")
{
	std::vector<std::unique_ptr<GrowStub>> objects;
	std::set<GrowStub *> addresses;

	for (int index = 0; index < 200; index++) {
		objects.push_back(std::make_unique<GrowStub>());
		objects.back()->Value = index;
		addresses.insert(objects.back().get());
	}

	CHECK(addresses.size() == 200);
	for (int index = 0; index < 200; index++) {
		CHECK(objects[index]->Value == index);
	}

	MemoryPool * const pool = MemoryPoolFactory::Find_Pool("GrowStub");
	REQUIRE(pool != nullptr);
	CHECK(pool->Used_Count() == 200);
	CHECK(pool->Capacity() >= 200);

	objects.clear();
	CHECK(pool->Used_Count() == 0);
	CHECK(pool->Peak_Count() == 200);
}


TEST_CASE("deleting through the base returns the block to the pool")
{
	std::unique_ptr<RootStub> object = std::make_unique<BaseDeleteStub>();
	MemoryPool * const pool = MemoryPoolFactory::Find_Pool("BaseDeleteStub");
	REQUIRE(pool != nullptr);
	CHECK(pool->Used_Count() == 1);

	object.reset();
	CHECK(pool->Used_Count() == 0);
}


TEST_CASE("placement new rebuilds an object where it stands")
{
	PlacementStub * object = new PlacementStub;
	object->Value = 99;

	PlacementStub * const again = new (object) PlacementStub;
	CHECK(again == object);
	CHECK(again->Value == 7);
	CHECK(MemoryPoolFactory::Find_Pool("PlacementStub")->Used_Count() == 1);
	delete again;
}


TEST_CASE("a larger subclass goes to the heap")
{
	RootStub * object = new LargerStub;
	CHECK(MemoryPoolFactory::Find_Pool("ParentStub") == nullptr);
	delete object;
}


TEST_CASE("a throwing constructor leaks no block")
{
	CHECK_THROWS_AS(new ThrowingStub, std::runtime_error);
	CHECK(MemoryPoolFactory::Find_Pool("ThrowingStub")->Used_Count() == 0);
}


TEST_CASE("an over aligned class is aligned")
{
	std::vector<std::unique_ptr<AlignedStub>> objects;
	for (int index = 0; index < 40; index++) {
		objects.push_back(std::make_unique<AlignedStub>());
		CHECK(reinterpret_cast<std::uintptr_t>(objects.back().get()) % 64 == 0);
	}
}


TEST_CASE("only empty blobs are released")
{
	std::vector<std::unique_ptr<ReleaseStub>> objects;
	for (int index = 0; index < 96; index++) {
		objects.push_back(std::make_unique<ReleaseStub>());
	}

	MemoryPool * const pool = MemoryPoolFactory::Find_Pool("ReleaseStub");
	REQUIRE(pool != nullptr);
	objects.resize(1);

	CHECK(pool->Release_Empties() == 64);
	CHECK(pool->Capacity() == 32);
	CHECK(objects.front()->Value == 7);

	objects.clear();
	CHECK(pool->Release_Empties() == 32);
	CHECK(pool->Capacity() == 0);

	std::unique_ptr<ReleaseStub> fresh = std::make_unique<ReleaseStub>();
	CHECK(pool->Capacity() == 32);
}
