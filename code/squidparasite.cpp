/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "squidparasite.h"

#include "_map.h"
#include "_rules.h"
#include "anim.h"
#include "ccrand.h"
#include "cell.h"
#include "classids.h"
#include "crc.h"
#include "detmath.h"
#include "foot.h"
#include "globals.h"
#include "mouse.h"
#include "rules.h"
#include "savestream.h"
#include "techtype.h"
#include "tracker.h"
#include "unit.h"
#include "veteran.h"
#include "warhead.h"
#include "weapon.h"

#include <algorithm>


// The art has three sequences of ten frames for each of eight facings.
static constexpr int FRAMES_PER_SEQUENCE = 10;


// Turns an offset in the victim's own axes into a map offset.
static Coord Beside(FootClass const & victim, Coord const & center, double dx, double dy)
{
	double const radians = -victim.PrimaryFacing.Current().As_Radian();
	double const cosine = DetMath::cos(radians);
	double const sine = DetMath::sin(radians);
	return(center + Coord((int)(dx * cosine - dy * sine), (int)(dx * sine + dy * cosine), 0));
}


static bool Is_Water_At(Coord const & coord)
{
	return(Map[coord].Land_Type() == LAND_WATER);
}


//----------------------------------------------------------------------------
// Lifetime
//----------------------------------------------------------------------------

SquidParasiteClass::SquidParasiteClass(FootClass * owner, WeaponTypeClass * weapon) :
	BASECLASS(owner, weapon)
{
	AnimPtrTracker.Add(this);
}


SquidParasiteClass::SquidParasiteClass(void) :
	BASECLASS()
{
	AnimPtrTracker.Add(this);
}


ClassID SquidParasiteClass::Class_ID(void) const
{
	return(ClassID_SquidParasiteClass);
}


void SquidParasiteClass::On_Release(void)
{
	Clear_Grapple();
	if (Victim != nullptr) {
		Victim->AngleRotatedSideways = 0.0f;
	}
	AnimPtrTracker.Delete(this);
}


void SquidParasiteClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);
	stream.Serialize(Grapple);
	stream.Serialize(State);
	stream.Serialize(Frames);
	stream.Serialize(Delay);
}


void SquidParasiteClass::Compute_CRC(CRCEngine & crc) const
{
	BASECLASS::Compute_CRC(crc);
	if (Grapple != nullptr) crc(Grapple->Fetch_ID());
	crc((int)State);
	crc(Frames);
	crc(Delay);
}


void SquidParasiteClass::Detach(AbstractClass const * target, bool all)
{
	if (target == Grapple) {
		Grapple = nullptr;
		return;
	}
	BASECLASS::Detach(target, all);
}


//----------------------------------------------------------------------------
// Animation
//----------------------------------------------------------------------------

void SquidParasiteClass::Create_Grapple(void)
{
	AnimTypeClass const * type = Weapon->WarheadPtr->ParasiteGrappleAnim;
	if (type == nullptr) {
		return;
	}
	Grapple = new AnimClass(type, Victim->PositionCoord);
	Grapple->Attach_To(Victim);
}


void SquidParasiteClass::Clear_Grapple(void)
{
	Frames = 0;
	Delay = 0;
	State = GRAPPLE_START;

	AnimClass * const anim = Grapple;
	Grapple = nullptr;
	if (anim != nullptr) {
		anim->Delete_Me();
	}
}


// Returns true once the sequence has played through.
bool SquidParasiteClass::Advance_Grapple(void)
{
	int const limit = (State <= GRAPPLE_GRAB) ? 3 : 4;
	if (++Delay < limit) {
		return(false);
	}
	Delay = 0;
	if (++Frames >= FRAMES_PER_SEQUENCE) {
		return(true);
	}
	if (Grapple == nullptr) {
		return(false);
	}

	int base = 160;
	if (State <= GRAPPLE_GRAB) base = 0;
	if (State == GRAPPLE_PUSH_LEFT) base = 80;

	Grapple->Set_Rate(128);
	Grapple->Set_Stage(base + Frames + (int)Victim->PrimaryFacing.Current().As_Dir8() * FRAMES_PER_SEQUENCE);
	return(false);
}


void SquidParasiteClass::Begin(GrappleState state)
{
	State = state;
	Frames = 0;
	Delay = 0;
	Advance_Grapple();
}


void SquidParasiteClass::Begin_Push(void)
{
	Begin(Random_Pick(0, 1) != 0 ? GRAPPLE_PUSH_LEFT : GRAPPLE_PUSH_RIGHT);
	Make_Wakes();
}


