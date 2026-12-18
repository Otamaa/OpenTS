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

/* $Header: /CounterStrike/ABSTRACT.H 1     3/03/97 10:24a Joe_bostic $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : ABSTRACT.H                                                   *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : 01/26/95                                                     *
 *                                                                                             *
 *                  Last Update : January 26, 1995 [JLB]                                       *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "coord.h"
#include "globals.h"
#include "stimer.h"

#include "house.hh"
#include "rtti.hh"
#include "targetkind.h"

#include "persist.h"

class AbstractTypeClass;
class CRCEngine;
class SaveStreamClass;
class HouseClass;
class UnitClass;
class TagClass;
class ObjectClass;
class TechnoClass;
class InfantryClass;
class FootClass;
class CellClass;
class BuildingClass;
class BuildingTypeClass;
class AircraftClass;
class IsometricTileClass;
class MonoClass;

#ifndef _enttPleaseFix

#pragma push_macro("size_of")
#undef size_of
#include  <entt/entt.hpp>
#pragma pop_macro("size_of")

#include <bit>

// ---------------------------------------------
// Leaf type list - grouped by category
// ---------------------------------------------
#define ABSTRACT_LEAF_LIST(X)                                                                                                                                                                                   \
	/* Foot (Techno -> Object) */                                                                                                                                                                               \
	X(Aircraft)                                                                                                                                                                                                 \
	X(Infantry) X(Unit)																																				/* Building (Techno -> Object) */           \
	X(Building)																																					/* Non-Techno Objects */                    \
	X(Anim) X(Bullet) X(Overlay) X(Particle) X(ParticleSystem) X(Smudge) X(Terrain) X(VoxelAnim) X(Wave) X(Tiberium) X(FoggedObject) X(VeinholeMonster) X(Item) /* Pure Abstracts (Non-Object, Non-Type) */ \
	X(Abstract) X(Factory) X(House) X(Isotile) X(Light) X(Script) X(Special) X(Team) X(Trigger) X(Action) X(Event) X(Waypoint) X(Tube) X(LightSource) X(EMPulse) X(TacticalMap) X(AITrigger) X(Neuron) X(AlphaShape) X(Weapon) X(Warhead)

// ---------------------------------------------
// Sequential index (0..N-1) - identity / RTTI byte source
// ---------------------------------------------
enum class AbstractIndex : uint8_t {
#define X(name) name,
	ABSTRACT_LEAF_LIST(X)
#undef X
	Count
};

constexpr size_t AbstractCount = static_cast<size_t>(AbstractIndex::Count);
static_assert(AbstractCount <= 64, "out of mask bits");

// ---------------------------------------------
// Bit mask enum - category tests only
// ---------------------------------------------
enum class AbstractIDType : uint64_t {
	None = 0,

#define X(name) name = uint64_t(1) << static_cast<unsigned>(AbstractIndex::name),
	ABSTRACT_LEAF_LIST(X)
#undef X

	// -- Category masks (no own bit) ----------
	Foot = Aircraft | Infantry | Unit,
	Techno = Building | Foot,
	Object = Techno | Anim | Bullet | Overlay | Particle | ParticleSystem
			 | Smudge | Terrain | VoxelAnim | Wave | Tiberium | FoggedObject | VeinholeMonster | Item,

	PureAbstract = Abstract | Factory | House | Isotile | Light
	| Script | Special | Team | Trigger | Action | Event | Waypoint | Tube | LightSource | EMPulse | TacticalMap | AITrigger | Neuron | AlphaShape | Weapon | Warhead,
};

constexpr AbstractIDType operator|(AbstractIDType a, AbstractIDType b)
{
	return static_cast<AbstractIDType>(static_cast<uint64_t>(a) | static_cast<uint64_t>(b));
}

constexpr AbstractIDType operator&(AbstractIDType a, AbstractIDType b)
{
	return static_cast<AbstractIDType>(static_cast<uint64_t>(a) & static_cast<uint64_t>(b));
}

constexpr AbstractIDType MaskOf(AbstractIndex index)
{
	return static_cast<AbstractIDType>(uint64_t(1) << static_cast<unsigned>(index));
}

constexpr bool IsA(AbstractIDType type, AbstractIDType category)
{
	return (type & category) != AbstractIDType::None;
}

// ---------------------------------------------
// RegisterAuto<T>: picks the right strategy for T automatically.
//
//   1. T has Save(ByteWriter&) const  AND  Load(ByteReader&)   -> instance codec
//   2. T has static Save(const T&, ByteWriter&) AND static Load(T&, ByteReader&)
//      -> static codec
//   3. T is trivially copyable and non-empty                    -> RegisterPod
//   4. otherwise                                                -> compile error
//
// Two equivalent signatures per mode, pick the one you prefer:
//
//   // instance (recommended: keeps Save/Load next to the data)
//   struct Foo {
//       void Save(ByteWriter&) const;
//       bool Load(ByteReader&);
//   };
//
//   // static (your sketch)
//   struct Foo {
//       static void Save(const Foo&, ByteWriter&);
//       static bool Load(Foo&, ByteReader&);
//   };
//
// If both are present, the instance form wins.
// ---------------------------------------------

template<typename>
inline constexpr bool always_false_v = false;

// ---------------------------------------------
// Byte IO (little-endian host assumed) for save/load
// ---------------------------------------------
struct ByteWriter {
		std::vector<uint8_t> Data;

		template<typename T>
		void Write(T value)
		{
			const auto * p = reinterpret_cast<const uint8_t *>(&value);
			this->Data.insert(this->Data.end(), p, p + sizeof(T));
		}

		template<typename E>
		void WriteEnum(E value)
		{
			this->Write<std::underlying_type_t<E>>(static_cast<std::underlying_type_t<E>>(value));
		}
		void Clear() { this->Data.clear(); }
};

struct ByteReader {
		const std::vector<uint8_t> & Data;
		size_t Pos = 0;
		size_t End = 0;
		bool Ok = true;

		// End bounds every read: a corrupted length or truncated payload cannot
		// read past the end of the intended payload (e.g. into a trailing checksum).
		explicit ByteReader(const std::vector<uint8_t> & data_, size_t end_ = SIZE_MAX) : Data {data_}, End {end_ == SIZE_MAX ? data_.size() : end_} {}

		template<typename T>
		T Read()
		{
			T value {};
			if (!this->Ok || this->Pos + sizeof(T) > this->End) {
				this->Ok = false;
				return value;
			}
			std::memcpy(&value, this->Data.data() + this->Pos, sizeof(T));
			this->Pos += sizeof(T);
			return value;
		}

		template<typename E>
		E ReadEnum()
		{
			return static_cast<E>(this->Read<std::underlying_type_t<E>>());
		}

		size_t Remaining() const { return this->End - this->Pos; }
		bool AtEnd() const { return this->Pos == this->End; }
};

template<typename T, typename = void>
struct HasInstanceCodec : std::false_type {
};

template<typename T>
struct HasInstanceCodec<T, std::void_t<decltype(std::declval<const T &>().Save(std::declval<ByteWriter &>())), decltype(std::declval<T &>().Load(std::declval<ByteReader &>()))>> : std::true_type {
};

template<typename T, typename = void>
struct HasStaticCodec : std::false_type {
};

template<typename T>
struct HasStaticCodec<T, std::void_t<decltype(T::Save(std::declval<const T &>(), std::declval<ByteWriter &>())), decltype(T::Load(std::declval<T &>(), std::declval<ByteReader &>()))>> : std::true_type {
};

#pragma region Hashing
// ---------------------------------------------
// FNV-1a helpers shared between CRC, hash, and save integrity
// ---------------------------------------------
static constexpr uint64_t FnvOffset = 14695981039346656037ull;
static constexpr uint64_t FnvPrime = 1099511628211ull;

static constexpr uint64_t FnvMix(uint64_t h, uint64_t v)
{
	return (h ^ v) * FnvPrime;
}

static uint64_t FnvOverBytes(const uint8_t * pData, size_t n)
{
	uint64_t h = FnvOffset;
	for (size_t i = 0; i < n; ++i) h = FnvMix(h, pData[i]);
	return h;
}

static uint64_t FnvOverBytes(const std::vector<uint8_t> & data)
{
	return FnvOverBytes(data.data(), data.size());
}
#pragma endregion

#pragma region EntityIdentity
// ---------------------------------------------
// Wire / stable ID: [type:8][generation:24][index:32]
// type byte = AbstractIndex + 1, so a valid ID is never 0
// ---------------------------------------------
struct EntityID {
		uint64_t Value {0};

		static constexpr unsigned TypeShift = 56;
		static constexpr unsigned GenShift = 32;
		static constexpr uint64_t GenMask = 0xFFFFFF;
		static constexpr uint64_t IndexMask = 0xFFFFFFFF;

		static constexpr EntityID Make(AbstractIndex type, uint32_t generation, uint32_t index)
		{
			const uint64_t typeByte = uint64_t(static_cast<uint8_t>(type)) + 1;
			return {(typeByte << TypeShift) | ((uint64_t(generation) & GenMask) << GenShift) | uint64_t(index)};
		}

		constexpr bool IsValid() const { return this->Value != 0; }
		constexpr uint32_t Generation() const { return uint32_t((this->Value >> GenShift) & GenMask); }
		constexpr uint32_t Index() const { return uint32_t(this->Value & IndexMask); }

