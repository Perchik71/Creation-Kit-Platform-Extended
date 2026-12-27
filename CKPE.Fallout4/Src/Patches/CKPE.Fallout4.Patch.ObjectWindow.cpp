// Copyright © 2023-2025 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/lgpl-3.0.html

#include <windows.h>
#include <EditorAPI/IDs.h>
#include <EditorAPI/E/EditorWindowControls.h>
#include <CKPE.Utils.h>
#include <CKPE.Asserts.h>
#include <CKPE.Graphics.h>
#include <CKPE.Application.h>
#include <CKPE.Common.UIVarCommon.h>
#include <CKPE.Common.Interface.h>
#include <CKPE.Common.Relocation.h>
#include <CKPE.Common.UIListView.h>
#include <CKPE.Common.EditorUI.h>
#include <CKPE.Common.UiaKnownObjectList.h>
#include <CKPE.Fallout4.VersionLists.h>
#include <EditorAPI/B/BGSRenderWindow.h>
#include <EditorAPI/T/TESForm.h>
#include <EditorAPI/T/TESFile.h>
#include <EditorAPI/T/TESDataHandler.h>
#include <Patches/CKPE.Fallout4.Patch.ObjectWindow.h>
#include <commctrl.h>

#define UI_OBJECT_WINDOW_CHECKBOX			6329
#define UI_OBJECT_WINDOW_ADD_ITEM			2579
#define UI_CMD_CHANGE_SPLITTER_OBJECTWINDOW	(WM_USER + 34400)

namespace CKPE
{
	namespace Fallout4
	{
		namespace Patch
		{
			namespace ObjectControls = EditorAPI::EditorWindows::ObjectWindow;
			OBJWNDS ObjectWindows;
			ObjectWindow* GlobalObjectWindowBasePtr = nullptr;
			std::uintptr_t pointer_ObjectWindow_sub = 0;
			static bool GlobalUIAProviderSupport = true;

			static void ResizeObjectWndChildControls(LPOBJWND lpObjWnd) noexcept(true)
			{
				// The perfectionist in me is dying....

				lpObjWnd->Controls.TreeList.LockUpdate();
				lpObjWnd->Controls.ItemList.LockUpdate();
				lpObjWnd->Controls.EditFilter.LockUpdate();
				lpObjWnd->Controls.ToggleDecompose.LockUpdate();
				lpObjWnd->Controls.BtnObjLayout.LockUpdate();

				auto WndRect = lpObjWnd->ObjectWindow.ClientRect();

				// Fix https://www.nexusmods.com/fallout4/images/274405
				lpObjWnd->Controls.TreeList.Left = 1;

				LONG w_btns = lpObjWnd->Controls.BtnObjLayout.Width;
				LONG w_tree = lpObjWnd->Controls.TreeList.Width;
				LONG w_left = w_tree - w_btns + 1;
				lpObjWnd->Controls.BtnObjLayout.Left = w_left;
				lpObjWnd->Controls.ToggleDecompose.Left = w_left;
				lpObjWnd->Controls.ActiveOnly.Width = w_tree;

				w_left = w_tree - lpObjWnd->Controls.EditFilter.Left - w_btns - 3;
				lpObjWnd->Controls.EditFilter.Width = w_left;
				lpObjWnd->Controls.ComboLayout.Width = w_left;

				auto TopT = lpObjWnd->Controls.TreeList.Top;

				lpObjWnd->Controls.ItemList.Left = w_tree + 5;
				lpObjWnd->Controls.ItemList.Width = WndRect.Width - (w_tree + 5);
				lpObjWnd->Controls.ItemList.Height = WndRect.Height - 3;
				lpObjWnd->Controls.TreeList.Height = WndRect.Height - TopT;
				lpObjWnd->Controls.Spliter.Height = WndRect.Height - TopT;

				// fix bad pic
				auto handle = lpObjWnd->ObjectWindow.Handle;
				RECT r = { 0, 0, lpObjWnd->Controls.ItemList.Left, TopT };
				InvalidateRect(handle, &r, TRUE);
				UpdateWindow(handle);

				lpObjWnd->Controls.BtnObjLayout.UnlockUpdate();
				lpObjWnd->Controls.ToggleDecompose.UnlockUpdate();
				lpObjWnd->Controls.EditFilter.UnlockUpdate();
				lpObjWnd->Controls.ItemList.UnlockUpdate();
				lpObjWnd->Controls.TreeList.UnlockUpdate();
				lpObjWnd->Controls.EditFilter.Repaint();
				lpObjWnd->Controls.BtnObjLayout.Repaint();
				lpObjWnd->Controls.ToggleDecompose.Repaint();
			}

