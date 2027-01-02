// Copyright © 2026 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/lgpl-3.0.html

#include <windows.h>
#include <commctrl.h>
#include <algorithm>
#include <cstring>
#include <utility>
#include <vector>
#include <CKPE.Utils.h>
#include <CKPE.Application.h>
#include <CKPE.Common.EditorUI.h>
#include <CKPE.Common.Interface.h>
#include <CKPE.Common.LogWindow.h>
#include <CKPE.Common.Relocation.h>
#include <CKPE.Common.AddressLibrary.h>
#include <CKPE.SkyrimSE.VersionLists.h>
#include <EditorAPI/B/BSTArray.h>
#include <EditorAPI/T/TESForm.h>
#include <Patches/CKPE.SkyrimSE.Patch.SelectFormMultiple.h>

namespace CKPE
{
	namespace SkyrimSE
	{
		namespace Patch
		{
			namespace
			{
				using EditorAPI::Forms::TESForm;

				constexpr std::uint32_t MENU_ADD = 0x9ED4;

				// What the dialog gets from the function that opens it
				struct SelectFormParam
				{
					void* forms;							// 00
					TESForm* current;						// 08
					void* filter;							// 10
					void* filterData;						// 18
					EditorAPI::BSTArray<TESForm*>* output;	// 20 gets all selected forms, nullptr if only one is wanted
					bool allowNew;							// 28
					std::uint32_t newType;					// 2C
				};
				static_assert(offsetof(SelectFormParam, output) == 0x20);
				static_assert(sizeof(SelectFormParam) == 0x30);

				// How the user opens the dialog from the list
				enum class Request
				{
					InsertKey,
					Menu,
				};

				// Where the list puts a new form
				enum class Position
				{
					Last,
					First,
					AfterSelected,							// the selection is lost afterwards
				};

				EditorAPI::BSTArray<TESForm*>* output = nullptr;
				TESForm* next_form = nullptr;

				std::uintptr_t pointer_SelectFormMultiple_SelectForm = 0;
				std::uintptr_t pointer_SelectFormMultiple_SelectFormByType = 0;
				std::uintptr_t pointer_SelectFormMultiple_DialogProc = 0;

				std::intptr_t DialogProc(HWND dialog, std::uint32_t message, WPARAM wParam, LPARAM lParam) noexcept(true)
				{
					if ((message == WM_INITDIALOG) && lParam && output)
						reinterpret_cast<SelectFormParam*>(lParam)->output = std::exchange(output, nullptr);

					return fast_call<std::intptr_t>(pointer_SelectFormMultiple_DialogProc, dialog, message, wParam, lParam);
				}

				void SendRequest(HWND window, HWND list, std::uint32_t control, Request request) noexcept(true)
				{
					if (request == Request::Menu)
					{
						SendMessageA(window, WM_COMMAND, MENU_ADD, 0);
						return;
					}

					NMLVKEYDOWN key{};
					key.hdr.hwndFrom = list;
					key.hdr.idFrom = control;
					key.hdr.code = LVN_KEYDOWN;
					key.wVKey = VK_INSERT;
					SendMessageA(window, WM_NOTIFY, control, reinterpret_cast<LPARAM>(&key));
				}

				template <std::uint32_t CONTROL, Request REQUEST, Position POSITION, class F>
				TESForm* SelectForms(HWND window, const F& select) noexcept(true)
				{
					// The list has been asked to add another one of the selected forms
					if (next_form)
						return std::exchange(next_form, nullptr);

					const auto list = GetDlgItem(window, CONTROL);
					const auto selected_item = (POSITION == Position::AfterSelected) ?
						ListView_GetNextItem(list, -1, LVNI_SELECTED) : -1;

					EditorAPI::BSTArray<TESForm*> selected;
					output = &selected;
					const auto form = select();

					// It was another dialog
					if (std::exchange(output, nullptr))
						return form;

					if (selected.empty())
						return nullptr;

					std::vector<TESForm*> forms(selected.begin(), selected.end());
					if (POSITION != Position::Last)
						std::reverse(forms.begin(), forms.end());

					// The list only takes one form at a time, so it's asked again for each one, and gets the last one now
					for (std::size_t i = 0; i + 1 < forms.size(); i++)
					{
						if (selected_item != -1)
							Common::EditorUI::ListViewSelectItem(list, selected_item, false);

						next_form = forms[i];
						SendRequest(window, list, CONTROL, REQUEST);
						next_form = nullptr;
					}

					return forms.back();
				}

				using select_form_t = TESForm*(*)(HWND, TESForm*, void*, void*, void*, bool) noexcept(true);

				template <std::uint32_t CONTROL, Request REQUEST = Request::InsertKey, Position POSITION = Position::Last>
				TESForm* SelectForm(HWND window, TESForm* current, void* forms, void* filter, void* filterData,
					bool allowNew) noexcept(true)
				{
					return SelectForms<CONTROL, REQUEST, POSITION>(window, [&]()
						{
							return fast_call<TESForm*>(pointer_SelectFormMultiple_SelectForm, window, current, forms, filter,
								filterData, allowNew);
						});
				}

				TESForm* SelectArmorAddon(HWND window, TESForm* current, std::uint8_t type) noexcept(true)
				{
					return SelectForms<0x14AD, Request::InsertKey, Position::Last>(window, [&]()
						{
							return fast_call<TESForm*>(pointer_SelectFormMultiple_SelectFormByType, window, current, type);
						});
				}
			}

