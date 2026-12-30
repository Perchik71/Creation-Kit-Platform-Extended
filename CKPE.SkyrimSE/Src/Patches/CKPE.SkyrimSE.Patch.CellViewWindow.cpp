// Copyright © 2023-2025 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/lgpl-3.0.html

#include <CKPE.Utils.h>
#include <CKPE.Asserts.h>
#include <CKPE.Graphics.h>
#include <CKPE.Application.h>
#include <CKPE.Common.Interface.h>
#include <CKPE.Common.EditorUI.h>
#include <CKPE.SkyrimSE.VersionLists.h>
#include <EditorAPI/B/BSString.h>
#include <EditorAPI/M/MemoryManager.h>
#include <EditorAPI/B/BGSRenderWindow.h>
#include <Patches/CKPE.SkyrimSE.Patch.MainWindow.h>
#include <Patches/CKPE.SkyrimSE.Patch.CellViewWindow.h>
#include <Patches/CKPE.SkyrimSE.Patch.CrashDrawWhileLoading.h>

#include <commctrl.h>
#include <shlwapi.h>

#define UI_CELL_VIEW_ADD_CELL_ITEM					2579
#define UI_CELL_VIEW_ADD_CELL_OBJECT_ITEM			2583
#define UI_CELL_VIEW_ACTIVE_CELLS_CHECKBOX			2580
#define UI_CELL_VIEW_ACTIVE_CELL_OBJECTS_CHECKBOX	2582
#define UI_CELL_VIEW_SELECT_CELL_OBJECTS_CHECKBOX	5665
#define UI_CELL_VIEW_VISIBLE_CELL_OBJECTS_CHECKBOX	5666
#define UI_CELL_VIEW_FILTER_CELL					2584
#define UI_CELL_VIEW_FILTER_CELL_LABEL				2585
#define UI_CELL_VIEW_GO_BUTTON						3681

#define UI_CELL_VIEW_FILTER_CELL_SIZE				1024

#define UI_CELL_VIEW_FILTER_TIMER					0x24000
#define UI_CELL_VIEW_SELECTION_TIMER				0x162E

namespace CKPE
{
	namespace SkyrimSE
	{
		namespace Patch
		{
			using TCellViewWindow_sub1 = void(HWND, EditorAPI::Forms::TESForm*, bool, std::int32_t);
			using TCellViewWindow_sub2 = std::int32_t(HWND*, EditorAPI::Forms::TESForm**);
			using TCellViewWindow_sub3 = std::int64_t(std::int64_t a1, std::int64_t a2, std::int64_t a3);

			static std::function<TCellViewWindow_sub1> CellViewWindow_sub1;
			static std::function<TCellViewWindow_sub2> CellViewWindow_sub2;
			static std::function<TCellViewWindow_sub3> CellViewWindow_sub3;
			char* str_CellViewWindow_Filter = nullptr;
			char* str_CellViewWindow_FilterUser = nullptr;

			CellViewWindow::CellViewWindow() : Common::PatchBaseWindow()
			{
				SetName("Cell View Window");
				Singleton = this;
			}

			bool CellViewWindow::HasOption() const noexcept(true)
			{
				return false;
			}

			const char* CellViewWindow::GetOptionName() const noexcept(true)
			{
				return nullptr;
			}

			bool CellViewWindow::HasDependencies() const noexcept(true)
			{
				return true;
			}

			std::vector<std::string> CellViewWindow::GetDependencies() const noexcept(true)
			{
				return { "Main Window", "Render Window" };
			}

			bool CellViewWindow::SupportsAddressLibrary() const noexcept(true)
			{
				return true;
			}

			bool CellViewWindow::DoQuery() const noexcept(true)
			{
				return VersionLists::GetEditorVersion() <= VersionLists::EDITOR_SKYRIM_SE_LAST;
			}

