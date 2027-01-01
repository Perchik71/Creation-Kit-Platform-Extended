// Copyright © 2026 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/lgpl-3.0.html

#pragma once

#include <CKPE.Common.Patch.h>

namespace CKPE
{
	namespace Starfield
	{
		namespace Patch
		{
			class PreviewCollisionGeometry : public Common::Patch
			{
				PreviewCollisionGeometry(const PreviewCollisionGeometry&) = delete;
				PreviewCollisionGeometry& operator=(const PreviewCollisionGeometry&) = delete;
			protected:
				virtual bool DoActive(Common::RelocatorDB::PatchDB* db) noexcept(true);
				virtual bool DoQuery() const noexcept(true);

				static void sub(std::uintptr_t widget, bool checked) noexcept(true);
			public:
				PreviewCollisionGeometry();

				virtual bool HasOption() const noexcept(true);
				virtual const char* GetOptionName() const noexcept(true);
				virtual bool HasDependencies() const noexcept(true);
				virtual std::vector<std::string> GetDependencies() const noexcept(true);
				[[nodiscard]] TEnum<Method> GetMethods() const noexcept(true) override;
			};
		}
	}
}