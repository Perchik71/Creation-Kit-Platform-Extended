// Copyright © 2025 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/gpl-3.0.html

#pragma once

#include <EditorAPI/B/BGSImpactDataSet.h>
#include <EditorAPI/B/BSTArray.h>
#include <EditorAPI/IDs_RTTI.h>
#include <EditorAPI/IDs_VTABLE.h>

namespace CKPE
{
	namespace SkyrimSE
	{
		namespace EditorAPI
		{
			namespace Forms
			{
				// size 0x38
				class BGSFootstep : public TESForm
				{
				public:
					constexpr static Common::ID RTTI = IDs::RTTI::BGSFootstep;
					constexpr static Common::ID VTABLE = IDs::VTABLE::BGSFootstep[0];

					constexpr static std::uint8_t TYPE_ID = ftFootstep;

					virtual ~BGSFootstep() = default;

					[[nodiscard]] inline const char* GetType() const noexcept(true) { return _Type; }
					[[nodiscard]] inline BGSImpactDataSet* GetImpactDataSet() const noexcept(true) { return _ImpactDataSet; }

					CKPE_READ_PROPERTY(GetType) const char* Type;
					CKPE_READ_PROPERTY(GetImpactDataSet) BGSImpactDataSet* ImpactDataSet;
				private:
					const char* _Type;
					BGSImpactDataSet* _ImpactDataSet;
				};
				static_assert(sizeof(BGSFootstep) == 0x38);

				// size 0xA8
				class BGSFootstepSet : public TESForm
				{
				public:
					constexpr static Common::ID RTTI = IDs::RTTI::BGSFootstepSet;
					constexpr static Common::ID VTABLE = IDs::VTABLE::BGSFootstepSet[0];

					constexpr static std::uint8_t TYPE_ID = ftFootstepSet;
					constexpr static std::uint32_t COUNT = 5;

					virtual ~BGSFootstepSet() = default;

					[[nodiscard]] inline std::uint32_t GetCurrentIndex() const noexcept(true) { return _CurrentIndex; }
					[[nodiscard]] inline BSTArray<BGSFootstep*>* GetArrayItemByIndex(std::uint32_t index) noexcept(true) { return _Item + index; }
					[[nodiscard]] inline BSTArray<BGSFootstep*>* GetCurrentArrayItem() noexcept(true) { return _Item + _CurrentIndex; }

					CKPE_READ_PROPERTY(GetCurrentIndex) std::uint32_t CurrentIndex;
					CKPE_READ_PROPERTY(GetCurrentArrayItem) BSTArray<BGSFootstep*>* CurrentArrayItem;
				private:
					std::uint32_t _CurrentIndex;
					char pad28[0x4];
					BSTArray<BGSFootstep*> _Item[COUNT];
				};
				static_assert(sizeof(BGSFootstepSet) == 0xA8);
			}
		}
	}
}