			SelectFormMultiple::SelectFormMultiple() : Common::Patch()
			{
				SetName("Select Form Multiple");
			}

			bool SelectFormMultiple::HasOption() const noexcept(true)
			{
				return false;
			}

			const char* SelectFormMultiple::GetOptionName() const noexcept(true)
			{
				return nullptr;
			}

			bool SelectFormMultiple::HasDependencies() const noexcept(true)
			{
				return true;
			}

			std::vector<std::string> SelectFormMultiple::GetDependencies() const noexcept(true)
			{
				return { "Console" };
			}

			bool SelectFormMultiple::SupportsAddressLibrary() const noexcept(true)
			{
				return true;
			}

			bool SelectFormMultiple::DoQuery() const noexcept(true)
			{
				return VersionLists::GetEditorVersion() <= VersionLists::EDITOR_SKYRIM_SE_LAST;
			}

			bool SelectFormMultiple::DoActive([[maybe_unused]] Common::RelocatorDB::PatchDB* db) noexcept(true)
			{
				using namespace Common;

				// The "Select Form" dialog lets the user select several forms, but in most lists only the first one is added.
				// The dialog can also return all of them, the editor uses that for the packages of a quest alias, for example.
				// Detailed: https://github.com/Perchik71/Creation-Kit-Platform-Extended/issues/90

				static const struct
				{
					std::uint32_t function;
					std::uint32_t offset;
					select_form_t hook;
				}
				lists[] =
				{
					// Keywords
					{ 238702, 0x3D5, &SelectForm<0x14C8, Request::Menu> },
					// Actor: perks, factions, spells, head parts
					{ 179030, 0x3B1, &SelectForm<0x5CF, Request::Menu> },
					{ 127087, 0x2126, &SelectForm<0x440> },
					{ 110529, 0x9AE, &SelectForm<0x5CD> },
					{ 65937, 0x4C8C, &SelectForm<0x7C8, Request::InsertKey, Position::First> },
					// Head part: extra parts
					{ 236587, 0xB2A, &SelectForm<0x3FA, Request::InsertKey, Position::First> },
					{ 236587, 0xB81, &SelectForm<0x3FA, Request::InsertKey, Position::First> },
					{ 236587, 0xBC1, &SelectForm<0x3FA, Request::InsertKey, Position::First> },
					// Race: movement types, face textures, tint presets
					{ 221801, 0x48AC, &SelectForm<0x1586> },
					{ 221801, 0x58E3, &SelectForm<0x1605> },
					{ 221801, 0x6432, &SelectForm<0x1675> },
					// Equip slot: parents
					{ 311291, 0x573, &SelectForm<0x1512> },
					// Footstep set: footsteps
					{ 148303, 0x40C, &SelectForm<0x14CF> },
					// Quest: text display globals
					{ 337876, 0x3B9, &SelectForm<0x15AC> },
					// Scene: packages
					{ 205332, 0xC42, &SelectForm<0x3FA> },
					// Note: quests
					{ 300944, 0x453, &SelectForm<0x981, Request::InsertKey, Position::First> },
					// Camera path: shots
					{ 282332, 0x6A9, &SelectForm<0xFA2, Request::InsertKey, Position::AfterSelected> },
					// Music type and music palette track: tracks
					{ 239236, 0x7B6, &SelectForm<0x14F1> },
					{ 221803, 0x5D7, &SelectForm<0x14F1> },
				};

				// The function for several forms, where it puts the array into SelectFormParam:
				//
				//   mov rax, qword ptr ss:[rsp+0x98]
				//   mov qword ptr ss:[rsp+0x60], rax				; SelectFormParam at rsp+0x40
				//
				static constexpr std::uint8_t code_output[] = { 0x48, 0x8B, 0x84, 0x24, 0x98, 0x00, 0x00, 0x00,
					0x48, 0x89, 0x44, 0x24, 0x60 };

				if (memcmp((const void*)Relocation(ID(57409), 0x56).Address(), code_output, sizeof(code_output)))
				{
					_CONSOLE("Select Form Multiple: this version of the editor isn't supported, only one form is added at a time");
					return true;
				}

				pointer_SelectFormMultiple_SelectForm = ID(341730).Address();
				pointer_SelectFormMultiple_SelectFormByType = ID(287716).Address();
				pointer_SelectFormMultiple_DialogProc = Relocation(ID(100423)).WriteJump(&DialogProc);

				std::size_t missing = 0;
				for (const auto& list : lists)
				{
					const Relocation<> call(ID(list.function), list.offset);

					if (call.BranchTargetTo(ID(341730)))
						call.WriteCall(list.hook);
					else
						missing++;
				}

				// Armor: addons, the only list that asks for a type of form
				const Relocation<> armor_addons(ID(287070), 0x8F1);

				if (armor_addons.BranchTargetTo(ID(287716)))
					armor_addons.WriteCall(&SelectArmorAddon);
				else
					missing++;

				if (missing)
					_CONSOLE("Select Form Multiple: %zu of %zu calls aren't supported in this version of the editor, "
						"only one form is added at a time there", missing, std::size(lists) + 1);

				return true;
			}
		}
	}
}
