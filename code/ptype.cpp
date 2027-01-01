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

#include "_convert.h"
#include "_palette.h"
#include "_rules.h"
#include "_surface.h"
#include "asset/assetref.h"
#include "ccini.h"
#include "ccrand.h"
#include "convert.h"
#include "coord.h"
#include "dbgprint.h"
#include "drawercache.h"
#include "dsurface.h"
#include "findmake.h"
#include "globals.h"
#include "incdec.h"
#include "palette.h"
#include "rules.h"
#include "savestream.h"
#include "scenario.h"
#include "sun.h"
#include "swizzle.h"
#include "tracker.h"
#include "warhead.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <memory>
#include <string>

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
	IsColorFading(false),
	FadeColor(0, 0, 0),
	FadeStartState(-1),
	FadeEndState(-1),
	FadeStrength(100),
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


ParticleTypeClass::~ParticleTypeClass(void)
{
	Detach_This_From_All(this);
	AbstractTypePtrTracker.Delete(this);
	ParticleTypes.Delete(this);
	if (FetchedDrawer) Drawer_Cache().Release(FetchedDrawer);

	for (auto & [_fade, conv] : FadeConvert) {
			if (conv.Convert) Drawer_Cache().Release(conv.Convert);
	}
}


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
		if (ini.Is_Present(IniName, "FadeColor")) {
			IsColorFading = true;
			FadeColor = ini.Get_RGBClass(IniName, "FadeColor", FadeColor);
		}
		FadeStartState = ini.Get_Int(IniName, "FadeStartState", FadeStartState);
		FadeEndState = ini.Get_Int(IniName, "FadeEndState", FadeEndState);
		FadeStrength = std::clamp(ini.Get_Int(IniName, "FadeStrength", FadeStrength), 0, 100);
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

		return (true);
	}
	return (false);
}


ParticleType ParticleTypeClass::From_Name(char const * name)
{
	if (name != NULL && stricmp(name, "<none>")) {
		for (int index = PARTICLE_FIRST; index < ParticleTypes.Count(); index++) {
			if (stricmp(name, ParticleTypes[index]->Name()) == 0) {
				return (ParticleType(index));
			}
		}
		ParticleTypeClass * ptr = new ParticleTypeClass(name);
		return (ParticleType(ParticleTypes.ID(ptr)));
	}
	return (PARTICLE_NONE);
}


const char * ParticleTypeClass::Name_From(ParticleType particle)
{
	if ((unsigned)particle < (unsigned)ParticleTypes.Count()) {
		return (ParticleTypes[particle]->Name());
	}
	return (NULL);
}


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
	crc(IsColorFading);
	crc(FadeColor.Get_Red());
	crc(FadeColor.Get_Green());
	crc(FadeColor.Get_Blue());
	crc(FadeStartState);
	crc(FadeEndState);
	crc(FadeStrength);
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
	return (ClassID_ParticleTypeClass);
}


void ParticleTypeClass::Post_Load(void)
{
	BASECLASS::Post_Load();

	Fetch_Normal_Image();
}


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
	stream.Serialize(IsColorFading);
	stream.Serialize(FadeColor);
	stream.Serialize(FadeStartState);
	stream.Serialize(FadeEndState);
	stream.Serialize(FadeStrength);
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


ParticleTypeClass * ParticleTypeClass::Find_Or_Make(char const * name)
{
	return (TFind_Or_Make<ParticleTypeClass>(name, ParticleTypes));
}


void ParticleTypeClass::Detach(AbstractClass const * target, bool all)
{
	BASECLASS::Detach(target, all);

	if (Warhead == target) {
		Warhead = NULL;
	}
}


ParticleBehaviorType Particle_Behavior_From_Name(char const * name)
{
	static constexpr char const * _BehaviorNames[BEHAVIOR_COUNT] = {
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
			return (behavior);
		}
	}
	return (BEHAVIOR_NONE);
}


RTTIType ParticleTypeClass::Fetch_RTTI(void) const
{
	return (RTTI_PARTICLETYPE);
}


bool ParticleTypeClass::Create_And_Place(Cell const & , HouseClass * house) const
{
	return (false);
}


ObjectClass * ParticleTypeClass::Create_One_Of(HouseClass *) const
{
	return (NULL);
}


int ParticleTypeClass::Extra_Lifetime(void) const
{
	return (LifetimeRange > 0 ? Scen->RandomNumber(0, LifetimeRange) : 0);
}


float ParticleTypeClass::Extra_Speed(void) const
{
	return (VelocityRange > 0 ? (float)Random_Double(0.0, VelocityRange) : 0.0f);
}


int ParticleTypeClass::Extra_State(void) const
{
	int const range = std::min(StartStateRange, EndStateAI - StartStateAI - 1);
	return (range > 0 ? Scen->RandomNumber(0, range) : 0);
}


int ParticleTypeClass::Shown_Translucency(int state, int translucency) const
{
	if (EndTranslucencyState >= 0 && state >= EndTranslucencyState) {
		return (std::max(translucency, EndTranslucency));
	}
	return (translucency);
}


ConvertClass & ParticleTypeClass::Drawer(int state) const
{
	int const steps = 8;
	int level = 0;
	if (IsColorFading) {
		int const first = FadeStartState >= 0 ? FadeStartState : StartStateAI;
		int const last = std::max(FadeEndState >= 0 ? FadeEndState : EndStateAI - 1, first + 1);
		level = std::clamp((state - first) * steps / (last - first), 0, steps);
	}
	auto PalFallback = [this]() {
		if (PaletteName[0] == '\0') {
			return (AnimDrawer);
		}

		PaletteClass palette_data;
		if (!Load_Art_Palette(PaletteName, palette_data)) return (AnimDrawer);

		if (!FetchedDrawer) {
			FetchedDrawer = Drawer_Cache().Acquire(palette_data, GamePalette, *VisibleSurface, NUM_INTENSITY_LEVELS);
		}

		return (FetchedDrawer);
	};

	if (level <= 0) {
		return (*PalFallback());
	}

	char const * const file = PaletteName[0] != '\0' ? PaletteName : "ANIM.PAL";
	std::string key = file;
	auto find = FadeConvert[level];

	if (!find.isSearched) {
		key += '/' + std::to_string(level) + '/' + std::to_string(FadeStrength) + '/' + std::to_string(FadeColor.Get_Red()) + '/' + std::to_string(FadeColor.Get_Green()) + '/' + std::to_string(FadeColor.Get_Blue());

		PaletteClass palette_data;
		if (Load_Art_Palette(key.c_str(), palette_data)) {
			find.Convert = Drawer_Cache().Acquire(palette_data, GamePalette, *VisibleSurface, NUM_INTENSITY_LEVELS);
		}

		find.isSearched = true;
	}

	return (*(find.Convert ? find.Convert : PalFallback()));
}


Coord ParticleTypeClass::Flutter_Offset(void) const
{
	int x = 0;
	int y = 0;
	if (Flutter > 0) {
		x = Scen->RandomNumber(-Flutter, Flutter);
		y = Scen->RandomNumber(-Flutter, Flutter);
	}
	return (Coord(x, y, RiseSpeed));
}


bool ParticleTypeClass::Try_Bounce(int & bounces, float & x, float & y, float & z) const
{
	if (bounces >= BounceCount || z >= 0 || -z * BounceDamping <= Rule->Gravity * 2) {
		return (false);
	}
	bounces++;
	x *= BounceDamping;
	y *= BounceDamping;
	z *= -BounceDamping;
	return (true);
}
