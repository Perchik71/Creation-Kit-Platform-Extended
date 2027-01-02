// Copyright © 2026 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/lgpl-3.0.html

#include <windows.h>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <unordered_set>
#include <vector>
#include <CKPE.Utils.h>
#include <CKPE.Application.h>
#include <CKPE.Common.Interface.h>
#include <CKPE.Common.LogWindow.h>
#include <CKPE.Common.Relocation.h>
#include <CKPE.Common.AddressLibrary.h>
#include <CKPE.SkyrimSE.VersionLists.h>
#include <EditorAPI/B/BSExtraData.h>
#include <EditorAPI/T/TESBoundObject.h>
#include <EditorAPI/T/TESDataHandler.h>
#include <EditorAPI/T/TESFile.h>
#include <EditorAPI/T/TESObjectCELL.h>
#include <EditorAPI/T/TESVersionControl.h>
#include <Patches/CKPE.SkyrimSE.Patch.SaveLargeReferences.h>

namespace CKPE
{
	namespace SkyrimSE
	{
		namespace Patch
		{
			namespace
			{
				using EditorAPI::TESFile;
				using namespace EditorAPI::Forms;

				constexpr std::uint32_t REFR_FULL_LOD = 0x10000;
				constexpr std::uint32_t BASE_MARKER = 0x800000;
				constexpr std::uint32_t PLANE_MARKER_ID = 0x17;

				// The large references of all loaded files except the active one in a worldspace, a hash table with one
				// entry per cell
				struct LargeReferenceTable
				{
					struct Entry
					{
						std::uint32_t cell;				// 00
						const std::uint32_t* refs;		// 08 number of references, then their form IDs
						const Entry* next;				// 10 nullptr if the entry is empty
					};

					std::uint8_t pad00[0xC];			// 00
					std::uint32_t capacity;				// 0C
					std::uint8_t pad10[0x20];			// 10
					const Entry* entries;				// 30
				};
				static_assert(sizeof(LargeReferenceTable::Entry) == 0x18);
				static_assert(offsetof(LargeReferenceTable, capacity) == 0xC);
				static_assert(offsetof(LargeReferenceTable, entries) == 0x30);

				struct Collector
				{
					const TESFile* file{ nullptr };
					std::unordered_set<std::uint32_t> known;					// already large in another file
					std::map<std::uint32_t, std::set<std::uint32_t>> cells;		// sorted, so that the order never changes
				};

				Collector* collector = nullptr;

				std::uintptr_t pointer_SaveLargeReferences_GetBool = 0;
				std::uintptr_t pointer_SaveLargeReferences_UseVersionControl = 0;
				std::uintptr_t pointer_SaveLargeReferences_VisitReferences = 0;
				std::uintptr_t pointer_SaveLargeReferences_VisitReference = 0;
				std::uintptr_t pointer_SaveLargeReferences_IsLargeReference = 0;
				std::uintptr_t pointer_SaveLargeReferences_WriteChunk = 0;
				std::uintptr_t pointer_SaveLargeReferences_IsFromMaster = 0;
				std::uintptr_t pointer_SaveLargeReferences_Load = 0;

				bool IsMasterFileName(const std::string& name) noexcept(true)
				{
					return (name.length() > 4) && !_stricmp(name.c_str() + name.length() - 4, ".esm");
				}

				bool HasFlag(const TESForm* form, std::uint32_t flag) noexcept(true)
				{
					// The record flags, as they are in the file
					return (*(const std::uint32_t*)((std::uintptr_t)form + 0x10) & flag) == flag;
				}

				bool IsFlat(const TESForm* base) noexcept(true)
				{
					const auto bound = static_cast<const TESBoundObject*>(base)->GetBoundData();
					return (bound.boundMin.x == bound.boundMax.x) || (bound.boundMin.y == bound.boundMax.y) ||
						(bound.boundMin.z == bound.boundMax.z);
				}

