// Copyright © 2023-2025 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/lgpl-3.0.html

#include <windows.h>
#include <wrl/client.h>
#include <imgui.h>
#include <backends/imgui_impl_win32.h>
#include <backends/imgui_impl_dx11.h>
#include <CKPE.Keyboard.h>
#include <CKPE.Detours.h>
#include <CKPE.SafeWrite.h>
#include <CKPE.Graphics.h>
#include <CKPE.Application.h>
#include <CKPE.Common.Interface.h>
#include <CKPE.SkyrimSE.VersionLists.h>
#include <EditorAPI/B/BGSRenderWindow.h>
#include <Patches/CKPE.SkyrimSE.Patch.RenderWindow.h>
#include <EditorAPI/IDs.h>

namespace CKPE
{
	namespace SkyrimSE
	{
		namespace Patch
		{
			extern ID3D11DeviceContext* pointer_d3d11DeviceContext;
			extern ImFont* imguiFonts[3];
			extern ImVec4 gImGuiGreyColor;
			extern std::uintptr_t gGlobAddrDeviceContext;

			static float StepInRender = 15.f;
			static bool HideMainImguiWnd = true;

			static bool GetRenderTargetSize(ID3D11RenderTargetView* a_rtv, UINT& a_width, UINT& a_height) noexcept
			{
				Microsoft::WRL::ComPtr<ID3D11Resource> resource;
				a_rtv->GetResource(&resource);
				if (!resource)
					return false;

				Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
				auto hr = resource->QueryInterface(__uuidof(ID3D11Texture2D), reinterpret_cast<void**>(texture.GetAddressOf()));
				if (FAILED(hr) || !texture) {
					return false;
				}

				D3D11_TEXTURE2D_DESC desc;
				texture->GetDesc(std::addressof(desc));

				a_width = desc.Width;
				a_height = desc.Height;

				return true;
			}

			RenderWindow::RenderWindow() : Common::PatchBaseWindow()
			{
				SetName("Render Window");
				Singleton = this;
			}

			bool RenderWindow::HasOption() const noexcept(true)
			{
				return false;
			}

			const char* RenderWindow::GetOptionName() const noexcept(true)
			{
				return nullptr;
			}

			bool RenderWindow::HasDependencies() const noexcept(true)
			{
				return true;
			}

			std::vector<std::string> RenderWindow::GetDependencies() const noexcept(true)
			{
				return { "D3D11 Patch" };
			}

			bool RenderWindow::SupportsAddressLibrary() const noexcept(true)
			{
				return true;
			}

			bool RenderWindow::DoQuery() const noexcept(true)
			{
				return VersionLists::GetEditorVersion() <= VersionLists::EDITOR_SKYRIM_SE_LAST;
			}

			bool RenderWindow::DoActive([[maybe_unused]] Common::RelocatorDB::PatchDB* db) noexcept(true)
			{
				using namespace Common;

				StepInRender = _READ_OPTION_FLOAT("Graphics", "fStepInRender", 15.f);
				StepInRender = std::min(std::max(StepInRender, 15.f), 100.f);

				*(std::uintptr_t*)&_oldWndProc = Relocation(EditorAPI::IDs::BGSRenderWindow::WndProc).WriteJump(&HKWndProc);
				Relocation(ID(28820), Offset{ 0xD1, 0xE8 }).WriteJump(&RenderWindow::setFlagLoadCell);
				EditorAPI::BGSRenderWindow::Singleton = EditorAPI::IDs::BGSRenderWindow::Singleton.Address();

				auto rel = Relocation(ID{ 488551, 1016974 }, Offset{ 0xF1, 0x1B2 }).Address();
				SafeWrite::WriteNop(rel, 0xB);
				Detours::DetourCall(rel, (std::uintptr_t)&DrawFrameEx);

				*(std::uintptr_t*)&EditorAPI::BGSRenderWindow::Pick::Update = 
					Relocation(ID(266618)).WriteJump(&EditorAPI::BGSRenderWindow::Pick::HKUpdate);
				*(std::uintptr_t*)&EditorAPI::BGSRenderWindow::Pick::GetRefFromTriShape = ID(111020).Address();
				Relocation(ID(554077), 0xBD).WriteCall(&EditorAPI::BGSRenderWindow::Pick::HKGetRefFromTriShape);

				// Enable drawing always
				if (VersionLists::GetEditorVersion() >= VersionLists::EDITOR_SKYRIM_SE_1_6_1130)			
					Relocation(ID(165761), 0x2E).WriteFill(NOP, 0x69);

				return true;
			}

