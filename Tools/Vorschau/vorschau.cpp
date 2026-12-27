// Testlauf ohne Unreal: Bot laeuft die Strecke mit dem echten Bewegungskern ab.
//   ./vorschau test                 -> Protokoll und Pruefungen
//   ./vorschau video w h fps        -> rohe rgb24-Bilder auf stdout
#include "../../Source/Parcours/ParcoursCore.h"
#include "../../Source/Parcours/ParcoursDust.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <algorithm>
using namespace ParcoursCore;
typedef FVector V3;
static double dot(const V3& a, const V3& b) { return V3::DotProduct(a, b); }

struct World : IQuery {
	TArray<FBlock> B;
	World() { BuildCourse(B); }
	static bool slab(const FBlock& b, const V3& o, const V3& d, double& t, V3& n, bool& in) {
		if (b.Pitch != 0) { // in die gedrehte Kiste umrechnen
			double c = std::cos(b.Pitch * M_PI / 180), s = std::sin(b.Pitch * M_PI / 180); V3 q = o - b.Center; FBlock k = b; k.Pitch = 0; k.Center = V3();
			if (!slab(k, V3(q.X * c + q.Z * s, q.Y, -q.X * s + q.Z * c), V3(d.X * c + d.Z * s, d.Y, -d.X * s + d.Z * c), t, n, in)) return false;
			n = V3(n.X * c - n.Z * s, n.Y, n.X * s + n.Z * c); return true;
		}
		double t0 = -1e30, t1 = 1e30; int ax = 0; double sg = 1;
		const double *O = &o.X, *D = &d.X, *C = &b.Center.X, *S = &b.Size.X;
		for (int i = 0; i < 3; i++) {
			double lo = C[i] - S[i] * .5 - O[i], hi = C[i] + S[i] * .5 - O[i];
			if (std::fabs(D[i]) < 1e-9) { if (lo > 0 || hi < 0) return false; continue; }
			double a = lo / D[i], c = hi / D[i], s = -1; if (a > c) { std::swap(a, c); s = 1; }
			if (a > t0) { t0 = a; ax = i; sg = s; }
			if (c < t1) t1 = c;
			if (t0 > t1) return false;
		}
		if (t1 < 0) return false;
		in = t0 < 0; t = in ? 0 : t0; n = V3(ax == 0 ? sg : 0, ax == 1 ? sg : 0, ax == 2 ? sg : 0);
		return true;
	}
	FRayHit Ray(const V3& a, const V3& b) const override {
		FRayHit h; double best = 1.0;
		for (auto& k : B) { double t; V3 n; bool in; if (slab(k, a, b - a, t, n, in) && t <= best) { best = t; h.bHit = true; h.bInside = in; h.Normal = n; } }
		if (h.bHit) h.Point = a + (b - a) * best;
		return h;
	}
	const FBlock* Hit(const V3& f, double R, double H) const {
		const FBlock* top = nullptr;
		for (auto& k : B) {
			if (k.Pitch != 0) continue;
			double z0 = k.Center.Z - k.Size.Z * .5, z1 = k.Center.Z + k.Size.Z * .5;
			if (f.Z >= z1 - 1e-6 || f.Z + H <= z0) continue;
			double dx = std::max(std::fabs(f.X - k.Center.X) - k.Size.X * .5, 0.0), dy = std::max(std::fabs(f.Y - k.Center.Y) - k.Size.Y * .5, 0.0);
			if (dx * dx + dy * dy < R * R && (!top || z1 > top->Center.Z + top->Size.Z * .5)) top = &k;
		}
		return top;
	}
	bool CapsuleFree(const V3& f, double R, double H) const override { return !Hit(f, R, H); }
};
static double topOf(const FBlock* b) { return b->Center.Z + b->Size.Z * .5; }

