/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "abstract.h"
#include "ftimer.h"
#include "mempool.h"
#include "timer.h"
#include "vector.h"

class AnimClass;
class FootClass;
class ObjectClass;
class TechnoClass;
class WarheadTypeClass;
class WeaponTypeClass;


// A unit that lives inside another one. The host keeps a list, so that it can carry
// several. A parasite exists only while attached, which leaves the owner free to carry
// parasite weapons in any slot.
class ParasiteClass : public AbstractClass
{
		typedef AbstractClass BASECLASS;

	public:
		ParasiteClass(FootClass * owner, WeaponTypeClass * weapon);
		ParasiteClass(void);
		virtual ~ParasiteClass(void) override;

		virtual RTTIType Fetch_RTTI(void) const override {return(RTTI_PARASITE);}
		virtual void Serialize(SaveStreamClass & stream) override;
		virtual void Compute_CRC(CRCEngine & crc) const override;
		virtual void Detach(AbstractClass const * target, bool all = true) override;
		virtual bool Is_Inactive(void) const override {return(IsFinished);}

		// Called each frame by the host.
		virtual void Update(void) = 0;
		virtual bool Is_Squid(void) const {return(false);}

		// Leaves the host alive, or dies trying.
		void Exit(void);

		FootClass * Get_Owner(void) const {return(Owner);}
		FootClass * Get_Victim(void) const {return(Victim);}

		//--------------------------------------------------------------------
		// Engine entry points
		//--------------------------------------------------------------------
		static bool Can_Infect(TechnoClass const & owner, AbstractClass const * target, WarheadTypeClass const & warhead);
		static bool May_Fire(TechnoClass const & owner, AbstractClass const * target, WarheadTypeClass const & warhead);
		static bool Is_Inside(TechnoClass const * owner, ObjectClass const * host);
		static bool Is_Inside_Anything(TechnoClass const * owner);
		static void Launch(TechnoClass & owner, AbstractClass * target, int firedframe);
		static void Impact(TechnoClass * owner, WarheadTypeClass const & warhead, AbstractClass * target);
		static void Launch_Failed(TechnoClass * owner);

		static void Update_Hosted(FootClass & host);
		static void Host_Damaged(FootClass & host, int damage, TechnoClass * source, WarheadTypeClass const * warhead);
		static void Evict_All(FootClass & host, int suppression);
		static void Reset(void);

	protected:
		virtual void On_Attach(void) {}
		virtual void On_Release(void) {}
		virtual bool Is_Water_Bound(void) const {return(false);}
		virtual bool Choose_Exit_Cell(Cell & cell, FacingType face) = 0;

		void Release(void);
		void Kill_Owner(void);
		void Damage_Victim(bool lethal);

		FootClass * Owner = nullptr;
		FootClass * Victim = nullptr;
		WeaponTypeClass * Weapon = nullptr;		// The one that put the owner inside.
		CDTimerClass<FrameTimerClass> SuppressionTimer;
		bool IsFinished = false;

	private:
		void Attach(FootClass & victim);
		void Victim_Lost(void);
		void Restore_Owner(void);
		bool Can_Exist_On_Victim_Cell(void) const;
		Coord Find_Detach_Coord(void);
};