		constexpr AbstractIndex Type() const
		{
			// Caller must ensure IsValid(): a default-constructed ID would
			// underflow the type byte (0 - 1) and yield an out-of-range index.
			assert(this->IsValid() && "Type() requires a valid EntityID");
			return static_cast<AbstractIndex>(uint8_t((this->Value >> TypeShift) - 1));
		}

		constexpr bool operator==(const EntityID &) const = default;
};

enum class InvalidReason : uint8_t {
	Deleted,
	Cloak,
	LimboAlive,
	OutsideMap
};

class EntityPool;
class EntityRegistry;
class EntityObject
{
	public:
		EntityID ID() const { return this->id; }
		AbstractIndex Type() const { return this->id.Type(); }
		AbstractIDType AbstractID() const { return MaskOf(this->id.Type()); }
		bool IsAlive() const { return this->isAlive; }

		// Hybrid: only "promoted" objects have an entt entity
		entt::entity Ecs() const { return this->ecs; }
		bool IsPromoted() const { return this->ecs != entt::null; }

		// Active == member of the registry's logic list (original: "in Logic").
		// Limbo / not-on-map objects are inactive.
		bool IsActive() const { return this->active; }

		// ScenarioClass::Get_Unique_ID value: monotonic, never reused, 0 when the
		// object was created before a scenario began. Not the same as ID().
		uint32_t UniqueID() const { return this->uniqueID; }

	private:
		friend class EntityPool;
		friend class EntityRegistry;

		explicit EntityObject(EntityID id_) : id {id_} {}

		// 8-byte first, then 4-byte, then flags: no interior padding
		EntityID id {}; // this object stable ID
		entt::entity ecs {entt::null}; //holding entt entity
		uint32_t logicSeq {0}; // 0 = not in the logic list
		uint32_t uniqueID {0}; //ScenarioClass unique ID
		bool isAlive {true}; //for marking this object pointer state is avaible but not usable object
		bool active {false}; //logic update
};
#pragma endregion

#pragma region EntityRefs
// ---------------------------------------------
// EntityRef: automatic weak reference to a live EntityObject
//
// Same intent as InvalidateObject in the original engine, but automatic:
// when the target is Destroy()ed, every EntityRef pointing at it is
// cleared by the registry, no owner bookkeeping required.
//
// Movable (unique_ptr transfer) so it can live inside entt components
// that entt may relocate when its pools grow. The RefNode itself lives
// on the heap and never moves; the registry tracks RefNode*, not EntityRef*.
// ---------------------------------------------
struct RefNode;
class IEntityRefHost
{
	public:
		virtual ~IEntityRefHost() = default;
		virtual void RegisterRef(RefNode & node) = 0;
		virtual void UnregisterRef(RefNode & node) = 0;
};

struct RefNode {
		uint64_t Value = 0;				  // EntityID.Value (0 = empty)
		IEntityRefHost * pHost = nullptr; // host to unregister from
};

class EntityRefBase
{
	public:
		EntityRefBase() = default;
		~EntityRefBase() { this->Reset(); }

		EntityRefBase(const EntityRefBase &) = delete;
		EntityRefBase & operator=(const EntityRefBase &) = delete;

		EntityRefBase(EntityRefBase && other) noexcept : pNode {std::move(other.pNode)} {}

		EntityRefBase & operator=(EntityRefBase && other) noexcept
		{
			if (this != &other) {
				this->Reset();
				this->pNode = std::move(other.pNode);
			}
			return *this;
		}

		EntityID Get() const { return EntityID {this->pNode ? this->pNode->Value : 0}; }
		bool IsValid() const { return this->pNode && this->pNode->Value != 0; }
		explicit operator bool() const { return this->IsValid(); }

		void Assign(EntityID id, IEntityRefHost & host)
		{
			if (this->pNode && this->pNode->Value == id.Value && this->pNode->pHost == &host) return;

			this->Reset();
			if (!id.IsValid()) return;

			if (!this->pNode) this->pNode = std::make_unique<RefNode>();
			this->pNode->Value = id.Value;
			this->pNode->pHost = &host;
			host.RegisterRef(*this->pNode);
		}

		void Reset()
		{
			if (!this->pNode) return;

			if (this->pNode->Value != 0 && this->pNode->pHost != nullptr) this->pNode->pHost->UnregisterRef(*this->pNode);
			this->pNode->Value = 0;
			this->pNode->pHost = nullptr;
		}

	private:
		std::unique_ptr<RefNode> pNode;
};

template<typename T = EntityID>
class EntityRef : public EntityRefBase
{
		static_assert(std::is_same_v<T, EntityID>, "EntityRef<T>: only EntityID supported");

	public:
		using EntityRefBase::Assign;
		using EntityRefBase::Get;
		using EntityRefBase::IsValid;
		using EntityRefBase::Reset;
		using EntityRefBase::operator bool;
};
#pragma endregion

#pragma region EntityPool
// ---------------------------------------------
// Fixed-capacity pool, deferred destruction, one per type.
// Occupancy is a bitset: Create/Release are O(1) and iteration scans words,
// so it costs O(capacity/64 + alive) and never shifts elements under a
// running loop.
// Lifecycle (Create/MarkDead/Flush) belongs to the registry.
// ---------------------------------------------
class EntityPool
{
		friend class EntityRegistry;
		friend struct ScratchTest; // tests drive the pool directly

	public:
		EntityPool(AbstractIndex type_, uint32_t capacity_) : capacity {capacity_}, aliveCount {}, type {type_}, slots {std::make_unique<Slot[]>(capacity_)}, occupiedBits((size_t(capacity_) + WordBits - 1) / WordBits, OccupancyWord(0)), freeList {}, pending {}
		{
			this->freeList.reserve(capacity_);
			for (uint32_t i = capacity_; i > 0; --i) // LIFO: slot 0 handed out first
				this->freeList.push_back(i - 1);
		}

		~EntityPool()
		{
			for (uint32_t i = 0; i < this->capacity; ++i) this->Release(i);
		}

		EntityPool(const EntityPool &) = delete;
		EntityPool & operator=(const EntityPool &) = delete;

#pragma region PoolStats
		uint32_t FreeCount() const { return uint32_t(this->freeList.size()); }
		uint32_t Capacity() const { return this->capacity; }
		uint32_t Count() const { return this->aliveCount; } // live objects only
		bool HasPending() const { return !this->pending.empty(); }
#pragma endregion

#pragma region PoolLookup
		EntityObject * Find(uint32_t index, uint32_t generation)
		{
			if (index >= this->capacity) return nullptr;

			Slot & slot = this->slots[index];
			if (!slot.Occupied || slot.Generation != generation) return nullptr;

			EntityObject * pEntity = Get(slot);
			return pEntity->isAlive ? pEntity : nullptr;
		}

		// Slot access for the registry (ECS sync, save/load)
		EntityObject * At(uint32_t index)
		{
			if (index >= this->capacity) return nullptr;

			Slot & slot = this->slots[index];
			return slot.Occupied ? Get(slot) : nullptr;
		}
#pragma endregion

#pragma region PoolIteration
		// Slot-order iteration over live objects.
		// An object created inside the loop is visited only if it lands in a
		// higher slot than the current one, and never twice.
		template<typename F>
		void ForEach(F && func)
		{
			for (uint32_t i = this->NextOccupied(0); i < this->capacity; i = this->NextOccupied(i + 1)) {
				EntityObject * pEntity = Get(this->slots[i]);
				if (pEntity->isAlive) func(pEntity);
			}
		}

		template<typename F>
		void ForEachOccupied(F && func) const
		{
			for (uint32_t i = this->NextOccupied(0); i < this->capacity; i = this->NextOccupied(i + 1)) func(i, *Get(this->slots[i]));
		}

		template<typename F>
		void ForEachPending(F && func)
		{
			for (const uint32_t index : this->pending) func(*Get(this->slots[index]));
		}

		// Range-for over live objects, slot order (deterministic)
		class Iterator
		{
			public:
				Iterator() = default;

				Iterator(EntityPool * pool_, uint32_t index_) : pool {pool_}, index {index_} { this->SkipToLive(); }

				EntityObject * operator*() const { return this->pool->At(this->index); }

				Iterator & operator++()
				{
					++this->index;
					this->SkipToLive();
					return *this;
				}

				bool operator==(const Iterator & other) const { return this->index == other.index; }
				bool operator!=(const Iterator & other) const { return this->index != other.index; }

			private:
				void SkipToLive()
				{
					if (!this->pool) return;

					this->index = this->pool->NextOccupied(this->index);
					while (this->index < this->pool->capacity) {
						const EntityObject * pEntity = this->pool->At(this->index);
						if (pEntity && pEntity->IsAlive()) return;
						this->index = this->pool->NextOccupied(this->index + 1);
					}
				}

				EntityPool * pool = nullptr;
				uint32_t index = 0;
		};

