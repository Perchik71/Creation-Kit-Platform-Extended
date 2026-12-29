// Copyright © 2026 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/lgpl-3.0.html

#include <algorithm>
#include <cmath>
#include <EditorAPI/IDs_VTABLE.h>
#include <CKPE.Common.Relocation.h>
#include <CKPE.Fallout4.VersionLists.h>
#include <Patches/CKPE.Fallout4.Patch.FixAnimSpeedOrder.h>

namespace CKPE
{
	namespace Fallout4
	{
		namespace Patch
		{
			static void* CollectionVTable{ nullptr };
			static void* SpeedSampledVTable{ nullptr };

			// A blend is a speed sampled contour, or a collection that contains one.
			static bool IsBlend(const EditorAPI::AnimationSpeedContour* a_contour) noexcept(true)
			{
				if (a_contour->vtbl == SpeedSampledVTable)
					return true;

				if (a_contour->vtbl != CollectionVTable)
					return false;

				for (const auto* child : static_cast<const EditorAPI::CollectionAnimationSpeedContour*>(a_contour)->contours)
					if (child && IsBlend(child))
						return true;

				return false;
			}

			// Mean speed magnitude over all directions. The sign of a speed does not give its magnitude.
			static float MeanSpeed(const EditorAPI::AnimationSpeedContour* a_contour) noexcept(true)
			{
				auto sum = 0.0f;
				std::size_t count = 0;
				for (const auto* speeds : { &a_contour->minSpeeds, &a_contour->maxSpeeds })
					for (const auto& entry : *speeds)
					{
						sum += std::fabs(entry.speed);
						++count;
					}

				return count ? sum / static_cast<float>(count) : 0.0f;
			}

			// Orders the clips from slowest to fastest and puts the blends after the slowest clip.
			static void SortBySpeed(EditorAPI::CollectionAnimationSpeedContour* a_collection) noexcept(true)
			{
				std::vector<EditorAPI::AnimationSpeedContour*> clips, blends;
				for (auto* child : a_collection->contours)
				{
					if (!child)
						return;

					(IsBlend(child) ? blends : clips).push_back(child);
				}

				// One clip does not tell on which side of it a blend belongs
				if (clips.size() < 2)
					return;

				std::stable_sort(clips.begin(), clips.end(),
					[](const auto* a_lhs, const auto* a_rhs) { return MeanSpeed(a_lhs) < MeanSpeed(a_rhs); });
				clips.insert(clips.begin() + 1, blends.begin(), blends.end());

				std::copy(clips.begin(), clips.end(), a_collection->contours.begin());
			}

			FixAnimSpeedOrder::FixAnimSpeedOrder() : Common::Patch()
			{
				SetName("Fixed animation speed info order");
			}

			bool FixAnimSpeedOrder::HasOption() const noexcept(true)
			{
				return false;
			}

			const char* FixAnimSpeedOrder::GetOptionName() const noexcept(true)
			{
				return nullptr;
			}

			bool FixAnimSpeedOrder::HasDependencies() const noexcept(true)
			{
				return false;
			}

			std::vector<std::string> FixAnimSpeedOrder::GetDependencies() const noexcept(true)
			{
				return {};
			}

			bool FixAnimSpeedOrder::DoQuery() const noexcept(true)
			{
				return VersionLists::GetEditorVersion() <= VersionLists::EDITOR_FALLOUT_C4_LAST;
			}

			bool FixAnimSpeedOrder::DoActive(Common::RelocatorDB::PatchDB* db) noexcept(true)
			{
				using namespace Common;
				using EditorAPI::CollectionAnimationSpeedContour;

				// -GenerateAnimInfo adds speed sampled blends to a speed collection before the clips.
				// The game expects the walk clip first, then the blend, then the run clip.
				CollectionVTable = reinterpret_cast<void*>(EditorAPI::IDs::VTABLE::CollectionAnimationSpeedContour[0].Address());
				SpeedSampledVTable = reinterpret_cast<void*>(EditorAPI::IDs::VTABLE::SpeedSampledAnimationSpeedContour[0].Address());

				*(std::uintptr_t*)&_ComputeSpeedRange =
					Relocation(EditorAPI::IDs::VTABLE::CollectionAnimationSpeedContour[0])
						.WriteVFunc(CollectionAnimationSpeedContour::ComputeSpeedRangeIndex, &ComputeSpeedRange);

				return true;
			}

			bool FixAnimSpeedOrder::ComputeSpeedRange(EditorAPI::CollectionAnimationSpeedContour* a_this,
				EditorAPI::BSTArray<EditorAPI::AnimationDirectionSpeed>& a_min,
				EditorAPI::BSTArray<EditorAPI::AnimationDirectionSpeed>& a_max) noexcept(true)
			{
				if (!a_this->directional)
					SortBySpeed(a_this);

				return _ComputeSpeedRange(a_this, a_min, a_max);
			}
		}
	}
}
