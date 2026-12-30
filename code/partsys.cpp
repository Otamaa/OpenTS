/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "smudtype.h"

#include <algorithm>
#include <cmath>

#include "partsys.h"

#include "_map.h"
#include "_rtti.h"
#include "ccrand.h"
#include "cell.h"
#include "detmath.h"
#include "foot.h"
#include "globals.h"
#include "goptions.h"
#include "inline.h"
#include "laser.h"
#include "matrix3d.h"
#include "ovrlight.h"
#include "particle.h"
#include "psystype.h"
#include "ptype.h"
#include "savestream.h"
#include "scenario.h"
#include "sun.h"
#include "techno.h"
#include "tracker.h"
#include "vector.h"
#include "wave.h"
#include "combat.h"

extern short SineTable[];


/// <summary>
/// Creates a particle system of the specified type.
/// This routine adds the new system to the global particle system list and places
/// it on the map. The system aims its particles at the target object, or at the
/// spawn coordinate when no target was given. A system given a source object rides
/// along with it and inherits whatever that source is currently shooting at.
/// </summary>
/// <param name="target">The object the system should aim at, if any.</param>
/// <param name="source">The object the system is attached to, if any.</param>
/// <param name="spawn_coord">The coordinate to aim at when no target object was given.</param>
ParticleSystemClass::ParticleSystemClass(ParticleSystemTypeClass const * type, Coord const & coord, AbstractClass * target, AbstractClass * source, Coord const & spawn_coord) :
	BASECLASS(),
	Class((ParticleSystemTypeClass *)type),
	CoordOffset(0, 0, 0),
	SystemParticles(),
	SpawnCoord(COORD_NONE),
	Source(NULL),
	Target(NULL),
	SpawnFrames(Class->SpawnFrames),
	Lifetime(Class->Lifetime),
	SparkSpawnFrames(Class->SparkSpawnFrames),
	SparkRadius(29),
	IsMarkedForDeletion(false),
	IsRandomSparkDirection(false),
	IsVisual(false),
	HasFlashed(false),
	IsChild(false),
	HasStruck(false),
	ChildrenThisFrame(0),
	FlockCenter(0, 0, 0),
	FlockFrame(-1)
{
	Create_ID();
	ParticleSystems.Add(this);

	SystemParticles.clear();

	if (target != NULL) {
		SpawnCoord = target->Center_Coord();
		if (Map[target->Center_Coord()].IsUnderBridge && target->RTTI == RTTI_CELL) {
			SpawnCoord.Z += BRIDGE_LEPTON_HEIGHT;
		}
	} else {
		SpawnCoord = spawn_coord;
	}

	Coord spawn;
	spawn.X = coord.X;
	spawn.Y = coord.Y;
	spawn.Z = coord.Z;

	if (source != NULL) {
		Source = source;
		TechnoClass * techno = Dynamic_Cast<TechnoClass *>(source);
		if (techno != NULL) {
			Target = techno->TarCom;
		}
	} else {
		Source = NULL;
		Target = target;
	}

	IsVisual = Can_Be_Visual();
	Unlimbo(spawn);

	if (Source != NULL) {
		CoordOffset = Coord(Position) - Source->Center_Coord();
	}

	ObjectPtrTracker.Add(this);
}


/// <summary>
/// Creates a particle system with no type attached.
/// The system adds itself to the global particle system list, but it has no type
/// to take its behavior from until one is assigned to it.
/// </summary>
ParticleSystemClass::ParticleSystemClass(void) :
	BASECLASS(),
	Class(NULL),
	SystemParticles(),
	SpawnCoord(COORD_NONE),
	Source(NULL),
	Target(NULL),
	SpawnFrames(0),
	Lifetime(0),
	SparkSpawnFrames(0),
	SparkRadius(0),
	IsMarkedForDeletion(false),
	IsRandomSparkDirection(false),
	IsVisual(false),
	HasFlashed(false),
	IsChild(false),
	HasStruck(false),
	ChildrenThisFrame(0),
	FlockCenter(0, 0, 0),
	FlockFrame(-1)
{
	SystemParticles.clear();
	ParticleSystems.Add(this);
	ObjectPtrTracker.Add(this);
}


/// <summary>
/// Destroys this particle system.
/// Every particle the system is still holding dies along with it, and the system
/// removes itself from the global tracking lists.
/// </summary>
ParticleSystemClass::~ParticleSystemClass(void)
{
	Detach_This_From_All(this);
	Limbo();

	while (SystemParticles.size()) {
		delete SystemParticles[0];
		ObjectsToDelete.Delete(SystemParticles[0]);
		std::erase(SystemParticles, SystemParticles[0]);
	}
	Class = NULL;

	ParticleSystems.Delete(this);
	AbstractTypePtrTracker.Delete(this);
	ObjectPtrTracker.Delete(this);
}


/// <summary>
/// Draws the momentary light this particle system casts.
/// The particles themselves are rendered by the layer they belong to; only systems
/// whose type calls for a one frame light draw anything here. The light waxes and
/// wanes with how full of particles the system currently is.
/// </summary>
void ParticleSystemClass::Draw_It(Point2D const & point, Rect const & cliprect) const
{
	if (Class->OneFrameLight) {
		if (Class->LightSize > 0 && (Particle_Count() > 0 || Class->BehavesLike == PSYS_BEHAVIOR_ARC)) {
			float cap = Class->BehavesLike == PSYS_BEHAVIOR_ARC ? 1.0f : (float)Particle_Count() / (float)Class->ParticleCap;
			float fullness = std::max(0.4f, std::min(1.0f, cap));
			int spotsize = (int)(fullness * Class->LightSize);
			SpotLightClass * spotlight = new SpotLightClass(PositionCoord, spotsize);
			spotlight->Set_Radius(SparkRadius);
			spotlight->Draw_It();
			delete spotlight;
		}
	}
}


