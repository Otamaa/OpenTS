/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The particle handling of systems marked VisualOnly. It follows the Ares replacements for spark,
// railgun and smoke systems, which keep plain records in place of ParticleClass objects.
// Gas and fire records follow the rules ParticleClass uses for those particles.

#include "always.h"

#include "partsys.h"
#include "_alpha.h"
#include "_convert.h"
#include "_map.h"
#include "_rect.h"
#include "_rules.h"
#include "_surface.h"
#include "_tactica.h"
#include "_zbuffer.h"
#include "abuffer.h"
#include "building.h"
#include "ccrand.h"
#include "cell.h"
#include "convert.h"
#include "detmath.h"
#include "draw.h"
#include "dsurface.h"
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
#include "rgb.h"
#include "rules.h"
#include "scenario.h"
#include "sun.h"
#include "surface.h"
#include "tactical.h"
#include "vector.h"
#include "voxel.h"
#include "wave.h"
#include "zbuffer.h"

#include "draw.hh"
#include "shapecensus.h"
#include "staticcompare.h"

#include <algorithm>
#include <cmath>


static int Pick(int minval, int maxval)
{
	return(maxval > minval ? Scen->RandomNumber(minval, maxval) : minval);
}


static RGBClass Start_Color(ParticleTypeClass const & type)
{
	if (type.ColorList.Count() == 0) {
		return(RGBClass(0, 0, 0));
	}

	RGBClass const & first = type.StartColor1;
	RGBClass const & second = type.StartColor2;
	bool const has_first = first.Get_Red() || first.Get_Green() || first.Get_Blue();
	bool const has_second = second.Get_Red() || second.Get_Green() || second.Get_Blue();
	if (has_first && has_second) {
		return(RGBClass().Lerp(first, second, Random_Double(0.0, 1.0)));
	}
	return(type.ColorList[0]);
}


static bool Is_Harmless(ParticleTypeClass const & type, ParticleBehaviorType behavior)
{
	return(type.BehavesLike == behavior && type.Damage == 0);
}


/// <summary>
/// Can this system's particles be plain records? It must hold a harmless particle of its own
/// kind, and so must every particle a smoke particle turns into.
/// </summary>
bool ParticleSystemClass::Can_Be_Visual(void) const
{
	if (!Class->IsVisualOnly || Class->HoldsWhat == PARTICLE_NONE) {
		return(false);
	}

	ParticleTypeClass const * held = ParticleTypes[Class->HoldsWhat];
	if (!Chain_Has_Harmless_Children(held)) {
		return(false);
	}

	switch (Class->BehavesLike) {
		case PSYS_BEHAVIOR_SPARK:
			return(Is_Harmless(*held, BEHAVIOR_SPARK));

		case PSYS_BEHAVIOR_RAILGUN:
			return(Is_Harmless(*held, BEHAVIOR_RAILGUN));

		case PSYS_BEHAVIOR_SMOKE:
			// The count bounds a chain of particles that leads back to itself.
			for (int step = 0; step < ParticleTypes.Count(); step++) {
				if (!Is_Harmless(*held, BEHAVIOR_SMOKE)) {
					return(false);
				}
				if (held->NextParticle == PARTICLE_NONE) {
					break;
				}
				held = ParticleTypes[held->NextParticle];
			}
			return(true);

		case PSYS_BEHAVIOR_DEBRIS:
			return(Is_Harmless(*held, BEHAVIOR_DEBRIS));

		case PSYS_BEHAVIOR_WEATHER:
			return(Is_Harmless(*held, BEHAVIOR_WEATHER));

		case PSYS_BEHAVIOR_ORB:
			return(Is_Harmless(*held, BEHAVIOR_ORB));

		case PSYS_BEHAVIOR_SWARM:
			return(Is_Harmless(*held, BEHAVIOR_SWARM));

		case PSYS_BEHAVIOR_FIRE:
			// Fire never turns into another particle.
			return(Is_Harmless(*held, BEHAVIOR_FIRE));

		case PSYS_BEHAVIOR_GAS:
		case PSYS_BEHAVIOR_WEAKGAS:
			for (int step = 0; step < ParticleTypes.Count(); step++) {
				// Weak gas does no harm whatever its Damage says.
				if (held->BehavesLike != BEHAVIOR_WEAKGAS && !Is_Harmless(*held, BEHAVIOR_GAS)) {
					return(false);
				}
				if (held->NextParticle == PARTICLE_NONE) {
					break;
				}
				held = ParticleTypes[held->NextParticle];
			}
			return(true);

		default:
			return(false);
	}
}


bool ParticleSystemClass::Chain_Has_Harmless_Children(ParticleTypeClass const * type)
{
	// The count bounds a chain of particles that leads back to itself.
	for (int step = 0; step < ParticleTypes.Count(); step++) {
		if (!Has_Harmless_Children(*type)) {
			return(false);
		}
		if (type->NextParticle == PARTICLE_NONE) {
			break;
		}
		type = ParticleTypes[type->NextParticle];
	}
	return(true);
}


bool ParticleSystemClass::Takes_Visual_Particles(void) const
{
	return(Class->BehavesLike == PSYS_BEHAVIOR_FIRE || Class->BehavesLike == PSYS_BEHAVIOR_GAS || Class->BehavesLike == PSYS_BEHAVIOR_WEAKGAS);
}


