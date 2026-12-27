#include "ParcoursCore.h"

namespace ParcoursCore
{
	static const double Pi = 3.14159265358979323846;
	static const FVector Up(0.0, 0.0, 1.0);

	static double Clamp01(double X) { return FMath::Clamp(X, 0.0, 1.0); }
	static double Smooth(double A, double B, double X)
	{
		const double T = Clamp01((X - A) / (B - A));
		return T * T * (3.0 - 2.0 * T);
	}
	static double Approach(double Rate, double Dt) { return 1.0 - FMath::Exp(-Rate * Dt); }
	static double Mix(double A, double B, double T) { return A + (B - A) * T; }
	static FVector Mix(const FVector& A, const FVector& B, double T) { return A + (B - A) * T; }
	static FVector Flat(const FVector& V) { return FVector(V.X, V.Y, 0.0); }
	static FVector SafeDir(const FVector& V, const FVector& Fallback)
	{
		const double L = V.Size();
		return L > 1e-4 ? V / L : Fallback;
	}
	static double WrapDeg(double A)
	{
		while (A > 180.0) { A -= 360.0; }
		while (A < -180.0) { A += 360.0; }
		return A;
	}
	static FVector YawDir(double Deg)
	{
		const double R = Deg * Pi / 180.0;
		return FVector(FMath::Cos(R), FMath::Sin(R), 0.0);
	}
	static FVector Rotate(const FVector& V, const FVector& Axis, double Rad)
	{
		const double C = FMath::Cos(Rad), S = FMath::Sin(Rad);
		return V * C + FVector::CrossProduct(Axis, V) * S + Axis * (FVector::DotProduct(Axis, V) * (1.0 - C));
	}
	static double Hermite(double P0, double M0, double P1, double M1, double T)
	{
		const double T2 = T * T, T3 = T2 * T;
		return (2.0 * T3 - 3.0 * T2 + 1.0) * P0 + (T3 - 2.0 * T2 + T) * M0 + (-2.0 * T3 + 3.0 * T2) * P1 + (T3 - T2) * M1;
	}
	static FVector Hermite(const FVector& P0, const FVector& M0, const FVector& P1, const FVector& M1, double T)
	{
		return FVector(Hermite(P0.X, M0.X, P1.X, M1.X, T), Hermite(P0.Y, M0.Y, P1.Y, M1.Y, T), Hermite(P0.Z, M0.Z, P1.Z, M1.Z, T));
	}

	// ================================================================ Kantensuche
	FLedge FindLedge(const IQuery& World, const FTuning& Tune, const FVector& Feet, const FVector& Dir,
		double MinHeight, double MaxHeight, double MaxDistance)
	{
		FLedge L;
		double Top = 0.0, Distance = 0.0;
		bool bFound = false;

		// Von oben abtasten: findet auch duenne Handlaeufe und offene Zaeune.
		for (double D = 8.0; D <= MaxDistance; D += 4.0)
		{
			const FVector P = Feet + Dir * D;
			const FRayHit H = World.Ray(P + Up * (MaxHeight + 4.0), P + Up * MinHeight);
			if (H.bInside) { return L; } // Wand ist hoeher als die Reichweite
			if (H.bHit && H.Normal.Z > 0.7)
			{
				Top = H.Point.Z;
				Distance = D;
				bFound = true;
				break;
			}
		}
		if (!bFound) { return L; }

		// Vorderkante und Wandrichtung.
		const FVector Eye(Feet.X, Feet.Y, Top - 2.5);
		const FRayHit Front = World.Ray(Eye, Eye + Dir * (Distance + 8.0));
		if (!Front.bHit || Front.bInside) { return L; }
		const FVector N = Flat(Front.Normal);
		if (N.Size() < 0.5) { return L; }
		L.Normal = SafeDir(N, Dir * -1.0);
		if (FVector::DotProduct(L.Normal, Dir) > -0.45) { return L; }
		L.Edge = FVector(Front.Point.X, Front.Point.Y, Top);
		L.Height = Top - Feet.Z;

		// Treppenstufen sind keine Kanten: davor muss es tief genug hinuntergehen.
		const FVector Before = L.Edge + L.Normal * 8.0;
		const FRayHit Step = World.Ray(Before + Up * 6.0, Before - Up * 34.0);
		if (Step.bHit || Step.bInside) { return L; }

		// Decke ueber dem Kopf?
		const FRayHit Ceiling = World.Ray(Feet + Up * 100.0, Feet + Up * FMath::Max(L.Height + 30.0, 150.0));
		if (Ceiling.bHit) { return L; }

		L.Depth = 140.0;
		for (double S = 4.0; S < 140.0; S += 4.0)
		{
			const FVector P = L.Edge - L.Normal * S;
			const FRayHit H = World.Ray(P + Up * 10.0, P - Up * 20.0);
			if (!H.bHit) { L.Depth = S; break; }
		}
		L.bStandable = L.Depth >= 36.0 && World.CapsuleFree(L.Edge - L.Normal * 38.0 + Up * 3.0, Tune.Radius - 4.0, Tune.Height);

		if (L.Depth <= 70.0)
		{
			const FVector Beyond = L.Edge - L.Normal * (L.Depth + Tune.Radius + 8.0);
			const FRayHit Ground = World.Ray(Beyond + Up * 10.0, Beyond - Up * 700.0);
			L.LandingZ = Ground.bHit ? Ground.Point.Z : Top - 700.0;
			L.bCanPassOver = !Ground.bInside && Top - L.LandingZ > 30.0
				&& World.CapsuleFree(FVector(Beyond.X, Beyond.Y, FMath::Max(L.LandingZ + 3.0, Top - 90.0)), Tune.Radius - 4.0, Tune.Height);
		}
		L.bValid = true;
		return L;
	}

	// ================================================================ Bewegungsbahnen
	double FTraverse::U() const { return Clamp01(Time / FMath::Max(Duration, 0.01)); }

	FVector FTraverse::Eval() const
	{
		const double T = U();
		if (Move == EMove::Vault || Move == EMove::ClimbOver)
		{
			FVector P;
			if (Move == EMove::Vault)
			{
				P = Hermite(P0, V0 * Duration, P1, V1 * Duration, T);
			}
			else // erst hoch, dann hinueber
			{
				P = Mix(P0, P1, Smooth(0.38, 1.0, T));
			}
			const double EndSlope = Move == EMove::Vault ? -170.0 * Duration : -120.0 * Duration;
			if (T < MidU)
			{
				const double S = T / MidU;
				P.Z = Hermite(P0.Z, FMath::Clamp(V0.Z, -100.0, 300.0) * Duration * MidU, MidZ, 0.0, S);
			}
			else
			{
				const double S = (T - MidU) / (1.0 - MidU);
				P.Z = Hermite(MidZ, 0.0, P1.Z, EndSlope * (1.0 - MidU), S);
			}
			return P;
		}
		if (Move == EMove::StepUp)
		{
			FVector P = Hermite(P0, V0 * Duration, P1, V1 * Duration, T);
			P.Z = Mix(P0.Z, P1.Z, Smooth(0.0, 0.62, T));
			return P;
		}
		if (Move == EMove::Roll)
		{
			FVector P = Hermite(P0, V0 * Duration, P1, V1 * Duration, T);
			P.Z = Mix(P0.Z, P1.Z, T);
			return P;
		}
		if (Move == EMove::HardLand)
		{
			const double S = 1.0 - Clamp01(T / 0.22);
			return Mix(P0, P1, 1.0 - S * S); // kurz ausrutschen, dann liegen bleiben
		}
		if (Move == EMove::Catch)
		{
			const double S = 1.0 - (1.0 - T) * (1.0 - T);
			return Mix(P0, P1, S);
		}
		// Mantle, ClimbUp: an die Wand, hochdruecken, ueber die Kante.
		const FVector Wall = Ledge.Edge + Ledge.Normal * 33.0;
		const FVector A = Mix(P0, Wall, Smooth(0.0, 0.3, T));
		FVector P = Mix(A, P1, Smooth(0.36, 1.0, T));
		P.Z = Mix(P0.Z, P1.Z, Smooth(0.0, 0.6, T)); // explosiv ziehen: Augen nach rund 0.2 s ueber der Kante
		return P;
	}

	// ================================================================ Zustandsmaschine
	void FMotor::Reset()
	{
		State = EState::Air;
		Momentum = HangTime = Buffer = Coyote = GrabLock = LandImpact = LastFallSpeed = 0.0;
		Trav = FTraverse();
		Ahead = Hang = FLedge();
		bWasGrounded = bHasSupport = false;
		RollBuffer = HurtDelay = PendingHurt = LimpTime = Limp = Hurt = LandDrop = 0.0;
		WallHit = BumpLock = Absorb = 0.0;
		bNoGrab = bSettle = false;
		LastFlat = FVector::ZeroVector;
	}

