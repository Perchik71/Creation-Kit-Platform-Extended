// Copyright © 2026 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/lgpl-3.0.html

#include <windows.h>
#include <CKPE.Utils.h>
#include <CKPE.Application.h>
#include <CKPE.Common.Interface.h>
#include <CKPE.SkyrimSE.VersionLists.h>
#include <Patches/CKPE.SkyrimSE.Patch.BSArchiveCompression.h>

namespace CKPE
{
	namespace SkyrimSE
	{
		namespace Patch
		{
			// Next to TempArchiveScript.txt and TempArchiveFileList.txt of the editor
			constexpr static char TEMP_COMPRESSION_LIST[] = "TempArchiveCompressionList.txt";
			// The files that are stored without compression, one per line: a name or a mask of the extension
			constexpr static char UNCOMPRESSED_FILES[] = "*.xwm\r\n";

			std::uintptr_t pointer_BSArchiveCompression_Format = 0;

			BSArchiveCompression::BSArchiveCompression() : Common::Patch()
			{
				SetName("BSArchive Compression");
			}

			bool BSArchiveCompression::HasOption() const noexcept(true)
			{
				return false;
			}

			const char* BSArchiveCompression::GetOptionName() const noexcept(true)
			{
				return nullptr;
			}

			bool BSArchiveCompression::HasDependencies() const noexcept(true)
			{
				return false;
			}

			std::vector<std::string> BSArchiveCompression::GetDependencies() const noexcept(true)
			{
				return {};
			}

			bool BSArchiveCompression::SupportsAddressLibrary() const noexcept(true)
			{
				return true;
			}

			bool BSArchiveCompression::DoQuery() const noexcept(true)
			{
				// The editor code has been checked with this version only
				return VersionLists::GetEditorVersion() == VersionLists::EDITOR_SKYRIM_SE_1_7_99_0;
			}

			bool BSArchiveCompression::DoActive([[maybe_unused]] Common::RelocatorDB::PatchDB* db) noexcept(true)
			{
				using namespace Common;

				//
				// The editor writes a script and packs the archive with Archive.exe. The script compresses either
				// all files or none. But the game reads music, and any sound with a priority of 64 or less, without
				// decompressing it, and it can't stream a compressed .xwm larger than 4 MB, CTD.
				//
				// Archive.exe has the command "Compression Flag List", which the editor doesn't use. It inverts
				// the compression of the files in the list. So it's added after the line with the compression:
				//
				//   lea rdx, qword ptr ds:[<"  Check: Compress Archive">]
				//   lea rcx, qword ptr ss:[rsp+0x40]
				//   call <BSString::Format>						; +0x428, call AddCompressionList
				//   ...
				//   mov rcx, qword ptr ds:[<"TempArchiveScript.txt">]
				//   call qword ptr ds:[<&DeleteFileA>]				; +0x678, call RemoveScript
				//
				const Relocation format(ID(328203), 0x428);
				const Relocation remove(ID(328203), 0x678);
				if (format.BranchTargetTo(ID(729846)) &&
					(*reinterpret_cast<const std::uint16_t*>(remove.Address()) == 0x15FF))
				{
					pointer_BSArchiveCompression_Format = format.WriteCall(&AddCompressionList);
					remove.WriteCall(&RemoveScript);
					remove.WriteFill<5>(NOP, 1);
				}

				return true;
			}

			void BSArchiveCompression::AddCompressionList(void* Line, const char* Text) noexcept(true)
			{
				auto file = CreateFileA(TEMP_COMPRESSION_LIST, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
					FILE_ATTRIBUTE_NORMAL, nullptr);

				if (file != INVALID_HANDLE_VALUE)
				{
					DWORD written = 0;
					WriteFile(file, UNCOMPRESSED_FILES, sizeof(UNCOMPRESSED_FILES) - 1, &written, nullptr);
					CloseHandle(file);
				}

				// Archive.exe ignores the command if there is no such file
				fast_call<void>(pointer_BSArchiveCompression_Format, Line, "%s  Compression Flag List: %s\n",
					Text, TEMP_COMPRESSION_LIST);
			}

			std::int32_t __stdcall BSArchiveCompression::RemoveScript(const char* FileName) noexcept(true)
			{
				DeleteFileA(TEMP_COMPRESSION_LIST);
				return DeleteFileA(FileName);
			}
		}
	}
}