/// <summary>
/// Makes a gas or fire record as the ParticleClass constructor would make the object.
/// </summary>
ShapeParticle ParticleSystemClass::Make_Visual_Particle(ParticleTypeClass * type, Coord const & origin, Coord const & target) const
{
	ShapeParticle item;
	item.Type = type;
	item.Position = origin;
	item.Position.Z = std::max(item.Position.Z, Map.Get_Height_GL(origin));
	item.Origin = origin;
	item.Target = target;
	item.Speed = (float)type->Velocity + type->Extra_Speed();
	item.Frame = type->StartStateAI + type->Extra_State();
	item.Translucency = type->Translucency;
	item.Advance = type->StateAIAdvance;
	item.Duration = type->MaxEC + (type->MaxEC > 0 ? abs((int)Scen->RandomNumber) % type->MaxEC : 0) + type->Extra_Lifetime();
	item.Order = Fetch_ID() + (int)ShapeParticles.size() + 1;

	Vector3 direction((float)(target.X - origin.X), (float)(target.Y - origin.Y), (float)(target.Z - origin.Z));
	if (direction.Length() != 0) {
		direction = Normalize(direction);
	}
	item.Direction = direction;

	// A normalized animation is paced to finish as the particle reaches its target.
	if (type->IsNormalized) {
		float const speed_x = std::fabs(direction.X * item.Speed);
		float const speed_y = std::fabs(direction.Y * item.Speed);
		float time = 9999.0f;
		if (speed_x > 1e-6) {
			time = abs(origin.X - target.X) / speed_x;
		}
		if (speed_y > 1e-6) {
			time = std::min(time, abs(origin.Y - target.Y) / speed_y);
		}
		item.Advance = (int)(time / (type->FinalDamageState + 1) + 1.0);
	}
	return(item);
}


void ParticleSystemClass::Add_Visual_Particle(Coord const & origin, Coord const & target, int shuffle)
{
	ShapeParticle const item = Make_Visual_Particle(ParticleTypes[Class->HoldsWhat], origin, target);

	// A shuffled particle goes somewhere among the newest, so the draw order of a stream varies.
	int const range = std::min((int)ShapeParticles.size() + 1, shuffle);
	int const back = range > 1 ? abs((int)Scen->RandomNumber) % range : 0;
	ShapeParticles.insert(ShapeParticles.end() - back, item);
}


void ParticleSystemClass::Set_Newest_Drift(Coord const & drift)
{
	if (!ShapeParticles.empty()) {
		ShapeParticles.back().Drift = drift;
	}
}


static void Slide_On_Slope(ShapeParticle & item, Coord const & coord, float fall)
{
	Matrix3D slope = Get_Slope_Matrix(TacticalMap->Get_Cell_Ramp(coord));
	Matrix3D inverse = Matrix3D::Orthogonal_Inverse(slope);
	Vector3 vector(item.SlideX, -item.SlideY, fall);
	vector = inverse.Rotate_Vector(vector);
	vector.Z = -vector.Z;
	vector = slope.Rotate_Vector(vector);
	item.SlideX = vector.X;
	item.SlideY = -vector.Y;
}


/// <summary>
/// Ages the gas, drifts it with the wind and lets it settle to the ground.
/// </summary>
void ParticleSystemClass::Visual_Gas_AI(void)
{
	// Successors are added past this count, so they first move on the next frame.
	for (int index = (int)ShapeParticles.size() - 1; index >= 0; index--) {
		ShapeParticle & item = ShapeParticles[index];
		ParticleTypeClass const & type = *item.Type;

		if ((::Frame & 1) == 0) {
			if ((abs((int)Scen->RandomNumber) & 7) == 0) {
				bool const along_x = (abs((int)Scen->RandomNumber) & 1) == 0;
				int const delta = abs((int)Scen->RandomNumber) % 3 - 1;
				if (along_x) {
					item.Drift.X = std::clamp(item.Drift.X + delta, -type.MaxDriftSpeed, type.MaxDriftSpeed);
				} else {
					item.Drift.Y = std::clamp(item.Drift.Y + delta, -type.MaxDriftSpeed, type.MaxDriftSpeed);
				}
			}

			item.SlideX = 0;
			item.SlideY = 0;
			float const fall = -2.0f - (float)Rule->Gravity;
			Coord const old = item.Position;
			Coord const next = old + Coord(0, 0, (int)fall);
			int const height = Map.Get_Height_GL(next);
			CellClass & cell = Map[next];
			bool hit = height > next.Z;

			if (cell.IsUnderBridge || Map[old].IsUnderBridge) {
				int const bridge = height + BRIDGE_LEPTON_HEIGHT;
				hit |= (next.Z >= bridge) != (old.Z >= bridge);
			} else if (next.Z >= height && next.Z - 150 < height) {
				BuildingClass * building = cell.Cell_Building();
				if (building != NULL) {
					hit |= !(building->Class->IsLaserFence && building->LaserFenceFrame >= 8) && !building->Considered_Vehicle();
				} else {
					hit |= cell.Has_Wall_Or_Gate();
				}
			}
			if (hit) {
				Slide_On_Slope(item, next, fall);
			}

			if (old.Z - Map.Get_Height_GL(old) > 5) {
				item.Drift.Z = std::max(-5, item.Drift.Z - 1);
			} else {
				item.Drift.Z = std::max(item.Drift.Z, 0);
			}
		}

		int const advance = std::max(type.StateAIAdvance + (item.Order & 1), 1);
		if ((type.MaxEC - item.Duration + item.Order) % advance == 0) {
			item.Frame++;
		}
		if (item.Frame == type.EndStateAI) {
			if (type.DeleteOnStateLimit) {
				item.IsExpired = true;
			} else {
				item.Frame = 0;
			}
		}
		if (--item.Duration == 0) {
			item.IsExpired = true;
		}

		if (item.IsExpired) {
			if (type.NextParticle != PARTICLE_NONE) {
				Coord const position = item.Position;
				Coord const drift = item.Drift;
				ShapeParticle next = Make_Visual_Particle(ParticleTypes[type.NextParticle], position + type.NextParticleOffset, COORD_NONE);
				next.Drift = drift;
				// This may move the vector, so nothing may use `item` afterward.
				ShapeParticles.push_back(next);
			}
			continue;
		}

		// Gas particle objects move by the rules ParticleClass calls smoke motion.
		Coord coord = item.Position;
		if (type.WindEffect > 0 && ::Frame % std::max(10 / type.WindEffect, 1) == 0) {
			coord.X += ParticleClass::SmokeWindX[Rule->WindDirection];
			coord.Y += ParticleClass::SmokeWindY[Rule->WindDirection];
		}
		if (::Frame % 2 != 0) {
			coord.X += (int)item.SlideX;
			coord.Y += (int)item.SlideY;
			int const floor = Map.Get_Height_GL(coord) + 5;
			if (coord.Z > floor) {
				coord.Z -= std::min(coord.Z - floor, 2);
			}
			coord = coord + item.Drift;
			coord.Z = std::max(coord.Z, Map.Get_Height_GL(coord) + 5);
		}
		coord = coord + Particle_Offset(type, coord);
		item.Position = coord;
	}

	Remove_Expired_Particles();
}


