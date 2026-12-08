// Copyright © 2025 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/lgpl-3.0.html

#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <dwmapi.h>

#include <memory>
#include <algorithm>
#include <cstdlib>
#include <cmath>
#include <limits>
#include <vector>
#include <map>
#include <string>
#include <fstream>

#include <CKPE.Utils.h>
#include <CKPE.ErrorHandler.h>
#include <CKPE.Graphics.h>
#include <CKPE.Application.h>
#include <CKPE.StringUtils.h>
#include <CKPE.Common.Interface.h>
#include <CKPE.Common.Docking.h>
#include <CKPE.Common.UIVarCommon.h>

namespace CKPE
{
	namespace Common
	{
		enum DockingState : std::uint32_t
		{
			DS_NONE			= 0,
			DS_MOUSEMOVED	= 1 << 0,
		};

		struct DOCKINFO
		{
			HWND				DraggingDockWnd;
			HWND				SizingDockWnd;
			HWND				ContainerWnd;
			CRECT				DragRecPlacement;
			std::uint32_t		State;
			DockingHoverWindow* HoverWnd;
			POINT				MousePos;
		} CKPE_DockInfo{};
		
		static bool s_InSplitterSync = false;

		// Last known screen position of each anchor window
		static std::map<HWND, CRECT> s_AnchorLastRect;

		// Tracks which regions of each anchor are already claimed by a docked panel
		struct AnchorPanel
		{
			HWND			Wnd;
			CRECT			Rect;
			std::uint32_t	Zone;
		};
		static std::map<HWND, std::vector<AnchorPanel>> CKPE_AnchorDockedPanels;

		static void CKPE_CDockingPruneAnchorPanels(HWND anchorWnd, HWND hwnd) noexcept(true)
		{
			auto it = CKPE_AnchorDockedPanels.find(anchorWnd);
			if (it == CKPE_AnchorDockedPanels.end())
				return;

			auto& panels = it->second;
			panels.erase(std::remove_if(panels.begin(), panels.end(),
				[hwnd](const AnchorPanel& p)
				{
					return (p.Wnd == hwnd) || !IsWindow(p.Wnd) || !IsWindowVisible(p.Wnd);
				}), panels.end());
		}

		// DockingWindow

		DockingWindow::DockingWindow(std::uintptr_t hWnd) : _Wnd(hWnd)
		{}

		std::uintptr_t DockingWindow::GetWindow() const noexcept(true)
		{
			return _Wnd;
		}

		// DockingHoverWindow

		static constexpr char DOCKING_HOVER_CLASSNAME[] = "CKPE_DockingHoverClass";

		constexpr int kDockingHoverCornerRadius		= 8;	
		constexpr COLORREF kDockingHoverFillColor	= RGB(53, 92, 133);
		constexpr COLORREF kDockingHoverBorderColor = RGB(126, 161, 196);

		static void CKPE_CDockingRemoveWindowState(HWND hwnd) noexcept(true)
		{
			if (!hwnd)
				return;

			s_AnchorLastRect.erase(hwnd);
			CKPE_AnchorDockedPanels.erase(hwnd);

			for (auto& entry : CKPE_AnchorDockedPanels)
				CKPE_CDockingPruneAnchorPanels(entry.first, hwnd);
		}

		static void CKPE_CDockingHoverPaintBorder(HWND hWnd) noexcept(true)
		{
			PAINTSTRUCT ps{};
			auto hDC = BeginPaint(hWnd, std::addressof(ps));
			if (!hDC)
				return;

			CRECT rc{};
			GetClientRect(hWnd, reinterpret_cast<LPRECT>(std::addressof(rc)));

			constexpr std::int32_t kBorderWidth = 3;
			auto pen		= ::CreatePen(PS_INSIDEFRAME, kBorderWidth, kDockingHoverBorderColor);
			auto brush		= ::CreateSolidBrush(kDockingHoverFillColor);
			auto oldPen		= reinterpret_cast<HPEN>(SelectObject(hDC, pen));
			auto oldBrush	= reinterpret_cast<HBRUSH>(SelectObject(hDC, brush));

			// Заливка и скруглённая рамка рисуются за один вызов GDI без промежуточного стирания фона
			RoundRect(hDC, rc.Left, rc.Top, rc.Right, rc.Bottom, kDockingHoverCornerRadius * 2, kDockingHoverCornerRadius * 2);

			SelectObject(hDC, oldBrush);
			SelectObject(hDC, oldPen);
			if (brush) DeleteObject(brush);
			if (pen) DeleteObject(pen);

			EndPaint(hWnd, std::addressof(ps));
		}

		static void CKPE_CDockingHoverApplyRoundRegion(HWND hWnd, int width, int height) noexcept(true)
		{
			auto rgn = CreateRoundRectRgn(0, 0, width + 1, height + 1, kDockingHoverCornerRadius * 2, kDockingHoverCornerRadius * 2);
			if (rgn && !SetWindowRgn(hWnd, rgn, TRUE))
				DeleteObject(rgn);
		}

		static LRESULT CKPE_CDockingHoverProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) noexcept(true)
		{
			switch (uMsg)
			{
			case WM_CREATE:
			{
				auto lpCreateStruct = reinterpret_cast<LPCREATESTRUCTA>(lParam);
				SetWindowLongPtrA(hWnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(lpCreateStruct->lpCreateParams));
				return S_OK;
			}
			case WM_ERASEBKGND:
				// Запрещаем Windows стирать фон перед WM_PAINT — это главная причина мерцания
				return 1;
			case WM_PAINT:
				CKPE_CDockingHoverPaintBorder(hWnd);
				return 0;
			default:
				break;
			}

			return DefWindowProcA(hWnd, uMsg, wParam, lParam);
		}

		DockingHoverWindow::DockingHoverWindow() : 
			DockingWindow()
		{
			auto hInstance = GetModuleHandleA(nullptr);
			_hBrush = ::CreateSolidBrush(kDockingHoverFillColor);

			WNDCLASSA existing{};
			if (!GetClassInfoA(hInstance, DOCKING_HOVER_CLASSNAME, &existing))
			{
				WNDCLASSA wc{};
				wc.hbrBackground	= reinterpret_cast<HBRUSH>(_hBrush);
				wc.hCursor			= LoadCursorA(nullptr, MAKEINTRESOURCEA(32654));
				wc.hInstance		= hInstance;
				wc.lpszClassName	= DOCKING_HOVER_CLASSNAME;
				wc.style			= CS_VREDRAW | CS_HREDRAW;
				wc.lpfnWndProc		= std::addressof(CKPE_CDockingHoverProc);

				if (!RegisterClassA(&wc))
					_FATALERROR_EX("DockingHoverWindow::RegisterClassA() return failed \"{}\""sv,
						ErrorHandler::GetSystemMessageUTF8(GetLastError()));
			}

			_Wnd = reinterpret_cast<std::uintptr_t>(CreateWindowExA(WS_EX_LAYERED | WS_EX_APPWINDOW | WS_EX_TOPMOST |
				WS_EX_TRANSPARENT | WS_EX_NOACTIVATE,
				DOCKING_HOVER_CLASSNAME, "", WS_POPUP, 200, 150, 100, 110, nullptr, nullptr, hInstance, this));
			if (!_Wnd)
				_FATALERROR_EX("DockingHoverWindow::CreateWindowExA() return failed \"{}\""sv,
					ErrorHandler::GetSystemMessageUTF8(GetLastError()));

			SetLayeredWindowAttributes(reinterpret_cast<HWND>(_Wnd), kDockingHoverFillColor, 100, LWA_ALPHA);
		}

