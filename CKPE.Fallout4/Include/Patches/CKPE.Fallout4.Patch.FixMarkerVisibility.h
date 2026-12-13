// Copyright © 2026 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/lgpl-3.0.html

#pragma once

#include <CKPE.Common.Patch.h>
#include <EditorAPI/N/NiAVObject.h>
#include <EditorAPI/T/TESObjectREFR.h>

namespace CKPE
{
	namespace Fallout4
	{
		namespace Patch
		{
			class FixMarkerVisibility : public Common::Patch
			{
				static EditorAPI::NiAPI::NiAVObject* sub(EditorAPI::Forms::TESObjectREFR* reference) noexcept(true);
				static void							 sub2(EditorAPI::Forms::TESObjectREFR* reference, bool value) noexcept(true);
				static EditorAPI::NiAPI::NiAVObject* Load3D(EditorAPI::Forms::TESObjectREFR* reference, bool backgroundLoading) noexcept(true);

				FixMarkerVisibility(const FixMarkerVisibility&) = delete;
				FixMarkerVisibility& operator=(const FixMarkerVisibility&) = delete;
			protected:
				virtual bool DoActive(Common::RelocatorDB::PatchDB* db) noexcept(true);
				virtual bool DoQuery() const noexcept(true);
			public:
				FixMarkerVisibility();

				virtual bool HasOption() const noexcept(true);
				virtual const char* GetOptionName() const noexcept(true);
				virtual bool HasDependencies() const noexcept(true);
				virtual std::vector<std::string> GetDependencies() const noexcept(true);
				[[nodiscard]] bool SupportsAddressLibrary() const noexcept(true) override { return true; }
			};
		}
	}
}