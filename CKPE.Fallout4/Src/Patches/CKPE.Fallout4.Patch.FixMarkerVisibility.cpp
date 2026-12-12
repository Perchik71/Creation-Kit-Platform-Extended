// Copyright © 2026 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/lgpl-3.0.html

#include <CKPE.Detours.h>
#include <EditorAPI/IDs.h>
#include <EditorAPI/N/NiAVObject.h>
#include <EditorAPI/T/TES.h>
#include <EditorAPI/T/TESObjectREFR.h>
#include <CKPE.Application.h>
#include <CKPE.Common.Interface.h>
#include <CKPE.Common.Relocation.h>
#include <CKPE.Fallout4.VersionLists.h>
#include <Patches/CKPE.Fallout4.Patch.FixMarkerVisibility.h>

namespace CKPE
{
	namespace Fallout4
	{
		namespace Patch
		{
			namespace
			{
				// NiAVObject* TESObjectREFR::Load3D(TESObjectREFR* reference, bool backgroundLoading)
				EditorAPI::NiAPI::NiAVObject* (*g_original)(EditorAPI::Forms::TESObjectREFR*, bool) = nullptr;

				// True when View > Markers is off.
				bool MarkersHidden() noexcept(true)
				{
					return !EditorAPI::TES::Setting_ShowMarkers.Empty() && !EditorAPI::TES::Setting_ShowMarkers->GetBool();
				}
			}

			FixMarkerVisibility::FixMarkerVisibility() : Common::Patch()
			{
				SetName("Fix Marker Visibility");
			}

			bool FixMarkerVisibility::HasOption() const noexcept(true)
			{
				return false;
			}

			const char* FixMarkerVisibility::GetOptionName() const noexcept(true)
			{
				return nullptr;
			}

			bool FixMarkerVisibility::HasDependencies() const noexcept(true)
			{
				return false;
			}

			std::vector<std::string> FixMarkerVisibility::GetDependencies() const noexcept(true)
			{
				return {};
			}

			bool FixMarkerVisibility::DoQuery() const noexcept(true)
			{
				return VersionLists::GetEditorVersion() <= VersionLists::EDITOR_FALLOUT_C4_LAST;
			}

			bool FixMarkerVisibility::DoActive([[maybe_unused]] Common::RelocatorDB::PatchDB* db) noexcept(true)
			{
				//
				// When a cell loads, TESObjectREFR::Load3D builds the 3D of each reference. The state of View > Markers is not tested,
				// so markers such as leveled actors show when Markers is off. The fix culls the 3D of a marker that loads while Markers is off.
				//

				g_original = reinterpret_cast<decltype(g_original)>(Detours::DetourJump(
					EditorAPI::IDs::Functions::TESObjectREFR__Load3D.Address(), (std::uintptr_t)&sub));

				return g_original != nullptr;
			}

			EditorAPI::NiAPI::NiAVObject* FixMarkerVisibility::sub(EditorAPI::Forms::TESObjectREFR* reference, bool backgroundLoading) noexcept(true)
			{
				auto node = g_original(reference, backgroundLoading);
				if (node && MarkersHidden() && reference->IsMarker())
					node->SetAppCulled(true);

				return node;
			}
		}
	}
}
