// Copyright © 2023-2024 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/lgpl-3.0.html

// Special thanks to Nukem: https://github.com/Nukem9/SkyrimSETest/blob/master/skyrim64_test/src/patches/TES/NiMain/NiPoint.h

#pragma once

#include <cmath>
#include <intrin.h>

namespace CKPE
{
	namespace SkyrimSE
	{
		namespace EditorAPI
		{
			namespace NiAPI
			{
				class NiPoint2
				{
				public:
					float x;
					float y;
				};
				static_assert(sizeof(NiPoint2) == 0x8);

				class NiPoint3
				{
				public:
					float x, y, z;

					inline NiPoint3() noexcept(true) : x(0.0f), y(0.0f), z(0.0f) {}
					inline NiPoint3(float fX, float fY, float fZ) noexcept(true) : x(fX), y(fY), z(fZ) {}
					inline NiPoint3(const NiPoint3& Src) noexcept(true) : x(Src.x), y(Src.y), z(Src.z) {}

					[[nodiscard]] inline float Magnitude2() const noexcept(true) { return (x * x) + (y * y) + (z * z); }
					[[nodiscard]] inline float Magnitude() const noexcept(true) { return std::sqrt(Magnitude2()); }

					inline void Normalize() noexcept(true)
					{
						float length = Magnitude2();

						if (length <= 1e-6f) // в NormalizeVector из файла 1 порог 1e-6f
						{
							x = .0f; y = .0f; z = .0f;
						}
						else
						{
							auto len	= _mm_set_ss(length);
							auto rsqrt	= _mm_rsqrt_ss(len);

							// Одна итерация Ньютона-Рафсона: rsqrt * (1.5f - 0.5f * length * rsqrt * rsqrt)
							auto half		= _mm_set_ss(.5f);
							auto threeHalfs	= _mm_set_ss(1.5f);
							auto step		= _mm_mul_ss(_mm_mul_ss(half, len), _mm_mul_ss(rsqrt, rsqrt));
							rsqrt			= _mm_mul_ss(rsqrt, _mm_sub_ss(threeHalfs, step));

							float mag = _mm_cvtss_f32(rsqrt);
							x *= mag; y *= mag; z *= mag;
						}
					}

					[[nodiscard]] NiPoint3 Cross(const NiPoint3& Pt) const noexcept(true)
					{
						return NiPoint3(y * Pt.z - z * Pt.y, z * Pt.x - x * Pt.z, x * Pt.y - y * Pt.x);
					}

					[[nodiscard]] inline __m128 AsXmm() const noexcept(true) { return _mm_setr_ps(x, y, z, .0f); }

					[[nodiscard]] inline bool Compare(NiPoint3& Other) const noexcept(true)
					{
						return (x == Other.x) && (y == Other.y) && (z == Other.z); 
					}

					[[nodiscard]] inline bool CompareEx(NiPoint3& Other, float Acceptable = 0.001f) const noexcept(true)
					{
						return
							(std::abs(x - Other.x) <= Acceptable) &&
							(std::abs(y - Other.y) <= Acceptable) &&
							(std::abs(z - Other.z) <= Acceptable);
					}

					inline bool operator==(NiPoint3& Other) const noexcept(true) { return Compare(Other); }
					inline bool operator!=(NiPoint3& Other) const noexcept(true) { return !(*this == Other); }

					inline NiPoint3 operator-() const noexcept(true) { return NiPoint3(-x, -y, -z); }

					inline NiPoint3 operator-(NiPoint3& Other) const noexcept(true) 
					{
						return NiPoint3(x - Other.x, y - Other.y, z - Other.z); 
					}

					inline NiPoint3 operator-=(const NiPoint3& Other) noexcept(true)
					{
						x -= Other.x;
						y -= Other.y;
						z -= Other.z;
						return *this;
					}

					inline NiPoint3 operator-(float Value) const noexcept(true)
					{ 
						return NiPoint3(x - Value, y - Value, z - Value); 
					}

					inline NiPoint3 operator-=(float Value) noexcept(true)
					{
						x -= Value;
						y -= Value;
						z -= Value;
						return *this;
					}

					inline NiPoint3 operator+(NiPoint3& Other) const noexcept(true)
					{ 
						return NiPoint3(x + Other.x, y + Other.y, z + Other.z);
					}

					inline NiPoint3& operator+=(const NiPoint3& Other) noexcept(true)
					{
						x += Other.x;
						y += Other.y;
						z += Other.z;
						return *this;
					}

					inline NiPoint3 operator+(float Value) const noexcept(true) 
					{ 
						return NiPoint3(x + Value, y + Value, z + Value);
					}

					inline NiPoint3& operator+=(float Value) noexcept(true)
					{
						x += Value;
						y += Value;
						z += Value;
						return *this;
					}

					inline float operator*(const NiPoint3& Other) const noexcept(true) 
					{ 
						return x * Other.x + y * Other.y + z * Other.z; 
					}

					inline NiPoint3 operator*(float Scale) const noexcept(true)
					{ 
						return NiPoint3(x * Scale, y * Scale, z * Scale);
					}

					inline NiPoint3& operator*=(float Scale) noexcept(true) 
					{ 
						x *= Scale; y *= Scale; z *= Scale; return *this;
					}

					inline NiPoint3 operator/(float Scale) const noexcept(true) 
					{
						return NiPoint3(x / Scale, y / Scale, z / Scale); 
					}

					inline NiPoint3& operator/=(float Scale) noexcept(true)
					{ 
						x /= Scale; y /= Scale; z /= Scale; return *this; 
					}
				};
				static_assert(sizeof(NiPoint3) == 0xC);

				inline NiPoint3 operator*(float lhs, const NiPoint3& rhs) noexcept(true) { return rhs * lhs; }

				inline NiPoint3 operator+(const NiPoint3& lhs, const NiPoint3& rhs) noexcept(true) 
				{ 
					return NiPoint3(lhs.x + rhs.x, lhs.y + rhs.y, lhs.z + rhs.z);
				}

				inline NiPoint3 operator-(const NiPoint3& lhs, const NiPoint3& rhs) noexcept(true) 
				{ 
					return NiPoint3(lhs.x - rhs.x, lhs.y - rhs.y, lhs.z - rhs.z); 
				}

				static NiPoint3 ZERO_P3;

				class NiPoint3A : public NiPoint3
				{
					float unused;
				public:
					inline NiPoint3A() noexcept(true) : NiPoint3() {}
					inline NiPoint3A(float fX, float fY, float fZ) noexcept(true) : NiPoint3(fX, fY, fZ) {}
					inline NiPoint3A(const NiPoint3& Src) noexcept(true) : NiPoint3(Src) {}
					inline NiPoint3A(const NiPoint3A& Src) noexcept(true) : NiPoint3(Src) {}
				};
				static_assert(sizeof(NiPoint3A) == 0x10);
			}
		}
	}
}