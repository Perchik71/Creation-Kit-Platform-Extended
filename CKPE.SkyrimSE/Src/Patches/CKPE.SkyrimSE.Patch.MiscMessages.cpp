// Copyright © 2025 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/lgpl-3.0.html

#include <CKPE.Application.h>
#include <CKPE.Common.Interface.h>
#include <CKPE.SkyrimSE.VersionLists.h>
#include <EditorAPI/B/BGSAliasClasses.h>
#include <EditorAPI/T/TESObjectREFR.h>
#include <Patches/CKPE.SkyrimSE.Patch.Console.h>
#include <Patches/CKPE.SkyrimSE.Patch.MiscMessages.h>


namespace CKPE
{
	namespace SkyrimSE
	{
		namespace Patch
		{
			static void WriteToConsoleAndAssertion(const std::string& a_message) noexcept(true)
			{
				Console::Log("[ASSERTION] %s", a_message.c_str());
				CKPE_ASSERT_MSG_FMT(0, "%s", a_message.c_str());
			}

			MiscMessages::MiscMessages() : Common::Patch()
			{
				SetName("Misc Messages");
			}

			bool MiscMessages::HasOption() const noexcept(true)
			{
				return false;
			}

			const char* MiscMessages::GetOptionName() const noexcept(true)
			{
				return nullptr;
			}

			bool MiscMessages::HasDependencies() const noexcept(true)
			{
				return false;
			}

			std::vector<std::string> MiscMessages::GetDependencies() const noexcept(true)
			{
				return {};
			}

			bool MiscMessages::SupportsAddressLibrary() const noexcept(true)
			{
				return true;
			}

			bool MiscMessages::DoQuery() const noexcept(true)
			{
				return VersionLists::GetEditorVersion() <= VersionLists::EDITOR_SKYRIM_SE_LAST;
			}

			bool MiscMessages::DoActive([[maybe_unused]] Common::RelocatorDB::PatchDB* db) noexcept(true)
			{
				using namespace Common;

				if (VersionLists::GetEditorVersion() > VersionLists::EDITOR_SKYRIM_SE_1_6_438)
				{
					//
					// Add additional information to the error
					//
					auto rva = Relocation(ID(171828), 0xC54).Address();
					Detours::DetourCall(rva, (std::uintptr_t)&sub);
					SafeWrite::WriteNop(rva - 0x18, 7);
					SafeWrite::Write(rva - 0xD, { 0xC0 });
				}

				//
				// Add the names of the mesh and the .nif to "Geometry being converted is missing from the object palette"
				//
				// The mesh is in rsi, so it's passed to the function instead of the text of the message:
				//
				//   cmp rax, rsi									; -0x27
				//   ...
				//   lea r8, qword ptr ds:[<text>]					; -0x13, mov r8, rsi
				//   mov edx, 0x5AD
				//   lea rcx, qword ptr ds:[<source file>]
				//   call <assert>									; call missingInPalette
				//
				const Relocation palette_assert(ID(404345), 0x143);
				if (palette_assert.BranchTargetTo(ID(606662)) &&
					(*reinterpret_cast<const std::uint32_t*>(palette_assert.Address() - 0x27) == 0x75C63B48))
				{
					SafeWrite::WriteNop(palette_assert.Address() - 0x13, 7);
					SafeWrite::Write(palette_assert.Address() - 0x13, { 0x4C, 0x8B, 0xC6 });
					palette_assert.WriteCall(&missingInPalette);
				}

				//
				// "Alias '%s' %i uses non-preceding or created alias '%s' %i. This alias cannot be filled."
				// Name the quest and say which of the two it is. The function that prints it is replaced:
				//
				//   mov qword ptr ss:[rsp+0x10], rdx
				//   mov qword ptr ss:[rsp+0x8], rcx
				//   sub rsp, 0x58
				//
				const Relocation alias_warning(ID(111064));
				if ((*reinterpret_cast<const std::uint64_t*>(alias_warning.Address()) == 0x4C89481024548948) &&
					(*reinterpret_cast<const std::uint32_t*>(alias_warning.Address() + 8) == 0x83480824))
					alias_warning.WriteJump(&aliasDependency);

				// Skip "Queued ref '%s' (%08X) of type %s"
				Relocation(ID(229599), 0x66).Write({ 0x90, 0xE9 });
				// Skip "%s took %.2f ms to PostProcess.  This may cause a hitch in segment '%s'."
				Relocation(ID{ 743240, 959457 }, Offset{ 0x1E8, 0x284 }).WriteFill(NOP, 5);
				// Skip "File '%s' is changing ref (%08X):\r\nfrom base '%s' (%08X) to base '%s' (%08X)\r\nfrom cell '%s' (%08X) to cell '%s' (%08X)."
				Relocation(ID(551172), Offset{ 0x19BA, 0x19DE }).WriteFill(NOP, 5);
				// Check parent form
				//Relocation(ID(559672)).WriteJump(std::addressof(getParentForm));

				return true;
			}

