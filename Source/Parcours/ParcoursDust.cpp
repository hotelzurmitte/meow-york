#include "ParcoursDust.h"

namespace ParcoursCore
{
	double FGrain::Opacity() const
	{
		if (!IsAlive()) { return 0.0; }
		const double T = Age / Life;
		if (Kind == EGrain::Dirt) { return Alpha * FMath::Clamp((1.0 - T) * 4.0, 0.0, 1.0); }
		const double In = FMath::Clamp(T * (Kind == EGrain::Mote ? 5.0 : 14.0), 0.0, 1.0);
		return Alpha * In * (1.0 - T) * (Kind == EGrain::Mote ? FMath::Min((1.0 - T) * 5.0, 1.0) / FMath::Max(1.0 - T, 0.01) : 1.0 - T);
	}

	double FDust::Rand(double Min, double Max)
	{
		Seed = Seed * 1664525u + 1013904223u;
		return Min + (Max - Min) * (static_cast<double>(Seed >> 8) / 16777215.0);
	}

	void FDust::Burst(const FVector& Point, const FVector& Normal, const FVector& Drift, double Power, int32 Dust, int32 Dirt)
	{
		const FVector Any = FMath::Abs(Normal.Z) > 0.7 ? FVector::ForwardVector : FVector::UpVector;
		const FVector Raw = FVector::CrossProduct(Normal, Any);
		const FVector T1 = Raw / FMath::Max(Raw.Size(), 0.001);
		const FVector T2 = FVector::CrossProduct(Normal, T1);
		for (int32 I = 0; I < Dust; ++I)
		{
			FGrain& G = Grains[NextDust];
			NextDust = (NextDust + 1) % NumDust;
			const double A = Rand(0.0, 6.2832);
			const FVector Side = T1 * FMath::Cos(A) + T2 * FMath::Sin(A);
			G.Kind = EGrain::Dust;
			G.Point = Point + Side * Rand(0.0, 9.0) + Normal * Rand(1.0, 5.0);
			G.Velocity = Side * (Rand(25.0, 130.0) * Power) + Normal * (Rand(8.0, 60.0) * Power) + Drift * Rand(0.02, 0.16);
			G.Age = 0.0;
			G.Life = Rand(0.6, 1.5) * (0.7 + 0.5 * Power);
			G.Size = Rand(3.0, 7.0) * (0.7 + 0.4 * Power);
			G.Grow = Rand(14.0, 34.0) * (0.6 + 0.5 * Power);
			G.Alpha = Rand(0.16, 0.36) * FMath::Min(0.55 + 0.5 * Power, 1.3) * Amount;
		}
		for (int32 I = 0; I < Dirt; ++I)
		{
			FGrain& G = Grains[NumDust + NextDirt];
			NextDirt = (NextDirt + 1) % NumDirt;
			const double A = Rand(0.0, 6.2832);
			const FVector Side = T1 * FMath::Cos(A) + T2 * FMath::Sin(A);
			G.Kind = EGrain::Dirt;
			G.Point = Point + Side * Rand(0.0, 8.0) + Normal * 2.0;
			G.Velocity = Side * (Rand(20.0, 150.0) * Power) + Normal * (Rand(60.0, 230.0) * Power) + Drift * Rand(0.05, 0.3);
			G.Age = 0.0;
			G.Life = Rand(0.6, 1.3);
			G.Size = Rand(0.25, 0.9);
			G.Grow = 0.0;
			G.Alpha = Amount;
			G.Floor = Point.Z - (Normal.Z > 0.7 ? 0.0 : 400.0);
		}
	}

