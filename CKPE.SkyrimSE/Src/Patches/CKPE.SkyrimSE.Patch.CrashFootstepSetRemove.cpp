// Copyright © 2023-2025 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/lgpl-3.0.html

#include <windows.h>
#include <commctrl.h>
#include <CKPE.Utils.h>
#include <CKPE.Detours.h>
#include <CKPE.SafeWrite.h>
#include <CKPE.Asserts.h>
#include <CKPE.Application.h>
#include <CKPE.Common.Interface.h>
#include <CKPE.SkyrimSE.VersionLists.h>
#include <EditorAPI/B/BGSFootstepSet.h>
#include <Patches/CKPE.SkyrimSE.Patch.Console.h>
#include <Patches/CKPE.SkyrimSE.Patch.CrashFootstepSetRemove.h>

namespace CKPE
{
	namespace SkyrimSE
	{
		namespace Patch
		{
			uintptr_t pointer_sub19BD6E0 = 0;
			uintptr_t pointer_sub19BE490 = 0;
			uintptr_t pointer_CrashFootstepSetRemove_InitItem = 0;
			uintptr_t pointer_CrashFootstepSetRemove_Erase = 0;

			CrashFootstepSetRemove::CrashFootstepSetRemove() : Common::Patch()
			{
				SetName("Crash Footstep Set Remove");
			}

			bool CrashFootstepSetRemove::HasOption() const noexcept(true)
			{
				return false;
			}

			const char* CrashFootstepSetRemove::GetOptionName() const noexcept(true)
			{
				return nullptr;
			}

			bool CrashFootstepSetRemove::HasDependencies() const noexcept(true)
			{
				return false;
			}

			std::vector<std::string> CrashFootstepSetRemove::GetDependencies() const noexcept(true)
			{
				return {};
			}

			bool CrashFootstepSetRemove::SupportsAddressLibrary() const noexcept(true)
			{
				return true;
			}

			bool CrashFootstepSetRemove::DoQuery() const noexcept(true)
			{
				return VersionLists::GetEditorVersion() <= VersionLists::EDITOR_SKYRIM_SE_LAST;
			}

			bool CrashFootstepSetRemove::DoActive([[maybe_unused]] Common::RelocatorDB::PatchDB* db) noexcept(true)
			{
				using namespace Common;

				// With multiple deletions, CTD occurs. 
				// Reason is the deletion of array elements from beginning, 
				// while element is actually deleted from array.
				// Deleting goes beyond the boundaries or removes necessary elements.
				// Detailed: https://github.com/Perchik71/Creation-Kit-Platform-Extended/issues/114
				
				auto off = Relocation(ID(148303), 0x474).Address();
				pointer_sub19BD6E0 = ID(2987).Address();
				pointer_sub19BE490 = ID(308217).Address();
				
				// Remove erroneous code
				SafeWrite::WriteNop(off, 0x95);
				// mov rcx, qword ptr ss:[rsp+0xF0]
				// mov rdx, qword ptr ss:[rsp+0x68]
				SafeWrite::Write(off, { 0x48, 0x8B, 0x8C, 0x24, 0xF0, 0x00, 0x00, 0x00, 0x48, 0x8B, 0x54, 0x24, 0x68 });
				Detours::DetourCall((std::size_t)off + 0xD, (std::uintptr_t)&RemoveSelectedItemsFromArray);

				// If a plugin has a footstep in a set that doesn't exist, the editor only prints a warning and
				// leaves the FormID in the array, where a pointer should be. CTD as soon as the set is opened,
				// saved or copied over another set. An empty FormID stays nullptr, CTD on save or copy.

				const Relocation vtable(EditorAPI::Forms::BGSFootstepSet::VTABLE);
				constexpr static std::uint32_t INIT_ITEM_INDEX = 28;

				auto init_item = *(std::uintptr_t*)(vtable.Address() + (INIT_ITEM_INDEX * sizeof(std::uintptr_t)));
				if (Detours::ResolveThunk(init_item) == ID(236265).Address())
				{
					pointer_CrashFootstepSetRemove_Erase = ID(567534).Address();
					pointer_CrashFootstepSetRemove_InitItem = init_item;
					vtable.WriteVFunc(INIT_ITEM_INDEX, &InitItem);
				}

				return true;
			}

			void CrashFootstepSetRemove::InitItem(void* Set) noexcept(true)
			{
				auto set = (EditorAPI::Forms::BGSFootstepSet*)Set;

				// The FormIDs have already been replaced with pointers
				if (set->IsLinked())
					return;

				std::vector<EditorAPI::Forms::BGSFootstep*> FormIDs[EditorAPI::Forms::BGSFootstepSet::COUNT];
				for (std::uint32_t i = 0; i < EditorAPI::Forms::BGSFootstepSet::COUNT; i++)
				{
					auto Items = set->GetArrayItemByIndex(i);
					FormIDs[i].assign(Items->begin(), Items->end());
				}

				fast_call<void>(pointer_CrashFootstepSetRemove_InitItem, Set);

				// An element that hasn't been changed is a FormID that wasn't found, or an empty one.
				// The array is always removed from end.

				std::uint32_t removed = 0;
				for (std::uint32_t i = 0; i < EditorAPI::Forms::BGSFootstepSet::COUNT; i++)
				{
					auto Items = set->GetArrayItemByIndex(i);
					for (auto index = Items->size(); index > 0; index--)
					{
						if ((*Items)[index - 1] != FormIDs[i][index - 1])
							continue;

						fast_call<void>(pointer_CrashFootstepSetRemove_Erase, Items, index - 1, 1);
						removed++;
					}
				}

				if (removed)
				{
					auto editorID = set->EditorID;
					Console::LogWarning(Console::MASTERFILE,
						"Removed missing footsteps from FootstepSet '%s' (%08X): %u.",
						editorID ? editorID : "", set->FormID, removed);
				}
			}

			void CrashFootstepSetRemove::RemoveSelectedItemsFromArray(void* Sets, void** hWindowList) noexcept(true)
			{
				if (!Sets || !hWindowList || !*hWindowList)
					return;

				auto hwnd = (HWND)(*hWindowList);
				auto sets = ((EditorAPI::Forms::BGSFootstepSet*)Sets);
				
				auto Items = sets->CurrentArrayItem;
				if (!Items)
					return;

				auto index = ListView_GetNextItem(hwnd, -1, LVNI_SELECTED);
				std::vector<std::int32_t> indexes;

				// I get a list of indexes for remove items 

				while (index != -1)
				{
					indexes.push_back(index);
					index = ListView_GetNextItem(hwnd, index, LVNI_SELECTED);
				}

				// The array is always removed from end.

				for (auto it = indexes.rbegin(); it != indexes.rend(); it++)
				{
					auto reference_form = fast_call<EditorAPI::Forms::BGSFootstep**>(pointer_sub19BD6E0, Items, *it);
					if (!reference_form)
					{
						auto editorID = sets->EditorID;
						Console::LogWarning(Console::FORMS,
							"BGSFootstepSet \"%s\" (0x%08X) does not contain BGSFootstep behind the %d index. Aborting operation.", 
							editorID ? editorID : "", sets->FormID, *it);
						// Stopped
						break;
					}

					fast_call<void>(pointer_sub19BE490, Sets,
						((EditorAPI::Forms::BGSFootstepSet*)Sets)->CurrentIndex, *reference_form);
				}
			}
		}
	}
}