			bool CellViewWindow::DoActive([[maybe_unused]] Common::RelocatorDB::PatchDB* db) noexcept(true)
			{
				using namespace Common;

				*(std::uintptr_t*)&_oldWndProc = Relocation(ID(196690)).WriteJump(&HKWndProc);

				Relocation(ID(66544), 0xE7).WriteCall(&sub1);				// Allow forms to be filtered in EditorUI_CellViewProc
				Relocation(ID(402093), 0x2C).WriteCall(&sub1);				// ^
				Relocation(ID{ 211613, 993555 }, 0x8E).WriteCall(&sub2);	// ^

				CellViewWindow_sub1 = Relocation<TCellViewWindow_sub1>(ID(314185)).Get();
				CellViewWindow_sub2 = Relocation<TCellViewWindow_sub2>(ID(299406)).Get();
				CellViewWindow_sub3 = Relocation<TCellViewWindow_sub3>(ID(336753)).Get();

				// Hook event add/rem from pick
				auto target = ID(321163);
				Relocation(target, 0x50F).WriteCall(&sub3);
				Relocation(target, 0x52E).WriteCall(&sub3);
				
				return true;
			}

			void CellViewWindow::sub1(HWND ListViewHandle, EditorAPI::Forms::TESForm* Form, 
				bool UseImage, std::int32_t ItemIndex) noexcept(true)
			{
				bool allowInsert = true;
				CellViewWindow::Singleton->Perform(UI_CELL_VIEW_ADD_CELL_ITEM, (WPARAM)Form, (LPARAM)&allowInsert);

				if (!allowInsert)
					return;

				CellViewWindow_sub1(ListViewHandle, Form, UseImage, ItemIndex);
			}

			std::int32_t CellViewWindow::sub2(HWND** ListViewHandle, EditorAPI::Forms::TESForm** Form, 
				[[maybe_unused]] std::int64_t a3) noexcept(true)
			{
				bool allowInsert = true;
				CellViewWindow::Singleton->Perform(UI_CELL_VIEW_ADD_CELL_OBJECT_ITEM, (WPARAM)*Form, (LPARAM)&allowInsert);

				if (!allowInsert)
					return 1;

				return CellViewWindow_sub2(*ListViewHandle, Form);
			}

			std::int64_t CellViewWindow::sub3(std::int64_t a1, std::int64_t a2, std::int64_t a3) noexcept(true)
			{
				auto Ret = CellViewWindow_sub3(a1, a2, a3);
				//auto Handle = CellViewWindow::Singleton->Handle;
				//auto SelOnly = static_cast<bool>(GetPropA(Handle, Common::EditorUI::UI_USER_DATA_SELECT_OBJECT_ONLY));
				//auto VisOnly = static_cast<bool>(GetPropA(Handle, Common::EditorUI::UI_USER_DATA_VISIBLE_OBJECT_ONLY));

				CellViewWindow::Singleton->UpdateObjectList();

				return Ret;
			}