/// <summary>
/// Drives the fire forward, ending it when it slows to a stop or meets rising ground.
/// </summary>
void ParticleSystemClass::Visual_Fire_AI(void)
{
	for (int index = (int)ShapeParticles.size() - 1; index >= 0; index--) {
		ShapeParticle & item = ShapeParticles[index];
		ParticleTypeClass const & type = *item.Type;
		Coord delta(0, 0, 0);

		if (item.Speed > 0) {
			double const sway = (double)(((Scen->RandomNumber % 10) - 5) / 50.0) + 1.0;
			Vector3 const motion = sway * item.Direction;
			delta = Coord((int)(motion.X * item.Speed), (int)(motion.Y * item.Speed), (int)(motion.Z * item.Speed));

			bool finished = false;
			if (item.Frame < type.EndStateAI) {
				int const advance = std::max(item.Advance + (item.Order & 1), 1);
				if ((type.MaxEC - item.Duration + item.Order) % advance == 0) {
					item.Frame++;
					if (item.Frame == type.Translucent25State) {
						item.Translucency = 25;
					}
					if (item.Frame == type.Translucent50State) {
						item.Translucency = 50;
					}
				}
				finished = item.Frame == type.EndStateAI && type.DeleteOnStateLimit;
			}

			if (finished) {
				item.IsExpired = true;
			} else {
				item.Speed -= type.Deacc;
			}
		} else {
			item.Speed = 0;
			item.IsExpired = true;
		}

		if (--item.Duration == 0) {
			item.IsExpired = true;
		}

		if (item.Speed > 0) {
			Coord const moved = item.Position + delta;
			if (Map.Get_Height_GL(moved) > Map.Get_Height_GL(item.Position)) {
				item.IsExpired = true;
				item.HasImpacted = true;
				Spawn_Impact(type, moved);
			}
			item.Position = moved + Particle_Offset(type, moved);
		}
	}

	Remove_Expired_Particles();
}


int ParticleSystemClass::Particle_Count(void) const
{
	return(SystemParticles.size() + (int)(MotionParticles.size() + ShapeParticles.size()));
}


void ParticleSystemClass::Visual_AI(void)
{
	switch (Class->BehavesLike) {
		case PSYS_BEHAVIOR_SPARK:
			Visual_Spark_AI();
			break;

		case PSYS_BEHAVIOR_RAILGUN:
			Visual_Railgun_AI();
			break;

		case PSYS_BEHAVIOR_SMOKE:
			Visual_Smoke_AI();
			break;

		// The object routines still run: they aim and feed the fire, and look after any
		// particle objects other code put in a gas system.
		case PSYS_BEHAVIOR_FIRE:
			Visual_Fire_AI();
			Fire_AI();
			break;

		case PSYS_BEHAVIOR_GAS:
		case PSYS_BEHAVIOR_WEAKGAS:
			Visual_Gas_AI();
			Gas_AI();
			break;

		default:
			break;
	}
}


void ParticleSystemClass::Remove_Expired_Particles(void)
{
	for (MotionParticle const & item : MotionParticles) {
		if (item.IsExpired && !item.HasImpacted) {
			ParticleTypeClass const & type = *ParticleTypes[Class->HoldsWhat];
			Spawn_Child(type, type.DeathSystem, Coord((int)item.Position.X, (int)item.Position.Y, (int)item.Position.Z));
		}
	}
	for (ShapeParticle const & item : ShapeParticles) {
		if (item.IsExpired && !item.HasImpacted) {
			Spawn_Child(*item.Type, item.Type->DeathSystem, item.Position);
		}
	}

	std::erase_if(MotionParticles, [](MotionParticle const & item) {return(item.IsExpired);});
	std::erase_if(ShapeParticles, [](ShapeParticle const & item) {return(item.IsExpired);});
}


void ParticleSystemClass::Age_Particle_Colors(void)
{
	ParticleTypeClass const & held = *ParticleTypes[Class->HoldsWhat];
	int const last = held.ColorList.Count() - 2;
	if (last < 0) {
		return;
	}

	for (MotionParticle & item : MotionParticles) {
		double const factor = Random_Double(0.0, 1.0) * 0.05 + held.ColorSpeed + item.ColorFactor;
		if (factor <= 1.0) {
			item.ColorFactor = (float)factor;
		} else if (item.ColorIndex < last) {
			item.ColorIndex++;
			item.ColorFactor = 0;
		} else {
			item.ColorFactor = 1;
		}
	}
}