	void FDust::Update(double Dt, const FMotor& Motor, const FRig& Rig, const FBodyState& Body, const IQuery& World)
	{
		Dt = FMath::Clamp(Dt, 0.0001, 0.05);
		if (Grains.Num() == 0)
		{
			FGrain Empty;
			for (int32 I = 0; I < NumDust + NumDirt + NumMote; ++I)
			{
				Empty.Kind = I < NumDust ? EGrain::Dust : I < NumDust + NumDirt ? EGrain::Dirt : EGrain::Mote;
				Grains.Add(Empty);
			}
		}
		const FVector Flow(Body.Velocity.X, Body.Velocity.Y, 0.0);
		const double Speed = Flow.Size();

		// ---- Ausloeser
		if (Amount > 0.0)
		{
			if (Rig.StepFoot >= 0 && Speed > 150.0)
			{
				const double P = FMath::Clamp(Speed / 700.0, 0.2, 1.0);
				Burst(Rig.StepPoint, FVector::UpVector, Flow * -0.4, 0.5 * P, static_cast<int32>(1.0 + 4.0 * P), Speed > 450.0 ? 2 : 0);
			}
			if (Motor.LandImpact > 220.0)
			{
				const double P = FMath::Clamp(Motor.LandImpact / 750.0, 0.3, 1.5);
				Burst(Body.Feet, FVector::UpVector, Flow, P, static_cast<int32>(16.0 * P), static_cast<int32>(9.0 * P));
			}
			if (Motor.Hurt > 0.0) { Burst(Body.Feet, FVector::UpVector, Flow, 1.6, 28, 16); }
			if (Motor.WallHit > 0.0) { Burst(Motor.WallPoint, Motor.WallNormal, FVector::ZeroVector, 0.5 + 0.6 * Motor.WallHit, 14, 10); }
			for (int32 I = 0; I < 2; ++I)
			{
				if (Rig.bTouch[I]) { Burst(Rig.TouchPoint[I], FVector::UpVector, FVector::ZeroVector, 0.35, 4, 3); }
			}
			RollTimer -= Dt;
			if (Motor.State == EState::Traverse && Motor.Trav.Move == EMove::Roll && RollTimer <= 0.0)
			{
				RollTimer = 0.07;
				Burst(Body.Feet, FVector::UpVector, Flow * 0.5, 0.7, 4, 1);
			}
		}

		// ---- Bewegung
		for (int32 I = 0; I < Grains.Num(); ++I)
		{
			FGrain& G = Grains[I];
			if (G.Kind == EGrain::Mote)
			{
				// Schwebeteilchen leben in einem Wuerfel um die Kamera und wandern mit
				const FVector D = G.Point - Rig.View.Location;
				if (!G.IsAlive() || FMath::Abs(D.X) > 420.0 || FMath::Abs(D.Y) > 420.0 || FMath::Abs(D.Z) > 260.0)
				{
					G.Point = Rig.View.Location + FVector(Rand(-400.0, 400.0), Rand(-400.0, 400.0), Rand(-170.0, 240.0));
					G.Velocity = FVector(Rand(-9.0, 9.0), Rand(-9.0, 9.0), Rand(-5.0, 4.0));
					G.Life = Rand(3.0, 8.0);
					G.Age = 0.0;
					G.Size = Rand(0.12, 0.38);
					G.Alpha = Rand(0.25, 0.7) * Amount;
				}
				G.Velocity = G.Velocity + FVector(Rand(-14.0, 14.0), Rand(-14.0, 14.0), Rand(-9.0, 9.0)) * Dt;
			}
			else if (!G.IsAlive()) { continue; }
			G.Age += Dt;
			G.Size += G.Grow * Dt;
			if (G.Kind == EGrain::Dust)
			{
				G.Velocity = G.Velocity * FMath::Exp(-2.8 * Dt) + FVector(0.0, 0.0, 7.0) * Dt; // bremst ab und steigt leicht
			}
			else if (G.Kind == EGrain::Dirt)
			{
				G.Velocity.Z -= 980.0 * Dt;
				if (G.Point.Z < G.Floor + G.Size && G.Velocity.Z < 0.0)
				{
					G.Point.Z = G.Floor + G.Size;
					G.Velocity = FVector(G.Velocity.X * 0.5, G.Velocity.Y * 0.5, G.Velocity.Z * -0.28);
				}
			}
			G.Point = G.Point + G.Velocity * Dt;
		}
	}
}
