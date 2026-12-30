// Copyright © 2025 aka CKPE team. All rights reserved.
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
			class MiscMessages : public Common::Patch
			{
				static void sub(std::int64_t type_error, const char* format_message, ...) noexcept(true);
				static void missingInPalette(const char* file, int line, std::int64_t geometry) noexcept(true);
				static void aliasDependency(const void* alias, const void* dependency) noexcept(true);
				static void* getParentForm(void* form) noexcept(true);

				MiscMessages(const MiscMessages&) = delete;
				MiscMessages& operator=(const MiscMessages&) = delete;
			protected:
				virtual bool DoActive([[maybe_unused]] Common::RelocatorDB::PatchDB* db) noexcept(true);
				virtual bool DoQuery() const noexcept(true);
			public:
				MiscMessages();

				virtual bool HasOption() const noexcept(true);
				virtual const char* GetOptionName() const noexcept(true);
				virtual bool HasDependencies() const noexcept(true);
				virtual std::vector<std::string> GetDependencies() const noexcept(true);
				bool SupportsAddressLibrary() const noexcept(true) override;
			};
		}
	}
}