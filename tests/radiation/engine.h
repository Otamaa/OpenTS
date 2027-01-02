// A stand-in for the engine, just big enough to run radsite.cpp. The build writes one header
// of each engine name that includes this file.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "radlevel.h"

class AbstractClass;
class BuildingClass;
class CellClass;
class FootClass;
class HouseClass;
class LightSourceClass;
class RadSiteClass;
class RadTypeClass;
class SaveStreamClass;
class TechnoClass;
class WarheadTypeClass;
class WeaponTypeClass;

#define MEMORY_POOL_GLUE(name) public:
#define NULL_CHECK

inline int Frame = 0;
inline bool GameActive = true;

inline constexpr int CELL_LEPTON = 256;
inline constexpr int MAP_CELL_W = 64;
inline constexpr int MAP_CELL_H = 64;
inline constexpr int NORMAL_LIGHT = 1000;
inline constexpr int BRIDGE_LEPTON_HEIGHT = 416;

enum RTTIType { RTTI_RADSITE, RTTI_INFANTRY, RTTI_BUILDING };
enum HousesType : int { HOUSE_NONE = -1, HOUSE_FIRST = 0 };
enum ResultType { RESULT_NONE };
enum LayerType { LAYER_UNDERGROUND, LAYER_GROUND };
struct ClassID {};
inline ClassID const ClassID_RadSiteClass;

struct CRCEngine { template<typename T> void operator()(T const &) {} };
struct SaveStreamClass { template<typename T> void Serialize(T &) {} };

template<typename T> class DynamicVectorClass
{
	public:
		void Add(T value) { Items.push_back(value); }
		void Delete(T value) { std::erase(Items, value); }
		int Count(void) const { return(static_cast<int>(Items.size())); }
		T & operator[](int index) { return(Items.at(index)); }
		std::vector<T> Items;
};

struct Cell
{
	short X = 0;
	short Y = 0;
	Cell() = default;
	Cell(int x, int y) : X(static_cast<short>(x)), Y(static_cast<short>(y)) {}
	Cell operator+(Cell const & o) const { return Cell(X + o.X, Y + o.Y); }
	bool operator==(Cell const &) const = default;
};
inline Cell const CELL_NONE(-1, -1);
inline Cell const REFRESH_EOL(0x7FFF, 0x7FFF);

struct Point2D
{
	int X = 0;
	int Y = 0;
	Point2D(int x = 0, int y = 0) : X(x), Y(y) {}
};

struct Coord
{
	int X = 0;
	int Y = 0;
	int Z = 0;
	Cell As_Cell() const { return Cell(X / CELL_LEPTON, Y / CELL_LEPTON); }
	int Distance_To(Coord const & o) const { return static_cast<int>(std::hypot(X - o.X, Y - o.Y, Z - o.Z)); }
};

// Counts down one per game frame.
struct FrameTimerClass {};
template<typename T> class CDTimerClass
{
	public:
		CDTimerClass & operator=(int frames) { Start = Frame; Time = frames; return *this; }
		operator int() const { return std::max(Time - (Frame - Start), 0); }
	private:
		int Start = 0;
		int Time = 0;
};

struct PtrTracker { void Add(AbstractClass *) {} void Delete(AbstractClass *) {} };
inline PtrTracker ObjectPtrTracker;
inline PtrTracker HousePtrTracker;

class AbstractClass
{
	public:
		virtual ~AbstractClass() = default;
		virtual void Compute_CRC(CRCEngine &) const {}
		virtual RTTIType Fetch_RTTI(void) const { return(RTTI_INFANTRY); }
		virtual ClassID Class_ID(void) const { return {}; }
		virtual void Serialize(SaveStreamClass &) {}
		virtual void Detach(AbstractClass const *, bool = true) {}
		virtual void AI(void) {}
		virtual HousesType Owner(void) const { return(HOUSE_NONE); }
		virtual HouseClass * Owner_HouseClass(void) const { return(nullptr); }
		virtual Coord Center_Coord(void) const { return {}; }
		void Create_ID() {}
		int Fetch_ID() const { return 1; }
};
inline void Detach_This_From_All(AbstractClass *, bool) {}