void SquidParasiteClass::Tilt_Victim(double direction)
{
	double const angle = Frames * direction * (M_PI / FRAMES_PER_SEQUENCE);
	Victim->AngleRotatedSideways = (float)(DetMath::sin(angle) * (M_PI / 4));
}


void SquidParasiteClass::Make_Wakes(void) const
{
	if (Rule->Wake == nullptr) {
		return;
	}
	for (int i = 0; i < 3; i++) {
		double const dx = Random_Pick(-180, 180);
		double const dy = Random_Pick(-64, 64);
		Coord const coord = Beside(*Victim, Victim->PositionCoord, dx, dy);
		if (Is_Water_At(coord)) {
			new AnimClass(Rule->Wake, coord);
		}
	}
}


void SquidParasiteClass::Splash(void) const
{
	TypeList<AnimTypeClass const *> const & splashes = Weapon->WarheadPtr->ParasiteSplashAnims.Count() > 0
		? Weapon->WarheadPtr->ParasiteSplashAnims : Rule->SplashList;
	if (splashes.Count() == 0) {
		return;
	}
	for (int i = 0; i < 3; i++) {
		double const dy = Random_Pick(0, 1) != 0 ? -64.0 : 64.0;
		Coord const coord = Beside(*Victim, Victim->PositionCoord, i * 128.0 - 128.0, dy);
		if (Is_Water_At(coord)) {
			new AnimClass(splashes[Random_Pick(0, splashes.Count() - 1)], coord, 2);
		}
	}
}


//----------------------------------------------------------------------------
// Attack
//----------------------------------------------------------------------------

void SquidParasiteClass::Drag_Under(void)
{
	FootClass * const owner = Owner;
	FootClass * const victim = Victim;

	// Leave first, because sinking or dying detaches everything from the victim.
	Exit();
	owner->ParalysisTimer = 0;

	if (victim->Fetch_RTTI() == RTTI_UNIT && victim->Techno_Type_Class()->IsSquidSinkable) {
		// Sinking records no killer, so the experience is given here.
		if (owner->Techno_Type_Class()->IsTrainable && !owner->House->Is_Ally(victim)) {
			owner->Veterancy.Made_A_Kill(owner->Techno_Type_Class()->Cost_Of(owner->House), victim->Techno_Type_Class()->Cost_Of(victim->House));
		}
		static_cast<UnitClass *>(victim)->Start_Sinking(true);
		return;
	}
	int damage = victim->Strength;
	victim->Take_Damage(damage, 0, Rule->C4Warhead, owner, true, false);
}


void SquidParasiteClass::Strike(void)
{
	Victim->AngleRotatedSideways = 0.0f;
	Splash();

	if (Weapon->WarheadPtr->Culling.Applies(*Owner, *Victim)) {
		Drag_Under();
		return;
	}
	Damage_Victim(false);
	if (!IsFinished && Victim != nullptr) {
		Begin_Push();
	}
}


void SquidParasiteClass::Update(void)
{
	if (Victim == nullptr) {
		return;
	}
	if (!Is_Water_At(Victim->PositionCoord)) {
		FootClass * const owner = Owner;
		Exit();
		owner->ParalysisTimer = 0;
		return;
	}
	Victim->ParalysisTimer = std::max((int)Victim->ParalysisTimer, Weapon->WarheadPtr->Paralyzes);

	switch (State) {
		case GRAPPLE_START:
			Create_Grapple();
			Victim->AngleRotatedSideways = 0.0f;
			Begin(GRAPPLE_GRAB);
			break;

		case GRAPPLE_GRAB:
			if (Advance_Grapple()) {
				Begin_Push();
			}
			break;

		case GRAPPLE_PUSH_LEFT:
		case GRAPPLE_PUSH_RIGHT: {
			double const direction = (State == GRAPPLE_PUSH_LEFT) ? -1.0 : 1.0;
			if (Advance_Grapple()) {
				Begin(GRAPPLE_DAMAGE);
			}
			Tilt_Victim(direction);
			break;
		}

		case GRAPPLE_DAMAGE:
			Strike();
			break;
	}
}


bool SquidParasiteClass::Choose_Exit_Cell(Cell & cell, FacingType face)
{
	CellClass & next = Victim->Get_Cell_Ptr()->Adjacent_Cell(face);
	cell = next.Cell_Coord().As_Cell();
	return(true);
}
