// Copyright © 2026 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/lgpl-3.0.html

#include <CKPE.Detours.h>
#include <EditorAPI/IDs.h>
#include <EditorAPI/N/NiAVObject.h>
#include <EditorAPI/T/TESObject.h>
#include <EditorAPI/T/TESObjectREFR.h>
#include <CKPE.Application.h>
#include <CKPE.Common.Interface.h>
#include <CKPE.Common.Relocation.h>
#include <CKPE.Fallout4.VersionLists.h>
#include <Patches/CKPE.Fallout4.Patch.FixDisabledMarkers.h>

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
				// __int64 RenderWindow::ApplyMarkerVisibility(TESObjectCELL* cell)
				std::int64_t (*g_originalApply1)(EditorAPI::Forms::TESObjectCELL*) = nullptr;
				std::int64_t (*g_originalApply2)(EditorAPI::Forms::TESObjectCELL*) = nullptr;

				// Culls the 3D of the reference if it is an initially disabled marker.
				void CullDisabledMarker(EditorAPI::Forms::TESObjectREFR* reference) noexcept(true)
				{
					if (!reference || !reference->HasInitialDisabled() || !reference->IsMarker())
						return;

					if (auto node = reference->Get3D())
						node->SetAppCulled(true);
				}

				// Culls the 3D of the initially disabled markers of the cell.
				void CullDisabledMarkers(EditorAPI::Forms::TESObjectCELL* cell) noexcept(true)
				{
					if (!cell)
						return;

					auto items = cell->GetItems();
					for (std::uint32_t i = 0; items && (i < cell->GetItemCount()); i++)
					{
						CullDisabledMarker(items[i]);
					}
				}
			}

			FixDisabledMarkers::FixDisabledMarkers() : Common::Patch()
			{
				SetName("Fix Disabled Markers");
			}

			bool FixDisabledMarkers::HasOption() const noexcept(true)
			{
				return false;
			}

			const char* FixDisabledMarkers::GetOptionName() const noexcept(true)
			{
				return nullptr;
			}

			bool FixDisabledMarkers::HasDependencies() const noexcept(true)
			{
				return false;
			}

			std::vector<std::string> FixDisabledMarkers::GetDependencies() const noexcept(true)
			{
				return {};
			}

			bool FixDisabledMarkers::DoQuery() const noexcept(true)
			{
				return VersionLists::GetEditorVersion() <= VersionLists::EDITOR_FALLOUT_C4_LAST;
			}

			bool FixDisabledMarkers::DoActive([[maybe_unused]] Common::RelocatorDB::PatchDB* db) noexcept(true)
			{
				//
				// When a cell loads, TESObjectREFR::Load3D builds the 3D of each reference. The "Initially Disabled" flag of the
				// reference is not tested, so disabled markers always show. The fix culls the 3D of a marker that is initially disabled.
				// TESObject::LoadGraphics returns a model node shared by every reference, so the culling must use the node of Load3D.
				//

				g_original = reinterpret_cast<decltype(g_original)>(Detours::DetourJump(
					EditorAPI::IDs::Functions::TESObjectREFR__Load3D.Address(), (std::uintptr_t)&sub));
				if (!g_original)
					return false;

				//
				// View > Markers and the category toggles run two cell walkers that call
				// SetAppCulled(RenderWindow_ShouldHideMarkerRef) for each reference, which shows the disabled markers again.
				// The fix culls them again after each walker.
				//

				g_originalApply1 = reinterpret_cast<decltype(g_originalApply1)>(Detours::DetourJump(
					EditorAPI::IDs::Functions::RenderWindow__ApplyMarkerVisibility1.Address(), (std::uintptr_t)&SubApplyVisibility1));
				g_originalApply2 = reinterpret_cast<decltype(g_originalApply2)>(Detours::DetourJump(
					EditorAPI::IDs::Functions::RenderWindow__ApplyMarkerVisibility2.Address(), (std::uintptr_t)&SubApplyVisibility2));

				return true;
			}

			EditorAPI::NiAPI::NiAVObject* FixDisabledMarkers::sub(EditorAPI::Forms::TESObjectREFR* reference, bool backgroundLoading) noexcept(true)
			{
				auto node = g_original(reference, backgroundLoading);
				if (node && reference->HasInitialDisabled() && reference->IsMarker())
					node->SetAppCulled(true);

				return node;
			}

			std::int64_t FixDisabledMarkers::SubApplyVisibility1(EditorAPI::Forms::TESObjectCELL* cell) noexcept(true)
			{
				auto result = g_originalApply1(cell);
				CullDisabledMarkers(cell);
				return result;
			}

			std::int64_t FixDisabledMarkers::SubApplyVisibility2(EditorAPI::Forms::TESObjectCELL* cell) noexcept(true)
			{
				auto result = g_originalApply2(cell);
				CullDisabledMarkers(cell);
				return result;
			}
		}
	}
}