// Ersatz fuer Unreals CharacterMovement
struct Sim {
	World W; FMotor M; FRig Rig; FBodyState Bd; FInputState In; double maxSpeed = 430; V3 Steer;
	Sim() { Bd.Feet = CourseStart(); }
	void step(double dt) {
		FOutput o = M.Step(dt, W, In, Bd); maxSpeed = o.MaxSpeed;
		if (o.Command == ECommand::Kinematic) { Bd.Velocity = (o.Feet - Bd.Feet) / dt; Bd.Feet = o.Feet; Bd.bGrounded = false; }
		else {
			if (o.Command == ECommand::Release) { Bd.Feet = o.Feet; Bd.Velocity = o.Velocity; Bd.bGrounded = false; }
			Steer = o.Steer; if (o.Command == ECommand::Bump) { V3 z = o.Velocity; if (Bd.bGrounded) z.Z = 0; Bd.Velocity = z; }
			if (o.Command == ECommand::Jump) { Bd.Velocity = o.Velocity; Bd.bGrounded = false; }
			move(dt);
		}
		Rig.Update(dt, M, In, Bd, &W);
	}
	void move(double dt) {
		V3& v = Bd.Velocity; V3 want = Steer * maxSpeed, h(v.X, v.Y, 0), d = want - h;
		double a = (Bd.bGrounded ? 2200 : 700) * dt; if (d.Size() > a) d = d * (a / d.Size());
		v.X += d.X; v.Y += d.Y;
		const double R = M.Tune.Radius, H = M.Tune.Height;
		for (int ax = 0; ax < 2; ax++) {
			V3 n = Bd.Feet; (ax ? n.Y : n.X) += (ax ? v.Y : v.X) * dt;
			V3 body = n; if (!Bd.bGrounded) body.Z += 12; // runde Unterseite der Kapsel
			const FBlock* b = W.Hit(body, R, H - 12);
			if (b && Bd.bGrounded && topOf(b) - n.Z <= 45) { V3 u = n; u.Z = topOf(b); if (!W.Hit(u, R, H)) { Bd.Feet = u; continue; } }
			if (b) { (ax ? v.Y : v.X) = 0; continue; }
			Bd.Feet = n;
		}
		if (Bd.bGrounded) {
			double z = Bd.Feet.Z; V3 p = Bd.Feet; p.Z = z - 45; const FBlock* b = W.Hit(p, R * .5, 40);
			if (b && topOf(b) <= z + 1e-3) { Bd.Feet.Z = topOf(b); v.Z = 0; } else Bd.bGrounded = false;
		} else {
			v.Z -= M.Tune.Gravity * dt; V3 n = Bd.Feet; n.Z += v.Z * dt; const FBlock* b = W.Hit(n, R * .8, H);
			if (b && v.Z <= 0) { n.Z = topOf(b); v.Z = 0; Bd.bGrounded = true; } else if (b) { v.Z = 0; n.Z = Bd.Feet.Z; }
			Bd.Feet = n;
		}
	}
	bool obstacleAhead(double dist) {
		for (double h = 50; h < 170; h += 4) { auto r = W.Ray(Bd.Feet + V3(0, 0, h), Bd.Feet + V3(dist, 0, h)); if (r.bHit) return true; }
		return false;
	}
};

static const char* MN[] = {"-", "Flanke", "Aufschwung", "Hochstemmen", "Greifen", "Hochziehen", "Drueberklettern", "Rolle", "Harte Landung"};

// Bot auf der Hauptlinie: haelt W, drueckt Leertaste vor Hindernissen und Kanten
static void bot(Sim& s, double t) {
	FInputState& I = s.In; bool was = I.bJumpHeld;
	I.Forward = 1; I.Right = 0; I.MoveDir = V3(1, std::max(-0.3, std::min(0.3, -s.Bd.Feet.Y / 200)), 0); I.MoveDir = I.MoveDir / I.MoveDir.Size();
	I.Yaw = 5 * std::sin(t * .9) * (s.M.State == EState::Ground); 
	double sp = s.Bd.Velocity.Size();
	bool gap = s.Bd.bGrounded && s.Bd.Feet.Z > 100 && !s.W.Ray(s.Bd.Feet + V3(45, 0, 20), s.Bd.Feet + V3(45, 0, -60)).bHit;
	bool wall = s.Bd.bGrounded && s.obstacleAhead(60 + sp * .26);
	bool want = wall || gap || (was && s.M.State != EState::Ground);
	I.bJumpPressed = want && !was; I.bJumpHeld = want;
	double wantP = s.M.State == EState::Ground ? -9 : (s.M.State == EState::Air ? -13 : -6);
	if (s.M.Ahead.bValid && s.M.Ahead.Height > 160) wantP = 6;
	I.Pitch += (wantP - I.Pitch) * .06;
}

