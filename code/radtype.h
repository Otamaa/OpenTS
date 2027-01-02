/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "abstype.h"
#include "rgb.h"

#include <optional>
#include <type_traits>

class CCINIClass;
class WarheadTypeClass;


/*
**	A kind of radiation. Anything a type doesn't set comes from the [Radiation] rules, so
**	every value is read through a getter.
*/
class RadTypeClass : public AbstractTypeClass
{
	MEMORY_POOL_GLUE(RadTypeClass)

		typedef AbstractTypeClass BASECLASS;

	public:

		RadTypeClass(char const * ininame = NULL);
		virtual ~RadTypeClass() override;

		virtual ClassID Class_ID(void) const override;
		virtual void Serialize(SaveStreamClass & stream) override;
		virtual void Detach(AbstractClass const * target, bool all = true) override;
		virtual RTTIType Fetch_RTTI(void) const override { return(RTTI_RADTYPE); }
		virtual void Compute_CRC(CRCEngine & crc) const override;
		virtual int Fetch_Heap_ID(void) const override { return(HeapID); }
		virtual bool Read_INI(CCINIClass const & ini) override;

		static RadTypeClass * Find_Or_Make(char const * name);

		// The type of weapons that name none.
		static RadTypeClass * Default_Type(void);

		WarheadTypeClass const * Warhead_Type(void) const;
		bool Detonates(void) const;
		RGBClass Rad_Color(void) const;
		int Duration_Multiple(void) const;
		int Application_Delay(void) const;

		// Zero means that buildings take no damage.
		int Building_Application_Delay(void) const;

		// How often one site may damage one building. Negative is unlimited.
		int Building_Damage_Max_Count(void) const;

		int Level_Max(void) const;
		int Level_Delay(void) const;
		int Light_Delay(void) const;
		double Level_Factor(void) const;
		double Light_Factor(void) const;
		double Tint_Factor(void) const;
		bool Has_Invoker(void) const;
		bool Has_Owner(void) const;
		bool Has_Own_Color(void) const { return(Color.has_value()); }

		int HeapID;

	private:
		WarheadTypeClass const * Warhead;
		std::optional<bool> IsDetonate;
		std::optional<RGBClass> Color;
		std::optional<int> DurationMultiple;
		std::optional<int> ApplicationDelay;
		std::optional<int> BuildingApplicationDelay;
		std::optional<int> BuildingDamageMaxCount;
		std::optional<int> LevelMax;
		std::optional<int> LevelDelay;
		std::optional<int> LightDelay;
		std::optional<double> LevelFactor;
		std::optional<double> LightFactor;
		std::optional<double> TintFactor;
		std::optional<bool> IsHasInvoker;
		std::optional<bool> IsHasOwner;
};

extern DynamicVectorClass<RadTypeClass *> RadTypes;
