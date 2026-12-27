// Copyright © 2026 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/lgpl-3.0.html

#pragma once

#include <CKPE.Common.Patch.h>

namespace CKPE
{
	namespace Fallout4
	{
		namespace Patch
		{
			// The CK crashes on an NPC with a stack of 2 one-handed or two-handed swords (FaceGen export).
			// Equipping 1 of the stack splits it. The new stack gets the ExtraDataList search key, which is null.
			class FixDualWieldStackSplit : public Common::Patch
			{
				FixDualWieldStackSplit(const FixDualWieldStackSplit&) = delete;
				FixDualWieldStackSplit& operator=(const FixDualWieldStackSplit&) = delete;
			protected:
				virtual bool DoActive(Common::RelocatorDB::PatchDB* db) noexcept(true);
				virtual bool DoQuery() const noexcept(true);
			public:
				FixDualWieldStackSplit();

				virtual bool HasOption() const noexcept(true);
				virtual const char* GetOptionName() const noexcept(true);
				virtual bool HasDependencies() const noexcept(true);
				virtual std::vector<std::string> GetDependencies() const noexcept(true);
				[[nodiscard]] bool SupportsAddressLibrary() const noexcept(true) override { return true; }
			};
		}
	}
}