// Vorfuehrung der Landungen: 0 = Rolle aus 3.5 m, 1 = harte Landung aus 3.5 m, 2 = 2 m ohne Rolle
static void fallBot(Sim& s, double t, int kind) {
	if (kind == 5) { // durch die Lichthalle
		FInputState& I = s.In; if (t <= 0) { s = Sim(); s.Bd.Feet = V3(5480, -1650, 0); I.Pitch = -4; } double sp = s.Bd.Velocity.Size(); bool was = I.bJumpHeld;
		bool gap = s.Bd.bGrounded && s.Bd.Feet.Z > 60 && !s.W.Ray(s.Bd.Feet + V3(45, 0, 20), s.Bd.Feet + V3(45, 0, -60)).bHit; bool want = (s.Bd.bGrounded && s.obstacleAhead(60 + sp * .26)) || gap || (was && s.M.State != EState::Ground);
		I.Forward = 1; I.MoveDir = V3(1, 0, 0); I.bJumpPressed = want && !was; I.bJumpHeld = want; I.Yaw = 9 * std::sin(t * 1.1); return;
	}
	if (kind >= 3) { // 3 = Wand im Lauf, 4 = Wand im Sprung
		FInputState& I = s.In; if (t <= 0) { s = Sim(); s.Bd.Feet = V3(2250, -2000, 0); I.Pitch = -6; } bool j = kind == 4 && s.Bd.Feet.X > 2720 && t < 2.2; bool go = t < 1.9;
		I.Forward = go; I.MoveDir = V3(go, 0, 0); I.bJumpPressed = j && !I.bJumpHeld; I.bJumpHeld = j; return;
	}
	FInputState& I = s.In; if (t <= 0) { s = Sim(); s.Bd.Feet = V3(kind == 2 ? 4750 : 5650, kind == 2 ? 2560 : 2660, kind == 2 ? 200 : 350); s.In.Yaw = -90; s.In.Pitch = -8; }
	I.Forward = 1; I.MoveDir = V3(0, -1, 0); I.Yaw = -90; I.bJumpPressed = false; I.bJumpHeld = false;
	bool air = s.M.State == EState::Air && s.Bd.Velocity.Z < -200; I.bDropPressed = kind != 1 && air && s.Bd.Feet.Z < -s.Bd.Velocity.Z * .15;
}

// ------------------------------------------------------------ Raytracer
struct Prim { FPart P; V3 ax, u, w; double L; V3 lo, hi; };
struct Img { int w, h; std::vector<uint8_t> px; };
static bool hitPart(const Prim& p, const V3& o, const V3& d, double& t, V3& n) {
	double r = p.P.RadiusSide;
	if (p.P.Shape == EShape::Sphere) { V3 q = o - p.P.A; double b = dot(q, d), c = dot(q, q) - r * r, k = b * b - c; if (k < 0) return false; double x = -b - std::sqrt(k); if (x < .5 || x > t) return false; t = x; n = (q + d * x) / r; return true; }
	if (p.P.Shape == EShape::Box) {
		V3 c = (p.P.A + p.P.B) * .5, q = o - c; double O[3] = {dot(q, p.ax), dot(q, p.u), dot(q, p.w)}, D[3] = {dot(d, p.ax), dot(d, p.u), dot(d, p.w)}, S[3] = {p.L * .5, p.P.RadiusSide, p.P.RadiusUp};
		double a = -1e30, e = 1e30; int k = 0; double sg = 1;
		for (int i = 0; i < 3; i++) { double iv = 1 / (std::fabs(D[i]) < 1e-9 ? 1e-9 : D[i]), x = (-S[i] - O[i]) * iv, y = (S[i] - O[i]) * iv, s = -1; if (x > y) { std::swap(x, y); s = 1; } if (x > a) { a = x; k = i; sg = s; } e = std::min(e, y); }
		if (a > e || a < .5 || a > t) return false; t = a; n = (k == 0 ? p.ax : k == 1 ? p.u : p.w) * sg; return true;
	}
	V3 q = o - p.P.A; double da = dot(d, p.ax), qa = dot(q, p.ax); V3 dd = d - p.ax * da, qq = q - p.ax * qa; double A = dot(dd, dd), B = dot(dd, qq), C = dot(qq, qq) - r * r, k = B * B - A * C;
	if (k < 0 || A < 1e-12) return false; double x = (-B - std::sqrt(k)) / A, y = qa + da * x;
	if (x < .5 || x > t) return false;
	if (y < 0 || y > p.L) { double e = y < 0 ? 0 : p.L; if (std::fabs(da) < 1e-9) return false; x = (e - qa) / da; if (x < .5 || x > t) return false; V3 z = qq + dd * x; if (dot(z, z) > r * r) return false; t = x; n = p.ax * (y < 0 ? -1.0 : 1.0); return true; }
	t = x; n = (qq + dd * x) / r; return true;
}
static V3 nrm(const V3& v) { return v / v.Size(); }
static const V3 SUN = nrm(V3(-.45, .55, .85));
static double hash(int x, int y, int z) { uint32_t h = x * 374761393u + y * 668265263u + z * 2147483647u; h = (h ^ (h >> 13)) * 1274126177u; return ((h ^ (h >> 16)) & 0xffff) / 65535.0; }

