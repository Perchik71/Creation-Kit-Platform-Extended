// Copyright © 2027 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/lgpl-3.0.html

#include <windows.h>
#include <commctrl.h>
#include <CKPE.SkyrimSE.VersionLists.h>
#include <Patches/CKPE.SkyrimSE.Patch.MaxHeightTextures.h>
#include <Patches/CKPE.SkyrimSE.Patch.MaxHeightOptimization.h>

namespace CKPE
{
	namespace SkyrimSE
	{
		namespace Patch
		{
			using TCellObjects = void(void*);
			using TCreateGrass = void(void*, void*, bool*);
			using TFindLooseFiles = void(const char*, const char*, void*);

			static TCellObjects* pointer_MaxHeightOptimization_AddCellObjects = nullptr;
			static TCellObjects* pointer_MaxHeightOptimization_RemoveCellObjects = nullptr;
			static TCreateGrass* pointer_MaxHeightOptimization_CreateGrass = nullptr;
			static TFindLooseFiles* pointer_MaxHeightOptimization_FindLooseFiles = nullptr;

			MaxHeightOptimization::MaxHeightOptimization() : Common::Patch()
			{
				SetName("Max Height Optimization");
			}

			bool MaxHeightOptimization::HasOption() const noexcept(true)
			{
				return false;
			}

			const char* MaxHeightOptimization::GetOptionName() const noexcept(true)
			{
				return nullptr;
			}

			bool MaxHeightOptimization::HasDependencies() const noexcept(true)
			{
				return true;
			}

			std::vector<std::string> MaxHeightOptimization::GetDependencies() const noexcept(true)
			{
				return { "Max Height Textures" };
			}

			bool MaxHeightOptimization::SupportsAddressLibrary() const noexcept(true)
			{
				return true;
			}

			bool MaxHeightOptimization::DoQuery() const noexcept(true)
			{
				// The editor code has been checked with this version only
				return VersionLists::GetEditorVersion() == VersionLists::EDITOR_SKYRIM_SE_1_7_99_0;
			}

			bool MaxHeightOptimization::DoActive([[maybe_unused]] Common::RelocatorDB::PatchDB* db) noexcept(true)
			{
				using namespace Common;

				//
				// The generation of the max height data loads and unloads the cells like in the render window, and that
				// includes work which has no effect on the heights. Skip it during the generation:
				//
				// - The objects of each cell are added to the list of the cell view, sorted, and removed one by one.
				// - Grass is placed on the land, it has no collision.
				// - After each column of cells, all loose meshes and textures in the data folder are searched again.
				//
				const Relocation add(ID(47415), 0x26);
				const Relocation remove(ID(47415), 0x40);
				if (add.BranchTargetTo(ID(328722)) && remove.BranchTargetTo(ID(328723)))
				{
					pointer_MaxHeightOptimization_AddCellObjects = reinterpret_cast<TCellObjects*>(
						add.WriteCall(&AddCellObjects));
					pointer_MaxHeightOptimization_RemoveCellObjects = reinterpret_cast<TCellObjects*>(
						remove.WriteCall(&RemoveCellObjects));
				}

				const Relocation grass(ID(318232), 0x92A);
				const Relocation grass_all(ID(230763), 0xBD);
				if (grass.BranchTargetTo(ID(495591)) && grass_all.BranchTargetTo(ID(495591)))
				{
					pointer_MaxHeightOptimization_CreateGrass = reinterpret_cast<TCreateGrass*>(
						grass.WriteCall(&CreateGrass));
					grass_all.WriteCall(&CreateGrass);
				}

				const Relocation files(ID(199017), 0x1B2);
				if (files.BranchTargetTo(ID(1005506)))
					pointer_MaxHeightOptimization_FindLooseFiles = reinterpret_cast<TFindLooseFiles*>(
						files.WriteCall(&FindLooseFiles));

				return true;
			}

			// Adds the objects of a loaded cell to the list of the cell view
			void MaxHeightOptimization::AddCellObjects(void* Cell)
			{
				if (!MaxHeightTextures::IsGenerating())
					pointer_MaxHeightOptimization_AddCellObjects(Cell);
			}

			// Removes the objects of a cell that is being unloaded from the list of the cell view
			void MaxHeightOptimization::RemoveCellObjects(void* Cell)
			{
				if (!MaxHeightTextures::IsGenerating())
				{
					pointer_MaxHeightOptimization_RemoveCellObjects(Cell);
					return;
				}

				// With a selected cell, the list only has its objects, and the editor doesn't change it here
				if (*reinterpret_cast<void**>(Common::ID(328739).Address()))
					return;

				// The generation unloads all cells, so the objects that were there before it can go at once
				const auto list = GetDlgItem(*reinterpret_cast<HWND*>(Common::ID(311301).Address()), 1156);
				if (ListView_GetItemCount(list) > 0)
					ListView_DeleteAllItems(list);
			}

			// Places the grass of a cell
			void MaxHeightOptimization::CreateGrass(void* GrassManager, void* Cell, bool* Cancel)
			{
				if (!MaxHeightTextures::IsGenerating())
					pointer_MaxHeightOptimization_CreateGrass(GrassManager, Cell, Cancel);
			}

			// Searches the loose files in the given folders
			void MaxHeightOptimization::FindLooseFiles(const char* Folders, const char* DataFolder, void* Location)
			{
				if (!MaxHeightTextures::IsGenerating())
					pointer_MaxHeightOptimization_FindLooseFiles(Folders, DataFolder, Location);
			}
		}
	}
}
