// Staub, Dreckkruemel und Schwebeteilchen. Wie ParcoursCore ohne Unreal testbar.
#pragma once

#include "ParcoursCore.h"

namespace ParcoursCore
{
	enum class EGrain : uint8 { Dust, Dirt, Mote };

	struct FGrain
	{
		EGrain Kind = EGrain::Dust;
		FVector Point = FVector::ZeroVector;
		FVector Velocity = FVector::ZeroVector;
		double Age = 1.0;
		double Life = 1.0;  // Age >= Life: unsichtbar
		double Size = 1.0;  // Radius in cm
		double Grow = 0.0;  // cm pro Sekunde
		double Alpha = 0.0; // Startdeckkraft
		double Floor = 0.0; // Boden fuer Kruemel

		bool IsAlive() const { return Age < Life; }
		double Opacity() const; // 0..1 im aktuellen Moment
	};

	class FDust
	{
	public:
		static constexpr int32 NumDust = 130;
		static constexpr int32 NumDirt = 50;
		static constexpr int32 NumMote = 90;
		TArray<FGrain> Grains; // feste Anzahl und Reihenfolge: Staub, Dreck, Schwebeteilchen
		double Amount = 1.0;   // 0 = aus

		void Update(double Dt, const FMotor& Motor, const FRig& Rig, const FBodyState& Body, const IQuery& World);
		void Reset() { Grains.Reset(); }

	private:
		uint32 Seed = 12345;
		int32 NextDust = 0, NextDirt = 0;
		double RollTimer = 0.0;

		double Rand(double Min, double Max);
		void Burst(const FVector& Point, const FVector& Normal, const FVector& Drift, double Power, int32 Dust, int32 Dirt);
	};
}