		Iterator begin() { return Iterator(this, 0); }
		Iterator end() { return Iterator(this, this->capacity); }
#pragma endregion

#pragma region PoolPersistence
		// Sync hash of allocation state
		uint64_t StateHash(uint64_t h) const
		{
			for (uint32_t i = this->NextOccupied(0); i < this->capacity; i = this->NextOccupied(i + 1)) {
				const Slot & slot = this->slots[i];
				const EntityObject * pEntity = Get(slot);
				const uint64_t flags = (pEntity->isAlive ? 2u : 1u) | (pEntity->IsPromoted() ? 4u : 0u) | (pEntity->active ? 8u : 0u);
				h = FnvMix(h, slot.Generation);
				h = FnvMix(h, flags);
				h = FnvMix(h, pEntity->uniqueID);
			}
			for (const uint32_t index : this->freeList) h = FnvMix(h, index);
			return h;
		}

		// Save: only valid at a safe point (nothing pending)
		bool Save(ByteWriter & w) const
		{
			if (!this->pending.empty()) return false;

			for (uint32_t i = 0; i < this->capacity; ++i) {
				const Slot & slot = this->slots[i];
				w.Write<uint32_t>(slot.Generation);
				w.Write<uint8_t>(slot.Occupied ? (Get(slot)->active ? 3 : 1) : 0); // bit0 occupied, bit1 active
				if (slot.Occupied) w.Write<uint32_t>(Get(slot)->uniqueID);
			}

			w.Write<uint32_t>(uint32_t(this->freeList.size()));
			for (const uint32_t index : this->freeList) w.Write<uint32_t>(index);
			return true;
		}

		// Load into a FRESH pool of the saved capacity
		bool Load(ByteReader & r)
		{
			if (!this->ReadSlots(r) || !this->ReadFreeList(r)) return false;

			return this->IsConsistent();
		}
#pragma endregion

	private:
		// One type for the words AND the shift width: change one without the
		// other and this stops compiling instead of silently dropping slots.
		using OccupancyWord = uint64_t;
		static constexpr uint32_t WordBits = 64;
		static_assert(sizeof(OccupancyWord) * 8 == WordBits, "occupancy word width mismatch");

		struct Slot {
				alignas(EntityObject) std::byte Storage[sizeof(EntityObject)];
				uint32_t Generation = 1;
				bool Occupied = false;
		};

		static EntityObject * Get(Slot & slot) { return std::launder(reinterpret_cast<EntityObject *>(slot.Storage)); }

		static const EntityObject * Get(const Slot & slot) { return std::launder(reinterpret_cast<const EntityObject *>(slot.Storage)); }

#pragma region PoolBitset
		void SetBit(uint32_t i) { this->occupiedBits[i / WordBits] |= OccupancyWord(1) << (i % WordBits); }
		void ClearBit(uint32_t i) { this->occupiedBits[i / WordBits] &= ~(OccupancyWord(1) << (i % WordBits)); }

		// first occupied slot >= from, or capacity if none
		uint32_t NextOccupied(uint32_t from) const
		{
			if (from >= this->capacity) return this->capacity;

			size_t word = from / WordBits;
			OccupancyWord bits = this->occupiedBits[word] & (~OccupancyWord(0) << (from % WordBits));
			while (true) {
				if (bits) return uint32_t(word * WordBits + std::countr_zero(bits));

				if (++word >= this->occupiedBits.size()) return this->capacity;

				bits = this->occupiedBits[word];
			}
		}
#pragma endregion

#pragma region PoolLifecycle
		EntityObject * Create()
		{
			if (this->freeList.empty()) return nullptr;

			const uint32_t index = this->freeList.back();
			this->freeList.pop_back();

			Slot & slot = this->slots[index];
			slot.Occupied = true;
			this->SetBit(index);
			++this->aliveCount;

			return new (slot.Storage) EntityObject(EntityID::Make(this->type, slot.Generation, index));
		}

		// Mark dead + queue (memory stays valid until Flush)
		bool MarkDead(EntityObject * pEntity)
		{
			if (!pEntity || !pEntity->isAlive) return false;

			pEntity->isAlive = false;
			--this->aliveCount;
			this->pending.push_back(pEntity->id.Index());
			return true;
		}

		// Once per frame at a fixed point
		void Flush()
		{
			for (const uint32_t index : this->pending) {
				this->Release(index);
				this->freeList.push_back(index);
			}
			this->pending.clear();
		}

		void Release(uint32_t index)
		{
			Slot & slot = this->slots[index];
			if (!slot.Occupied) return;

			Get(slot)->~EntityObject();
			slot.Occupied = false;
			this->ClearBit(index);
			slot.Generation = (slot.Generation + 1) & uint32_t(EntityID::GenMask);
			if (slot.Generation == 0) slot.Generation = 1; // 0 is reserved
		}
#pragma endregion

#pragma region PoolLoadHelpers
		bool ReadSlots(ByteReader & r)
		{
			for (uint32_t i = 0; i < this->capacity; ++i) {
				const uint32_t generation = r.Read<uint32_t>();
				const uint8_t flags = r.Read<uint8_t>();
				if (!r.Ok || generation == 0 || generation > EntityID::GenMask || flags > 3 || flags == 2) return false;

				const uint32_t uniqueID = (flags & 1) ? r.Read<uint32_t>() : 0;
				if (!r.Ok) return false;

				Slot & slot = this->slots[i];
				slot.Generation = generation;
				if (!(flags & 1)) continue;

				slot.Occupied = true;
				this->SetBit(i);
				++this->aliveCount;
				auto * pEntity = new (slot.Storage) EntityObject(EntityID::Make(this->type, generation, i));
				pEntity->active = (flags & 2) != 0;
				pEntity->uniqueID = uniqueID;
			}
			return true;
		}

		bool ReadFreeList(ByteReader & r)
		{
			const uint32_t count = r.Read<uint32_t>();
			if (!r.Ok || count > this->capacity) return false;

			this->freeList.clear();
			for (uint32_t i = 0; i < count; ++i) {
				const uint32_t index = r.Read<uint32_t>();
				if (!r.Ok || index >= this->capacity) return false;
				this->freeList.push_back(index);
			}
			return true;
		}

		// occupied + free must cover every slot exactly once, and
		// (nothing pending after a load) occupied count must equal aliveCount
		bool IsConsistent() const
		{
			uint32_t occupiedCount = 0;
			std::vector<uint8_t> seen(this->capacity, 0);
			for (uint32_t i = 0; i < this->capacity; ++i) {
				if (!this->slots[i].Occupied) continue;
				++occupiedCount;
				seen[i] = 1;
			}

			if (occupiedCount != this->aliveCount) return false;

			for (const uint32_t index : this->freeList) {
				if (index >= this->capacity || seen[index]++) return false;
			}

			for (uint32_t i = 0; i < this->capacity; ++i) {
				if (!seen[i]) return false;
			}
			return true;
		}
#pragma endregion

#pragma region PoolData
		// hot: read on every Find / iterate
		uint32_t capacity;
		uint32_t aliveCount;
		AbstractIndex type;
		std::unique_ptr<Slot[]> slots;
		std::vector<OccupancyWord> occupiedBits; // 1 bit per slot with live storage

		// cold: lifecycle only
		std::vector<uint32_t> freeList;
		std::vector<uint32_t> pending;
#pragma endregion
};
#pragma endregion

#pragma region EcsSideTypes
// ---------------------------------------------
// ECS-side components owned by the registry
// ---------------------------------------------
struct StableRef // ECS entity -> stable object
{
		EntityID Id;
};

struct DeadTag {
}; // set on Destroy, entity is freed at EndFrame
struct InactiveTag {
}; // set while not in the logic list: systems skip
#pragma endregion

#pragma region EntityRegistry

// ---------------------------------------------
// Registry: stable pools + entt hybrid, logic list, frame CRC, save/load, ghosts
//
// Frame shape (mirrors OpenTS Main_Loop):
//   TickLogic()  == Logic.AI()
//   EndFrame()   == Process_Deferred_Deletion() (+ CRC)
//   Save()       == Process_Pending_Save_Game(): only right after EndFrame
// ---------------------------------------------
// ---------------------------------------------
// Registry: stable pools + entt hybrid, logic list, frame CRC, save/load, ghosts
//
// Frame shape (mirrors OpenTS Main_Loop):
//   TickLogic()  == Logic.AI()
//   EndFrame()   == Process_Deferred_Deletion() (+ CRC)
//   Save()       == Process_Pending_Save_Game(): only right after EndFrame
// ---------------------------------------------
class EntityRegistry : public IEntityRefHost
{
	public:
		using Observer = std::function<void(InvalidReason, EntityObject *)>;
		using LogicFn = std::function<void(EntityRegistry &, EntityObject &)>;
		using PhaseFn = std::function<void(EntityRegistry &)>;
		using RebuildFn = std::function<void(EntityRegistry &)>;

		// Snapshot: list fixed before the first handler runs (original: Teams copy)
		// Live:     objects created during the pass in a later slot run too
		enum class PassMode : uint8_t {
			Snapshot,
			Live
		};

		static constexpr uint32_t SaveMagic = 0x31545345;
		static constexpr uint32_t SaveVersion = 6; // v6: UniqueID counter + per-object UID
		static constexpr uint32_t MaxPoolCapacity = 1u << 22;
		static constexpr uint32_t UniqueIDBase = 1000 * 1000; // ScenarioClass::Reset

#pragma region Lifecycle
		explicit EntityRegistry(uint32_t poolCapacity_ = 256) : poolCapacity {poolCapacity_} {}
		~EntityRegistry() override { this->DetachAllRefs(); }

		void SetPoolCap(size_t cap) {
			if (cap != this->poolCapacity)
				this->poolCapacity = cap;
		}

