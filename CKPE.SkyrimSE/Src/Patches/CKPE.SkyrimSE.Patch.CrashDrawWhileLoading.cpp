// Copyright © 2026 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/lgpl-3.0.html

#include <atomic>
#include <CKPE.Application.h>
#include <CKPE.Common.Interface.h>
#include <CKPE.SkyrimSE.VersionLists.h>
#include <Patches/CKPE.SkyrimSE.Patch.CrashDrawWhileLoading.h>

namespace CKPE
{
	namespace SkyrimSE
	{
		namespace Patch
		{
			using TRenderWindowFunction = void(void*);
			using TLoaderFunction = void(void*);

			static TRenderWindowFunction* pointer_CrashDrawWhileLoading_Redraw = nullptr;
			static TRenderWindowFunction* pointer_CrashDrawWhileLoading_DrawFrame = nullptr;
			static TLoaderFunction* pointer_CrashDrawWhileLoading_CellLoader = nullptr;
			static TLoaderFunction* pointer_CrashDrawWhileLoading_RefreshLoader = nullptr;

			// The number of the loaders that are working at the moment
			static std::atomic<std::int32_t> CrashDrawWhileLoadingCount = 0;

			CrashDrawWhileLoading::CrashDrawWhileLoading() : Common::Patch()
			{
				SetName("Crash Draw While Loading");
			}

			bool CrashDrawWhileLoading::HasOption() const noexcept(true)
			{
				return false;
			}

			const char* CrashDrawWhileLoading::GetOptionName() const noexcept(true)
			{
				return nullptr;
			}

			bool CrashDrawWhileLoading::HasDependencies() const noexcept(true)
			{
				return false;
			}

			std::vector<std::string> CrashDrawWhileLoading::GetDependencies() const noexcept(true)
			{
				return {};
			}

			bool CrashDrawWhileLoading::SupportsAddressLibrary() const noexcept(true)
			{
				return true;
			}

			bool CrashDrawWhileLoading::DoQuery() const noexcept(true)
			{
				// The editor code has been checked with this version only
				return VersionLists::GetEditorVersion() == VersionLists::EDITOR_SKYRIM_SE_1_7_99_0;
			}

			bool CrashDrawWhileLoading::DoActive([[maybe_unused]] Common::RelocatorDB::PatchDB* db) noexcept(true)
			{
				using namespace Common;

				//
				// A cell is loaded in a separate thread, meanwhile the main thread shows the progress dialog and
				// the timer of the render window keeps going. The loader sends a message to the main window, it's
				// answered between two frames, and after that the loader pauses the drawing (state = 1). But the
				// pause can be cancelled (state = 2) while the loader is still working:
				//
				//   - the Cell View window pauses and resumes the drawing itself, it does so by its own timer
				//     shortly after a reference has been selected in the list;
				//   - a frame that has begun between the answer and the pause sets the state to "ready" at its
				//     end, after it has released the renderer, and the loader waits only for the renderer.
				//
				// The next frame is drawn while the loader is removing the selection or a cell from the scene, CTD.
				//
				// So the window isn't updated or drawn as long as a loader is working, whatever the state is.
				// It's the same as what the editor does during its pause. A loader is counted before it sends
				// its message, so no frame can begin between the answer and the pause either.
				//

				pointer_CrashDrawWhileLoading_CellLoader = reinterpret_cast<TLoaderFunction*>(
					Relocation(ID(257771)).WriteJump(&CellLoader));
				pointer_CrashDrawWhileLoading_RefreshLoader = reinterpret_cast<TLoaderFunction*>(
					Relocation(ID(5906)).WriteJump(&RefreshLoader));
				pointer_CrashDrawWhileLoading_Redraw = reinterpret_cast<TRenderWindowFunction*>(
					Relocation(ID(290283)).WriteJump(&Redraw));
				pointer_CrashDrawWhileLoading_DrawFrame = reinterpret_cast<TRenderWindowFunction*>(
					Relocation(ID(165761)).WriteJump(&DrawFrame));

				return true;
			}

			bool CrashDrawWhileLoading::IsLoading() noexcept(true)
			{
				return CrashDrawWhileLoadingCount > 0;
			}

			// Loads a cell, works in a separate thread
			void CrashDrawWhileLoading::CellLoader(void* Args)
			{
				CrashDrawWhileLoadingCount++;
				pointer_CrashDrawWhileLoading_CellLoader(Args);
				CrashDrawWhileLoadingCount--;
			}

			// The same for the "Scene refresh"
			void CrashDrawWhileLoading::RefreshLoader(void* Args)
			{
				CrashDrawWhileLoadingCount++;
				pointer_CrashDrawWhileLoading_RefreshLoader(Args);
				CrashDrawWhileLoadingCount--;
			}

			// Updates the scene and draws a frame
			void CrashDrawWhileLoading::Redraw(void* RenderWindow) noexcept(true)
			{
				if (!IsLoading())
					pointer_CrashDrawWhileLoading_Redraw(RenderWindow);
			}

			// Draws a frame, it's also called without Redraw
			void CrashDrawWhileLoading::DrawFrame(void* RenderWindow) noexcept(true)
			{
				if (!IsLoading())
					pointer_CrashDrawWhileLoading_DrawFrame(RenderWindow);
			}
		}
	}
}