		DockingHoverWindow::~DockingHoverWindow()
		{
			if (_Wnd)
			{
				DestroyWindow(reinterpret_cast<HWND>(_Wnd));
				_Wnd = 0;
			}

			UnregisterClassA(DOCKING_HOVER_CLASSNAME, GetModuleHandleA(nullptr));

			if (_hBrush)
			{
				DeleteObject(reinterpret_cast<HBRUSH>(_hBrush));
				_hBrush = nullptr;
			}
		}

		void DockingHoverWindow::Show() const noexcept(true)
		{
			if (_Visible)
				return;

			_Visible = true;
			SetWindowPos(reinterpret_cast<HWND>(_Wnd), HWND_TOPMOST, 0, 0, 0, 0,
				SWP_SHOWWINDOW | SWP_NOSIZE | SWP_NOMOVE | SWP_NOACTIVATE);
		}

		void DockingHoverWindow::Show(std::int32_t x, std::int32_t y, std::int32_t wx, std::int32_t wy) const noexcept(true)
		{
			const CRECT next{ x, y, wx, wy };
			if (_Visible && (_Last == next))
				return;

			const bool sizeChanged = (_Last.Width != next.Width) || (_Last.Height != next.Height);
			_Last = next;

			auto hWnd = reinterpret_cast<HWND>(_Wnd);

			if (sizeChanged || !_Visible)
				CKPE_CDockingHoverApplyRoundRegion(hWnd, next.Width, next.Height);

			UINT flags = SWP_NOACTIVATE;
			if (!_Visible)
			{
				flags |= SWP_SHOWWINDOW;
				_Visible = true;
			}

			SetWindowPos(hWnd, HWND_TOPMOST, next.Left, next.Top, next.Width, next.Height, flags);

			if (sizeChanged)
				InvalidateRect(hWnd, nullptr, FALSE);
		}

		void DockingHoverWindow::Hide() const noexcept(true)
		{
			if (!_Visible)
				return;

			_Visible = false;
			_Last = { 0, 0, 0, 0 };
			ShowWindow(reinterpret_cast<HWND>(_Wnd), SW_HIDE);
		}

		void DockingHoverWindow::Move(std::int32_t x, std::int32_t y, std::int32_t wx, std::int32_t wy) const noexcept(true)
		{
			Show(x, y, wx, wy);
		}

		DockingWindow* DockingHoverWindow::GetLinkWindow() const noexcept(true)
		{
			return _link_wnd;
		}

		void DockingHoverWindow::SetLinkWindow(DockingWindow* wnd) noexcept(true)
		{
			_link_wnd = wnd;
		}

		// DockingFrameWindow

		static constexpr char DOCKING_FRAME[] = "CKPE_DockingFrame";

		static CRECT CKPE_CDockingGetVisibleRect(HWND hWnd) noexcept(true)
		{
			RECT extended{};
			if (SUCCEEDED(DwmGetWindowAttribute(hWnd, DWMWA_EXTENDED_FRAME_BOUNDS, &extended, sizeof(extended))) &&
				(extended.right > extended.left) && (extended.bottom > extended.top))
			{
				// DWMWA_EXTENDED_FRAME_BOUNDS is always in physical pixels, while GetWindowRect, ClientToScreen and
				// GetCursorPos are virtualized for a DPI-unaware process (the CK at a display scale above 100%).
				// Bring it into the same space, otherwise the frame insets computed against GetWindowRect are wrong.
				POINT topLeft{ extended.left, extended.top };
				POINT bottomRight{ extended.right, extended.bottom };
				if (PhysicalToLogicalPointForPerMonitorDPI(hWnd, std::addressof(topLeft)) &&
					PhysicalToLogicalPointForPerMonitorDPI(hWnd, std::addressof(bottomRight)))
					return CRECT{ topLeft.x, topLeft.y, bottomRight.x, bottomRight.y };

				return extended;
			}

			CRECT fallback{};
			GetWindowRect(hWnd, reinterpret_cast<LPRECT>(std::addressof(fallback)));
			return fallback;
		}

		static void CKPE_CDockingFrameSetVisibleRect(HWND hWnd, const CRECT& visibleRect) noexcept(true)
		{
			CRECT rawRect{};
			GetWindowRect(hWnd, reinterpret_cast<LPRECT>(std::addressof(rawRect)));

			auto visibleNow = CKPE_CDockingGetVisibleRect(hWnd);

			const CRECT target{
				visibleRect.Left	- (visibleNow.Left	- rawRect.Left),
				visibleRect.Top		- (visibleNow.Top	- rawRect.Top),
				visibleRect.Right	+ (rawRect.Right	- visibleNow.Right),
				visibleRect.Bottom	+ (rawRect.Bottom	- visibleNow.Bottom),
			};

			SetWindowPos(hWnd, nullptr, target.Left, target.Top, target.Width, target.Height,
				SWP_NOZORDER | SWP_NOACTIVATE);
		}

		[[nodiscard]] static int32_t CKPE_CDockingGetToolBarHeight(HWND hWnd) noexcept(true)
		{
			HWND hToolbar = FindWindowExA(hWnd, NULL, TOOLBARCLASSNAMEA, NULL);
			if (hToolbar)
			{
				CRECT rc;
				GetWindowRect(hToolbar, reinterpret_cast<LPRECT>(std::addressof(rc)));
				return rc.Height;
			}
			return 0;
		}

