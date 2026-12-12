// Copyright © 2026 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/lgpl-3.0.html

#pragma once

#include <CKPE.Common.Patch.h>
#include <EditorAPI/N/NiAVObject.h>
#include <EditorAPI/T/TESObject.h>
#include <EditorAPI/T/TESObjectREFR.h>
#include <EditorAPI/T/TESObjectCELL.h>

namespace CKPE
{
	namespace Fallout4
	{
		namespace Patch
		{
			class FixDisabledMarkers : public Common::Patch
			{
				static EditorAPI::NiAPI::NiAVObject* sub(EditorAPI::Forms::TESObjectREFR* reference, bool backgroundLoading) noexcept(true);
				static std::int64_t SubApplyVisibility1(EditorAPI::Forms::TESObjectCELL* cell) noexcept(true);
				static std::int64_t SubApplyVisibility2(EditorAPI::Forms::TESObjectCELL* cell) noexcept(true);

				FixDisabledMarkers(const FixDisabledMarkers&) = delete;
				FixDisabledMarkers& operator=(const FixDisabledMarkers&) = delete;
			protected:
				virtual bool DoActive(Common::RelocatorDB::PatchDB* db) noexcept(true);
				virtual bool DoQuery() const noexcept(true);
			public:
				FixDisabledMarkers();

				virtual bool HasOption() const noexcept(true);
				virtual const char* GetOptionName() const noexcept(true);
				virtual bool HasDependencies() const noexcept(true);
				virtual std::vector<std::string> GetDependencies() const noexcept(true);
				[[nodiscard]] bool SupportsAddressLibrary() const noexcept(true) override { return true; }
			};
		}
	}
}
