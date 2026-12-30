/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "globals.h"
#include "object.h"
#include "vector.h"
#include "vispart.h"

#include "layer.hh"

#include <vector>

template<class T> class DynamicVectorClass;
class ParticleSystemTypeClass;
class ObjectTypeClass;
class AbstractClass;
class ParticleClass;
class ParticleTypeClass;

class ParticleSystemClass : public ObjectClass
{
	MEMORY_POOL_GLUE(ParticleSystemClass)

		typedef ObjectClass BASECLASS;

	public:
		ParticleSystemClass(ParticleSystemTypeClass const * system, Coord const & coord1, AbstractClass * = NULL, AbstractClass * = NULL, Coord const & coord2 = COORD_NONE);
		ParticleSystemClass(void);
		virtual ~ParticleSystemClass(void) override;

		virtual ClassID Class_ID(void) const override;

		virtual void Serialize(SaveStreamClass & stream) override;

		virtual void Delete_Me(void) override { IsMarkedForDeletion = true; }

		virtual void Compute_CRC(CRCEngine & crc) const override;

		virtual RTTIType Fetch_RTTI(void) const override;

		virtual void Detach(AbstractClass const * target, bool all = true) override;;

		virtual bool Is_Inactive(void) const override;

		void Sparks_To_Use_Random_Direction(void) { IsRandomSparkDirection = true; }

		AbstractClass *Source_Object(void) const { return(Source); }
		AbstractClass *Target_Object(void) const { return(Target); }

		virtual void Draw_It(Point2D const & point, Rect const & cliprect) const override;
		virtual ObjectTypeClass const * Class_Of(void) const override;
		virtual LayerType In_Which_Layer(void) const override;
		virtual void AI(void) override;

		ParticleClass * Spawn_Held_Particle(Coord const & coord1, Coord const & coord2);
		ParticleClass * Spawn_Held_Particle_Random(Coord const & coord1, Coord const & coord2, int v);
		ParticleClass * Spawn_Particle(ParticleTypeClass *type, Coord const & coord);
		void Clear_System(void);
		bool Delete_Particle(int index);

		// Gives the last record added to a VisualOnly gas system a starting drift.
		void Set_Newest_Drift(Coord const & drift);

		// Extra movement for a particle this frame, from flutter, rise, homing and vortex. It
		// also leaves the particle's trail, so call it once per particle per frame.
		Coord Particle_Offset(ParticleTypeClass const & type, Coord const & position);

		// How far from its usual spot a new smoke or spark particle appears.
		Coord Emit_Offset(void) const;

		// Where orbs and arcs head: the point aimed at, else the target object, else the firer.
		Coord Aim_Point(void) const;

		// Has an orb reached the aim point?
		bool Has_Arrived(ParticleTypeClass const & type, Coord const & position) const;

		// Starts the named system at a spot, for a projectile's or aircraft's trail.
		static void Emit_Trail(char const * name, Coord const & coord);

		// Starts the system a particle type names for striking something.
		void Spawn_Impact(ParticleTypeClass const & type, Coord const & coord);

		// Draws the particles of every VisualOnly system.
		static void Draw_All_Visual(Rect const & cliprect);

	private:
		void Gas_AI(void);
		void Railgun_AI(void);
		void Smoke_AI(void);
		void Spark_AI(void);
		void Fire_AI(void);
		void Web_AI(void);