		static void CKPE_CDockingFrameGetRawAnchorRect(HWND anchorHwnd, CRECT& anchorRect) noexcept(true)
		{
			POINT topLeft{ anchorRect.Left, anchorRect.Top };
			POINT bottomRight{ anchorRect.Right, anchorRect.Bottom };
			ClientToScreen(anchorHwnd, std::addressof(topLeft));
			ClientToScreen(anchorHwnd, std::addressof(bottomRight));

			CRECT usable{ topLeft.x, topLeft.y, bottomRight.x, bottomRight.y };

			EnumChildWindows(anchorHwnd, [](HWND hwnd, LPARAM lParam) -> BOOL {
				auto usable = reinterpret_cast<CRECT*>(lParam);
				char className[64]{};
				GetClassNameA(hwnd, className, sizeof(className));
				CRECT rawChild{};
				if (!_stricmp(className, TOOLBARCLASSNAMEA) || !_stricmp(className, REBARCLASSNAMEA))
				{
					GetWindowRect(hwnd, reinterpret_cast<LPRECT>(std::addressof(rawChild)));
					auto style = GetWindowLongA(hwnd, GWL_STYLE);
					if ((style & CCS_VERT) == CCS_VERT)
					{
						if ((style & CCS_BOTTOM) != CCS_BOTTOM)
							*usable = CRECT{ std::max(usable->Left, rawChild.Right), usable->Top, usable->Right, usable->Bottom };
						else
							usable->Right -= rawChild.Width;
					}
					else
						*usable = CRECT{ usable->Left, std::max(usable->Top, rawChild.Bottom), usable->Right, usable->Bottom };
				}
				else if (!_stricmp(className, STATUSCLASSNAMEA))
				{
					GetWindowRect(hwnd, reinterpret_cast<LPRECT>(std::addressof(rawChild)));
					usable->Bottom -= rawChild.Height;
				}
				return TRUE;
				}, reinterpret_cast<LPARAM>(std::addressof(usable)));

			anchorRect = usable;
		}

		static CRECT CKPE_CDockingFrameGetRawAnchorRect(HWND anchorHwnd) noexcept(true)
		{
			CRECT client{};
			GetClientRect(anchorHwnd, reinterpret_cast<LPRECT>(std::addressof(client)));
			CKPE_CDockingFrameGetRawAnchorRect(anchorHwnd, client);
			return client;
		}

		static AnchorPanel* CKPE_CDockingFrameFindOverlappingClaim(const CRECT& rect, HWND anchorHwnd) noexcept(true)
		{
			auto it = CKPE_AnchorDockedPanels.find(anchorHwnd);
			if (it == CKPE_AnchorDockedPanels.end())
				return nullptr;

			for (auto& panel : it->second)
			{
				if (rect.Intersects(panel.Rect))
					return &panel;
			}
			return nullptr;
		}

		static LONG CKPE_CDockingFrameFindColumnBoundaryX(HWND anchorHwnd, const CRECT& raw) noexcept(true)
		{
			auto it = CKPE_AnchorDockedPanels.find(anchorHwnd);
			if (it != CKPE_AnchorDockedPanels.end())
			{
				for (auto& panel : it->second)
				{
					if (panel.Zone & DockingFrameWindow::EFR_DOCKLEFT)
						return panel.Rect.Right;
					if (panel.Zone & DockingFrameWindow::EFR_DOCKRIGHT)
						return panel.Rect.Left;
				}
			}

			return (raw.Left + raw.Right) / 2;
		}

		static LONG CKPE_CDockingFrameFindColumnBoundaryY(HWND anchorHwnd, const CRECT& raw,
			std::uint32_t columnBit) noexcept(true)
		{
			auto it = CKPE_AnchorDockedPanels.find(anchorHwnd);
			if (it != CKPE_AnchorDockedPanels.end())
			{
				for (auto& panel : it->second)
				{
					if (!(panel.Zone & columnBit))
						continue;
					if (panel.Zone & DockingFrameWindow::EFR_DOCKTOP)
						return panel.Rect.Bottom;
					if (panel.Zone & DockingFrameWindow::EFR_DOCKBOTTOM)
						return panel.Rect.Top;
				}
			}

			return (raw.Top + raw.Bottom) / 2;
		}

		static void CKPE_CDockingFrameComputeZoneRect(HWND anchorHwnd, std::uint32_t zone, CRECT& outRect) noexcept(true)
		{
			const auto raw			= CKPE_CDockingFrameGetRawAnchorRect(anchorHwnd);
			const auto midX			= CKPE_CDockingFrameFindColumnBoundaryX(anchorHwnd, raw);
			const auto columnZone	= zone & (DockingFrameWindow::EFR_DOCKLEFT | DockingFrameWindow::EFR_DOCKRIGHT);
			const bool leftColumn	= (columnZone == DockingFrameWindow::EFR_DOCKLEFT);
			const auto column		= leftColumn ?
										CRECT{ raw.Left, raw.Top, midX, raw.Bottom } :
										CRECT{ midX, raw.Top, raw.Right, raw.Bottom };
			
			if (zone & DockingFrameWindow::EFR_DOCKTOP)
			{
				const auto midY = CKPE_CDockingFrameFindColumnBoundaryY(anchorHwnd, raw, columnZone);
				outRect = CRECT{ column.Left, raw.Top, column.Right, midY };
			}
			else if (zone & DockingFrameWindow::EFR_DOCKBOTTOM)
			{
				const auto midY = CKPE_CDockingFrameFindColumnBoundaryY(anchorHwnd, raw, columnZone);
				outRect = CRECT{ column.Left, midY, column.Right, raw.Bottom };
			}
			else
				outRect = column;
		}

		struct DockingSnapSettings
		{
			std::int32_t EdgeSlop;
			std::int32_t QuadrantPercent;
			std::int32_t ColumnDeadZonePercent;
		};

		static const DockingSnapSettings& CKPE_CDockingGetSnapSettings() noexcept(true)
		{
			static DockingSnapSettings s_Settings
			{
				std::clamp((std::int32_t)_READ_OPTION_INT("Docking", "nSnapEdgeSlop", 16), 0, 512),
				std::clamp((std::int32_t)_READ_OPTION_INT("Docking", "nSnapQuadrantPercent", 35), 1, 49),
				std::clamp((std::int32_t)_READ_OPTION_INT("Docking", "nSnapColumnDeadZonePercent", 50), 0, 99),
			};

			return s_Settings;
		}

