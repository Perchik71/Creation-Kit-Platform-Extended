// Copyright © 2026 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/lgpl-3.0.html

#include <CKPE.Detours.h>
#include <EditorAPI/IDs.h>
#include <EditorAPI/N/NiAVObject.h>
#include <EditorAPI/T/TES.h>
#include <EditorAPI/T/TESForm.h>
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

				static bool HasShowActors() noexcept(true)
				{
					if (EditorAPI::TES::Setting_ShowActors.Empty())
						return false;

					return EditorAPI::TES::Setting_ShowActors->GetBool();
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
				// When a cell loads, TESObjectREFR::Load3D builds the 3D of each reference. The state of bShowActors is not tested for leveled turrets.
				// The fix show the 3D of a marker that loads while Actors is on.
				//
				// Also fix the bShowMarkers switch, as it disables Actors.
				//
		
				Common::Relocation(Common::ID{ 653363, 1990423 }, Common::Offset{ 0x1F, 0x105 }).WriteCall((std::uintptr_t)std::addressof(sub));
				Common::Relocation(Common::ID{ 677650, 1533371 }, Common::Offset{ 0xF2, 0xAD }).WriteCall((std::uintptr_t)std::addressof(sub2));
				

				g_original = reinterpret_cast<decltype(g_original)>(Detours::DetourJump(
					EditorAPI::IDs::TESObjectREFR::Load3D.Address(), (std::uintptr_t)std::addressof(Load3D)));

				return g_original != nullptr;
			}

			EditorAPI::NiAPI::NiAVObject* FixMarkerVisibility::sub(EditorAPI::Forms::TESObjectREFR* reference) noexcept(true)
			{
				if (!reference || !reference->Parent || (reference->Parent->Type == EditorAPI::Forms::TESForm::FormType::ftActor))
					return nullptr;

				return reference->Get3D();
			}

			void FixMarkerVisibility::sub2(EditorAPI::Forms::TESObjectREFR* reference, bool value) noexcept(true)
			{
				if (!reference || !reference->Parent || (reference->Parent->Type == EditorAPI::Forms::TESForm::FormType::ftActor))
					return;

				reference->CullChildMarkers(value);
			}

			EditorAPI::NiAPI::NiAVObject* FixMarkerVisibility::Load3D(EditorAPI::Forms::TESObjectREFR* reference, bool backgroundLoading) noexcept(true)
			{
				if (!reference) return nullptr;

				auto node = g_original(reference, backgroundLoading);
				if (node && reference->Parent && (reference->Parent->Type == EditorAPI::Forms::TESForm::FormType::ftActor) && HasShowActors())
					node->SetAppCulled(false);

				return node;
			}
		}
	}
}