	FOutput FMotor::Begin(EMove Move, const FLedge& Ledge, const FBodyState& Body, const FInputState& In)
	{
		Trav = FTraverse();
		Trav.Move = Move;
		Trav.Ledge = Ledge;
		Trav.P0 = Body.Feet;
		Trav.V0 = Body.Velocity;
		State = EState::Traverse;
		Buffer = 0.0;

		const FVector Into = Ledge.Normal * -1.0;
		const double Top = Ledge.Edge.Z;
		const double Carry = FMath::Max(FVector::DotProduct(Flat(Body.Velocity), Into), 0.0);
		const bool bForward = In.Forward > 0.3;

		if (Move == EMove::Vault || Move == EMove::ClimbOver)
		{
			const bool bVault = Move == EMove::Vault;
			const double Out = bVault ? FMath::Clamp(Carry, 340.0, Tune.SprintSpeed) : 260.0;
			Trav.P1 = Ledge.Edge + Into * (Ledge.Depth + Tune.Radius + 8.0);
			Trav.V1 = Into * Out;
			Trav.V0 = bVault ? Into * FMath::Max(Carry, 260.0) + Up * Body.Velocity.Z : FVector::ZeroVector;
			const double Dist = Flat(Trav.P1 - Trav.P0).Size();
			Trav.Duration = bVault ? FMath::Clamp(Dist / FMath::Max(Out * 0.95, 1.0), 0.30, 0.70) : 1.05;
			const double ToEdge = FVector::DotProduct(Ledge.Edge - Trav.P0, Into) + Ledge.Depth * 0.5;
			Trav.MidU = bVault ? FMath::Clamp(ToEdge / FMath::Max(Dist, 1.0), 0.35, 0.65) : 0.62;
			Trav.MidZ = FMath::Max(Top - 52.0, Trav.P0.Z + 8.0);
			Trav.P1.Z = FMath::Max(Ledge.LandingZ + 2.0, Trav.MidZ - 60.0);
			VaultSide = -VaultSide;
			Trav.HandSide = VaultSide;
		}
		else if (Move == EMove::Catch)
		{
			Trav.P1 = Ledge.Edge + Ledge.Normal * 36.0 - Up * Tune.HangDrop;
			Trav.Duration = FMath::Clamp((Trav.P1 - Trav.P0).Size() / 330.0, 0.10, 0.24);
		}
		else
		{
			Trav.P1 = Ledge.Edge + Into * 38.0 + Up * 1.5;
			if (Move == EMove::StepUp)
			{
				const double Out = FMath::Clamp(Carry * 0.9, 300.0, Tune.SprintSpeed);
				Trav.V0 = Into * FMath::Max(Carry, 240.0);
				Trav.V1 = bForward ? Into * Out : FVector::ZeroVector;
				Trav.Duration = FMath::Clamp(Flat(Trav.P1 - Trav.P0).Size() / Out, 0.34, 0.60);
			}
			else
			{
				Trav.V1 = bForward ? Into * 330.0 : FVector::ZeroVector;
				const double Rise = FMath::Max(Top - Body.Feet.Z, 0.0);
				Trav.Duration = 0.42 + 0.0024 * Rise - 0.10 * Momentum;
			}
		}
		FOutput O;
		O.Command = ECommand::Kinematic;
		O.Feet = Trav.P0;
		return O;
	}

	// So weit rutschen oder rollen, wie Platz ist: nicht durch Waende und nicht ueber Kanten.
	static FVector FreePath(const IQuery& World, const FTuning& Tune, const FVector& Feet, const FVector& Dir, double Want, double& Free)
	{
		FVector End = Feet;
		Free = 0.0;
		for (double D = 20.0; D <= Want; D += 20.0)
		{
			const FVector P = Feet + Dir * D;
			const FRayHit Floor = World.Ray(FVector(P.X, P.Y, End.Z + 40.0), FVector(P.X, P.Y, End.Z - 40.0));
			if (!Floor.bHit || Floor.bInside) { break; }
			if (!World.CapsuleFree(Floor.Point + Up * 40.0, Tune.Radius - 4.0, Tune.Height - 40.0)) { break; }
			End = Floor.Point + Up * 1.5;
			Free = D;
		}
		return End;
	}

	// Harte Landung: zusammensacken, mit den Haenden auffangen, wieder hochdruecken.
	FOutput FMotor::BeginHardLand(const IQuery& World, const FBodyState& Body, const FInputState& In, double Power)
	{
		const FVector FlatVel = Flat(Body.Velocity);
		const FVector Dir = SafeDir(FlatVel, YawDir(In.Yaw));
		Trav = FTraverse();
		Trav.Move = EMove::HardLand;
		Trav.Power = Power;
		Trav.Duration = 1.45 + 0.9 * Power;
		Trav.P0 = Body.Feet;
		double Free = 0.0;
		Trav.P1 = FreePath(World, Tune, Body.Feet, Dir, FMath::Clamp(FlatVel.Size() * 0.16, 20.0, 90.0), Free);
		Trav.Ledge.Normal = Dir * -1.0;
		Trav.V1 = FVector::ZeroVector;
		State = EState::Traverse;
		Buffer = RollBuffer = 0.0;
		FOutput O;
		O.Command = ECommand::Kinematic;
		O.Feet = Trav.P0;
		return O;
	}

	// Koerper prallt gegen eine Wand: abfedern, Schwung verlieren, nicht an der Wand entlanggleiten.
	bool FMotor::TryBump(double Dt, const IQuery& World, const FBodyState& Body, bool bWantsUp, FOutput& O)
	{
		// Unreal bremst die Figur schon vor uns ab, deshalb zaehlt auch das Tempo des letzten Bildes.
		FVector Vel = Flat(Body.Velocity);
		if (LastFlat.Size() > Vel.Size()) { Vel = LastFlat; }
		LastFlat = Flat(Body.Velocity);
		const double Limit = Body.bGrounded ? Tune.BumpSpeedGround : Tune.BumpSpeedAir;
		const double Speed = Vel.Size();
		if (BumpLock > 0.0 || Speed < Limit) { return false; }

		const FVector D = Vel / Speed;
		const FVector Across(-D.Y, D.X, 0.0);
		for (int32 Level = 0; Level < 3; ++Level)
		{
			const double Z = Level == 0 ? 125.0 : Level == 1 ? 165.0 : 65.0;
			if (Level == 2 && Body.bGrounded) { break; } // am Boden zaehlen nur Brust und Kopf
			for (int32 I = 0; I < 5; ++I)
			{
				const FVector From = Body.Feet + Up * Z + Across * (4.0 * ((I % 2 == 0) ? I / 2 : -(I + 1) / 2));
				const FRayHit Hit = World.Ray(From, From + D * 140.0);
				if (!Hit.bHit || Hit.bInside || FMath::Abs(Hit.Normal.Z) > 0.4) { continue; }
				const FVector N = SafeDir(Flat(Hit.Normal), D * -1.0);
				const double Into = -FVector::DotProduct(Vel, N);
				const double Gap = FVector::DotProduct(From - Hit.Point, N);
				if (Into < Limit || Gap > Tune.Radius + 8.0 + Into * Dt * 1.3) { continue; }
				if (!Body.bGrounded && bWantsUp && !bNoGrab && Ahead.bValid)
				{
					// Kante ist in diesem Sprung noch erreichbar: kein Abprallen, sondern gleich greifen.
					const double Rise = FMath::Max(Body.Velocity.Z, 0.0);
					if (Ahead.Height - Rise * Rise / (2.0 * Tune.Gravity) <= Tune.GrabMaxHeight) { return false; }
				}
				WallHit = FMath::Clamp((Into - 180.0) / 480.0, 0.15, 1.0);
				WallNormal = N;
				WallPoint = Body.Feet - N * Gap + Up * 128.0;
				const FVector Slide = Vel + N * Into; // Anteil entlang der Wand
				O.Command = ECommand::Bump;
				O.Velocity = Slide * 0.55 + N * (120.0 + 0.24 * Into);
				O.Velocity.Z = Body.bGrounded ? 0.0 : (Body.Velocity.Z > 0.0 ? Body.Velocity.Z * 0.35 : Body.Velocity.Z);
				LastFlat = FVector::ZeroVector;
				BumpLock = 0.45;
				Momentum *= 0.15;
				Buffer = 0.0;
				bNoGrab = !Body.bGrounded;
				return true;
			}
		}
		return false;
	}

	FOutput FMotor::BeginRoll(const IQuery& World, const FBodyState& Body, const FInputState& In)
	{
		const FVector FlatVel = Flat(Body.Velocity);
		const FVector Dir = SafeDir(FlatVel, SafeDir(In.MoveDir, YawDir(In.Yaw)));
		const double Carry = FMath::Clamp(FlatVel.Size(), 260.0, 560.0);
		Trav = FTraverse();
		Trav.Move = EMove::Roll;
		Trav.Duration = Tune.RollDuration;
		Trav.P0 = Body.Feet;

		const double Want = Carry * Trav.Duration * 0.78;
		double Free = 0.0;
		const FVector End = FreePath(World, Tune, Body.Feet, Dir, Want, Free);
		Trav.P1 = End;
		const double Scale = Clamp01(Free / FMath::Max(Want, 1.0));
		Trav.V0 = Dir * (Carry * Scale);
		Trav.V1 = Dir * ((In.Forward > 0.3 ? FMath::Max(Carry * 0.95, 380.0) : 120.0) * Scale);
		Trav.HandSide = 1.0;
		Trav.Ledge.Normal = Dir * -1.0;
		Trav.Tilt = Mix(Tune.RollSideLow, Tune.RollSideHigh, Smooth(200.0, 400.0, LandDrop));
		State = EState::Traverse;
		Buffer = RollBuffer = HurtDelay = PendingHurt = 0.0;
		FOutput O;
		O.Command = ECommand::Kinematic;
		O.Feet = Trav.P0;
		O.MaxSpeed = Mix(Tune.RunSpeed, Tune.SprintSpeed, Momentum);
		return O;
	}