		static bool CKPE_CDockingFrameTestAnchorEdge(HWND anchorHwnd, const POINT& cursor,
			CRECT& outZoneRect, std::uint32_t& outZone) noexcept(true)
		{
			const auto& snapSettings			= CKPE_CDockingGetSnapSettings();
			const auto kEdgeSlop				= snapSettings.EdgeSlop;
			const auto kQuadrantPercent			= snapSettings.QuadrantPercent;
			const auto kColumnDeadZonePercent	= snapSettings.ColumnDeadZonePercent;

			CKPE_CDockingPruneAnchorPanels(anchorHwnd, nullptr);

			const auto raw		= CKPE_CDockingFrameGetRawAnchorRect(anchorHwnd);
			if (!raw.Duplicate().Inflate(kEdgeSlop, kEdgeSlop).Contains(cursor))
				return false;

			const auto midX					= CKPE_CDockingFrameFindColumnBoundaryX(anchorHwnd, raw);
			const auto leftDeadZoneEdge		= midX - (midX - raw.Left)	* kColumnDeadZonePercent / 100;
			const auto rightDeadZoneEdge	= midX + (raw.Right - midX) * kColumnDeadZonePercent / 100;

			if ((cursor.x > leftDeadZoneEdge) && (cursor.x < rightDeadZoneEdge))
				return false;

			const auto quadBand		= raw.Height * kQuadrantPercent / 100;
			const bool leftColumn	= cursor.x < midX;
			const auto columnZone	= leftColumn ? DockingFrameWindow::EFR_DOCKLEFT : DockingFrameWindow::EFR_DOCKRIGHT;
			
			std::uint32_t zone;
			if ((cursor.y - raw.Top) <= quadBand)
				zone = columnZone | DockingFrameWindow::EFR_DOCKTOP;
			else if ((raw.Bottom - cursor.y) <= quadBand)
				zone = columnZone | DockingFrameWindow::EFR_DOCKBOTTOM;
			else
				zone = columnZone;
			
			CRECT candidate{};
			CKPE_CDockingFrameComputeZoneRect(anchorHwnd, zone, candidate);
			
			const bool newIsQuadrant = (zone & (DockingFrameWindow::EFR_DOCKTOP | DockingFrameWindow::EFR_DOCKBOTTOM)) != 0;
			auto overlap = CKPE_CDockingFrameFindOverlappingClaim(candidate, anchorHwnd);
			if (overlap && !(newIsQuadrant && (overlap->Zone == columnZone)))
				return false;
			
			outZoneRect = candidate;
			outZone = zone;
			
			return true;
		}

		static std::uint32_t CKPE_CDockingFrameComputeDropZone(DockingFrameWindow* target, const POINT& cursor,
			CRECT& outZoneRect) noexcept(true)
		{
			auto targetHwnd = reinterpret_cast<HWND>(target->GetWindow());

			std::uint32_t zone{};
			if (!CKPE_CDockingFrameTestAnchorEdge(targetHwnd, cursor, outZoneRect, zone))
				return DockingFrameWindow::EF_NONE;
			return zone;
		}

		static DockingFrameWindow* CKPE_CDockingFrameFindHoverTarget(HWND self, const POINT& cursor) noexcept(true)
		{
			auto mgr = Common::Interface::GetSingleton()->GetDockingManager();
			if (!mgr)
				return nullptr;

			for (std::size_t i = 0; i < mgr->Count(); i++)
			{
				auto wnd = mgr->AtByIndex(i);
				if (!wnd)
					continue;

				auto candidateHwnd = reinterpret_cast<HWND>(wnd->GetWindow());
				if (!candidateHwnd || (candidateHwnd == self) ||
					!IsWindow(candidateHwnd) || !IsWindowVisible(candidateHwnd))
					continue;

				auto dockFrame = reinterpret_cast<DockingFrameWindow*>(wnd);
				if (!dockFrame->HasFlag(DockingFrameWindow::EF_ANCHOR))
					continue;

				CRECT zoneRect{};
				if (CKPE_CDockingFrameComputeDropZone(dockFrame, cursor, zoneRect) != DockingFrameWindow::EF_NONE)
					return dockFrame;
			}

			return nullptr;
		}

		static void CKPE_CDockInfoAbortDrag() noexcept(true)
		{
			if (!CKPE_DockInfo.DraggingDockWnd)
				return;

			CKPE_DockInfo.DraggingDockWnd	 = nullptr;
			CKPE_DockInfo.ContainerWnd		 = nullptr;
			CKPE_DockInfo.State				&= ~DS_MOUSEMOVED;

			if (CKPE_DockInfo.HoverWnd)
				CKPE_DockInfo.HoverWnd->Hide();
		}

		static void CKPE_CDockingFrameClampToMinSize(HWND hWnd, CRECT& rect, std::uint32_t zone) noexcept(true)
		{
			MINMAXINFO mmi{};
			mmi.ptMaxTrackSize.x = GetSystemMetrics(SM_CXMAXTRACK);
			mmi.ptMaxTrackSize.y = GetSystemMetrics(SM_CYMAXTRACK);
			SendMessageA(hWnd, WM_GETMINMAXINFO, 0, reinterpret_cast<LPARAM>(std::addressof(mmi)));
			
			if (rect.Width < mmi.ptMinTrackSize.x)
			{
				const auto grow = mmi.ptMinTrackSize.x - rect.Width;
				if (zone & DockingFrameWindow::EFR_DOCKRIGHT)
					rect = CRECT{ rect.Left - grow, rect.Top, rect.Right, rect.Bottom };
				else
					rect.Right += grow;
			}

			if (rect.Height < mmi.ptMinTrackSize.y)
			{
				const auto grow = mmi.ptMinTrackSize.y - rect.Height;
				if (zone & DockingFrameWindow::EFR_DOCKBOTTOM)
					rect = CRECT{ rect.Left, rect.Top - grow, rect.Right, rect.Bottom };
				else
					rect.Bottom += grow;
			}
		}

		static void CKPE_CDockingFrameApplyZone(HWND anchorHwnd, HWND hWnd, std::uint32_t zone, CRECT zoneRect) noexcept(true)
		{
			auto columnBit = zone & (DockingFrameWindow::EFR_DOCKLEFT | DockingFrameWindow::EFR_DOCKRIGHT);
			if (auto overlap = CKPE_CDockingFrameFindOverlappingClaim(zoneRect, anchorHwnd);
				overlap && (overlap->Zone == columnBit))
			{
				auto shrinkWnd	= overlap->Wnd;
				CRECT shrunk	= overlap->Rect;

				if (zone & DockingFrameWindow::EFR_DOCKTOP)
					// new claim took the top - keep the bottom
					shrunk.SetTopNoChangeBottom(zoneRect.Bottom);
				else
					// new claim took the bottom - keep the top
					shrunk.Bottom = zoneRect.Top;

				auto shrinkZone = columnBit | ((zone & DockingFrameWindow::EFR_DOCKTOP) ?
					DockingFrameWindow::EFR_DOCKBOTTOM : DockingFrameWindow::EFR_DOCKTOP);

				CKPE_CDockingFrameClampToMinSize(shrinkWnd, shrunk, shrinkZone);
				CKPE_CDockingFrameSetVisibleRect(shrinkWnd, shrunk);

				for (auto& panel : CKPE_AnchorDockedPanels[anchorHwnd])
				{
					if (panel.Wnd == shrinkWnd)
					{
						panel.Rect = shrunk;
						panel.Zone = shrinkZone;
						break;
					}
				}
			}

			CKPE_CDockingFrameClampToMinSize(hWnd, zoneRect, zone);
			CKPE_CDockingFrameSetVisibleRect(hWnd, zoneRect);
			CKPE_CDockingPruneAnchorPanels(anchorHwnd, hWnd);
			CKPE_AnchorDockedPanels[anchorHwnd].emplace_back(hWnd, zoneRect, zone);
		}

