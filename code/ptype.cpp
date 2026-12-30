/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "ptype.h"
#include "scenario.h"
#include "palette.h"
#include "coord.h"
#include "rules.h"
#include "dsurface.h"
#include "globals.h"
#include "dbgprint.h"
#include "convert.h"
#include "ccrand.h"
#include "asset/assetref.h"
#include "_surface.h"
#include "_palette.h"
#include "_rules.h"
#include "_convert.h"

#include "ccini.h"
#include "findmake.h"
#include "globals.h"
#include "incdec.h"
#include "savestream.h"
#include "sun.h"
#include "swizzle.h"
#include "tracker.h"
#include "warhead.h"

#include "drawercache.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <memory>
#include <string>

/// <summary>
/// Constructs a particle type of the specified name.
/// The new type is added to the particle type heap so that the rules parser and the
/// particle system can find it by name later on.
/// </summary>
/// <param name="ininame">The INI name that identifies this particle type.</param>
ParticleTypeClass::ParticleTypeClass(char const * ininame) :
	BASECLASS(ininame),
	FetchedDrawer(NULL),
	NextParticleOffset(0, 0, 0),
	ColorSpeed(0),
	XVelocity(1),
	YVelocity(1),
	MinZVelocity(0),
	ZVelocityRange(1),
	ColorList(),
	StartColor1(),
	StartColor2(),
	Translucent25State(-1),
	Translucent50State(-1),
	FlockSpeed(0),
	FlockSpacing(64),
	ImpactMark(MARK_NOTHING),
	HomingSpeed(0),
	TrailSystem(),
	TrailInterval(4),
	BounceCount(0),
	BounceDamping(0.5f),
	Flutter(0),
	RiseSpeed(0),
	ImpactSystem(),
	WaterImpactSystem(),
	DeathSystem(),
	SpawnChance(1),
	PaletteName(),
	LifetimeRange(0),
	VelocityRange(0),
	StartStateRange(0),
	MaxDriftSpeed(5),
	EndTranslucencyState(-1),
	EndTranslucency(0),
	MaxDC(0),
	MaxEC(1),
	Warhead(NULL),
	Damage(0),
	StartFrame(0),
	NumLoopFrames(1),
	Translucency(0),
	WindEffect(0),
	Velocity(0),
	Deacc(0),
	Radius(0),
	DeleteOnStateLimit(false),
	EndStateAI(0),
	StartStateAI(0),
	StateAIAdvance(4),
	FinalDamageState(0),
	IsNormalized(false),
	NextParticle(PARTICLE_NONE),
	BehavesLike(BEHAVIOR_NONE)
{
	ParticleTypes.Add(this);
	AbstractTypePtrTracker.Add(this);
	IsSentient = false;
}


/// <summary>
/// Destroys the particle type object.
/// Every reference to this type is severed and the type is removed from the particle
/// type heap before it goes away.
/// </summary>
ParticleTypeClass::~ParticleTypeClass(void)
{
	Detach_This_From_All(this);
	AbstractTypePtrTracker.Delete(this);
	ParticleTypes.Delete(this);
	if (FetchedDrawer) Drawer_Cache().Release(FetchedDrawer);

}


