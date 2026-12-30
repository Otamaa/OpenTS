/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "coord.h"
#include "ptype.h"
#include "rgb.h"
#include "savestream.h"
#include "vector3.h"

class ParticleTypeClass;

// A spark or railgun particle of a VisualOnly system. It is not an object: only its system knows of it.
struct MotionParticle
{
	Vector3 Position = Vector3(0, 0, 0);
	Vector3 Velocity = Vector3(0, 0, 0);
	float Speed = 0;
	float ColorFactor = 0;
	int ColorIndex = 0;
	int Duration = 0;
	bool IsExpired = false;
	int Bounces = 0;
	bool HasImpacted = false;
	RGBClass Color = RGBClass(0, 0, 0);

	void Serialize(SaveStreamClass & stream)
	{
		stream.Serialize(Position);
		stream.Serialize(Velocity);
		stream.Serialize(Speed);
		stream.Serialize(ColorFactor);
		stream.Serialize(ColorIndex);
		stream.Serialize(Duration);
		stream.Serialize(IsExpired);
		stream.Serialize(Color);
		stream.Serialize(Bounces);
		stream.Serialize(HasImpacted);
	}
};

// A smoke, gas or fire particle of a VisualOnly system, drawn from its type's shape.
struct ShapeParticle
{
	Coord Position = Coord(0, 0, 0);
	int VelocityX = 0;
	int VelocityY = 0;
	float VelocityZ = 0;
	int Order = 0;	// Staggers the animation of particles made together.
	int Frame = 0;
	int Duration = 0;
	ParticleTypeClass * Type = nullptr;
	int Translucency = 0;
	bool IsExpired = false;
	bool HasImpacted = false;

	// Debris and weather only.
	Vector3 Precise = Vector3(0, 0, 0);
	Vector3 Motion = Vector3(0, 0, 0);
	int Bounces = 0;

	// Gas only: the random drift, and the slide a slope gives.
	Coord Drift = Coord(0, 0, 0);
	float SlideX = 0;
	float SlideY = 0;

	// Fire only.
	float Speed = 0;
	int Advance = 0;
	Vector3 Direction = Vector3(0, 0, 0);
	Coord Origin = Coord(0, 0, 0);
	Coord Target = Coord(0, 0, 0);

	void Serialize(SaveStreamClass & stream)
	{
		stream.Serialize(HasImpacted);
		stream.Serialize(Precise);
		stream.Serialize(Motion);
		stream.Serialize(Bounces);
		stream.Serialize(Drift);
		stream.Serialize(SlideX);
		stream.Serialize(SlideY);
		stream.Serialize(Speed);
		stream.Serialize(Advance);
		stream.Serialize(Direction);
		stream.Serialize(Origin);
		stream.Serialize(Target);
		stream.Serialize(Position);
		stream.Serialize(VelocityX);
		stream.Serialize(VelocityY);
		stream.Serialize(VelocityZ);
		stream.Serialize(Order);
		stream.Serialize(Frame);
		stream.Serialize(Duration);
		stream.Serialize(Type);
		stream.Serialize(Translucency);
		stream.Serialize(IsExpired);
	}
};
