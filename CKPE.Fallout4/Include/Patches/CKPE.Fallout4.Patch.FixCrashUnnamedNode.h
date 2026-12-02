// Copyright © 2026 aka CKPE team. All rights reserved.
// Contacts: <email:timencevaleksej@gmail.com>
// License: https://www.gnu.org/licenses/lgpl-3.0.html

#pragma once

#include <CKPE.Common.Patch.h>
#include <EditorAPI/N/NiAVObject.h>

namespace CKPE
{
	namespace Fallout4
	{
		namespace Patch
		{
			class FixCrashUnnamedNode : public Common::Patch
			{
				FixCrashUnnamedNode(const FixCrashUnnamedNode&) = delete;
				FixCrashUnnamedNode& operator=(const FixCrashUnnamedNode&) = delete;
				static const char* GetNodeName(const EditorAPI::NiAPI::NiAVObject* a_node) noexcept(true);
				static void ReportUnnamedNode(const EditorAPI::NiAPI::NiAVObject* a_node) noexcept(true);
			protected:
				virtual bool DoActive(Common::RelocatorDB::PatchDB* db) noexcept(true);
				virtual bool DoQuery() const noexcept(true);
			public:
				FixCrashUnnamedNode();

				virtual bool HasOption() const noexcept(true);
				virtual const char* GetOptionName() const noexcept(true);
				virtual bool HasDependencies() const noexcept(true);
				virtual std::vector<std::string> GetDependencies() const noexcept(true);
				[[nodiscard]] bool SupportsAddressLibrary() const noexcept(true) override { return true; }
			};
		}
	}
}