			void CellViewWindow::ResizeWnd(std::uint32_t width, std::uint32_t height) noexcept(true)
			{
				Common::UI::CUIDeferWindowScope defer;

				defer.Add(std::addressof(m_CellListView));
				defer.Add(std::addressof(m_WorldSpaceComboBox));
				defer.Add(std::addressof(m_WorldSpaceLabel));
				defer.Add(std::addressof(m_FilterCellEdit));
				defer.Add(std::addressof(m_FilterCellLabel));
				defer.Add(std::addressof(m_XLabel));
				defer.Add(std::addressof(m_YLabel));
				defer.Add(std::addressof(m_XEdit));
				defer.Add(std::addressof(m_YEdit));
				defer.Add(std::addressof(m_GoButton));
				defer.Add(std::addressof(m_LoadedAtTop));
				defer.Add(std::addressof(m_ActiveCellsOnly));
				defer.Add(std::addressof(m_ObjectListView));
				defer.Add(std::addressof(m_IdEdit));
				defer.Add(std::addressof(m_SelectedObjectLabel));
				defer.Add(std::addressof(m_VisibleObjectsOnly));
				defer.Add(std::addressof(m_SelectObjectsOnly));
				defer.Add(std::addressof(m_ActiveObjectsOnly));

				m_CellListView.LockUpdate();
				m_WorldSpaceComboBox.LockUpdate();
				m_WorldSpaceLabel.LockUpdate();
				m_FilterCellEdit.LockUpdate();
				m_FilterCellLabel.LockUpdate();
				m_XLabel.LockUpdate();
				m_YLabel.LockUpdate();
				m_XEdit.LockUpdate();
				m_YEdit.LockUpdate();
				m_GoButton.LockUpdate();
				m_LoadedAtTop.LockUpdate();
				m_ActiveCellsOnly.LockUpdate();
				m_ObjectListView.LockUpdate();
				m_IdEdit.LockUpdate();
				m_SelectedObjectLabel.LockUpdate();
				m_VisibleObjectsOnly.LockUpdate();
				m_SelectObjectsOnly.LockUpdate();
				m_ActiveObjectsOnly.LockUpdate();

				std::uint32_t uHalf = (width - 12) >> 1;
				CKPE::CRECT Bounds;

				Bounds.Left = 4;
				Bounds.Top = 90;
				Bounds.Width = uHalf;
				Bounds.Height = height - (Bounds.Top + 4);
				m_CellListView.BoundsRect = Bounds;

				Bounds.Left = 4;
				Bounds.Top = 22;
				Bounds.Height = 95;
				Bounds.Width = 148;
				m_WorldSpaceComboBox.BoundsRect = Bounds;
				
				Bounds.Top = 4;
				Bounds.Height = 18;
				m_WorldSpaceLabel.BoundsRect = Bounds;
				m_WorldSpaceLabel.Refresh();

				Bounds.Left = 156;
				Bounds.Top = 22;
				Bounds.Height = 21;
				Bounds.Right = uHalf + 4;
				m_FilterCellEdit.BoundsRect = Bounds;
				
				Bounds.Top = 4;
				Bounds.Height = 18;
				m_FilterCellLabel.BoundsRect = Bounds;
				m_FilterCellLabel.Refresh();

				Bounds.Left = 6;
				Bounds.Top = 60;
				Bounds.Height = 12;
				Bounds.Width = 10;
				m_XLabel.BoundsRect = Bounds;

				Bounds.Left = 64;
				m_YLabel.BoundsRect = Bounds;

				Bounds.Left = 18;
				Bounds.Top = 56;
				Bounds.Width = 40;
				Bounds.Height = 21;
				m_XEdit.BoundsRect = Bounds;

				Bounds.Left = 76;
				m_YEdit.BoundsRect = Bounds;

				Bounds.Top = 50;
				Bounds.Left = 120;
				Bounds.Width = 32;
				Bounds.Height = 32;
				m_GoButton.BoundsRect = Bounds;

				Bounds.Left = 156;
				Bounds.Height = 16;
				Bounds.Width = 90;
				m_LoadedAtTop.BoundsRect = Bounds;

				Bounds.Top += 17;
				Bounds.Width = 145;
				m_ActiveCellsOnly.BoundsRect = Bounds;

				Bounds.Top = 90;
				Bounds.Left = uHalf + 8;
				Bounds.Width = uHalf;
				Bounds.Height = height - (Bounds.Top + 4);
				m_ObjectListView.BoundsRect = Bounds;

				Bounds.Top = 22;
				Bounds.Height = 21;
				m_IdEdit.BoundsRect = Bounds;

				Bounds.Top = 4;
				Bounds.Height = 18;
				m_SelectedObjectLabel.BoundsRect = Bounds;
				m_SelectedObjectLabel.Refresh();

				Bounds.Top = 50;
				Bounds.Height = 16;
				Bounds.Width = 95;
				m_VisibleObjectsOnly.BoundsRect = Bounds;

				Bounds.Top = 67;
				m_SelectObjectsOnly.BoundsRect = Bounds;

				Bounds.Left += 100;
				Bounds.Width = 160;
				m_ActiveObjectsOnly.BoundsRect = Bounds;

				defer.Commit();

				m_ActiveObjectsOnly.UnlockUpdate();
				m_SelectObjectsOnly.UnlockUpdate();
				m_VisibleObjectsOnly.UnlockUpdate();
				m_SelectedObjectLabel.UnlockUpdate();
				m_IdEdit.UnlockUpdate();
				m_ObjectListView.UnlockUpdate();
				m_ActiveCellsOnly.UnlockUpdate();
				m_LoadedAtTop.UnlockUpdate();
				m_GoButton.UnlockUpdate();
				m_YEdit.UnlockUpdate();
				m_XEdit.UnlockUpdate();
				m_YLabel.UnlockUpdate();
				m_XLabel.UnlockUpdate();
				m_FilterCellLabel.UnlockUpdate();
				m_FilterCellEdit.UnlockUpdate();
				m_WorldSpaceLabel.UnlockUpdate();
				m_WorldSpaceComboBox.UnlockUpdate();
				m_CellListView.UnlockUpdate();

				// Диалог содержит стили: WS_CLIPSIBLINGS | WS_CLIPCHILDREN...

				m_ActiveObjectsOnly.Repaint();
				m_SelectObjectsOnly.Repaint();
				m_VisibleObjectsOnly.Repaint();
				m_SelectedObjectLabel.Repaint();
				m_IdEdit.Repaint();
				m_ObjectListView.Repaint();
				m_ActiveCellsOnly.Repaint();
				m_LoadedAtTop.Repaint();
				m_GoButton.Repaint();
				m_YEdit.Repaint();
				m_XEdit.Repaint();
				m_YLabel.Repaint();
				m_XLabel.Repaint();
				m_FilterCellLabel.Repaint();
				m_FilterCellEdit.Repaint();
				m_WorldSpaceLabel.Repaint();
				m_WorldSpaceComboBox.Repaint();
				m_CellListView.Repaint();

				Refresh();
			}

