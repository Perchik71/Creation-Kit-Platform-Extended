// Copyright © 2026 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/lgpl-3.0.html

#include <cstring>
#include <xbyak.h>
#include <EditorAPI/IDs.h>
#include <CKPE.Common.Relocation.h>
#include <CKPE.Fallout4.VersionLists.h>
#include <Patches/CKPE.Fallout4.Patch.FixDualWieldStackSplit.h>

namespace CKPE
{
	namespace Fallout4
	{
		namespace Patch
		{
			// Replaces the tail search of the split. A null search key becomes the ExtraDataList of the source stack (rbx).
			class SplitTailCode : public Xbyak::CodeGenerator
			{
			public:
				explicit SplitTailCode(const Xbyak::Reg64& a_key) : Xbyak::CodeGenerator()
				{
					Xbyak::Label loop, done;

					sub(edi, eax);
					mov(dword[rbx + 0x20], eax);
					test(a_key, a_key);
					cmovz(a_key, ptr[rbx + 0x18]);
					L(loop);
					mov(rax, ptr[rbx + 0x10]);
					test(rax, rax);
					jz(done);
					mov(rbx, rax);
					jmp(loop);
					L(done);
				}
			};

			FixDualWieldStackSplit::FixDualWieldStackSplit() : Common::Patch()
			{
				SetName("Fixed crash on NPC with two of the same melee weapon");
			}

			bool FixDualWieldStackSplit::HasOption() const noexcept(true)
			{
				return false;
			}

			const char* FixDualWieldStackSplit::GetOptionName() const noexcept(true)
			{
				return nullptr;
			}

			bool FixDualWieldStackSplit::HasDependencies() const noexcept(true)
			{
				return false;
			}

			std::vector<std::string> FixDualWieldStackSplit::GetDependencies() const noexcept(true)
			{
				return {};
			}

			bool FixDualWieldStackSplit::DoQuery() const noexcept(true)
			{
				const auto version = VersionLists::GetEditorVersion();
				return (version != VersionLists::EDITOR_FALLOUT_C4_1_10_943_1) && (version <= VersionLists::EDITOR_FALLOUT_C4_LAST);
			}

			bool FixDualWieldStackSplit::DoActive(Common::RelocatorDB::PatchDB* db) noexcept(true)
			{
				using namespace Common;

				// BGSInventoryItem::SetStackEquipped. rbx is the source stack. The search key is r15 in 1.10.162.0, r14 later.
				const Relocation<> site(EditorAPI::IDs::BGSInventoryItem::SetStackEquipped, Offset{ 0x1F8, 0x1B1 });

				// sub edi, eax; mov [rbx+20h], eax; mov rax, [rbx+10h]
				constexpr std::uint8_t expected[]{ 0x2B, 0xF8, 0x89, 0x43, 0x20, 0x48, 0x8B, 0x43, 0x10 };
				if (std::memcmp(reinterpret_cast<const void*>(site.Address()), expected, sizeof(expected)))
					return false;

				const bool old = VersionLists::GetEditorVersion() == VersionLists::EDITOR_FALLOUT_C4_1_10_162_0;
				const SplitTailCode code(old ? Xbyak::util::r15 : Xbyak::util::r14);

				// Size of the replaced code. It is 9 bytes longer in 1.10.162.0.
				const std::size_t size = old ? 36 : 27;
				if (code.getSize() > size)
					return false;

				site.Write(code.getCode(), code.getSize());
				if (code.getSize() < size)
					Relocation<>(site.Address() + code.getSize()).WriteFill(NOP, size - code.getSize());

				return true;
			}
		}
	}
}