			static void SplitterResizeObjectWndChildControls(LPOBJWND lpObjWnd) noexcept(true)
			{
				lpObjWnd->Controls.TreeList.LockUpdate();
				lpObjWnd->Controls.ItemList.LockUpdate();
				lpObjWnd->Controls.EditFilter.LockUpdate();
				lpObjWnd->Controls.ToggleDecompose.LockUpdate();
				lpObjWnd->Controls.BtnObjLayout.LockUpdate();

				auto WndRect = lpObjWnd->ObjectWindow.ClientRect();

				// Fix https://www.nexusmods.com/fallout4/images/274405
				lpObjWnd->Controls.TreeList.Left = 1;

				LONG w_btns = lpObjWnd->Controls.BtnObjLayout.Width;
				LONG w_tree = lpObjWnd->Controls.TreeList.Width;
				LONG w_left = w_tree - w_btns + 1;
				lpObjWnd->Controls.BtnObjLayout.Left = w_left;
				lpObjWnd->Controls.ToggleDecompose.Left = w_left;
				lpObjWnd->Controls.ActiveOnly.Width = w_tree;

				w_left = w_tree - lpObjWnd->Controls.EditFilter.Left - w_btns - 3;
				lpObjWnd->Controls.EditFilter.Width = w_left;
				lpObjWnd->Controls.ComboLayout.Width = w_left;

				auto TopT = lpObjWnd->Controls.TreeList.Top;

				lpObjWnd->Controls.ItemList.Left = w_tree + 5;
				lpObjWnd->Controls.ItemList.Width = WndRect.Width - (w_tree + 5);
				lpObjWnd->Controls.ItemList.Height = WndRect.Height - 3;
				lpObjWnd->Controls.TreeList.Height = WndRect.Height - TopT;
				lpObjWnd->Controls.Spliter.Height = WndRect.Height - TopT;

				// fix bad pic
				auto handle = lpObjWnd->ObjectWindow.Handle;
				RECT r = { 0, 0, lpObjWnd->Controls.ItemList.Left, TopT };
				InvalidateRect(handle, &r, TRUE);
				UpdateWindow(handle);

				lpObjWnd->Controls.BtnObjLayout.UnlockUpdate();
				lpObjWnd->Controls.ToggleDecompose.UnlockUpdate();
				lpObjWnd->Controls.EditFilter.UnlockUpdate();
				lpObjWnd->Controls.ItemList.UnlockUpdate();
				lpObjWnd->Controls.TreeList.UnlockUpdate();

				lpObjWnd->Controls.EditFilter.Repaint();
				lpObjWnd->Controls.BtnObjLayout.Repaint();
				lpObjWnd->Controls.ToggleDecompose.Repaint();
			}

			ObjectWindow::ObjectWindow() : Common::PatchBaseWindow()
			{
				SetName("Object Window");
				GlobalObjectWindowBasePtr = this;
			}

			bool ObjectWindow::HasOption() const noexcept(true)
			{
				return false;
			}

			const char* ObjectWindow::GetOptionName() const noexcept(true)
			{
				return nullptr;
			}

			bool ObjectWindow::HasDependencies() const noexcept(true)
			{
				return true;
			}

			std::vector<std::string> ObjectWindow::GetDependencies() const noexcept(true)
			{
				return { "Render Window" };
			}