	FOutput FMotor::Step(double Dt, const IQuery& World, const FInputState& In, const FBodyState& Body)
	{
		FOutput O;
		LandImpact = 0.0;
		Hurt = WallHit = 0.0;
		bSettle = false;
		BumpLock = FMath::Max(BumpLock - Dt, 0.0);
		Absorb *= FMath::Exp(-5.0 * Dt);
		O.Steer = In.MoveDir;
		if (BumpLock > 0.0) // nach dem Aufprall kurz nicht wieder in die Wand druecken
		{
			O.Steer = O.Steer - WallNormal * FMath::Min(FVector::DotProduct(O.Steer, WallNormal), 0.0);
		}
		if (In.bJumpPressed) { bNoGrab = false; }
		if (!bHasSupport)
		{
			bHasSupport = true;
			SupportZ = Body.Feet.Z;
		}
		RollBuffer = In.bDropPressed && State != EState::Hang ? Tune.RollWindow : FMath::Max(RollBuffer - Dt, 0.0);
		LimpTime = FMath::Max(LimpTime - Dt, 0.0);
		Limp = Smooth(0.0, 0.6, LimpTime / LimpTotal);
		Buffer = In.bJumpPressed ? Tune.JumpBuffer : FMath::Max(Buffer - Dt, 0.0);
		GrabLock = FMath::Max(GrabLock - Dt, 0.0);

		// Schwung: baut sich beim Vorwaertslaufen auf und bleibt ueber Hindernisse hinweg erhalten.
		if (State != EState::Hang)
		{
			const bool bBuild = In.Forward > 0.5 && !In.bWalk;
			const double Rate = bBuild ? (State == EState::Ground ? 1.0 : 0.0) : -2.5;
			Momentum = Clamp01(Momentum + Rate * Dt / Tune.MomentumTime);
		}
		if (LimpTime > 0.0) { Momentum = 0.0; }
		O.MaxSpeed = In.bWalk ? Tune.WalkSpeed : Mix(Tune.RunSpeed, Tune.SprintSpeed, Momentum);
		O.MaxSpeed = Mix(O.MaxSpeed, FMath::Min(O.MaxSpeed, Tune.LimpSpeed), Limp);
		O.MaxSpeed *= 1.0 - 0.28 * Absorb; // Landung kostet kurz Tempo: das Gewicht wird abgefedert

		// ---------------------------------------- laufende Kletterbewegung
		if (State == EState::Traverse)
		{
			Trav.Time += Dt;
			O.Command = ECommand::Kinematic;
			O.Feet = Trav.Eval();
			SupportZ = O.Feet.Z;
			if (Trav.Time >= Trav.Duration)
			{
				if (Trav.Move == EMove::Catch)
				{
					State = EState::Hang;
					Hang = Trav.Ledge;
					HangTime = 0.0;
				}
				else
				{
					const bool bOver = Trav.Move == EMove::Vault || Trav.Move == EMove::ClimbOver;
					State = bOver ? EState::Air : EState::Ground;
					bWasGrounded = !bOver;
					LastFallSpeed = 0.0;
					O.Command = ECommand::Release;
					O.Velocity = Trav.V1;
					if (bOver) { O.Velocity.Z = -170.0; }
					Coyote = bOver ? 0.0 : Tune.CoyoteTime;
					bSettle = !bOver;
					LastFlat = FVector::ZeroVector;
				}
			}
			return O;
		}

		// ---------------------------------------- an der Kante haengen
		if (State == EState::Hang)
		{
			HangTime += Dt;
			O.Command = ECommand::Kinematic;
			const FVector Into = Hang.Normal * -1.0;
			O.Feet = Hang.Edge + Hang.Normal * 36.0 - Up * Tune.HangDrop;
			SupportZ = O.Feet.Z;

			if (In.bDropPressed || (Buffer > 0.0 && In.Forward < -0.3))
			{
				const bool bPush = !In.bDropPressed;
				State = EState::Air;
				GrabLock = 0.45;
				Buffer = 0.0;
				O.Command = ECommand::Release;
				O.Velocity = bPush ? Hang.Normal * 380.0 + Up * 330.0 : Hang.Normal * 40.0;
				return O;
			}
			if (Buffer > 0.0 || (In.Forward > 0.5 && HangTime > 0.03))
			{
				FBodyState B = Body;
				B.Feet = O.Feet;
				B.Velocity = FVector::ZeroVector;
				if (Hang.bStandable) { return Begin(EMove::ClimbUp, Hang, B, In); }
				if (Hang.bCanPassOver) { return Begin(EMove::ClimbOver, Hang, B, In); }
			}
			if (FMath::Abs(In.Right) > 0.3) // seitlich hangeln
			{
				const FVector Along(-Into.Y, Into.X, 0.0);
				const double Slide = (In.Right > 0.0 ? 1.0 : -1.0) * Tune.ShimmySpeed * Dt;
				const FVector Next = O.Feet + Along * Slide;
				// Erst pruefen, ob dort noch Platz fuer die vordere Hand ist.
				const FVector Probe = Next + Along * (In.Right > 0.0 ? 26.0 : -26.0);
				const FLedge Hand = FindLedge(World, Tune, Probe, Into, Tune.HangDrop - 12.0, Tune.HangDrop + 12.0, 64.0);
				const FLedge Center = FindLedge(World, Tune, Next, Into, Tune.HangDrop - 12.0, Tune.HangDrop + 12.0, 64.0);
				if (Hand.bValid && Center.bValid)
				{
					Hang = Center;
					ShimmyPhase += FMath::Abs(Slide) / 46.0 * Pi;
				}
			}
			return O;
		}

		// ---------------------------------------- Boden und Luft
		if (Body.bGrounded)
		{
			if (!bWasGrounded)
			{
				LandImpact = FMath::Max(LastFallSpeed, 1.0);
				LandDrop = SupportZ - Body.Feet.Z;
				Absorb = Clamp01((LandImpact - 300.0) / 550.0);
				if (LandDrop >= Tune.RollMinHeight && RollBuffer > 0.0)
				{
					SupportZ = Body.Feet.Z;
					bWasGrounded = true;
					return BeginRoll(World, Body, In);
				}
				if (LandDrop >= Tune.RollHeight)
				{
					PendingHurt = Mix(0.35, 1.0, Clamp01((LandDrop - Tune.RollHeight) / (Tune.WorstHeight - Tune.RollHeight)));
					HurtDelay = Tune.RollLateWindow;
				}
			}
			SupportZ = Body.Feet.Z;
			if (PendingHurt > 0.0)
			{
				if (In.bDropPressed) { return BeginRoll(World, Body, In); } // gerade noch rechtzeitig
				HurtDelay -= Dt;
				if (HurtDelay <= 0.0)
				{
					Hurt = PendingHurt;
					PendingHurt = 0.0;
					Momentum = 0.0;
					LimpTotal = 2.5 + 5.0 * Hurt;
					Limp = 1.0;
					bWasGrounded = true;
					FOutput Hard = BeginHardLand(World, Body, In, Hurt);
					LimpTime = LimpTotal + Trav.Duration;
					Hard.Damage = Hurt * 100.0;
					return Hard;
				}
			}
			State = EState::Ground;
			Coyote = Tune.CoyoteTime;
			LastFallSpeed = 0.0;
			bNoGrab = false;
		}
		else
		{
			State = EState::Air;
			Coyote = FMath::Max(Coyote - Dt, 0.0);
			LastFallSpeed = FMath::Max(-Body.Velocity.Z, 0.0);
		}
		bWasGrounded = Body.bGrounded;

		const FVector FlatVel = Flat(Body.Velocity);
		const double Speed = FlatVel.Size();
		const FVector Dir = SafeDir(In.MoveDir, YawDir(In.Yaw));
		Ahead = FLedge();

		const bool bWantsUp = (In.bJumpHeld || Buffer > 0.0) && In.Forward > -0.3;
		if (bWantsUp && GrabLock <= 0.0 && !bNoGrab)
		{
			if (Body.bGrounded)
			{
				const double Range = 62.0 + Speed * 0.20;
				const FLedge L = FindLedge(World, Tune, Body.Feet, Dir, 45.0, Tune.MantleMaxHeight, 62.0 + Speed * 0.42);
				const double Gap = FVector::DotProduct(Body.Feet - L.Edge, L.Normal);
				if (L.bValid && (L.bCanPassOver || L.bStandable) && Gap > Range)
				{
					// Etwas zu frueh gedrueckt: nicht hochhuepfen, sondern weiterlaufen und im richtigen Moment ansetzen.
					Buffer = FMath::Max(Buffer, 0.08);
					return O;
				}
				if (L.bValid)
				{
					if (L.Height <= Tune.VaultMaxHeight && L.bCanPassOver) { return Begin(EMove::Vault, L, Body, In); }
					if (L.bStandable) { return Begin(L.Height <= 110.0 ? EMove::StepUp : EMove::Mantle, L, Body, In); }
				}
			}
			else
			{
				Ahead = FindLedge(World, Tune, Body.Feet, Dir, 30.0, Tune.GrabMaxHeight + 90.0, 70.0 + Speed * 0.28);
				if (Ahead.bValid)
				{
					const double Gap = FVector::DotProduct(Body.Feet - Ahead.Edge, Ahead.Normal);
					const double Vz = Body.Velocity.Z;
					// Traegt die Flugbahn von selbst ueber das Hindernis? Dann nicht eingreifen.
					const double T0 = FMath::Max(Gap - Tune.Radius, 0.0) / FMath::Max(Speed, 1.0);
					const double T1 = T0 + (2.0 * Tune.Radius + (Ahead.bCanPassOver ? Ahead.Depth : 0.0)) / FMath::Max(Speed, 1.0);
					const double Z0 = Vz * T0 - 0.5 * Tune.Gravity * T0 * T0, Z1 = Vz * T1 - 0.5 * Tune.Gravity * T1 * T1;
					const bool bClears = Speed > 100.0 && FMath::Min(Z0, Ahead.bCanPassOver ? Z1 : Z0) > Ahead.Height + 5.0;
					if (Ahead.Height <= Tune.MantleMaxHeight && Gap < 50.0 + Speed * 0.08 && !bClears && (Vz < 260.0 || Ahead.Height < 110.0))
					{
						if (Ahead.bCanPassOver) { return Begin(EMove::Vault, Ahead, Body, In); }
						if (Ahead.bStandable) { return Begin(Ahead.Height <= 95.0 ? EMove::StepUp : EMove::Mantle, Ahead, Body, In); }
					}
					else if (Ahead.Height > Tune.MantleMaxHeight && Ahead.Height <= Tune.GrabMaxHeight && Gap < 62.0 && Vz < 170.0 && Vz > -Tune.MaxCatchFall)
					{
						return Begin(EMove::Catch, Ahead, Body, In);
					}
				}
			}
		}

		if (TryBump(Dt, World, Body, bWantsUp, O)) { return O; }

		if (Buffer > 0.0 && (Body.bGrounded || Coyote > 0.0))
		{
			Buffer = Coyote = 0.0;
			State = EState::Air;
			bWasGrounded = false;
			O.Command = ECommand::Jump;
			O.Velocity = FlatVel + Up * (Tune.JumpVelocity * (1.0 - 0.25 * Limp));
		}
		return O;
	}

	// ================================================================ Koerper
	static FVector SolveJoint(const FVector& A, FVector& Target, double L1, double L2, const FVector& Pole)
	{
		FVector D = Target - A;
		double Len = D.Size();
		const FVector Axis = SafeDir(D, Up * -1.0);
		Len = FMath::Clamp(Len, FMath::Abs(L1 - L2) + 2.0, (L1 + L2) * 0.995);
		Target = A + Axis * Len;
		const double X = (L1 * L1 - L2 * L2 + Len * Len) / (2.0 * Len);
		const double H = FMath::Sqrt(FMath::Max(L1 * L1 - X * X, 0.0));
		const FVector Bend = SafeDir(Pole - Axis * FVector::DotProduct(Pole, Axis), Up);
		return A + Axis * X + Bend * H;
	}