/// <summary>
/// Creates one of the particles this system is built to hold.
/// The kind of particle comes from this system's own type, so a system that holds
/// nothing will quietly create nothing.
/// </summary>
/// <param name="coord1">The coordinate to create the particle at.</param>
/// <param name="coord2">The coordinate the particle should head toward.</param>
/// <returns>Returns with a pointer to the particle created. Otherwise, NULL is returned.</returns>
ParticleClass * ParticleSystemClass::Spawn_Held_Particle(Coord const & coord1, Coord const & coord2)
{
	// Debris and weather systems make their own particles.
	if (Class->HoldsWhat == PARTICLE_NONE || Is_Thrown() || Class->BehavesLike == PSYS_BEHAVIOR_ARC) {
		return(NULL);
	}

	// A VisualOnly gas or fire system records the particle. The other VisualOnly systems make
	// their own and take no more. Either way there is no object to return.
	if (IsVisual) {
		if (Takes_Visual_Particles()) {
			Add_Visual_Particle(coord1, coord2, 1);
		}
		return (NULL);
	}

	ParticleClass * particle = new ParticleClass(ParticleTypes[Class->HoldsWhat], coord1, coord2, this);
	if (particle != NULL) {
		SystemParticles.emplace_back(particle);
		return(particle);
	}
	return(NULL);
}


/// <summary>
/// Creates a particle of the specified type within this system.
/// Unlike the held particle routines, the kind of particle is dictated by the
/// caller rather than by this system's own type.
/// </summary>
/// <returns>Returns with a pointer to the particle created. Otherwise, NULL is returned.</returns>
ParticleClass * ParticleSystemClass::Spawn_Particle(ParticleTypeClass * type, Coord const & coord)
{
	// A VisualOnly gas or fire system records the particle. The other VisualOnly systems make
	// their own and take no more. Either way there is no object to return.
	//if (IsVisual) {
	//	if (Takes_Visual_Particles()) {
	//		Add_Visual_Particle(coord1, COORD_NONE, 1);
	//	}
	//	return (NULL);
	//}

	ParticleClass * particle = new ParticleClass(type, coord, COORD_NONE, this);
	if (particle != NULL) {
		SystemParticles.emplace_back(particle);
		return(particle);
	}
	return(NULL);
}


/// <summary>
/// Creates a held particle and slips it in at a random place in the system.
/// This routine is used where the draw order of the newest particles should vary,
/// so that a stream does not always paint its freshest particle on top of the
/// others.
/// </summary>
/// <param name="coord1">The coordinate to create the particle at.</param>
/// <param name="coord2">The coordinate the particle should head toward.</param>
/// <param name="v">How many of the trailing particles the new one may be shuffled among.</param>
/// <returns>Returns with a pointer to the particle created. Otherwise, NULL is returned.</returns>
ParticleClass * ParticleSystemClass::Spawn_Held_Particle_Random(Coord const & coord1, Coord const & coord2, int v)
{
	// Debris and weather systems make their own particles.
	if (Class->HoldsWhat == PARTICLE_NONE || Is_Thrown() || Class->BehavesLike == PSYS_BEHAVIOR_ARC) {
		return(NULL);
	}

	// A VisualOnly gas or fire system records the particle. The other VisualOnly systems make
	// their own and take no more. Either way there is no object to return.
	if (IsVisual) {
		if (Takes_Visual_Particles()) {
			Add_Visual_Particle(coord1, coord2, v);
		}
		return (NULL);
	}

	ParticleClass * particle = new ParticleClass(ParticleTypes[Class->HoldsWhat], coord1, coord2, this);
	if (particle == NULL || v <= 0) {
		return(NULL);
	}

	SystemParticles.emplace_back(particle);

	int active_count = (int)SystemParticles.size();
	ParticleClass **vector = &SystemParticles[0];

	int random_range = std::min(active_count, v);
	int random_offset = abs(Scen->RandomNumber) % random_range;

	int source_index = active_count - 2;
	int stop_index = active_count - random_offset - 2;
	int insert_position = active_count - random_offset;

	if (source_index > stop_index) {
		ParticleClass **source = &vector[source_index];
		int move_count = source_index - stop_index;
		do {
			source[1] = *source;
			source--;
		} while (--move_count != 0);
	}
	vector[insert_position - 1] = particle;
	return(particle);
}


/// <summary>
/// Removes the specified particle from this system.
/// </summary>
/// <param name="index">Index of the particle to be removed.</param>
/// <returns>bool; Was there a particle at that index to remove?</returns>
bool ParticleSystemClass::Delete_Particle(int index)
{
	if (index < (int)SystemParticles.size()) {
		SystemParticles[index]->Delete_Me();
		std::erase(SystemParticles,SystemParticles[index]);
		return(true);
	}
	return(false);
}


/// <summary>
/// Removes every particle this system is holding.
/// </summary>
void ParticleSystemClass::Clear_System(void)
{
	for (int i = (int)SystemParticles.size() - 1; i >= 0; i--) {
		Delete_Particle(i);
	}
}


/// <summary>
/// Handles the per-frame logic for a gas particle system.
/// This routine drifts the system's particles along and, as each one expires,
/// spawns the successor particle its type calls for, so that the cloud can change
/// character as it ages.
/// </summary>
void ParticleSystemClass::Gas_AI(void)
{
	int i;

	for (i = (int)SystemParticles.size() - 1; i >= 0; i--) {
		SystemParticles[i]->Behavior_AI();
	}

	for (i = (int)SystemParticles.size() - 1; i >= 0; i--) {
		ParticleClass *spart = SystemParticles[i];
		if (spart->IsToDie) {
			if (spart->Class->NextParticle != PARTICLE_NONE) {
				Coord coord = spart->PositionCoord;
				ParticleTypeClass *next = ParticleTypes[spart->Class->NextParticle];
				Coord ncoord = coord + spart->Class->NextParticleOffset;
				ParticleClass *npart = new ParticleClass(next, ncoord);
				if (npart != NULL) {
					SystemParticles.emplace_back(npart);
					npart->Speed = spart->Speed;
					npart->GasDrift = spart->GasDrift;
				}
			}
			Particle_Expired(*spart);
			spart->Delete_Me();
		} else {
			spart->Motion_AI();
		}
	}
}