/// <summary>
/// Fetches this particle type's settings from the rules database.
/// This routine reads the appearance, motion, damage and state machine values that
/// decide how particles of this type look and behave once the particle system starts
/// spawning them.
/// </summary>
/// <param name="ini">The INI database to read the particle's section from.</param>
/// <returns>bool; Was the particle type data read?</returns>
bool ParticleTypeClass::Read_INI(CCINIClass const & ini)
{
	if (BASECLASS::Read_INI(ini)) {
		ColorList = ini.Get_RGBClass_List(IniName, "ColorList", {});

		MaxDC = ini.Get_Int(IniName, "MaxDC", MaxDC);
		MaxEC = ini.Get_Int(IniName, "MaxEC", MaxEC);

		Damage = ini.Get_Int(IniName, "Damage", Damage);
		Warhead = TGet_Class(ini, IniName, "Warhead", Warhead);

		StartFrame = ini.Get_Int(IniName, "StartFrame", StartFrame);
		NumLoopFrames = ini.Get_Int(IniName, "NumLoopFrames", NumLoopFrames);

		Translucency = ini.Get_Int(IniName, "Translucency", Translucency);
		WindEffect = ini.Get_Int(IniName, "WindEffect", WindEffect);

		Velocity = ini.Get_Float(IniName, "Velocity", Velocity);
		Deacc = ini.Get_Float(IniName, "Deacc", Deacc);

		Radius = ini.Get_Int(IniName, "Radius", Radius);
		DeleteOnStateLimit = ini.Get_Bool(IniName, "DeleteOnStateLimit", DeleteOnStateLimit);

		EndStateAI = ini.Get_Int(IniName, "EndStateAI", EndStateAI);
		StartStateAI = ini.Get_Int(IniName, "StartStateAI", StartStateAI);
		StateAIAdvance = ini.Get_Int(IniName, "StateAIAdvance", StateAIAdvance);

		Translucent50State = ini.Get_Int(IniName, "Translucent50State", Translucent50State);
		std::string const palette = ini.Get_String(IniName, "Palette", PaletteName);
		std::snprintf(PaletteName, sizeof(PaletteName), "%s", palette.c_str());
		FlockSpeed = std::max(ini.Get_Int(IniName, "FlockSpeed", FlockSpeed), 0);
		FlockSpacing = std::max(ini.Get_Int(IniName, "FlockSpacing", FlockSpacing), 0);
		std::string const mark = ini.Get_String(IniName, "ImpactMark");
		if (!mark.empty()) {
			ImpactMark = stricmp(mark.c_str(), "Scorch") == 0 ? MARK_SCORCH : stricmp(mark.c_str(), "Crater") == 0 ? MARK_CRATER : MARK_NOTHING;
		}
		HomingSpeed = std::max(ini.Get_Int(IniName, "HomingSpeed", HomingSpeed), 0);
		TrailInterval = std::max(ini.Get_Int(IniName, "TrailInterval", TrailInterval), 1);
		std::snprintf(TrailSystem, sizeof(TrailSystem), "%s", ini.Get_String(IniName, "TrailSystem", TrailSystem).c_str());
		BounceCount = std::max(ini.Get_Int(IniName, "BounceCount", BounceCount), 0);
		BounceDamping = std::clamp(ini.Get_Float(IniName, "BounceDamping", BounceDamping), 0.0, 1.0);
		Flutter = std::max(ini.Get_Int(IniName, "Flutter", Flutter), 0);
		RiseSpeed = ini.Get_Int(IniName, "RiseSpeed", RiseSpeed);
		SpawnChance = std::clamp(ini.Get_Float(IniName, "SpawnChance", SpawnChance), 0.0, 1.0);
		std::snprintf(ImpactSystem, sizeof(ImpactSystem), "%s", ini.Get_String(IniName, "ImpactSystem", ImpactSystem).c_str());
		std::snprintf(WaterImpactSystem, sizeof(WaterImpactSystem), "%s", ini.Get_String(IniName, "WaterImpactSystem", WaterImpactSystem).c_str());
		std::snprintf(DeathSystem, sizeof(DeathSystem), "%s", ini.Get_String(IniName, "DeathSystem", DeathSystem).c_str());
		LifetimeRange = std::max(ini.Get_Int(IniName, "LifetimeRange", LifetimeRange), 0);
		VelocityRange = std::max(ini.Get_Float(IniName, "VelocityRange", VelocityRange), 0.0);
		StartStateRange = std::max(ini.Get_Int(IniName, "StartStateRange", StartStateRange), 0);
		MaxDriftSpeed = std::max(ini.Get_Int(IniName, "MaxDriftSpeed", MaxDriftSpeed), 0);
		EndTranslucencyState = ini.Get_Int(IniName, "EndTranslucencyState", EndTranslucencyState);
		EndTranslucency = ini.Get_Int(IniName, "EndTranslucency", EndTranslucency);
		Translucent25State = ini.Get_Int(IniName, "Translucent25State", Translucent25State);

		IsNormalized = ini.Get_Bool(IniName, "Normalized", IsNormalized);
		ColorSpeed = ini.Get_Float(IniName, "ColorSpeed", ColorSpeed);

		XVelocity = ini.Get_Int(IniName, "XVelocity", XVelocity);
		YVelocity = ini.Get_Int(IniName, "YVelocity", YVelocity);
		MinZVelocity = ini.Get_Int(IniName, "MinZVelocity", MinZVelocity);
		ZVelocityRange = ini.Get_Int(IniName, "ZVelocityRange", ZVelocityRange);

		NextParticleOffset = ini.Get_Offset(IniName, "NextParticleOffset", NextParticleOffset);

		StartColor1 = ini.Get_RGBClass(IniName, "StartColor1", StartColor1);
		StartColor2 = ini.Get_RGBClass(IniName, "StartColor2", StartColor2);

		FinalDamageState = ini.Get_Int(IniName, "FinalDamageState", EndStateAI);

		char buffer[32];
		if (ini.Get_String(IniName, "NextParticle", NULL, buffer, sizeof(buffer))) {
			NextParticle = ParticleTypeClass::From_Name(buffer);
		}

		buffer[0] = '\0';
		ini.Get_String(IniName, "BehavesLike", NULL, buffer, sizeof(buffer));
		BehavesLike = Particle_Behavior_From_Name(buffer);

		// Usual values for the thrown kinds, where the section leaves them out.
		if (BehavesLike == BEHAVIOR_DEBRIS) {
			if (!ini.Is_Present(IniName, "BounceCount")) BounceCount = 2;
			if (!ini.Is_Present(IniName, "MaxEC")) MaxEC = 90;
			if (!ini.Is_Present(IniName, "XVelocity")) XVelocity = 12;
			if (!ini.Is_Present(IniName, "YVelocity")) YVelocity = 12;
			if (!ini.Is_Present(IniName, "MinZVelocity")) MinZVelocity = 20;
			if (!ini.Is_Present(IniName, "ZVelocityRange")) ZVelocityRange = 20;
		} else if (BehavesLike == BEHAVIOR_WEATHER) {
			if (!ini.Is_Present(IniName, "MaxEC")) MaxEC = 300;
			if (!ini.Is_Present(IniName, "Velocity")) Velocity = 8;
		}
		if (BehavesLike == BEHAVIOR_ORB) {
			if (!ini.Is_Present(IniName, "MaxEC")) MaxEC = 150;
			if (!ini.Is_Present(IniName, "HomingSpeed")) HomingSpeed = 12;
			if (!ini.Is_Present(IniName, "XVelocity")) XVelocity = 8;
			if (!ini.Is_Present(IniName, "YVelocity")) YVelocity = 8;
			if (!ini.Is_Present(IniName, "MinZVelocity")) MinZVelocity = 6;
			if (!ini.Is_Present(IniName, "ZVelocityRange")) ZVelocityRange = 6;
		} else if (BehavesLike == BEHAVIOR_SWARM) {
			if (!ini.Is_Present(IniName, "MaxEC")) MaxEC = 600;
			if (!ini.Is_Present(IniName, "FlockSpeed")) FlockSpeed = 6;
			if (!ini.Is_Present(IniName, "Flutter")) Flutter = 6;
		}
		MaxEC = std::max<int>(MaxEC, 1);

		return(true);
	}
	return(false);
}