			void CellViewWindow::UpdateCellList() const noexcept(true)
			{
				if (!lock)
					// Fake the dropdown list being activated
					SendMessageA(Handle, WM_COMMAND, MAKEWPARAM(2083, CBN_SELCHANGE), 0);
			}

			void CellViewWindow::UpdateObjectList() const noexcept(true)
			{
				if (!lock)
					// Fake a filter text box change
					SendMessageA(Handle, WM_COMMAND, MAKEWPARAM(2581, EN_CHANGE), 0);
			}

			LRESULT CALLBACK CellViewWindow::HKWndProc(HWND Hwnd, UINT Message, WPARAM wParam, LPARAM lParam) noexcept(true)
			{
				if (Message == WM_INITDIALOG)
				{
					auto& memMgr = EditorAPI::MemoryManager::GetSingleton();
					str_CellViewWindow_Filter = (char*)memMgr.Allocate(UI_CELL_VIEW_FILTER_CELL, 8, true);
					CKPE_ASSERT_MSG(str_CellViewWindow_Filter, "Failed to allocate memory for the cells filter");
					str_CellViewWindow_FilterUser = (char*)memMgr.Allocate(UI_CELL_VIEW_FILTER_CELL, 8, true);
					CKPE_ASSERT_MSG(str_CellViewWindow_FilterUser, "Failed to allocate memory for the text of the custom filter");

					auto __This = CellViewWindow::Singleton.GetSingleton();

					__This->m_hWnd = Hwnd;
					__This->m_WorldSpaceLabel = GetDlgItem(Hwnd, 1164);
					__This->m_WorldSpaceComboBox = GetDlgItem(Hwnd, 2083);
					__This->m_XEdit = GetDlgItem(Hwnd, 5283);
					__This->m_YEdit = GetDlgItem(Hwnd, 5099);
					__This->m_XLabel = GetDlgItem(Hwnd, 5281);
					__This->m_YLabel = GetDlgItem(Hwnd, 5282);
					__This->m_GoButton = GetDlgItem(Hwnd, 3681);
					__This->m_LoadedAtTop = GetDlgItem(Hwnd, 5662);
					__This->m_IdEdit = GetDlgItem(Hwnd, 2581);
					__This->m_SelectedObjectLabel = GetDlgItem(Hwnd, 1163);
					__This->m_ActiveCellsOnly = GetDlgItem(Hwnd, UI_CELL_VIEW_ACTIVE_CELLS_CHECKBOX);
					__This->m_ActiveObjectsOnly = GetDlgItem(Hwnd, UI_CELL_VIEW_ACTIVE_CELL_OBJECTS_CHECKBOX);
					__This->m_SelectObjectsOnly = GetDlgItem(Hwnd, UI_CELL_VIEW_SELECT_CELL_OBJECTS_CHECKBOX);
					__This->m_VisibleObjectsOnly = GetDlgItem(Hwnd, UI_CELL_VIEW_VISIBLE_CELL_OBJECTS_CHECKBOX);
					__This->m_CellListView = GetDlgItem(Hwnd, 1155);
					__This->m_ObjectListView = GetDlgItem(Hwnd, 1156);
					__This->m_FilterCellEdit = GetDlgItem(Hwnd, UI_CELL_VIEW_FILTER_CELL);
					__This->m_FilterCellLabel = GetDlgItem(Hwnd, UI_CELL_VIEW_FILTER_CELL_LABEL);

					__This->m_WorldSpaceLabel.Style |= SS_CENTER;
					__This->m_FilterCellLabel.Style |= SS_CENTER;

					// Eliminate the flicker when changing cells
					ListView_SetExtendedListViewStyleEx(__This->m_CellListView.Handle,
						LVS_EX_DOUBLEBUFFER, LVS_EX_DOUBLEBUFFER);
					ListView_SetExtendedListViewStyleEx(__This->m_ObjectListView.Handle,
						LVS_EX_DOUBLEBUFFER, LVS_EX_DOUBLEBUFFER);

					//__This->Style = WS_OVERLAPPED | WS_CAPTION | WS_THICKFRAME;

					SendMessage(__This->m_SelectObjectsOnly.Handle, BM_SETCHECK, BST_UNCHECKED, 0);
					SendMessage(__This->m_VisibleObjectsOnly.Handle, BM_SETCHECK, BST_UNCHECKED, 0);
					SetPropA(Hwnd, Common::EditorUI::UI_USER_DATA_VISIBLE_OBJECT_ONLY, reinterpret_cast<HANDLE>(false));
					SetPropA(Hwnd, Common::EditorUI::UI_USER_DATA_SELECT_OBJECT_ONLY, reinterpret_cast<HANDLE>(false));

#if 1
					Common::Interface::GetSingleton()->GetDockingManager()->AddWindow((std::uintptr_t)Hwnd);
					SetWindowPos(Hwnd, nullptr, 0, 0, 0, 0,
						SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
#endif
				}
				else if (Message == WM_SIZE)
				{
					CellViewWindow::Singleton->ResizeWnd(LOWORD(lParam), HIWORD(lParam));
					return S_OK;
				}
				else if (Message == WM_COMMAND)
				{
					const std::uint32_t param = LOWORD(wParam);

					if (param == UI_CELL_VIEW_ACTIVE_CELLS_CHECKBOX)
					{
						bool enableFilter = SendMessage(reinterpret_cast<HWND>(lParam), BM_GETCHECK, 0, 0) == BST_CHECKED;
						SetPropA(Hwnd, Common::EditorUI::UI_USER_DATA_ACTIVE_CELLS_ONLY, reinterpret_cast<HANDLE>(enableFilter));
						CellViewWindow::Singleton->UpdateCellList();
						return 1;
					}
					else if (param == UI_CELL_VIEW_ACTIVE_CELL_OBJECTS_CHECKBOX)
					{
						bool enableFilter = SendMessage(reinterpret_cast<HWND>(lParam), BM_GETCHECK, 0, 0) == BST_CHECKED;
						SetPropA(Hwnd, Common::EditorUI::UI_USER_DATA_ACTIVE_OBJECT_ONLY, reinterpret_cast<HANDLE>(enableFilter));
						CellViewWindow::Singleton->UpdateObjectList();
						return 1;
					}
					else if (param == UI_CELL_VIEW_SELECT_CELL_OBJECTS_CHECKBOX)
					{
						bool enableFilter = SendMessage(reinterpret_cast<HWND>(lParam), BM_GETCHECK, 0, 0) == BST_CHECKED;
						SetPropA(Hwnd, Common::EditorUI::UI_USER_DATA_SELECT_OBJECT_ONLY, reinterpret_cast<HANDLE>(enableFilter));
						CellViewWindow::Singleton->UpdateObjectList();
						return 1;
					}
					else if (param == UI_CELL_VIEW_VISIBLE_CELL_OBJECTS_CHECKBOX)
					{
						bool enableFilter = SendMessage(reinterpret_cast<HWND>(lParam), BM_GETCHECK, 0, 0) == BST_CHECKED;
						SetPropA(Hwnd, Common::EditorUI::UI_USER_DATA_VISIBLE_OBJECT_ONLY, reinterpret_cast<HANDLE>(enableFilter));
						CellViewWindow::Singleton->UpdateObjectList();
						return 1;
					}
					else if ((param == UI_CELL_VIEW_FILTER_CELL) && (HIWORD(wParam) == EN_CHANGE))
					{
						SetTimer(Hwnd, UI_CELL_VIEW_FILTER_TIMER, 500, nullptr);
						return 1;
					}
					else if (param == UI_CELL_VIEW_GO_BUTTON)
					{
						if ((CellViewWindow::Singleton->m_XEdit.GetCaption().length() <= 1) ||
							(CellViewWindow::Singleton->m_YEdit.GetCaption().length() <= 1))
							return 1;
					}
				}
				else if ((Message == WM_TIMER) && (wParam == UI_CELL_VIEW_FILTER_TIMER))
				{
					KillTimer(Hwnd, UI_CELL_VIEW_FILTER_TIMER);
					auto hFilter = CellViewWindow::Singleton->m_FilterCellEdit.Handle;
					auto iLen = std::min(GetWindowTextLengthA(hFilter), UI_CELL_VIEW_FILTER_CELL_SIZE - 1);
					
					SetPropA(Hwnd, Common::EditorUI::UI_USER_DATA_FILTER_CELLS_LEN, reinterpret_cast<HANDLE>(iLen));
					
					if (iLen)
						GetWindowTextA(hFilter, str_CellViewWindow_FilterUser, iLen + 1);
					
					CellViewWindow::Singleton->UpdateCellList();
					CellViewWindow::Singleton->m_FilterCellEdit.SetFocus();
					return 1;
				}
				else if ((Message == WM_TIMER) && (wParam == UI_CELL_VIEW_SELECTION_TIMER) &&
					CrashDrawWhileLoading::IsLoading())
				{
					// By this timer the editor selects references in the scene and resumes the drawing, but a cell
					// is being loaded in another thread right now. The timer is periodic, so it'll be done later.
					return 1;
				}
				else if (Message == UI_CELL_VIEW_ADD_CELL_ITEM)
				{
					auto form = reinterpret_cast<const EditorAPI::Forms::TESForm*>(wParam);
					auto allowInsert = reinterpret_cast<bool*>(lParam);
					*allowInsert = true;

					if (!form)
						return 1;

					// Skip the entry if "Show only active cells" is checked
					if (static_cast<bool>(GetPropA(Hwnd, Common::EditorUI::UI_USER_DATA_ACTIVE_CELLS_ONLY)))
						*allowInsert = form->Active;

					// Skip if a filter is installed and the form does not meet the requirements
					if (*allowInsert && 
						(reinterpret_cast<std::int32_t>(GetPropA(Hwnd, Common::EditorUI::UI_USER_DATA_FILTER_CELLS_LEN)) > 2))
					{
						auto editorID = form->EditorID;
						if (editorID)
						{
							sprintf_s(str_CellViewWindow_Filter, UI_CELL_VIEW_FILTER_CELL, "%s %08X %s",
								editorID, form->FormID, form->FullName);

							*allowInsert = StrStrIA(str_CellViewWindow_Filter, str_CellViewWindow_FilterUser) != 0;
						}
						else // For cells with no EditorID ("Wilderness")
						{
							*allowInsert = false;
						}
					}

					return 1;
				}
				else if (Message == UI_CELL_VIEW_ADD_CELL_OBJECT_ITEM)
				{
					auto form = reinterpret_cast<const EditorAPI::Forms::TESForm*>(wParam);
					auto allowInsert = reinterpret_cast<bool*>(lParam);
					*allowInsert = true;

					if (!form)
						return 1;

					// Skip the entry if "Show only active objects" is checked
					if (static_cast<bool>(GetPropA(Hwnd, Common::EditorUI::UI_USER_DATA_ACTIVE_OBJECT_ONLY)))
						*allowInsert = form->Active;

					// Skip the entry if "Visible Only" is checked
					if (*allowInsert && static_cast<bool>(GetPropA(Hwnd, Common::EditorUI::UI_USER_DATA_VISIBLE_OBJECT_ONLY)))
					{
						auto Node = ((EditorAPI::Forms::TESObjectREFR*)(form))->GetFadeNode();
						if (Node && (Node->HasHidden() || Node->HasNoDismember()))
							*allowInsert = false;
					}

					// Skip the entry if "Selected Only" is checked
					if (*allowInsert && static_cast<bool>(GetPropA(Hwnd, Common::EditorUI::UI_USER_DATA_SELECT_OBJECT_ONLY)))
					{
						auto Renderer = EditorAPI::BGSRenderWindow::Singleton.Singleton;
						if (Renderer)
						{
							if (!Renderer->PickHandler->Has((EditorAPI::Forms::TESObjectREFR*)form))
								*allowInsert = false;
						}
					}

					return 1;
				}
				else if (Message == WM_CLOSE)
				{
					//
					// hide the window and uncheck the checkbox in the main window menu
					//
					CellViewWindow::Singleton->Visible = false;
					MainWindow::Singleton->MainMenu.GetSubMenuItem(2).GetItem(Common::EditorUI::UI_EDITOR_TOGGLECELLVIEW).Checked = false;

					return S_OK;
				}
				// Don't let us reduce the window too much
				else if (Message == WM_GETMINMAXINFO)
				{
					if (lParam)
					{
						auto lpMMI = (LPMINMAXINFO)lParam;
						lpMMI->ptMinTrackSize.x = 369;
						lpMMI->ptMinTrackSize.y = 157;
					}

					return S_OK;
				}
				else if (Message == WM_NOTIFY)
				{
					if (((LPNMHDR)lParam)->code == HDN_ITEMCHANGED)
					{
						// Bethesda удаляет столбцы, после их восстанавливает и считывает файла параметров их ширину.
						// естественно это приводит к потере ширины столбца всегда при открытии новой ячейки.
						// Сохраним их в файл параметров, как только будут изменены.

						auto pNMHeader = (LPNMHEADERA)lParam;
						auto ListView = GetParent(pNMHeader->hdr.hwndFrom);
						if (ListView == CellViewWindow::Singleton->m_CellListView.Handle)
						{
							auto ColWidth = ListView_GetColumnWidth(ListView, pNMHeader->iItem);

							EditorAPI::BSString OptionName;
							OptionName.Format("Cell View Cell List Column %d width", pNMHeader->iItem);

							WritePrivateProfileStringA("General", OptionName.c_str(),
								EditorAPI::BSString::Transforms::IntToStr(ColWidth).c_str(),
								(EditorAPI::BSString::Utils::GetApplicationPath() + "CreationKitPrefs.ini").c_str());
						}
					}
					else if (lParam && (((LPNMHDR)lParam)->code == LVN_GETINFOTIP) &&
						((((LPNMHDR)lParam)->idFrom == 1155) || (((LPNMHDR)lParam)->idFrom == 1156)))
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
										sprintf_s(szBuf, "\n\nLast User:\t%u\nFile(s):\t\t%s",
											tracking.lastUser, mod->GetFileName().c_str());
										if (mod->IsActive()) strcat_s(szBuf, "*, ...");
										else strcat_s(szBuf, ", ...");
									}
									else
									{
										sprintf_s(szBuf, "\n\nLast User:\t%u\nFile(s):\t\t", tracking.lastUser);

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
									sprintf_s(szBuf, "\n\nLast User:\t%u\nFile(s):\t\tUNKNOWN", tracking.lastUser);

								strcat_s(pGetInfoTip->pszText, pGetInfoTip->cchTextMax, szBuf);
								pGetInfoTip->pszText[pGetInfoTip->cchTextMax - 1] = '\0';
							}
						}

						return S_OK;
					}
				}

				return CallWindowProc(CellViewWindow::Singleton->GetOldWndProc(), Hwnd, Message, wParam, lParam);
			}
		}
	}
}