		static std::wstring CKPE_CDockingGetLayoutFilePath() noexcept(true)
		{
			return Common::Interface::GetSingleton()->GetApplication()->GetFilePath() +
				L"CreationKitPlatformExtendedDockingLayout.ini";
		}

		static std::map<std::string, std::uint32_t>& CKPE_CDockingGetLayoutCache() noexcept(true)
		{
			static std::map<std::string, std::uint32_t> s_Cache;
			static bool s_Loaded = false;

			if (!s_Loaded)
			{
				s_Loaded = true;

				std::ifstream file(CKPE_CDockingGetLayoutFilePath());
				std::string line;
				while (std::getline(file, line))
				{
					auto eq = line.find('=');
					if (eq == std::string::npos)
						continue;

					auto title = StringUtils::Trim(line.substr(0, eq));
					auto zone  = static_cast<std::uint32_t>(strtoul(line.substr(eq + 1).c_str(), nullptr, 10));
					if (!title.empty() && zone)
						s_Cache[title] = zone;
				}
			}

			return s_Cache;
		}

		static void CKPE_CDockingFlushLayoutCache() noexcept(true)
		{
			std::ofstream file(CKPE_CDockingGetLayoutFilePath(), std::ios::trunc);
			if (!file.is_open())
				return;

			for (auto& entry : CKPE_CDockingGetLayoutCache())
				file << entry.first << "=" << entry.second << "\n";
		}

		static void CKPE_CDockingSaveLayout(HWND anchorHwnd) noexcept(true)
		{
			auto& cache = CKPE_CDockingGetLayoutCache();

			auto mgr = Common::Interface::GetSingleton()->GetDockingManager();
			if (mgr)
			{
				for (std::size_t i = 0; i < mgr->Count(); i++)
				{
					auto wnd = reinterpret_cast<DockingFrameWindow*>(mgr->AtByIndex(i));
					if (!wnd || wnd->HasFlag(DockingFrameWindow::EF_ANCHOR))
						continue;

					char title[200]{ 0 };
					GetWindowTextA(reinterpret_cast<HWND>(wnd->GetWindow()), title, sizeof(title));
					if (title[0])
						cache.erase(title);
				}
			}

			auto it = CKPE_AnchorDockedPanels.find(anchorHwnd);
			if (it != CKPE_AnchorDockedPanels.end())
			{
				for (auto& panel : it->second)
				{
					char title[200]{ 0 };
					GetWindowTextA(panel.Wnd, title, sizeof(title));
					if (title[0])
						cache[title] = panel.Zone;
				}
			}

			CKPE_CDockingFlushLayoutCache();
		}

		static void CKPE_CDockingTryRestoreSavedZone(HWND anchorHwnd, HWND hWnd) noexcept(true)
		{
			char title[200]{ 0 };
			GetWindowTextA(hWnd, title, sizeof(title));
			if (!title[0])
				return;

			auto& cache = CKPE_CDockingGetLayoutCache();
			auto it = cache.find(title);
			if (it == cache.end())
				return;

			if (!IsWindowVisible(hWnd))
				ShowWindow(hWnd, SW_SHOWNOACTIVATE);

			CRECT zoneRect{};
			CKPE_CDockingFrameComputeZoneRect(anchorHwnd, it->second, zoneRect);
			CKPE_CDockingFrameApplyZone(anchorHwnd, hWnd, it->second, zoneRect);
		}

		static void CKPE_CDockInfoFinishDrag(HWND hWnd, bool wasCancelled) noexcept(true)
		{
			if (!CKPE_DockInfo.DraggingDockWnd || (CKPE_DockInfo.DraggingDockWnd != hWnd))
				return;

			if (!wasCancelled && ((CKPE_DockInfo.State & DS_MOUSEMOVED) == DS_MOUSEMOVED) && CKPE_DockInfo.ContainerWnd)
			{
				auto containerWnd = CKPE_DockInfo.ContainerWnd;

				auto mgr = Common::Interface::GetSingleton()->GetDockingManager();
				auto containerDockWnd = mgr ? reinterpret_cast<DockingFrameWindow*>(mgr->At((std::uintptr_t)containerWnd)) : nullptr;

				POINT cursor{};
				GetCursorPos(std::addressof(cursor));

				CRECT zoneRect{};
				auto zone = containerDockWnd ? CKPE_CDockingFrameComputeDropZone(containerDockWnd, cursor, zoneRect) : DockingFrameWindow::EF_NONE;

				if (zone != DockingFrameWindow::EF_NONE)
				{
					CKPE_CDockingFrameApplyZone(containerWnd, hWnd, zone, zoneRect);
					CKPE_CDockingSaveLayout(containerWnd);

					//_MESSAGE("[dock-diag] snapped into place, zone=0x%X", zone);
				}
				else
				{
					//_MESSAGE("[dock-diag] drop didn't qualify at release (cursor drifted off the edge band)");
				}
			}

			CKPE_CDockInfoAbortDrag();
		}

