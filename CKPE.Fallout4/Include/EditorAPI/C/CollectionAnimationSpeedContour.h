// Copyright © 2026 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/lgpl-3.0.html

#pragma once

#include <EditorAPI/B/BSTArray.h>

namespace CKPE
{
	namespace Fallout4
	{
		namespace EditorAPI
		{
			// The speed of an animation in one movement direction.
			struct AnimationDirectionSpeed
			{
				float direction;	// 00
				float speed;		// 04
			};
			static_assert(sizeof(AnimationDirectionSpeed) == 0x8);

			class AnimationSpeedContour
			{
			public:
				void* vtbl;										// 00
				std::uint32_t refCount;							// 08
				std::uint32_t pad0C;							// 0C
				BSTArray<AnimationDirectionSpeed> minSpeeds;	// 10
				BSTArray<AnimationDirectionSpeed> maxSpeeds;	// 28
				std::uint8_t unk40[0x18];						// 40
			};
			static_assert(sizeof(AnimationSpeedContour) == 0x58);
			static_assert(offsetof(AnimationSpeedContour, minSpeeds) == 0x10);
			static_assert(offsetof(AnimationSpeedContour, maxSpeeds) == 0x28);

			class CollectionAnimationSpeedContour : public AnimationSpeedContour
			{
			public:
				// vfunc 03: sets the speed range of the collection from its children.
				// A speed collection takes the minimum from the first child and the maximum from the last one.
				using ComputeSpeedRange_t = bool(*)(CollectionAnimationSpeedContour* a_this,
					BSTArray<AnimationDirectionSpeed>& a_min, BSTArray<AnimationDirectionSpeed>& a_max);
				static constexpr std::size_t ComputeSpeedRangeIndex = 3;

				BSTArray<AnimationSpeedContour*> contours;	// 58 - BSTSmartPointer<AnimationSpeedContour>
				bool directional;							// 70 - children are selected by direction, not by speed
			};
			static_assert(offsetof(CollectionAnimationSpeedContour, contours) == 0x58);
			static_assert(offsetof(CollectionAnimationSpeedContour, directional) == 0x70);
		}
	}
}