		void Reset()
		{
			this->DetachAllRefs();
			for (auto & pPool : this->pools) pPool.reset();

			this->ecs = entt::registry {};
			this->ghosts.clear();
			this->logicList.clear();
			this->uidMap.clear();
			this->orderedScratch.clear();
			this->typeScratch.clear();
			this->hashScratch.Clear();
			this->scenarioActive = false;
			this->uniqueCounter = 0;
			this->nextLogicSeq = 1;
			this->frame = 0;
			this->crc = 0;
		}
#pragma endregion

#pragma region Observers
		// Observers added while an Announce is running take effect afterwards
		void AddObserver(Observer observer)
		{
			if (this->announceDepth > 0)
				this->pendingObservers.push_back(std::move(observer));
			else
				this->observers.push_back(std::move(observer));
		}

		// Cloak / LimboAlive / OutsideMap: entity stays alive
		void Announce(InvalidReason reason, EntityObject * pEntity)
		{
			++this->announceDepth;
			for (size_t i = 0; i < this->observers.size(); ++i) this->observers[i](reason, pEntity);

			if (--this->announceDepth > 0 || this->pendingObservers.empty()) return;

			for (Observer & observer : this->pendingObservers) this->observers.push_back(std::move(observer));
			this->pendingObservers.clear();
		}
#pragma endregion

#pragma region StableObjects
		// inLogic: join the logic list now (appended, like Logic.Add on Unlimbo).
		// Pass false for limbo objects and for types run by a type pass
		// (Team, Factory, House...), then SetActive(p, true) when placed.
		EntityObject * Create(AbstractIndex type, bool inLogic = true)
		{
			EntityObject * pEntity = this->PoolFor(type).Create();
			if (!pEntity) return nullptr;

			this->AssignUniqueID(*pEntity);
			if (inLogic) this->SetActive(pEntity, true);
			return pEntity;
		}

		// Deferred delete: dead now, freed at EndFrame.
		// leaveGhost: a fogged-view holder keeps the ID listed after death.
		void Destroy(EntityObject * pEntity, bool leaveGhost = false)
		{
			if (!pEntity) return;

			const EntityID id = pEntity->ID();
			if (!this->PoolFor(pEntity->Type()).MarkDead(pEntity)) return;

			this->ClearRefsFor(id);

			if (pEntity->IsPromoted() && this->ecs.valid(pEntity->ecs)) this->ecs.emplace_or_replace<DeadTag>(pEntity->ecs);

			if (leaveGhost) this->ghosts.push_back(id);

			this->Announce(InvalidReason::Deleted, pEntity);
		}

		EntityObject * Resolve(EntityID id)
		{
			if (!id.IsValid()) return nullptr;

			if (static_cast<size_t>(id.Type()) >= AbstractCount) return nullptr;

			EntityPool * pPool = this->pools[static_cast<size_t>(id.Type())].get();
			return pPool ? pPool->Find(id.Index(), id.Generation()) : nullptr;
		}
#pragma endregion

#pragma region UniqueID
		// -----------------------------------------
		// UniqueID (AbstractClass::Create_ID / ScenarioClass::Get_Unique_ID)
		//
		// The game's stable ID is one running counter: pre-incremented, never
		// reused, 1,000,000 at scenario reset, and 0 for objects built before a
		// scenario exists. ID() stays the internal slot+generation handle; this is
		// the number the game would show. Lookups by UID never see dead objects.
		// -----------------------------------------

		// ScenarioClass::Reset. Refused while objects holding UIDs are alive,
		// since restarting the counter would hand out duplicates.
		bool BeginScenario()
		{
			if (!this->uidMap.empty()) return false;

			this->scenarioActive = true;
			this->uniqueCounter = UniqueIDBase;
			return true;
		}

		bool HasScenario() const { return this->scenarioActive; }
		uint32_t UniqueIDCounter() const { return this->uniqueCounter; }

		// ScenarioClass::Get_Unique_ID: pre-increment. Non-entity code may draw
		// from the same counter, exactly like the original.
		uint32_t GetUniqueID()
		{
			++this->uniqueCounter;
			return this->uniqueCounter;
		}

		// For the Read_INI step `Scen->UniqueID = uniqueid + 10000`. Forward only:
		// moving the counter back could re-issue a UID that is still in use.
		bool SetUniqueIDCounter(uint32_t value)
		{
			if (!this->scenarioActive || value < this->uniqueCounter) return false;

			this->uniqueCounter = value;
			return true;
		}

		EntityObject * FindByUID(uint32_t uid)
		{
			if (uid == 0) return nullptr;

			const auto it = this->uidMap.find(uid);
			return it != this->uidMap.end() ? this->Resolve(it->second) : nullptr;
		}
#pragma endregion

#pragma region PerTypeAccess
		EntityPool * PoolOf(AbstractIndex type) { return this->pools[static_cast<size_t>(type)].get(); }

		// for (EntityObject* p : reg.Objects(AbstractIndex::Unit)) { ... }
		// Live objects only, slot order. Destroy inside the loop is safe.
		// Objects created inside the loop are visited once, and only if they
		// land in a higher slot than the current one.
		struct ObjectRange {
				EntityPool * Pool;
				EntityPool::Iterator begin() const { return this->Pool ? this->Pool->begin() : EntityPool::Iterator {}; }
				EntityPool::Iterator end() const { return this->Pool ? this->Pool->end() : EntityPool::Iterator {}; }
		};

		ObjectRange Objects(AbstractIndex type) { return {this->PoolOf(type)}; }

		uint32_t Count(AbstractIndex type) const
		{
			const auto & pPool = this->pools[static_cast<size_t>(type)];
			return pPool ? pPool->Count() : 0;
		}

		uint32_t Count(AbstractIDType category) const
		{
			uint32_t total = 0;
			for (size_t i = 0; i < AbstractCount; ++i)
				if (IsA(MaskOf(static_cast<AbstractIndex>(i)), category)) total += this->Count(static_cast<AbstractIndex>(i));
			return total;
		}

		template<typename F>
		void ForEach(AbstractIndex type, F && func)
		{
			if (EntityPool * pPool = this->pools[static_cast<size_t>(type)].get()) pPool->ForEach(func);
		}

		template<typename F>
		void ForEachIn(AbstractIDType category, F && func)
		{
			for (size_t i = 0; i < AbstractCount; ++i) {
				if (!IsA(MaskOf(static_cast<AbstractIndex>(i)), category) || !this->pools[i]) continue;

				this->pools[i]->ForEach(func);
			}
		}

		// Snapshot for loops that create or destroy freely
		std::vector<EntityObject *> Collect(AbstractIDType category)
		{
			std::vector<EntityObject *> out;
			this->ForEachIn(category, [&](EntityObject * p) { out.push_back(p); });
			return out;
		}
#pragma endregion

#pragma region EcsHybrid
		entt::registry & Ecs() { return this->ecs; }
		const entt::registry & Ecs() const { return this->ecs; }

		// Give a live stable object an entt entity (idempotent).
		// Re-validates the handle: a stale entt::entity is repaired, not trusted.
		entt::entity Promote(EntityObject * pEntity)
		{
			if (!pEntity || !pEntity->isAlive) return entt::null;

			if (pEntity->IsPromoted() && this->ecs.valid(pEntity->ecs)) return pEntity->ecs;

			pEntity->ecs = this->ecs.create();
			this->ecs.emplace<StableRef>(pEntity->ecs, StableRef {pEntity->id});
			if (!pEntity->active) this->ecs.emplace<InactiveTag>(pEntity->ecs);
			return pEntity->ecs;
		}

		// Takes the object back out of the ECS. Immediate: do not call it for an
		// entity other than the current one while iterating an entt view.
		void Demote(EntityObject * pEntity)
		{
			if (!pEntity || !pEntity->IsPromoted()) return;

			this->DropEcs(*pEntity);
		}

		template<typename T, typename... Args>
		T * Add(EntityObject * pEntity, Args &&... args)
		{
			const entt::entity e = this->Promote(pEntity);
			if (e == entt::null) return nullptr;

			return &this->ecs.emplace_or_replace<T>(e, std::forward<Args>(args)...);
		}

		template<typename T>
		T * Get(EntityObject * pEntity)
		{
			if (!pEntity || !pEntity->IsPromoted()) return nullptr;

			return this->ecs.try_get<T>(pEntity->ecs);
		}

		template<typename T>
		void Remove(EntityObject * pEntity)
		{
			if (pEntity && pEntity->IsPromoted()) this->ecs.remove<T>(pEntity->ecs);
		}

		// ECS entity -> stable object (null if dead or not ours)
		EntityObject * FromEcs(entt::entity e)
		{
			if (!this->ecs.valid(e)) return nullptr;

			const StableRef * pRef = this->ecs.try_get<StableRef>(e);
			return pRef ? this->Resolve(pRef->Id) : nullptr;
		}