				bool ShouldBeListed(const TESObjectREFR* ref) noexcept(true)
				{
					// Persistent references are never unloaded once they are large
					const auto base = ref->GetParent();
					if (!base || !ref->IsModified() || ref->IsDeleted() || ref->IsTemporary() || ref->IsQuestItem())
						return false;

					if ((base->GetFormType() != TESForm::ftStatic) && (base->GetFormType() != TESForm::ftMovableStatic))
						return false;

					// An override of another file's reference is only listed if it already is a large reference there
					const auto owner = ref->GetFile(0);
					if (owner && (owner != collector->file))
						return collector->known.contains(ref->GetFormID());

					// A large reference that is initially disabled keeps the LOD of its cell visible
					if (ref->IsInitialDisabled() || HasFlag(ref, REFR_FULL_LOD))
						return false;

					if (HasFlag(base, BASE_MARKER) && (base->GetFormID() != PLANE_MARKER_ID))
						return false;

					if (!ref->GetExtraData()->HasType<EditorAPI::ExtraPrimitive>() && IsFlat(base))
						return false;

					return fast_call<bool>(pointer_SaveLargeReferences_IsLargeReference, ref);
				}

				// false if the worldspace isn't being saved to an active .esm file
				bool Collect(TESWorldSpace* world, Collector& data) noexcept(true)
				{
					const auto handler = EditorAPI::TESDataHandler::GetSingleton();
					const auto file = handler ? handler->ActiveMod : nullptr;
					if (!file || !IsMasterFileName(file->GetFileName().c_str()))
						return false;

					// A check-in saves to another file, but the update of the cell offsets to the active one
					if (EditorAPI::TESVersionControl::BatchMode() && (EditorAPI::TESVersionControl::TargetFile() != file))
						return false;

					data.file = file;

					const auto table = reinterpret_cast<const LargeReferenceTable*>(world->rnam);
					for (std::uint32_t i = 0; table->entries && (i < table->capacity); i++)
					{
						const auto& entry = table->entries[i];
						if (entry.next && entry.refs)
							data.known.insert(entry.refs + 1, entry.refs + 1 + entry.refs[0]);
					}

					void* context = &data;
					collector = &data;
					fast_call<void>(pointer_SaveLargeReferences_VisitReferences, world, &context);
					collector = nullptr;

					return true;
				}
			}

			SaveLargeReferences::SaveLargeReferences() : Common::Patch()
			{
				SetName("Save Large References");
			}

			bool SaveLargeReferences::HasOption() const noexcept(true)
			{
				return true;
			}

			const char* SaveLargeReferences::GetOptionName() const noexcept(true)
			{
				return "CreationKit:bSaveLargeReferences";
			}

			bool SaveLargeReferences::HasDependencies() const noexcept(true)
			{
				return true;
			}

			std::vector<std::string> SaveLargeReferences::GetDependencies() const noexcept(true)
			{
				return { "Console" };
			}

			bool SaveLargeReferences::DoQuery() const noexcept(true)
			{
				return VersionLists::GetEditorVersion() <= VersionLists::EDITOR_SKYRIM_SE_LAST;
			}