	static void AddBone(TArray<FPart>& Parts, ETint Tint, const FVector& A, const FVector& B, double R)
	{
		FPart P;
		P.Shape = EShape::Cylinder; P.Tint = Tint; P.A = A; P.B = B; P.RadiusSide = P.RadiusUp = R;
		Parts.Add(P);
	}
	static void AddBall(TArray<FPart>& Parts, ETint Tint, const FVector& C, double R, bool bShadowOnly = false)
	{
		FPart P;
		P.Shape = EShape::Sphere; P.Tint = Tint; P.A = C; P.B = C; P.RadiusSide = P.RadiusUp = R; P.bShadowOnly = bShadowOnly;
		Parts.Add(P);
	}
	static void AddBox(TArray<FPart>& Parts, ETint Tint, const FVector& A, const FVector& B, const FVector& Side, double RS, double RU)
	{
		FPart P;
		P.Shape = EShape::Box; P.Tint = Tint; P.A = A; P.B = B; P.Side = Side; P.RadiusSide = RS; P.RadiusUp = RU;
		Parts.Add(P);
	}

	// Drehwinkel der Rolle ueber die Zeit, aus dem Referenzvideo abgelesen: schnell hinein, weich heraus.
	static double RollAngle(double U)
	{
		static const double X[] = {0.0, 0.16, 0.35, 0.50, 0.65, 0.80, 1.0};
		static const double Y[] = {0.0, 70.0, 180.0, 255.0, 312.0, 345.0, 360.0};
		static const double M[] = {150.0, 510.0, 540.0, 440.0, 290.0, 140.0, 0.0};
		for (int32 I = 0; I < 6; ++I)
		{
			if (U <= X[I + 1])
			{
				const double W = X[I + 1] - X[I];
				return Hermite(Y[I], M[I] * W, Y[I + 1], M[I + 1] * W, (U - X[I]) / W);
			}
		}
		return 360.0;
	}