			void MiscMessages::sub(std::int64_t type_error, const char* format_message, ...) noexcept(true)
			{
				// It is necessary to get the stack of the calling function.
				auto rsp = (std::uintptr_t)_AddressOfReturnAddress() + 8;

				va_list ap;
				va_start(ap, format_message);
				{
					auto form = *(EditorAPI::Forms::TESObjectREFR**)(rsp + 0xDC0);
					if (form)
					{
						auto editorID = form->EditorID;
						auto cell = form->GetParentCell();
						if (cell)
						{
							auto cellEditorID = cell->EditorID;
							Console::LogWarning((Console::MsgType)type_error,
								"Ref \"%s\" (0x%08X) in Cell \"%s\" (0x%08X) light radius %.2f is less than minimum of 20.",
								editorID ? editorID : "", form->FormID, cellEditorID ? cellEditorID : "",
								cell->FormID, va_arg(ap, float));
						}
						else
							Console::LogWarning((Console::MsgType)type_error,
								"Ref \"%s\" (0x%08X) light radius %.2f is less than minimum of 20.",
								editorID ? editorID : "", form->FormID, va_arg(ap, float));
					}
					else
						Console::LogWarning((Console::MsgType)type_error,
							"Ref UNKNOWN light radius %.2f is less than minimum of 20.", va_arg(ap, float));
				}
				va_end(ap);
			}

			void MiscMessages::missingInPalette(const char* file, int line, std::int64_t geometry) noexcept(true)
			{
				// The editor has already renamed the root node to "BASE <path to the .nif>".
				auto root = geometry;
				while (auto parent = *(std::int64_t*)(root + 0x30))
					root = parent;

				auto meshName = *(const char**)(geometry + 0x10);
				auto rootName = *(const char**)(root + 0x10);

				Console::LogAssert(file, line,
					"Geometry being converted is missing from the object palette: mesh \"%s\" in \"%s\"",
					meshName ? meshName : "<no name>", rootName ? rootName : "<no name>");
			}

			void MiscMessages::aliasDependency(const void* alias, const void* dependency) noexcept(true)
			{
				using namespace EditorAPI;

				auto refAlias = reinterpret_cast<const BGSBaseAlias*>(alias);
				auto depAlias = reinterpret_cast<const BGSBaseAlias*>(dependency);

				auto aliasName = (const char*)refAlias->unk08;
				if (!aliasName) aliasName = "UNNAMED";

				auto quest = (const Forms::TESForm*)refAlias->unk10;
				auto questID = quest ? quest->EditorID : nullptr;
				if (!questID) questID = "";
				auto questFormID = quest ? quest->FormID : 0;

				if (!depAlias)
				{
					Console::LogWarning(Console::QUESTS,
						"Alias '%s' %i in quest '%s' (%08X) depends on an alias that doesn't exist in this quest.",
						aliasName, refAlias->id, questID, questFormID);
					return;
				}

				auto depName = (const char*)depAlias->unk08;
				if (!depName) depName = "UNNAMED";

				// The editor accepts any preceding alias, except those that create a reference.
				bool preceding = false;
				if (quest)
				{
					auto aliases = *(const BGSBaseAlias***)((std::uintptr_t)quest + 0x40);
					auto count = *(std::uint32_t*)((std::uintptr_t)quest + 0x50);

					for (std::uint32_t i = 0; (i < count) && (aliases[i] != refAlias); i++)
					{
						if (aliases[i] == depAlias)
						{
							preceding = true;
							break;
						}
					}
				}

				// The game fills all aliases first, in the order of the Quest Aliases tab, and a created one counts as filled.
				// Only then it creates the references, in the order of a hash table, and clears an alias whose target
				// hasn't been created yet.
				// Conditions are checked while filling, so they don't see where the created reference will be.
				if (preceding)
					Console::LogWarning(Console::QUESTS,
						"Alias '%s' %i in quest '%s' (%08X) depends on alias '%s' %i, which uses \"Create Reference to Object\". "
						"The game creates these references after all aliases are filled, in an unpredictable order, "
						"no matter how the aliases are ordered in the quest, so '%s' may be left empty.",
						aliasName, refAlias->id, questID, questFormID, depName, depAlias->id, aliasName);
				else
					Console::LogWarning(Console::QUESTS,
						"Alias '%s' %i in quest '%s' (%08X) depends on alias '%s' %i, which isn't above it on the Quest Aliases tab. "
						"The game fills aliases from top to bottom, so '%s' is still empty when '%s' needs it.",
						aliasName, refAlias->id, questID, questFormID, depName, depAlias->id, depName, aliasName);
			}

			void* MiscMessages::getParentForm(void* form) noexcept(true)
			{
				using namespace EditorAPI::Forms;

				auto refr = reinterpret_cast<TESObjectREFR*>(form);
				if (!refr) WriteToConsoleAndAssertion("Refr is nullptr");
				if (!refr->IsReference()) WriteToConsoleAndAssertion("A form with the Reference type is expected");
				auto parentForm = refr->GetParent();
				if (!parentForm && !refr->IsDeleted()) WriteToConsoleAndAssertion(std::format("The Reference 0x{:08X} not contain the parent form", refr->FormID));
				return parentForm;
			}
		}
	}
}