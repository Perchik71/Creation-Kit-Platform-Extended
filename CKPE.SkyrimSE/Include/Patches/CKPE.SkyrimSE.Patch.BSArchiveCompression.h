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
			class BSArchiveCompression : public Common::Patch
			{
				BSArchiveCompression(const BSArchiveCompression&) = delete;
				BSArchiveCompression& operator=(const BSArchiveCompression&) = delete;
			protected:
				virtual bool DoActive([[maybe_unused]] Common::RelocatorDB::PatchDB* db) noexcept(true);
				virtual bool DoQuery() const noexcept(true);
			public:
				BSArchiveCompression();

				virtual bool HasOption() const noexcept(true);
				virtual const char* GetOptionName() const noexcept(true);
				virtual bool HasDependencies() const noexcept(true);
				virtual std::vector<std::string> GetDependencies() const noexcept(true);
				bool SupportsAddressLibrary() const noexcept(true) override;

				static void AddCompressionList(void* Line, const char* Text) noexcept(true);
				static std::int32_t __stdcall RemoveScript(const char* FileName) noexcept(true);
			};
		}
	}
}