	void FRig::Update(double Dt, const FMotor& Motor, const FInputState& In, const FBodyState& Body, const IQuery* World)
	{
		Dt = FMath::Clamp(Dt, 0.0001, 0.05);
		const FTraverse& Trav = Motor.Trav;
		const bool bTrav = Motor.State == EState::Traverse;
		const bool bHang = Motor.State == EState::Hang || (bTrav && Trav.Move == EMove::Catch);
		const bool bClimb = bTrav && !bHang;
		const bool bGround = Motor.State == EState::Ground;
		const FLedge& Ledge = Motor.State == EState::Hang ? Motor.Hang : Trav.Ledge;
		const bool bRoll = bTrav && Trav.Move == EMove::Roll;
		const bool bHard = bTrav && Trav.Move == EMove::HardLand;
		const FVector WallDir = Ledge.Normal * -1.0;
		const double WallYaw = FMath::Atan2(WallDir.Y, WallDir.X) * 180.0 / Pi;

		if (!bInit)
		{
			bInit = true;
			Root = Body.Feet;
			BodyYaw = ViewYaw = In.Yaw;
			ViewPitch = In.Pitch;
			Contact[0] = Contact[1] = ContactRamp[0] = ContactRamp[1] = Reach = 0.0;
			Dip = DipVel = Kick = KickVel = StrafeRoll = 0.0;
			Brace = RollBlend = BumpTime = BumpLean = SwayF = SwayR = Recoil = HeadPull = ArmPull[0] = ArmPull[1] = Shock = Pain = Split = 0.0;
			VelLag = Flat(Body.Velocity);
			WGround = 1.0; WAir = WHang = WTrav = 0.0;
			for (int32 I = 0; I < 2; ++I)
			{
				ContactPoint[I] = ReachPoint[I] = Body.Feet + Up * 100.0;
				ContactDir[I] = YawDir(In.Yaw);
			}
		}
		Clock += Dt;

		// --- Gewichte der Posen: laufen weich ineinander, nie hart umgeschaltet
		const double K = Approach(11.0, Dt); // eine Rate fuer alle, damit die Summe 1 bleibt
		WGround += ((bGround ? 1.0 : 0.0) - WGround) * K;
		WAir += ((Motor.State == EState::Air ? 1.0 : 0.0) - WAir) * K;
		WHang += ((bHang ? 1.0 : 0.0) - WHang) * K;
		WTrav += ((bClimb ? 1.0 : 0.0) - WTrav) * K;
		const double WSum = FMath::Max(WGround + WAir + WHang + WTrav, 1e-3);
		const double G = WGround / WSum, A = WAir / WSum, H = WHang / WSum, V = WTrav / WSum;

		// --- Koerperachse
		const FVector FlatVel = Flat(Body.Velocity);
		const double Speed = FlatVel.Size();
		Speed01 += (Clamp01(Speed / 700.0) - Speed01) * Approach(9.0, Dt);
		Root.X = Body.Feet.X;
		Root.Y = Body.Feet.Y;
		// Treppenstufen glattziehen, Kletterbahnen direkt folgen
		Root.Z = FMath::Abs(Body.Feet.Z - Root.Z) > 60.0 ? Body.Feet.Z : Root.Z + (Body.Feet.Z - Root.Z) * (bGround ? Approach(17.0, Dt) : Approach(45.0, Dt));

		const double WantYaw = (bHang || bClimb) ? WallYaw : In.Yaw;
		BodyYaw += WrapDeg(WantYaw - BodyYaw) * Approach((bHang || bClimb) ? 9.0 : 15.0, Dt);
		const FVector F = YawDir(BodyYaw);
		const FVector R(-F.Y, F.X, 0.0);

		// --- Schrittzyklus
		const double Cadence = (1.05 + 0.65 * Speed01) * (1.0 - 0.12 * Motor.Limp); // Video: 1.2 bis 1.5 Doppelschritte pro Sekunde
		StepFoot = -1;
		if (bGround && Speed > 20.0)
		{
			const double Before = Phase / (2.0 * Pi);
			Phase += 2.0 * Pi * Cadence * Dt;
			const double After = Phase / (2.0 * Pi);
			if (static_cast<int32>(After) != static_cast<int32>(Before)) { StepFoot = 0; }
			else if (static_cast<int32>(After + 0.5) != static_cast<int32>(Before + 0.5)) { StepFoot = 1; }
			if (StepFoot >= 0) { StepPoint = Root + SafeDir(FlatVel, F) * (40.0 * Speed01) + R * (StepFoot == 0 ? -9.0 : 9.0); }
		}
		else if (!bGround) { Phase += 2.0 * Pi * 0.45 * Dt; }

		// --- Landung: gefederter Koerper statt festem Clip
		if (Motor.LandImpact > 0.0)
		{
			DipVel += FMath::Clamp(Motor.LandImpact * 0.80, 40.0, 640.0); // tief und weich einfedern
			KickVel -= FMath::Clamp(Motor.LandImpact * 0.10, 6.0, 90.0);
		}
		if (Motor.bSettle) { DipVel += 110.0; } // auch nach dem Klettern kurz in die Knie
		DipVel += (-82.0 * Dip - 12.5 * DipVel) * Dt;
		Dip = FMath::Clamp(Dip + DipVel * Dt, -12.0, 60.0);
		// tiefe Landung ohne Rolle: Haende gehen zum Boden
		if (Motor.LandImpact > 0.0) { Brace = Clamp01((Motor.LandDrop - 130.0) / 90.0); }
		Brace *= FMath::Exp(-4.5 * Dt);
		// harte Landung: Erschuetterung, grau, unscharf, RGB-Versatz
		if (Motor.Hurt > 0.0)
		{
			Shock = Motor.Hurt;
			Split = FMath::Min(0.55 + 0.45 * Motor.Hurt, 1.0);
			Pain = FMath::Min(0.55 + 0.45 * Motor.Hurt, 1.0);
		}
		// Aufprall an der Wand
		if (Motor.WallHit > 0.0)
		{
			BumpTime = 0.22 + 0.16 * Motor.WallHit;
			BumpPoint = Motor.WallPoint;
			BumpNormal = Motor.WallNormal;
			BumpLean = Motor.WallHit;
			KickVel -= 120.0 * Motor.WallHit;
			DipVel += 90.0 * Motor.WallHit;
			Shock = FMath::Max(Shock, 0.45 * Motor.WallHit);
			if (Motor.WallHit > 0.6) { Split = FMath::Max(Split, 0.35 * Motor.WallHit); }
		}
		BumpTime = FMath::Max(BumpTime - Dt, 0.0);
		BumpLean *= FMath::Exp(-4.5 * Dt);
		// Traegheit: der Oberkoerper haengt beim Beschleunigen, Bremsen und in Kurven etwas nach
		VelLag = VelLag + (FlatVel - VelLag) * Approach(5.0, Dt);
		const double Loose = (bGround || Motor.State == EState::Air) ? 1.0 : 0.0;
		SwayF += (Loose * FMath::Clamp(FVector::DotProduct(FlatVel - VelLag, F) / 45.0, -8.0, 8.0) - SwayF) * Approach(9.0, Dt);
		SwayR += (Loose * FMath::Clamp(FVector::DotProduct(FlatVel - VelLag, R) / 45.0, -7.0, 7.0) - SwayR) * Approach(9.0, Dt);
		Recoil += (BumpLean - Recoil) * Approach(13.0, Dt);
		Shock *= FMath::Exp(-2.6 * Dt);
		Split *= FMath::Exp(-6.0 * Dt);
		Pain *= FMath::Exp(-(0.35 + 0.35 * (1.0 - Motor.Limp)) * Dt);
		KickVel += (-170.0 * Kick - 17.0 * KickVel) * Dt;
		Kick += KickVel * Dt;

		// --- Fortschritt der Kletterbewegung
		const double U = Trav.U();
		const bool bOver = Trav.Move == EMove::Vault || Trav.Move == EMove::ClimbOver;
		RollBlend = bRoll ? Smooth(0.0, 0.12, U) * (1.0 - Smooth(0.80, 1.0, U)) : RollBlend * FMath::Exp(-30.0 * Dt);
		const double RB = RollBlend;
		const double Turned = bRoll ? RollAngle(U) : 0.0;
		const double Bell = bClimb && !bRoll && !bHard ? FMath::Sin(Pi * U) : 0.0;

		const double CrouchTrav = bHard ? 0.0 : bRoll ? 34.0 * (1.0 - Smooth(0.75, 1.0, U)) : bOver ? 10.0 : 40.0 * Smooth(0.35, 0.72, U) * (1.0 - Smooth(0.78, 1.0, U));
		const double Crouch = Dip + G * (4.0 + 5.0 * Speed01) + V * CrouchTrav;
		const double Lean = G * 10.0 * Speed01 + A * 7.0 + V * (bOver ? 20.0 : 34.0) * Bell + H * -3.0 + Dip * 0.60 + SwayF - 18.0 * Recoil;
		const double LeanR = Lean * Pi / 180.0;

		FVector Pelvis = Root + Up * (96.0 - Crouch) - F * (Lean * 0.25);
		FVector Chest = Pelvis + Up * (46.0 * FMath::Cos(LeanR)) + F * (46.0 * FMath::Sin(LeanR));
		FVector HeadBase = Chest + Up * 26.0 + F * (9.0 + Lean * 0.12 - 12.0 * H) + R * (SwayR * 0.8);

		// --- Rolle: eingerollter Koerper dreht sich als Ganzes nach vorn
		const double TurnR = Turned * Pi / 180.0;
		// Drehachse liegt schraeg: ueber die rechte Schulter statt gerade ueber den Kopf
		const double TiltR = Trav.Tilt * Pi / 180.0;
		const FVector RollAxis = R * FMath::Cos(TiltR) - F * FMath::Sin(TiltR);
		const FVector BF = Rotate(F, RollAxis, TurnR);
		const FVector BU = Rotate(Up, RollAxis, TurnR);
		const FVector LR = SafeDir(Mix(R, Rotate(R, RollAxis, TurnR), RB), R); // Koerperseite, dreht in der Rolle mit
		if (RB > 0.001)
		{
			const FVector Ball = Root + Up * (39.0 + 19.0 * FMath::Cos(TurnR) + 9.0 * FMath::Sin(TurnR));
			Pelvis = Mix(Pelvis, Ball - BF * 14.0 - BU * 16.0, RB);
			Chest = Mix(Chest, Ball - BF * 2.0 + BU * 20.0, RB);
			HeadBase = Mix(HeadBase, Ball + BF * 9.0 + BU * 30.0, RB);
			Pelvis.Z = FMath::Max(Pelvis.Z, Root.Z + 13.0);
			Chest.Z = FMath::Max(Chest.Z, Root.Z + 13.0);
			HeadBase.Z = FMath::Max(HeadBase.Z, Root.Z + 15.0);
		}

		// --- Harte Landung: zusammensacken, liegen, hochstemmen, aufstehen
		const double Crash = bHard ? Smooth(0.0, 0.10, U) : 0.0;
		const double PressUp = bHard ? Smooth(0.40, 0.62, U) : 0.0;
		const double Stand = bHard ? Smooth(0.68, 0.98, U) : 1.0;
		const double Down = Crash * (1.0 - Stand);
		if (bHard)
		{
			const double Sec = Trav.Time;
			const double Rebound = 9.0 * FMath::Exp(-7.0 * Sec) * FMath::Sin(FMath::Max(Sec - 0.12, 0.0) * 16.0);
			const double Breath = 1.3 * FMath::Sin(Sec * 7.0);
			const double Low = 1.0 - 0.25 * (1.0 - Trav.Power); // je heftiger, desto tiefer
			const FVector P1 = Mix(Root + Up * (36.0 / Low) - F * 26.0, Root + Up * 50.0 - F * 20.0, PressUp);
			const FVector C1 = Mix(Root + Up * (31.0 / Low + Rebound + Breath) + F * 16.0, Root + Up * (66.0 + Breath) + F * 18.0, PressUp);
			const FVector H1 = Mix(Root + Up * (29.0 / Low + Rebound + Breath) + F * 40.0, Root + Up * (80.0 + Breath) + F * 40.0, PressUp);
			Pelvis = Mix(Pelvis, P1, Down);
			Chest = Mix(Chest, C1, Down);
			HeadBase = Mix(HeadBase, H1, Down);
		}

		// --- Greifpunkte
		const FVector Along(-WallDir.Y, WallDir.X, 0.0);
		for (int32 I = 0; I < 2; ++I)
		{
			const double Side = I == 0 ? -1.0 : 1.0;
			bool bHold = false;
			FVector Point = Ledge.Edge, Dir = WallDir;
			if (bRoll)
			{
				// Wie im Referenzvideo: linke Hand flach vorn, rechter Arm schiebt sich unter den Koerper.
				// Am Ende druecken sich erst die linke, dann die rechte Hand seitlich vom Boden ab.
				const bool bLeft = I == 0;
				const bool bOut = U > 0.5;
				FTraverse Later = Trav;
				Later.Time = Trav.Duration * (bLeft ? 0.80 : 0.88);
				const FVector Spot = Later.Eval();
				const double Lead = Trav.V0.Size() * 0.15; // Koerper bewegt sich weiter, waehrend die Haende zum Boden gehen
				bHold = bLeft ? (U < 0.24 || (U > 0.58 && U < 0.90)) : (U < 0.38 || (U > 0.70 && U < 0.98));
				if (!bOut)
				{
					Point = bLeft ? Trav.P0 + WallDir * (74.0 + Lead) - Along * 14.0 + Up * 3.0 : Trav.P0 + WallDir * (58.0 + Lead) + Along * 12.0 + Up * 3.0;
					Dir = bLeft ? SafeDir(WallDir * 0.9 + Along * 0.3, WallDir) : SafeDir(Along * -0.9 + WallDir * 0.25, WallDir);
				}
				else
				{
					Point = bLeft ? Spot + WallDir * 30.0 - Along * 42.0 + Up * 3.0 : Spot + WallDir * 38.0 + Along * 34.0 + Up * 3.0;
					Dir = bLeft ? SafeDir(WallDir * 0.7 + Along * 0.5, WallDir) : SafeDir(WallDir * 0.9 + Along * 0.1, WallDir);
				}
			}
			else if (bHard)
			{
				bHold = U > 0.02 && U < (I == 0 ? 0.80 : 0.74);
				Point = Trav.P1 + WallDir * (I == 0 ? 56.0 : 49.0) + Along * (Side * 25.0) + Up * 3.0;
				Dir = SafeDir(WallDir * 0.8 - Along * (Side * 0.45), WallDir);
			}
			else if (!bTrav && !bHang && BumpTime > 0.0) // Haende fangen den Aufprall an der Wand ab
			{
				const FVector BA(BumpNormal.Y, -BumpNormal.X, 0.0);
				bHold = true;
				Point = BumpPoint + BA * (Side * 23.0) + BumpNormal * 4.0;
				Point.Z = Chest.Z + 4.0 + 5.0 * Side;
				Dir = SafeDir(Up * 0.95 - BA * (Side * 0.3), Up);
			}
			else if (bHang)
			{
				bHold = true;
				double Lift = 0.0, Slide = 0.0;
				if (Motor.State == EState::Hang && FMath::Abs(In.Right) > 0.3)
				{
					const double Sw = FMath::Sin(Motor.ShimmyPhase + (I == 0 ? 0.0 : Pi));
					Lift = 7.0 * FMath::Max(Sw, 0.0);
					Slide = 9.0 * FMath::Cos(Motor.ShimmyPhase + (I == 0 ? 0.0 : Pi));
				}
				Point = Ledge.Edge + Along * (Side * 29.0 + Slide) + Ledge.Normal * 5.0 + Up * (Lift - 6.0);
				Dir = SafeDir(Up * 0.85 + WallDir * 0.5, Up);
			}
			else if (bClimb && bOver)
			{
				const bool bBoth = Trav.Move == EMove::ClimbOver;
				bHold = (bBoth && U < 0.72) || (Side * Trav.HandSide > 0.0 && U < 0.66);
				Point = Ledge.Edge + WallDir * FMath::Min(Ledge.Depth * 0.3, 14.0) + Along * (Side * 27.0) + Up * 4.0;
			}
			else if (bClimb)
			{
				bHold = U < (Trav.Move == EMove::StepUp ? 0.55 : 0.74) && !(Trav.Move == EMove::StepUp && Side * Trav.HandSide < 0.0);
				const double Push = Smooth(0.12, 0.42, U);
				Point = Ledge.Edge + Along * (Side * 29.0) + Mix(Ledge.Normal * 5.0 - Up * 6.0, WallDir * 9.0 + Up * 4.0, Push);
				Dir = SafeDir(Mix(Up * 0.85 + WallDir * 0.5, WallDir * 0.75 - Along * (Side * 0.65), Push), WallDir); // Handflaechen drehen beim Stuetzen nach innen
			}
			if (bHold)
			{
				const double Kp = ContactRamp[I] <= 0.0 ? 1.0 : Approach(24.0, Dt);
				ContactPoint[I] = Mix(ContactPoint[I], Point, Kp);
				ContactDir[I] = SafeDir(Mix(ContactDir[I], Dir, Kp), Dir);
			}
			bTouch[I] = bHold && ContactRamp[I] <= 0.0;
			TouchPoint[I] = Point;
			// gleichmaessige Rampe, weich ueberblendet: zugreifen in 0.13 s, loslassen in 0.24 s
			ContactRamp[I] = Clamp01(ContactRamp[I] + (bHold ? Dt / 0.13 : -Dt / 0.24));
			Contact[I] = Smooth(0.0, 1.0, ContactRamp[I]);
		}
		// Im Sprung schon nach der Kante strecken
		const bool bReach = Motor.State == EState::Air && Motor.Ahead.bValid && Motor.Ahead.Height > 60.0;
		if (bReach)
		{
			const FVector AW = Motor.Ahead.Normal * -1.0;
			const FVector AL(-AW.Y, AW.X, 0.0);
			for (int32 I = 0; I < 2; ++I)
			{
				ReachPoint[I] = Motor.Ahead.Edge + AL * (I == 0 ? -29.0 : 29.0) + Motor.Ahead.Normal * 5.0 + Up * 2.0;
			}
		}
		Reach += ((bReach ? 1.0 : 0.0) - Reach) * Approach(9.0, Dt);

		// ---------------------------------------- Gliedmassen
		Parts.Reset();
		const FVector Spine = SafeDir(Chest - Pelvis, Up);
		AddBox(Parts, ETint::Pants, Pelvis - Spine * 9.0, Pelvis + Spine * 8.0, LR, 15.0, 10.0);
		AddBox(Parts, ETint::Sleeve, Pelvis + Spine * 6.0, Chest + Spine * 4.0, LR, 17.0, 10.5);
		AddBall(Parts, ETint::Skin, HeadBase + Up * 4.0 - F * 7.0, 11.5, true);

		const FVector MoveDir = SafeDir(FlatVel, F);
		const double Pike = Smooth(180.0, -220.0, Body.Velocity.Z) * (1.0 - 0.7 * Reach);
		for (int32 I = 0; I < 2; ++I)
		{
			const double Side = I == 0 ? -1.0 : 1.0;
			const double Ph = Phase + (I == 0 ? 0.0 : Pi);
			const double S = Speed01;

			// ---- Bein
			const FVector Hip = Pelvis + LR * (Side * 10.0) - Mix(Up, BU, RB) * 4.0;
			const double Stride = 54.0 * S;
			const double LiftF = FMath::Max(-FMath::Sin(Ph), 0.0);
			const FVector FootRun = Root + R * (Side * 9.0) + MoveDir * (Stride * FMath::Cos(Ph)) + Up * (9.0 + LiftF * (4.0 + 34.0 * S));
			// Im Flug: erst Schritt, dann beide Beine gestreckt nach vorn, eng nebeneinander
			const FVector FootAir = Root + R * (Side * Mix(11.0, 7.5, Pike)) + F * (Pike * 68.0 + Side * 16.0 * (1.0 - Pike) + 4.0) + Up * (18.0 + 28.0 * Pike + 4.0 * Side * (1.0 - Pike));
			const FVector FootHang = Ledge.Edge + Ledge.Normal * 12.0 + Along * (Side * 14.0) - Up * (Motor.Tune.HangDrop - 34.0 - Side * 9.0);
			FVector FootTrav = FootAir;
			if (bRoll)
			{
				FootTrav = Pelvis + BF * (44.0 + 5.0 * Side) - BU * (4.0 + 9.0 * Side) + LR * (Side * 13.0);
				FootTrav.Z = FMath::Max(FootTrav.Z, Root.Z + 6.0);
				const FVector Push = Trav.P0 + LR * (Side * 11.0) + Up * 9.0; // Fuesse druecken erst noch vom Boden ab
				FootTrav = Mix(Push, FootTrav, Smooth(0.16, 0.36, U));
				const FVector Set = Root + F * (I == 0 ? 6.0 : 32.0) + R * (Side * 12.0) + Up * 9.0; // und stehen beim Hochkommen wieder auf
				FootTrav = Mix(FootTrav, Set, Smooth(0.68, 0.86, U));
			}
			else if (bHard)
			{
				// auf den Knien, dann erst links, dann rechts aufstellen
				const double Step1 = I == 0 ? Smooth(0.56, 0.72, U) : Smooth(0.74, 0.92, U);
				const FVector Behind = Root - F * 60.0 + R * (Side * 15.0) + Up * 8.0;
				const FVector Under = Root + F * (I == 0 ? 14.0 : -4.0) + R * (Side * 11.0) + Up * 9.0;
				FootTrav = Mix(Under, Mix(Behind, Under, Step1), Crash) + Up * (12.0 * FMath::Sin(Pi * Step1));
			}
			else if (Trav.Move == EMove::Vault && Ledge.Depth >= 14.0)
			{
				// Mauer: ein Fuss tritt oben auf, der andere zieht durch
				const bool bPlant = Side * Trav.HandSide < 0.0;
				const FVector Top = Ledge.Edge + WallDir * FMath::Min(Ledge.Depth * 0.5, 20.0) + Along * (Side * 9.0) + Up * 9.0;
				const FVector Through = Root + F * 38.0 + Along * (Side * 10.0);
				const FVector Free = FVector(Through.X, Through.Y, FMath::Max(Ledge.Edge.Z + 20.0, Root.Z + 20.0));
				FootTrav = Mix(FootAir, bPlant ? Top : Free, Smooth(0.06, 0.32, U) * (1.0 - Smooth(0.66, 1.0, U)));
			}
			else if (bOver)
			{
				const double Sw = -Trav.HandSide; // Beine auf die Seite der freien Hand
				const FVector Tuck = Root + F * 34.0 + R * (Sw * 30.0 + Side * 9.0);
				FootTrav = Mix(FootAir, FVector(Tuck.X, Tuck.Y, FMath::Max(Ledge.Edge.Z + 17.0, Root.Z + 20.0)), Smooth(0.10, 0.38, U) * (1.0 - Smooth(0.70, 1.0, U)));
			}
			else if (Trav.Move == EMove::Roll || Trav.Move == EMove::HardLand) // Rolle vorbei, blendet in den Lauf
			{
				FootTrav = FootRun;
			}
			else if (Trav.Move != EMove::None)
			{
				const double On = I == 1 ? Smooth(0.36, 0.62, U) : Smooth(0.60, 0.88, U);
				const FVector WallFoot = Ledge.Edge + Ledge.Normal * 12.0 + Along * (Side * 13.0) + Up * FMath::Min(Root.Z - Ledge.Edge.Z + 30.0 + 14.0 * FMath::Sin(U * 9.0 + Side), -12.0);
				const FVector TopFoot = Ledge.Edge + WallDir * (I == 1 ? 36.0 : 22.0) + Along * (Side * 11.0) + Up * 9.0;
				FootTrav = Mix(WallFoot, TopFoot, On) + (Up * 20.0 + Ledge.Normal * 10.0) * FMath::Sin(Pi * On);
			}
			FVector Foot = FootRun * G + FootAir * A + FootHang * H + FootTrav * V;
			if (World && RB < 0.01 && !bClimb && !bHang) // Beine nicht durch Waende
			{
				const FVector Leg = SafeDir(Foot - Hip, Up * -1.0);
				const double Len = (Foot - Hip).Size();
				const FRayHit Hit = World->Ray(Hip, Foot + Leg * 10.0);
				if (Hit.bHit && !Hit.bInside && FMath::Abs(Hit.Normal.Z) < 0.5) { Foot = Hip + Leg * FMath::Clamp((Hit.Point - Hip).Size() - 10.0, 12.0, Len); }
			}
			const FVector Knee = SolveJoint(Hip, Foot, 45.0, 45.0, Mix(F - Up * Down, BF * 0.6 + BU, RB) + LR * (Side * 0.15));
			AddBone(Parts, ETint::Pants, Hip, Knee, 7.2);
			AddBall(Parts, ETint::Pants, Knee, 6.4);
			AddBone(Parts, ETint::Pants, Knee, Foot, 5.4);
			const double Point = G * LiftF * 0.8 * S + A * 0.45 + H * -0.5 + V * 0.2;
			const FVector Toe = SafeDir(Mix(F - Up * Point + Up * (A * 0.9 * Pike), BF + BU * 0.8, RB), F);
			AddBox(Parts, ETint::Shoe, Foot - Toe * 8.0 - Up * 3.0, Foot + Toe * 19.0 - Up * 4.5, LR, 4.8, 4.3);

			// ---- Arm: Hand gegenlaeufig zum Bein, im GoPro-Bild sichtbar
			const FVector Shoulder = Chest + LR * (Side * 18.5) + Mix(Up, BU, RB) * 2.0;
			const double Sw = -FMath::Cos(Ph);
			const double Fore = FMath::Max(Sw, 0.0), Back = FMath::Min(Sw, 0.0);
			const FVector HandIdle = Shoulder + F * 14.0 - Up * 46.0 + R * (Side * 5.0);
			const FVector HandSprint = Shoulder + F * (22.0 + 26.0 * Sw) - Up * (24.0 - 24.0 * Fore - 6.0 * Back) - R * (Side * (3.0 + 8.0 * Fore));
			const FVector HandRun = Mix(HandIdle, HandSprint, Smooth(0.08, 0.6, S));
			const FVector HandAir = Shoulder + F * (39.0 + 4.0 * Side * FMath::Sin(Phase)) + R * (Side * 27.0) + Up * (4.0 + 6.0 * Side * FMath::Cos(Phase)); // weit gespreizt
			const FVector HandFree = HandAir - Up * 8.0;
			FVector Hand = HandRun * G + HandAir * A + HandFree * (H + V);
			const FVector ToReach = ReachPoint[I] - Shoulder; // nie weiter als eine Armlaenge ziehen
			const FVector ReachHand = Shoulder + SafeDir(ToReach, F) * FMath::Min(ToReach.Size(), 57.0);
			Hand = Mix(Hand, Root + F * 52.0 + R * (Side * 20.0) + Up * 6.0, Brace * G);
			// Arme pendeln beim Einfedern nach unten aussen
			const double Soft = G * Clamp01(Dip / 26.0) * (1.0 - Brace);
			Hand = Mix(Hand, Shoulder + F * 30.0 + R * (Side * 22.0) - Up * 26.0, 0.75 * Soft);
			// Rolle: Arme liegen seitlich am Koerper, der linke schwingt oben herum
			Hand = Mix(Hand, Chest + LR * (Side * 31.0) + BF * (I == 0 ? 12.0 + 26.0 * Smooth(0.42, 0.56, U) : 12.0) + BU * (I == 0 ? 20.0 : -10.0), RB);
			// Aufstehen nach der harten Landung: Hand auf dem Knie
			if (bHard) { Hand = Mix(Hand, Root + F * 26.0 + R * (Side * 13.0) + Up * 56.0, Smooth(0.60, 0.74, U) * (1.0 - Smooth(0.86, 1.0, U))); }
			Hand = Mix(Hand, ReachHand, Reach * 0.92 * (1.0 - Contact[I]));
			Hand = Mix(Hand, ContactPoint[I], Contact[I]);
			if (World && Contact[I] < 0.5 && RB < 0.01 && !bHard) // Haende nicht durch Waende
			{
				const FVector Arm = SafeDir(Hand - Shoulder, F);
				const double Len = (Hand - Shoulder).Size();
				const FRayHit Hit = World->Ray(Shoulder, Hand + Arm * 16.0);
				const bool bWall = Hit.bHit && !Hit.bInside && FMath::Abs(Hit.Normal.Z) < 0.5;
				const double Pull = bWall ? FMath::Clamp(Len + 16.0 - (Hit.Point - Shoulder).Size(), 0.0, Len - 8.0) : 0.0;
				ArmPull[I] += (Pull - ArmPull[I]) * Approach(Pull > ArmPull[I] ? 30.0 : 12.0, Dt);
				Hand = Hand - Arm * (FMath::Min(ArmPull[I], FMath::Max(Len - 8.0, 0.0)) * (1.0 - Contact[I]) * (1.0 - Reach));
			}
			const FVector Elbow = SolveJoint(Shoulder, Hand, 30.0, 27.0, Mix(Up, BU, RB) * -0.8 + LR * (Side * (0.75 + 0.8 * Down)) - Mix(F, BF, RB) * 0.35);

			AddBall(Parts, ETint::Sleeve, Shoulder, 6.6);
			AddBone(Parts, ETint::Sleeve, Shoulder, Elbow, 5.2);
			AddBall(Parts, ETint::Skin, Elbow, 4.6);
			AddBone(Parts, ETint::Skin, Elbow, Mix(Elbow, Hand, 0.55), 4.1);
			AddBone(Parts, ETint::Skin, Mix(Elbow, Hand, 0.5), Hand, 3.3);

			// ---- Hand: Handflaeche, vier Finger, Daumen
			const double C = FMath::Max(Contact[I], Reach * 0.8);
			const FVector Lower = SafeDir(Hand - Elbow, F);
			const FVector Palm = SafeDir(Mix(Lower, ContactDir[I], Contact[I]), Lower);
			// Auf dem Boden liegt die Handflaeche flach, egal wohin die Finger zeigen
			const double Floor = (bRoll || bHard) ? Contact[I] : 0.0;
			const FVector Side0 = SafeDir(R - Palm * FVector::DotProduct(R, Palm), R);
			const FVector Lateral = SafeDir(Mix(Side0, FVector::CrossProduct(Up, Palm), Floor), Side0);
			FVector Back3 = SafeDir(FVector::CrossProduct(Palm, Lateral), Up); // Handruecken
			AddBox(Parts, ETint::Skin, Hand, Hand + Palm * 9.0, Lateral, 4.2, 1.7);
			const double Fist = (1.0 - C) * Mix(0.55, 1.25, S * G); // lockere Faust beim Sprint
			const double Grip = H * 1.0;                            // Finger ueber die Kante
			const FVector Curl = SafeDir(Mix(Back3 * -1.0, WallDir, Clamp01(Contact[I])), Back3 * -1.0);
			const double Bend1 = Fist + Grip * 0.9, Bend2 = Fist * 2.0 + Grip * 1.35;
			const FVector D1 = SafeDir(Palm * FMath::Cos(Bend1) + Curl * FMath::Sin(Bend1), Palm);
			const FVector D2 = SafeDir(Palm * FMath::Cos(Bend2) + Curl * FMath::Sin(Bend2), Palm);
			for (int32 Q = 0; Q < 4; ++Q)
			{
				const double Off = -3.1 + 2.07 * Q;
				const FVector K0 = Hand + Palm * 9.0 + Lateral * Off;
				const FVector K1 = K0 + D1 * 4.6;
				AddBone(Parts, ETint::Skin, K0, K1, 0.95);
				AddBall(Parts, ETint::Skin, K1, 0.95);
				AddBone(Parts, ETint::Skin, K1, K1 + D2 * 3.8, 0.85);
			}
			const FVector T0 = Hand + Palm * 3.0 - Lateral * (Side * 4.0);
			AddBone(Parts, ETint::Skin, T0, T0 + SafeDir(Palm * 0.8 - Lateral * (Side * 0.7) + Curl * (0.3 + Fist * 0.4), Palm) * 6.0, 1.15);
		}

		// ---------------------------------------- Kamera: am Kopf befestigt, wie eine GoPro
		const double Turn = WrapDeg(In.Yaw - ViewYaw);
		ViewYaw += Turn * Approach(24.0, Dt);
		ViewPitch += (In.Pitch - ViewPitch) * Approach(24.0, Dt);
		StrafeRoll += (FMath::Clamp(In.Right * 2.0 + Turn * 0.6, -9.0, 9.0) - StrafeRoll) * Approach(6.0, Dt);

		const double Sh = CameraShake;
		const double Run = G * Speed01;
		const double N1 = FMath::Sin(Clock * 1.7) + 0.6 * FMath::Sin(Clock * 3.1 + 1.3) + 0.3 * FMath::Sin(Clock * 7.3 + 0.4);
		const double N2 = FMath::Sin(Clock * 1.3 + 2.0) + 0.6 * FMath::Sin(Clock * 2.7 + 0.7) + 0.3 * FMath::Sin(Clock * 6.1);
		const double Jolt = FMath::Sin(Phase * 2.0) + 0.35 * FMath::Sin(Phase * 4.0 + 0.8); // Aufprall jedes Schritts

		const FVector VF = YawDir(ViewYaw);
		const FVector VR(-VF.Y, VF.X, 0.0);
		View.Location = HeadBase + (Up * (3.2 * Run * Jolt) + VR * (2.6 * Run * FMath::Sin(Phase))) * Sh + VF * 3.0;
		const double Fall = A * FMath::Clamp(-Body.Velocity.Z / 900.0, -0.5, 1.0);
		View.Pitch = ViewPitch + Kick
			+ Sh * (0.9 * Run * FMath::Sin(Phase * 2.0 + 0.9) + 0.35 * N1 - 34.0 * FMath::Max(Fall, 0.0) * (1.0 - 0.8 * Reach))
			+ H * 24.0 - V * (bOver ? 9.0 : 30.0) * Bell;
		View.Pitch = FMath::Clamp(View.Pitch, -88.0, 88.0);
		View.Pitch = Mix(View.Pitch, -8.0, bRoll ? RB * 0.7 : 0.0);
		View.Pitch = Mix(View.Pitch, Mix(-66.0, -50.0, Smooth(0.10, 0.30, U)), Down);
		View.Pitch -= 0.22 * FMath::Max(Dip, 0.0); // Kopf nickt beim Einfedern mit
		View.Yaw = ViewYaw + Sh * (1.0 * Run * FMath::Sin(Phase + 0.5) + 0.35 * N2);
		View.Roll = StrafeRoll + Sh * (2.4 * Run * FMath::Sin(Phase) + 0.4 * N2)
			+ V * Bell * (bOver ? 9.0 * Trav.HandSide : 4.0 * FMath::Sin(U * 6.0))
			+ SwayR * 0.5 - 7.0 * Down * Smooth(0.06, 0.2, U);
		if (bRoll) // Kamera macht die Rolle mit: erst Blick auf die Haende am Boden, dann schraeg ueber die Schulter hoch
		{
			const double CamTilt = TiltR * Mix(0.12, 0.9, Smooth(0.22, 0.60, U));
			const FVector CamAxis = R * FMath::Cos(CamTilt) - F * FMath::Sin(CamTilt);
			View.Pitch -= 26.0 * Smooth(0.62, 0.78, U) * (1.0 - Smooth(0.88, 1.0, U)); // Blick zur abdrueckenden Hand
			const double VP = View.Pitch * Pi / 180.0, VY = View.Yaw * Pi / 180.0, VO = View.Roll * Pi / 180.0;
			const FVector C0(FMath::Cos(VP) * FMath::Cos(VY), FMath::Cos(VP) * FMath::Sin(VY), FMath::Sin(VP));
			const FVector S0(-FMath::Sin(VY), FMath::Cos(VY), 0.0);
			const FVector CF = Rotate(C0, CamAxis, TurnR);
			const FVector CS = Rotate(S0 * FMath::Cos(VO) - FVector::CrossProduct(C0, S0) * FMath::Sin(VO), CamAxis, TurnR);
			const double NewYaw = FMath::Atan2(CF.Y, CF.X);
			const FVector S1(-FMath::Sin(NewYaw), FMath::Cos(NewYaw), 0.0);
			View.Yaw = NewYaw * 180.0 / Pi;
			View.Pitch = FMath::Atan2(CF.Z, FMath::Sqrt(CF.X * CF.X + CF.Y * CF.Y)) * 180.0 / Pi;
			View.Roll = FMath::Atan2(-FVector::DotProduct(CS, FVector::CrossProduct(CF, S1)), FVector::DotProduct(CS, S1)) * 180.0 / Pi;
		}

		// Humpeln: jeder zweite Schritt sackt ab
		const double Hobble = G * Motor.Limp * Smooth(0.03, 0.2, Speed01) * FMath::Max(FMath::Sin(Phase), 0.0);
		View.Location = View.Location - Up * (7.5 * Hobble);
		View.Roll += 5.0 * Hobble;
		View.Pitch -= 2.5 * Hobble;
		// Kopf stoesst nie in die Wand
		double Pull = 0.0;
		const FVector Neck(Body.Feet.X, Body.Feet.Y, View.Location.Z);
		const FVector Out = View.Location - Neck;
		const double OutLen = Out.Size();
		if (World && !bRoll && OutLen > 0.5)
		{
			const FRayHit Hit = World->Ray(Neck, View.Location + Out / OutLen * 13.0);
			if (Hit.bHit && !Hit.bInside && FMath::Abs(Hit.Normal.Z) < 0.5) { Pull = FMath::Clamp(OutLen + 13.0 - (Hit.Point - Neck).Size(), 0.0, OutLen); }
		}
		HeadPull += (Pull - HeadPull) * Approach(Pull > HeadPull ? 38.0 : 9.0, Dt);
		if (OutLen > 0.5) { View.Location = View.Location - Out / OutLen * FMath::Min(HeadPull, OutLen); }
		// Erschuetterung
		const double Q1 = FMath::Sin(Clock * 47.0) + 0.7 * FMath::Sin(Clock * 71.0 + 1.0), Q2 = FMath::Sin(Clock * 53.0 + 2.0) + 0.7 * FMath::Sin(Clock * 83.0);
		View.Pitch += 3.2 * Shock * Q1;
		View.Yaw += 2.2 * Shock * Q2;
		View.Roll += 4.0 * Shock * FMath::Sin(Clock * 39.0 + 0.5);
		View.Pain = Clamp01(Pain);
		View.Split = Clamp01(Split);
	}

