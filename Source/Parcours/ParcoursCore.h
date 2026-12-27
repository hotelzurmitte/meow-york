// Parcours - Bewegungskern. Haengt nur an CoreMinimal.h, damit er auch ausserhalb von Unreal
// getestet werden kann (Tools/Vorschau). Einheiten: cm, Sekunden, Grad. X vor, Y rechts, Z oben.
#pragma once

#include "CoreMinimal.h"

namespace ParcoursCore
{
	// ---------------------------------------------------------------- Stellschrauben
	struct FTuning
	{
		double WalkSpeed = 210.0;        // Shift gehalten
		double RunSpeed = 430.0;         // Tempo beim Loslaufen
		double SprintSpeed = 700.0;      // Tempo nach vollem Schwung
		double MomentumTime = 1.6;       // Sekunden bis zum vollen Schwung
		double JumpVelocity = 480.0;
		double Gravity = 1127.0;         // 980 * 1.15
		double VaultMaxHeight = 135.0;   // bis hier wird flankiert
		double MantleMaxHeight = 165.0;  // bis hier direkt hochgestemmt
		double GrabMaxHeight = 228.0;    // Kante ueber den Fuessen, die im Sprung noch erreicht wird
		double HangDrop = 203.0;         // Abstand Kante zu Fuessen beim Haengen
		double ShimmySpeed = 105.0;
		double CoyoteTime = 0.12;
		double JumpBuffer = 0.16;
		double Radius = 32.0;
		double Height = 180.0;

		// Rollen (Strg kurz vor dem Aufsetzen). Werte aus dem Referenzvideo geschaetzt.
		double RollMinHeight = 100.0;    // darunter wird nie gerollt
		double RollHeight = 250.0;       // ab hier ist eine Rolle noetig, sonst harte Landung
		double WorstHeight = 600.0;      // ab hier ist die harte Landung maximal schlimm
		double RollWindow = 0.50;        // so frueh vor der Landung darf Strg gedrueckt werden
		double RollLateWindow = 0.10;    // so spaet danach noch
		double RollDuration = 0.88;
		double RollSideLow = 55.0;       // Grad: so schraeg wird bei etwa 2 m ueber die Schulter gerollt
		double RollSideHigh = 28.0;      // Grad: bei 4 m und mehr gerader nach vorn
		// Aufprall auf Waende
		double BumpSpeedGround = 420.0;  // Tempo in die Wand hinein, ab dem man abprallt
		double BumpSpeedAir = 200.0;
		double MaxCatchFall = 520.0;     // schneller fallend rutschen die Haende von der Kante
		double LimpSpeed = 190.0;        // Tempo beim Humpeln direkt nach der Landung
	};

	// ---------------------------------------------------------------- Weltabfragen
	struct FRayHit
	{
		bool bHit = false;
		bool bInside = false; // Strahl startet in einem Koerper
		FVector Point = FVector::ZeroVector;
		FVector Normal = FVector::UpVector;
	};

	class IQuery
	{
	public:
		virtual ~IQuery() {}
		virtual FRayHit Ray(const FVector& A, const FVector& B) const = 0;
		virtual bool CapsuleFree(const FVector& Feet, double Radius, double Height) const = 0;
	};

	struct FLedge
	{
		bool bValid = false;
		FVector Edge = FVector::ZeroVector;   // Punkt auf der vorderen Oberkante
		FVector Normal = FVector::ForwardVector; // waagerecht, von der Wand zum Spieler
		double Height = 0.0;                  // ueber den Fuessen
		double Depth = 0.0;                   // Tiefe der Oberseite, max. 140
		double LandingZ = 0.0;                // Boden hinter dem Hindernis
		bool bStandable = false;
		bool bCanPassOver = false;
	};

	FLedge FindLedge(const IQuery& World, const FTuning& Tune, const FVector& Feet, const FVector& Dir,
		double MinHeight, double MaxHeight, double MaxDistance);