static void render(const Sim& s, Img& im, double fovH, int frame, bool outside) {
	const FView& v = s.Rig.View; const double D = M_PI / 180;
	V3 f(std::cos(v.Pitch * D) * std::cos(v.Yaw * D), std::cos(v.Pitch * D) * std::sin(v.Yaw * D), std::sin(v.Pitch * D)), r(-std::sin(v.Yaw * D), std::cos(v.Yaw * D), 0), eye = v.Location;
	if (outside) { eye = s.Bd.Feet + V3(-40, -330, 150); f = nrm(s.Bd.Feet + V3(20, 0, 100) - eye); r = nrm(V3(-f.Y, f.X, 0)); }
	V3 u = V3::CrossProduct(f, r); double ro = outside ? 0 : v.Roll * D; V3 r2 = r * std::cos(ro) - u * std::sin(ro), u2 = r * std::sin(ro) + u * std::cos(ro);
	std::vector<Prim> P;
	for (auto& p : s.Rig.Parts) { Prim q; q.P = p; V3 a = p.B - p.A; q.L = a.Size(); q.ax = q.L > 1e-6 ? a / q.L : V3(0, 0, 1); q.u = nrm(p.Side - q.ax * dot(p.Side, q.ax)); q.w = V3::CrossProduct(q.ax, q.u); P.push_back(q); }
	V3 bc = s.Bd.Feet + V3(0, 0, 100); double br2 = 175.0 * 175.0;
	std::vector<const FBlock*> bl; for (auto& b : s.W.B) bl.push_back(&b);
	auto scene = [&](const V3& o, const V3& d, double& t, V3& n, int& id, bool shadow) {
		id = -1;
		for (size_t i = 0; i < bl.size(); i++) { double k; V3 m; bool in; if (World::slab(*bl[i], o, d, k, m, in) && !in && k > .01 && k < t) { t = k; n = m; id = (int)i; if (shadow) return; } }
		V3 q = o - bc; double b = dot(q, d), c = dot(q, q) - br2; if (b * b - c < 0) return;
		for (size_t i = 0; i < P.size(); i++) { if (P[i].P.bShadowOnly && !shadow && !outside) continue; if (hitPart(P[i], o, d, t, n)) { id = 100000 + (int)i; if (shadow) return; } }
	};
	static const double SC[5][3] = {{.36, .37, .39}, {.62, .62, .60}, {.46, .48, .52}, {.20, .38, .52}, {.85, .36, .10}}, TC[4][3] = {{.78, .53, .40}, {.16, .17, .20}, {.22, .25, .32}, {.88, .88, .86}};
	im.px.resize(im.w * im.h * 3); double half = fovH * .5 * D; int nt = 2; std::vector<std::thread> th;
	for (int T = 0; T < nt; T++) th.emplace_back([&, T] {
		for (int y = T; y < im.h; y += nt) for (int x = 0; x < im.w; x++) {
			double px = (x + .5 - im.w * .5) / (im.w * .5), py = -(y + .5 - im.h * .5) / (im.w * .5), rr = std::sqrt(px * px + py * py), c[3];
			double th2 = rr * half; V3 d; // Fischauge (gleichwinklig)
			if (rr < 1e-9) d = f; else d = f * std::cos(th2) + (r2 * (px / rr) + u2 * (py / rr)) * std::sin(th2);
			double t = 1e9; V3 n; int id; scene(eye, d, t, n, id, false);
			double sky[3] = {.55 + .25 * (1 - std::max(d.Z, 0.0)), .70 + .16 * (1 - std::max(d.Z, 0.0)), .92};
			if (id < 0) { double g = std::pow(std::max(dot(d, SUN), 0.0), 60) * .9; for (int k = 0; k < 3; k++) c[k] = sky[k] + g; }
			else {
				V3 p = eye + d * t; double st = 1e9; V3 sn; int si; double nl = std::max(dot(n, SUN), 0.0);
				if (nl > 0) { scene(p + n * .6, SUN, st, sn, si, true); if (si >= 0) nl = 0; }
				const double* a = id >= 100000 ? TC[(int)P[id - 100000].P.Tint] : SC[(int)bl[id]->Surface]; double m = 1;
				if (id < 100000) { double e = 1; double w = bl[id]->Surface == ESurface::Ground ? 200 : 100; double gx = std::fabs(n.Z) > .5 ? p.X : (std::fabs(n.X) > .5 ? p.Y : p.X), gy = std::fabs(n.Z) > .5 ? p.Y : p.Z; double fx = std::fabs(gx / w - std::floor(gx / w + .5)) * w, fy = std::fabs(gy / w - std::floor(gy / w + .5)) * w; if (bl[id]->Surface <= ESurface::Box && std::min(fx, fy) < 1.2 + t * .0015) e = .86; m = e; }
				double amb = .42 + .16 * n.Z, fog = 1 - std::exp(-t / 16000);
				for (int k = 0; k < 3; k++) { double l = a[k] * m * (amb * (k == 2 ? 1.12 : 1) + nl * (k == 2 ? .82 : .95)); c[k] = l * (1 - fog) + sky[k] * fog; }
			}
			double vg = outside ? 1 : 1 - .42 * rr * rr, gr = outside ? 0 : (hash(x, y, frame) - .5) * .045;
			for (int k = 0; k < 3; k++) { double q = c[k] * vg * 1.08; q = std::pow(std::max(q, 0.0), .92) + gr; im.px[(y * im.w + x) * 3 + k] = (uint8_t)(std::min(std::max(q, 0.0), 1.0) * 255); }
		}
	});
	for (auto& t : th) t.join();
	if (outside || (v.Pain < .02 && v.Split < .02)) return;
	// Nachbearbeitung der harten Landung: unscharf, grau, RGB-Versatz
	int rad = (int)(v.Pain * v.Pain * im.w / 130.0); std::vector<uint8_t> a = im.px, b2(a.size());
	for (int pass = 0; pass < 2 && rad > 0; pass++) {
		for (int y = 0; y < im.h; y++) for (int k = 0; k < 3; k++) { int sum = 0, n = 0; for (int x = -rad; x < im.w; x++) { if (x + rad < im.w) { sum += a[(y * im.w + x + rad) * 3 + k]; n++; } if (x - rad - 1 >= 0) { sum -= a[(y * im.w + x - rad - 1) * 3 + k]; n--; } if (x >= 0) b2[(y * im.w + x) * 3 + k] = sum / n; } }
		for (int x = 0; x < im.w; x++) for (int k = 0; k < 3; k++) { int sum = 0, n = 0; for (int y = -rad; y < im.h; y++) { if (y + rad < im.h) { sum += b2[((y + rad) * im.w + x) * 3 + k]; n++; } if (y - rad - 1 >= 0) { sum -= b2[((y - rad - 1) * im.w + x) * 3 + k]; n--; } if (y >= 0) a[(y * im.w + x) * 3 + k] = sum / n; } }
	}
	double g = std::min(v.Pain * 1.25, 1.0);
	for (size_t i = 0; i < a.size(); i += 3) { double l = .3 * a[i] + .59 * a[i + 1] + .11 * a[i + 2]; for (int k = 0; k < 3; k++) a[i + k] = (uint8_t)(a[i + k] + (l * .92 - a[i + k]) * g); }
	int off = (int)(v.Split * im.w / 45.0);
	for (int y = 0; y < im.h; y++) for (int x = 0; x < im.w; x++) { size_t o = (y * im.w + x) * 3; im.px[o] = a[(y * im.w + std::min(x + off, im.w - 1)) * 3]; im.px[o + 1] = a[o + 1]; im.px[o + 2] = a[(y * im.w + std::max(x - off, 0)) * 3 + 2]; }
}