/// <summary>
/// Handles the per-frame logic for a spark particle system.
/// While the system has spark frames left it throws out bursts of particles, each flung
/// along a randomly perturbed direction, either the type's spawn direction or one picked at
/// random for the burst. A light is cast on the first spark frame, and the spark radius
/// wanders from frame to frame so the shower appears to flicker. The system retires once the
/// spark frames run out.
/// </summary>
void ParticleSystemClass::Spark_AI(void)
{
	if (SparkSpawnFrames > 0) {

		if (SparkSpawnFrames == 1 || Random_Double(0.0, 1.0) <= Class->SpawnSparkPercentage) {

			int random = Scen->RandomNumber();
			int count = Class->ParticleCap / 2 + abs(random) % (Class->ParticleCap / 2);

			ParticleTypeClass * held = ParticleTypes[Class->HoldsWhat];

			int rand_a = Scen->RandomNumber();
			int rand_b = Scen->RandomNumber();

			Vector3 spark;
			spark.Z = (float)(Scen->RandomNumber() % held->ZVelocityRange);
			spark.X = (float)(rand_b % held->XVelocity);
			spark.Y = (float)(rand_a % held->YVelocity);

			while (count > 0) {
				Coord const at = PositionCoord + Emit_Offset();
				ParticleClass * particle = Spawn_Held_Particle(at, at);

				ParticleTypeClass const * ptype = particle->Class;
				Vector3 & dir = particle->MovementDirection;

				particle->MovementDirection.X = (float)(Scen->RandomNumber() % ptype->XVelocity);
				particle->MovementDirection.Y = (float)(Scen->RandomNumber() % ptype->YVelocity);
				particle->MovementDirection.Z = (float)(ptype->MinZVelocity + abs(Scen->RandomNumber()) % ptype->ZVelocityRange);

				float speed = (float)dir.Length();
				if (IsRandomSparkDirection) {
					particle->MovementDirection = spark + particle->MovementDirection;
				} else {
					Vector3 & spawndir = (Vector3 &)Class->SpawnDirection;
					particle->MovementDirection = spawndir + particle->MovementDirection;
				}
				particle->MovementDirection = Normalize(particle->MovementDirection);
				particle->MovementDirection = speed * particle->MovementDirection;

				count--;
			}

			if (Options.DetailLevel == 2) {
				if (SparkSpawnFrames == Class->SparkSpawnFrames && Class->LightSize > 0 && !Class->OneFrameLight) {
					new SpotLightClass(PositionCoord, Class->LightSize);
				}
			}
		}

		SparkSpawnFrames--;
		if (SparkSpawnFrames <= 0) {
			IsMarkedForDeletion = true;
		}

		double chance = Random_Double(0.0, 1.0);
		if (chance < 0.3) {
			int radius = SparkRadius - 3;
			if (radius <= 17) {
				radius = 17;
			}
			SparkRadius = radius;
		} else if (chance < 0.6) {
			int radius = SparkRadius + 3;
			if (radius >= 41) {
				radius = 41;
			}
			SparkRadius = radius;
		}
	}

	for (int i = 0; i < (int)SystemParticles.size(); i++) {
		SystemParticles[i]->Behavior_AI();
	}

	for (int j = (int)SystemParticles.size() - 1; j >= 0; j--) {
		ParticleClass * particle = SystemParticles[j];
		if (particle->IsToDie) {
			Particle_Expired(*particle);
			particle->Delete_Me();
		}
	}
}


/// <summary>
/// Handles the per-frame logic for a smoke particle system.
/// The system rides along with whatever it is attached to, unless that is a building, ages
/// its particles, and replaces each expiring one with a pair of successors thrown out to
/// either side, so that the column spreads as it rises. Fresh particles are emitted on the
/// spawn interval, which lengthens as the system tires until it finally retires.
/// </summary>
void ParticleSystemClass::Smoke_AI(void)
{
	int i;

	if (Source->As_ObjectClass() != NULL && Source->What_Am_I() != RTTI_BUILDING) {
		Set_Coord(Source->Center_Coord() + CoordOffset);
	}

	for (i = 0; i < (int)SystemParticles.size(); i++) {
		SystemParticles[i]->Behavior_AI();
	}

	for (i = (int)SystemParticles.size() - 1; i >= 0; i--) {
		ParticleClass *spart = SystemParticles[i];
		if (spart->IsToDie) {
			if (spart->Class->NextParticle != PARTICLE_NONE) {
				Coord coord = spart->Get_Coord();
				int x = coord.X;
				int y = coord.Y;
				int z = coord.Z;

				int xspread = spart->Class->Radius >> 3;
				int xrand = Scen->RandomNumber() % xspread;
				if (xrand <= 0) {
					xrand = xrand - xspread;
				} else {
					xrand = xspread + xrand;
				}

				ParticleTypeClass const *type = spart->Class;
				int yspread = type->Radius >> 3;
				int yrand = Scen->RandomNumber() % yspread;
				if (yrand <= 0) {
					yrand = yrand - yspread;
				} else {
					yrand = yspread + yrand;
				}

				ParticleTypeClass *next = ParticleTypes[type->NextParticle];

				Coord ncoord;
				ncoord.Y = y + yrand;
				ncoord.Z = z;
				ncoord.X = x + xrand;
				ParticleClass *npart = new ParticleClass(next, ncoord);
				if (npart != NULL) {
					SystemParticles.emplace_back(npart);
					if (npart != NULL) {
						npart->Speed = spart->Speed;
						npart->Translucency = spart->Translucency + (Scen->RandomNumber() % 6 != 0 ? 25 : 0);
					}
				}

				Coord pcoord;
				pcoord.X = x - xrand;
				pcoord.Y = y - yrand;
				pcoord.Z = z;
				ParticleClass *ppart = new ParticleClass(next, pcoord);
				if (ppart != NULL) {
					SystemParticles.emplace_back(ppart);
					ppart->Speed = spart->Speed;
					ppart->Translucency = spart->Translucency + (Scen->RandomNumber() % 6 != 0 ? 25 : 0);
				}
			}
			Particle_Expired(*spart);
			spart->Delete_Me();
		} else {
			SystemParticles[i]->Motion_AI();
		}
	}

	if (!IsMarkedForDeletion && IsActive && (Frame % (int)SpawnFrames) == 0) {
		FootClass *foot = Source->As_FootClass();
		if (foot == NULL || foot->CurrentTube < 0) {
			int xrand = Scen->RandomNumber();
			int yrand = Scen->RandomNumber();
			int range = Class->SpawnRadius + 1;
			Coord scoord = Get_Coord() + Coord(xrand % range, yrand % range, 10) + Emit_Offset();

			if (Class->HoldsWhat != PARTICLE_NONE) {
				ParticleClass *npart = new ParticleClass(ParticleTypes[Class->HoldsWhat], scoord, SpawnCoord, this);
				if (npart != NULL) {
					SystemParticles.emplace_back(npart);
					if (SpawnFrames > Class->SpawnTranslucencyCutoff) {
						npart->Translucency += 25;
					}
					npart->Speed = npart->Speed - (SpawnFrames - Class->SpawnFrames) * 0.35f;
					if (npart->Speed < 2.0) {
						npart->Speed = 2.0;
					}
				}
			}
		}
	}

	SpawnFrames = Class->Slowdown + SpawnFrames;
	if (SpawnFrames > Class->SpawnCutoff) {
		IsMarkedForDeletion = true;
	}
}