	// ================================================================ Testlevel
	static void Add(TArray<FBlock>& Out, ESurface S, double X0, double X1, double Y0, double Y1, double Z0, double Z1)
	{
		FBlock B;
		B.Center = FVector((X0 + X1) * 0.5, (Y0 + Y1) * 0.5, (Z0 + Z1) * 0.5);
		B.Size = FVector(X1 - X0, Y1 - Y0, Z1 - Z0);
		B.Surface = S;
		Out.Add(B);
	}
	static void AddCrate(TArray<FBlock>& Out, double X0, double X1, double Y0, double Y1, double H)
	{
		Add(Out, ESurface::Box, X0, X1, Y0, Y1, 0.0, H);
	}
	// Gelaender quer zur Laufrichtung (entlang Y) oder laengs (entlang X)
	static void AddRail(TArray<FBlock>& Out, bool bAlongY, double Fix, double From, double To, double Z, double H)
	{
		const double W = 3.5;
		const int32 Posts = FMath::Max(2, static_cast<int32>((To - From) / 150.0) + 1);
		for (int32 I = 0; I < Posts; ++I)
		{
			const double P = Mix(From + W, To - W, static_cast<double>(I) / (Posts - 1));
			if (bAlongY) { Add(Out, ESurface::Rail, Fix - 2.5, Fix + 2.5, P - 2.5, P + 2.5, Z, Z + H - 6.0); }
			else { Add(Out, ESurface::Rail, P - 2.5, P + 2.5, Fix - 2.5, Fix + 2.5, Z, Z + H - 6.0); }
		}
		for (int32 I = 0; I < 2; ++I)
		{
			const double Z1 = I == 0 ? Z + H : Z + H * 0.52;
			if (bAlongY) { Add(Out, ESurface::Rail, Fix - W, Fix + W, From, To, Z1 - 6.0, Z1); }
			else { Add(Out, ESurface::Rail, From, To, Fix - W, Fix + W, Z1 - 6.0, Z1); }
		}
	}
	// Stabzaun entlang Y
	static void AddFence(TArray<FBlock>& Out, double X, double Y0, double Y1, double H)
	{
		for (double Y = Y0; Y <= Y1 + 0.1; Y += 20.0) { Add(Out, ESurface::Fence, X - 1.5, X + 1.5, Y - 1.5, Y + 1.5, 0.0, H - 6.0); }
		Add(Out, ESurface::Fence, X - 4.0, X + 4.0, Y0 - 2.0, Y1 + 2.0, H - 6.0, H);
		Add(Out, ESurface::Fence, X - 3.0, X + 3.0, Y0 - 2.0, Y1 + 2.0, 15.0, 21.0);
	}
	// Treppe entlang X. Sign +1: steigt mit X, -1: faellt mit X
	static void AddStairs(TArray<FBlock>& Out, double X0, double Y0, double Y1, double H, int32 Steps, double Tread, int32 Sign, bool bRails)
	{
		const double Rise = H / Steps;
		for (int32 I = 0; I < Steps; ++I)
		{
			const int32 Level = Sign > 0 ? I + 1 : Steps - I;
			Add(Out, ESurface::Stairs, X0 + I * Tread, X0 + (I + 1) * Tread, Y0, Y1, 0.0, Rise * Level);
			if (bRails && I % 4 == 1)
			{
				for (int32 S = 0; S < 2; ++S)
				{
					const double Y = S == 0 ? Y0 + 5.0 : Y1 - 5.0;
					const double XC = X0 + (I + 0.5) * Tread;
					Add(Out, ESurface::Rail, XC - 2.5, XC + 2.5, Y - 2.5, Y + 2.5, Rise * Level, Rise * Level + 88.0);
				}
			}
		}
		if (bRails) // durchgehender, schraeger Handlauf
		{
			const double Run = Steps * Tread;
			const double Slope = FMath::Atan2(H, Run);
			for (int32 S = 0; S < 2; ++S)
			{
				const double Y = S == 0 ? Y0 + 5.0 : Y1 - 5.0;
				FBlock B;
				B.Center = FVector(X0 + Run * 0.5, Y, H * 0.5 + Rise * 0.5 + 87.0);
				B.Size = FVector(Run / FMath::Cos(Slope), 7.0, 6.0);
				B.Pitch = Slope * 180.0 / Pi * Sign;
				B.Surface = ESurface::Rail;
				Out.Add(B);
			}
		}
	}