/// <summary>
/// Flies the sparks, ending those that strike the ground, a bridge, a wall or a building.
/// </summary>
void ParticleSystemClass::Move_Sparks(void)
{
	float const gravity = (float)Rule->Gravity;
	ParticleTypeClass const & held = *ParticleTypes[Class->HoldsWhat];

	auto const strike = [&](MotionParticle & item, Coord const & where) {
		item.IsExpired = true;
		item.HasImpacted = true;
		Spawn_Impact(held, where);
	};

	for (MotionParticle & item : MotionParticles) {
		if (--item.Duration <= 0) {
			item.IsExpired = true;
			continue;
		}

		item.Velocity.Z -= gravity;

		Coord const old((int)item.Position.X, (int)item.Position.Y, (int)item.Position.Z);
		item.Position.X += item.Velocity.X;
		item.Position.Y += item.Velocity.Y;
		// Gravity counts twice toward height, as it does in Ares.
		item.Position.Z += item.Velocity.Z - gravity;

		Coord const offset = Particle_Offset(held, Coord((int)item.Position.X, (int)item.Position.Y, (int)item.Position.Z));
		item.Position.X += offset.X;
		item.Position.Y += offset.Y;
		item.Position.Z += offset.Z;

		Coord const coord((int)item.Position.X, (int)item.Position.Y, (int)item.Position.Z);
		CellClass & cell = Map[coord];
		int const height = Map.Get_Height_GL(coord);

		if (coord.Z < height) {
			if (held.Try_Bounce(item.Bounces, item.Velocity.X, item.Velocity.Y, item.Velocity.Z)) {
				item.Position.Z = (float)height;
				continue;
			}
			strike(item, coord);
			continue;
		}

		if (cell.IsUnderBridge || Map[old].IsUnderBridge) {
			int const bridge = height + BRIDGE_LEPTON_HEIGHT;
			if ((coord.Z >= bridge) != (old.Z >= bridge)) {
				strike(item, coord);
				continue;
			}
		}

		if (coord.Z - 150 < height) {
			BuildingClass * building = cell.Cell_Building();
			if (building == NULL) {
				if (cell.Has_Wall_Or_Gate()) {
					strike(item, coord);
				}
			} else if (!(building->Class->IsLaserFence && building->LaserFenceFrame >= 8) && !building->Considered_Vehicle()) {
				strike(item, coord);
			}
		}
	}
}


void ParticleSystemClass::Visual_Spark_AI(void)
{
	if (SparkSpawnFrames > 0) {
		bool const first = SparkSpawnFrames == Class->SparkSpawnFrames;
		SparkSpawnFrames--;
		if (SparkSpawnFrames <= 0) {
			IsMarkedForDeletion = true;
		}

		double const chance = Random_Double(0.0, 1.0);
		if (chance < 0.3) {
			SparkRadius = std::max(17, SparkRadius - 3);
		} else if (chance < 0.6) {
			SparkRadius = std::min(41, SparkRadius + 3);
		}

		if (SparkSpawnFrames == 0 || Class->SpawnSparkPercentage > Random_Double(0.0, 1.0)) {
			ParticleTypeClass const & held = *ParticleTypes[Class->HoldsWhat];
			int const half = std::max(Class->ParticleCap, 0) / 2;
			int const count = half + Pick(0, half);

			// A system told to use a random direction leans its burst one way instead.
			Vector3 bias(Class->SpawnDirection.X, Class->SpawnDirection.Y, Class->SpawnDirection.Z);
			if (IsRandomSparkDirection) {
				bias.X = (float)Pick(0, held.XVelocity);
				bias.Y = (float)Pick(0, held.YVelocity);
				bias.Z = (float)Pick(0, held.ZVelocityRange);
			}

			MotionParticles.reserve(MotionParticles.size() + count);
			for (int index = 0; index < count; index++) {
				Vector3 velocity;
				velocity.X = (float)Pick(0, held.XVelocity);
				velocity.Y = (float)Pick(0, held.YVelocity);
				velocity.Z = (float)(held.MinZVelocity + Pick(0, held.ZVelocityRange));
				float const speed = (float)velocity.Length();

				Vector3 direction(bias.X + velocity.X, bias.Y + velocity.Y, bias.Z + velocity.Z);
				if (direction.Length() != 0) {
					direction = Normalize(direction);
				}

				MotionParticle item;
				Coord const at = PositionCoord + Emit_Offset();
				item.Position = Vector3((float)at.X, (float)at.Y, (float)at.Z);
				item.Velocity = speed * direction;
				item.Duration = held.MaxEC + Pick(0, held.MaxEC) + held.Extra_Lifetime();
				item.Color = Start_Color(held);
				MotionParticles.push_back(item);
			}

			if (Options.DetailLevel == 2 && first && Class->LightSize > 0 && !Class->OneFrameLight) {
				new SpotLightClass(PositionCoord, Class->LightSize);
			}
		}
	}

	Move_Sparks();
	Remove_Expired_Particles();
	Age_Particle_Colors();
}


