/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "parasite.h"


// The terror drone: sits inside and hurts the host at the weapon's rate of fire.
class LimboParasiteClass : public ParasiteClass
{
	MEMORY_POOL_GLUE(LimboParasiteClass)

		typedef ParasiteClass BASECLASS;

	public:
		LimboParasiteClass(FootClass * owner, WeaponTypeClass * weapon) : BASECLASS(owner, weapon) {}
		LimboParasiteClass(void) = default;

		virtual ClassID Class_ID(void) const override;
		virtual void Serialize(SaveStreamClass & stream) override;
		virtual void Update(void) override;

	protected:
		virtual bool Choose_Exit_Cell(Cell & cell, FacingType face) override;

	private:
		bool Kills_Outright(void) const;
		void Show_Gnawing(void);

		CDTimerClass<FrameTimerClass> DamageTimer;
};
