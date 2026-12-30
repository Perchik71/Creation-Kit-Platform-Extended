// Copyright © 2026 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/lgpl-3.0.html

#pragma once

#include <CKPE.Common.Patch.h>
#include <EditorAPI/C/CollectionAnimationSpeedContour.h>

namespace CKPE
{
	namespace Fallout4
	{
		namespace Patch
		{
			class FixAnimSpeedOrder : public Common::Patch
			{
				FixAnimSpeedOrder(const FixAnimSpeedOrder&) = delete;
				FixAnimSpeedOrder& operator=(const FixAnimSpeedOrder&) = delete;
				static bool ComputeSpeedRange(EditorAPI::CollectionAnimationSpeedContour* a_this,
					EditorAPI::BSTArray<EditorAPI::AnimationDirectionSpeed>& a_min,
					EditorAPI::BSTArray<EditorAPI::AnimationDirectionSpeed>& a_max) noexcept(true);
				inline static EditorAPI::CollectionAnimationSpeedContour::ComputeSpeedRange_t _ComputeSpeedRange{};
			protected:
				virtual bool DoActive(Common::RelocatorDB::PatchDB* db) noexcept(true);
				virtual bool DoQuery() const noexcept(true);
			public:
				FixAnimSpeedOrder();

				virtual bool HasOption() const noexcept(true);
				virtual const char* GetOptionName() const noexcept(true);
				virtual bool HasDependencies() const noexcept(true);
				virtual std::vector<std::string> GetDependencies() const noexcept(true);
				[[nodiscard]] bool SupportsAddressLibrary() const noexcept(true) override { return true; }
			};
		}
	}
}
