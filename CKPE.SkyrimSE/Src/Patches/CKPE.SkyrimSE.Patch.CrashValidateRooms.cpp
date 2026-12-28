// Copyright © 2026 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/lgpl-3.0.html

#include <CKPE.Utils.h>
#include <CKPE.SafeWrite.h>
#include <CKPE.Application.h>
#include <CKPE.Common.Interface.h>
#include <CKPE.SkyrimSE.VersionLists.h>
#include <EditorAPI/T/TESObjectREFR.h>
#include <Patches/CKPE.SkyrimSE.Patch.CrashValidateRooms.h>

namespace CKPE
{
	namespace SkyrimSE
	{
		namespace Patch
		{
			static std::uintptr_t pointer_CrashValidateRooms_GetPrimitive = 0;
			static std::uintptr_t pointer_CrashValidateRooms_GetHalfExtents = 0;

			static void* CrashValidateRoomsGetPrimitive(EditorAPI::Forms::TESObjectREFR* Ref) noexcept(true)
			{
				return Ref ? fast_call<void*>(pointer_CrashValidateRooms_GetPrimitive, Ref->GetExtraData()) : nullptr;
			}

			// Replaces NiPointer<TESObjectREFR>::get, a reference without a primitive is reported as nullptr
			static EditorAPI::Forms::TESObjectREFR* CrashValidateRoomsGetRef(
				EditorAPI::Forms::TESObjectREFR** Ref) noexcept(true)
			{
				return CrashValidateRoomsGetPrimitive(*Ref) ? *Ref : nullptr;
			}

			// Returns the half extents of the room box, or nullptr if the reference has no primitive
			static void* CrashValidateRoomsGetHalfExtents(EditorAPI::Forms::TESObjectREFR** Ref) noexcept(true)
			{
				auto primitive = CrashValidateRoomsGetPrimitive(*Ref);
				return primitive ? fast_call<void*>(pointer_CrashValidateRooms_GetHalfExtents, primitive) : nullptr;
			}

			CrashValidateRooms::CrashValidateRooms() : Common::Patch()
			{
				SetName("Crash Validate Rooms");
			}

			bool CrashValidateRooms::HasOption() const noexcept(true)
			{
				return false;
			}

			const char* CrashValidateRooms::GetOptionName() const noexcept(true)
			{
				return nullptr;
			}

			bool CrashValidateRooms::HasDependencies() const noexcept(true)
			{
				return false;
			}

			std::vector<std::string> CrashValidateRooms::GetDependencies() const noexcept(true)
			{
				return {};
			}

			bool CrashValidateRooms::SupportsAddressLibrary() const noexcept(true)
			{
				return true;
			}

			bool CrashValidateRooms::DoQuery() const noexcept(true)
			{
				return true;
			}

			bool CrashValidateRooms::DoActive([[maybe_unused]] Common::RelocatorDB::PatchDB* db) noexcept(true)
			{
				using namespace Common;

				//
				// World > "Validate room/portal alignment" walks through the references of a cell twice, it checks
				// the portal markers first and the room markers after that. Both callbacks take the box of a marker
				// from its primitive (XPRM) and never check that the reference has one:
				//
				//   primitive = GetPrimitive(ref->extraData);		; nullptr if there is no XPRM
				//   half_extents = primitive + 0xC;				; CTD
				//
				// If a plugin deletes a room marker of its master, only NAME is left in the record. So one deleted
				// marker in the cell is enough to crash the editor.
				//

				const ID portal_callback(553754);
				const ID room_callback(553757);

				pointer_CrashValidateRooms_GetPrimitive = ID(256958).Address();
				pointer_CrashValidateRooms_GetHalfExtents = ID(23457).Address();

				// The editor already checks these references for nullptr and skips them, so it's enough to
				// return nullptr for a reference without a primitive:
				//
				//   lea rcx, qword ptr ss:[ref]
				//   call <NiPointer::get>
				//   test rax, rax

				Relocation(portal_callback, 0x25).WriteCall(std::addressof(CrashValidateRoomsGetRef));						// portal marker
				Relocation(portal_callback, 0x112).WriteCall(std::addressof(CrashValidateRoomsGetRef));						// first room of the portal
				Relocation(portal_callback, Offset{ 0x128, 0x13D }).WriteCall(std::addressof(CrashValidateRoomsGetRef));	// second room of the portal
				Relocation(room_callback, 0x27).WriteCall(std::addressof(CrashValidateRoomsGetRef));						// room marker

				// There is no check for the linked rooms (XLRM) of a room marker. Four getters in a row are
				// replaced with one function, this leaves enough space for the missing check:
				//
				//   lea rcx, qword ptr ss:[linked_room]
				//   call CrashValidateRoomsGetHalfExtents			; +0x959
				//   test rax, rax
				//   je <next_linked_room>							; +0x19DA, releases the reference
				//   nop...
				//   mov rdx, rax									; +0x976

				Offset link_room_begin{ 0x944, 0x959 };
				Offset link_room_end{ 0x961, 0x976 };

				const Relocation linked_room(room_callback, link_room_begin);

				SafeWrite::WriteNop(linked_room.Address(), link_room_end.Value() - link_room_begin.Value());
				SafeWrite::Write(linked_room.Address() + 5, { 0x48, 0x85, 0xC0, 0x0F, 0x84, 0x73, 0x10, 0x00, 0x00 });
				linked_room.WriteCall(std::addressof(CrashValidateRoomsGetHalfExtents));

				return true;
			}
		}
	}
}