			bool ObjectWindow::DoQuery() const noexcept(true)
			{
				return VersionLists::GetEditorVersion() <= VersionLists::EDITOR_FALLOUT_C4_LAST;
			}

			bool ObjectWindow::DoActive(Common::RelocatorDB::PatchDB* db) noexcept(true)
			{
				using namespace Common;

				*(std::uintptr_t*)&_oldWndProc = Relocation(EditorAPI::IDs::Functions::ObjectWindow_DlgProc).WriteJump(&HKWndProc);
				pointer_ObjectWindow_sub = EditorAPI::IDs::Functions::ObjectWindow_MatchFilterText.Address();

				if (VersionLists::GetEditorVersion() == VersionLists::EDITOR_FALLOUT_C4_1_10_162_0)
				{
					// Allow forms to be filtered in ObjectWindowProc
					Relocation(EditorAPI::IDs::Functions::legacy_ObjectWindow_636059, 0x18A).WriteCall(&sub);
					
					// Fix resize ObjectWindowProc
					const auto rel1 = Relocation(EditorAPI::IDs::Functions::legacy_ObjectWindow_642052, 0x202);
					rel1.WriteCall(&HKMoveWindow);
					rel1.WriteFill<5>(NOP, 0x46);
				}
				else
				{
					// Restore function
					const auto rel1 = Relocation(EditorAPI::IDs::Functions::sub_528670, 0x1F3);
					rel1.WriteFill<0x10>(NOP, 0x33);
					rel1.Write({ 0x48, 0x8B, 0x4C, 0x24, 0x40, 0x48, 0x89, 0xFA, 0x49, 0x89, 0xF0 });
					rel1.WriteCall<0xB>(&sub2);

					// Fix resize ObjectWindowProc
					const auto rel2 = Relocation(EditorAPI::IDs::Functions::sub_643750, 0x207);
					rel2.WriteFill(NOP, 0x4B);
					rel2.WriteCall(&HKMoveWindow);
				}

				// Fix resize ObjectWindowProc WM_INITDIALOG
				const auto rel3 = Relocation(EditorAPI::IDs::Functions::sub_642FD0, 0xF4);
				rel3.WriteFill(NOP, 0x62);
				rel3.WriteCall(&HKMoveWindow);

				return true;
			}

			BOOL WINAPI ObjectWindow::HKMoveWindow(HWND hWindow, INT32 X, INT32 Y, INT32 nWidth, INT32 nHeight, BOOL bRepaint)
			{
				BOOL bResult = MoveWindow(hWindow, X, Y, nWidth, nHeight, bRepaint);

				if (auto iterator = ObjectWindows.find(GetParent(hWindow)); iterator != ObjectWindows.end())
				{
					LPOBJWND lpObjWnd = (*iterator).second;
					if (lpObjWnd) SplitterResizeObjectWndChildControls(lpObjWnd);
				}

				return bResult;
			}

			std::int32_t ObjectWindow::sub(EditorAPI::BGSObjectWindowUtils::LegacyObjectListInsertData* ObjectListInsertData,
				void* Form) noexcept(true)
			{
				const HWND objectWindowHandle = GetParent(ObjectListInsertData->ListWindow);

				bool allowInsert = true;
				SendMessageA(objectWindowHandle, UI_OBJECT_WINDOW_ADD_ITEM, (WPARAM)Form, (LPARAM)&allowInsert);

				if (!allowInsert)
					return 1;

				return fast_call<std::int32_t>(pointer_ObjectWindow_sub, ObjectListInsertData, Form);
			}

			std::int32_t ObjectWindow::sub2(HWND Hwnd, void* Form, const char* filterText) noexcept(true)
			{
				const HWND objectWindowHandle = GetParent(Hwnd);

				bool allowInsert = true;
				SendMessageA(objectWindowHandle, UI_OBJECT_WINDOW_ADD_ITEM, (WPARAM)Form, (LPARAM)&allowInsert);

				if (!allowInsert)
					return 0;

				auto EditorID = ((EditorAPI::Forms::TESForm*)Form)->EditorID;

				if (!fast_call<std::int32_t>(pointer_ObjectWindow_sub, EditorID, filterText, 0))
				{
					char szBuf[12];
					sprintf_s(szBuf, "%08X", ((EditorAPI::Forms::TESForm*)Form)->FormID);
					if (!fast_call<std::int32_t>(pointer_ObjectWindow_sub, szBuf, filterText, 0))
						return 0;
				}

				return 1;
			}