/// <summary>
/// Handles the per-frame logic for a railgun particle system.
/// The first pass lays a spiral of particles along the line from the firer to the
/// target, jittering each one so that the trail looks ragged, and draws the
/// accompanying laser beam if the type calls for one. After that the system merely
/// ages its particles until the last of them has faded.
/// </summary>
void ParticleSystemClass::Railgun_AI(void)
{
	int i;

	if (!IsMarkedForDeletion && SystemParticles.empty()) {
		Coord pos = Get_Coord();
		int dx = SpawnCoord.X - pos.X;
		int dy = SpawnCoord.Y - pos.Y;
		int dz = SpawnCoord.Z - pos.Z;

		double dz_double = (double)dz;
		double dy_double = (double)dy;
		double dx_double = (double)dx;
		int total_dist = (int)std::sqrt(dx_double * dx_double + dy_double * dy_double + dz_double * dz_double);
		int horiz_dist = (int)std::sqrt(dy_double * dy_double + dx_double * dx_double);

		int clamped_z = dz;
		int clamped_x = dx;

		if (clamped_z >= total_dist) clamped_z = total_dist;
		if (clamped_z <= -total_dist) clamped_z = -total_dist;

		if (clamped_x >= horiz_dist) clamped_x = horiz_dist;
		if (clamped_x <= -horiz_dist) clamped_x = -horiz_dist;

		int num_particles = (int)((double)total_dist * Class->ParticlesPerCoord);
		float dist_f = (float)total_dist;

		float elevation = (float)DetMath::asin((double)clamped_z / (double)dist_f);
		float azimuth = (float)DetMath::acos((double)clamped_x / (double)horiz_dist);

		if (dy < 0) {
			azimuth = -azimuth;
		}

		Matrix3D mat;
		mat.Make_Identity();
		mat.Rotate_Z(azimuth);
		mat.Rotate_X(elevation);

		float velocity_accum = 0.0f;
		i = 0;
		if (num_particles > 0) {
			float num_particles_f = (float)num_particles;
			do {
				float frac = (float)i / num_particles_f;
				double angle = dist_f * frac * Class->SpiralDeltaPerCoord;

				double sine = DetMath::sin(angle);
				double cosine = DetMath::cos(angle);
				Vector3 spiral(0.0f, cosine, sine);
				spiral = mat * spiral;
				Vector3 scaled = spiral * (float)Class->SpiralRadius;
				Vector3 tmp = Vector3(Random_Double(-0.5, 0.5) * Class->PositionPerturbationCoefficient, Random_Double(-0.5, 0.5) * Class->PositionPerturbationCoefficient, Random_Double(-0.5, 0.5) * Class->PositionPerturbationCoefficient);

				scaled += tmp;
				Coord ic((int)scaled.X, (int)scaled.Y, (int)scaled.Z);
				Coord particle_pos = ic + Lerp(PositionCoord, SpawnCoord, frac);

				ParticleClass * particle = Spawn_Held_Particle(particle_pos, particle_pos);

				particle->MovementDirection = spiral;
				particle->MovementDirection += Vector3(Random_Double(-0.5, 0.5) * Class->MovementPerturbationCoefficient, Random_Double(-0.5, 0.5) * Class->MovementPerturbationCoefficient, Random_Double(-0.5, 0.5) * Class->MovementPerturbationCoefficient);
				particle->MovementDirection = Normalize(particle->MovementDirection);

				double vp = (Random_Double(-0.5, 0.5) + velocity_accum) * (Class->VelocityPerturbationCoefficient * 0.5);
				velocity_accum = (float)std::max(std::min(vp, Class->VelocityPerturbationCoefficient), -Class->MovementPerturbationCoefficient);
				particle->Speed = velocity_accum + particle->Speed;

				i++;
			} while (i < num_particles);
		}

		if (Class->IsLaser) {
			new LaserDrawClass(PositionCoord, SpawnCoord, 0, Class->LaserColor, RGBClass(0, 0, 0), RGBClass(0, 0, 0), Class->LaserDuration, false, true, 0.5f, 0.0f);
		}

		IsMarkedForDeletion = true;
	}

	for (i = 0; i < (int)SystemParticles.size(); i++) {
		SystemParticles[i]->Behavior_AI();
	}

	for (int j = (int)SystemParticles.size() - 1; j >= 0; j--) {
		ParticleClass * particle = SystemParticles[j];
		if (particle->IsToDie) {
			Particle_Expired(*particle);
			particle->Delete_Me();
		}
	}
}