		bool Can_Be_Visual(void) const;
		bool Takes_Visual_Particles(void) const;
		static ParticleSystemClass * Start_System(ParticleSystemTypeClass const * type, Coord const & coord);
		Coord Flock_Center(void);
		void Spawn_Child(ParticleTypeClass const & type, char const * name, Coord const & coord);
		void Particle_Expired(ParticleClass const & particle);
		static bool Has_Harmless_Children(ParticleTypeClass const & type);
		static bool Chain_Has_Harmless_Children(ParticleTypeClass const * type);
		ShapeParticle Make_Visual_Particle(ParticleTypeClass * type, Coord const & origin, Coord const & target) const;
		void Add_Visual_Particle(Coord const & origin, Coord const & target, int shuffle);
		void Visual_Gas_AI(void);
		bool Is_Thrown(void) const;
		void Thrown_AI(void);
		void Throw_Particle(void);
		void Arc_AI(void);
		void Draw_Arc(Rect const & cliprect) const;
		void Visual_Fire_AI(void);
		int Particle_Count(void) const;
		void Visual_AI(void);
		void Visual_Spark_AI(void);
		void Visual_Railgun_AI(void);
		void Visual_Smoke_AI(void);
		void Move_Sparks(void);
		void Move_Smoke(void);
		void Age_Particle_Colors(void);
		void Remove_Expired_Particles(void);
		void Draw_Visual_Particles(Rect const & cliprect) const;
		void Draw_Lines(Rect const & cliprect) const;

	public:
		/*
		 * This points to the particle system type that this system is an instance of. It
		 * supplies the particle to hold, the behavior to run, and every limit the system
		 * works within.
		 */
		ParticleSystemTypeClass * Class;
	private:
		/*
		 * This is the vector from the source object's center to where this system was
		 * created, expressed in leptons. It is applied every frame so that a system
		 * attached to a moving object trails along with it.
		 */
		Coord CoordOffset;

		/*
		 * These are the particles the system is currently holding. The system tends them
		 * every frame and is not considered spent until the last of them has died off.
		 */
		std::vector<ParticleClass *> SystemParticles;

		/*
		 * This is the coordinate the system aims its particles at, taken from the target
		 * object if one was given. It is the far end of a railgun beam and the point that
		 * gas and smoke are thrown toward.
		 */
		Coord SpawnCoord;

		/*
		 * This points to the object the system emanates from, if any. The system rides along
		 * with it and marks itself for deletion should the source ever go away.
		 */
		AbstractClass * Source;

		/*
		 * This points to whatever the system is aimed at. For a system attached to a techno
		 * source this is the source's own TarCom, so the effect follows the shooter's aim.
		 */
		AbstractClass * Target;
	public:
		/*
		 * This is the interval, in game frames, between rounds of particle spawning. It
		 * starts at the type's value and grows by the Slowdown amount each round, so the
		 * system thins out and finally quits once it passes the type's spawn cutoff.
		 */
		float SpawnFrames;

		/*
		 * This is the number of game frames this system has left to live. It counts down
		 * every frame, and the system marks itself for deletion on reaching zero however
		 * much spawning it had left to do.
		 */
		int Lifetime;

		/*
		 * This is the number of frames a spark system has left to throw sparks for. It counts
		 * down every frame and the system is marked for deletion when it runs out.
		 */
		int SparkSpawnFrames;

		/*
		 * This is the radius of the light a spark system casts. It wanders up and down by
		 * three each frame, between 17 and 41, which is what gives the light its flicker.
		 */
		int SparkRadius;

		/*
		 * If this system has stopped spawning and is waiting to die, then this flag will be
		 * true. It lingers until the last of its particles is gone so that they are not cut
		 * off in mid air.
		 */
		bool IsMarkedForDeletion;

		/*
		 * If sparks should fly out along a randomly chosen bias rather than the direction
		 * the type specifies, then this flag will be true. It is what makes two otherwise
		 * identical spark bursts look different.
		 */
		bool IsRandomSparkDirection;

		// Set for a system whose particles are the records below instead of objects.
		bool IsVisual;

		// Set once a LightFlash system has flashed.
		bool HasFlashed;

		// Set for a system a particle started.
		bool IsChild;

		// Set once an Arc system has done its damage.
		bool HasStruck;

		// Child systems started during the current frame.
		int ChildrenThisFrame;

		// The middle of a flock, worked out once each frame it is asked for.
		Coord FlockCenter;
		int FlockFrame;
		std::vector<MotionParticle> MotionParticles;
		std::vector<ShapeParticle> ShapeParticles;

};