		// Deterministic system iteration: sorted by stable ID, skips dying and
		// inactive entities. entt's own order depends on creation history and is
		// NOT identical after a load, so this is the only safe view for systems.
		// Re-entrant: the scratch buffer is taken for the duration of the call.
		template<typename... Cs, typename F>
		void ForEachOrdered(F && func)
		{
			std::vector<std::pair<uint64_t, entt::entity>> order;
			order.swap(this->orderedScratch);
			order.clear();

			auto view = this->ecs.template view<StableRef, Cs...>(entt::exclude<DeadTag, InactiveTag>);
			for (const entt::entity e : view) order.emplace_back(this->ecs.template get<StableRef>(e).Id.Value, e);

			std::sort(order.begin(), order.end());

			for (const auto & [key, e] : order) {
				// a callback may have demoted or stripped a later entry
				if (!this->ecs.valid(e) || !this->ecs.template all_of<Cs...>(e)) continue;

				EntityObject * pEntity = this->Resolve(EntityID {key});
				if (pEntity) func(*pEntity, this->ecs.template get<Cs>(e)...);
			}

			this->orderedScratch.swap(order);
		}

		// Same as ForEachOrdered, but does NOT exclude InactiveTag.
		// Use this for systems that poll limbo / inactive objects:
		//   - triggers (edge-triggered, not per-frame logic)
		//   - behaviors on bullets / traps (may be inactive in the logic list
		//     but still need their behavior ticked)
		// Regular per-frame systems should keep using ForEachOrdered so
		// garrisoned / limbo entities stay out of their sight.
		template<typename... Cs, typename F>
		void ForEachOrderedAll(F && func)
		{
			std::vector<std::pair<uint64_t, entt::entity>> order;
			order.swap(this->orderedScratch);
			order.clear();

			auto view = this->ecs.template view<StableRef, Cs...>(entt::exclude<DeadTag>);
			for (const entt::entity e : view) order.emplace_back(this->ecs.template get<StableRef>(e).Id.Value, e);

			std::sort(order.begin(), order.end());

			for (const auto & [key, e] : order) {
				if (!this->ecs.valid(e) || !this->ecs.template all_of<Cs...>(e)) continue;

				EntityObject * pEntity = this->Resolve(EntityID {key});
				if (pEntity) func(*pEntity, this->ecs.template get<Cs>(e)...);
			}

			this->orderedScratch.swap(order);
		}
#pragma endregion

#pragma region ComponentCodecs
		// After a Load(), per-component: reserve vector capacity for n entities.
		template<typename T>
		void ReserveComponentSlots(size_t n)
		{
			this->ecs.storage<T>().reserve(n);
		}

		// Plain-data components that persist in saves and the CRC.
		// Tag must be unique and identical on every client.
		// Raw bytes are saved AND hashed, so padding is forbidden: padding is
		// indeterminate and would make equal states hash differently.
		template<typename T>
		void RegisterPod(uint32_t tag)
		{
			static_assert(std::is_trivially_copyable_v<T> && !std::is_empty_v<T>, "POD data component only");
			static_assert(std::has_unique_object_representations_v<T>, "padding bytes would enter the save blob and StateHash: give T Save/Load instead");

			if (tag == 0 || this->FindCodec(tag)) return;

			ComponentCodec codec;
			codec.Tag = tag;
			codec.Has = [](const entt::registry & r, entt::entity e) {
				return r.all_of<T>(e);
			};
			codec.Save = [](const entt::registry & r, entt::entity e, ByteWriter & w) {
				w.Write<T>(r.get<T>(e));
			};
			codec.Load = [](entt::registry & r, entt::entity e, ByteReader & rd) {
				const T value = rd.Read<T>();
				if (!rd.Ok) return false;
				r.emplace_or_replace<T>(e, value);
				return true;
			};
			this->InsertCodec(std::move(codec));
		}

		// Custom serialization for components that own heap data (vectors, maps, etc.).
		// The Save callback is used BOTH for save/load and for StateHash, so it must
		// be deterministic and must write exactly what Load reads back.
		//
		// Contract:
		//   - save(const T&, ByteWriter&): append every field that Load will read.
		//   - load(T&, ByteReader&): fill the default-constructed T from the bytes,
		//                            return false on any inconsistency.
		//   - Failures must leave T in a valid state (the wrapper discards the value).
		template<typename T>
		void RegisterCodec(uint32_t tag, std::function<void(const T &, ByteWriter &)> save, std::function<bool(T &, ByteReader &)> load)
		{
			if (tag == 0 || this->FindCodec(tag)) return;

			ComponentCodec codec;
			codec.Tag = tag;
			codec.Has = [](const entt::registry & r, entt::entity e) {
				return r.all_of<T>(e);
			};
			codec.Save = [save = std::move(save)](const entt::registry & r, entt::entity e, ByteWriter & w) {
				save(r.get<T>(e), w);
			};
			codec.Load = [load = std::move(load)](entt::registry & r, entt::entity e, ByteReader & rd) {
				T value {};
				if (!load(value, rd)) return false;
				r.emplace_or_replace<T>(e, std::move(value));
				return true;
			};
			this->InsertCodec(std::move(codec));
		}

		template<typename T>
		static void RegisterAuto(EntityRegistry & reg, uint32_t tag)
		{
			if constexpr (HasInstanceCodec<T>::value) {
				reg.RegisterCodec<T>(tag, [](const T & v, ByteWriter & w) { v.Save(w); }, [](T & v, ByteReader & r) { return v.Load(r); });
			} else if constexpr (HasStaticCodec<T>::value) {
				reg.RegisterCodec<T>(tag, [](const T & v, ByteWriter & w) { T::Save(v, w); }, [](T & v, ByteReader & r) { return T::Load(v, r); });
			} else if constexpr (std::is_trivially_copyable_v<T> && !std::is_empty_v<T>) {
				reg.RegisterPod<T>(tag);
			} else {
				static_assert(always_false_v<T>, "RegisterAuto<T>: T is not trivially copyable and has no Save/Load. "
												 "Add `void Save(ByteWriter&) const;` and `bool Load(ByteReader&);` "
												 "to T, or use RegisterCodec<T>(...) manually.");
			}
		}

		// Keyed by component type hash: the old `hash % 16` let two types collide
		// and silently overwrite each other's hook. std::map keeps run order deterministic.
		template<typename T>
		void SetRebuildHook(RebuildFn hook)
		{
			this->rebuildHooks[entt::type_hash<T>::value()] = std::move(hook);
		}

		void RunRebuildHooks()
		{
			for (auto & [key, fn] : this->rebuildHooks)
				if (fn) fn(*this);
		}
#pragma endregion

#pragma region Logic
		// One handler per concrete type (the virtual AI() of that class).
		// Not saved: register again after a load.
		void SetLogic(AbstractIndex type, LogicFn fn) { this->logicFns[static_cast<size_t>(type)] = std::move(fn); }

		// Phases run in order inside TickLogic, like the sections of Logic.AI.
		// A phase is any callable; inside it call RunObjectList / RunTypes.
		// No phases registered == just the object list.
		void AddLogicPhase(PhaseFn fn) { this->phases.push_back(std::move(fn)); }
		void ClearLogicPhases() { this->phases.clear(); }

		// Join / leave the logic list. Joining appends, so leave + join moves
		// the object to the end (original: Remove then Add).
		void SetActive(EntityObject * pEntity, bool active)
		{
			if (!pEntity || !pEntity->isAlive || pEntity->active == active) return;

			pEntity->active = active;
			if (active) {
				pEntity->logicSeq = this->NextSeq();
				this->logicList.push_back({pEntity, pEntity->logicSeq});
			} else {
				pEntity->logicSeq = 0; // its list entry is now stale; dropped at flush
			}

			this->SyncInactiveTag(*pEntity);
		}

		// The object pass: walks the logic list in activation order with a LIVE
		// size, exactly like `for (i = 0; i < Count(); i++) obj->AI()`:
		//  - objects activated during the pass are appended and run this frame
		//  - dead or deactivated objects are skipped
		void RunObjectList()
		{
			for (size_t i = 0; i < this->logicList.size(); ++i) {
				const LogicEntry entry = this->logicList[i]; // copy: handlers may append
				if (!IsLive(entry)) continue;

				const LogicFn & fn = this->logicFns[static_cast<size_t>(entry.Object->Type())];
				if (fn) fn(*this, *entry.Object);
			}
		}

		// Type pass for things that are not in the logic list (Team, Factory,
		// House...). Types in the group run in AbstractIndex order, slot order
		// inside each type. Ignores the active flag.
		void RunTypes(AbstractIDType group, PassMode mode)
		{
			if (mode == PassMode::Live)
				this->RunTypesLive(group);
			else
				this->RunTypesSnapshot(group);
		}

		void TickLogic()
		{
			if (this->phases.empty()) {
				this->RunObjectList();
				return;
			}

			for (size_t i = 0; i < this->phases.size(); ++i) this->phases[i](*this);
		}

		// Whole frame: logic, then deferred deletion + CRC
		void RunFrame()
		{
			this->TickLogic();
			this->EndFrame();
		}

		// Entries that would run right now, in order (tests / debugging)
		std::vector<EntityID> LogicList() const
		{
			std::vector<EntityID> out;
			for (const LogicEntry & entry : this->logicList)
				if (IsLive(entry)) out.push_back(entry.Object->id);
			return out;
		}
#pragma endregion

#pragma region Ghosts
		// Ghosts: dead but still visible under fog
		bool HasGhost(EntityID id) const
		{
			for (const EntityID ghost : this->ghosts)
				if (ghost == id) return true;
			return false;
		}

		void RemoveGhost(EntityID id)
		{
			for (auto it = this->ghosts.begin(); it != this->ghosts.end(); ++it) {
				if (*it == id) {
					this->ghosts.erase(it);
					return;
				}
			}
		}

