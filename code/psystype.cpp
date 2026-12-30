/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include <algorithm>

#include "psystype.h"

#include "ccini.h"
#include "findmake.h"
#include "globals.h"
#include "incdec.h"
#include "ptype.h"
#include "savestream.h"
#include "sun.h"
#include "tracker.h"
#include "warhead.h"

#include "drawercache.h"

/// <summary>
/// Constructs a particle system type with default values.
/// The new type is given a heap ID and added to the master particle system type list, so
/// that the rules and the game code can refer to it by name from this point on.
/// </summary>
/// <param name="ininame">The INI section name that describes this particle system.</param>
ParticleSystemTypeClass::ParticleSystemTypeClass(char const * ininame) :
	BASECLASS(ininame),
	HoldsWhat(PARTICLE_NONE),
	BehavesLike(PSYS_BEHAVIOR_NONE),
	Lifetime(-1),
	SpawnDirection(0, 0, 0),
	Spawns(false),
	SpawnFrames(1),
	Slowdown(0.0),
	ParticleCap(50),
	SpawnRadius(0),
	SpawnCutoff(0.0),
	SpawnTranslucencyCutoff(0.0),
	ParticlesPerCoord(.1),
	SpiralDeltaPerCoord(.025),
	SpiralRadius(25.0),
	PositionPerturbationCoefficient(0.0),
	MovementPerturbationCoefficient(0.0),
	VelocityPerturbationCoefficient(0.0),
	SpawnSparkPercentage(0.0),
	SparkSpawnFrames(0),
	LightSize(0),
	LaserColor(),
	IsLaser(false),
	OneFrameLight(false),
	IsVisualOnly(false),
	EmitCount(1),
	LineMode(LINE_NONE),
	LineColor(160, 200, 255),
	LineSegments(6),
	LineJitter(24),
	LineCount(16),
	LineBranches(3),
	VortexRadius(0),
	VortexPull(0),
	VortexSwirl(0),
	EmitRadius(0),
	EmitHeight(0),
	LaserDuration(10),
	IsLightFlash(false)
{
	Create_ID();
	ParticleSystemTypes.Add(this);
	IsSentient = true;
}


/// <summary>
/// Destroys the particle system type.
/// Every object that still refers to this type is detached from it first, so that no
/// dangling reference survives the removal from the master list.
/// </summary>
ParticleSystemTypeClass::~ParticleSystemTypeClass(void)
{
	Detach_This_From_All(this);
	ParticleSystemTypes.Delete(this);
}