void ParticleSystemClass::Visual_Railgun_AI(void)
{
	if (!IsMarkedForDeletion && MotionParticles.empty()) {
		ParticleTypeClass const & held = *ParticleTypes[Class->HoldsWhat];
		Coord const origin = Get_Coord();
		double const dx = SpawnCoord.X - origin.X;
		double const dy = SpawnCoord.Y - origin.Y;
		double const dz = SpawnCoord.Z - origin.Z;
		double const flat = std::sqrt(dx * dx + dy * dy);
		double const distance = std::sqrt(flat * flat + dz * dz);
		int const count = (int)(distance * Class->ParticlesPerCoord);

		if (count > 0) {
			float const elevation = (float)DetMath::asin(std::clamp(dz / distance, -1.0, 1.0));
			float azimuth = flat > 0 ? (float)DetMath::acos(std::clamp(dx / flat, -1.0, 1.0)) : 0.0f;
			if (dy < 0) {
				azimuth = -azimuth;
			}

			Matrix3D matrix;
			matrix.Make_Identity();
			matrix.Rotate_Z(azimuth);
			matrix.Rotate_X(elevation);

			MotionParticles.reserve(count);
			double drift = 0;

			for (int index = 0; index < count; index++) {
				float const progress = (float)index / count;
				double const angle = distance * progress * Class->SpiralDeltaPerCoord;
				Vector3 spiral(0.0f, (float)DetMath::cos(angle), (float)DetMath::sin(angle));
				spiral = matrix * spiral;

				Coord const along = Lerp(PositionCoord, SpawnCoord, progress);
				double const radius = Class->SpiralRadius;
				double const scatter = Class->PositionPerturbationCoefficient;
				double const wander = Class->MovementPerturbationCoefficient;

				MotionParticle item;
				item.Position.X = (float)(along.X + spiral.X * radius + Random_Double(-0.5, 0.5) * scatter);
				item.Position.Y = (float)(along.Y + spiral.Y * radius + Random_Double(-0.5, 0.5) * scatter);
				item.Position.Z = (float)(along.Z + spiral.Z * radius + Random_Double(-0.5, 0.5) * scatter);

				item.Velocity.X = (float)(spiral.X + Random_Double(-0.5, 0.5) * wander);
				item.Velocity.Y = (float)(spiral.Y + Random_Double(-0.5, 0.5) * wander);
				item.Velocity.Z = (float)(spiral.Z + Random_Double(-0.5, 0.5) * wander);
				if (item.Velocity.Length() != 0) {
					item.Velocity = Normalize(item.Velocity);
				}

				drift = 0.5 * ((Random_Double(-0.5, 0.5) + drift) * Class->VelocityPerturbationCoefficient);
				drift = std::max(std::min(drift, Class->VelocityPerturbationCoefficient), -wander);

				item.Speed = (float)(held.Velocity + held.Extra_Speed() + drift);
				item.Duration = held.MaxEC + Pick(0, 9) + held.Extra_Lifetime();
				item.Color = Start_Color(held);
				MotionParticles.push_back(item);
			}
		}

		if (Class->IsLaser) {
			new LaserDrawClass(PositionCoord, SpawnCoord, 0, Class->LaserColor, RGBClass(0, 0, 0), RGBClass(0, 0, 0), Class->LaserDuration, false, true, 0.5f, 0.0f);
		}
		IsMarkedForDeletion = true;
	}

	for (MotionParticle & item : MotionParticles) {
		float const speed = item.Speed;
		item.Speed = (float)(Random_Double(-0.5, 0.5) * 0.1 + speed);
		item.Position.X += item.Velocity.X * speed;
		item.Position.Y += item.Velocity.Y * speed;
		item.Position.Z += item.Velocity.Z * speed;
		ParticleTypeClass const & held = *ParticleTypes[Class->HoldsWhat];
		Coord const offset = Particle_Offset(held, Coord((int)item.Position.X, (int)item.Position.Y, (int)item.Position.Z));
		item.Position.X += offset.X;
		item.Position.Y += offset.Y;
		item.Position.Z += offset.Z;
		if (--item.Duration <= 0) {
			item.IsExpired = true;
		}
	}

	Remove_Expired_Particles();
	Age_Particle_Colors();
}


/// <summary>
/// Drifts, animates and expires the smoke.
/// </summary>
void ParticleSystemClass::Move_Smoke(void)
{
	// The random wander happens on alternate frames; everything else on every frame.
	if (::Frame & 1) {
		for (ShapeParticle & item : ShapeParticles) {
			if (Pick(0, 3) != 0) {
				continue;
			}
			int const delta = Pick(-1, 1);
			if (Pick(0, 1) != 0) {
				item.VelocityX = std::clamp(item.VelocityX + delta, -item.Type->MaxDriftSpeed, item.Type->MaxDriftSpeed);
			} else {
				item.VelocityY = std::clamp(item.VelocityY + delta, -item.Type->MaxDriftSpeed, item.Type->MaxDriftSpeed);
			}
		}
	}

	for (ShapeParticle & item : ShapeParticles) {
		ParticleTypeClass const & type = *item.Type;
		Coord const old = item.Position;

		if (item.Frame < type.EndStateAI) {
			int const advance = std::max(type.StateAIAdvance + item.Order % 2, 1);
			if ((type.MaxEC - item.Duration + item.Order) % advance == 0) {
				item.Frame++;
				if (item.Frame + 1 >= type.EndStateAI && type.DeleteOnStateLimit) {
					item.IsExpired = true;
				}
			}
		}

		if (item.VelocityZ > 3.0f) {
			item.VelocityZ -= type.Deacc;
		}
		if (--item.Duration <= 0) {
			item.IsExpired = true;
		}

		item.Position.X += item.VelocityX;
		item.Position.Y += item.VelocityY;
		item.Position.Z += (int)item.VelocityZ;

		if (type.WindEffect > 0 && ::Frame % std::max(10 / type.WindEffect, 1) == 0) {
			item.Position.X += ParticleClass::SmokeWindX[Rule->WindDirection];
			item.Position.Y += ParticleClass::SmokeWindY[Rule->WindDirection];
		}

		item.Position = item.Position + Particle_Offset(type, item.Position);

		if (Map[old].IsUnderBridge) {
			int const bridge = Map.Get_Height_GL(old) + BRIDGE_LEPTON_HEIGHT;
			if (old.Z < bridge && item.Position.Z >= bridge - 260) {
				item.IsExpired = true;
			}
		}
	}
}