#include "bild.h"

int main(int ac, char** av) {
	std::string mode = ac > 1 ? av[1] : "test"; const double dt = 1 / 120.0; int bad = 0;
	auto check = [&](bool ok, const char* what) { printf("%s  %s\n", ok ? "OK    " : "FEHLER", what); bad += !ok; };
	if (mode == "test") {
		Sim s; EState last = EState::Air; EMove lm = EMove::None; double T = 0, worstCam = 0, worstHand = 0; V3 pc, ph[2]; bool have = false; int cnt[9] = {0}, bumps = 0; double finish = -1;
		for (; T < 60; T += dt) {
			bot(s, T); s.step(dt); if (s.M.WallHit > 0) { bumps++; printf("%5.2fs Aufprall x=%.0f z=%.0f\n", T, s.Bd.Feet.X, s.Bd.Feet.Z); } bool nt = s.M.State == EState::Traverse && (last != EState::Traverse || s.M.Trav.Time <= 0);
			if (nt) { lm = s.M.Trav.Move; cnt[(int)lm]++; printf("%5.2fs x=%5.0f z=%4.0f %-15s Hoehe %3.0f Dauer %.2f Schwung %.2f\n", T, s.Bd.Feet.X, s.Bd.Feet.Z, MN[(int)lm], s.M.Trav.Ledge.Height, s.M.Trav.Duration, s.M.Momentum); }
			last = s.M.State;
			V3 c = s.Rig.View.Location; if (have) { double q = ((c - pc).Size()) / dt; if (q > worstCam) { worstCam = q; if (getenv("TRACE")) printf("  Kamera %.0f t%.3f st%d %s u%.2f\n", q, T, (int)s.M.State, MN[(int)s.M.Trav.Move], s.M.Trav.U()); } }
			int k = 0; for (auto& p : s.Rig.Parts) if (p.Shape == EShape::Box && p.Tint == ETint::Skin && k < 2) { V3 rel = p.A - c; if (have) { double q = (rel - ph[k]).Size() / dt; if (getenv("TRACE") && q > 1300) printf("  Hand%d %.0f cm/s t%.3f st%d %s u%.2f\n", k, q, T, (int)s.M.State, MN[(int)s.M.Trav.Move], s.M.Trav.U()); worstHand = std::max(worstHand, q); } ph[k++] = rel; }
			pc = c; have = true;
			if (std::isnan(c.X)) { puts("NaN"); return 1; }
			if (s.Bd.Feet.X > 10300) { finish = T; break; }
		}
		printf("Ziel nach %.1fs, max Kameratempo %.0f cm/s, max Handtempo relativ %.0f cm/s\n", finish, worstCam, worstHand);
		check(finish > 0, "Hauptlinie bis zum Ziel"); check(bumps == 0, "Kein falscher Aufprall auf der Strecke"); check(cnt[1] >= 2, "Flanken ueber Gelaender"); check(cnt[4] >= 1 && cnt[5] >= 1, "Greifen und Hochziehen"); 
		check(worstCam < 1500, "Kamera springt nie"); check(worstHand < 2200, "Haende springen nie");
		for (int i = 0; i < 5; i++) for (int run = 0; run < 2; run++) { // jeder Kasten, aus dem Stand und mit Anlauf
			Sim q; double X = 900 + i * 750, H = 200 + i * 25; q.Bd.Feet = V3(run ? X - 340 : X - 60, -1300, 0); bool up = false; bool hang = false;
			for (double t = 0; t < 6 && !up; t += dt) { q.In.Forward = 1; q.In.MoveDir = V3(1, 0, 0); bool w = q.Bd.Feet.X > X - 200 && (t > .1); q.In.bJumpPressed = w && !q.In.bJumpHeld; q.In.bJumpHeld = w; q.step(dt); if (getenv("TRACE") && run && ((int)(t * 120)) % 12 == 0) printf("  t%.2f x%.0f z%.0f vx%.0f vz%.0f st%d a%d h%.0f\n", t, q.Bd.Feet.X - X, q.Bd.Feet.Z, q.Bd.Velocity.X, q.Bd.Velocity.Z, (int)q.M.State, q.M.Ahead.bValid, q.M.Ahead.Height); hang |= q.M.State == EState::Hang; up = q.Bd.bGrounded && q.Bd.Feet.Z > H - 1; }
			char b[90]; snprintf(b, 90, "Kasten %.2f m, %s%s", H / 100, run ? "mit Anlauf" : "aus dem Stand", hang ? " (gegriffen)" : ""); check(up, b);
		}
		for (int i = 0; i < 2; i++) { Sim q; double X = i ? 7400 : 6700; q.Bd.Feet = V3(X - 60, 1300, 0); bool over = false; for (double t = 0; t < 6; t += dt) { bool w = t > .1 && q.Bd.Feet.X < X; q.In.Forward = 1; q.In.MoveDir = V3(1, 0, 0); q.In.bJumpPressed = w && !q.In.bJumpHeld; q.In.bJumpHeld = w; q.step(dt); if (q.Bd.bGrounded && q.Bd.Feet.X > X + 40) { over = q.Bd.Feet.Z < 1; break; } } check(over, i ? "Zaun 2.40 m aus dem Stand" : "Zaun 1.80 m aus dem Stand"); }
		{ Sim q; q.Bd.Feet = V3(4930, -1500, 0); double y0 = 0; bool dropped = false; // hangeln
			for (double t = 0; t < 5; t += dt) { bool h = t > .1 && t < 1.2; q.In.Forward = t < .3 ? 1 : 0; q.In.MoveDir = V3(t < .3 ? 1 : 0, 0, 0); q.In.bJumpPressed = h && !q.In.bJumpHeld; q.In.bJumpHeld = h; q.In.Right = t > 1.5 && t < 3.5 ? 1 : 0; q.In.bDropPressed = t > 4 && !dropped; if (t > 4) dropped = true; if (t < 1.5) y0 = q.Bd.Feet.Y; q.step(dt); if (t > 3.4 && t < 3.41) { check(q.M.State == EState::Hang, "Haengen bleiben"); check(q.Bd.Feet.Y - y0 > 150, "Seitlich hangeln"); } }
			check(q.Bd.bGrounded && q.Bd.Feet.Z < 1, "Loslassen und landen"); }
		{ Sim q; q.Bd.Feet = V3(600, 1200, 0); bool trav = false; for (double t = 0; t < 4; t += dt) { q.In.Forward = 1; q.In.MoveDir = V3(1, 0, 0); q.In.bJumpHeld = true; q.step(dt); trav |= q.M.State == EState::Traverse; if (q.Bd.Feet.Z > 299) break; } check(q.Bd.Feet.Z > 299 && !trav, "Treppe loest kein Klettern aus"); }
		// Prallwand 4.5 m: im Lauf, im Sprung mit gehaltener Leertaste
		for (int k = 0; k < 2; k++) { Sim q; q.Bd.Feet = V3(2300, -2000, 0); double hit = 0, back = 0, minX = 1e9; bool grab = false; int n = 0; double cam = 0; V3 pc;
			for (double t = 0; t < 3.2; t += dt) { bool j = k && q.Bd.Feet.X > 2720; q.In.Forward = 1; q.In.MoveDir = V3(1, 0, 0); q.In.bJumpPressed = j && !q.In.bJumpHeld; q.In.bJumpHeld = j; q.step(dt); if (q.M.WallHit > 0) { n++; hit = std::max(hit, q.M.WallHit); minX = q.Bd.Feet.X; } if (n) back = std::max(back, minX - q.Bd.Feet.X); grab |= q.M.State == EState::Hang || q.M.State == EState::Traverse; V3 c = q.Rig.View.Location; if (t > .1) cam = std::max(cam, (c - pc).Size() / dt); pc = c; if (c.X > 2999) bad++; }
			char b[120]; snprintf(b, 120, "Wand 4.5 m im %s: Wucht %.2f, %.0f cm zurueck, %d Aufprall, Kamera max %.0f", k ? "Sprung" : "Lauf", hit, back, n, cam); check(hit > .3 && back > 8 && !grab && n <= 2 && cam < 1500, b); }
		// Fallstufen: von jeder Hoehe herunterlaufen, mit und ohne Strg
		double HT[] = {100, 150, 200, 250, 300, 350, 400, 500};
		for (int i = 0; i < 8; i++) for (int k = 0; k < 3; k++) { // 0 ohne, 1 rechtzeitig, 2 zu frueh
			Sim q; q.Bd.Feet = V3(4050 + i * 300, 2480, HT[i]); q.In.Yaw = -90; double hurt = 0, dmg = 0; bool roll = false; double tr = -1, t1 = -1, vEnd = 0; double left = -1; V3 pc; double cam = 0;
			for (double t = 0; t < 5; t += dt) {
				q.In.Forward = 1; q.In.MoveDir = V3(0, -1, 0); bool air = q.M.State == EState::Air && q.Bd.Feet.Z < HT[i] - 2; if (air && left < 0) left = t;
				bool near = q.Bd.Velocity.Z < 0 && q.Bd.Feet.Z < -q.Bd.Velocity.Z * .2 + 3;
				static bool done; if (t == 0) done = false; bool pr = k && air && !done && (k == 1 ? near : t - left < .02); if (pr) done = true; q.In.bDropPressed = pr;
				q.step(dt); hurt = std::max(hurt, q.M.Hurt); if (q.M.State == EState::Traverse && q.M.Trav.Move == EMove::Roll) { if (!roll) tr = t; roll = true; } else if (roll && t1 < 0) { t1 = t; vEnd = q.Bd.Velocity.Size2(); }
				V3 c = q.Rig.View.Location; if (t > .2) cam = std::max(cam, (c - pc).Size() / dt); pc = c; if (c.Z < 3) bad++;
			}
			char b[140]; bool need = HT[i] >= 250; bool expectRoll = k == 1; double fall = std::sqrt(2 * HT[i] / 1127.0); if (k == 2) expectRoll = fall < .5;
			if (k == 2 && !need) continue;
			bool ok = roll == expectRoll && (hurt > 0) == (need && !expectRoll) && cam < 2200; if (roll) ok = ok && vEnd > 300;
			snprintf(b, 140, "Fall %.1f m %-13s -> %s%s, Schwere %.2f, Kamera max %.0f", HT[i] / 100, k == 0 ? "ohne Strg" : k == 1 ? "mit Strg" : "Strg zu frueh", roll ? "Rolle" : "keine Rolle", hurt > 0 ? ", harte Landung" : "", hurt, cam); check(ok, b);
		}
		printf("%d Fehler\n", bad); return bad != 0;
	}
	if (mode == "bild") { // vorschau bild w h fps art sekunden ab teilbilder [aussen]
		int w = atoi(av[2]), h = atoi(av[3]), fps = atoi(av[4]), kind = atoi(av[5]); double len = atof(av[6]), from = atof(av[7]); int subs = atoi(av[8]); Sim s; FDust dust; Bild B(s.W); B.outside = ac > 9; std::vector<uint8_t> px; int per = subs * 5 / 3, n = 0; const double d2 = 1.0 / (fps * per); // Belichtung ueber 60 % des Bildes
		for (int fr = 0; fr < len * fps; fr++) { std::vector<F3> acc(w * h); int step = getenv("STEP") ? atoi(getenv("STEP")) : 1; bool on = fr / (double)fps >= from && fr % step == 0; int done = 0;
			for (int k = 0; k < per; k++, n++) { fallBot(s, n * d2, kind); s.step(d2); dust.Update(d2, s.M, s.Rig, s.Bd, s.W); if (on && k >= per * 2 / 5) { B.sub(s, dust, acc, w, h, B.outside ? 75 : 128, fr * 16 + done); done++; } }
			if (on) { B.out(acc, done, s.Rig.View, px, w, h, fr); fwrite(px.data(), 1, px.size(), stdout); } }
		return 0;
	}
	if (mode == "fall") { // vorschau fall w h fps art sekunden [aussen]
		int w = atoi(av[2]), h = atoi(av[3]), fps = atoi(av[4]), kind = atoi(av[5]); double len = atof(av[6]); Sim s; Img im{w, h, {}}; int sub = 120 / fps, n = 0;
		for (int fr = 0; fr < len * fps; fr++) { for (int k = 0; k < sub; k++, n++) { fallBot(s, n * dt, kind); s.step(dt); } render(s, im, ac > 7 ? 80 : 135, fr, ac > 7); fwrite(im.px.data(), 1, im.px.size(), stdout); }
		return 0;
	}
	int w = atoi(av[2]), h = atoi(av[3]), fps = atoi(av[4]); double from = ac > 5 ? atof(av[5]) : 0, to = ac > 6 ? atof(av[6]) : 60; bool out = ac > 7; int sub = 120 / fps; Sim s; Img im{w, h, {}};
	for (int fr = 0; fr < 60 * fps; fr++) {
		for (int k = 0; k < sub; k++) { double t = (fr * sub + k) * dt; bot(s, t); s.step(dt); }
		double t = fr / (double)fps; if (t < from) continue; if (t > to || s.Bd.Feet.X > 10400) break;
		render(s, im, out ? 80 : 135, fr, out); fwrite(im.px.data(), 1, im.px.size(), stdout);
	}
}
