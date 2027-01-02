// Copyright © 2027 aka CKPE team. All rights reserved.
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
			class MaxHeightOptimization : public Common::Patch
			{
				MaxHeightOptimization(const MaxHeightOptimization&) = delete;
				MaxHeightOptimization& operator=(const MaxHeightOptimization&) = delete;
			protected:
				virtual bool DoActive([[maybe_unused]] Common::RelocatorDB::PatchDB* db) noexcept(true);
				virtual bool DoQuery() const noexcept(true);
			public:
				MaxHeightOptimization();

				virtual bool HasOption() const noexcept(true);
				virtual const char* GetOptionName() const noexcept(true);
				virtual bool HasDependencies() const noexcept(true);
				virtual std::vector<std::string> GetDependencies() const noexcept(true);
				bool SupportsAddressLibrary() const noexcept(true) override;

				static void AddCellObjects(void* Cell);
				static void RemoveCellObjects(void* Cell);
				static void CreateGrass(void* GrassManager, void* Cell, bool* Cancel);
				static void FindLooseFiles(const char* Folders, const char* DataFolder, void* Location);
			};
		}
	}
}