/// <summary>
/// Converts a particle name into a particle type number.
/// This routine is used while the rules are being parsed. A name that has not been
/// declared yet gets a particle type created for it, so that the reference can be
/// satisfied whichever order the declarations happen to appear in.
/// </summary>
/// <returns>Returns with the particle type of that name, or PARTICLE_NONE if no particle
/// was named.</returns>
ParticleType ParticleTypeClass::From_Name(char const * name)
{
	if (name != NULL && stricmp(name, "<none>")) {
		for (int index = PARTICLE_FIRST; index < ParticleTypes.Count(); index++) {
			if (stricmp(name, ParticleTypes[index]->Name()) == 0) {
				return(ParticleType(index));
			}
		}
		ParticleTypeClass *ptr = new ParticleTypeClass(name);
		return(ParticleType(ParticleTypes.ID(ptr)));

	}
	return(PARTICLE_NONE);
}


/// <summary>
/// Fetches the name of the specified particle type.
/// </summary>
/// <returns>Returns with a pointer to the particle's name, or NULL if the particle type is
/// not a legal one.</returns>
const char * ParticleTypeClass::Name_From(ParticleType particle)
{
	if ((unsigned)particle < (unsigned)ParticleTypes.Count()) {
		return(ParticleTypes[particle]->Name());
	}
	return(NULL);
}