/*
 * These are the unit-step tables used to nudge a fire particle's spawn point sideways,
 * indexed by facing in the order N, NE, E, SE, S, SW, W, NW. Only Fire_AI reads them.
 */
static int _FireStepX[FACING_COUNT] = { 1,  1,  0, -1, -1, -1,  0,  1 };
static int _FireStepY[FACING_COUNT] = { 0,  1,  1,  1,  0, -1, -1, -1 };


/// <summary>
/// Handles the per-frame logic for a fire stream particle system.
/// The stream follows the firer's aim while its turret is turning, and each fresh
/// particle is launched toward a point that swings in and out along the line of fire, so
/// that the jet appears to pulse.
/// </summary>
void ParticleSystemClass::Fire_AI(void)
{
	int i;

	for (i = (int)SystemParticles.size() - 1; i >= 0; i--) {
		ParticleClass *spart = SystemParticles[i];
		spart->Behavior_AI();
		spart->Motion_AI();
	}

	for (i = (int)SystemParticles.size() - 1; i >= 0; i--) {
		ParticleClass *spart = SystemParticles[i];
		if (spart->IsToDie) {
			Particle_Expired(*spart);
			spart->Delete_Me();
		}
	}

	bool reaimed = false;
	TechnoClass *source = Dynamic_Cast<TechnoClass *>(Source);
	if (source != NULL) {
		if (source->IsActive) {
			if (source->TarCom != NULL && source->PrimaryFacing.Is_Rotating()) {
				Coord cc = source->TarCom->Center_Coord();
				Coord delta = cc - source->Get_Coord();
				int dist = (int)std::sqrt((double)delta.X * (double)delta.X + (double)delta.Y * (double)delta.Y + (double)delta.Z * (double)delta.Z);
				SpawnCoord = Move_Coord(source->Get_Coord(), source->PrimaryFacing.Current(), dist);
				Set_Coord(source->Fire_Coord(0));
				reaimed = true;
			}
		}
		if (!source->IsActive) {
			Delete_Me();
		}
	} else {
		Delete_Me();
	}

	if (!IsMarkedForDeletion && (!(Frame % Class->SpawnFrames) || (!(Frame % 3) && reaimed))) {
		int index = Frame % 500;

		Coord pos = Get_Coord();
		int dx = pos.X - SpawnCoord.X;
		int dz = pos.Z - SpawnCoord.Z;
		int dy = pos.Y - SpawnCoord.Y;
		int distsq = dx * dx + dy * dy + dz * dz;

		int divisor;
		if ((float)std::sqrt((double)distsq) < 200.0f) {
			divisor = 3;
		} else {
			divisor = 1;
		}

		int offset = (int)((double)(12 * SineTable[index]) / ((float)divisor * 3.0f));

		FacingType face = Facing_Between_Points(Get_Coord(), SpawnCoord);

		Coord spawn = Coord(SpawnCoord.X + offset * _FireStepX[face], SpawnCoord.Y + offset * _FireStepY[face], SpawnCoord.Z);

		Spawn_Held_Particle_Random(Get_Coord() + Coord(0, 0, 1), spawn, 4);
	}
}


/// <summary>
/// Handles the per-frame logic for a web particle system.
/// This routine drifts the system's particles along and, as each one expires,
/// spawns the successor particle its type calls for in its place.
/// </summary>
void ParticleSystemClass::Web_AI(void)
{
	int i;

	for (i = (int)SystemParticles.size() - 1; i >= 0; i--) {
		SystemParticles[i]->Behavior_AI();
	}

	for (i = (int)SystemParticles.size() - 1; i >= 0; i--) {
		ParticleClass *spart = SystemParticles[i];
		if (spart->IsToDie) {
			if (spart->Class->NextParticle != PARTICLE_NONE) {
				Coord coord = spart->PositionCoord;
				ParticleTypeClass *next = ParticleTypes[spart->Class->NextParticle];
				Coord ncoord = coord + spart->Class->NextParticleOffset;
				ParticleClass *npart = new ParticleClass(next, ncoord);
				if (npart != NULL) {
					SystemParticles.emplace_back(npart);
					npart->Speed = spart->Speed;
					npart->GasDrift = spart->GasDrift;
				}
			}
			Particle_Expired(*spart);
			spart->Delete_Me();
		} else {
			spart->Motion_AI();
		}
	}
}


/// <summary>
/// Handles the per-frame logic for this particle system.
/// This routine hands the system over to the update handler for whatever behavior
/// its type calls for, ages the system, and retires it once its lifetime has run
/// out and the last of its particles is gone.
/// </summary>
void ParticleSystemClass::AI(void)
{
	ChildrenThisFrame = 0;

	if (Class->BehavesLike == PSYS_BEHAVIOR_ARC) {
		Arc_AI();
	} else if (Is_Thrown()) {
		Thrown_AI();
	} else if (IsVisual) {
		Visual_AI();
	} else switch (Class->BehavesLike) {
		case PSYS_BEHAVIOR_SMOKE:
			Smoke_AI();
			break;
		case PSYS_BEHAVIOR_GAS:
			Gas_AI();
			break;
		case PSYS_BEHAVIOR_WEAKGAS:
			Gas_AI();
			break;
		case PSYS_BEHAVIOR_FIRE:
			Fire_AI();
			break;
		case PSYS_BEHAVIOR_SPARK:
			Spark_AI();
			break;
		case PSYS_BEHAVIOR_RAILGUN:
			Railgun_AI();
			break;
		case PSYS_BEHAVIOR_WEB:
			Web_AI();
			break;
	}

	// A single flash as the system first gives off particles. Sparks light their own.
	if (Class->IsLightFlash && !HasFlashed && Class->BehavesLike != PSYS_BEHAVIOR_SPARK && (Particle_Count() > 0 || Class->BehavesLike == PSYS_BEHAVIOR_ARC)) {
		HasFlashed = true;
		if (Options.DetailLevel == 2 && Class->LightSize > 0 && !Class->OneFrameLight) {
			new SpotLightClass(PositionCoord, Class->LightSize);
		}
	}

	Lifetime--;
	if (Lifetime == 0) {
		// Debris, weather and a VisualOnly spark, railgun or smoke system let its particles finish, as in Ares.
		if (Is_Thrown() || IsVisual && !Takes_Visual_Particles()) {
			IsMarkedForDeletion = true;
		} else {
			Delete_Me();
		}
	}
	if (IsActive && (IsMarkedForDeletion && Particle_Count() == 0)) {
		Limbo();
		IsActive = false;
		ObjectsToDelete.Add(this);
	}
}