		size_t GhostCount() const { return this->ghosts.size(); }
#pragma endregion

#pragma region FrameAndSync
		// Process_Deferred_Deletion + CRC. Call once per frame after TickLogic.
		void EndFrame()
		{
			this->Flush();
			this->crc = (this->crc ^ this->StateHash()) * FnvPrime;
			++this->frame;
		}

		uint64_t FrameCRC() const { return this->crc; }
		uint64_t Frame() const { return this->frame; }

		// Pools + ghosts + logic order + scenario counter + registered ECS components
		uint64_t StateHash() const
		{
			uint64_t h = FnvOffset;
			for (const auto & pPool : this->pools)
				if (pPool) h = pPool->StateHash(h);

			for (const EntityID ghost : this->ghosts) h = FnvMix(h, ghost.Value);

			for (const LogicEntry & entry : this->logicList)
				if (IsLive(entry)) h = FnvMix(h, entry.Object->id.Value);

			h = FnvMix(h, this->scenarioActive ? 1 : 0);
			h = FnvMix(h, this->uniqueCounter);

			this->hashScratch.Clear();
			this->WriteEcs(this->hashScratch);
			for (const uint8_t b : this->hashScratch.Data) h = FnvMix(h, b);
			return h;
		}
#pragma endregion

#pragma region SaveLoad
		// Nothing may be pending: a save taken mid-frame would perturb only the
		// client that saved (its freed slots would be recycled early).
		bool CanSave() const
		{
			for (const auto & pPool : this->pools)
				if (pPool && pPool->HasPending()) return false;
			return true;
		}

		// Empty vector if !CanSave(). Call right after EndFrame.
		std::vector<uint8_t> Save() const
		{
			if (!this->CanSave()) return {};

			ByteWriter w;
			w.Write<uint32_t>(SaveMagic);
			w.Write<uint32_t>(SaveVersion);
			w.Write<uint32_t>(this->poolCapacity);
			w.Write<uint64_t>(this->frame);
			w.Write<uint64_t>(this->crc);
			w.Write<uint8_t>(this->scenarioActive ? 1 : 0);
			w.Write<uint32_t>(this->uniqueCounter);

			for (const auto & pPool : this->pools) WritePool(w, pPool.get());

			w.Write<uint32_t>(uint32_t(this->ghosts.size()));
			for (const EntityID ghost : this->ghosts) w.Write<uint64_t>(ghost.Value);

			this->WriteLogicList(w);
			this->WriteEcs(w);

			// Trailing FNV-1a over everything above: catches corruption that
			// still parses. Integrity only, not authentication.
			const uint64_t checksum = FnvOverBytes(w.Data);
			w.Write<uint64_t>(checksum);
			return std::move(w.Data);
		}

		// All-or-nothing: registry untouched on failure.
		// Component pointers and entt entity values are NOT preserved across a load.
		bool Load(const std::vector<uint8_t> & data)
		{
			if (data.size() < sizeof(uint64_t)) return false;

			const size_t payloadSize = data.size() - sizeof(uint64_t);
			uint64_t storedChecksum = 0;
			std::memcpy(&storedChecksum, data.data() + payloadSize, sizeof(uint64_t));

			if (FnvOverBytes(data.data(), payloadSize) != storedChecksum) return false;

			ByteReader r {data, payloadSize};

			if (r.Read<uint32_t>() != SaveMagic || r.Read<uint32_t>() != SaveVersion) return false;

			const uint32_t capacity = r.Read<uint32_t>();
			const uint64_t savedFrame = r.Read<uint64_t>();
			const uint64_t savedCRC = r.Read<uint64_t>();
			const uint8_t savedScenario = r.Read<uint8_t>();
			const uint32_t savedCounter = r.Read<uint32_t>();
			if (!r.Ok || capacity == 0 || capacity > MaxPoolCapacity) return false;

			// no scenario means no counter
			if (savedScenario > 1 || (savedScenario == 0 && savedCounter != 0)) return false;

			PoolArray loaded;
			for (size_t i = 0; i < AbstractCount; ++i) {
				if (!ReadPool(r, static_cast<AbstractIndex>(i), loaded[i])) return false;
			}

			std::vector<EntityID> loadedGhosts;
			if (!ReadGhosts(r, loadedGhosts)) return false;

			std::vector<LogicEntry> loadedLogic;
			if (!this->ReadLogicList(r, loaded, loadedLogic)) return false;

			entt::registry loadedEcs;
			if (!this->ReadEcs(r, loaded, loadedEcs)) return false;

			if (!r.AtEnd()) return false;

			std::unordered_map<uint32_t, EntityID> loadedUids;
			if (!BuildUidMap(loaded, savedScenario != 0, savedCounter, loadedUids)) return false;

			this->scenarioActive = savedScenario != 0;
			this->uniqueCounter = savedCounter;
			this->uidMap = std::move(loadedUids);
			this->nextLogicSeq = uint32_t(loadedLogic.size()) + 1;
			this->pools = std::move(loaded);
			this->ecs = std::move(loadedEcs);
			this->ghosts = std::move(loadedGhosts);
			this->logicList = std::move(loadedLogic);
			this->poolCapacity = capacity;
			this->frame = savedFrame;
			this->crc = savedCRC;
			this->RunRebuildHooks();
			return true;
		}
#pragma endregion

#pragma region RefTracking
		// IEntityRefHost
		void RegisterRef(RefNode & node) override { this->refsByTarget[node.Value].push_back(&node); }

		void UnregisterRef(RefNode & node) override
		{
			const auto it = this->refsByTarget.find(node.Value);
			if (it == this->refsByTarget.end()) return;

			auto & nodes = it->second;
			nodes.erase(std::remove(nodes.begin(), nodes.end(), &node), nodes.end());
			if (nodes.empty()) this->refsByTarget.erase(it);
		}

		// Clear every EntityRef whose target is this ID
		void ClearRefsFor(EntityID id)
		{
			const auto it = this->refsByTarget.find(id.Value);
			if (it == this->refsByTarget.end()) return;

			for (RefNode * pNode : it->second) *pNode = RefNode {};
			this->refsByTarget.erase(it);
		}
#pragma endregion

	private:
		using PoolArray = std::array<std::unique_ptr<EntityPool>, AbstractCount>;

		struct ComponentCodec {
				uint32_t Tag = 0;
				std::function<bool(const entt::registry &, entt::entity)> Has;
				std::function<void(const entt::registry &, entt::entity, ByteWriter &)> Save;
				std::function<bool(entt::registry &, entt::entity, ByteReader &)> Load;
		};

		// A logic list slot. Valid only while the object is alive, active and
		// its sequence number still matches (leave + join makes the old one stale).
		struct LogicEntry {
				EntityObject * Object;
				uint32_t Seq;
		};

#pragma region Internals
		static bool IsLive(const LogicEntry & e) { return e.Object->isAlive && e.Object->active && e.Object->logicSeq == e.Seq; }

		uint32_t NextSeq()
		{
			if (this->nextLogicSeq == 0) this->nextLogicSeq = 1; // 0 is reserved for "not listed"
			return this->nextLogicSeq++;
		}

		// Destructor body runs before member destruction, so refs are nulled
		// before ecs destroys the components that hold them.
		void DetachAllRefs()
		{
			for (auto & [id, nodes] : this->refsByTarget)
				for (RefNode * pNode : nodes) *pNode = RefNode {};
			this->refsByTarget.clear();
		}

		void InsertCodec(ComponentCodec && codec)
		{
			const auto pos = std::lower_bound(this->codecs.begin(), this->codecs.end(), codec.Tag, [](const ComponentCodec & c, uint32_t t) { return c.Tag < t; });
			this->codecs.insert(pos, std::move(codec));
		}

		const ComponentCodec * FindCodec(uint32_t tag) const
		{
			const auto it = std::lower_bound(this->codecs.begin(), this->codecs.end(), tag, [](const ComponentCodec & c, uint32_t t) { return c.Tag < t; });
			if (it != this->codecs.end() && it->Tag == tag) return &*it;
			return nullptr;
		}

		void SyncInactiveTag(EntityObject & entity)
		{
			if (!entity.IsPromoted() || !this->ecs.valid(entity.ecs)) return;

			if (entity.active)
				this->ecs.remove<InactiveTag>(entity.ecs);
			else
				this->ecs.emplace_or_replace<InactiveTag>(entity.ecs);
		}

		void DropEcs(EntityObject & entity)
		{
			if (this->ecs.valid(entity.ecs)) this->ecs.destroy(entity.ecs);
			entity.ecs = entt::null;
		}

		EntityPool & PoolFor(AbstractIndex type)
		{
			auto & pPool = this->pools[static_cast<size_t>(type)];
			if (!pPool) pPool = std::make_unique<EntityPool>(type, this->poolCapacity);
			return *pPool;
		}

		void AssignUniqueID(EntityObject & entity)
		{
			if (!this->scenarioActive) return; // original: Scen == NULL -> ID 0

			entity.uniqueID = this->GetUniqueID();
			this->uidMap.emplace(entity.uniqueID, entity.id);
		}