/// <summary>
/// Adds this particle type's data to a running checksum.
/// This routine is used by the multiplayer synchronization check so that a rules
/// mismatch between the machines in a game can be spotted.
/// </summary>
/// <param name="crc">The checksum engine to submit the data to.</param>
void ParticleTypeClass::Compute_CRC(CRCEngine & crc) const
{
	BASECLASS::Compute_CRC(crc);

	crc(NextParticleOffset.X);
	crc(NextParticleOffset.Y);
	crc(NextParticleOffset.Z);
	crc(XVelocity);
	crc(YVelocity);
	crc(MinZVelocity);
	crc(ZVelocityRange);
	crc(ColorSpeed);
	crc(ColorList.Count());
	crc(StartColor1.Get_Red());
	crc(StartColor1.Get_Green());
	crc(StartColor1.Get_Blue());
	crc(StartColor2.Get_Red());
	crc(StartColor2.Get_Green());
	crc(StartColor2.Get_Blue());
	crc(MaxDC);
	crc(MaxEC);
	if (Warhead != NULL) crc(Warhead->Fetch_ID());
	crc(Damage);
	crc(StartFrame);
	crc(NumLoopFrames);
	crc(Translucency);
	crc(WindEffect);
	crc(Velocity);
	crc(Deacc);
	crc(Radius);
	crc(DeleteOnStateLimit);
	crc(EndStateAI);
	crc(StartStateAI);
	crc(StateAIAdvance);
	crc(FinalDamageState);
	crc(Translucent25State);
	crc(Translucent50State);
	crc(FlockSpeed);
	crc(FlockSpacing);
	crc((int)ImpactMark);
	crc(HomingSpeed);
	crc(TrailInterval);
	for (char letter : TrailSystem) {
		crc((int)letter);
	}
	crc(BounceCount);
	crc(BounceDamping);
	crc(Flutter);
	crc(RiseSpeed);
	crc(SpawnChance);
	for (char letter : ImpactSystem) {
		crc((int)letter);
	}
	for (char letter : WaterImpactSystem) {
		crc((int)letter);
	}
	for (char letter : DeathSystem) {
		crc((int)letter);
	}
	crc(LifetimeRange);
	crc(VelocityRange);
	crc(StartStateRange);
	crc(MaxDriftSpeed);
	crc(EndTranslucencyState);
	crc(EndTranslucency);
	crc(IsNormalized);
	crc(NextParticle);
	crc(BehavesLike);
}


ClassID ParticleTypeClass::Class_ID(void) const
{
	return(ClassID_ParticleTypeClass);
}


/// <summary>
/// Re-attaches the artwork this particle type names.
/// The normal image is fetched again once the members have been read.
/// </summary>
void ParticleTypeClass::Post_Load(void)
{
	BASECLASS::Post_Load();

	Fetch_Normal_Image();
}