class CellClass
{
	public:
		Cell Pos;
		int Height = 0;
		bool IsUnderBridge = false;
		bool BridgeHere = false;
		TechnoClass * Occupier = nullptr;
		std::vector<RadSiteClass *> AttachedRadSites;
		std::vector<CellRadLevel> RadLevels;

		Coord Center_Coord() const { return {Pos.X * CELL_LEPTON + 128, Pos.Y * CELL_LEPTON + 128, Height}; }
		int Land_Type() const { return 0; }
		void Add_Rad_Site(RadSiteClass * site) { AttachedRadSites.push_back(site); }
		void Remove_Rad_Site(RadSiteClass * site) { std::erase(AttachedRadSites, site); }
		std::vector<CellRadLevel> const & Get_Rad_Levels() const { return RadLevels; }
		void RadLevel_Increase(RadSiteClass * s, double a) { Rad_Level_Increase(RadLevels, s, a); }
		void RadLevel_Decrease(RadSiteClass * s, double a) { Rad_Level_Decrease(RadLevels, s, a); }
		void RadLevel_Remove(RadSiteClass * s) { Rad_Level_Remove(RadLevels, s); }
		double Get_Site_Rad_Level(RadSiteClass const * s) const { return Rad_Site_Level(RadLevels, s); }
		bool Is_Bridge_Here() const { return BridgeHere; }
		TechnoClass * Cell_Techno(Point2D const & = Point2D(), bool = false, TechnoClass const * notthis = nullptr) const;
};

struct MapStub
{
	CellClass Cells[MAP_CELL_H][MAP_CELL_W];
	MapStub()
	{
		for (int y = 0; y < MAP_CELL_H; y++) {
			for (int x = 0; x < MAP_CELL_W; x++) {
				Cells[y][x].Pos = Cell(x, y);
			}
		}
	}
	bool Is_Valid(Cell const & c) const { return c.X >= 0 && c.X < MAP_CELL_W && c.Y >= 0 && c.Y < MAP_CELL_H; }
	CellClass & operator[](Cell const & c) { return Cells[c.Y][c.X]; }
	CellClass & operator[](Coord const & c) { return (*this)[c.As_Cell()]; }
};
inline MapStub Map;

struct RGBClass
{
	int R = 0, G = 0, B = 0;
	int Get_Red() const { return R; }
	int Get_Green() const { return G; }
	int Get_Blue() const { return B; }
};

struct WarheadTypeClass { bool IsAffectsAllies = true; };

struct RulesStub
{
	int RadApplicationDelay = 16;
	int RadBuildingApplicationDelay = 0;
	bool IsUseGlobalRadApplicationDelay = true;
};
inline RulesStub RulesData;
inline RulesStub * Rule = &RulesData;

class RadTypeClass
{
	public:
		int HeapID = 0;
		WarheadTypeClass const * Warhead = nullptr;
		int LevelMax = 500, LevelDelay = 90, LightDelay = 90, DurationMultiple = 1;
		int ApplicationDelay = 16, BuildingDelay = 0, BuildingMaxCount = -1;
		double LevelFactor = 0.2, LightFactor = 0.1, TintFactor = 1.0;
		bool HasInvoker = false, HasOwner = false, OwnColor = false;

		static RadTypeClass * Default_Type();
		WarheadTypeClass const * Warhead_Type() const { return Warhead; }
		bool Detonates() const { return false; }
		RGBClass Rad_Color() const { return {0, 255, 0}; }
		bool Has_Own_Color() const { return OwnColor; }
		int Duration_Multiple() const { return DurationMultiple; }
		int Application_Delay() const { return ApplicationDelay; }
		int Building_Application_Delay() const { return BuildingDelay; }
		int Building_Damage_Max_Count() const { return BuildingMaxCount; }
		int Level_Max() const { return LevelMax; }
		int Level_Delay() const { return LevelDelay; }
		int Light_Delay() const { return LightDelay; }
		double Level_Factor() const { return LevelFactor; }
		double Light_Factor() const { return LightFactor; }
		double Tint_Factor() const { return TintFactor; }
		bool Has_Invoker() const { return HasInvoker; }
		bool Has_Owner() const { return HasOwner; }
};
inline DynamicVectorClass<RadTypeClass *> RadTypes;
inline RadTypeClass * RadTypeClass::Default_Type() { return RadTypes[0]; }
inline DynamicVectorClass<RadSiteClass *> RadSites;