		static LRESULT CKPE_CDockingFrameProc(HWND hWnd, UINT uMsg, WPARAM wParam,
			LPARAM lParam, [[maybe_unused]] UINT_PTR uIdSubclass, DWORD_PTR dwRefData) noexcept(true)
		{
			auto pFrame = reinterpret_cast<DockingFrameWindow*>(dwRefData);
			if (!pFrame)
			{
			ReturnDef:
				return DefSubclassProc(hWnd, uMsg, wParam, lParam);
			}

			//if (uMsg == WM_NCLBUTTONDOWN)
			//	_MESSAGE("[dock-diag] WM_NCLBUTTONDOWN hWnd=%p hittest=%llu (HTCAPTION=2)", hWnd, (unsigned long long)wParam);

			switch (uMsg)
			{
			case WM_ACTIVATEAPP:
			{
				if (!wParam)
					CKPE_CDockInfoAbortDrag();

				break;
			}
			case WM_SETTEXT:
			{
				RedrawWindow(reinterpret_cast<HWND>(hWnd), nullptr, nullptr, RDW_FRAME | RDW_INVALIDATE);
				break;
			}
			case WM_WINDOWPOSCHANGED:
			{
				if (pFrame->HasFlag(DockingFrameWindow::EF_ANCHOR) &&
					!pFrame->HasFlag(DockingFrameWindow::EF_LAYOUT_SWEPT))
				{
					pFrame->SetFlag(DockingFrameWindow::EF_LAYOUT_SWEPT);

					auto mgr = Common::Interface::GetSingleton()->GetDockingManager();
					if (mgr)
					{
						for (std::size_t i = 0; i < mgr->Count(); i++)
						{
							auto wnd = reinterpret_cast<DockingFrameWindow*>(mgr->AtByIndex(i));
							if (wnd && !wnd->HasFlag(DockingFrameWindow::EF_ANCHOR))
								CKPE_CDockingTryRestoreSavedZone(hWnd, reinterpret_cast<HWND>(wnd->GetWindow()));
						}
					}
				}

				// Anchor moved and/or resized
				if (pFrame->HasFlag(DockingFrameWindow::EF_ANCHOR) && !s_InSplitterSync && !IsIconic(hWnd))
				{
					auto pos = reinterpret_cast<LPWINDOWPOS>(lParam);
					if (pos && !((pos->flags & SWP_NOMOVE) && (pos->flags & SWP_NOSIZE)))
					{
						auto newRect = CKPE_CDockingFrameGetRawAnchorRect(hWnd);

						auto lastIt = s_AnchorLastRect.find(hWnd);
						if (lastIt != s_AnchorLastRect.end())
						{
							const auto& last = lastIt->second;
							if ((last.Width > 0) && (last.Height > 0) && (newRect != last))
							{
								const auto scaleX = static_cast<double>(newRect.Width) / static_cast<double>(last.Width);
								const auto scaleY = static_cast<double>(newRect.Height) / static_cast<double>(last.Height);

								auto panelsIt = CKPE_AnchorDockedPanels.find(hWnd);
								if (panelsIt != CKPE_AnchorDockedPanels.end())
								{
									s_InSplitterSync = true;

									for (auto& panel : panelsIt->second)
									{
										if (!IsWindow(panel.Wnd))
											continue;

										CRECT moved{
											newRect.Left	+ std::lround((panel.Rect.Left		- last.Left) * scaleX),
											newRect.Top		+ std::lround((panel.Rect.Top		- last.Top)  * scaleY),
											newRect.Left	+ std::lround((panel.Rect.Right		- last.Left) * scaleX),
											newRect.Top		+ std::lround((panel.Rect.Bottom	- last.Top)  * scaleY),
										};

										CKPE_CDockingFrameClampToMinSize(panel.Wnd, moved, panel.Zone);
										CKPE_CDockingFrameSetVisibleRect(panel.Wnd, moved);
										panel.Rect = moved;
									}

									s_InSplitterSync = false;
								}
							}
						}

						s_AnchorLastRect[hWnd] = newRect;
					}
				}

				if (!s_InSplitterSync)
				{
					for (auto& entry : CKPE_AnchorDockedPanels)
					{
						for (auto& panel : entry.second)
						{
							if (panel.Wnd != hWnd)
								continue;

							auto oldRect = panel.Rect;
							auto newRect = CKPE_CDockingGetVisibleRect(hWnd);
							panel.Rect = newRect;

							constexpr std::int32_t kTolerance = 4;

							const bool leftMoved	= newRect.Left		!= oldRect.Left;
							const bool rightMoved	= newRect.Right		!= oldRect.Right;
							const bool topMoved		= newRect.Top		!= oldRect.Top;
							const bool bottomMoved	= newRect.Bottom	!= oldRect.Bottom;

							if (leftMoved || rightMoved || topMoved || bottomMoved)
							{
								s_InSplitterSync = true;

								for (auto& other : entry.second)
								{
									if (other.Wnd == hWnd || !IsWindow(other.Wnd))
										continue;

									auto otherNew = other.Rect;
									bool changed = false;

									if (leftMoved && (std::abs(other.Rect.Right - oldRect.Left) <= kTolerance))
									{
										otherNew.Right = newRect.Left;
										changed = true;
									}
									if (rightMoved && (std::abs(other.Rect.Left - oldRect.Right) <= kTolerance))
									{
										otherNew.SetLeftNoChangeRight(newRect.Right);
										changed = true;
									}

									const bool horizontallyOverlaps = (other.Rect.Left < oldRect.Right) &&
										(other.Rect.Right > oldRect.Left);

									if (topMoved && horizontallyOverlaps &&
										(std::abs(other.Rect.Bottom - oldRect.Top) <= kTolerance))
									{
										otherNew.Bottom = newRect.Top;
										changed = true;
									}
									if (bottomMoved && horizontallyOverlaps &&
										(std::abs(other.Rect.Top - oldRect.Bottom) <= kTolerance))
									{
										otherNew.SetTopNoChangeBottom(newRect.Bottom);
										changed = true;
									}

									if (leftMoved && (std::abs(other.Rect.Left - oldRect.Left) <= kTolerance))
									{
										otherNew.SetLeftNoChangeRight(newRect.Left);
										changed = true;
									}
									if (rightMoved && (std::abs(other.Rect.Right - oldRect.Right) <= kTolerance))
									{
										otherNew.Right = newRect.Right;
										changed = true;
									}

									if (changed)
									{
										CKPE_CDockingFrameClampToMinSize(other.Wnd, otherNew, other.Zone);
										CKPE_CDockingFrameSetVisibleRect(other.Wnd, otherNew);
										other.Rect = otherNew;
									}
								}

								s_InSplitterSync = false;
							}

							break;
						}
					}
				}

				break;
			}

			case WM_NCLBUTTONDBLCLK:
			{
				// User clicked on the caption area of the Docking Frame?
				if ((wParam == HTCAPTION) && pFrame->HasDocking())
				{
					// Yes he did. Toggle between docking and floating
					pFrame->Undock();

					return S_OK;
				}

				break;
			}
			case WM_NCLBUTTONDOWN:
			{
				if ((wParam == HTCAPTION) && !pFrame->HasFlag(DockingFrameWindow::EF_ANCHOR))
				{
					CKPE_DockInfo.MousePos.x = GET_X_LPARAM(lParam);
					CKPE_DockInfo.MousePos.y = GET_Y_LPARAM(lParam);
					CKPE_DockInfo.DraggingDockWnd = hWnd;

					// Если панель была пристыкована — отстыковываем её перед началом перетаскивания,
					// чтобы DefSubclassProc запустил системный цикл перемещения (WM_MOVING / WM_EXITSIZEMOVE).
					if (pFrame->HasDocking())
						pFrame->Undock();

					for (auto& entry : CKPE_AnchorDockedPanels)
					{
						CKPE_CDockingPruneAnchorPanels(entry.first, hWnd);
						CKPE_CDockingSaveLayout(entry.first);
					}

					GetWindowRect(hWnd, reinterpret_cast<LPRECT>(std::addressof(CKPE_DockInfo.DragRecPlacement)));
				}

				break;
			}

			case WM_CANCELMODE:
			case WM_LBUTTONUP:
			{
				CKPE_CDockInfoFinishDrag(hWnd, uMsg == WM_CANCELMODE);
				break;
			}
			case WM_EXITSIZEMOVE:
			{
				CKPE_CDockInfoFinishDrag(hWnd, false);
				break;
			}
			case WM_MOVING:
			{
				if (CKPE_DockInfo.DraggingDockWnd && (CKPE_DockInfo.DraggingDockWnd == hWnd))
				{
					auto lprc = reinterpret_cast<LPRECT>(lParam);

					POINT cursor{};
					GetCursorPos(std::addressof(cursor));

					auto target = CKPE_CDockingFrameFindHoverTarget(hWnd, cursor);

					//static DockingFrameWindow* s_lastTarget = nullptr;
					//if (target != s_lastTarget)
					//{
					//	s_lastTarget = target;
					//	char szTargetText[64]{ 0 };
					//	if (target)
					//		GetWindowTextA((HWND)target->GetWindow(), szTargetText, sizeof(szTargetText));
					//	_MESSAGE("[dock-diag] hover target changed -> %s", target ? szTargetText : "(none)");
					//}

					CRECT zoneRect{};
					auto zone = target ?
						CKPE_CDockingFrameComputeDropZone(target, cursor, zoneRect) :
						DockingFrameWindow::EF_NONE;

					if (zone != DockingFrameWindow::EF_NONE)
					{
						auto targetHwnd = reinterpret_cast<HWND>(target->GetWindow());

						CKPE_CDockingFrameClampToMinSize(hWnd, zoneRect, zone);
						CKPE_DockInfo.HoverWnd->Show(zoneRect.Left, zoneRect.Top, zoneRect.Right, zoneRect.Bottom);

						CKPE_DockInfo.State |= DS_MOUSEMOVED;
						CKPE_DockInfo.ContainerWnd = targetHwnd;
						CKPE_DockInfo.DragRecPlacement = *lprc;
					}
					else
					{
						CKPE_DockInfo.HoverWnd->Hide();
						CKPE_DockInfo.State &= ~DS_MOUSEMOVED;
						CKPE_DockInfo.ContainerWnd = nullptr;
					}
				}

				break;
			}
			}

			// TODO

			goto ReturnDef;
		}