void ParticleSystemClass::Visual_Smoke_AI(void)
{
	if (Source != NULL && Source->As_ObjectClass() != NULL && Source->What_Am_I() != RTTI_BUILDING) {
		Set_Coord(Source->Center_Coord() + CoordOffset);
	}

	Move_Smoke();

	// Each expiring particle leaves a mirrored pair of its successor behind.
	for (std::size_t index = ShapeParticles.size(); index > 0; index--) {
		// A copy, since adding to the vector may move it.
		ShapeParticle const parent = ShapeParticles[index - 1];
		if (!parent.IsExpired || parent.Type->NextParticle == PARTICLE_NONE) {
			continue;
		}

		ParticleTypeClass * next = ParticleTypes[parent.Type->NextParticle];
		int const spread = parent.Type->Radius >> 3;
		int const x = spread + Pick(0, spread);
		int const y = spread + Pick(0, spread);

		ShapeParticle item;
		item.Type = next;
		item.VelocityZ = parent.VelocityZ;
		item.Frame = next->StartStateAI + next->Extra_State();
		item.Duration = next->MaxEC + Pick(0, next->MaxEC) + next->Extra_Lifetime();
		item.Translucency = parent.Translucency + (Pick(0, 5) != 0 ? 25 : 0);

		for (int side = 1; side >= -1; side -= 2) {
			item.Position = parent.Position + Coord(x * side, y * side, 0);
			item.Order = parent.Order + (int)ShapeParticles.size() + 1;
			ShapeParticles.push_back(item);
		}
	}

	Remove_Expired_Particles();

	FootClass const * foot = Source != NULL ? Source->As_FootClass() : NULL;
	int const interval = std::max((int)SpawnFrames, 1);

	if (!IsMarkedForDeletion && IsActive && ::Frame % interval == 0 && (foot == NULL || foot->CurrentTube < 0)) {
		ParticleTypeClass * held = ParticleTypes[Class->HoldsWhat];
		int const range = Class->SpawnRadius + 1;
		int const x = Pick(-range, range);
		int const y = Pick(-range, range);

		ShapeParticle item;
		item.Type = held;
		item.Position = Get_Coord() + Coord(x, y, 10) + Emit_Offset();
		item.Position.Z = std::max(item.Position.Z, Map.Get_Height_GL(item.Position));
		item.Translucency = held->Translucency;
		if (SpawnFrames > Class->SpawnTranslucencyCutoff) {
			item.Translucency += 25;
		}
		item.VelocityZ = (float)std::max(held->Velocity + held->Extra_Speed() - (SpawnFrames - Class->SpawnFrames) * 0.35, 2.0);
		item.Order = Fetch_ID() + (int)ShapeParticles.size() + 1;
		item.Duration = held->MaxEC + Pick(0, held->MaxEC) + held->Extra_Lifetime();
		item.Frame = held->StartStateAI + held->Extra_State();
		ShapeParticles.push_back(item);
	}

	SpawnFrames += Class->Slowdown;
	if (SpawnFrames > Class->SpawnCutoff) {
		IsMarkedForDeletion = true;
	}
}


static bool Is_Hidden_By_Fog(Coord const & coord)
{
	return(!Debug_Map && MainWindow != 0 && Scen->Special.IsFogOfWar && Map.Is_Fogged(coord));
}