struct WeaponTypeClass
{
	RadTypeClass * RadType = nullptr;
	bool IsRadNoOwner = false;
};

struct Counter { int Total = 0; void Increment(int) { Total++; } };
struct CounterSet { Counter All; Counter & operator[](RTTIType) { return All; } };

class HouseClass : public AbstractClass
{
	public:
		HousesType HeapID = HOUSE_FIRST;
		HousesType WhoLastHurtMe = HOUSE_NONE;
		struct { int PointTotal = 0; CounterSet Destroyed[8]; } Stats;
		bool Is_Ally(HouseClass const * other) const { return other == this; }
};
inline int House_Slot(HouseClass const * house) { return house->HeapID; }

class LightSourceClass
{
	public:
		inline static int Alive = 0;
		int Intensity, RedTint, GreenTint, BlueTint, Visibility;
		LightSourceClass(Coord, int v, int i, int r, int g, int b) : Intensity(i), RedTint(r), GreenTint(g), BlueTint(b), Visibility(v) { Alive++; }
		~LightSourceClass() { Alive--; }
		void Enable(bool) {}
		void Recalculate_Affected_Cells(bool) {}
};

struct ScenarioStub { int Theater = 0; };
inline ScenarioStub ScenData;
inline ScenarioStub * Scen = &ScenData;
struct TheaterClass
{
	bool IsIceGrowth = false;
	inline static bool Snow = false;
	static TheaterClass As_Reference(int) { return {Snow}; }
};

struct AnimTypeClass {};
struct AnimClass { AnimClass(AnimTypeClass const *, Coord) {} };
inline AnimTypeClass const * Combat_Anim(int, WarheadTypeClass const *, int, Coord) { return nullptr; }
inline void Explosion_Damage(Coord, int, TechnoClass *, WarheadTypeClass const *) {}

struct ObjectType { bool IsImmune = false; bool IsInvisibleInGame = false; int Fetch_Heap_ID() const { return 0; } int Cost_Of(HouseClass *) const { return 100; } };

class TechnoClass : public AbstractClass
{
	public:
		bool IsActive = true, IsInLimbo = false, IsSinking = false, IsImmuneRad = false, Flying = false;
		int Strength = 1000;
		ObjectType Type;
		ObjectType * TClass = &Type;
		ObjectType * Class = &Type;
		HouseClass * House = nullptr;
		Coord Position;
		int Hits = 0, Taken = 0;
		TechnoClass * LastSource = nullptr;

		HouseClass * Owner_HouseClass() const override { return House; }
		Coord Center_Coord() const override { return Position; }
		ObjectType * Class_Of() const { return const_cast<ObjectType *>(&Type); }
		bool Is_Radiation_Immune() const { return IsImmuneRad; }
		void Take_Damage(int & damage, int, WarheadTypeClass const *, TechnoClass * source)
		{
			Hits++;
			Taken += damage;
			LastSource = source;
			Strength -= damage;
		}
		void Put(int x, int y) { Position = {x * CELL_LEPTON + 128, y * CELL_LEPTON + 128, 0}; }
};

inline TechnoClass * CellClass::Cell_Techno(Point2D const &, bool, TechnoClass const * notthis) const
{
	return(Occupier != notthis ? Occupier : nullptr);
}

class FootClass : public TechnoClass
{
	public:
		void * Locomotion = this;
		bool In_Air() const { return Flying; }
		LayerType In_Which_Layer() const { return LAYER_GROUND; }
};

class BuildingClass : public TechnoClass
{
	public:
		Cell Origin;
		Cell Get_Cell() const { return Origin; }
		Cell const * Occupy_List() const
		{
			static Cell const list[] = {Cell(0, 0), Cell(1, 0), REFRESH_EOL};
			return list;
		}
};