			INT_PTR CALLBACK RenderWindow::HKWndProc(HWND Hwnd, UINT Message, WPARAM wParam, LPARAM lParam)
			{
				if (Message == WM_INITDIALOG)
				{
					RenderWindow::Singleton->m_hWnd = Hwnd;
					RenderWindow::Singleton->_BlockInputMessage = true;
#if 1
					Common::Interface::GetSingleton()->GetDockingManager()->AddWindow((std::uintptr_t)Hwnd);
					SetWindowPos(Hwnd, nullptr, 0, 0, 0, 0,
						SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
#endif

					return CallWindowProc(RenderWindow::Singleton->GetOldWndProc(),
						Hwnd, Message, wParam, lParam);
				}
				else if (Message == WM_ERASEBKGND)
				{
					// An application should return nonzero if it erases the background; otherwise, it should return zero.
					return S_FALSE;
				}
				///////
				// Don't let us reduce the window too much
				else if (Message == WM_GETMINMAXINFO)
				{
					if (lParam)
					{
						auto lpMMI = (LPMINMAXINFO)lParam;
						lpMMI->ptMinTrackSize.x = 96;	// 96 min tex size
						lpMMI->ptMinTrackSize.y = 96;
					}

					return S_OK;
				}
				else if (RenderWindow::Singleton->_BlockInputMessage)
				{
					switch (Message)
					{
					case WM_KEYUP:
					case WM_KEYDOWN:
					case WM_SYSCHAR:
					case WM_SYSKEYUP:
					case WM_SYSKEYDOWN:
					case WM_MOUSEMOVE:
					case WM_MOUSEWHEEL:
					case WM_LBUTTONUP:
					case WM_LBUTTONDOWN:
					case WM_LBUTTONDBLCLK:
					case WM_RBUTTONUP:
					case WM_RBUTTONDOWN:
					case WM_RBUTTONDBLCLK:
					case WM_MBUTTONUP:
					case WM_MBUTTONDOWN:
					case WM_MBUTTONDBLCLK:
						// block messages
						return 0;
					default:
						break;
					}
				}
				else
				{
					if (Message == WM_KEYDOWN)
					{
						if (!Keyboard::IsAltPressed() && !Keyboard::IsControlPressed() && Keyboard::IsShiftPressed())
						{
							switch (wParam)
							{
							case 'W':
							{
								auto delta = StepInRender;
								auto& local = const_cast<EditorAPI::NiAPI::NiTransform&>(
									EditorAPI::BGSRenderWindow::Singleton->Camera->Node->GetLocalTransform());

								local.m_Translate.x += local.m_Rotate.m_pEntry[0][1] * delta;
								local.m_Translate.y += local.m_Rotate.m_pEntry[1][1] * delta;
								local.m_Translate.z += local.m_Rotate.m_pEntry[2][1] * delta;
								return 0;
							}
							case 'S':
							{
								auto delta = -StepInRender;
								auto& local = const_cast<EditorAPI::NiAPI::NiTransform&>(
									EditorAPI::BGSRenderWindow::Singleton->Camera->Node->GetLocalTransform());

								local.m_Translate.x += local.m_Rotate.m_pEntry[0][1] * delta;
								local.m_Translate.y += local.m_Rotate.m_pEntry[1][1] * delta;
								local.m_Translate.z += local.m_Rotate.m_pEntry[2][1] * delta;
								return 0;
							}
							case 'A':
							{
								auto delta = -StepInRender;
								auto& local = const_cast<EditorAPI::NiAPI::NiTransform&>(
									EditorAPI::BGSRenderWindow::Singleton->Camera->Node->GetLocalTransform());

								local.m_Translate.x += local.m_Rotate.m_pEntry[0][0] * delta;
								local.m_Translate.y += local.m_Rotate.m_pEntry[1][0] * delta;
								local.m_Translate.z += local.m_Rotate.m_pEntry[2][0] * delta;
								return 0;
							}
							case 'D':
							{
								auto delta = StepInRender;
								auto& local = const_cast<EditorAPI::NiAPI::NiTransform&>(
									EditorAPI::BGSRenderWindow::Singleton->Camera->Node->GetLocalTransform());

								local.m_Translate.x += local.m_Rotate.m_pEntry[0][0] * delta;
								local.m_Translate.y += local.m_Rotate.m_pEntry[1][0] * delta;
								local.m_Translate.z += local.m_Rotate.m_pEntry[2][0] * delta;
								return 0;
							}
							default:
								break;
							}
						}
					}
				}

				return CallWindowProc(RenderWindow::Singleton->GetOldWndProc(), Hwnd, Message, wParam, lParam);
			}

			void RenderWindow::DrawFrameEx(IDXGISwapChain* This, UINT SyncInterval, UINT Flags)
			{
				auto Root = RenderWindow::Singleton.GetSingleton();
				if (!Root) return;

				if (!(Root->_ImagespaceAA))
				{
					Root->_ImagespaceAA = std::make_unique<D3D11ImagespaceAA>();
					if (!Root->_ImagespaceAA->Install(Root->Handle))
						_ERROR("An error occurred in the shader compilation.");
				}

				if (pointer_d3d11DeviceContext && gGlobAddrDeviceContext)
				{
					Microsoft::WRL::ComPtr<ID3D11RenderTargetView> pRenderTargetView;
					Microsoft::WRL::ComPtr<ID3D11DepthStencilView> pDepthStencilView;
					pointer_d3d11DeviceContext->OMGetRenderTargets(1, pRenderTargetView.GetAddressOf(), pDepthStencilView.GetAddressOf());

					UINT width, height;
					GetRenderTargetSize(pRenderTargetView.Get(), width, height);

					auto RenderTarget = (ID3D11RenderTargetView**)(gGlobAddrDeviceContext + 0x88);
					auto RenderTarget2 = (ID3D11RenderTargetView**)(gGlobAddrDeviceContext + 0xA48);	// Used by gizmo enabled
					if (RenderTarget && RenderTarget2)
					{
						pointer_d3d11DeviceContext->OMSetRenderTargets(1, RenderTarget, nullptr);
						Root->_ImagespaceAA->Draw(This, width, height);
						ImGuiDrawInfo();
						pointer_d3d11DeviceContext->OMSetRenderTargets(1, RenderTarget2, pDepthStencilView.Get());
					}
					else
					{
						Root->_ImagespaceAA->Draw(This, width, height);
						ImGuiDrawInfo();
					}
				}

				// PRESENT

				This->Present(SyncInterval, Flags);
			}

			void RenderWindow::setFlagLoadCell() noexcept(true)
			{
				auto renderWnd = RenderWindow::Singleton.GetSingleton();
				renderWnd->_BlockInputMessage = false;

				// Fixed invalid matrix perspective
				auto rc = renderWnd->WindowRect();
				SetWindowPos(renderWnd->Handle, nullptr, 0, 0, rc.Width, rc.Height, SWP_NOMOVE);
			}

			void RenderWindow::setFlagUnloadCell() noexcept(true)
			{
				RenderWindow::Singleton->_BlockInputMessage = true;
			}

			void RenderWindow::ImGuiDrawInfo() noexcept(true)
			{
				if (RenderWindow::Singleton->HideMainImguiWnd)
					return;

				// IMGUI
				ImGui_ImplDX11_NewFrame();
				ImGui_ImplWin32_NewFrame();
				ImGui::NewFrame();

				auto Root = EditorAPI::BGSRenderWindow::Singleton.GetSingleton();
				auto& io = ImGui::GetIO();
				if (Root)
				{
					// io.MousePos always { -1, -1 }, let's fix it
					auto p = Root->GetMousePos();
					io.MousePos = { (float)p.x, (float)p.y };
				}

				// DRAW

				ImGui::SetNextWindowPos({ 5.0f, 5.0f });
				ImGui::Begin("#Default Info Overlay", nullptr, ImGuiWindowFlags_NoSavedSettings |
					ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize);

				if (ImGui::BeginTable("##Info Overlay Data", 2))
				{
					ImGui::PushFont(imguiFonts[1]);
					ImGui::TableSetupColumn("First", ImGuiTableColumnFlags_WidthStretch, 130);
					ImGui::TableSetupColumn("Second", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize);

					ImGui::TableNextRow();
					ImGui::TableNextColumn();
					ImGui::Text("FPS:");

					ImGui::TableNextColumn();
					ImGui::Text("%.0f", io.Framerate);

					auto ActiveCell = EditorAPI::BGSRenderWindow::Singleton->GetCurrentCell();
					if (ActiveCell)
					{
						ImGui::Dummy(ImVec2(1, 10));

						ImGui::TableNextRow();
						ImGui::TableNextColumn();
						ImGui::Text("Current Cell: ");

						ImGui::TableNextColumn();

						auto Name = ActiveCell->GetEditorID_orig();
						if (!Name) Name = "";

						if (ActiveCell->HasInterior())
							ImGui::Text("%s (%08X)", StringUtils::WinCPToUtf8(Name).c_str(), ActiveCell->FormID);
						else
							ImGui::Text("%s (%i, %i) (%08X)", StringUtils::WinCPToUtf8(Name).c_str(),
								ActiveCell->GridX, ActiveCell->GridY, ActiveCell->FormID);

						auto& ii = EditorAPI::BGSRenderWindow::Singleton->Camera->Node->GetLocalTransform();

						ImGui::TableNextRow();
						ImGui::TableNextColumn();
						ImGui::Text("Camera:");
						ImGui::TableNextColumn();
						ImGui::Text("p(%.3f, %.3f, %.3f)", ii.m_Translate.x, ii.m_Translate.y, ii.m_Translate.z);
						ImGui::TableNextRow();
						ImGui::TableNextColumn();
						ImGui::TableNextColumn();
						ImGui::Text("r(%.3f, %.3f, %.3f)", Math::Rad2Deg(ii.m_Rotate.m_pEntry[1][0]),
							Math::Rad2Deg(ii.m_Rotate.m_pEntry[1][1]), Math::Rad2Deg(ii.m_Rotate.m_pEntry[1][2]));

						ImGui::TableNextRow();
						ImGui::TableNextColumn();
						ImGui::TableNextColumn();
						ImGui::PushFont(imguiFonts[2]);
						ImGui::PopFont();
					}

					ImGui::PopFont();
					ImGui::EndTable();
				}

				ImGui::End();

				// END IMGUI

				ImGui::Render();
				ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
			}
		}
	}
}