/// <summary>
/// Fetches this particle system type's data from the INI database.
/// This routine is called while the rules are being parsed. It lays the particle system
/// specific entries over whatever the base class has already picked up.
/// </summary>
/// <returns>bool; Was the data read?</returns>
bool ParticleSystemTypeClass::Read_INI(CCINIClass const & ini)
{
	char buffer[64];

	if (BASECLASS::Read_INI(ini)) {

		ini.Get_String(IniName, "HoldsWhat", "", buffer, sizeof(buffer));
		HoldsWhat = ParticleTypeClass::From_Name(buffer);

		Spawns = ini.Get_Bool(IniName, "Spawns", Spawns);
		SpawnFrames = ini.Get_Int(IniName, "SpawnFrames", SpawnFrames);
		ParticleCap = ini.Get_Int(IniName, "ParticleCap", ParticleCap);
		SpawnRadius = ini.Get_Int(IniName, "SpawnRadius", SpawnRadius);
		Slowdown = ini.Get_Float(IniName, "Slowdown", Slowdown);
		SpawnCutoff = ini.Get_Float(IniName, "SpawnCutoff", SpawnCutoff);
		SpawnTranslucencyCutoff = ini.Get_Float(IniName, "SpawnTranslucencyCutoff", SpawnTranslucencyCutoff);
		Lifetime = ini.Get_Int(IniName, "Lifetime", Lifetime);

		ini.Get_String(IniName, "BehavesLike", "", buffer, sizeof(buffer));
		BehavesLike = Particle_System_Behavior_From_Name(buffer);
		EmitCount = std::max(ini.Get_Int(IniName, "EmitCount", EmitCount), 1);

		SpawnDirection = ini.Get_Vector(IniName, "SpawnDirection", SpawnDirection);
		ParticlesPerCoord = ini.Get_Float(IniName, "ParticlesPerCoord", ParticlesPerCoord);
		SpiralDeltaPerCoord = ini.Get_Float(IniName, "SpiralDeltaPerCoord", SpiralDeltaPerCoord);
		SpiralRadius = ini.Get_Float(IniName, "SpiralRadius", SpiralRadius);
		PositionPerturbationCoefficient = ini.Get_Float(IniName, "PositionPerturbationCoefficient", PositionPerturbationCoefficient);
		MovementPerturbationCoefficient = ini.Get_Float(IniName, "MovementPerturbationCoefficient", MovementPerturbationCoefficient);
		VelocityPerturbationCoefficient = ini.Get_Float(IniName, "VelocityPerturbationCoefficient", VelocityPerturbationCoefficient);
		IsLaser = ini.Get_Bool(IniName, "Laser", IsLaser);
		LaserColor = ini.Get_RGBClass(IniName, "LaserColor", LaserColor);
		SparkSpawnFrames = ini.Get_Int(IniName, "SparkSpawnFrames", SparkSpawnFrames);
		LightSize = ini.Get_Int(IniName, "LightSize", LightSize);
		OneFrameLight = ini.Get_Bool(IniName, "OneFrameLight", OneFrameLight);
		IsVisualOnly = ini.Get_Bool(IniName, "VisualOnly", IsVisualOnly);
		std::string const line = ini.Get_String(IniName, "LineMode");
		if (!line.empty()) {
			LineMode = stricmp(line.c_str(), "Arc") == 0 ? LINE_ARC : stricmp(line.c_str(), "Ribbon") == 0 ? LINE_RIBBON : LINE_NONE;
		}
		LineColor = ini.Get_RGBClass(IniName, "LineColor", LineColor);
		LineSegments = std::clamp(ini.Get_Int(IniName, "LineSegments", LineSegments), 1, 32);
		LineJitter = std::clamp(ini.Get_Int(IniName, "LineJitter", LineJitter), 0, 256);
		LineCount = std::clamp(ini.Get_Int(IniName, "LineCount", LineCount), 1, 256);
		LineBranches = std::clamp(ini.Get_Int(IniName, "LineBranches", LineBranches), 0, 16);
		VortexRadius = ini.Get_Int(IniName, "VortexRadius", VortexRadius);
		VortexPull = ini.Get_Int(IniName, "VortexPull", VortexPull);
		VortexSwirl = ini.Get_Int(IniName, "VortexSwirl", VortexSwirl);
		EmitRadius = ini.Get_Int(IniName, "EmitRadius", EmitRadius);
		EmitHeight = ini.Get_Int(IniName, "EmitHeight", EmitHeight);
		EmitRadius = std::max(EmitRadius, 0);
		if (BehavesLike == PSYS_BEHAVIOR_WEATHER) {
			if (!ini.Is_Present(IniName, "EmitRadius")) EmitRadius = 1024;
			if (!ini.Is_Present(IniName, "EmitHeight")) EmitHeight = 800;
			if (!ini.Is_Present(IniName, "ParticleCap")) ParticleCap = 200;
			if (!ini.Is_Present(IniName, "EmitCount")) EmitCount = 4;
		} else if (BehavesLike == PSYS_BEHAVIOR_ORB) {
			if (!ini.Is_Present(IniName, "ParticleCap")) ParticleCap = 8;
		} else if (BehavesLike == PSYS_BEHAVIOR_SWARM) {
			if (!ini.Is_Present(IniName, "ParticleCap")) ParticleCap = 20;
			if (!ini.Is_Present(IniName, "EmitCount")) EmitCount = std::max(ParticleCap, 1);
			if (!ini.Is_Present(IniName, "EmitRadius")) EmitRadius = 64;
			if (!ini.Is_Present(IniName, "EmitHeight")) EmitHeight = 128;
		} else if (BehavesLike == PSYS_BEHAVIOR_ARC) {
			if (!ini.Is_Present(IniName, "Lifetime")) Lifetime = 8;
			if (!ini.Is_Present(IniName, "LineSegments")) LineSegments = 12;
			if (!ini.Is_Present(IniName, "LineJitter")) LineJitter = 48;
			if (!ini.Is_Present(IniName, "LineCount")) LineCount = 2;
		} else if (BehavesLike == PSYS_BEHAVIOR_DEBRIS) {
			if (!ini.Is_Present(IniName, "ParticleCap")) ParticleCap = 8;
		}
		LaserDuration = std::max(ini.Get_Int(IniName, "LaserDuration", LaserDuration), 1);
		IsLightFlash = ini.Get_Bool(IniName, "LightFlash", IsLightFlash);
		SpawnSparkPercentage = ini.Get_Float(IniName, "SpawnSparkPercentage", SpawnSparkPercentage);

		return(true);
	}
	return(false);
}


