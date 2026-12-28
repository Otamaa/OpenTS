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
#include "coord.h"

template<class T> class DynamicVectorClass;

class IonBlastClass : public AbstractClass
{
	MEMORY_POOL_GLUE(IonBlastClass)

		typedef AbstractClass BASECLASS;

	public:
		IonBlastClass(Coord coord, bool disableIonBeam);
		IonBlastClass(void);

		virtual ~IonBlastClass(void) override;

		void IonAI(void);

		void Draw_It(void);

		virtual ClassID Class_ID(void) const override;
		virtual void Serialize(SaveStreamClass & stream) override;
		virtual int What_Am_I(void) const override { return (IonBlastClass::Fetch_RTTI()); };
		virtual RTTIType Fetch_RTTI(void) const override { return (RTTI_IONBLAST); }
		virtual void Compute_CRC(CRCEngine & crc) const override;
		virtual void Detach(AbstractClass const * target, bool all) override;

		static void One_Time(void);
		static void Update_All(void);
		static void Clear_All(void);
		static void Delete_All(void);
		static void Draw_All(void);

	private:
		/*
		 * This is the location the blast landed at. It is the center that the ripple
		 * expands from as well as the point the damage and the explosion animations are
		 * applied at.
		 */
		Coord Position;

		/*
		 * This is the age of the blast in game frames. It doubles as the index of the
		 * precalculated ripple surface for this frame, and when it reaches the last
		 * of them the wave has run its course and the blast deletes itself.
		 */
		int Lifetime;

		bool DisableIonBeam;
};
