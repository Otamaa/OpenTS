/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "limboparasite.h"

#include "_rules.h"
#include "anim.h"
#include "ccrand.h"
#include "classids.h"
#include "detmath.h"
#include "foot.h"
#include "infantry.h"
#include "infatype.h"
#include "partsys.h"
#include "psystype.h"
#include "rules.h"
#include "savestream.h"
#include "warhead.h"
#include "weapon.h"

#include <algorithm>


ClassID LimboParasiteClass::Class_ID(void) const
{
	return(ClassID_LimboParasiteClass);
}


void LimboParasiteClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);
	stream.Serialize(DamageTimer);
}


bool LimboParasiteClass::Kills_Outright(void) const
{
	if (Victim->Fetch_RTTI() != RTTI_INFANTRY) {
		return(false);
	}
	bool const cyborg = static_cast<InfantryClass const *>(Victim)->Class->IsCyborg;
	return(!Weapon->WarheadPtr->ParasiteTreatInfantryAsVehicle.value_or(cyborg));
}


void LimboParasiteClass::Show_Gnawing(void)
{
	WarheadTypeClass const * warhead = Weapon->WarheadPtr;
	Coord const coord = Victim->PositionCoord;

	ParticleSystemTypeClass const * sparks = warhead->ParasiteParticleSystem != nullptr
		? warhead->ParasiteParticleSystem : Rule->DefaultSparkSystem;
	if (sparks != nullptr) {
		new ParticleSystemClass(sparks, coord, Victim, Owner);
	}

	DirType const facing = Victim->PrimaryFacing.Current();
	if (Weapon->Anim.Count() > 0) {
		int const index = std::min((int)facing.As_Dir8(), Weapon->Anim.Count() - 1);
		AnimTypeClass const * anim = Weapon->Anim[index];
		if (anim != nullptr) {
			new AnimClass(anim, coord);
		}
	}

	if (warhead->IsParasiteNoRocking) {
		return;
	}
	double const radians = facing.Left_90().As_Radian();
	int const side = Random_Pick(0, 1) != 0 ? -2 : 2;
	Coord const push((int)(DetMath::cos(radians) * side + coord.X), (int)(coord.Y - DetMath::sin(radians) * side), coord.Z);
	Victim->Rock(push, 1.5f);
}


void LimboParasiteClass::Update(void)
{
	if (Victim == nullptr || (int)DamageTimer > 0) {
		return;
	}
	DamageTimer = Weapon->ROF;
	Victim->ParalysisTimer = std::max((int)Victim->ParalysisTimer, Weapon->WarheadPtr->Paralyzes);

	if (Kills_Outright()) {
		Damage_Victim(true);
		return;
	}
	Show_Gnawing();
	Damage_Victim(false);
}


bool LimboParasiteClass::Choose_Exit_Cell(Cell & cell, FacingType face)
{
	// A suppressed drone doesn't make it out.
	if ((int)SuppressionTimer > 0) {
		return(false);
	}
	cell = Victim->Get_Cell();
	return(true);
}