/// <summary>
/// Converts a particle system name into its type number.
/// This routine will create a new particle system type when the name is not already
/// known, so that the rules may refer to a system before it has been declared.
/// </summary>
/// <param name="name">The name of the particle system to convert.</param>
/// <returns>Returns with the type of the particle system. PARTSYS_NONE is returned when no
/// usable name was supplied.</returns>
ParticleSystemType ParticleSystemTypeClass::From_Name(char const * name)
{
	if (name != NULL && stricmp(name, "<none>") && strlen(name)) {
		for (int index = PARTSYS_FIRST; index < ParticleSystemTypes.Count(); index++) {
			if (stricmp(name, ParticleSystemTypes[index]->Name()) == 0) {
				return(ParticleSystemType(index));
			}
		}
		ParticleSystemTypeClass *ptr = new ParticleSystemTypeClass(name);
		return(ParticleSystemType(ParticleSystemTypes.ID(ptr)));

	}
	return(PARTSYS_NONE);
}


/// <summary>
/// Converts a particle system type into its name.
/// </summary>
/// <returns>Returns with the name of the particle system type. An invalid type yields the
/// placeholder name used for "no system".</returns>
const char * ParticleSystemTypeClass::Name_From(ParticleSystemType partsys)
{
	if ((unsigned)partsys < (unsigned)ParticleSystemTypes.Count()) {
		return(ParticleSystemTypes[partsys]->Name());
	}
	return("<none>");
}


/// <summary>
/// Submits this particle system type to the CRC calculation.
/// This routine is used by the multiplayer sync check so that players running with
/// different rules are caught rather than left to drift apart.
/// </summary>
/// <param name="crc">The CRC engine to submit this object's data to.</param>
void ParticleSystemTypeClass::Compute_CRC(CRCEngine & crc) const
{
	BASECLASS::Compute_CRC(crc);

	crc(HoldsWhat);
	crc(Spawns);
	crc(SpawnFrames);
	crc(Slowdown);
	crc(ParticleCap);
	crc(SpawnRadius);
	crc(SpawnCutoff);
	crc(SpawnTranslucencyCutoff);
	crc(BehavesLike);
	crc(Lifetime);

	crc(SpawnDirection.X);
	crc(SpawnDirection.Y);
	crc(SpawnDirection.Z);
	crc(ParticlesPerCoord);
	crc(SpiralDeltaPerCoord);
	crc(SpiralRadius);
	crc(PositionPerturbationCoefficient);
	crc(MovementPerturbationCoefficient);
	crc(VelocityPerturbationCoefficient);
	crc(SpawnSparkPercentage);
	crc(SparkSpawnFrames);
	crc(IsVisualOnly);
	crc((int)LineMode);
	crc(LineColor.Get_Red());
	crc(LineColor.Get_Green());
	crc(LineColor.Get_Blue());
	crc(LineSegments);
	crc(LineJitter);
	crc(LineCount);
	crc(LineBranches);
	crc(VortexRadius);
	crc(VortexPull);
	crc(VortexSwirl);
	crc(EmitRadius);
	crc(EmitHeight);
	crc(EmitCount);
	crc(LaserDuration);
	crc(IsLightFlash);
}


ClassID ParticleSystemTypeClass::Class_ID(void) const
{
	return(ClassID_ParticleSystemTypeClass);
}