		// Process_Deferred_Deletion: drop stale logic entries first (their
		// objects are about to be released), then ECS entities, then pool slots.
		void Flush()
		{
			std::erase_if(this->logicList, [](const LogicEntry & e) { return !IsLive(e); });

			for (auto & pPool : this->pools) {
				if (!pPool) continue;

				pPool->ForEachPending([this](EntityObject & e) {
					if (e.uniqueID != 0) this->uidMap.erase(e.uniqueID);
					this->DropEcs(e);
				});
				pPool->Flush();
			}
		}

		void RunTypesLive(AbstractIDType group)
		{
			for (size_t i = 0; i < AbstractCount; ++i) {
				if (!IsA(MaskOf(static_cast<AbstractIndex>(i)), group) || !this->pools[i] || !this->logicFns[i]) continue;

				for (EntityObject * pEntity : *this->pools[i]) this->logicFns[i](*this, *pEntity);
			}
		}

		void RunTypesSnapshot(AbstractIDType group)
		{
			std::vector<EntityObject *> snapshot;
			snapshot.swap(this->typeScratch); // re-entrant: nested passes get their own
			snapshot.clear();

			this->ForEachIn(group, [&](EntityObject * p) {
				if (this->logicFns[static_cast<size_t>(p->Type())]) snapshot.push_back(p);
			});

			for (EntityObject * pEntity : snapshot) {
				if (pEntity->IsAlive()) this->logicFns[static_cast<size_t>(pEntity->Type())](*this, *pEntity);
			}

			this->typeScratch.swap(snapshot);
		}
#pragma endregion

#pragma region SerializationHelpers
		// Every UID must be unique, drawn from a scenario, and not above the counter
		static bool BuildUidMap(PoolArray & loaded, bool scenario, uint32_t counter, std::unordered_map<uint32_t, EntityID> & out)
		{
			bool ok = true;
			for (const auto & pPool : loaded) {
				if (!pPool) continue;

				pPool->ForEachOccupied([&](uint32_t, const EntityObject & e) {
					if (e.uniqueID == 0) return;

					if (!scenario || e.uniqueID > counter || !out.emplace(e.uniqueID, e.id).second) ok = false;
				});
			}
			return ok;
		}

		// -- Logic list: [count] then EntityID per live entry, in order --
		void WriteLogicList(ByteWriter & w) const
		{
			const std::vector<EntityID> ids = this->LogicList();
			w.Write<uint32_t>(uint32_t(ids.size()));
			for (const EntityID id : ids) w.Write<uint64_t>(id.Value);
		}

		// Every listed ID must resolve to an occupied, active, not-yet-listed
		// object, and every active object must be listed.
		static bool ReadLogicList(ByteReader & r, PoolArray & loaded, std::vector<LogicEntry> & out)
		{
			const uint32_t count = r.Read<uint32_t>();
			if (!r.Ok || uint64_t(count) * sizeof(uint64_t) > r.Remaining()) return false;

			out.reserve(count);
			for (uint32_t i = 0; i < count; ++i) {
				const EntityID id {r.Read<uint64_t>()};
				if (!r.Ok || !id.IsValid() || static_cast<size_t>(id.Type()) >= AbstractCount) return false;

				EntityPool * pPool = loaded[static_cast<size_t>(id.Type())].get();
				EntityObject * pEntity = pPool ? pPool->At(id.Index()) : nullptr;
				if (!pEntity || pEntity->id != id || !pEntity->active || pEntity->logicSeq != 0) return false;

				pEntity->logicSeq = i + 1;
				out.push_back({pEntity, i + 1});
			}

			uint64_t activeCount = 0;
			for (const auto & pPool : loaded) {
				if (!pPool) continue;
				pPool->ForEachOccupied([&](uint32_t, const EntityObject & e) { activeCount += e.active ? 1 : 0; });
			}
			return activeCount == count;
		}

		// -- ECS records: [count] then per promoted object:
		//    type:u8, slot:u32, componentCount:u32, (tag:u32, payload)*
		void WriteEcs(ByteWriter & out) const
		{
			ByteWriter body;
			uint32_t count = 0;

			for (size_t t = 0; t < AbstractCount; ++t) {
				if (!this->pools[t]) continue;

				this->pools[t]->ForEachOccupied([&](uint32_t index, const EntityObject & e) {
					if (!e.IsPromoted()) return;

					this->WriteEcsRecord(body, static_cast<uint8_t>(t), index, e.ecs);
					++count;
				});
			}

			out.Write<uint32_t>(count);
			out.Data.insert(out.Data.end(), body.Data.begin(), body.Data.end());
		}

		void WriteEcsRecord(ByteWriter & w, uint8_t type, uint32_t index, entt::entity e) const
		{
			std::vector<const ComponentCodec *> present;
			for (const ComponentCodec & codec : this->codecs)
				if (codec.Has(this->ecs, e)) present.push_back(&codec);

			w.Write<uint8_t>(type);
			w.Write<uint32_t>(index);
			w.Write<uint32_t>(uint32_t(present.size()));
			for (const ComponentCodec * pCodec : present) {
				w.Write<uint32_t>(pCodec->Tag);
				pCodec->Save(this->ecs, e, w);
			}
		}

		bool ReadEcs(ByteReader & r, PoolArray & loaded, entt::registry & out) const
		{
			constexpr uint64_t MinRecordSize = 1 + 4 + 4;

			const uint32_t count = r.Read<uint32_t>();
			if (!r.Ok || uint64_t(count) * MinRecordSize > r.Remaining()) return false;

			for (uint32_t i = 0; i < count; ++i) {
				if (!this->ReadEcsRecord(r, loaded, out)) return false;
			}
			return true;
		}

		bool ReadEcsRecord(ByteReader & r, PoolArray & loaded, entt::registry & out) const
		{
			const uint8_t type = r.Read<uint8_t>();
			const uint32_t index = r.Read<uint32_t>();
			const uint32_t componentCount = r.Read<uint32_t>();
			if (!r.Ok || type >= AbstractCount || !loaded[type] || componentCount > this->codecs.size()) return false;

			EntityObject * pEntity = loaded[type]->At(index);
			if (!pEntity || pEntity->IsPromoted()) return false;

			pEntity->ecs = out.create();
			out.emplace<StableRef>(pEntity->ecs, StableRef {pEntity->ID()});

			// InactiveTag is derived from the 'active' flag the pool saved
			if (!pEntity->active) out.emplace<InactiveTag>(pEntity->ecs);

			for (uint32_t c = 0; c < componentCount; ++c) {
				const ComponentCodec * pCodec = this->FindCodec(r.Read<uint32_t>());
				if (!r.Ok || !pCodec || !pCodec->Load(out, pEntity->ecs, r)) return false;
			}
			return true;
		}

		static void WritePool(ByteWriter & w, const EntityPool * pPool)
		{
			w.Write<uint8_t>(pPool ? 1 : 0);
			if (!pPool) return;

			w.Write<uint32_t>(pPool->Capacity());
			pPool->Save(w);
		}

		static bool ReadPool(ByteReader & r, AbstractIndex type, std::unique_ptr<EntityPool> & out)
		{
			const uint8_t present = r.Read<uint8_t>();
			if (!r.Ok || present > 1) return false;

			if (!present) return true;

			const uint32_t capacity = r.Read<uint32_t>();
			if (!r.Ok || capacity == 0 || capacity > MaxPoolCapacity) return false;

			// Each slot costs 5 bytes in the blob (generation + flags). Refuse a
			// claimed capacity the remaining payload cannot back BEFORE allocating.
			if (uint64_t(capacity) * 5 > r.Remaining()) return false;

			out = std::make_unique<EntityPool>(type, capacity);
			return out->Load(r);
		}

		static bool ReadGhosts(ByteReader & r, std::vector<EntityID> & out)
		{
			const uint32_t count = r.Read<uint32_t>();
			if (!r.Ok || uint64_t(count) * sizeof(uint64_t) > r.Remaining()) return false;

			for (uint32_t i = 0; i < count; ++i) {
				const uint64_t value = r.Read<uint64_t>();
				if (!r.Ok) return false;
				out.push_back(EntityID {value});
			}
			return true;
		}
#pragma endregion

#pragma region RegistryData
		// -- hot scalars: 8-byte first, bool last (no interior padding) --
		uint64_t frame {};
		uint64_t crc {};
		uint32_t uniqueCounter {};
		uint32_t poolCapacity {};
		uint32_t announceDepth {};
		uint32_t nextLogicSeq {1};
		bool scenarioActive {};

		// -- per-frame state --
		PoolArray pools {};
		entt::registry ecs {};
		std::vector<LogicEntry> logicList {}; // activation order
		std::array<LogicFn, AbstractCount> logicFns {};

		// -- lookup / tracking --
		std::unordered_map<uint32_t, EntityID> uidMap {};					  // lookup only, never iterated
		std::unordered_map<uint64_t, std::vector<RefNode *>> refsByTarget {}; // for efficient ref clearing
		std::vector<EntityID> ghosts {};

		// -- reused scratch buffers --
		mutable ByteWriter hashScratch {};								  // reused by StateHash
		std::vector<std::pair<uint64_t, entt::entity>> orderedScratch {}; // reused by ForEachOrdered
		std::vector<EntityObject *> typeScratch {};						  // reused by snapshot passes

		// -- cold: configured once --
		std::vector<ComponentCodec> codecs {};
		std::vector<Observer> observers {};
		std::vector<Observer> pendingObservers {}; // added during an Announce
		std::vector<PhaseFn> phases {};
		std::map<entt::id_type, RebuildFn> rebuildHooks {};
#pragma endregion
};