			bool SaveLargeReferences::DoActive([[maybe_unused]] Common::RelocatorDB::PatchDB* db) noexcept(true)
			{
				using namespace Common;

				//
				// TESWorldSpace::Load, 'RNAM':
				//
				//   mov rdx, qword ptr ss:[rsp+0x138]				; file
				//   mov rcx, rax									; TESWorldSpace::rnam
				//   call <load large references>					; call LoadLargeReferences
				//
				// TESWorldSpace::Save, one of the conditions for a partial form:
				//
				//   mov rcx, qword ptr ss:[rsp+0x60]				; this
				//   call <TESForm::IsFromMaster>					; call CanBePartial
				//
				// And in a full form, after the editor ID:
				//
				//   lea rcx, qword ptr ds:[<bUseVersionControl>]	; mov rcx, qword ptr ss:[rsp+0x60] (this)
				//   call <Setting::GetBool>						; call WriteLargeReferences
				//   movzx eax, al
				//   test eax, eax
				//   je <no RNAM>
				//   ...											; only during a check-in
				//   mov rax, qword ptr ss:[rsp+0x60]
				//   add rax, 0x280									; TESWorldSpace::rnam
				//   mov edx, 'RNAM'
				//
				const Relocation<> load(ID(154136), 0x3E7);
				const Relocation<> from_master(ID(160770), 0x56);
				const Relocation<> setting(ID(160770), 0x112);
				const Relocation<> get_bool(ID(160770), 0x119);

				static constexpr std::uint8_t code_setting[] = { 0x48, 0x8D, 0x0D };
				static constexpr std::uint8_t code_test[] = { 0x0F, 0xB6, 0xC0, 0x85, 0xC0, 0x74 };
				static constexpr std::uint8_t code_rnam[] = { 0x48, 0x8B, 0x44, 0x24, 0x60, 0x48, 0x05, 0x80, 0x02, 0x00, 0x00,
					0xBA, 0x52, 0x4E, 0x41, 0x4D };

				if (memcmp((const void*)setting.Address(), code_setting, sizeof(code_setting)) ||
					memcmp((const void*)(get_bool.Address() + 5), code_test, sizeof(code_test)) ||
					memcmp((const void*)Relocation(ID(160770), 0x147).Address(), code_rnam, sizeof(code_rnam)) ||
					!get_bool.BranchTargetTo(ID(571749)) || !from_master.BranchTargetTo(ID(392526)) ||
					!load.BranchTargetTo(ID(83199)))
				{
					_CONSOLE("Save Large References: this version of the editor isn't supported, no large references are saved");
					return true;
				}

				pointer_SaveLargeReferences_UseVersionControl = ID(104607).Address();
				pointer_SaveLargeReferences_VisitReferences = ID(313150).Address();
				pointer_SaveLargeReferences_IsLargeReference = ID(150116).Address();
				pointer_SaveLargeReferences_WriteChunk = ID(303309).Address();
				pointer_SaveLargeReferences_VisitReference = Relocation(ID(293896)).WriteJump(&VisitReference);

				setting.Write({ 0x48, 0x8B, 0x4C, 0x24, 0x60, 0x66, 0x90 });
				pointer_SaveLargeReferences_GetBool = get_bool.WriteCall(&WriteLargeReferences);
				pointer_SaveLargeReferences_IsFromMaster = from_master.WriteCall(&CanBePartial);
				pointer_SaveLargeReferences_Load = load.WriteCall(&LoadLargeReferences);

				return true;
			}

			bool SaveLargeReferences::LoadLargeReferences(void* table, EditorAPI::TESFile* file) noexcept(true)
			{
				// The active file gets new ones when it's saved, what it had before doesn't count
				return !file->IsActive() && fast_call<bool>(pointer_SaveLargeReferences_Load, table, file);
			}

			std::uint32_t SaveLargeReferences::VisitReference(void** context, EditorAPI::Forms::TESObjectREFR* ref) noexcept(true)
			{
				if (!collector || (*context != collector))
					return fast_call<std::uint32_t>(pointer_SaveLargeReferences_VisitReference, context, ref);

				if (ref && ShouldBeListed(ref))
				{
					if (const auto cell = ref->GetParentCell())
						collector->cells[((std::uint32_t)cell->GetGridX() << 16) | (std::uint16_t)cell->GetGridY()].insert(ref->GetFormID());
				}

				return 1;
			}

			bool SaveLargeReferences::CanBePartial(EditorAPI::Forms::TESWorldSpace* world) noexcept(true)
			{
				// The game doesn't read large references from a partial form
				Collector data;
				return fast_call<bool>(pointer_SaveLargeReferences_IsFromMaster, world) &&
					(!Collect(world, data) || data.cells.empty());
			}

			bool SaveLargeReferences::WriteLargeReferences(EditorAPI::Forms::TESWorldSpace* world) noexcept(true)
			{
				const bool version_control = fast_call<bool>(pointer_SaveLargeReferences_GetBool,
					pointer_SaveLargeReferences_UseVersionControl);

				Collector data;
				if (!Collect(world, data))
					return version_control;

				std::size_t count = 0;
				std::vector<std::uint32_t> chunk;

				for (const auto& [cell, refs] : data.cells)
				{
					chunk.assign({ cell, (std::uint32_t)refs.size() });
					for (const auto ref : refs)
						chunk.insert(chunk.end(), { ref, cell });

					fast_call<void>(pointer_SaveLargeReferences_WriteChunk, 0x4D414E52, chunk.data(), (std::uint32_t)chunk.size(), false);
					count += refs.size();
				}

				if (count && !EditorAPI::TESVersionControl::BatchMode())
					_CONSOLE("Save Large References: %zu reference(s) in %zu cell(s) of worldspace %s (%08X)", count, data.cells.size(),
						world->EditorID ? world->EditorID : "", world->GetFormID());

				// The editor skips its own large references
				return false;
			}
		}
	}
}