/// <summary>
/// Has this particle system finished its work?
/// A system is spent once it has been marked for deletion and the last of the
/// particles it was holding has died off.
/// </summary>
/// <returns>bool; Is the particle system spent?</returns>
bool ParticleSystemClass::Is_Inactive(void) const
{
	return(IsMarkedForDeletion && Particle_Count() == 0);
}


/// <summary>
/// Determines which display layer this system is rendered in.
/// </summary>
/// <returns>Returns with the layer that this object should be drawn in.</returns>
LayerType ParticleSystemClass::In_Which_Layer(void) const
{
	return(LAYER_GROUND);
}


/// <summary>
/// Removes any reference this particle system has to the specified object.
/// This routine is called when an object is about to disappear, so that nothing
/// is left pointing at it. Losing the source object the system was attached to
/// also marks the system itself for deletion.
/// </summary>
/// <param name="target">The object that is going away.</param>
/// <param name="all">Is the object going away for good, as opposed to merely cloaking?</param>
void ParticleSystemClass::Detach(AbstractClass const * target, bool all)
{
	BASECLASS::Detach(target, all);
	std::erase(SystemParticles, (ParticleClass *)target);
	if (target == Class) {
		Class = NULL;
	}
	if (target == Target) {
		Target = NULL;
	}
	if (target == Source) {
		IsMarkedForDeletion = true;
		Source = NULL;
	}
}


/// <summary>
/// Lists the members this particle system carries.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void ParticleSystemClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	stream.Serialize(Class);
	stream.Serialize(CoordOffset);
	stream.Serialize(SystemParticles);
	stream.Serialize(SpawnCoord);
	stream.Serialize(Source);
	stream.Serialize(Target);
	stream.Serialize(SpawnFrames);
	stream.Serialize(Lifetime);
	stream.Serialize(SparkSpawnFrames);
	stream.Serialize(SparkRadius);
	stream.Serialize(IsMarkedForDeletion);
	stream.Serialize(IsRandomSparkDirection);
	stream.Serialize(IsVisual);
	stream.Serialize(HasFlashed);
	stream.Serialize(IsChild);
	stream.Serialize(HasStruck);
	stream.Serialize(MotionParticles);
	stream.Serialize(ShapeParticles);
}


/// <summary>
/// Adds this particle system's state to the running game checksum.
/// This routine is used by the multiplayer sync check to notice when two machines
/// have drifted out of step with each other.
/// </summary>
/// <param name="crc">The checksum engine to submit this object's data to.</param>
void ParticleSystemClass::Compute_CRC(CRCEngine & crc) const
{
	BASECLASS::Compute_CRC(crc);
	if (Class != NULL) {
		crc(Class->Fetch_ID());
	}
	crc(CoordOffset.X);
	crc(CoordOffset.Y);
	crc(CoordOffset.Z);
	for (int i = 0; i < (int)SystemParticles.size(); i++) {
		crc(SystemParticles[i]->Fetch_ID());
	}
	crc(SpawnCoord.X);
	crc(SpawnCoord.Y);
	crc(SpawnCoord.Z);
	if (Source != NULL) {
		crc(Source->Fetch_ID());
	}
	if (Target != NULL) {
		crc(Target->Fetch_ID());
	}
	crc(SpawnFrames);
	crc(Lifetime);
	crc(SparkSpawnFrames);
	crc(IsMarkedForDeletion);
	crc(IsRandomSparkDirection);
	crc((int)MotionParticles.size());
	crc((int)ShapeParticles.size());
}


ClassID ParticleSystemClass::Class_ID(void) const
{
	return(ClassID_ParticleSystemClass);
}


/// <summary>
/// Fetches the RTTI type of this object.
/// </summary>
/// <returns>Returns with RTTI_PARTICLESYSTEM.</returns>
RTTIType ParticleSystemClass::Fetch_RTTI(void) const
{
	return(RTTI_PARTICLESYSTEM);
}


/// <summary>
/// Fetches the type object this particle system was created from.
/// </summary>
/// <returns>Returns with a pointer to the particle system type class object.</returns>
ObjectTypeClass const * ParticleSystemClass::Class_Of(void) const
{
	return(Class);
}


static ParticleSystemTypeClass const * Child_Type(char const * name)
{
	// ParticleSystemTypeClass::From_Name would create a missing type, so this only looks.
	for (int index = 0; name[0] != '\0' && index < ParticleSystemTypes.Count(); index++) {
		if (stricmp(name, ParticleSystemTypes[index]->Name()) == 0) {
			return(ParticleSystemTypes[index]);
		}
	}
	return(NULL);
}


/// <summary>
/// Starts a particle system on behalf of one of this system's particles. A system started this
/// way starts none of its own, and each parent starts only a few per frame.
/// </summary>
void ParticleSystemClass::Spawn_Child(ParticleTypeClass const & type, char const * name, Coord const & coord)
{
	int const limit = 8;

	if (IsChild || ChildrenThisFrame >= limit) {
		return;
	}

	ParticleSystemTypeClass const * child_type = Child_Type(name);
	if (child_type == NULL || (type.SpawnChance < 1 && Random_Double(0.0, 1.0) > type.SpawnChance)) {
		return;
	}

	ChildrenThisFrame++;
	Start_System(child_type, coord);
}