#pragma endregion

#pragma region BitFlags
template<typename EnumT>
struct BitFlags {
		using UnderlyingT = std::underlying_type_t<EnumT>;

		static constexpr size_t BitCount = static_cast<size_t>(EnumT::Count);

		// Smallest native word that holds all flags; capped at 32-bit (native on x86-32)
		using WordT = std::conditional_t<(BitCount <= 8), uint8_t, std::conditional_t<(BitCount <= 16), uint16_t, uint32_t>>;

		static constexpr size_t WordBits = sizeof(WordT) * 8;
		static constexpr size_t WordCount = (BitCount == 0) ? 1 : (BitCount + WordBits - 1) / WordBits;

		// --- Compile-Time Safety Guardrails ---
		static_assert(std::is_unsigned_v<UnderlyingT>, "BitFlags enum must have an unsigned underlying type (e.g., enum class MyFlag : uint32_t).");
		static_assert(BitCount > 0, "BitFlags enum must define at least one flag before EnumT::Count.");
		static_assert(BitCount <= 1024, "BitFlags exceeded 1024 flags—consider splitting into separate components!");

		std::array<WordT, WordCount> words {}; // Always zero-initialized

	private:
		// ------------------------------------------------------------
		// Internal helpers
		// ------------------------------------------------------------
		static constexpr size_t WordOf(size_t idx) noexcept { return idx / WordBits; }

		static constexpr WordT MaskOf(size_t idx) noexcept { return static_cast<WordT>(WordT {1} << (idx % WordBits)); }

		constexpr bool TestIdx(size_t idx) const noexcept { return (words[WordOf(idx)] & MaskOf(idx)) != 0; }

		constexpr void SetIdx(size_t idx, bool value) noexcept
		{
			const WordT mask = MaskOf(idx);
			WordT & word = words[WordOf(idx)];

			if (value)
				word |= mask;
			else
				word &= static_cast<WordT>(~mask);
		}

	public:
		// ------------------------------------------------------------
		// Single-Flag Operations
		// ------------------------------------------------------------
		constexpr bool Has(EnumT flag) const noexcept { return TestIdx(static_cast<size_t>(flag)); }

		template<bool value>
		constexpr void Set(EnumT flag) noexcept
		{
			SetIdx(static_cast<size_t>(flag), value);
		}

		constexpr void SetWith(EnumT flag, bool value) noexcept { SetIdx(static_cast<size_t>(flag), value); }

		constexpr bool ExchangeWith(EnumT flag, bool value) noexcept
		{
			const bool oldValue = Has(flag);
			SetIdx(static_cast<size_t>(flag), value);
			return oldValue;
		}

		template<bool value>
		constexpr bool Exchange(EnumT flag) noexcept
		{
			return ExchangeWith(flag, value);
		}

		constexpr void Flip(EnumT flag) noexcept
		{
			const auto idx = static_cast<size_t>(flag);
			words[WordOf(idx)] ^= MaskOf(idx);
		}

		// ------------------------------------------------------------
		// Multi-Flag & Query Operations
		// ------------------------------------------------------------
		template<typename... Flags>
		constexpr auto GetMany(Flags... flags) const noexcept
		{
			static_assert(sizeof...(Flags) > 0, "GetMany() requires at least one flag!");
			static_assert((std::is_same_v<Flags, EnumT> && ...), "All arguments must match EnumT!");
			return std::make_tuple(Has(flags)...);
		}

		template<typename... Flags>
		constexpr bool HasAny(Flags... flags) const noexcept
		{
			static_assert((std::is_same_v<Flags, EnumT> && ...), "All arguments must match EnumT!");
			return (Has(flags) || ...);
		}

		template<typename... Flags>
		constexpr bool HasAll(Flags... flags) const noexcept
		{
			static_assert((std::is_same_v<Flags, EnumT> && ...), "All arguments must match EnumT!");
			return (Has(flags) && ...);
		}

		constexpr bool Any() const noexcept
		{
			for (const WordT w : words)
				if (w != 0) return true;
			return false;
		}

		constexpr bool None() const noexcept { return !Any(); }

		constexpr size_t CountSet() const noexcept
		{
			size_t total = 0;
			for (const WordT w : words) total += static_cast<size_t>(std::popcount(w));
			return total;
		}

		constexpr void Clear() noexcept { words.fill(0); }

		constexpr bool operator==(const BitFlags &) const noexcept = default;
};
#pragma endregion
#endif

/*
**	This class is the base class for all game objects that have an existence on the
**	battlefield.
*/
class AbstractClass : public IPersistent
{
	public:

	protected:
		/*
		 * These carry the record a class describes through Serialize; the record is the
		 * swizzle identity followed by whatever members the class names. Load and Save
		 * call them, so a class only overrides those when something must happen before
		 * the members are read -- dropping a registration keyed by the identity the read
		 * is about to replace, say.
		 */
		bool Save_Members(SaveStreamClass & stream, bool cleardirty);
		bool Load_Members(SaveStreamClass & stream);

	public:

		/*
		**	This specifies the type of object and the unique ID number
		**	associated with it. The ID number happens to match the index into
		**	the object heap appropriate for this object type.
		*/
		__declspec(property(get = Fetch_RTTI)) RTTIType RTTI;
		int ID;

		/*
		 * If this object has changed since it was last written out, then this flag will be
		 * true. Save clears it on request.
		 */
		bool Dirty;

		/*
		* Test : for now only for assign identities
		*/
		EntityObject* EObject;

		/*
		**	Constructor & destructors.
		*/
		AbstractClass(void);
		virtual ~AbstractClass(void) override;


		virtual bool Load(SaveStreamClass & stream) override;
		virtual bool Save(SaveStreamClass & stream, bool cleardirty) override;

		virtual int What_Am_I(void) const;
		virtual int Fetch_ID(void) const;
		virtual void Create_ID(void);

		AbstractClass & operator=(const AbstractClass & that) = delete;
		//{
		//	ID = that.ID;
		//	Dirty = that.Dirty;
		//	EObject = std::exchange(that.EObject, nullptr);
		//	return(*this);
		//}

		/*
		 * Lists this object's members for the save game. An implementation serializes its
		 * base class first and then names every member it owns in the order the header
		 * declares them, so that the same description serves saving and loading.
		 */
		virtual void Serialize(SaveStreamClass & stream);

		/*
		 * Restores whatever the record could not carry -- artwork fetched by name, tables
		 * shared with other objects, registrations that depend on the loaded identity.
		 * Load_Object calls this once the record has been checked, so an object never takes
		 * its place in the map or a side table while its record is still in doubt. An
		 * implementation chains to its base first and never touches the stream.
		 */
		virtual void Post_Load(void) override;

		virtual void Init(void);
		virtual void Detach(AbstractClass const * target, bool all = true);

		/*
		**	Query functions.
		*/
		virtual RTTIType Fetch_RTTI(void) const = 0;
		virtual void Compute_CRC(CRCEngine &) const;

		virtual HousesType Owner(void) const;
		virtual HouseClass * Owner_HouseClass(void) const;

		virtual int Fetch_Heap_ID(void) const;

		virtual bool Is_Inactive(void) const;

		bool Is_Techno(void) const;

		/*
		**	Coordinate query support functions.
		*/
		virtual Coord Center_Coord(void) const;
		virtual Coord Destination_Coord(void) const;

		virtual bool On_Ground(void) const;
		virtual bool In_Air(void) const;
		virtual TargetKindType Target_Kind(void) const;

		virtual Coord As_Coord(void) const;

		/*
		**	AI.
		*/
		virtual void AI(void);

		/*
		**	Scenario and debug support.
		*/
#ifdef _DEBUG
		virtual void Debug_Dump(MonoClass *mono) const {};
#endif

		/*
		 * Dynamic casts from AbstractClass to derived class.
		 *
		 * These must only be implemented in their respective modules!
		 */
		UnitClass * As_UnitClass(void);
		TagClass * As_TagClass(void);
		ObjectClass * As_ObjectClass(void);
		InfantryClass * As_InfantryClass(void);
		TechnoClass * As_TechnoClass(void);
		FootClass * As_FootClass(void);
		CellClass * As_CellClass(void);
		BuildingClass * As_BuildingClass(void);
		BuildingTypeClass * As_BuildingTypeClass(void);
		AircraftClass * As_AircraftClass(void);
		AbstractTypeClass * As_AbstractTypeClass(void);
		IsometricTileClass * As_IsometricTileClass(void);

		const UnitClass * As_UnitClass(void) const;
		const TagClass * As_TagClass(void) const;
		const ObjectClass * As_ObjectClass(void) const;
		const InfantryClass * As_InfantryClass(void) const;
		const TechnoClass * As_TechnoClass(void) const;
		const FootClass * As_FootClass(void) const;
		const CellClass * As_CellClass(void) const;
		const BuildingClass * As_BuildingClass(void) const;
		const BuildingTypeClass * As_BuildingTypeClass(void) const;
		const AircraftClass * As_AircraftClass(void) const;
		const AbstractTypeClass * As_AbstractTypeClass(void) const;
		const IsometricTileClass * As_IsometricTileClass(void) const;
};

extern std::unique_ptr<EntityRegistry> g_EntityReg;