/// <summary>
/// Lists the members this particle type carries.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void ParticleTypeClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	stream.Serialize(NextParticleOffset);
	stream.Serialize(XVelocity);
	stream.Serialize(YVelocity);
	stream.Serialize(MinZVelocity);
	stream.Serialize(ZVelocityRange);
	stream.Serialize(ColorSpeed);
	stream.Serialize(ColorList);
	stream.Serialize(StartColor1);
	stream.Serialize(StartColor2);
	stream.Serialize(MaxDC);
	stream.Serialize(MaxEC);
	stream.Serialize(Warhead);
	stream.Serialize(Damage);
	stream.Serialize(StartFrame);
	stream.Serialize(NumLoopFrames);
	stream.Serialize(Translucency);
	stream.Serialize(WindEffect);
	stream.Serialize(Velocity);
	stream.Serialize(Deacc);
	stream.Serialize(Radius);
	stream.Serialize(DeleteOnStateLimit);
	stream.Serialize(EndStateAI);
	stream.Serialize(StartStateAI);
	stream.Serialize(StateAIAdvance);
	stream.Serialize(FinalDamageState);
	stream.Serialize(Translucent25State);
	stream.Serialize(Translucent50State);
	stream.Serialize(PaletteName);
	stream.Serialize(FlockSpeed);
	stream.Serialize(FlockSpacing);
	stream.Serialize(ImpactMark);
	stream.Serialize(HomingSpeed);
	stream.Serialize(TrailSystem);
	stream.Serialize(TrailInterval);
	stream.Serialize(BounceCount);
	stream.Serialize(BounceDamping);
	stream.Serialize(Flutter);
	stream.Serialize(RiseSpeed);
	stream.Serialize(SpawnChance);
	stream.Serialize(ImpactSystem);
	stream.Serialize(WaterImpactSystem);
	stream.Serialize(DeathSystem);
	stream.Serialize(LifetimeRange);
	stream.Serialize(VelocityRange);
	stream.Serialize(StartStateRange);
	stream.Serialize(MaxDriftSpeed);
	stream.Serialize(EndTranslucencyState);
	stream.Serialize(EndTranslucency);
	stream.Serialize(IsNormalized);
	stream.Serialize(NextParticle);
	stream.Serialize(BehavesLike);
}


/// <summary>
/// Fetches the particle type of the specified name, creating it if necessary.
/// This routine is used by the rules parser so that a particle type can be referred to
/// before its own declaration has been read.
/// </summary>
/// <returns>Returns with a pointer to the particle type that goes by that name.</returns>
ParticleTypeClass * ParticleTypeClass::Find_Or_Make(char const * name)
{
	return(TFind_Or_Make<ParticleTypeClass>(name, ParticleTypes));
}


/// <summary>
/// Removes any reference this particle type has to the specified object.
/// This routine is called when an object is about to disappear so that nothing is left
/// pointing at it. For a particle type, the only such reference is the warhead it
/// inflicts its damage with.
/// </summary>
/// <param name="target">Pointer to the object that is about to be destroyed.</param>
/// <param name="all">Should the detachment be forced?</param>
void ParticleTypeClass::Detach(AbstractClass const * target, bool all)
{
	BASECLASS::Detach(target, all);

	if (Warhead == target) {
		Warhead = NULL;
	}
}


/// <summary>
/// Converts a particle behavior name into a behavior type.
/// This routine is used when reading the "BehavesLike" entry of a particle declaration.
/// The behavior chosen decides which of the specialized particle logic routines will
/// drive particles of that type.
/// </summary>
/// <returns>Returns with the behavior that matches the name, or BEHAVIOR_NONE if the name
/// is not recognized.</returns>
ParticleBehaviorType Particle_Behavior_From_Name(char const * name)
{
	static char const * _BehaviorNames[BEHAVIOR_COUNT] = {
		"Gas",
		"Smoke",
		"Fire",
		"Spark",
		"Railgun",
		"Web",
		"WeakGas",
		"Debris",
		"Weather",
		"Orb",
		"Swarm"
	};

	for (ParticleBehaviorType behavior = BEHAVIOR_FIRST; behavior < BEHAVIOR_COUNT; behavior++) {
		if (!strcmpi(name, _BehaviorNames[behavior])) {
			return(behavior);
		}
	}
	return(BEHAVIOR_NONE);
}