	FVector WetCenter() { return FVector(7000.0, -1650.0, 1.0); }
	FVector WetSize() { return FVector(2200.0, 1240.0, 2.0); }

	FVector CourseStart() { return FVector(0.0, 0.0, 2.0); }

	void BuildCourse(TArray<FBlock>& Out)
	{
		Out.Reset();
		Add(Out, ESurface::Ground, -1500.0, 11000.0, -2500.0, 3000.0, -50.0, 0.0);

		// ---- Hauptlinie (Y um 0): Flow-Strecke geradeaus
		AddRail(Out, true, 900.0, -250.0, 250.0, 0.0, 100.0);
		Add(Out, ESurface::Box, 1485.0, 1515.0, -250.0, 250.0, 0.0, 95.0); // Bruestung zum Drueberschreiten
		AddCrate(Out, 2150.0, 2550.0, -200.0, 200.0, 120.0);
		AddCrate(Out, 2850.0, 3250.0, -200.0, 200.0, 230.0);
		AddCrate(Out, 3560.0, 4000.0, -200.0, 200.0, 300.0);
		AddCrate(Out, 4320.0, 4720.0, -200.0, 200.0, 300.0);
		AddStairs(Out, 4720.0, -200.0, 200.0, 300.0, 18, 30.0, -1, true);
		AddFence(Out, 5900.0, -300.0, 300.0, 200.0);
		AddCrate(Out, 6700.0, 7350.0, -220.0, 220.0, 280.0);
		AddRail(Out, true, 7000.0, -220.0, 220.0, 280.0, 95.0);
		AddCrate(Out, 7680.0, 8050.0, -220.0, 220.0, 220.0);
		AddCrate(Out, 9100.0, 9550.0, -300.0, 300.0, 300.0);
		AddStairs(Out, 9550.0, -150.0, 150.0, 300.0, 18, 30.0, -1, true);

		// ---- Uebungsreihe links (Y -900..-1500): Kaesten von 2 bis 3 Metern
		for (int32 I = 0; I < 5; ++I)
		{
			const double X = 900.0 + I * 750.0;
			AddCrate(Out, X, X + 350.0, -1500.0, -1100.0, 200.0 + I * 25.0);
		}
		// Lange Kante zum Hangeln
		AddCrate(Out, 5000.0, 5300.0, -2100.0, -900.0, 260.0);

		// ---- Treppen- und Gelaenderplatz rechts (Y 900..2200)
		AddStairs(Out, 800.0, 1000.0, 1400.0, 300.0, 18, 30.0, 1, true);
		AddCrate(Out, 1340.0, 2300.0, 1000.0, 1800.0, 300.0);
		AddRail(Out, false, 1010.0, 1340.0, 2300.0, 300.0, 100.0);
		AddRail(Out, true, 2290.0, 1020.0, 1500.0, 300.0, 100.0);
		AddCrate(Out, 2620.0, 3000.0, 1000.0, 1800.0, 230.0);
		AddStairs(Out, 3000.0, 1000.0, 1300.0, 230.0, 14, 30.0, -1, false);
		for (int32 I = 0; I < 5; ++I) // Gelaenderfolge fuer Rhythmus
		{
			const double X = 4000.0 + I * 480.0, H = 85.0 + 10.0 * (I % 3);
			if (I % 2 == 0) { AddRail(Out, true, X, 1000.0, 1500.0, 0.0, H); }
			else { Add(Out, ESurface::Box, X - 15.0, X + 15.0, 1000.0, 1500.0, 0.0, H); }
		}
		AddFence(Out, 6700.0, 1000.0, 1600.0, 180.0);
		AddFence(Out, 7400.0, 1000.0, 1600.0, 240.0);

		// ---- Lichthalle: Dach mit Schlitzen, offene Seite nach rechts, nasser Boden
		{
			const FVector C = WetCenter(), S = WetSize();
			Add(Out, ESurface::Wet, C.X - S.X * 0.5, C.X + S.X * 0.5, C.Y - S.Y * 0.5, C.Y + S.Y * 0.5, 0.0, 2.0);
			Add(Out, ESurface::Box, 5880.0, 8120.0, -2310.0, -2270.0, 0.0, 520.0);
			for (int32 I = 0; I < 8; ++I) // Pfeiler
			{
				const double X = 5900.0 + I * 314.0;
				Add(Out, ESurface::Box, X - 20.0, X + 20.0, -1030.0, -990.0, 0.0, 520.0);
			}
			Add(Out, ESurface::Box, 5880.0, 8120.0, -1035.0, -985.0, 440.0, 520.0);
			for (int32 I = 0; I < 14; ++I) // Dachplatten mit Luecken
			{
				const double X = 5880.0 + I * 160.0;
				Add(Out, ESurface::Stairs, X, X + 112.0, -2310.0, -985.0, 520.0, 540.0);
			}
			AddRail(Out, true, 6420.0, -1900.0, -1400.0, 2.0, 95.0);
			Add(Out, ESurface::Box, 6900.0, 7200.0, -1950.0, -1350.0, 0.0, 120.0);
			Add(Out, ESurface::Box, 7520.0, 7820.0, -1950.0, -1350.0, 0.0, 230.0);
		}

		// ---- Prallwand: zu hoch zum Greifen
		Add(Out, ESurface::Stairs, 3000.0, 3060.0, -2300.0, -1700.0, 0.0, 450.0);

		// ---- Fallstufen: hochklettern und seitlich herunterspringen. Ab 2.5 m (dunkle Stufen) muss gerollt werden.
		const double Heights[] = {100.0, 150.0, 200.0, 250.0, 300.0, 350.0, 400.0, 500.0};
		for (int32 I = 0; I < 8; ++I)
		{
			const double X = 4000.0 + I * 300.0;
			Add(Out, Heights[I] >= 250.0 ? ESurface::Stairs : ESurface::Box, X, X + 300.0, 2300.0, 2700.0, 0.0, Heights[I]);
		}
	}
}
