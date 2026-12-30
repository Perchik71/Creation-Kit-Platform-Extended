// Copyright © 2026 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/lgpl-3.0.html

#pragma once

#include <CKPE.Common.Patch.h>

namespace CKPE
{
	namespace SkyrimSE
	{
		namespace Patch
		{
			class CrashDrawWhileLoading : public Common::Patch
			{
				CrashDrawWhileLoading(const CrashDrawWhileLoading&) = delete;
				CrashDrawWhileLoading& operator=(const CrashDrawWhileLoading&) = delete;
			protected:
				virtual bool DoActive([[maybe_unused]] Common::RelocatorDB::PatchDB* db) noexcept(true);
				virtual bool DoQuery() const noexcept(true);
			public:
				CrashDrawWhileLoading();

				virtual bool HasOption() const noexcept(true);
				virtual const char* GetOptionName() const noexcept(true);
				virtual bool HasDependencies() const noexcept(true);
				virtual std::vector<std::string> GetDependencies() const noexcept(true);
				bool SupportsAddressLibrary() const noexcept(true) override;

				// Returns true while a loader is working, always false if the patch isn't installed
				static bool IsLoading() noexcept(true);

				static void CellLoader(void* Args);
				static void RefreshLoader(void* Args);
				static void Redraw(void* RenderWindow) noexcept(true);
				static void DrawFrame(void* RenderWindow) noexcept(true);
			};
		}
	}
}