void ParticleSystemClass::Draw_Visual_Particles(Rect const & cliprect) const
{
	ShapeSourceScopeClass const shapesource(SHAPE_SOURCE_PARTICLE);

	ParticleTypeClass const * held = ParticleTypes[Class->HoldsWhat];

	// Low detail leaves out sparks and smoke, as it does for particle objects.
	if (Options.DetailLevel == 0 && (Class->BehavesLike == PSYS_BEHAVIOR_SPARK || Class->BehavesLike == PSYS_BEHAVIOR_SMOKE)) {
		return;
	}

	int const colors = held->ColorList.Count();

	for (MotionParticle const & item : MotionParticles) {
		Coord const coord((int)item.Position.X, (int)item.Position.Y, (int)item.Position.Z);
		if (Is_Hidden_By_Fog(coord)) {
			continue;
		}

		Point2D pixel;
		TacticalMap->Coord_To_Pixel(coord, pixel);
		pixel.Y += TacticalRect.Y;
		if (!cliprect.Is_Point_Within(pixel)) {
			continue;
		}

		Point2D const alpha_point = pixel - Point2D(0, AlphaBuffer->Get_Bounds().Y);
		int const alpha = *AlphaBuffer->Get_Buffer_Offset(alpha_point);
		if (alpha == 0) {
			continue;
		}

		Point2D const depth_point = pixel - Point2D(0, DepthBuffer->Get_Bounds().Y);
		int const zdepth = (unsigned short)(DepthBuffer->Get_Bounds().Y + DepthBuffer->Get_Scroll_Delta(pixel.Y)) - TacticalMap->Z_Lepton_To_Pixel(coord.Z) - 50;
		if (zdepth >= *DepthBuffer->Get_Buffer_Offset(depth_point)) {
			Static_Compare_Pixel(*LogicalSurface, pixel.X, pixel.Y, zdepth, *DepthBuffer->Get_Buffer_Offset(depth_point), alpha, -1);
			continue;
		}

		RGBClass from = item.Color;
		RGBClass to = item.Color;
		if (colors >= 2) {
			if (item.ColorIndex != 0) {
				from = held->ColorList[item.ColorIndex];
			}
			to = held->ColorList[item.ColorIndex + 1];
		}

		float const factor = item.ColorFactor;
		int red = (int)(from.Get_Red() * (1.0 - factor) + to.Get_Red() * factor);
		int green = (int)(from.Get_Green() * (1.0 - factor) + to.Get_Green() * factor);
		int blue = (int)(from.Get_Blue() * (1.0 - factor) + to.Get_Blue() * factor);
		if (alpha < 127) {
			red = (red * alpha) >> 7;
			green = (green * alpha) >> 7;
			blue = (blue * alpha) >> 7;
		}
		Static_Compare_Pixel(*LogicalSurface, pixel.X, pixel.Y, zdepth, *DepthBuffer->Get_Buffer_Offset(depth_point), alpha,
							 (unsigned short)DSurface::Build_Hicolor_Pixel(red, green, blue));
		LogicalSurface->Put_Pixel(pixel, (unsigned short)DSurface::Build_Hicolor_Pixel(red, green, blue));
	}

	for (ShapeParticle const & item : ShapeParticles) {
		ShapeSet const * shape = (ShapeSet const *)item.Type->Get_Image_Data();
		if (shape == NULL || Is_Hidden_By_Fog(item.Position)) {
			continue;
		}

		Point2D pixel;
		TacticalMap->Coord_To_Pixel(item.Position, pixel);
		int const height = item.Position.Z - Map.Get_Height_GL(item.Position);
		int const height_offset = -15 - TacticalMap->Z_Lepton_To_Pixel(height);

		int flags = SHAPE_ALPHA|SHAPE_ZGRAD;
		if (Options.DetailLevel == 2) {
			int const translucency = item.Type->Shown_Translucency(item.Frame, item.Translucency);
			if (translucency >= 75) {
				flags |= SHAPE_TRANSLUCENT75;
			} else if (translucency == 50) {
				flags |= SHAPE_TRANSLUCENT50;
			} else if (translucency == 25) {
				flags |= SHAPE_TRANSLUCENT25;
			}
		}

		// A fire shape holds a set of frames for each of four directions.
		int frame = item.Frame;
		if (item.Type->BehavesLike == BEHAVIOR_FIRE) {
			Point2D start;
			Point2D end;
			TacticalMap->Coord_To_Pixel(item.Origin, start);
			TacticalMap->Coord_To_Pixel(item.Target, end);
			FacingType const face = Facing_Between_Points(start, end);
			int const set = (face == FACING_N || face == FACING_S) ? 0 : (face == FACING_NE || face == FACING_SW) ? 1 : (face == FACING_E || face == FACING_W) ? 2 : 3;
			frame += set * item.Type->EndStateAI;
		}

		Draw_Shape(*LogicalSurface, item.Type->Drawer(item.Frame), shape, frame, pixel, cliprect, (ShapeFlags_Type)(flags|SHAPE_CENTER|SHAPE_WIN_REL), 0, height_offset, ZGRAD_90DEG);
	}
}


/// <summary>
/// Draws one pixel of a line, hidden by whatever stands in front of it.
/// </summary>
static void Plot_Line_Pixel(Point2D const & pixel, int height, RGBClass const & color, Rect const & cliprect)
{
	if (!cliprect.Is_Point_Within(pixel)) {
		return;
	}

	Point2D const depth_point = pixel - Point2D(0, DepthBuffer->Get_Bounds().Y);
	int const zdepth = (unsigned short)(DepthBuffer->Get_Bounds().Y + DepthBuffer->Get_Scroll_Delta(pixel.Y)) - TacticalMap->Z_Lepton_To_Pixel(height) - 50;
	// Only the comparison reads the alpha buffer here. The line itself is not lit by it.
	int const depth = *DepthBuffer->Get_Buffer_Offset(depth_point);
	int const alpha = std::min<int>(*AlphaBuffer->Get_Buffer_Offset(pixel - Point2D(0, AlphaBuffer->Get_Bounds().Y)), 255);
	if (zdepth >= depth) {
		Static_Compare_Pixel(*LogicalSurface, pixel.X, pixel.Y, zdepth, depth, alpha, -1);
		return;
	}
	Static_Compare_Pixel(*LogicalSurface, pixel.X, pixel.Y, zdepth, depth, alpha,
						 (unsigned short)DSurface::Build_Hicolor_Pixel(color.Get_Red(), color.Get_Green(), color.Get_Blue()));
	LogicalSurface->Put_Pixel(pixel, (unsigned short)DSurface::Build_Hicolor_Pixel(color.Get_Red(), color.Get_Green(), color.Get_Blue()));
}


static void Draw_Line_Segment(Coord const & from, Coord const & to, RGBClass const & color, Rect const & cliprect)
{
	Point2D start;
	Point2D end;
	TacticalMap->Coord_To_Pixel(from, start);
	TacticalMap->Coord_To_Pixel(to, end);
	start.Y += TacticalRect.Y;
	end.Y += TacticalRect.Y;

	// The bound keeps a line that runs far off the screen from costing a frame.
	int const steps = std::min(std::max({abs(end.X - start.X), abs(end.Y - start.Y), 1}), 2048);
	for (int step = 0; step <= steps; step++) {
		Point2D const pixel(start.X + (end.X - start.X) * step / steps, start.Y + (end.Y - start.Y) * step / steps);
		Plot_Line_Pixel(pixel, from.Z + (to.Z - from.Z) * step / steps, color, cliprect);
	}
}


// The wobble of an arc comes from the frame and position in the arc, not the game's random
// numbers: drawing must not change what happens next in the game.
static int Arc_Wobble(unsigned int seed, int jitter)
{
	seed ^= seed << 13;
	seed ^= seed >> 17;
	seed ^= seed << 5;
	return(jitter > 0 ? (int)(seed % (unsigned int)(jitter * 2 + 1)) - jitter : 0);
}


