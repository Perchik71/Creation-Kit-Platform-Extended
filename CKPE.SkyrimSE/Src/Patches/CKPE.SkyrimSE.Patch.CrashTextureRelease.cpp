// Copyright © 2027 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/lgpl-3.0.html

#include <cstring>
#include <CKPE.Application.h>
#include <CKPE.Common.Interface.h>
#include <CKPE.Common.Relocation.h>
#include <CKPE.Common.AddressLibrary.h>
#include <CKPE.SkyrimSE.VersionLists.h>
#include <Patches/CKPE.SkyrimSE.Patch.CrashTextureRelease.h>

namespace CKPE
{
	namespace SkyrimSE
	{
		namespace Patch
		{
			CrashTextureRelease::CrashTextureRelease() : Common::Patch()
			{
				SetName("Crash Texture Release");
			}

			bool CrashTextureRelease::HasOption() const noexcept(true)
			{
				return false;
			}

			const char* CrashTextureRelease::GetOptionName() const noexcept(true)
			{
				return nullptr;
			}

			bool CrashTextureRelease::HasDependencies() const noexcept(true)
			{
				return false;
			}

			std::vector<std::string> CrashTextureRelease::GetDependencies() const noexcept(true)
			{
				return {};
			}

			bool CrashTextureRelease::SupportsAddressLibrary() const noexcept(true)
			{
				return true;
			}

			bool CrashTextureRelease::DoQuery() const noexcept(true)
			{
				// The editor code has been checked with this version only
				return VersionLists::GetEditorVersion() == VersionLists::EDITOR_SKYRIM_SE_1_7_99_0;
			}

			bool CrashTextureRelease::DoActive([[maybe_unused]] Common::RelocatorDB::PatchDB* db) noexcept(true)
			{
				using namespace Common;

				//
				// BSGraphics::Texture has up to three Direct3D objects: the texture (+0), the shader view (+10) and
				// one more (+8). When nobody uses the structure anymore, the editor releases all three of them, and
				// then once more before it deletes the structure. But it owns only one reference to each of them,
				// so the second time the objects can already be gone, for example when the editor is closed, CTD.
				//
				// The second release, rbx is the structure:
				//
				//   mov rcx, qword ptr ds:[rbx]
				//   test rcx, rcx
				//   je +6
				//   mov rax, qword ptr ds:[rcx]
				//   call qword ptr ds:[rax+0x10]					; Release
				//   ...											; the same for +8 and +10
				//   mov edx, 0x28									; +0x7B, delete the structure
				//
				static constexpr std::uint8_t code[] = {
					0x48, 0x8B, 0x0B, 0x48, 0x85, 0xC9, 0x74, 0x06, 0x48, 0x8B, 0x01, 0xFF, 0x50, 0x10,
					0x48, 0x8B, 0x4B, 0x08, 0x48, 0x85, 0xC9, 0x74, 0x06, 0x48, 0x8B, 0x01, 0xFF, 0x50, 0x10,
					0x48, 0x8B, 0x4B, 0x10, 0x48, 0x85, 0xC9, 0x74, 0x07, 0x48, 0x8B, 0x01, 0xFF, 0x50, 0x10, 0x90,
					0xBA, 0x28, 0x00, 0x00, 0x00 };

				const Relocation<> second_release(ID(1277081), 0x4E);
				if (memcmp((const void*)second_release.Address(), code, sizeof(code)))
					return true;

				// Skip it: jmp +0x7B
				second_release.Write({ 0xEB, 0x2B, 0x90 });

				return true;
			}
		}
	}
}
