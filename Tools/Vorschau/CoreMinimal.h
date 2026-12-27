// Winziger Ersatz fuer Unreals CoreMinimal.h: nur das, was ParcoursCore braucht.
#pragma once
#include <cmath>
#include <cstdint>
#include <vector>
typedef int32_t int32; typedef uint8_t uint8; typedef uint32_t uint32;
struct FVector {
	double X, Y, Z;
	FVector() : X(0), Y(0), Z(0) {}
	FVector(double x, double y, double z) : X(x), Y(y), Z(z) {}
	FVector operator+(const FVector& o) const { return {X + o.X, Y + o.Y, Z + o.Z}; }
	FVector operator-(const FVector& o) const { return {X - o.X, Y - o.Y, Z - o.Z}; }
	FVector operator*(double s) const { return {X * s, Y * s, Z * s}; }
	FVector operator/(double s) const { return {X / s, Y / s, Z / s}; }
	double Size2() const { return std::sqrt(X * X + Y * Y); }
	double Size() const { return std::sqrt(X * X + Y * Y + Z * Z); }
	static double DotProduct(const FVector& a, const FVector& b) { return a.X * b.X + a.Y * b.Y + a.Z * b.Z; }
	static FVector CrossProduct(const FVector& a, const FVector& b) { return {a.Y * b.Z - a.Z * b.Y, a.Z * b.X - a.X * b.Z, a.X * b.Y - a.Y * b.X}; }
	static const FVector ZeroVector, UpVector, ForwardVector, RightVector;
};
inline const FVector FVector::ZeroVector(0, 0, 0), FVector::UpVector(0, 0, 1), FVector::ForwardVector(1, 0, 0), FVector::RightVector(0, 1, 0);
struct FMath {
	template <class T> static T Clamp(T v, T a, T b) { return v < a ? a : v > b ? b : v; }
	template <class T> static T Max(T a, T b) { return a > b ? a : b; }
	template <class T> static T Min(T a, T b) { return a < b ? a : b; }
	static double Abs(double v) { return std::fabs(v); }
	static double Sin(double v) { return std::sin(v); }
	static double Cos(double v) { return std::cos(v); }
	static double Atan2(double y, double x) { return std::atan2(y, x); }
	static double Sqrt(double v) { return std::sqrt(v); }
	static double Exp(double v) { return std::exp(v); }
};
template <class T> struct TArray : std::vector<T> {
	void Add(const T& v) { this->push_back(v); }
	int32 Num() const { return (int32)this->size(); }
	void Reset() { this->clear(); }
};