void ParticleSystemClass::Draw_Lines(Rect const & cliprect) const
{
	// Object and record particles are drawn alike.
	std::vector<Coord> points;
	points.reserve(Particle_Count());
	for (int index = 0; index < (int)SystemParticles.size(); index++) {
		points.push_back(SystemParticles[index]->PositionCoord);
	}
	for (MotionParticle const & item : MotionParticles) {
		points.push_back(Coord((int)item.Position.X, (int)item.Position.Y, (int)item.Position.Z));
	}
	for (ShapeParticle const & item : ShapeParticles) {
		points.push_back(item.Position);
	}
	if (points.empty()) {
		return;
	}

	// No more than LineCount lines are drawn, spread evenly over the particles.
	int const total = (int)points.size();
	int const lines = std::min(total, Class->LineCount);

	if (Class->LineMode == ParticleSystemTypeClass::LINE_RIBBON) {
		int const spans = std::min(total - 1, Class->LineCount);
		for (int span = 0; span < spans; span++) {
			Coord const & from = points[span * (total - 1) / spans];
			Coord const & to = points[(span + 1) * (total - 1) / spans];
			if (!Is_Hidden_By_Fog(from) && !Is_Hidden_By_Fog(to)) {
				Draw_Line_Segment(from, to, Class->LineColor, cliprect);
			}
		}
		return;
	}

	for (int line = 0; line < lines; line++) {
		Coord const & end = points[line * total / lines];
		if (Is_Hidden_By_Fog(PositionCoord) || Is_Hidden_By_Fog(end)) {
			continue;
		}

		Coord previous = PositionCoord;
		for (int segment = 1; segment <= Class->LineSegments; segment++) {
			Coord next = end;
			if (segment < Class->LineSegments) {
				next = PositionCoord + Coord(
						(end.X - PositionCoord.X) * segment / Class->LineSegments,
						(end.Y - PositionCoord.Y) * segment / Class->LineSegments,
						(end.Z - PositionCoord.Z) * segment / Class->LineSegments);
				unsigned int const seed = (unsigned int)(::Frame * 7919 + line * 131 + segment * 17 + 1);
				next = next + Coord(
						Arc_Wobble(seed * 2654435761u, Class->LineJitter),
						Arc_Wobble(seed * 2246822519u, Class->LineJitter),
						Arc_Wobble(seed * 3266489917u, Class->LineJitter));
			}
			Draw_Line_Segment(previous, next, Class->LineColor, cliprect);
			previous = next;
		}
	}
}


static void Draw_Jagged(Coord const & from, Coord const & to, int segments, int jitter, unsigned int strand, RGBClass const & color, Rect const & cliprect)
{
	Coord previous = from;
	for (int segment = 1; segment <= segments; segment++) {
		Coord next = to;
		if (segment < segments) {
			unsigned int const seed = strand * 131 + segment * 17 + 1;
			next = from + Coord((to.X - from.X) * segment / segments, (to.Y - from.Y) * segment / segments, (to.Z - from.Z) * segment / segments);
			next = next + Coord(
					Arc_Wobble(seed * 2654435761u, jitter),
					Arc_Wobble(seed * 2246822519u, jitter),
					Arc_Wobble(seed * 3266489917u, jitter));
		}
		Draw_Line_Segment(previous, next, color, cliprect);
		previous = next;
	}
}


/// <summary>
/// Draws branching lightning from the system to its aim point, changing shape every frame.
/// </summary>
void ParticleSystemClass::Draw_Arc(Rect const & cliprect) const
{
	Coord const target = Aim_Point();
	if (target == COORD_NONE || Is_Hidden_By_Fog(PositionCoord) || Is_Hidden_By_Fog(target)) {
		return;
	}

	Coord const span = target - PositionCoord;
	for (int strand = 0; strand < Class->LineCount; strand++) {
		unsigned int const id = (unsigned int)(::Frame * 7919 + Fetch_ID() * 31 + strand);
		Draw_Jagged(PositionCoord, target, Class->LineSegments, Class->LineJitter, id, Class->LineColor, cliprect);
	}

	// Forks leave the straight path and end off to one side, a quarter of the way further on.
	for (int fork = 0; fork < Class->LineBranches; fork++) {
		unsigned int const id = (unsigned int)(::Frame * 104729 + Fetch_ID() * 37 + fork);
		int const at = 1 + (int)(id % 6);
		Coord const root = PositionCoord + Coord(span.X * at / 8, span.Y * at / 8, span.Z * at / 8);
		int const reach = Class->LineJitter * 4;
		Coord const tip = root + Coord(
				span.X / 4 + Arc_Wobble(id * 2654435761u, reach),
				span.Y / 4 + Arc_Wobble(id * 2246822519u, reach),
				span.Z / 4);
		Draw_Jagged(root, tip, std::max(Class->LineSegments / 2, 1), Class->LineJitter / 2, id, Class->LineColor, cliprect);
	}
}


void ParticleSystemClass::Draw_All_Visual(Rect const & cliprect)
{
	for (int index = 0; index < ParticleSystems.Count(); index++) {
		ParticleSystemClass const * system = ParticleSystems[index];
		if (system->Class == NULL) {
			continue;
		}
		if (system->IsVisual) {
			system->Draw_Visual_Particles(cliprect);
		}
		if (system->Class->BehavesLike == PSYS_BEHAVIOR_ARC) {
			system->Draw_Arc(cliprect);
		} else if (system->Class->LineMode != ParticleSystemTypeClass::LINE_NONE) {
			system->Draw_Lines(cliprect);
		}
	}
}