		void DockingFrameWindow::RestoreWindowStyles() noexcept(true)
		{
			if (HasFlag(EF_DOCKSTYLES))
			{
				auto w = reinterpret_cast<HWND>(_Wnd);
				SetWindowLongPtrA(w, GWL_EXSTYLE, static_cast<LONG_PTR>(_OldExStyles));
				SetWindowLongPtrA(w, GWL_STYLE, static_cast<LONG_PTR>(_OldStyles));
				SetWindowPos(w, nullptr, 0, 0, 0, 0,
					SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
				RedrawWindow(w, nullptr, nullptr, RDW_FRAME | RDW_INVALIDATE);
				ShowWindow(w, SW_SHOWNORMAL);
				SetForegroundWindow(w);
				UnsetFlag(EF_DOCKSTYLES);
			}
		}

		void DockingFrameWindow::ApplyDockingWindowStyles() noexcept(true)
		{
			if (!HasFlag(EF_DOCKSTYLES))
			{
				auto w = reinterpret_cast<HWND>(_Wnd);
				SetWindowLongPtrA(w, GWL_EXSTYLE, WS_EX_TOOLWINDOW);
				SetWindowLongPtrA(w, GWL_STYLE, static_cast<LONG_PTR>((_OldStyles & ~WS_POPUP) | WS_CHILD));
				SetWindowPos(w, nullptr, 0, 0, 0, 0,
					SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
				RedrawWindow(w, nullptr, nullptr, RDW_FRAME | RDW_INVALIDATE);
				SetFlag(EF_DOCKSTYLES);
			}
		}

		void DockingFrameWindow::SetFlag(std::uint32_t f) noexcept(true)
		{
			_Flags |= f;
		}

		void DockingFrameWindow::UnsetFlag(std::uint32_t f) noexcept(true)
		{
			_Flags &= ~f;
		}

		DockingFrameWindow::DockingFrameWindow(std::uintptr_t hWnd) : DockingWindow(hWnd)
		{
			auto w = reinterpret_cast<HWND>(_Wnd);
			if (hWnd && IsWindow(w))
			{
				auto Result = SetWindowSubclass(w, CKPE_CDockingFrameProc,
					reinterpret_cast<UINT_PTR>(&CKPE_CDockingFrameProc), reinterpret_cast<DWORD_PTR>(this));

				char szBuf[200]{};
				GetWindowTextA(w, szBuf, sizeof(szBuf));

				if (Result)
				{
					_OldStyles = static_cast<std::uintptr_t>(GetWindowLongPtrA(w, GWL_STYLE));
					_OldExStyles = static_cast<std::uintptr_t>(GetWindowLongPtrA(w, GWL_EXSTYLE));

					SetPropA(w, DOCKING_FRAME, this);

					_MESSAGE_EX("Docking \"{}\" Window created"sv, szBuf);
				}
				else
					_ERROR_EX("Docking \"{}\" Window failed"sv, szBuf);
			}
		}

		DockingFrameWindow::~DockingFrameWindow()
		{
			auto w = reinterpret_cast<HWND>(_Wnd);
			if (IsWindow(w))
			{
				RemovePropA(w, DOCKING_FRAME);
				RemoveWindowSubclass(w, CKPE_CDockingFrameProc, reinterpret_cast<UINT_PTR>(&CKPE_CDockingFrameProc));
				RestoreWindowStyles();
			}
		}

		bool DockingFrameWindow::Undock() noexcept(true)
		{
			if (!HasDocking()) return false;

			_Container = nullptr;

			RestoreWindowStyles();
			SetParent(reinterpret_cast<HWND>(_Wnd), nullptr);

			return true;
		}

		bool DockingFrameWindow::Dock(std::uintptr_t hWnd) noexcept(true)
		{
			if (HasDocking()) return false;

			_Container = (DockingWindow*)GetPropA(reinterpret_cast<HWND>(hWnd), DOCKING_FRAME);
			if (!_Container) return false;

			ApplyDockingWindowStyles();
			SetParent(reinterpret_cast<HWND>(_Wnd), reinterpret_cast<HWND>(hWnd));

			return true;
		}

		bool DockingFrameWindow::HasDocking() const noexcept(true)
		{
			return _Container != nullptr;
		}

		DockingWindow* DockingFrameWindow::GetDockContainer() const noexcept(true)
		{
			return _Container;
		}

		std::uint32_t DockingFrameWindow::GetFlags() const noexcept(true)
		{
			return _Flags;
		}

		bool DockingFrameWindow::HasFlag(std::uint32_t f) const noexcept(true)
		{
			return (_Flags & f) == f;
		}

		DockingRootWindow::DockingRootWindow() : DockingFrameWindow(0)
		{}

		bool DockingRootWindow::SetWindow(std::uintptr_t hWnd) noexcept(true)
		{
			auto newWnd = reinterpret_cast<HWND>(hWnd);
			if (!hWnd || !IsWindow(newWnd))
				return false;

			// Если корневое окно уже было привязано — корректно снимаем старый сабклассинг
			if (_Wnd)
			{
				auto oldWnd = reinterpret_cast<HWND>(_Wnd);
				if (IsWindow(oldWnd))
				{
					RemovePropA(oldWnd, DOCKING_FRAME);
					RemoveWindowSubclass(oldWnd, CKPE_CDockingFrameProc,
						reinterpret_cast<UINT_PTR>(&CKPE_CDockingFrameProc));
					RestoreWindowStyles();
				}
				CKPE_CDockingRemoveWindowState(oldWnd);
				_Wnd = 0;
			}

			auto Result = SetWindowSubclass(newWnd, CKPE_CDockingFrameProc,
				reinterpret_cast<UINT_PTR>(&CKPE_CDockingFrameProc), reinterpret_cast<DWORD_PTR>(this));

			if (Result)
			{
				_Wnd = hWnd;
				_OldStyles = static_cast<std::uintptr_t>(GetWindowLongPtrA(newWnd, GWL_STYLE));
				_OldExStyles = static_cast<std::uintptr_t>(GetWindowLongPtrA(newWnd, GWL_EXSTYLE));

				SetPropA(newWnd, DOCKING_FRAME, this);

				_MESSAGE("Docking Root Window created"sv);
			}
			else
				_ERROR("Docking Root Window failed"sv);

			return Result;
		}

		DockingManager::DockingManager() : DockingRootWindow(),
			_Container(new std::map<std::uintptr_t, DockingFrameWindow*>)		
		{
			CKPE_DockInfo.HoverWnd = std::addressof(_HoverWindow);
		}

		DockingManager::~DockingManager()
		{
			FreeAll();

			if (_Container)
				delete _Container;
		}

		void DockingManager::FreeAll() noexcept(true)
		{
			ScopeCriticalSection lock(_Guard);

			if (!_Container)
				return;

			for (auto& i : *_Container)
			{
				CKPE_CDockingRemoveWindowState(reinterpret_cast<HWND>(i.first));
				if (i.second)
					delete i.second;
			}

			_Container->clear();
		}

		bool DockingManager::AddWindow(std::uintptr_t hWnd, std::uint32_t style) noexcept(true)
		{
			HWND anchorToRestore = nullptr;

			{
				ScopeCriticalSection lock(_Guard);

				if (!_Container || !IsWindow(reinterpret_cast<HWND>(hWnd)) || _Container->contains(hWnd))
					return false;

				DockingFrameWindow* DockWnd = nullptr;

				switch (style)
				{
				case E_FRAME:
					DockWnd = new DockingFrameWindow(hWnd);
					break;
				case E_ANCHOR:
				{
					DockWnd = new DockingFrameWindow(hWnd);
					DockWnd->SetFlag(DockingFrameWindow::EF_ANCHOR);
					break;
				}
				default:
					break;
				}

				if (!DockWnd)
					return false;

				_Container->insert({ hWnd, DockWnd });

				if (style == E_FRAME)
				{
					for (auto& entry : *_Container)
					{
						if (entry.second && entry.second->HasFlag(DockingFrameWindow::EF_ANCHOR) &&
							entry.second->HasFlag(DockingFrameWindow::EF_LAYOUT_SWEPT))
						{
							anchorToRestore = reinterpret_cast<HWND>(entry.first);
							break;
						}
					}
				}
			}

			if (anchorToRestore && IsWindow(anchorToRestore) && IsWindow(reinterpret_cast<HWND>(hWnd)))
				CKPE_CDockingTryRestoreSavedZone(anchorToRestore, reinterpret_cast<HWND>(hWnd));

			return true;
		}

		bool DockingManager::RemoveWindow(std::uintptr_t hWnd) noexcept(true)
		{
			ScopeCriticalSection lock(_Guard);

			if (!_Container)
				return false;

			auto it = _Container->find(hWnd);
			if (it == _Container->end())
				return false;

			CKPE_CDockingRemoveWindowState(reinterpret_cast<HWND>(hWnd));

			if (it->second)
				delete it->second;

			_Container->erase(it);

			return true;
		}

		bool DockingManager::UpdateSizeWindowIfAnchor(std::uintptr_t hWnd) const noexcept(true)
		{
			ScopeCriticalSection lock(_Guard);

			auto it = _Container->find(hWnd);
			if (it == _Container->end())
				return false;

			if (!it->second || !it->second->HasFlag(DockingFrameWindow::EF_ANCHOR))
				return false;

			auto w = reinterpret_cast<HWND>(it->first);
			s_AnchorLastRect[w] = CKPE_CDockingFrameGetRawAnchorRect(w);

			return true;
		}

		void DockingManager::UpdateSizeAnchors() const noexcept(true)
		{
			ScopeCriticalSection lock(_Guard);

			for (auto& entry : *_Container)
			{
				if (entry.second && entry.second->HasFlag(DockingFrameWindow::EF_ANCHOR))
				{
					auto w = reinterpret_cast<HWND>(entry.first);
					s_AnchorLastRect[w] = CKPE_CDockingFrameGetRawAnchorRect(w);
				}
			}
		}

		std::size_t DockingManager::Count() const noexcept(true)
		{
			ScopeCriticalSection lock(_Guard);

			return _Container ? _Container->size() : 0;
		}

		DockingWindow* DockingManager::At(std::uintptr_t hWnd) const noexcept(true)
		{
			ScopeCriticalSection lock(_Guard);

			if (!_Container)
				return nullptr;

			auto it = _Container->find(hWnd);
			if (it == _Container->end())
				return nullptr;

			return it->second;
		}

		DockingWindow* DockingManager::AtByIndex(std::size_t id) const noexcept(true)
		{
			ScopeCriticalSection lock(_Guard);

			if (!_Container || (_Container->size() <= id))
				return nullptr;

			auto it = _Container->begin();
			std::advance(it, id);

			return it->second;
		}
	}
}