/// <summary>
/// Lists the members this particle system type carries.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void ParticleSystemTypeClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	stream.Serialize(HoldsWhat);
	stream.Serialize(Spawns);
	stream.Serialize(SpawnFrames);
	stream.Serialize(Slowdown);
	stream.Serialize(ParticleCap);
	stream.Serialize(SpawnRadius);
	stream.Serialize(SpawnCutoff);
	stream.Serialize(SpawnTranslucencyCutoff);
	stream.Serialize(BehavesLike);
	stream.Serialize(Lifetime);
	stream.Serialize(SpawnDirection);
	stream.Serialize(ParticlesPerCoord);
	stream.Serialize(SpiralDeltaPerCoord);
	stream.Serialize(SpiralRadius);
	stream.Serialize(PositionPerturbationCoefficient);
	stream.Serialize(MovementPerturbationCoefficient);
	stream.Serialize(VelocityPerturbationCoefficient);
	stream.Serialize(SpawnSparkPercentage);
	stream.Serialize(SparkSpawnFrames);
	stream.Serialize(LightSize);
	stream.Serialize(LaserColor);
	stream.Serialize(IsLaser);
	stream.Serialize(OneFrameLight);
	stream.Serialize(IsVisualOnly);
	stream.Serialize(LineMode);
	stream.Serialize(LineColor);
	stream.Serialize(LineSegments);
	stream.Serialize(LineJitter);
	stream.Serialize(LineCount);
	stream.Serialize(LineBranches);
	stream.Serialize(VortexRadius);
	stream.Serialize(VortexPull);
	stream.Serialize(VortexSwirl);
	stream.Serialize(EmitRadius);
	stream.Serialize(EmitHeight);
	stream.Serialize(EmitCount);
	stream.Serialize(LaserDuration);
	stream.Serialize(IsLightFlash);
}


/// <summary>
/// Converts a behavior name into its particle system behavior type.
/// This routine is used when the BehavesLike entry is read from the rules.
/// </summary>
/// <param name="name">The behavior name to convert.</param>
/// <returns>Returns with the behavior that matches the name. An unrecognized name yields
/// PSYS_BEHAVIOR_NONE.</returns>
ParticleSystemBehaviorType Particle_System_Behavior_From_Name(char const * name)
{
	static char const * _BehaviorNames[PSYS_BEHAVIOR_COUNT] = {
		"Smoke",
		"Gas",
		"Fire",
		"Spark",
		"Railgun",
		"Web",
		"WeakGas",
		"Debris",
		"Weather",
		"Orb",
		"Swarm",
		"Arc"
	};

	for (ParticleSystemBehaviorType behavior = PSYS_BEHAVIOR_FIRST; behavior < PSYS_BEHAVIOR_COUNT; behavior++) {
		if (!strcmpi(name, _BehaviorNames[behavior])) {
			return(behavior);
		}
	}
	return(PSYS_BEHAVIOR_NONE);
}


/// <summary>
/// Fetches the particle system type of the name specified, creating it if need be.
/// This routine is used while the rules are being parsed so that one section may refer
/// to a particle system whose own section has not been reached yet.
/// </summary>
/// <param name="name">The INI name of the particle system type to find.</param>
/// <returns>Returns with a pointer to the type found or created.</returns>
ParticleSystemTypeClass * ParticleSystemTypeClass::Find_Or_Make(char const * name)
{
	return(TFind_Or_Make<ParticleSystemTypeClass>(name, ParticleSystemTypes));
}


/// <summary>
/// Fetches the RTTI type of this object.
/// </summary>
/// <returns>Returns with RTTI_PARTICLESYSTEMTYPE.</returns>
RTTIType ParticleSystemTypeClass::Fetch_RTTI(void) const
{
	return(RTTI_PARTICLESYSTEMTYPE);
}


/// <summary>
/// Creates and places a particle system upon the map.
/// Particle systems are never placed by the scenario or by the map editor's placement
/// logic, so this routine always refuses the request.
/// </summary>
/// <returns>bool; Was the object placed?</returns>
bool ParticleSystemTypeClass::Create_And_Place(Cell const & , HouseClass * house) const
{
	return(false);
}


/// <summary>
/// Creates a particle system object of this type.
/// Particle systems are spawned by whatever owns them rather than through the generic
/// object type interface, so this routine never manufactures one.
/// </summary>
/// <returns>Returns with a pointer to the object created, which is always NULL.</returns>
ObjectClass * ParticleSystemTypeClass::Create_One_Of(HouseClass *) const
{
	return(NULL);
}