	// ---------------------------------------------------------------- Bewegung
	enum class EState : uint8 { Ground, Air, Hang, Traverse };
	enum class EMove : uint8 { None, Vault, StepUp, Mantle, Catch, ClimbUp, ClimbOver, Roll, HardLand };
	enum class ECommand : uint8 { Locomote, Jump, Kinematic, Release, Bump };

	struct FInputState
	{
		FVector MoveDir = FVector::ZeroVector; // Welt, waagerecht, Laenge 0..1
		double Forward = 0.0;
		double Right = 0.0;
		double Yaw = 0.0;
		double Pitch = 0.0;
		bool bJumpPressed = false;
		bool bJumpHeld = false;
		bool bDropPressed = false;
		bool bWalk = false;
	};

	struct FBodyState
	{
		FVector Feet = FVector::ZeroVector;
		FVector Velocity = FVector::ZeroVector;
		bool bGrounded = true;
	};

	struct FOutput
	{
		ECommand Command = ECommand::Locomote;
		FVector Feet = FVector::ZeroVector;     // bei Kinematic
		FVector Velocity = FVector::ZeroVector; // bei Jump, Release und Bump
		FVector Steer = FVector::ZeroVector;    // Laufrichtung fuer Locomote und Bump
		double MaxSpeed = 430.0;
		double Damage = 0.0; // 0..100, nur im Bild der harten Landung. Noch ohne Lebenspunkte dahinter.
	};

	struct FTraverse
	{
		EMove Move = EMove::None;
		FLedge Ledge;
		FVector P0 = FVector::ZeroVector, V0 = FVector::ZeroVector;
		FVector P1 = FVector::ZeroVector, V1 = FVector::ZeroVector;
		double MidZ = 0.0, MidU = 0.5;
		double Time = 0.0, Duration = 1.0;
		double Tilt = 0.0;     // Grad, Schraeglage der Rolle
		double Power = 0.0;    // 0..1, Wucht der harten Landung
		double HandSide = 1.0; // welche Hand beim Flankieren stuetzt

		double U() const;
		FVector Eval() const;
	};

	class FMotor
	{
	public:
		FTuning Tune;
		EState State = EState::Air;
		FTraverse Trav;
		FLedge Hang;
		FLedge Ahead;             // Kante, nach der im Sprung gegriffen wird
		double Momentum = 0.0;    // 0..1
		double HangTime = 0.0;
		double ShimmyPhase = 0.0;
		double LandDrop = 0.0;    // Hoehenunterschied der letzten Landung in cm
		double Hurt = 0.0;        // 0..1, Schwere der harten Landung, nur in diesem Bild gesetzt
		double Limp = 0.0;        // 0..1, wie stark gerade gehumpelt wird
		double WallHit = 0.0;     // 0..1, Wucht eines Wandaufpralls, nur in diesem Bild gesetzt
		FVector WallPoint = FVector::ZeroVector, WallNormal = FVector::ForwardVector;
		bool bSettle = false;     // Kletterbewegung endete in diesem Bild auf den Fuessen
		double LandImpact = 0.0;  // Fallgeschwindigkeit im Moment der Landung, sonst 0

		FOutput Step(double Dt, const IQuery& World, const FInputState& In, const FBodyState& Body);
		void Reset();

	private:
		double Buffer = 0.0, Coyote = 0.0, GrabLock = 0.0, LastFallSpeed = 0.0;
		bool bWasGrounded = false;
		double VaultSide = 1.0;
		double SupportZ = 0.0, RollBuffer = 0.0, HurtDelay = 0.0, PendingHurt = 0.0, LimpTime = 0.0, LimpTotal = 1.0;
		bool bHasSupport = false, bNoGrab = false;
		double BumpLock = 0.0, Absorb = 0.0;
		FVector LastFlat = FVector::ZeroVector;

