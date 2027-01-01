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


// The giant squid: grabs a ship, shakes it about and drags a dying one under.
class SquidParasiteClass : public ParasiteClass
{
	MEMORY_POOL_GLUE(SquidParasiteClass)

		typedef ParasiteClass BASECLASS;

	public:
		SquidParasiteClass(FootClass * owner, WeaponTypeClass * weapon);
		SquidParasiteClass(void);

		virtual ClassID Class_ID(void) const override;
		virtual void Serialize(SaveStreamClass & stream) override;
		virtual void Compute_CRC(CRCEngine & crc) const override;
		virtual void Detach(AbstractClass const * target, bool all = true) override;
		virtual void Update(void) override;
		virtual bool Is_Squid(void) const override {return(true);}

	protected:
		virtual void On_Release(void) override;
		virtual bool Is_Water_Bound(void) const override {return(true);}
		virtual bool Choose_Exit_Cell(Cell & cell, FacingType face) override;

	private:
		enum GrappleState { GRAPPLE_START, GRAPPLE_GRAB, GRAPPLE_PUSH_LEFT, GRAPPLE_PUSH_RIGHT, GRAPPLE_DAMAGE };

		void Create_Grapple(void);
		void Clear_Grapple(void);
		void Begin(GrappleState state);
		void Begin_Push(void);
		bool Advance_Grapple(void);
		void Tilt_Victim(double direction);
		void Strike(void);
		void Drag_Under(void);
		void Splash(void) const;
		void Make_Wakes(void) const;

		AnimClass * Grapple = nullptr;
		GrappleState State = GRAPPLE_START;
		int Frames = 0;
		int Delay = 0;
};