/// <summary>
/// Fetches the run time type identifier of this object.
/// </summary>
/// <returns>Returns with RTTI_PARTICLETYPE.</returns>
RTTIType ParticleTypeClass::Fetch_RTTI(void) const
{
	return(RTTI_PARTICLETYPE);
}


/// <summary>
/// Places an object of this particle type onto the map.
/// This routine is the scenario placement hook. A particle is not a map object, so it
/// cannot be placed this way and the request is always refused.
/// </summary>
/// <returns>bool; Was the particle placed?</returns>
bool ParticleTypeClass::Create_And_Place(Cell const & , HouseClass * house) const
{
	return(false);
}


/// <summary>
/// Creates an object of this particle type.
/// This routine is the generic object type creation hook. Particles are never
/// manufactured through it -- the particle system spawns them directly -- so the
/// request is always refused.
/// </summary>
/// <returns>Returns with a pointer to the object created. This is always NULL.</returns>
ObjectClass * ParticleTypeClass::Create_One_Of(HouseClass *) const
{
	return(NULL);
}


int ParticleTypeClass::Extra_Lifetime(void) const
{
	return(LifetimeRange > 0 ? Scen->RandomNumber(0, LifetimeRange) : 0);
}


float ParticleTypeClass::Extra_Speed(void) const
{
	return(VelocityRange > 0 ? (float)Random_Double(0.0, VelocityRange) : 0.0f);
}


/// <summary>
/// How many states past StartStateAI a new particle begins, short of the end state.
/// </summary>
int ParticleTypeClass::Extra_State(void) const
{
	int const range = std::min(StartStateRange, EndStateAI - StartStateAI - 1);
	return(range > 0 ? Scen->RandomNumber(0, range) : 0);
}


int ParticleTypeClass::Shown_Translucency(int state, int translucency) const
{
	if (EndTranslucencyState >= 0 && state >= EndTranslucencyState) {
		return(std::max(translucency, EndTranslucency));
	}
	return(translucency);
}


/// <summary>
/// Fetches the drawer for this particle's shape. Each palette is loaded once, when first drawn;
/// a file that is missing leaves the animation palette in use.
/// </summary>
ConvertClass & ParticleTypeClass::Drawer(void) const
{

	if (PaletteName[0] == '\0') {
		return(*AnimDrawer);
	}

	if (!FetchedDrawer) {
		PaletteClass palette_data;
		Load_Art_Palette(PaletteName, palette_data);
		FetchedDrawer = Drawer_Cache().Acquire(palette_data, GamePalette, *VisibleSurface, NUM_INTENSITY_LEVELS);
	}else {
		DebugString("%s not found; [%s] uses the animation palette.\n", PaletteName, Name());
		return(*AnimDrawer);
	}

	return (*FetchedDrawer);
	
}


Coord ParticleTypeClass::Flutter_Offset(void) const
{
	int x = 0;
	int y = 0;
	if (Flutter > 0) {
		x = Scen->RandomNumber(-Flutter, Flutter);
		y = Scen->RandomNumber(-Flutter, Flutter);
	}
	return(Coord(x, y, RiseSpeed));
}


/// <summary>
/// Turns a falling velocity around, if this type has a bounce left and fell fast enough that the
/// bounce would show.
/// </summary>
bool ParticleTypeClass::Try_Bounce(int & bounces, float & x, float & y, float & z) const
{
	if (bounces >= BounceCount || z >= 0 || -z * BounceDamping <= Rule->Gravity * 2) {
		return(false);
	}
	bounces++;
	x *= BounceDamping;
	y *= BounceDamping;
	z *= -BounceDamping;
	return(true);
}

