// Copyright © 2026 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/lgpl-3.0.html

#pragma once

#include <CKPE.Common.Patch.h>
#include <EditorAPI/T/TESObjectREFR.h>
#include <EditorAPI/T/TESWorldSpace.h>

namespace CKPE
{
	namespace SkyrimSE
	{
		namespace Patch
		{
			// The Creation Kit only writes the WRLD "RNAM" (large references) subrecords in its internal version
			// control check-in, the regular Save drops them. This patch writes them for every worldspace saved to an
			// active .esm file. The CK decides what is large, but references that cause problems in the game are left
			// out (persistent, initially disabled, full LOD, markers other than PlaneMarker), and each one is only
			// listed in its own cell. These are the rules of the xEdit script "Generate Large References". RNAM that is
			// already in the active file is ignored when it's loaded, so every save starts from scratch.
			class SaveLargeReferences : public Common::Patch
			{
				static bool LoadLargeReferences(void* table, EditorAPI::TESFile* file) noexcept(true);
				static bool CanBePartial(EditorAPI::Forms::TESWorldSpace* world) noexcept(true);
				static bool WriteLargeReferences(EditorAPI::Forms::TESWorldSpace* world) noexcept(true);
				static std::uint32_t VisitReference(void** context, EditorAPI::Forms::TESObjectREFR* ref) noexcept(true);

				SaveLargeReferences(const SaveLargeReferences&) = delete;
				SaveLargeReferences& operator=(const SaveLargeReferences&) = delete;
			protected:
				virtual bool DoActive(Common::RelocatorDB::PatchDB* db) noexcept(true);
				virtual bool DoQuery() const noexcept(true);
			public:
				SaveLargeReferences();

				virtual bool HasOption() const noexcept(true);
				virtual const char* GetOptionName() const noexcept(true);
				virtual bool HasDependencies() const noexcept(true);
				virtual std::vector<std::string> GetDependencies() const noexcept(true);
				[[nodiscard]] bool SupportsAddressLibrary() const noexcept(true) override { return true; }
			};
		}
	}
}