			void ObjectWindow::SetObjectWindowFilter(LPOBJWND lpObjWnd, const char* name,
				const bool SkipText, [[maybe_unused]] const bool actived) noexcept(true)
			{
				if (!SkipText)
					lpObjWnd->Controls.EditFilter.SetCaption(name);

				//lpObjWnd->Controls.ActiveOnly.Checked = actived;
				// Force the list items to update as if it was by timer
				//lpObjWnd->ObjectWindow.Perform(WM_TIMER, 0x1B58, 0);
				// This is a bit slower but works in multi windows
				lpObjWnd->Controls.EditFilter.SetCaption(lpObjWnd->Controls.EditFilter.GetCaption());
			}

			INT_PTR CALLBACK ObjectWindow::HKWndProc(HWND Hwnd, UINT Message, WPARAM wParam, LPARAM lParam)
			{
				if (Message == WM_INITDIALOG)
				{
					GlobalUIAProviderSupport = _READ_OPTION_BOOL("CreationKit", "bUIAProviderSupport", true);

					auto lpObjWnd = new OBJWND;
					lpObjWnd->ObjectWindow = Hwnd;
					lpObjWnd->Controls.TreeList = lpObjWnd->ObjectWindow.GetControl(ObjectControls::kCategoryTree);
					lpObjWnd->Controls.ItemList = lpObjWnd->ObjectWindow.GetControl(ObjectControls::kObjectList);
					lpObjWnd->Controls.ToggleDecompose = lpObjWnd->ObjectWindow.GetControl(ObjectControls::kDecompose);
					lpObjWnd->Controls.BtnObjLayout = lpObjWnd->ObjectWindow.GetControl(ObjectControls::kEditLayout);
					lpObjWnd->Controls.ComboLayout = lpObjWnd->ObjectWindow.GetControl(ObjectControls::kLayout);
					lpObjWnd->Controls.EditFilter = lpObjWnd->ObjectWindow.GetControl(ObjectControls::kFilter);
					lpObjWnd->Controls.Spliter = lpObjWnd->ObjectWindow.GetControl(ObjectControls::kSplitter);
					lpObjWnd->Controls.ActiveOnly = GetDlgItem(Hwnd, UI_OBJECT_WINDOW_CHECKBOX);

					// Eliminate the flicker when changing categories
					ListView_SetExtendedListViewStyleEx(lpObjWnd->Controls.ItemList.Handle, LVS_EX_DOUBLEBUFFER, LVS_EX_DOUBLEBUFFER);
					// Eliminate the flicker when changing size trees
					SendMessage(lpObjWnd->Controls.TreeList.Handle, TVM_SETEXTENDEDSTYLE, TVS_EX_DOUBLEBUFFER, TVS_EX_DOUBLEBUFFER);
					// 
					ListView_SetExtendedListViewStyleEx(lpObjWnd->Controls.ItemList.Handle, LVS_EX_INFOTIP, LVS_EX_INFOTIP);

					// Erase Icon and SysMenu
					if (!ObjectWindows.size())
						lpObjWnd->ObjectWindow.Style = WS_OVERLAPPED | WS_CAPTION | WS_THICKFRAME;
					else
						lpObjWnd->ObjectWindow.Style = WS_OVERLAPPED | WS_CAPTION | WS_THICKFRAME | WS_MINIMIZEBOX | WS_SYSMENU;

					ObjectWindows.emplace(Hwnd, lpObjWnd);

					if (GlobalUIAProviderSupport)
						Common::AttachKnownObjectWindow(Hwnd, lpObjWnd->Controls.ItemList.Handle);

					Common::Interface::GetSingleton()->GetDockingManager()->AddWindow((std::uintptr_t)Hwnd);
					SetWindowPos(Hwnd, nullptr, 0, 0, 0, 0,
						SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
				}
				// Don't let us reduce the window too much
				else if (Message == WM_GETMINMAXINFO)
				{
					auto lpMMI = (LPMINMAXINFO)lParam;
					lpMMI->ptMinTrackSize.x = 350;
					lpMMI->ptMinTrackSize.y = 200;

					return S_OK;
				}
				else if (Message == WM_ERASEBKGND)
				{
					if (auto iterator = ObjectWindows.find(Hwnd);  iterator != ObjectWindows.end())
					{
						LPOBJWND lpObjWnd = (*iterator).second;
						if (lpObjWnd)
						{
							auto dc = (HDC)wParam;
							auto Rect = lpObjWnd->Controls.ItemList.BoundsRect;
							ExcludeClipRect(dc, Rect.Left, Rect.Top, Rect.Right, Rect.Bottom);
							Rect = lpObjWnd->Controls.TreeList.BoundsRect;
							ExcludeClipRect(dc, Rect.Left, Rect.Top, Rect.Right, Rect.Bottom);
							Rect = lpObjWnd->Controls.ActiveOnly.BoundsRect;
							ExcludeClipRect(dc, Rect.Left, Rect.Top, Rect.Right, Rect.Bottom);
							Rect = lpObjWnd->Controls.EditFilter.BoundsRect;
							ExcludeClipRect(dc, Rect.Left, Rect.Top, Rect.Right, Rect.Bottom);

							HBRUSH brush;

							if (Common::UI::IsDarkTheme())
								brush = (HBRUSH)Common::UI::Comctl32GetSysColorBrush(COLOR_BTNFACE);
							else
								brush = GetSysColorBrush(COLOR_BTNFACE);

							RECT rc;
							GetClipBox(dc, &rc);
							FillRect(dc, &rc, brush);

							return 1;
						}
					}
				}
				else if (Message == WM_SIZE)
				{
					if (auto iterator = ObjectWindows.find(Hwnd);  iterator != ObjectWindows.end())
					{
						LPOBJWND lpObjWnd = (*iterator).second;
						if (lpObjWnd) {
							ResizeObjectWndChildControls(lpObjWnd);
							return 0;
						}
					}
				}
				else if (Message == WM_COMMAND)
				{
					const uint32_t param = LOWORD(wParam);

					if (param == UI_OBJECT_WINDOW_CHECKBOX)
					{
						bool enableFilter = SendMessage(reinterpret_cast<HWND>(lParam), BM_GETCHECK, 0, 0) == BST_CHECKED;
						SetPropA(Hwnd, "ActiveOnly", reinterpret_cast<HANDLE>(enableFilter));

						if (auto iterator = ObjectWindows.find(Hwnd); iterator != ObjectWindows.end())
						{
							LPOBJWND lpObjWnd = (*iterator).second;
							if (lpObjWnd) SetObjectWindowFilter(lpObjWnd, "", TRUE,
								!lpObjWnd->Controls.ActiveOnly.Checked);
						}

						return S_OK;
					}
					else if (param == UI_CMD_CHANGE_SPLITTER_OBJECTWINDOW)
					{
						if (auto iterator = ObjectWindows.find(Hwnd); iterator != ObjectWindows.end())
						{
							LPOBJWND lpObjWnd = (*iterator).second;
							if (lpObjWnd) SplitterResizeObjectWndChildControls(lpObjWnd);
						}
						return S_OK;
					}
					else if (param == Common::EditorUI::UI_EDITOR_CHANGEBASEFORM)
					{
						auto Renderer = EditorAPI::BGSRenderWindow::Singleton.Singleton;

						if (Renderer && Renderer->PickHandler)
						{
							auto Pick = Renderer->PickHandler;
							auto SelCount = Pick->Count;
							if (!SelCount)
								return S_OK;

							auto SelItem = Pick->GetItems()->GetBeginIterator();

							// get the desired form from the selected list
							auto ItemList = GetDlgItem(Hwnd, ObjectControls::kObjectList);
							CKPE_ASSERT(ItemList);

							auto ItemCount = ListView_GetSelectedCount(ItemList);
							if (!ItemCount)
								return S_OK;

							if (ItemCount > 1)
							{
								MessageBox::OpenError("You have too many selected forms in the Object Window.\nChoose one thing.");
								return S_OK;
							}

							auto Form = (EditorAPI::Forms::TESForm*)Common::EditorUI::ListViewGetSelectedItem(ItemList);
							CKPE_ASSERT(Form);

							if (SelCount != 1)
								if (MessageBox::OpenQuestion(std::format("Do you really want to replace base form in {} refs?"sv, SelCount)) !=
									MessageBox::mrYes)
									return S_OK;

							for (uint32_t i = 0; i < SelCount; i++)
							{
								auto Ref = *SelItem++;
								CKPE_ASSERT(Ref);

								// Replace the parent form and update
								EditorAPI::Forms::TESObjectREFR::SetParentWithRedraw(Ref, Form);
								// Fix no mark change
								Ref->MarkAsChanged();
							}
						}

						return S_OK;
					}
					else if ((param == Common::EditorUI::UI_EDITOR_COPY_EDITOR_ID) || (param == Common::EditorUI::UI_EDITOR_COPY_FORM_ID))
					{
						auto ItemList = GetDlgItem(Hwnd, ObjectControls::kObjectList);
						CKPE_ASSERT(ItemList);

						auto Form = (EditorAPI::Forms::TESForm*)Common::EditorUI::ListViewGetSelectedItem(ItemList);
						CKPE_ASSERT(Form);

						if (param == Common::EditorUI::UI_EDITOR_COPY_EDITOR_ID)
						{
							Common::EditorUI::CopyTextToClipboard(Hwnd, Form->EditorID);
						}
						else
						{
							char szBuf[16]{};
							sprintf_s(szBuf, "%08X", Form->FormID);
							Common::EditorUI::CopyTextToClipboard(Hwnd, szBuf);
						}

						return S_OK;
					}
				}
				else if (Message == UI_OBJECT_WINDOW_ADD_ITEM)
				{
					auto form = reinterpret_cast<const EditorAPI::Forms::TESForm*>(wParam);
					auto allowInsert = reinterpret_cast<bool*>(lParam);
					*allowInsert = true;

					// Skip the entry if "Show only active forms" is checked
					if (static_cast<bool>(GetPropA(Hwnd, "ActiveOnly")))
					{
						if (form && !form->Actived)
							*allowInsert = false;
					}

					return 1;
				}
				else if (Message == WM_SHOWWINDOW)
				{
					if (auto iterator = ObjectWindows.find(Hwnd); iterator != ObjectWindows.end())
					{
						LPOBJWND lpObjWnd = (*iterator).second;
						if (lpObjWnd) {
							ResizeObjectWndChildControls(lpObjWnd);
							if (wParam && GlobalUIAProviderSupport)
								Common::AttachKnownObjectWindow(Hwnd, GetDlgItem(Hwnd, ObjectControls::kObjectList));
						}
					}
				}
				else if (Message == WM_DESTROY)
				{
					Common::Interface::GetSingleton()->GetDockingManager()->RemoveWindow((std::uintptr_t)Hwnd);

					LPOBJWND lpObjWnd = ObjectWindows.at(Hwnd);
					if (lpObjWnd)
					{
						ObjectWindows.erase(Hwnd);

						delete lpObjWnd;
						lpObjWnd = nullptr;
					}
				}
				else if (Message == WM_NOTIFY)
				{
					// tooltips
					if (lParam && (((LPNMHDR)lParam)->code == LVN_GETINFOTIP) && (((LPNMHDR)lParam)->idFrom == 1041))
					{
						auto pGetInfoTip = (LPNMLVGETINFOTIP)lParam;	
						if (pGetInfoTip->pszText && pGetInfoTip->cchTextMax)
						{
							std::fill_n((std::uint8_t*)pGetInfoTip->pszText, pGetInfoTip->cchTextMax, 0);

							LVITEMA item = { 0 };
							item.mask = LVIF_PARAM;
							item.iItem = pGetInfoTip->iItem;
							if (!ListView_GetItem(pGetInfoTip->hdr.hwndFrom, &item))
							{
							failed:
								strcpy_s(pGetInfoTip->pszText, pGetInfoTip->cchTextMax, "<FAILED>");
							}
							else
							{
								auto form = (EditorAPI::Forms::TESForm*)item.lParam;
								if (!form) goto failed;
								form->DebugInfo(pGetInfoTip->pszText, pGetInfoTip->cchTextMax);

								char szBuf[200]{};
								auto tracking = form->GetTrackingData();
					
								auto mods = form->GetModInfo();
								if (mods && mods->size)
								{
									if (mods->size > 3)
									{
										auto mod = form->GetDescriptionOwnerFile();
										sprintf_s(szBuf, "\n\nLast User:\t%u\nDate:\t\t%u/%u/%u\nFile(s):\t\t%s",
											tracking.lastUser, tracking.GetDay(), tracking.GetMonth(), tracking.GetYear(), mod->GetFileName().c_str());
										if (mod->IsActive()) strcat_s(szBuf, "*, ...");
										else strcat_s(szBuf, ", ...");
									}
									else
									{
										sprintf_s(szBuf, "\n\nLast User:\t%u\nDate:\t\t%u/%u/%u\nFile(s):\t\t",
											tracking.lastUser, tracking.GetDay(), tracking.GetMonth(), tracking.GetYear());

										for (std::uint32_t i = 0; i < mods->size; i++)
										{
											auto mod = mods->entries[i];
											strcat_s(szBuf, mod->GetFileName().c_str());
											if (mod->IsActive()) strcat_s(szBuf, "*");
											if (i < (mods->size - 1))
												strcat_s(szBuf, ", ");
										}
									}
								}
								else
									sprintf_s(szBuf, "\n\nLast User:\t%u\nDate:\t\t%u/%u/%u\nFile(s):\t\tUNKNOWN",
										tracking.lastUser, tracking.GetDay(), tracking.GetMonth(), tracking.GetYear());								

								strcat_s(pGetInfoTip->pszText, pGetInfoTip->cchTextMax, szBuf);
								pGetInfoTip->pszText[pGetInfoTip->cchTextMax - 1] = '\0';
							}
						}

						return S_OK;
					}
				}
				else if (Message == WM_INITMENU)
				{
					auto hMenu = reinterpret_cast<HMENU>(wParam);

					if (IsMenu(hMenu) &&
						GetMenuState(hMenu, Common::EditorUI::UI_EDITOR_DUPLICATE_AND_RENAME, MF_BYCOMMAND) != (UINT)-1 &&
						GetMenuState(hMenu, Common::EditorUI::UI_EDITOR_COPY_EDITOR_ID, MF_BYCOMMAND) == (UINT)-1)
					{
						int count = GetMenuItemCount(hMenu);
						for (int i = 0; i < count; i++)
						{
							if (GetMenuItemID(hMenu, i) == Common::EditorUI::UI_EDITOR_DUPLICATE_AND_RENAME)
							{
								InsertMenuA(hMenu, i + 1, MF_BYPOSITION | MF_STRING, Common::EditorUI::UI_EDITOR_COPY_EDITOR_ID, "Copy Editor ID");
								InsertMenuA(hMenu, i + 2, MF_BYPOSITION | MF_STRING, Common::EditorUI::UI_EDITOR_COPY_FORM_ID, "Copy Form ID");
								break;
							}
						}
					}
				}

				return CallWindowProc(GlobalObjectWindowBasePtr->GetOldWndProc(), Hwnd, Message, wParam, lParam);
			}
		}
	}
}