		FOutput BeginRoll(const IQuery& World, const FBodyState& Body, const FInputState& In);
		FOutput BeginHardLand(const IQuery& World, const FBodyState& Body, const FInputState& In, double Power);
		bool TryBump(double Dt, const IQuery& World, const FBodyState& Body, bool bWantsUp, FOutput& O);
		FOutput Begin(EMove Move, const FLedge& Ledge, const FBodyState& Body, const FInputState& In);
	};

	// ---------------------------------------------------------------- Koerper und Kamera
	enum class EShape : uint8 { Cylinder, Sphere, Box };
	enum class ETint : uint8 { Skin, Sleeve, Pants, Shoe };

	struct FPart
	{
		EShape Shape = EShape::Cylinder;
		ETint Tint = ETint::Skin;
		FVector A = FVector::ZeroVector; // Achse von A nach B
		FVector B = FVector::ZeroVector;
		FVector Side = FVector::RightVector; // nur Box
		double RadiusSide = 5.0;             // halbe Breite entlang Side
		double RadiusUp = 5.0;               // halbe Dicke
		bool bShadowOnly = false;            // Kopf: nur Schatten, steckt in der Kamera
	};

	struct FView
	{
		FVector Location = FVector::ZeroVector;
		double Pitch = 0.0, Yaw = 0.0, Roll = 0.0;
		double Pain = 0.0;  // 0..1: Bild wird grau und unscharf
		double Split = 0.0; // 0..1: kurze RGB-Aufsplittung
	};

	class FRig
	{
	public:
		double CameraShake = 1.0; // 0 = ruhig, 1 = Bodycam
		TArray<FPart> Parts;      // Anzahl und Reihenfolge bleiben konstant
		FView View;

		// Ereignisse dieses Bildes, fuer Staub und spaeter Geraeusche
		int32 StepFoot = -1; // 0 links, 1 rechts
		FVector StepPoint = FVector::ZeroVector;
		bool bTouch[2] = {false, false};
		FVector TouchPoint[2] = {FVector::ZeroVector, FVector::ZeroVector};

		void Update(double Dt, const FMotor& Motor, const FInputState& In, const FBodyState& Body, const IQuery* World = nullptr);
		void Reset() { bInit = false; }

	private:
		bool bInit = false;
		double Clock = 0.0, Phase = 0.0;
		FVector Root = FVector::ZeroVector;
		double BodyYaw = 0.0, ViewYaw = 0.0, ViewPitch = 0.0, StrafeRoll = 0.0;
		double WGround = 1.0, WAir = 0.0, WHang = 0.0, WTrav = 0.0;
		double Contact[2] = {0.0, 0.0}, ContactRamp[2] = {0.0, 0.0};
		FVector ContactPoint[2], ContactDir[2];
		double Reach = 0.0;
		FVector ReachPoint[2];
		FVector BumpPoint = FVector::ZeroVector, BumpNormal = FVector::ForwardVector, VelLag = FVector::ZeroVector;
		double Dip = 0.0, DipVel = 0.0;
		double Kick = 0.0, KickVel = 0.0;
		double Speed01 = 0.0;
		double Brace = 0.0, RollBlend = 0.0, BumpTime = 0.0, BumpLean = 0.0, HeadPull = 0.0, SwayF = 0.0, SwayR = 0.0, Recoil = 0.0, ArmPull[2] = {0.0, 0.0}, Shock = 0.0, Pain = 0.0, Split = 0.0;
	};

	// ---------------------------------------------------------------- Testlevel
	enum class ESurface : uint8 { Ground, Box, Stairs, Fence, Rail, Wet };

	struct FBlock
	{
		FVector Center;
		FVector Size;
		double Pitch = 0.0; // Grad, positiv = steigt mit X
		ESurface Surface;
	};

	void BuildCourse(TArray<FBlock>& Out);
	FVector CourseStart();

	// Nasse Flaeche in der Lichthalle: Mitte und Groesse, fuer die Planar Reflection
	FVector WetCenter();
	FVector WetSize();
}