ParticleSystemClass * ParticleSystemClass::Start_System(ParticleSystemTypeClass const * type, Coord const & coord)
{
	ParticleSystemClass * system = new ParticleSystemClass(type, coord, NULL, NULL);
	system->IsChild = true;

	// A gas system makes no particles of its own.
	if (type->BehavesLike == PSYS_BEHAVIOR_GAS || type->BehavesLike == PSYS_BEHAVIOR_WEAKGAS) {
		system->Spawn_Held_Particle(coord, coord);
	}
	return(system);
}


void ParticleSystemClass::Emit_Trail(char const * name, Coord const & coord)
{
	ParticleSystemTypeClass const * type = Child_Type(name);
	if (type != NULL) {
		Start_System(type, coord);
	}
}


Coord ParticleSystemClass::Flock_Center(void)
{
	if (FlockFrame != ::Frame) {
		FlockFrame = ::Frame;

		double x = 0;
		double y = 0;
		double z = 0;
		for (int index = 0; index < (int)SystemParticles.size(); index++) {
			Coord const spot = SystemParticles[index]->PositionCoord;
			x += spot.X;
			y += spot.Y;
			z += spot.Z;
		}
		for (MotionParticle const & item : MotionParticles) {
			x += (int)item.Position.X;
			y += (int)item.Position.Y;
			z += (int)item.Position.Z;
		}
		for (ShapeParticle const & item : ShapeParticles) {
			x += item.Position.X;
			y += item.Position.Y;
			z += item.Position.Z;
		}

		int const count = Particle_Count();
		FlockCenter = count > 0 ? Coord((int)(x / count), (int)(y / count), (int)(z / count)) : PositionCoord;
	}
	return(FlockCenter);
}


void ParticleSystemClass::Spawn_Impact(ParticleTypeClass const & type, Coord const & coord)
{
	CellClass const & cell = Map[coord];
	bool const water = cell.Land_Type() == LAND_WATER && !cell.IsUnderBridge;
	Spawn_Child(type, water && type.WaterImpactSystem[0] != '\0' ? type.WaterImpactSystem : type.ImpactSystem, coord);

	if (type.ImpactMark != ParticleTypeClass::MARK_NOTHING && !water && !cell.IsUnderBridge
			&& (type.SpawnChance >= 1 || Random_Double(0.0, 1.0) <= type.SpawnChance)) {
		if (type.ImpactMark == ParticleTypeClass::MARK_SCORCH) {
			SmudgeTypeClass::Scorch_The_Ground(coord);
		} else {
			SmudgeTypeClass::Crater_The_Ground(coord);
		}
	}
}


void ParticleSystemClass::Particle_Expired(ParticleClass const & particle)
{
	if (!particle.HasImpacted) {
		Spawn_Child(*particle.Class, particle.Class->DeathSystem, particle.PositionCoord);
	}
}


bool ParticleSystemClass::Has_Harmless_Children(ParticleTypeClass const & type)
{
	// A crater changes the map's ground, which a VisualOnly effect may not.
	if (type.ImpactMark == ParticleTypeClass::MARK_CRATER) {
		return(false);
	}

	for (char const * name : {type.ImpactSystem, type.WaterImpactSystem, type.DeathSystem, type.TrailSystem}) {
		ParticleSystemTypeClass const * child = Child_Type(name);
		if (child == NULL || child->HoldsWhat == PARTICLE_NONE) {
			continue;
		}

		ParticleTypeClass const & held = *ParticleTypes[child->HoldsWhat];
		if (held.Damage != 0 && held.BehavesLike != BEHAVIOR_WEAKGAS) {
			return(false);
		}
	}
	return(true);
}


Coord ParticleSystemClass::Particle_Offset(ParticleTypeClass const & type, Coord const & position)
{
	if (type.TrailSystem[0] != '\0' && ::Frame % type.TrailInterval == 0) {
		Spawn_Child(type, type.TrailSystem, position);
	}

	Coord offset = type.Is_Fluttering() ? type.Flutter_Offset() : Coord(0, 0, 0);

	// Homing particles make for the system's target, or for its firer if it has none.
	if (type.HomingSpeed > 0) {
		Coord const target = Aim_Point();
		if (target != COORD_NONE) {
			double const x = target.X - position.X;
			double const y = target.Y - position.Y;
			double const z = target.Z - position.Z;
			double const distance = std::sqrt(x * x + y * y + z * z);
			if (distance > 0) {
				double const scale = std::min((double)type.HomingSpeed, distance) / distance;
				offset = offset + Coord((int)(x * scale), (int)(y * scale), (int)(z * scale));
			}
		}
	}

	if (type.FlockSpeed > 0) {
		// A swarm circles its system; other flocks follow their own middle.
		Coord const center = Class->BehavesLike == PSYS_BEHAVIOR_SWARM ? PositionCoord : Flock_Center();
		double const x = center.X - position.X;
		double const y = center.Y - position.Y;
		double const z = center.Z - position.Z;
		double const distance = std::sqrt(x * x + y * y + z * z);
		if (distance > 0) {
			// Toward the middle from outside the spacing, and away from it from inside.
			double const step = std::clamp(distance - type.FlockSpacing, (double)-type.FlockSpeed, (double)type.FlockSpeed) / distance;
			offset = offset + Coord((int)(x * step), (int)(y * step), (int)(z * step));
		}
	}

	if (Class->VortexRadius > 0) {
		double const x = PositionCoord.X - position.X;
		double const y = PositionCoord.Y - position.Y;
		double const distance = std::sqrt(x * x + y * y);
		if (distance > 0 && distance <= Class->VortexRadius) {
			double const pull = std::min((double)Class->VortexPull, distance);
			double const swirl = Class->VortexSwirl;
			offset = offset + Coord((int)((x * pull - y * swirl) / distance), (int)((y * pull + x * swirl) / distance), 0);
		}
	}

	// Falling particles come to rest on the ground.
	if (offset.Z < 0) {
		int const clearance = position.Z - Map.Get_Height_GL(position);
		offset.Z = std::max(offset.Z, -std::max(clearance, 0));
	}
	return(offset);
}


Coord ParticleSystemClass::Emit_Offset(void) const
{
	int x = 0;
	int y = 0;
	if (Class->EmitRadius > 0) {
		x = Scen->RandomNumber(-Class->EmitRadius, Class->EmitRadius);
		y = Scen->RandomNumber(-Class->EmitRadius, Class->EmitRadius);
	}
	return(Coord(x, y, Class->EmitHeight));
}

/// <summary>
/// Adds one piece of debris or weather, as an object or as a record.
/// </summary>
void ParticleSystemClass::Throw_Particle(void)
{
	ParticleTypeClass * type = ParticleTypes[Class->HoldsWhat];
	Coord const at = PositionCoord + Emit_Offset();
	Vector3 const velocity = ParticleClass::Launch_Velocity(*type);

	if (IsVisual) {
		ShapeParticle item;
		item.Type = type;
		item.Position = at;
		item.Precise = Vector3((float)at.X, (float)at.Y, (float)at.Z);
		item.Motion = velocity;
		item.Frame = type->StartStateAI + type->Extra_State();
		item.Translucency = type->Translucency;
		item.Duration = type->MaxEC + Scen->RandomNumber(0, type->MaxEC) + type->Extra_Lifetime();
		ShapeParticles.push_back(item);
		return;
	}

	ParticleClass * particle = new ParticleClass(type, at, at, this);
	particle->PrecisePosition = Vector3((float)at.X, (float)at.Y, (float)at.Z);
	particle->MovementDirection = velocity;
	SystemParticles.push_back(particle);
}


/// <summary>
/// Debris is thrown in one burst; weather keeps falling until the system ends.
/// </summary>
void ParticleSystemClass::Thrown_AI(void)
{
	// A swarm stays with whatever it was started on.
	if (Class->BehavesLike == PSYS_BEHAVIOR_SWARM && Source != NULL && Source->As_ObjectClass() != NULL) {
		Set_Coord(Source->Center_Coord() + CoordOffset);
	}

	if (!IsMarkedForDeletion && Class->HoldsWhat != PARTICLE_NONE) {
		// Debris and orbs come in one burst; weather and swarms are kept topped up.
		if (Class->BehavesLike == PSYS_BEHAVIOR_DEBRIS || Class->BehavesLike == PSYS_BEHAVIOR_ORB) {
			for (int count = Class->ParticleCap; count > 0; count--) {
				Throw_Particle();
			}
			IsMarkedForDeletion = true;
		} else if (::Frame % std::max((int)SpawnFrames, 1) == 0) {
			for (int count = std::min(Class->EmitCount, Class->ParticleCap - Particle_Count()); count > 0; count--) {
				Throw_Particle();
			}
		}
	}

	for (int index = (int)SystemParticles.size() - 1; index >= 0; index--) {
		ParticleClass * particle = SystemParticles[index];
		particle->Behavior_AI();
		if (particle->IsToDie) {
			Particle_Expired(*particle);
			particle->Delete_Me();
		}
	}

	for (ShapeParticle & item : ShapeParticles) {
		ParticleTypeClass const & type = *item.Type;
		bool const struck = ParticleClass::Fly(type, item.Precise, item.Motion, item.Bounces);
		item.Position = Coord((int)item.Precise.X, (int)item.Precise.Y, (int)item.Precise.Z);
		item.Frame = ParticleClass::Next_State(type, item.Frame, item.Duration);

		bool arrived = false;
		if (!struck) {
			Coord const offset = Particle_Offset(type, item.Position);
			item.Precise += Vector3((float)offset.X, (float)offset.Y, (float)offset.Z);
			item.Position = item.Position + offset;
			arrived = Has_Arrived(type, item.Position);
		}
		if (struck || arrived) {
			item.IsExpired = true;
			item.HasImpacted = true;
			Spawn_Impact(type, item.Position);
		}

		if (--item.Duration <= 0) {
			item.IsExpired = true;
		}
	}
	Remove_Expired_Particles();
}

bool ParticleSystemClass::Is_Thrown(void) const
{
	return(Class->BehavesLike == PSYS_BEHAVIOR_DEBRIS || Class->BehavesLike == PSYS_BEHAVIOR_WEATHER
			|| Class->BehavesLike == PSYS_BEHAVIOR_ORB || Class->BehavesLike == PSYS_BEHAVIOR_SWARM);
}

Coord ParticleSystemClass::Aim_Point(void) const
{
	if (SpawnCoord != COORD_NONE) {
		return(SpawnCoord);
	}
	if (Target != NULL) {
		return(Target->Center_Coord());
	}
	return(Source != NULL ? Source->Center_Coord() : COORD_NONE);
}


bool ParticleSystemClass::Has_Arrived(ParticleTypeClass const & type, Coord const & position) const
{
	Coord const target = Aim_Point();
	if (type.BehavesLike != BEHAVIOR_ORB || target == COORD_NONE) {
		return(false);
	}

	// Aimed back at where it started, an orb would arrive as it appeared, so it circles instead.
	if ((target - PositionCoord).Length() <= 128) {
		return(false);
	}
	return((target - position).Length() <= std::max(type.HomingSpeed, 16));
}


/// <summary>
/// An arc has no particles. If it holds a particle that does damage, that damage lands once on
/// the aim point; the arc itself lasts for the system's lifetime.
/// </summary>
void ParticleSystemClass::Arc_AI(void)
{
	if (HasStruck) {
		return;
	}
	HasStruck = true;

	if (Lifetime <= 0) {
		Lifetime = 8;
	}

	Coord const target = Aim_Point();
	if (target != COORD_NONE && Class->HoldsWhat != PARTICLE_NONE) {
		ParticleTypeClass const & held = *ParticleTypes[Class->HoldsWhat];
		if (held.Damage > 0 && held.Warhead != NULL) {
			Explosion_Damage(target, held.Damage, NULL, held.Warhead);
		}
	}
}

